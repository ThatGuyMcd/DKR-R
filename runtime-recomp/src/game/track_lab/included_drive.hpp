#pragma once
#include "../lab_ui.hpp"
#include "included_consent.hpp"
#include "../cmc_lab/test_profile.hpp"
#include "../mods/magic_code_game_world.hpp"
#include "../mods/online_mod_bundle.hpp"
#include "../updates/update_process.hpp"
#include <future>
#include <fstream>
#include <thread>

namespace dkr::runtime::custom_tracks {
// A new child owns the entire game world. The launcher library, active mods
// and saves are never opened by that child.
class IncludedDrive {
    using Path = std::filesystem::path;
    struct Inspection {
        CourseReview review;
        mods::Bytes bytes;
    };
    std::future<Inspection> inspection;
    std::future<std::string> result;
    std::jthread worker;
    IncludedConsent dialog;
    Path rom;
    std::string revision;
    mods::Bytes reviewed;

    static std::string race(std::stop_token stop, Path home, Path rom, CourseConsent consent, mods::Bytes bytes,
                            std::string version) {
        std::filesystem::create_directories(home / "cmc-lab" / "jobs");
        cmc_lab::TestProfile profile(home);
        const auto& dir = profile.directory();
        std::shared_ptr<const mods::code::FrozenSet> slot;
        int status = -1;
        with_included_course(
            dir, bytes, consent.shown.id, CourseUse::OfflineSingleCourse, consent, version, consent.revision,
            mods::code::GameWorld::policy().modules, slot,
            [&] {
                std::string pins;
                mods::code::Library library(dir / "mods" / "custom-magic-codes", version);
                for (const auto& entry : consent.shown.codes) {
                    const auto digest = library.import(*slot->payloads.at(entry.digest));
                    if (digest != entry.digest)
                        throw mods::Error("Included code changed.");
                    library.settings(digest, entry.settings);
                    library.approve(digest, true);
                    library.enable(digest, true);
                    pins += digest;
                }
                std::ofstream zip(dir / "course.zip", std::ios::binary);
                zip.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
                zip.close();
                if (!zip || stop.stop_requested())
                    throw mods::Error("Course staging stopped.");
                updates::Child child(updates::application_executable(),
                                     {"--track-lab-race", pins, "--config", updates::path_utf8(dir), "--rom",
                                      updates::path_utf8(rom), consent.shown.archive_digest},
                                     updates::application_directory());
                try {
                    while ((status = child.wait(100)) < 0)
                        if (stop.stop_requested()) {
                            child.terminate();
                            break;
                        }
                } catch (...) {
                    profile.preserve();
                    throw;
                }
            },
            []() noexcept {}, stop);
        if (!profile.cleanup())
            return "The temporary course profile could not be removed.";
        return status == 0 ? "Offline session closed. Your usual settings are unchanged."
                           : "Offline race stopped. Check the ROM and course.";
    }

  public:
    bool busy() const {
        return inspection.valid() || dialog.active() || result.valid() || !message.empty();
    }
    void draw(Path file, bool available, bool graphics_ready, const Path& home, const Path& selected,
              std::string_view rev, const std::string& version) try {
        if (!file.empty() && !busy()) {
            if (rev.empty() || !selected.is_absolute())
                throw mods::Error("Select a supported US ROM on Home first.");
            if (!graphics_ready)
                throw mods::Error("Choose a supported renderer in Graphics before racing.");
            if (!available)
                throw mods::Error("Finish the current session or pending import first.");
            rom = selected;
            revision = rev;
            inspection = std::async(std::launch::async, [file, version, revision = revision] {
                mods::online::check_storage(file, false);
                auto data = mods::read_file(file, mods::MaxArchive);
                auto review =
                    inspect_included_archive(data, version, revision, mods::code::GameWorld::policy().modules);
                if (review.codes.empty() || review.codes.size() > 8)
                    throw mods::Error("Offline races require one to eight included codes.");
                return Inspection{std::move(review), std::move(data)};
            });
        }
        if (inspection.valid() && inspection.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            auto checked = inspection.get();
            reviewed = std::move(checked.bytes);
            dialog.open(std::move(checked.review), revision);
        }
        const bool current = available && rom == selected && revision == rev;
        if (!current) {
            dialog.cancel();
            reviewed = {};
        }
        auto action = dialog.draw();
        if (action == IncludedConsent::Result::Cancelled)
            reviewed = {};
        if (action == IncludedConsent::Result::Approved && current) {
            auto consent = dialog.take();
            if (!consent)
                throw mods::Error("Review the course again.");
            std::packaged_task<std::string(std::stop_token)> task([home, rom = rom, approval = std::move(*consent),
                                                                   data = std::move(reviewed),
                                                                   version](std::stop_token stop) mutable {
                return race(stop, home, rom, std::move(approval), std::move(data), version);
            });
            auto ready = task.get_future();
            worker = std::jthread([job = std::move(task)](std::stop_token stop) mutable { job(stop); });
            result = std::move(ready);
        }
        if (result.valid() && result.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            worker.join();
            message = result.get();
        }
        if (result.valid() || !message.empty()) {
            ImGui::OpenPopup("Included Magic Codes##progress");
            if (dkr::lab_ui::begin_modal("Included Magic Codes##progress", ImGuiWindowFlags_AlwaysAutoResize)) {
                ImGui::TextUnformatted(result.valid() ? "One offline race. Exit the game to return here."
                                                      : message.c_str());
                if (result.valid() && ImGui::Button("Stop race"))
                    worker.request_stop();
                if (!message.empty() && ImGui::Button("Close")) {
                    message.clear();
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }
        }
    } catch (const std::exception& e) {
        dialog.cancel();
        reviewed = {};
        message = e.what();
    }

  private:
    std::string message;
};
} // namespace dkr::runtime::custom_tracks
