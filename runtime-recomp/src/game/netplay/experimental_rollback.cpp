#include "../rollback_policy.hpp"
#include "online_stability/live_delay.hpp"
#include "confirmed_observer.hpp"
#include "online_presentation/adaptive_picture.hpp"
#include "experimental_rollback.hpp"
#include "online_stability/tap_prediction.hpp"
#include "experimental_checkpoint_hash.hpp"
#include "experimental_performance.hpp"
#include "online_presentation/local_pass.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <system_error>
#include <thread>
#include <chrono>
#include <cstdio>
#include <exception>
#include <limits>
// After every other header: its macros must not reach them.
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <time.h>
#endif

namespace dkr::runtime::netplay::experimental {

namespace {
// CPU time of the calling thread, 0 when the platform has no such clock.
// Profiling only (DKR_ROLLBACK_PROFILE): never read by the simulation.
std::uint64_t thread_cpu_nanoseconds() noexcept {
#ifdef _WIN32
    FILETIME created{}, exited{}, kernel{}, user{};
    if (!GetThreadTimes(GetCurrentThread(), &created, &exited, &kernel, &user))
        return 0;
    const auto ticks = [](const FILETIME& time) {
        return (std::uint64_t(time.dwHighDateTime) << 32) | time.dwLowDateTime;
    };
    return (ticks(kernel) + ticks(user)) * 100U;
#elif defined(CLOCK_THREAD_CPUTIME_ID)
    timespec now{};
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &now) != 0)
        return 0;
    return std::uint64_t(now.tv_sec) * 1000000000ULL + std::uint64_t(now.tv_nsec);
#else
    return 0;
#endif
}
std::atomic<std::uint32_t> g_check_state_every{0U};
std::atomic<bool> g_check_verify_forced{false};
std::atomic<std::uint32_t> g_check_corrupt_state_at{0U};

// The optional self-test transcript is a diagnostic sink. Never hold its
// mutex while touching a file. Preserve every sample in order, even on exit.
// The live state comparison still consumes saved_hash synchronously.
class CheckpointTranscript {
    struct Entry {
        std::uint64_t epoch, hash;
        std::uint32_t frame;
        long long micros;
    };
    std::array<Entry, 128> rows_{};
    std::size_t head_ = 0, count_ = 0;
    bool stopping_ = false;
    std::mutex mutex_;
    std::condition_variable ready_, space_;
    std::thread writer_;

    static void print(Entry e) {
        std::fprintf(stderr, "[check][state] epoch=%llu frame=%u hash=%016llX us=%lld\n",
                     static_cast<unsigned long long>(e.epoch), e.frame, static_cast<unsigned long long>(e.hash),
                     e.micros);
    }
    void drain() {
        for (;;) {
            std::unique_lock lock(mutex_);
            ready_.wait(lock, [&] { return stopping_ || count_; });
            if (!count_)
                return;
            const Entry e = rows_[head_];
            head_ = (head_ + 1) % rows_.size();
            --count_;
            lock.unlock();
            space_.notify_one();
            print(e);
        }
    }

  public:
    CheckpointTranscript() {
        try {
            writer_ = std::thread([this] { drain(); });
        } catch (const std::system_error&) {
        } // Resource exhaustion uses synchronous output.
    }
    ~CheckpointTranscript() {
        if (!writer_.joinable())
            return;
        {
            std::lock_guard lock(mutex_);
            stopping_ = true;
        }
        ready_.notify_one();
        writer_.join();
    }
    void record(std::uint64_t epoch, std::uint32_t frame, std::uint64_t hash, long long micros) {
        Entry e{epoch, hash, frame, micros};
        if (!writer_.joinable())
            return print(e);
        std::unique_lock lock(mutex_);
        space_.wait(lock, [&] { return count_ < rows_.size(); });
        rows_[(head_ + count_) % rows_.size()] = e;
        ++count_;
        lock.unlock();
        ready_.notify_one();
    }
};
CheckpointTranscript& transcript() {
    static CheckpointTranscript writer;
    return writer;
}

// Profile exceptionally slow confirmed frames independently of aggregate tick
// time. The disabled path neither reads the clock nor formats log entries.
class ConfirmationTrace {
    using Clock = std::chrono::steady_clock;
    const bool enabled_ = performance::enabled();
    Clock::time_point last_ = enabled_ ? Clock::now() : Clock::time_point{};
    std::uint32_t frame_ = 0;
    const char* slowest_ = nullptr;
    long long worst_ = 0;

  public:
    void mark(const char* phase, std::uint32_t frame) {
        if (!enabled_)
            return;
        const auto now = Clock::now();
        const auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(now - last_).count();
        if (elapsed > worst_) {
            worst_ = elapsed;
            slowest_ = phase;
            frame_ = frame;
        }
        last_ = now;
    }
    void report(std::uint64_t epoch) const {
        if (worst_ >= 16000)
            std::fprintf(stderr, "[rollback][slow-confirm] epoch=%llu frame=%u phase=%s us=%lld\n",
                         static_cast<unsigned long long>(epoch), frame_, slowest_, worst_);
    }
};
} // namespace

void set_check_verify_forced(bool forced) {
    g_check_verify_forced.store(forced, std::memory_order_relaxed);
}
bool check_verify_forced() {
    return g_check_verify_forced.load(std::memory_order_relaxed);
}
void set_check_corrupt_state_at(std::uint32_t frame) {
    g_check_corrupt_state_at.store(frame, std::memory_order_relaxed);
}
std::uint32_t check_corrupt_state_at() {
    return g_check_corrupt_state_at.load(std::memory_order_relaxed);
}

void set_check_state_log_interval(std::uint32_t every) {
    if (every)
        (void)transcript();
    g_check_state_every.store(every, std::memory_order_relaxed);
}

Driver::Driver(Simulation& simulation) : simulation_(simulation) {}

bool Driver::valid_contract(const SimulationContract& contract) {
    return contract.schema != 0U && contract.state_bytes != 0U && contract.state_bytes <= 32U * 1024U * 1024U &&
           contract.state_domains == kRequiredStateDomains && contract.quiescent_tick_boundary &&
           contract.transactional_restore && contract.deferred_external_effects;
}

bool Driver::fail(std::string message) {
    // Never fall through into the stable simulation at a speculative cursor.
    // Returning to a different mode is an explicit new lobby/scene operation.
    if (error_.empty())
        error_ = std::move(message);
    prepared_restore_.reset();
    return false;
}

bool Driver::start(Configuration configuration, std::string& error) {
    // Reject before disturbing an existing scene or invoking any adapter.
    const auto contract = simulation_.contract();
    if (!valid_contract(contract) || configuration.epoch == 0U || configuration.players < 2U ||
        configuration.players > kMaximumPlayers || configuration.prediction_window < 2U ||
        configuration.prediction_window > 20U || configuration.checkpoint_budget_bytes < contract.state_bytes * 3U ||
        configuration.checkpoint_budget_bytes > 512U * 1024U * 1024U ||
        (active_ &&
         (configuration.epoch <= configuration_.epoch || statistics_.next_frame != statistics_.confirmed_frames))) {
        error = "Rollback requires a complete replay-safe simulation contract and a new scene epoch.";
        return false;
    }
    try {
        // Stage allocations and the initial checkpoint before replacing the
        // active history. The adapter is unchanged if admission fails.
        auto checkpoints = std::make_unique<dkr::online_stability::SnapshotHistory<RollbackStateStore>>(
            contract.state_bytes, configuration.prediction_window,
            configuration.checkpoint_budget_bytes - contract.state_bytes);
        std::vector<std::uint8_t> scratch(contract.state_bytes);
        if (!simulation_.capture(scratch, error))
            return false;
        if (!checkpoints->save(0U, scratch, checkpoint_hash(scratch)) ||
            checkpoints->allocated_bytes() + scratch.capacity() > configuration.checkpoint_budget_bytes) {
            error = "Rollback checkpoint budget is insufficient.";
            return false;
        }
        std::fprintf(stderr, "[rollback][checkpoints] direct=%u state-bytes=%zu retained-bytes=%zu budget=%zu\n",
                     unsigned(checkpoints->direct()), contract.state_bytes,
                     checkpoints->allocated_bytes() + scratch.capacity(), configuration.checkpoint_budget_bytes);
        configuration_ = configuration;
        contract_ = contract;
        checkpoints_ = std::move(checkpoints);
        scratch_ = std::move(scratch);
        capture_hash_ = {};
        prepared_restore_.reset();
        for (auto& frame : frames_)
            frame = {};
        confirmed_inputs_ = {};
        statistics_ = {};
        statistics_.checkpoint_bytes = checkpoints_->allocated_bytes() + scratch_.capacity();
        dirty_frame_ = boundary_frame_ = UINT32_MAX;
        resource_frame_ = UINT32_MAX;
        resource_restore_pending_ = false;
        replay_goal_ = 0U;
        committed_boundary_ = false;
        active_ = true;
        error_.clear();
        error.clear();
        return true;
    } catch (const std::exception& exception) {
        error = std::string("Rollback admission failed: ") + exception.what();
        return false;
    }
}

Driver::Frame* Driver::find(std::uint32_t frame) {
    auto& value = frames_[frame % kHistory];
    return value.valid && value.number == frame ? &value : nullptr;
}

Driver::Frame& Driver::entry(std::uint32_t frame) {
    auto& value = frames_[frame % kHistory];
    if (!value.valid || value.number != frame) {
        // Reuse only storage, never the old ring entry's input/effect contents.
        // start() still releases all capacities at a new scene epoch.
        auto effects = std::move(value.output.effects);
        effects.clear();
        value = {};
        value.output.effects = std::move(effects);
        value.number = frame;
        value.valid = true;
    }
    return value;
}

InputResult Driver::receive(std::uint64_t epoch, std::uint8_t owner, std::uint32_t frame, PackedInput input,
                            dkr::sdk2::Command command) {
    if (!active())
        return InputResult::Failed;
    if (epoch != configuration_.epoch)
        return InputResult::StaleEpoch;
    if (!command.valid() || (owner != 0 && !command.empty()))
        return InputResult::OutOfRange;
    if (owner >= configuration_.players ||
        static_cast<std::uint64_t>(frame) > static_cast<std::uint64_t>(statistics_.next_frame) + kFutureInputs ||
        (frame < statistics_.confirmed_frames && statistics_.confirmed_frames - frame >= kHistory - kFutureInputs)) {
        return InputResult::OutOfRange;
    }
    auto* existing = find(frame);
    const auto mask = static_cast<std::uint8_t>(1U << owner);
    if (existing && (existing->actual_mask & mask)) {
        if (existing->actual[owner] == input && (owner != 0 || existing->actual_command == command))
            return InputResult::Duplicate;
        fail("An authenticated owner supplied conflicting final input for the same experimental frame.");
        return InputResult::Conflict;
    }
    if (frame < statistics_.confirmed_frames)
        return InputResult::OutOfRange;
    auto& value = entry(frame);
    dkr::online_stability::input_arrival(owner, frame);
    value.actual[owner] = input;
    if (owner == 0)
        value.actual_command = command;
    value.actual_mask |= mask;
    if (value.simulated && (((value.dependencies & mask) && value.used[owner] != input) ||
                            (owner == 0 && value.used_command != command))) {
        dirty_frame_ = (std::min)(dirty_frame_, frame);
    }
    return InputResult::Accepted;
}

FrameInputs Driver::predict(const Frame& frame) {
    // Never predict from a newer input which happened to arrive first. Replay
    // rebuilds every dependent prediction in chronological order.
    auto inputs = confirmed_inputs_;
    if (frame.number > statistics_.confirmed_frames) {
        if (const auto* previous = find(frame.number - 1U); previous && previous->simulated) {
            inputs = previous->used;
        }
    }
    for (std::uint8_t slot = 0U; slot < configuration_.players; ++slot) {
        const unsigned bit = 1U << slot;
        if (frame.actual_mask & bit) {
            inputs[slot] = frame.actual[slot];
            continue;
        }
        namespace tap = dkr::online_stability::tap;
        if (tap::excluded >= configuration_.players || slot == tap::excluded || frame.number < tap::history ||
            inputs[slot].driving_flags)
            continue;
        unsigned ahead = 1;
        std::uint32_t pattern = 0;
        unsigned count = 0;
        for (unsigned back = 1; back <= frame.number && back <= tap::history + tap::horizon; ++back) {
            auto* past = find(frame.number - back);
            if (!past)
                break;
            if (!(past->actual_mask & bit)) {
                if (count || ++ahead > tap::horizon + 1)
                    break;
                continue;
            }
            const auto& input = past->actual[slot];
            if (input.driving_flags)
                break;
            pattern |= std::uint32_t(bool(input.buttons & tap::throttle)) << count;
            if (++count == tap::history || ahead > tap::horizon)
                break;
        }
        if (count == tap::history || (count && ahead > tap::horizon)) {
            auto& buttons = inputs[slot].buttons;
            buttons = std::uint16_t((buttons & ~tap::throttle) | (tap::down(pattern, ahead) ? tap::throttle : 0));
        }
    }
    for (std::size_t slot = configuration_.players; slot < inputs.size(); ++slot)
        inputs[slot] = {};
    return inputs;
}

bool Driver::save(std::uint32_t frame) {
    prepared_restore_.reset(); // capture overwrites the sole staged checkpoint.
    std::string detail;
    online_stability::CaptureStamp stamp{};
    auto target = checkpoints_->staging(frame, &stamp);
    const bool direct = !target.empty();
    if (!direct)
        target = scratch_;
    {
        performance::Scope timing(performance::Stage::Capture);
        if (!(direct ? simulation_.capture_slot(target, stamp, detail) : simulation_.capture(target, detail)))
            return fail("Checkpoint capture failed: " + detail);
    }
    std::uint64_t hash;
    {
        performance::Scope timing(performance::Stage::Hash);
        if (direct && stamp.source) {
            hash = capture_hash_.compute(target, stamp, scratch_);
        } else {
            capture_hash_ = {};
            hash = checkpoint_hash(target);
        }
    }
    performance::Scope store_timing(performance::Stage::Store);
    if (!checkpoints_->save(frame, target, hash, stamp))
        return fail("The experimental checkpoint store rejected a frame.");
    checkpoints_->trim_spares(configuration_.checkpoint_budget_bytes - scratch_.capacity());
    statistics_.checkpoint_bytes = checkpoints_->allocated_bytes() + scratch_.capacity();
    if (statistics_.checkpoint_bytes > configuration_.checkpoint_budget_bytes)
        return fail("Rollback exceeded its bounded checkpoint budget.");
    return true;
}

RestoreStep Driver::restore(std::uint32_t frame) {
    if (prepared_restore_ != frame) {
        performance::Scope timing(performance::Stage::Load);
        prepared_restore_.reset();
        std::uint64_t hash = 0U;
        auto image = checkpoints_->retained(frame, hash);
        if (!checkpoints_->direct() && checkpoints_->load(frame, scratch_, &hash))
            image = scratch_;
        if (image.empty() || checkpoint_hash(image) != hash) {
            fail("Experimental correction has no intact checkpoint; gameplay was not rewound.");
            return RestoreStep::Failed;
        }
        prepared_restore_ = frame;
        ++statistics_.restore_checkpoint_loads;
    }
    // Pending performs no simulation/capture/store mutation. Reacquire the
    // validated slot by frame after the fence. Earlier late input changes
    // the frame and forces a new integrity check before any restore.
    std::string detail;
    const auto readiness = simulation_.prepare_restore(configuration_.epoch, frame, detail);
    if (readiness == RestoreStep::Pending)
        return readiness;
    if (readiness != RestoreStep::Ready) {
        fail("Speculative output retirement failed; gameplay was not rewound: " + detail);
        return RestoreStep::Failed;
    }
    {
        performance::Scope timing(performance::Stage::Restore);
        std::uint64_t ignored = 0;
        std::span<const std::uint8_t> image = scratch_;
        online_stability::MirrorStamp stamp{};
        if (checkpoints_->direct())
            image = checkpoints_->retained(frame, ignored, &stamp);
        if (image.empty() || !simulation_.restore_slot(image, stamp, detail)) {
            fail("Transactional restore failed: " + detail);
            return RestoreStep::Failed;
        }
    }
    prepared_restore_.reset();
    checkpoints_->discard_after(frame);
    return RestoreStep::Ready;
}

bool Driver::confirm() {
    performance::Scope confirmation(performance::Stage::Confirm);
    ConfirmationTrace trace;
    const auto all = static_cast<std::uint8_t>((1U << configuration_.players) - 1U);
    while (statistics_.confirmed_frames < statistics_.next_frame) {
        auto* frame = find(statistics_.confirmed_frames);
        if (!frame || !frame->simulated || frame->actual_mask != all)
            break;
        // Real inputs may arrive between step() calls. They cannot become
        // irreversible before a correction has actually been simulated.
        bool corrected = true;
        for (unsigned owner = 0; owner < configuration_.players; ++owner)
            if ((frame->dependencies & (1U << owner)) && frame->used[owner] != frame->actual[owner])
                corrected = false;
        if (frame->used_command != frame->actual_command)
            corrected = false;
        if (!corrected)
            break;
        std::string detail;
        if (!simulation_.commit(configuration_.epoch, frame->number, frame->output.effects,
                                frame->output.scene_boundary, detail)) {
            return fail("Confirmed effect delivery failed (will not retry): " + detail);
        }
        trace.mark("effect-delivery", frame->number);
        // An observer sees actual, committed inputs only. Observation is
        // noexcept and opt-in; spectator failures never abort this commit.
        static_assert(dkr::runtime::spectators::RacingPorts == kMaximumPlayers);
        std::array<dkr::runtime::spectators::PortInput, dkr::runtime::spectators::RacingPorts> observed{};
        for (std::size_t slot = 0; slot < configuration_.players; ++slot) {
            const auto& input = frame->actual[slot];
            observed[slot] = {input.buttons,     input.stick_x, input.stick_y,
                              input.accelerator, input.brake,   input.driving_flags};
        }
        dkr::runtime::spectators::observe_confirmed(configuration_.epoch, frame->number, observed,
                                                    frame->actual_command.words, frame->output.scene_boundary);
        trace.mark("observer", frame->number);
        confirmed_inputs_ = frame->actual;
        ++statistics_.confirmed_frames;
        // The hash saved with the confirmed frame's retained checkpoint: the
        // self-test log line (scripts/compare_state_hashes.py) and the live
        // cross-architecture check read the same value, hashed once.
        const auto log_every = g_check_state_every.load(std::memory_order_relaxed);
        const bool log_due = log_every != 0U && statistics_.confirmed_frames % log_every == 0U;
        const std::uint32_t sample_frame = state_sample_base_ + statistics_.confirmed_frames;
        const bool sample_due = state_samples_on_ && sample_frame % kStateCheckEvery == 0U;
        if (log_due || sample_due) {
            // Only paged reconstruction needs the pending restore buffer.
            if (!checkpoints_->direct())
                prepared_restore_.reset();
            const auto began = std::chrono::steady_clock::now();
            std::uint64_t saved_hash = 0;
            const bool found = checkpoints_->direct()
                                   ? !checkpoints_->retained(statistics_.confirmed_frames, saved_hash).empty()
                                   : checkpoints_->load(statistics_.confirmed_frames, scratch_, &saved_hash);
            if (found) {
                trace.mark("retained", frame->number);
                if (log_due) {
                    const auto micros =
                        std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - began);
                    transcript().record(configuration_.epoch, statistics_.confirmed_frames, saved_hash, micros.count());
                    trace.mark("state-log", frame->number);
                }
                if (sample_due) {
                    if (state_samples_.size() >= kStateSamples)
                        state_samples_.pop_front();
                    state_samples_.push_back({configuration_.epoch, sample_frame, saved_hash});
                }
            }
        }
        trace.mark("state-sample", frame->number);
        frame->output.effects.clear();
        if (frame->output.scene_boundary) {
            committed_boundary_ = true;
            break;
        }
    }
    // Experimental history needs no recovery frame older than confirmation.
    // Reclaim those groups and their capacities rather than allowing spare
    // full-RAM checkpoints from repeated correction to accumulate. Stable
    // callers keep their original retention/reuse policy and do not use this.
    checkpoints_->retire_before(statistics_.confirmed_frames);
    trace.mark("retirement", statistics_.confirmed_frames);
    trace.report(configuration_.epoch);
    checkpoints_->trim_spares(configuration_.checkpoint_budget_bytes - scratch_.capacity());
    return true;
}

bool Driver::correcting() const {
    return active() && (dirty_frame_ != UINT32_MAX || statistics_.next_frame < replay_goal_);
}
std::uint8_t Driver::missing_input_mask() const {
    const auto frame = statistics_.confirmed_frames;
    const auto& value = frames_[frame % kHistory];
    const auto actual = value.valid && value.number == frame ? value.actual_mask : 0;
    return std::uint8_t(((1U << configuration_.players) - 1U) & ~actual);
}

Step Driver::step(bool allow_advance) {
    if (const auto requested = dkr::online_stability::requested_prediction_window();
        requested && *requested != prediction_window()) {
        std::string detail;
        if (!set_prediction_window(*requested, detail)) {
            fail(detail);
            return Step::Failed;
        }
    }
    dkr::online_stability::WorkScope response_work(statistics_.next_frame, statistics_.replayed_frames);
    if (!active())
        return Step::Failed;
    if (committed_boundary_)
        return Step::ConfirmedBoundary;
    try {
        if (resource_restore_pending_) {
            const auto restored = restore(resource_frame_);
            if (restored == RestoreStep::Pending)
                return Step::WaitingForPresentation;
            if (restored != RestoreStep::Ready)
                return Step::Failed;
            resource_restore_pending_ = false;
        }
        if (dirty_frame_ != UINT32_MAX) {
            const auto from = dirty_frame_;
            if (from < statistics_.confirmed_frames || from >= statistics_.next_frame) {
                fail("Experimental correction crossed the confirmed frame boundary.");
                return Step::Failed;
            }
            const auto end = (std::max)(statistics_.next_frame, replay_goal_);
            const auto restored = restore(from);
            if (restored == RestoreStep::Pending)
                return Step::WaitingForPresentation;
            if (restored != RestoreStep::Ready)
                return Step::Failed;
            for (auto frame = from; frame < end; ++frame) {
                if (auto* value = find(frame)) {
                    value->simulated = false;
                    value->output.effects.clear();
                    value->output.scene_boundary = false;
                }
            }
            ++statistics_.rollbacks;
            statistics_.largest_rollback = (std::max)(statistics_.largest_rollback, end - from);
            statistics_.next_frame = from;
            replay_goal_ = end;
            resource_frame_ = UINT32_MAX;
            resource_restore_pending_ = false;
            dirty_frame_ = UINT32_MAX;
            boundary_frame_ = UINT32_MAX;
        }
        if (!confirm())
            return Step::Failed;
        if (committed_boundary_)
            return Step::ConfirmedBoundary;
        if (boundary_frame_ != UINT32_MAX)
            return Step::AwaitingBoundaryConfirmation;
        if (statistics_.next_frame >= replay_goal_ &&
            statistics_.next_frame - statistics_.confirmed_frames >=
                checkpoints_->prediction_limit(configuration_.prediction_window))
            return Step::PredictionLimit;
        // A scene epoch is finite; wrapping a frame number could alias an old
        // authenticated packet and must not be treated as an ordinary tick.
        if (statistics_.next_frame == UINT32_MAX) {
            fail("Experimental scene frame counter exhausted.");
            return Step::Failed;
        }
        const bool replay = statistics_.next_frame < replay_goal_;
        if (!allow_advance && !replay)
            return Step::WaitingForLocalInput;
        auto& frame = entry(statistics_.next_frame);
        const auto all = static_cast<std::uint8_t>((1U << configuration_.players) - 1U);
        const bool agreed = frame.actual_mask == all && statistics_.next_frame == statistics_.confirmed_frames;
        if ((simulation_.requires_confirmed_tick() || resource_frame_ == frame.number ||
             !frame.actual_command.empty()) &&
            !agreed)
            return Step::WaitingForConfirmedInput;
        std::string detail;
        if (!checkpoints_->make_room())
            return Step::PredictionLimit;
        const auto readiness = simulation_.prepare_tick(configuration_.epoch, frame.number, agreed, detail);
        if (readiness == RestoreStep::Pending)
            return Step::WaitingForPresentation;
        if (readiness != RestoreStep::Ready) {
            fail("Tick resource admission failed: " + detail);
            return Step::Failed;
        }
        frame.used = predict(frame);
        frame.used_command = (frame.actual_mask & 1) ? frame.actual_command : dkr::sdk2::Command{};
        frame.dependencies = simulation_.input_dependencies() & all;
        frame.output.effects.clear();
        frame.output.scene_boundary = false;
        frame.output.confirmation_required = false;
        bool tick_ok;
        {
            performance::Scope timing(performance::Stage::Tick);
            const auto cpu_before = performance::enabled() ? thread_cpu_nanoseconds() : 0U;
            // Only a frame that can be shown pays for the local presentation
            // pass (online_presentation/local_pass.hpp): a new frame, and the
            // last frame of a correction, which is published in place of the
            // picture it corrects. Replays before it are never shown.
            const bool shown = replay ? statistics_.next_frame + 1U == replay_goal_
                                      : !dkr::runtime::online_presentation::omit_forward_picture;
            dkr::runtime::online_presentation::presentation_tick.store(shown, std::memory_order_relaxed);
            tick_ok = simulation_.development_command(configuration_.epoch, frame.number, frame.used_command, detail) &&
                      simulation_.tick(frame.number, frame.used, frame.output, detail);
            dkr::runtime::online_presentation::presentation_tick.store(false, std::memory_order_relaxed);
            if (cpu_before)
                if (const auto cpu_after = thread_cpu_nanoseconds(); cpu_after >= cpu_before)
                    performance::record(performance::Stage::TickCpu, cpu_after - cpu_before);
        }
        if (!tick_ok) {
            // The adapter may already have modified its reversible world.
            // Recover this tick's starting state, then terminate this mode.
            const auto tick_error = "Replay-safe tick failed: " + detail;
            (void)restore(frame.number);
            fail(tick_error);
            return Step::Failed;
        }
        if (frame.output.confirmation_required) {
            if (agreed) {
                (void)restore(frame.number);
                fail("Confirmed tick unexpectedly requested resource confirmation.");
                return Step::Failed;
            }
            frame.output.effects.clear();
            frame.output.scene_boundary = false;
            resource_frame_ = frame.number;
            resource_restore_pending_ = true;
            ++statistics_.resource_fences;
            const auto restored = restore(frame.number);
            if (restored == RestoreStep::Pending)
                return Step::WaitingForPresentation;
            if (restored != RestoreStep::Ready)
                return Step::Failed;
            resource_restore_pending_ = false;
            return Step::WaitingForConfirmedInput;
        }
        resource_frame_ = UINT32_MAX;
        if (frame.output.effects.size() > kMaximumEffectBytes) {
            (void)restore(frame.number);
            fail("Experimental effect journal exceeded its per-frame budget.");
            return Step::Failed;
        }
        frame.simulated = true;
        ++statistics_.next_frame;
        if (!save(statistics_.next_frame))
            return Step::Failed;
        if (replay)
            ++statistics_.replayed_frames;
        else if (frame.actual_mask != ((1U << configuration_.players) - 1U))
            ++statistics_.predicted_frames;
        if (frame.output.scene_boundary) {
            boundary_frame_ = frame.number;
            // A corrected prediction can introduce a transition earlier than
            // the old timeline. Discard that future, never replay past it.
            replay_goal_ = statistics_.next_frame;
        }
        if (!confirm())
            return Step::Failed;
        if (committed_boundary_)
            return Step::ConfirmedBoundary;
        return replay ? Step::Replayed : Step::Advanced;
    } catch (const std::exception& exception) {
        fail(std::string("Rollback stopped: ") + exception.what());
        return Step::Failed;
    }
}

} // namespace dkr::runtime::netplay::experimental
