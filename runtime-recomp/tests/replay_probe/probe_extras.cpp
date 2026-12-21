// Racers 5 to 8 of an online race: controller rumble, fog zones and the input of
// the custom-vehicle picker (guest-hooks "owned-eight-rumble*", "owned-eight-fog*"
// and "owned-eight-vehicle-picker"). The retail code keeps all three in arrays of
// four. Their state lives in the checkpointed eight-racer block
// (netplay/eight_racer_block.h) and only changes inside the guest tick, so every
// peer has it and rollback restores it. With 2 to 4 racers the block does not
// exist and every function returns at once.
#include "probe_eight.h"
#include "probe_input.h"
#include "eight_humans/policy.hpp"
#include "eight_humans/race_extras.hpp"
#include "eight_humans_symbols.hpp"
#include "netplay/eight_racer_block.h"
#include "recomp.h"
#include <bit>
#include <cstdint>
#include <cstdio>

#define DKR_EXTRAS_JOIN2(a, b) a##b
#define DKR_EXTRAS_JOIN(a, b) DKR_EXTRAS_JOIN2(a, b)
#if DKR_PROBE_REVISION == 77
#define DKR_EXTRAS_NAME(name) DKR_EXTRAS_JOIN(dkr_experimental_v77_eight_extras_, name)
#else
#define DKR_EXTRAS_NAME(name) DKR_EXTRAS_JOIN(dkr_experimental_v80_eight_extras_, name)
#endif

namespace {
using namespace dkr::runtime::eight_humans;
constexpr std::uint32_t kPad = 0x020; // probe_eight.h pads[8]
constexpr unsigned kExtra = kHumanRacers - kRetailPlayers;
static_assert(DKR_EIGHT_RUMBLE + kExtra * 16 <= DKR_EIGHT_RUMBLE_READY);
static_assert(DKR_EIGHT_FOG + kExtra * DKR_EIGHT_FOG_BYTES <= DKR_EIGHT_PICKER);

const symbols::Symbols& guest_symbols() {
    return symbols::for_revision(DKR_PROBE_REVISION == 80);
}
gpr guest(std::uint32_t address) {
    return static_cast<gpr>(static_cast<std::int32_t>(address));
}
gpr block(std::uint32_t offset) {
    return guest(DKR_EIGHT_BLOCK + offset);
}
std::uint32_t word(std::uint8_t* rdram, std::uint32_t address) {
    return static_cast<std::uint32_t>(MEM_W(0, guest(address)));
}
bool guest_pointer(std::uint32_t value, std::uint32_t span) {
    return value >= 0x80000000U && value < 0x80800000U - span;
}
// Racers of a 5 to 8 racer world, or 0.
unsigned wide(const std::uint8_t* rdram) {
    const auto humans = dkr_eight_word(rdram, DKR_EIGHT_HUMANS);
    return dkr_eight_word(rdram, 0) == DKR_EIGHT_MAGIC && humans > kRetailPlayers && humans <= kHumanRacers ? humans
                                                                                                            : 0U;
}

Rumble load_rumble(std::uint8_t* rdram, unsigned player) {
    const auto at = block(DKR_EIGHT_RUMBLE + (player - kRetailPlayers) * 16);
    Rumble r;
    r.type = MEM_H(0, at);
    r.strength = MEM_H(2, at);
    r.timer = MEM_H(4, at);
    r.lingering = MEM_H(6, at);
    r.spin = MEM_H(8, at);
    r.running = (MEM_HU(10, at) & 1) != 0;
    r.spinning = (MEM_HU(10, at) & 2) != 0;
    return r;
}
void store_rumble(std::uint8_t* rdram, unsigned player, const Rumble& r) {
    const auto at = block(DKR_EIGHT_RUMBLE + (player - kRetailPlayers) * 16);
    MEM_H(0, at) = r.type;
    MEM_H(2, at) = r.strength;
    MEM_H(4, at) = r.timer;
    MEM_H(6, at) = r.lingering;
    MEM_H(8, at) = r.spin;
    MEM_H(10, at) = static_cast<std::int16_t>((r.running ? 1 : 0) | (r.spinning ? 2 : 0));
}

Fog load_fog(std::uint8_t* rdram, unsigned player) {
    const auto at = block(DKR_EIGHT_FOG + (player - kRetailPlayers) * DKR_EIGHT_FOG_BYTES);
    Fog fog;
    for (unsigned i = 0; i < 5; ++i) {
        fog.now[i] = MEM_W(i * 4, at);
        fog.step[i] = MEM_W(20 + i * 4, at);
        fog.target[i] = MEM_W(40 + i * 4, at);
    }
    fog.timer = MEM_W(60, at);
    fog.changer = static_cast<std::uint32_t>(MEM_W(64, at));
    return fog;
}
void store_fog(std::uint8_t* rdram, unsigned player, const Fog& fog) {
    const auto at = block(DKR_EIGHT_FOG + (player - kRetailPlayers) * DKR_EIGHT_FOG_BYTES);
    for (unsigned i = 0; i < 5; ++i) {
        MEM_W(i * 4, at) = fog.now[i];
        MEM_W(20 + i * 4, at) = fog.step[i];
        MEM_W(40 + i * 4, at) = fog.target[i];
    }
    MEM_W(60, at) = fog.timer;
    MEM_W(64, at) = static_cast<std::int32_t>(fog.changer);
}
} // namespace

// rumble_set and rumble_set_fade entry (a0 = player, a1 = type, a2 = strength as
// a float). The retail body ignores players past 4, so it runs unchanged.
extern "C" void DKR_EXTRAS_NAME(rumble_set)(uint8_t* rdram, recomp_context* ctx, int fade) {
    // JOINTVENTURE: a racer's Settings slot is not its port once the lead
    // changed; rumble the controller of the player in that slot.
    if (dkr_probe_jv_scene(rdram) && static_cast<std::int16_t>(ctx->r4) >= 0)
        ctx->r4 = static_cast<gpr>(dkr_probe_jv_slot_port(rdram, static_cast<unsigned>(ctx->r4)));
    const auto player = static_cast<std::int16_t>(ctx->r4);
    const auto type = static_cast<std::uint8_t>(ctx->r5);
    const unsigned humans = wide(rdram);
    if (player < static_cast<std::int16_t>(kRetailPlayers) || player >= static_cast<std::int16_t>(humans) ||
        type >= 19 || MEM_W(DKR_EIGHT_RUMBLE_READY, block(0)) != 1)
        return;
    const auto& s = guest_symbols();
    const auto table = word(rdram, s.rumble_table);
    if (!guest_pointer(table, 19 * 4))
        return;
    auto r = load_rumble(rdram, static_cast<unsigned>(player));
    rumble_request(r, type, MEM_H(type * 4, guest(table)), MEM_H(type * 4 + 2, guest(table)),
                   fade ? std::bit_cast<float>(static_cast<std::uint32_t>(ctx->r6)) : 1.0F,
                   MEM_BU(0, guest(s.rumble_on)) != 0);
    store_rumble(rdram, static_cast<unsigned>(player), r);
}

// rumble_update entry (a0 = updateRate), once per frame from input_update: the
// same motor program for players 5 to 8. Its motor commands join the retail ones
// in this frame's confirmed output (probe_input.c).
extern "C" void DKR_EXTRAS_NAME(rumble_update)(uint8_t* rdram, recomp_context* ctx) {
    const unsigned humans = wide(rdram);
    if (!humans)
        return;
    if (MEM_W(DKR_EIGHT_RUMBLE_READY, block(0)) != 1) {
        for (unsigned p = kRetailPlayers; p < kHumanRacers; ++p)
            store_rumble(rdram, p, Rumble{});
        MEM_W(DKR_EIGHT_RUMBLE_READY, block(0)) = 1;
    }
    // Retail first waits until it detected a Rumble Pak in some port. Every port
    // of an online race has one (osMotorInit in probe_input.c), so skip that.
    const bool kill = MEM_W(0, guest(guest_symbols().rumble_kill)) != 0;
    for (unsigned p = kRetailPlayers; p < humans; ++p) {
        auto r = load_rumble(rdram, p);
        const auto motor = rumble_step(r, static_cast<std::int32_t>(ctx->r4), kill);
        store_rumble(rdram, p, r);
        if (motor != Motor::Keep)
            dkr_probe_motor_emit(p, motor == Motor::Start);
    }
}

// set_fog and reset_fog return (index = a0 at entry). Only load_level sets
// player 4's fog, as the last of four equal ones: the level's own fog.
extern "C" void DKR_EXTRAS_NAME(fog_level)(uint8_t* rdram, uint32_t index, int reset) {
    if (index != kRetailPlayers - 1 || !wide(rdram))
        return;
    const auto level = guest(guest_symbols().fog + index * 0x38);
    for (unsigned p = kRetailPlayers; p < kHumanRacers; ++p) {
        Fog fog;
        const auto before = load_fog(rdram, p);
        for (unsigned i = 0; i < 5; ++i) {
            // reset_fog moves the planes away and leaves each player's colour.
            fog.now[i] = reset && i < 3 ? before.now[i] : MEM_W(i * 4, level);
            fog.target[i] = fog.now[i] >> 16;
        }
        store_fog(rdram, p, fog);
    }
}

// obj_loop_fogchanger entry: the zone's test for players 5 to 8. Retail looks
// at the cutscene cameras while one is active; races with two or more players
// have none, so this always uses the racer.
extern "C" void DKR_EXTRAS_NAME(fog_zone)(uint8_t* rdram, uint32_t zone) {
    const unsigned humans = wide(rdram);
    const auto ports = humans ? word(rdram, guest_symbols().racers_by_port) : 0U;
    if (!humans || MEM_W(8, block(0)) == 0 || !guest_pointer(zone, 0x80) || !guest_pointer(ports, kHumanRacers * 4))
        return; // +8: an admitted race runs (probe_eight.h).
    const auto entry = word(rdram, zone + 0x3C);
    if (!guest_pointer(entry, 0x14))
        return;
    const auto real = [&](std::uint32_t address) { return std::bit_cast<float>(word(rdram, address)); };
    for (unsigned p = kRetailPlayers; p < humans; ++p) {
        const auto object = word(rdram, ports + p * 4);
        auto fog = load_fog(rdram, p);
        if (!guest_pointer(object, 0x68) || fog.changer == zone)
            continue;
        const float x = real(object + 0x0C) - real(zone + 0x0C), z = real(object + 0x14) - real(zone + 0x14);
        const float xx = x * x, zz = z * z, distance = xx + zz;
        if (!(distance < real(zone + 0x78)))
            continue;
        const auto at = guest(entry);
        fog_enter(fog, {MEM_BU(0x09, at), MEM_BU(0x0A, at), MEM_BU(0x0B, at), MEM_H(0x0C, at), MEM_H(0x0E, at)},
                  MEM_H(0x10, at), zone);
        store_fog(rdram, p, fog);
    }
}

// update_fog return (a1 at entry = updateRate), once per canonical render_scene.
// The own-view pass runs render_scene a second time and must not advance it.
extern "C" void DKR_EXTRAS_NAME(fog_update)(uint8_t* rdram, uint32_t update_rate) {
    const unsigned humans = wide(rdram);
    if (!humans || dkr_probe_local_pass_viewer() >= 0)
        return;
    for (unsigned p = kRetailPlayers; p < humans; ++p) {
        auto fog = load_fog(rdram, p);
        if (fog.timer <= 0)
            continue;
        fog_step(fog, static_cast<std::int32_t>(update_rate));
        store_fog(rdram, p, fog);
    }
}

// Own-view pass of player 5 to 8, after this frame's update: their fog as the
// first viewport's, with nothing left for that pass to advance.
extern "C" void dkr_probe_eight_show_fog(uint8_t* rdram, unsigned player) {
    if (player < kRetailPlayers || player >= wide(rdram))
        return;
    const auto fog = load_fog(rdram, player);
    static std::uint32_t reported = 0; // Diagnostics only: zones this machine's view followed.
    if (fog.changer != reported) {
        reported = fog.changer;
        std::fprintf(stderr, "[rollback][fog] player=%u zone=%08X colour=%d,%d,%d near=%d far=%d time=%d\n", player + 1,
                     fog.changer, fog.target[0], fog.target[1], fog.target[2], fog.target[3], fog.target[4], fog.timer);
    }
    const auto shown = guest(guest_symbols().fog);
    for (unsigned i = 0; i < 5; ++i) {
        MEM_W(i * 4, shown) = fog.now[i];
        MEM_W(20 + i * 4, shown) = 0;
    }
    MEM_W(0x30, shown) = 0; // switchTimer
    MEM_W(0x34, shown) = 0; // fogChanger
}

// func_80092188 (track setup input) entry: what players 5 to 8 pressed, for the
// custom-vehicle picker (vehicle_world.cpp), which reads players 1 to 4 from the
// retail menu input.
extern "C" void DKR_EXTRAS_NAME(picker_input)(uint8_t* rdram) {
    const unsigned humans = dkr_eight_setup_players(rdram);
    if (!humans)
        return;
    // Column 5 holds the minigames, which seat four (netplay/minigame_seats.hpp).
    MEM_W(DKR_EIGHT_PICKER_PLAYERS, block(0)) =
        MEM_W(0, guest(guest_symbols().track_cursor_x)) == 5 ? 0 : static_cast<std::int32_t>(humans);
    const bool ignored = word(rdram, guest_symbols().menu_ignore_input) != 0;
    for (unsigned p = kRetailPlayers; p < humans; ++p) {
        const auto i = p - kRetailPlayers, pad = kPad + p * 8, repeat = DKR_EIGHT_PICKER_REPEAT + i * 2;
        auto value = static_cast<std::int8_t>(MEM_B(repeat, block(0)));
        auto delay = static_cast<std::int8_t>(MEM_B(repeat + 1, block(0)));
        const int x = menu_stick_pulse(value, delay, static_cast<std::int8_t>(MEM_B(pad + 4, block(0))));
        MEM_B(repeat, block(0)) = value;
        MEM_B(repeat + 1, block(0)) = delay;
        const auto pressed = static_cast<std::uint32_t>(MEM_HU(pad, block(0))) & ~MEM_HU(pad + 2, block(0));
        MEM_W(DKR_EIGHT_PICKER_BUTTONS + i * 4, block(0)) = ignored ? 0 : static_cast<std::int32_t>(pressed);
        MEM_W(DKR_EIGHT_PICKER_STICK_X + i * 4, block(0)) = ignored ? 0 : x;
    }
}
