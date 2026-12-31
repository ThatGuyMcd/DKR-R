#pragma once
// JOINTVENTURE (magic code 24, retail two-player Adventure) online for 2 to 8
// racers. Pure decisions only: tests/replay_probe/probe_jointventure.cpp applies
// them to the owned guest through the hooks in guest-hooks/hooks.toml
// ("owned-jv-*"), with every piece of state in the checkpointed eight-racer
// block (netplay/eight_racer_block.h, DKR_EIGHT_JV_*), so it rolls back with
// the world.
//
// Rules (decided with the project owner, 2026-12-21):
// - Everyone drives in the hubs; only the lead (Settings.racers slot 0) opens
//   doors and starts races, challenges and bosses.
// - Adventure races always have 8 racers: the humans plus computer racers.
// - Challenges (battle, bananas, eggs) have 4 seats: the lead and the best
//   placed play, the others watch that one.
// - Bosses: everyone races. With 8 humans there is no room for the computer
//   boss, so the last placed human drives the boss vehicle.
// - The boss is beaten when any human who is not driving it finishes ahead of it.
// - After an event the humans are reordered by their places: the best placed
//   becomes the lead. Retail's two-player swap is the N = 2 case of this.
// - Online only, through the owned rollback engine. Same-PC play is unchanged.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace dkr::runtime::netplay::jointventure {

inline constexpr unsigned kMagicCodeBit = 24;
inline constexpr unsigned kMaxHumans = 8;
inline constexpr unsigned kRetailPlayers = 4;
inline constexpr unsigned kSeats = 4;
inline constexpr unsigned kRaceRacers = 8;
inline constexpr unsigned kChallengeRacers = 4;
inline constexpr unsigned kBossRacersRetail = 2;

// LevelHeader.race_type.
inline constexpr int kRaceDefault = 0;
inline constexpr int kRaceHub = 5;
inline constexpr int kRaceCutscene1 = 6;
inline constexpr int kRaceCutscene2 = 7;
inline constexpr int kRaceBoss = 8;
inline constexpr int kChallengeMask = 0x40;

enum class Scene : std::uint8_t { None = 0, Hub = 1, Race = 2, Challenge = 3, Boss = 4 };

constexpr Scene scene(int race_type) {
    if (race_type == kRaceHub)
        return Scene::Hub;
    if (race_type == kRaceDefault)
        return Scene::Race;
    if (race_type == kRaceBoss)
        return Scene::Boss;
    if (race_type >= 0 && race_type < 0x80 && (race_type & kChallengeMask))
        return Scene::Challenge;
    return Scene::None; // Cutscenes, menus and anything unknown stay retail.
}

constexpr bool valid_humans(unsigned humans) {
    return humans >= 2 && humans <= kMaxHumans;
}

// Viewports of the canonical (simulated) picture: one per retail player slot,
// so 2, 3 or 4. Every peer then draws its own racer full screen on top
// (online_presentation/local_pass.hpp); racers 5 to 8 have no canonical view.
constexpr unsigned canonical_players(unsigned humans) {
    return humans < kRetailPlayers ? humans : kRetailPlayers;
}

// What track_setup_racers must set up for a JOINTVENTURE level.
struct Counts {
    unsigned humans = 0;    // numPlayers: Settings.racers slots 0..humans-1 are human
    unsigned racers = 0;    // gNumRacers
    unsigned viewports = 0; // gScenePlayerViewports (VIEWPORT_LAYOUT_n: players - 1)
};
constexpr Counts counts(Scene s, unsigned humans) {
    if (!valid_humans(humans))
        return {};
    const unsigned layout = canonical_players(humans) - 1;
    switch (s) {
    case Scene::Hub:
        return {humans, humans, layout};
    case Scene::Race:
        return {humans, kRaceRacers, layout};
    case Scene::Challenge: {
        const unsigned seats = humans < kSeats ? humans : kSeats;
        return {seats, kChallengeRacers, seats - 1};
    }
    case Scene::Boss:
        return {humans, humans >= kRaceRacers ? kRaceRacers : humans + 1, layout};
    case Scene::None:
        break;
    }
    return {};
}

// init_track's numberOfPlayers (0 = one player). Retail turns wave water off
// from three viewports up; this keeps that rule for 3 or more humans.
constexpr unsigned init_players(unsigned humans) {
    return canonical_players(humans) - 1;
}
// NO_MULTIPLAYER objects of a hub or boss arena (track_setup_racers prunes them
// from two players up). They all stay, as with one player: Taj, T.T., balloons,
// keys and doors, and the decorative scenery (trees, plants) with its collision.
constexpr bool keep_multiplayer_object(Scene s) {
    return s == Scene::Hub || s == Scene::Boss;
}
// The canonical (simulated) picture of a JOINTVENTURE level is never shown:
// every peer presents its own racer full screen from the local pass, which
// draws into the other frame's heaps. The canonical render of a hub or boss
// arena still draws up to four viewports of up to eight racers into retail's
// display list, and with the one-player scenery that overflows it (Timber's
// Island: 11168 of 11000 commands). So the canonical render leaves out exactly
// the decorative objects retail itself prunes in multiplayer (NO_MULTIPLAYER,
// behaviour 0 or BHV_SCENERY), while the own view draws them. Growing the list
// instead leaves custom characters short of pool memory.
inline constexpr int kBehaviourScenery = 2;
inline constexpr unsigned kHeaderNoMultiplayer = 0x40; // ObjectHeader.flags OBJECT_HEADER_NO_MULTIPLATER
constexpr bool hide_in_canonical_render(Scene s, int behaviour, unsigned header_flags) {
    return keep_multiplayer_object(s) && (header_flags & kHeaderNoMultiplayer) != 0 &&
           (behaviour == 0 || behaviour == kBehaviourScenery);
}

// Own view during an in-level cutscene (a boss's intro and its win or lose
// scene, Taj appearing): retail shows the cutscene camera in every canonical
// viewport. A peer whose racer has a canonical viewport (slots 0 to 3) shows
// that viewport's cutscene camera full screen; racers 5 to 8 have none and show
// the lead's.
constexpr unsigned cutscene_view_slot(unsigned slot) {
    return slot < kRetailPlayers ? slot : 0U;
}

// The boss racer's spawn index (and racer slot) in a boss level: the last one.
// With 8 humans it is a human, the last placed; otherwise the computer boss.
constexpr unsigned boss_racer(unsigned humans) {
    return counts(Scene::Boss, humans).racers - 1;
}
constexpr bool boss_driven_by_human(unsigned humans) {
    return humans == kRaceRacers;
}
constexpr bool key_candidate(int player, unsigned humans, float distance_squared) {
    return valid_humans(humans) && player >= 0 && unsigned(player) < humans && distance_squared >= 0 &&
           distance_squared < 50.F * 50.F;
}
constexpr bool can_switch(unsigned humans, unsigned racers, unsigned vehicle, bool visitor, bool busy) {
    return valid_humans(humans) && racers == humans && vehicle <= 2 && visitor && !busy;
}
constexpr std::uint32_t replace_lead(std::uint32_t object, std::uint32_t old_lead, std::uint32_t replacement) {
    return object == old_lead ? replacement : object;
}
// Retail gives spawn 0 the player vehicle and every later spawn the boss
// vehicle. Humans 1 .. boss_racer-1 must get the player vehicle as well.
constexpr bool boss_player_vehicle(unsigned spawn, unsigned humans) {
    return valid_humans(humans) && spawn >= 1 && spawn < boss_racer(humans);
}

// track_setup_racers writes LevelObjectEntry_Racer.playerIndex as the slot for
// humans and 4 for computer racers, so a human in slot 4 would read as a
// computer racer (and is skipped in a hub). Carry slot 4 as 8 in the entry;
// obj_init_racer's hook turns it back.
inline constexpr std::int16_t kEntryComputer = 4;
inline constexpr std::int16_t kEntrySlotFour = 8;
constexpr std::int16_t encode_entry_player(std::int16_t stored, unsigned slot, unsigned humans) {
    return stored == kEntryComputer && slot == 4 && slot < humans ? kEntrySlotFour : stored;
}
// The racer's playerIndex for an entry value: its slot, or -1 for a computer racer.
constexpr int decode_entry_player(std::int16_t entry, unsigned humans) {
    if (entry == kEntrySlotFour)
        return humans > 4 ? 4 : -1;
    if (entry >= 0 && entry < static_cast<std::int16_t>(kRetailPlayers))
        return entry < static_cast<std::int16_t>(humans) ? entry : -1;
    if (entry > 4 && entry < static_cast<std::int16_t>(kMaxHumans))
        return entry < static_cast<std::int16_t>(humans) ? entry : -1;
    return -1;
}

// slot -> port. A valid table is a permutation of the humans' ports.
using Ports = std::array<std::int8_t, kMaxHumans>;
constexpr Ports identity_ports() {
    return {0, 1, 2, 3, 4, 5, 6, 7};
}
constexpr bool valid_ports(const Ports& ports, unsigned humans) {
    if (!valid_humans(humans))
        return false;
    unsigned seen = 0;
    for (unsigned slot = 0; slot < kMaxHumans; ++slot) {
        const int port = ports[slot];
        if (slot >= humans) {
            if (port != static_cast<int>(slot))
                return false;
            continue;
        }
        if (port < 0 || port >= static_cast<int>(humans) || (seen & (1U << port)))
            return false;
        seen |= 1U << port;
    }
    return seen == (1U << humans) - 1U;
}
constexpr int slot_of_port(const Ports& ports, unsigned humans, unsigned port) {
    for (unsigned slot = 0; slot < humans && slot < kMaxHumans; ++slot)
        if (ports[slot] == static_cast<int>(port))
            return static_cast<int>(slot);
    return -1;
}
// Ports of the seated players of a challenge (slots 0..3).
constexpr std::uint8_t seat_ports(const Ports& ports, unsigned humans) {
    std::uint8_t mask = 0;
    for (unsigned slot = 0; slot < humans && slot < kSeats; ++slot)
        if (ports[slot] >= 0 && ports[slot] < static_cast<int>(kMaxHumans))
            mask = static_cast<std::uint8_t>(mask | (1U << ports[slot]));
    return mask;
}

// The new slot order after an event: humans sorted by their place
// (Settings.racers[].starting_position, which retail sets from the finish),
// ties and unplaced racers keeping their current order. order[new] = old slot.
using Order = std::array<std::uint8_t, kMaxHumans>;
constexpr Order order_by_place(const std::array<std::int8_t, kMaxHumans>& places, unsigned humans) {
    Order order{0, 1, 2, 3, 4, 5, 6, 7};
    if (!valid_humans(humans))
        return order;
    // Insertion sort, stable; unplaced (negative) places sort last.
    auto key = [&](std::uint8_t slot) { return places[slot] < 0 ? 127 : static_cast<int>(places[slot]); };
    for (unsigned i = 1; i < humans; ++i) {
        const std::uint8_t value = order[i];
        unsigned j = i;
        while (j > 0 && key(order[j - 1]) > key(value)) {
            order[j] = order[j - 1];
            --j;
        }
        order[j] = value;
    }
    return order;
}
// An agreed vacancy is a physical port. Keep the whole Settings row with
// that port while giving active players priority over the vacant seats.
constexpr Order active_first(Order order, const Ports& mapping, unsigned n, unsigned vacant) {
    if (!vacant || !valid_ports(mapping, n))
        return order;
    Order sorted = order;
    unsigned at = 0;
    for (unsigned retired = 0; retired < 2; ++retired)
        for (unsigned i = 0; i < n; ++i) {
            if (order[i] >= n)
                return order;
            if (((vacant >> mapping[order[i]]) & 1U) == retired)
                sorted[at++] = order[i];
        }
    return sorted;
}
// While the hub is already loaded, lend the lead's input and camera to
// the first remaining player. Never write borrowed ownership to the save.
constexpr unsigned hub_slot(unsigned slot, const Ports& mapping, unsigned n, unsigned vacant) {
    if (!vacant || slot >= n || !valid_ports(mapping, n) || !(vacant & (1U << mapping[0])))
        return slot;
    for (unsigned s = 1; s < n; ++s)
        if (!(vacant & (1U << mapping[s])))
            return !slot ? s : slot == s ? 0U : slot;
    return slot;
}
constexpr bool is_identity(const Order& order, unsigned humans) {
    for (unsigned i = 0; i < humans && i < kMaxHumans; ++i)
        if (order[i] != i)
            return false;
    return true;
}
constexpr Ports reorder_ports(const Ports& ports, const Order& order, unsigned humans) {
    Ports out = ports;
    for (unsigned i = 0; i < humans && i < kMaxHumans; ++i)
        out[i] = ports[order[i]];
    return out;
}

// Challenge award: retail only looks at racers 0 and 1 (its two players). Any
// human racer that finished first wins it.
struct ChallengeRacer {
    std::int16_t player = -1; // playerIndex, -1 for a computer racer
    std::int16_t place = 0;   // finishPosition
};
constexpr bool human_won(const std::array<ChallengeRacer, kChallengeRacers>& racers, unsigned count) {
    for (unsigned i = 0; i < count && i < kChallengeRacers; ++i)
        if (racers[i].player >= 0 && racers[i].place == 1)
            return true;
    return false;
}

// Boss result: the human (not driving the boss) with the best place. Retail
// decides from player 1's place; give it this human instead, so the boss is
// beaten exactly when a human finished ahead of the boss.
struct BossRacer {
    std::int16_t player = -1; // playerIndex, -1 for a computer racer
    bool boss = false;        // drives a boss vehicle
    bool finished = false;
    std::int16_t place = 0; // finishPosition, valid when finished
};
constexpr int best_challenger(const std::array<BossRacer, kRaceRacers>& racers, unsigned count) {
    int best = -1;
    for (unsigned i = 0; i < count && i < kRaceRacers; ++i) {
        const auto& r = racers[i];
        if (r.player < 0 || r.boss || !r.finished || r.place < 1)
            continue;
        if (best < 0 || r.place < racers[static_cast<unsigned>(best)].place)
            best = static_cast<int>(i);
    }
    return best;
}

// Where a racer with no authored start point begins: a two-wide grid behind
// the level's first point, or ahead of it. DKR moves a racer forward along
// -(sin, cos) of its yaw (racer.c applies throttle against ox1/oz1), so
// "behind" is +(sin, cos). A boss arena's grid goes behind its start line. A
// hub's goes ahead: a hub entrance is a door or tunnel the racers drive out of,
// so behind the point is the door itself and the wall around it, where a racer
// would stick and its camera would show the void beyond the walls.
struct Point {
    std::int32_t x = 0, y = 0, z = 0;
    std::int16_t angle = 0;
};
inline constexpr float kGridSide = 28.0F, kGridBack = 48.0F;
constexpr bool nearby_hub_start(Point first, Point point, unsigned mask, unsigned slot) {
    if (!slot || slot >= kMaxHumans || !(mask & (1U << slot)))
        return false;
    const auto dx = std::int64_t(point.x) - first.x, dz = std::int64_t(point.z) - first.z;
    const auto dy = std::int64_t(point.y) - first.y;
    return dy >= -48 && dy <= 48 && dx >= -192 && dx <= 192 && dz >= -192 && dz <= 192 &&
           dx * dx + dz * dz >= 32 * 32 && dx * dx + dz * dz <= 192 * 192;
}
inline Point grid_point(const Point& first, unsigned racer, bool ahead = false) {
    if (racer == 0)
        return first;
    const unsigned row = (racer + 1) / 2;
    const float side = (racer % 2) ? -kGridSide : kGridSide;
    const float back = (ahead ? -kGridBack : kGridBack) * static_cast<float>(row);
    constexpr float kTurn = 6.283185307179586F / 65536.0F;
    const float yaw = static_cast<float>(static_cast<std::uint16_t>(first.angle)) * kTurn;
    const float s = std::sin(yaw), c = std::cos(yaw);
    Point p = first;
    p.x = first.x + static_cast<std::int32_t>(std::lround(s * back + c * side));
    p.z = first.z + static_cast<std::int32_t>(std::lround(c * back - s * side));
    return p;
}

// Online, the group plays Adventure when the host creates the lobby with the
// "Adventure" rule (Rules::adventure, Experimental Rollback only): nobody needs
// the magic code. Every peer then adds the code to the lobby's frozen magic
// codes when it builds the world, so it is the same on all of them, and after
// character select Game Select offers Adventure. Without the rule the frozen
// codes are the lobby's own, exactly as on builds without this change: a Tracks
// lobby goes from character select straight to track select. A lobby whose
// codes already hold JOINTVENTURE behaves as in retail. Same-PC play and the
// other engines still need the player to enable the code.
constexpr std::uint32_t session_magic_codes(std::uint32_t lobby_codes, bool adventure) {
    return adventure ? lobby_codes | (1U << kMagicCodeBit) : lobby_codes;
}

// Lobby admission: more than two racers need the owned rollback engine
// (Experimental Rollback); two keep every engine retail allows.
constexpr bool lobby_allows(unsigned players, bool jointventure, bool experimental_rollback) {
    return !jointventure || players <= 2 || (players <= kMaxHumans && experimental_rollback);
}

// get_active_player_count: retail answers 2 in two-player Adventure races and
// challenges (only the pause buttons read it). Everyone may pause a race; the
// seated players a challenge.
constexpr unsigned active_player_count(Scene s, unsigned humans) {
    if (s == Scene::Race)
        return humans;
    if (s == Scene::Challenge)
        return counts(Scene::Challenge, humans).humans;
    return 0; // Keep retail.
}

// Menus: retail offers Adventure after character select only to one or two
// players. From three on, character select pretends two for the Game Select
// decision; Tracks or Back give the real count back.
enum class GameSelectExit : std::uint8_t { Adventure, Tracks, Back, Stay };
constexpr GameSelectExit game_select_exit(std::int32_t menu_delay, std::int32_t cursor, std::int32_t stage) {
    if (menu_delay > 30)
        return cursor == stage ? GameSelectExit::Tracks : GameSelectExit::Adventure;
    if (menu_delay < -30)
        return GameSelectExit::Back;
    return GameSelectExit::Stay;
}
constexpr bool pretend_two_players(unsigned real_players, std::int32_t menu_delay, std::int32_t entered_from) {
    return real_players > 2 && menu_delay > 0 && entered_from == 0;
}

// Initial grid of a new Adventure: humans at the back, as retail places its
// one player (7 - i) and two players of six racers (5 - i).
constexpr std::int8_t initial_place(unsigned slot) {
    return static_cast<std::int8_t>(kRaceRacers - 1U - (slot % kRaceRacers));
}

} // namespace dkr::runtime::netplay::jointventure
