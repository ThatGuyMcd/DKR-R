#include "netplay/party_codec.hpp"
#include "netplay/seat_return.hpp"
#include "netplay/session_links/menu_control.hpp"
#include <iostream>
#include <stdexcept>

using namespace dkr::runtime::spectators;
namespace pad = dkr::runtime::netplay::links::menu_control;
static unsigned checks;
static void require(bool ok) {
    if (!ok)
        throw std::runtime_error("seat return check " + std::to_string(checks + 1));
    ++checks;
}
int main() {
    Party p;
    SeatReturns registry;
    std::string e;
    require(p.create(1, "Leader", e));
    for (unsigned i = 1; i < 8; ++i)
        require(p.add(i + 1, "Player", std::uint8_t(i), e));
    for (unsigned port : {4, 5}) {
        registry.admitted(port + 1, {std::to_string(port), "room", 3});
        registry.retire(port, p.snapshot().controls[port], 8, 99);
        registry.forget(port + 1);
    }
    require(p.add(55, "Player", {}, e));
    require(!registry.request(p, 4, 55, 8, 99));
    registry.admitted(55, {"other", "room", 3});
    require(!registry.request(p, 4, 55, 8, 99));
    require(p.add(56, "Renamed", {}, e));
    registry.admitted(56, {"4", "room", 3});
    const auto offer = registry.eligible(p, 4, 56, 8, 99);
    require(bool(offer));
    auto stale = *offer;
    ++stale.generation;
    require(!registry.choose(p, stale, 8, 99, 96, 96, false));
    require(!registry.choose(p, *offer, 9, 99, 96, 96, false));
    require(!registry.choose(p, *offer, 8, 100, 96, 96, false));
    require(!registry.choose(p, *offer, 8, 99, 95, 96, true));
    require(!registry.choose(p, *offer, 8, 99, 0, 0, false));
    require(registry.choose(p, *offer, 8, 99, 96, 96, true));
    require(registry.choose(p, *offer, 8, 99, 96, 96, true));
    require(!registry.choose(p, *offer, 8, 99, 96, 96, false));
    require(registry.request(p, 4, 56, 8, 99));
    require(!registry.ready(p, 4, 8, 99, 95));
    require(!registry.ready(p, 4, 8, 99, 96));
    require(registry.pending(p, 4, 8, 99) == offer);
    require(!registry.ready(p, 5, 8, 99, 97));
    require(registry.ready(p, 4, 8, 99, 97) == offer);
    registry.forget(56);
    require(!registry.ready(p, 4, 8, 99, 97));
    registry.admitted(56, {"4", "room", 3});
    require(!registry.ready(p, 4, 8, 99, 97));
    require(registry.choose(p, *offer, 8, 99, 96, 96, false));
    require(registry.ready(p, 4, 8, 99, 96) == offer);
    registry.forget(56);
    registry.admitted(56, {"4", "room", 3});
    require(!registry.request(p, 5, 56, 8, 99));
    require(!registry.request(p, 8, 56, 8, 99));
    require(!registry.request(p, 4, 56, 9, 99));
    require(!registry.request(p, 4, 56, 8, 100));
    require(registry.request(p, 4, 56, 8, 99));
    const auto claim = registry.pending(p, 4, 8, 99);
    require(claim && claim->previous == 5 && claim->incoming == 56 && claim->generation == 1);
    registry.admitted(57, {"4", "room", 3});
    require(!registry.pending(p, 4, 8, 99));
    registry.forget(57);
    require(claim == registry.pending(p, 4, 8, 99));
    registry.forget(56);
    registry.admitted(56, {"4", "room", 4});
    require(!registry.request(p, 4, 56, 8, 99));
    registry.forget(56);
    registry.admitted(56, {"4", "new", 3});
    require(!registry.request(p, 4, 56, 8, 99));
    registry.forget(56);
    registry.admitted(56, {"4", "room", 3});
    require(!registry.pending(p, 4, 8, 99));
    require(registry.request(p, 4, 56, 8, 99));
    require(!returned_roster(p, 0, 56, {92, 700}));
    require(!returned_roster(p, 4, 6, {92, 700}));
    const auto before = p.snapshot();
    auto after = returned_roster(p, 4, 56, {92, 700});
    require(after && p.replace_verified(*after, e));
    require(!registry.pending(p, 4, 8, 99));
    require(!p.find(5) && p.find(56)->port == 4 && p.snapshot().controls[5] == before.controls[5]);
    require(!p.accepts(5, 4, 1, {92, 701}));
    require(!p.accepts(56, 4, 1, {92, 701}));
    require(!p.accepts(56, 4, 2, {92, 699}));
    require(p.accepts(56, 4, 2, {92, 700}));
    require(p.add(60, "Player", {}, e));
    registry.admitted(60, {"5", "room", 3});
    require(registry.request(p, 5, 60, 8, 99));
    registry.end_round();
    require(!registry.pending(p, 5, 8, 99));
    std::vector<ConfirmedFrame> frames;
    for (unsigned i = 0; i < 3; ++i) {
        ConfirmedFrame f{};
        f.cursor = {92, 699 + i};
        f.adventure_leases = true;
        f.vacant_seats = i == 0 ? 48 : i == 1 ? 32 : 0;
        f.seat_leases.fill(1);
        if (i >= 1)
            f.seat_leases[4] = 2;
        if (i >= 2)
            f.seat_leases[5] = 2;
        frames.push_back(f);
    }
    auto bytes = wire::frames(frames);
    std::vector<ConfirmedFrame> observed;
    require(wire::frames(bytes, observed, e) && observed == frames);
    for (const auto& f : observed) {
        pad::PickerScope scope(0, f.vacant_seats, f.seat_leases, f.adventure_leases);
        require(pad::adventure_leases == f.seat_leases && pad::departed_drivers == f.vacant_seats);
        pad::PickerScope offline(0);
        require(pad::adventure_leases == pad::SeatLeases{});
    }
    require(pad::adventure_leases == pad::SeatLeases{});
    std::cout << checks << " checks passed\n";
}
