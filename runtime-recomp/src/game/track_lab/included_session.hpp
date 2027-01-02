#pragma once

#include "included_archive.hpp"
#include "../mods/magic_code_library.hpp"
#include <algorithm>
#include <random>
#include <type_traits>

namespace dkr::runtime::custom_tracks {
enum class CourseUse { Unknown, OfflineSingleCourse, Ranked, Linked, Replay };
struct CourseConsent {
    CourseReview shown;
    std::string revision;
    // Filled only by the user's affirmative per-package review actions.
    std::set<std::string> accepted_digests;
};
namespace included_detail {
// Parent is a launcher-owned private scratch folder. Never reuse a directory
// (including an old approved profile left by a terminated process).
class Scratch {
  public:
    explicit Scratch(const std::filesystem::path& parent) {
        std::random_device rng;
        mods::Bytes salt(16);
        for (auto& b : salt)
            b = static_cast<std::uint8_t>(rng());
        root = parent / ("track-session-" + mods::sha256(salt));
        if (!parent.is_absolute() || !std::filesystem::create_directory(root))
            throw mods::Error("Cannot create isolated course review library.");
    }
    Scratch(const Scratch&) = delete;
    Scratch& operator=(const Scratch&) = delete;
    ~Scratch() {
        std::error_code ec;
        std::filesystem::remove_all(root, ec);
    }
    const auto& path() const {
        return root;
    }

  private:
    std::filesystem::path root;
};

inline mods::code::FrozenSet admit(const std::filesystem::path& parent, std::string_view version,
                                   std::string_view revision, const std::map<std::string, unsigned>& modules,
                                   const CourseReview& review, const std::vector<mods::Bytes>& payloads,
                                   std::stop_token stop) {
    using track_lab::included::detail::check;
    Scratch scratch(parent);
    mods::code::Library isolated(scratch.path(), std::string(version));
    for (const auto& bytes : payloads) {
        check(!stop.stop_requested(), "Course launch cancelled.");
        const auto digest = isolated.import(bytes);
        const auto found =
            std::find_if(review.codes.begin(), review.codes.end(), [&](const auto& p) { return p.digest == digest; });
        check(found != review.codes.end(), "Package changed during admission.");
        isolated.settings(digest, found->settings);
        isolated.approve(digest, true);
        isolated.enable(digest, true);
    }
    auto approved = isolated.freeze(revision, false, modules, stop);
    check(approved.identity == review.code_identity && approved.ordered.size() == review.codes.size(),
          "The approved package set changed.");
    return approved;
}

inline mods::code::FrozenSet combine(const mods::code::FrozenSet& previous, const mods::code::FrozenSet& added,
                                     std::string_view revision, const std::map<std::string, unsigned>& modules) {
    using track_lab::included::detail::check;
    auto next = previous;
    std::set<std::string> enabled;
    for (const auto& p : previous.ordered)
        check(enabled.insert(p->id).second, "Duplicate active code.");
    for (const auto& p : added.ordered) {
        if (!enabled.insert(p->id).second) {
            const auto match = std::find_if(previous.ordered.begin(), previous.ordered.end(),
                                            [&](const auto& old) { return old->id == p->id; });
            const auto data = previous.data.find(p->id);
            check(match != previous.ordered.end() && (*match)->digest == p->digest &&
                      previous.settings.at(p->id) == added.settings.at(p->id) &&
                      (data == previous.data.end() || data->second == mods::code::Json::object()),
                  "An active edition, configuration or saved document differs.");
            continue;
        }
        next.ordered.push_back(p);
        next.payloads.emplace(p->digest, added.payloads.at(p->digest));
        next.settings.emplace(p->id, added.settings.at(p->id));
        next.data.emplace(p->id, added.data.at(p->id));
    }
    // Apply the same resource accounting as Library::freeze across both libraries.
    std::size_t left = 256 * mods::MiB;
    auto charge = [&](std::size_t n) {
        check(n <= left, "Combined code session exceeds its resource budget.");
        left -= n;
    };
    for (const auto& p : next.ordered) {
        charge(next.payloads.at(p->digest)->size());
        charge(p->binary.size() * 2);
        for (const auto& [name, data] : p->resources)
            charge(data.size());
    }
    next.ordered = mods::code::resolve(next.ordered, enabled, revision, false, modules);
    next.identity = mods::code::session_identity(next.ordered, next.settings, revision, next.data);
    return next;
}
} // namespace included_detail

// Synchronous, one isolated game world only. Caller verifies course geometry,
// supplies the actual launch mode and stops the world before returning. Never
// use for a multi-course process that cannot guarantee teardown at race exit.
template <class Play, class Reset>
void with_included_course(const std::filesystem::path& scratch, mods::View archive, std::string_view selected_id,
                          CourseUse use, const CourseConsent& consent, std::string_view version,
                          std::string_view revision, const std::map<std::string, unsigned>& modules,
                          std::shared_ptr<const mods::code::FrozenSet>& launch_slot, Play play, Reset reset,
                          std::stop_token stop = {}) {
    static_assert(std::is_nothrow_invocable_v<Reset&>);
    using track_lab::included::detail::check;
    check(use == CourseUse::OfflineSingleCourse && !stop.stop_requested(), "Requires isolated offline play.");
    check(!selected_id.empty() && consent.shown.id == selected_id && consent.revision == revision &&
              consent.shown.requires_review() && consent.accepted_digests.size() == consent.shown.codes.size(),
          "Review all required packages for this course.");
    std::vector<mods::Bytes> payloads;
    const auto review = included_detail::inspect_archive(archive, version, revision, modules, &payloads);
    check(review == consent.shown, "Course changed since review.");
    for (const auto& p : review.codes)
        check(consent.accepted_digests.contains(p.digest), "Code approval missing.");
    const auto added = included_detail::admit(scratch, version, revision, modules, review, payloads, stop);
    payloads.clear();
    using Set = mods::code::FrozenSet;
    const Set empty;
    auto next = std::make_shared<const Set>(
        included_detail::combine(launch_slot ? *launch_slot : empty, added, revision, modules));
    check(!stop.stop_requested(), "Course launch cancelled.");
    struct Restore {
        std::shared_ptr<const Set>& slot;
        std::shared_ptr<const Set> original;
        Reset& teardown;
        ~Restore() {
            teardown();
            slot = std::move(original);
        }
    } restore{launch_slot, launch_slot, reset};
    launch_slot = std::move(next);
    play();
}
} // namespace dkr::runtime::custom_tracks
