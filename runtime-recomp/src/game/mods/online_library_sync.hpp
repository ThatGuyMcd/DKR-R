#pragma once
#include "../cache_repair.hpp"
#include <algorithm>
#include <condition_variable>
#include <map>
#include <mutex>
#include <set>
#include <stop_token>

namespace dkr::mods::online::library {
inline constexpr std::size_t MaxDownloads = 4;

inline void check_cancelled(std::stop_token stop) {
    if (stop.stop_requested())
        throw Error("Mod Library sync cancelled.");
}

// Reserve only the bytes of active transfers. A large release can still
// use the existing per-file limit, but must have the whole budget to itself.
class DownloadBudget {
    static constexpr std::uint64_t limit = 32 * MiB;
    std::mutex mutex_;
    std::condition_variable_any changed_;
    std::uint64_t available_ = limit;

  public:
    class Lease {
        DownloadBudget& owner_;
        const std::uint64_t bytes_;

      public:
        Lease(DownloadBudget& owner, std::uint64_t size, std::stop_token stop)
            : owner_(owner), bytes_(std::min(size, limit)) {
            std::unique_lock lock(owner_.mutex_);
            owner_.changed_.wait(lock, stop, [&] { return owner_.available_ >= bytes_; });
            check_cancelled(stop);
            owner_.available_ -= bytes_;
        }
        Lease(const Lease&) = delete;
        Lease& operator=(const Lease&) = delete;
        ~Lease() {
            {
                std::lock_guard lock(owner_.mutex_);
                owner_.available_ += bytes_;
            }
            owner_.changed_.notify_all();
        }
    };
};

// The installed-mod scan can copy a file into the cache without crediting it.
// Verify those destinations before asking for a catalogue or downloading anything.
inline bool needs_download(const Manifest& manifest, const std::filesystem::path& root, std::set<std::string>& verified,
                           std::stop_token stop) {
    check_cancelled(stop);
    bool missing = false;
    for (const auto& payload : manifest.payloads) {
        if (verified.contains(payload.digest))
            continue;
        if (dkr::lobby_stability::verify_or_repair_download(root, "payloads", payload, stop))
            verified.insert(payload.digest);
        else
            missing = true;
    }
    check_cancelled(stop);
    return missing;
}

inline constexpr char FailureTitle[] =
    "Mod Library sync failed. Retry, install the listed mods locally or ask the host to disable them.";
inline constexpr char NoMatch[] = "No matching Library release.";
inline constexpr char NoCar[] = "No verified copy in the available vehicle packs. Check the host's pack version.";

// Only catalogue misses qualify for another source. Connection, storage and
// integrity failures must never implicitly authorize direct transfers.
struct Unlisted final : Error {
    std::set<std::string> digests;
    Unlisted(const std::string& text, std::set<std::string> ids) : Error(text), digests(std::move(ids)) {}
};

// A disconnect is sent to the host. Keep the potentially long, local list
// of missing packages and disk errors in the launcher's failure notice.
inline std::string_view departure_reason(std::string_view error) {
    return error.starts_with(FailureTitle) ? "Mod Library sync failed." : error;
}

// Workers own separate payload slots. Report in the same order as the consent
// screen, including all selections that depend on the same failed download.
inline void check_results(const Manifest& manifest, const std::vector<std::string>& errors, std::stop_token stop) {
    check_cancelled(stop);
    std::map<std::string_view, std::string_view> failed;
    for (std::size_t i = 0; i < manifest.payloads.size(); ++i)
        if (!errors.at(i).empty())
            failed.emplace(manifest.payloads[i].digest, errors[i]);
    if (failed.empty())
        return;
    std::string message = FailureTitle;
    const auto append = [&](const auto& mod) {
        if (const auto it = failed.find(mod.payload); it != failed.end())
            message.append("\n- ").append(mod.name).append(" - ").append(it->second);
    };
    for (const auto& mod : manifest.content)
        append(mod);
    for (const auto& code : manifest.code)
        append(code);
    std::set<std::string> absent;
    for (const auto& [digest, reason] : failed) {
        if (reason != NoMatch && reason != NoCar)
            throw Error(message);
        absent.emplace(digest);
    }
    throw Unlisted(message, std::move(absent));
}
} // namespace dkr::mods::online::library
