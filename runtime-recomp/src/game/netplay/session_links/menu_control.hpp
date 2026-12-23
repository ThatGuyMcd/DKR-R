#pragma once
#include <type_traits>

namespace dkr::runtime::netplay::links::menu_control {
// Construction context only. Each owned world retains this agreed port; tick
// and replay never consult a live lobby or another thread's UI state.
inline thread_local unsigned construction_port = 0;
inline thread_local unsigned construction_game_select_owner = 0;
class CreationPort final {
    unsigned previous_, previous_game_select_;

  public:
    explicit CreationPort(unsigned port, unsigned owner = 0)
        : previous_(construction_port), previous_game_select_(construction_game_select_owner) {
        construction_game_select_owner = owner <= 8 ? owner : 0;
        construction_port = port < 8 ? port : 0; // Any racer may own the host-only menu pad.
    }
    ~CreationPort() {
        construction_port = previous_;
        construction_game_select_owner = previous_game_select_;
    }
    CreationPort(const CreationPort&) = delete;
    CreationPort& operator=(const CreationPort&) = delete;
};
inline unsigned creating_game_select_owner() {
    return construction_game_select_owner;
}
inline unsigned creating_port() {
    return construction_port;
}
// A confirmed controller boundary may replace the initial picker. Bind the
// exact port to the current simulation call, including spectator catch-up.
inline thread_local unsigned confirmed_picker = 0, vacant_seats = 0;
class PickerScope final {
    unsigned previous_ = confirmed_picker, previous_vacancies_ = vacant_seats;

  public:
    explicit PickerScope(unsigned port, unsigned vacancies = 0) {
        vacant_seats = port ? vacancies : 0;
        confirmed_picker = port;
    }
    ~PickerScope() {
        confirmed_picker = previous_;
        vacant_seats = previous_vacancies_;
    }
    PickerScope(const PickerScope&) = delete;
    PickerScope& operator=(const PickerScope&) = delete;
};
inline unsigned game_select_picker(unsigned original) {
    return original && confirmed_picker ? confirmed_picker : original;
}
constexpr bool valid_picker(unsigned count, unsigned active, unsigned picker) {
    return count >= 2 && count <= 8 && !(active >> count) && (active & (active - 1U)) &&
           picker && picker <= count && (active & (1U << (picker - 1U)));
}

// A vacant seat never confirms before the active players. Keep its cursor
// when available, otherwise use a free row from the original eight characters.
constexpr unsigned vacant_character(unsigned preferred, unsigned taken) {
    if (preferred < 8 && !(taken & (1U << preferred)))
        return preferred;
    for (unsigned i = 0; i < 8; ++i)
        if (!(taken & (1U << i)))
            return i;
    return 8;
}

// A result is authoritative only when it contains each finishing position
// exactly once. Store a one-based port so a zeroed lobby has no winner.
template <class Place>
constexpr unsigned track_winner(unsigned raced, Place place) {
    if (raced != 8)
        return 0;
    unsigned seen = 0, first = 0;
    for (unsigned p = 0; p < 8; ++p) {
        const auto position = static_cast<unsigned>(place(p));
        if (position >= 8 || (seen & (1U << position)))
            return 0;
        seen |= 1U << position;
        if (!position)
            first = p + 1;
    }
    return first;
}
constexpr unsigned track_picker(unsigned players, unsigned winner, bool tracks, bool choosing_vehicles) {
    return players == 8 && tracks && !choosing_vehicles && winner >= 1 && winner <= 8 ? winner : 0;
}

template <class Inputs>
auto input(const Inputs& values, unsigned authority, unsigned guest_port, bool host_only, unsigned assigned) {
    using Value = std::remove_cvref_t<decltype(values[0])>;
    if (authority >= values.size() || guest_port >= 4)
        return Value{};
    if (host_only)
        return guest_port == 0 ? values[authority] : Value{};
    return !assigned || (assigned & (1U << guest_port)) ? values[guest_port] : Value{};
}
} // namespace dkr::runtime::netplay::links::menu_control
