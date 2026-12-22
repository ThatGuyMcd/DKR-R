#pragma once
#include "../guest_call_context.hpp"
#include "legacy_character_presentation.hpp"
#include "legacy_runtime_character.hpp"
#include "offline_top_four.h"
#include <algorithm>
#include <array>
#include <bit>
#include <memory>
#include <mutex>
#include <stdexcept>

namespace dkr::mods::top_four {
using U = std::uint32_t;

struct Lists {
    U current_commands, lists;
};

// Borrow the native session. The owner holds its lifetime across guest calls.
struct Participants {
    std::recursive_mutex& mutex;
    const CharacterRoster& roster;
    const std::unique_ptr<CharacterMenuAdapter>& selector;
    CharacterPresentation& presentation;
};

// Symbols and render are fixed by the matching CPU payload. The native renderer
// applies its own reveal offset and bounce to both draws at the same row anchor.
template <class Current, class Render>
void draw(std::span<std::uint8_t> memory, const recomp_context& ctx, U viewer, const dkr_top_four_symbols& s,
          Lists lists, Participants* owner, Current current, Render render) {
    const auto size = memory.size();
    if (size < 64 || size % 4 || !current())
        return;
    const auto valid = [size](U p, U bytes) {
        return p >= 0x80000400U && (p & 3U) == 0 && p < 0xa0000000U && bytes <= size && p - 0x80000000U <= size - bytes;
    };
    CharacterMenuFields fields;
    fields.fill(0x80000000U);
    CharacterMenuMemory mem(memory, fields);
    // hud_element_render has a 0xb8-byte frame in both US revisions. Give
    // the extra calls their own four argument slots below the live frame.
    constexpr U home = 16, frame = 0xb8;
    const U caller = U(ctx.r29), stack = caller - home;
    // Leave the built-in left-edge tally alone in Silver Coin challenges.
    if (mem.read(s.players, 1) != 1 || mem.read(s.trial, 1) || mem.read(s.silver_coins, 1) ||
        (!mem.read(s.started, 1) && mem.read(s.reveal, 1) < 2) || !valid(viewer, 0x68) || (caller & 7U) ||
        !valid(caller, home) || !valid(stack - frame, frame + home))
        return;
    const U player = mem.read(viewer + 0x64);
    constexpr U racer_behaviour = 1;
    if (mem.read(viewer + 0x48, 2) != racer_behaviour || !valid(player, 0x1d9) || mem.read(player, 2) != 0 ||
        mem.read(player + 0x1d8, 1))
        return;

    const U count = mem.read(s.count), order = mem.read(s.order), ports = mem.read(s.participants);
    const U hud = mem.read(s.hud), ids = mem.read(s.ids);
    if (count < 4 || count > 8 || !valid(order, 16) || !valid(ports, count * 4) || mem.read(ports) != viewer ||
        !valid(hud, 32) || mem.read(s.player_hud) != hud)
        return;
    // The native texture path reads the sprite id table and cache, then
    // resets the age byte in the same allocation. A null cache entry is
    // legitimate on a cold draw and the renderer loads it on demand.
    const U length = mem.read(s.id_count), assets = mem.read(s.assets);
    if (length < 66 || length > size / 5 || !valid(ids, 2 * length) || !valid(assets, 5 * length) ||
        mem.read(s.stale) != assets + 4 * length)
        return;
    const auto texture = [&](U index) {
        const U id = mem.read(ids + 2 * index, 2), cached = mem.read(assets + 4 * index);
        if (id == 0xffff || (id & 0xc000) != 0xc000)
            return false;
        if (!cached)
            return true;
        if (!valid(cached, 32))
            return false;
        if (index != 9)
            return true;
        // The native digit path advances by spriteOffset * textureSize.
        // Its frame count occupies the high byte of numOfTextures.
        const U frames = mem.read(cached + 0x12, 1), stride = mem.read(cached + 0x16, 2);
        return frames >= 5 && stride >= 32 && stride <= 0x7fff && !(stride & 3U) && valid(cached, 4 * stride + 32);
    };
    if (!texture(9))
        return;

    // Only the current task owns the display list. Its matrix heap begins
    // immediately after the allocated command array in both US revisions.
    const U task = mem.read(s.task);
    if (task > 1)
        return;
    const U start = mem.read(lists.lists + task * 4), capacity = mem.read(lists.current_commands);
    if (capacity > size / 8 || !valid(start, 8 * capacity) || (start & 7U) ||
        mem.read(s.matrices + task * 4) != start + capacity * 8)
        return;
    const auto fits = [&](U needed) {
        const U dl = mem.read(s.dl);
        return capacity >= needed && mem.read(s.task) == task && mem.read(lists.lists + task * 4) == start &&
               dl >= start && (dl & 7U) == 0 && dl - start <= (capacity - needed) * 8;
    };

    // Match the ranked object to its participant. Fall back to the stock
    // sprite if the slot is stale, even when another racer uses this donor.
    struct Row {
        U donor, slot, header;
    };
    std::array<Row, 4> rows{};
    for (U rank = 0; rank < rows.size(); ++rank) {
        const U object = mem.read(order + 4 * rank);
        if (!valid(object, 0x68) || mem.read(object + 0x48, 2) != racer_behaviour)
            return; // No safe native donor to draw.
        for (U i = 0; i < rank; ++i)
            if (mem.read(order + i * 4) == object)
                return;
        const U racer = mem.read(object + 0x64);
        if (!valid(racer, 4))
            return;
        const U donor = mem.read(racer + 3, 1);
        if (donor >= 10 || !texture(56 + donor))
            return;
        const U slot = character_presentation_slot(mem.read(racer, 2), mem.read(racer + 2, 1));
        const bool known = slot < count && mem.read(ports + slot * 4) == object &&
                           (slot == 0 ? object == viewer : mem.read(racer, 2) == 0xffff);
        rows[rank] = {donor, known ? slot : 8U, mem.read(object + 0x2c, 2)};
    }

    // Only previously prepared resources may be borrowed under the roster lock.
    struct Face {
        U width = 40, height = 40;
    };
    const auto prepared = [&](Row row, Face& face) -> bool {
        if (!owner->selector || !owner->presentation.ready() || row.slot >= count ||
            owner->roster.ai(row.slot) != (row.slot != 0))
            return false;
        // Treat an unavailable optional face as stock. Do not swallow a
        // renderer error or change how the regular native HUD handles faults.
        U cell = 0;
        try {
            const auto* selected = owner->roster.entry(row.slot);
            // Use the selected participant for identity. A mismatched live vehicle falls back to stock.
            if (!selected || !selected->custom_portrait || selected->base_character != row.donor ||
                std::ranges::find(selected->headers, row.header) == selected->headers.end())
                return false;
            cell = owner->presentation.portrait(owner->roster, owner->selector->entries(), row.slot);
        } catch (const Error&) {
            return false;
        } catch (const std::out_of_range&) {
            return false;
        }
        if (!valid(cell, 4) || !valid(cell - 16, 24) || mem.read(cell) != cell - 16)
            return false;
        const U texture = mem.read(cell - 16);
        if (!valid(texture, 32))
            return false;
        const U width = mem.read(texture, 1), height = mem.read(texture + 1, 1);
        // The native texture rectangle rounds its extent down to quarter pixels.
        if (!width || !height || std::min(width, height) * 117U < std::max(width, height))
            return false;
        face = {width, height};
        return true;
    };

    // Save only the borrowed position element and colour. Display-list
    // advancement belongs to the native renderer, as do slide and bounce.
    struct Restore {
        CharacterMenuMemory& mem;
        U element, colour, saved;
        std::array<U, 8> words{};
        ~Restore() {
            for (U i = 0; i < words.size(); ++i)
                mem.write(element + i * 4, words[i]);
            mem.write(colour, saved);
        }
    } restore{mem, hud, s.colour, mem.read(s.colour)};
    for (U i = 0; i < restore.words.size(); ++i)
        restore.words[i] = mem.read(hud + i * 4);
    dkr::runtime::GuestCallContext call(ctx);
    for (U rank = 0; rank < rows.size(); ++rank) {
        const auto row = rows[rank];
        // Native 240-line HUD units. Sprite 9 includes transparent padding.
        constexpr float left = 7.0F, side = 29.25F;
        const float y = 57.125F + 33.375F * float(rank);
        Face face{};
        for (bool digit : {false, true}) {
            // Budget 64 commands per remaining native sprite, including the rank.
            const U needed = 64 * (8 - 2 * rank - U(digit));
            if (!current() || !fits(needed))
                return;
            call.reset(ctx);
            call->r29 = std::int32_t(stack);
            call->r4 = std::int32_t(s.dl);
            call->r5 = std::int32_t(s.mtx);
            call->r6 = std::int32_t(s.vtx);
            call->r7 = std::int32_t(hud);
            mem.write(hud + 6, digit ? 9 : 56 + row.donor, 2);
            mem.write(hud + 20, 0);
            mem.write(hud + 24, digit ? rank + 1 : 0, 2);
            mem.write(s.colour, digit ? 0xfffffffeU : 0xffffffb0U);
            struct Binding {
                Participants* state;
                U stack;
                ~Binding() {
                    if (state) {
                        std::lock_guard lock(state->mutex);
                        state->presentation.unbind_hud(stack);
                    }
                }
            } binding{nullptr, stack};
            if (owner) {
                std::lock_guard lock(owner->mutex);
                if (!owner->presentation.hud_idle())
                    return;
                if (!digit && prepared(row, face)) {
                    owner->presentation.bind_hud(stack, hud, owner->roster, owner->selector->entries(), row.slot);
                    binding.state = owner;
                }
            }
            // Keep the rank relative to the row, even for non-square custom art.
            const float scale = side / float(std::max(face.width, face.height));
            const float xOffset = (side - float(face.width) * scale) * 0.5F;
            const float yOffset = (side - float(face.height) * scale) * 0.5F;
            mem.write(hud + 8, std::bit_cast<U>(digit ? 0.9F : scale));
            mem.write(hud + 12, std::bit_cast<U>(left + (digit ? -0.75F : xOffset)));
            mem.write(hud + 16, std::bit_cast<U>(y + (digit ? 13.75F : yOffset)));
            const U before = mem.read(s.dl);
            // A cold HUD texture can block on guest DMA. Like the native
            // portrait hooks, keep the binding but no host lock across draw.
            render(memory.data(), call.get());
            // These scaled draws are immediate. An early native asset-load
            // return emits no commands. Skip this rank and try again next frame.
            if (!digit && mem.read(s.dl) == before)
                break;
        }
    }
}

} // namespace dkr::mods::top_four
