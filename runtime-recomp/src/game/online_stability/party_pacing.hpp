#pragma once
#include "control.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#if defined(__linux__) && !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)
#include <sys/utsname.h>
#include <time.h>
#include <string_view>
#endif

namespace dkr::online_stability {
// The receiver sees corrections caused by its peer. Using local corrections
// to decide when to send creates positive feedback on asymmetric routes.
// Allow a symmetric sub-tick transit margin on Auto at zero frame lead.
// The authority hop needs both the outbound and forwarded route to fit.
inline constexpr auto capture_margin(bool via_authority) {
    // Keep the sampling deadline close to the game tick. Taking a sample
    // 29 ms early previously cost almost a full frame at zero lead, even
    // when an internet round trip could never fit in that interval.
    return std::chrono::milliseconds(via_authority ? 4 : 2);
}

// A correction rewinds the simulation cursor but not the live controller.
// Only replenish a due slot at the live frontier. The caller still checks
// authored, freeze and the 32-frame publication bound.
inline constexpr std::uint64_t sample_deadline(std::uint32_t cursor, std::uint32_t frontier, unsigned lead,
                                               bool due_in_replay) {
    return std::uint64_t(due_in_replay ? std::max(cursor, frontier) : cursor) + lead;
}

// A correction or a prediction-limit wait can last several live input
// deadlines. Keep the sender moving on that same timeline so the pause
// does not propagate to other seats. Never sample a future tick. Use the
// same debt bound as the racing clock, even after a suspended process.
inline constexpr unsigned overdue_samples(std::chrono::nanoseconds late) {
    constexpr auto period = std::chrono::nanoseconds(1000000000 / 30);
    if (late < period)
        return 0;
    return unsigned(std::min<std::int64_t>(4, late / period));
}

// A rolling input packet carries at most the last eight samples. Ask for
// the ordinary repair ledger sooner once that window has passed a hole.
// The timer is per receiver, not per missing seat.
inline constexpr bool beyond_redundancy(std::uint32_t first_missing, std::uint32_t newest) {
    return newest >= first_missing && newest - first_missing >= 8;
}

// When several peers reappear together, avoid restoring the same image
// separately for each packet. Only use idle time before an upcoming tick,
// never a new input deadline or time reserved for drawing. One opportunity
// per forward cursor, even if new packets cause a deeper rewind.
struct CorrectionBatch {
    std::uint32_t high = 0;
    Clock::time_point until{};
    bool collect(std::uint32_t frame, std::uint32_t confirmed, unsigned trailing, Clock::time_point now,
                 Clock::time_point deadline) {
        using namespace std::chrono;
        if (frame < high || frame < confirmed || frame - confirmed < 3 || trailing < 2 ||
            deadline <= now + milliseconds(14))
            return false;
        if (frame > high) {
            high = frame;
            until = now + milliseconds(5);
        }
        return now < until;
    }
};

// Keep the simulation's 30 Hz deadline independent of WSL's guest
// time discipline. Session timeouts, packet timestamps and measurements
// still use their original clocks. Never use adjustable civil time here.
class RaceClock {
  public:
    // Both endpoints belong to the host clock. Carry only their elapsed
    // time into the race timeline, which can have a different epoch.
    static bool crossed(Clock::time_point scheduled, Clock::time_point deadline, Clock::time_point started,
                        Clock::time_point finished) {
        return scheduled >= deadline || (finished >= started && finished - started >= deadline - scheduled);
    }
    Clock::time_point sample(Clock::time_point now) {
#if defined(__linux__) && !defined(__ANDROID__) && !defined(__EMSCRIPTEN__) && defined(CLOCK_MONOTONIC_RAW)
        static const bool virtual_linux = [] {
            utsname system{};
            if (uname(&system))
                return false;
            const std::string_view release(system.release);
            return release.find("microsoft") != std::string_view::npos || release.find("WSL") != std::string_view::npos;
        }();
        if (virtual_linux) {
            timespec ts{};
            // Sample the two physical clocks together. The caller's timestamp
            // can be queued or injected by a deterministic replay and must
            // retain its own elapsed time. Ignore preempted measurements.
            const auto before = Clock::now();
            if (clock_gettime(CLOCK_MONOTONIC_RAW, &ts) == 0) {
                const auto after = Clock::now();
                if (after - before < std::chrono::microseconds(50))
                    advance(before + (after - before) / 2,
                            std::chrono::seconds(ts.tv_sec) + std::chrono::nanoseconds(ts.tv_nsec));
            } else {
                previous_ = {};
            }
        }
#endif
        return now + offset_;
    }
    Clock::time_point advance(Clock::time_point now, std::chrono::nanoseconds raw) {
        if (previous_.count() && raw >= previous_ && now >= observed_) {
            const auto step = std::chrono::duration_cast<Clock::duration>(raw - previous_);
            offset_ += step - (now - observed_);
        }
        observed_ = now;
        previous_ = raw;
        return now + offset_;
    }

  private:
    Clock::time_point observed_{};
    Clock::duration offset_{};
    std::chrono::nanoseconds previous_{};
};
enum class Pause : unsigned {
    Pacing,
    Network,
    LocalInput,
    Confirmation,
    Presentation,
    Replay,
    ScenePeers,
    ScenePreparation,
    SpectatorBaseline,
    Admission,
    Running,
    Count
};
template <class Step> Pause pause_reason(Step step, bool due, std::uint8_t missing, unsigned local) {
    if (step == Step::Replayed)
        return Pause::Replay;
    if (step == Step::WaitingForPresentation)
        return Pause::Presentation;
    if (step == Step::WaitingForConfirmedInput)
        return Pause::Confirmation;
    if (step == Step::PredictionLimit || step == Step::WaitingForLocalInput) {
        if (!due)
            return Pause::Pacing;
        return (missing & std::uint8_t(~(local < 8 ? 1U << local : 0U))) ? Pause::Network : Pause::LocalInput;
    }
    return Pause::Running;
}
// A viewer can be admitted hundreds of frames before the cutover. Allow
// extra approach time only while the authority confirms new race frames.
class SeatDeadline {
    Clock::time_point started_{}, advanced_{};
    std::uint32_t high_ = 0;

  public:
    void start(Clock::time_point now, std::uint32_t confirmed) {
        started_ = advanced_ = now;
        high_ = confirmed;
    }
    bool expired(Clock::time_point now, std::uint32_t confirmed) {
        if (now - started_ > std::chrono::seconds(90) || now - advanced_ > std::chrono::seconds(30))
            return true;
        if (confirmed > high_) {
            high_ = confirmed;
            advanced_ = now;
        }
        return false;
    }
};

// One pulse always services transport. Only an unfinished replay can request
// another immediately; neither pacing nor GPU waits spin. The clock budget is
// checked between ticks because an individual guest tick cannot be preempted.
class ReplaySlice final {
    Clock::time_point start_;
    unsigned pulses_ = 0;

  public:
    explicit ReplaySlice(Clock::time_point start) : start_(start) {}
    bool again(bool replay_ready, Clock::time_point now) {
        return ++pulses_ < 4 && replay_ready && now >= start_ && now - start_ < std::chrono::milliseconds(4);
    }
};
class PacingTrace final {
    // Per-interval forward work excludes corrections, network waits and sleep.
    // The last bin is overflow. Its bound is the actual worst forward step.
    std::array<unsigned, 101> forward_{};
    std::uint64_t forward_max_{}, over_budget_{};
    std::array<std::uint64_t, unsigned(Pause::Count)> idle_us_{};
    Clock::time_point ended_{}, report_{};
    Pause reason_ = Pause::Admission;
    std::uint64_t ticks_ = 0, replays_ = 0, tick_us_ = 0, max_tick_us_ = 0, replay_us_ = 0, scheduling_us_ = 0;

  public:
    void begin(Clock::time_point now) {
        if (ended_.time_since_epoch().count() && now >= ended_) {
            const auto us = std::uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(now - ended_).count());
            // A descheduled worker is distinguishable from a measured network
            // wait; don't charge a long CPU scheduling gap to the remote peer.
            idle_us_[unsigned(reason_)] += std::min<std::uint64_t>(us, 50000);
            if (us > 50000)
                scheduling_us_ += us - 50000;
        }
    }
    void reason(Pause value) {
        reason_ = value;
    }
    Pause reason() const {
        return reason_;
    }
    template <class Step> void step(Step value, std::uint64_t us) {
        if (value != Step::Advanced && value != Step::Replayed)
            return;
        ++ticks_;
        tick_us_ += us;
        max_tick_us_ = std::max(max_tick_us_, us);
        if (value == Step::Replayed) {
            ++replays_;
            replay_us_ += us;
        } else {
            ++forward_[us > 99000 ? 100 : (us + 999) / 1000];
            forward_max_ = std::max(forward_max_, us);
            over_budget_ += us > 33333;
        }
    }
    std::uint64_t forward_upper_us(unsigned percent) const {
        auto left = ((ticks_ - replays_) * percent + 99) / 100;
        if (!left)
            return 0;
        for (unsigned n = 0; n < 100; ++n) {
            if (left <= forward_[n])
                return n * 1000U;
            left -= forward_[n];
        }
        return forward_max_;
    }
    void end(Clock::time_point now) {
        ended_ = now;
    }
    std::uint64_t idle(Pause value) const {
        return idle_us_[unsigned(value)];
    }
    std::uint64_t ticks() const {
        return ticks_;
    }
    std::uint64_t tick_us() const {
        return tick_us_;
    }
    void report(std::uint64_t epoch, unsigned frame, unsigned confirmed, Clock::time_point now) {
        if (report_.time_since_epoch().count() && now - report_ < std::chrono::seconds(5))
            return;
        constexpr const char* names[]{
            "pacing",      "network-input",     "local-input",        "confirmed-input", "presentation", "replay",
            "scene-peers", "scene-preparation", "spectator-baseline", "admission",       "running"};
        static_assert(std::size(names) == unsigned(Pause::Count));
        std::fprintf(
            stderr,
            "[party][pacing] epoch=%llu frame=%u confirmed=%u reason=%s executed=%llu replayed=%llu executed-mean-us=%llu executed-max-us=%llu replay-us=%llu descheduled-us=%llu",
            static_cast<unsigned long long>(epoch), frame, confirmed, names[unsigned(reason_)],
            static_cast<unsigned long long>(ticks_), static_cast<unsigned long long>(replays_),
            static_cast<unsigned long long>(ticks_ ? tick_us_ / ticks_ : 0),
            static_cast<unsigned long long>(max_tick_us_), static_cast<unsigned long long>(replay_us_),
            static_cast<unsigned long long>(scheduling_us_));
        std::fprintf(
            stderr, " forward-p50-us=%llu forward-p95-us=%llu forward-p99-us=%llu forward-max-us=%llu over-budget=%llu",
            static_cast<unsigned long long>(forward_upper_us(50)),
            static_cast<unsigned long long>(forward_upper_us(95)),
            static_cast<unsigned long long>(forward_upper_us(99)), static_cast<unsigned long long>(forward_max_),
            static_cast<unsigned long long>(over_budget_));
        forward_ = {};
        forward_max_ = over_budget_ = 0;
        for (unsigned n = 0; n < unsigned(Pause::Count); ++n)
            std::fprintf(stderr, " %s-idle-us=%llu", names[n], static_cast<unsigned long long>(idle_us_[n]));
        std::fputc('\n', stderr);
        report_ = now;
        idle_us_ = {};
        ticks_ = replays_ = tick_us_ = max_tick_us_ = replay_us_ = scheduling_us_ = 0;
    }
};
} // namespace dkr::online_stability
