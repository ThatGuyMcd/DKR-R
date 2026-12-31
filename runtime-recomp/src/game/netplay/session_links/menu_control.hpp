#pragma once
#include <array>
#include <cstdint>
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
// A hosted Adventure keeps its original ports. Only an agreed departure can
// retire a driver. Never feed these bits to the official Game Select picker.
inline thread_local unsigned departed_drivers = 0;
using SeatLeases = std::array<std::uint64_t, 8>;
inline thread_local SeatLeases seat_leases{};
// Physical leases from the confirmed Adventure roster. Never populated for
// offline play, ordinary rotations, or the official Game Select picker.
inline thread_local SeatLeases adventure_leases{};
class PickerScope final {
    SeatLeases previous_adventure_ = adventure_leases;
    SeatLeases previous_leases_ = seat_leases;
    unsigned previous_ = confirmed_picker, previous_vacancies_ = vacant_seats;
    unsigned previous_departed_ = departed_drivers;

  public:
    explicit PickerScope(unsigned port, unsigned vacancies = 0, const SeatLeases& leases = {},
                         bool adventure = false) {
        adventure_leases = adventure && !port ? leases : SeatLeases{};
        seat_leases = port ? leases : SeatLeases{};
        vacant_seats = port ? vacancies : 0;
        departed_drivers = port ? 0 : vacancies;
        confirmed_picker = port;
    }
    ~PickerScope() {
        confirmed_picker = previous_;
        vacant_seats = previous_vacancies_;
        departed_drivers = previous_departed_;
        seat_leases = previous_leases_;
        adventure_leases = previous_adventure_;
    }
    PickerScope(const PickerScope&) = delete;
    PickerScope& operator=(const PickerScope&) = delete;
};
inline unsigned game_select_picker(unsigned original) {
    return original && confirmed_picker ? confirmed_picker : original;
}
constexpr bool valid_picker(unsigned count, unsigned active, unsigned picker) {
    return count >= 2 && count <= 8 && !(active >> count) && (active & (active - 1U)) && picker && picker <= count &&
           (active & (1U << (picker - 1U)));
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
// exactly once. Pack one-based ports from first to last, low nibble first.
template <class Place> constexpr std::uint32_t finish_order(unsigned raced, Place place) {
    if (raced != 8)
        return 0;
    unsigned seen = 0;
    std::uint32_t order = 0;
    for (unsigned p = 0; p < 8; ++p) {
        const auto position = static_cast<unsigned>(place(p));
        if (position >= 8 || (seen & (1U << position)))
            return 0;
        seen |= 1U << position;
        order |= (p + 1U) << (position * 4U);
    }
    return order;
}
template <class Place> constexpr unsigned track_winner(unsigned raced, Place place) {
    return finish_order(raced, place) & 15U;
}

// A replacement controls the kart but did not earn its previous result.
// If the entire field has rotated out, defer to the current official guide.
template <class SameDriver>
constexpr unsigned next_finisher(std::uint32_t order, unsigned vacant, unsigned guide, SameDriver same_driver) {
    if (!order)
        return 0;
    for (; order; order >>= 4U) {
        const unsigned seat = order & 15U;
        if (seat >= 1 && seat <= 8 && !(vacant & (1U << (seat - 1))) && same_driver(seat - 1))
            return seat;
    }
    return guide >= 1 && guide <= 8 && !(vacant & (1U << (guide - 1))) ? guide : 0;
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
