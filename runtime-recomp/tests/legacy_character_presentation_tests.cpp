#include "legacy_character_presentation.hpp"
#include "offline_top_four.hpp"
#include <algorithm>
#include <bit>
#include <cstring>
#include <iostream>
using namespace dkr::mods;
namespace {
Bytes memory(8 * MiB);
CharacterMenuFields fields = [] {
    CharacterMenuFields f;
    f.fill(0x80000000);
    return f;
}();
CharacterMenuMemory g(memory, fields);
unsigned checks = 0, allocations = 0, next = 0x80400000, plays = 0, points = 0, parameters = 0;
std::vector<std::uint32_t> args;
void check(bool b) {
    ++checks;
    if (!b)
        throw Error("Presentation assertion " + std::to_string(checks));
}
gpr ptr(unsigned p) {
    return std::int32_t(p);
}
void allocate(std::uint8_t*, recomp_context* c) {
    check(c->f_odd == (c->mips3_float_mode ? &c->f1.u32l : &c->f0.u32h));
    *c->f_odd = 0x12345678; // Nested odd-register writes must not alias the intercepted caller.
    c->r2 = ptr(next);
    next += (unsigned(c->r4) + 15) & ~15U;
    ++allocations;
}
void texture(std::uint8_t*, recomp_context* c) {
    c->r2 = ptr(0x80300000 + unsigned(c->r4) * 32);
    g.write(unsigned(c->r2), 0x28280000);
}
void relocate(std::uint8_t*, recomp_context* c) {
    g.write(unsigned(c->r4) + 4, unsigned(c->r4) + 8);
}
void play(std::uint8_t*, recomp_context* c) {
    ++plays;
    args = {unsigned(c->r4), unsigned(c->r5), unsigned(c->r6), unsigned(c->r7)};
    g.write(unsigned(c->r7), 0x80380000);
}
void parameter(std::uint8_t*, recomp_context* c) {
    ++parameters;
    check(c->r4 == ptr(0x80380000));
    check(c->r5 == 8 || c->r5 == 16);
}
void point(std::uint8_t*, recomp_context* c) {
    ++points;
    args = {unsigned(c->r4), unsigned(c->r5), unsigned(c->r6), unsigned(c->r7)};
    for (unsigned i = 4; i < 12; ++i)
        args.push_back(g.read(unsigned(c->r29) + 4 * i));
    if (args[11])
        g.write(args[11], 0x80370000);
}
CharacterPresentationCalls calls{allocate, texture, relocate, play, parameter, point};
void top_four_test(std::shared_ptr<CharacterNamespace> assets, CharacterPresentation& p, recomp_context& ctx,
                   unsigned a, unsigned b) {
    std::recursive_mutex mutex;
    CharacterRoster roster(assets);
    auto selector = std::make_unique<CharacterMenuAdapter>(assets);
    top_four::Participants refs{mutex, roster, selector, p};
    std::array<std::uint8_t, 4> ids{3, 0, 0, 0};
    roster.commit(ids, 1);
    roster.scene_humans(1);
    // Stock human 3 and two distinct custom AIs with donor 3, then stock AI 9.
    roster.assign_ai(ids, 1, 4, std::array<std::uint8_t, 2>{3, 9}, [](unsigned n) { return n - 1; });
    check(a && b && a != b && p.portrait(roster, selector->entries(), 1) == b &&
          p.portrait(roster, selector->entries(), 2) == a);
    constexpr unsigned base = 0x80100000, order = base + 0x100, ports = base + 0x120, hud = base + 0x200,
                       sprites = base + 0x300, viewer = base + 0x1000, dl = base + 0x8000;
    constexpr unsigned cache = base + 0x500, caller = 0x807f0000;
    const dkr_top_four_symbols s{base,      base + 4,  base + 8,  base + 12, base + 16, base + 20, base + 24,
                                 base + 28, base + 32, base + 36, base + 40, base + 44, base + 48, base + 52,
                                 base + 56, base + 80, base + 84, base + 88, base + 92, base + 96, 77};
    const top_four::Lists lists{base + 64, base + 68};
    g.write(lists.current_commands, 512);
    g.write(lists.lists, dl);
    g.write(s.matrices, dl + 512 * 8);
    g.write(s.player_hud, hud);
    g.write(s.assets, cache);
    g.write(s.stale, cache + 66 * 4);
    g.write(s.players, 1, 1);
    g.write(s.count, 4);
    g.write(s.order, order);
    g.write(s.participants, ports);
    g.write(s.hud, hud);
    g.write(s.ids, sprites);
    g.write(s.id_count, 66);
    g.write(s.colour, 0x12345678);
    for (unsigned i = 0; i < 8; ++i)
        g.write(hud + 4 * i, 0xabcdef00 + i);
    for (unsigned i = 0; i < 4; ++i)
        g.write(caller + 4 * i, 0x12340000 + i);
    for (unsigned i : {9, 59, 65})
        g.write(sprites + 2 * i, 0xc000 | i, 2);
    const auto object = [](unsigned slot) { return viewer + 0x400 * slot; };
    for (unsigned slot = 0; slot < 4; ++slot) {
        const auto obj = object(slot), racer = obj + 0x100;
        g.write(ports + 4 * slot, obj);
        g.write(obj + 0x48, 1, 2);
        g.write(obj + 0x64, racer);
        g.write(obj + 0x2c, slot == 1 ? 101 : 100, 2);
        g.write(racer, slot ? 0xffff : 0, 2);
        g.write(racer + 2, slot, 1);
        g.write(racer + 3, ids[slot], 1);
    }
    const auto saved = ctx;
    const auto before = allocations;
    auto run = [&](unsigned first, unsigned lead, unsigned second, unsigned expected_draws = 8) {
        const std::array<unsigned, 4> slots{first, 3 - first, 0, 3}, expected{lead, second, 0, 0};
        for (unsigned row = 0; row < 4; ++row)
            g.write(order + 4 * row, object(slots[row]));
        g.write(s.dl, dl);
        unsigned draws = 0;
        auto render = [&](std::uint8_t* ram, recomp_context* c) {
            check(ram == memory.data() && c->r4 == ptr(s.dl) && c->r5 == ptr(s.mtx) && c->r6 == ptr(s.vtx) &&
                  c->r7 == ptr(hud) && draws < expected_draws);
            // Exercise the callee's full outgoing argument area without
            // aliasing the interrupted caller or its odd float registers.
            check(c->r29 == ptr(caller - 16) && c->f_odd == (c->mips3_float_mode ? &c->f1.u32l : &c->f0.u32h));
            for (unsigned i = 0; i < 4; ++i)
                g.write(unsigned(c->r29) + 4 * i, 0x87650000 + i);
            const unsigned row = draws / 2, sprite = 56 + ids[slots[row]];
            const bool digit = draws % 2;
            const unsigned cell = digit ? 0 : expected[row];
            check(p.hud_lookup(unsigned(c->r29), hud, sprite) == (cell ? cell - 16 : 0));
            check(p.hud_idle() == !cell);
            check(g.read(hud + 6, 2) == (digit ? 9 : sprite) && g.read(hud + 24, 2) == (digit ? row + 1 : 0));
            check(std::bit_cast<float>(g.read(hud + 8)) == (digit ? 0.9F : 29.25F / 40));
            check(std::bit_cast<float>(g.read(hud + 12)) == (digit ? 6.25F : 7.0F));
            check(std::bit_cast<float>(g.read(hud + 16)) == 57.125F + 33.375F * row + (digit ? 13.75F : 0.0F));
            *c->f_odd = 0x43210000;
            g.write(s.dl, g.read(s.dl) + 8);
            ++draws;
        };
        top_four::draw(memory, ctx, viewer, s, lists, &refs, [] { return true; }, render);
        check(draws == expected_draws && g.read(s.dl) == dl + 8 * draws && p.hud_idle());
        check(!std::memcmp(&ctx, &saved, sizeof(ctx)) && g.read(s.colour) == 0x12345678 && allocations == before);
        for (unsigned i = 0; i < 4; ++i)
            check(g.read(caller + 4 * i) == 0x12340000 + i);
        for (unsigned i = 0; i < 8; ++i)
            check(g.read(hud + 4 * i) == 0xabcdef00 + i);
    };
    g.write(s.reveal, 1, 1);
    run(1, b, a, 0);
    g.write(s.reveal, 2, 1);
    run(1, b, a);
    g.write(s.started, 1, 1);
    g.write(s.reveal, 0, 1);
    run(2, a, b);
    g.write(object(2) + 0x2c, 101, 2); // Mismatched live vehicle header.
    run(2, 0, b);
    g.write(object(2) + 0x2c, 100, 2);
    g.write(ports + 8, object(1)); // Stale mapping must not borrow the other racer's face.
    run(2, 0, b);
    g.write(s.trial, 1, 1);
    run(2, 0, b, 0);
    g.write(s.trial, 0, 1);
    g.write(ports + 8, object(2));
    const auto handle = g.read(a);
    g.write(a, 0); // A committed selection with an unavailable portrait stays stock.
    run(2, 0, b);
    g.write(a, handle);
    g.write(lists.current_commands, 511);
    g.write(s.matrices, dl + 511 * 8);
    run(2, a, b, 0);
    g.write(lists.current_commands, 512);
    run(2, a, b, 0); // The advertised capacity disagrees with the matrix heap.
    g.write(s.matrices, dl + 512 * 8);
    g.write(s.task, 1);
    g.write(lists.lists + 4, dl + 0x2000);
    g.write(s.matrices + 4, dl + 0x3000);
    run(2, a, b, 0); // The valid cursor belongs to the inactive task.
    g.write(lists.lists + 4, dl);
    g.write(s.matrices + 4, dl + 512 * 8);
    run(2, a, b);
    g.write(s.task, 0);
    const auto reject = [&](unsigned field, unsigned invalid, unsigned bytes = 4) {
        const auto saved_value = g.read(field, bytes);
        g.write(field, invalid, bytes);
        run(2, a, b, 0);
        g.write(field, saved_value, bytes);
    };
    reject(s.players, 2, 1);
    reject(s.silver_coins, 1, 1);
    reject(s.player_hud, hud + 32);
    reject(s.assets, 0);
    reject(s.stale, cache + 4);
    reject(s.id_count, 0xffffffff);
    reject(cache + 59 * 4, 0x807ffffc);
    reject(sprites + 2 * 9, 0xffff, 2);
    constexpr unsigned digits = base + 0x4000;
    g.write(cache + 9 * 4, digits);
    g.write(digits + 0x12, 10, 1);
    g.write(digits + 0x16, 256, 2);
    run(2, a, b);
    reject(digits + 0x12, 4, 1);
    reject(digits + 0x16, 0xfffc, 2);
    g.write(0x807fffc0 + 0x12, 10, 1);
    g.write(0x807fffc0 + 0x16, 256, 2);
    reject(cache + 9 * 4, 0x807fffc0);
    g.write(cache + 9 * 4, 0);
    reject(s.task, 2);
    reject(ports, object(1));
    reject(viewer + 0x100 + 0x1d8, 1, 1);
    reject(object(1) + 0x48, 0, 2);
    reject(object(1) + 0x64, 0);
    reject(object(1) + 0x103, 10, 1);
    reject(s.count, 3);
    reject(s.count, 9);
    reject(s.order, 0x807ffff4);
    auto unexpected = [](std::uint8_t*, recomp_context*) { check(false); };
    top_four::draw(memory, ctx, viewer, s, lists, &refs, [] { return false; }, unexpected);
    for (unsigned invalid : {caller + 4, 0x800004c0U}) {
        auto unsafe = ctx;
        unsafe.r29 = ptr(invalid);
        top_four::draw(memory, unsafe, viewer, s, lists, &refs, [] { return true; }, unexpected);
    }
    g.write(order + 4, object(2));
    top_four::draw(memory, ctx, viewer, s, lists, &refs, [] { return true; }, unexpected);
    g.write(order + 4, object(1));
    // A nested call must preserve the existing portrait lease, even if it
    // borrows the same position element.
    p.bind_hud(caller, hud, roster, selector->entries(), 1);
    top_four::draw(memory, ctx, viewer, s, lists, &refs, [] { return true; }, unexpected);
    check(p.hud_lookup(caller, hud, 59) == b - 16 && g.read(hud) == 0xabcdef00);
    p.unbind_hud(caller);
    // A wide custom portrait stays centered. Its digit uses the same anchor
    // as stock and must never inherit the portrait's scale or binding.
    const auto texture_a = g.read(a - 16);
    const auto dimensions = g.read(texture_a);
    g.write(texture_a, 0x50280000);
    unsigned wide_draws = 0;
    top_four::draw(
        memory, ctx, viewer, s, lists, &refs, [] { return true; },
        [&](std::uint8_t*, recomp_context*) {
            if (wide_draws == 0) {
                check(!p.hud_idle() && std::bit_cast<float>(g.read(hud + 8)) == 29.25F / 80);
                check(std::bit_cast<float>(g.read(hud + 16)) == 57.125F + 29.25F / 4);
            } else if (wide_draws == 1) {
                check(p.hud_idle() && std::bit_cast<float>(g.read(hud + 8)) == 0.9F);
                check(std::bit_cast<float>(g.read(hud + 16)) == 57.125F + 13.75F);
            }
            g.write(s.dl, g.read(s.dl) + 8);
            ++wide_draws;
        });
    check(wide_draws == 8 && p.hud_idle());
    g.write(texture_a, dimensions);
    g.write(s.dl, dl);
    // A wholly stock launch has no character owner and still draws every row.
    unsigned stock_draws = 0;
    top_four::draw(
        memory, ctx, viewer, s, lists, nullptr, [] { return true; },
        [&](std::uint8_t*, recomp_context*) {
            check(p.hud_idle() && g.read(hud + 6, 2) == (stock_draws % 2 ? 9U : stock_draws == 6 ? 65U : 59U));
            g.write(s.dl, g.read(s.dl) + 8);
            ++stock_draws;
        });
    check(stock_draws == 8);
    // If the owner retires during DMA, no second native call may run.
    bool active = true;
    g.write(s.dl, dl);
    top_four::draw(
        memory, ctx, viewer, s, lists, &refs, [&] { return active; },
        [&](std::uint8_t*, recomp_context*) {
            check(active && !p.hud_idle());
            g.write(s.dl, dl + 8);
            active = false;
        });
    check(!active && p.hud_idle() && g.read(s.colour) == 0x12345678);
    g.write(s.dl, dl);
    unsigned calls = 0;
    // No display-list advance means a cold portrait emitted nothing. Do not leave a floating rank.
    top_four::draw(
        memory, ctx, viewer, s, lists, &refs, [] { return true; },
        [&](std::uint8_t*, recomp_context*) {
            check(g.read(hud + 6, 2) != 9);
            ++calls;
        });
    check(calls == 4 && p.hud_idle() && g.read(s.dl) == dl);
    // Unwind a draw suspended while the prepared face is bound.
    struct Interrupted {};
    try {
        top_four::draw(
            memory, ctx, viewer, s, lists, &refs, [] { return true; },
            [&](std::uint8_t*, recomp_context*) {
                check(p.hud_lookup(unsigned(ctx.r29) - 16, hud, 59) == a - 16);
                throw Interrupted{};
            });
        check(false);
    } catch (const Interrupted&) {
        check(p.hud_idle() && g.read(s.colour) == 0x12345678 && allocations == before);
        for (unsigned i = 0; i < 8; ++i)
            check(g.read(hud + 4 * i) == 0xabcdef00 + i);
    }
}
} // namespace
int main() {
    try {
        auto assets = std::make_shared<CharacterNamespace>();
        for (unsigned i = 0; i < 2; ++i) {
            AllocatedCharacter a;
            a.id = std::string(64, 'a' + i);
            a.name = "Custom";
            a.base_character = 3;
            a.headers = {100 + i, 110 + i, 120 + i};
            a.portrait = 906 + i;
            a.audio.control = Bytes(32);
            a.audio.samples = Bytes(48);
            a.race_audio.control = Bytes(32);
            a.race_audio.samples = Bytes(48);
            for (unsigned k = 0; k < 18; ++k)
                a.race_audio.cues[k] = {{k + 1, 90, 110, 63}, 12, 14000};
            assets->characters.push_back(a);
        }
        CharacterRoster roster(assets);
        roster.request(0, assets->characters[0].id);
        roster.request(1, assets->characters[1].id);
        roster.commit(std::array<std::uint8_t, 4>{3, 3, 3, 9}, 4);
        CharacterPresentation p;
        recomp_context ctx{};
        ctx.r29 = ptr(0x807f0000);
        ctx.r16 = 0x1234;
        ctx.f_odd = &ctx.f0.u32h;
        const auto original = ctx;
        check(!p.ready());
        p.initialize(memory, ctx, calls, assets->characters, std::array<std::uint32_t, 2>{0x18000000, 0x19000000});
        // Admitting is host-side bookkeeping only: prepare_presentation relies on this to admit on
        // demand when auto boot skips character select, without moving any guest allocation.
        check(p.ready());
        check(std::memcmp(&ctx, &original, sizeof(ctx)) == 0);
        check(allocations == 0);
        for (unsigned i = 0; i < 2; ++i)
            p.prepare(memory, ctx, calls, assets->characters, i, 0x18000000 + i * 0x1000000, true);
        check(allocations == 4);
        p.initialize(memory, ctx, calls, assets->characters, std::array<std::uint32_t, 2>{0x18000000, 0x19000000});
        check(allocations == 4);
        const auto a = p.portrait(roster, assets->characters, 0), b = p.portrait(roster, assets->characters, 1);
        const auto resources = p.checkpoint();
        const auto allocation_count = allocations;
        p = p.stage_checkpoint(resources, assets->characters.size());
        check(p.checkpoint() == resources && allocations == allocation_count);
        for (std::size_t cut = 0; cut < resources.size(); ++cut) {
            bool caught = false;
            try {
                p.stage_checkpoint(View(resources).first(cut), assets->characters.size());
            } catch (const Error&) {
                caught = true;
            }
            check(caught);
        }
        check(a && b && a != b);
        top_four_test(assets, p, ctx, a, b);
        check(g.read(g.read(a)) != g.read(g.read(b)));
        for (auto cell : {a, b}) {
            check(g.read(cell) == cell - 16);
            check(g.read(cell - 12) == 0);
            check(g.read(cell - 8) == 0);
            check(g.read(cell - 4) == 0);
        }
        for (unsigned i = 2; i < 8; ++i)
            check(!p.portrait(roster, assets->characters, i));
        check(p.cinematic_id(roster, assets->characters, 0, 3) == 64);
        check(p.cinematic_id(roster, assets->characters, 1, 3) == 65);
        for (unsigned i = 2; i < 8; ++i)
            check(p.cinematic_id(roster, assets->characters, i, 3) == 3);
        check(p.cinematic_portrait(64) == a && p.cinematic_portrait(65) == b);
        for (unsigned id = 0; id < 256; ++id)
            if (id < 64 || id >= 72)
                check(!p.cinematic_portrait(id));
        bool rejected = false;
        try {
            p.cinematic_portrait(66);
        } catch (const Error&) {
            rejected = true;
        }
        check(rejected);
        p.bind_hud(0x807e0000, 0x80310000, roster, assets->characters, 0);
        bool nested_rejected = false;
        try {
            p.checkpoint();
        } catch (const Error&) {
            nested_rejected = true;
        }
        check(nested_rejected);
        check(p.hud_lookup(0x807e0000, 0x80310000, 59) == a - 16);
        check(!p.hud_lookup(0x807e0000, 0x80310000, 60));
        check(!p.hud_lookup(0x807d0000, 0x80310000, 59));
        check(!p.hud_lookup(0x807e0000, 0x80310020, 59));
        p.bind_hud(0x807d0000, 0x80310000, roster, assets->characters, 1);
        check(p.hud_lookup(0x807d0000, 0x80310000, 59) == b - 16);
        p.unbind_hud(0x807d0000);
        check(!p.hud_lookup(0x807d0000, 0x80310000, 59));
        check(p.hud_lookup(0x807e0000, 0x80310000, 59) == a - 16);
        p.bind_hud(0x807e0000, 0x80310000, roster, assets->characters, 2); // Stock donor coexists.
        check(!p.hud_lookup(0x807e0000, 0x80310000, 59));
        p.bind_hud(0x807e0000, 0x80310000, roster, assets->characters, 65535); // AI.
        check(!p.hud_lookup(0x807e0000, 0x80310000, 59));
        for (unsigned player = 0; player < 8; ++player)
            for (unsigned id = 0; id < 640; ++id) {
                const auto result = p.sound(roster, assets->characters, player, 3, id);
                const auto cue = character_race_cue(id, 3);
                check(result == (player < 2 && cue >= 0 ? character_race_sound(player, cue) : id));
                check(p.sound(roster, assets->characters, player, 9, id) == id);
            }
        for (unsigned i = 0; i < 2; ++i)
            for (unsigned c = 0; c < 18; ++c) {
                ctx = original;
                ctx.r4 = character_race_sound(i, c);
                ctx.r5 = std::bit_cast<unsigned>(1.25f);
                ctx.r6 = std::bit_cast<unsigned>(-2.5f);
                ctx.r7 = std::bit_cast<unsigned>(3.75f);
                g.write(unsigned(ctx.r29) + 16, 4);
                g.write(unsigned(ctx.r29) + 20, 0x80360000);
                const auto before = ctx;
                check(p.play(memory, ctx, calls, assets->characters, 0));
                check(std::memcmp(&ctx, &before, sizeof(ctx)) == 0);
                check(args == std::vector<unsigned>({character_race_sound(i, c), unsigned(ctx.r5), unsigned(ctx.r6),
                                                     unsigned(ctx.r7), 4, 12, 90, 14000, 0, 110, 63, 0x80360000}));
                check(g.read(0x80360000) == 0x80370000); // AudioPoint**, not SoundHandle*.
                ctx.r5 = ptr(0x80360004);
                const auto params = parameters;
                check(p.play(memory, ctx, calls, assets->characters, 1));
                check(args[1] == c + 1 && args[2] == 0 && args[3] == 0x80360004);
                check(parameters == params);
                check(p.play(memory, ctx, calls, assets->characters, 2));
                check(args[1] == c + 1 && args[2] == 63);
                check(parameters == params + 2);
            }
        ctx = original;
        ctx.r4 = 0x165;
        check(!p.play(memory, ctx, calls, assets->characters, 0));
        check(points == 36 && plays == 72);
        // Computer racers have their own logical identity, even below participant
        // index 4; do not use their shared -1 controller index for faces or voices.
        roster.scene_humans(1);
        std::array<std::uint8_t, 8> ai_ids{3, 3, 3, 9, 0, 1, 2, 4};
        const std::array<std::uint8_t, 10> stock{0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
        roster.assign_ai(ai_ids, 1, 8, stock, [](unsigned n) { return n - 1; });
        const auto ai_checkpoint = roster.checkpoint();
        roster.clear_ai();
        roster = roster.stage_checkpoint(ai_checkpoint);
        check(roster.checkpoint() == ai_checkpoint && roster.ai(1));
        check(p.portrait(roster, assets->characters, 1) == b);
        check(p.cinematic_id(roster, assets->characters, 1, 3) == 65);
        check(p.sound(roster, assets->characters, 1, 3, 0x165) == character_race_sound(1, 0));
        p.bind_hud(0x807e0000, 0x80310000, roster, assets->characters, 1);
        check(p.hud_lookup(0x807e0000, 0x80310000, 59) == b - 16);
        roster.clear_ai();
        check(p.portrait(roster, assets->characters, 1) == b); // Restore committed human P2.
        roster.scene_humans(1);
        check(!p.portrait(roster, assets->characters, 1));
        roster.clear_active();
        check(!p.portrait(roster, assets->characters, 0));
        check(p.sound(roster, assets->characters, 0, 3, 0x165) == 0x165);
        check(p.cinematic_portrait(64) == a && p.cinematic_portrait(65) == b);
        check(p.cinematic_id(roster, assets->characters, 0, 3) == 3);
        // Previously queued audio retains the correct immutable bank after selection changes.
        ctx.r4 = character_race_sound(0, 0);
        ctx.r5 = 0;
        check(p.play(memory, ctx, calls, assets->characters, 1));
        check(args[3] == a + 4);
        CharacterPresentation wide;
        ctx = original;
        ctx.mips3_float_mode = true;
        ctx.f_odd = &ctx.f1.u32l;
        const auto wide_original = ctx;
        wide.initialize(memory, ctx, calls, assets->characters, std::array<std::uint32_t, 2>{0x18000000, 0x19000000});
        check(std::memcmp(&ctx, &wide_original, sizeof(ctx)) == 0);
        // A full enabled library must retain private portraits/voices even for entries
        // beyond the four visible stage positions and the old two-character limit.
        auto full = std::make_shared<CharacterNamespace>();
        std::vector<std::uint32_t> samples;
        for (unsigned i = 0; i < MaxEnabledCharacters; ++i) {
            auto entry = assets->characters[i % 2];
            const auto label = std::to_string(i);
            entry.id = sha256(View(reinterpret_cast<const std::uint8_t*>(label.data()), label.size()));
            entry.portrait = 906 + i;
            full->characters.push_back(entry);
            samples.push_back(0x18000000 + i * 0x10000);
        }
        const auto before_large = allocations;
        CharacterPresentation all;
        ctx = original;
        all.initialize(memory, ctx, calls, full->characters, samples);
        check(allocations == before_large);
        CharacterRoster four(full);
        for (unsigned player = 0; player < 4; ++player) {
            const auto index = MaxEnabledCharacters - 4 + player;
            four.request(player, full->characters[index].id);
            all.prepare(memory, ctx, calls, full->characters, index, samples[index], true);
        }
        check(allocations == before_large + 8);
        four.commit(std::array<std::uint8_t, 4>{3, 3, 3, 3}, 4);
        for (unsigned player = 0; player < 4; ++player) {
            const auto index = MaxEnabledCharacters - 4 + player, cell = all.portrait(four, full->characters, player);
            check(cell && g.read(g.read(cell)) == 0x80300000 + (906 + index) * 32);
            check(all.cinematic_id(four, full->characters, player, 3) == 64 + player);
            check(all.cinematic_portrait(64 + player) == cell);
            check(all.sound(four, full->characters, player, 3, 0x165) == character_race_sound(index, 0));
            all.bind_hud(0x807e0000 + 32 * player, 0x80310000, four, full->characters, player);
            check(all.hud_lookup(0x807e0000 + 32 * player, 0x80310000, 59) == cell - 16);
        }
        for (unsigned player = 0; player < 4; ++player)
            all.unbind_hud(0x807e0000 + 32 * player);
        const auto sparse = all.checkpoint();
        all = all.stage_checkpoint(sparse, full->characters.size());
        check(all.checkpoint() == sparse);
        // Shared payloads do not multiply guest allocations, but queued tokens keep
        // their original cues and all participants retain their own logical IDs.
        full->characters[0].portrait_identity = "same-face";
        full->characters[1].portrait_identity = "same-face";
        full->characters[0].race_audio_identity = "same-voice";
        full->characters[1].race_audio_identity = "same-voice";
        full->characters[0].selection_audio_identity = "same-select";
        full->characters[1].selection_audio_identity = "same-select";
        CharacterPresentation shared;
        shared.initialize(memory, ctx, calls, full->characters, samples);
        const auto before_shared = allocations;
        shared.prepare(memory, ctx, calls, full->characters, 0, samples[0], true);
        shared.prepare(memory, ctx, calls, full->characters, 1, samples[1], true);
        check(allocations == before_shared + 2);
        const auto first_bank = shared.selection_bank(memory, ctx, calls, full->characters, 0, samples[0]);
        check(first_bank == shared.selection_bank(memory, ctx, calls, full->characters, 1, samples[1]) &&
              allocations == before_shared + 3);
        // Identical control+sample payloads can be shared across selection/race
        // roles too. Voices remain immutable across thousands of roster changes.
        full->characters[2].portrait_identity = "same-face";
        full->characters[2].selection_audio_identity = "same-voice";
        full->characters[2].race_audio_identity = "same-select";
        const auto retained = allocations;
        check(shared.selection_bank(memory, ctx, calls, full->characters, 2, samples[2]) != 0);
        shared.prepare(memory, ctx, calls, full->characters, 2, samples[2], true);
        for (unsigned race = 0; race < 10000; ++race) {
            const unsigned i = race % 3;
            shared.prepare(memory, ctx, calls, full->characters, i, samples[i], true);
            check(shared.selection_bank(memory, ctx, calls, full->characters, i, samples[i]) != 0);
        }
        check(allocations == retained);
        const auto retained_checkpoint = shared.checkpoint();
        shared = shared.stage_checkpoint(retained_checkpoint, full->characters.size());
        check(shared.checkpoint() == retained_checkpoint && allocations == retained);
        std::cout << checks << " custom portrait/race-audio ownership checks passed.\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
