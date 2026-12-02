#pragma once

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "dkr_save_codec.hpp"
#include "rom_revision.hpp"

namespace dkr::runtime::saves {

enum class OnlineSaveSeedMode : std::uint8_t {
    CopySinglePlayer,
    Fresh,
    ContinuePreviousSession,
};

struct SaveInfo {
    std::filesystem::path path;
    bool exists = false;
    bool valid = false;
    std::uintmax_t size = 0;
};

constexpr int kControllerPakCount = 4;

void configure(const std::filesystem::path& config_directory);
// Explicit, known profile/portable locations only; never a whole-drive scan.
void configure_recovery_locations(std::vector<std::filesystem::path> roots);
bool select_personal_adventure(rom::Revision revision);
rom::Revision personal_adventure_revision();
SaveInfo adventure_info(bool modded = false);
void set_online_save_protection(bool enabled);
enum class StoredSaveKind { Adventure, ControllerPak, ExperimentalPaks, CustomRecords };
struct StoredAdventure {
    int scope = 0; // 0 offline, 1 online, 2 modded, 3 recovery candidates
    StoredSaveKind kind = StoredSaveKind::Adventure;
    SaveInfo info;
    std::string label, preview, content_hash;
    unsigned copies = 1;
};
// Bounded read-only inventory; callers scan on a worker, never at frame rate.
std::vector<StoredAdventure> stored_adventures(std::size_t limit = 256, bool* truncated = nullptr);
bool export_stored_adventure(const std::filesystem::path& source, const std::filesystem::path& destination,
                             std::string& error);
bool export_stored_save(const std::filesystem::path& source, const std::filesystem::path& destination,
                        StoredSaveKind kind, std::string& error);
std::filesystem::path backup_directory();
std::vector<std::filesystem::path> adventure_backups(bool modded = false);
bool backup_adventure(std::filesystem::path& created, std::string& error, bool modded = false);
bool export_adventure(const std::filesystem::path& destination, std::string& error);
bool import_adventure(const std::filesystem::path& source, std::string& error, bool modded = false);
bool reset_adventure(std::string& error, bool modded = false);
bool load_adventure(codec::SaveImage& image, std::string& error, bool modded = false);
bool commit_adventure(const codec::SaveImage& image, std::string& error);
bool repair_adventure_checksums(bool& changed, std::filesystem::path& original_backup, std::string& error,
                                bool modded = false);
bool canonical_adventure_bytes(std::vector<std::uint8_t>& bytes, std::string& error);
SaveInfo previous_online_adventure_info(std::string_view mod_profile = {});
// Stages validated bytes without touching previous online progress. The host's
// first read_online_adventure during game activation commits this seed.
bool prepare_host_online_adventure(OnlineSaveSeedMode mode, std::vector<std::uint8_t>& bytes, std::string& error,
                                   std::string_view mod_profile = {});
bool install_synchronized_online_adventure(std::uint64_t match_id, std::span<const std::uint8_t> bytes,
                                           std::filesystem::path& installed_path, std::string& error);
bool bind_staged_host_online_adventure(std::uint64_t match_id, std::string& error);
void discard_staged_host_online_adventure();
bool read_online_adventure(bool host, std::uint64_t match_id, std::vector<std::uint8_t>& bytes,
                           std::filesystem::path& path, std::string& error);
std::filesystem::path online_adventure_subfolder(bool host, std::uint64_t match_id);
// Confirmed-only owned backend persistence. Never resolves a SP path.
bool commit_online_adventure(bool host, std::uint64_t match_id, std::span<const std::uint8_t> bytes,
                             std::string& error);
bool read_experimental_online_paks(bool host, std::uint64_t match_id, std::vector<std::uint8_t>& images,
                                   std::string& error);
bool commit_experimental_online_paks(bool host, std::uint64_t match_id, std::span<const std::uint8_t> images,
                                     std::string& error);

SaveInfo controller_pak_info(int channel);
std::vector<std::filesystem::path> controller_pak_backups(int channel);
bool backup_controller_pak(int channel, std::filesystem::path& created, std::string& error);
bool export_controller_pak(int channel, const std::filesystem::path& destination, std::string& error);
bool import_controller_pak(int channel, const std::filesystem::path& source, std::string& error);

// A DKR-R bundle contains only fixed, typed save-image records. It has no
// filenames or extraction paths, so importing cannot traverse outside the
// configured save directory. Adventure EEPROM and all present Controller Paks
// are validated before any live file is replaced.
bool export_bundle(const std::filesystem::path& destination, std::string& error, bool modded = false);
bool import_bundle(const std::filesystem::path& source, std::string& error, bool modded = false);

struct CloudSaveSlot {
    std::string_view key, label;
    std::size_t limit;
};
std::span<const CloudSaveSlot> cloud_save_slots();
bool read_cloud_save(std::string_view key, std::vector<std::uint8_t>& bytes, std::string& error);
bool replace_cloud_save(std::string_view key, const std::vector<std::uint8_t>& expected,
                        const std::vector<std::uint8_t>& replacement, std::string& error);

} // namespace dkr::runtime::saves
