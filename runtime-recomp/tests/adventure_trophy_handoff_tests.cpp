// Standalone, also built with em++ for byte-for-byte native/browser checks.
// Synthetic account principals and finish flags stay inside this test.
// This exercises the production lease, confirmed frame and race finish gates.
// It does not drive the vehicles or simulate the results menu.
#include "netplay/jointventure_drivers.hpp"
#include "netplay/session_links/menu_control.hpp"
#include "netplay/party_codec.hpp"
#include "netplay/seat_return.hpp"
#include <cstdio>
#include <cstdlib>

using namespace dkr::runtime::spectators;
namespace jv = dkr::runtime::netplay::jointventure;
namespace menu = dkr::runtime::netplay::links::menu_control;
using Drivers = jv::DriverHandoff;

namespace {
void expect(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "FAIL %s\n", message);
        std::exit(1);
    }
}
std::vector<ConfirmedFrame> make_frames() {
    Party party;
    SeatReturns seats;
    std::string error;
    expect(party.create(1, "Host", error), "create test party");
    for (unsigned p = 1; p < 8; ++p)
        expect(party.add(p + 1, "Racer", std::uint8_t(p), error), "join test race");
    std::vector<ConfirmedFrame> frames;
    auto record = [&](unsigned tick, unsigned missing) {
        ConfirmedFrame f{};
        f.cursor = {92, tick};
        f.adventure_leases = true;
        f.vacant_seats = std::uint8_t(missing);
        for (unsigned p = 0; p < 8; ++p)
            f.seat_leases[p] = party.snapshot().controls[p].generation;
        frames.push_back(f);
    };
    record(697, 0);
    for (unsigned p : {4, 5}) {
        seats.admitted(p + 1, {std::to_string(p), "fixture", 3});
        seats.retire(p, party.snapshot().controls[p], 8, 99);
        seats.forget(p + 1);
    }
    record(698, 0x30);
    expect(party.add(56, "Returning", {}, error), "rejoin as spectator");
    seats.admitted(56, {"4", "fixture", 3});
    expect(!seats.request(party, 5, 56, 8, 99), "unrelated port");
    expect(seats.request(party, 4, 56, 8, 99), "request original seat");
    record(699, 0x30);
    const Cursor cut{92, 700};
    expect(seats.pending(party, 4, 8, 99).has_value(), "approved identity");
    auto roster = returned_roster(party, 4, 56, cut);
    expect(roster && party.replace_verified(*roster, error), "commit test cutover");
    expect(!party.accepts(5, 4, 1, cut) && !party.accepts(56, 4, 2, {92, 699}), "stale input");
    expect(party.accepts(56, 4, 2, cut), "accept returning input");
    record(700, 0x20);
    frames.back().inputs[4] = {0x8000, 41, 0};
    record(701, 0x20);
    return frames;
}
void consume(const std::vector<ConfirmedFrame>& frames) {
    std::vector<std::uint8_t> memory(jv::ModelCache::extent);
    auto* ram = memory.data();
    Drivers::reset(ram);
    jv::Ports map{0, 5, 1, 2, 4, 3, 6, 7};
    Drivers::Field field{};
    auto grid = [&](unsigned round) {
        Drivers::begin_scene(ram);
        for (unsigned i = 0; i < field.size(); ++i) {
            const auto obj = jv::ModelCache::base + round * 0x10000U + i * 0x1000U;
            field[i] = {obj, obj + 0x100, int(i), false};
        }
    };
    grid(1);
    for (const auto& f : frames) {
        menu::PickerScope scope(f.game_select_owner, f.vacant_seats, f.seat_leases, f.adventure_leases);
        const auto mask = menu::departed_drivers;
        expect(Drivers::accepts(ram, 8, mask, menu::adventure_leases), "validate confirmed leases");
        expect(Drivers::transfer(ram, 8, map, field, mask), "resolve physical ports");
        Drivers::commit(ram, 8, mask, menu::adventure_leases);
        if (f.cursor.frame == 698 || f.cursor.frame == 699)
            expect(field[4].player == -1 && field[1].player == -1, "observer cannot drive");
        if (f.cursor.frame == 700)
            expect(field[4].player == 4 && f.inputs[map[field[4].player]].x == 41 && field[1].player == -1,
                   "only P5 receives the returning input on the agreed frame");
    }
    expect(Drivers::replacement(ram, field[1]) == 5, "P6 remains on AI");
    for (auto& racer : field)
        racer.finished = racer.player >= 0;
    expect(Drivers::waiting(ram, field), "hold Trophy for P6");
    field[1].finished = true;
    expect(!Drivers::waiting(ram, field), "release after P6 finishes");
    map = {4, 1, 0, 6, 2, 3, 7, 5};
    grid(2);
    expect(Drivers::transfer(ram, 8, map, field, dkr_eight_word(ram, DKR_EIGHT_JV_DEPARTED)), "second grid");
    expect(field[0].player == 0 && map[0] == 4 && field[1].player == 1 && Drivers::replacement(ram, field[7]) == 5,
           "P5 still human, P6 still CPU after standings reorder");
}
} // namespace

int main(int argc, char** argv) {
    const auto expected = make_frames();
    const auto encoded = wire::frames(expected);
    std::string hex;
    for (auto value : encoded) {
        constexpr char digits[] = "0123456789abcdef";
        hex += digits[value >> 4];
        hex += digits[value & 15];
    }
    if (argc == 2)
        expect(hex == argv[1], "native and browser confirmed packets must agree byte for byte");
    std::vector<ConfirmedFrame> received;
    std::string error;
    expect(wire::frames(encoded, received, error) && received == expected, "decode confirmed frames");
    consume(received);
    std::printf("PASS ports=5+6 cutover=700 returned=5 cpu=6 finish_gate=held,released grid2=human5,cpu6\n");
    std::printf("wire=%s\n", hex.c_str());
}
