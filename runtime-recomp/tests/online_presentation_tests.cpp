#include "online_presentation/frame_policy.hpp"
#include "online_presentation/test_receive_delay.hpp"
#include "online_stability/battle_view.hpp"
#include "online_view_policy.hpp"
#include "netplay/session_chat/race_faces.hpp"
#include <cassert>
#include <iostream>
#include <thread>
#include <vector>

namespace {
// Racer labels of a local presentation pass frame (one full-screen view),
// observed as probe_presentation.c does: the guest's racer list by port, with
// the viewer's entry and player 1's exchanged.
void own_view_labels() {
    namespace ov = dkr::runtime::online_view;
    ov::Plan hub{};
    hub.own_view = hub.hub = true;
    // The visitor's name starts clear but its last letters cross the portrait.
    assert(ov::hits_hub_portrait(hub, 286.F, 49.F, 54.F));
    assert(!ov::hits_hub_portrait(hub, 286.F, 56.F, 61.F));
    assert(!ov::hits_hub_portrait(hub, 256.F, 49.F, 54.F));
    assert(!ov::hits_hub_portrait(hub, 286.F, -8.F, -1.F));
    hub.own_view = false;
    assert(!ov::hits_hub_portrait(hub, 286.F, 49.F, 54.F));
    hub.own_view = true;
    hub.hub = false;
    assert(!ov::hits_hub_portrait(hub, 286.F, 49.F, 54.F));
    for (unsigned players = 2; players <= 8; ++players)
        for (unsigned viewer = 0; viewer < players; ++viewer) {
            std::vector<dkr_owned_draw_event> events(1);
            events[0].kind = DKR_OWNED_ONLINE_VIEW;
            events[0].address = 0x80200000;
            events[0].parameters[4] = std::min(players, 4U);
            unsigned seen = 0;
            for (unsigned index = 1; index < players; ++index) {
                dkr_owned_draw_event e{};
                e.kind = DKR_OWNED_ONLINE_RACER;
                e.address = 0x80201000;
                e.parameters[0] = dkr_own_view_port(index, viewer);
                e.parameters[1] = index;
                e.parameters[6] = viewer + 1;
                assert(dkr_owned_draw_event_valid(&e));
                seen |= 1U << e.parameters[0];
                events.push_back(e);
            }
            // Every racer once, under its own port, and never the viewer.
            assert(dkr_own_view_port(0, viewer) == viewer && seen == (((1U << players) - 1) & ~(1U << viewer)));
            ov::Session session;
            session.players = players;
            session.owner = (viewer + 1) % players; // A spectator already looking elsewhere.
            auto plan = ov::own_view_plan(session, events);
            assert(plan.eligible && plan.own_view && !plan.focus && plan.owner == viewer);
            assert(!ov::plan(session, events).eligible);
            const auto refused = [&](auto change) {
                auto rows = events;
                change(rows);
                return !ov::own_view_plan(session, rows).eligible;
            };
            assert(refused([](auto& r) { r.push_back(r.back()); }));            // Two labels for one racer.
            assert(refused([](auto& r) { r.push_back(r.front()); }));           // A second view.
            assert(refused([](auto& r) { r.erase(r.begin()); }));               // No view.
            assert(refused([](auto& r) { r.resize(1); }));                      // No other racer.
            assert(refused([](auto& r) { r.front().parameters[0] = 1; }));      // Split screen.
            assert(refused([](auto& r) { r.front().parameters[1] = 1; }));      // Menu.
            assert(refused([](auto& r) { r.front().parameters[3] = 1; }));      // Cutscene or results.
            assert(refused([](auto& r) { r.back().parameters[6] = 0; }));       // Not an own-view frame.
            assert(refused([&](auto& r) { r.back().parameters[0] = viewer; })); // The viewer itself.
        }
    dkr_owned_draw_event split{};
    split.kind = DKR_OWNED_ONLINE_RACER;
    split.address = 0x80201000;
    split.token = 3;
    split.parameters[0] = 3;
    split.parameters[1] = 8;
    assert(dkr_owned_draw_event_valid(&split));
    split.parameters[0] = 4; // The split screen has four ports.
    assert(!dkr_owned_draw_event_valid(&split));
}
} // namespace

int main() {
    {
        namespace faces = dkr::faces;
        // A replaced racer keeps a marker even without avatar sharing. An
        // ordinary vacancy never gets one, and the previous face cannot leak.
        for (unsigned p = 0; p < faces::Slots; ++p) {
            const auto bit = 1U << p;
            for (bool rankings : {false, true}) {
                faces::View view{};
                faces::Layout map{};
                map.rankings = rankings;
                const auto empty = (p + 1) % faces::Slots;
                map.dots[p] = {2.f, 3.f, true};
                map.dots[empty] = {5.f, 8.f, true};
                faces::apply_seats(map, bit | (1U << empty), bit);
                assert(faces::badge(map, view, p, false) == faces::Badge::Disconnected);
                assert(faces::badge(map, view, p, true) == faces::Badge::None);
                view.mask = bit | (1U << empty);
                assert(faces::badge(map, view, p, false) == faces::Badge::Disconnected);
                assert(faces::badge(map, view, empty, false) == faces::Badge::None);
                assert(faces::badge(map, view, faces::Slots, false) == faces::Badge::None);
                const auto previous = map;
                map.dots[p].x = 4.f;
                map.at += std::chrono::milliseconds(20);
                faces::apply_seats(map, 0, 0);
                assert(faces::badge(map, view, p, false) == faces::Badge::Portrait);
                assert(faces::sample_map(previous, map, map.at + std::chrono::milliseconds(10)).dots[p].x == 4.f);
                view.mask = 0;
                assert(faces::badge(map, view, p, false) == faces::Badge::None);
                map.dots[p] = {};
                faces::apply_seats(map, bit, bit);
                assert(!map.replacements);
            }
        }
        auto& shown = dkr::runtime::online_presentation::presentation_tick;
        faces::Layout hub{};
        hub.personal = true;
        for (unsigned i = 0; i < faces::Slots; ++i)
            hub.dots[i] = {float(i), 42.f, true};
        shown = true;
        faces::publish(hub);
        shown = false;
        faces::publish({}); // A simulated tick without the local camera.
        auto previous = faces::layout();
        for (unsigned i = 0; i < faces::Slots; ++i)
            assert(previous.personal && previous.dots[i].valid && previous.dots[i].x == float(i));
        shown = true;
        faces::publish({}); // A displayed menu clears the map immediately.
        assert(!faces::layout().dots[7].valid);
        shown = false;
        dkr::runtime::online_view::BadgeLift lift;
        for (auto rows : {2U, 1U, 2U, 0U, 0U}) {
            lift.next_picture();
            assert(lift.resolve(rows) == 2);
        }
        lift.next_picture();
        assert(lift.resolve(0) == 0);
        assert(lift.resolve(3) == 3);
        lift.next_picture();
        lift.next_picture();
        assert(lift.resolve(0) == 0);
    }
    namespace p = dkr::online_presentation;
    std::array<std::uint64_t, 16> histogram{};
    histogram[7] = 95;
    histogram[11] = 4;
    histogram[14] = 1;
    assert(p::percentile(histogram, 95) == 18000 && p::percentile(histogram, 99) == 40000);
    assert(p::percentile({}, 95) == 0 && p::percentile(histogram, 0) == 0);
    assert(p::asset_scene(17) == 17);
    using namespace std::chrono_literals;
    assert(!p::idle_refresh_due(32ms, false) && p::idle_refresh_due(33ms, false));
    assert(!p::idle_refresh_due(34ms, true) && !p::idle_refresh_due(65ms, true));
    assert(p::idle_refresh_due(66ms, true));
    namespace fixture = p::test_receive_delay;
    assert(fixture::ready_at() == fixture::Clock::time_point{});
    fixture::arm(35, 15);
    const auto before = fixture::Clock::now(), due = fixture::ready_at(), after = fixture::Clock::now();
    assert(due >= before + 20ms && due <= after + 50ms);
    fixture::arm(0, 0);
    assert(fixture::ready_at() == fixture::Clock::time_point{});
    fixture::arm(151, 0);
    assert(fixture::ready_at() == fixture::Clock::time_point{});
    // Real eligibility consumer: races, battles and the T.T. fourth camera;
    // menu/cutscene/missing/duplicate observations must retain shared views.
    using namespace dkr::online_stability;
    for (unsigned players = 2; players <= 4; ++players)
        for (unsigned race : {0U, 3U, 64U, 65U, 66U}) {
            std::array<dkr_owned_draw_event, 5> events{};
            events[0].kind = DKR_OWNED_ONLINE_SHARED;
            events[0].address = 0x80200000;
            for (unsigned i = 0; i < players; ++i) {
                auto& e = events[i + 1];
                e.kind = DKR_OWNED_ONLINE_VIEW;
                e.address = 0x80200008 + i * 8;
                e.token = i;
                e.parameters[0] = players - 1;
                e.parameters[2] = race;
                e.parameters[4] = players;
            }
            auto rows = std::span(events).first(players + 1);
            for (unsigned owner = 0; owner < players; ++owner) {
                const auto decision = view_eligibility(owner, players, rows);
                assert(decision.eligible);
                dkr::runtime::online_view::Session session;
                session.owner = owner;
                session.players = players;
                const auto plan = focus_plan(dkr::runtime::online_view::plan(session, rows), decision, owner, true,
                                             dkr::runtime::online_view::Labels::NameAndPosition, 100);
                assert(plan.eligible && plan.focus && plan.owner == owner && plan.layout == players - 1);
                const float midpoint = players == 2 ? 160.F : (owner & 1U) ? 208.F : 103.F;
                assert(midpoint + dkr::runtime::online_view::wrong_way_offset(players - 1, owner) == 160.F);
                assert(midpoint + wrong_way_offset(plan) == 160.F);
                using dkr::runtime::online_view::lap_stop;
                const bool right = owner & 1U;
                const bool pair = players == 2;
                assert(lap_stop(players - 1, owner, 29, pair ? -31 : right ? 50 : -100) == -41);
                assert(lap_stop(players - 1, owner, 30, pair ? -16 : right ? 60 : -90) == -21);
                assert(lap_stop(players - 1, owner, 30, pair ? 41 : right ? 100 : -50) == 51);
                assert(lap_stop(players - 1, owner, 31, pair ? 27 : right ? 91 : -59) == 32);
                assert(lap_stop(players - 1, owner, 30, 0) == 0);
                assert(lap_stop(players - 1, owner, 28, -90) == -90);
                assert(lap_stop(3, 4 + owner, 30, -90) == -90);
                auto split = plan;
                split.focus = false;
                assert(wrong_way_offset(split) == 0.F);
                auto fullscreen = plan;
                fullscreen.own_view = true;
                assert(wrong_way_offset(fullscreen) == 0.F);
            }
            if (players == 3) {
                events[4] = events[3];
                events[4].address += 8;
                events[4].token = 3;
                assert(view_eligibility(0, players, events).eligible);
            }
            events[1].parameters[3] = 1;
            assert(view_eligibility(0, players, rows).reason == ViewReason::SharedScene);
            events[1].parameters[3] = 0;
            events[1].parameters[1] = 1;
            assert(view_eligibility(0, players, rows).reason == ViewReason::Menu);
            events[1].parameters[1] = 0;
            events[2].token = 0;
            assert(view_eligibility(0, players, rows).reason == ViewReason::Duplicate);
        }
    own_view_labels();
    std::uint32_t first = 0;
    {
        p::ResourceScope scope(91);
        scope.scene(4);
        first = p::asset_scene(1);
        assert(p::asset_scene(1, 1) != p::asset_scene(1, 2));
        assert(p::asset_scene(1, 1) == p::asset_scene(9999, 1));
        for (unsigned generation = 1; generation < 10000; ++generation)
            assert(p::asset_scene(generation) == first);
        {
            p::ResourceScope other(92);
            other.scene(4);
            assert(p::asset_scene(1) != first);
        }
        assert(p::asset_scene(7) == first);
        scope.scene(5);
        assert(p::asset_scene(1) != first);
        std::thread worker([] { assert(p::asset_scene(99) == 99); });
        worker.join();
    }
    assert(p::asset_scene(17) == 17);
    {
        p::ResourceScope scope(91ULL + (1ULL << 32));
        scope.scene(4);
        assert(p::asset_scene(1) != first);
    }
    try {
        p::ResourceScope scope(1);
        scope.scene(1);
        throw 1;
    } catch (int) {
    }
    assert(p::asset_scene(17) == 17);
    std::cout
        << "Resource identity survives corrections; real scenes, epochs, threads and exception scopes remain isolated.\n";
}
