#include "shared_saves.hpp"
#include "custom_records.hpp"
#include "mods/legacy_mod_format.hpp"
#include <future>
#include <nlohmann/json.hpp>
#include "save_manager.hpp"
#include "netplay/experimental_pak.hpp"
#include "dkr_save_codec.hpp"
#include "save_storage.hpp"

#include <algorithm>
#include <atomic>
#include <array>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <mutex>
#include <set>
#include <sstream>
#include <vector>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <Windows.h>
#endif

namespace {

constexpr std::size_t kAdventureSaveSize = 0x200U;
constexpr std::size_t kAdventureSlotSize = 0x28U;
constexpr std::size_t kAdventureConfigOffset = 0x78U;
constexpr std::size_t kFastestLapsOffset = 0x80U;
constexpr std::size_t kCourseTimesOffset = 0x140U;
constexpr std::size_t kControllerPakSize = 32U * 1024U;
constexpr std::size_t kPakDirectoryOffset = 256U;
constexpr std::size_t kPakDirectoryEntrySize = 64U;
constexpr std::size_t kPakMaximumFiles = 16U;
constexpr std::size_t kPakDataStart = 5U * 256U;
constexpr std::array<std::uint8_t, 8> kPakMagic{'D', 'K', 'R', 'M', 'P', 'K', '1', 0};
constexpr std::array<std::uint8_t, 16> kBundleMagic{'D', 'K', 'R', 'P', 'O', 'R', 'T', 'S',
                                                    'A', 'V', 'E', '1', 0,   0,   0,   0};
constexpr std::uint32_t kBundleVersion = 2U;
constexpr std::uint32_t kBundleRecordsKind = 3U;
constexpr std::uint32_t kBundleAdventureKind = 1U;
constexpr std::uint32_t kBundlePakKind = 2U;
constexpr std::size_t kMaximumBundleSize =
    1024U * 1024U + kAdventureSaveSize + dkr::runtime::saves::kControllerPakCount * (32U + kControllerPakSize);
std::filesystem::path g_config_directory;
std::vector<std::filesystem::path> g_recovery_roots;
std::mutex g_save_manager_mutex;
std::atomic<dkr::runtime::rom::Revision> g_personal_revision{dkr::runtime::rom::Revision::Unsupported};
std::vector<std::uint8_t> g_staged_host_online_save;
std::uint64_t g_staged_host_online_match_id = 0;
std::string g_host_online_mod_profile;
void ConfigureCloudProgressRoutes();
bool ValidModProfile(std::string_view profile) {
    return profile.empty() || (profile.size() == 64 && std::all_of(profile.begin(), profile.end(), [](char c) {
                                   return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
                               }));
}
std::filesystem::path HostOnlineSubfolder(std::string_view profile) {
    auto folder = std::filesystem::path("online") / "host";
    (void)profile; // Mod manifests identify simulation, never durable progress.
    return folder;
}

std::filesystem::path AdventurePath(bool modded = false) {
    return dkr::runtime::saves::personal_adventure_path(g_config_directory, modded, g_personal_revision.load());
}

std::string MatchIdText(std::uint64_t match_id) {
    std::ostringstream output;
    output << std::hex << std::setw(16) << std::setfill('0') << match_id;
    return output.str();
}

std::filesystem::path OnlineAdventureSubfolder(bool host, std::uint64_t match_id) {
    if (host)
        return HostOnlineSubfolder(g_host_online_mod_profile);
    return std::filesystem::path("online") / "sessions" / MatchIdText(match_id);
}

std::filesystem::path OnlineAdventurePath(bool host, std::uint64_t match_id) {
    return g_config_directory / "saves" / OnlineAdventureSubfolder(host, match_id) / "dkr.us.v77.bin";
}

std::filesystem::path ControllerPakPath(int channel,
                                        dkr::runtime::rom::Revision revision = g_personal_revision.load()) {
    const auto directory = dkr::runtime::saves::personal_controller_pak_directory(g_config_directory, revision);
    return directory / ("controller-pak-" + std::to_string(channel + 1) + ".mpk");
}

bool ValidChannel(int channel) {
    return channel >= 0 && channel < dkr::runtime::saves::kControllerPakCount;
}

std::uint32_t ReadLE32(const std::vector<std::uint8_t>& bytes, std::size_t offset) {
    return static_cast<std::uint32_t>(bytes[offset + 0U]) | (static_cast<std::uint32_t>(bytes[offset + 1U]) << 8U) |
           (static_cast<std::uint32_t>(bytes[offset + 2U]) << 16U) |
           (static_cast<std::uint32_t>(bytes[offset + 3U]) << 24U);
}

void AppendLE32(std::vector<std::uint8_t>& bytes, std::uint32_t value) {
    bytes.push_back(static_cast<std::uint8_t>(value));
    bytes.push_back(static_cast<std::uint8_t>(value >> 8U));
    bytes.push_back(static_cast<std::uint8_t>(value >> 16U));
    bytes.push_back(static_cast<std::uint8_t>(value >> 24U));
}

std::uint32_t ImageChecksum(const std::vector<std::uint8_t>& bytes, std::size_t clear_offset = SIZE_MAX) {
    std::uint32_t hash = 2166136261U;
    for (std::size_t index = 0; index < bytes.size(); ++index) {
        const std::uint8_t value = index >= clear_offset && index < clear_offset + 4U ? 0U : bytes[index];
        hash ^= value;
        hash *= 16777619U;
    }
    return hash;
}

bool ReadFileBounded(const std::filesystem::path& path, std::size_t maximum_size, std::vector<std::uint8_t>& bytes) {
    std::error_code error;
    const auto size = std::filesystem::file_size(path, error);
    if (error || size > maximum_size) {
        return false;
    }
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        return false;
    }
    bytes.assign(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
    return !input.bad() && bytes.size() == size;
}

bool ReadAdventure(const std::filesystem::path& path, std::vector<std::uint8_t>& bytes) {
    return ReadFileBounded(path, kAdventureSaveSize, bytes) && dkr::runtime::saves::codec::validate(bytes);
}

bool ValidControllerPak(const std::vector<std::uint8_t>& bytes) {
    if (bytes.size() != kControllerPakSize || !std::equal(kPakMagic.begin(), kPakMagic.end(), bytes.begin()) ||
        ReadLE32(bytes, 8U) != 1U || ReadLE32(bytes, 16U) != ImageChecksum(bytes, 16U)) {
        return false;
    }
    std::size_t total_reserved = 0U;
    for (std::size_t index = 0; index < kPakMaximumFiles; ++index) {
        const std::size_t entry = kPakDirectoryOffset + index * kPakDirectoryEntrySize;
        if (ReadLE32(bytes, entry) == 0U) {
            continue;
        }
        const std::size_t size = ReadLE32(bytes, entry + 12U);
        const std::size_t offset = ReadLE32(bytes, entry + 16U);
        const std::size_t reserved = (size + 255U) & ~255U;
        if (size == 0U || offset < kPakDataStart || offset > bytes.size() || size > bytes.size() - offset ||
            reserved > bytes.size() - kPakDataStart - total_reserved) {
            return false;
        }
        total_reserved += reserved;
    }
    return true;
}

bool ReadControllerPak(const std::filesystem::path& path, std::vector<std::uint8_t>& bytes) {
    return ReadFileBounded(path, kControllerPakSize, bytes) && ValidControllerPak(bytes);
}

bool ReadExperimentalOnlinePaks(const std::filesystem::path&, std::vector<std::uint8_t>&);
bool ReadCustomRecords(const std::filesystem::path& path, std::vector<std::uint8_t>& bytes) {
    return ReadFileBounded(path, 20 + 8192 * 76, bytes) && dkr::runtime::saves::records::valid(bytes);
}

bool ExportDestinationAllowed(const std::filesystem::path& path, std::string& error) {
    auto roots = g_recovery_roots;
    roots.push_back(g_config_directory);
    for (const auto& root : roots) {
        const auto relative = dkr::runtime::saves::storage::key(path)
                                  .lexically_relative(dkr::runtime::saves::storage::key(root))
                                  .generic_string();
        if (relative.starts_with("saves/") || relative.starts_with("controller-pak-") ||
            relative.starts_with("save-backups/") || relative.starts_with("save-history/") ||
            relative.starts_with("online/")) {
            error = "Export to a separate folder. Use an explicitly confirmed import to replace personal progress.";
            return false;
        }
    }
    return true;
}

std::string Timestamp() {
    const auto now = std::chrono::system_clock::now();
    const auto milliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()) % 1000;
    const std::time_t value = std::chrono::system_clock::to_time_t(now);
    std::tm local{};
#if defined(_WIN32)
    localtime_s(&local, &value);
#else
    localtime_r(&value, &local);
#endif
    std::ostringstream output;
    output << std::put_time(&local, "%Y%m%d-%H%M%S") << '-' << std::setw(3) << std::setfill('0')
           << milliseconds.count();
    return output.str();
}

using ImageValidator = bool (*)(const std::filesystem::path&, std::vector<std::uint8_t>&);

bool ReplaceFileAtomic(const std::filesystem::path& temporary, const std::filesystem::path& destination,
                       std::error_code& error) {
#if defined(_WIN32)
    if (MoveFileExW(temporary.c_str(), destination.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0) {
        error.clear();
        return true;
    }
    error = std::error_code(static_cast<int>(GetLastError()), std::system_category());
    return false;
#else
    std::filesystem::rename(temporary, destination, error);
    return !error;
#endif
}

bool WriteAtomic(const std::filesystem::path& destination, const std::vector<std::uint8_t>& bytes,
                 ImageValidator validator, std::string& error) {
    return dkr::runtime::saves::storage::write_atomic(destination, bytes, validator, error);
}

bool BackupUnlocked(std::filesystem::path& created, std::string& error, bool modded = false) {
    const auto source = AdventurePath(modded);
    const auto owner = dkr::runtime::saves::storage::acquire(source, error);
    if (!owner)
        return false;
    std::vector<std::uint8_t> bytes;
    if (!ReadAdventure(source, bytes)) {
        error = "No valid 512-byte Adventure save is available to back up.";
        return false;
    }
    std::error_code filesystem_error;
    const auto directory = g_config_directory / "save-backups" /
                           dkr::runtime::saves::personal_adventure_subfolder(modded, g_personal_revision.load());
    std::filesystem::create_directories(directory, filesystem_error);
    if (filesystem_error) {
        error = "Could not create the backup garage: " + filesystem_error.message();
        return false;
    }
    created = directory / ("adventure-" + Timestamp() + ".bin");
    return WriteAtomic(created, bytes, ReadAdventure, error);
}

bool BackupRawAdventureUnlocked(std::filesystem::path& created, std::string& error, bool modded = false) {
    const auto source = AdventurePath(modded);
    const auto owner = dkr::runtime::saves::storage::acquire(source, error);
    if (!owner)
        return false;
    std::vector<std::uint8_t> bytes;
    if (!ReadFileBounded(source, kAdventureSaveSize, bytes) || bytes.size() != kAdventureSaveSize) {
        error = "No 512-byte Adventure EEPROM is available to preserve.";
        return false;
    }
    std::error_code filesystem_error;
    const auto directory = g_config_directory / "save-backups" /
                           dkr::runtime::saves::personal_adventure_subfolder(modded, g_personal_revision.load());
    std::filesystem::create_directories(directory, filesystem_error);
    if (filesystem_error) {
        error = "Could not create the backup garage: " + filesystem_error.message();
        return false;
    }
    created = directory / ("adventure-before-checksum-repair-" + Timestamp() + ".bin");
    return WriteAtomic(created, bytes, nullptr, error);
}

bool BackupPakUnlocked(int channel, std::filesystem::path& created, std::string& error) {
    if (!ValidChannel(channel)) {
        error = "That Controller Pak channel is outside the supported range.";
        return false;
    }
    const auto source = ControllerPakPath(channel);
    const auto owner = dkr::runtime::saves::storage::acquire(source, error);
    if (!owner)
        return false;
    std::vector<std::uint8_t> bytes;
    if (!ReadControllerPak(source, bytes)) {
        error = "No valid Controller Pak image is available to back up.";
        return false;
    }
    std::error_code filesystem_error;
    const auto directory = g_config_directory / "save-backups";
    std::filesystem::create_directories(directory, filesystem_error);
    if (filesystem_error) {
        error = "Could not create the backup garage: " + filesystem_error.message();
        return false;
    }
    created = directory / ("controller-pak-" + std::to_string(channel + 1) + "-" + Timestamp() + ".mpk");
    return WriteAtomic(created, bytes, ReadControllerPak, error);
}

struct BundleEntry {
    std::uint32_t kind = 0;
    std::uint32_t channel = 0;
    std::vector<std::uint8_t> bytes;
};

bool DecodeBundle(const std::filesystem::path& path, std::vector<BundleEntry>& entries) {
    std::vector<std::uint8_t> bytes;
    if (!ReadFileBounded(path, kMaximumBundleSize, bytes) || bytes.size() < 24U ||
        !std::equal(kBundleMagic.begin(), kBundleMagic.end(), bytes.begin()) ||
        (ReadLE32(bytes, 16U) != 1U && ReadLE32(bytes, 16U) != kBundleVersion)) {
        return false;
    }
    const std::uint32_t count = ReadLE32(bytes, 20U);
    if (count == 0U || count > 2U + static_cast<std::uint32_t>(dkr::runtime::saves::kControllerPakCount)) {
        return false;
    }
    std::array<bool, 2U + dkr::runtime::saves::kControllerPakCount> seen{};
    std::size_t cursor = 24U;
    entries.clear();
    for (std::uint32_t index = 0; index < count; ++index) {
        if (cursor > bytes.size() || bytes.size() - cursor < 16U) {
            return false;
        }
        BundleEntry entry{};
        entry.kind = ReadLE32(bytes, cursor + 0U);
        entry.channel = ReadLE32(bytes, cursor + 4U);
        const std::uint32_t size = ReadLE32(bytes, cursor + 8U);
        const std::uint32_t checksum = ReadLE32(bytes, cursor + 12U);
        cursor += 16U;
        if (size > bytes.size() - cursor) {
            return false;
        }
        entry.bytes.assign(bytes.begin() + cursor, bytes.begin() + cursor + size);
        cursor += size;
        std::size_t seen_index = 0U;
        if (entry.kind == kBundleAdventureKind) {
            if (entry.channel != 0U || size != kAdventureSaveSize ||
                !dkr::runtime::saves::codec::validate(entry.bytes)) {
                return false;
            }
        } else if (entry.kind == kBundlePakKind) {
            if (entry.channel >= dkr::runtime::saves::kControllerPakCount || size != kControllerPakSize ||
                !ValidControllerPak(entry.bytes)) {
                return false;
            }
            seen_index = 1U + entry.channel;
        } else if (entry.kind == kBundleRecordsKind) {
            if (ReadLE32(bytes, 16U) < 2 || entry.channel || !dkr::runtime::saves::records::valid(entry.bytes))
                return false;
            seen_index = 5;
        } else {
            return false;
        }
        if (seen[seen_index] || checksum != ImageChecksum(entry.bytes)) {
            return false;
        }
        seen[seen_index] = true;
        entries.push_back(std::move(entry));
    }
    return cursor == bytes.size();
}

bool ReadBundle(const std::filesystem::path& path, std::vector<std::uint8_t>& bytes) {
    std::vector<BundleEntry> entries;
    if (!DecodeBundle(path, entries)) {
        return false;
    }
    return ReadFileBounded(path, kMaximumBundleSize, bytes);
}

} // namespace

void dkr::runtime::saves::configure(const std::filesystem::path& config_directory) {
    std::scoped_lock lock(g_save_manager_mutex);
    g_config_directory = config_directory;
    g_recovery_roots.clear();
    g_staged_host_online_save.clear();
    g_staged_host_online_match_id = 0;
    g_host_online_mod_profile.clear();
    ConfigureCloudProgressRoutes();
}

void dkr::runtime::saves::configure_recovery_locations(std::vector<std::filesystem::path> roots) {
    std::scoped_lock lock(g_save_manager_mutex);
    g_recovery_roots = std::move(roots);
}

void dkr::runtime::saves::set_online_save_protection(bool enabled) {
    std::scoped_lock lock(g_save_manager_mutex);
    storage::protect_offline(g_config_directory, enabled);
}

std::vector<dkr::runtime::saves::StoredAdventure> dkr::runtime::saves::stored_adventures(std::size_t limit,
                                                                                         bool* truncated) {
    limit = std::clamp<std::size_t>(limit, 256, 50000);
    if (truncated)
        *truncated = false;
    std::filesystem::path root;
    std::vector<std::filesystem::path> roots;
    {
        std::scoped_lock lock(g_save_manager_mutex);
        root = g_config_directory;
        roots = g_recovery_roots;
    }
    root = storage::absolute(root);
    // Candidates are compared canonically below, so the active root must be
    // too or a root behind a symlink is mislabelled as another profile.
    std::error_code canonical_error;
    if (auto canonical = std::filesystem::weakly_canonical(root, canonical_error); !canonical_error)
        root = canonical;
    roots.insert(roots.begin(), root);
    std::vector<StoredAdventure> result;
    std::set<std::filesystem::path> seen, seen_roots;
    auto admit = [&](const std::filesystem::path& path, int scope, std::string label, StoredSaveKind kind) {
        std::error_code ec;
        std::string checked;
        // This guard only inspects metadata. It neither creates a lease nor writes.
        if (!storage::writable_path(path.parent_path() / ".inventory-check", checked) ||
            !std::filesystem::is_regular_file(path, ec) || std::filesystem::is_symlink(path, ec) ||
            !seen.insert(storage::key(path)).second || result.size() >= limit)
            return;
#if defined(_WIN32)
        const auto attributes = GetFileAttributesW(path.c_str());
        if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT))
            return;
#endif
        StoredAdventure item;
        item.scope = scope;
        item.kind = kind;
        item.label = std::move(label);
        item.info.path = path;
        item.info.exists = true;
        item.info.size = std::filesystem::file_size(path, ec);
        std::vector<std::uint8_t> bytes;
        if (item.info.size <= 1024 * 1024)
            ReadFileBounded(path, 1024 * 1024, bytes);
        if (dkr::runtime::saves::records::valid(bytes))
            kind = item.kind = StoredSaveKind::CustomRecords;
        if (kind == StoredSaveKind::Adventure && item.info.size == 32768)
            kind = item.kind = StoredSaveKind::ControllerPak;
        item.info.valid = !ec && (kind == StoredSaveKind::Adventure       ? ReadAdventure(path, bytes)
                                  : kind == StoredSaveKind::ControllerPak ? ReadControllerPak(path, bytes)
                                  : kind == StoredSaveKind::CustomRecords ? ReadCustomRecords(path, bytes)
                                                                          : ReadExperimentalOnlinePaks(path, bytes));
        item.content_hash = bytes.empty() ? path.generic_string() : dkr::mods::sha256(bytes);
        if (item.info.valid && kind == StoredSaveKind::Adventure) {
            codec::SaveImage image;
            if (codec::decode(bytes, image))
                for (std::size_t slot = 0; slot < image.slots.size(); ++slot) {
                    if (!item.preview.empty())
                        item.preview += " | ";
                    const auto& saved = image.slots[slot];
                    item.preview += "Slot " + std::to_string(slot + 1) + ": " +
                                    (saved.name.empty() ? "Empty" : saved.name) + " (" +
                                    std::to_string(saved.balloons[0]) + " balloons)";
                }
        } else if (item.info.valid && kind == StoredSaveKind::CustomRecords)
            item.preview = "Custom-course records. Included in personal save bundles; kept outside the retail EEPROM.";
        else if (item.info.valid)
            item.preview =
                kind == StoredSaveKind::ControllerPak
                    ? "Validated Controller Pak. Export a copy before any manual import."
                    : "Validated four-port experimental online Pak image. Export only; not an offline single-Pak image.";
        else
            item.preview = "Invalid or incomplete image - original retained; do not overwrite it.";
        result.push_back(std::move(item));
    };
    std::size_t visited = 0;
    for (auto candidate : roots) {
        std::error_code root_error;
        candidate = std::filesystem::weakly_canonical(candidate, root_error);
        if (root_error || !seen_roots.insert(storage::key(candidate)).second)
            continue;
        const bool active = storage::key(candidate) == storage::key(root);
        const std::string prefix = active ? "" : "Other profile/portable location: ";
        admit(personal_adventure_path(candidate, false), active ? 0 : 3, prefix + "Vanilla Adventure",
              StoredSaveKind::Adventure);
        admit(personal_adventure_path(candidate, true), active ? 2 : 3, prefix + "Modded Adventure",
              StoredSaveKind::Adventure);
        for (int channel = 0; channel < kControllerPakCount; ++channel) {
            const auto pak = candidate / ("controller-pak-" + std::to_string(channel + 1) + ".mpk");
            admit(pak, active ? 0 : 3, prefix + "Offline Controller Pak " + std::to_string(channel + 1),
                  StoredSaveKind::ControllerPak);
            admit(std::filesystem::path(pak.native() + std::filesystem::path(".bak").native()), 3,
                  prefix + "Controller Pak backup " + std::to_string(channel + 1), StoredSaveKind::ControllerPak);
        }
        // The final location covers the previous relative-CWD experimental Pak bug.
        for (const auto& directory :
             {candidate / "saves", candidate / "save-backups", candidate / "online", candidate / "save-history",
              candidate / "save-migration-v1/images", candidate / "save-recovery", candidate / "save-transactions"}) {
            std::string checked;
            if (!storage::writable_path(directory / ".inventory-check", checked))
                continue;
            std::error_code ec;
            for (std::filesystem::recursive_directory_iterator
                     it(directory, std::filesystem::directory_options::skip_permission_denied, ec),
                 end;
                 !ec && it != end && visited++ < limit * 32 && result.size() < limit; it.increment(ec)) {
                if (it->is_symlink(ec)) {
                    it.disable_recursion_pending();
                    continue;
                }
#if defined(_WIN32)
                const auto attributes = GetFileAttributesW(it->path().c_str());
                if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
                    it.disable_recursion_pending();
                    continue;
                }
#endif
                if (!it->is_regular_file(ec))
                    continue;
                const auto relative = it->path().lexically_relative(candidate).generic_string();
                const auto name = it->path().filename().string();
                if (name.ends_with(".lock"))
                    continue;
                const bool primary = name == "custom-records-v1.bin" || name == "dkr.us.v77.bin" ||
                                     name == "experimental-controller-paks.bin" ||
                                     (name.starts_with("controller-pak-") && name.ends_with(".mpk"));
                const bool recovery =
                    name.starts_with("dkr.us.v77.bin.") || name.starts_with("experimental-controller-paks.bin.") ||
                    (name.starts_with("controller-pak-") && name.find(".mpk.") != std::string::npos) ||
                    relative.starts_with("save-backups/") || relative.find("save-history/") != std::string::npos;
                const bool preserved =
                    (relative.starts_with("save-migration-v1/images/") || relative.starts_with("save-recovery/")) &&
                    name.ends_with(".bin");
                const bool transaction = relative.starts_with("save-transactions/") && name.ends_with(".original");
                if (!primary && !recovery && !preserved && !transaction)
                    continue;
                const int scope = !recovery && active && relative.starts_with("saves/online/") ? 1 : 3;
                const auto kind =
                    relative.find("custom-records-v1.bin") != std::string::npos ? StoredSaveKind::CustomRecords
                    : relative.find("experimental-controller-paks.bin") != std::string::npos
                        ? StoredSaveKind::ExperimentalPaks
                    : relative.find("controller-pak-") != std::string::npos ? StoredSaveKind::ControllerPak
                                                                            : StoredSaveKind::Adventure;
                admit(it->path(), scope, prefix + relative, kind);
            }
        }
    }
    if (truncated)
        *truncated = result.size() >= limit || visited >= limit * 32;
    return result;
}

bool dkr::runtime::saves::export_stored_adventure(const std::filesystem::path& source,
                                                  const std::filesystem::path& destination, std::string& error) {
    return export_stored_save(source, destination, StoredSaveKind::Adventure, error);
}

bool dkr::runtime::saves::export_stored_save(const std::filesystem::path& source,
                                             const std::filesystem::path& destination, StoredSaveKind kind,
                                             std::string& error) {
    std::scoped_lock lock(g_save_manager_mutex);
    if (!ExportDestinationAllowed(destination, error))
        return false;
    std::vector<std::uint8_t> bytes;
    const auto validator = kind == StoredSaveKind::Adventure       ? ReadAdventure
                           : kind == StoredSaveKind::ControllerPak ? ReadControllerPak
                           : kind == StoredSaveKind::CustomRecords ? ReadCustomRecords
                                                                   : ReadExperimentalOnlinePaks;
    if (!validator(source, bytes)) {
        error = "This stored save is not checksum-valid; nothing was exported.";
        return false;
    }
    return WriteAtomic(destination, bytes, validator, error);
}

bool dkr::runtime::saves::select_personal_adventure(rom::Revision revision) {
    if (!rom::is_regional(revision)) {
        revision = rom::Revision::Unsupported;
    }
    std::scoped_lock lock(g_save_manager_mutex);
    return g_personal_revision.exchange(revision) != revision;
}

dkr::runtime::rom::Revision dkr::runtime::saves::personal_adventure_revision() {
    return g_personal_revision.load();
}

dkr::runtime::saves::SaveInfo dkr::runtime::saves::adventure_info(bool modded) {
    std::scoped_lock lock(g_save_manager_mutex);
    SaveInfo info{};
    info.path = AdventurePath(modded);
    std::error_code error;
    info.exists = std::filesystem::exists(info.path, error);
    if (info.exists && !error) {
        info.size = std::filesystem::file_size(info.path, error);
        std::vector<std::uint8_t> bytes;
        info.valid = !error && ReadAdventure(info.path, bytes);
    }
    return info;
}

std::filesystem::path dkr::runtime::saves::backup_directory() {
    std::scoped_lock lock(g_save_manager_mutex);
    return g_config_directory / "save-backups";
}

std::vector<std::filesystem::path> dkr::runtime::saves::adventure_backups(bool modded) {
    std::scoped_lock lock(g_save_manager_mutex);
    std::vector<std::filesystem::path> result;
    std::error_code error;
    const auto directory =
        g_config_directory / "save-backups" / personal_adventure_subfolder(modded, g_personal_revision.load());
    if (!std::filesystem::is_directory(directory, error)) {
        return result;
    }
    for (const auto& entry : std::filesystem::directory_iterator(
             directory, std::filesystem::directory_options::skip_permission_denied, error)) {
        if (entry.is_regular_file(error) && entry.path().filename().string().rfind("adventure-", 0) == 0 &&
            entry.path().extension() == ".bin") {
            std::vector<std::uint8_t> bytes;
            if (ReadAdventure(entry.path(), bytes)) {
                result.push_back(entry.path());
            }
        }
        error.clear();
    }
    std::sort(result.begin(), result.end(), std::greater<>());
    return result;
}

bool dkr::runtime::saves::backup_adventure(std::filesystem::path& created, std::string& error, bool modded) {
    std::scoped_lock lock(g_save_manager_mutex);
    return BackupUnlocked(created, error, modded);
}

bool dkr::runtime::saves::export_adventure(const std::filesystem::path& destination, std::string& error) {
    std::filesystem::path source;
    {
        std::scoped_lock lock(g_save_manager_mutex);
        source = AdventurePath();
    }
    return export_stored_adventure(source, destination, error);
}

bool dkr::runtime::saves::import_adventure(const std::filesystem::path& source, std::string& error, bool modded) {
    std::scoped_lock lock(g_save_manager_mutex);
    const auto owner = storage::acquire(AdventurePath(modded), error);
    if (!owner)
        return false;
    std::vector<std::uint8_t> bytes;
    if (!ReadAdventure(source, bytes)) {
        error = "This save needs repair. Use Backups & Recovery to preserve and repair a copy first.";
        return false;
    }
    std::error_code equivalent_error;
    if (std::filesystem::exists(AdventurePath(modded), equivalent_error)) {
        std::filesystem::path backup;
        std::vector<std::uint8_t> current;
        const bool current_valid = ReadAdventure(AdventurePath(modded), current);
        if (current_valid && !BackupUnlocked(backup, error, modded)) {
            return false;
        }
        if (!current_valid && !BackupRawAdventureUnlocked(backup, error, modded)) {
            return false;
        }
    }
    return WriteAtomic(AdventurePath(modded), bytes, ReadAdventure, error);
}

bool dkr::runtime::saves::reset_adventure(std::string& error, bool modded) {
    std::scoped_lock lock(g_save_manager_mutex);
    const auto owner = storage::acquire(AdventurePath(modded), error);
    if (!owner)
        return false;
    std::error_code exists_error;
    if (std::filesystem::exists(AdventurePath(modded), exists_error)) {
        std::filesystem::path backup;
        if (!BackupUnlocked(backup, error, modded)) {
            return false;
        }
    }
    return WriteAtomic(AdventurePath(modded), codec::blank_bytes(), ReadAdventure, error);
}

bool dkr::runtime::saves::load_adventure(codec::SaveImage& image, std::string& error, bool modded) {
    std::scoped_lock lock(g_save_manager_mutex);
    std::vector<std::uint8_t> bytes;
    if (!ReadAdventure(AdventurePath(modded), bytes)) {
        error = "No checksum-valid Adventure EEPROM is available to edit.";
        return false;
    }
    return codec::decode(bytes, image, &error);
}

bool dkr::runtime::saves::commit_adventure(const codec::SaveImage& image, std::string& error) {
    std::scoped_lock lock(g_save_manager_mutex);
    const auto owner = storage::acquire(AdventurePath(), error);
    if (!owner)
        return false;
    if (!codec::validate_editable_ranges(image, &error)) {
        error = "The edited Adventure save is outside DKR's retail limits: " + error;
        return false;
    }
    const std::vector<std::uint8_t> bytes = codec::encode(image);
    if (!codec::validate(bytes, &error)) {
        error = "The edited Adventure save could not be encoded safely: " + error;
        return false;
    }
    std::error_code exists_error;
    if (std::filesystem::exists(AdventurePath(), exists_error)) {
        std::filesystem::path backup;
        if (!BackupUnlocked(backup, error)) {
            return false;
        }
    }
    return WriteAtomic(AdventurePath(), bytes, ReadAdventure, error);
}

bool dkr::runtime::saves::repair_adventure_checksums(bool& changed, std::filesystem::path& original_backup,
                                                     std::string& error, bool modded) {
    std::scoped_lock lock(g_save_manager_mutex);
    changed = false;
    original_backup.clear();
    const auto owner = storage::acquire(AdventurePath(modded), error);
    if (!owner)
        return false;

    std::vector<std::uint8_t> original;
    if (!ReadFileBounded(AdventurePath(modded), kAdventureSaveSize, original) ||
        original.size() != kAdventureSaveSize) {
        error = "No 512-byte Adventure EEPROM is available to repair.";
        return false;
    }
    if (codec::validate(original)) {
        error.clear();
        return true;
    }

    std::vector<std::uint8_t> repaired;
    if (!codec::repair_checksums(original, repaired, &error)) {
        return false;
    }
    if (repaired == original) {
        error = "The EEPROM remains invalid even though no checksum byte changed.";
        return false;
    }

    // Repair is intentionally permitted to alter only checksum bytes:
    // two bytes at each populated adventure slot, the config checksum byte,
    // and two bytes at each T.T. record block. This check is independent of
    // the codec implementation and prevents an accidental payload rewrite.
    const auto checksum_byte = [](std::size_t index) {
        if (index == kAdventureConfigOffset)
            return true;
        for (std::size_t slot = 0; slot < codec::kAdventureSlotCount; ++slot) {
            const std::size_t offset = slot * kAdventureSlotSize;
            if (index == offset || index == offset + 1U)
                return true;
        }
        return index == kFastestLapsOffset || index == kFastestLapsOffset + 1U || index == kCourseTimesOffset ||
               index == kCourseTimesOffset + 1U;
    };
    for (std::size_t index = 0; index < original.size(); ++index) {
        if (original[index] != repaired[index] && !checksum_byte(index)) {
            error = "Checksum repair attempted to alter Adventure progress data.";
            return false;
        }
    }

    if (!BackupRawAdventureUnlocked(original_backup, error, modded)) {
        return false;
    }
    if (!WriteAtomic(AdventurePath(modded), repaired, ReadAdventure, error)) {
        return false;
    }
    changed = true;
    error.clear();
    return true;
}

bool dkr::runtime::saves::canonical_adventure_bytes(std::vector<std::uint8_t>& bytes, std::string& error) {
    std::scoped_lock lock(g_save_manager_mutex);
    std::vector<std::uint8_t> stored;
    if (!ReadFileBounded(AdventurePath(), kAdventureSaveSize, stored) || stored.size() != kAdventureSaveSize) {
        error = "No 512-byte Adventure EEPROM is available.";
        bytes.clear();
        return false;
    }
    return codec::canonical_bytes(stored, bytes, &error);
}

dkr::runtime::saves::SaveInfo dkr::runtime::saves::previous_online_adventure_info(std::string_view profile) {
    std::scoped_lock lock(g_save_manager_mutex);
    SaveInfo info{};
    if (!ValidModProfile(profile))
        return info;
    info.path = g_config_directory / "saves" / HostOnlineSubfolder(profile) / "dkr.us.v77.bin";
    std::error_code filesystem_error;
    info.exists = std::filesystem::exists(info.path, filesystem_error);
    if (info.exists && !filesystem_error) {
        info.size = std::filesystem::file_size(info.path, filesystem_error);
        std::vector<std::uint8_t> bytes;
        info.valid = !filesystem_error && ReadAdventure(info.path, bytes);
    }
    return info;
}

bool dkr::runtime::saves::prepare_host_online_adventure(OnlineSaveSeedMode mode, std::vector<std::uint8_t>& bytes,
                                                        std::string& error, std::string_view profile) {
    std::scoped_lock lock(g_save_manager_mutex);
    bytes.clear();
    if (!ValidModProfile(profile)) {
        error = "The online mod save profile is invalid. No save was changed.";
        return false;
    }
    if (mode != OnlineSaveSeedMode::CopySinglePlayer && mode != OnlineSaveSeedMode::Fresh &&
        mode != OnlineSaveSeedMode::ContinuePreviousSession) {
        error = "Invalid online save choice. No save was changed.";
        return false;
    }
    const std::filesystem::path destination =
        g_config_directory / "saves" / HostOnlineSubfolder(profile) / "dkr.us.v77.bin";

    if (mode == OnlineSaveSeedMode::Fresh) {
        bytes = codec::blank_bytes();
    } else {
        const auto source = mode == OnlineSaveSeedMode::CopySinglePlayer ? AdventurePath() : destination;
        std::vector<std::uint8_t> stored;
        if (ReadAdventure(source, stored))
            bytes = std::move(stored);
        else {
            std::error_code ec;
            const bool exists = std::filesystem::exists(source, ec);
            if (mode != OnlineSaveSeedMode::ContinuePreviousSession || exists || ec) {
                error =
                    "That Adventure is missing or needs recovery. Choose a working save in Save Manager, copy your personal save, or start fresh.";
                return false;
            }
            // First lobby only: seed from personal progress when available.
            // Once a host Adventure exists, continuing never re-copies it.
            if (ReadAdventure(AdventurePath(), stored))
                bytes = std::move(stored);
            else {
                std::error_code personal_error;
                if (std::filesystem::exists(AdventurePath(), personal_error) || personal_error) {
                    error =
                        "Your personal Adventure needs recovery. Choose Start Fresh explicitly or repair it in Save Manager.";
                    return false;
                }
                bytes = codec::blank_bytes();
            }
        }
    }

    // Creating a lobby is not a commit point: registration/approval may fail.
    // Keep the validated seed in memory until actual host game-save activation.
    g_staged_host_online_save = bytes;
    g_staged_host_online_match_id = 0;
    g_host_online_mod_profile = profile;
    error.clear();
    return true;
}

bool dkr::runtime::saves::bind_staged_host_online_adventure(std::uint64_t match_id, std::string& error) {
    std::scoped_lock lock(g_save_manager_mutex);
    if (!match_id || g_staged_host_online_save.empty() ||
        (g_staged_host_online_match_id && g_staged_host_online_match_id != match_id)) {
        error = "The staged host save does not belong to this lobby.";
        return false;
    }
    g_staged_host_online_match_id = match_id;
    error.clear();
    return true;
}
void dkr::runtime::saves::discard_staged_host_online_adventure() {
    std::scoped_lock lock(g_save_manager_mutex);
    g_staged_host_online_save.clear();
    g_staged_host_online_match_id = 0;
}

bool dkr::runtime::saves::install_synchronized_online_adventure(std::uint64_t match_id,
                                                                std::span<const std::uint8_t> bytes,
                                                                std::filesystem::path& installed_path,
                                                                std::string& error) {
    std::scoped_lock lock(g_save_manager_mutex);
    installed_path.clear();
    if (match_id == 0U) {
        error = "The online session has no authenticated match identity.";
        return false;
    }
    if (bytes.size() != kAdventureSaveSize || !codec::validate(bytes, &error)) {
        error = "The host supplied an invalid Adventure EEPROM: " + error;
        return false;
    }

    const std::vector<std::uint8_t> synchronized(bytes.begin(), bytes.end());
    installed_path = OnlineAdventurePath(false, match_id);
    if (!WriteAtomic(installed_path, synchronized, ReadAdventure, error)) {
        installed_path.clear();
        return false;
    }
    std::vector<std::uint8_t> verified;
    if (!ReadAdventure(installed_path, verified) || verified != synchronized) {
        error = "The synchronized online save did not pass its read-back verification.";
        installed_path.clear();
        return false;
    }
    error.clear();
    return true;
}

bool dkr::runtime::saves::read_online_adventure(bool host, std::uint64_t match_id, std::vector<std::uint8_t>& bytes,
                                                std::filesystem::path& path, std::string& error) {
    std::scoped_lock lock(g_save_manager_mutex);
    bytes.clear();
    path = OnlineAdventurePath(host, match_id);
    if (host && !g_staged_host_online_save.empty()) {
        if (g_staged_host_online_match_id && g_staged_host_online_match_id != match_id) {
            error = "The staged online save belongs to a different lobby.";
            return false;
        }
        std::vector<std::uint8_t> previous;
        const bool had_previous = ReadAdventure(path, previous);
        if (had_previous && previous != g_staged_host_online_save &&
            !WriteAtomic(path.string() + ".previous-session", previous, ReadAdventure, error)) {
            error = "The previous online session could not be preserved: " + error;
            return false;
        }
        if ((!had_previous || previous != g_staged_host_online_save) &&
            !WriteAtomic(path, g_staged_host_online_save, ReadAdventure, error))
            return false;
        std::vector<std::uint8_t> verified;
        if (!ReadAdventure(path, verified) || verified != g_staged_host_online_save) {
            error = "The staged host save did not pass activation read-back verification.";
            return false;
        }
        g_staged_host_online_save.clear();
        g_staged_host_online_match_id = 0;
    }
    if ((!host && match_id == 0U) || !ReadAdventure(path, bytes)) {
        error = "The expected checksum-valid online Adventure save is unavailable.";
        bytes.clear();
        return false;
    }
    error.clear();
    return true;
}

std::filesystem::path dkr::runtime::saves::online_adventure_subfolder(bool host, std::uint64_t match_id) {
    std::scoped_lock lock(g_save_manager_mutex);
    return OnlineAdventureSubfolder(host, match_id);
}
namespace {
bool ReadExperimentalOnlinePaks(const std::filesystem::path& path, std::vector<std::uint8_t>& bytes) {
    using dkr::runtime::netplay::experimental::Paks;
    if (!ReadFileBounded(path, Paks::kImagesBytes, bytes) || bytes.size() != Paks::kImagesBytes)
        return false;
    Paks owner;
    return owner.start(1, 15, bytes);
}
} // namespace
bool dkr::runtime::saves::read_experimental_online_paks(bool host, std::uint64_t match_id,
                                                        std::vector<std::uint8_t>& images, std::string& error) {
    std::scoped_lock lock(g_save_manager_mutex);
    using netplay::experimental::Paks;
    if (!match_id) {
        error = "Online MemPak storage requires an authenticated match.";
        return false;
    }
    const auto path =
        g_config_directory / "saves" / OnlineAdventureSubfolder(host, match_id) / "experimental-controller-paks.bin";
    std::error_code ec;
    const bool exists = std::filesystem::exists(path, ec);
    if (ec) {
        error = "Cannot inspect online MemPak storage: " + ec.message();
        return false;
    }
    if (!exists) {
        images = Paks::blank_images();
        error.clear();
        return true;
    }
    if (!ReadExperimentalOnlinePaks(path, images)) {
        error = "The online MemPak image is invalid; it has been left untouched.";
        return false;
    }
    error.clear();
    return true;
}
bool dkr::runtime::saves::commit_experimental_online_paks(bool host, std::uint64_t match_id,
                                                          std::span<const std::uint8_t> images, std::string& error) {
    std::scoped_lock lock(g_save_manager_mutex);
    using netplay::experimental::Paks;
    Paks owner;
    if (!match_id || !owner.start(1, 15, images)) {
        error = "Invalid confirmed online MemPak image; no file was changed.";
        return false;
    }
    return storage::write_progress(g_config_directory / "saves" / OnlineAdventureSubfolder(host, match_id) /
                                       "experimental-controller-paks.bin",
                                   {images.begin(), images.end()}, ReadExperimentalOnlinePaks, error);
}
bool dkr::runtime::saves::commit_online_adventure(bool host, std::uint64_t match_id,
                                                  std::span<const std::uint8_t> bytes, std::string& error) {
    std::scoped_lock lock(g_save_manager_mutex);
    if (!match_id || bytes.size() != kAdventureSaveSize || !codec::validate(bytes, &error)) {
        error = "The confirmed online EEPROM cannot be persisted: " + error;
        return false;
    }
    return storage::write_progress(OnlineAdventurePath(host, match_id), {bytes.begin(), bytes.end()}, ReadAdventure,
                                   error);
}

dkr::runtime::saves::SaveInfo dkr::runtime::saves::controller_pak_info(int channel) {
    std::scoped_lock lock(g_save_manager_mutex);
    SaveInfo info{};
    if (!ValidChannel(channel)) {
        return info;
    }
    info.path = ControllerPakPath(channel);
    std::error_code filesystem_error;
    info.exists = std::filesystem::exists(info.path, filesystem_error);
    if (info.exists && !filesystem_error) {
        info.size = std::filesystem::file_size(info.path, filesystem_error);
        std::vector<std::uint8_t> bytes;
        info.valid = !filesystem_error && ReadControllerPak(info.path, bytes);
    }
    return info;
}

std::vector<std::filesystem::path> dkr::runtime::saves::controller_pak_backups(int channel) {
    std::scoped_lock lock(g_save_manager_mutex);
    std::vector<std::filesystem::path> result;
    if (!ValidChannel(channel)) {
        return result;
    }
    std::error_code error;
    const auto directory = g_config_directory / "save-backups";
    if (!std::filesystem::is_directory(directory, error)) {
        return result;
    }
    const std::string prefix = "controller-pak-" + std::to_string(channel + 1) + "-";
    for (const auto& entry : std::filesystem::directory_iterator(
             directory, std::filesystem::directory_options::skip_permission_denied, error)) {
        if (entry.is_regular_file(error) && entry.path().filename().string().rfind(prefix, 0) == 0 &&
            entry.path().extension() == ".mpk") {
            std::vector<std::uint8_t> bytes;
            if (ReadControllerPak(entry.path(), bytes)) {
                result.push_back(entry.path());
            }
        }
        error.clear();
    }
    std::sort(result.begin(), result.end(), std::greater<>());
    return result;
}

bool dkr::runtime::saves::backup_controller_pak(int channel, std::filesystem::path& created, std::string& error) {
    std::scoped_lock lock(g_save_manager_mutex);
    return BackupPakUnlocked(channel, created, error);
}

bool dkr::runtime::saves::export_controller_pak(int channel, const std::filesystem::path& destination,
                                                std::string& error) {
    std::scoped_lock lock(g_save_manager_mutex);
    if (!ExportDestinationAllowed(destination, error))
        return false;
    if (!ValidChannel(channel)) {
        error = "That Controller Pak channel is outside the supported range.";
        return false;
    }
    std::vector<std::uint8_t> bytes;
    if (!ReadControllerPak(ControllerPakPath(channel), bytes)) {
        error = "No valid Controller Pak image is available to export.";
        return false;
    }
    return WriteAtomic(destination, bytes, ReadControllerPak, error);
}

bool dkr::runtime::saves::import_controller_pak(int channel, const std::filesystem::path& source, std::string& error) {
    std::scoped_lock lock(g_save_manager_mutex);
    if (!ValidChannel(channel)) {
        error = "Invalid Controller Pak port.";
        return false;
    }
    const auto owner = storage::acquire(ControllerPakPath(channel), error);
    if (!owner)
        return false;
    if (!ValidChannel(channel)) {
        error = "That Controller Pak channel is outside the supported range.";
        return false;
    }
    std::vector<std::uint8_t> bytes;
    if (!ReadControllerPak(source, bytes)) {
        error = "That file is not a valid DKR-R Controller Pak image.";
        return false;
    }
    std::error_code exists_error;
    if (std::filesystem::exists(ControllerPakPath(channel), exists_error)) {
        std::filesystem::path backup;
        std::vector<std::uint8_t> previous;
        if (ReadControllerPak(ControllerPakPath(channel), previous) && !BackupPakUnlocked(channel, backup, error)) {
            return false;
        }
    }
    return WriteAtomic(ControllerPakPath(channel), bytes, ReadControllerPak, error);
}

bool dkr::runtime::saves::export_bundle(const std::filesystem::path& destination, std::string& error, bool modded) {
    std::scoped_lock lock(g_save_manager_mutex);
    if (!ExportDestinationAllowed(destination, error))
        return false;
    std::vector<BundleEntry> entries;
    std::vector<std::uint8_t> image;
    if (ReadAdventure(AdventurePath(modded), image)) {
        entries.push_back({kBundleAdventureKind, 0U, image});
    }
    for (int channel = 0; channel < kControllerPakCount; ++channel) {
        image.clear();
        if (ReadControllerPak(ControllerPakPath(channel), image)) {
            entries.push_back({kBundlePakKind, static_cast<std::uint32_t>(channel), image});
        }
    }
    const auto custom = g_config_directory / "saves/custom-records-v1.bin";
    if (std::filesystem::exists(custom)) {
        if (!ReadCustomRecords(custom, image)) {
            error = "Custom records need recovery. Export their original image before transferring your save.";
            return false;
        }
        entries.push_back({kBundleRecordsKind, 0U, image});
    }
    if (entries.empty()) {
        error = "No valid Adventure save or Controller Pak is available to export.";
        return false;
    }
    std::vector<std::uint8_t> bundle(kBundleMagic.begin(), kBundleMagic.end());
    AppendLE32(bundle, kBundleVersion);
    AppendLE32(bundle, static_cast<std::uint32_t>(entries.size()));
    for (const BundleEntry& entry : entries) {
        AppendLE32(bundle, entry.kind);
        AppendLE32(bundle, entry.channel);
        AppendLE32(bundle, static_cast<std::uint32_t>(entry.bytes.size()));
        AppendLE32(bundle, ImageChecksum(entry.bytes));
        bundle.insert(bundle.end(), entry.bytes.begin(), entry.bytes.end());
    }
    return WriteAtomic(destination, bundle, ReadBundle, error);
}

bool dkr::runtime::saves::import_bundle(const std::filesystem::path& source, std::string& error, bool modded) {
    return shared::apply_bundle(source, error, modded);
}

namespace {
using dkr::runtime::saves::CloudSaveSlot;
using dkr::runtime::saves::storage::Validator;
constexpr std::size_t kCloudRecordLimit = 20 + 8192 * 76;
constexpr std::array<CloudSaveSlot, 10> kCloudSaveSlots{{
    {"offline-adventure", "Vanilla Adventure", 512},
    {"modded-adventure", "Modded Adventure", 512},
    {"offline-pak-1", "Controller Pak 1", kControllerPakSize},
    {"offline-pak-2", "Controller Pak 2", kControllerPakSize},
    {"offline-pak-3", "Controller Pak 3", kControllerPakSize},
    {"offline-pak-4", "Controller Pak 4", kControllerPakSize},
    {"modded-records", "Modded course records", kCloudRecordLimit},
    {"online-adventure", "Hosted Online Adventure", 512},
    {"online-records", "Hosted Online course records", kCloudRecordLimit},
    {"online-paks", "Hosted Online Controller Paks", kControllerPakSize * 4},
}};
struct CloudSaveTarget {
    std::filesystem::path path;
    Validator validate = nullptr;
};
CloudSaveTarget CloudTarget(std::string_view key) {
    const auto host = OnlineAdventurePath(true, 0).parent_path();
    if (key == "offline-adventure" || key == "modded-adventure")
        return {dkr::runtime::saves::personal_adventure_path(g_config_directory, key == "modded-adventure"),
                ReadAdventure};
    if (key.starts_with("offline-pak-") && key.size() == 13 && key.back() >= '1' && key.back() <= '4')
        return {ControllerPakPath(key.back() - '1', dkr::runtime::rom::Revision::Unsupported), ReadControllerPak};
    if (key == "modded-records")
        return {g_config_directory / "saves" / "custom-records-v1.bin", ReadCustomRecords};
    if (key == "online-adventure")
        return {host / AdventurePath().filename(), ReadAdventure};
    if (key == "online-records")
        return {host / "custom-records-v1.bin", ReadCustomRecords};
    if (key == "online-paks")
        return {host / "experimental-controller-paks.bin", ReadExperimentalOnlinePaks};
    return {};
}

void ConfigureCloudProgressRoutes() {
    using dkr::runtime::saves::storage::key;
    dkr::cloud_saves::ProgressWrites::Routes routes;
    routes.reserve(kCloudSaveSlots.size());
    for (const auto& slot : kCloudSaveSlots)
        routes.emplace_back(key(CloudTarget(slot.key).path), slot.key);
    dkr::cloud_saves::progress_writes.configure(std::move(routes));
}
} // namespace

std::span<const CloudSaveSlot> dkr::runtime::saves::cloud_save_slots() {
    return kCloudSaveSlots;
}
bool dkr::runtime::saves::read_cloud_save(std::string_view key, std::vector<std::uint8_t>& bytes, std::string& error) {
    std::scoped_lock lock(g_save_manager_mutex);
    bytes.clear();
    const auto target = CloudTarget(key);
    if (!target.validate) {
        error = "Unknown Cloud Save type.";
        return false;
    }
    if (!storage::writable_path(target.path, error))
        return false;
    std::error_code ec;
    const bool exists = std::filesystem::exists(target.path, ec);
    if (!ec) {
        if (!exists)
            return true;
        const auto lease = storage::acquire(target.path, error);
        if (!lease)
            return false;
        std::scoped_lock transaction(lease->transaction);
        if (target.validate(target.path, bytes))
            return true;
    }
    error = "This save needs recovery. Its original file was kept.";
    return false;
}
bool dkr::runtime::saves::replace_cloud_save(std::string_view key, const std::vector<std::uint8_t>& expected,
                                             const std::vector<std::uint8_t>& replacement, std::string& error) {
    std::scoped_lock lock(g_save_manager_mutex);
    const auto target = CloudTarget(key);
    if (!target.validate || replacement.empty()) {
        error = "Unknown or empty Cloud Save image.";
        return false;
    }
    return storage::write_atomic(target.path, replacement, target.validate, error, &expected);
}

#include "shared_save_backend.inl"

#include "record_store.inl"
