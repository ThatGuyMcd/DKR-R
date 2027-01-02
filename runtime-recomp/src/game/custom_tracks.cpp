#include <optional>
#include "storage/maintenance.hpp"
#include "session_content/policy.hpp"
#include "mod_store/mod_store_install.hpp"
#include "custom_tracks.hpp"
#include "custom_track_files.hpp"

#include "custom_music_sequence.hpp"
#include "water/enhanced_water_metadata.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <mutex>
#include <set>
#include <stdexcept>
#include <tuple>
#include <utility>

#include <json/json.hpp>
#include <miniz/miniz.h>
#include <unordered_map>
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace {

using dkr::runtime::custom_tracks::Entry;
using dkr::runtime::custom_tracks::LevelLink;
using dkr::runtime::custom_tracks::MapSlot;
using dkr::runtime::custom_tracks::Section;
using dkr::runtime::custom_tracks::Track;

constexpr std::size_t kSectionCount = 7U;

std::size_t section_slot(Section section) {
    return static_cast<std::size_t>(section);
}

// Per-section state captured during the most recent table build. `end_offset`
// is the retail section's end offset, which doubles as the base of the custom
// range and therefore as the ROM/mod discriminator.
// One added entry's span and the index it received, kept so a header can be
// pointed at the object map its own track supplied.
struct AddedEntry {
    std::string track_id;
    dkr::runtime::custom_tracks::MapSlot slot = dkr::runtime::custom_tracks::MapSlot::None;
    std::uint32_t offset = 0; // absolute section offset
    std::uint32_t size = 0;
    std::uint32_t index = 0; // index assigned within this section
    // Position among the entries THIS track contributed to THIS section, which
    // is manifest order. A track adds one header and one model, so for those it
    // is always zero; for textures it is the whole of how one is told from
    // another. See resolve_model_textures().
    std::uint32_t within_track = 0;
};

struct SectionState {
    bool built = false;
    std::uint32_t end_offset = 0;
    std::vector<std::uint8_t> blob; // enabled payloads, concatenated
    std::uint32_t retail_count = 0;
    std::vector<AddedEntry> added;
};

// Track Lab's armed track, by manifest id. Guarded by g_mutex because
// resolving it reads the same table that build_extended_table writes; the
// lookup happens once per level load, so the lock is never contended.
// g_armed_track and g_auto_boot persist to custom-tracks-state.txt so the full
// relaunch that publishes a just-installed track's textures lands back on the
// track. g_auto_boot_consumed is the per-launch one-shot and is never written.
std::string g_armed_track;
bool g_auto_boot = false;
bool g_auto_boot_consumed = false;

std::mutex g_mutex;
// Import jobs from the launcher and the Library can target the same staging
// path. Keep the long file copy out of the lock used by the course catalogue.
std::mutex g_install_mutex;
std::vector<Track> g_tracks;
std::optional<Track> g_lab_preview;
bool g_lab_started = false;
std::vector<Track> g_replay_tracks;

const std::vector<Track>& active_tracks_locked() {
    return g_replay_tracks.empty() ? g_tracks : g_replay_tracks;
}
std::array<SectionState, kSectionCount> g_sections{};
std::unordered_map<std::string, std::int32_t> g_resolved_level_ids;
std::filesystem::path g_directory;
std::filesystem::path g_working_directory;
// Offline library preference, outside the packages and online payload hashes.
std::set<std::string> g_disabled_tracks;
std::string g_selection_error;

// Rescanning replaces the track list, and the section blobs a live level is
// reading are built from it. A rescan requested while a level is loaded is
// therefore deferred to the next table build, which is a level-load boundary.
bool g_rescan_pending = false;

// Entries of one section, in a stable order: track order as scanned, then
// manifest order within a track. The resulting level ids must not shift
// between builds within a session, or a mid-session reload would move a track
// out from under a level id the game is already holding.
std::vector<const Entry*> enabled_entries(Section section, const std::vector<Track>& tracks) {
    std::vector<const Entry*> result;
    for (const Track& track : tracks) {
        if (!track.enabled) {
            continue;
        }
        for (const Entry& entry : track.entries) {
            if (entry.section == section) {
                result.push_back(&entry);
            }
        }
    }
    return result;
}

// ---------------------------------------------------------------------------
// A model naming its own track's textures
// ---------------------------------------------------------------------------
//
// A track that ships artwork cannot know the ids it will get: a custom
// texture's index is the ROM's retail texture count plus an ordinal, and the
// count belongs to the player's cartridge: 1401 in US v1.0 and 1416 in Rev A,
// both counted from the extractions themselves. So the exporter writes
// kCustomTextureIdBase + ordinal and the real index is substituted here, the
// same way a header's model and object-map fields are.
//
// **Where the ids are, and why they are reachable at all.** A level model
// arrives compressed: track_init_level_model does asset_load and then
// gzip_inflate, so the payload is a five-byte container followed by a raw
// DEFLATE stream. A four-byte field inside a Huffman-coded block has no byte
// offset to patch. The exporter's answer is DEFLATE's own - block type 00 is
// *stored*, byte-aligned and verbatim, and gzip_inflate_block dispatches to
// gzip_inflate_stored for it exactly as it does to the Huffman decoders for the
// other two - so it writes the model's header and texture table as one stored
// block and compresses the rest:
//
//   0..4   container: uncompressed size (LE u32), then the tag 0x09
//   5      the stored block's BFINAL/BTYPE byte, whose remaining five bits the
//          reader discards, which is what "stored is byte-aligned" means
//   6..7   LEN, little endian     8..9   NLEN, LEN's complement
//   10..   the model's own first LEN bytes, uncompressed
//
// Kept in step with level_model_encoder.STORED_PREFIX_AT in the addon.
//
// This runs while the LEVEL_MODELS blob is being assembled rather than as the
// bytes are served, because here they are a plain byte vector: no RDRAM, no
// endian macros, and a unit test can read the result back.

//: LevelModel, from the matching decomp's include/structs.h:
//    /* 0x00 */ TextureInfo *textures;   // a file-relative offset on disk
//    /* 0x18 */ s16 numberOfTextures;
//  and each TextureInfo is { be_int32 id, u8 width, u8 height, u8 format,
//  u8 surfaceType }. tracks.c resolves the id with load_texture(id | 0x8000).
constexpr std::size_t kLevelModelTexturesPointer = 0x00;
constexpr std::size_t kLevelModelTextureCount = 0x18;
constexpr std::size_t kTextureInfoSize = 8U;
constexpr std::size_t kStoredPrefixAt = 10U;
constexpr std::uint8_t kContainerTag = 0x09;

// A model naming more textures than this is not a model: the batch that selects
// an entry does so with a u8 where 0xFF means "none".
constexpr std::int32_t kMaxModelTextures = 255;

std::uint32_t read_be32(const std::uint8_t* bytes) {
    return (static_cast<std::uint32_t>(bytes[0]) << 24) | (static_cast<std::uint32_t>(bytes[1]) << 16) |
           (static_cast<std::uint32_t>(bytes[2]) << 8) | static_cast<std::uint32_t>(bytes[3]);
}

void write_be32(std::uint8_t* bytes, std::uint32_t value) {
    for (std::size_t byte = 0; byte < 4U; ++byte) {
        bytes[byte] = static_cast<std::uint8_t>((value >> (24U - byte * 8U)) & 0xFFU);
    }
}

// Declared here, defined after the section state it reads.
std::int32_t own_entry_index(Section section, const std::string& track_id, std::uint32_t ordinal,
                             const std::array<SectionState, kSectionCount>& sections = g_sections);

std::int32_t own_texture_index(const std::string& track_id, std::uint32_t ordinal,
                               const std::array<SectionState, kSectionCount>& sections) {
    return own_entry_index(Section::Textures3D, track_id, ordinal, sections);
}

// The stored prefix's length when `bytes` is a LEVEL_MODELS payload whose
// front the exporter left uncompressed, else 0. See resolve_model_textures.
std::uint32_t stored_prefix(const std::uint8_t* bytes, std::size_t size) {
    if (size < kStoredPrefixAt || bytes[4] != kContainerTag) {
        return 0;
    }
    const std::uint32_t length = static_cast<std::uint32_t>(bytes[6]) | (static_cast<std::uint32_t>(bytes[7]) << 8);
    const std::uint32_t complement = static_cast<std::uint32_t>(bytes[8]) | (static_cast<std::uint32_t>(bytes[9]) << 8);
    if ((bytes[5] & 0x07U) != 0x00U || complement != ((~length) & 0xFFFFU) || kStoredPrefixAt + length > size) {
        return 0;
    }
    return length;
}

// Substitute the real texture indices into one model payload, in place.
//
// An id that cannot be resolved becomes 0 rather than being left alone. Leaving
// it would send load_texture past the end of the table it just published with an
// index it range-checks and then uses anyway - textures_sprites.c sets `id = 0`
// on a failed check but still indexes with the unclamped value. Texture 0 is
// wrong and visible, which is the better of the two.
void resolve_model_textures(std::uint8_t* bytes, std::size_t size, const std::string& track_id,
                            const std::array<SectionState, kSectionCount>& sections) {
    if (size < kStoredPrefixAt + kLevelModelTextureCount + 2U || bytes[4] != kContainerTag) {
        return; // Not a container this can read.
    }

    // The stored block has to be there and has to be honest, or the offsets
    // below mean nothing. A package from an older exporter compresses from the
    // first byte; that is a "leave it alone", because such a package predates
    // custom textures and has none to resolve.
    const std::uint32_t length = static_cast<std::uint32_t>(bytes[6]) | (static_cast<std::uint32_t>(bytes[7]) << 8);
    const std::uint32_t complement = static_cast<std::uint32_t>(bytes[8]) | (static_cast<std::uint32_t>(bytes[9]) << 8);
    if ((bytes[5] & 0x07U) != 0x00U || complement != ((~length) & 0xFFFFU)) {
        return;
    }

    const std::uint8_t* model = bytes + kStoredPrefixAt;
    const std::uint32_t table = read_be32(model + kLevelModelTexturesPointer);
    const auto count = static_cast<std::int16_t>((static_cast<std::uint16_t>(model[kLevelModelTextureCount]) << 8) |
                                                 model[kLevelModelTextureCount + 1U]);
    if (count <= 0 || count > kMaxModelTextures) {
        return;
    }

    // The table has to lie inside the stored prefix. Past it the bytes are
    // Huffman-coded, and a write there would corrupt the stream rather than
    // change an id.
    const std::uint64_t span = static_cast<std::uint64_t>(table) + static_cast<std::uint64_t>(count) * kTextureInfoSize;
    if (span > length || kStoredPrefixAt + span > size) {
        std::fprintf(stderr,
                     "[custom-tracks] %s puts its %d model textures at +%u, "
                     "past the %u bytes it left uncompressed; leaving them\n",
                     track_id.c_str(), count, table, length);
        return;
    }

    int resolved = 0;
    int lost = 0;
    for (std::int16_t entry = 0; entry < count; ++entry) {
        std::uint8_t* at = bytes + kStoredPrefixAt + table + static_cast<std::size_t>(entry) * kTextureInfoSize;
        const auto identifier = static_cast<std::int32_t>(read_be32(at));
        if (identifier < dkr::runtime::custom_tracks::kCustomTextureIdBase ||
            identifier >= dkr::runtime::custom_tracks::kCustomTextureIdBase +
                              dkr::runtime::custom_tracks::kCustomTextureIdCount) {
            continue; // A retail texture; the author meant exactly that one.
        }
        const auto ordinal = static_cast<std::uint32_t>(identifier - dkr::runtime::custom_tracks::kCustomTextureIdBase);
        const std::int32_t index = own_texture_index(track_id, ordinal, sections);
        if (index < 0) {
            write_be32(at, 0U);
            ++lost;
            continue;
        }
        write_be32(at, static_cast<std::uint32_t>(index));
        ++resolved;
    }

    if (lost != 0) {
        std::fprintf(stderr,
                     "[custom-tracks] %s: %d of its own model textures "
                     "resolved, and %d could not be - those are drawn with "
                     "texture 0\n",
                     track_id.c_str(), resolved, lost);
    } else if (resolved != 0) {
        std::fprintf(stderr,
                     "[custom-tracks] %s: %d of its own textures resolved into "
                     "its model\n",
                     track_id.c_str(), resolved);
    }
}

// Point a model at the minimap sprite its own track shipped, in place.
//
// minimapSpriteIndex is in the model's header, inside the same stored prefix
// as the texture table. A placeholder that cannot be resolved - the track was
// installed after the once-per-boot sprite table was published - becomes
// sprite 0 rather than an index load_sprite_info refuses, and the header that
// names this model is served with its "no minimap" bit set (minimap_hidden),
// so the HUD draws no minimap rather than a stray one.
void resolve_model_minimap(std::uint8_t* bytes, std::size_t size, const std::string& track_id,
                           const std::array<SectionState, kSectionCount>& sections) {
    const std::uint32_t length = stored_prefix(bytes, size);
    if (length < dkr::runtime::custom_tracks::kModelMinimapSprite + 4U) {
        return;
    }
    std::uint8_t* at = bytes + kStoredPrefixAt + dkr::runtime::custom_tracks::kModelMinimapSprite;
    const auto identifier = static_cast<std::int32_t>(read_be32(at));
    if (identifier < dkr::runtime::custom_tracks::kCustomSpriteIdBase ||
        identifier >=
            dkr::runtime::custom_tracks::kCustomSpriteIdBase + dkr::runtime::custom_tracks::kCustomSpriteIdCount) {
        return; // A retail sprite: the track kept the minimap it had.
    }
    const auto ordinal = static_cast<std::uint32_t>(identifier - dkr::runtime::custom_tracks::kCustomSpriteIdBase);
    const std::int32_t index = own_entry_index(Section::Sprites, track_id, ordinal, sections);
    if (index < 0) {
        write_be32(at, 0U);
        std::fprintf(stderr,
                     "[custom-tracks] %s: its minimap is not in this session's "
                     "sprite table (installed after boot?); relaunch to show it\n",
                     track_id.c_str());
        return;
    }
    write_be32(at, static_cast<std::uint32_t>(index));
    std::fprintf(stderr, "[custom-tracks] %s: minimap sprite resolved to %d\n", track_id.c_str(), index);
}

// Point a sprite at the 2D textures its own track shipped, in place. The
// sprite table is published after the 2D texture table (tex_init_textures
// loads them in that order), so the texture's index is known here.
void resolve_sprite_texture(std::uint8_t* bytes, std::size_t size, const std::string& track_id,
                            const std::array<SectionState, kSectionCount>& sections) {
    if (size < 2U) {
        return;
    }
    const auto identifier = static_cast<std::int16_t>((static_cast<std::uint16_t>(bytes[0]) << 8) | bytes[1]);
    if (identifier < dkr::runtime::custom_tracks::kCustomTexture2DIdBase ||
        identifier >= dkr::runtime::custom_tracks::kCustomTexture2DIdBase +
                          dkr::runtime::custom_tracks::kCustomTexture2DIdCount) {
        return; // A retail texture; the author meant exactly that one.
    }
    const auto ordinal = static_cast<std::uint32_t>(identifier - dkr::runtime::custom_tracks::kCustomTexture2DIdBase);
    const std::int32_t index = own_entry_index(Section::Textures2D, track_id, ordinal, sections);
    const std::uint32_t value = index < 0 ? 0U : static_cast<std::uint32_t>(index);
    bytes[0] = static_cast<std::uint8_t>((value >> 8) & 0xFFU);
    bytes[1] = static_cast<std::uint8_t>(value & 0xFFU);
    if (index < 0) {
        std::fprintf(stderr,
                     "[custom-tracks] %s: its minimap sprite names a 2D texture "
                     "that is not published\n",
                     track_id.c_str());
    }
}

const Track* track_owning(Section section, const Entry* entry, const std::vector<Track>& tracks) {
    for (const Track& track : tracks) {
        for (const Entry& candidate : track.entries) {
            if (&candidate == entry && candidate.section == section) {
                return &track;
            }
        }
    }
    return nullptr;
}

// The index a track's `ordinal`-th own entry in `section` received in the
// published table, or -1. Assumes g_mutex is held, which it is: every caller
// runs inside build_extended_table or takes the lock itself.
std::int32_t own_entry_index(Section section, const std::string& track_id, std::uint32_t ordinal,
                             const std::array<SectionState, kSectionCount>& sections) {
    const SectionState& table = sections[section_slot(section)];
    if (!table.built || track_id.empty()) {
        // The texture and sprite tables are published once, at boot. Not
        // built means nothing of this track's is in them, and saying so is the
        // only safe answer.
        return -1;
    }
    for (const AddedEntry& added : table.added) {
        if (added.track_id == track_id && added.within_track == ordinal) {
            return static_cast<std::int32_t>(added.index);
        }
    }
    return -1; // The track ships fewer entries than it names.
}

} // namespace

namespace dkr::runtime::custom_tracks {

// Defined below; all assume g_mutex is already held.
void scan_locked(const std::filesystem::path& directory);
void save_state_locked(); // writes armed track + auto boot to disk
void load_state_locked(); // reads them back, called from scan_locked

std::vector<Track> tracks() {
    std::scoped_lock lock(g_mutex);
    return g_tracks;
}

namespace {
const Entry* replay_header(const Track& track) {
    if (!track.level_links.empty())
        return nullptr;
    const auto header = std::find_if(track.entries.begin(), track.entries.end(),
                                     [](const auto& entry) { return entry.section == Section::LevelHeaders; });
    if (header == track.entries.end() || header->bytes.size() < 0xC8 || header->bytes[0] != kCustomTrackWorld ||
        header->bytes[0x4B] < 1 || header->bytes[0x4B] > 5 || header->bytes[0x4C] != 0)
        return nullptr;
    return &*header;
}
} // namespace

unsigned replay_vehicles(const Track& track) {
    const auto* header = replay_header(track);
    return header ? header->bytes[0x4E] & 7U : 0;
}

unsigned replay_laps(const Track& track) {
    const auto* header = replay_header(track);
    return header ? header->bytes[0x4B] : 0;
}

std::vector<ReplayTrack> installed_replay_tracks() {
    std::scoped_lock lock(g_mutex);
    std::vector<ReplayTrack> choices;
    for (const auto& track : g_tracks)
        if (const auto vehicles = replay_vehicles(track))
            choices.push_back({track.id, track.name, vehicles});
    return choices;
}

std::filesystem::path installed_replay_source(const std::string& id) {
    std::scoped_lock lock(g_mutex);
    const auto track =
        std::find_if(g_tracks.begin(), g_tracks.end(), [&](const Track& candidate) { return candidate.id == id; });
    return track == g_tracks.end() ? std::filesystem::path{} : track->source;
}

void begin_replay_track(Track track) {
    std::scoped_lock lock(g_mutex);
    g_replay_tracks.clear();
    g_replay_tracks.push_back(std::move(track));
    g_sections = {};
    g_resolved_level_ids.clear();
}

void retire_replay_track() {
    std::scoped_lock lock(g_mutex);
    if (g_replay_tracks.empty())
        return;
    g_replay_tracks.clear();
    g_sections = {};
    g_resolved_level_ids.clear();
}

std::size_t enabled_count() {
    std::scoped_lock lock(g_mutex);
    return static_cast<std::size_t>(
        std::count_if(g_tracks.begin(), g_tracks.end(), [](const Track& track) { return track.enabled; }));
}

void set_enabled(const std::string& id, bool enabled) {
    std::scoped_lock lock(g_mutex);
    for (Track& track : g_tracks) {
        if (track.id == id) {
            track.enabled = enabled;
        }
    }
}

std::int32_t resolved_level_id(const std::string& track_id) {
    std::scoped_lock lock(g_mutex);
    const auto found = g_resolved_level_ids.find(track_id);
    return found == g_resolved_level_ids.end() ? -1 : found->second;
}

std::optional<MusicInfo> music_for_level(std::int32_t level_id) {
    std::scoped_lock lock(g_mutex);
    if (level_id < 0) {
        return std::nullopt;
    }
    for (const Track& track : active_tracks_locked()) {
        const auto resolved = g_resolved_level_ids.find(track.id);
        if (track.enabled && track.music && resolved != g_resolved_level_ids.end() && resolved->second == level_id) {
            return track.music;
        }
    }
    return std::nullopt;
}

std::optional<water::enhanced::Metadata> water_for_level(std::int32_t level_id) {
    std::scoped_lock lock(g_mutex);
    for (const auto& track : active_tracks_locked()) {
        const auto resolved = g_resolved_level_ids.find(track.id);
        if (track.enabled && track.water && resolved != g_resolved_level_ids.end() && resolved->second == level_id)
            return track.water;
    }
    return {};
}

std::vector<TrackSelectEntry> track_select_entries() {
    std::scoped_lock lock(g_mutex);
    std::vector<TrackSelectEntry> result;
    for (const Track& track : g_tracks) {
        const auto resolved = g_resolved_level_ids.find(track.id);
        // Native preview/selection stores level IDs in signed bytes.
        if (!track.enabled || resolved == g_resolved_level_ids.end() || resolved->second < 0 || resolved->second >= 128)
            continue;
        const auto header = std::find_if(track.entries.begin(), track.entries.end(),
                                         [](const Entry& entry) { return entry.section == Section::LevelHeaders; });
        // Hub, boss and cutscene levels stay out: retail Tracks mode never
        // offers them. Challenges join the races, as retail's sixth column does.
        if (header == track.entries.end() || header->bytes.size() < 0xC8 || header->bytes[0] != kCustomTrackWorld ||
            !track_select_race_type(header->bytes[0x4C]))
            continue;
        const auto vehicles = header->bytes[0x4E];
        if (!vehicles || (vehicles & ~7U))
            continue;
        result.push_back({track.id, track.name, resolved->second, vehicles});
    }
    return result;
}

HdPack hd_pack(const std::string& track_id) {
    std::scoped_lock lock(g_mutex);
    for (const Track& track : g_tracks) {
        if (track.id != track_id) {
            continue;
        }
        HdPack pack;
        pack.file = track.hd_pack_file;
        pack.digest = track.hd_pack_digest;
        pack.sibling_archive = track.hd_pack_sibling;
        pack.sibling_mismatch = track.hd_pack_sibling_mismatch;
        return pack;
    }
    return {};
}

bool inspect_texture_payload(const std::vector<std::uint8_t>& bytes, TextureInfo& info, std::string& error) {
    // TextureHeader, from include/structs.h.
    constexpr std::size_t kHeaderSize = 32U;
    constexpr std::size_t kFormat = 0x02U;
    constexpr std::size_t kFrames = 0x12U;
    constexpr std::size_t kTextureSize = 0x16U;
    constexpr std::size_t kIsCompressed = 0x1DU;
    // Bits per texel, by the format's low nibble.
    constexpr std::array<std::uint32_t, 9> kBits{32U, 16U, 8U, 4U, 16U, 8U, 4U, 4U, 8U};

    info = TextureInfo{};
    // load_texture pulls sizeof(TempTexHeader) bytes to find the frame count
    // before it knows the size. A payload shorter than that peek is served as
    // far as it goes and the rest comes from whatever the ROM holds past the
    // section: a header made of nothing and an allocation sized by it.
    if (bytes.size() < kMinimumTexturePayload) {
        error = std::to_string(bytes.size()) + " bytes; a texture is at least " +
                std::to_string(kMinimumTexturePayload) + ", which is what load_texture reads before it knows the size";
        return false;
    }
    // load_texture puts the display lists it builds at align16(tex +
    // assetSize) inside an allocation of exactly assetSize plus those lists,
    // so an unaligned payload pushes the last one past its own block.
    if ((bytes.size() % 16U) != 0U) {
        error = std::to_string(bytes.size()) + " bytes, and a texture payload has to be a multiple of 16 or "
                                               "load_texture's display list overruns its allocation";
        return false;
    }

    info.width = bytes[0];
    info.height = bytes[1];
    info.format = static_cast<std::uint8_t>(bytes[kFormat] & 0x0FU);
    info.render_mode = static_cast<std::uint8_t>(bytes[kFormat] >> 4U);
    info.frames = static_cast<std::uint16_t>(bytes[kFrames]);
    info.compressed = bytes[kIsCompressed] != 0U;
    info.translucent = texture_translucent(info.format, info.render_mode);

    if (info.format >= kBits.size()) {
        error = "format " + std::to_string(info.format) + " is not one material_init knows";
        return false;
    }
    if (info.format == 7U || info.format == 8U) {
        error = "a colour-indexed texture needs a palette from ASSET_EMPTY_14, "
                "which a track cannot add";
        return false;
    }
    if (info.render_mode > 3U) {
        error = "render mode " + std::to_string(info.render_mode) + " is not one of the four material_init knows";
        return false;
    }
    if (info.frames == 0U) {
        error = "the header says the texture has no frames";
        return false;
    }
    if (info.compressed) {
        return true;
    }

    std::size_t at = 0;
    for (std::uint32_t frame = 0; frame < info.frames; ++frame) {
        const std::string which = "frame " + std::to_string(frame + 1U);
        if (at + kHeaderSize > bytes.size()) {
            error = which + " of " + std::to_string(info.frames) + " starts past the end of the payload";
            return false;
        }
        const std::uint32_t width = bytes[at];
        const std::uint32_t height = bytes[at + 1U];
        if (width == 0U || height == 0U) {
            error = which + " is " + std::to_string(width) + "x" + std::to_string(height);
            return false;
        }
        if ((bytes[at + kFormat] & 0x0FU) != info.format) {
            error = which + " is in another format than the first";
            return false;
        }
        const std::size_t texels = (static_cast<std::size_t>(width) * height * kBits[info.format] + 7U) / 8U;
        const std::size_t size =
            (static_cast<std::size_t>(bytes[at + kTextureSize]) << 8U) | bytes[at + kTextureSize + 1U];
        if (size < kHeaderSize + texels) {
            error = which + " says it is " + std::to_string(size) + " bytes, and its header and texels take " +
                    std::to_string(kHeaderSize + texels);
            return false;
        }
        if (at + kHeaderSize + texels > bytes.size()) {
            error = which + "'s texels run past the end of the payload";
            return false;
        }
        at += size;
    }
    return true;
}

bool inspect_sprite_payload(const std::vector<std::uint8_t>& bytes, SpriteInfo& info, std::string& error) {
    // SpriteHeader in the asset tool's fileTypes/sprite.hpp.
    constexpr std::size_t kHeaderSize = 12U;
    info = SpriteInfo{};
    if (bytes.size() < kHeaderSize + 2U) {
        error = std::to_string(bytes.size()) + " bytes; a sprite is at least " + std::to_string(kHeaderSize + 2U);
        return false;
    }
    if (bytes.size() > kMaxSpritePayload) {
        error = std::to_string(bytes.size()) +
                " bytes, and asset_load copies a "
                "sprite whole into a " +
                std::to_string(kMaxSpritePayload) + "-byte buffer";
        return false;
    }
    const auto be16 = [&bytes](std::size_t at) {
        return static_cast<std::uint16_t>((bytes[at] << 8) | bytes[at + 1U]);
    };
    info.base_texture = static_cast<std::int16_t>(be16(0));
    info.frames = be16(2);
    info.anchor_x = static_cast<std::int16_t>(be16(4));
    info.anchor_y = static_cast<std::int16_t>(be16(6));
    if (info.frames == 0U || info.frames > 0x7FFFU) {
        error = "the sprite says it has " + std::to_string(info.frames) + " frames";
        return false;
    }
    if (kHeaderSize + info.frames + 1U > bytes.size()) {
        error = "the sprite's frame table runs past the end of the payload";
        return false;
    }
    if (bytes[kHeaderSize] != 0U) {
        error = "the sprite's first frame does not start at its first texture";
        return false;
    }
    for (std::uint32_t frame = 0; frame < info.frames; ++frame) {
        if (bytes[kHeaderSize + frame + 1U] <= bytes[kHeaderSize + frame]) {
            error = "sprite frame " + std::to_string(frame + 1U) + " has no textures";
            return false;
        }
    }
    info.textures = bytes[kHeaderSize + info.frames];
    if (info.base_texture < 0) {
        error = "the sprite's first texture is " + std::to_string(info.base_texture);
        return false;
    }
    return true;
}

std::int64_t model_minimap_sprite(const std::vector<std::uint8_t>& bytes) {
    const std::uint32_t length = stored_prefix(bytes.data(), bytes.size());
    if (length < kModelMinimapSprite + 4U) {
        return -1;
    }
    return static_cast<std::int32_t>(read_be32(bytes.data() + kStoredPrefixAt + kModelMinimapSprite));
}

bool minimap_hidden(std::uint32_t header_offset) {
    std::scoped_lock lock(g_mutex);
    const SectionState& headers = g_sections[section_slot(Section::LevelHeaders)];
    const AddedEntry* header = nullptr;
    for (const AddedEntry& added : headers.added) {
        if (header_offset >= added.offset && header_offset < added.offset + added.size) {
            header = &added;
            break;
        }
    }
    if (header == nullptr || header->track_id.empty()) {
        return false; // Retail, or not a track's header.
    }
    const Track* track = nullptr;
    for (const Track& candidate : active_tracks_locked()) {
        if (candidate.id == header->track_id) {
            track = &candidate;
        }
    }
    if (track == nullptr || track->sprites.empty()) {
        return false; // Keeps whatever minimap its model names.
    }
    for (std::uint32_t ordinal = 0; ordinal < track->sprites.size(); ++ordinal) {
        if (own_entry_index(Section::Sprites, track->id, ordinal) < 0) {
            return true;
        }
        const SpriteInfo& sprite = track->sprites[ordinal];
        if (sprite.base_texture >= kCustomTexture2DIdBase &&
            own_entry_index(Section::Textures2D, track->id,
                            static_cast<std::uint32_t>(sprite.base_texture - kCustomTexture2DIdBase)) < 0) {
            return true;
        }
    }
    return false;
}

ArtworkSummary artwork(const std::string& track_id) {
    std::lock_guard lock(g_mutex);
    ArtworkSummary summary;
    for (const Track& track : g_tracks) {
        if (track.id != track_id) {
            continue;
        }
        for (const TextureInfo& texture : track.textures) {
            ++summary.textures;
            summary.translucent += texture.translucent ? 1U : 0U;
            summary.animated += texture.frames > 1U ? 1U : 0U;
        }
        summary.minimap = !track.sprites.empty();
        break;
    }
    return summary;
}

bool track_textures_published(const std::string& track_id) {
    std::scoped_lock lock(g_mutex);
    const SectionState& textures = g_sections[section_slot(Section::Textures3D)];
    if (!textures.built) {
        return false;
    }
    for (const AddedEntry& added : textures.added) {
        if (added.track_id == track_id) {
            return true;
        }
    }
    return false;
}

void arm_track_override(std::string track_id) {
    std::scoped_lock lock(g_mutex);
    if (g_armed_track == track_id) {
        return;
    }
    g_armed_track = std::move(track_id);
    save_state_locked();
    if (g_armed_track.empty()) {
        std::fprintf(stderr, "[custom-tracks] track override cleared\n");
    } else {
        std::fprintf(stderr, "[custom-tracks] track override armed: %s\n", g_armed_track.c_str());
    }
}

std::string armed_track_id() {
    if (!dkr::session_content::local_assets_allowed())
        return {};
    std::scoped_lock lock(g_mutex);
    return g_lab_preview ? g_lab_preview->id : g_armed_track;
}

void set_auto_boot(bool enabled) {
    std::scoped_lock lock(g_mutex);
    if (g_auto_boot == enabled) {
        return;
    }
    g_auto_boot = enabled;
    // A fresh toggle re-arms this launch's one-shot; disabling clears it.
    g_auto_boot_consumed = false;
    save_state_locked();
    std::fprintf(stderr, "[custom-tracks] auto boot %s\n", enabled ? "enabled" : "disabled");
}

bool auto_boot_enabled() {
    if (!dkr::session_content::local_assets_allowed())
        return false;
    std::scoped_lock lock(g_mutex);
    return g_lab_preview.has_value() || g_auto_boot;
}

bool consume_auto_boot() {
    if (!dkr::session_content::local_assets_allowed())
        return false;
    std::scoped_lock lock(g_mutex);
    if (g_lab_preview) {
        if (g_lab_started)
            return false;
        g_lab_started = true;
        return true;
    }
    if (!g_auto_boot || g_auto_boot_consumed) {
        return false;
    }
    // The persisted flag stays on - it fires again on the next launch, until
    // the player turns it off - so only the per-launch one-shot is spent here.
    g_auto_boot_consumed = true;
    std::fprintf(stderr, "[custom-tracks] auto boot fired\n");
    return true;
}

std::int32_t track_override() {
    if (!dkr::session_content::local_assets_allowed())
        return kNoTrackOverride;
    std::scoped_lock lock(g_mutex);
    if (g_armed_track.empty() && !g_lab_preview) {
        return kNoTrackOverride;
    }
    // Resolved late on purpose: the id only exists once build_extended_table
    // has run, so arming in the launcher and racing later both work.
    const auto found = g_resolved_level_ids.find(g_lab_preview ? g_lab_preview->id : g_armed_track);
    return found == g_resolved_level_ids.end() ? kNoTrackOverride : found->second;
}

bool owns_level_id(std::int32_t level_id) {
    std::scoped_lock lock(g_mutex);
    if (g_replay_tracks.empty() && !dkr::session_content::local_assets_allowed())
        return false;
    return std::any_of(g_resolved_level_ids.begin(), g_resolved_level_ids.end(),
                       [level_id](const auto& entry) { return entry.second == level_id; });
}

bool inspect_object_map_payload(const std::vector<std::uint8_t>& bytes, std::string& error) {
    constexpr std::size_t kContainerHeader = 5U;
    constexpr std::uint32_t kEntriesAt = 0x10U;
    if (bytes.size() <= kContainerHeader || bytes[4] != kContainerTag) {
        error = "an object map is not in the five-byte-container form the game inflates";
        return false;
    }
    const std::uint32_t inflated_size =
        static_cast<std::uint32_t>(bytes[0]) | (static_cast<std::uint32_t>(bytes[1]) << 8) |
        (static_cast<std::uint32_t>(bytes[2]) << 16) | (static_cast<std::uint32_t>(bytes[3]) << 24);
    if (inflated_size < kEntriesAt || inflated_size > dkr::runtime::custom_tracks::kObjectMapBufferBytes) {
        error = "an object map inflates to " + std::to_string(inflated_size) + " bytes; the game's buffer holds " +
                std::to_string(dkr::runtime::custom_tracks::kObjectMapBufferBytes);
        return false;
    }
    std::vector<std::uint8_t> map(inflated_size);
    if (tinfl_decompress_mem_to_mem(map.data(), map.size(), bytes.data() + kContainerHeader,
                                    bytes.size() - kContainerHeader, 0) != map.size()) {
        error = "an object map does not inflate to the size it declares";
        return false;
    }
    const std::uint32_t count = read_be32(map.data());
    if (count > inflated_size - kEntriesAt) {
        error = "an object map's entry byte count (" + std::to_string(count) + ") is larger than the " +
                std::to_string(inflated_size - kEntriesAt) + " entry bytes it holds";
        return false;
    }
    // Mirrors the loop in track_spawn_objects: position += entry[1] & 0x3F until count bytes are consumed.
    std::uint32_t used = 0;
    std::uint32_t at = kEntriesAt;
    while (used < count) {
        if (at + 2U > inflated_size) {
            error = "an object map's entry byte count runs past its entries";
            return false;
        }
        const std::uint32_t step = map[at + 1U] & 0x3FU;
        if (step == 0U) {
            error = "an object map has an entry of size 0, which the game's spawn loop never advances past";
            return false;
        }
        if (at + step > inflated_size) {
            error = "an object map entry runs past the end of the map";
            return false;
        }
        used += step;
        at += step;
    }
    return true;
}

std::int32_t count_level_model_batches(const std::uint8_t* bytes, std::size_t size) {
    // LevelModel and LevelModelSegment offsets, docs/LEVEL_MODEL_FORMAT.md.
    constexpr std::size_t kContainerHeader = 5U;
    constexpr std::uint32_t kModelHeaderSize = 0x4CU;
    constexpr std::uint32_t kInflatedLimit = 0x100000U;
    constexpr std::size_t kSegmentsPointer = 0x04U;
    constexpr std::size_t kSegmentCount = 0x1AU;
    constexpr std::uint32_t kSegmentSize = 0x44U;
    constexpr std::size_t kSegmentBatchCount = 0x20U;
    if (bytes == nullptr || size <= kContainerHeader || bytes[4] != kContainerTag) {
        return -1;
    }
    const std::uint32_t inflated_size =
        static_cast<std::uint32_t>(bytes[0]) | (static_cast<std::uint32_t>(bytes[1]) << 8) |
        (static_cast<std::uint32_t>(bytes[2]) << 16) | (static_cast<std::uint32_t>(bytes[3]) << 24);
    if (inflated_size < kModelHeaderSize || inflated_size > kInflatedLimit) {
        return -1;
    }
    std::vector<std::uint8_t> model(inflated_size);
    // No TINFL_FLAG_PARSE_ZLIB_HEADER: the container holds raw DEFLATE.
    if (tinfl_decompress_mem_to_mem(model.data(), model.size(), bytes + kContainerHeader, size - kContainerHeader, 0) !=
        model.size()) {
        return -1;
    }
    const auto be16 = [&](std::size_t at) { return static_cast<std::int16_t>((model[at] << 8) | model[at + 1U]); };
    const std::uint32_t segments = read_be32(model.data() + kSegmentsPointer);
    const std::int16_t count = be16(kSegmentCount);
    if (count < 0 || std::uint64_t(segments) + std::uint64_t(count) * kSegmentSize > model.size()) {
        return -1;
    }
    std::int32_t batches = 0;
    for (std::int16_t segment = 0; segment < count; ++segment) {
        batches += std::max<std::int16_t>(0, be16(segments + std::size_t(segment) * kSegmentSize + kSegmentBatchCount));
    }
    return batches;
}

std::int32_t level_model_batches(std::int32_t level_id) {
    std::scoped_lock lock(g_mutex);
    for (const auto& [track_id, resolved] : g_resolved_level_ids) {
        if (resolved != level_id) {
            continue;
        }
        // Time Trials mount a specific package, even in a fresh profile. Size the
        // display lists from the same model as the collision heap and level table.
        for (const Track& track : active_tracks_locked()) {
            if (track.id != track_id) {
                continue;
            }
            for (const Entry& entry : track.entries) {
                if (entry.section == Section::LevelModels) {
                    return count_level_model_batches(entry.bytes.data(), entry.bytes.size());
                }
            }
        }
    }
    return -1;
}

std::vector<ResolvedLevelLink> level_links_for_object_map(std::uint32_t offset) {
    std::vector<ResolvedLevelLink> found;
    std::scoped_lock lock(g_mutex);
    const SectionState& maps = g_sections[section_slot(Section::LevelObjectMaps)];
    if (!maps.built) {
        return found;
    }
    for (const AddedEntry& entry : maps.added) {
        if (entry.offset != offset || entry.track_id.empty()) {
            continue;
        }
        for (const Track& track : active_tracks_locked()) {
            if (track.id != entry.track_id || !track.enabled) {
                continue;
            }
            for (const LevelLink& link : track.level_links) {
                if (link.slot != entry.slot) {
                    continue;
                }
                const auto resolved = g_resolved_level_ids.find(link.track);
                // The byte written is a signed level id: anything above kMaxLevelId is not a target.
                const bool usable =
                    resolved != g_resolved_level_ids.end() && resolved->second >= 0 && resolved->second <= kMaxLevelId;
                found.push_back({link.offset, usable ? resolved->second : -1, link.track});
            }
        }
        break;
    }
    return found;
}

std::vector<dkr::track_lab::RouteRule> routes_for_level(std::int32_t level) {
    std::scoped_lock lock(g_mutex);
    for (const auto& [id, resolved] : g_resolved_level_ids)
        if (resolved == level)
            for (const auto& track : active_tracks_locked())
                if (track.enabled && track.id == id)
                    return track.ai_routes;
    return {};
}

std::int32_t level_race_type(std::int32_t level_id) {
    constexpr std::size_t kRaceTypeOffset = 0x4CU;
    std::scoped_lock lock(g_mutex);
    for (const auto& [track_id, resolved] : g_resolved_level_ids) {
        if (resolved != level_id) {
            continue;
        }
        for (const Track& track : active_tracks_locked()) {
            if (track.id != track_id || !track.enabled) {
                continue;
            }
            for (const Entry& entry : track.entries) {
                if (entry.section == Section::LevelHeaders && entry.bytes.size() > kRaceTypeOffset) {
                    return entry.bytes[kRaceTypeOffset];
                }
            }
        }
    }
    return -1;
}

std::int32_t measure_level_model_arena(const std::uint8_t* bytes, std::size_t size) {
    // LevelModel and LevelModelSegment offsets, docs/LEVEL_MODEL_FORMAT.md.
    constexpr std::size_t kContainerHeader = 5U;
    constexpr std::uint32_t kModelHeaderSize = 0x4CU;
    constexpr std::uint32_t kInflatedLimit = 0x100000U;
    constexpr std::size_t kModelSizeField = 0x48U;
    constexpr std::size_t kSegmentsPointer = 0x04U;
    constexpr std::size_t kSegmentCount = 0x1AU;
    constexpr std::uint32_t kSegmentSize = 0x44U;
    constexpr std::size_t kSegmentTriangles = 0x04U;
    constexpr std::size_t kSegmentBatches = 0x0CU;
    constexpr std::size_t kSegmentFacets = 0x14U;
    constexpr std::size_t kSegmentTriangleCount = 0x1EU;
    constexpr std::size_t kSegmentBatchCount = 0x20U;
    constexpr std::size_t kTriangleStride = 16U;
    constexpr std::size_t kBatchStride = 12U;
    constexpr std::size_t kFacetStride = 8U;
    // TRI_FLAG_80 skips a triangle entirely; RENDER_NO_COLLISION (1 << 9) is
    // the batch opting out of collision; 0x2000 is the batch func_8002C71C
    // records into segment->unk34.
    constexpr std::uint8_t kTriangleSkipped = 0x80U;
    constexpr std::uint32_t kBatchNoCollision = 0x200U;
    constexpr std::uint32_t kBatchSpecial = 0x2000U;
    // track_init_collision packs a shared plane as `index | 0x8000`, so a plane
    // index only has fifteen bits. That is a format ceiling, not a memory one:
    // no larger heap lifts it, which is why it is refused here rather than
    // measured and handed on.
    constexpr std::uint32_t kPlaneLimit = 0x8000U;
    // Nothing this side of a corrupt payload reaches a megabyte of arena per
    // segment; the cap only keeps the accumulator honest.
    constexpr std::uint64_t kArenaLimit = 0x800000U;

    if (bytes == nullptr || size <= kContainerHeader || bytes[4] != kContainerTag) {
        return -1;
    }
    const std::uint32_t inflated_size =
        static_cast<std::uint32_t>(bytes[0]) | (static_cast<std::uint32_t>(bytes[1]) << 8) |
        (static_cast<std::uint32_t>(bytes[2]) << 16) | (static_cast<std::uint32_t>(bytes[3]) << 24);
    if (inflated_size < kModelHeaderSize || inflated_size > kInflatedLimit) {
        return -1;
    }
    std::vector<std::uint8_t> model(inflated_size);
    // No TINFL_FLAG_PARSE_ZLIB_HEADER: the container holds raw DEFLATE.
    if (tinfl_decompress_mem_to_mem(model.data(), model.size(), bytes + kContainerHeader, size - kContainerHeader, 0) !=
        model.size()) {
        return -1;
    }
    const auto fits = [&](std::uint64_t at, std::uint64_t length) { return at + length <= model.size(); };
    const auto be16 = [&](std::size_t at) -> std::uint32_t {
        return static_cast<std::uint32_t>(model[at] << 8) | model[at + 1U];
    };
    const auto align16 = [](std::uint64_t value) { return (value + 15U) & ~std::uint64_t(15U); };

    const std::uint32_t model_size = read_be32(model.data() + kModelSizeField);
    const std::uint32_t segments = read_be32(model.data() + kSegmentsPointer);
    const std::int16_t count = static_cast<std::int16_t>(be16(kSegmentCount));
    if (model_size < kModelHeaderSize || model_size > inflated_size || count <= 0 ||
        !fits(segments, std::uint64_t(count) * kSegmentSize)) {
        return -1;
    }

    // The loader grows its arena from modelSize, not from the end of the file.
    std::uint64_t constructed = model_size;
    for (std::int16_t index = 0; index < count; ++index) {
        const std::size_t segment = segments + std::size_t(index) * kSegmentSize;
        const std::uint32_t triangles = read_be32(model.data() + segment + kSegmentTriangles);
        const std::uint32_t batches = read_be32(model.data() + segment + kSegmentBatches);
        const std::uint32_t facets = read_be32(model.data() + segment + kSegmentFacets);
        const std::uint32_t triangle_count = be16(segment + kSegmentTriangleCount);
        const std::uint32_t batch_count = be16(segment + kSegmentBatchCount);
        // The batch array carries a sentinel entry past the last batch; the
        // triangle window of batch n is read from n and n + 1 alike.
        if (!fits(triangles, std::uint64_t(triangle_count) * kTriangleStride) ||
            !fits(facets, std::uint64_t(triangle_count) * kFacetStride) ||
            !fits(batches, (std::uint64_t(batch_count) + 1U) * kBatchStride)) {
            return -1;
        }

        // One plane per drawn triangle first, so an edge plane built later can
        // be told apart from a neighbour's base plane by its index alone.
        std::vector<bool> collidable(triangle_count, false);
        std::uint32_t planes = 0;
        std::uint32_t special = 0;
        for (std::uint32_t batch = 0; batch < batch_count; ++batch) {
            const std::size_t entry = batches + std::size_t(batch) * kBatchStride;
            const std::uint32_t first = be16(entry + 4U);
            const std::uint32_t last = be16(entry + kBatchStride + 4U);
            const std::uint32_t flags = read_be32(model.data() + entry + 8U);
            if (flags & kBatchSpecial) {
                ++special;
            }
            if (first > last || last > triangle_count) {
                return -1;
            }
            for (std::uint32_t triangle = first; triangle < last; ++triangle) {
                if (model[triangles + std::size_t(triangle) * kTriangleStride] & kTriangleSkipped) {
                    continue;
                }
                ++planes;
                collidable[triangle] = (flags & kBatchNoCollision) == 0;
            }
        }

        const std::uint32_t base_planes = planes;
        std::vector<std::array<std::uint32_t, 3>> edges(triangle_count);
        for (std::uint32_t triangle = 0; triangle < triangle_count; ++triangle) {
            for (unsigned edge = 0; edge < 3; ++edge) {
                edges[triangle][edge] =
                    be16(facets + std::size_t(triangle) * kFacetStride + 2U + std::size_t(edge) * 2U);
            }
        }
        // An edge still naming a base plane has not been built yet: build one,
        // and mark the neighbour's matching entry so the pair shares it.
        for (std::uint32_t triangle = 0; triangle < triangle_count; ++triangle) {
            if (!collidable[triangle]) {
                continue;
            }
            const std::uint32_t base = be16(facets + std::size_t(triangle) * kFacetStride);
            if (base >= base_planes) {
                return -1;
            }
            for (unsigned edge = 0; edge < 3; ++edge) {
                const std::uint32_t next = edges[triangle][edge];
                if (next >= base_planes) {
                    continue; // Already built, or shared by the neighbour.
                }
                if (next >= triangle_count) {
                    return -1;
                }
                if (next != base) {
                    for (std::uint32_t& reciprocal : edges[next]) {
                        if (reciprocal == base) {
                            reciprocal = planes | 0x8000U;
                        }
                    }
                }
                edges[triangle][edge] = planes++;
            }
        }
        if (planes >= kPlaneLimit) {
            return -1;
        }

        constructed = align16(constructed + std::uint64_t(triangle_count) * 2U); // unk10
        constructed += std::uint64_t(planes) * 16U;                              // collisionPlanes
        constructed = align16(constructed + std::uint64_t(special) * 2U);        // unk34
        if (constructed > kArenaLimit) {
            return -1;
        }
    }
    return static_cast<std::int32_t>(constructed);
}

std::int32_t level_model_arena_bytes(std::int32_t level_id) {
    std::scoped_lock lock(g_mutex);
    for (const auto& [track_id, resolved] : g_resolved_level_ids) {
        if (resolved != level_id) {
            continue;
        }
        for (const Track& track : active_tracks_locked()) {
            if (track.id != track_id) {
                continue;
            }
            for (const Entry& entry : track.entries) {
                if (entry.section == Section::LevelModels) {
                    return measure_level_model_arena(entry.bytes.data(), entry.bytes.size());
                }
            }
        }
    }
    return -1;
}

namespace {
std::vector<std::int32_t> assemble_table(Section section, const std::int32_t* retail_table,
                                         const std::vector<Track>& tracks,
                                         std::array<SectionState, kSectionCount>& sections,
                                         std::unordered_map<std::string, std::int32_t>& resolved,
                                         std::size_t table_words = 4096U) {
    std::vector<std::int32_t> result;
    if (retail_table == nullptr) {
        return result;
    }

    // Retail layout is [o0 .. o(n-1), oEnd, -1]: count the entries ahead of
    // the terminator, then drop one, exactly as level_global_init does. The
    // dropped slot is the end offset that sizes the final retail entry.
    std::uint32_t counted = 0;
    // 32767 records need an end offset AND a sentinel. Native callers provide
    // their exact available length, including large character namespaces.
    const auto sanity_limit = std::min<std::size_t>(table_words, 32769U);
    while (counted < sanity_limit && retail_table[counted] != -1) {
        ++counted;
    }
    if (counted == 0 || counted >= sanity_limit) {
        std::fprintf(stderr, "[custom-tracks] refusing an unterminated asset table\n");
        return result;
    }
    const std::uint32_t retail_count = counted - 1U;

    const std::vector<const Entry*> entries = enabled_entries(section, tracks);
    if (entries.size() > 32767U - retail_count)
        throw std::runtime_error("Track Lab artwork exceeds the game's signed asset-ID range.");
    for (std::uint32_t i = 0; i < counted; ++i) {
        if (retail_table[i] < 0 || (i && retail_table[i] < retail_table[i - 1]))
            throw std::runtime_error("Track Lab received an invalid asset-offset table.");
    }
    std::uint64_t end = static_cast<std::uint32_t>(retail_table[retail_count]);
    for (const auto* entry : entries)
        end += entry->bytes.size();
    if (end > 0x7FFFFFFFU)
        throw std::runtime_error("Track Lab asset offsets exceed the game's signed offset range.");
    SectionState& state = sections[section_slot(section)];
    state.retail_count = retail_count;
    state.end_offset = static_cast<std::uint32_t>(retail_table[retail_count]);
    state.blob.clear();
    state.added.clear();

    if (section == Section::LevelHeaders) {
        // Drop every previously resolved id before reassigning. Without this a
        // track that has since been disabled would keep reporting the level id
        // it held in an earlier build, and the UI would offer to launch an
        // index the rebuilt table no longer defines.
        resolved.clear();
    }
    state.built = true;

    if (entries.empty()) {
        // Nothing added: the caller publishes the retail table unchanged.
        return result;
    }

    // Retail offsets are copied verbatim, INCLUDING the end offset, which
    // becomes the first custom entry's offset. That keeps the last retail
    // entry's size (oEnd - o(n-1)) exactly as authored.
    result.assign(retail_table, retail_table + retail_count + 1U);

    std::uint32_t running = state.end_offset;
    std::unordered_map<std::string, std::uint32_t> seen_per_track;
    for (std::uint32_t ordinal = 0; ordinal < entries.size(); ++ordinal) {
        const Entry* entry = entries[ordinal];
        const Track* owner = track_owning(section, entry, tracks);
        const std::uint32_t entry_size = static_cast<std::uint32_t>(entry->bytes.size());
        const std::string owner_id = owner == nullptr ? std::string{} : owner->id;
        const std::uint32_t within = seen_per_track[owner_id]++;

        state.added.push_back(AddedEntry{owner_id, entry->slot, running, entry_size, retail_count + ordinal, within});

        state.blob.insert(state.blob.end(), entry->bytes.begin(), entry->bytes.end());
        if (section == Section::LevelModels && entry_size != 0U) {
            // A model names its own track's textures by ordinal, and only the
            // published texture table knows which index each one got. The copy
            // in the blob is what gets served, so it is the copy that is
            // rewritten - `entry->bytes` stays as the file wrote it, which is
            // what makes a rebuild on the next level load idempotent rather
            // than cumulative.
            resolve_model_textures(state.blob.data() + state.blob.size() - entry_size, entry_size, owner_id, sections);
            resolve_model_minimap(state.blob.data() + state.blob.size() - entry_size, entry_size, owner_id, sections);
        }
        if (section == Section::Sprites && entry_size != 0U) {
            resolve_sprite_texture(state.blob.data() + state.blob.size() - entry_size, entry_size, owner_id, sections);
        }
        running += entry_size;
        result.push_back(static_cast<std::int32_t>(running));

        if (section == Section::LevelHeaders && owner != nullptr) {
            resolved[owner->id] = static_cast<std::int32_t>(retail_count + ordinal);
        }
    }
    result.push_back(-1);

    std::fprintf(stderr, "[custom-tracks] section %zu: %u retail + %zu added\n", section_slot(section), retail_count,
                 entries.size());
    return result;
}
} // namespace

std::vector<std::int32_t> build_extended_table(Section section, const std::int32_t* retail_table,
                                               std::size_t table_words) {
    std::scoped_lock lock(g_mutex);
    if (g_rescan_pending) {
        std::fprintf(stderr, "[custom-tracks] applying deferred rescan\n");
        scan_locked(g_directory);
    }
    if (g_replay_tracks.empty() && !dkr::session_content::local_assets_allowed()) {
        const std::vector<Track> vanilla;
        return assemble_table(section, retail_table, vanilla, g_sections, g_resolved_level_ids, table_words);
    }
    return assemble_table(section, retail_table, active_tracks_locked(), g_sections, g_resolved_level_ids, table_words);
}

PreparedTracks prepare_tracks(std::vector<Track> tracks, const std::array<std::vector<std::int32_t>, 7>& tables,
                              Preparation purpose) {
    // Caller supplies canonical order from the frozen manifest. Do not use
    // directory iteration order or the launcher's enabled Track Lab list.
    if (purpose == Preparation::Online) {
        // The existing Tracks-mode guest handles battles, bananas and eggs.
        // Preserve the complete authored header and object maps in the frozen
        // bank. Boss introductions, hubs and cutscenes need other resources.
        std::string blocked;
        for (const auto& track : tracks) {
            for (const auto& entry : track.entries) {
                if (entry.section != Section::LevelHeaders || entry.bytes.size() < 0xC8)
                    continue;
                const auto mode = entry.bytes[0x4C];
                if (!track_select_race_type(mode)) {
                    if (!blocked.empty())
                        blocked += ", ";
                    blocked += track.name + (mode == kRaceTypeBoss ? " (boss level)" : " (unsupported scene)");
                    break;
                }
            }
        }
        if (!blocked.empty())
            throw std::runtime_error("Disable these tracks to host a race or arena online: " + blocked);
    }
    std::set<std::string> identities;
    for (auto& track : tracks) {
        if (track.id.empty() || !identities.insert(track.id).second)
            throw std::runtime_error("Online Track Lab namespace has duplicate or empty identities.");
        track.enabled = true;
    }
    std::array<SectionState, kSectionCount> sections{};
    std::unordered_map<std::string, std::int32_t> resolved;
    // Dependencies first: sprite -> 2D texture, model -> 3D/sprite, then header
    // -> model and both object maps. This never touches the offline globals.
    constexpr Section order[]{Section::Textures3D,  Section::Textures2D, Section::Sprites,     Section::LevelObjectMaps,
                              Section::LevelModels, Section::LevelNames, Section::LevelHeaders};
    for (const auto section : order) {
        const auto& table = tables[section_slot(section)];
        if (table.size() < 2 || table.size() > 32768 || table.back() != -1 || table.front() != 0)
            throw std::runtime_error("Online Track Lab base table is malformed.");
        for (std::size_t i = 1; i + 1 < table.size(); ++i)
            if (table[i] < table[i - 1])
                throw std::runtime_error("Online Track Lab base table is not monotonic.");
        const auto added = enabled_entries(section, tracks);
        if (table.size() - 2 + added.size() > 32766)
            throw std::runtime_error("Online Track Lab namespace exceeds the asset ID range.");
        std::uint64_t bytes = table[table.size() - 2];
        for (const auto* entry : added) {
            bytes += entry->bytes.size();
            if (entry->bytes.empty() || bytes > 64ULL * 1024 * 1024)
                throw std::runtime_error("Online Track Lab section exceeds its bounded address space.");
        }
        (void)assemble_table(section, table.data(), tracks, sections, resolved, table.size());
    }
    if (sections[section_slot(Section::LevelHeaders)].retail_count + tracks.size() > 128)
        throw std::runtime_error("This Game Pak has no more additive level IDs below the game's signed-byte limit.");
    PreparedTracks out;
    for (std::size_t i = 0; i < sections.size(); ++i) {
        const auto& section = sections[i];
        for (const auto& added : section.added) {
            const auto offset = added.offset - section.end_offset;
            auto bytes =
                std::vector<std::uint8_t>(section.blob.begin() + offset, section.blob.begin() + offset + added.size);
            if (i == section_slot(Section::LevelHeaders)) {
                const auto found =
                    std::find_if(tracks.begin(), tracks.end(), [&](const Track& t) { return t.id == added.track_id; });
                if (found == tracks.end())
                    throw std::runtime_error("Online Track Lab header lost its owner.");
                if (bytes.size() < 0xC8 || bytes[0] != kCustomTrackWorld || !bytes[0x4E] || (bytes[0x4E] & ~7U))
                    throw std::runtime_error("Invalid Track Lab world or vehicle mask for " + found->name + ".");
                out.courses.push_back({found->id, found->name, static_cast<std::int32_t>(added.index), bytes[0x4E]});
                // The sixth world is a menu category only. The game indexes
                // fixed five-world save/background arrays; serve Dino Domain.
                bytes[0] = 1;
                for (const auto [at, target, slot] : {std::tuple{0x34, Section::LevelModels, MapSlot::None},
                                                      std::tuple{0x36, Section::LevelObjectMaps, MapSlot::Collectables},
                                                      std::tuple{0xBA, Section::LevelObjectMaps, MapSlot::Structure}}) {
                    const auto& siblings = sections[section_slot(target)].added;
                    const auto sibling = std::find_if(siblings.begin(), siblings.end(), [&](const AddedEntry& s) {
                        return s.track_id == added.track_id && s.slot == slot;
                    });
                    if (sibling != siblings.end()) {
                        bytes[at] = sibling->index >> 8;
                        bytes[at + 1] = sibling->index;
                    }
                }
            }
            out.additions[i].push_back(std::move(bytes));
        }
    }
    for (const auto& course : out.courses) {
        const auto found =
            std::find_if(tracks.begin(), tracks.end(), [&](const Track& t) { return t.id == course.id; });
        const auto model = std::find_if(found->entries.begin(), found->entries.end(),
                                        [](const Entry& e) { return e.section == Section::LevelModels; });
        out.model_arenas.push_back(
            model == found->entries.end() ? -1 : measure_level_model_arena(model->bytes.data(), model->bytes.size()));
        out.model_batches.push_back(
            model == found->entries.end() ? -1 : count_level_model_batches(model->bytes.data(), model->bytes.size()));
    }
    if (out.courses.size() != tracks.size())
        throw std::runtime_error("Each online Track Lab course must contribute exactly one playable header.");
    out.tracks = std::move(tracks);
    return out;
}

const std::uint8_t* payload_for(Section section, std::uint32_t offset, std::int32_t size) {
    std::scoped_lock lock(g_mutex);
    if (g_replay_tracks.empty() && !dkr::session_content::local_assets_allowed())
        return nullptr;
    const SectionState& state = g_sections[section_slot(section)];
    if (!state.built || size <= 0 || offset < state.end_offset) {
        return nullptr; // Retail range: the ROM loader owns it.
    }
    const std::uint64_t relative = static_cast<std::uint64_t>(offset) - state.end_offset;
    if (relative + static_cast<std::uint64_t>(size) > state.blob.size()) {
        std::fprintf(stderr, "[custom-tracks] rejecting out-of-range custom read\n");
        return nullptr;
    }
    return state.blob.data() + relative;
}

std::int32_t sibling_index(Section from, std::uint32_t offset, Section to, MapSlot slot) {
    std::scoped_lock lock(g_mutex);
    if (g_replay_tracks.empty() && !dkr::session_content::local_assets_allowed())
        return -1;
    const SectionState& source = g_sections[section_slot(from)];
    const SectionState& target = g_sections[section_slot(to)];
    if (!source.built || !target.built) {
        return -1;
    }
    for (const AddedEntry& entry : source.added) {
        if (offset < entry.offset || offset >= entry.offset + entry.size) {
            continue;
        }
        if (entry.track_id.empty()) {
            return -1;
        }
        for (const AddedEntry& sibling : target.added) {
            if (sibling.track_id == entry.track_id && sibling.slot == slot) {
                return static_cast<std::int32_t>(sibling.index);
            }
        }
        return -1; // The track supplies nothing for that section and slot.
    }
    return -1; // Not a custom offset.
}

} // namespace dkr::runtime::custom_tracks

namespace {

// Parsing can run on a background importer. Keep the keys in immutable
// storage without dynamically constructed or destructed lookup buckets.
constexpr std::pair<std::string_view, Section> section_names[]{
    {"LEVEL_HEADERS", Section::LevelHeaders},
    {"LEVEL_OBJECT_MAPS", Section::LevelObjectMaps},
    {"LEVEL_NAMES", Section::LevelNames},
    {"LEVEL_MODELS", Section::LevelModels},
    {"TEXTURES_3D", Section::Textures3D},
    {"TEXTURES_2D", Section::Textures2D},
    {"SPRITES", Section::Sprites},
};

bool read_file(const std::filesystem::path& path, std::vector<std::uint8_t>& bytes) {
    // Manifest entries use '/' separators. Windows extended paths do not
    // translate those separators, and a narrow fopen also loses Unicode
    // directory names. Retain the native path for both stat and file I/O.
    auto native_path = path;
    native_path.make_preferred();
    std::error_code code;
    const auto size = std::filesystem::file_size(native_path, code);
    if (code || size == 0 || size > (16U * 1024U * 1024U)) {
        return false;
    }
    std::ifstream file(native_path, std::ios::binary);
    if (!file) {
        return false;
    }
    bytes.resize(static_cast<std::size_t>(size));
    return bool(file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size())));
}

std::string lower_extension(const std::filesystem::path& path) {
    std::string extension = path.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char character) { return static_cast<char>(std::tolower(character)); });
    return extension;
}

// One entry out of a zip, into `bytes`. False when the zip or entry is missing.
// Used for the pack stamp; the payloads a track ships are plain files.
#include "mod_store/store_track_zip.inl"

bool read_zip_entry(const std::filesystem::path& path, const char* name, std::vector<std::uint8_t>& bytes) {
    return StoreReadTrackZipEntry(path, name, bytes);
}

// The textureDigest stamped into a <track>-hd.zip by the Blender export
// (rice_pack.STAMP_NAME). Equal to the track manifest's hdTexturePack digest
// exactly when the pack is from this export of this track.
bool read_hd_pack_digest(const std::filesystem::path& archive, std::string& digest) {
    std::vector<std::uint8_t> bytes;
    if (!read_zip_entry(archive, "dkr-r-track.json", bytes)) {
        return false;
    }
    const nlohmann::json stamp = nlohmann::json::parse(bytes.begin(), bytes.end(), nullptr, false);
    if (stamp.is_discarded() || !stamp.is_object()) {
        return false;
    }
    digest = stamp.value("textureDigest", std::string{});
    return !digest.empty();
}

// Unpacks every entry of `zip_path` under `destination`. Rejects absolute
// paths and `..` so an archive can never write outside the target directory.
bool extract_zip(const std::filesystem::path& path, const std::filesystem::path& destination, std::string& error,
                 std::stop_token stop = {}) {
    return StoreExtractTrackZip(path, destination, error, stop);
}

#include "mod_store/store_track_locator.inl"

// The level header a track ships, if any (the last LEVEL_HEADERS entry).
const Entry* level_header_of(const Track& track) {
    const Entry* header = nullptr;
    for (const Entry& entry : track.entries) {
        if (entry.section == Section::LevelHeaders) {
            header = &entry;
        }
    }
    return header;
}

// The file a music descriptor names. It stays inside the track: no absolute
// path, no "..", and after resolving symlinks it must still be under the
// resolved track directory. It must end in `extension`, exist, be no larger
// than `limit` and have the size the manifest records.
bool resolve_music_file(const std::string& file, const char* extension, std::int64_t recorded, std::uint64_t limit,
                        const std::filesystem::path& root, std::filesystem::path& resolved, std::uint64_t& bytes,
                        std::string& error) {
    if (!dkr::runtime::custom_tracks::files::resolve(root, file, resolved, error))
        return false;
    if (lower_extension(std::filesystem::u8path(file)) != extension) {
        error = "file \"" + file + "\" does not end in " + extension;
        return false;
    }
    std::error_code code;
    bytes = std::filesystem::file_size(resolved, code);
    if (code || bytes == 0 || bytes > limit) {
        error = file + " is empty, unreadable or over " +
                (limit >= 1024U * 1024U ? std::to_string(limit / (1024U * 1024U)) + " MB"
                                        : std::to_string(limit / 1024U) + " KB");
        return false;
    }
    if (recorded != static_cast<std::int64_t>(bytes)) {
        error = file + " is not the size the manifest records; export again";
        return false;
    }
    return true;
}

bool is_sha256_hex(const std::string& digest) {
    return digest.size() == 64 && std::all_of(digest.begin(), digest.end(),
                                              [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}

// The carrier is the song this track's header starts. A descriptor naming
// another would never activate, so the contradiction is refused.
bool check_carrier(std::int64_t carrier, const Track& track, std::uint8_t& out, std::string& error) {
    namespace ct = dkr::runtime::custom_tracks;
    const Entry* header = level_header_of(track);
    if (header == nullptr || header->bytes.size() <= ct::kHeaderInstruments + 1) {
        error = "a track with music must ship a level header";
        return false;
    }
    if (carrier <= 0 || carrier > 255) {
        error = "carrierSequence must be a game song (1-255)";
        return false;
    }
    if (header->bytes[ct::kHeaderMusic] != carrier) {
        error = "carrierSequence " + std::to_string(carrier) + " is not the header's music (" +
                std::to_string(header->bytes[ct::kHeaderMusic]) + ")";
        return false;
    }
    out = static_cast<std::uint8_t>(carrier);
    return true;
}

// manifest.music with format "audio-stream-v1": an MP3 or WAV the runtime
// decodes and mixes over the silent carrier.
bool parse_recording(const nlohmann::json& music, const std::filesystem::path& root, Track& track, std::string& error) {
    namespace ct = dkr::runtime::custom_tracks;
    const auto text = [&music](const char* key) {
        const auto found = music.find(key);
        return found != music.end() && found->is_string() ? found->get<std::string>() : std::string{};
    };
    const auto number = [&music](const char* key, std::int64_t fallback) -> std::int64_t {
        const auto found = music.find(key);
        return found != music.end() && found->is_number_integer() ? found->get<std::int64_t>() : fallback;
    };

    ct::MusicInfo info;
    info.kind = ct::MusicKind::Recording;
    const std::string codec = text("codec");
    const char* extension = nullptr;
    if (codec == "mp3") {
        info.codec = ct::MusicCodec::Mp3;
        extension = ".mp3";
    } else if (codec == "wav") {
        info.codec = ct::MusicCodec::Wav;
        extension = ".wav";
    } else {
        error = "unknown codec \"" + codec + "\"; expected mp3 or wav";
        return false;
    }

    const std::string file = text("file");
    std::filesystem::path resolved;
    if (!resolve_music_file(file, extension, number("bytes", -1), ct::kMaxMusicBytes, root, resolved, info.bytes,
                            error)) {
        return false;
    }
    info.file = resolved;

    // The leading bytes must be the codec claimed. Decoding waits for a race,
    // but a renamed or truncated file is caught here.
    std::array<std::uint8_t, 12> head{};
    {
        std::ifstream in(resolved, std::ios::binary);
        in.read(reinterpret_cast<char*>(head.data()), head.size());
        if (in.gcount() != static_cast<std::streamsize>(head.size())) {
            error = "could not read " + file;
            return false;
        }
    }
    const bool riff = std::memcmp(head.data(), "RIFF", 4) == 0 && std::memcmp(head.data() + 8, "WAVE", 4) == 0;
    const bool mpeg = std::memcmp(head.data(), "ID3", 3) == 0 || (head[0] == 0xFF && (head[1] & 0xE0) == 0xE0);
    if ((info.codec == ct::MusicCodec::Wav && !riff) || (info.codec == ct::MusicCodec::Mp3 && !mpeg)) {
        error = file + " is not a" + std::string(info.codec == ct::MusicCodec::Wav ? " WAV" : "n MP3") + " file";
        return false;
    }

    info.sha256 = text("sha256");
    if (!is_sha256_hex(info.sha256)) {
        error = "sha256 is not 64 lowercase hex digits";
        return false;
    }

    const std::int64_t rate = number("sampleRate", 0);
    const std::int64_t channels = number("channels", 0);
    const std::int64_t frames = number("frames", 0);
    if (rate < 8000 || rate > 192000 || channels < 1 || channels > 2 || frames <= 0) {
        error = "sampleRate, channels or frames is missing or out of range";
        return false;
    }
    info.sample_rate = static_cast<std::uint32_t>(rate);
    info.channels = static_cast<std::uint32_t>(channels);
    info.frames = static_cast<std::uint64_t>(frames);

    const std::int64_t volume = number("volume", 100);
    if (volume < 0 || volume > static_cast<std::int64_t>(ct::kMaxMusicVolume)) {
        error = "volume must be 0-200";
        return false;
    }
    info.volume = static_cast<std::uint32_t>(volume);

    const std::int64_t loop_start = number("loopStartFrame", 0);
    const std::int64_t loop_end = number("loopEndFrame", 0);
    const std::int64_t end = loop_end > 0 ? loop_end : frames;
    if (loop_start < 0 || loop_end < 0 || loop_end > frames || loop_start >= end) {
        error = "the loop does not fit inside the music";
        return false;
    }
    info.loop_start = static_cast<std::uint64_t>(loop_start);
    info.loop_end = static_cast<std::uint64_t>(loop_end);

    // This optional offline presentation setting is independent of the stock
    // mode. Do not change admission or the frozen music player's policy.
    info.stretch_final_lap = text("offlineFinalLap") == "stretch112";
    const std::string final_lap = text("finalLap");
    if (final_lap == "speedup" || final_lap.empty()) {
        info.final_lap_speedup = true;
    } else if (final_lap == "constant") {
        info.final_lap_speedup = false;
    } else {
        error = "unknown finalLap \"" + final_lap + "\"";
        return false;
    }

    if (!check_carrier(number("carrierSequence", 0), track, info.carrier, error)) {
        return false;
    }
    track.music = std::move(info);
    return true;
}

// manifest.music with format "dkr-alcseq-v1": a native sequence the game's
// own player runs. It is read and validated here - structure, loops, back
// references and the 13 KB music buffer - so a song the player would mishandle
// is refused at scan; which programs exist is only known in game, and is
// checked again when the song is copied in.
bool parse_sequence(const nlohmann::json& music, const std::filesystem::path& root, Track& track, std::string& error) {
    namespace ct = dkr::runtime::custom_tracks;
    namespace cm = dkr::runtime::custom_music;
    const auto text = [&music](const char* key) {
        const auto found = music.find(key);
        return found != music.end() && found->is_string() ? found->get<std::string>() : std::string{};
    };
    const auto number = [&music](const char* key, std::int64_t fallback) -> std::int64_t {
        const auto found = music.find(key);
        return found != music.end() && found->is_number_integer() ? found->get<std::int64_t>() : fallback;
    };

    ct::MusicInfo info;
    info.kind = ct::MusicKind::Sequence;
    if (text("bank") != ct::kSequenceBank) {
        error = "unknown instrument bank \"" + text("bank") + "\"; expected " + ct::kSequenceBank;
        return false;
    }
    const std::string file = text("file");
    std::filesystem::path resolved;
    if (!resolve_music_file(file, ".cseq", number("bytes", -1), ct::kMaxSequenceBytes, root, resolved, info.bytes,
                            error)) {
        return false;
    }
    info.file = resolved;
    info.sha256 = text("sha256");
    if (!is_sha256_hex(info.sha256)) {
        error = "sha256 is not 64 lowercase hex digits";
        return false;
    }
    auto bytes = std::make_shared<std::vector<std::uint8_t>>();
    if (!read_file(resolved, *bytes) || bytes->size() != info.bytes) {
        error = "could not read " + file;
        return false;
    }
    const cm::SequenceCheck check = cm::validate_sequence(*bytes);
    if (!check.ok()) {
        error = file + ": " + check.message + " (" + check.code + ")";
        return false;
    }
    info.sequence = std::move(bytes);

    const std::int64_t tempo = number("tempoBpm", 0);
    if (tempo < 1 || tempo > 255) {
        // gSeqSoundTable holds a byte, and the final lap multiplies
        // music_tempo() & 0xFF: a faster song would speed up wrongly.
        error = "tempoBpm must be 1-255";
        return false;
    }
    info.tempo_bpm = static_cast<std::uint8_t>(tempo);
    const std::int64_t volume = number("volume", 110);
    if (volume < 0 || volume > static_cast<std::int64_t>(ct::kMaxSequenceVolume)) {
        // Over 127, base * slider overflows the player's 16-bit volume.
        error = "volume must be 0-127";
        return false;
    }
    info.volume = static_cast<std::uint32_t>(volume);
    const std::int64_t reverb = number("reverb", 1);
    if (reverb < 0 || reverb > 1) {
        error = "reverb must be 0 or 1";
        return false;
    }
    info.reverb = static_cast<std::uint8_t>(reverb);

    if (!check_carrier(number("carrierSequence", 0), track, info.carrier, error)) {
        return false;
    }
    // The header's channel mask is what the race enables when it starts the
    // song (music_dynamic_set); one that disagrees with the descriptor would
    // silently drop parts of the composition.
    const std::int64_t mask = number("channelMask", 0xFFFF);
    const Entry* header = level_header_of(track);
    const std::uint16_t header_mask = static_cast<std::uint16_t>((header->bytes[ct::kHeaderInstruments] << 8) |
                                                                 header->bytes[ct::kHeaderInstruments + 1]);
    if (mask < 0 || mask > 0xFFFF || mask != header_mask) {
        error = "channelMask " + std::to_string(mask) + " is not the header's instruments (" +
                std::to_string(header_mask) + ")";
        return false;
    }
    info.channel_mask = static_cast<std::uint16_t>(mask);
    track.music = std::move(info);
    return true;
}

// Reads manifest.music into track.music. The descriptor is the addon's
// (dkrmap.TrackPackage.set_music / set_sequence); everything it states that
// the runtime acts on is checked here, so a bad package is named at scan
// rather than going silent at the starting line. Needs the track's header
// already parsed: the carrier must be the song that header actually starts.
bool parse_music(const nlohmann::json& music, const std::filesystem::path& root, Track& track, std::string& error) {
    namespace ct = dkr::runtime::custom_tracks;
    if (!music.is_object()) {
        error = "the descriptor is not an object";
        return false;
    }
    const auto format = music.find("format");
    const std::string name = format != music.end() && format->is_string() ? format->get<std::string>() : std::string{};
    if (name == ct::kMusicFormat) {
        return parse_recording(music, root, track, error);
    }
    if (name == ct::kSequenceFormat) {
        return parse_sequence(music, root, track, error);
    }
    error = "unknown format \"" + name + "\"";
    return false;
}

// Parses one unpacked track. `.dkrmap` archives are unpacked into this form by
// the importer; the directory form is also what an author edits in place, so
// reload() can pick up an editor's save without a repack.
bool parse_track(const std::filesystem::path& input_root, Track& track, std::string& error, bool reviewed = false) {
    const auto root = dkr::runtime::custom_tracks::files::storage(input_root);
    std::vector<std::uint8_t> manifest_bytes;
    if (!read_file(root / "manifest.json", manifest_bytes)) {
        error = "manifest.json is missing or unreadable";
        return false;
    }

    nlohmann::json manifest = nlohmann::json::parse(manifest_bytes.begin(), manifest_bytes.end(), nullptr, false);
    if (manifest.is_discarded() || !manifest.is_object()) {
        error = "manifest.json is not valid JSON";
        return false;
    }
    // Schema 2 is schema 1 plus a "music" descriptor, and only a package that
    // carries music uses it - so a runtime that predates music refuses such a
    // track instead of quietly playing the carrier song in its place.
    if (!reviewed &&
        (manifest.contains("includedMagicCodes") || manifest.value("schemaVersion", nlohmann::json{}) == 3)) {
        error = "Included Magic Codes require separate review before installation.";
        return false;
    }
    if (!manifest.contains("schemaVersion") || !manifest.at("schemaVersion").is_number_integer() ||
        (reviewed ? (manifest.at("schemaVersion") != 3 || !manifest.contains("includedMagicCodes"))
                  : (manifest.at("schemaVersion") != 1 && manifest.at("schemaVersion") != 2))) {
        error = "unsupported schemaVersion";
        return false;
    }
    const int schema = manifest.at("schemaVersion").get<int>();
    if (!reviewed && (schema == 2) != manifest.contains("music")) {
        error = schema == 2 ? "schemaVersion 2 without a music descriptor" : "a music descriptor needs schemaVersion 2";
        return false;
    }

    track.id = manifest.value("id", std::string{});
    track.name = manifest.value("name", track.id);
    track.ai_routes.clear();
    if (manifest.contains("aiRoutes")) {
        const auto& routes = manifest.at("aiRoutes");
        if (!routes.is_array() || routes.size() > 63) {
            error = "Invalid AI routes";
            return false;
        }
        int last = 0;
        for (const auto& row : routes) {
            if (!row.is_array() || row.size() != 6 || !std::all_of(row.begin(), row.end(), [](const auto& v) {
                    return v.is_number_integer() && v >= -20 && v <= 127;
                })) {
                error = "Invalid AI route settings";
                return false;
            }
            dkr::track_lab::RouteRule rule{row[0], row[1], row[2], row[3], row[4], row[5]};
            if (!rule.valid() || rule.first <= last) {
                error = "Invalid or overlapping AI route";
                return false;
            }
            track.ai_routes.push_back(rule);
            last = rule.rejoin;
        }
    }
    track.author = manifest.value("author", std::string{});
    track.source = root;
    if (track.id.empty()) {
        error = "manifest.json has no id";
        return false;
    }

    // Informational: the exporter records which <track>-hd.zip it wrote beside
    // the package, and the digest both files carry. Read the keys it knows and
    // nothing else. The file names a sibling, so it must be a bare filename.
    const auto hd = manifest.find("hdTexturePack");
    if (hd != manifest.end() && hd->is_object()) {
        const std::string file = hd->value("file", std::string{});
        if (!file.empty() && file.find("..") == std::string::npos && file.find('/') == std::string::npos &&
            file.find('\\') == std::string::npos) {
            track.hd_pack_file = file;
            track.hd_pack_digest = hd->value("textureDigest", std::string{});
        }
    }

    const auto adds = manifest.find("adds");
    if (adds == manifest.end() || !adds->is_array() || adds->empty()) {
        error = "manifest.json adds nothing";
        return false;
    }
    for (const auto& item : *adds) {
        const auto name = item.value("section", std::string{});
        const auto named = std::find_if(std::begin(section_names), std::end(section_names),
                                        [&](const auto& pair) { return pair.first == name; });
        if (named == std::end(section_names)) {
            error = "unknown section in adds";
            return false;
        }
        Entry entry;
        entry.section = named->second;

        // A level spawns from two object maps with different roles, so a
        // payload for that section has to say which one it is. Refusing the
        // ambiguous case is deliberate: a merged map silently spawns
        // checkpoints and spawn points as collectables while the retail
        // structure map keeps running alongside it.
        if (entry.section == Section::LevelObjectMaps) {
            const std::string slot = item.value("slot", std::string{});
            if (slot == "structure") {
                entry.slot = MapSlot::Structure;
            } else if (slot == "collectables") {
                entry.slot = MapSlot::Collectables;
            } else {
                error = slot.empty() ? "a LEVEL_OBJECT_MAPS entry needs \"slot\": "
                                       "\"structure\" or \"collectables\""
                                     : "unknown object map slot \"" + slot + "\"";
                return false;
            }
        }
        const std::string file = item.value("file", std::string{});
        // Keep payloads inside the track directory: a manifest must not be
        // able to name an arbitrary path on the user's machine.
        std::filesystem::path payload;
        if (!dkr::runtime::custom_tracks::files::resolve(root, file, payload, error))
            return false;
        if (!read_file(payload, entry.bytes)) {
            error = "could not read " + file;
            return false;
        }

        // A texture payload is the one kind the loader reads before it knows
        // how big it is, and material_init reads how to draw it - format,
        // render mode, frame count - out of its own headers. See
        // inspect_texture_payload.
        if (entry.section == Section::Textures3D) {
            dkr::runtime::custom_tracks::TextureInfo info;
            std::string reason;
            if (!dkr::runtime::custom_tracks::inspect_texture_payload(entry.bytes, info, reason)) {
                error = file + ": " + reason;
                return false;
            }
            track.textures.push_back(info);
        }
        // The minimap's picture is a texture like any other to load_texture,
        // and its sprite is copied whole into a fixed buffer.
        if (entry.section == Section::Textures2D) {
            dkr::runtime::custom_tracks::TextureInfo info;
            std::string reason;
            if (!dkr::runtime::custom_tracks::inspect_texture_payload(entry.bytes, info, reason)) {
                error = file + ": " + reason;
                return false;
            }
            track.textures_2d.push_back(info);
        }
        if (entry.section == Section::LevelObjectMaps) {
            std::string reason;
            if (!dkr::runtime::custom_tracks::inspect_object_map_payload(entry.bytes, reason)) {
                error = file + ": " + reason;
                return false;
            }
        }
        if (entry.section == Section::Sprites) {
            dkr::runtime::custom_tracks::SpriteInfo info;
            std::string reason;
            if (!dkr::runtime::custom_tracks::inspect_sprite_payload(entry.bytes, info, reason)) {
                error = file + ": " + reason;
                return false;
            }
            track.sprites.push_back(info);
        }
        track.entries.push_back(std::move(entry));
    }

    // A placeholder that names more than the track ships would resolve to
    // nothing, and the HUD would draw some other sprite or texture in its
    // place. Refuse it here, where the author can be told which.
    for (std::size_t index = 0; index < track.sprites.size(); ++index) {
        const auto& sprite = track.sprites[index];
        const std::int32_t base = sprite.base_texture;
        if (base < dkr::runtime::custom_tracks::kCustomTexture2DIdBase) {
            continue;
        }
        const std::int32_t first = base - dkr::runtime::custom_tracks::kCustomTexture2DIdBase;
        if (first >= dkr::runtime::custom_tracks::kCustomTexture2DIdCount ||
            static_cast<std::size_t>(first) + sprite.textures > track.textures_2d.size()) {
            error = "sprite " + std::to_string(index + 1U) +
                    " draws the track's "
                    "2D texture " +
                    std::to_string(first + 1) +
                    " onward, and "
                    "the track ships " +
                    std::to_string(track.textures_2d.size());
            return false;
        }
    }
    for (const Entry& entry : track.entries) {
        if (entry.section != Section::LevelModels) {
            continue;
        }
        const std::int64_t named = dkr::runtime::custom_tracks::model_minimap_sprite(entry.bytes);
        if (named < dkr::runtime::custom_tracks::kCustomSpriteIdBase ||
            named >=
                dkr::runtime::custom_tracks::kCustomSpriteIdBase + dkr::runtime::custom_tracks::kCustomSpriteIdCount) {
            continue;
        }
        const std::int64_t ordinal = named - dkr::runtime::custom_tracks::kCustomSpriteIdBase;
        if (static_cast<std::size_t>(ordinal) >= track.sprites.size()) {
            error = "the model names minimap sprite " + std::to_string(ordinal + 1) +
                    " of the track's own, and the "
                    "track ships " +
                    std::to_string(track.sprites.size()) + " - its minimap would point nowhere";
            return false;
        }
    }

    if (manifest.contains("enhancedWater")) {
        dkr::runtime::water::enhanced::Metadata appearance;
        if (!dkr::runtime::water::enhanced::parse_metadata(manifest["enhancedWater"], appearance, error)) {
            error = "enhancedWater: " + error;
            return false;
        }
        track.water = appearance;
    }

    if (manifest.contains("music") && !parse_music(manifest["music"], root, track, error)) {
        error = "music: " + error;
        return false;
    }

    // A hub's exits may lead to other .dkrmap tracks. Their level ids exist only
    // once the installed set is known, so the package names the track and the
    // byte to fill in; see level_links_for_object_map().
    if (manifest.contains("levelLinks")) {
        const auto& links = manifest["levelLinks"];
        if (!links.is_array() || links.size() > 255) {
            error = "levelLinks must be an array of at most 255 links";
            return false;
        }
        for (const auto& link : links) {
            if (!link.is_object() || !link.contains("slot") || !link["slot"].is_string() || !link.contains("offset") ||
                !link["offset"].is_number_unsigned() || !link.contains("track") || !link["track"].is_string()) {
                error = "levelLinks entries need slot, offset and track";
                return false;
            }
            LevelLink parsed;
            const auto slot = link["slot"].get<std::string>();
            if (slot == "structure") {
                parsed.slot = MapSlot::Structure;
            } else if (slot == "collectables") {
                parsed.slot = MapSlot::Collectables;
            } else {
                error = "levelLinks slot must be structure or collectables";
                return false;
            }
            const auto offset = link["offset"].get<std::uint64_t>();
            // Past the 16-byte map header, inside the game's object map buffer.
            if (offset < 0x10U || offset >= dkr::runtime::custom_tracks::kObjectMapBufferBytes) {
                error = "levelLinks offset " + std::to_string(offset) + " is outside an object map";
                return false;
            }
            parsed.offset = static_cast<std::uint32_t>(offset);
            parsed.track = link["track"].get<std::string>();
            if (parsed.track.empty()) {
                error = "levelLinks track is empty";
                return false;
            }
            track.level_links.push_back(std::move(parsed));
        }
    }

    // A header carries 0 in both object map fields, because the real indices
    // are assigned at load. That is only safe when both are patched: 0 is a
    // valid index, not "no map", so an unpatched field makes the game spawn
    // some other level's layer over this track - which hangs it. Refuse the
    // package rather than let it load and freeze.
    const Entry* header = nullptr;
    for (const Entry& entry : track.entries) {
        if (entry.section == Section::LevelHeaders) {
            header = &entry;
        }
    }
    if (header != nullptr) {
        const auto supplies = [&track](MapSlot slot) {
            return std::any_of(track.entries.begin(), track.entries.end(), [slot](const Entry& e) {
                return e.section == Section::LevelObjectMaps && e.slot == slot;
            });
        };
        // Reading the authored value matters: a header carrying a real retail
        // index needs no payload and is perfectly valid. Only a zero is
        // dangerous, and only when nothing will overwrite it.
        const auto field_at = [header](std::size_t offset) -> int {
            if (header->bytes.size() < offset + 2U) {
                return -1; // Too short to contain it; nothing to judge.
            }
            return (header->bytes[offset] << 8) | header->bytes[offset + 1];
        };
        struct Check {
            std::size_t offset;
            MapSlot slot;
            const char* name;
        };
        for (const Check& check :
             {Check{0x36, MapSlot::Collectables, "collectables"}, Check{0xBA, MapSlot::Structure, "structure"}}) {
            if (field_at(check.offset) == 0 && !supplies(check.slot)) {
                error = std::string("the header leaves its ") + check.name +
                        " object map at 0 and the track supplies none; 0 is "
                        "object map 0, not \"no map\", so the game would spawn "
                        "another level's objects";
                return false;
            }
        }
    }
    return true;
}

} // namespace

namespace dkr::runtime::custom_tracks {

bool inspect_package(const std::filesystem::path& directory, Track& track, std::string& error) {
    try {
        return parse_track(directory, track, error);
    } catch (const nlohmann::json::exception&) {
        error = "manifest.json contains a field of the wrong type";
        return false;
    }
}

namespace {

std::filesystem::path working_setting_file() {
    // Beside the install directory, so it lives with the rest of the
    // configuration rather than in the tracks folder it points away from.
    return g_directory.empty() ? std::filesystem::path{} : g_directory.parent_path() / "custom-tracks-path.txt";
}

std::filesystem::path state_setting_file() {
    return g_directory.empty() ? std::filesystem::path{} : g_directory.parent_path() / "custom-tracks-state.txt";
}

std::filesystem::path selection_setting_file() {
    return g_directory.empty() ? std::filesystem::path{} : g_directory.parent_path() / "custom-tracks-enabled.json";
}

void load_selection_locked() {
    g_disabled_tracks.clear();
    g_selection_error.clear();
    const auto file = selection_setting_file();
    if (file.empty())
        return;
    std::error_code code;
    const auto status = std::filesystem::symlink_status(file, code);
    if (status.type() == std::filesystem::file_type::not_found)
        return;
    if (code || !std::filesystem::is_regular_file(status)) {
        g_selection_error = "The saved track selection could not be read.";
        return;
    }
    std::vector<std::uint8_t> bytes;
    const auto size = std::filesystem::file_size(file, code);
    if (code || size > 1024U * 1024U || !read_file(file, bytes)) {
        g_selection_error = "The saved track selection could not be read.";
        return;
    }
    const auto settings = nlohmann::json::parse(bytes.begin(), bytes.end(), nullptr, false);
    if (!settings.is_object() || !settings.contains("schemaVersion") || settings["schemaVersion"] != 1 ||
        !settings.contains("disabled") || !settings["disabled"].is_array()) {
        g_selection_error = "The saved track selection needs repair. Its file was kept.";
        return;
    }
    for (const auto& id : settings["disabled"]) {
        if (!id.is_string() || id.get_ref<const std::string&>().empty()) {
            g_disabled_tracks.clear();
            g_selection_error = "The saved track selection needs repair. Its file was kept.";
            return;
        }
        g_disabled_tracks.insert(id.get<std::string>());
    }
}

bool save_selection_locked(const std::set<std::string>& disabled, std::string& error) {
    if (!g_selection_error.empty()) {
        error = g_selection_error;
        return false;
    }
    const auto file = selection_setting_file();
    if (file.empty()) {
        error = "The track library is not ready yet.";
        return false;
    }
    const auto text = nlohmann::json{{"schemaVersion", 1}, {"disabled", disabled}}.dump(2) + '\n';
    if (text.size() > 1024U * 1024U) {
        error = "The saved track selection is too large.";
        return false;
    }
    std::error_code code;
    const auto status = std::filesystem::symlink_status(file, code);
    if (status.type() != std::filesystem::file_type::not_found && (code || !std::filesystem::is_regular_file(status))) {
        error = "The track selection must be an ordinary local file.";
        return false;
    }
    const auto temp =
        file.parent_path() / (".custom-tracks-selection-" +
                              std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".tmp");
    bool written = false;
#if defined(_WIN32)
    const auto attributes = GetFileAttributesW(file.c_str());
    if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
        error = "The track selection must be an ordinary local file.";
        return false;
    }
    HANDLE output = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (output != INVALID_HANDLE_VALUE) {
        DWORD count = 0;
        written = WriteFile(output, text.data(), static_cast<DWORD>(text.size()), &count, nullptr) &&
                  count == text.size() && FlushFileBuffers(output);
        CloseHandle(output);
        if (written)
            written = MoveFileExW(temp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    }
#else
    const int output = open(temp.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
    if (output >= 0) {
        std::size_t count = 0;
        while (count < text.size()) {
            const auto n = write(output, text.data() + count, text.size() - count);
            if (n < 0 && errno == EINTR)
                continue;
            if (n <= 0)
                break;
            count += static_cast<std::size_t>(n);
        }
        written = count == text.size() && fsync(output) == 0;
        close(output);
        if (written) {
            std::filesystem::rename(temp, file, code);
            written = !code;
        }
    }
#endif
    if (!written) {
        std::filesystem::remove(temp, code);
        error = "Could not save the track selection. Its existing state was kept.";
        return false;
    }
    return true;
}

} // namespace

// The armed track and the auto-boot setting outlive the process: the relaunch
// that publishes a just-installed track's textures has to land back on it.
// Both assume g_mutex is held.
void save_state_locked() {
    const std::filesystem::path file = state_setting_file();
    if (file.empty()) {
        return;
    }
    std::error_code code;
    if (g_armed_track.empty() && !g_auto_boot) {
        std::filesystem::remove(file, code);
        return;
    }
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!out) {
        return;
    }
    out << "armed=" << g_armed_track << "\n"
        << "auto_boot=" << (g_auto_boot ? 1 : 0) << "\n";
}

void load_state_locked() {
    std::vector<std::uint8_t> bytes;
    if (!read_file(state_setting_file(), bytes)) {
        return;
    }
    const std::string text(bytes.begin(), bytes.end());
    std::size_t pos = 0;
    while (pos < text.size()) {
        std::size_t end = text.find('\n', pos);
        if (end == std::string::npos) {
            end = text.size();
        }
        std::string line = text.substr(pos, end - pos);
        pos = end + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) {
            line.pop_back();
        }
        if (line.rfind("armed=", 0) == 0) {
            g_armed_track = line.substr(6);
        } else if (line.rfind("auto_boot=", 0) == 0) {
            g_auto_boot = line.substr(10) == "1";
        }
    }
}

namespace {

// A power loss between the two renames leaves the last complete installation
// beside a potentially incomplete .partial. Only restore a valid old copy, and
// only when the live name is absent. Never promote or discard the partial here.
void recover_interrupted_install(std::filesystem::directory_entry& item) {
    const auto& backup = item.path();
    if (backup.extension() != ".previous")
        return;
    const auto live = backup.parent_path() / backup.stem();
    std::error_code ec;
    if (live.extension() != ".dkrmap" || !std::filesystem::is_directory(item.symlink_status(ec)) ||
        std::filesystem::symlink_status(live, ec).type() != std::filesystem::file_type::not_found)
        return;
#if defined(_WIN32)
    const auto attributes = GetFileAttributesW(backup.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_REPARSE_POINT))
        return;
#endif
    Track old;
    std::string error;
    if (!inspect_package(backup, old, error)) {
        std::fprintf(stderr, "[custom-tracks] left interrupted install in place: %s\n", error.c_str());
        return;
    }
    std::filesystem::rename(backup, live, ec);
    if (ec) {
        std::fprintf(stderr, "[custom-tracks] could not restore interrupted install: %s\n", ec.message().c_str());
        return;
    }
    item.assign(live, ec);
    std::fprintf(stderr, "[custom-tracks] restored previous installation of %s\n", old.id.c_str());
}

// Appends every *.dkrmap in one directory. Called for the install directory
// and, when set, for the author's working directory.
void scan_one(const std::filesystem::path& directory, const char* label) {
    std::error_code code;
    if (directory.empty() || !std::filesystem::is_directory(directory, code)) {
        return;
    }
    // Filesystems enumerate entries differently. Assign appended asset indices
    // in a stable order on Windows and Linux, preserving installed-first
    // precedence over the author's working folder.
    std::vector<std::filesystem::directory_entry> items;
    for (std::filesystem::directory_iterator it(directory, code), end; !code && it != end; it.increment(code))
        items.push_back(*it);
    // Finish enumeration before renaming. Never modify the author's source folder.
    if (directory == g_directory)
        for (auto& item : items)
            recover_interrupted_install(item);
    std::sort(items.begin(), items.end(), [](const auto& a, const auto& b) {
        return a.path().filename().generic_u8string() < b.path().filename().generic_u8string();
    });
    for (const auto& item : items) {
        if (item.path().extension() != ".dkrmap" || !item.is_directory(code)) {
            continue;
        }
        Track track;
        std::string error;
        if (!inspect_package(item.path(), track, error)) {
            std::fprintf(stderr, "[custom-tracks] skipped %s: %s\n", item.path().filename().string().c_str(),
                         error.c_str());
            continue;
        }
        // Only library scanning reads local activation. Online pure
        // inspection must not let an offline sidecar alter the host manifest.
        const auto marker = item.path() / ".online-keep-state";
        if (std::filesystem::exists(marker, code)) {
            track.kept_online = true;
            track.enabled = false;
            if (std::filesystem::is_regular_file(std::filesystem::symlink_status(marker, code)) && !code) {
                std::ifstream state(marker, std::ios::binary);
                char value = 0, extra = 0;
                if (state.get(value) && !state.get(extra))
                    track.enabled = value == '1';
            }
        }
        if (!track.kept_online)
            track.enabled = g_selection_error.empty() && !g_disabled_tracks.contains(track.id);
        if (!track.textures.empty()) {
            std::size_t translucent = 0;
            std::size_t animated = 0;
            for (const auto& texture : track.textures) {
                translucent += texture.translucent ? 1U : 0U;
                animated += texture.frames > 1U ? 1U : 0U;
            }
            std::fprintf(stderr,
                         "[custom-tracks] %s ships %zu texture(s): %zu "
                         "see-through, %zu animated\n",
                         track.id.c_str(), track.textures.size(), translucent, animated);
        }

        // Resolve the HD pack sibling against the folder this track was read
        // from. For an installed copy that folder is the install directory and
        // the pack is not there - install() handed it to the importer already;
        // for a working folder the sibling the exporter just wrote is present.
        if (!track.hd_pack_file.empty()) {
            const std::filesystem::path sibling = item.path().parent_path() / track.hd_pack_file;
            std::error_code sib;
            if (std::filesystem::is_regular_file(sibling, sib)) {
                std::string digest;
                if (read_hd_pack_digest(sibling, digest) && digest == track.hd_pack_digest &&
                    !track.hd_pack_digest.empty()) {
                    track.hd_pack_sibling = sibling;
                } else {
                    track.hd_pack_sibling_mismatch = true;
                }
            }
        }

        // Ids key every cross-reference: which level a track resolves to, and
        // which object map a header is pointed at. Two tracks sharing one id
        // make those lookups pick an arbitrary winner, so a header can end up
        // aimed at the other copy's maps. Importing a track that is also being
        // watched in a working folder produces exactly that pair, so refuse
        // the duplicate rather than load it.
        const auto clash = std::find_if(g_tracks.begin(), g_tracks.end(),
                                        [&track](const Track& existing) { return existing.id == track.id; });
        if (clash != g_tracks.end()) {
            std::fprintf(stderr,
                         "[custom-tracks] skipped %s: id \"%s\" is already "
                         "loaded from %s\n",
                         item.path().filename().string().c_str(), track.id.c_str(), clash->source.string().c_str());
            continue;
        }

        std::fprintf(stderr, "[custom-tracks] loaded %s by %s (%s)\n", track.name.c_str(),
                     track.author.empty() ? "unknown" : track.author.c_str(), label);
        g_tracks.push_back(std::move(track));
    }
}

} // namespace

void scan(const std::filesystem::path& directory) {
    std::scoped_lock lock(g_mutex);
    scan_locked(directory);
}

void scan_locked(const std::filesystem::path& directory) {
    g_rescan_pending = false;
    g_directory = directory;
    g_tracks.clear();
    g_resolved_level_ids.clear();

    // Restore the author's working directory before scanning so a restart
    // keeps reading wherever they pointed it.
    if (g_working_directory.empty()) {
        std::vector<std::uint8_t> stored;
        if (read_file(working_setting_file(), stored) && !stored.empty()) {
            std::string text(stored.begin(), stored.end());
            while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) {
                text.pop_back();
            }
            g_working_directory = std::filesystem::u8path(text);
        }
    }

    // Restore the armed track and auto-boot setting for the same reason: a
    // relaunch is how a just-installed track's textures get published.
    load_state_locked();
    load_selection_locked();
    if (!g_selection_error.empty())
        std::fprintf(stderr, "[custom-tracks] %s\n", g_selection_error.c_str());

    if (g_lab_preview) {
        g_tracks.push_back(*g_lab_preview);
        return;
    }
    scan_one(directory, "installed");
    if (g_working_directory != directory) {
        scan_one(g_working_directory, "working folder");
    }
}

static bool mount_preview(const std::filesystem::path& zip, const std::filesystem::path& scratch, std::string& error,
                          int vehicle, std::span<const std::uint8_t> reviewed) {
    if (!dkr::session_content::local_assets_allowed()) {
        error = "Leave online play before testing.";
        return false;
    }
    std::error_code ec;
    if (!std::filesystem::create_directories(scratch, ec)) {
        error = "Could not create a fresh test folder.";
        return false;
    }
    struct PendingPreview {
        const std::filesystem::path& scratch;
        bool retained{};
        ~PendingPreview() {
            if (!retained) {
                std::error_code ignored;
                std::filesystem::remove_all(scratch, ignored);
            }
        }
    } pending{scratch};
    if (!StoreExtractTrackZip(zip, scratch, error, {}, reviewed))
        return false;
    std::filesystem::path package;
    for (std::filesystem::directory_iterator it(scratch, ec), end; !ec && it != end; it.increment(ec)) {
        if (it->path().extension() == ".dkrmap" && it->is_directory(ec)) {
            if (!package.empty()) {
                error = "Choose a single track ZIP to test.";
                return false;
            }
            package = it->path();
        }
    }
    if (ec || package.empty()) {
        error = "The ZIP needs one .dkrmap folder at its top level.";
        return false;
    }
    Track candidate;
    if (!parse_track(package, candidate, error, !reviewed.empty()))
        return false;
    // Only the pending offline copy participates in this drive. Keep the
    // exported ZIP, the installed package and the review payload unchanged.
    if (vehicle != -1) {
        auto header = std::find_if(candidate.entries.begin(), candidate.entries.end(),
                                   [](const Entry& e) { return e.section == Section::LevelHeaders; });
        if (vehicle < 0 || vehicle > 2 || header == candidate.entries.end() || header->bytes.size() < 0xc8 ||
            !track_select_race_type(header->bytes[0x4c]) || !(header->bytes[0x4e] & (1 << vehicle))) {
            error = "Choose a vehicle allowed by the course and build the ZIP again.";
            return false;
        }
        header->bytes[0x4d] = static_cast<std::uint8_t>(vehicle);
    }
    std::scoped_lock lock(g_mutex);
    if (g_lab_preview || g_directory.empty()) {
        error = "Wait for the track library to finish loading.";
        return false;
    }
    candidate.enabled = true;
    g_lab_preview = std::move(candidate);
    g_lab_started = false;
    g_tracks.assign(1, *g_lab_preview);
    pending.retained = true;
    g_resolved_level_ids.clear();
    return true;
}

bool begin_lab_preview(const std::filesystem::path& zip, const std::filesystem::path& scratch, std::string& error,
                       int vehicle) try {
    return mount_preview(zip, scratch, error, vehicle, {});
} catch (const std::exception& e) {
    error = e.what();
    return false;
}

bool begin_included_preview(std::span<const std::uint8_t> bytes, const std::filesystem::path& scratch,
                            std::string& error) {
    return !bytes.empty() && mount_preview({}, scratch, error, -1, bytes);
}

bool lab_preview_active() {
    std::scoped_lock lock(g_mutex);
    return g_lab_preview.has_value();
}

bool end_lab_preview() {
    std::scoped_lock lock(g_mutex);
    if (!g_lab_preview)
        return false;
    const bool started = g_lab_started;
    g_lab_preview.reset();
    g_lab_started = false;
    scan_locked(g_directory);
    return started;
}

void set_working_directory(const std::filesystem::path& directory) {
    {
        std::scoped_lock lock(g_mutex);
        g_working_directory = directory;
        const std::filesystem::path setting = working_setting_file();
        if (!setting.empty()) {
            std::error_code code;
            if (directory.empty()) {
                std::filesystem::remove(setting, code);
            } else {
                const auto utf8 = directory.u8string();
                const std::string text(utf8.begin(), utf8.end());
                std::ofstream out(setting, std::ios::binary);
                out.write(text.data(), static_cast<std::streamsize>(text.size()));
            }
        }
        std::fprintf(stderr, "[custom-tracks] working folder %s\n",
                     directory.empty() ? "cleared" : directory.string().c_str());
    }
    reload();
}

std::filesystem::path working_directory() {
    std::scoped_lock lock(g_mutex);
    return g_working_directory;
}

std::filesystem::path directory() {
    std::scoped_lock lock(g_mutex);
    return g_directory;
}

void discard_install_temp(const std::filesystem::path& temp_root) {
    if (temp_root.empty()) {
        return;
    }
    std::error_code code;
    std::filesystem::remove_all(temp_root, code);
}

// A zip without a *.dkrmap folder installs under its manifest id, so the id
// must be one plain folder name: no separators, drive colon, dot names or
// characters Windows refuses. Ids already installed are not re-checked.
static bool valid_folder_id(const std::string& id) {
    if (id.empty() || id == "." || id == ".." || id.back() == '.' || id.back() == ' ') {
        return false;
    }
    return std::none_of(id.begin(), id.end(),
                        [](unsigned char c) { return c < 0x20 || std::strchr("/\\:<>\"|?*", c) != nullptr; });
}

bool install(const std::filesystem::path& source, std::string& error, InstallOutcome* outcome) {
    dkr::storage::Activity storage_activity;
    std::scoped_lock installing(g_install_mutex);
    std::filesystem::path destination_root;
    {
        std::scoped_lock lock(g_mutex);
        destination_root = g_directory;
    }
    if (destination_root.empty()) {
        error = "Custom tracks have no install directory yet.";
        return false;
    }

    std::error_code code;

    // A track arrives one of three ways: the .dkrmap folder itself, a .zip of
    // that folder, or a .zip that also wraps the <track>-hd.zip beside it. The
    // zip forms are unpacked to a temp directory and handled as the folder
    // case; the wrapped pack, when present, is reported for the caller to
    // import before it calls discard_install_temp().
    std::filesystem::path track_dir = source;
    std::filesystem::path temp_root;
    std::filesystem::path wrapped_hd_pack;

    if (std::filesystem::is_regular_file(source, code) && lower_extension(source) == ".zip") {
        temp_root =
            destination_root.parent_path() /
            (".custom-track-import-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        if (!std::filesystem::create_directories(temp_root, code)) {
            error = "Could not create a temporary folder for the track.";
            return false;
        }
        std::string extract_error;
        if (!extract_zip(source, temp_root, extract_error)) {
            discard_install_temp(temp_root);
            error = "That .zip is not a track: " + extract_error + ".";
            return false;
        }
        if (!locate_unpacked_track(temp_root, track_dir, wrapped_hd_pack, &extract_error)) {
            discard_install_temp(temp_root);
            error = extract_error.empty() ? "That .zip does not contain a .dkrmap track." : extract_error;
            return false;
        }
    } else if (!std::filesystem::is_directory(source, code)) {
        error = "A track is a .dkrmap folder or a .zip of one.";
        return false;
    } else if (source.extension() != ".dkrmap") {
        error = "That folder is not named *.dkrmap.";
        return false;
    }

    if (!std::filesystem::is_regular_file(track_dir / "manifest.json", code)) {
        discard_install_temp(temp_root);
        error = "That track has no manifest.json.";
        return false;
    }

    // Parse before copying so a broken track is rejected rather than installed
    // and then reported as skipped on the next scan.
    Track probe;
    if (!inspect_package(track_dir, probe, error)) {
        discard_install_temp(temp_root);
        return false;
    }

    // A zip's inner folder can be named anything; fall back to the manifest id.
    if (track_dir.extension() != ".dkrmap" && !valid_folder_id(probe.id)) {
        discard_install_temp(temp_root);
        error = "That track's manifest id can't be used as a folder name.";
        return false;
    }
    const std::string folder_name =
        track_dir.extension() == ".dkrmap" ? track_dir.filename().string() : probe.id + ".dkrmap";
    const std::filesystem::path destination = destination_root / folder_name;
    std::filesystem::create_directories(destination_root, code);
    // Copy beside the installed track and swap it in, so a failed copy keeps
    // the old one. Neither side name ends in .dkrmap, so scans skip leftovers.
    const std::filesystem::path staged = destination_root / (folder_name + ".partial");
    const std::filesystem::path previous = destination_root / (folder_name + ".previous");
    std::error_code ignored;
    std::filesystem::remove_all(staged, ignored);
    std::filesystem::copy(track_dir, staged, std::filesystem::copy_options::recursive, code);
    if (code) {
        std::filesystem::remove_all(staged, ignored);
        discard_install_temp(temp_root);
        error = "Could not copy the track: " + code.message();
        return false;
    }
    // A concurrent rescan must not recover the backup mid-swap.
    std::unique_lock publishing(g_mutex);
    const bool replacing = std::filesystem::exists(destination, code);
    if (!code && replacing) {
        std::filesystem::remove_all(previous, ignored);
        std::filesystem::rename(destination, previous, code);
    }
    if (!code)
        std::filesystem::rename(staged, destination, code);
    if (code) {
        if (replacing && !std::filesystem::exists(destination, ignored)) {
            std::filesystem::rename(previous, destination, ignored);
        }
        std::filesystem::remove_all(staged, ignored);
        discard_install_temp(temp_root);
        error = "Could not replace the installed track: " + code.message();
        return false;
    }
    publishing.unlock();
    if (replacing)
        std::filesystem::remove_all(previous, ignored);

    if (outcome != nullptr) {
        *outcome = InstallOutcome{};
        outcome->track_id = probe.id;
        outcome->hd_pack_digest = probe.hd_pack_digest;
        if (!probe.hd_pack_file.empty()) {
            // Beside the source on disk, or lifted out of the wrapper zip.
            const std::filesystem::path sibling =
                wrapped_hd_pack.empty() ? source.parent_path() / probe.hd_pack_file : wrapped_hd_pack;
            std::string digest;
            if (std::filesystem::is_regular_file(sibling, code)) {
                if (read_hd_pack_digest(sibling, digest) && !probe.hd_pack_digest.empty() &&
                    digest == probe.hd_pack_digest) {
                    outcome->hd_pack_archive = sibling;
                    // The caller imports from here, then cleans the temp up.
                    outcome->temp_root = temp_root;
                    temp_root.clear();
                } else {
                    outcome->hd_pack_mismatch = true;
                }
            }
        }
    }

    discard_install_temp(temp_root);
    reload();
    error.clear();
    return true;
}

namespace {

// Resolve both paths before allowing deletion: a symlink/junction must not
// turn a managed-looking path into a deletion in the author's source folder.
bool installed_path_locked(const std::filesystem::path& source) {
    if (g_directory.empty() || source.extension() != ".dkrmap")
        return false;
    std::error_code code;
    const auto root = std::filesystem::canonical(g_directory, code);
    if (code)
        return false;
    if (!std::filesystem::equivalent(source.parent_path(), root, code) || code)
        return false;
    const auto resolved = std::filesystem::canonical(source, code);
    if (code || resolved == root)
        return false;
    return std::filesystem::equivalent(resolved.parent_path(), root, code) && !code;
}

} // namespace

bool is_installed(const Track& track) {
    std::scoped_lock lock(g_mutex);
    return installed_path_locked(track.source);
}

static bool set_kept_enabled_locked(const std::string& id, bool enabled, std::string& error) {
    const auto found =
        std::find_if(g_tracks.begin(), g_tracks.end(), [&](const Track& track) { return track.id == id; });
    if (found == g_tracks.end() || !found->kept_online || !installed_path_locked(found->source)) {
        error = "This is not a managed offline copy of an online course.";
        return false;
    }
    const auto marker = found->source / ".online-keep-state";
    std::error_code code;
    if (!std::filesystem::is_regular_file(std::filesystem::symlink_status(marker, code)) || code) {
        error = "The course's local activation file needs repair.";
        return false;
    }
    const auto temp =
        found->source /
        (".online-keep-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".tmp");
    const char value = enabled ? '1' : '0';
    bool written = false;
#if defined(_WIN32)
    const auto attributes = GetFileAttributesW(marker.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
        error = "The course activation file must be an ordinary local file.";
        return false;
    }
    HANDLE file = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        DWORD count = 0;
        written = WriteFile(file, &value, 1, &count, nullptr) && count == 1 && FlushFileBuffers(file);
        CloseHandle(file);
        if (written)
            written = MoveFileExW(temp.c_str(), marker.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    }
#else
    const int file = open(temp.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
    if (file >= 0) {
        written = write(file, &value, 1) == 1 && fsync(file) == 0;
        close(file);
        if (written) {
            std::filesystem::rename(temp, marker, code);
            written = !code;
        }
    }
#endif
    if (!written) {
        std::filesystem::remove(temp, code);
        error = "Could not save the course's activation. Its existing state was kept.";
        return false;
    }
    found->enabled = enabled;
    error.clear();
    return true;
}

bool set_kept_enabled(const std::string& id, bool enabled, std::string& error) {
    std::scoped_lock lock(g_mutex);
    return set_kept_enabled_locked(id, enabled, error);
}

bool set_enabled(const std::string& id, bool enabled, std::string& error) {
    std::scoped_lock lock(g_mutex);
    const auto found =
        std::find_if(g_tracks.begin(), g_tracks.end(), [&](const Track& track) { return track.id == id; });
    if (found == g_tracks.end()) {
        error = "This track is no longer in the library.";
        return false;
    }
    if (found->kept_online) {
        if (!set_kept_enabled_locked(id, enabled, error))
            return false;
    } else {
        auto disabled = g_disabled_tracks;
        if (enabled)
            disabled.erase(id);
        else
            disabled.insert(id);
        if (!save_selection_locked(disabled, error))
            return false;
        g_disabled_tracks = std::move(disabled);
        found->enabled = enabled;
    }
    if (!enabled && g_armed_track == id) {
        g_armed_track.clear();
        g_auto_boot = false;
        g_auto_boot_consumed = false;
        save_state_locked();
    }
    error.clear();
    return true;
}

bool uninstall(const std::string& id, std::string& error) {
    std::scoped_lock lock(g_mutex);
    const auto found =
        std::find_if(g_tracks.begin(), g_tracks.end(), [&id](const Track& track) { return track.id == id; });
    if (found == g_tracks.end()) {
        error = "This track is no longer in the library.";
        return false;
    }
    if (!installed_path_locked(found->source)) {
        error = "This track is read from a working folder. Its source files cannot be uninstalled.";
        return false;
    }
    std::error_code code;
    std::filesystem::remove_all(found->source, code);
    if (code) {
        error = "Could not uninstall the track: " + code.message();
        return false;
    }
    g_tracks.erase(found);
    g_resolved_level_ids.erase(id);
    if (g_armed_track == id) {
        g_armed_track.clear();
        g_auto_boot = false;
        save_state_locked();
    }
    error.clear();
    return true;
}

void reload() {
    std::scoped_lock lock(g_mutex);

    // Once a level table has been built the game may be inside a level whose
    // objects come from the blobs a rescan would rebuild. Defer rather than
    // rebuild underneath it; build_extended_table picks this up at the next
    // level load, which is the only safe moment.
    if (g_sections[section_slot(Section::LevelHeaders)].built) {
        g_rescan_pending = true;
        std::fprintf(stderr, "[custom-tracks] rescan deferred to the next level load\n");
        return;
    }

    // Preserve the author's enable/disable choices across the reload.
    std::vector<std::pair<std::string, bool>> previous;
    for (const Track& track : g_tracks) {
        previous.emplace_back(track.id, track.enabled);
    }
    scan_locked(g_directory);
    for (Track& track : g_tracks) {
        for (const auto& [id, enabled] : previous) {
            if (track.id == id) {
                track.enabled = enabled;
            }
        }
    }
}

} // namespace dkr::runtime::custom_tracks

#include "mod_store/store_track_adapter.inl"
