#include "admission_retry.hpp"
#include <cstdio>
#include <party_release.hpp>
#include "rollback_policy.hpp"
#include "party_runtime.hpp"
#include "online_stability/tap_prediction.hpp"
#include "confirmed_observer.hpp"
#include "online_presentation/adaptive_picture.hpp"
#include "online_presentation/forward_ticks.hpp"
#include "online_stability/response_trace.hpp"
#include "netplay/authoritative_state_codec.hpp"
#include "netplay/experimental_checkpoint_hash.hpp"
#include "netplay/legacy_identity.hpp"
#include "netplay/session_links/menu_control.hpp"
#include "netplay/failure_recorder.hpp"
#include "netplay/state_cross_check.hpp"
#include "mods/sdk2_bridge.hpp"
#include "online_stability/live_delay.hpp"
#include "online_stability/input_trace.hpp"
#include "netplay/experimental_performance.hpp"
#include "online_stability/live_inputs.hpp"
#include <algorithm>
#include <future>
#include <set>
#include <stdexcept>
#include <utility>
#include <tuple>

namespace dkr::runtime::spectators {
namespace ex = net::experimental;
namespace {
using Bytes = std::vector<std::uint8_t>;
using Lane = net::TransportTrafficClass;
constexpr auto Tick = std::chrono::nanoseconds(1000000000 / 30);

// Confirmation can arrive in batches. Timestamp each advance at observation
// time and report the slowest real 300-frame window, including time stalled.
// A menu, new epoch or seat release starts a separate series.
struct ConfirmedPace {
    using Time = std::chrono::steady_clock::time_point;
    std::array<Time, 301> times{};
    std::uint32_t last = 0, count = 0;
    Time report_at{};
    double slowest = 0.;
    void reset() {
        count = 0;
        slowest = 0.;
    }
    void observe(std::uint64_t epoch, std::uint32_t frame, Time now) {
        if (!count || frame < last || frame - last > 300) {
            last = frame;
            count = 1;
            times[last % times.size()] = now;
            slowest = 0.;
            report_at = now;
            return;
        }
        if (last == frame)
            return;
        while (last < frame) {
            ++last;
            times[last % times.size()] = now;
            if (count < times.size())
                ++count;
            if (count < times.size())
                continue;
            const double elapsed = std::chrono::duration<double>(now - times[(last - 300) % times.size()]).count();
            if (elapsed <= 0.)
                continue;
            const double hz = 300. / elapsed;
            slowest = slowest > 0. ? std::min(slowest, hz) : hz;
            if (now >= report_at && last == frame) {
                std::fprintf(stderr, "[party][official-pace] epoch=%llu frame=%u confirmed-300-hz=%.3f min-hz=%.3f\n",
                             static_cast<unsigned long long>(epoch), last, hz, slowest);
                report_at = now + std::chrono::seconds(5);
            }
        }
    }
};
enum class Msg : std::uint8_t {
    Hello = 1,
    Offer,
    Chunk,
    Ready,
    Go,
    Input,
    Frames,
    Scene,
    Prepare,
    Prepared,
    Freeze,
    Frozen,
    Swap,
    Cancel,
    Need,
    OfferAck,
    FrameAck,
    Progress,
    LiveInputs,
    InputReceipt,
    // Only sent in lobbies that span CPU architectures (or when a self-test
    // forces the check); older builds ignore unknown types in message().
    StateHash,
    Desync,
    LocalAdmission,
    NeutralProposal,
    NeutralProof,
    NeutralCommit,
    CourseReport, // Optional observation to official coordinators only.
    StartProgress = 28,
    ProvidePlayback = 29,
    WatchCoordinator = 30,
    ReturnOfferView = 31,
    ReturnChoice = 32
};
struct Write {
    Bytes b;
    Write& n(std::uint64_t v, unsigned count = 8) {
        for (unsigned i = 0; i < count; ++i)
            b.push_back(std::uint8_t(v >> (8 * i)));
        return *this;
    }
    Write& at(Cursor c) {
        return n(c.epoch).n(c.frame, 4);
    }
    Write& data(std::span<const std::uint8_t> v) {
        b.insert(b.end(), v.begin(), v.end());
        return *this;
    }
};
struct Read {
    std::span<const std::uint8_t> b;
    std::size_t pos = 0;
    std::uint64_t n(unsigned count = 8) {
        if (count > 8 || count > b.size() - pos)
            throw std::runtime_error("Truncated party runtime message.");
        std::uint64_t v = 0;
        for (unsigned i = 0; i < count; ++i)
            v |= std::uint64_t(b[pos++]) << (8 * i);
        return v;
    }
    Cursor at() {
        const auto epoch = n();
        return {epoch, std::uint32_t(n(4))};
    }
    Digest hash() {
        Digest v{};
        for (auto& c : v)
            c = std::uint8_t(n(1));
        return v;
    }
    std::span<const std::uint8_t> rest() {
        const auto tail = b.subspan(pos);
        pos = b.size();
        return tail;
    }
    void end() {
        if (pos != b.size())
            throw std::runtime_error("Trailing party runtime message data.");
    }
};
net::PackedInput packed(PortInput p) {
    return {p.buttons, p.x, p.y, p.accelerator, p.brake, p.driving_flags};
}
PortInput portable(net::PackedInput p) {
    return {p.buttons, p.stick_x, p.stick_y, p.accelerator, p.brake, p.driving_flags};
}
dkr::sdk2::Command command(std::span<const std::uint8_t> bytes) {
    dkr::sdk2::Command c;
    if (bytes.empty())
        return c;
    if (bytes.size() != 64)
        throw std::runtime_error("Invalid confirmed development command.");
    Read r{bytes};
    for (auto& w : c.words)
        w = std::uint32_t(r.n(4));
    return c;
}
Bytes command_bytes(const dkr::sdk2::Command& c) {
    if (c.empty())
        return {};
    Write w;
    for (auto v : c.words)
        w.n(v, 4);
    return w.b;
}
// Rebase only the driver's relative history cursor. Guest clocks, sidecar
// cursors, SDK commands and irreversible effects keep their actual frame.
namespace menu_pad = dkr::runtime::netplay::links::menu_control;
unsigned vacancy_mask(const std::array<bool, RacingPorts>& neutral) {
    unsigned mask = 0;
    for (unsigned i = 0; i < RacingPorts; ++i)
        if (neutral[i])
            mask |= 1U << i;
    return mask;
}
// Set the gameplay handoff beyond the last frame any peer could already
// have predicted. Late confirmation, replay and spectators see the same tick.
struct AdventureRetirements {
    std::array<std::uint64_t, RacingPorts> first{};
    unsigned active = 0;
    void begin_scene() {
        for (unsigned p = 0; p < RacingPorts; ++p)
            if (first[p])
                active |= 1U << p;
        first.fill(0);
    }
    void schedule(unsigned port, std::uint32_t at, unsigned window) {
        first[port] = std::uint64_t(at) + window + 1U;
    }
    unsigned mask(std::uint32_t frame) const {
        unsigned result = active;
        for (unsigned p = 0; p < RacingPorts; ++p)
            if (first[p] && frame >= first[p])
                result |= 1U << p;
        return result;
    }
};
menu_pad::SeatLeases seat_leases(const Party& roster) {
    menu_pad::SeatLeases result{};
    for (unsigned p = 0; p < RacingPorts; ++p)
        result[p] = roster.snapshot().controls[p].generation;
    return result;
}
class OffsetWorld final : public ex::Simulation {
    ex::OwnedGame& w_;
    std::uint32_t base_;
    const std::uint8_t& picker_;
    const Party& roster_;
    const std::array<bool, RacingPorts>& neutral_;
    const AdventureRetirements& retired_;
    const bool adventure_;

  public:
    OffsetWorld(ex::OwnedGame& w, std::uint32_t base, const std::uint8_t& picker,
                const std::array<bool, RacingPorts>& neutral, const Party& roster, const AdventureRetirements& retired,
                bool adventure)
        : w_(w), base_(base), picker_(picker), roster_(roster), neutral_(neutral), retired_(retired),
          adventure_(adventure) {}
    ex::SimulationContract contract() const override {
        return w_.contract();
    }
    bool requires_confirmed_tick() const override {
        return w_.requires_confirmed_tick();
    }
    std::uint8_t input_dependencies() const override {
        menu_pad::PickerScope scope(picker_, picker_ ? vacancy_mask(neutral_) : retired_.mask(base_),
                                    seat_leases(roster_), adventure_);
        return w_.input_dependencies();
    }
    ex::RestoreStep prepare_tick(std::uint64_t e, std::uint32_t f, bool agreed, std::string& s) override {
        return w_.prepare_tick(e, base_ + f, agreed, s);
    }
    bool capture(std::span<std::uint8_t> b, std::string& s) override {
        return w_.capture(b, s);
    }
    bool capture_slot(std::span<std::uint8_t> b, online_stability::CaptureStamp& stamp, std::string& s) override {
        return w_.capture_slot(b, stamp, s);
    }
    bool restore_slot(std::span<const std::uint8_t> bytes, const dkr::online_stability::MirrorStamp& stamp,
                      std::string& error) override {
        return w_.restore_slot(bytes, stamp, error);
    }
    bool restore(std::span<const std::uint8_t> b, std::string& s) override {
        return w_.restore(b, s);
    }
    ex::RestoreStep prepare_restore(std::uint64_t e, std::uint32_t f, std::string& s) override {
        return w_.prepare_restore(e, base_ + f, s);
    }
    bool development_command(std::uint64_t e, std::uint32_t f, const dkr::sdk2::Command& c, std::string& s) override {
        return w_.development_command(e, base_ + f, c, s);
    }
    bool tick(std::uint32_t f, const net::FrameInputs& i, ex::TickOutput& o, std::string& s) override {
        menu_pad::PickerScope scope(picker_, picker_ ? vacancy_mask(neutral_) : retired_.mask(base_ + f),
                                    seat_leases(roster_), adventure_);
        return w_.tick(base_ + f, i, o, s);
    }
    bool commit(std::uint64_t e, std::uint32_t f, std::span<const std::uint8_t> b, bool boundary,
                std::string& s) override {
        return w_.commit(e, base_ + f, b, boundary, s);
    }
};
class WatchingWorld final : public ObserverWorld {
    ex::OwnedGame& w_;
    bool ready_ = false;

  public:
    explicit WatchingWorld(ex::OwnedGame& w) : w_(w) {}
    std::uint64_t schema() const override {
        return w_.contract().schema;
    }
    std::size_t state_bytes() const override {
        return w_.contract().state_bytes;
    }
    Work retire(Cursor c, std::string& e) override {
        return retire_owned_observer(&w_, c, e);
    }
    bool admit(const Baseline& b, std::string& e) override {
        ready_ = false;
        return admit_owned_observer(&w_, b, e);
    }
    Work prepare(const ConfirmedFrame& f, std::string& e) override {
        const auto step = w_.prepare_tick(f.cursor.epoch, f.cursor.frame, true, e);
        return step == ex::RestoreStep::Ready     ? Work::Ready
               : step == ex::RestoreStep::Pending ? Work::Pending
                                                  : Work::Failed;
    }
    bool tick_and_commit(const ConfirmedFrame& f, std::string& e) override {
        menu_pad::PickerScope scope(f.game_select_owner, f.vacant_seats, f.seat_leases, f.adventure_leases);
        net::FrameInputs inputs{};
        for (unsigned i = 0; i < RacingPorts; ++i)
            inputs[i] = packed(f.inputs[i]);
        ex::TickOutput output;
        if (!w_.development_command(f.cursor.epoch, f.cursor.frame, command(f.command), e) ||
            !w_.tick(f.cursor.frame, inputs, output, e) || output.confirmation_required ||
            output.scene_boundary != f.scene_boundary ||
            !w_.commit(f.cursor.epoch, f.cursor.frame, output.effects, output.scene_boundary, e))
            return false;
        ready_ = !output.scene_boundary;
        return true;
    }
    bool publish(Cursor c, std::string& e) override {
        return !ready_ || w_.publish_current(c.epoch, c.frame, e);
    }
    bool trophy_rankings() const override {
        constexpr auto TrophyRaceRankings = 21U;
        const auto scene = w_.scene_view();
        return scene.menu && scene.menu_id == TrophyRaceRankings;
    }
    // Watchers do not vote or load ahead of the host's agreed new scene. A new
    // host checkpoint admits the fully constructed scene transaction instead.
    Work prepare_scene(Cursor, std::string&) override {
        return Work::Ready;
    }
};
} // namespace
struct PartyRuntime::Impl {
    const void* key;
    ex::OwnedGame& world;
    ex::PresentationMailbox& box;
    net::LaunchDescriptor launch;
    std::uint8_t picker = launch.game_select_owner;
    HashState hash;
    dkr::online_stability::LiveDelay live_delay;
    bool delay_network_wait = false;
    dkr::online_stability::PacingTrace pacing;
    // Scratch stays private until a new baseline is sealed. Both sides
    // still revalidate the boundary after the renderer drains.
    Bytes transition;
    Clock::time_point voted_at{}, prepared_at{};
    dkr::online_stability::PeerClock peer_clock;
    std::optional<dkr::online_stability::RaceClock> race_clock;
    std::function<net::PackedInput()> deadline_input;
    Clock::time_point schedule_now{};
    Clock::time_point clock_report_at{};
    ex::Step last_step = ex::Step::WaitingForLocalInput;
    unsigned delay_fill = 0;
    dkr::runtime::online_presentation::PictureBudget picture_budget;
    dkr::runtime::online_presentation::OfficialDrawBudget official_draw;
    ConfirmedPace confirmed_pace;
    bool official_eight() const {
        return local_admission && launch.player_count == RacingPorts && race_clock.has_value();
    }
    dkr::online_stability::CorrectionBatch correction_batch;
    std::uint32_t retired_repairs = 0;
    std::optional<Cursor> deferred_picture;
    std::shared_ptr<PartyLink> hub;
    MemberId local = 0, host = 0;
    bool authority = false, started = false, go = false;
    bool local_admission = false;
    bool providing = false, coordinator_viewer = false;
    struct Outstanding {
        Bytes packet;
        Clock::time_point sent;
    };
    std::map<std::uint32_t, Outstanding> outstanding;
    void stop_providing() {
        if (!providing)
            return;
        providing = false;
        outstanding.clear();
        deliveries.erase(host);
        needing.erase(host);
        feed.clear();
        encoded.reset();
        encode_pending.reset();
    }
    struct NeutralVote {
        Cursor at;
        unsigned owner;
        std::uint64_t lease;
        std::optional<std::uint64_t> proof;
        Clock::time_point expires;
    };
    std::optional<NeutralVote> vote;
    std::optional<Clock::time_point> departure_deadline;
    // A dropped peer cannot acknowledge the transfer of another dropped
    // controller. Only the host link's authenticated retirement counts here.
    // Waiting for a proof and retiring a simulated port are separate steps.
    std::array<MemberId, RacingPorts> leaving{};
    bool left_session(MemberId id) const {
        if (!id || id == host || !server() || !private_adventure())
            return false;
        const auto* member = roster.find(id);
        return member && member->role == Role::Racer && member->port && *member->port < launch.player_count &&
               leaving[*member->port] == id && roster.snapshot().controls[*member->port].member == id;
    }
    std::map<MemberId, std::uint64_t> departure_proofs;
    bool private_adventure() const {
        return launch.adventure && !launch.development && !launch.game_select_owner && !local_admission &&
               !coordinator_viewer;
    }
    bool hosted_adventure() const {
        return private_adventure() && !watching() && driver && phase == Phase::Running && !swap;
    }
    bool retired_port(unsigned p) const {
        return p < launch.player_count && (neutral[p] || (vote && vote->owner == p));
    }
    std::array<bool, RacingPorts> neutral{};
    std::array<std::uint32_t, RacingPorts> neutral_next{};
    AdventureRetirements retired_drivers;
    std::uint64_t match = 0, controls = 1, serial = 0, transfer_serial = 0, active_transfer = 0;
    Party roster;
    Cursor cursor{91, 0};
    std::uint32_t base = 0, authored = 0;
    Clock::time_point next_tick{}, progress{}, hello_at{}, phase_at{}, proof_at{};
    std::unique_ptr<OffsetWorld> offset;
    std::unique_ptr<ex::Driver> driver;
    WatchingWorld watch_world;
    ObserverPlayback playback;
    bool draining_previous_scene = false;
    ConfirmedFeed feed;
    ConfirmedFrameBinding binding;
    dkr::spectator_admission::AdmissionRetry observer_retry;
    std::uint64_t observer_render_epoch = 0;
    Clock::time_point performance_at{};
    std::uint64_t step_us = 0, max_step_us = 0;
    unsigned steps = 0, stalls = 0;
    std::string text = "Preparing party play", callback_error;
    std::optional<Baseline> held;
    struct Encoded {
        Baseline raw, wire;
    };
    std::future<Encoded> encoding;
    std::future<Baseline> decoding;
    std::optional<Baseline> encode_pending;
    struct Delivery {
        CheckpointSender sender;
        // Only the driver that just proved this exact cutover can continue
        // directly. Its stream is scoped to the new control generation.
        std::optional<std::uint64_t> continuing;
        bool awaiting_ack = false;
        std::uint64_t stream() const {
            return continuing ? ~*continuing : sender.offer().transfer;
        }
        bool ready_for_frames() const {
            return continuing.has_value() || sender.complete();
        }
        Digest raw_digest{};
        std::uint32_t actions = 0;
        bool offered = false, accepted = false, admitted = false;
        Cursor sent{}, queued{};
        Clock::time_point began{}, progress{}, frames_at{}, repair_at{};
    };
    MemberId delivery_turn = 0;
    Clock::time_point spectator_report_at{};
    std::map<MemberId, Delivery> deliveries;
    Clock::time_point next_return_notice{};
    std::set<MemberId> needing, prepared;
    std::uint8_t reported_ready = 0;
    std::map<MemberId, Digest> scene_votes, frozen;
    std::map<MemberId, Clock::time_point> requested_at;
    std::optional<CheckpointOffer> receiving;
    CheckpointReceiver receiver;
    std::optional<Baseline> encoded;
    std::optional<Cursor> admitted_at;
    std::map<std::pair<std::uint64_t, std::uint32_t>, ConfirmedFrame> buffered;
    std::map<std::pair<std::uint32_t, unsigned>, std::pair<PortInput, dkr::sdk2::Command>> inputs;
    std::map<std::uint32_t, wire::ControllerSample> local_history;
    std::array<std::uint32_t, RacingPorts> received_next{};
    std::array<std::uint32_t, RacingPorts> newest_live{};
    std::array<bool, RacingPorts> have_live{};
    std::uint32_t host_received = 0;
    std::uint64_t accepted_inputs = 0;
    Clock::time_point observed_now{};
    dkr::online_stability::InputTrace input_trace;
    Clock::time_point cpu_report_at{};
    std::map<std::pair<std::uint32_t, unsigned>, Clock::time_point> input_times;
    std::map<std::tuple<MemberId, unsigned, std::uint32_t>, Clock::time_point> repair_times;
    enum class Phase { Admission, Running, SceneVote, ScenePrepare, SceneReady, Freeze, SwapReady };
    Phase phase = Phase::Admission;
    ex::BoundaryIntent boundary{};
    Digest phase_digest{};
    Clock::time_point admission_log{}, ready_retry{}, release_retry{}, release_until{};
    Clock::time_point ready_sent{};
    unsigned ready_attempts = 0;
    Bytes release_packet;
    std::optional<CheckpointOffer> last_offer;
    // A prepared scene or admitted observer checkpoint advances cursor before
    // its Go arrives. Only an actually activated release is a duplicate.
    std::optional<std::pair<Cursor, std::uint64_t>> activated_release;
    std::optional<std::pair<unsigned, MemberId>> swap;
    // Only an observer authority can pair two independent requests. A driver can
    // offer to one spectator and a spectator can ask for one place at a time.
    struct Intent {
        unsigned seat;
        MemberId viewer;
        Clock::time_point until;
    };
    std::map<MemberId, Intent> intents;
    std::optional<Digest> viewer_proof;
    bool full_transfer = false;
    std::optional<SeatReturns::Claim> restoring;
    std::optional<Clock::time_point> return_wait;
    std::array<Clock::time_point, RacingPorts> retry_after{};
    std::uint32_t freeze = UINT32_MAX;
    dkr::online_stability::SeatDeadline seat_deadline;
    std::uint64_t probe_id = 0;
    Cursor probe_cursor{};
    std::map<MemberId, Digest> proofs;
    // Live cross-architecture state check (state_cross_check.hpp).
    bool state_check = false, state_corrupted = false, state_silent_logged = false;
    net::StateCrossCheck cross;
    std::string desync_text;
    std::optional<Clock::time_point> desync_deadline;
    Impl(const void* k, ex::OwnedGame& w, ex::PresentationMailbox& b, net::LaunchDescriptor l, HashState h)
        : key(k), world(w), box(b), launch(l), hash(std::move(h)),
          live_delay(dkr::online_stability::control(k), l.input_delay_frames, l.rollback_window), hub(party_link(k)),
          watch_world(w), playback(watch_world, launch_descriptor_hash(l), hash, ObserverPlayback::LiveBufferFrames),
          binding([this](ConfirmedFrame f) { committed(std::move(f)); }), receiver(hash) {}
    bool server() const {
        return authority;
    }
    const Member* member() const {
        return roster.find(local);
    }
    bool watching() const {
        return member() && member()->role == Role::Spectator;
    }
    bool simulating() const {
        return server() || !watching();
    }
    unsigned port() const {
        // A watcher owns no racing input. Index four is a real seat in an eight-player room.
        return member() && member()->port ? *member()->port : RacingPorts;
    }
    Cursor next() const {
        return driver ? Cursor{cursor.epoch, base + driver->statistics().next_frame} : playback.view().next;
    }
    bool live_pacing(std::uint32_t reserved_ticks = 0) const {
        if (phase == Phase::Running)
            return true;
        // Freeze is announced up to 480 ticks before the vote. Only the
        // racing approach is eligible. Never repoll at the boundary itself.
        if (phase != Phase::Freeze || !swap || !driver || launch.player_count != RacingPorts)
            return false;
        const auto frame = next().frame;
        return frame < freeze && freeze - frame > reserved_ticks;
    }
    std::uint32_t confirmed() const {
        return driver ? base + driver->statistics().confirmed_frames : playback.view().next.frame;
    }
    std::set<MemberId> required() const {
        std::set<MemberId> ids{host};
        for (const auto& m : roster.snapshot().members)
            if (m.role == Role::Racer && !(launch.adventure && !local_admission && m.port && retired_port(*m.port)))
                ids.insert(m.id);
        return ids;
    }
    bool all(const std::set<MemberId>& ids) const {
        for (auto id : required())
            if (!ids.contains(id))
                return false;
        return true;
    }
    dkr::online_stability::StartProgress start_progress() const {
        if (phase != Phase::Admission || go)
            return {};
        auto view = dkr::online_stability::StartProgress::admission(roster.snapshot(), server() ? &prepared : nullptr);
        if (!server() && reported_ready)
            view.observe(true, {&reported_ready, 1});
        return view;
    }
    template <class Map> bool all_votes(const Map& votes) const {
        for (auto id : required())
            if (!votes.contains(id))
                return false;
        return true;
    }
    void send(MemberId target, Msg type, std::span<const std::uint8_t> body = {}, Lane lane = Lane::Control) {
        if (server() && private_adventure() && target) {
            const auto* m = roster.find(target);
            if (m && m->port && (retired_port(*m->port) || left_session(target)))
                return;
        }
        Write w;
        w.b.reserve(21 + body.size());
        w.n('D', 1).n('P', 1).n('R', 1).n(2, 1).n(unsigned(type), 1).n(match).n(++serial).data(body);
        if (!party_send(key, target, w.b, lane)) {
            if (type == Msg::StartProgress || type == Msg::ReturnOfferView || type == Msg::ReturnChoice)
                return;
            // The UI/transport may close the party after pulse's initial
            // snapshot. A send racing normal teardown is not queue overflow.
            {
                std::scoped_lock lock(hub->mutex);
                if (hub->stopping || !hub->enabled)
                    return;
            }
            if (target && roster.find(target) && roster.find(target)->role == Role::Spectator &&
                lane == Lane::Checkpoint)
                return;
            throw std::runtime_error("Party runtime transport queue is full.");
        }
        if (type == Msg::LiveInputs) {
            dkr::online_stability::LiveInputs packet;
            if (dkr::online_stability::decode_live_inputs(body, packet))
                input_trace.event(packet.owner, target, 6, packet.first + packet.count - 1, observed_now);
        }
    }
    void racers(Msg type, std::span<const std::uint8_t> body = {}, Lane lane = Lane::Authoritative) {
        for (auto id : required())
            if (id != local)
                send(id, type, body, lane);
    }
    std::set<MemberId> racer_peers() const {
        std::set<MemberId> ids;
        for (auto id : required())
            if (id != local)
                ids.insert(id);
        return ids;
    }
    // Compare and report the hashes the driver sampled at confirmed frames.
    void state_check_pulse(Clock::time_point now) {
        if (!state_check || !driver)
            return;
        if (desync_deadline) {
            // The host fails once its report has left the party queue (or after
            // a short cap), so the racers read the hashes before the lobby closes.
            bool flushed = true;
            {
                std::scoped_lock lock(hub->mutex);
                for (const auto& lane : hub->outgoing)
                    flushed = flushed && lane.empty();
            }
            if (flushed || now >= *desync_deadline)
                throw std::runtime_error(desync_text);
            return;
        }
        cross.set_peers(racer_peers());
        ex::StateSample sample;
        while (driver->take_state_sample(sample)) {
            const auto frame = sample.frame;
            auto hash = sample.hash;
            if (const auto at = ex::check_corrupt_state_at(); at != 0U && !state_corrupted && frame >= at) {
                state_corrupted = true;
                hash ^= 0xC0FFEE5EEDULL;
                std::fprintf(stderr, "[check][corrupt] reporting a wrong hash for epoch=%llu frame=%u\n",
                             static_cast<unsigned long long>(sample.epoch), frame);
            }
            if (!server()) {
                Write w;
                w.n(sample.epoch).n(frame, 4).n(hash);
                send(host, Msg::StateHash, w.b, Lane::Authoritative);
                continue;
            }
            net::StateMismatch mismatch;
            if (cross.local(sample.epoch, frame, hash, &mismatch) == net::StateCrossCheck::Verdict::Mismatch)
                desync(mismatch);
        }
        if (server())
            for (const auto peer : cross.take_silent())
                if (!state_silent_logged) {
                    state_silent_logged = true;
                    std::fprintf(stderr,
                                 "[party][desync-check] peer=%llu is not reporting state hashes; not verified\n",
                                 static_cast<unsigned long long>(peer));
                }
    }
    void desync(const net::StateMismatch& m) {
        if (server() && desync_deadline)
            return; // already reported; this session is about to fail
        desync_text = "Rollback determinism failed at simulation frame " + std::to_string(m.frame) + ".";
        std::fprintf(stderr, "[party][desync] epoch=%llu frame=%u local=%016llX remote=%016llX peer=%llu\n",
                     static_cast<unsigned long long>(m.epoch), m.frame, static_cast<unsigned long long>(m.local),
                     static_cast<unsigned long long>(m.remote), static_cast<unsigned long long>(m.peer));
        record_desync(m);
        if (server()) {
            Write w;
            w.n(m.epoch).n(m.frame, 4).n(m.peer).n(m.local).n(m.remote);
            racers(Msg::Desync, w.b, Lane::Authoritative);
            desync_deadline = Clock::now() + std::chrono::milliseconds(300);
            return;
        }
        throw std::runtime_error(desync_text);
    }
    void record_desync(const net::StateMismatch& m) {
        char detail[96];
        std::snprintf(detail, sizeof detail, "peer=%llu local=%016llX remote=%016llX",
                      static_cast<unsigned long long>(m.peer), static_cast<unsigned long long>(m.local),
                      static_cast<unsigned long long>(m.remote));
        net::failure_recorder().record(net::FailureEventKind::RollbackDesync, m.frame, std::uint32_t(m.local),
                                       std::uint32_t(m.remote), detail);
    }
    void update_hub() {
        std::scoped_lock lock(hub->mutex);
        std::string e;
        if (hub->stopping || !hub->enabled)
            return; // A retiring owner cannot republish its old racing roster.
        const auto& latest = hub->party.snapshot();
        // Transport admission may have added another watcher since this
        // owner last polled. Do not overwrite that newer membership snapshot.
        if (latest.generation >= roster.snapshot().generation && latest.controls == roster.snapshot().controls) {
            if (!roster.replace_verified(latest, e))
                throw std::runtime_error(e);
        } else if (!hub->party.replace_verified(roster.snapshot(), e))
            throw std::runtime_error(e);
        hub->status = text;
    }
    Baseline capture(Cursor at) {
        if (world.confirmed_count() != at.frame)
            throw std::runtime_error("A speculative world cannot become a spectator baseline.");
        if (phase == Phase::Admission)
            std::fprintf(stderr, "[party][checkpoint] capture frame=%u bytes=%zu\n", at.frame,
                         world.contract().state_bytes);
        auto bytes = std::make_shared<Bytes>(world.contract().state_bytes);
        std::string e;
        if (!world.capture(*bytes, e))
            throw std::runtime_error("Could not capture confirmed party state: " + e);
        return seal(at, std::move(bytes));
    }
    Baseline seal(Cursor at, std::shared_ptr<Bytes> bytes) {
        if (world.confirmed_count() != at.frame || bytes->size() != world.contract().state_bytes)
            throw std::runtime_error("Invalid confirmed party image.");
        return {at, match, world.contract().schema, controls, hash(*bytes), bytes, owned_magic_actions(&world)};
    }
    void encode(Baseline b, bool retain_feed = false) {
        held = b;
        if (encoding.valid()) {
            encode_pending = std::move(b);
            return;
        }
        if (!retain_feed)
            feed.clear();
        if (feed.baseline(b, retain_feed) != FeedResult::Accepted)
            throw std::runtime_error("Confirmed party baseline was rejected.");
        encoding = std::async(std::launch::async, [b = std::move(b), hasher = hash]() mutable {
            auto bytes = std::make_shared<Bytes>(net::encode_authoritative_state_wire(*b.state));
            Baseline wire = b;
            wire.state = bytes;
            wire.digest = hasher(*bytes);
            return Encoded{std::move(b), std::move(wire)};
        });
    }
    void committed(ConfirmedFrame f) noexcept {
        try {
            if (!server() && !providing)
                return;
            f.cursor.frame += base;
            f.game_select_owner = picker;
            f.adventure_leases = private_adventure();
            if (picker || f.adventure_leases)
                f.seat_leases = seat_leases(roster);
            f.vacant_seats = std::uint8_t(picker ? vacancy_mask(neutral) : retired_drivers.mask(f.cursor.frame));
            if (feed.current()) {
                const auto result = feed.append(f);
                if (result != FeedResult::Accepted && result != FeedResult::Duplicate) {
                    feed.clear();
                    for (auto& [id, d] : deliveries) {
                        (void)d;
                        needing.insert(id);
                    }
                }
            }
        } catch (const std::exception& e) {
            callback_error = e.what();
        } catch (...) {
            callback_error = "Confirmed spectator feed failed.";
        }
    }
    void reset_driver(Cursor at) {
        pacing = {};
        neutral_next.fill(at.frame);
        delay_fill = 0;
        delay_network_wait = false;
        peer_clock.reset();
        clock_report_at = {};
        driver.reset();
        offset.reset();
        cursor = at;
        base = at.frame;
        authored = at.frame;
        deferred_picture.reset();
        picture_budget = {};
        official_draw = {};
        confirmed_pace.reset();
        inputs.clear();
        local_history.clear();
        received_next.fill(base);
        departure_deadline.reset();
        host_received = base;
        input_times.clear();
        repair_times.clear();
        retired_repairs = 0;
        correction_batch = {};
        newest_live.fill(base);
        have_live.fill(false);
        owned_observer_read_only(&world, watching());
        if (simulating()) {
            offset = std::make_unique<OffsetWorld>(world, base, picker, neutral, roster, retired_drivers,
                                                   private_adventure());
            driver = std::make_unique<ex::Driver>(*offset);
            const auto bytes = world.contract().state_bytes;
            const auto budget = std::clamp<std::size_t>(bytes * (std::size_t(launch.rollback_window) + 2) + 65536U,
                                                        128U * 1024U * 1024U, 512U * 1024U * 1024U);
            std::string e;
            if (!driver->start({at.epoch, launch.player_count, launch.rollback_window, budget}, e))
                throw std::runtime_error(e);
            driver->enable_state_samples(state_check, base);
            cross.set_peers(racer_peers());
        }
        observed_now = progress = Clock::now();
        schedule_now = next_tick = race_clock ? race_clock->sample(observed_now) : observed_now;
        proof_at = observed_now + std::chrono::milliseconds(100);
        input_trace.reset(cursor.epoch, port(), observed_now, base);
    }
    void ready(Baseline b) {
        if (!server()) {
            const auto restored = capture(b.next);
            if (restored.digest != b.digest || restored.magic_actions != b.magic_actions)
                throw std::runtime_error("The admitted party checkpoint did not recapture the exact confirmed state.");
        }
        held = b;
        admitted_at = b.next;
        cursor = b.next;
        controls = b.control_generation;
        if (watching())
            std::fprintf(stderr, "[spectator][admission] ready epoch=%llu frame=%u\n",
                         static_cast<unsigned long long>(b.next.epoch), b.next.frame);
        if (server()) {
            prepared.insert(local);
            return;
        }
        Write w;
        w.at(b.next).n(controls).data(b.digest).n(b.magic_actions, 4);
        send(host, Msg::Ready, w.b);
        ready_sent = Clock::now();
        ready_attempts = 1;
        ready_retry = ready_sent + std::chrono::milliseconds(500);
        if (phase == Phase::Admission)
            std::fprintf(stderr, "[party][checkpoint] canonical admission verified; Ready sent\n");
    }
    Bytes go_body(Cursor at) {
        Write w;
        const auto members = wire::roster(roster.snapshot());
        w.at(at).n(controls);
        if (private_adventure())
            w.n(vacancy_mask(neutral), 1);
        w.data(members);
        return w.b;
    }
    // The last authored samples of a departing seat can extend past a
    // confirmed exit. They will never run. In that case the surviving
    // peers' ordinary scene digest and prepared-state proofs replace the
    // unreachable old-frame proof. Carry the loss on the matching Go.
    void scene_departures(unsigned mask, Cursor at) {
        const unsigned old = vacancy_mask(neutral);
        if (mask == old && !vote)
            return;
        if (!private_adventure() || at.frame || at != cursor || (simulating() && phase != Phase::SceneReady) ||
            (mask & old) != old || (vote && !(mask & (1U << vote->owner))) ||
            mask >= (1U << launch.player_count) - 1U || (simulating() && (mask & (1U << port()))))
            throw std::runtime_error("Invalid Adventure scene departure.");
        for (unsigned p = 0; p < launch.player_count; ++p)
            if (mask & (1U << p)) {
                const auto id = roster.snapshot().controls[p].member;
                if (!id || id == host ||
                    (vote && p == vote->owner && vote->lease != roster.snapshot().controls[p].generation))
                    throw std::runtime_error("Invalid Adventure departure lease.");
            }
        for (unsigned p = 0; p < launch.player_count; ++p)
            neutral[p] = (mask & (1U << p)) != 0;
        retired_drivers.active = mask;
        retired_drivers.first.fill(0);
        departure_proofs.clear();
        vote.reset();
        std::fprintf(stderr, "[party][neutral] epoch=%llu scene release mask=%u\n",
                     static_cast<unsigned long long>(at.epoch), mask);
    }
    void release(Cursor at) {
        if (private_adventure() && phase == Phase::SceneReady && vote)
            scene_departures(vacancy_mask(neutral) | (1U << vote->owner), at);
        const auto body = go_body(at);
        release_packet = body;
        release_retry = Clock::now() + std::chrono::milliseconds(500);
        release_until = Clock::now() + std::chrono::seconds(5);
        for (const auto& m : roster.snapshot().members)
            if (m.id != local)
                send(m.id, Msg::Go, body);
        std::fprintf(stderr, "[party][release] confirmed start epoch=%llu frame=%u\n",
                     static_cast<unsigned long long>(at.epoch), at.frame);
        activate(at);
        update_hub();
    }
    bool occupied_exchange(const PartySnapshot& state, Cursor at) const {
        if (!swap || swap->first >= launch.player_count || vote || vacancy_mask(neutral) || state.handover)
            return false;
        const auto [p, incoming] = *swap;
        auto expected = roster.snapshot();
        auto& lease = expected.controls[p];
        const auto* old = roster.find(lease.member);
        const auto* next = roster.find(incoming);
        // The periodic roster advertisement may already contain the proposal.
        // In that case only transfer() is outstanding, and the advertised
        // proposal must match this exact locally frozen world.
        const auto& proposal = expected.handover;
        if (proposal &&
            (!held || proposal->boundary != at || proposal->port != p || proposal->outgoing != lease.member ||
             proposal->incoming != incoming || proposal->world_digest != held->digest))
            return false;
        const auto remaining = proposal ? 1U : 2U;
        if (!old || !old->connected || old->role != Role::Racer || old->port != p || !next || !next->connected ||
            next->role != Role::Spectator || next->port || expected.generation > UINT64_MAX - remaining ||
            state.generation != expected.generation + remaining || lease.generation == UINT64_MAX)
            return false;
        for (auto& m : expected.members) {
            if (m.id == lease.member) {
                m.role = Role::Spectator;
                m.port.reset();
            } else if (m.id == incoming) {
                m.role = Role::Racer;
                m.port = std::uint8_t(p);
            }
        }
        lease = {incoming, lease.generation + 1, at};
        return state.controls == expected.controls && state.members == expected.members;
    }
    bool can_follow_return(Cursor at, std::uint64_t generation, const PartySnapshot& state) const {
        if (!private_adventure() || !watching() || driver || phase != Phase::Freeze || !swap || swap->second == local ||
            !at.frame || at != Cursor{cursor.epoch, freeze} || generation <= controls || generation - controls != 1 ||
            !active_transfer || !admitted_at || admitted_at->epoch != at.epoch || admitted_at->frame > at.frame ||
            !held || held->next != *admitted_at || receiving || decoding.valid() || draining_previous_scene)
            return false;
        const auto& view = playback.view();
        if (view.phase != PlaybackPhase::Watching || view.next.epoch != at.epoch || view.received.epoch != at.epoch ||
            view.next.frame > at.frame)
            return false;
        const auto expected = returned_roster(roster, swap->first, swap->second, at);
        return expected && !state.handover && expected->controls == state.controls &&
               expected->members == state.members && expected->generation == state.generation;
    }
    bool can_drain_previous_scene() const {
        const auto& tail = playback.view();
        if (!tail.next.epoch || tail.next.epoch >= cursor.epoch || !tail.queued)
            return false;
        if (tail.phase == PlaybackPhase::Watching)
            return tail.queued <= 120;
        // The same epoch can hold both the points table and the next course
        // preview. Allow one confirmed eight-second intermission, stopping
        // at the menu transition or a new baseline, whichever happens first.
        return tail.phase == PlaybackPhase::CatchingUp && tail.next.epoch + 1 == cursor.epoch && tail.queued <= 240 &&
               watch_world.trophy_rankings();
    }
    void activate(Cursor at, bool keep_playback = false) {
        stop_providing();
        draining_previous_scene = false;
        if (at.frame)
            std::fprintf(stderr, "[rotation] release epoch=%llu frame=%u seat=%u viewer=%u authority=%u\n",
                         static_cast<unsigned long long>(at.epoch), at.frame, port(), unsigned(watching()),
                         unsigned(server()));
        owned_observer_read_only(&world, watching());
        if (!simulating()) {
            if (driver && swap && phase == Phase::Freeze && at == Cursor{cursor.epoch, freeze} && held &&
                held->next == at && frozen.contains(local) && frozen.at(local) == signature(*held)) {
                active_transfer = ~controls;
                held->control_generation = controls;
                admitted_at = at;
                buffered.clear();
                std::fprintf(stderr, "[rotation] following confirmed race frame=%u\n", at.frame);
            }
            driver.reset();
            offset.reset();
            cursor = at;
        }
        if (server())
            for (auto id : required())
                deliveries.erase(id);
        if (simulating()) {
            if (world.confirmed_count() != at.frame)
                throw std::runtime_error("Party release arrived before exact confirmed admission.");
            reset_driver(at);
        } else if (keep_playback) {
            // This viewer never changed seats. Retain the original admission
            // and its ordered input stream. Only the next confirmed frame
            // carrying the new lease changes the simulated driver.
            std::fprintf(stderr, "[spectator][continuity] epoch=%llu frame=%u next=%u\n",
                         static_cast<unsigned long long>(at.epoch), at.frame, playback.view().next.frame);
        } else if (held && held->next == at) {
            std::string e;
            if (!playback.offer(*held, e))
                throw std::runtime_error(e);
        } else {
            // Release travels ahead of the delayed picture. Do not discard
            // the final confirmed lap just because the next scene is loading.
            draining_previous_scene = !at.frame && can_drain_previous_scene();
            if (!draining_previous_scene)
                playback.request_resync("Loading the confirmed race");
            held.reset();
            admitted_at.reset();
            const bool matching = (receiving || decoding.valid()) && last_offer && last_offer->next == at &&
                                  last_offer->control_generation == controls;
            if (!server() && !matching) {
                send(host, Msg::Need);
                hello_at = Clock::now() + std::chrono::seconds(2);
            }
        }
        if (prepared_at != Clock::time_point{}) {
            std::fprintf(
                stderr, "[party][arrival] epoch=%llu release-wait-us=%lld\n", static_cast<unsigned long long>(at.epoch),
                static_cast<long long>(
                    std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - prepared_at).count()));
            prepared_at = {};
        }
        activated_release = std::pair{at, controls};
        if (ready_attempts) {
            const auto wait = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - ready_sent);
            std::fprintf(stderr, "[lobby-start] phase=release official=%u attempts=%u wait-ms=%lld\n",
                         unsigned(local_admission), ready_attempts, static_cast<long long>(wait.count()));
            ready_attempts = 0;
        }
        if (local_admission && simulating() && !server() && !at.frame) {
            const auto view = world.scene_view();
            if (!view.menu && view.level > 0 && view.level <= 255) {
                // Optional, immutable epoch metadata. Older coordinators ignore
                // unknown observations. Congestion must never block play.
                Write w;
                w.n('D', 1).n('P', 1).n('R', 1).n(2, 1).n(unsigned(Msg::CourseReport), 1).n(match).n(++serial);
                w.n(at.epoch).n(unsigned(view.level), 1);
                (void)party_send(key, host, w.b, Lane::Control);
            }
        }
        phase = Phase::Running;
        freeze = UINT32_MAX;
        restoring.reset();
        return_wait.reset();
        swap.reset();
        intents.clear();
        frozen.clear();
        scene_votes.clear();
        prepared.clear();
        go = true;
        text = watching() ? "Watching the race" : "Rollback";
        {
            std::scoped_lock lock(hub->mutex);
            hub->running = true;
            hub->swap_requests.clear();
            hub->status = text;
        }
    }
    bool begin(std::string& error) {
        {
            std::scoped_lock lock(hub->mutex);
            if (!hub->enabled || !hub->admitted || !hub->launch || *hub->launch != launch || !hash) {
                error = "Party runtime has no authenticated launch.";
                return false;
            }
            local = hub->local;
            host = hub->authority;
            authority = hub->host;
            match = launch_descriptor_hash(launch);
            if (!roster.replace_verified(hub->party.snapshot(), error) || !roster.find(local))
                return false;
        }
        owned_observer_read_only(&world, watching());
        phase_at = progress = Clock::now();
        started = true;
        std::fprintf(stderr, "[party][admission] begin authority=%u watching=%u\n", unsigned(server()),
                     unsigned(watching()));
        if (server()) {
            auto b = capture(cursor);
            ready(b);
            encode(b);
            for (const auto& m : roster.snapshot().members)
                if (m.id != local)
                    needing.insert(m.id);
        } else
            send(host, Msg::Hello);
        hello_at = Clock::now() + std::chrono::seconds(2);
        return true;
    }
    void start_delivery(MemberId id, const Baseline& wire) {
        if (!roster.find(id) || id == local || !held || held->next != wire.next ||
            held->control_generation != wire.control_generation)
            return;
        auto& d = deliveries[id];
        d = {};
        d.began = d.progress = Clock::now();
        d.sent = d.queued = wire.next;
        d.raw_digest = held->digest;
        d.actions = held->magic_actions;
        if (!d.sender.begin(++transfer_serial, std::make_shared<Baseline>(wire)))
            throw std::runtime_error("Could not stage spectator checkpoint delivery.");
        party_retire_checkpoint(key, id, match, d.sender.offer().transfer);
        std::fprintf(stderr, "[party][checkpoint-send] peer=%llu transfer=%llu epoch=%llu frame=%u bytes=%zu\n",
                     static_cast<unsigned long long>(id), static_cast<unsigned long long>(transfer_serial),
                     static_cast<unsigned long long>(wire.next.epoch), wire.next.frame, wire.state->size());
    }
    bool delivering_scene(MemberId source, Clock::time_point now) const {
        // Go and the proactive offer can cross the viewer's Need. Replacing
        // the stream then discards already queued chunks of this same scene.
        const auto it = deliveries.find(source);
        if (phase != Phase::Running || it == deliveries.end())
            return false;
        const auto& d = it->second;
        const auto& offer = d.sender.offer();
        if (!d.offered || d.admitted || d.ready_for_frames() || offer.next.epoch != cursor.epoch ||
            offer.control_generation != controls || !feed.covers(offer.next))
            return false;
        // An unacknowledged offer is only fresh for one request interval.
        // Retransmitting it is not evidence of forward progress.
        using namespace std::chrono;
        return now >= d.began && now - d.began < seconds(d.accepted ? 30 : 2) && now - d.progress < seconds(2);
    }
    bool current_checkpoint() const {
        if (!encoded || !feed.covers(encoded->next))
            return false;
        if (phase != Phase::Running)
            return true;
        const auto at = confirmed();
        return encoded->next.epoch == cursor.epoch && encoded->next.frame <= at && at - encoded->next.frame <= 60;
    }
    void acknowledge_offer(std::uint64_t transfer) {
        // A new offer can overtake the previous scene's decode. The host
        // starts sending reliable chunks immediately on acknowledgement.
        // Do not invite chunks while the single decoder cannot accept them.
        if (receiving && decoding.valid())
            return;
        Write ack;
        ack.n(transfer);
        send(host, Msg::OfferAck, ack.b);
    }
    void transfer(Clock::time_point now) {
        if (encoding.valid() && encoding.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            auto value = encoding.get();
            encoded = value.wire;
            if (phase == Phase::Admission)
                std::fprintf(stderr, "[party][checkpoint] encoded bytes=%zu\n", encoded->state->size());
            if (encode_pending) {
                auto pending = std::move(*encode_pending);
                encode_pending.reset();
                encode(std::move(pending));
            }
        }
        if (current_checkpoint() && held && encoded->next == held->next &&
            encoded->control_generation == held->control_generation) {
            for (auto id : needing)
                start_delivery(id, *encoded);
            needing.clear();
        }
        unsigned chunks = 0;
        std::vector<MemberId> turns;
        for (const auto& [id, d] : deliveries) {
            (void)d;
            turns.push_back(id);
        }
        const auto turn = std::upper_bound(turns.begin(), turns.end(), delivery_turn);
        std::rotate(turns.begin(), turn, turns.end());
        for (auto id : turns) {
            auto& d = deliveries.at(id);
            if (!roster.find(id) || id == local)
                continue;
            if (d.awaiting_ack && now - d.progress >= std::chrono::milliseconds(1200)) {
                // A previous receiver may require a normal offer. Re-admit
                // just that viewer, never hold the racers at this point.
                needing.insert(id);
                d.awaiting_ack = false;
            }
            if (!d.offered || (!d.accepted && now - d.progress >= std::chrono::seconds(1))) {
                send(id, Msg::Offer, encode_offer(d.sender.offer()), Lane::Control);
                d.offered = true;
                d.progress = now;
                if (phase == Phase::Admission)
                    std::fprintf(stderr, "[party][checkpoint] offer bytes=%u\n", d.sender.offer().bytes);
            }
            // A relay has two independent transport queues. Retain a bounded
            // window until the actual spectator acknowledges each offset.
            // Repairs use the same bulk lane and count against its budget.
            if (providing && id == host && d.accepted && !d.admitted) {
                auto retry = std::find_if(outstanding.begin(), outstanding.end(), [&](const auto& entry) {
                    return now - entry.second.sent > std::chrono::milliseconds(900);
                });
                if (retry != outstanding.end()) {
                    if (party_send(key, host, retry->second.packet, Lane::Checkpoint)) {
                        retry->second.sent = now;
                        ++chunks;
                    }
                    continue;
                }
                if (outstanding.size() >= 12)
                    continue;
            }
            const unsigned total_budget = phase == Phase::Admission ? 16 : 4;
            for (unsigned peer_chunks = 0; !d.continuing && d.accepted && chunks < total_budget &&
                                           peer_chunks < (phase == Phase::Admission ? 4U : 1U);
                 ++peer_chunks) {
                const auto chunk = d.sender.next_chunk();
                if (!chunk)
                    break;
                const auto bytes = encode_chunk(*chunk);
                Write w;
                w.n('D', 1).n('P', 1).n('R', 1).n(2, 1).n(unsigned(Msg::Chunk), 1).n(match).n(++serial).data(bytes);
                if (party_send(key, id, w.b, Lane::Checkpoint)) {
                    if (providing && id == host)
                        outstanding.emplace(chunk->offset, Outstanding{w.b, now});
                    d.sender.sent();
                    d.progress = now;
                    ++chunks;
                } else
                    break;
            }
            if (d.ready_for_frames() && d.admitted && ((providing && id == host) || !required().contains(id)) &&
                now - d.frames_at >= std::chrono::milliseconds(50) && feed.covers(d.sent)) {
                if (d.queued.epoch != d.sent.epoch || d.queued.frame < d.sent.frame)
                    d.queued = d.sent;
                // Several batches may be in flight. ACKs retire history; they
                // never gate the next fresh eight-frame batch on an RTT.
                const bool repair = d.queued.frame > d.sent.frame && now >= d.repair_at;
                const auto first = repair ? d.sent : d.queued;
                const auto room = d.queued.frame - d.sent.frame < 120 ? 120 - (d.queued.frame - d.sent.frame) : 0;
                auto frames = feed.after(first, repair ? 8 : std::min(8U, room));
                if (!frames.empty()) {
                    Write w;
                    w.n(d.stream()).data(wire::frames(frames));
                    Write packet;
                    packet.n('D', 1)
                        .n('P', 1)
                        .n('R', 1)
                        .n(2, 1)
                        .n(unsigned(Msg::Frames), 1)
                        .n(match)
                        .n(++serial)
                        .data(w.b);
                    if (party_send(key, id, packet.b, Lane::Replica)) {
                        if (!repair)
                            d.queued = {first.epoch, first.frame + std::uint32_t(frames.size())};
                        std::uint16_t rtt = 0;
                        {
                            std::scoped_lock lock(hub->mutex);
                            if (auto* peer = hub->peer(id); peer && peer->rtt_count)
                                rtt = peer->rtts[(peer->rtt_index + 15) % 16];
                        }
                        if (repair || !d.repair_at.time_since_epoch().count())
                            d.repair_at = now + std::chrono::milliseconds(std::max(250U, unsigned(rtt) + 150U));
                        d.frames_at = now;
                    }
                }
            } else if (d.ready_for_frames() && feed.current() && !feed.covers(d.sent))
                needing.insert(id);
        }
        if (!turns.empty())
            delivery_turn = turns.front();
        if (decoding.valid() && decoding.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            auto b = decoding.get();
            if (receiving) {
                // A newer, validated transfer supersedes the decoded scene.
                // Resume its sender now, without waiting for an offer retry.
                if (receiver.active() && !receiver.expired(now))
                    acknowledge_offer(receiving->transfer);
            } else {
                held = b;
                if (phase == Phase::Admission)
                    std::fprintf(stderr, "[party][checkpoint] decoded bytes=%zu\n", b.state->size());
                if (!simulating()) {
                    std::string e;
                    draining_previous_scene = false;
                    if (!playback.offer(b, e))
                        throw std::runtime_error(e);
                }
            }
        }
        if (!server() && held && simulating() && !driver && admitted_at != held->next) {
            std::string e;
            if (phase == Phase::Admission && !go && held->next == Cursor{91, 0} && world.confirmed_count() == 0 &&
                held->magic_actions == 0) {
                // A fresh racer is a zero-frame owned launch, not a future
                // observer restore. Use the existing canonical admission gate.
                if (box.quiescent()) {
                    if (!world.admit_initial(*held->state, e))
                        throw std::runtime_error("Initial racing checkpoint admission failed: " + e);
                    ready(*held);
                }
            } else {
                const auto work = retire_owned_observer(&world, held->next, e);
                if (work == Work::Failed)
                    throw std::runtime_error(e);
                if (work == Work::Ready) {
                    if (!admit_owned_observer(&world, *held, e))
                        throw std::runtime_error(e);
                    ready(*held);
                }
            }
        }
        if (receiver.active() && receiver.expired(now)) {
            std::fprintf(stderr, "[party][checkpoint] expired; received=%zu; requesting a fresh transfer\n",
                         receiver.received_bytes());
            receiver.cancel();
            receiving.reset();
            send(host, Msg::Need);
        }
    }
    void receive_input(MemberId source, Read& r, bool relay = true) {
        const auto generation = r.n();
        wire::ControllerSample sample;
        std::string e;
        const auto count = r.n(1);
        if (count != wire::ControllerSampleBytes || count > r.b.size() - r.pos)
            throw std::runtime_error("Invalid racing input width.");
        if (!wire::controller(r.b.subspan(r.pos, std::size_t(count)), sample, e))
            throw std::runtime_error(e);
        r.pos += std::size_t(count);
        accept_sample(source, generation, sample, command(r.rest()), relay);
    }
    void accept_sample(MemberId source, std::uint64_t generation, const wire::ControllerSample& sample,
                       dkr::sdk2::Command c, bool relay) {
        if (launch.adventure && !local_admission && sample.port < launch.player_count &&
            (neutral[sample.port] || (vote && sample.port == vote->owner && sample.cursor.frame >= vote->at.frame)))
            return;
        if (generation != controls || sample.cursor.epoch != cursor.epoch || !driver ||
            sample.port >= launch.player_count || sample.lease != roster.snapshot().controls[sample.port].generation ||
            sample.cursor.frame < base || sample.cursor.frame >= freeze)
            return;
        if (server()) {
            if (!roster.accepts(source, sample.port, sample.lease, sample.cursor) || !c.empty())
                return;
            if (std::uint64_t(sample.cursor.frame) > std::uint64_t(next().frame) + 48)
                return;
            const auto id = std::pair{sample.cursor.frame, unsigned(sample.port)};
            const auto existing = inputs.find(id);
            if (existing != inputs.end()) {
                if (existing->second.first != sample.input)
                    throw std::runtime_error("A racing member changed immutable input.");
                input_trace.event(sample.port, source, 3, sample.cursor.frame, observed_now);
                return;
            }
            if (sample.port == 0 && launch.development)
                c = dkr::sdk2::take(true);
            inputs[id] = {sample.input, c};
            if (relay) {
                Write body;
                body.n(controls)
                    .n(wire::ControllerSampleBytes, 1)
                    .data(wire::controller(sample))
                    .data(command_bytes(c));
                racers(Msg::Input, body.b, Lane::Authoritative);
            }
        } else if (source != host && (launch.development || !c.empty() ||
                                      !roster.accepts(source, sample.port, sample.lease, sample.cursor)))
            return;
        const auto result =
            driver->receive(cursor.epoch, sample.port, sample.cursor.frame - base, packed(sample.input), c);
        if (result == ex::InputResult::Accepted || result == ex::InputResult::Duplicate) {
            if (result == ex::InputResult::Accepted && !server() && source == host &&
                roster.accepts(host, sample.port, sample.lease, sample.cursor)) {
                const auto identity = dkr::online_stability::control(key)->identity();
                unsigned rtt = 0;
                for (const auto& route : identity.routes)
                    if (route.id == host)
                        rtt = route.rtt_ms;
                // Auto changes input lead independently of previously authored
                // samples. Its explicit host frontier is the clock reference.
                if (!identity.dynamic)
                    peer_clock.observe(sample.cursor.frame, live_delay.host_lead(), rtt, schedule_now);
            }
            const auto id = std::pair{sample.cursor.frame, unsigned(sample.port)};
            inputs.emplace(id, std::make_pair(sample.input, c));
            input_times.try_emplace(id, observed_now);
            while (inputs.contains({received_next[sample.port], unsigned(sample.port)}))
                ++received_next[sample.port];
        }
        if (result == ex::InputResult::Accepted) {
            ++accepted_inputs;
            live_delay.arrival(sample.port, sample.cursor.frame, !launch.development);
        }
        input_trace.event(sample.port, source,
                          result == ex::InputResult::Accepted    ? 2
                          : result == ex::InputResult::Duplicate ? 3
                                                                 : 7,
                          sample.cursor.frame, observed_now);
        if (result == ex::InputResult::Conflict || result == ex::InputResult::Failed)
            throw std::runtime_error(driver->error());
        if (server() && result == ex::InputResult::OutOfRange)
            inputs.erase({sample.cursor.frame, unsigned(sample.port)});
    }
    void propose_departure(unsigned p, MemberId id, Clock::time_point now) {
        const bool scene = phase == Phase::SceneVote || phase == Phase::ScenePrepare || phase == Phase::SceneReady;
        if (!server() || !private_adventure() || watching() || swap || (!scene && !hosted_adventure()) ||
            p >= launch.player_count || p == port() || !id || roster.snapshot().controls[p].member != id ||
            retired_port(p) || vote)
            throw std::runtime_error("Cannot agree on a departing racer during a controller change.");
        if (scene) {
            departure_deadline.reset();
            vote =
                NeutralVote{cursor, p, roster.snapshot().controls[p].generation, {}, now + std::chrono::seconds(120)};
            return;
        }
        const Cursor at{cursor.epoch, received_next[p]};
        if (at.frame < confirmed() || std::uint64_t(at.frame) > std::uint64_t(next().frame) + 49 ||
            (have_live[p] && newest_live[p] >= at.frame))
            throw std::runtime_error("A departing racer left a gap in the confirmed input history.");
        // Leave notices may reach the host on separate polls, in the opposite
        // order to the last inputs. A vote beyond another seat's frontier
        // cannot complete if that seat has also left. Keep polling for inputs
        // and authenticated departures before committing to a proof boundary.
        const auto deadline = departure_deadline.value_or(now + std::chrono::seconds(8));
        if (now >= deadline)
            throw std::runtime_error("The disconnected seat could not be confirmed.");
        for (unsigned q = 0; q < launch.player_count; ++q) {
            if (neutral[q] || received_next[q] >= at.frame)
                continue;
            if (!departure_deadline)
                std::fprintf(stderr, "[party][departure] port=%u boundary=%u waiting-for=%u received=%u\n", p, at.frame,
                             q, received_next[q]);
            departure_deadline = deadline;
            return;
        }
        const auto lease = roster.snapshot().controls[p].generation;
        departure_proofs.clear();
        departure_deadline.reset();
        vote = NeutralVote{at, p, lease, {}, deadline};
        Write w;
        w.at(at).n(p, 1).n(lease);
        racers(Msg::NeutralProposal, w.b, Lane::Control);
        text = "A racer left. Checking the last shared frame.";
    }
    bool departure_agreed() const {
        for (auto id : required()) {
            if (left_session(id))
                continue;
            const auto proof = departure_proofs.find(id);
            if (proof == departure_proofs.end())
                return false;
            if (proof->second != *vote->proof)
                throw std::runtime_error("The surviving racers disagree on the last shared frame.");
        }
        return true;
    }
    void service_neutral(Clock::time_point now) {
        if (!driver || (!local_admission && !launch.adventure))
            return;
        if (vote) {
            if (now >= vote->expires || vote->at.epoch != cursor.epoch || confirmed() > vote->at.frame)
                throw std::runtime_error("The disconnected seat could not be confirmed.");
            if (!vote->proof && confirmed() == vote->at.frame && !driver->correcting()) {
                vote->proof = driver->confirmed_proof();
                if (!vote->proof)
                    throw std::runtime_error("The last confirmed checkpoint is unavailable.");
                Write w;
                w.at(vote->at).n(vote->owner, 1).n(vote->lease).n(*vote->proof);
                if (server() && hosted_adventure())
                    departure_proofs[local] = *vote->proof;
                else
                    send(host, Msg::NeutralProof, w.b);
            }
            if (server() && hosted_adventure() && vote->proof && departure_agreed()) {
                Write w;
                w.at(vote->at).n(vote->owner, 1).n(vote->lease).n(*vote->proof);
                racers(Msg::NeutralCommit, w.b, Lane::Control);
                neutral[vote->owner] = true;
                retired_drivers.schedule(vote->owner, vote->at.frame, launch.rollback_window);
                neutral_next[vote->owner] = vote->at.frame;
                std::fprintf(stderr, "[party][neutral] port=%u frame=%u host agreed\n", vote->owner, vote->at.frame);
                vote.reset();
                departure_proofs.clear();
                text = "A racer left. Their seat is inactive until the lobby returns.";
            }
        }
        for (unsigned p = 0; p < launch.player_count; ++p) {
            if (!neutral[p])
                continue;
            while (neutral_next[p] <= next().frame && neutral_next[p] < freeze) {
                const auto result = driver->receive(cursor.epoch, std::uint8_t(p), neutral_next[p] - base, {});
                if (result != ex::InputResult::Accepted && result != ex::InputResult::Duplicate)
                    throw std::runtime_error("The reserved seat rejected neutral input.");
                ++neutral_next[p];
                received_next[p] = neutral_next[p];
            }
        }
    }
    void message(MemberId source, std::span<const std::uint8_t> bytes, Clock::time_point now) {
        Read r{bytes};
        if (r.n(1) != 'D' || r.n(1) != 'P' || r.n(1) != 'R' || r.n(1) != 2)
            return;
        const auto type = Msg(r.n(1));
        if (r.n() != match)
            return;
        (void)r.n();
        const bool from_host = source == host;
        if (!server() && !from_host && (local_admission || private_adventure() || type != Msg::LiveInputs))
            return;
        if (server() && !roster.find(source))
            return;
        switch (type) {
        case Msg::NeutralProof: {
            if (!server() || !hosted_adventure() || !vote || source == local || !required().contains(source))
                return;
            const auto at = r.at();
            const auto owner = r.n(1), lease = r.n(), proof = r.n();
            r.end();
            if (at != vote->at || owner != vote->owner || lease != vote->lease)
                return;
            const auto [it, added] = departure_proofs.emplace(source, proof);
            if (!added && it->second != proof)
                throw std::runtime_error("A departure confirmation changed.");
            break;
        }
        case Msg::NeutralProposal:
        case Msg::NeutralCommit: {
            if (!from_host || (!local_admission && (!hosted_adventure() || server())) || !driver ||
                phase != Phase::Running)
                return;
            const auto at = r.at();
            const auto p = unsigned(r.n(1));
            const auto lease = r.n();
            if (at.epoch != cursor.epoch || p >= launch.player_count || p == port() || neutral[p] ||
                lease != roster.snapshot().controls[p].generation || at.frame < confirmed() ||
                std::uint64_t(at.frame) > std::uint64_t(next().frame) + 49)
                throw std::runtime_error("Invalid controller boundary.");
            if (type == Msg::NeutralProposal) {
                r.end();
                if (!local_admission && (roster.snapshot().controls[p].member == host || received_next[p] > at.frame ||
                                         (have_live[p] && newest_live[p] >= at.frame))) {
                    std::fprintf(stderr,
                                 "[party][departure] unexpected history port=%u boundary=%u received=%u newest=%u\n", p,
                                 at.frame, received_next[p], newest_live[p]);
                    throw std::runtime_error("The departing racer's input boundary is inconsistent.");
                }
                if (vote)
                    throw std::runtime_error("A controller change is already pending.");
                vote = NeutralVote{at, p, lease, {}, now + std::chrono::seconds(8)};
                break;
            }
            const auto proof = r.n();
            const auto next_picker = picker ? std::uint8_t(r.n(1)) : std::uint8_t{};
            r.end();
            if (!vote || vote->at != at || vote->owner != p || vote->lease != lease || vote->proof != proof ||
                confirmed() != at.frame)
                throw std::runtime_error("Racers disagreed on the disconnected seat.");
            if (picker) {
                unsigned active = 0;
                for (unsigned i = 0; i < launch.player_count; ++i)
                    if (i != p && !neutral[i])
                        active |= 1U << i;
                if (!menu_pad::valid_picker(launch.player_count, active, next_picker) ||
                    (picker != p + 1U && next_picker != picker))
                    throw std::runtime_error("Invalid Game Select handoff.");
                picker = next_picker;
            }
            neutral[p] = true;
            if (!local_admission)
                retired_drivers.schedule(p, at.frame, launch.rollback_window);
            neutral_next[p] = at.frame;
            if (!local_admission)
                text = "A racer left. Their seat is inactive until the lobby returns.";
            vote.reset();
            std::fprintf(stderr, "[party][neutral] port=%u frame=%u confirmed\n", p, at.frame);
            break;
        }
        case Msg::ProvidePlayback: {
            // One bounded stream per contributor. Only the admitted coordinator
            // can request a stream, and only it can receive the checkpoint.
            if (!from_host || !local_admission || !driver || server() || watching())
                return;
            const auto e = r.n(), generation = r.n(), stream = r.n(4);
            r.end();
            if (e != cursor.epoch || generation != controls)
                return;
            if (!stream) {
                stop_providing();
                return;
            }
            if (phase != Phase::Running || stream <= (transfer_serial >> 32))
                return;
            stop_providing();
            providing = true;
            transfer_serial = stream << 32;
            needing.insert(host);
            std::fprintf(stderr, "[spectator][source] confirmed stream started epoch=%llu\n",
                         static_cast<unsigned long long>(e));
            break;
        }
        case Msg::WatchCoordinator: {
            if (!from_host || server() || !watching() || launch.development || !roster.find(host) ||
                roster.find(host)->port || r.n(4) != net::OfficialRollbackVersion)
                return;
            r.end();
            std::scoped_lock lock(hub->mutex);
            hub->host_routes_only = true;
            coordinator_viewer = true;
            break;
        }
        case Msg::LocalAdmission: {
            // A dedicated spectator has no simulation or checkpoint to send.
            // Every racer constructs the same initial world locally, then
            // votes with the normal Ready digest. Never transmit its bytes.
            if (!from_host || server() || phase != Phase::Admission || held || receiving || decoding.valid())
                return;
            const auto* coordinator = roster.find(host);
            if (!coordinator || coordinator->port || watching() || launch.development ||
                r.n(4) != net::OfficialRollbackVersion)
                throw std::runtime_error("Unsupported official Rollback session.");
            r.end();
            {
                std::scoped_lock lock(hub->mutex);
                hub->host_routes_only = true;
            }
            local_admission = true;
            state_check = true;
            ready(capture(cursor));
            break;
        }
        case Msg::Hello:
        case Msg::Need:
            r.end();
            if (server()) {
                if (type == Msg::Need && required().contains(source) && phase != Phase::Admission)
                    return;
                if (type == Msg::Need && delivering_scene(source, now))
                    return;
                auto& previous = requested_at[source];
                if (!previous.time_since_epoch().count() || now - previous >= std::chrono::seconds(2)) {
                    if (type == Msg::Need)
                        if (auto d = deliveries.find(source); d != deliveries.end() && encoded &&
                                                              (encoded->next.epoch < d->second.sent.epoch ||
                                                               (encoded->next.epoch == d->second.sent.epoch &&
                                                                encoded->next.frame < d->second.sent.frame)))
                            encoded.reset();
                    previous = now;
                    needing.insert(source);
                    text = "Preparing a confirmed spectator checkpoint";
                }
            }
            break;
        case Msg::Offer: {
            if (!from_host || server() || local_admission)
                return;
            CheckpointOffer offer;
            std::string e;
            if (!decode_offer(r.rest(), offer, e))
                throw std::runtime_error(e);
            if (offer.bytes > world.contract().state_bytes + 1024U * 1024U || offer.match != match ||
                offer.schema != world.contract().schema)
                throw std::runtime_error("Initial checkpoint does not match the admitted game layout.");
            // Retried offers must not reset a transfer already decoded or
            // admitted at this cursor. Keep the acknowledgement idempotent.
            if (offer.transfer == active_transfer && (receiver.active() || held || decoding.valid())) {
                if (!last_offer || offer != *last_offer)
                    throw std::runtime_error("Conflicting checkpoint offer retry.");
                acknowledge_offer(offer.transfer);
                break;
            }
            if (!receiver.begin(offer, match, world.contract().schema, offer.bytes, now, e))
                throw std::runtime_error(e);
            last_offer = offer;
            receiving = offer;
            active_transfer = offer.transfer;
            std::fprintf(stderr, "[party][checkpoint-receive] transfer=%llu epoch=%llu frame=%u bytes=%u\n",
                         static_cast<unsigned long long>(offer.transfer),
                         static_cast<unsigned long long>(offer.next.epoch), offer.next.frame, offer.bytes);
            admitted_at.reset();
            buffered.clear();
            if (phase == Phase::Admission)
                std::fprintf(stderr, "[party][checkpoint] offer accepted bytes=%u\n", offer.bytes);
            acknowledge_offer(offer.transfer);
            break;
        }
        case Msg::Chunk: {
            if (!from_host || server() || !receiving || decoding.valid())
                return;
            CheckpointChunk chunk;
            std::string e;
            if (!decode_chunk(r.rest(), chunk, e))
                throw std::runtime_error(e);
            const bool first = receiver.received_bytes() == 0;
            const auto result = receiver.receive(chunk, now, e);
            if (coordinator_viewer &&
                (result == CheckpointReceiver::Result::Accepted || result == CheckpointReceiver::Result::Duplicate)) {
                Write receipt;
                receipt.n(chunk.transfer).n(chunk.offset, 4);
                send(host, Msg::OfferAck, receipt.b);
            }
            if (first && result == CheckpointReceiver::Result::Accepted)
                std::fprintf(stderr, "[party][checkpoint] first chunk received\n");
            if (result == CheckpointReceiver::Result::Rejected)
                throw std::runtime_error(e);
            if (result == CheckpointReceiver::Result::Complete) {
                std::fprintf(stderr, "[party][checkpoint-receive] complete transfer=%llu bytes=%zu\n",
                             static_cast<unsigned long long>(chunk.transfer), receiver.received_bytes());
                auto wire_state = receiver.take_verified(e);
                if (!wire_state)
                    throw std::runtime_error(e);
                receiving.reset();
                decoding =
                    std::async(std::launch::async, [b = std::move(*wire_state), limit = world.contract().state_bytes,
                                                    hasher = hash]() mutable {
                        auto decoded = std::make_shared<Bytes>();
                        std::string failure;
                        if (!net::decode_authoritative_state_wire(*b.state, limit, *decoded, failure) ||
                            decoded->size() != limit)
                            throw std::runtime_error("Spectator checkpoint decode/layout rejected: " + failure);
                        b.state = decoded;
                        b.digest = hasher(*decoded);
                        return b;
                    });
            }
            break;
        }
        case Msg::Ready: {
            if (!server() && !(providing && from_host))
                return;
            const auto at = r.at();
            const auto generation = r.n();
            const auto digest = r.hash();
            const auto actions = r.n(4);
            r.end();
            const auto delivery = deliveries.find(source);
            // Spectators acknowledge playback via Ready. Frozen remains a
            // racer-only vote. Never count this acknowledgement as a racer.
            if (swap && source == swap->second && !full_transfer && !viewer_proof &&
                (phase == Phase::Freeze || phase == Phase::SwapReady) && at == Cursor{cursor.epoch, freeze} &&
                generation == controls && delivery != deliveries.end() && delivery->second.admitted &&
                delivery->second.sent.epoch == at.epoch && roster.find(source) &&
                roster.find(source)->role == Role::Spectator) {
                Write proof;
                proof.data(digest).n(actions, 4);
                viewer_proof = hash(proof.b);
                return;
            }
            if (delivery == deliveries.end() || at != delivery->second.sender.offer().next ||
                generation != delivery->second.sender.offer().control_generation ||
                digest != delivery->second.raw_digest || actions != delivery->second.actions)
                return;
            delivery->second.admitted = true;
            if (providing && from_host)
                outstanding.clear();
            if (phase == Phase::Admission)
                std::fprintf(stderr, "[party][checkpoint] racer admission acknowledged\n");
            if (held && at == held->next && generation == held->control_generation && digest == held->digest &&
                actions == held->magic_actions) {
                const bool first = prepared.insert(source).second;
                if (first && phase == Phase::Admission && roster.find(source)->role == Role::Racer) {
                    const auto progress = start_progress();
                    // The final vote is immediately followed by Go.
                    if (progress.received && progress.received != progress.seats)
                        racers(Msg::StartProgress, {&progress.received, 1}, Lane::Replica);
                }
                if (phase == Phase::SwapReady)
                    frozen[source] = digest;
            }
            break;
        }
        case Msg::StartProgress: {
            auto progress = start_progress();
            if (progress.observe(from_host && !server(), r.rest())) {
                reported_ready = progress.received;
                std::fprintf(stderr, "[lobby-start] phase=ready-progress received=%u seats=%u\n",
                             unsigned(reported_ready), unsigned(progress.seats));
            }
            break;
        }
        case Msg::Go: {
            if (!from_host || server())
                return;
            const auto at = r.at();
            const auto generation = r.n();
            PartySnapshot state;
            std::string e;
            const auto disposition = release_disposition(at, generation, cursor, controls, go, activated_release);
            if (disposition != ReleaseDisposition::Apply) {
                std::fprintf(stderr, "[party][release-receive] ignored=%s epoch=%llu frame=%u controls=%llu\n",
                             disposition == ReleaseDisposition::Stale ? "stale" : "duplicate",
                             static_cast<unsigned long long>(at.epoch), at.frame,
                             static_cast<unsigned long long>(generation));
                return;
            }
            const auto active = picker ? unsigned(r.n(1)) : 0U;
            const auto next_picker = picker ? unsigned(r.n(1)) : 0U;
            const auto retired = private_adventure() ? unsigned(r.n(1)) : 0U;
            if (picker && !menu_pad::valid_picker(launch.player_count, active, next_picker))
                throw std::runtime_error("Invalid official Game Select roster.");
            if (!wire::roster(r.rest(), state, e) || state.host != host)
                throw std::runtime_error(e);
            // Both a voluntary exchange and a vacant-seat transfer require
            // the exact local proof sent for this one control boundary.
            std::optional<unsigned> resume;
            bool relinquishing = false;
            const bool taking_seat =
                coordinator_viewer && std::any_of(state.members.begin(), state.members.end(), [&](const Member& m) {
                    return m.id == local && m.role == Role::Racer;
                });
            const bool joining_adventure =
                private_adventure() && watching() &&
                std::any_of(state.members.begin(), state.members.end(),
                            [&](const Member& m) { return m.id == local && m.role == Role::Racer; });
            const bool adventure_transfer = private_adventure() && at.frame && (simulating() || joining_adventure) &&
                                            state.controls != roster.snapshot().controls;
            const bool voluntary = adventure_transfer && !retired && occupied_exchange(state, at);
            const bool reclaim = adventure_transfer && !voluntary;
            if (reclaim) {
                if (!swap || phase != Phase::Freeze || vote || swap->first >= launch.player_count ||
                    (!joining_adventure && !neutral[swap->first]) || (joining_adventure && swap->second != local) ||
                    retired >= (1U << launch.player_count) - 1U || (retired & (1U << swap->first)) ||
                    (!joining_adventure && retired != (vacancy_mask(neutral) & ~(1U << swap->first))))
                    throw std::runtime_error("Adventure controller return has no matching departure.");
                const auto expected = returned_roster(roster, swap->first, swap->second, at);
                if (!expected || state.handover || expected->controls != state.controls ||
                    expected->members != state.members || expected->generation != state.generation)
                    throw std::runtime_error("Adventure controller return has an unexpected roster.");
            }
            if (local_admission || taking_seat || adventure_transfer) {
                for (unsigned p = 0; p < launch.player_count; ++p) {
                    const auto& prior = roster.snapshot().controls[p];
                    const auto& incoming = state.controls[p];
                    if (prior == incoming)
                        continue;
                    if (resume || phase != Phase::Freeze || !swap || swap->first != p ||
                        swap->second != incoming.member || !incoming.member || incoming.starts != at ||
                        at.epoch != cursor.epoch || freeze != at.frame || !held || held->next != at ||
                        (!go && !taking_seat && !joining_adventure) || generation <= controls ||
                        generation - controls != 1 || incoming.generation <= prior.generation ||
                        incoming.generation - prior.generation != 1 || !frozen.contains(local) ||
                        frozen.at(local) != signature(*held) || world.confirmed_count() != at.frame ||
                        (taking_seat && incoming.member != local))
                        throw std::runtime_error("Unconfirmed controller transfer.");
                    if (!taking_seat && !reclaim && !neutral[p]) {
                        const bool remains =
                            std::any_of(state.members.begin(), state.members.end(), [&](const Member& m) {
                                return m.id == prior.member && m.connected && m.role == Role::Spectator && !m.port;
                            });
                        if (!remains)
                            throw std::runtime_error("Missing outgoing racer in a voluntary exchange.");
                        relinquishing = prior.member == local;
                    }
                    resume = p;
                }
            }
            const bool keep_playback = can_follow_return(at, generation, state);
            if (!(state.generation < roster.snapshot().generation && state.controls == roster.snapshot().controls) &&
                !roster.replace_verified(std::move(state), e))
                throw std::runtime_error(e);
            if (generation < controls)
                return;
            controls = generation;
            if (local_admission && watching()) {
                if (!relinquishing || !resume)
                    throw std::runtime_error("Racer became a spectator without a confirmed exchange.");
                // An official watcher receives fresh checkpoints from another
                // driver via the coordinator. Release the old live input role.
                local_admission = false;
                coordinator_viewer = true;
                state_check = false;
            } else if (coordinator_viewer && !watching()) {
                if (!resume || phase != Phase::Freeze || !swap || swap->second != local || !frozen.contains(local) ||
                    at != Cursor{cursor.epoch, freeze} || !held || held->next != at || port() != swap->first)
                    throw std::runtime_error("Missing spectator state proof for coordinator handover.");
                coordinator_viewer = false;
                local_admission = true;
                state_check = true;
            }
            if (picker) {
                if (local_admission && (port() >= launch.player_count || !(active & (1U << port()))))
                    throw std::runtime_error("Missing local racer in official release.");
                picker = std::uint8_t(next_picker);
                for (unsigned i = 0; i < launch.player_count; ++i)
                    neutral[i] = !(active & (1U << i));
            }
            if (reclaim && resume)
                restore_driver(*resume, retired, at);
            else if (private_adventure() && simulating())
                scene_departures(retired, at);
            update_hub();
            activate(at, keep_playback);
            if (resume)
                neutral[*resume] = false;
            std::fprintf(stderr, "[party][release-receive] accepted role=%s epoch=%llu frame=%u controls=%llu\n",
                         watching() ? "spectator" : "racer", static_cast<unsigned long long>(at.epoch), at.frame,
                         static_cast<unsigned long long>(generation));
            break;
        }
        case Msg::Input:
            if (local_admission)
                return;
            receive_input(source, r);
            break;
        case Msg::LiveInputs: {
            if (launch.development)
                return; // SDK commands retain ordered authority delivery.
            dkr::online_stability::LiveInputs packet;
            const auto live_bytes = r.rest();
            if (!dkr::online_stability::decode_live_inputs(live_bytes, packet))
                throw std::runtime_error("Invalid live racing input batch.");
            if (packet.owner < neutral.size() && neutral[packet.owner])
                return;
            if (packet.controls != controls || packet.epoch != cursor.epoch || !driver ||
                packet.owner >= launch.player_count || packet.first < base ||
                std::uint64_t(packet.first) + packet.count > freeze ||
                std::uint64_t(packet.first) + packet.count > std::uint64_t(next().frame) + 49)
                return;
            if (server() || !from_host)
                for (unsigned i = 0; i < packet.count; ++i)
                    if (!roster.accepts(source, packet.owner, packet.lease, {packet.epoch, packet.first + i}))
                        return;
            const auto accepted_before = accepted_inputs;
            for (unsigned i = 0; i < packet.count; ++i) {
                const auto v = packet.inputs[i];
                wire::ControllerSample sample{{packet.epoch, packet.first + i},
                                              std::uint8_t(packet.owner),
                                              packet.lease,
                                              {v.buttons, v.x, v.y, v.accelerator, v.brake, v.driving_flags}};
                // The live decoder already checked the entire batch, including the analog fields.
                accept_sample(source, packet.controls, sample, {}, false);
            }
            const auto newest = packet.first + packet.count - 1;
            if (!server() && !local_admission && from_host && accepted_inputs != accepted_before &&
                (!have_live[packet.owner] || newest > newest_live[packet.owner]) &&
                roster.accepts(host, packet.owner, packet.lease, {packet.epoch, newest}) && phase == Phase::Running &&
                !live_delay.lead() && !live_delay.host_lead() && !world.requires_confirmed_tick() && !world.in_menu())
                peer_clock.observe_arrival(newest, (std::max)(next().frame, live_delay.clock_frontier()), next_tick,
                                           schedule_now);
            if (accepted_inputs != accepted_before)
                live_delay.arrival(packet.owner, newest,
                                   have_live[packet.owner] && newest <= newest_live[packet.owner]);
            newest_live[packet.owner] = have_live[packet.owner] ? std::max(newest_live[packet.owner], newest) : newest;
            have_live[packet.owner] = true;
            if (server())
                for (const auto id : required())
                    if (id != local && id != source)
                        send(id, Msg::LiveInputs, live_bytes, Lane::Realtime);
            break;
        }
        case Msg::Frames: {
            if (!from_host || simulating())
                return;
            const auto transfer = r.n();
            if (transfer != active_transfer)
                return;
            std::vector<ConfirmedFrame> frames;
            std::string e;
            if (!wire::frames(r.rest(), frames, e))
                throw std::runtime_error(e);
            for (auto& f : frames)
                if (buffered.size() < ObserverPlayback::MaximumQueued) {
                    const auto id = std::pair{f.cursor.epoch, f.cursor.frame};
                    const auto found = buffered.find(id);
                    if (found != buffered.end() && found->second != f)
                        throw std::runtime_error("Conflicting confirmed observer history.");
                    buffered.insert_or_assign(id, std::move(f));
                }
            break;
        }
        case Msg::Scene: {
            if (!server() || !required().contains(source))
                return;
            const auto at = r.at();
            const auto scene = r.n();
            const auto digest = r.hash();
            r.end();
            if (at.epoch != cursor.epoch || at.frame < confirmed() || !scene)
                return;
            if (phase == Phase::SceneVote && (at != next() || scene != boundary.scene_hash))
                throw std::runtime_error("Peer scene continuation differs.");
            scene_votes[source] = digest;
            break;
        }
        case Msg::Prepare: {
            if (!from_host || server() || !simulating())
                return;
            const auto at = r.at();
            const auto scene = r.n();
            const auto digest = r.hash();
            r.end();
            if (phase != Phase::SceneVote || at != next() || scene != boundary.scene_hash || digest != phase_digest)
                throw std::runtime_error("Party scene agreement differs from the owned continuation.");
            phase = Phase::ScenePrepare;
            phase_at = now;
            break;
        }
        case Msg::Prepared: {
            if (!server() || !required().contains(source))
                return;
            const auto at = r.at();
            const auto digest = r.hash();
            r.end();
            if (phase != Phase::ScenePrepare && phase != Phase::SceneReady)
                return;
            if (at != (phase == Phase::ScenePrepare ? Cursor{cursor.epoch + 1, 0} : cursor))
                return;
            frozen[source] = digest;
            break;
        }
        case Msg::Freeze: {
            if (!from_host || server())
                return;
            const bool admitted_viewer =
                !simulating() && phase == Phase::Admission && admitted_at && admitted_at->epoch == cursor.epoch;
            if (phase != Phase::Running && phase != Phase::Freeze && !admitted_viewer)
                return;
            const auto at = r.at();
            const auto p = unsigned(r.n(1));
            const auto incoming = r.n();
            r.end();
            if (at.epoch != cursor.epoch || at.frame < next().frame || p >= launch.player_count ||
                !roster.find(incoming))
                return;
            freeze = at.frame;
            swap = {{p, incoming}};
            phase = Phase::Freeze;
            phase_at = now;
            frozen.clear();
            break;
        }
        case Msg::Frozen: {
            if (!server() || !required().contains(source))
                return;
            const auto at = r.at();
            const auto digest = r.hash();
            r.end();
            if (phase == Phase::Freeze && at == Cursor{cursor.epoch, freeze})
                frozen[source] = digest;
            break;
        }
        case Msg::ReturnOfferView: {
            if (!from_host || server() || !private_adventure() || !watching())
                return;
            ReturnOffer offer;
            offer.port = unsigned(r.n(1));
            offer.lease = r.n();
            offer.epoch = r.n();
            offer.generation = r.n();
            offer.race = r.n(1) == 1;
            offer.choice = unsigned(r.n(1));
            r.end();
            offer.expires = now + std::chrono::seconds(5);
            std::scoped_lock lock(hub->mutex);
            if (offer.choice <= 2 && offer.current(hub->party.snapshot()) && offer.epoch == next().epoch &&
                hub->local_watching() && !hub->stopping)
                hub->recovery = offer;
            break;
        }
        case Msg::ReturnChoice: {
            if (!server() || !hosted_adventure() || vote || source == local || !member())
                return;
            const auto p = unsigned(r.n(1));
            const auto lease = r.n(), epoch = r.n(), generation = r.n(), choice = r.n(1);
            r.end();
            if (p >= launch.player_count || !neutral[p] || epoch != cursor.epoch ||
                generation != roster.snapshot().generation || (choice != 1 && choice != 2))
                return;
            const auto scene_now = world.scene_view();
            if (choice == 2 && (scene_now.menu || scene_now.race_type != 0 || scene_now.level <= 0))
                return;
            std::scoped_lock lock(hub->mutex);
            if (hub->stopping || !hub->peer(source) || !hub->departed[p] ||
                generation != hub->party.snapshot().generation)
                return;
            const SeatReturns::Claim offer{p, hub->departed[p], source, hub->room_id, hub->launch_serial, lease};
            hub->returns.choose(hub->party, offer, hub->room_id, hub->launch_serial, epoch, cursor.epoch, choice == 2);
            break;
        }
        case Msg::Swap: {
            if (!server())
                return;
            const auto p = unsigned(r.n(1));
            const auto incoming = r.n();
            r.end();
            const auto* sender = roster.find(source);
            const auto* replacement = roster.find(incoming);
            if (p >= launch.player_count || !sender || !replacement || replacement->role != Role::Spectator ||
                (source != incoming && sender->port != p))
                return;
            std::scoped_lock lock(hub->mutex);
            if (private_adventure() && (neutral[p] || hub->departed[p])) {
                if (source == incoming && hub->departed[p] && hub->peer(source))
                    hub->returns.request(hub->party, p, source, hub->room_id, hub->launch_serial);
                return;
            }
            if (watching() && hub->host_routes_only) {
                if (phase != Phase::Running || swap || incoming == local ||
                    hub->party.snapshot().generation != roster.snapshot().generation)
                    return;
                const auto owner = roster.snapshot().controls[p].member;
                if (!owner || owner == incoming || !sender->connected || !replacement->connected)
                    return;
                intents.insert_or_assign(source, Intent{p, incoming, now + std::chrono::seconds(20)});
                auto other = intents.find(source == incoming ? owner : incoming);
                if (other == intents.end() || now >= other->second.until || other->second.seat != p ||
                    other->second.viewer != incoming)
                    return;
                auto transfer = deliveries.find(incoming);
                if (transfer == deliveries.end() || !transfer->second.admitted ||
                    transfer->second.sent.epoch != cursor.epoch)
                    return;
                intents.clear();
                hub->approved_swap = {{p, incoming}};
                std::fprintf(stderr, "[rotation] mutual request seat=%u frame=%u\n", p, confirmed());
                return;
            }
            const auto item = std::pair{p, incoming};
            if (hub->swap_requests.size() < MaximumMembers &&
                std::find(hub->swap_requests.begin(), hub->swap_requests.end(), item) == hub->swap_requests.end())
                hub->swap_requests.push_back(item);
            break;
        }
        case Msg::Cancel:
            if (from_host && !server()) {
                r.end();
                swap.reset();
                freeze = UINT32_MAX;
                if (phase == Phase::Freeze || phase == Phase::SwapReady)
                    phase = Phase::Running;
                text = "Player swap cancelled";
            }
            break;
        case Msg::OfferAck: {
            const auto transfer = r.n();
            if (providing && from_host && r.b.size() - r.pos == 4) {
                const auto offset = std::uint32_t(r.n(4));
                if (auto d = deliveries.find(host); d != deliveries.end() && d->second.stream() == transfer)
                    outstanding.erase(offset);
                return;
            }
            r.end();
            if (server() || (providing && from_host))
                if (auto d = deliveries.find(source);
                    d != deliveries.end() && d->second.sender.offer().transfer == transfer && !d->second.accepted) {
                    d->second.accepted = true;
                    d->second.progress = now;
                    if (phase == Phase::Admission)
                        std::fprintf(stderr, "[party][checkpoint] offer acknowledged\n");
                }
            break;
        }
        case Msg::FrameAck: {
            const auto transfer = r.n();
            const auto at = r.at();
            r.end();
            if (server() || (providing && from_host))
                if (auto d = deliveries.find(source); d != deliveries.end() && d->second.stream() == transfer &&
                                                      d->second.admitted && at.epoch == d->second.sent.epoch &&
                                                      at.frame >= d->second.sent.frame &&
                                                      at.frame <= d->second.queued.frame && feed.covers(at)) {
                    d->second.awaiting_ack = false;
                    d->second.sent = at;
                }
            break;
        }
        case Msg::Progress: {
            const auto generation = r.n();
            const auto at = r.at();
            std::array<std::uint32_t, RacingPorts> have{};
            for (auto& n : have)
                n = std::uint32_t(r.n(4));
            r.end();
            if (!server() || !driver || !required().contains(source) || generation != controls ||
                at.epoch != cursor.epoch)
                return;
            const auto* sender = roster.find(source);
            if (!sender || !sender->port)
                return;
            const auto owner = *sender->port;
            Write receipt;
            receipt.n(controls)
                .n(cursor.epoch)
                .n(owner, 1)
                .n(roster.snapshot().controls[owner].generation)
                .n(received_next[owner], 4);
            send(source, Msg::InputReceipt, receipt.b, launch.development ? Lane::Control : Lane::Realtime);
            const auto retry = repair_period(source);
            if (!launch.development) {
                // A receiver can author ahead of the simulation. Only its
                // receipts from other racers can demonstrate a stalled stream.
                std::uint32_t remote = 0;
                if (launch.player_count == RacingPorts && phase == Phase::Running && !world.in_menu() &&
                    !world.requires_confirmed_tick())
                    for (unsigned p = 0; p < launch.player_count; ++p)
                        if (p != owner)
                            remote = std::max(remote, have[p]);
                for (unsigned port = 0; port < launch.player_count; ++port)
                    if (port != owner) {
                        const auto next = std::min(remote, received_next[port]);
                        const bool blocked = have[port] == at.frame && next &&
                                             dkr::online_stability::beyond_redundancy(have[port], next - 1);
                        repair_live(source, port, have[port], retry, blocked);
                    }
                break;
            }
            unsigned sent = 0;
            for (const auto& [id, value] : inputs)
                if ((launch.development || id.second != owner) && id.first >= have[id.second] &&
                    id.first < std::uint64_t(have[id.second]) + 8 && sent < 32 &&
                    repair_due(source, id.second, id.first, retry)) {
                    wire::ControllerSample sample{{cursor.epoch, id.first},
                                                  std::uint8_t(id.second),
                                                  roster.snapshot().controls[id.second].generation,
                                                  value.first};
                    Write body;
                    body.n(controls)
                        .n(wire::ControllerSampleBytes, 1)
                        .data(wire::controller(sample))
                        .data(command_bytes(value.second));
                    send(source, Msg::Input, body.b, Lane::Authoritative);
                    input_trace.event(id.second, source, 4, id.first, observed_now);
                    ++sent;
                }
            break;
        }
        case Msg::InputReceipt: {
            const auto generation = r.n(), epoch = r.n();
            const auto owner = unsigned(r.n(1));
            const auto lease = r.n();
            const auto received = std::uint32_t(r.n(4));
            r.end();
            if (server() || !from_host || generation != controls || epoch != cursor.epoch || owner != port() ||
                owner >= launch.player_count || lease != roster.snapshot().controls[owner].generation ||
                received > authored)
                return;
            for (auto frame = host_received; frame < received; ++frame)
                if (const auto at = input_times.find({frame, owner});
                    at != input_times.end() && observed_now >= at->second)
                    input_trace.receipt(
                        std::chrono::duration_cast<std::chrono::milliseconds>(observed_now - at->second));
            host_received = std::max(host_received, received);
            input_trace.event(owner, host, 5, received, observed_now);
            break;
        }
        case Msg::StateHash: {
            // Racers report to the host only. Anything malformed is dropped.
            if (!server() || !state_check || !required().contains(source) || bytes.size() - r.pos != 20)
                return;
            const auto epoch = r.n();
            const auto frame = std::uint32_t(r.n(4));
            const auto hash = r.n();
            net::StateMismatch mismatch;
            if (cross.report(source, epoch, frame, hash, &mismatch) == net::StateCrossCheck::Verdict::Mismatch)
                desync(mismatch);
            break;
        }
        case Msg::Desync: {
            if (server() || !from_host || !state_check || bytes.size() - r.pos != 36)
                return;
            net::StateMismatch m;
            m.epoch = r.n();
            m.frame = std::uint32_t(r.n(4));
            m.peer = r.n();
            m.local = r.n();
            m.remote = r.n();
            desync(m);
            break;
        }
        default:
            break;
        }
    }
    void sample(net::PackedInput input, std::uint32_t frame) {
        if (port() >= launch.player_count)
            return;
        wire::ControllerSample sample{{cursor.epoch, frame},
                                      std::uint8_t(port()),
                                      roster.snapshot().controls[port()].generation,
                                      portable(input)};
        local_history[frame] = sample;
        input_trace.event(port(), local, 1, frame, observed_now);
        input_times.try_emplace(std::pair{frame, port()}, observed_now);
        if (!launch.development) {
            if (server()) {
                Write one;
                one.n(controls).n(wire::ControllerSampleBytes, 1).data(wire::controller(sample));
                Read r{one.b};
                receive_input(local, r, false);
            } else {
                const auto result = driver->receive(cursor.epoch, std::uint8_t(port()), frame - base, input);
                if (result == ex::InputResult::Failed || result == ex::InputResult::Conflict)
                    throw std::runtime_error(driver->error());
                inputs.emplace(std::pair{frame, port()}, std::make_pair(portable(input), dkr::sdk2::Command{}));
                while (inputs.contains({received_next[port()], port()}))
                    ++received_next[port()];
            }
            dkr::online_stability::LiveInputs live;
            live.controls = controls;
            live.epoch = cursor.epoch;
            live.lease = sample.lease;
            live.owner = port();
            live.first = frame;
            while (live.first > base && frame - live.first < 7 && local_history.contains(live.first - 1) &&
                   local_history.at(live.first - 1).lease == sample.lease)
                --live.first;
            for (auto at = live.first; at <= frame; ++at) {
                const auto v = local_history.at(at).input;
                live.inputs[live.count++] = {v.buttons, v.x, v.y, v.accelerator, v.brake, v.driving_flags};
            }
            const auto bytes = dkr::online_stability::encode_live_inputs(live);
            if (server())
                racers(Msg::LiveInputs, bytes, Lane::Realtime);
            else {
                send(host, Msg::LiveInputs, bytes, Lane::Realtime);
                // A guest can disappear after reaching one peer but before
                // the host. Never predict a permanent fork in the input ledger.
                // For Adventure, consume the authority's normal live relay only.
                if (local_admission || private_adventure())
                    return;
                for (auto id : required())
                    if (id != local && id != host) {
                        Write direct;
                        direct.n('D', 1)
                            .n('P', 1)
                            .n('R', 1)
                            .n(2, 1)
                            .n(unsigned(Msg::LiveInputs), 1)
                            .n(match)
                            .n(++serial)
                            .data(bytes);
                        party_direct_input(key, id, direct.b, Lane::Realtime);
                    }
            }
            return; // Exact old holes retain the independent authority repair lane.
        }
        Write body;
        body.n(controls).n(wire::ControllerSampleBytes, 1).data(wire::controller(sample)).data(command_bytes({}));
        if (server()) {
            Read r{body.b};
            receive_input(local, r);
        } else {
            send(host, Msg::Input, body.b, Lane::Authoritative);
            if (port() != 0 || !launch.development) {
                const auto result = driver->receive(cursor.epoch, std::uint8_t(port()), frame - base, input);
                if (result == ex::InputResult::Failed || result == ex::InputResult::Conflict)
                    throw std::runtime_error(driver->error());
            }
        }
    }
    std::chrono::milliseconds repair_period(MemberId destination) const {
        unsigned rtt = 0;
        for (const auto& route : dkr::online_stability::control(key)->identity().routes)
            if (route.id == destination)
                rtt = std::max(rtt, route.rtt_ms);
        // Receipts complete one round trip. Waiting for a second full RTT
        // before repairing a hole prolongs recovery after a short outage.
        return std::chrono::milliseconds(std::clamp(rtt + 100U, 100U, 3000U));
    }
    bool repair_due(MemberId destination, unsigned owner, std::uint32_t frame, std::chrono::milliseconds period) {
        const auto first = input_times.find({frame, owner});
        if (first == input_times.end() || observed_now - first->second < period)
            return false;
        const auto id = std::tuple{destination, owner, frame};
        auto at = repair_times.find(id);
        if (at != repair_times.end() && observed_now - at->second < period)
            return false;
        repair_times[id] = observed_now;
        return true;
    }
    void repair_live(MemberId destination, unsigned owner, std::uint32_t first, std::chrono::milliseconds period,
                     bool blocked = false) {
        first = std::max(first, base);
        if (first >= freeze || owner >= launch.player_count)
            return;
        // Both maps are ordered by frame. Include newer entries after a
        // gap because they can still need repair. Use a wide exclusive
        // bound to avoid wrapping near the end of the epoch.
        auto end = inputs.empty() ? std::uint64_t{0} : std::uint64_t{inputs.rbegin()->first.first} + 1;
        if (owner == port() && !local_history.empty())
            end = std::max(end, std::uint64_t{local_history.rbegin()->first} + 1);
        end = std::min({end, std::uint64_t{freeze}, std::uint64_t{first} + 128});
        if (first >= end)
            return;
        dkr::online_stability::LiveInputs batch;
        batch.controls = controls;
        batch.epoch = cursor.epoch;
        batch.owner = owner;
        batch.lease = roster.snapshot().controls[owner].generation;
        batch.first = first;
        auto flush = [&] {
            // The ledger and repeated receipts provide delivery, including
            // on UDP. Avoid a second reliable retry queue inside SCTP; this
            // separate disposable lane also preserves every unsent batch.
            if (batch.count)
                send(destination, Msg::LiveInputs, dkr::online_stability::encode_live_inputs(batch), Lane::Replica);
            batch.count = 0;
        };
        unsigned sent = 0;
        // Fill the repair pipeline before retrying an older batch. A short or
        // stale RTT estimate must not repeatedly select only the same first
        // eight frames while later missing inputs wait for a round trip.
        for (unsigned retry = 0; retry < 2 && sent < 8; ++retry) {
            for (auto frame = first; sent < 8 && frame < end; ++frame) {
                PortInput value;
                if (const auto at = inputs.find({frame, owner}); at != inputs.end())
                    value = at->second.first;
                else if (owner == port() && local_history.contains(frame))
                    value = local_history.at(frame).input;
                else
                    continue;
                // A spike can inflate the measured RTT above a second. For a
                // proven gap blocking confirmation beyond live redundancy,
                // use the normal minimum age on the first batch only. Keep
                // the full RTT interval on retries and all later batches.
                const auto age = blocked && !retry && frame - first < 8 ? std::chrono::milliseconds(100) : period;
                if (repair_times.contains({destination, owner, frame}) != bool(retry) ||
                    !repair_due(destination, owner, frame, age))
                    continue;
                if (batch.count && frame != batch.first + batch.count)
                    flush();
                if (!batch.count)
                    batch.first = frame;
                batch.inputs[batch.count++] = {value.buttons,     value.x,     value.y,
                                               value.accelerator, value.brake, value.driving_flags};
                input_trace.event(owner, destination, 4, frame, observed_now);
                ++sent;
                if (batch.count == 8)
                    flush();
            }
            flush();
        }
    }
    void service_inputs(Clock::time_point now) {
        if (server() || !driver)
            return;
        if (now < proof_at) {
            if (launch.development || phase != Phase::Running || launch.player_count != RacingPorts ||
                port() >= launch.player_count || proof_at - now > std::chrono::milliseconds(67))
                return;
            bool hole = false;
            for (unsigned p = 0; p < launch.player_count; ++p)
                if (p != port() && have_live[p] &&
                    dkr::online_stability::beyond_redundancy(received_next[p], newest_live[p])) {
                    hole = true;
                    break;
                }
            if (!hole)
                return;
        }
        const auto repair_lane = launch.development ? Lane::Control : Lane::Realtime;
        Write proof;
        proof.n(controls).at({cursor.epoch, confirmed()});
        for (const auto n : received_next)
            proof.n(n, 4);
        send(host, Msg::Progress, proof.b, repair_lane);
        unsigned count = 0;
        const auto retry = repair_period(host);
        if (!launch.development)
            repair_live(host, port(), host_received, retry);
        else
            for (const auto& [frame, sample] : local_history)
                if (frame >= host_received && frame < freeze && count < 8 &&
                    repair_due(host, sample.port, frame, retry)) {
                    Write body;
                    body.n(controls)
                        .n(wire::ControllerSampleBytes, 1)
                        .data(wire::controller(sample))
                        .data(command_bytes({}));
                    send(host, Msg::Input, body.b, Lane::Authoritative);
                    input_trace.event(sample.port, host, 4, frame, observed_now);
                    ++count;
                }
        proof_at = now + std::chrono::milliseconds(100);
    }
    Digest signature(const Baseline& b) {
        Write w;
        w.data(b.digest).n(b.magic_actions, 4);
        return hash(w.b);
    }
    void scene_step(Clock::time_point now) {
        std::string e;
        if (phase == Phase::SceneVote && server() && all_votes(scene_votes)) {
            for (const auto& [id, d] : scene_votes) {
                (void)id;
                if (d != phase_digest)
                    throw std::runtime_error("Racing peers disagreed on a confirmed scene boundary.");
            }
            Write w;
            w.at(next()).n(boundary.scene_hash).data(phase_digest);
            racers(Msg::Prepare, w.b);
            phase = Phase::ScenePrepare;
        }
        if (phase == Phase::ScenePrepare) {
            if (!box.quiescent())
                return;
            std::uint64_t proof = 0;
            const auto began = Clock::now();
            const auto result = world.prepared_image(boundary.scene_hash, proof, transition, e);
            if (result == ex::PreparationStep::Failed)
                throw std::runtime_error(e);
            if (result == ex::PreparationStep::Pending)
                return;
            ++cursor.epoch;
            retired_drivers.begin_scene();
            cursor.frame = 0;
            driver.reset();
            offset.reset();
            base = authored = 0;
            const auto loaded = Clock::now();
            auto b = seal(cursor, std::make_shared<Bytes>(std::move(transition)));
            phase_digest = signature(b);
            prepared_at = Clock::now();
            const auto micros = [](Clock::duration t) {
                return static_cast<long long>(std::chrono::duration_cast<std::chrono::microseconds>(t).count());
            };
            std::fprintf(stderr, "[party][arrival] epoch=%llu vote-drain-us=%lld prepare-us=%lld seal-us=%lld\n",
                         static_cast<unsigned long long>(cursor.epoch), micros(began - voted_at),
                         micros(loaded - began), micros(prepared_at - loaded));
            held = b;
            phase = Phase::SceneReady;
            phase_at = now;
            std::fprintf(stderr, "[party][scene] prepared role=%s epoch=%llu frame=%u awaiting=%s\n",
                         server() ? "host" : "racer", static_cast<unsigned long long>(cursor.epoch), cursor.frame,
                         server() ? "racer-proofs" : "host-release");
            if (server()) {
                frozen[local] = phase_digest;
                encode(b);
                for (auto& [id, d] : deliveries) {
                    (void)d;
                    if (!required().contains(id))
                        needing.insert(id);
                }
            } else {
                // This racer just built and captured the confirmed world. While
                // waiting for Go, transfer() must not restore it as an incoming
                // spectator checkpoint. New offers clear admitted_at, and a
                // transfer already in flight must still go through admission.
                if (simulating() && !receiving && !decoding.valid() && !receiver.active())
                    admitted_at = b.next;
                Write w;
                w.at(cursor).data(phase_digest);
                send(host, Msg::Prepared, w.b);
            }
        }
        if (phase == Phase::SceneReady && server() && all_votes(frozen)) {
            for (const auto& [id, d] : frozen) {
                (void)id;
                if (d != phase_digest)
                    throw std::runtime_error("Racing peers constructed different scene baselines.");
            }
            release(cursor);
        }
    }
    void restore_driver(unsigned p, unsigned retired, Cursor at) {
        neutral[p] = false;
        retired_drivers.active &= ~(1U << p);
        retired_drivers.first[p] = 0;
        leaving[p] = 0;
        retry_after[p] = {};
        // A late observer does not receive earlier peer-only departure votes.
        // Carry the other retired ports over the new, proved checkpoint.
        for (unsigned q = 0; q < launch.player_count; ++q) {
            if ((retired & (1U << q)) && !neutral[q]) {
                neutral[q] = true;
                retired_drivers.active |= 1U << q;
            }
        }
        neutral_next[p] = at.frame;
        departure_proofs.clear();
    }
    void return_notices(Clock::time_point now) {
        if (!private_adventure())
            return;
        if (!server()) {
            ReturnOffer request;
            {
                std::scoped_lock lock(hub->mutex);
                // Retry an unanswered choice at most once per second. A new
                // announcement cannot extend the original five-second consent.
                auto& pending = hub->requested_recovery;
                const auto& offer = hub->recovery;
                const auto& snapshot = hub->party.snapshot();
                if (!watching() || !hub->local_watching() || hub->stopping || !offer.current(snapshot) ||
                    now >= offer.expires || offer.epoch != next().epoch) {
                    pending = hub->recovery = {};
                    return;
                }
                if (!pending.choice)
                    return;
                if (offer.choice || !pending.current(snapshot) || now >= pending.expires ||
                    pending.port != offer.port || pending.epoch != offer.epoch || pending.lease != offer.lease ||
                    pending.generation != offer.generation || (pending.choice == 2 && !offer.race)) {
                    pending = {};
                    return;
                }
                if (now < next_return_notice)
                    return;
                request = pending;
                next_return_notice = now + std::chrono::seconds(1);
            }
            Write body;
            body.n(request.port, 1).n(request.lease).n(request.epoch).n(request.generation).n(request.choice, 1);
            send(host, Msg::ReturnChoice, body.b);
            return;
        }
        if (now < next_return_notice || !hosted_adventure() || !vacancy_mask(neutral) || vote || deliveries.empty())
            return;
        next_return_notice = now + std::chrono::seconds(2);
        const auto current = world.scene_view();
        const bool race = !current.menu && current.race_type == 0 && current.level > 0;
        std::scoped_lock lock(hub->mutex);
        const auto generation = hub->party.snapshot().generation;
        if (hub->stopping || generation != roster.snapshot().generation)
            return;
        for (const auto& [id, delivery] : deliveries) {
            if (!delivery.admitted || delivery.sent.epoch != cursor.epoch || !hub->peer(id))
                continue;
            for (unsigned p = 0; p < launch.player_count; ++p) {
                if (!neutral[p] || !hub->departed[p])
                    continue;
                const auto claim = hub->returns.eligible(hub->party, p, id, hub->room_id, hub->launch_serial);
                if (!claim || claim->previous != hub->departed[p])
                    continue;
                const auto pending = hub->returns.pending(hub->party, p, hub->room_id, hub->launch_serial);
                const bool ready =
                    pending && hub->returns.ready(hub->party, p, hub->room_id, hub->launch_serial, cursor.epoch);
                Write body;
                body.n(p, 1)
                    .n(claim->generation)
                    .n(cursor.epoch)
                    .n(generation)
                    .n(race, 1)
                    .n(!pending ? 0
                       : ready  ? 1
                                : 2,
                       1);
                send(id, Msg::ReturnOfferView, body.b);
                break;
            }
        }
    }
    // Cut over only after baseline admission, history approval and explicit choice.
    void consider_return(Clock::time_point now) {
        if (!server() || !hosted_adventure() || vote || !vacancy_mask(neutral) || driver->scene_boundary_pending() ||
            driver->correcting())
            return;
        std::scoped_lock lock(hub->mutex);
        if (hub->stopping || hub->party.snapshot().generation != roster.snapshot().generation)
            return;
        for (unsigned p = 0; p < launch.player_count; ++p) {
            if (!neutral[p] || now < retry_after[p] || !(retired_drivers.mask(confirmed()) & (1U << p)))
                continue;
            const auto claim = hub->returns.ready(hub->party, p, hub->room_id, hub->launch_serial, cursor.epoch);
            if (!claim || hub->departed[p] != claim->previous || !hub->peer(claim->incoming))
                continue;
            const auto d = deliveries.find(claim->incoming);
            if (d == deliveries.end() || !d->second.admitted || d->second.sent.epoch != cursor.epoch ||
                (confirmed() > d->second.sent.frame && confirmed() - d->second.sent.frame > 90))
                continue;
            begin_swap(p, claim->incoming, now);
            if (swap) {
                restoring = claim;
                return_wait.reset();
                retry_after[p] = now + std::chrono::seconds(15);
                text = "Synchronising returning racer";
            }
            break;
        }
    }
    void commit_return(Clock::time_point now) {
        const auto claim = *restoring;
        // Every surviving racer has already frozen and checked the same digest.
        // A transport ACK, follower position or timeout is never a vote.
        if (!viewer_proof) {
            if (!return_wait)
                return_wait = now;
            if (now - *return_wait > std::chrono::milliseconds(750))
                cancel_swap();
            return;
        }
        if (!held || *viewer_proof != frozen.at(local) || signature(*held) != *viewer_proof ||
            held->next != Cursor{cursor.epoch, freeze} || controls == UINT64_MAX || vote) {
            cancel_swap();
            return;
        }
        const auto at = held->next;
        const auto p = claim.port;
        std::string error;
        {
            std::scoped_lock lock(hub->mutex);
            if (hub->stopping || !hub->running || hub->party.snapshot().generation != roster.snapshot().generation ||
                hub->returns.pending(hub->party, p, hub->room_id, hub->launch_serial) != restoring ||
                hub->departed[p] != claim.previous || !neutral[p] || !hub->peer(claim.incoming)) {
                cancel_swap();
                return;
            }
            auto next_roster = returned_roster(hub->party, p, claim.incoming, at);
            if (!next_roster || !hub->party.replace_verified(std::move(*next_roster), error)) {
                cancel_swap();
                return;
            }
            if (!roster.replace_verified(hub->party.snapshot(), error))
                throw std::runtime_error(error);
            hub->departed[p] = 0;
            hub->returns.complete(p);
        }
        restore_driver(p, vacancy_mask(neutral) & ~(1U << p), at);
        held->control_generation = ++controls;
        encoded.reset();
        // Keep only readers already admitted on the continuous confirmed
        // stream. New or recovering readers still require a fresh checkpoint.
        const bool continuous = !encoding.valid() && !encode_pending && feed.next() == at &&
                                feed.baseline(*held, true) == FeedResult::Accepted;
        deliveries.erase(claim.previous);
        deliveries.erase(claim.incoming);
        needing.erase(claim.incoming);
        needing.erase(claim.previous);
        for (const auto& m : roster.snapshot().members) {
            if (m.role != Role::Spectator)
                continue;
            auto d = deliveries.find(m.id);
            if (!continuous || d == deliveries.end() || !d->second.admitted || !d->second.ready_for_frames() ||
                !feed.covers(d->second.sent) || !feed.covers(d->second.queued))
                needing.insert(m.id);
        }
        if (!continuous) {
            feed.clear();
            encode(*held);
        }
        release(at);
    }
    void begin_swap(unsigned p, MemberId incoming, Clock::time_point now) {
        const auto* target = roster.find(incoming);
        if (!server() || phase != Phase::Running || !driver || p >= launch.player_count || !target ||
            target->role != Role::Spectator)
            return;
        // Input authoring is at most 48 ahead of the driver. Freeze beyond all
        // authored input, then admit NO sample at/after that exact cutover.
        const auto head = next().frame;
        // A just-admitted viewer can be several hundred confirmed inputs
        // behind. Schedule the vote further ahead while drivers keep racing.
        // Frame ACKs only inform timing. They never replace a state proof.
        unsigned lead = 64;
        if (auto it = deliveries.find(incoming); it != deliveries.end() && it->second.admitted) {
            const auto sent = it->second.sent;
            if (sent.epoch == cursor.epoch && head > sent.frame && head - sent.frame > 30)
                lead += 2U * std::min(208U, head - sent.frame);
        }
        if (head > UINT32_MAX - lead - 16)
            throw std::runtime_error("Party frame cursor exhausted.");
        viewer_proof.reset();
        full_transfer = false;
        freeze = head + lead;
        std::fprintf(stderr, "[rotation] approaching seat=%u head=%u lead=%u\n", p, head, lead);
        swap = {{p, incoming}};
        phase = Phase::Freeze;
        phase_at = now;
        seat_deadline.start(now, confirmed());
        frozen.clear();
        Write w;
        w.at({cursor.epoch, freeze}).n(p, 1).n(incoming);
        for (const auto& m : roster.snapshot().members)
            if (m.id != local)
                send(m.id, Msg::Freeze, w.b);
        text = "Preparing player swap";
    }
    void swap_step(Clock::time_point now) {
        if (!swap)
            return;
        if (phase == Phase::Freeze && driver && next().frame == freeze && confirmed() == freeze &&
            !driver->correcting() && !frozen.contains(local)) {
            auto b = capture(next());
            held = b;
            const auto proof = signature(b);
            frozen[local] = proof;
            if (!server()) {
                Write w;
                w.at(b.next).data(proof);
                send(host, Msg::Frozen, w.b);
            }
        }
        if (phase == Phase::Freeze && server() && all_votes(frozen)) {
            const auto proof = frozen.at(local);
            for (const auto& [id, d] : frozen) {
                (void)id;
                if (d != proof)
                    throw std::runtime_error("Player swap stopped because peers disagree on the confirmed race.");
            }
            if (restoring) {
                commit_return(now);
                return;
            }
            std::string e;
            {
                std::scoped_lock lock(hub->mutex);
                if (!held || hub->party.snapshot().generation != roster.snapshot().generation) {
                    cancel_swap();
                    return;
                }
                if (!hub->party.propose(host, std::uint8_t(swap->first), swap->second, held->next, held->digest, e)) {
                    cancel_swap();
                    return;
                }
                const auto token = hub->party.snapshot().handover->token;
                for (auto id : required())
                    if (!hub->party.acknowledge(id, token, held->next, held->digest, e))
                        throw std::runtime_error(e);
                if (!roster.replace_verified(hub->party.snapshot(), e))
                    throw std::runtime_error(e);
            }
            phase = Phase::SwapReady;
            phase_at = now;
            prepared.clear();
            update_hub();
        }
        if (phase == Phase::SwapReady && server() && !full_transfer) {
            // Only a matching proof from the chosen, authenticated spectator
            // at this exact confirmed boundary substitutes for a full transfer.
            if (viewer_proof && *viewer_proof == frozen.at(local)) {
                prepared.insert(swap->second);
                std::fprintf(stderr, "[rotation] confirmed playback matched frame=%u\n", freeze);
            } else if (viewer_proof || now - phase_at >= std::chrono::milliseconds(1650)) {
                full_transfer = true;
                needing.insert(swap->second);
                encode(*held);
                std::fprintf(stderr, "[rotation] full admission required frame=%u proof-received=%u\n", freeze,
                             unsigned(bool(viewer_proof)));
            }
        }
        if (phase == Phase::SwapReady && server() && prepared.contains(swap->second)) {
            std::string e;
            const auto pending = *roster.snapshot().handover;
            {
                std::scoped_lock lock(hub->mutex);
                if (!hub->party.snapshot().handover || hub->party.snapshot().handover->token != pending.token ||
                    hub->party.snapshot().generation != roster.snapshot().generation) {
                    cancel_swap();
                    return;
                }
                if (!hub->party.acknowledge(swap->second, pending.token, held->next, held->digest, e) ||
                    !hub->party.transfer(host, held->next, e) || !roster.replace_verified(hub->party.snapshot(), e))
                    throw std::runtime_error(e);
            }
            ++controls;
            held->control_generation = controls;
            encoded.reset();
            feed.clear();
            // The departing driver is now a spectator. Re-subscribe them at
            // this confirmed cutover even if they retained the exact world.
            // A scene change or replacement feed must also reach other viewers.
            for (const auto& m : roster.snapshot().members)
                if (m.id != local && m.role == Role::Spectator)
                    needing.insert(m.id);
            needing.erase(pending.incoming);
            if (pending.outgoing != local && frozen.contains(pending.outgoing) &&
                frozen.at(pending.outgoing) == frozen.at(local)) {
                auto& d = deliveries[pending.outgoing];
                d = {};
                d.continuing = controls;
                d.offered = d.accepted = d.admitted = d.awaiting_ack = true;
                d.sent = d.queued = held->next;
                d.progress = Clock::now();
                needing.erase(pending.outgoing);
            }
            encode(*held);
            release(held->next);
        }
    }
    void cancel_swap() {
        if (!server() || !swap)
            return;
        std::string ignored;
        {
            std::scoped_lock lock(hub->mutex);
            if (hub->party.snapshot().handover)
                hub->party.cancel(host, hub->party.snapshot().handover->token, ignored);
            if (!roster.replace_verified(hub->party.snapshot(), ignored))
                throw std::runtime_error(ignored);
        }
        for (const auto& m : roster.snapshot().members)
            if (m.id != local)
                send(m.id, Msg::Cancel);
        restoring.reset();
        return_wait.reset();
        swap.reset();
        freeze = UINT32_MAX;
        frozen.clear();
        phase = Phase::Running;
        text = "Player swap cancelled";
        update_hub();
    }
    bool pulse(Clock::time_point now, net::PackedInput input, std::string& error) {
        // Party already accounts for each step and live packet in absolute
        // session frames. Binding the legacy Timeline hooks here would count
        // both again using driver-relative frames after a checkpoint rebase.
        dkr::online_stability::PredictionScope prediction(live_delay.prediction_window());
        observed_now = now;
        schedule_now = race_clock ? race_clock->sample(now) : now;
        if (!started) {
            error = "Party runtime is not started.";
            return false;
        }
        PartySnapshot latest;
        leaving.fill(0);
        std::optional<std::pair<unsigned, MemberId>> request, approval;
        bool cancel = false;
        {
            std::scoped_lock lock(hub->mutex);
            if (hub->stopping || !hub->enabled) {
                error.clear();
                return false;
            }
            // The transport publishes a new generation on every roster edit.
            // Avoid copying sixteen member names and handover lists every poll.
            if (!official_eight() || hub->party.snapshot().generation > roster.snapshot().generation)
                latest = hub->party.snapshot();
            request = std::exchange(hub->requested_swap, {});
            approval = std::exchange(hub->approved_swap, {});
            cancel = std::exchange(hub->cancel_swap, false);
            if (server())
                leaving = hub->departed;
        }
        // Prove one boundary at a time, starting with the first missing
        // input. A seat with an earlier gap would stall a later proof.
        std::optional<unsigned> first_gap;
        for (unsigned p = 0; p < leaving.size(); ++p) {
            if (!leaving[p] || retired_port(p))
                continue;
            if (!left_session(leaving[p]) || p >= launch.player_count ||
                roster.snapshot().controls[p].member != leaving[p])
                throw std::runtime_error("A departing racer no longer owns this controller.");
            if (!first_gap || received_next[p] < received_next[*first_gap])
                first_gap = p;
        }
        if (first_gap && restoring)
            cancel_swap();
        if (!first_gap)
            departure_deadline.reset();
        else if (!vote)
            propose_departure(*first_gap, leaving[*first_gap], now);
        if (launch.adventure && !local_admission && (first_gap || vote || vacancy_mask(neutral))) {
            request.reset();
            approval.reset();
        }
        // Transport admission may add/remove watchers, but cannot silently
        // change the four racing leases. Only an agreed runtime Go can do so.
        if (latest.generation > roster.snapshot().generation && latest.controls == roster.snapshot().controls) {
            intents.clear();
            const bool lost = swap && roster.snapshot().handover && !latest.handover;
            if (!roster.replace_verified(std::move(latest), error))
                return false;
            if (lost)
                cancel_swap();
        }
        // A departed viewer can disappear before propose() creates a
        // handover. The verified roster already knows that the target left.
        // Release the approach without waiting for the now useless vote.
        if (server() && phase == Phase::Freeze && swap && !roster.find(swap->second)) {
            std::fprintf(stderr, "[rotation] incoming viewer left seat=%u target=%u\n", swap->first, freeze);
            cancel_swap();
        }
#ifdef DKR_ISOLATED_ROTATION_TEST
        // QA clients use the ordinary request packet. No synthetic votes, state, or acknowledgements.
        if (!server() && std::getenv("DKR_OWNED_CHECK_LOCAL_SIGNAL") && std::getenv("QA_ROTATE") &&
            next().epoch == 92 && next().frame >= 540 && !request) {
            static thread_local bool asked = false;
            const unsigned test_seat = std::getenv("QA_WEB_SEAT") ? launch.player_count - 1 : 0;
            if (!asked && (watching() || port() == test_seat)) {
                for (const auto& m : roster.snapshot().members) {
                    if (m.id == host || m.role != Role::Spectator || (watching() && m.id != local))
                        continue;
                    if (!watching() && std::getenv("QA_VIEW_ONLY"))
                        break;
                    party_request_swap(key, test_seat, m.id);
                    asked = true;
                    std::fprintf(stderr, "[rotation] test request viewer=%u frame=%u\n", unsigned(watching()),
                                 confirmed());
                    break;
                }
            }
        }
#endif
        if (request) {
            Write w;
            w.n(request->first, 1).n(request->second);
            if (server()) {
                Write envelope;
                envelope.n('D', 1).n('P', 1).n('R', 1).n(2, 1).n(unsigned(Msg::Swap), 1).n(match).n(++serial).data(w.b);
                message(local, envelope.b, now);
            } else
                send(host, Msg::Swap, w.b);
        }
        if (!first_gap) {
            return_notices(now);
            consider_return(now);
        }
        if (approval)
            begin_swap(approval->first, approval->second, now);
        if (cancel && server())
            cancel_swap();
        LinkIncoming packet;
        for (unsigned i = 0; i < 128 && party_receive(key, packet); ++i) {
            try {
                message(packet.source, packet.bytes, now);
            } catch (const std::exception& e) {
                // An observer cannot stop required racing peers with malformed
                // playback/seat requests. Required members still fail closed.
                if (server() && !required().contains(packet.source)) {
                    std::fprintf(stderr, "[party][observer-packet] rejected peer=%llu reason=%s\n",
                                 static_cast<unsigned long long>(packet.source), e.what());
                    needing.erase(packet.source);
                    deliveries.erase(packet.source);
                    continue;
                }
                throw std::runtime_error(e.what());
            }
        }
        if (phase == Phase::Admission && now >= admission_log) {
            admission_log = now + std::chrono::seconds(5);
            std::fprintf(
                stderr,
                "[party][admission-progress] authority=%u prepared=%zu required=%zu receiving=%zu decoding=%u encoded=%u deliveries=%zu\n",
                unsigned(server()), prepared.size(), required().size(), receiver.received_bytes(),
                unsigned(decoding.valid()), unsigned(bool(encoded)), deliveries.size());
        }
        if (server() && go && now < release_until && now >= release_retry && !release_packet.empty()) {
            for (const auto& m : roster.snapshot().members)
                if (m.id != local)
                    send(m.id, Msg::Go, release_packet);
            release_retry = now + std::chrono::milliseconds(500);
        }
        if (!server() && phase == Phase::Admission && held && admitted_at == held->next && now >= ready_retry) {
            Write w;
            w.at(held->next).n(held->control_generation).data(held->digest).n(held->magic_actions, 4);
            send(host, Msg::Ready, w.b);
            ++ready_attempts;
            if (ready_attempts == 2 || ready_attempts % 10 == 0)
                std::fprintf(stderr, "[lobby-start] phase=waiting-for-go official=%u attempts=%u\n",
                             unsigned(local_admission), ready_attempts);
            ready_retry = now + std::chrono::milliseconds(500);
        }
        if (!callback_error.empty())
            throw std::runtime_error(callback_error);
        transfer(now);
        if (phase != Phase::Admission && now >= admission_log &&
            ((!simulating() && playback.needs_baseline()) || (server() && !deliveries.empty()))) {
            admission_log = now + std::chrono::seconds(5);
            std::fprintf(
                stderr,
                "[party][checkpoint-progress] authority=%u receiving=%zu active=%u decoding=%u encoded=%u needing=%zu deliveries=%zu\n",
                unsigned(server()), receiver.received_bytes(), unsigned(bool(receiving)), unsigned(decoding.valid()),
                unsigned(bool(encoded)), needing.size(), deliveries.size());
        }
        std::erase_if(deliveries, [&](const auto& entry) { return !roster.find(entry.first); });
        std::erase_if(requested_at, [&](const auto& entry) { return !roster.find(entry.first); });
        if (server() && phase == Phase::Admission && all(prepared))
            release(cursor);
        if (!server() && phase == Phase::Admission && now >= hello_at && !held && !receiving && !decoding.valid()) {
            send(host, Msg::Hello);
            hello_at = now + std::chrono::seconds(2);
        }
        if (!simulating()) {
            if (draining_previous_scene) {
                // Replay at most one already accepted tick. No new feed, votes,
                // or controller actions can attach to the retiring epoch.
                const auto& tail = playback.view();
                std::string reason;
                if (can_drain_previous_scene() && playback.pulse(now, reason) != Work::Failed &&
                    can_drain_previous_scene()) {
                    text = "Watching the finish";
                    return true;
                }
                std::fprintf(stderr, "[spectator][tail] epoch=%llu next=%u queued=%zu failed=%u\n",
                             static_cast<unsigned long long>(tail.next.epoch), tail.next.frame, tail.queued,
                             unsigned(!reason.empty()));
                draining_previous_scene = false;
                playback.request_resync("Loading the confirmed race");
            }
            if (!receiving && !decoding.valid()) {
                if (!buffered.empty() && playback.view().phase != PlaybackPhase::WaitingForBaseline) {
                    std::vector<ConfirmedFrame> batch;
                    const auto first = playback.view().received;
                    auto expected = first;
                    std::erase_if(buffered,
                                  [&](const auto& item) { return item.first < std::pair{first.epoch, first.frame}; });
                    while (batch.size() < 8) {
                        auto f = buffered.find({expected.epoch, expected.frame});
                        if (f == buffered.end())
                            break;
                        const bool boundary = f->second.scene_boundary;
                        batch.push_back(std::move(f->second));
                        buffered.erase(f);
                        ++expected.frame;
                        if (boundary)
                            break;
                    }
                    if (!batch.empty()) {
                        const auto result = playback.append(batch, error);
                        if (result != FeedResult::Accepted && result != FeedResult::Duplicate) {
                            playback.request_resync(error);
                            buffered.clear();
                        }
                    }
                    Write ack;
                    ack.n(active_transfer).at(playback.view().received);
                    send(host, Msg::FrameAck, ack.b);
                }
                const auto simulated_before = playback.view().simulated;
                const bool approaching = phase == Phase::Freeze && swap && swap->second == local &&
                                         playback.view().next.epoch == cursor.epoch && !frozen.contains(local);
                const auto work = approaching ? playback.approach_cutover(now, error) : playback.pulse(now, error);
                if (approaching && work == Work::Ready && playback.view().next == Cursor{cursor.epoch, freeze} &&
                    world.confirmed_count() == freeze && !playback.needs_baseline()) {
                    ready(capture(playback.view().next));
                    frozen[local] = signature(*held);
                    if (coordinator_viewer) {
                        Write proof;
                        proof.at(playback.view().next).data(frozen.at(local));
                        send(host, Msg::Frozen, proof.b);
                    }
                    std::fprintf(stderr, "[rotation] confirmed spectator reached frame=%u\n", freeze);
                }
                if (work == Work::Failed) {
                    const auto at = playback.view().received;
                    const bool retry = observer_retry.failed(at.epoch);
                    std::fprintf(stderr,
                                 "[spectator][admission] failed epoch=%llu frame=%u attempt=%u/%u reason=%.512s\n",
                                 static_cast<unsigned long long>(at.epoch), at.frame, observer_retry.failures(),
                                 dkr::spectator_admission::AdmissionRetry::MaximumFailures, error.c_str());
                    if (!retry) {
                        error = "Spectator playback could not recover after five failures: " + error;
                        return false;
                    }
                    playback.request_resync(error);
                    held.reset();
                    admitted_at.reset();
                    send(host, Msg::Need);
                    error.clear();
                }
                if (playback.view().simulated != simulated_before) {
                    observer_retry.progressed();
                    const auto at = playback.view().next;
                    if (observer_render_epoch != at.epoch) {
                        observer_render_epoch = at.epoch;
                        // Late viewers did not receive the original Go. Enable
                        // their ordinary spectator controls only after a real
                        // confirmed frame has advanced on their admitted world.
                        std::scoped_lock lock(hub->mutex);
                        if (hub->enabled && hub->admitted && !hub->stopping && watching())
                            hub->running = true;
                        std::fprintf(stderr, "[spectator][playback] first-frame epoch=%llu frame=%u\n",
                                     static_cast<unsigned long long>(at.epoch), at.frame - 1);
                    }
                }
                if (held && admitted_at != held->next && playback.view().next == held->next &&
                    playback.view().phase != PlaybackPhase::Retiring)
                    ready(*held);
                if (playback.needs_baseline() && now >= hello_at) {
                    send(host, Msg::Need);
                    hello_at = now + std::chrono::seconds(2);
                }
            }
            if (now >= spectator_report_at) {
                spectator_report_at = now + std::chrono::seconds(5);
                const auto& v = playback.view();
                std::fprintf(
                    stderr,
                    "[spectator][buffer] epoch=%llu next=%u received=%u queued=%zu simulated=%llu resyncs=%llu phase=%u\n",
                    static_cast<unsigned long long>(v.next.epoch), v.next.frame, v.received.frame, v.queued,
                    static_cast<unsigned long long>(v.simulated), static_cast<unsigned long long>(v.resyncs),
                    unsigned(v.phase));
            }
            text = playback.view().status;
            return true;
        }
        // Reaching our confirmed boundary does not prove the host received
        // our final input. Keep the input ledger service alive during votes.
        service_inputs(now);
        if (phase == Phase::SceneVote || phase == Phase::ScenePrepare || phase == Phase::SceneReady) {
            scene_step(now);
            if (now - phase_at > std::chrono::seconds(120))
                throw std::runtime_error("Required party scene agreement timed out.");
            return true;
        }
        if (!driver) {
            if (now - phase_at > std::chrono::seconds(120))
                throw std::runtime_error("Required party admission did not complete within 120 seconds.");
            return true;
        }
        const auto before = next();
        const auto was_confirmed = confirmed();
        bool replayed = false;
        bool omitted_picture = false;
        const bool official = official_eight();
        bool measure_picture = false;
        Clock::time_point picture_started{};
        if (phase == Phase::Running || phase == Phase::Freeze) {
            const bool ordinary_dynamic = !official && dkr::online_stability::control(key)->identity().dynamic;
            live_delay.local_owner(port());
            live_delay.pulse(cursor.epoch, controls, next().frame,
                             phase != Phase::Running || driver->scene_boundary_pending(), delay_network_wait, now,
                             driver->missing_input_mask(),
                             world.requires_confirmed_tick() || last_step == ex::Step::WaitingForConfirmedInput);
            // pulse already obtained the current route snapshot under the lock.
            const bool dynamic = official ? live_delay.dynamic() : ordinary_dynamic;
            if (const auto clock = live_delay.take_host_clock())
                peer_clock.observe_frontier(clock->frame, clock->rtt_ms, schedule_now - (now - clock->received));
            if (!live_delay.capture(
                    {input.buttons, input.stick_x, input.stick_y, input.accelerator, input.brake, input.driving_flags},
                    now))
                throw std::runtime_error("Dynamic input transition queue exceeded its safe bound.");
            delay_fill += live_delay.take_fill();
            const auto lead = live_delay.lead();
            // With no frame of lead, give a short route a few milliseconds
            // to deliver the input before the other end predicts this tick.
            // This only advances the send deadline. Never advance the
            // simulation early, add lead to manual timing or rewrite a sample.
            const bool responsive =
                dynamic && !lead && phase == Phase::Running && !world.requires_confirmed_tick() && !world.in_menu();
            // An observer host also forwards all racing inputs. Use the same
            // bounded transmit margin as a coordinator on these two-hop routes.
            const bool via_authority = local_admission || (roster.find(host) && !roster.find(host)->port);
            // A two-hop race can still lose its lead to retransmits and
            // corrections after the first five seconds. Keep the existing
            // sub-tick send margin without advancing the race clock.
            const bool live_grid =
                launch.player_count == RacingPorts && race_clock && !launch.development && port() < launch.player_count;
            // A player host can spend a whole deadline correcting remote taps. Keep publishing the next
            // due sample at the live frontier even if the rollback cursor is revisiting an older tick.
            const bool buffered = (local_admission || live_grid) && dynamic && lead && phase == Phase::Running &&
                                  !driver->scene_boundary_pending() && !world.requires_confirmed_tick() &&
                                  !world.in_menu();
            const bool early = (responsive || buffered) &&
                               schedule_now + dkr::online_stability::capture_margin(via_authority) >= next_tick;
            const bool sample_due = !dynamic || early || schedule_now >= next_tick || delay_fill ||
                                    lead == dkr::online_stability::MaximumDelay;
            if (sample_due && port() < launch.player_count) {
                // Replaying an old tick does not move the next input deadline.
                // Only author the due racing sample, never advance the replay
                // cursor or apply the early transit margin to a rewound input.
                const bool due_during_replay = (responsive || buffered) && !launch.development &&
                                               schedule_now >= next_tick && driver->correcting() &&
                                               !driver->scene_boundary_pending();
                auto limit = dkr::online_stability::sample_deadline(before.frame, live_delay.clock_frontier(), lead,
                                                                    due_during_replay);
                if (live_grid && (responsive || buffered) && !driver->scene_boundary_pending() &&
                    schedule_now > next_tick) {
                    limit += dkr::online_stability::overdue_samples(
                        std::chrono::duration_cast<std::chrono::nanoseconds>(schedule_now - next_tick));
                }
                while (authored < freeze && authored <= limit && authored - before.frame < 32) {
                    auto value = input;
                    {
                        const auto held = delay_fill ? live_delay.held() : live_delay.take();
                        if (delay_fill)
                            --delay_fill;
                        value = {held.buttons, held.x, held.y, held.accelerator, held.brake, held.driving_flags};
                    }
                    live_delay.authored(authored);
                    sample(value, authored++);
                }
            }
            // Observer exports copy retained confirmed bytes after the step;
            // neither joins nor downloads can suppress a new racing tick.
            service_neutral(now);
            bool advance = schedule_now >= next_tick && next().frame < freeze;
            if (!advance && live_grid && dynamic && phase == Phase::Running && driver->correcting() &&
                !driver->scene_boundary_pending() && !world.requires_confirmed_tick() && !world.in_menu()) {
                unsigned trailing = 0;
                for (unsigned p = 0; p < launch.player_count; ++p)
                    trailing += p != port() && received_next[p] < before.frame;
                const auto due = schedule_now + (std::max(Clock::now(), now) - now);
                if (correction_batch.collect(before.frame, confirmed(), trailing, due, next_tick)) {
                    // Input capture and transport have already run. Poll again
                    // on the normal paced path. Do not create a missing input.
                    pacing.reason(dkr::online_stability::Pause::Pacing);
                    return true;
                }
            }
            const auto run_step = [&] {
                // Preserve the last picture before the vote even when late.
                const bool budgeted =
                    picture_budget.eligible(launch.player_count, launch.development, local_admission, watching()) &&
                    advance && live_pacing(1) && !driver->correcting() && !driver->scene_boundary_pending() &&
                    !world.requires_confirmed_tick() && !world.in_menu() && next().frame >= (official ? 1U : 3U);
                const bool late = schedule_now >= next_tick + Tick / 3;
                const bool near_deadline = schedule_now >= next_tick + Tick / 6;
                // A network delay alone does not justify degrading a smaller
                // party's picture. Require measured local pressure first.
                const bool pressure = launch.player_count == RacingPorts || picture_budget.expensive();
                bool omit =
                    picture_budget.omit(budgeted, pressure && (late || (near_deadline && picture_budget.expensive())));
                if (official && budgeted) {
                    // Packet handling and a preceding correction can consume the
                    // deadline after schedule_now was sampled. Include both.
                    picture_started = Clock::now();
                    const auto due = schedule_now + (std::max(picture_started, now) - now);
                    const auto behind = std::chrono::duration_cast<std::chrono::microseconds>(due - next_tick).count();
                    const auto gap = peer_clock.error(next().frame, due);
                    const bool trailing = gap && *gap > 2.5 && peer_clock.age_ms(due) <= 600;
                    omit = official_draw.omit(std::uint64_t(std::max<std::int64_t>(0, behind)), trailing);
                }
                dkr::runtime::online_presentation::PictureScope picture_scope(omit);
                const auto began = Clock::now();
                if (live_grid && budgeted && !watching() && phase == Phase::Running)
                    driver->prepare_outage_reserve();
                const bool playing = phase == Phase::Running && !launch.development && !watching() &&
                                     !world.requires_confirmed_tick() && !world.in_menu();
                dkr::online_stability::tap::Scope throttle_scope(playing ? unsigned(port()) : 8U);
                const auto result = driver->step(advance);
                const auto cost =
                    std::uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - began).count());
                live_delay.work(cost, result == ex::Step::Replayed, next().frame ? next().frame - 1 : 0,
                                result == ex::Step::Replayed || result == ex::Step::Advanced);
                if (result == ex::Step::Advanced) {
                    dkr::runtime::online_presentation::forward_ticks.fetch_add(1, std::memory_order_relaxed);
                    measure_picture = official && budgeted;
                    omitted_picture = omit;
                    picture_budget.advanced(budgeted, omit, cost);
                    if (picture_budget.samples >= 180) {
                        auto& stats = picture_budget;
                        std::fprintf(stderr, "[party][pictures] frames=%u drawn=%u draw-us=%llu plain-us=%llu\n",
                                     stats.samples, stats.drawn, (unsigned long long)stats.draw_us,
                                     (unsigned long long)stats.plain_us);
                        stats.samples = stats.drawn = 0;
                        stats.draw_us = stats.plain_us = 0;
                    }
                }
                step_us += cost;
                max_step_us = std::max(max_step_us, cost);
                ++steps;
                if (advance && result != ex::Step::Advanced)
                    ++stalls;
                pacing.step(result, cost);
                return result;
            };
            auto step = run_step();
            replayed = step == ex::Step::Replayed;
            // A correction can straddle the local deadline. Finish the due
            // tick before draining another batch of remote corrections.
            // Never replace a transmitted sample, advance a rewound cursor
            // or use a wall-clock reading on a supplied simulation timeline.
            // With a positive lead, the next sample is often already in
            // the queue. Service that deadline too, without sampling twice.
            const bool pending_race_tick =
                (official || live_grid) && dynamic && phase == Phase::Running && next().frame < authored;
            if (replayed && (responsive || pending_race_tick) && !launch.development && !driver->correcting() &&
                !driver->scene_boundary_pending() && next().frame < freeze && next().frame <= authored &&
                port() < launch.player_count && !world.requires_confirmed_tick() && !world.in_menu()) {
                if (!advance && race_clock) {
                    const auto finished = Clock::now();
                    if (race_clock->crossed(schedule_now, next_tick, now, finished)) {
                        if (next().frame == authored && !delay_fill && live_delay.clock_frontier() == authored) {
                            const auto pad = deadline_input ? deadline_input() : input;
                            if (!live_delay.refresh_input({pad.buttons, pad.stick_x, pad.stick_y, pad.accelerator,
                                                           pad.brake, pad.driving_flags},
                                                          finished))
                                throw std::runtime_error("Dynamic input transition queue exceeded its safe bound.");
                            const auto held = live_delay.take();
                            live_delay.authored(authored);
                            sample({held.buttons, held.x, held.y, held.accelerator, held.brake, held.driving_flags},
                                   authored++);
                        }
                        advance = next().frame < authored;
                    }
                }
                if (advance && next().frame < authored) {
                    step = run_step();
                    replayed = step != ex::Step::Advanced;
                }
            }
            last_step = step;
            pacing.reason(dkr::online_stability::pause_reason(step, advance, driver->missing_input_mask(), port()));
            delay_network_wait =
                advance &&
                (step == ex::Step::PredictionLimit || step == ex::Step::WaitingForConfirmedInput ||
                 step == ex::Step::WaitingForLocalInput) &&
                bool(driver->missing_input_mask() & std::uint8_t(~(port() < RacingPorts ? (1U << port()) : 0U)));
            if (step == ex::Step::Failed)
                throw std::runtime_error(driver->error());
            state_check_pulse(now);
            if (step == ex::Step::Advanced) {
                const bool racing = phase == Phase::Running && !world.requires_confirmed_tick() && !world.in_menu();
                auto period = Tick;
                if (!server() && racing) {
                    const bool direct = responsive && !local_admission && !live_delay.host_lead();
                    period = direct ? peer_clock.direct_period(next().frame, schedule_now)
                                    : peer_clock.period(next().frame, schedule_now, local_admission && dynamic);
                }
                // Desktop and browser peers can briefly lose a timeslice under
                // contention. Repay up to four ticks only during active eight-
                // racer driving. Each tick still samples and confirms as usual.
                const auto backlog = racing && launch.player_count == RacingPorts ? 4 : 2;
                next_tick = std::max(next_tick + period, schedule_now - Tick * backlog);
                if (!server() && racing && now >= clock_report_at) {
                    clock_report_at = now + std::chrono::seconds(5);
                    std::fprintf(
                        stderr,
                        "[party][clock] epoch=%llu frame=%u phase-error-frames=%.2f tick-period-us=%lld reference-rtt-ms=%u host-lead=%u reference-frame=%u reference-age-ms=%u\n",
                        static_cast<unsigned long long>(cursor.epoch), next().frame,
                        peer_clock.error(next().frame, schedule_now).value_or(0.),
                        static_cast<long long>(std::chrono::duration_cast<std::chrono::microseconds>(period).count()),
                        peer_clock.reference_rtt_ms(), live_delay.host_lead(), peer_clock.reference_frame(),
                        peer_clock.age_ms(schedule_now));
                }
            }
            if (step == ex::Step::ConfirmedBoundary) {
                if (swap)
                    cancel_swap();
                const auto began = Clock::now();
                if (!world.confirmed_image(boundary, transition, error))
                    throw std::runtime_error(error);
                if (world.confirmed_count() != next().frame || transition.size() != world.contract().state_bytes)
                    throw std::runtime_error("Invalid party scene vote.");
                const auto captured = Clock::now();
                Baseline vote{};
                vote.digest = hash(transition);
                vote.magic_actions = owned_magic_actions(&world);
                phase_digest = signature(vote);
                voted_at = Clock::now();
                std::fprintf(stderr, "[party][vote] epoch=%llu capture-us=%lld seal-us=%lld\n",
                             static_cast<unsigned long long>(cursor.epoch),
                             static_cast<long long>(
                                 std::chrono::duration_cast<std::chrono::microseconds>(captured - began).count()),
                             static_cast<long long>(
                                 std::chrono::duration_cast<std::chrono::microseconds>(voted_at - captured).count()));
                phase = Phase::SceneVote;
                phase_at = now;
                frozen.clear();
                if (!box.retire_for_restore(cursor.epoch, next().frame - 1))
                    throw std::runtime_error("Scene presentation retirement refused.");
                scene_votes[local] = phase_digest;
                if (!server()) {
                    Write w;
                    w.at(next()).n(boundary.scene_hash).data(phase_digest);
                    send(host, Msg::Scene, w.b);
                }
            }
            if ((server() || providing) && !needing.empty() && !encoding.valid() && !current_checkpoint() &&
                phase == Phase::Running && !driver->correcting() && !driver->scene_boundary_pending()) {
                const Cursor at{cursor.epoch, confirmed()};
                if (at == next())
                    encode(capture(at), true);
                else {
                    auto bytes = std::make_shared<Bytes>(world.contract().state_bytes);
                    if (driver->copy_confirmed_checkpoint(*bytes)) {
                        encode({at, match, world.contract().schema, controls, hash(*bytes), bytes,
                                owned_magic_actions(&world)},
                               true);
                        std::fprintf(
                            stderr,
                            "[spectator][checkpoint] retained confirmed epoch=%llu frame=%u live=%u; race continues\n",
                            static_cast<unsigned long long>(at.epoch), at.frame, next().frame);
                    }
                }
            }
        }
        scene_step(now);
        swap_step(now);
        if (swap && server() &&
            (phase == Phase::Freeze && driver ? seat_deadline.expired(now, confirmed())
                                              : now - phase_at > std::chrono::seconds(30))) {
            std::fprintf(stderr, "[rotation] timed out phase=%u target=%u confirmed=%u\n", unsigned(phase), freeze,
                         confirmed());
            cancel_swap();
        }
        if ((phase == Phase::SceneVote || phase == Phase::ScenePrepare || phase == Phase::SceneReady) &&
            now - phase_at > std::chrono::seconds(120))
            throw std::runtime_error("Required party scene agreement timed out.");
        if (driver) {
            input_trace.pulse(next().frame, confirmed(), received_next, driver->missing_input_mask(), now);
            if (now >= cpu_report_at) {
                cpu_report_at = now + std::chrono::seconds(5);
                ex::performance::report();
            }
            const auto after = next();
            const auto& stats = driver->statistics();
            if (after != before || confirmed() != was_confirmed)
                progress = now;
            if (now - progress > std::chrono::seconds(90))
                throw std::runtime_error("Racing peers made no confirmed progress for 90 seconds.");
            // A completed replay can revisit the same displayed tick many
            // times. Give the next natural picture priority when that tick
            // already reached the renderer. A retired, unsubmitted picture
            // still needs a replacement. Never defer the simulation tick.
            const bool stable = after.frame && !driver->correcting() && !driver->scene_boundary_pending() &&
                                (phase == Phase::Running || phase == Phase::Freeze);
            if (omitted_picture)
                deferred_picture.reset();
            bool publish = stable && !omitted_picture && (after != before || replayed);
            if (publish && replayed && phase == Phase::Running) {
                const auto finished = schedule_now + ((std::max)(Clock::now(), now) - now);
                const bool racing = !world.requires_confirmed_tick() && !world.in_menu();
                const bool imminent = finished + (after == before ? Tick / 2 : Tick / 8) >= next_tick;
                if ((after == before && imminent) ||
                    (racing && (imminent || box.already_submitted(after.epoch, after.frame - 1)))) {
                    deferred_picture = after;
                    publish = false;
                }
            } else if (stable && deferred_picture == after && schedule_now >= next_tick) {
                // If the predicted successor is blocked, do not strand the
                // corrected image while waiting for input or confirmation.
                publish = true;
            }
            if (publish) {
                deferred_picture.reset();
                if (!world.publish_current(after.epoch, after.frame - 1, error))
                    throw std::runtime_error(error);
                dkr::online_stability::response::reached(after.epoch, after.frame - 1,
                                                         dkr::online_stability::response::Stage::Publish);
            }
            if (measure_picture) {
                const auto finished = Clock::now();
                const auto us = std::chrono::duration_cast<std::chrono::microseconds>(finished - picture_started);
                official_draw.advanced(omitted_picture, std::uint64_t(us.count()));
                confirmed_pace.observe(after.epoch, confirmed(), finished);
            } else if (official && (phase != Phase::Running || last_step == ex::Step::Advanced)) {
                official_draw = {};
                confirmed_pace.reset();
            }
            const auto trim = confirmed() > 96 ? confirmed() - 96 : 0;
            const auto redundant = authored > 8 ? authored - 8 : base;
            const auto local_trim = server() ? redundant : std::min({confirmed(), host_received, redundant});
            const auto time_trim = std::min(trim, local_trim);
            // This also runs on idle and replay pulses. Retire the expired
            // prefix only, preserving every entry at the cutoff and beyond.
            while (!inputs.empty() && inputs.begin()->first.first < trim)
                inputs.erase(inputs.begin());
            while (!local_history.empty() && local_history.begin()->first < local_trim)
                local_history.erase(local_history.begin());
            while (!input_times.empty() && input_times.begin()->first.first < time_trim)
                input_times.erase(input_times.begin());
            // Repair keys are destination-first. Re-scan only when the
            // retention cutoff moves. A repair requires a retained input time.
            if (time_trim > retired_repairs) {
                std::erase_if(repair_times, [&](const auto& item) { return std::get<2>(item.first) < time_trim; });
                retired_repairs = time_trim;
            }
            if (local_history.size() > 128 || inputs.size() > RacingPorts * 160 ||
                repair_times.size() > RacingPorts * RacingPorts * 160)
                throw std::runtime_error("Racing receipt history exceeded its bounded window.");
            if (now >= performance_at) {
                performance_at = now + std::chrono::seconds(5);
                std::fprintf(
                    stderr,
                    "[party][performance] epoch=%llu next=%u confirmed=%u delay=%u window=%u rollbacks=%u replayed=%u largest=%u predictions=%u step-avg-us=%llu step-max-us=%llu blocked-pulses=%u\n",
                    static_cast<unsigned long long>(cursor.epoch), after.frame, confirmed(),
                    unsigned(live_delay.lead()), unsigned(live_delay.prediction_window()), stats.rollbacks,
                    stats.replayed_frames, stats.largest_rollback, stats.predicted_frames,
                    static_cast<unsigned long long>(steps ? step_us / steps : 0),
                    static_cast<unsigned long long>(max_step_us), stalls);
                steps = stalls = 0;
                step_us = max_step_us = 0;
            }
        }
        if (phase == Phase::Running)
            text = watching() ? "Watching the race" : "Rollback";
        {
            std::scoped_lock lock(hub->mutex);
            hub->status = text;
        }
        return true;
    }
};
PartyRuntime::PartyRuntime(const void* k, ex::OwnedGame& w, ex::PresentationMailbox& b, net::LaunchDescriptor l,
                           HashState h)
    : impl_(std::make_unique<Impl>(k, w, b, l, std::move(h))) {}
PartyRuntime::~PartyRuntime() = default;
bool PartyRuntime::begin(std::string& error) try { return impl_->begin(error); } catch (const std::exception& e) {
    error = e.what();
    return false;
}
bool PartyRuntime::pulse(Clock::time_point now, net::PackedInput input, std::string& error) try {
    impl_->pacing.begin(Clock::now());
    using Pause = dkr::online_stability::Pause;
    const auto phase = impl_->phase;
    impl_->pacing.reason(phase == Impl::Phase::Admission      ? Pause::Admission
                         : phase == Impl::Phase::ScenePrepare ? Pause::ScenePreparation
                         : phase == Impl::Phase::SceneVote || phase == Impl::Phase::SceneReady ||
                                 phase == Impl::Phase::SwapReady
                             ? Pause::ScenePeers
                             : Pause::Running);
    struct End {
        Impl& game;
        ~End() {
            const auto ended = Clock::now();
            game.pacing.end(ended);
            game.pacing.report(game.cursor.epoch, game.next().frame, game.confirmed(), ended);
        }
    } end{*impl_};
    return impl_->pulse(now, input, error);
} catch (const std::exception& e) {
    impl_->input_trace.dump();
    error = e.what();
    return false;
}
void PartyRuntime::enable_state_check(bool enabled) {
    impl_->state_check = enabled;
}
void PartyRuntime::use_live_clock(std::function<net::PackedInput()> sample) {
    if (!impl_->started) {
        impl_->race_clock.emplace();
        impl_->deadline_input = std::move(sample);
    }
}
bool PartyRuntime::watching() const {
    return impl_->watching();
}
unsigned PartyRuntime::local_port() const {
    return impl_->port();
}
Cursor PartyRuntime::next() const {
    return impl_->next();
}
std::uint32_t PartyRuntime::confirmed() const {
    return impl_->confirmed();
}
ex::Statistics PartyRuntime::statistics() const {
    auto stats = impl_->driver ? impl_->driver->statistics() : ex::Statistics{};
    // Driver-local frame zero after a handover is still mid-race.
    stats.next_frame = impl_->next().frame;
    stats.confirmed_frames = impl_->confirmed();
    return stats;
}
std::string PartyRuntime::status() const {
    return impl_->text;
}
dkr::online_stability::StartProgress PartyRuntime::start_progress() const {
    return impl_->start_progress();
}
bool PartyRuntime::replay_ready() const {
    if (!impl_->driver || impl_->last_step != ex::Step::Replayed || !impl_->live_pacing())
        return false;
    // If the last replay tick used up the remaining time and input is not
    // authored yet, poll controls again instead of parking for a millisecond.
    return impl_->driver->correcting() ||
           (impl_->race_clock &&
            impl_->race_clock->crossed(impl_->schedule_now, impl_->next_tick, impl_->observed_now, Clock::now()));
}
bool PartyRuntime::forward_due() const {
    return impl_->driver && impl_->race_clock && impl_->last_step == ex::Step::Advanced && impl_->live_pacing() &&
           impl_->race_clock->crossed(impl_->schedule_now, impl_->next_tick, impl_->observed_now, Clock::now());
}
dkr::online_stability::Pause PartyRuntime::pause_reason() const {
    return impl_->pacing.reason();
}
} // namespace dkr::runtime::spectators
