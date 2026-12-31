// Owned-engine variants of the offline eight-human hooks (guest-hooks/hooks.toml
// "owned-eight-*"). Same decisions as src/game/eight_humans/runtime.cpp, but all
// state lives in the checkpointed block described in probe_eight.h, never in
// native memory, so rollback restores it with the world.
#include "probe_eight.h"
#include "probe_audio.h"
#include "online_stability/ram_mirror.hpp"
#include "online_stability/camera_page.hpp"
#include "online_stability/written_image.hpp"
#include "eight_humans/policy.hpp"
#include "netplay/jointventure_policy.hpp"
#include "eight_humans_symbols.hpp"
#include "recomp.h"
#include "guest_call_context.hpp"
#include "netplay/experimental_performance.hpp"
#include "online_presentation/local_pass.hpp"
#include "online_presentation/taj_dialogue.hpp"
#include "online_view_policy.hpp"
#include "netplay/experimental_draw_events.h"
#include "revision_addresses.hpp"
#include "../../src/game/mods/legacy_memory_safety.h"

#include <cstdint>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <optional>
#include <algorithm>
#include <array>
#include <span>
#include <vector>

#define DKR_EIGHT_JOIN2(a, b) a##b
#define DKR_EIGHT_JOIN(a, b) DKR_EIGHT_JOIN2(a, b)
#if DKR_PROBE_REVISION == 77
#define DKR_EIGHT_NAME(name) DKR_EIGHT_JOIN(dkr_experimental_v77_eight_, name)
#else
#define DKR_EIGHT_NAME(name) DKR_EIGHT_JOIN(dkr_experimental_v80_eight_, name)
#endif

namespace {
using namespace dkr::runtime::eight_humans;
constexpr std::uint32_t kMagic = 0x000, kHumans = 0x004, kActive = 0x008, kMenu = 0x00C, kSwapped = 0x010;
constexpr std::uint32_t kRaces = 0x014;
constexpr std::uint32_t kPads = 0x020, kPadBytes = 8;
constexpr std::uint32_t kCameras = 0x100, kCameraBytes = 0x8C, kCameraWords = 0x44 / 4;
static_assert(kCameras + (kHumanRacers - kRetailPlayers) * kCameraBytes <= DKR_PROBE_EIGHT_BYTES);
static_assert(kPads + kHumanRacers * kPadBytes <= kCameras);

const symbols::Symbols& guest_symbols() {
    return symbols::for_revision(DKR_PROBE_REVISION == 80);
}
gpr guest(std::uint32_t address) {
    return static_cast<gpr>(static_cast<std::int32_t>(address));
}
gpr block(std::uint32_t offset) {
    return guest(DKR_PROBE_EIGHT_BLOCK + offset);
}
bool guest_pointer(std::uint32_t value, std::uint32_t span) {
    return value >= 0x80000000U && value < 0x80800000U - span;
}
bool active(std::uint8_t* rdram) {
    return MEM_W(0, block(kMagic)) == static_cast<std::int32_t>(DKR_PROBE_EIGHT_MAGIC) && MEM_W(0, block(kActive)) != 0;
}
std::uint32_t racer_data(std::uint8_t* rdram, std::uint32_t object) {
    if (!guest_pointer(object, 0x68) || static_cast<std::uint16_t>(MEM_HU(0x48, guest(object))) != 1U)
        return 0;
    const auto data = static_cast<std::uint32_t>(MEM_W(0x64, guest(object)));
    return guest_pointer(data, 0x200) ? data : 0;
}
void swap_camera(std::uint8_t* rdram, unsigned player) {
    const auto& s = guest_symbols();
    const auto bank = kCameras + (player - kRetailPlayers) * kCameraBytes;
    const auto follow = s.cameras, cutscene = s.cameras + 4 * kCameraWords * 4;
    for (std::uint32_t w = 0; w < kCameraWords; ++w) {
        const auto live_follow = MEM_W(w * 4, guest(follow));
        MEM_W(w * 4, guest(follow)) = MEM_W(bank + w * 4, block(0));
        MEM_W(bank + w * 4, block(0)) = live_follow;
        const auto live_cutscene = MEM_W(w * 4, guest(cutscene));
        MEM_W(w * 4, guest(cutscene)) = MEM_W(bank + 0x44 + w * 4, block(0));
        MEM_W(bank + 0x44 + w * 4, block(0)) = live_cutscene;
    }
    const auto live_zoom = static_cast<std::uint32_t>(MEM_BU(0, guest(s.zoom_levels)));
    MEM_B(0, guest(s.zoom_levels)) = static_cast<std::int8_t>(MEM_W(bank + 0x88, block(0)));
    MEM_W(bank + 0x88, block(0)) = static_cast<std::int32_t>(live_zoom);
}
// Settings.racers[8].character: racers the menu did not ask for take characters
// nobody uses yet (eight_humans/policy.hpp).
void make_characters_distinct(std::uint8_t* rdram, unsigned menu_players) {
    constexpr std::uint32_t racers = 0x54, stride = 0x18, character = 0x05;
    const auto settings = static_cast<std::uint32_t>(MEM_W(0, guest(guest_symbols().settings)));
    if (!guest_pointer(settings, racers + kHumanRacers * stride))
        return;
    std::array<std::int8_t, kHumanRacers> characters{};
    for (unsigned i = 0; i < kHumanRacers; ++i)
        characters[i] = static_cast<std::int8_t>(MEM_B(racers + i * stride + character, guest(settings)));
    const auto chosen = distinct_characters(characters, menu_players);
    for (unsigned i = 0; i < kHumanRacers; ++i)
        MEM_B(racers + i * stride + character, guest(settings)) = chosen[i];
}
} // namespace

extern "C" int dkr_probe_eight_construct(uint8_t* ram, unsigned humans) {
    if (humans < 2 || humans > kHumanRacers)
        return 0;
    uint8_t* const at = ram + (DKR_PROBE_EIGHT_BLOCK - 0x80000000U);
    for (unsigned i = 0; i < DKR_PROBE_EIGHT_BYTES; ++i)
        if (at[i])
            return 0; // Something else owns this RAM: refuse rather than share it.
    const std::uint32_t magic = DKR_PROBE_EIGHT_MAGIC, count = humans;
    const std::int32_t none = -1;
    std::memcpy(at + kMagic, &magic, 4); // Host-order words, as MEM_W stores them.
    std::memcpy(at + kHumans, &count, 4);
    std::memcpy(at + kSwapped, &none, 4);
    return 1;
}

extern "C" int dkr_probe_eight_valid(const uint8_t* ram, unsigned humans) {
    const uint8_t* const at = ram + (DKR_PROBE_EIGHT_BLOCK - 0x80000000U);
    std::uint32_t magic, count, flag, menu;
    std::int32_t swapped;
    std::memcpy(&magic, at + kMagic, 4);
    std::memcpy(&count, at + kHumans, 4);
    std::memcpy(&flag, at + kActive, 4);
    std::memcpy(&menu, at + kMenu, 4);
    std::memcpy(&swapped, at + kSwapped, 4);
    // Hooks only run inside a guest tick, so a checkpoint never holds a
    // swapped camera; an admitted race only exists with more than 4 racers.
    return magic == DKR_PROBE_EIGHT_MAGIC && count == humans && flag <= 1 && (!flag || count > kRetailPlayers) &&
           menu <= kRetailPlayers && swapped == -1;
}

extern "C" void dkr_probe_eight_pads(uint8_t* ram, const dkr_probe_eight_pad pads[8]) {
    // Host-order guest words: a halfword at offset o is stored at o ^ 2, a
    // byte at o ^ 3 (the MEM_H / MEM_B lanes the input hook reads).
    uint8_t* const at = ram + (DKR_PROBE_EIGHT_BLOCK - 0x80000000U);
    for (unsigned player = kRetailPlayers; player < kHumanRacers; ++player) {
        const auto pad = kPads + player * kPadBytes;
        std::memcpy(at + ((pad + 2) ^ 2U), at + (pad ^ 2U), 2); // previous := held
        std::memcpy(at + (pad ^ 2U), &pads[player].buttons, 2);
        at[(pad + 4) ^ 3U] = static_cast<uint8_t>(pads[player].stick_x);
        at[(pad + 5) ^ 3U] = static_cast<uint8_t>(pads[player].stick_y);
    }
}

// track_setup_racers entry (a2 = playerCount). Admitted only for more than 4
// racers in a normal, non-time-trial race; the launch, not a local switch,
// decides. 2-4 racer worlds never get here with humans > 4.
extern "C" void DKR_EIGHT_NAME(setup)(uint8_t* rdram, recomp_context* ctx) {
    // Only a constructed (more than 4 racer) world owns the block; 2-4 racer
    // worlds must not write it at all.
    if (MEM_W(0, block(kMagic)) != static_cast<std::int32_t>(DKR_PROBE_EIGHT_MAGIC))
        return;
    const auto humans = static_cast<std::uint32_t>(MEM_W(0, block(kHumans)));
    MEM_W(0, block(kActive)) = 0;
    // A JOINTVENTURE Adventure level sets itself up (probe_jointventure.cpp).
    if (dkr_probe_jv_setup_begin(rdram, ctx))
        return;
    if (humans <= kRetailPlayers || humans > kHumanRacers)
        return;
    const auto& s = guest_symbols();
    const auto header = static_cast<std::uint32_t>(MEM_W(0, guest(s.level_header)));
    const int race_type = guest_pointer(header, 0x4D) ? static_cast<int>(MEM_BU(0x4C, guest(header))) : -1;
    const auto player_count = static_cast<std::int32_t>(ctx->r6);
    if (MEM_W(0, guest(s.game_mode)) == kGameModeInGame)
        dkr_probe_modes_level(rdram, race_type);
    // Only races seat everyone. A minigame keeps the retail four players and
    // racers 5 to 8 watch it (netplay/minigame_seats.hpp).
    if (MEM_W(0, guest(s.game_mode)) != kGameModeInGame || race_type != kRaceTypeDefault ||
        MEM_BU(0, guest(s.time_trial)) != 0 || player_count < 0 ||
        player_count >= static_cast<std::int32_t>(kRetailPlayers))
        return;
    MEM_W(0, block(kActive)) = 1;
    MEM_W(0, block(kMenu)) = player_count + 1;
    MEM_W(0, block(kRaces)) = MEM_W(0, block(kRaces)) + 1;
    // Character select gave every racer its own pick; only a repeat or an
    // invalid character of a racer it did not ask for would change here.
    make_characters_distinct(rdram, humans);
    for (unsigned i = 0; i < kHumanRacers - kRetailPlayers; ++i)
        for (std::uint32_t b = 0; b < kCameraBytes; b += 4)
            MEM_W(kCameras + i * kCameraBytes + b, block(0)) = 0;
    ctx->r6 = static_cast<gpr>(static_cast<std::int32_t>(humans) - 1);
}

// obj_init_racer returns: entry playerIndex 4..7 stays a human player.
extern "C" void DKR_EIGHT_NAME(racer_init)(uint8_t* rdram, uint32_t object, uint32_t entry) {
    if (dkr_probe_jv_racer_init(rdram, object, entry))
        return;
    if (!active(rdram) || !guest_pointer(entry, 0x10))
        return;
    const auto player = static_cast<std::int16_t>(MEM_H(0x0E, guest(entry)));
    const auto data = racer_data(rdram, object);
    if (data && player >= static_cast<std::int16_t>(kRetailPlayers) &&
        player < static_cast<std::int16_t>(MEM_W(0, block(kHumans))))
        MEM_H(0, guest(data)) = player;
}

// get_player_selected_vehicle entry (a0 = player).
extern "C" int DKR_EIGHT_NAME(vehicle)(uint8_t* rdram, recomp_context* ctx) {
    if (dkr_probe_jv_vehicle(rdram, ctx))
        return 1;
    if (!active(rdram))
        return 0;
    // Players 5 to 8 chose on the track setup screen; in a cup, which has no
    // choice, they drive what player 1 does: the track's own vehicle.
    const auto player = static_cast<std::uint32_t>(ctx->r4);
    if (player >= kRetailPlayers && player < kHumanRacers && MEM_W(DKR_EIGHT_SETUP, block(0)) == 1) {
        ctx->r2 = MEM_B(DKR_EIGHT_SETUP_VEHICLE + player - kRetailPlayers, block(0));
        return 1;
    }
    ctx->r4 = static_cast<gpr>(selected_vehicle_player(static_cast<unsigned>(static_cast<std::int32_t>(ctx->r4)),
                                                       static_cast<unsigned>(MEM_W(0, block(kMenu)))));
    return 0;
}

// input_* entry (a0 = player): players 5..8 read the block's pads. Returns 1
// with v0 set, 2 with a0 set to the raw stick, 0 for the retail body.
extern "C" int DKR_EIGHT_NAME(input)(uint8_t* rdram, recomp_context* ctx, unsigned kind) {
    // JOINTVENTURE's Adventure: Settings slot -> port (the lead changes by place).
    if (const int mapped = dkr_probe_jv_input(rdram, ctx, kind); mapped >= 0)
        return mapped;
    const auto player = static_cast<std::int32_t>(ctx->r4);
    if (!active(rdram) || player < static_cast<std::int32_t>(kRetailPlayers) ||
        player >= static_cast<std::int32_t>(kHumanRacers))
        return 0;
    const auto pad = kPads + static_cast<std::uint32_t>(player) * kPadBytes;
    Pad value;
    value.held = static_cast<std::uint16_t>(MEM_HU(pad, block(0)));
    value.previous = static_cast<std::uint16_t>(MEM_HU(pad + 2, block(0)));
    switch (kind) {
    case 0:
        ctx->r2 = value.held;
        return 1;
    case 1:
        ctx->r2 = value.pressed();
        return 1;
    case 2:
        ctx->r2 = value.released();
        return 1;
    case 3:
        ctx->r4 = static_cast<gpr>(static_cast<std::int8_t>(MEM_B(pad + 4, block(0))));
        return 2;
    case 4:
        ctx->r4 = static_cast<gpr>(static_cast<std::int8_t>(MEM_B(pad + 5, block(0))));
        return 2;
    default:
        return 0;
    }
}

// update_player_racer entry/returns: players 5..8 use their banked cameras.
extern "C" void DKR_EIGHT_NAME(camera_enter)(uint8_t* rdram, uint32_t object) {
    if (!active(rdram))
        return;
    const auto data = racer_data(rdram, object);
    const int player = data ? static_cast<std::int16_t>(MEM_H(0, guest(data))) : -1;
    if (player < 0 || !banked_camera(static_cast<unsigned>(player)))
        return;
    swap_camera(rdram, static_cast<unsigned>(player));
    MEM_W(0, block(kSwapped)) = player;
}

extern "C" void DKR_EIGHT_NAME(camera_leave)(uint8_t* rdram, uint32_t) {
    if (!active(rdram))
        return;
    const auto player = static_cast<std::int32_t>(MEM_W(0, block(kSwapped)));
    if (player < 0)
        return;
    swap_camera(rdram, static_cast<unsigned>(player));
    MEM_W(0, block(kSwapped)) = -1;
}

// render_scene entry/returns (owned "owned-render-profile"): time the retail
// render pass under DKR_ROLLBACK_PROFILE=1, and run the local presentation pass
// (online_presentation/local_pass.hpp) after the canonical one.
//
// Local pass: the canonical render_scene runs first and its results stand.
// Then guest RAM and every native the render pass touches are put back to the
// render entry, the local racer's camera, port and fog are swapped into slot 0
// with the one-viewport layout, and render_scene runs again. Its RAM image is
// kept for presentation; RAM and natives return to the canonical end, so the
// tick continues byte for byte as without the pass. The presented frame is the
// local image, plus every byte the rest of the tick wrote, with the unused tail
// of the local display list filled with G_SPNOOP. If the local output does not
// fit inside the canonical heap ranges, the canonical picture is shown.

namespace {
using dkr::runtime::netplay::experimental::performance::Stage;
// Retail guest RAM: everything render_scene reads or writes. The owned
// engine's private regions above it (audio, Pak names, the eight-racer block)
// are never touched by a render pass.
constexpr std::size_t kRamBytes = 0x00800000U;
constexpr unsigned kCursors = 4; // Gfx**, Mtx**, Vertex**, Triangle**
struct LocalPass {
    dkr::runtime::online_presentation::TajDialogue dialogue;
    unsigned physical = 8;
    bool observer = false;
    bool armed = false, nested = false, ready = false, timing = false;
    bool maximum_detail = false, split = false;
    std::chrono::steady_clock::time_point started{};
    std::optional<dkr::runtime::GuestCallContext> entry;
    std::uint32_t holders[kCursors]{}, begin[kCursors]{}, canonical[kCursors]{}, local[kCursors]{};
    std::uint32_t local_list = 0; // Start of the local list in the other slot.
    std::uint32_t general[2]{};   // The rest of the tick's hud_render_general list range.
    unsigned canonical_draws = 0;
    // Observations at render entry, and whether the canonical render ran past
    // the observation budget (then the suffix is collected from render entry).
    unsigned entry_draws = 0;
    bool canonical_overflowed = false;
    std::uint32_t overflow_reported_level = ~0U;
    std::vector<std::uint8_t> s0, s1, image, presented;
    bool separate_entry = false;
    // Incremental snapshots (TrackedRam write-watch generations): each buffer
    // keeps its own stamp and only pages written since then are copied.
    dkr::online_stability::RamSource* source = nullptr;
    dkr::online_stability::MirrorStamp s0_stamp{}, s1_stamp{}, image_stamp{}, presented_stamp{};
    std::vector<std::uint32_t> local_pages;     // Pages the local pass (or the S0 restore) wrote.
    std::vector<std::uint32_t> presented_dirty; // Presented pages we changed beyond the RAM copy.
    std::size_t page = 0;
    // Follows `presented`: every page written into it is reported here, so the
    // published copy and the decoder's copy move only the pages that changed.
    dkr::online_stability::WrittenImage composed;
    std::vector<std::uint8_t> draw0, draw1, drawl, sim0, sim1;
    dkr_probe_audio_guard guards0[8]{}, guards1[8]{};
    bool reported = false;
    std::vector<dkr_owned_draw_event> suffix;
    unsigned port = 4;
    std::uint64_t passes = 0, skipped = 0;
    std::array<double, 8> cost{}; // Breakdown under DKR_ROLLBACK_PROFILE (ms, summed over passes).
    // This tick's pass under DKR_ROLLBACK_PROFILE (ns): canonical render,
    // own-view render, and every snapshot, restore and native copy around them.
    std::array<std::uint64_t, 3> part{};
    bool ran = false;
    std::chrono::steady_clock::time_point mark{};
};
LocalPass pass;
// Diagnostics only (DKR_ROLLBACK_PROFILE): world load under the current rules.
// Peak object count against retail's 512 slots, and the main pool's slots and
// free bytes, sampled at render entry. No guest or checkpoint state.
struct WorldLoad {
    std::uint32_t objects = 0, objects_peak = 0, slots_peak = 0, max_slots = 0;
    std::uint32_t free_min = UINT32_MAX, largest_min = UINT32_MAX;
    std::uint64_t samples = 0;
};
WorldLoad world_load;
void sample_world_load(std::uint8_t* rdram) {
    const auto& t =
        DKR_PROBE_REVISION == 77 ? dkr::runtime::revision_addresses::kUsV77 : dkr::runtime::revision_addresses::kUsV80;
    const auto count = static_cast<std::uint32_t>(MEM_W(0, static_cast<gpr>(static_cast<std::int32_t>(t.ObjectCount))));
    world_load.objects = count;
    if (count <= 512U && count > world_load.objects_peak)
        world_load.objects_peak = count;
    if (++world_load.samples % 60U)
        return;
    const auto m = dkr_memory_measure(dkr_memory_view{rdram, kRamBytes, unsigned(DKR_PROBE_REVISION)});
    if (m.valid) {
        world_load.max_slots = m.max_slots;
        world_load.slots_peak = std::max(world_load.slots_peak, m.used_slots);
        world_load.free_min = std::min(world_load.free_min, m.free_bytes);
        world_load.largest_min = std::min(world_load.largest_min, m.largest_free);
    }
    if (world_load.samples % 1800U == 0)
        std::fprintf(stderr,
                     "[rollback][world-load] objects=%u objects-peak=%u/512 pool-slots-peak=%u/%u free-min=%u "
                     "largest-free-min=%u\n",
                     world_load.objects, world_load.objects_peak, world_load.slots_peak, world_load.max_slots,
                     world_load.free_min, world_load.largest_min);
}
bool incremental(std::uint8_t* rdram) {
    return pass.source && pass.source->memory().data() == rdram && pass.source->page_size() &&
           pass.source->memory().size() >= kRamBytes;
}
// buffer := guest RAM (first `bytes`), copying only pages written since stamp.
void snapshot(std::uint8_t* rdram, std::vector<std::uint8_t>& buffer, dkr::online_stability::MirrorStamp& stamp,
              std::size_t bytes) {
    if (buffer.size() != bytes) {
        buffer.assign(bytes, 0);
        stamp = {};
    }
    if (incremental(rdram))
        pass.source->mirror(std::span<std::uint8_t>(buffer.data(), bytes), stamp);
    else {
        std::memcpy(buffer.data(), rdram, bytes);
        stamp = {};
    }
}
// guest RAM := buffer, writing only pages written since the buffer's stamp.
void restore_snapshot(std::uint8_t* rdram, const std::vector<std::uint8_t>& buffer,
                      const dkr::online_stability::MirrorStamp& stamp, const dkr::online_stability::MirrorStamp& live) {
    if (incremental(rdram) && stamp.source)
        pass.source->rewind_capture(std::span<const std::uint8_t>(buffer.data(), buffer.size()), stamp, live);
    else
        std::memcpy(rdram, buffer.data(), buffer.size());
}

// S0 is consumed before the local render. The unpublished image can hold
// it, so capturing the local view only copies changes within this pass.
// A second render must preserve any ready picture until its replacement fits.
void capture_entry(std::uint8_t* rdram) {
    pass.separate_entry = pass.ready;
    if (pass.separate_entry)
        snapshot(rdram, pass.s0, pass.s0_stamp, kRamBytes);
    else
        snapshot(rdram, pass.image, pass.image_stamp, kRamBytes);
}
void restore_entry(std::uint8_t* rdram) {
    if (pass.separate_entry)
        restore_snapshot(rdram, pass.s0, pass.s0_stamp, pass.s1_stamp);
    else
        restore_snapshot(rdram, pass.image, pass.image_stamp, pass.s1_stamp);
}
void lap(unsigned slot) {
    const auto now = std::chrono::steady_clock::now();
    if (pass.timing) {
        pass.cost[slot] += std::chrono::duration<double, std::milli>(now - pass.mark).count();
        const unsigned part = slot == 2 ? 0U : slot == 4 ? 1U : 2U; // Canonical, own view, copies.
        pass.part[part] += std::uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(now - pass.mark).count());
    }
    pass.mark = now;
}

std::uint32_t symbol_word(std::uint8_t* rdram, std::uint32_t address) {
    return static_cast<std::uint32_t>(MEM_W(0, guest(address)));
}
void swap_words(std::uint8_t* rdram, std::uint32_t a, std::uint32_t b, std::uint32_t bytes) {
    for (std::uint32_t w = 0; w < bytes; w += 4) {
        const auto t = MEM_W(w, guest(a));
        MEM_W(w, guest(a)) = MEM_W(w, guest(b));
        MEM_W(w, guest(b)) = t;
    }
}
bool local_pass_eligible(std::uint8_t* rdram, unsigned port) {
    namespace view = dkr::runtime::online_view;
    pass.split = false;
    // Use the private redraw for both layouts. The canonical picture omits
    // scenery and must never be substituted for a split-screen request.
    if (const unsigned jv_scene = dkr_probe_jv_scene(rdram)) {
        namespace jv = dkr::runtime::netplay::jointventure;
        const auto& s = guest_symbols();
        const auto layout = static_cast<std::int32_t>(symbol_word(rdram, s.scene_viewports));
        const auto ports = symbol_word(rdram, s.racers_by_port);
        const auto seated = jv::counts(static_cast<jv::Scene>(jv_scene), dkr_probe_jv_humans(rdram)).humans;
        const bool cutscene = MEM_BU(0, guest(s.cutscene_camera)) != 0;
        pass.split = dkr::runtime::online_presentation::adventure_split(
            view::requested_layout.load(std::memory_order_relaxed) == view::Layout::SplitScreen, cutscene, seated,
            layout);
        return dkr::runtime::online_presentation::presentation_tick.load(std::memory_order_relaxed) &&
               static_cast<std::int32_t>(symbol_word(rdram, s.game_mode)) == kGameModeInGame && layout >= 1 &&
               layout <= 3 && (cutscene ? port < kRetailPlayers : port < seated) &&
               guest_pointer(ports, kHumanRacers * 4);
    }
    if (!dkr::runtime::online_presentation::presentation_tick.load(std::memory_order_relaxed) || port >= kHumanRacers)
        return false;
    // With 5 to 8 racers the own view is the only one: the guest's four
    // viewports cannot show them all (online_view::Session::own_view_only).
    const auto humans = active(rdram) ? static_cast<std::uint32_t>(MEM_W(0, block(kHumans))) : 0U;
    const auto& s = guest_symbols();
    const auto header = symbol_word(rdram, s.level_header);
    const int race_type = guest_pointer(header, 0x4D) ? static_cast<int>(MEM_BU(0x4C, guest(header))) : -1;
    const auto layout = static_cast<std::int32_t>(symbol_word(rdram, s.scene_viewports));
    const auto ports = symbol_word(rdram, s.racers_by_port);
    if (static_cast<std::int32_t>(symbol_word(rdram, s.game_mode)) != kGameModeInGame ||
        !dkr::runtime::online_presentation::playable_view(race_type, port, layout, humans) ||
        !guest_pointer(ports, kHumanRacers * 4) || MEM_BU(0, guest(s.cutscene_camera)) != 0)
        return false;
    pass.split = !humans && view::requested_layout.load(std::memory_order_relaxed) == view::Layout::SplitScreen;
    if (pass.split)
        return !dkr_probe_full_detail_active() && MEM_B(0x49, guest(header)) != -1;
    return racer_data(rdram, symbol_word(rdram, ports + port * 4)) != 0;
}
void read_cursors(std::uint8_t* rdram, std::uint32_t out[kCursors]) {
    for (unsigned i = 0; i < kCursors; ++i)
        out[i] = static_cast<std::uint32_t>(MEM_W(0, guest(pass.holders[i])));
}
void save_natives(std::vector<std::uint8_t>& draw, std::vector<std::uint8_t>& sim) {
    draw.resize(dkr_probe_draw_sidecar_bytes());
    dkr_probe_draw_sidecar_save(draw.data());
    sim.resize(dkr_probe_sim_sidecar_bytes());
    dkr_probe_sim_sidecar_save(sim.data());
}
void load_natives(const std::vector<std::uint8_t>& draw, const std::vector<std::uint8_t>& sim) {
    dkr_probe_draw_sidecar_load(draw.data());
    dkr_probe_sim_sidecar_load(sim.data());
}
float guest_float(std::uint8_t* rdram, std::uint32_t address) {
    return std::bit_cast<float>(static_cast<std::uint32_t>(MEM_W(0, guest(address))));
}
constexpr std::uint32_t kTimerDigit = 10 * 0x20 + 0x1B; // In a HudData; 10 = HUD_RACE_TIME_LABEL.
std::int8_t timer_digit = 0;                            // Presentation only.
// The player HUD as retail draws it in a 1P race (game_ui.c hud_init_element):
// every element starts from gHudElementBase; 2P and 3-4P races then move the
// preset elements into that player's quadrant. Undo exactly that move for the
// local player's HudData (now in slot 0), keeping whatever animation offset the
// element carries, and draw with gHUDNumPlayers = 1P so the 1P element set and
// sizes are used.
void hud_as_single_player(std::uint8_t* rdram, unsigned port) {
    const auto& s = guest_symbols();
    const auto layout = static_cast<std::int32_t>(symbol_word(rdram, s.hud_players));
    const auto hud = symbol_word(rdram, s.player_hud); // gPlayerHud[0]: the local player's data
    const auto ids = symbol_word(rdram, s.hud_asset_ids);
    constexpr std::uint32_t kElement = 0x20, kSprite = 0x06, kPosX = 0x0C, kPosY = 0x10, kElements = 59;
    if (layout < 1 || layout > 3 || !guest_pointer(hud, kElements * kElement) || !guest_pointer(ids, 2))
        return;
    const bool left = port == 0 || port == 2, top = port < 2;
    auto move = [&](unsigned element, float x, float y) {
        if (element >= kElements)
            return;
        const auto entry = hud + element * kElement, base = s.hud_base + element * kElement;
        const float bx = guest_float(rdram, base + kPosX), by = guest_float(rdram, base + kPosY);
        const float cx = guest_float(rdram, entry + kPosX), cy = guest_float(rdram, entry + kPosY);
        // HUD_RACE_START_GO / _READY stop drawing once they slide past x -200
        // (game_ui.c:1932); keep a finished one where retail hid it.
        if ((element == 12 || element == 13) && cx <= -200.0F)
            return;
        float px = cx - x + bx;
        if (element >= 29 && element <= 31) {
            constexpr std::uint32_t kLapTarget = 0x1C;
            const int stop = static_cast<std::int8_t>(MEM_B(kLapTarget, guest(entry)));
            const int single = dkr::runtime::online_view::lap_stop(layout, port, element, stop);
            if (single != stop) {
                px = cx + float(single - stop);
                MEM_B(kLapTarget, guest(entry)) = static_cast<std::int8_t>(single);
            }
        }
        MEM_W(kPosX, guest(entry)) = static_cast<std::int32_t>(std::bit_cast<std::uint32_t>(px));
        MEM_W(kPosY, guest(entry)) = static_cast<std::int32_t>(std::bit_cast<std::uint32_t>(cy - y + by));
    };
    auto textured = [&](unsigned element) {
        const auto sprite = static_cast<std::int16_t>(MEM_H(kSprite, guest(s.hud_base + element * kElement)));
        if (sprite < 0)
            return false;
        const auto id = static_cast<std::uint16_t>(MEM_HU(static_cast<std::uint32_t>(sprite) * 2, guest(ids)));
        return (id & 0xC000U) == 0xC000U; // ASSET_MASK_TEXTURE
    };
    if (layout == 1) {
        for (std::uint32_t at = s.hud_presets_2p;; at += 6) {
            const auto element = static_cast<std::int16_t>(MEM_H(0, guest(at)));
            if (element < 0 || element >= static_cast<std::int16_t>(kElements))
                break;
            const float x = static_cast<std::int16_t>(MEM_H(2, guest(at)));
            const float y = static_cast<std::int16_t>(MEM_H(4, guest(at)));
            move(unsigned(element), x,
                 textured(unsigned(element)) ? (port == 0 ? y : y + 108) : (port == 0 ? y + 60 : y - 48));
        }
    } else {
        for (std::uint32_t at = s.hud_presets_4p;; at += 8) {
            const auto element = static_cast<std::int16_t>(MEM_H(0, guest(at)));
            if (element < 0 || element >= static_cast<std::int16_t>(kElements))
                break;
            const float x_left = static_cast<std::int16_t>(MEM_H(2, guest(at)));
            const float y = static_cast<std::int16_t>(MEM_H(4, guest(at)));
            const float x_right = static_cast<std::int16_t>(MEM_H(6, guest(at)));
            if (textured(unsigned(element)))
                move(unsigned(element), left ? x_left : x_right + 160, top ? y : y + 108);
            else
                move(unsigned(element), left ? x_left - 80 : x_right + 80, top ? y + 60 : y - 48);
        }
    }
    // Split arena initialization applies its own absolute portrait and
    // counter offsets. Restore both halves of each widget together without
    // touching the racer's live score, sprite animation or weapon state.
    const auto level = symbol_word(rdram, s.level_header);
    const int type = guest_pointer(level, 0x4D) ? MEM_BU(0x4C, guest(level)) : -1;
    // Sizes and sprites (hud_init_element, game_ui.c:520-556): multiplayer
    // swaps in small number/separator sprites, scales most elements by 0.75
    // (HUD_ASSET_54 by 0.6), and 3-4P uses small LAP/GO/WRONG WAY/FINISH
    // sprites at scale 1. Undo that, keeping any animated scale on top.
    constexpr std::uint32_t kScale = 0x08;
    for (unsigned element = 0; element < kElements; ++element) {
        const auto entry = hud + element * kElement, base = s.hud_base + element * kElement;
        if (dkr::runtime::online_presentation::restore_challenge_anchor(type, element)) {
            MEM_W(kPosX, guest(entry)) = MEM_W(kPosX, guest(base));
            MEM_W(kPosY, guest(entry)) = MEM_W(kPosY, guest(base));
        }
        const auto base_sprite = static_cast<std::int16_t>(MEM_H(kSprite, guest(base)));
        const auto sprite = static_cast<std::int16_t>(MEM_H(kSprite, guest(entry)));
        const float base_scale = guest_float(rdram, base + kScale), scale = guest_float(rdram, entry + kScale);
        float restored = scale;
        const bool small_text = layout >= 2 && (element == 12 || element == 13 || element == 14 || element == 29 ||
                                                element == 30 || element == 31 || element == 35 || element == 36);
        const bool kept = element <= 3 || element == 37 || element == 47 || element == 48 || element == 50 ||
                          element == 51 || (element >= 52 && element <= 55);
        if (base_sprite == 9 || base_sprite == 4 || base_sprite == 11 || base_sprite == 18) {
            MEM_H(kSprite, guest(entry)) = base_sprite; // NUMBERS, ASSET_4, SEPERATOR, ASSET_18
        } else if (small_text) {
            if (sprite != base_sprite)
                MEM_H(kSprite, guest(entry)) = base_sprite;
            restored = scale * base_scale; // Set to 1.0 in 3-4P, so its animation factor.
        } else if (base_sprite == 54) {
            restored = scale / 0.6F;
        } else if (!kept) {
            restored = scale / 0.75F;
        }
        if (restored != scale && std::isfinite(restored))
            MEM_W(kScale, guest(entry)) = static_cast<std::int32_t>(std::bit_cast<std::uint32_t>(restored));
    }
    MEM_W(0, guest(s.hud_players)) = 0; // ONE_PLAYER
    // The race timer's last digit is a counter that advances each time the
    // timer is drawn (HUD_RACE_TIME_LABEL raceTimeLabel.hundredths). The
    // multiplayer pass never draws the timer and this pass is undone, so carry
    // the counter here or the digit would stay 0.
    MEM_B(kTimerDigit, guest(hud)) = timer_digit;
    // hud_init caches the viewport count too (game_ui.c:326); the HUD draw
    // picks 1P paths by it (large race timer font, banana/lap layout).
    MEM_B(0, guest(s.active_players)) = 1;
}
// Racers 5 to 8 have no gPlayerHud entry in the guest, and nothing
// in the simulation needs one. Their HUD animation state is presentation only:
// it lives here, starts from the 1P tables when a race begins, follows the
// frames this peer presents and never enters a checkpoint.
struct BankedHud {
    static constexpr std::uint32_t kElements = 59, kElementBytes = 0x20;
    std::uint32_t race = 0;
    unsigned port = 0;
    std::array<std::uint32_t, kElements * kElementBytes / 4> elements{};
};
BankedHud banked_hud;
// A late camera attachment must not restart the local countdown animation.
// Only the private presentation bank is changed. A fresh race still plays GO.
void seed_running_hud(BankedHud& bank, int first_lap_ticks, int counted_lap) {
    if (first_lap_ticks < 0 || first_lap_ticks > 36000 || counted_lap < 0 || counted_lap > 5 ||
        (counted_lap == 0 && first_lap_ticks < 180))
        return;
    constexpr unsigned start_go = 12, start_ready = 13, x = 0x0C;
    for (auto element : {start_go, start_ready})
        bank.elements[(element * BankedHud::kElementBytes + x) / 4] = std::bit_cast<std::uint32_t>(-200.0F);
}
void load_banked_hud(std::uint8_t* rdram, unsigned port, std::uint32_t local) {
    const auto& s = guest_symbols();
    const auto hud = symbol_word(rdram, s.player_hud);
    const auto race = static_cast<std::uint32_t>(MEM_W(0, block(kRaces)));
    if (!guest_pointer(hud, BankedHud::kElements * BankedHud::kElementBytes))
        return;
    if (banked_hud.race != race || banked_hud.port != port) {
        banked_hud = {};
        banked_hud.race = race;
        banked_hud.port = port;
        for (std::uint32_t w = 0; w < banked_hud.elements.size(); ++w)
            banked_hud.elements[w] = static_cast<std::uint32_t>(MEM_W(w * 4, guest(s.hud_base)));
        namespace jv = dkr::runtime::netplay::jointventure;
        if (local && dkr_probe_jv_scene(rdram) == static_cast<unsigned>(jv::Scene::Race))
            seed_running_hud(banked_hud, MEM_W(0x128, guest(local)), MEM_B(0x194, guest(local)));
    }
    for (std::uint32_t w = 0; w < banked_hud.elements.size(); ++w)
        MEM_W(w * 4, guest(hud)) = static_cast<std::int32_t>(banked_hud.elements[w]);
    dkr_probe_eight_show_fog(rdram, port); // Checkpointed, follows the fog zones (probe_extras.cpp).
    MEM_W(0, guest(s.hud_players)) = 0;    // ONE_PLAYER
    MEM_B(0, guest(s.active_players)) = 1;
}
void store_banked_hud(std::uint8_t* rdram) {
    const auto hud = symbol_word(rdram, guest_symbols().player_hud);
    if (guest_pointer(hud, BankedHud::kElements * BankedHud::kElementBytes))
        for (std::uint32_t w = 0; w < banked_hud.elements.size(); ++w)
            banked_hud.elements[w] = static_cast<std::uint32_t>(MEM_W(w * 4, guest(hud)));
}
// The hub counter shares the top left with Taj's menu (bottom edge 124).
// Move only its four Y coordinates during the visitor's local camera draw.
// Restore the original words before caching any HUD for players 5 through 8.
struct TajCounter {
    static constexpr std::uint32_t icon = 19 * 0x20, y = 0x10;
    std::uint32_t first = 0;
    std::array<std::int32_t, 4> saved{};

    void place(std::uint8_t* rdram) {
        const auto& menu = pass.dialogue;
        if (!menu.head || pass.observer || pass.split || pass.physical >= 8 ||
            menu.visitor != static_cast<int>(pass.physical) || menu.visitor != dkr_probe_jv_taj_port(rdram) ||
            !menu.open(rdram, menu.table, 1) || menu.read(rdram, menu.table + menu.window_size + 0x24) != menu.head)
            return;
        const auto hud = symbol_word(rdram, guest_symbols().player_hud);
        if (!guest_pointer(hud, BankedHud::kElements * BankedHud::kElementBytes))
            return;
        first = hud + icon + y;
        for (unsigned i = 0; i < saved.size(); ++i) {
            const auto address = first + i * 0x20;
            saved[i] = MEM_W(0, guest(address));
            // The balloon sprite uses a centred, upward Y axis. The multiplier
            // and both digits are textures with a downward axis.
            const float moved = std::bit_cast<float>(saved[i]) + (i == 0 ? -124.0F : 124.0F);
            MEM_W(0, guest(address)) = std::bit_cast<std::int32_t>(moved);
        }
    }

    void restore(std::uint8_t* rdram) const {
        if (first)
            for (unsigned i = 0; i < saved.size(); ++i)
                MEM_W(0, guest(first + i * 0x20)) = saved[i];
    }
};

void face_local_racer(std::uint8_t* rdram, unsigned port) {
    const auto& s = guest_symbols();
    if (port >= kRetailPlayers) {
        // Its banked cameras and zoom, copied: the block lies above the 8 MiB
        // the pass snapshots, so it must never be written here.
        const auto bank = kCameras + (port - kRetailPlayers) * kCameraBytes;
        for (std::uint32_t w = 0; w < kCameraWords * 4; w += 4) {
            MEM_W(w, guest(s.cameras)) = MEM_W(bank + w, block(0));
            MEM_W(w, guest(s.cameras + 4 * kCameraWords * 4)) = MEM_W(bank + 0x44 + w, block(0));
        }
        MEM_B(0, guest(s.zoom_levels)) = static_cast<std::int8_t>(MEM_W(bank + 0x88, block(0)));
        // A banked camera's cameraSegmentID (camera.h 0x34) is not kept up to
        // date, and render_scene culls the level by the segment it names: hubs
        // then lost whole blocks of walls and floor (black areas). -1 makes
        // render_scene keep every segment the view frustum allows.
        MEM_H(0x34, guest(s.cameras)) = -1;
        const auto ports = symbol_word(rdram, s.racers_by_port);
        swap_words(rdram, ports, ports + port * 4, 4);
        const auto local = racer_data(rdram, symbol_word(rdram, ports));
        const auto first = racer_data(rdram, symbol_word(rdram, ports + port * 4));
        if (local && first) {
            MEM_H(0, guest(local)) = 0;
            MEM_H(0, guest(first)) = static_cast<std::int16_t>(port);
        }
        load_banked_hud(rdram, port, local);
        MEM_W(0, guest(s.scene_viewports)) = 0;
        dkr_probe_jv_presentation(rdram, port);
        return;
    }
    if (port) {
        constexpr std::uint32_t camera = 0x44, fog = 0x38;
        swap_words(rdram, s.cameras, s.cameras + port * camera, camera);
        swap_words(rdram, s.cameras + 4 * camera, s.cameras + (4 + port) * camera, camera);
        const auto zoom = MEM_B(0, guest(s.zoom_levels));
        MEM_B(0, guest(s.zoom_levels)) = MEM_B(port, guest(s.zoom_levels));
        MEM_B(port, guest(s.zoom_levels)) = zoom;
        const auto ports = symbol_word(rdram, s.racers_by_port);
        swap_words(rdram, ports, ports + port * 4, 4);
        // The local racer becomes player 1 for this render (HUD tables, LOD
        // and viewport checks index by playerIndex), and player 1 takes its index.
        const auto local = racer_data(rdram, symbol_word(rdram, ports));
        const auto first = racer_data(rdram, symbol_word(rdram, ports + port * 4));
        if (local && first) {
            MEM_H(0, guest(local)) = 0;
            MEM_H(0, guest(first)) = static_cast<std::int16_t>(port);
        }
        swap_words(rdram, s.fog, s.fog + port * fog, fog);
        // Per-player HUD state (race position, lap, weapon animations).
        swap_words(rdram, s.player_hud, s.player_hud + port * 4, 4);
    }
    hud_as_single_player(rdram, port);
    // One full-screen viewport: render_scene then takes its 1P paths itself
    // (1P racer LOD table, no 4-viewport draw-distance halving, skydome,
    // weather and lens flare, fancy shading).
    MEM_W(0, guest(s.scene_viewports)) = 0;
    dkr_probe_jv_presentation(rdram, port);
}
// The display-list, matrix, vertex and triangle heaps of the other frame
// slot. That slot holds the previous frame, which has already been copied
// for presentation, so the local pass may fill it completely; RAM returns to
// the canonical end afterwards.
struct Heaps {
    std::uint32_t slot = 0, base[kCursors]{};
};
Heaps other_slot(std::uint8_t* rdram) {
    const auto& s = guest_symbols();
    Heaps h;
    h.slot = 1U - (symbol_word(rdram, s.task_number) & 1U);
    const std::uint32_t tables[kCursors] = {s.display_lists, s.matrix_heap, s.vertex_heap, s.triangle_heap};
    for (unsigned i = 0; i < kCursors; ++i)
        h.base[i] = symbol_word(rdram, tables[i] + h.slot * 4);
    return h;
}
} // namespace

extern "C" void dkr_probe_local_pass_bind(void* source) {
    const auto* bound = static_cast<dkr::online_stability::RamSource*>(source);
    if (bound == pass.source)
        return;
    pass.source = static_cast<dkr::online_stability::RamSource*>(source);
    pass.s0_stamp = pass.s1_stamp = pass.image_stamp = pass.presented_stamp = {};
}
extern "C" void dkr_probe_local_taj_choice(const uint8_t* ram, uint32_t table_address, unsigned port) {
    if (!pass.nested)
        pass.dialogue.remember(ram, pass.dialogue.read(ram, table_address), port);
}
extern "C" void dkr_probe_local_dialogue(const uint8_t* ram, uint32_t holder, int leaving) {
    if (pass.nested || pass.dialogue.visitor < 0)
        return;
    if (leaving)
        pass.dialogue.finish(ram);
    else
        pass.dialogue.begin(ram, holder, dkr_probe_jv_taj_port(ram));
}
extern "C" void dkr_probe_local_pass_reset(int observer) {
    pass.dialogue = {};
    pass.observer = observer != 0;
    pass.physical = dkr::runtime::online_presentation::local_port.load(std::memory_order_relaxed);
    pass.ready = false;
    // A pass that stopped on a fault never reached its own end.
    dkr::runtime::online_presentation::drawing_split_sky = false;
    pass.nested = false;
    dkr::runtime::online_presentation::drawing_port.store(dkr::runtime::online_presentation::kNoPass,
                                                          std::memory_order_relaxed);
}
extern "C" int dkr_probe_local_pass_ready(void) {
    return pass.ready ? 1 : 0;
}
extern "C" int dkr_probe_local_pass_detail(void) {
    // Honour local detail during a private split draw as well. Canonical
    // rendering remains governed by the negotiated room rule.
    return pass.nested && pass.maximum_detail;
}
extern "C" int dkr_probe_local_pass_viewer(void) {
    return pass.nested && !pass.split ? static_cast<int>(pass.port) : -1;
}
// Before the driver's draw capture: observations of the presented frame are
// the local pass's (render entry state + local render) followed by whatever
// the rest of the tick observed after the canonical render.
extern "C" int dkr_probe_local_pass_compose_events(void) {
    if (!pass.ready)
        return 0;
    dkr_probe_hud_general_range(pass.general); // The rest of the tick's shared HUD.
    const unsigned now = dkr_probe_draw_now();
    pass.suffix.resize(now >= pass.canonical_draws ? now - pass.canonical_draws : 0);
    if (dkr_probe_draw_raw(pass.suffix.data(), pass.canonical_draws, unsigned(pass.suffix.size())) !=
        pass.suffix.size()) {
        pass.ready = false;
        return 0;
    }
    dkr_probe_draw_sidecar_load(pass.drawl.data());
    dkr_probe_draw_append(pass.suffix.data(), unsigned(pass.suffix.size()));
    return 1;
}
extern "C" const uint8_t* dkr_probe_local_pass_image(const uint8_t* ram, size_t bytes, uint32_t root) {
    if (bytes < kRamBytes || (!pass.ready && !pass.dialogue.last))
        return nullptr;
    const auto end = pass.dialogue.read(ram, guest_symbols().display_lists + 8U);
    const auto& menu = pass.dialogue;
    if (!pass.ready && !menu.hide(pass.physical, pass.observer, root, end))
        return nullptr;
    dkr::runtime::netplay::experimental::performance::Scope timing(Stage::OwnViewCompose);
    auto* out = [&] {
        auto* live = const_cast<std::uint8_t*>(ram);
        if (pass.page && incremental(live)) {
            // The presented buffer follows guest RAM incrementally; first undo
            // what the previous composition changed on top of it.
            const auto before = pass.presented_stamp;
            const bool kept = pass.presented.size() == bytes;
            snapshot(live, pass.presented, pass.presented_stamp, bytes);
            // Report every page written here to pass.composed. The copy above
            // moved only the pages written since `before` exactly when the
            // source answered with a newer stamp of the same source and length
            // (tracked_ram.hpp copy_changed, compared_ram.hpp mirror); in any
            // other case the whole buffer counts as written.
            const auto& after = pass.presented_stamp;
            const auto written = pass.source->versions();
            const bool followed = pass.composed.attach({pass.presented.data(), bytes}, pass.page);
            const auto pages = pass.composed.versions().size();
            const bool partial = followed && kept && before.source && before.generation &&
                                 before.source == after.source && before.length == bytes && after.length == bytes &&
                                 before.generation < after.generation && written.size() >= pages;
            if (partial) {
                for (std::size_t i = 0; i < pages; ++i)
                    if (written[i] > before.generation)
                        pass.composed.wrote(i);
            } else
                pass.composed.wrote_all();
            for (const auto i : pass.presented_dirty) {
                // A partial snapshot may already have restored this page.
                // It also marked the pages newer than the last snapshot.
                // Fall back to restoring every overlay if tracking changed.
                if (partial && written[i] > before.generation)
                    continue;
                std::memcpy(pass.presented.data() + std::size_t(i) * pass.page, ram + std::size_t(i) * pass.page,
                            pass.page);
                pass.composed.wrote(i);
            }
        } else {
            pass.presented.assign(ram, ram + bytes);
            pass.presented_stamp = {};
            pass.composed.detach();
        }
        pass.presented_dirty.clear();
        return pass.presented.data();
    }();
    const auto touch = [&](std::uint32_t from, std::uint32_t to) {
        if (pass.page)
            for (std::uint32_t i = from / std::uint32_t(pass.page); i <= (to - 1) / std::uint32_t(pass.page); ++i)
                pass.presented_dirty.push_back(i);
    };
    const auto omit_menu = [&] {
        std::memset(out + (menu.first - menu.base), 0, menu.last - menu.first);
        touch(menu.first - menu.base, menu.last - menu.base);
    };
    if (!pass.ready) {
        // No private camera was rendered. Keep the ordinary root image except
        // for this visitor's window. Never write through to the simulation.
        omit_menu();
        for (const auto i : pass.presented_dirty)
            pass.composed.wrote(i);
        return out;
    }
    // Pages the local pass owns: the local image, plus every byte the rest of
    // the tick wrote after the canonical render (RAM differs from S1).
    // The challenge HUD lazily creates sprites for the entire roster. The
    // shared HUD runs later from a different allocator snapshot. Even if a
    // slot number, size and tag match, its sprite commands may be unrelated.
    // Keep local arena assets together. Retain the canonical task's command
    // and geometry buffers, including its post-scene transitions.
    const auto& symbols = guest_symbols();
    const dkr_memory_view view{pass.image.data(), kRamBytes, unsigned(DKR_PROBE_REVISION)};
    const auto read = [&](std::uint32_t p) { return dkr_memory_read(view, p, 4); };
    const auto header = read(symbols.level_header);
    std::size_t first = 0, last = 0, task = 0, task_end = 0;
    if (!pass.split && dkr_memory_range(view, header, 0x4d, 4) &&
        dkr::runtime::netplay::minigames::is_minigame(dkr_memory_read(view, header + 0x4c, 1))) {
        const auto pool = dkr_memory_pools(view);
        const auto slots = dkr_memory_pool(view, 0);
        if (slots != DKR_MEMORY_ERROR) {
            const auto base = read(pool + 8);
            const auto table = base - 0x80000000U;
            // Display-list storage is one allocation per task. Walk the
            // occupied chain only while the list belongs to the pool.
            std::uint32_t index = 0;
            for (std::uint32_t n = 0; n < slots && index < slots; ++n) {
                const auto slot = base + index * 20U;
                const auto data = read(slot), size = read(slot + 4);
                if (data <= pass.begin[0] && pass.begin[0] - data < size && dkr_memory_slot(view, 0, index) &&
                    dkr_memory_read(view, slot + 8, 2)) {
                    first = table + slots * 20U;
                    last = table + read(pool + 12);
                    task = data - 0x80000000U;
                    task_end = task + size;
                    break;
                }
                index = dkr_memory_read(view, slot + 12, 2);
            }
        }
    }
    const auto overlay = [&](std::size_t at, std::size_t length) {
        if (last && at < last && at + length > first) {
            const auto end = at + length;
            while (at < end) {
                const bool asset = at >= first && at < last && (at < task || at >= task_end);
                const auto next = std::min(end, at < first      ? first
                                                : at < task     ? task
                                                : at < task_end ? task_end
                                                : at < last     ? last
                                                                : end);
                if (asset)
                    std::memcpy(out + at, pass.image.data() + at, next - at);
                else
                    dkr::online_stability::compose_camera_page(out + at, pass.image.data() + at, ram + at,
                                                               pass.s1.data() + at, next - at);
                at = next;
            }
            return;
        }
        dkr::online_stability::compose_camera_page(out + at, pass.image.data() + at, ram + at, pass.s1.data() + at,
                                                   length);
    };
    if (pass.page) {
        for (const auto i : pass.local_pages) {
            overlay(std::size_t(i) * pass.page, pass.page);
            pass.presented_dirty.push_back(i);
        }
    } else
        overlay(0, kRamBytes);
    // Where the canonical world began: call the local list instead, then
    // no-ops up to where the canonical world ended, so the commands the rest
    // of the tick appended follow unchanged.
    const auto from = pass.begin[0] - 0x80000000U, to = pass.canonical[0] - 0x80000000U;
    std::memset(out + from, 0, to - from);
    if (to > from)
        touch(from, to);
    if (to - from >= 8) {
        const std::uint32_t call[2] = {0x06000000U, pass.local_list}; // gSPDisplayList (G_DL, push)
        std::memcpy(out + from, call, 8);
    }
    // The root command suffix is owned entirely by the tick after render_scene.
    // Byte equality with S1 cannot tell whether a command was rewritten with
    // the same byte. Copy the actual live commands, including the validated
    // full-sync and end-list words, without manufacturing any new commands.
    const auto suffix = pass.canonical[0];
    const bool complete = suffix >= 0x80000000U && end <= 0x80000000U + kRamBytes && end >= suffix &&
                          end - suffix >= 16 && !((end | suffix) & 7U);
    if (complete && (end <= pass.local_list || pass.local[0] + 8U <= suffix)) {
        std::memcpy(out + to, ram + to, end - suffix);
        touch(to, end - 0x80000000U);
        if (menu.hide(pass.physical, pass.observer, suffix, end))
            omit_menu();
    }
    // The shared HUD range can survive a tick that skips the HUD. Only
    // suppress commands in the current root suffix before its terminator.
    if (!pass.split && complete && pass.general[0] >= suffix && pass.general[1] > pass.general[0] &&
        pass.general[1] <= end - 16U && pass.general[1] - pass.general[0] < 0x40000U) {
        std::memset(out + (pass.general[0] - 0x80000000U), 0, pass.general[1] - pass.general[0]);
        touch(pass.general[0] - 0x80000000U, pass.general[1] - 0x80000000U);
    }
    // The rest of the tick still drew the split-screen divider (borders.c
    // divider_draw / divider_clear_coverage) as black fill rectangles across
    // the middle of the screen. Keep their state commands, drop the fills.
    std::uint32_t divider = 0;
    for (const auto& e : pass.suffix) {
        if (pass.split)
            break; // Keep the real dividers in the split picture.
        if (e.kind == DKR_OWNED_ONLINE_DIVIDER_BEGIN) {
            divider = e.address;
            continue;
        }
        if (e.kind != DKR_OWNED_ONLINE_DIVIDER_END || !divider)
            continue;
        for (std::uint32_t at = divider; at + 8 <= e.address && at - 0x80000000U + 8 <= kRamBytes; at += 8) {
            std::uint32_t word0;
            std::memcpy(&word0, out + (at - 0x80000000U), 4);
            if ((word0 >> 24) == 0xF6U) { // G_FILLRECT
                std::memset(out + (at - 0x80000000U), 0, 8);
                touch(at - 0x80000000U, at - 0x80000000U + 8);
            }
        }
        divider = 0;
    }
    // Everything composed on top of the RAM copy, for the copies that follow.
    for (const auto i : pass.presented_dirty)
        pass.composed.wrote(i);
    return out;
}
// The image dkr_probe_local_pass_image just returned, as a source whose copies
// can follow it page by page (a dkr::online_stability::RamSource*), or null
// when it has to be copied whole. DKR_OWN_VIEW_FULL_COPY=1 always copies whole
// (diagnostics: the cost before incremental publication).
extern "C" void* dkr_probe_local_pass_source(void) {
    static const bool whole = [] {
        const char* flag = std::getenv("DKR_OWN_VIEW_FULL_COPY");
        return flag && flag[0] == '1' && !flag[1];
    }();
    if (whole || !pass.ready || !pass.composed.tracked() || pass.composed.memory().data() != pass.presented.data())
        return nullptr;
    return static_cast<dkr::online_stability::RamSource*>(&pass.composed);
}

// guest-hooks "owned-allocation-failure-report" (diagnostics only).
extern "C" void DKR_EIGHT_NAME(allocation_failed)(uint32_t pool, uint32_t size) {
    static unsigned reported = 0;
    if (reported < 32) {
        ++reported;
        std::fprintf(stderr, "[rollback][world-load] allocation failed pool=%u size=%u objects=%u\n", pool, size,
                     world_load.objects);
    }
}
// Diagnostics only: who races as whom, once per race.
static void report_racers(std::uint8_t* rdram) {
    static std::uint32_t reported = 0;
    const auto race = active(rdram) ? static_cast<std::uint32_t>(MEM_W(0, block(kRaces))) : 0U;
    if (!race || race == reported)
        return;
    const auto ports = symbol_word(rdram, guest_symbols().racers_by_port);
    if (!guest_pointer(ports, kHumanRacers * 4))
        return;
    reported = race;
    char line[160];
    int used = 0;
    for (unsigned p = 0; p < static_cast<std::uint32_t>(MEM_W(0, block(kHumans))); ++p) {
        const auto object = symbol_word(rdram, ports + p * 4);
        const auto data = racer_data(rdram, object);
        if (data && used >= 0 && used < int(sizeof(line)))
            used += std::snprintf(line + used, sizeof(line) - used, " p%u=%u/model%u", p + 1,
                                  unsigned(MEM_BU(3, guest(data))), unsigned(MEM_HU(0x2C, guest(object))));
    }
    std::fprintf(stderr, "[rollback][race-setup] characters%s\n", used ? line : " none");
}
extern "C" void DKR_EIGHT_NAME(render_begin)(uint8_t* rdram, recomp_context* ctx) {
    namespace performance = dkr::runtime::netplay::experimental::performance;
    if (pass.nested)
        return;
    report_racers(rdram);
    pass.timing = performance::enabled();
    pass.ran = false;
    if (pass.timing) {
        pass.started = std::chrono::steady_clock::now();
        pass.part = {};
        sample_world_load(rdram);
    }
    pass.port = dkr::runtime::online_presentation::local_port.load(std::memory_order_relaxed);
    pass.physical = pass.port; // Before Settings slot and cutscene camera selection.
    // JOINTVENTURE: the port's racer is the one in its Settings slot. During an
    // in-level cutscene it shows that slot's viewport, or the lead's for racers
    // 5 to 8, who have no canonical viewport (jointventure_policy.hpp).
    if (const auto scene = dkr_probe_jv_scene(rdram)) {
        pass.port = dkr_probe_jv_port_slot(rdram, pass.port);
        if (MEM_BU(0, guest(guest_symbols().cutscene_camera)) != 0) {
            namespace jv = dkr::runtime::netplay::jointventure;
            // Door sequences author one lead camera. Secondary cameras may
            // still be parked at their previous positions during the unlock.
            pass.port = scene == unsigned(jv::Scene::Hub) ? 0U : jv::cutscene_view_slot(pass.port);
        }
    }
    pass.armed = local_pass_eligible(rdram, pass.port);
    if (!pass.reported && dkr::runtime::online_presentation::presentation_tick.load(std::memory_order_relaxed)) {
        pass.reported = true; // Diagnostics only: why the first presentable tick did or did not get a pass.
        const auto& s = guest_symbols();
        std::fprintf(
            stderr, "[rollback][local-pass] first presentable tick port=%u layout=%d my-racer=%u armed=%u\n", pass.port,
            static_cast<std::int32_t>(symbol_word(rdram, s.scene_viewports)),
            unsigned(dkr::runtime::online_view::requested_layout.load() == dkr::runtime::online_view::Layout::MyRacer),
            unsigned(pass.armed));
    }
    if (pass.armed) {
        pass.entry.emplace(*ctx);
        pass.holders[0] = static_cast<std::uint32_t>(ctx->r4);
        pass.holders[1] = static_cast<std::uint32_t>(ctx->r5);
        pass.holders[2] = static_cast<std::uint32_t>(ctx->r6);
        pass.holders[3] = static_cast<std::uint32_t>(ctx->r7);
        read_cursors(rdram, pass.begin);
        pass.mark = std::chrono::steady_clock::now();
        capture_entry(rdram);
        lap(0);
        pass.entry_draws = dkr_probe_draw_now();
        save_natives(pass.draw0, pass.sim0);
        dkr_probe_audio_guards_capture(pass.guards0);
        lap(1);
    }
    // After S0: the canonical render of a JOINTVENTURE hub or boss arena leaves
    // out the decorative objects retail prunes in multiplayer; the local pass
    // starts from S0 and draws them. The same on every peer, armed or not.
    dkr_probe_jv_canonical_hide(rdram);
}

using GuestFunction = void (*)(uint8_t*, recomp_context*);
extern "C" void DKR_EIGHT_NAME(render_end)(uint8_t* rdram, recomp_context*, GuestFunction render,
                                           GuestFunction rdp_init, GuestFunction hud_general) {
    namespace performance = dkr::runtime::netplay::experimental::performance;
    if (pass.nested)
        return;
    if (pass.armed) {
        pass.armed = false;
        pass.ran = true;
        lap(2); // canonical render
        read_cursors(rdram, pass.canonical);
        pass.canonical_draws = dkr_probe_draw_now();
        pass.canonical_overflowed = dkr_probe_draw_invalid() != 0;
        snapshot(rdram, pass.s1, pass.s1_stamp, kRamBytes);
        save_natives(pass.draw1, pass.sim1);
        dkr_probe_audio_guards_capture(pass.guards1);
        restore_entry(rdram);
        load_natives(pass.draw0, pass.sim0);
        dkr_probe_audio_guards_restore(pass.guards0);
        lap(3); // save S1 + restore S0
        if (!pass.split)
            face_local_racer(rdram, pass.port);
        // Its own registers, odd float pointer included (guest_call_context.hpp).
        dkr::runtime::GuestCallContext local(pass.entry->context);
        // Retail render code reads uninitialised stack (func_80026430's spE8[2],
        // decomp tracks.c:739). Start the local pass from a zeroed game-thread
        // stack below sp, so what it reads never depends on earlier frames;
        // S1 restores those bytes afterwards.
        {
            // Only inside the game thread's stack (gThread3Stack, 0x2000 bytes).
            const auto sp = static_cast<std::uint32_t>(local->r29);
            const auto stack = guest_symbols().game_stack;
            if (sp > stack && sp <= stack + 0x2000U)
                std::memset(rdram + (stack - 0x80000000U), 0, sp - stack);
        }
        // The local pass draws into the other frame slot's heaps (no size
        // limit from the canonical lists) and ends its list with G_ENDDL; the
        // presented list calls it in place of the canonical world.
        const auto heaps = other_slot(rdram);
        bool fits = true;
        for (unsigned i = 0; i < kCursors; ++i) {
            fits = fits && guest_pointer(heaps.base[i], 8);
            if (fits)
                MEM_W(0, guest(pass.holders[i])) = static_cast<std::int32_t>(heaps.base[i]);
        }
        if (fits) {
            // A settings change applies to the next picture. The opaque and
            // translucent draws must agree on the pose, shading and reflective UVs.
            pass.maximum_detail =
                dkr::runtime::online_presentation::maximum_racer_detail.load(std::memory_order_relaxed);
            pass.nested = true;
            namespace op = dkr::runtime::online_presentation;
            op::drawing_split_sky = pass.split;
            op::drawing_port.store(pass.split ? op::kNoPass : pass.port, std::memory_order_relaxed);
            TajCounter counter;
            counter.place(rdram);
            render(rdram, local.get());
            counter.restore(rdram);
            op::drawing_split_sky = false;
            // The shared HUD (minimap and race-wide text) as a 1P race draws
            // it; the rest of the tick's multiplayer copy is left out of the
            // presented list (dkr_probe_local_pass_image).
            if (!pass.split) {
                dkr::runtime::GuestCallContext call(pass.entry->context);
                call->r4 = static_cast<gpr>(static_cast<std::int32_t>(pass.holders[0]));
                rdp_init(rdram, call.get());
                call.reset(pass.entry->context);
                call->r4 = static_cast<gpr>(static_cast<std::int32_t>(pass.holders[0]));
                call->r5 = static_cast<gpr>(static_cast<std::int32_t>(pass.holders[1]));
                call->r6 = static_cast<gpr>(static_cast<std::int32_t>(pass.holders[2]));
                call->r7 = static_cast<gpr>(MEM_W(0x10, pass.entry->context.r29)); // render_scene's updateRate
                hud_general(rdram, call.get());
            }
            if (!pass.split && pass.port >= kRetailPlayers)
                store_banked_hud(rdram);
            else if (const auto hud = symbol_word(rdram, guest_symbols().player_hud);
                     !pass.split && guest_pointer(hud, 59 * 0x20)) {
                const auto digit = static_cast<std::int8_t>(MEM_B(kTimerDigit, guest(hud)));
                timer_digit = digit >= 0 && digit < 10 ? digit : std::int8_t(0);
            }
            pass.nested = false;
            dkr::runtime::online_presentation::drawing_port.store(dkr::runtime::online_presentation::kNoPass,
                                                                  std::memory_order_relaxed);
            read_cursors(rdram, pass.local);
            fits = guest_pointer(pass.local[0], 8);
            if (fits) {
                MEM_W(0, guest(pass.local[0])) = static_cast<std::int32_t>(0xB8000000U); // G_ENDDL
                MEM_W(4, guest(pass.local[0])) = 0;
            }
            pass.local_list = heaps.base[0];
        }
        lap(4); // local render
        if (fits) {
            snapshot(rdram, pass.image, pass.image_stamp, kRamBytes);
            // Pages written after the S1 snapshot: the S0 restore and the
            // local pass. Everything else is the same in S0, S1 and the image.
            pass.local_pages.clear();
            const auto versions = incremental(rdram) ? pass.source->versions() : std::span<const std::uint64_t>();
            pass.page = incremental(rdram) ? pass.source->page_size() : 0;
            if (pass.page && pass.s1_stamp.source && versions.size() * pass.page >= kRamBytes) {
                for (std::uint32_t i = 0; i < kRamBytes / pass.page; ++i)
                    if (versions[i] > pass.s1_stamp.generation)
                        pass.local_pages.push_back(i);
            } else
                pass.page = 0; // Full-image composition.
            pass.drawl.resize(dkr_probe_draw_sidecar_bytes());
            dkr_probe_draw_sidecar_save(pass.drawl.data());
            pass.ready = true;
            ++pass.passes;
        } else
            ++pass.skipped;
        lap(5); // image
        restore_snapshot(rdram, pass.s1, pass.s1_stamp, fits ? pass.image_stamp : dkr::online_stability::MirrorStamp{});
        // The presented observations are the local pass's plus the rest of the
        // tick's; the canonical render's own are dropped. When those ran past
        // the observation budget (four viewports of eight racers in a busy hub),
        // every later observation of the tick would be lost with them, the
        // split-screen divider's among them, and the presented frame would keep
        // the divider. Collect the rest of the tick from render entry instead.
        if (pass.ready && pass.canonical_overflowed && pass.entry_draws) {
            load_natives(pass.draw0, pass.sim1);
            pass.canonical_draws = pass.entry_draws;
            const auto level = symbol_word(rdram, guest_symbols().level_header);
            if (pass.overflow_reported_level != level) {
                pass.overflow_reported_level = level; // Diagnostics only.
                std::fprintf(stderr,
                             "[rollback][local-pass] canonical observations overflowed; the rest of the tick is "
                             "collected from render entry (port=%u)\n",
                             pass.port);
            }
        } else
            load_natives(pass.draw1, pass.sim1);
        dkr_probe_audio_guards_restore(pass.guards1);
        lap(6); // restore S1
        if (pass.timing && (pass.passes + pass.skipped) % 300 == 0) {
            const double n = double(pass.passes + pass.skipped);
            std::fprintf(stderr,
                         "[rollback][local-pass-cost] passes=%.0f s0=%.2f natives0=%.2f canonical=%.2f s1+restore=%.2f "
                         "local=%.2f image=%.2f restore=%.2f ms\n",
                         n, pass.cost[0] / n, pass.cost[1] / n, pass.cost[2] / n, pass.cost[3] / n, pass.cost[4] / n,
                         pass.cost[5] / n, pass.cost[6] / n);
        }
        if ((pass.passes + pass.skipped) % 600 == 1)
            std::fprintf(stderr, "[rollback][local-pass] port=%u passes=%llu skipped=%llu dl=%u/%u\n", pass.port,
                         static_cast<unsigned long long>(pass.passes), static_cast<unsigned long long>(pass.skipped),
                         pass.local[0] - pass.begin[0], pass.canonical[0] - pass.begin[0]);
    }
    // The canonical render is over: the objects it left out are drawn again.
    dkr_probe_jv_canonical_show(rdram);
    if (!pass.timing)
        return;
    pass.timing = false;
    const auto whole = std::uint64_t(
        std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - pass.started).count());
    performance::record(Stage::RenderPass, whole);
    // A tick without the own-view pass is the canonical render alone.
    performance::record(Stage::CanonicalRender, pass.ran ? pass.part[0] : whole);
    if (pass.ran) {
        performance::record(Stage::OwnViewRender, pass.part[1]);
        performance::record(Stage::OwnViewCopies, pass.part[2]);
    }
}
