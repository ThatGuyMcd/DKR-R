// Results of a race with 5 to 8 online racers (guest-hooks "owned-eight-results-*"
// and "owned-eight-cup-*"). Retail's menus after a race know four players: the
// RANKINGS screen with how often each player finished in each place, and the
// screens and buttons around it. While the world has more than four racers, the
// counts of all players and all places live in the checkpointed block
// (netplay/eight_racer_block.h) and this file draws them in place of the four
// columns. The title, the options under the table and the flow stay retail's.
// With 2 to 4 racers every hook returns at once and nothing is written.
#include "probe_eight.h"
#include "jointventure_symbols.hpp"
#include "netplay/jointventure_policy.hpp"
#include "netplay/session_chat/race_faces.hpp"
#include "netplay/session_links/menu_control.hpp"
#include "eight_humans/policy.hpp"
#include "eight_humans/race_extras.hpp"
#include "eight_humans/rankings_layout.hpp"
#include "eight_humans_symbols.hpp"
#include "guest_call_context.hpp"
#include "recomp.h"
#include <bit>
#include <cstdint>
#include <cstdio>

#define DKR_RANKINGS_JOIN2(a, b) a##b
#define DKR_RANKINGS_JOIN(a, b) DKR_RANKINGS_JOIN2(a, b)
#if DKR_PROBE_REVISION == 77
#define DKR_RANKINGS_NAME(name) DKR_RANKINGS_JOIN(dkr_experimental_v77_eight_results_, name)
#else
#define DKR_RANKINGS_NAME(name) DKR_RANKINGS_JOIN(dkr_experimental_v80_eight_results_, name)
#endif

namespace {
using namespace dkr::runtime::eight_humans;
using GuestFunction = void (*)(uint8_t*, recomp_context*);
using PortraitLookup = uint32_t (*)(uint8_t*, recomp_context*, uint32_t);
constexpr std::uint32_t kActive = 0x008, kPads = 0x020;                                         // probe_eight.h
constexpr std::uint32_t kRacers = 0x54, kRacerBytes = 0x18;                                     // Settings.racers[8]
constexpr std::uint32_t kCharacter = 0x05, kPlace = 0x06;                                       // Racer
constexpr std::uint32_t kImageScale = 0x08, kImageX = 0x0C, kImageY = 0x10, kImageFrame = 0x18; // MenuAsset
constexpr std::uint32_t kAnyPlayer = 4; // PLAYER_MENU: the entry that sums up every player's menu input.
constexpr std::uint32_t kCentred = 12;  // ALIGN_MIDDLE_CENTER
constexpr unsigned kPlaces = 8;

const symbols::Symbols& guest_symbols() {
    return symbols::for_revision(DKR_PROBE_REVISION == 80);
}
gpr guest(std::uint32_t address) {
    return static_cast<gpr>(static_cast<std::int32_t>(address));
}
gpr block(std::uint32_t offset) {
    return guest(DKR_EIGHT_BLOCK + offset);
}
bool guest_pointer(std::uint32_t value, std::uint32_t span) {
    return value >= 0x80000000U && value < 0x80800000U - span;
}
std::int32_t float_bits(float value) {
    return std::bit_cast<std::int32_t>(value);
}
// Racers of a world with more than four, or 0. Unlike kActive this holds in
// the menus too.
unsigned racers(const std::uint8_t* rdram) {
    const auto humans = dkr_eight_word(rdram, DKR_EIGHT_HUMANS);
    return dkr_eight_word(rdram, 0) == DKR_EIGHT_MAGIC && humans > kRetailPlayers && humans <= kHumanRacers ? humans
                                                                                                            : 0U;
}
std::uint32_t count_at(unsigned player, unsigned place) {
    return DKR_EIGHT_RESULTS_PLACES + (player * kPlaces + place) * 2;
}
std::uint32_t settings(std::uint8_t* rdram) {
    const auto value = static_cast<std::uint32_t>(MEM_W(0, guest(guest_symbols().settings)));
    return guest_pointer(value, kRacers + kHumanRacers * kRacerBytes) ? value : 0U;
}
int last_place(std::uint8_t* rdram, std::uint32_t settings, unsigned player) {
    return static_cast<std::int8_t>(MEM_B(kRacers + player * kRacerBytes + kPlace, guest(settings)));
}
int stick_pulse(std::uint8_t* rdram, unsigned player) {
    const auto state = DKR_EIGHT_RESULTS_STICK + (player - kRetailPlayers) * 2;
    auto value = static_cast<std::int8_t>(MEM_B(state, block(0)));
    auto delay = static_cast<std::int8_t>(MEM_B(state + 1, block(0)));
    const int pulse = menu_stick_pulse(value, delay, static_cast<std::int8_t>(MEM_B(kPads + player * 8 + 5, block(0))));
    MEM_B(state, block(0)) = value;
    MEM_B(state + 1, block(0)) = delay;
    return pulse;
}
std::uint32_t pressed(std::uint8_t* rdram, unsigned humans) {
    std::uint32_t buttons = 0;
    for (unsigned p = kRetailPlayers; p < humans; ++p) {
        const auto pad = kPads + p * 8;
        buttons |=
            static_cast<std::uint32_t>(MEM_HU(pad, block(0))) & ~static_cast<std::uint32_t>(MEM_HU(pad + 2, block(0)));
    }
    return buttons;
}
} // namespace

// init_racer_headers returns: retail forgets the four players' counts here,
// when a new set of characters was chosen.
extern "C" void DKR_RANKINGS_NAME(forget)(uint8_t* rdram) {
    if (!racers(rdram))
        return;
    MEM_W(DKR_EIGHT_RESULTS_RACED, block(0)) = 0;
    for (std::uint32_t at = 0; at < kHumanRacers * kPlaces * 2; at += 4)
        MEM_W(DKR_EIGHT_RESULTS_PLACES + at, block(0)) = 0;
}

// postrace_start entry: how many players the finished event had. Everyone in a
// race, four in a minigame that the others watched (probe_modes.cpp). The level
// behind the RANKINGS screen clears kActive, so it has to be noted here.
extern "C" void DKR_RANKINGS_NAME(finished)(uint8_t* rdram) {
    namespace menu = dkr::runtime::netplay::links::menu_control;
    if (const unsigned humans = racers(rdram)) {
        const auto raced = MEM_W(kActive, block(0)) ? humans : kRetailPlayers;
        MEM_W(DKR_EIGHT_RESULTS_RACED, block(0)) = static_cast<std::int32_t>(raced);
        if (raced == 8 && menu::confirmed_picker) {
            for (unsigned p = 0; p < 8; ++p) {
                const auto at = DKR_EIGHT_FINISH_LEASES + p * 8U;
                dkr_eight_set_word(rdram, at, std::uint32_t(menu::seat_leases[p]));
                dkr_eight_set_word(rdram, at + 4, std::uint32_t(menu::seat_leases[p] >> 32U));
            }
        }
    }
}

// menu_results_init returns: count this race for every player who was in it.
// Retail did so for the first four players and places in its own table, which
// the screen no longer shows.
extern "C" void DKR_RANKINGS_NAME(open)(uint8_t* rdram) {
    const unsigned humans = racers(rdram);
    if (!humans)
        return;
    const auto base = settings(rdram);
    auto raced = static_cast<std::uint32_t>(MEM_W(DKR_EIGHT_RESULTS_RACED, block(0)));
    // Do not award the choice on menu entry, a repeated results screen, or
    // a four-player minigame. The value rolls back with the standings.
    if (base && humans == 8 && raced == 8) {
        namespace menu = dkr::runtime::netplay::links::menu_control;
        const auto order = menu::finish_order(raced, [&](unsigned p) { return last_place(rdram, base, p); });
        if (order) {
            dkr_eight_set_word(rdram, DKR_EIGHT_TRACK_PICKER, order & 15U);
            if (menu::confirmed_picker) {
                dkr_eight_set_word(rdram, DKR_EIGHT_TRACK_ORDER, order);
                for (unsigned i = 0; i < 8 * 8; i += 4)
                    dkr_eight_set_word(rdram, DKR_EIGHT_TRACK_LEASES + i,
                                       dkr_eight_word(rdram, DKR_EIGHT_FINISH_LEASES + i));
            }
        }
    }
    if (!raced || raced > humans)
        raced = humans;
    MEM_W(DKR_EIGHT_RESULTS_RACED, block(0)) = 0;
    char line[96];
    int used = 0;
    for (unsigned p = 0; p < raced && base; ++p) {
        const int place = last_place(rdram, base, p);
        if (place < 0 || place >= static_cast<int>(humans))
            continue;
        const auto at = count_at(p, static_cast<unsigned>(place));
        const std::uint32_t count = MEM_HU(at, block(0));
        if (count < 0xFFFFU)
            MEM_H(at, block(0)) = static_cast<std::int16_t>(count + 1);
        if (used >= 0 && used < int(sizeof(line)))
            used += std::snprintf(line + used, sizeof(line) - used, " p%u=%d", p + 1, place + 1);
    }
    for (unsigned p = kRetailPlayers; p < kHumanRacers; ++p) {
        MEM_H(DKR_EIGHT_RESULTS_STICK + (p - kRetailPlayers) * 2, block(0)) = 0;
        stick_pulse(rdram, p); // A stick already held is not a new movement.
    }
    if (used > 0)
        std::fprintf(stderr, "[rollback][rankings] %u of %u racers finished:%s\n", unsigned(raced), humans, line);
}

// menu_results_loop, right after menu_input(): the options answer to every
// player. The driver already silenced the guests of a host-only menu.
extern "C" void DKR_RANKINGS_NAME(input)(uint8_t* rdram) {
    const unsigned humans = racers(rdram);
    if (!humans)
        return;
    const auto& s = guest_symbols();
    int y = 0;
    for (unsigned p = kRetailPlayers; p < humans; ++p)
        y += stick_pulse(rdram, p);
    if (MEM_W(0, guest(s.menu_ignore_input)) != 0)
        return; // menu_input() returned neutral input.
    MEM_W(kAnyPlayer * 4, guest(s.menu_buttons)) =
        MEM_W(kAnyPlayer * 4, guest(s.menu_buttons)) | static_cast<std::int32_t>(pressed(rdram, humans));
    MEM_H(kAnyPlayer * 2, guest(s.menu_stick_y)) =
        static_cast<std::int16_t>(MEM_H(kAnyPlayer * 2, guest(s.menu_stick_y)) + y);
}

// menu_postrace and menu_trophy_race_rankings_loop, after input_pressed() of
// player 1 (v0): the two loops over the players end at the fourth.
extern "C" void DKR_RANKINGS_NAME(pressed)(uint8_t* rdram, recomp_context* ctx) {
    if (const unsigned humans = racers(rdram))
        ctx->r2 =
            static_cast<gpr>(static_cast<std::int32_t>(static_cast<std::uint32_t>(ctx->r2) | pressed(rdram, humans)));
}

// menu_trophy_race_rankings_init entry and returns. Retail's cup screens have
// eight rows, for the computer racers of a 1P cup, and ask only how many
// players there are. They lack positions for 5 and 7 players, which no retail
// cup has; those take the ones of 6 and 8 and leave the last free.
extern "C" void DKR_RANKINGS_NAME(cup_begin)(uint8_t* rdram) {
    const unsigned humans = racers(rdram);
    if (!humans)
        return;
    const auto& s = guest_symbols();
    MEM_W(0, guest(s.active_player_count)) = static_cast<std::int32_t>(humans);
    if (humans % 2 != 0) // gTrophyRankingsIconPositions[(players - 1) * 2]: x, y.
        for (std::uint32_t axis = 0; axis < 2; ++axis)
            MEM_W(((humans - 1) * 2 + axis) * 4, guest(s.cup_positions)) =
                MEM_W((humans * 2 + axis) * 4, guest(s.cup_positions));
}
extern "C" void DKR_RANKINGS_NAME(cup_end)(uint8_t* rdram) {
    if (racers(rdram))
        MEM_W(0, guest(guest_symbols().active_player_count)) = static_cast<std::int32_t>(kRetailPlayers);
}

// results_render entry: the title's place, or 0 for the retail screen.
extern "C" int DKR_RANKINGS_NAME(title)(uint8_t* rdram) {
    const unsigned humans = racers(rdram);
    return humans ? rankings_layout(humans).title : 0;
}

// results_render, between the title and the options: every player's portrait
// with the counts of all places under it. f20 is the menu's entry, 1 to 0.
extern "C" void DKR_RANKINGS_NAME(draw)(uint8_t* rdram, recomp_context* ctx, GuestFunction portrait,
                                        GuestFunction portrait_scaled, GuestFunction font, GuestFunction colour,
                                        GuestFunction text, GuestFunction reset, GuestFunction sprite_mode,
                                        GuestFunction sprite_opaque, GuestFunction image, PortraitLookup lookup) {
    const unsigned humans = racers(rdram);
    const auto base = settings(rdram);
    if (!humans || !base)
        return;
    const auto& s = guest_symbols();
    const auto layout = rankings_layout(humans);
    const float entry = ctx->f20.fl;
    const int drop = static_cast<int>(240.0F * entry), slide = static_cast<int>(320.0F * entry);
    const gpr stack = ctx->r29 - 0x40; // Below the caller's frame, as a call from it would be.
    const auto call = [&](GuestFunction function, gpr a0) {
        dkr::runtime::GuestCallContext next(*ctx);
        next->r29 = stack;
        next->r4 = a0;
        function(rdram, next.get());
    };

    // The last race's winner blinks, as in retail.
    const auto blink = MEM_W(0, guest(s.option_blink));
    const int winner = blink < 32 ? blink * 4 + 128 : 0x17F - blink * 4;
    for (unsigned p = 0; p < humans; ++p) {
        const auto racer = base + p * kRacerBytes;
        const auto character = static_cast<std::uint32_t>(MEM_BU(kRacers + kCharacter, guest(racer)));
        dkr::runtime::GuestCallContext next(*ctx);
        next->r29 = stack;
        auto cell = lookup(rdram, next.get(), racer); // A custom character's own face, or 0.
        if (!cell && character < kCharacterCount)
            cell = s.racer_portraits + character * 4;
        if (!cell)
            continue;
        const int shade = last_place(rdram, base, p) == 0 ? winner : 255;
        const int x = layout.first + static_cast<int>(p) * layout.spacing - layout.portrait / 2;
        const int y = layout.portraits - drop;
        next.reset(*ctx);
        next->r29 = stack;
        next->r4 = guest(s.menu_display_list);
        next->r5 = MEM_W(0, guest(cell));
        if (layout.portrait == kRankingsPortrait) {
            next->r6 = x;
            next->r7 = y;
            MEM_W(0x10, stack) = shade;
            MEM_W(0x14, stack) = shade;
            MEM_W(0x18, stack) = shade;
            MEM_W(0x1C, stack) = 255;
            portrait(rdram, next.get());
        } else {
            const float scale = static_cast<float>(layout.portrait) / static_cast<float>(kRankingsPortrait);
            const auto tint = static_cast<std::uint32_t>(shade) * 0x01010100U;
            next->r6 = float_bits(static_cast<float>(x));
            next->r7 = float_bits(static_cast<float>(y));
            MEM_W(0x10, stack) = float_bits(scale);
            MEM_W(0x14, stack) = float_bits(scale);
            // Any alpha below 255 picks the blended mode, which keeps the corners
            // clear; retail scales the title logo with 254 and this flag too.
            MEM_W(0x18, stack) = static_cast<std::int32_t>(tint | 254U);
            MEM_W(0x1C, stack) = 1;
            portrait_scaled(rdram, next.get());
        }
    }

    const auto set_colour = [&](int red, int green, int blue, int blend) {
        dkr::runtime::GuestCallContext next(*ctx);
        next->r29 = stack;
        next->r4 = red;
        next->r5 = green;
        next->r6 = blue;
        next->r7 = blend;
        MEM_W(0x10, stack) = 255;
        colour(rdram, next.get());
    };
    const auto place_name = [&](int x, int y, unsigned place) {
        dkr::runtime::GuestCallContext next(*ctx);
        next->r29 = stack;
        next->r4 = guest(s.menu_display_list);
        next->r5 = x;
        next->r6 = y;
        next->r7 = MEM_W(place * 4, guest(s.place_names)); // "1ST" to "8TH"
        MEM_W(0x10, stack) = kCentred;
        text(rdram, next.get());
    };
    call(font, 0); // ASSET_FONTS_FUNFONT
    for (unsigned place = 0; place < humans; ++place) {
        const int x = layout.label + slide, y = layout.row + static_cast<int>(place) * layout.pitch;
        set_colour(0, 0, 0, 255);
        place_name(x + 2, y + 4, place);
        set_colour(255, 255, 192, 96);
        place_name(x, y + 2, place);
    }

    // The digits are frames of menu image 0.
    const auto images = static_cast<std::uint32_t>(MEM_W(0, guest(s.menu_images)));
    if (!guest_pointer(images, 0x20))
        return;
    const gpr digit = guest(images);
    const auto scale = MEM_W(kImageScale, digit);
    call(reset, guest(s.menu_display_list));
    call(sprite_mode, 1); // SPRITE_ANIM_FRAME_INDEX
    call(sprite_opaque, 0);
    MEM_W(kImageScale, digit) = float_bits(layout.digits);
    MEM_B(0, guest(s.gui_red)) = static_cast<std::int8_t>(255);
    MEM_B(0, guest(s.gui_blue)) = static_cast<std::int8_t>(255);
    MEM_B(0, guest(s.gui_blend)) = static_cast<std::int8_t>(255);
    for (unsigned place = 0; place < humans; ++place) {
        const int y = layout.row + static_cast<int>(place) * layout.pitch;
        MEM_B(0, guest(s.gui_green)) = static_cast<std::int8_t>(rankings_green(place, humans));
        for (unsigned p = 0; p < humans; ++p) {
            const int x = layout.first + static_cast<int>(p) * layout.spacing + slide;
            const auto digits = rankings_digits(MEM_HU(count_at(p, place), block(0)), layout.digits);
            for (unsigned d = 0; d < digits.count; ++d) {
                MEM_W(kImageX, digit) = float_bits(static_cast<float>(x - 160) + digits.offset[d]);
                MEM_W(kImageY, digit) = float_bits(static_cast<float>(120 - y));
                MEM_H(kImageFrame, digit) = static_cast<std::int16_t>(digits.digit[d]);
                call(image, 0);
            }
        }
    }
    MEM_W(kImageScale, digit) = scale;
    call(sprite_mode, 0); // SPRITE_ANIM_NORMALIZED
    call(sprite_opaque, 1);
    MEM_B(0, guest(s.gui_green)) = static_cast<std::int8_t>(255);
    MEM_B(0, guest(s.gui_blend)) = 0;
}

// The retail callbacks for this menu use s0 for MenuElement, a2/a3 for
// the top-left of the portrait. Each row has portrait, place and points.
extern "C" void DKR_RANKINGS_NAME(trophy_face)(uint8_t* rdram, recomp_context* ctx) {
    const auto& s = dkr::runtime::jointventure::symbols::for_revision(DKR_PROBE_REVISION == 80);
    const auto offset = std::uint32_t(ctx->r16) - s.trophy_rows;
    constexpr unsigned stride = 3 * 32;
    if (offset >= stride * kPlaces || offset % stride)
        return;
    const unsigned row = offset / stride;
    const auto count = unsigned(MEM_W(0, guest(s.rankings_count)));
    const auto stage = unsigned(MEM_W(0, guest(s.menu_stage)));
    if (count > kPlaces || row >= count || stage > 3)
        return;
    const auto slot = unsigned(MEM_BU(row, guest(stage == 0 ? s.finish_ids : s.rankings_ids)));
    const auto x = std::int32_t(ctx->r6), y = std::int32_t(ctx->r7);
    if (slot >= count || x < -40 || x >= 320 || y < -40 || y >= 240)
        return;
    dkr::faces::portrait_draws.standings = true;
    dkr::faces::portrait_draws.trophies[slot] = {float(x + 38 - 160), float(y + 2 - 120), true};
}

// This call occurs immediately before the HUD sprite store in both US
// revisions. Keep the retail operand and slot unless Adventure owns this hub.
extern "C" unsigned DKR_RANKINGS_NAME(hub_face)(uint8_t* rdram, recomp_context* ctx) {
    namespace jv = dkr::runtime::netplay::jointventure;
    if (dkr_probe_jv_scene(rdram) != unsigned(jv::Scene::Hub))
        return 1;
    const auto& s = dkr::runtime::jointventure::symbols::for_revision(DKR_PROBE_REVISION == 80);
    const auto settings = std::uint32_t(ctx->r2);
    if (!guest_pointer(settings, kRacers + kRacerBytes * kPlaces) ||
        std::uint32_t(MEM_W(0, guest(s.settings))) != settings)
        return 1;
    const auto port = dkr_probe_jv_slot_port(rdram, 0);
    if (port >= dkr_probe_jv_humans(rdram) || (dkr_eight_word(rdram, DKR_EIGHT_JV_DEPARTED) & (1U << port)))
        return 1;
    // The active controller inherits driver zero immediately on a retirement.
    // The row changes only when the game reorders the group at a transition.
    ctx->r25 = ADD32(MEM_B(kRacers + kCharacter, guest(settings)), 0x38);
    dkr::faces::portrait_draws.leader = port;
    return 0;
}
