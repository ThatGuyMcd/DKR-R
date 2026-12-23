// JOINTVENTURE for 2 to 8 online racers: the pure rules of
// netplay/jointventure_policy.hpp.
#include "achievements.hpp"
#include "netplay/jointventure_policy.hpp"
#include "netplay/minigame_seats.hpp"

#include <cassert>
#include <cstdio>
#include <cstdlib>

using namespace dkr::runtime::netplay::jointventure;

namespace {
void check(bool ok, const char* what) {
    if (!ok) {
        std::fprintf(stderr, "FAILED: %s\n", what);
        std::exit(1);
    }
}

void scenes() {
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
