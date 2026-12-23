#pragma once
// Minigames (battle, bananas, eggs; retail and Track Lab arenas) have four
// players: the maps have four start points, four nests and four chests. With 5
// to 8 racers in the lobby everyone stays a racer, and those without a seat
// watch that minigame through the ordinary spectator view. Their machines keep
// simulating, so every peer holds the same state; their controllers do not
// reach the game.
#include <array>
#include <cstdint>

namespace dkr::runtime::netplay::minigames {

inline constexpr unsigned kSeats = 4;

// Renderer events and viewport labels use Settings slots. The local pass
// instead expects a physical controller port, even for a spectator camera.
using CameraPorts = std::array<std::uint8_t, 8>;
inline constexpr CameraPorts kDefaultPorts{0, 1, 2, 3, 4, 5, 6, 7};
template <class Session> unsigned arrange_camera(Session& session, const CameraPorts& ports, bool target_is_slot) {
    const auto names = session.names;
    const unsigned target = session.owner;
    session.owner = 0;
    for (unsigned slot = 0; slot < session.players && slot < ports.size(); ++slot) {
        const unsigned port = ports[slot];
        if (port >= names.size())
            continue;
        session.names[slot] = names[port];
        if (target == (target_is_slot ? slot : port))
            session.owner = slot;
    }
    return ports[session.owner];
}
inline constexpr const char* kWatchingNotice = "Minigames have 4 players. You are watching this one.";
inline constexpr const char* kLobbyNotice =
    "Minigames have 4 seats. Other racers watch until the next event.";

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
// The same with the world's own seats (a bit per port; 0 = the rule above). A
// JOINTVENTURE challenge seats the lead and the best placed instead of ports 1
// to 4 (jointventure_policy.hpp).
constexpr View view(bool menu, int race_type, unsigned port, unsigned racers, std::uint8_t seats) {
    if (!seats)
        return view(menu, race_type, port, racers);
    const bool running = !menu && is_minigame(race_type) && racers > kSeats;
    return {running, running && port < racers && port < 8 && !(seats >> port & 1U), running ? kSeats : racers};
}

} // namespace dkr::runtime::netplay::minigames
