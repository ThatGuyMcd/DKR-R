#pragma once
#include "party.hpp"
#include <bit>
#include <set>

namespace dkr::online_stability {
// Presentation only. A receipt is never proof that the whole room can start.
struct StartProgress {
    std::uint8_t seats = 0, received = 0;
    bool waiting = false, measured = false;

    static StartProgress admission(const runtime::spectators::PartySnapshot& party,
                                   const std::set<runtime::spectators::MemberId>* prepared) {
        using namespace runtime::spectators;
        StartProgress view;
        view.waiting = true;
        for (const auto& m : party.members) {
            if (m.role != Role::Racer || !m.port || *m.port >= RacingPorts)
                continue;
            const auto bit = std::uint8_t(1U << *m.port);
            view.seats |= bit;
            if (prepared && prepared->contains(m.id))
                view.received |= bit;
        }
        view.measured = prepared && view.seats;
        return view;
    }
    bool observe(bool authority, std::span<const std::uint8_t> body) {
        // The disposable replica lane may skip, repeat or reorder these hints.
        if (!waiting || !authority || body.size() != 1 || !body.front() || (body.front() & ~seats))
            return false;
        const auto before = received;
        received |= body.front();
        measured = true;
        return received != before;
    }
};
} // namespace dkr::online_stability
