#include "party_runtime_fixture.hpp"
#include "netplay/jointventure_drivers.hpp"
#include "netplay/observer_message.hpp"

namespace dkr::runtime::spectators {
namespace {
struct HookFixture {
    Fixture f{true};
    bool allow = false;
    HookFixture() {
        register_owned_observer(&f.world, {this, [](void*, Cursor, std::string&) { return Work::Ready; },
                                           [](void* p, const Baseline& b, std::string& error) {
                                               auto& self = *static_cast<HookFixture*>(p);
                                               if (!self.allow) {
                                                   error = "synthetic permanent admission rejection";
                                                   return false;
                                               }
                                               self.f.world.committed = b.next.frame;
                                               return self.f.world.restore(*b.state, error);
                                           },
                                           [](void*) -> std::uint32_t { return 0; }, [](void*, bool) {}});
    }
    ~HookFixture() {
        unregister_owned_observer(&f.world);
    }
    void offer(std::uint64_t epoch) {
        auto b = f.baseline({epoch, 0});
        f.runtime->held = b;
        check(f.runtime->playback.offer(b, f.error), "synthetic baseline offer");
    }
};
void bounded_picture_budget() {
    dkr::runtime::online_presentation::PictureBudget budget;
    for (unsigned players = 2; players < 8; ++players) {
        check(budget.eligible(players, false, false, false), "smaller playing groups can shed optional draws");
        check(!budget.eligible(players, true, false, false) && !budget.eligible(players, false, true, false) &&
                  !budget.eligible(players, false, false, true),
              "never throttle development, authority or spectator");
    }
    using dkr::runtime::online_presentation::omit_forward_picture;
    check(!budget.omit(false, true), "loading frames are always drawn");
    for (int i = 0; i < 18; ++i) {
        const bool omit = budget.omit(true, true);
        {
            dkr::runtime::online_presentation::PictureScope picture(omit);
            check(omit_forward_picture == omit, "scope only changes this forward draw");
        }
        check(!omit_forward_picture, "presentation scope is restored after each pulse");
        budget.advanced(true, omit, 36000);
        check(budget.skipped <= 2, "bounded consecutive optional passes");
    }
    check(budget.drawn == 6 && budget.samples == 18, "minimum forward picture cadence");
    budget.advanced(false, false, 0);
    check(!budget.omit(true, false), "resume ordinary drawing on a fresh scene");

    dkr::runtime::online_presentation::OfficialDrawBudget official;
    check(!official.omit(0, false), "full picture cadence before observing pressure");
    official.advanced(false, 29000);
    check(!official.omit(2000, false), "ordinary timing jitter keeps the picture");
    check(official.omit(6000, false), "packet processing counts against the deadline");
    check(official.omit(0, true), "a busy driver can recover toward the host clock");
    for (unsigned i = 0; i < 18; ++i) {
        const bool omit = official.omit(12500, true);
        check(omit == (i % 3 != 2), "even a saturated driver draws at least once in three ticks");
        official.advanced(omit, 60000);
    }
    for (unsigned i = 0; i < 8; ++i)
        official.advanced(official.omit(0, false), 12500);
    check(!official.omit(0, false) && !official.debt_us, "pressure decays when spare CPU returns");
    official = {};
    official.advanced(false, 32000);
    check(!official.omit(0, false), "one marginal overrun does not halve camera cadence");
    for (unsigned i = 0; i < 18; ++i)
        official.advanced(false, 32000);
    check(official.omit(0, false), "repeated excess cost earns a recovery tick");
}
void staggered_departures() {
    Fixture h(false, true, false, 6, 14, 8);
    auto& host = *h.runtime;
    host.launch.adventure = true;
    host.activate({91, 0});
    const auto now = Clock::now();
    // The notice for P6 arrives one poll earlier, but P5 is missing an
    // earlier input. The simulation can never reach a P6 proof first.
    host.received_next.fill(1);
    host.received_next[4] = 0;
    host.leaving[5] = 6;
    host.propose_departure(5, 6, now);
    check(!host.vote && !host.neutral[5] && host.required().size() == 8,
          "a later disconnected seat cannot strand the first missing input");
    host.leaving[4] = 5;
    host.propose_departure(4, 5, now + std::chrono::milliseconds(1));
    check(host.vote && host.vote->owner == 4 && host.vote->at.frame == 0 && !host.neutral[4],
          "the first missing input is proposed before the longer history");
    host.service_neutral(now + std::chrono::milliseconds(2));
    check(host.vote && host.vote->proof && !host.neutral[4], "the host still needs all surviving proofs");
    for (auto id : host.required())
        if (!host.left_session(id))
            host.departure_proofs[id] = *host.vote->proof;
    host.service_neutral(now + std::chrono::milliseconds(3));
    check(!host.vote && host.neutral[4] && !host.neutral[5], "only the first verified vacancy commits");
    host.propose_departure(5, 6, now + std::chrono::milliseconds(4));
    check(host.vote && host.vote->owner == 5 && host.vote->at.frame == 1 && host.departure_proofs.empty(),
          "the next proof starts independently at the original P6 boundary");

    Fixture delayed(false, true, false, 6, 14, 3);
    auto& d = *delayed.runtime;
    d.launch.adventure = true;
    d.activate({91, 0});
    d.received_next.fill(1);
    d.received_next[1] = 0;
    d.leaving[2] = 3;
    d.propose_departure(2, 3, now);
    d.received_next[1] = 1;
    d.propose_departure(2, 3, now + std::chrono::milliseconds(25));
    check(d.vote && d.vote->owner == 2 && d.vote->expires == now + std::chrono::seconds(8),
          "a delayed survivor catches up without extending the original deadline");
    check(!d.neutral[1] && !d.left_session(2), "a slow survivor keeps authority");

    Fixture missing(false, true, false, 6, 14, 3);
    auto& m = *missing.runtime;
    m.launch.adventure = true;
    m.activate({91, 0});
    m.received_next.fill(1);
    m.received_next[1] = 0;
    m.leaving[2] = 3;
    m.propose_departure(2, 3, now);
    m.propose_departure(2, 3, now + std::chrono::seconds(7));
    bool expired = false;
    try {
        m.propose_departure(2, 3, now + std::chrono::seconds(8));
    } catch (const std::runtime_error&) {
        expired = true;
    }
    check(expired && !m.vote && !m.neutral[1] && !m.neutral[2], "silence cannot serve as a departure proof");
}
void hosted_departure() {
    Fixture host(false, true, false, 6, 14, 3);
    Fixture peer(false, false, false, 6, 14, 3);
    auto& a = *host.runtime;
    auto& b = *peer.runtime;
    a.launch.adventure = b.launch.adventure = true;
    a.activate({91, 0});
    peer.initial();
    const auto now = Clock::now();
    auto relay = [&](Fixture& f, Msg type, Fixture& to) {
        for (const auto& queue : f.hub->outgoing)
            for (const auto& item : queue)
                if (item.target == to.hub->local && item.bytes.size() >= 21 && item.bytes[4] == unsigned(type)) {
                    to.runtime->message(f.hub->local, item.bytes, now);
                    return true;
                }
        return false;
    };
    a.propose_departure(2, 3, now);
    a.service_neutral(now);
    check(!a.neutral[2] && a.required().size() == 2, "host waits for every survivor");
    check(relay(host, Msg::NeutralProposal, peer), "survivor receives the seat boundary");
    b.service_neutral(now);
    check(!b.neutral[2] && relay(peer, Msg::NeutralProof, host), "survivor confirms before commit");
    a.service_neutral(now);
    check(a.neutral[2] && relay(host, Msg::NeutralCommit, peer), "host commits only after proof");
    b.service_neutral(now);
    check(b.neutral[2] && !b.vote && !a.vote && b.required() == a.required() && a.received_next[2] == 1 &&
              b.received_next[2] == 1,
          "identical vacant seat on both drivers");
    check(a.roster.snapshot().controls == b.roster.snapshot().controls, "no lease was reassigned");
    const auto at = a.launch.rollback_window + 1U;
    check(!a.retired_drivers.mask(at - 1) && !b.retired_drivers.mask(at - 1) && a.retired_drivers.mask(at) == 4 &&
              b.retired_drivers.mask(at) == 4,
          "both clients transfer driving only after their prediction horizon");
    ConfirmedFrame frame{};
    frame.cursor = {91, at};
    frame.vacant_seats = 4;
    auto packet = wire::frames(std::span(&frame, 1));
    std::vector<ConfirmedFrame> decoded;
    std::string error;
    check(wire::frames(packet, decoded, error) && decoded.size() == 1 && decoded[0].vacant_seats == 4 &&
              !decoded[0].game_select_owner,
          "hosted departure survives spectator catch-up without selecting a picker");
    packet.pop_back();
    check(!wire::frames(packet, decoded, error), "truncated spectator departure rejected");
    a.retired_drivers.begin_scene();
    check(a.retired_drivers.mask(0) == 4, "still retired from first tick of next scene");
    Fixture transition(false, true, false, 6, 14, 3);
    auto& d = *transition.runtime;
    d.launch.adventure = true;
    d.activate({91, 0});
    d.phase = decltype(d.phase)::SceneVote;
    d.propose_departure(2, 3, now);
    check(d.vote && !d.neutral[2] && d.required().size() == 2, "transition still requires every survivor");
    bool early = false;
    try {
        d.scene_departures(4, {91, 0});
    } catch (const std::runtime_error&) {
        early = true;
    }
    check(early && !d.neutral[2], "scene vote cannot release the departing seat");
    d.phase = decltype(d.phase)::SceneReady;
    d.cursor = {92, 0};
    d.scene_departures(4, d.cursor);
    check(!d.vote && d.neutral[2] && d.retired_drivers.mask(0) == 4, "loading exit applies at the agreed next release");
    Fixture arriving(false, false, false, 6, 14, 3);
    auto& e = *arriving.runtime;
    e.launch.adventure = true;
    arriving.initial();
    e.cursor = {92, 0};
    e.phase = decltype(e.phase)::SceneReady;
    e.ready(arriving.baseline(e.cursor));
    Write start;
    start.n('D', 1).n('P', 1).n('R', 1).n(2, 1).n(unsigned(Msg::Go), 1).n(e.match).n(102).data(d.go_body(d.cursor));
    e.message(1, start.b, now);
    check(e.neutral == d.neutral && e.retired_drivers.mask(0) == 4, "client receives only the retired guest on Go");
    Fixture solo(false, true, false);
    solo.runtime->launch.adventure = true;
    solo.runtime->activate({91, 0});
    solo.runtime->propose_departure(1, 2, now);
    solo.runtime->service_neutral(now);
    check(solo.runtime->neutral[1] && !solo.runtime->neutral[0], "host can continue alone after verified leave");
    Fixture failed(false, true, false, 6, 14, 3);
    auto& c = *failed.runtime;
    c.launch.adventure = true;
    c.activate({91, 0});
    auto rejected = [](auto action) {
        try {
            action();
        } catch (const std::runtime_error&) {
            return true;
        }
        return false;
    };
    check(rejected([&] { c.propose_departure(2, 2, now); }), "refuse a stale member and lease pairing");
    check(rejected([&] { c.propose_departure(0, 1, now); }), "host departure cannot be treated as an empty seat");
    c.propose_departure(2, 3, now);
    c.service_neutral(now);
    check(c.vote && c.vote->proof, "the authority has its own confirmed proof");
    c.departure_proofs[2] = *c.vote->proof ^ 1;
    check(rejected([&] { c.service_neutral(now); }) && !c.neutral[2], "dissent must not commit the vacancy");
    c.departure_proofs.erase(2);
    check(rejected([&] { c.service_neutral(now + std::chrono::seconds(9)); }) && !c.neutral[2],
          "a missing survivor's response cannot retire a seat");
}
void simultaneous_scene_requests() {
    // The host offers the next scene on release. Two viewers' Need packets
    // can arrive on opposite sides of OfferAck, including mid-transfer.
    Fixture f(false, true, true, 6, 14, 8);
    auto& r = *f.runtime;
    check(f.hub->party.add(10, "Second viewer", {}, f.error), "second viewer");
    check(r.roster.replace_verified(f.hub->party.snapshot(), f.error), "two viewers admitted");
    r.phase = decltype(r.phase)::Running;
    r.cursor = {97, 0};
    auto baseline = f.baseline(r.cursor);
    r.held = baseline;
    r.needing.clear();
    r.feed.clear();
    check(r.feed.baseline(baseline) == FeedResult::Accepted, "standings baseline");
    auto payload = baseline;
    payload.state = std::make_shared<Bytes>(wire::MaximumChunk * 3, 1);
    payload.digest = digest(*payload.state);
    for (auto id : {9U, 10U}) {
        r.start_delivery(id, payload);
        r.deliveries.at(id).offered = true;
    }
    auto now = Clock::now();
    auto request = [&](MemberId id, Msg type) {
        Write packet;
        packet.n('D', 1).n('P', 1).n('R', 1).n(2, 1).n(unsigned(type), 1).n(r.match).n(1);
        if (type == Msg::OfferAck)
            packet.n(r.deliveries.at(id).stream());
        r.message(id, packet.b, now);
    };
    auto& second = r.deliveries.at(10);
    const auto original = second.stream();
    request(9, Msg::Need);
    check(!r.needing.contains(9), "Need racing a fresh scene offer must not replace it");
    request(10, Msg::OfferAck);
    check(second.accepted, "second viewer acknowledged");
    second.sender.sent();
    now += std::chrono::milliseconds(910);
    request(10, Msg::Need);
    const auto next = second.sender.next_chunk();
    check(!r.needing.contains(10) && second.stream() == original && next && next->offset == wire::MaximumChunk,
          "a delayed request must preserve the in-flight standings transfer");
    ++r.controls;
    check(!r.delivering_scene(10, now), "a changed generation invalidates the offer");
    --r.controls;
    ++r.cursor.epoch;
    check(!r.delivering_scene(10, now), "an old scene must not suppress a new request");
    --r.cursor.epoch;
    now += std::chrono::seconds(3);
    request(10, Msg::Need);
    check(r.needing.contains(10), "real stalled transfer can restart");
    request(9, Msg::Need);
    check(r.needing.contains(9), "unacknowledged transfer can restart");
    r.needing.clear();
    now += std::chrono::seconds(3);
    second.progress = now;
    r.feed.clear();
    request(10, Msg::Need);
    check(r.needing.contains(10), "missing history requires a fresh offer");
    now += std::chrono::seconds(3);
    r.needing.clear();
    check(r.feed.baseline(baseline) == FeedResult::Accepted, "restore feed");
    second.progress = now;
    second.sender.sent();
    second.sender.sent();
    request(10, Msg::Need);
    check(r.needing.contains(10), "completed transfer must still allow resync");
}
void voluntary_rotation() {
    Fixture f(false, true, true);
    auto& r = *f.runtime;
    auto& room = f.hub->party;
    check(room.waiting_role(1, 1, {}, f.error), "move the authority out of the race");
    check(room.add(4, "Driver", 0, f.error), "fill the open controller");
    check(r.roster.replace_verified(room.snapshot(), f.error), "publish observer authority");
    f.hub->host_routes_only = true;
    r.phase = decltype(r.phase)::Running;
    auto at = Clock::now();
    auto message = [&](MemberId source, Msg type, const Write& body) {
        Write packet;
        packet.n('D', 1).n('P', 1).n('R', 1).n(2, 1).n(unsigned(type), 1).n(r.match).n(41).data(body.b);
        r.message(source, packet.b, at);
    };
    auto offer = [&](MemberId source, unsigned port) {
        Write w;
        w.n(port, 1).n(3);
        message(source, Msg::Swap, w);
    };
    auto baseline = f.baseline({91, 9});
    r.held = baseline;
    r.start_delivery(3, baseline);
    r.deliveries.at(3).admitted = true;
    offer(2, 0);
    check(r.intents.empty(), "another driver cannot offer seat zero");
    offer(3, 0);
    check(!f.hub->approved_swap, "viewer alone cannot remove a driver");
    at += std::chrono::seconds(21);
    offer(4, 0);
    check(!f.hub->approved_swap, "old requests expire");
    offer(3, 1);
    check(!f.hub->approved_swap, "requests on different seats do not pair");
    offer(3, 0);
    check(f.hub->approved_swap && f.hub->approved_swap->first == 0 && f.hub->approved_swap->second == 3,
          "matching offers select exactly the willing spectator");
    r.swap = {{0, 3}};
    r.cursor = {91, 0};
    r.phase = decltype(r.phase)::Freeze;
    r.freeze = 300;
    auto ack = [&](MemberId id, unsigned frame, unsigned generation) {
        Write w;
        w.at({91, frame}).n(generation).data(baseline.digest).n(baseline.magic_actions, 4);
        message(id, Msg::Ready, w);
    };
    ack(2, 300, r.controls);
    ack(3, 299, r.controls);
    ack(3, 300, r.controls + 1);
    check(!r.viewer_proof, "reject a different peer, boundary or control generation");
    ack(3, 300, r.controls);
    check(r.viewer_proof == r.signature(baseline) && !r.frozen.contains(3), "admission is not a racing vote");
}
void game_select_handoff() {
    Fixture racer(false, false, true, 0, 20, 8, 2);
    racer.initial();
    auto& owner = *racer.runtime;
    owner.local_admission = true;
    owner.picker = 8;
    auto send = [&](Msg type, unsigned port, unsigned picker, MemberId sender) {
        Write packet;
        packet.n('D', 1).n('P', 1).n('R', 1).n(2, 1).n(unsigned(type), 1).n(owner.match).n(99);
        packet.at({91, 0}).n(port, 1).n(owner.roster.snapshot().controls[port].generation);
        if (type == Msg::NeutralCommit)
            packet.n(123).n(picker, 1);
        owner.message(sender, packet.b, Clock::now());
    };
    send(Msg::NeutralProposal, 7, 0, 3);
    check(!owner.vote, "a fellow racer cannot redirect the menu");
    auto depart = [&](unsigned port, unsigned next) {
        const auto prior = owner.picker;
        send(Msg::NeutralProposal, port, 0, 1);
        check(owner.vote && owner.picker == prior, "a proposal alone cannot change the picker");
        owner.vote->proof = 123;
        bool rejected = false;
        try {
            send(Msg::NeutralCommit, port, port + 1U, 1);
        } catch (const std::runtime_error&) {
            rejected = true;
        }
        check(rejected && owner.picker == prior && !owner.neutral[port], "cannot pass control to the departed racer");
        send(Msg::NeutralCommit, port, next, 1);
        check(owner.picker == next && owner.neutral[port], "the agreed successor controls Game Select");
    };
    depart(7, 6);
    depart(2, 6);
    depart(5, 4);
}
void confirmed_handback_pictures() {
    struct Pictures final : ObserverWorld {
        std::uint64_t schema_id{};
        std::size_t bytes{};
        unsigned ticks{}, scenes{};
        bool rankings = false;
        bool trophy_rankings() const override {
            return rankings;
        }
        std::vector<unsigned> shown;
        std::uint64_t schema() const override {
            return schema_id;
        }
        std::size_t state_bytes() const override {
            return bytes;
        }
        Work retire(Cursor, std::string&) override {
            return Work::Ready;
        }
        bool admit(const Baseline&, std::string&) override {
            return true;
        }
        Work prepare(const ConfirmedFrame&, std::string&) override {
            return Work::Ready;
        }
        bool tick_and_commit(const ConfirmedFrame& frame, std::string&) override {
            check(frame.cursor == Cursor{91, ticks}, "all seat-recovery ticks stay in order");
            ++ticks;
            return true;
        }
        bool publish(Cursor frame, std::string&) override {
            shown.push_back(frame.frame);
            return true;
        }
        Work prepare_scene(Cursor, std::string&) override {
            ++scenes;
            return Work::Ready;
        }
    };
    HookFixture h;
    auto& f = h.f;
    auto baseline = f.baseline({91, 0});
    for (const auto delay : {0, 72}) {
        // The two recorded R11k viewers received the same menu at different
        // cursors. Drive a much faster clock than the normal presentation rate.
        using namespace std::chrono;
        Pictures world;
        world.schema_id = baseline.schema;
        world.bytes = baseline.state->size();
        world.rankings = true;
        world.ticks = delay;
        auto start = Clock::now();
        auto scene = baseline;
        scene.next.frame = delay;
        ObserverPlayback viewer(world, scene.match, digest, ObserverPlayback::LiveBufferFrames);
        check(viewer.offer(scene, f.error) && viewer.pulse(start, f.error) == Work::Ready, "admit Trophy viewer");
        for (unsigned frame = delay; frame < 220; ++frame) {
            ConfirmedFrame input;
            input.cursor = {91, frame};
            check(viewer.append(std::span(&input, 1), f.error) == FeedResult::Accepted, "queue Trophy history");
        }
        for (unsigned ms = 0; ms < 900; ++ms)
            check(viewer.pulse(start + milliseconds(ms), f.error) != Work::Failed, "bounded standings playback");
        check(world.ticks == delay + 53 && world.shown.size() == 27, "rankings remain visible while catching up");
        auto now = start + milliseconds(900);
        if (delay) {
            const auto shown = world.shown.size();
            while (world.ticks < 220)
                check(viewer.approach_cutover(now, f.error) == Work::Ready, "return overrides standings delay");
            check(world.shown.size() == shown + 1 && world.shown.back() == 219, "return presents final tick");
        } else {
            now = start + seconds(2);
            for (unsigned i = 0; i < 100; ++i)
                check(viewer.pulse(now, f.error) == Work::Ready, "rankings delay is bounded even in a long menu");
            check(world.ticks == 153, "all intervening standings ticks executed");
        }
    }
    {
        // A late eight-seat viewer can stay over 150 frames behind through
        // a whole hub visit. A 130-tick standings screen may be entirely queued.
        Pictures world;
        world.schema_id = baseline.schema;
        world.bytes = baseline.state->size();
        ObserverPlayback viewer(world, baseline.match, digest, ObserverPlayback::LiveBufferFrames);
        const auto start = Clock::now();
        check(viewer.offer(baseline, f.error) && viewer.pulse(start, f.error) == Work::Ready, "late viewer admitted");
        unsigned next = 0;
        auto offer = [&] {
            ConfirmedFrame input;
            input.cursor = {91, next++};
            check(viewer.append(std::span(&input, 1), f.error) == FeedResult::Accepted, "queued viewer history");
        };
        while (next < 150)
            offer();
        for (unsigned i = 0; i < 130; ++i) {
            const auto now = start + std::chrono::milliseconds(8 * i);
            check(viewer.pulse(now, f.error) == Work::Ready, "late viewer advances through standings");
        }
        check(world.shown.size() == 10 && world.shown.front() == 0 && world.shown.back() == 117,
              "a queued standings screen gets periodic pictures");
        for (unsigned i = 0; i < 180; ++i) {
            offer();
            const auto now = start + std::chrono::milliseconds(1040 + 34 * i);
            check(viewer.pulse(now, f.error) == Work::Ready, "sustained spectator backlog advances");
        }
        check(world.shown.size() == 70 && world.shown.back() == 307 && viewer.view().queued == 20,
              "a slower spectator keeps seeing fresh pictures without draining the buffer");
        const auto prior = world.shown.size();
        for (unsigned i = 0; i < 20; ++i) {
            const auto now = start + std::chrono::milliseconds(8000 + 120 * i);
            check(viewer.approach_cutover(now, f.error) == Work::Ready, "confirmed seat change consumes backlog");
        }
        check(world.shown.size() == prior + 1 && world.shown.back() == next - 1 && viewer.caught_up({91, next}),
              "ordinary catch-up previews never expose an intermediate handback");
    }
    {
        Pictures world;
        world.schema_id = baseline.schema;
        world.bytes = baseline.state->size();
        ObserverPlayback viewer(world, baseline.match, digest, ObserverPlayback::LiveBufferFrames);
        const auto start = Clock::now();
        const auto tick = std::chrono::nanoseconds(1000000000 / 30);
        unsigned next = 0;
        auto feed = [&](unsigned count) {
            for (unsigned i = 0; i < count; ++i) {
                ConfirmedFrame input;
                input.cursor = {91, next++};
                check(viewer.append(std::span(&input, 1), f.error) == FeedResult::Accepted, "live viewer input");
            }
        };
        check(viewer.offer(baseline, f.error) && viewer.pulse(start, f.error) == Work::Ready, "viewer ready");
        feed(5);
        check(viewer.pulse(start, f.error) == Work::Pending && !world.ticks, "wait for six confirmed frames");
        feed(1);
        for (unsigned i = 0; i < 6; ++i)
            check(viewer.pulse(start + tick * i, f.error) == Work::Ready, "play every buffered frame");
        const auto before = start + tick * 6;
        check(viewer.pulse(before - std::chrono::milliseconds(1), f.error) == Work::Pending, "early empty poll");
        feed(1);
        check(viewer.pulse(before, f.error) == Work::Ready && world.shown.size() == 7, "no false rebuffer");
        const auto late = before + tick;
        check(viewer.pulse(late, f.error) == Work::Pending, "missed delivery waits for confirmed history");
        feed(3);
        check(viewer.pulse(late, f.error) == Work::Pending && world.ticks == 7, "rebuffer after a real gap");
        feed(12);
        for (unsigned i = 0; i < 5; ++i)
            check(viewer.pulse(late, f.error) == Work::Ready, "consume burst, one confirmed tick per pulse");
        check(viewer.view().queued == 10 && world.shown.size() == 7, "catch up above ten, preserve canonical ticks");
        check(viewer.pulse(late, f.error) == Work::Ready && world.shown.back() == 12, "publish near live");
        const Cursor cut{91, next};
        for (unsigned i = 0; i < 9; ++i) {
            check(!viewer.caught_up(cut), "no early handback");
            check(viewer.approach_cutover(late, f.error) == Work::Ready, "drain one confirmed handback tick");
        }
        check(viewer.caught_up(cut) && world.ticks == next && world.shown.size() == 9 && world.shown.back() == next - 1,
              "final confirmed handback picture");
        check(viewer.approach_cutover(late, f.error) == Work::Pending && world.ticks == next,
              "waiting for control cannot invent an extra tick");
    }
    for (unsigned mode = 0; mode < 3; ++mode) {
        Pictures world;
        world.schema_id = baseline.schema;
        world.bytes = baseline.state->size();
        ObserverPlayback viewer(world, baseline.match, digest, mode ? 45U : 0U);
        const auto now = Clock::now();
        check(viewer.offer(baseline, f.error), "offer handback test image");
        check(viewer.pulse(now, f.error) == Work::Ready, "admit handback test image");
        std::array<ConfirmedFrame, 4> frames{};
        for (unsigned i = 0; i < frames.size(); ++i)
            frames[i].cursor = {91, i};
        frames.back().scene_boundary = mode == 2;
        check(viewer.append(frames, f.error) == FeedResult::Accepted, "queue confirmed ticks");
        for (unsigned i = 0; i < frames.size(); ++i) {
            const auto result = mode ? viewer.approach_cutover(now, f.error)
                                     : viewer.pulse(now + std::chrono::milliseconds(40 * (i + 1)), f.error);
            check(result == Work::Ready && world.ticks == i + 1, "exactly one confirmed step per pulse");
        }
        if (mode == 0)
            check(world.shown == std::vector<unsigned>{0, 1, 2, 3}, "ordinary viewer cadence");
        else if (mode == 1)
            check(world.shown == std::vector<unsigned>{3}, "returning viewer publishes the final picture");
        else {
            check(viewer.view().phase == PlaybackPhase::SceneBoundary && world.shown.empty(), "no boundary draw");
            viewer.approach_cutover(now, f.error);
            check(world.scenes == 1 && world.ticks == 4, "scene prepared exactly once");
        }
        viewer.request_resync("missing test history");
        check(viewer.needs_baseline() && viewer.approach_cutover(now, f.error) != Work::Ready && world.ticks == 4,
              "a recovery request cannot create missing frames");
    }
}
void unrelated_viewer_at_return(bool lose_history) {
    HookFixture h;
    h.allow = true;
    auto& f = h.f;
    auto& runtime = *f.runtime;
    runtime.launch.adventure = true;
    check(f.hub->party.add(4, "Returning", {}, f.error), "register returning spectator");
    check(runtime.roster.replace_verified(f.hub->party.snapshot(), f.error), "observer knows the roster");
    f.initial();
    const auto now = Clock::now();
    check(runtime.playback.pulse(now, f.error) == Work::Ready, "unrelated spectator admitted");
    runtime.playback.pulse(now, f.error);
    runtime.active_transfer = 17;
    const Cursor at{91, 2};
    const auto changed = returned_roster(runtime.roster, 1, 4, at);
    check(bool(changed), "host handback roster");
    ConfirmedFeed feed;
    check(feed.baseline(f.baseline({91, 0})) == FeedResult::Accepted, "initial spectator stream");
    ConfirmedFrame frame{};
    frame.adventure_leases = true;
    frame.seat_leases = seat_leases(runtime.roster);
    frame.vacant_seats = 2;
    for (unsigned i = 0; i != at.frame; ++i) {
        frame.cursor = {91, i};
        check(feed.append(frame) == FeedResult::Accepted, "pre-return confirmed frame");
    }
    check(runtime.playback.append(feed.after({91, 0}, 1), f.error) == FeedResult::Accepted, "first queued frame");
    auto checkpoint = f.baseline(at);
    ++checkpoint.control_generation;
    auto jumped = feed;
    auto invalid = checkpoint;
    ++invalid.control_generation;
    check(jumped.baseline(invalid, true) == FeedResult::Accepted && !jumped.covers({91, 0}),
          "skip a generation and the old tail is discarded");
    check(feed.baseline(checkpoint, true) == FeedResult::Accepted && feed.covers({91, 0}),
          "one verified handback retains the covered tail");
    Write freeze;
    freeze.n('D', 1).n('P', 1).n('R', 1).n(2, 1).n(unsigned(Msg::Freeze), 1).n(runtime.match).n(4);
    freeze.at(at).n(1, 1).n(4);
    runtime.message(1, freeze.b, now);
    check(!runtime.can_follow_return(at, 3, *changed), "skipped release does not continue");
    check(!runtime.can_follow_return({92, 2}, 2, *changed), "scene change does not continue");
    if (lose_history)
        runtime.playback.request_resync("test history gap");
    const auto prior = runtime.playback.view().resyncs;
    f.go(at, 2, 1, *changed);
    check(runtime.watching() && !runtime.driver && runtime.controls == 2, "release grants no input to a bystander");
    if (lose_history) {
        check(!runtime.admitted_at && runtime.playback.needs_baseline(), "history gap still requires admission");
        return;
    }
    check(runtime.admitted_at && runtime.active_transfer == 17 && runtime.playback.view().queued == 1 &&
              runtime.playback.view().resyncs == prior,
          "unrelated viewer retains queued frame and transfer");
    frame.cursor = at;
    frame.vacant_seats = 0;
    frame.seat_leases = seat_leases(runtime.roster);
    check(feed.append(frame) == FeedResult::Accepted, "first confirmed frame for new lease");
    const auto batch = feed.after({91, 1}, 2);
    check(batch.size() == 2 && batch[0].vacant_seats == 2 && !batch[1].vacant_seats &&
              batch[0].seat_leases[1] + 1 == batch[1].seat_leases[1],
          "ordered frames retain distinct leases");
    check(runtime.playback.append(batch, f.error) == FeedResult::Accepted &&
              runtime.playback.view().received == Cursor{91, 3},
          "continuous delivery crosses cutover");
    // The next seat request must reference the newer generation. Verify that
    // playback actually consumes the retained, older frames before the new one.
    unsigned ticks = 0;
    f.world.on_tick = [&](std::uint32_t n) {
        check(n == ticks++, "in-order continuity through original and new lease");
        check(menu_pad::adventure_leases[1] == (n < 2 ? 1U : 2U), "lease changes only on the committed frame");
    };
    for (unsigned i = 0; i < 3; ++i)
        check(runtime.playback.approach_cutover(now, f.error) == Work::Ready, "catch up to subsequent proof");
    check(ticks == 3 && f.world.confirmed_count() == 3 && runtime.playback.view().next == Cursor{91, 3},
          "spectator reaches exact later cursor");
    const auto next = runtime.capture(runtime.playback.view().next);
    check(next.control_generation == 2, "later proof uses new control generation");
    runtime.ready(next);
    check(runtime.watching() && !runtime.driver && runtime.held && runtime.held->control_generation == 2,
          "later Ready is evidence only, never racing authority");
}
void occupied_adventure_exchange(bool advertise_first) {
    // Real Go packets for the outgoing driver, a bystander and the incoming watcher.
    Fixture outgoing(false, false, true, 0, 14, 4);
    Fixture peer(false, false, true, 0, 14, 4, 3);
    Fixture incoming(true, false, true, 0, 14, 4);
    for (auto* f : {&outgoing, &peer, &incoming}) {
        f->runtime->launch.adventure = true;
        f->initial();
    }
    auto authority = peer.hub->party;
    const auto exchange = [&](MemberId target, Cursor at, std::uint64_t generation) {
        auto& error = peer.error;
        const auto digest = peer.baseline(at).digest;
        check(authority.propose(1, 1, target, at, digest, error), "occupied proposal");
        const auto advertised = authority.snapshot();
        const auto proposal = *authority.snapshot().handover;
        for (auto id : proposal.required)
            check(authority.acknowledge(id, proposal.token, at, digest, error), "occupied proof");
        check(authority.transfer(1, at, error), "occupied transfer");
        for (auto* f : {&peer, &outgoing, &incoming}) {
            auto& r = *f->runtime;
            r.phase = PartyRuntime::Impl::Phase::Freeze;
            r.swap = {{1, target}};
            r.freeze = at.frame;
            f->world.committed = at.frame;
            r.held = f->baseline(at);
            r.frozen[r.local] = r.signature(*r.held);
            const bool advertised_before_go = (generation == 2) == advertise_first;
            if (advertised_before_go)
                check(r.roster.replace_verified(advertised, error), "receive proposal before Go");
            const auto reject = [&](PartySnapshot state) {
                try {
                    f->go(at, generation, 1, state);
                } catch (const std::runtime_error&) {
                    return true;
                }
                return false;
            };
            auto forged = authority.snapshot();
            ++forged.generation;
            check(reject(forged), "no skipped roster generation");
            forged = authority.snapshot();
            forged.members.front().name = "Changed";
            check(reject(forged), "no unrelated member changes");
            if (advertised_before_go) {
                const auto original = r.held->digest;
                r.held->digest[0] ^= 1;
                r.frozen[r.local] = r.signature(*r.held);
                check(reject(authority.snapshot()), "advertised proposal must match the frozen digest");
                r.held->digest = original;
            }
            r.frozen.clear();
            check(reject(authority.snapshot()), "no occupied swap without boundary proof");
            r.frozen[r.local] = r.signature(*r.held);
            r.neutral[1] = true;
            check(reject(authority.snapshot()), "no voluntary exchange on a retired seat");
            r.neutral[1] = false;
            f->go(at, generation, 1, authority.snapshot());
            check(r.roster.accepts(target, 1, generation, at) && r.controls == generation,
                  "occupied exchange installs only the next lease");
            check(!r.retired_drivers.active && !vacancy_mask(r.neutral), "no synthetic CPU retirement");
        }
        check(peer.runtime->port() == 2 && outgoing.runtime->watching() == (target == 5) &&
                  incoming.runtime->watching() == (target == 2),
              "both roles switch, third driver unaffected");
    };
    exchange(5, {91, 253}, 2);
    exchange(2, {91, 412}, 3);
}
void return_after_two_losses(bool later_choice) {
    unrelated_viewer_at_return(later_choice);
    // Only directory principals and the deterministic world are fixtures.
    // The production handler builds and processes the offer, proof and Go.
    Fixture h(false, true, true, 0, 14, 8);
    Fixture peer(false, false, true, 0, 14, 8);
    Fixture viewer(true, false, true, 0, 14, 8);
    auto& host = *h.runtime;
    auto& racer = *peer.runtime;
    auto& incoming = *viewer.runtime;
    host.launch.adventure = racer.launch.adventure = incoming.launch.adventure = true;
    h.world.scene.level = 3;
    h.world.scene.race_type = 0;
    host.activate({91, 0});
    peer.initial();
    namespace jv = dkr::runtime::netplay::jointventure;
    using H = jv::DriverHandoff;
    std::vector<std::uint8_t> memory(jv::ModelCache::extent);
    auto* ram = memory.data();
    auto ports = jv::identity_ports();
    H::Field field{};
    for (unsigned i = 0; i < 8; ++i) {
        const auto obj = jv::ModelCache::base + 0x1000 * (i + 1);
        field[i] = {obj, obj + 0x100, int(i), false};
    }
    H::reset(ram);
    h.world.on_tick = [&](std::uint32_t) {
        const auto mask = menu_pad::departed_drivers;
        const auto leases = menu_pad::adventure_leases;
        check(H::accepts(ram, 8, mask, leases), "simulation accepts confirmed physical leases");
        if (mask != dkr_eight_word(ram, DKR_EIGHT_JV_DEPARTED))
            check(H::transfer(ram, 8, ports, field, mask), "simulation applies the transfer");
        H::commit(ram, 8, mask, leases);
        check(H::valid(ram, 8, ports), "valid driver bindings after a tick");
    };
    auto tick = [&] {
        ex::TickOutput out{};
        check(host.offset && host.offset->tick(0, {}, out, h.error), "tick uses the live OffsetWorld scope");
    };
    tick();
    check(field[4].player == 4 && field[5].player == 5, "both live before departure");
    const auto now = Clock::now();
    auto& hub = *h.hub;
    hub.room_id = 100;
    hub.launch_serial = 8;
    for (unsigned p : {4, 5}) {
        const auto id = p + 1;
        hub.returns.admitted(id, {std::to_string(id), "profile-only", 1});
        hub.returns.retire(p, hub.party.snapshot().controls[p], hub.room_id, hub.launch_serial);
        hub.returns.forget(id);
        hub.departed[p] = id;
        host.neutral[p] = racer.neutral[p] = true;
        host.retired_drivers.active |= 1U << p;
        racer.retired_drivers.active |= 1U << p;
        tick();
        check(field[p].player == -1, "each retirement transfers to CPU");
    }
    auto& link = hub.peers.emplace_back();
    link.id = 9;
    const auto request = [&](unsigned port) {
        Write w;
        w.n('D', 1).n('P', 1).n('R', 1).n(2, 1).n(unsigned(Msg::Swap), 1).n(host.match).n(61);
        w.n(port, 1).n(9);
        host.message(9, w.b, now);
    };
    request(4);
    check(!hub.returns.pending(hub.party, 4, 100, 8), "no seat by number");
    hub.returns.admitted(9, {"5", "profile-only", 1});
    request(5);
    check(!hub.returns.pending(hub.party, 5, 100, 8), "second owner is different");
    const auto relay = [&](Fixture& from, Fixture& to, Msg type) {
        for (const auto& queue : from.hub->outgoing)
            for (const auto& item : queue)
                if (item.target == to.hub->local && item.bytes.size() >= 21 && item.bytes[4] == unsigned(type)) {
                    if (type == Msg::ReturnChoice) {
                        using dkr::runtime::spectators::observer_runtime_message;
                        check(observer_runtime_message(item.bytes), "observer transport routes the real return choice");
                        auto bad = item.bytes;
                        bad[4] = unsigned(Msg::Input);
                        check(!observer_runtime_message(bad), "observers cannot send input");
                        bad[4] = unsigned(Msg::ReturnOfferView);
                        check(!observer_runtime_message(bad), "observers cannot issue offers");
                        bad = item.bytes;
                        bad[21] = 8;
                        check(!observer_runtime_message(bad), "invalid return port");
                        bad = item.bytes;
                        bad.back() = 3;
                        check(!observer_runtime_message(bad), "invalid return choice");
                        bad.pop_back();
                        check(!observer_runtime_message(bad), "truncated return choice");
                    }
                    to.runtime->message(from.hub->local, item.bytes, now);
                    return true;
                }
        return false;
    };
    register_owned_observer(&viewer.world,
                            {&viewer, [](void*, Cursor, std::string&) { return Work::Ready; },
                             [](void* ptr, const Baseline& b, std::string& error) {
                                 auto& w = static_cast<Fixture*>(ptr)->world;
                                 if (!b.state || b.next.frame != w.committed || b.digest != digest(*b.state))
                                     return false;
                                 return w.restore(*b.state, error);
                             },
                             [](void*) -> std::uint32_t { return 0; }, [](void*, bool) {}});
    viewer.initial();
    check(incoming.playback.pulse(now, viewer.error) == Work::Ready, "viewer admitted the real offered baseline");
    unregister_owned_observer(&viewer.world);
    host.return_notices(now);
    check(!relay(h, viewer, Msg::ReturnOfferView), "no return before spectator baseline");
    auto& d = host.deliveries[9];
    d.admitted = true;
    d.sent = {91, 0};
    const auto later = now + std::chrono::seconds(3);
    host.return_notices(later);
    check(relay(h, viewer, Msg::ReturnOfferView), "host only offers verified seat to eligible viewer");
    const auto recovery = viewer.hub->recovery;
    check(recovery.port == 4 && recovery.epoch == 91 && recovery.lease == 1 && recovery.race, "matching offer");
    auto stale = recovery;
    ++stale.lease;
    check(!party_choose_return(&viewer, stale, false), "no wrong lease");
    check(party_choose_return(&viewer, recovery, later_choice), "owner asks for seat");
    check(!party_choose_return(&viewer, recovery, false), "no duplicate");
    const auto discard = [&](Fixture& f, Msg type) {
        unsigned count = 0;
        for (auto& queue : f.hub->outgoing)
            for (auto it = queue.begin(); it != queue.end();) {
                if (it->bytes.size() >= 21 && it->bytes[4] == unsigned(type)) {
                    f.hub->outgoing_bytes -= it->bytes.size();
                    ++count;
                    it = queue.erase(it);
                } else
                    ++it;
            }
        return count;
    };
    incoming.return_notices(now);
    check(discard(viewer, Msg::ReturnChoice) == 1, "lose first control message");
    incoming.return_notices(now + std::chrono::milliseconds(999));
    check(!discard(viewer, Msg::ReturnChoice), "no flood between retries");
    incoming.return_notices(now + std::chrono::seconds(1));
    check(relay(viewer, h, Msg::ReturnChoice), "return choice roundtrip after loss");
    check(hub.returns.pending(hub.party, 4, 100, 8).has_value(), "host validated the choice");
    check(discard(viewer, Msg::ReturnChoice) == 1, "single retry");
    discard(h, Msg::ReturnOfferView);
    host.return_notices(later + std::chrono::seconds(2));
    check(relay(h, viewer, Msg::ReturnOfferView), "host acknowledges choice");
    incoming.return_notices(now + std::chrono::seconds(2));
    check(!viewer.hub->requested_recovery.choice && !discard(viewer, Msg::ReturnChoice), "stop on acknowledgement");
    viewer.hub->requested_recovery = recovery;
    viewer.hub->requested_recovery.choice = 1;
    viewer.hub->recovery = recovery;
    viewer.hub->recovery.expires += std::chrono::seconds(5);
    incoming.return_notices(recovery.expires);
    check(!viewer.hub->requested_recovery.choice && !discard(viewer, Msg::ReturnChoice),
          "fresh offer does not refresh an expired request");
    const auto epoch = later_choice ? 92U : 91U;
    if (later_choice) {
        host.consider_return(now);
        check(!host.swap && field[4].player == -1 && field[5].player == -1, "both CPUs until the boundary");
        check(!hub.returns.ready(hub.party, 4, 100, 8, 91), "choice remains deferred through current race");
        host.activate({epoch, 0});
        racer.activate({epoch, 0});
        incoming.activate({epoch, 0});
        host.deliveries[9].sent = {epoch, 0};
    }
    host.deliveries[9].admitted = false;
    host.consider_return(now);
    check(!host.swap && host.neutral[4], "viewer has not caught up");
    host.deliveries[9].admitted = true;
    host.consider_return(now);
    check(host.swap && host.restoring, "agreed departure eligible for proof");
    const Cursor at{epoch, host.freeze};
    incoming.ready(viewer.baseline({epoch, 0}));
    check(relay(h, peer, Msg::Freeze) && relay(h, viewer, Msg::Freeze), "freeze offered");
    check(racer.swap && incoming.swap && racer.freeze == at.frame && incoming.freeze == at.frame, "freeze arrived");
    // Position the synthetic world at the requested cutover. Keep production
    // digest checks, guest admission and input fencing intact.
    for (auto* f : {&h, &peer, &viewer}) {
        auto& r = *f->runtime;
        f->world.committed = at.frame;
        r.held = f->baseline(at);
        r.frozen[r.local] = r.signature(*r.held);
    }
    viewer.hub->outgoing = {};
    incoming.ready(viewer.baseline(at));
    check(relay(viewer, h, Msg::Ready) && host.viewer_proof, "real spectator proof delivered");
    host.swap_step(now);
    check(host.neutral[4] && !host.roster.find(9)->port, "waiting for surviving driver");
    for (unsigned id : {2, 3, 4, 7, 8}) {
        Write ack;
        ack.n('D', 1).n('P', 1).n('R', 1).n(2, 1).n(unsigned(Msg::Frozen), 1).n(host.match).n(63);
        ack.at(at).data(racer.frozen.at(2));
        host.message(id, ack.b, now);
    }
    host.swap_step(now);
    check(!host.neutral[4] && host.neutral[5] && !hub.departed[4] && hub.departed[5] == 6, "one restored");
    check(relay(h, peer, Msg::Go) && relay(h, viewer, Msg::Go), "go delivered");
    for (auto* f : {&h, &peer, &viewer}) {
        auto& r = *f->runtime;
        check(r.next() == at && r.controls == 2 && r.roster.accepts(9, 4, 2, at), "same cursor and lease");
        check(!r.roster.accepts(5, 4, 1, at) && !r.neutral[4] && r.neutral[5], "stale control fenced");
        r.retired_drivers.begin_scene();
        check(r.retired_drivers.mask(0) == 32, "only second replacement survives scene change");
    }
    check(!incoming.watching() && incoming.port() == 4, "viewer owns original port");
    tick();
    check(field[4].player == 4 && field[5].player == -1, "only P5 resumes driving");
    check(H::generation(ram, 4) == 2 && H::generation(ram, 5) == 1, "only P5 changes generation");
    std::cout << "Trophy fixture: 8 ports, P5 " << (later_choice ? "deferred" : "immediate") << " at epoch " << at.epoch
              << ", frame " << at.frame << ", P6 CPU\n";
}
void replacement_input() {
    // A real PartyRuntime with the project's deterministic synthetic world.
    // The departing racer was already neutralised by the quorum.
    Fixture racer(false, false, true, 0, 20, 8, 2);
    racer.initial();
    auto& owner = *racer.runtime;
    owner.local_admission = true;
    owner.neutral[7] = owner.neutral[6] = true;
    auto state = owner.roster.snapshot();
    const auto old = state.controls[7];
    const Cursor at{91, 350};
    const auto issued = owner.controls;
    auto& slot = state.controls[7];
    ++state.generation;
    ++slot.generation;
    slot.member = 9;
    slot.starts = at;
    for (auto& member : state.members) {
        if (member.id == 9) {
            member.role = Role::Racer;
            member.port = 7;
        }
    }
    std::erase_if(state.members, [](const auto& m) { return m.id == 8; });
    owner.phase = decltype(owner.phase)::Freeze;
    owner.freeze = at.frame;
    owner.swap = {{7, 9}};
    racer.world.committed = at.frame;
    owner.held = racer.baseline(at);
    owner.frozen[owner.local] = owner.signature(*owner.held);
    for (unsigned bad = 0; bad < 6; ++bad) {
        auto invalid = state;
        if (bad == 0)
            invalid.controls[7].starts.frame++;
        if (bad == 1)
            ++invalid.controls[7].generation;
        if (bad == 2)
            owner.held.reset();
        if (bad == 3)
            owner.swap.reset();
        if (bad == 5)
            owner.frozen.clear();
        bool rejected = false;
        try {
            racer.go(at, issued + (bad == 4 ? 2 : 1), 1, invalid);
        } catch (const std::runtime_error&) {
            rejected = true;
        }
        check(rejected && owner.neutral[7] && owner.controls == issued && owner.roster.snapshot().controls[7] == old,
              "bad cutover must not change ownership");
        owner.held = racer.baseline(at);
        owner.frozen[owner.local] = owner.signature(*owner.held);
        owner.swap = {{7, 9}};
    }
    racer.go(at, issued + 1, 1, state);
    check(owner.controls == issued + 1 && owner.next() == at, "release at the agreed boundary");
    check(!owner.roster.accepts(old.member, 7, old.generation, at), "old driver retired");
    check(!owner.roster.accepts(9, 7, slot.generation, {91, 349}), "too early");
    check(owner.roster.accepts(9, 7, slot.generation, at), "viewer is a racer starting at the boundary");
    check(!owner.neutral[7], "successful takeover retires neutral input");
    check(owner.neutral[6], "unrelated vacant port must stay neutral");
    Fixture incoming(true, false, true, 0, 20, 8, 9);
    incoming.initial();
    auto& player = *incoming.runtime;
    check(player.watching() && !player.driver, "incoming client begins read-only");
    player.sample({0x8000, 20, 0}, 0);
    check(player.local_history.empty(), "no controller while watching");
    incoming.world.committed = at.frame;
    player.ready(incoming.baseline(at));
    incoming.go(at, issued + 1, 1, state);
    check(player.driver && !player.watching() && player.port() == 7, "spectator promoted at exact boundary");
    player.sample({0x8000, 58, 0}, at.frame);
    const auto count = owner.accepted_inputs;
    for (const auto& queue : incoming.hub->outgoing)
        for (const auto& packet : queue)
            if (packet.bytes.size() > 4 && packet.bytes[4] == unsigned(Msg::LiveInputs)) {
                owner.message(1, packet.bytes, Clock::now());
                owner.message(1, packet.bytes, Clock::now());
            }
    check(owner.accepted_inputs == count + 1, "only one copy of the new control sample accepted");
    check(packed(owner.inputs.at({at.frame, 7}).first).stick_x == 58, "new driver can steer");
    owner.neutral[7] = true;
    racer.go(at, issued + 1, 1, state);
    check(owner.neutral[7], "delayed duplicate must never clear a newer loss");
}
void bounded_failure() {
    HookFixture h;
    const auto now = Clock::now();
    for (unsigned attempt = 1; attempt <= 5; ++attempt) {
        h.offer(92);
        const bool running = h.f.runtime->pulse(now + std::chrono::milliseconds(attempt * 10), {}, h.f.error);
        check(running == (attempt < 5), "Only five failed spectator admissions are allowed");
        check(h.f.runtime->observer_retry.failures() == attempt, "Handler must count actual admission failures");
        check(!h.f.runtime->driver && h.f.world.committed == 0, "Failed watcher must not simulate racing input");
        check(h.f.hub->enabled && !h.f.hub->stopping, "Watcher recovery must not close the racing lobby");
    }
    check(h.f.error.find("synthetic permanent admission rejection") != std::string::npos,
          "Final failure must retain concrete restore reason");
}
void next_scene_during_decode() {
    Fixture f(true);
    auto& receiver = *f.runtime;
    const auto now = Clock::now();
    auto send = [&](Msg type, const Bytes& body) {
        Write p;
        p.n('D', 1).n('P', 1).n('R', 1).n(2, 1).n(unsigned(type), 1).n(receiver.match).n(99).data(body);
        receiver.message(1, p.b, now);
    };
    auto acknowledgements = [&] {
        unsigned count = 0;
        for (const auto& queue : f.hub->outgoing)
            for (const auto& item : queue)
                if (item.bytes.size() >= 5 && item.bytes[4] == unsigned(Msg::OfferAck))
                    ++count;
        return count;
    };
    auto state = f.baseline({98, 0});
    state.state = std::make_shared<Bytes>(64 * 1024, 5);
    state.digest = digest(*state.state);
    CheckpointSender sender;
    check(sender.begin(12, std::make_shared<const Baseline>(state)), "new scene sender");
    std::promise<Baseline> previous;
    receiver.decoding = previous.get_future();
    const auto offer = encode_offer(sender.offer());
    send(Msg::Offer, offer);
    send(Msg::Offer, offer);
    check(receiver.receiving && receiver.active_transfer == 12, "hold the validated incoming offer");
    check(acknowledgements() == 0, "do not acknowledge while chunks would be discarded");
    previous.set_value(f.baseline({97, 0}));
    receiver.transfer(now);
    check(acknowledgements() == 1 && !receiver.decoding.valid(), "accept once as soon as the decoder is free");
    check(!receiver.held, "do not install the superseded rankings snapshot");
    const auto chunk = sender.next_chunk();
    check(chunk.has_value(), "first chunk available");
    send(Msg::Chunk, encode_chunk(*chunk));
    check(receiver.receiver.received_bytes() == chunk->bytes.size(), "first reliable chunk survives scene overlap");
    send(Msg::Offer, offer);
    check(acknowledgements() == 2 && receiver.receiver.received_bytes() == chunk->bytes.size(),
          "later retries acknowledge without resetting the verified progress");
    check(!receiver.driver && receiver.watching(), "transfer acknowledgement does not grant racer control");
}

void rankings_during_next_checkpoint() {
    using namespace std::chrono;
    const auto exercise = [](unsigned menu, unsigned tail, Cursor next, bool retain, int shown = 18, int target = 35) {
        HookFixture h;
        h.allow = true;
        auto& f = h.f;
        auto& viewer = *f.runtime;
        f.world.scene.menu = true;
        f.world.scene.menu_id = menu;
        const auto start = Clock::now();
        h.offer(97);
        check(viewer.pulse(start, {}, f.error), "admit a spectator on the Trophy table");
        const auto append = [&](unsigned first, unsigned end) {
            for (unsigned i = first; i < end; ++i) {
                ConfirmedFrame frame;
                frame.cursor = {97, i};
                check(viewer.playback.append(std::span(&frame, 1), f.error) == FeedResult::Accepted,
                      "admit a contiguous spectator tick");
            }
        };
        append(0, shown + tail);
        for (int i = 1; i <= shown; ++i)
            check(viewer.pulse(start + milliseconds(34 * i), {}, f.error), "reach the observed viewer cursor");
        check(f.world.committed == unsigned(shown) && viewer.playback.view().phase == PlaybackPhase::CatchingUp,
              "late viewer is still catching up");
        viewer.activate(next);
        check(viewer.draining_previous_scene == retain,
              "preserve only short, confirmed, immediately preceding rankings");
        if (!retain) {
            check(viewer.playback.needs_baseline(), "other transitions still require a fresh baseline");
            return;
        }
        for (int i = shown + 1; i <= target; ++i)
            check(viewer.pulse(start + milliseconds(34 * i), {}, f.error), "continue the admitted table");
        check(f.world.committed == unsigned(target) && viewer.draining_previous_scene && !viewer.simulating(),
              "the old Trophy scene advances while the spectator waits for the next checkpoint");
        std::promise<Baseline> baseline;
        viewer.decoding = baseline.get_future();
        baseline.set_value(f.baseline(next));
        check(viewer.pulse(start + milliseconds(34 * (target + 1)), {}, f.error) && !viewer.draining_previous_scene &&
                  viewer.playback.view().next == next && f.world.committed == 0,
              "a verified new baseline supersedes the old table immediately");
    };
    exercise(21, 115, {98, 0}, true);
    // Model the later viewer at 66, with all 235 intermission frames available.
    exercise(21, 235 - 66, {98, 0}, true, 66, 120);
    exercise(21, 240, {98, 0}, true);
    exercise(21, 241, {98, 0}, false);
    exercise(20, 115, {98, 0}, false);
    exercise(21, 115, {99, 0}, false);
    exercise(21, 115, {97, 48}, false);
}
void recovery_and_progress() {
    HookFixture h;
    const auto now = Clock::now();
    h.offer(92);
    check(h.f.runtime->pulse(now, {}, h.f.error), "First failure is recoverable");
    check(h.f.runtime->observer_retry.failures() == 1, "Failed admission counted");
    h.allow = true;
    h.offer(92);
    check(h.f.runtime->pulse(now + std::chrono::milliseconds(10), {}, h.f.error),
          "Verified baseline admission should recover");
    check(h.f.runtime->observer_retry.failures() == 1, "Admission alone must not reset the failure streak");
    std::array<ConfirmedFrame, 45> frames{};
    for (unsigned i = 0; i < frames.size(); ++i)
        frames[i].cursor = {92, i};
    check(h.f.runtime->playback.append(std::span(frames).first(30), h.f.error) == FeedResult::Accepted &&
              h.f.runtime->playback.append(std::span(frames).subspan(30), h.f.error) == FeedResult::Accepted,
          "Confirmed history appended");
    check(h.f.runtime->pulse(now + std::chrono::milliseconds(20), {}, h.f.error),
          "Recovered watcher must consume confirmed frame");
    check(h.f.world.committed == 1 && h.f.runtime->observer_retry.failures() == 0,
          "Only committed playback clears failure streak");
    check(h.f.runtime->observer_render_epoch == 92, "First live frame is diagnosed once per epoch");
    check(!h.f.runtime->driver && !h.f.runtime->simulating(), "Recovered watcher does not become a racer");
}
} // namespace
} // namespace dkr::runtime::spectators
int main() {
    using namespace dkr::runtime::spectators;
    try {
        bounded_picture_budget();
        confirmed_handback_pictures();
        rankings_during_next_checkpoint();
        hosted_departure();
        staggered_departures();
        simultaneous_scene_requests();
        voluntary_rotation();
        game_select_handoff();
        occupied_adventure_exchange(false);
        occupied_adventure_exchange(true);
        return_after_two_losses(false);
        return_after_two_losses(true);
        next_scene_during_decode();
        replacement_input();
        bounded_failure();
        recovery_and_progress();
        std::cout << assertions
                  << " spectator handler checks passed; actual party handler with synthetic owner hooks.\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "SPECTATOR HANDLER FAILURE: " << e.what() << '\n';
        return 1;
    }
}
