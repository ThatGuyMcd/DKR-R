// JOINTVENTURE for 2 to 8 online racers: the pure rules of
// netplay/jointventure_policy.hpp.
#include "achievements.hpp"
#include "netplay/jointventure_policy.hpp"
#include "netplay/jointventure_drivers.hpp"
#include "netplay/jointventure_taj.hpp"
#include "netplay/jointventure_model_cache.h"
#include "netplay/minigame_seats.hpp"
#include "netplay/session_links/menu_control.hpp"
#include "online_presentation/taj_dialogue.hpp"

#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

using namespace dkr::runtime::netplay::jointventure;

namespace {
void check(bool ok, const char* what) {
    if (!ok) {
        std::fprintf(stderr, "FAILED: %s\n", what);
        std::exit(1);
    }
}

void private_taj_dialogue() {
    using D = dkr::runtime::online_presentation::TajDialogue;
    constexpr auto table = D::base + 0x100U, holder = D::base + 0x40U;
    constexpr auto root = D::base + 0x600U, end = root + 0x200U;
    std::vector<std::uint8_t> ram(0x1000);
    auto write = [&](std::uint32_t addr, std::uint32_t value) {
        std::memcpy(ram.data() + (addr - D::base), &value, sizeof(value));
    };
    const auto text = table + D::window_size + 0x24;
    write(text, table + 0x200);
    write(table + D::window_size + 0x1c, 0x8000);
    D marker;
    marker.remember(ram.data(), table, 1);
    auto draw = [&](int owner, std::uint32_t begin, std::uint32_t after) {
        auto pass = marker;
        write(holder, begin);
        pass.begin(ram.data(), holder, owner);
        write(holder, after);
        pass.finish(ram.data());
        return pass;
    };
    const auto p = draw(1, root + 8, end - 16);
    check(p.hide(0, false, root, end), "P1 does not see P2's menu");
    check(!p.hide(1, false, root, end), "visitor retains the controls");
    check(p.hide(1, true, root, end), "following P2 is not being P2");
    check(!p.hide(0, false, root + 16, end), "no writes before this suffix");
    check(!p.hide(0, false, root, end - 8), "never remove the root terminator");
    check(!draw(-1, root, end - 16).hide(0, false, root, end), "owner lost during this tick");
    check(!draw(0, root, end - 16).hide(0, false, root, end), "visitor changed during this tick");
    check(!draw(1, root + 4, end - 16).hide(0, false, root, end), "unaligned cursor");
    check(!draw(1, end - 16, root).hide(0, false, root, end), "reversed cursor");
    write(table + 2 * D::window_size + 0x1c, 0x8000);
    check(!draw(1, root, end - 16).hide(0, false, root, end), "leave simultaneous boxes intact");
    write(table + 2 * D::window_size + 0x1c, 0);
    write(text, table + 0x300);
    check(!draw(1, root, end - 16).hide(0, false, root, end), "window reused for a message");
    marker = {};
    check(!draw(1, root, end - 16).hide(0, false, root, end), "no stale menu after rewind");
}

void taj_visitors() {
    using V = TajVisit;
    using H = DriverHandoff;
    V::Choice request;
    request.consider(0, false, true, false, 1);
    request.consider(1, true, false, false, 90000);
    check(request.slot == kMaxHumans, "standing on a pad or sounding a distant horn is not a visit");
    request.consider(2, true, false, false, 400);
    request.consider(3, false, false, true, 100);
    request.consider(4, true, false, false, 100);
    check(request.slot == 3 && !request.pad, "closest contact wins, stable on identical distance");
    request.consider(5, true, true, false, 90001);
    request.consider(6, true, true, false, 1);
    check(request.slot == 5 && request.pad, "only one simultaneous pad summon");

    std::vector<uint8_t> bytes(ModelCache::extent);
    auto* ram = bytes.data();
    dkr_eight_set_word(ram, DKR_EIGHT_JV_SCENE, unsigned(Scene::Hub));
    for (unsigned n = 2; n <= kMaxHumans; ++n) {
        H::reset(ram);
        H::Leases leases{};
        for (unsigned i = 0; i < n; ++i)
            leases[i] = (1ULL << 36) + i + 1;
        V::observe(ram, n, 0, 0, 4);
        check(V::badge(ram, n, 0) < 0, "default leases never own a visitor");
        H::commit(ram, n, 0, leases);
        for (unsigned s = 0; s < n; ++s) {
            const auto p = n - 1 - s;
            const auto other = (p + 1) % n;
            V::observe(ram, n, s, p, 10);
            V::observe(ram, n, (s + 1) % n, other, 4);
            check(V::valid(ram, n) && V::slot(ram) == s && V::badge(ram, n, p) == int(p) &&
                      V::badge(ram, n, other) < 0,
                  "the first visitor owns the menu by port after a Trophy reorder");
            for (unsigned mode : {11U, 1U, 2U, 3U, 4U, 5U, 6U}) {
                V::observe(ram, n, s, p, mode);
                check(V::badge(ram, n, p) == int(p), "one label during approach, dialogue and swap");
            }
            for (unsigned choice = 0; choice < 3; ++choice) {
                const auto swap = V::pending(s, 2, choice, true);
                check(V::original(swap) == 2 && V::requested(swap) == choice && V::swap_slot(swap) == s &&
                          V::may_replace(ram, n, swap, p) && !V::may_replace(ram, n, swap, other) &&
                          !V::may_replace(ram, n, V::pending((s + 1) % n, 1, choice, true), p),
                      "car, hovercraft and plane only for the visitor");
            }
            const auto pending = V::pending(s, 1, 2, true);
            dkr_eight_set_word(ram, DKR_EIGHT_JV_TAJ_SWAP, pending);
            check(!V::valid(ram, n), "reject an incomplete timer checkpoint");
            dkr_eight_set_word(ram, DKR_EIGHT_JV_SWITCH, ModelCache::base + 0x1000);
            check(V::valid(ram, n), "pending vehicle and racer survive a checkpoint together");
            H::commit(ram, n, 1U << p, leases);
            check(V::badge(ram, n, p) < 0 && !V::may_replace(ram, n, pending, p),
                  "departure cancels a pending change and label");
            ++leases[p];
            H::commit(ram, n, 0, leases);
            check(!V::may_replace(ram, n, pending, p) && V::badge(ram, n, p) < 0,
                  "a return cannot inherit the old conversation");
            dkr_eight_set_word(ram, DKR_EIGHT_JV_SWITCH, 0);
            dkr_eight_set_word(ram, DKR_EIGHT_JV_TAJ_SWAP, 0);
            V::observe(ram, n, s, p, 20);
            V::observe(ram, n, s, p, 1);
            V::observe(ram, n, s, p, 7);
            check(V::owner(ram, n, p) == int(p) && V::badge(ram, n, p) < 0, "farewell releases the label first");
            V::observe(ram, n, s, p, 0);
            check(V::slot(ram) >= n && V::valid(ram, n), "free for the next visit");
        }
    }
    V::observe(ram, 8, 7, 0, 4);
    dkr_eight_set_word(ram, DKR_EIGHT_JV_TAJ_CONTEXT, 8);
    check(!V::valid(ram, 8), "temporary input redirects cannot escape into checkpoints");
    dkr_eight_set_word(ram, DKR_EIGHT_JV_TAJ_CONTEXT, 0);
    dkr_eight_set_word(ram, DKR_EIGHT_JV_SCENE, unsigned(Scene::Race));
    check(!V::valid(ram, 8) && V::badge(ram, 8, 0) < 0, "visitor must never survive into a race");
}

void driver_handoff() {
    namespace menu = dkr::runtime::netplay::links::menu_control;
    using H = DriverHandoff;
    std::vector<uint8_t> bytes(ModelCache::extent);
    auto* ram = bytes.data();
    H::Leases leases{1, 2, 3, 4, (1ULL << 36) + 7, 41, 5, 6};
    Ports mapping{0, 5, 1, 2, 4, 3, 6, 7};
    H::Field field{};
    for (unsigned i = 0; i < 8; ++i) {
        const auto obj = ModelCache::base + 0x1000 * (i + 1);
        field[i] = {obj, obj + 0x100, int(i), false};
    }
    const auto step = [&](unsigned mask, const H::Leases& incoming) {
        if (!H::accepts(ram, 8, mask, incoming))
            return false;
        if (mask != dkr_eight_word(ram, DKR_EIGHT_JV_DEPARTED) && !H::transfer(ram, 8, mapping, field, mask))
            return false;
        H::commit(ram, 8, mask, incoming);
        return H::valid(ram, 8, mapping);
    };
    H::reset(ram);
    check(step(0, leases), "bind actual initial seat generations");
    check(!step(0xFF, leases) && !step(0x100, leases), "reject empty or out-of-range field");
    check(step(0x30, leases), "retire physical five and six together");
    check(field[4].player == -1 && field[1].player == -1 && field[5].player == 5, "map to actual slots");
    check(H::replacement(ram, field[4]) == 4 && H::replacement(ram, field[1]) == 5, "distinct CPU bindings");
    check(H::generation(ram, 4) == leases[4], "retain full-width generations through departure");
    check(!step(0x20, {}) && !step(0x20, leases), "neither missing nor unchanged lease restores input");
    auto stale = leases;
    stale[4] += 2;
    check(!step(0x20, stale), "skip a generation");
    stale = leases;
    ++stale[5];
    check(!step(0x20, stale), "wrong seat generation");
    ++stale[4];
    check(!step(0, stale), "one agreed cutover at a time");
    auto reclaimed = leases;
    ++reclaimed[4];
    ++field[4].data;
    check(!step(0x20, reclaimed) && H::generation(ram, 4) == leases[4], "stale object binding fails closed");
    --field[4].data;
    std::swap(field[4], field[6]);
    const auto old = field;
    std::array<uint8_t, DKR_EIGHT_BYTES> snapshot{};
    auto* block = ram + (DKR_EIGHT_BLOCK - ModelCache::base);
    std::memcpy(snapshot.data(), block, snapshot.size());
    check(step(0x20, reclaimed) && step(0x20, reclaimed), "one confirmed return is repeatable");
    check(field[6].player == 4 && field[1].player == -1, "only returning player takes control");
    check(H::replacement(ram, field[6]) < 0 && H::replacement(ram, field[1]) == 5, "label only remaining CPU");
    check(!step(0x30, leases), "old generation cannot claim a later seat");
    std::array<uint8_t, DKR_EIGHT_BYTES> recovered{};
    std::memcpy(recovered.data(), block, recovered.size());
    std::memcpy(block, snapshot.data(), snapshot.size());
    field = old;
    check(step(0x20, reclaimed) && std::memcmp(block, recovered.data(), recovered.size()) == 0,
          "rollback and replay reproduce exact cutover");
    for (auto& racer : field)
        racer.finished = racer.player >= 0;
    check(H::waiting(ram, field), "seven finishes cannot skip the replacement");
    field[1].finished = true;
    check(!H::waiting(ram, field), "release after the CPU finishes");
    field[6].finished = false;
    check(H::waiting(ram, field), "seven finishes cannot skip the returning human either");
    field[6].finished = true;
    auto both = reclaimed;
    ++both[5];
    check(!step(0, {}) && !step(0, reclaimed), "zero needs an explicit new lease");
    check(step(0, both) && field[1].player == -1, "return after finish keeps the earned CPU result");
    check(!dkr_eight_word(ram, DKR_EIGHT_JV_DEPARTED) && H::replacement(ram, field[1]) < 0, "last bit clears");

    std::memcpy(block, snapshot.data(), snapshot.size());
    field = old;
    H::begin_scene(ram);
    mapping = identity_ports();
    for (unsigned i = 0; i < 8; ++i)
        field[i] = {field[i].object + 0x400, field[i].data + 0x400, int(i), false};
    check(H::transfer(ram, 8, mapping, field, 0x30), "rebind after a new grid");
    check(field[1].player == 1 && field[4].player == -1 && field[5].player == -1, "new grid uses new order");
    check(step(0x20, reclaimed) && step(0, both) && field[4].player == 4 && field[5].player == 5,
          "last CPU returns to live control");
    check(step(0x20, both), "same player can disconnect again");
    check(!step(0, reclaimed), "stale handback cannot reclaim again");
    H::reset(ram);
    check(!H::generation(ram, 4) && !H::driver(ram, 5).slot, "clear all bindings on session reset");
    field[0].player = -1;
    check(!H::waiting(ram, field) && H::replacement(ram, field[0]) < 0, "normal AI never owns a retired lease");
    {
        menu::PickerScope actual(0, 0x20, leases, true);
        check(menu::adventure_leases == leases && menu::seat_leases == H::Leases{}, "Adventure context");
        {
            menu::PickerScope picker(1, 0x20, leases);
            check(menu::adventure_leases == H::Leases{} && !menu::departed_drivers, "no leak to official picker");
        }
        check(menu::adventure_leases == leases && menu::departed_drivers == 0x20, "restore nested scope");
    }
    check(menu::adventure_leases == H::Leases{} && !menu::departed_drivers, "no leak to another session");
}

void model_cache() {
    std::vector<uint8_t> ram(ModelCache::extent);
    constexpr ModelCache cache{ModelCache::base + 4, ModelCache::base + 8};
    const auto put = [&](unsigned address, uint32_t value) {
        memcpy(ram.data() + (address - ModelCache::base), &value, 4);
    };
    constexpr auto original = ModelCache::base + 32;
    put(cache.table, original);
    put(cache.count, 69);
    put(original, 27);
    put(original + 8, UINT32_MAX);
    put(original + 68 * 8 + 4, 42);
    dkr_eight_set_word(ram.data(), DKR_EIGHT_RUMBLE, 73);
    check(!cache.install(ram) && cache.valid(ram, false), "no change outside Adventure");
    dkr_eight_set_word(ram.data(), DKR_EIGHT_JV, 1);
    put(cache.count, 70);
    check(!cache.install(ram), "reject exhausted source");
    put(cache.count, 69);
    check(!cache.install(std::span(ram).first(ram.size() - 1)), "reject short checkpoint");
    check(cache.install(ram) && cache.valid(ram, true) && !cache.install(ram), "one cold cache admission");
    check(memcmp(ram.data() + (original - ModelCache::base), ram.data() + (DKR_JV_MODEL_TABLE - ModelCache::base),
                 69 * 8) == 0, "preserve sparse model indices and pointers");
    put(cache.count, 70);
    check(cache.valid(ram, true) && !cache.valid(ram, false), "Taj replacement fits with original still alive");
    put(cache.count, 100);
    check(!cache.valid(ram, true), "strict post-increment limit");
    put(cache.count, 99);
    check(cache.valid(ram, true) && dkr_eight_word(ram.data(), DKR_EIGHT_RUMBLE) == 73, "last valid count");
    put(cache.table, original);
    check(!cache.valid(ram, true), "reject cache relocation on restore");
}

void scenes() {
    const Ports roster{2, 0, 1, 3, 4, 5, 6, 7};
    const Order place{0, 2, 1, 3, 4, 5, 6, 7};
    check(active_first(place, roster, 3, 4) == Order{2, 1, 0, 3, 4, 5, 6, 7},
          "vacant winner cannot lead the next scene");
    check(hub_slot(0, roster, 3, 4) == 1 && hub_slot(1, roster, 3, 4) == 0 && hub_slot(2, roster, 3, 4) == 2,
          "hub delegates only if the lead has departed");
    check(hub_slot(0, roster, 8, 0x7f) == 7 && hub_slot(7, roster, 8, 0x7f) == 0, "banked port can inherit a hub");
    check(active_first(place, roster, 8, 1)[7] == 1, "empty port takes the computer boss position");
    check(active_first(place, roster, 8, 0) == place && hub_slot(0, roster, 8, 1) == 0, "live winner stays in control");
    for (unsigned n = 2; n <= 8; ++n) {
        check(key_candidate(int(n - 1), n, 2499.F), "last human may collect a key");
        check(!key_candidate(-1, n, 0) && !key_candidate(int(n), n, 0) && !key_candidate(0, n, 2500.F),
              "computer, inactive and distant contacts are excluded");
        check(can_switch(n, n, 2, true, false) && !can_switch(n, n, 3, true, false) &&
                  !can_switch(n, n, 0, false, false) && !can_switch(n, n, 0, true, true) &&
                  !can_switch(n, 0, 1, true, false),
              "only the current visitor can initiate a single vehicle switch");
        for (unsigned i = 0; i < n; ++i)
            check(replace_lead(i + 1, n, 42) == (i + 1 == n ? 42 : i + 1), "preserve order across a switch");
    }
    check(!boss_driven_by_human(9), "invalid rosters cannot assign a human boss");
    check(scene(5) == Scene::Hub, "hub");
    check(scene(0) == Scene::Race, "race");
    check(scene(8) == Scene::Boss, "boss");
    check(scene(0x40) == Scene::Challenge && scene(0x41) == Scene::Challenge && scene(0x42) == Scene::Challenge,
          "challenges");
    check(scene(6) == Scene::None && scene(7) == Scene::None && scene(-1) == Scene::None, "cutscenes stay retail");
}

void racer_counts() {
    for (unsigned n = 2; n <= 8; ++n) {
        const auto hub = counts(Scene::Hub, n);
        check(hub.humans == n && hub.racers == n, "everyone drives in the hub");
        const auto race = counts(Scene::Race, n);
        check(race.humans == n && race.racers == 8, "races always have 8 racers");
        const auto challenge = counts(Scene::Challenge, n);
        check(challenge.racers == 4 && challenge.humans == (n < 4 ? n : 4U), "challenges seat four");
        const auto boss = counts(Scene::Boss, n);
        check(boss.humans == n, "everyone races the boss");
        check(boss.racers == (n == 8 ? 8U : n + 1U), "the computer boss needs a ninth slot only with 8 humans");
        check(race.viewports == (n < 4 ? n - 1 : 3U), "canonical viewports follow the retail player slots");
    }
    check(counts(Scene::Race, 1).racers == 0 && counts(Scene::Race, 9).racers == 0, "invalid humans");
    check(counts(Scene::None, 4).racers == 0, "no counts outside JOINTVENTURE levels");
    check(init_players(2) == 1 && init_players(3) == 2 && init_players(8) == 3, "init_track players");
}

void bosses() {
    check(boss_racer(2) == 2 && boss_racer(7) == 7 && boss_racer(8) == 7, "boss racer is the last spawn");
    check(!boss_driven_by_human(7) && boss_driven_by_human(8), "only 8 humans hand the boss to a human");
    check(!boss_player_vehicle(0, 4), "spawn 0 already gets the player vehicle");
    check(boss_player_vehicle(1, 4) && boss_player_vehicle(3, 4) && !boss_player_vehicle(4, 4),
          "humans before the boss get the player vehicle");
    check(boss_player_vehicle(6, 8) && !boss_player_vehicle(7, 8), "with 8, slot 8 drives the boss vehicle");

    std::array<BossRacer, 8> r{};
    r[0] = {0, false, true, 3};
    r[1] = {1, false, true, 2};
    r[2] = {-1, true, true, 1}; // Computer boss won.
    check(best_challenger(r, 3) == 1, "best human is the challenger");
    r[2].place = 3;
    r[0].place = 1;
    check(best_challenger(r, 3) == 0, "a human ahead of the boss");
    r[1] = {7, true, true, 1}; // A human driving the boss is not a challenger.
    check(best_challenger(r, 3) == 0, "the human boss is not a challenger");
    r[0].finished = false;
    check(best_challenger(r, 3) == -1, "nobody finished yet");
}

void entries() {
    check(encode_entry_player(4, 4, 5) == 8, "slot 4 is carried as 8");
    check(encode_entry_player(4, 6, 5) == 4, "computer racers stay 4");
    check(encode_entry_player(4, 4, 4) == 4, "four humans have no slot 4");
    check(encode_entry_player(2, 2, 5) == 2, "other slots unchanged");
    check(decode_entry_player(8, 5) == 4, "8 decodes to slot 4");
    check(decode_entry_player(4, 8) == -1, "4 is a computer racer");
    check(decode_entry_player(7, 8) == 7 && decode_entry_player(7, 6) == -1, "slots above the humans are computers");
    check(decode_entry_player(0, 2) == 0 && decode_entry_player(3, 3) == -1, "retail slots");
}

void ports() {
    auto p = identity_ports();
    check(valid_ports(p, 2) && valid_ports(p, 8), "identity is valid");
    p[0] = 1;
    p[1] = 0;
    check(valid_ports(p, 2), "swapped lead");
    check(slot_of_port(p, 2, 0) == 1 && slot_of_port(p, 2, 1) == 0 && slot_of_port(p, 2, 5) == -1, "slot of port");
    p[1] = 1;
    check(!valid_ports(p, 2), "duplicate port");
    p = identity_ports();
    p[6] = 0;
    check(!valid_ports(p, 4), "slots above the humans keep their own index");

    // Five humans: places 3, 0, 4, 1, 2 -> order slot 1, 3, 4, 0, 2.
    std::array<std::int8_t, 8> places{3, 0, 4, 1, 2, 5, 6, 7};
    const auto order = order_by_place(places, 5);
    check(order[0] == 1 && order[1] == 3 && order[2] == 4 && order[3] == 0 && order[4] == 2, "order by place");
    check(order[5] == 5 && order[7] == 7, "computer slots stay");
    const auto moved = reorder_ports(identity_ports(), order, 5);
    check(valid_ports(moved, 5) && moved[0] == 1 && moved[4] == 2, "ports follow their racers");
    check(seat_ports(moved, 5) == ((1U << 1) | (1U << 3) | (1U << 4) | (1U << 0)), "lead and best placed are seated");
    check(seat_ports(identity_ports(), 3) == 0x7, "three humans all play");

    // Ties and unplaced racers keep their order; two players reduce to retail's swap.
    std::array<std::int8_t, 8> two{1, 0, -1, -1, -1, -1, -1, -1};
    const auto swap = order_by_place(two, 2);
    check(swap[0] == 1 && swap[1] == 0, "two players swap like retail");
    std::array<std::int8_t, 8> same{0, 1, 2, 3, 4, 5, 6, 7};
    check(is_identity(order_by_place(same, 8), 8), "no change keeps the order");
    std::array<std::int8_t, 8> unplaced{-1, 2, -1, 0, 4, 5, 6, 7};
    const auto u = order_by_place(unplaced, 4);
    check(u[0] == 3 && u[1] == 1 && u[2] == 0 && u[3] == 2, "unplaced humans sort last, stable");
}

void achievement_owners() {
    dkr::runtime::achievements::Sample s;
    s.racers[0].address = 101;
    s.racers[0].player = 0;
    s.racers[7].address = 202;
    s.racers[7].player = 7;
    const unsigned ports[] = {7, 1, 2, 3, 4, 5, 6, 0};
    s.assign_ports([&](unsigned slot) { return ports[slot]; });
    check(s.racers[7].address == 101 && s.racers[7].player == 7, "the new lead credits controller eight");
    check(s.racers[0].address == 202 && s.racers[0].player == 0, "controller one keeps its own racer");
    s.seats = 0x8e;
    check(s.participating(7) && !s.participating(0) && !s.participating(8), "only seated drivers earn");
}

void challenge_award() {
    std::array<ChallengeRacer, 4> r{{{0, 3}, {1, 2}, {2, 1}, {3, 4}}};
    check(human_won(r, 4), "a third human winning still wins the challenge");
    r[2].player = -1;
    check(!human_won(r, 4), "a computer racer winning does not");
    check(!human_won(r, 2), "count limits the racers");
}

void grid() {
    const Point first{100, 50, -200, 0};
    check(grid_point(first, 0).x == 100, "racer 0 keeps the authored point");
    const auto a = grid_point(first, 1), b = grid_point(first, 2), c = grid_point(first, 3);
    check(a.y == 50 && a.angle == 0, "same height and heading");
    check(a.z == b.z && a.x != b.x, "racers 1 and 2 share a row");
    check(c.z > a.z, "the next row is further back");
    const Point turned{0, 0, 0, 0x4000};
    const auto t = grid_point(turned, 2);
    check(t.x > 40 && std::abs(t.z) < 40, "the grid turns with the heading");
    const auto h = grid_point(first, 3, true);
    check(h.z < first.z && grid_point(first, 0, true).z == first.z, "a hub's grid goes ahead of the point");
    const Point origin{};
    check(nearby_hub_start(origin, {48, 5, 50}, 2, 1), "preserve a nearby authored start");
    check(!nearby_hub_start(origin, {48, 5, 50}, 2, 2) && !nearby_hub_start(origin, origin, 2, 1) &&
              !nearby_hub_start(origin, {480, 0, 500}, 2, 1) && !nearby_hub_start(origin, {52, 99, 42}, 2, 1),
          "ignore absent, overlapping and distant points");
}

void lobby_and_menus() {
    check(lobby_allows(2, true, false), "two players keep every engine");
    check(!lobby_allows(3, true, false), "three need Experimental Rollback");
    check(lobby_allows(8, true, true) && !lobby_allows(9, true, true), "up to eight");
    check(lobby_allows(5, false, false), "other lobbies are not this rule's");
    check(session_magic_codes(0, true) == (1U << 24) && session_magic_codes(1U << 3, true) == ((1U << 3) | (1U << 24)),
          "an Adventure lobby adds JOINTVENTURE to the lobby's codes");
    check(session_magic_codes(0, false) == 0 && session_magic_codes(1U << 3, false) == (1U << 3),
          "a Tracks lobby keeps exactly its own codes");
    check(session_magic_codes(1U << 24, false) == (1U << 24), "a lobby that chose the code keeps it");
    check(active_player_count(Scene::Race, 6) == 6 && active_player_count(Scene::Challenge, 6) == 4, "pause buttons");
    check(active_player_count(Scene::Hub, 6) == 0, "hubs keep retail");
    check(game_select_exit(31, 2, 2) == GameSelectExit::Tracks &&
              game_select_exit(31, 0, 2) == GameSelectExit::Adventure,
          "game select choice");
    check(game_select_exit(-31, 0, 2) == GameSelectExit::Back && game_select_exit(5, 0, 2) == GameSelectExit::Stay,
          "game select back");
    check(pretend_two_players(3, 31, 0) && !pretend_two_players(2, 31, 0) && !pretend_two_players(4, 31, 1),
          "only forwards from the title flow");
    check(initial_place(0) == 7 && initial_place(7) == 0, "humans start at the back");
    check(keep_multiplayer_object(Scene::Hub) && keep_multiplayer_object(Scene::Boss),
          "hubs and bosses keep every one-player object, scenery included");
    check(!keep_multiplayer_object(Scene::Race) && !keep_multiplayer_object(Scene::Challenge), "races follow retail");
    check(hide_in_canonical_render(Scene::Hub, 2, 0x40) && hide_in_canonical_render(Scene::Hub, 0, 0x41),
          "the canonical render leaves out the scenery retail prunes");
    check(!hide_in_canonical_render(Scene::Hub, 2, 0) && !hide_in_canonical_render(Scene::Hub, 30, 0x40),
          "scenery retail keeps and actors stay in the canonical render");
    check(!hide_in_canonical_render(Scene::Race, 2, 0x40), "races keep retail's render");
    check(cutscene_view_slot(0) == 0 && cutscene_view_slot(3) == 3 && cutscene_view_slot(4) == 0 &&
              cutscene_view_slot(7) == 0,
          "cutscenes: own viewport's camera, the lead's for racers 5 to 8");
}
void spectators() {
    namespace mg = dkr::runtime::netplay::minigames;
    struct Session {
        unsigned owner, players;
        std::array<unsigned, 8> names{10, 11, 12, 13, 14, 15, 16, 17};
    };
    const mg::CameraPorts order{7, 2, 6, 5, 1, 0, 3, 4};
    Session mine{7, 4};
    check(mg::arrange_camera(mine, order, false) == 7 && mine.owner == 0 && mine.names[0] == 17,
          "a high port leading a challenge keeps its physical camera and first viewport");
    Session watch{2, 4};
    check(mg::arrange_camera(watch, order, true) == 6 && watch.owner == 2 && watch.names[2] == 16,
          "the third spectator camera follows the third seated racer");
    Session race{0, 8};
    check(mg::arrange_camera(race, order, false) == 0 && race.owner == 5 && race.names[5] == 10,
          "a reordered racer keeps their own name and camera");
    Session ordinary{3, 4};
    check(mg::arrange_camera(ordinary, mg::kDefaultPorts, false) == 3 && ordinary.owner == 3,
          "ordinary split screen keeps its original assignment");
    // Five humans, lead and best placed on ports 1, 3, 4, 0: port 2 watches.
    const std::uint8_t seats = (1U << 1) | (1U << 3) | (1U << 4) | (1U << 0);
    check(mg::view(false, 0x40, 2, 5, seats).watching, "an unseated retail port watches");
    check(!mg::view(false, 0x40, 4, 5, seats).watching, "a seated port 5 plays");
    check(mg::view(false, 0x40, 4, 5, 0).watching, "without seats retail ports 1 to 4 play");
    check(!mg::view(false, 0, 2, 5, seats).running, "races seat everyone");
}
} // namespace

int main() {
    private_taj_dialogue();
    taj_visitors();
    driver_handoff();
    model_cache();
    scenes();
    racer_counts();
    bosses();
    entries();
    ports();
    achievement_owners();
    challenge_award();
    grid();
    lobby_and_menus();
    spectators();
    std::puts("jointventure policy: all checks passed");
    return 0;
}
