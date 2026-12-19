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
#include "eight_humans_symbols.hpp"
#include "guest_call_context.hpp"
#include "netplay/eight_racer_block.h"
#include "recomp.h"
#include <algorithm>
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
// update_controller_sticks for one axis: a pulse on entering the direction and
// a repeat after 15 frames held.
int stick_pulse(std::uint8_t* rdram, std::uint32_t value_at, std::uint32_t delay_at, int raw) {
    constexpr int zone = 35, deadzone = 8, range = 70, repeat = 15;
    int now = raw > -deadzone && raw < deadzone ? 0 : raw > 0 ? raw - deadzone : raw + deadzone;
    now = std::clamp(now, -range, range);
    const int before = static_cast<std::int8_t>(MEM_B(value_at, block(0)));
    int delay = static_cast<std::int8_t>(MEM_B(delay_at, block(0))), pulse = 0;
    if (now < -zone && before >= -zone)
        pulse = -1, delay = 0;
    if (now > zone && before <= zone)
        pulse = 1, delay = 0;
    delay = now < -zone || now > zone ? delay + 1 : 0;
    if (delay > repeat)
        now = delay = 0;
    MEM_B(value_at, block(0)) = static_cast<std::int8_t>(now);
    MEM_B(delay_at, block(0)) = static_cast<std::int8_t>(delay);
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
            const auto pad = 0x020U + p * 8; // probe_eight.h pads[8]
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
extern "C" int DKR_SELECT_NAME(input)(uint8_t* rdram, recomp_context* ctx, GuestFunction sound, GuestFunction stop) {
    const unsigned humans = choosing(rdram);
    if (!humans)
        return 0;
    const auto& s = guest_symbols();
    const recomp_context saved = *ctx;
    for (unsigned p = 0; p < humans; ++p) {
        const auto buttons = static_cast<std::uint32_t>(MEM_W(DKR_EIGHT_SELECT_BUTTONS + p * 4, block(0)));
        const int x = MEM_H(DKR_EIGHT_SELECT_STICK_X + p * 2, block(0));
        const int y = MEM_H(DKR_EIGHT_SELECT_STICK_Y + p * 2, block(0));
        if (status(rdram, p)) {
            if (buttons & kB) {
                MEM_B(DKR_EIGHT_SELECT_STATUS + p, block(0)) = 0;
                speak(rdram, saved, sound, stop, p, kVoiceDeselected);
            }
            continue;
        }
        if (buttons & (kA | kStart)) {
            bool taken = false;
            for (unsigned other = 0; other < humans; ++other)
                taken |= other != p && status(rdram, other) && identity(rdram, other) == identity(rdram, p);
            if (taken) {
                play(rdram, saved, sound, kRefused, 0);
                continue;
            }
            MEM_B(DKR_EIGHT_SELECT_STATUS + p, block(0)) = 1;
            speak(rdram, saved, sound, stop, p, kVoiceSelect);
            continue;
        }
        if ((!x && !y) || cursor(rdram, p) >= kTableRows)
            continue;
        // upInput, downInput, then retail's swapped names: a negative X reads
        // rightInput and a positive X reads leftInput. First neighbour wins.
        const std::uint32_t offset = y > 0 ? 0U : y < 0 ? 2U : x < 0 ? 4U : 8U;
        const auto next = static_cast<std::int8_t>(MEM_B(offset, guest(row(rdram, cursor(rdram, p)))));
        if (next < 0 || static_cast<unsigned>(next) >= kTableRows) {
            play(rdram, saved, sound, kRefused, 0);
            continue;
        }
        MEM_B(DKR_EIGHT_SELECT_CHARS + p, block(0)) = next;
        MEM_H(DKR_EIGHT_SELECT_IDENTITY + p * 2, block(0)) = next;
        MEM_B(0, guest(s.menu_current_character)) = static_cast<std::int8_t>(voice(rdram, unsigned(next)));
        MEM_B(1, guest(s.menu_current_character)) = 20;
        MEM_H(2, guest(s.menu_current_character)) = 0;
        play(rdram, saved, sound, kMoved, 0);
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
    const recomp_context saved = *ctx;
    for (unsigned p = 0; p < humans; ++p)
        if (static_cast<std::uint32_t>(MEM_W(DKR_EIGHT_SELECT_BUTTONS + p * 4, block(0))) & kB) {
            MEM_B(DKR_EIGHT_SELECT_STATUS + p, block(0)) = 0;
            speak(rdram, saved, sound, stop, p, kVoiceDeselected);
        }
    publish(rdram, humans);
    return 1;
}

// charselect_free entry. Leaving forwards: hand players 5 to 8 their characters
// (the retail loop writes the first four right after) and give the following
// menus the four players they have room for.
extern "C" void DKR_SELECT_NAME(leave)(uint8_t* rdram) {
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
