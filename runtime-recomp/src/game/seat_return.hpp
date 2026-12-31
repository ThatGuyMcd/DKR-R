#pragma once
#include "party.hpp"
#include <algorithm>
#include <map>

namespace dkr::runtime::spectators {
// Host memory only, under PartyLink::mutex. Never part of a party packet,
// observer archive, game state or saved profile.
class SeatReturns {
  public:
    struct Principal {
        std::string account, epoch;
        std::uint64_t privacy = 0;
        bool operator==(const Principal&) const = default;
    };
    struct Claim {
        unsigned port;
        MemberId previous, incoming;
        std::uint64_t room, launch, generation;
        bool operator==(const Claim&) const = default;
    };
  private:
    struct Reservation {
        Principal principal;
        MemberId previous = 0, requested = 0;
        std::uint64_t room = 0, launch = 0, generation = 0, wait_through_epoch = 0;
    };
    std::array<Reservation, RacingPorts> reserved_{};
    std::map<MemberId, Principal> peers_;

  public:
    void admitted(MemberId id, Principal principal) {
        if (id && !principal.account.empty() && !principal.epoch.empty() && principal.privacy &&
            peers_.size() < MaximumMembers)
            peers_.try_emplace(id, std::move(principal));
    }
    void forget(MemberId id) {
        peers_.erase(id);
        for (auto& slot : reserved_)
            if (slot.requested == id) {
                slot.requested = 0;
                slot.wait_through_epoch = 0;
            }
    }
    void end_round() { reserved_ = {}; }
    void retire(unsigned port, const ControlLease& lease, std::uint64_t room, std::uint64_t launch) {
        if (port >= RacingPorts)
            return;
        auto& slot = reserved_[port];
        slot = {};
        const auto it = peers_.find(lease.member);
        if (it != peers_.end() && room && launch && lease.generation && lease.generation != UINT64_MAX)
            slot = {it->second, lease.member, 0, room, launch, lease.generation};
    }
    std::optional<Claim> eligible(const Party& party, unsigned port, MemberId incoming,
                                  std::uint64_t room, std::uint64_t launch) const {
        if (!room || !launch || !incoming || port >= RacingPorts || party.snapshot().handover)
            return {};
        const auto& slot = reserved_[port];
        const auto& lease = party.snapshot().controls[port];
        const auto* viewer = party.find(incoming);
        const auto* previous = party.find(slot.previous);
        const auto principal = peers_.find(incoming);
        if (slot.room != room || slot.launch != launch || slot.previous == incoming ||
            lease.generation != slot.generation || lease.member != slot.previous ||
            !previous || previous->host || previous->port != port || peers_.contains(slot.previous) ||
            !viewer || !viewer->connected || viewer->host || viewer->port || viewer->role != Role::Spectator ||
            principal == peers_.end() || principal->second != slot.principal ||
            (slot.requested && slot.requested != incoming))
            return {};
        // A duplicate connection is never grounds to evict an active driver.
        for (const auto& [id, value] : peers_)
            if (id != incoming && value.account == slot.principal.account)
                return {};
        return Claim{port, slot.previous, incoming, room, launch, lease.generation};
    }
    bool request(const Party& party, unsigned port, MemberId sender, std::uint64_t room, std::uint64_t launch) {
        if (!eligible(party, port, sender, room, launch))
            return false;
        if (reserved_[port].requested)
            return reserved_[port].requested == sender; // Duplicate legacy swap cannot override a deferred choice.
        reserved_[port].requested = sender;
        return true;
    }
    std::optional<Claim> pending(const Party& party, unsigned port, std::uint64_t room, std::uint64_t launch) const {
        if (port >= RacingPorts)
            return {};
        return eligible(party, port, reserved_[port].requested, room, launch);
    }
    // The host constructs a choice for one authenticated connection, exact
    // launch and controller generation. A displayed offer is never authority.
    bool choose(const Party& party, const Claim& offered, std::uint64_t room, std::uint64_t launch,
                std::uint64_t offered_epoch, std::uint64_t current_epoch, bool after_race) {
        if (!current_epoch || current_epoch != offered_epoch ||
            eligible(party, offered.port, offered.incoming, room, launch) != offered)
            return false;
        auto& slot = reserved_[offered.port];
        const auto barrier = after_race ? current_epoch : 0ULL;
        if (slot.requested)
            return slot.requested == offered.incoming && slot.wait_through_epoch == barrier;
        slot.requested = offered.incoming;
        slot.wait_through_epoch = barrier;
        return true;
    }
    // Only compare committed host scene epochs. Keep pending() available to
    // the existing waiting-room return if the session ends before cutover.
    std::optional<Claim> ready(const Party& party, unsigned port, std::uint64_t room, std::uint64_t launch,
                               std::uint64_t epoch) const {
        if (port >= RacingPorts || !epoch || epoch <= reserved_[port].wait_through_epoch)
            return {};
        return pending(party, port, room, launch);
    }
    void complete(unsigned port) {
        if (port < RacingPorts)
            reserved_[port] = {};
    }
};

// Both the host and each simulating client derive the same next roster.
// No intermediate empty seat, no false acknowledgement by a departed member.
inline std::optional<PartySnapshot> returned_roster(const Party& party, unsigned port, MemberId incoming,
                                                    Cursor at) {
    if (port >= RacingPorts || !at.epoch || at.frame == UINT32_MAX)
        return {};
    auto next = party.snapshot();
    auto& lease = next.controls[port];
    const auto* old = party.find(lease.member);
    const auto* fresh = party.find(incoming);
    if (!old || old->host || old->port != port || !fresh || !fresh->connected || fresh->host || fresh->port ||
        fresh->role != Role::Spectator || next.handover || next.generation == UINT64_MAX ||
        !lease.generation || lease.generation == UINT64_MAX)
        return {};
    std::erase_if(next.members, [previous = lease.member](const Member& m) { return m.id == previous; });
    for (auto& m : next.members)
        if (m.id == incoming) {
            m.role = Role::Racer;
            m.port = std::uint8_t(port);
        }
    lease = {incoming, lease.generation + 1, at};
    ++next.generation;
    std::string error;
    if (!Party::valid(next, error))
        return {};
    return next;
}
} // namespace dkr::runtime::spectators
