// Minigames with 5 to 8 racers in the lobby (netplay/minigame_seats.hpp): the
// retail game sets up its four players and the other racers watch. Retail then
// writes the minigame's result as everyone's next starting place and puts the
// racers without one behind it, so a watcher would start the next race last.
// Keep the race grid of before the minigame for that race instead.
#include "probe_eight.h"
#include "eight_humans_symbols.hpp"
#include "eight_humans/policy.hpp"
#include "netplay/minigame_seats.hpp"
#include "recomp.h"
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
using namespace dkr::runtime::eight_humans;
constexpr std::uint32_t kRacers = 0x54, kStride = 0x18, kStartingPosition = 0x06; // Settings.racers[8]
gpr guest(std::uint32_t address) {
    return static_cast<gpr>(static_cast<std::int32_t>(address));
}
} // namespace

// track_setup_racers entry in a world with more than four racers, for a level
// that is played (not a menu's scene).
extern "C" void dkr_probe_modes_level(uint8_t* rdram, int race_type) {
    const gpr block = guest(DKR_EIGHT_BLOCK);
    const auto settings =
        static_cast<std::uint32_t>(MEM_W(0, guest(symbols::for_revision(DKR_PROBE_REVISION == 80).settings)));
    if (settings < 0x80000000U || settings >= 0x80800000U - kRacers - kHumanRacers * kStride)
        return;
    const bool minigame = dkr::runtime::netplay::minigames::is_minigame(race_type);
    MEM_W(DKR_EIGHT_CHECK_TICKS, block) = 0;
    const bool kept = MEM_W(DKR_EIGHT_GRID_KEPT, block) == 1;
    // "Try again" sets the same minigame up once more: the grid is already safe.
    if (minigame == kept || (!minigame && race_type != kRaceTypeDefault))
        return;
    for (unsigned i = 0; i < kHumanRacers; ++i) {
        const auto place = kRacers + i * kStride + kStartingPosition;
        if (minigame)
            MEM_B(DKR_EIGHT_GRID + i, block) = MEM_B(place, guest(settings));
        else
            MEM_B(place, guest(settings)) = MEM_B(DKR_EIGHT_GRID + i, block);
    }
    MEM_W(DKR_EIGHT_GRID_KEPT, block) = minigame;
}

// Self-test only. Its drivers rarely hit each other, so a battle can outlast a
// run: after DKR_OWNED_CHECK_MINIGAME_END ticks players 2 to 4 lose their last
// bananas, and retail ends the battle its own way. Every peer sets the same
// value; the count is checkpointed with the world.
extern "C" void dkr_probe_modes_check_end(uint8_t* rdram) {
    static const unsigned end = [] {
        const char* value = std::getenv("DKR_OWNED_CHECK_MINIGAME_END");
        return value ? unsigned(std::strtoul(value, nullptr, 10)) : 0U;
    }();
    if (!end)
        return;
    // Runs before the guest tick, like the pads: plain host-order access, not
    // the guarded one that belongs to running guest code.
    const auto ticks = dkr_eight_word(rdram, DKR_EIGHT_CHECK_TICKS) + 1U;
    if (ticks > end)
        return;
    dkr_eight_set_word(rdram, DKR_EIGHT_CHECK_TICKS, ticks);
    if (ticks != end)
        return;
    constexpr std::uint32_t kObjectData = 0x64, kBananas = 0x185;
    const auto word = [rdram](std::uint32_t address) {
        std::uint32_t value = 0;
        if (address >= 0x80000400U && address < 0x80800000U - 0x200U && address % 4 == 0)
            std::memcpy(&value, rdram + (address - 0x80000000U), 4);
        return value;
    };
    const auto ports = word(symbols::for_revision(DKR_PROBE_REVISION == 80).racers_by_port);
    for (unsigned port = 1; port < dkr::runtime::netplay::minigames::kSeats && word(ports); ++port) {
        const auto object = word(ports + port * 4);
        const auto data = object ? word(object + kObjectData) : 0U;
        if (data && word(data))
            rdram[((data - 0x80000000U) + kBananas) ^ 3U] = 0;
    }
    std::fprintf(stderr, "[check][minigame] players 2 to 4 are out after %u ticks\n", end);
}
