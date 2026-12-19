#pragma once
// Minigames (battle, bananas, eggs; retail and Track Lab arenas) have four
// players: the maps have four start points, four nests and four chests. With 5
// to 8 racers in the lobby everyone stays a racer, and those without a seat
// watch that minigame through the ordinary spectator view. Their machines keep
// simulating, so every peer holds the same state; their controllers do not
// reach the game.
#include <cstdint>

namespace dkr::runtime::netplay::minigames {

inline constexpr unsigned kSeats = 4;
inline constexpr const char* kWatchingNotice = "Minigames have 4 players. You are watching this one.";
inline constexpr const char* kLobbyNotice =
    "Minigames have 4 players: racers 1 to 4 play, the others watch that one and race again after it.";

// LevelHeader.race_type: 64 battle, 65 bananas, 66 eggs.
constexpr bool is_minigame(int race_type) {
    return race_type >= 64 && race_type <= 66;
}

// The only place that decides who plays: a bit for each port. The guest gives
// its four controllers to ports 0 to 3, so a rotation would also have to move
// characters and names between ports.
constexpr std::uint8_t players(unsigned racers) {
    return static_cast<std::uint8_t>((1U << (racers < kSeats ? racers : kSeats)) - 1U);
}

constexpr bool plays(unsigned port, unsigned racers) {
    return port < 8 && (players(racers) >> port & 1U) != 0;
}

// How one machine shows the running scene.
struct View {
    bool running = false; // A minigame with racers left over.
    bool watching = false;
    unsigned cameras = 0; // Racers there are to look at.
};
constexpr View view(bool menu, int race_type, unsigned port, unsigned racers) {
    const bool running = !menu && is_minigame(race_type) && racers > kSeats;
    return {running, running && port < racers && !plays(port, racers), running ? kSeats : racers};
}

} // namespace dkr::runtime::netplay::minigames
