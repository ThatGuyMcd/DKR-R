// Character select for 5 to 8 online racers (guest-hooks "owned-eight-select-*").
// The retail screen stays: same level, characters, text and flow. Its player
// arrays hold four, so the eight-wide copies in the checkpointed block
// (netplay/eight_racer_block.h) decide here and players 1 to 4 are mirrored
// back for the retail code that only looks. With 2 to 4 racers the screen never
// takes the block and every hook leaves the retail body alone.
//
// One rule differs from retail, on purpose: cursors may share a character until
// someone confirms it. A fresh save has exactly eight characters, so with eight
// players nobody could move otherwise. A confirmed character is taken. The sign
// cycles through the players on it, as retail does for shared characters.
#include "probe_eight.h"
#include "eight_humans/policy.hpp"
#include "eight_humans/race_extras.hpp"
#include "eight_humans_symbols.hpp"
#include "guest_call_context.hpp"
#include "netplay/eight_racer_block.h"
#include "netplay/session_links/menu_control.hpp"
#include "netplay/session_chat/race_faces.hpp"
#include "recomp.h"
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>

#define DKR_SELECT_JOIN2(a, b) a##b
#define DKR_SELECT_JOIN(a, b) DKR_SELECT_JOIN2(a, b)
#if DKR_PROBE_REVISION == 77
#define DKR_SELECT_NAME(name) DKR_SELECT_JOIN(dkr_experimental_v77_eight_select_, name)
#else
#define DKR_SELECT_NAME(name) DKR_SELECT_JOIN(dkr_experimental_v80_eight_select_, name)
#endif

namespace {
using namespace dkr::runtime::eight_humans;
using GuestFunction = void (*)(uint8_t*, recomp_context*);
constexpr std::uint32_t kA = 0x8000, kB = 0x4000, kStart = 0x1000;
constexpr std::uint32_t kVoiceSelect = 0x087, kVoiceDeselected = 0x093; // SOUND_VOICE_CHARACTER_*
constexpr std::uint32_t kMoved = 0x0EC, kRefused = 0x15C;               // SOUND_MENU_PICK3, SOUND_HORN_DRUMSTICK
constexpr std::uint32_t kRow = 14, kVoice = 12;                         // CharacterSelectData
constexpr unsigned kTableRows = 10;
constexpr std::uint32_t kSamePlayerCode = 1U << 22; // DOUBLEVISION: retail lets players share a character.
constexpr std::uint32_t kPad = 0x020;               // probe_eight.h pads[8]

const symbols::Symbols& guest_symbols() {
    return symbols::for_revision(DKR_PROBE_REVISION == 80);
}
gpr guest(std::uint32_t address) {
    return static_cast<gpr>(static_cast<std::int32_t>(address));
}
gpr block(std::uint32_t offset) {
    return guest(DKR_EIGHT_BLOCK + offset);
}
unsigned choosing(const std::uint8_t* rdram) {
    return dkr_eight_select_players(rdram);
}
int status(std::uint8_t* rdram, unsigned p) {
    return static_cast<std::int8_t>(MEM_B(DKR_EIGHT_SELECT_STATUS + p, block(0)));
}
unsigned cursor(std::uint8_t* rdram, unsigned p) {
    return MEM_BU(DKR_EIGHT_SELECT_CHARS + p, block(0));
}
unsigned identity(std::uint8_t* rdram, unsigned p) {
    return MEM_HU(DKR_EIGHT_SELECT_IDENTITY + p * 2, block(0));
}
std::uint32_t row(std::uint8_t* rdram, unsigned character) {
    return static_cast<std::uint32_t>(MEM_W(0, guest(guest_symbols().select_table))) + character * kRow;
}
unsigned voice(std::uint8_t* rdram, unsigned character) {
    return character < kTableRows ? static_cast<unsigned>(MEM_H(kVoice, guest(row(rdram, character)))) : 0U;
}
// Counts for the retail text ("OK?") and its ready test, and the retail arrays
// of players 1 to 4.
void publish(std::uint8_t* rdram, unsigned humans) {
    const auto& s = guest_symbols();
    unsigned ready = 0;
    for (unsigned p = 0; p < humans; ++p)
        ready += status(rdram, p) != 0;
    MEM_W(0, guest(s.active_player_count)) = static_cast<std::int32_t>(humans);
    MEM_W(0, guest(s.ready_player_count)) = static_cast<std::int32_t>(ready);
    for (unsigned p = 0; p < kRetailPlayers; ++p) {
        MEM_B(p, guest(s.select_active)) = 1;
        MEM_B(p, guest(s.select_status)) = static_cast<std::int8_t>(status(rdram, p));
        MEM_B(p, guest(s.select_characters)) = static_cast<std::int8_t>(cursor(rdram, p));
    }
}
void play(std::uint8_t* rdram, const recomp_context& ctx, GuestFunction sound, std::uint32_t id, std::uint32_t handle) {
    dkr::runtime::GuestCallContext call(ctx);
    call->r4 = id;
    call->r5 = guest(handle);
    sound(rdram, call.get());
}
// A player's voice, replacing the one still playing (charselect_input).
void speak(std::uint8_t* rdram, const recomp_context& ctx, GuestFunction sound, GuestFunction stop, unsigned p,
           std::uint32_t id) {
    const auto handle = DKR_EIGHT_BLOCK + DKR_EIGHT_SELECT_SOUNDS + p * 4;
    if (const auto active = static_cast<std::uint32_t>(MEM_W(0, guest(handle)))) {
        dkr::runtime::GuestCallContext call(ctx);
        call->r4 = guest(active);
        stop(rdram, call.get());
    }
    play(rdram, ctx, sound, id + voice(rdram, cursor(rdram, p)), handle);
}
void end_select(std::uint8_t* rdram) {
    MEM_W(DKR_EIGHT_SELECT, block(0)) = 0;
    for (std::uint32_t at = 0; at < DKR_EIGHT_SIGN_ROWS * 8; at += 4)
        MEM_W(DKR_EIGHT_SIGNS + at, block(0)) = 0;
}
// menu_stick_pulse on two bytes of the block.
int stick_pulse(std::uint8_t* rdram, std::uint32_t value_at, std::uint32_t delay_at, int raw) {
    auto value = static_cast<std::int8_t>(MEM_B(value_at, block(0)));
    auto delay = static_cast<std::int8_t>(MEM_B(delay_at, block(0)));
    const int pulse = menu_stick_pulse(value, delay, raw);
    MEM_B(value_at, block(0)) = value;
    MEM_B(delay_at, block(0)) = delay;
    return pulse;
}
} // namespace

// dkr_netplay_character_select_enter, after the retail roster was seeded.
extern "C" void dkr_probe_eight_select_enter(uint8_t* rdram) {
    const auto humans = static_cast<std::uint32_t>(MEM_W(DKR_EIGHT_HUMANS, block(0)));
    if (dkr_eight_word(rdram, 0) != DKR_EIGHT_MAGIC || humans <= kRetailPlayers || humans > kHumanRacers)
        return;
    end_select(rdram);
    for (std::uint32_t at = DKR_EIGHT_SELECT_CHARS; at < DKR_EIGHT_SELECT_SOUNDS; at += 4)
        MEM_W(at, block(0)) = 0;
    for (unsigned t = 0; t < 4; ++t)
        MEM_W(DKR_EIGHT_SIGN_TEXTURES + t * 4, block(0)) = 0;
    for (unsigned p = 0; p < kHumanRacers; ++p) {
        MEM_W(DKR_EIGHT_SELECT_SOUNDS + p * 4, block(0)) = 0;
        MEM_B(DKR_EIGHT_SELECT_CHARS + p, block(0)) = static_cast<std::int8_t>(p);
        MEM_H(DKR_EIGHT_SELECT_IDENTITY + p * 2, block(0)) = static_cast<std::int16_t>(p);
        MEM_B(DKR_EIGHT_SELECT_ACTIVE + p, block(0)) = p < humans;
    }
    MEM_W(DKR_EIGHT_GRID_KEPT, block(0)) = 0; // A new set of races starts from its own grid.
    MEM_W(DKR_EIGHT_SELECT, block(0)) = 1;
    publish(rdram, humans);
}

// dkr_netplay_character_select_lock, right after the retail menu_input() and
// before any custom-character menu event reads the same input.
extern "C" void dkr_probe_eight_select_frame(uint8_t* rdram) {
    const unsigned humans = choosing(rdram);
    if (!humans)
        return;
    const auto& s = guest_symbols();
    const bool ignored = MEM_W(0, guest(s.menu_ignore_input)) != 0; // menu_input() returned neutral input.
    for (unsigned p = 0; p < humans; ++p) {
        std::uint32_t buttons;
        int x, y;
        if (p < kRetailPlayers) {
            buttons = static_cast<std::uint32_t>(MEM_W(p * 4, guest(s.menu_buttons)));
            x = MEM_H(p * 2, guest(s.menu_stick_x));
            y = MEM_H(p * 2, guest(s.menu_stick_y));
        } else {
            const auto pad = kPad + p * 8;
            const std::uint32_t held = MEM_HU(pad, block(0)), previous = MEM_HU(pad + 2, block(0));
            const auto state = DKR_EIGHT_SELECT_REPEAT + (p - kRetailPlayers) * 4;
            buttons = held & ~previous;
            x = stick_pulse(rdram, state, state + 2, static_cast<std::int8_t>(MEM_B(pad + 4, block(0))));
            y = stick_pulse(rdram, state + 1, state + 3, static_cast<std::int8_t>(MEM_B(pad + 5, block(0))));
            if (ignored)
                buttons = 0, x = 0, y = 0;
        }
        // Retail advances a fresh confirmation here, so its effect plays once.
        if (status(rdram, p) == 1)
            MEM_B(DKR_EIGHT_SELECT_STATUS + p, block(0)) = 2;
        // Membership is fixed at launch: B undoes a confirmation, never leaves.
        if (!status(rdram, p))
            buttons &= ~kB;
        MEM_W(DKR_EIGHT_SELECT_BUTTONS + p * 4, block(0)) = static_cast<std::int32_t>(buttons);
        MEM_H(DKR_EIGHT_SELECT_STICK_X + p * 2, block(0)) = static_cast<std::int16_t>(x);
        MEM_H(DKR_EIGHT_SELECT_STICK_Y + p * 2, block(0)) = static_cast<std::int16_t>(y);
        // The custom-character menu replaces this for players on its characters.
        MEM_H(DKR_EIGHT_SELECT_IDENTITY + p * 2, block(0)) = static_cast<std::int16_t>(cursor(rdram, p));
    }
    publish(rdram, humans);
}

// charselect_new_player entry: every online racer is already in.
extern "C" int DKR_SELECT_NAME(join)(uint8_t* rdram) {
    return choosing(rdram) != 0;
}

// charselect_input entry: move, confirm and undo for every player.
extern "C" int DKR_SELECT_NAME(input)(uint8_t* rdram, recomp_context* ctx, GuestFunction sound, GuestFunction stop,
                                      GuestFunction cheats) {
    const unsigned humans = choosing(rdram);
    namespace menu = dkr::runtime::netplay::links::menu_control;
    const auto vacancies = menu::vacant_seats;
    const auto& s = guest_symbols();
    if (!humans) {
        // Retail keeps distinct cursors. Let retail confirm the reserved
        // character after all present players have made their selection.
        if (vacancies && !MEM_W(0, guest(s.menu_ignore_input))) {
            for (unsigned p = 0; p < kRetailPlayers; ++p)
                if (!(vacancies & (1U << p)) && MEM_B(p, guest(s.select_active)) && !MEM_B(p, guest(s.select_status)))
                    return 0;
            for (unsigned p = 0; p < kRetailPlayers; ++p)
                if ((vacancies & (1U << p)) && MEM_B(p, guest(s.select_active)) && !MEM_B(p, guest(s.select_status)))
                    MEM_W(p * 4, guest(s.menu_buttons)) |= kA;
        }
        return 0;
    }
    dkr::runtime::GuestCallContext codes(*ctx);
    cheats(rdram, codes.get());
    const bool shared = (static_cast<std::uint32_t>(codes->r2) & kSamePlayerCode) != 0;
    for (unsigned p = 0; p < humans; ++p) {
        const auto buttons = static_cast<std::uint32_t>(MEM_W(DKR_EIGHT_SELECT_BUTTONS + p * 4, block(0)));
        const int x = MEM_H(DKR_EIGHT_SELECT_STICK_X + p * 2, block(0));
        const int y = MEM_H(DKR_EIGHT_SELECT_STICK_Y + p * 2, block(0));
        if (status(rdram, p)) {
            if (buttons & kB) {
                MEM_B(DKR_EIGHT_SELECT_STATUS + p, block(0)) = 0;
                speak(rdram, *ctx, sound, stop, p, kVoiceDeselected);
            }
            continue;
        }
        if (buttons & (kA | kStart)) {
            bool taken = false;
            for (unsigned other = 0; other < humans && !shared; ++other)
                taken |= other != p && status(rdram, other) && identity(rdram, other) == identity(rdram, p);
            if (taken) {
                play(rdram, *ctx, sound, kRefused, 0);
                continue;
            }
            MEM_B(DKR_EIGHT_SELECT_STATUS + p, block(0)) = 1;
            speak(rdram, *ctx, sound, stop, p, kVoiceSelect);
            continue;
        }
        if ((!x && !y) || cursor(rdram, p) >= kTableRows)
            continue;
        // upInput, downInput, then retail's swapped names: a negative X reads
        // rightInput and a positive X reads leftInput. First neighbour wins.
        const std::uint32_t offset = y > 0 ? 0U : y < 0 ? 2U : x < 0 ? 4U : 8U;
        const auto next = static_cast<std::int8_t>(MEM_B(offset, guest(row(rdram, cursor(rdram, p)))));
        if (next < 0 || static_cast<unsigned>(next) >= kTableRows) {
            play(rdram, *ctx, sound, kRefused, 0);
            continue;
        }
        MEM_B(DKR_EIGHT_SELECT_CHARS + p, block(0)) = next;
        MEM_H(DKR_EIGHT_SELECT_IDENTITY + p * 2, block(0)) = next;
        MEM_B(0, guest(s.menu_current_character)) = static_cast<std::int8_t>(voice(rdram, unsigned(next)));
        MEM_B(1, guest(s.menu_current_character)) = 20;
        MEM_H(2, guest(s.menu_current_character)) = 0;
        play(rdram, *ctx, sound, kMoved, 0);
    }
    if (vacancies && !MEM_W(0, guest(s.menu_ignore_input))) {
        bool ready = true;
        unsigned taken = 0;
        for (unsigned p = 0; p < humans; ++p) {
            if (!status(rdram, p)) {
                if (!(vacancies & (1U << p)))
                    ready = false;
            } else if (identity(rdram, p) < 8) {
                taken |= 1U << identity(rdram, p);
            }
        }
        for (unsigned p = 0; ready && p < humans; ++p) {
            if (!(vacancies & (1U << p)) || status(rdram, p))
                continue;
            const unsigned pick = menu::vacant_character(cursor(rdram, p), taken);
            if (pick >= 8)
                continue;
            taken |= 1U << pick;
            MEM_B(DKR_EIGHT_SELECT_CHARS + p, block(0)) = static_cast<std::int8_t>(pick);
            MEM_H(DKR_EIGHT_SELECT_IDENTITY + p * 2, block(0)) = static_cast<std::int16_t>(pick);
            MEM_B(DKR_EIGHT_SELECT_STATUS + p, block(0)) = 1;
        }
    }
    publish(rdram, humans);
    return 1;
}

// charselect_pick entry, reached only while every player is confirmed. Anyone's
// A or START starts the race through the retail body, as player 1's press;
// otherwise B undoes that player's own confirmation.
extern "C" int DKR_SELECT_NAME(pick)(uint8_t* rdram, recomp_context* ctx, GuestFunction sound, GuestFunction stop) {
    const unsigned humans = choosing(rdram);
    if (!humans)
        return 0;
    const auto& s = guest_symbols();
    std::uint32_t all = 0;
    for (unsigned p = 0; p < humans; ++p)
        all |= static_cast<std::uint32_t>(MEM_W(DKR_EIGHT_SELECT_BUTTONS + p * 4, block(0)));
    if (all & (kA | kStart)) {
        MEM_W(0, guest(s.menu_buttons)) = MEM_W(0, guest(s.menu_buttons)) | static_cast<std::int32_t>(kA);
        return 0;
    }
    for (unsigned p = 0; p < humans; ++p)
        if (static_cast<std::uint32_t>(MEM_W(DKR_EIGHT_SELECT_BUTTONS + p * 4, block(0))) & kB) {
            MEM_B(DKR_EIGHT_SELECT_STATUS + p, block(0)) = 0;
            speak(rdram, *ctx, sound, stop, p, kVoiceDeselected);
        }
    publish(rdram, humans);
    return 1;
}

// charselect_free entry. Leaving forwards: hand players 5 to 8 their characters
// (the retail loop writes the first four right after) and give the following
// menus the four players they have room for.
// JOINTVENTURE with three or more players then pretends two for Game Select,
// whose Adventure retail offers to one or two players only
// (probe_jointventure.cpp).
static void leave_eight(uint8_t* rdram);
extern "C" void DKR_SELECT_NAME(leave)(uint8_t* rdram) {
    leave_eight(rdram);
    dkr_probe_jv_select_leave(rdram);
}
static void leave_eight(uint8_t* rdram) {
    const unsigned humans = choosing(rdram);
    if (!humans)
        return;
    const auto& s = guest_symbols();
    const bool racing = MEM_W(0, guest(s.menu_delay)) > 0;
    for (unsigned p = kRetailPlayers; p < humans && racing; ++p)
        MEM_B(p, guest(s.character_slots)) = static_cast<std::int8_t>(voice(rdram, cursor(rdram, p)));
    MEM_W(0, guest(s.active_player_count)) = static_cast<std::int32_t>(kRetailPlayers);
    if (!racing) {
        end_select(rdram);
        return;
    }
    char line[96];
    int used = 0;
    for (unsigned p = 0; p < humans && used >= 0 && used < int(sizeof(line)); ++p)
        used += std::snprintf(line + used, sizeof(line) - used, " p%u=%X", p + 1,
                              identity(rdram, p) < 0x100 ? voice(rdram, cursor(rdram, p)) : identity(rdram, p));
    std::fprintf(stderr, "[rollback][character-select] all %u confirmed, characters%s\n", humans, line);
}

// charselect_render_text returns. Retail shows "OK?" once everyone is ready;
// with eight players, show how many are until then. The big title font has no
// digits, so this uses the menus' ordinary one (no slash there), below the characters.
extern "C" void DKR_SELECT_NAME(text)(uint8_t* rdram, recomp_context* ctx, GuestFunction font, GuestFunction draw) {
    const unsigned humans = choosing(rdram);
    const auto& s = guest_symbols();
    const auto delay = MEM_W(0, guest(s.menu_delay));
    const auto ready = static_cast<std::uint32_t>(MEM_W(0, guest(s.ready_player_count)));
    if (!humans || !ready || ready >= humans || delay <= -23 || delay >= 23)
        return;
    char text[24]{};
    std::snprintf(text, sizeof(text), "%u OF %u CONFIRMED", unsigned(ready), humans);
    for (unsigned i = 0; i < sizeof(text); ++i)
        MEM_B(DKR_EIGHT_SELECT_TEXT + i, block(0)) = text[i];
    dkr::runtime::GuestCallContext call(*ctx);
    const gpr stack = ctx->r29 - 0x40; // Below the caller's frame, as a call from it would be.
    call->r29 = stack;
    call->r4 = 0; // ASSET_FONTS_FUNFONT
    font(rdram, call.get());
    call.reset(*ctx);
    call->r29 = stack;
    call->r4 = guest(s.menu_display_list);
    call->r5 = 160;
    call->r6 = 226;
    call->r7 = block(DKR_EIGHT_SELECT_TEXT);
    MEM_W(0x10, stack) = 12; // ALIGN_MIDDLE_CENTER
    draw(rdram, call.get());
}

// charselect_assign_ai entry and returns: computer racers start after the last
// human, then the screen is done with the block.
extern "C" void DKR_SELECT_NAME(assign)(uint8_t* rdram, recomp_context* ctx) {
    if (const unsigned humans = choosing(rdram))
        ctx->r4 = humans;
}
extern "C" void DKR_SELECT_NAME(done)(uint8_t* rdram) {
    if (choosing(rdram))
        end_select(rdram);
}

// obj_loop_char_select: after the loop that collected players 1 to 4 whose
// cursor is on this character (a1 = its table index, v1 = how many, s1 = u8[4]).
extern "C" void DKR_SELECT_NAME(cursors)(uint8_t* rdram, recomp_context* ctx) {
    const unsigned humans = choosing(rdram);
    auto count = static_cast<std::uint32_t>(ctx->r3);
    for (unsigned p = kRetailPlayers; p < humans && count < 4; ++p)
        if (identity(rdram, p) == static_cast<std::uint32_t>(ctx->r5))
            MEM_B(static_cast<gpr>(count++), ctx->r17) = static_cast<std::int8_t>(p);
    ctx->r3 = count;
}
// charselect_status returns: the eight-wide array.
extern "C" void DKR_SELECT_NAME(status)(uint8_t* rdram, recomp_context* ctx) {
    if (choosing(rdram))
        ctx->r2 = block(DKR_EIGHT_SELECT_STATUS);
}
// The sign batch's texture index for a player (t4) on a model (s3).
extern "C" void DKR_SELECT_NAME(sign)(uint8_t* rdram, recomp_context* ctx) {
    if (choosing(rdram))
        ctx->r12 =
            dkr_eight_sign_record(rdram, static_cast<std::uint32_t>(ctx->r19), static_cast<std::uint32_t>(ctx->r12));
}

// render_mesh entry and returns (a0 = model). A model showing player 5 to 8 is
// drawn with that number's texture in place of texture player - 4.
extern "C" uint32_t DKR_SELECT_NAME(sign_begin)(uint8_t* rdram, uint32_t model) {
    if (!choosing(rdram))
        return 0;
    for (unsigned at = 0; at < DKR_EIGHT_SIGN_ROWS; ++at) {
        if (dkr_eight_word(rdram, DKR_EIGHT_SIGNS + at * 8) != model)
            continue;
        const auto player = dkr_eight_word(rdram, DKR_EIGHT_SIGNS + at * 8 + 4);
        if (player < kRetailPlayers || player >= kHumanRacers)
            return 0;
        const auto texture = dkr_probe_eight_sign_texture(rdram, model, player);
        if (!texture)
            return 0;
        const auto slot = static_cast<std::uint32_t>(MEM_W(0, guest(model))) + (player - kRetailPlayers) * 8;
        const auto original = static_cast<std::uint32_t>(MEM_W(0, guest(slot)));
        MEM_W(0, guest(slot)) = static_cast<std::int32_t>(texture);
        MEM_W(DKR_EIGHT_SIGN_SLOT, block(0)) = static_cast<std::int32_t>(slot);
        return original;
    }
    return 0;
}
extern "C" void DKR_SELECT_NAME(sign_end)(uint8_t* rdram, uint32_t original) {
    if (!original)
        return;
    const auto slot = static_cast<std::uint32_t>(MEM_W(DKR_EIGHT_SIGN_SLOT, block(0)));
    MEM_W(0, guest(slot)) = static_cast<std::int32_t>(original);
    MEM_W(DKR_EIGHT_SIGN_SLOT, block(0)) = 0;
}

// Track setup for 5 to 8 racers. The retail code keeps players 1 to 4, their
// confirmations and the stages; players 5 to 8 follow the same rules from the
// block: up or down picks a vehicle the track allows, only once the save has
// cleared the track, A confirms and B takes that back. Retail moves on when its
// ready count equals its four players, so the count is kept off that value
// until everyone has confirmed.
namespace {
constexpr std::int32_t kWaiting = 0x100;
unsigned setup_racers(std::uint8_t* rdram) {
    const auto humans = dkr_eight_word(rdram, DKR_EIGHT_HUMANS);
    return dkr_eight_word(rdram, 0) == DKR_EIGHT_MAGIC && dkr_eight_word(rdram, DKR_EIGHT_SETUP) == 1 &&
                   humans > kRetailPlayers && humans <= kHumanRacers
               ? humans
               : 0U;
}
int setup_vehicle(std::uint8_t* rdram, unsigned p) {
    return p < kRetailPlayers ? static_cast<std::int8_t>(MEM_B(p, guest(guest_symbols().selected_vehicles)))
                              : static_cast<std::int8_t>(MEM_B(DKR_EIGHT_SETUP_VEHICLE + p - kRetailPlayers, block(0)));
}
bool setup_confirmed(std::uint8_t* rdram, unsigned p) {
    return (p < kRetailPlayers ? MEM_B(p, guest(guest_symbols().vehicle_confirm))
                               : MEM_B(DKR_EIGHT_SETUP_CONFIRM + p - kRetailPlayers, block(0))) != 0;
}
unsigned setup_count(std::uint8_t* rdram, unsigned humans) {
    unsigned ready = 0;
    for (unsigned p = 0; p < humans; ++p)
        ready += setup_confirmed(rdram, p);
    return ready;
}
// Vehicles the previewed track offers to this many players, as trackmenu_setup_render.
unsigned setup_allowed(std::uint8_t* rdram, const recomp_context& ctx, GuestFunction usable) {
    const auto track = MEM_W(0, guest(guest_symbols().preview_track));
    dkr::runtime::GuestCallContext call(ctx);
    call->r4 = track;
    usable(rdram, call.get());
    auto allowed = static_cast<unsigned>(call->r2) & 7U;
#if DKR_PROBE_REVISION == 80
    if (track == 15) // Spaceport Alpha: no hovercraft with two or more players.
        allowed &= ~2U;
    if (track == 28) // Frosty Village: no plane.
        allowed &= ~4U;
#endif
    return allowed;
}
bool setup_cleared(std::uint8_t* rdram) {
    const auto settings = static_cast<std::uint32_t>(MEM_W(0, guest(guest_symbols().settings)));
    const auto flags = static_cast<std::uint32_t>(MEM_W(4, guest(settings))); // Settings.courseFlagsPtr
    const auto track = MEM_W(0, guest(guest_symbols().preview_track));
    return (MEM_W(track * 4, guest(flags)) & 2) != 0; // RACE_CLEARED
}
} // namespace

// trackmenu_assets(TRACKMENU_TYPE_FREE) returns: the setup screen opened with
// the track's default vehicle for players 1 to 4.
extern "C" void DKR_SELECT_NAME(setup_enter)(uint8_t* rdram) {
    const auto humans = dkr_eight_word(rdram, DKR_EIGHT_HUMANS);
    if (dkr_eight_word(rdram, 0) != DKR_EIGHT_MAGIC || humans <= kRetailPlayers || humans > kHumanRacers)
        return;
    MEM_W(DKR_EIGHT_SETUP, block(0)) = 1;
    for (unsigned i = 0; i < kHumanRacers - kRetailPlayers; ++i) {
        MEM_B(DKR_EIGHT_SETUP_VEHICLE + i, block(0)) = MEM_B(0, guest(guest_symbols().selected_vehicles));
        MEM_B(DKR_EIGHT_SETUP_CONFIRM + i, block(0)) = 0;
    }
}
extern "C" void DKR_SELECT_NAME(setup_forget)(uint8_t* rdram) {
    if (setup_racers(rdram))
        MEM_W(DKR_EIGHT_SETUP, block(0)) = 0;
}

// func_80092188 (track setup input) entry.
extern "C" void DKR_SELECT_NAME(setup_input)(uint8_t* rdram, recomp_context* ctx, GuestFunction sound,
                                             GuestFunction usable) {
    const unsigned humans = setup_racers(rdram);
    const auto& s = guest_symbols();
    if (!humans || MEM_W(0, guest(s.menu_delay)) != 0 || MEM_W(0, guest(s.track_cursor_x)) >= 4)
        return; // Moving in or out, or a cup or challenge, which have no vehicle choice.
    if (MEM_W(DKR_EIGHT_PICKER, block(0)) == 1)
        return; // The custom-vehicle picker has the buttons (vehicle_world.cpp).
    const auto stage = MEM_W(0, guest(s.menu_stage));
    if (stage < 0)
        return;
    constexpr std::uint32_t kPicked = 0x0EB, kConfirmed = 0x0EF,
                            kBack = 0x241; // SOUND_MENU_PICK2, _SELECT2, _MENU_BACK3
    const bool ignored = MEM_W(0, guest(s.menu_ignore_input)) != 0;
    const bool cleared = setup_cleared(rdram);
    const auto allowed = setup_allowed(rdram, *ctx, usable);
    bool moved = false, confirmed = false, back = false;
    for (unsigned p = kRetailPlayers; p < humans; ++p) {
        const auto i = p - kRetailPlayers, pad = kPad + p * 8, state = DKR_EIGHT_SELECT_REPEAT + i * 4;
        const auto held = static_cast<std::uint32_t>(MEM_HU(pad, block(0)));
        auto buttons = held & ~static_cast<std::uint32_t>(MEM_HU(pad + 2, block(0)));
        int y = stick_pulse(rdram, state + 1, state + 3, static_cast<std::int8_t>(MEM_B(pad + 5, block(0))));
        if (ignored)
            buttons = 0, y = 0;
        const bool ready = setup_confirmed(rdram, p);
        if (buttons & kB) {
            if (ready)
                MEM_B(DKR_EIGHT_SETUP_CONFIRM + i, block(0)) = 0, back = true;
        } else if (buttons & (kA | kStart)) {
            if (!ready)
                MEM_B(DKR_EIGHT_SETUP_CONFIRM + i, block(0)) = 1, confirmed = true;
            else if (stage >= 2) // Everyone is ready: anyone's press starts, as with players 1 to 4.
                MEM_W(16, guest(s.menu_buttons)) = MEM_W(16, guest(s.menu_buttons)) | static_cast<std::int32_t>(kA);
        } else if (y && !ready && cleared) {
            int next = setup_vehicle(rdram, p);
            do
                next += y > 0 ? -1 : 1;
            while (next >= 0 && next < 3 && !(allowed & (1U << next)));
            if (next >= 0 && next < 3)
                MEM_B(DKR_EIGHT_SETUP_VEHICLE + i, block(0)) = static_cast<std::int8_t>(next), moved = true;
        }
    }
    if (back || confirmed || moved)
        play(rdram, *ctx, sound, back ? kBack : confirmed ? kConfirmed : kPicked, 0);
    // Keep B available when nobody is ready. Once someone confirms, an
    // absent driver must not block the transition after the track handoff.
    const auto vacancies = dkr::runtime::netplay::links::menu_control::vacant_seats;
    if (humans == 8 && vacancies) {
        bool any_ready = false;
        for (unsigned p = 0; p < humans; ++p)
            if (!(vacancies & (1U << p)) && setup_confirmed(rdram, p))
                any_ready = true;
        for (unsigned p = 0; p < humans; ++p) {
            if (!(vacancies & (1U << p)))
                continue;
            if (p < kRetailPlayers)
                MEM_B(p, guest(s.vehicle_confirm)) = any_ready;
            else
                MEM_B(DKR_EIGHT_SETUP_CONFIRM + p - kRetailPlayers, block(0)) = any_ready;
        }
    }
    const unsigned ready = setup_count(rdram, humans), retail = setup_count(rdram, kRetailPlayers);
    const bool waiting = ready - retail < humans - kRetailPlayers;
    if (waiting && stage > 0) // Player 5 to 8 took the confirmation back.
        MEM_W(0, guest(s.menu_stage)) = 0;
    // With nobody ready, retail's own count of 0 lets B leave the screen.
    MEM_W(0, guest(s.ready_player_count)) = static_cast<std::int32_t>(retail) + (waiting && ready   ? kWaiting
                                                                                 : !retail && ready ? kWaiting
                                                                                                    : 0);
}

// trackmenu_setup_render: draw all players in place of the four columns.
extern "C" int DKR_SELECT_NAME(setup_wide)(uint8_t* rdram) {
    const auto& s = guest_symbols();
    return setup_racers(rdram) && MEM_W(0, guest(s.track_cursor_x)) < 4 && MEM_W(0, guest(s.menu_stage)) >= 0;
}
extern "C" void DKR_SELECT_NAME(setup_draw)(uint8_t* rdram, recomp_context* ctx, GuestFunction font,
                                            GuestFunction colour, GuestFunction draw, GuestFunction usable) {
    const unsigned humans = setup_racers(rdram);
    const auto& s = guest_symbols();
    const auto delay = MEM_W(0, guest(s.menu_delay));
    if (!humans || delay < -22 || delay > 30)
        return;
    const gpr stack = ctx->r29 - 0x40;
    const auto opacity = MEM_W(0, guest(s.menu_opacity));
    const auto allowed = setup_allowed(rdram, *ctx, usable);
    const unsigned ready = setup_count(rdram, humans);
    const auto set_font = [&](unsigned id) {
        dkr::runtime::GuestCallContext call(*ctx);
        call->r29 = stack;
        call->r4 = id;
        font(rdram, call.get());
    };
    const auto set_colour = [&](unsigned red, unsigned green, unsigned blue, unsigned blend) {
        dkr::runtime::GuestCallContext call(*ctx);
        call->r29 = stack;
        call->r4 = red;
        call->r5 = green;
        call->r6 = blue;
        call->r7 = blend;
        MEM_W(0x10, stack) = opacity;
        colour(rdram, call.get());
    };
    const auto text = [&](int x, int y, const char* value) {
        char bytes[32]{};
        std::snprintf(bytes, sizeof(bytes), "%s", value);
        for (unsigned i = 0; i < sizeof(bytes); ++i)
            MEM_B(DKR_EIGHT_SETUP_TEXT + i, block(0)) = bytes[i];
        dkr::runtime::GuestCallContext call(*ctx);
        call->r29 = stack;
        call->r4 = guest(s.menu_display_list);
        call->r5 = x;
        call->r6 = y;
        call->r7 = block(DKR_EIGHT_SETUP_TEXT);
        MEM_W(0x10, stack) = 12; // ALIGN_MIDDLE_CENTER
        draw(rdram, call.get());
    };
    static const char* const vehicles[]{"CAR", "HOVER", "PLANE"};
    char line[32];
    set_font(0); // ASSET_FONTS_FUNFONT
    for (unsigned p = 0; p < humans; ++p) {
        const int x = p < 4 ? 90 : 230, y = 112 + static_cast<int>(p % 4) * 14;
        if (humans == 8 && dkr::runtime::netplay::links::menu_control::confirmed_picker &&
            !dkr_eight_word(rdram, DKR_EIGHT_PICKER))
            dkr::faces::vehicle_badges[p] = {float(x - 69 - 160), float(y - 120), true};
        const bool confirmed = setup_confirmed(rdram, p);
        const int vehicle = setup_vehicle(rdram, p);
        if (confirmed)
            set_colour(96, 255, 96, 96);
        else
            set_colour(255, 255, 255, 0);
        std::snprintf(line, sizeof(line), "PLAYER %u - %s", p + 1,
                      vehicle >= 0 && vehicle < 3 ? vehicles[vehicle] : vehicles[0]);
        text(x, y, line);
    }
    if (ready == humans) {
        set_font(2); // ASSET_FONTS_BIGFONT
        set_colour(255, 255, 255, 0);
        text(160, 182, "OK?");
        return;
    }
    set_colour(255, 255, 255, 0);
    if (ready) {
        std::snprintf(line, sizeof(line), "%u OF %u CONFIRMED", ready, humans);
        text(160, 176, line);
    } else if (setup_cleared(rdram) && (allowed & (allowed - 1)))
        text(160, 176, "UP OR DOWN TO CHANGE VEHICLE");
}
