#pragma once
#include "online_mod_bundle.hpp"
#include "legacy_track_catalog.hpp"
#include <functional>
#include <set>

namespace dkr::mods::online {
struct Profile {
    Manifest manifest;
    std::string digest;
    std::filesystem::path directory;
};
struct ProfileSources {
    std::vector<CatalogSource> tracks, characters;
    std::vector<std::filesystem::path> courses;
    std::map<std::string, std::filesystem::path> code;
};
// Verifies the local reference index and exact selected metadata. Runtime
// loading subsequently pins and deeply verifies every required asset record.
ProfileSources profile_sources(const Profile& profile);
using ProfileProgress = std::function<void(std::string_view)>;
// Worker-only transactions. No offline activation files, ROM files or saves
// are written. Track Lab sources are an already selected frontend snapshot.
Bundle export_host(const std::filesystem::path& legacy_library,
                   const std::vector<std::filesystem::path>& track_lab_sources, std::string revision, bool custom_ai,
                   std::stop_token stop = {}, const std::filesystem::path& code_library = {},
                   std::string_view host_version = "1.0.7", const std::vector<std::filesystem::path>& roms = {},
                   const PayloadSink& sink = {});
void validate_profile(const Profile& profile);
// Background-only probe of the packaged helper, before downloading/replaying mods.
void verify_online_worker(const std::filesystem::path& worker, const std::filesystem::path& online_root,
                          std::stop_token stop = {});
// Keep complete verified copies for offline use. Existing content and all
// activation, visibility and save files are preserved; new copies are inactive.
void retain_profile(const Profile& profile, const std::filesystem::path& legacy_library,
                    const std::filesystem::path& track_library, std::stop_token stop = {},
                    const std::filesystem::path& code_library = {}, std::string_view host_version = "1.0.7");
// Consent must precede this read-only library scan. Only exact size/SHA-matched
// locally installed patch/course bytes can be reused instead of downloaded.
// Return full hash hits for this one accepted manifest. Newly copied files are
// still verified from the destination before crediting any transfer bytes.
std::set<std::string> cache_installed_payloads(const Manifest& manifest, const std::filesystem::path& payload_directory,
                                               const std::filesystem::path& legacy_library, std::stop_token stop = {},
                                               const std::filesystem::path& track_library = {},
                                               const std::filesystem::path& code_library = {},
                                               std::string_view host_version = "1.0.7");
std::shared_ptr<const Profile> prepare_profile(const Manifest& manifest, const std::filesystem::path& payload_directory,
                                               const std::vector<std::filesystem::path>& imported_roms,
                                               const std::filesystem::path& online_root,
                                               const std::filesystem::path& worker, std::stop_token stop = {},
                                               const ProfileProgress& progress = {},
                                               const std::filesystem::path& installed_library = {},
                                               const std::filesystem::path& installed_track_library = {},
                                               const std::vector<std::filesystem::path>& selected_courses = {});
} // namespace dkr::mods::online
