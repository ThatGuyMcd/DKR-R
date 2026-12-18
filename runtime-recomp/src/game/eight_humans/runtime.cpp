#include "eight_humans/runtime.hpp"

#include "eight_humans_symbols.hpp"
#include "netplay/check_autopilot.hpp"
#include "revision_addresses.hpp"
#include "runtime_netplay.hpp"

#include "recomp.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>

namespace dkr::runtime::eight_humans {
namespace {

// Guest layouts (decomp include/structs.h, include/level_object_entries.h), offsets only:
//   Object:                 behaviorId 0x48 (s16, 1 = racer), Object_Racer* 0x64
//   Object_Racer:           playerIndex 0x000 (s16)
//   LevelObjectEntry_Racer: playerIndex 0x0E (s16)
//   Settings:               racers[8] 0x54, sizeof(Racer) 0x18, Racer.character 0x05 (s8)
//   LevelHeader:            race_type 0x4C
//   Camera:                 sizeof 0x44; gCameras[8], slots 4..7 are the cutscene copies of 0..3
constexpr std::uint32_t kObjectBehaviour = 0x48;
constexpr std::uint32_t kObjectRacer = 0x64;
constexpr std::uint16_t kBehaviourRacer = 1;
constexpr std::uint32_t kEntryPlayerIndex = 0x0E;
constexpr std::uint32_t kSettingsRacers = 0x54;
constexpr std::uint32_t kRacerSettingsSize = 0x18;
constexpr std::uint32_t kRacerCharacter = 0x05;
constexpr std::uint32_t kLevelRaceType = 0x4C;
constexpr std::uint32_t kCameraWords = 0x44 / 4;
constexpr std::uint32_t kCutsceneSlot = 4;
// Racer objects and the checkpoint table live in base RDRAM.
constexpr std::size_t kAutopilotRamBytes = 0x00800000U;

std::atomic<Mode> g_mode{Mode::Off};

struct BankedCamera {
    std::array<std::uint32_t, kCameraWords> follow{};
    std::array<std::uint32_t, kCameraWords> cutscene{};
    std::uint8_t zoom = 0;
    bool seeded = false;
};

// Guest-thread state. Every hook runs on the game thread.
struct RaceState {
    bool active = false;
    unsigned menu_players = 1;
    std::uint32_t frame = 0;
    std::array<Pad, kHumanRacers> pads{};
    std::array<bool, kHumanRacers> driving{};
    std::array<netplay::experimental::AutopilotState, kHumanRacers> drivers{};
    std::array<BankedCamera, kHumanRacers - kRetailPlayers> cameras{};
    int swapped_player = -1;
    bool finish_logged = false;
};
RaceState g_race;

gpr address(std::uint32_t value) {
    return static_cast<gpr>(static_cast<std::int32_t>(value));
}

bool revision_v80() {
    return revision_addresses::selected_revision() == rom::Revision::UsV80;
}

const symbols::Symbols& guest_symbols() {
    return symbols::for_revision(revision_v80());
}

bool guest_pointer(std::uint32_t value, std::uint32_t span) {
    return value >= 0x80000000U && value < 0x80800000U - span;
}

// Object_Racer pointer of a racer object, or 0.
std::uint32_t racer_data(std::uint8_t* rdram, std::uint32_t object) {
    if (!guest_pointer(object, kObjectRacer + 4) ||
        static_cast<std::uint16_t>(MEM_HU(kObjectBehaviour, address(object))) != kBehaviourRacer)
        return 0;
    const auto data = static_cast<std::uint32_t>(MEM_W(kObjectRacer, address(object)));
    return guest_pointer(data, 0x200) ? data : 0;
}

bool online() {
    auto& session = netplay::session();
    return session.active() || session.runtime_view().active;
}

void make_characters_distinct(std::uint8_t* rdram, unsigned menu_players) {
    const auto settings = static_cast<std::uint32_t>(MEM_W(0, address(guest_symbols().settings)));
    if (!guest_pointer(settings, kSettingsRacers + kHumanRacers * kRacerSettingsSize))
        return;
    std::array<std::int8_t, kHumanRacers> characters{};
    for (unsigned i = 0; i < kHumanRacers; ++i)
        characters[i] = static_cast<std::int8_t>(
            MEM_B(kSettingsRacers + i * kRacerSettingsSize + kRacerCharacter, address(settings)));
    const auto chosen = distinct_characters(characters, menu_players);
    for (unsigned i = 0; i < kHumanRacers; ++i)
        MEM_B(kSettingsRacers + i * kRacerSettingsSize + kRacerCharacter, address(settings)) = chosen[i];
}

void swap_camera(std::uint8_t* rdram, BankedCamera& bank) {
    const auto& s = guest_symbols();
    const auto follow = s.cameras;
    const auto cutscene = s.cameras + kCutsceneSlot * kCameraWords * 4;
    if (!bank.seeded) {
        // First update of this racer in this race: start from player 1's
        // camera; the racer's own follow camera then springs behind it.
        for (std::uint32_t w = 0; w < kCameraWords; ++w) {
            bank.follow[w] = static_cast<std::uint32_t>(MEM_W(w * 4, address(follow)));
            bank.cutscene[w] = static_cast<std::uint32_t>(MEM_W(w * 4, address(cutscene)));
        }
        bank.zoom = static_cast<std::uint8_t>(MEM_BU(0, address(s.zoom_levels)));
        bank.seeded = true;
    }
    for (std::uint32_t w = 0; w < kCameraWords; ++w) {
        const auto live_follow = static_cast<std::uint32_t>(MEM_W(w * 4, address(follow)));
        MEM_W(w * 4, address(follow)) = static_cast<std::int32_t>(bank.follow[w]);
        bank.follow[w] = live_follow;
        const auto live_cutscene = static_cast<std::uint32_t>(MEM_W(w * 4, address(cutscene)));
        MEM_W(w * 4, address(cutscene)) = static_cast<std::int32_t>(bank.cutscene[w]);
        bank.cutscene[w] = live_cutscene;
    }
    const auto live_zoom = static_cast<std::uint8_t>(MEM_BU(0, address(s.zoom_levels)));
    MEM_B(0, address(s.zoom_levels)) = static_cast<std::int8_t>(bank.zoom);
    bank.zoom = live_zoom;
}

// Progress line for in-game checks: per port, playerIndex/lap/finished
// (Object_Racer 0x000 s16, lap 0x193 s8, raceFinished 0x1D8 u8).
constexpr std::uint32_t kStatusFrames = 300;
void log_status(std::uint8_t* rdram) {
    const auto ports = static_cast<std::uint32_t>(MEM_W(0, address(guest_symbols().racers_by_port)));
    if (!guest_pointer(ports, kHumanRacers * 4))
        return;
    char line[256];
    int used = std::snprintf(line, sizeof(line), "frame=%u finish=%d", g_race.frame,
                             static_cast<int>(MEM_W(0, address(guest_symbols().race_finish_triggered))));
    for (unsigned port = 0; port < kHumanRacers; ++port) {
        const auto data = racer_data(rdram, static_cast<std::uint32_t>(MEM_W(port * 4, address(ports))));
        if (!data || used <= 0 || used >= static_cast<int>(sizeof(line)))
            continue;
        used += std::snprintf(line + used, sizeof(line) - used, " p%u=%d/lap%d/%s%s", port,
                              static_cast<std::int16_t>(MEM_H(0, address(data))),
                              static_cast<std::int8_t>(MEM_B(0x193, address(data))),
                              MEM_BU(0x1D8, address(data)) ? "done" : "racing", g_race.driving[port] ? "/drv" : "");
    }
    std::fprintf(stderr, "[eight-humans] %s\n", line);
}

} // namespace

void configure(Mode mode) {
    g_mode.store(mode, std::memory_order_release);
    if (mode != Mode::Off)
        std::fprintf(stderr, "[eight-humans] developer prototype enabled mode=%.*s\n",
                     static_cast<int>(mode_name(mode).size()), mode_name(mode).data());
}

Mode configured_mode() {
    return g_mode.load(std::memory_order_acquire);
}

bool race_active() {
    return g_race.active;
}

} // namespace dkr::runtime::eight_humans

using namespace dkr::runtime::eight_humans;

// track_setup_racers entry (a2 = playerCount). An admitted race is set up as
// if eight players had joined; anything else resets the prototype to idle.
extern "C" void dkr_eight_humans_setup_begin(std::uint8_t* rdram, recomp_context* ctx) {
    const Mode mode = configured_mode();
    if (mode == Mode::Off) {
        g_race.active = false;
        return;
    }
    const auto& s = guest_symbols();
    SetupFacts facts;
    facts.player_count = static_cast<std::int32_t>(ctx->r6);
    facts.game_mode = static_cast<std::int32_t>(MEM_W(0, address(s.game_mode)));
    const auto header = static_cast<std::uint32_t>(MEM_W(0, address(s.level_header)));
    facts.race_type = guest_pointer(header, kLevelRaceType + 1)
                          ? static_cast<std::int32_t>(MEM_BU(kLevelRaceType, address(header)))
                          : -1;
    facts.tracks_mode = MEM_W(0, address(s.tracks_mode)) != 0;
    facts.time_trial = MEM_BU(0, address(s.time_trial)) != 0;
    facts.online = online();
    const Refusal refusal = check_setup(mode, facts);
    g_race = RaceState{};
    if (refusal != Refusal::None) {
        std::fprintf(stderr, "[eight-humans] race not admitted reason=%.*s players=%d mode=%d race_type=%d tracks=%d\n",
                     static_cast<int>(refusal_name(refusal).size()), refusal_name(refusal).data(),
                     facts.player_count + 1, facts.game_mode, facts.race_type, facts.tracks_mode ? 1 : 0);
        return;
    }
    g_race.active = true;
    g_race.menu_players = static_cast<unsigned>(facts.player_count) + 1U;
    make_characters_distinct(rdram, g_race.menu_players);
    ctx->r6 = static_cast<gpr>(kSetupPlayerCount);
    std::fprintf(stderr, "[eight-humans] race admitted menu_players=%u humans=%u\n", g_race.menu_players, kHumanRacers);
}

// track_setup_racers returns: report what the guest actually built.
extern "C" void dkr_eight_humans_setup_end(std::uint8_t* rdram) {
    if (!g_race.active)
        return;
    const auto& s = guest_symbols();
    const auto count = static_cast<std::int32_t>(MEM_W(0, address(s.racer_count)));
    const auto ports = static_cast<std::uint32_t>(MEM_W(0, address(s.racers_by_port)));
    char line[128];
    int used = std::snprintf(line, sizeof(line), "racers=%d players=", count);
    for (unsigned port = 0; port < kHumanRacers && guest_pointer(ports, kHumanRacers * 4); ++port) {
        const auto data = racer_data(rdram, static_cast<std::uint32_t>(MEM_W(port * 4, address(ports))));
        const int player = data ? static_cast<std::int16_t>(MEM_H(0, address(data))) : -99;
        if (used > 0 && used < static_cast<int>(sizeof(line)))
            used += std::snprintf(line + used, sizeof(line) - used, "%s%d", port ? "," : "", player);
    }
    std::fprintf(stderr, "[eight-humans] race set up %s\n", line);
}

// obj_init_racer returns (a0 = object, a1 = its LevelObjectEntry_Racer). Retail
// keeps playerIndex 0..3 and turns anything else into a CPU racer (-1); in an
// eight-human race every entry index 0..7 is a human player.
extern "C" void dkr_eight_humans_racer_init(std::uint8_t* rdram, std::uint32_t object, std::uint32_t entry) {
    if (!g_race.active || !guest_pointer(entry, kEntryPlayerIndex + 2))
        return;
    const auto player = static_cast<std::int16_t>(MEM_H(kEntryPlayerIndex, address(entry)));
    const auto data = racer_data(rdram, object);
    if (!data || player < static_cast<std::int16_t>(kRetailPlayers) ||
        player >= static_cast<std::int16_t>(kHumanRacers))
        return;
    MEM_H(0, address(data)) = player;
}

// get_player_selected_vehicle entry (a0 = player): players the menus never
// asked drive player 1's vehicle instead of reading past gPlayerSelectVehicle[4].
extern "C" void dkr_eight_humans_vehicle_player(recomp_context* ctx) {
    if (!g_race.active)
        return;
    ctx->r4 = static_cast<gpr>(
        selected_vehicle_player(static_cast<unsigned>(static_cast<std::int32_t>(ctx->r4)), g_race.menu_players));
}

// input_update returns: one scripted frame for every driven player.
extern "C" void dkr_eight_humans_input_frame(std::uint8_t* rdram) {
    if (!g_race.active)
        return;
    const Mode mode = configured_mode();
    const unsigned revision = revision_v80() ? 80U : 77U;
    ++g_race.frame;
    for (unsigned player = 0; player < kHumanRacers; ++player) {
        g_race.driving[player] = false;
        if (!scripted(mode, player))
            continue;
        const auto observation = dkr::runtime::netplay::experimental::capture_autopilot_observation(
            rdram, kAutopilotRamBytes, revision, player, kHumanRacers - 1);
        dkr::runtime::netplay::PackedInput input{};
        // A finished racer is driven by the guest's own CPU code; leave its
        // controller to the retail input path (post-race menus).
        if (observation.valid && !observation.race_finished) {
            g_race.driving[player] = true;
            input = dkr::runtime::netplay::experimental::check_autopilot_drive(
                observation, g_race.frame, g_race.drivers[player],
                dkr::runtime::netplay::experimental::AutopilotSkill::Cpu);
        }
        g_race.pads[player].advance(input.buttons, input.stick_x, input.stick_y);
    }
    const bool finished = MEM_W(0, address(guest_symbols().race_finish_triggered)) != 0;
    if (g_race.frame % kStatusFrames == 0 || finished != g_race.finish_logged) {
        g_race.finish_logged = finished;
        log_status(rdram);
    }
}

// input_held/pressed/released/clamp_stick_x/y entry (a0 = player). Returns 1
// with v0 set, 2 with a0 set to the raw stick for input_clamp_stick_mag, or 0
// to run the retail body.
extern "C" int dkr_eight_humans_input(std::uint8_t*, recomp_context* ctx, unsigned kind) {
    if (!g_race.active)
        return 0;
    const auto player = static_cast<std::int32_t>(ctx->r4);
    if (player < 0 || player >= static_cast<std::int32_t>(kHumanRacers) || !g_race.driving[player])
        return 0;
    const Pad& pad = g_race.pads[static_cast<unsigned>(player)];
    switch (kind) {
    case 0:
        ctx->r2 = pad.held;
        return 1;
    case 1:
        ctx->r2 = pad.pressed();
        return 1;
    case 2:
        ctx->r2 = pad.released();
        return 1;
    case 3:
        ctx->r4 = static_cast<gpr>(pad.stick_x);
        return 2;
    case 4:
        ctx->r4 = static_cast<gpr>(pad.stick_y);
        return 2;
    default:
        return 0;
    }
}

// update_player_racer entry (a0 = racer object). Players 4..7 have no retail
// camera: set_active_camera(4..7) falls back to camera 0. Swap the player's
// banked follow and cutscene cameras into slot 0 for the length of its update.
extern "C" void dkr_eight_humans_camera_enter(std::uint8_t* rdram, std::uint32_t object) {
    g_race.swapped_player = -1;
    if (!g_race.active)
        return;
    const auto data = racer_data(rdram, object);
    if (!data)
        return;
    const auto player = static_cast<std::int16_t>(MEM_H(0, address(data)));
    if (player < 0 || !banked_camera(static_cast<unsigned>(player)))
        return;
    swap_camera(rdram, g_race.cameras[static_cast<unsigned>(player) - kRetailPlayers]);
    g_race.swapped_player = player;
}

// update_player_racer returns: put player 1's camera back. The racer's own
// playerIndex may have changed meanwhile (a finished racer turns into a CPU).
extern "C" void dkr_eight_humans_camera_leave(std::uint8_t* rdram, std::uint32_t) {
    if (g_race.swapped_player < 0)
        return;
    swap_camera(rdram, g_race.cameras[static_cast<unsigned>(g_race.swapped_player) - kRetailPlayers]);
    g_race.swapped_player = -1;
}
