#include "party_runtime_fixture.hpp"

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
        check(rejected && owner.neutral[7] && owner.controls == issued &&
                  owner.roster.snapshot().controls[7] == old, "bad cutover must not change ownership");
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
        voluntary_rotation();
        game_select_handoff();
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
