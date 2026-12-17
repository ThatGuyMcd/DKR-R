#pragma once
#include <algorithm>
#include <cstdint>
#include <optional>

namespace dkr::online_stability {
// Estimate correction pressure from the existing report fields. Forward work
// excludes replay; no new protocol fields or guest state are introduced.
class ReplayCost final {
    std::optional<std::uint32_t> frontier_;
    std::uint64_t tick_us_ = 0;
    unsigned slow_intervals_ = 0;
    unsigned missed_intervals_ = 0;
    unsigned saturated_intervals_ = 0;
    unsigned last_ticks_ = 0, last_us_ = 0;
    bool keeping_pace_ = false;
    bool shallow_correction_ = false;
    bool relay_progress_ = false;

    static bool saturated(unsigned work, unsigned replay, unsigned interval) {
        return 10ULL * work >= 9ULL * interval && 5ULL * replay > interval;
    }

  public:
    void observe(std::uint32_t frame, unsigned work, unsigned replay, unsigned interval, bool consecutive = true) {
        const auto previous = frontier_;
        frontier_ = frame;
        const auto prior_ticks = last_ticks_, prior_us = last_us_;
        last_ticks_ = last_us_ = 0;
        keeping_pace_ = false;
        shallow_correction_ = false;
        relay_progress_ = false;
        // Count accepted reports here, never polls of the same report.
        // A busy half-second at full cadence can be just one correction burst.
        const bool valid = interval >= 100000 && interval <= 2000000 && replay <= work;
        if (!consecutive)
            saturated_intervals_ = 0;
        saturated_intervals_ = valid && saturated(work, replay, interval) ? std::min(2U, saturated_intervals_ + 1) : 0;
        if (!previous || frame < *previous) {
            tick_us_ = 0;
            slow_intervals_ = missed_intervals_ = 0;
            if (previous)
                saturated_intervals_ = 0;
            return;
        }
        const auto advanced = frame - *previous;
        if (!advanced || advanced > 240 || !valid) {
            slow_intervals_ = missed_intervals_ = 0;
            saturated_intervals_ = 0;
            return;
        }
        // Half-second reports can straddle a tick. A single tick of phase
        // error, or a high instantaneous replay cost on a receiver still
        // keeping pace, is not a reason to delay all of its opponents.
        const bool missed = (advanced + 1ULL) * 1000000 < 30ULL * interval;
        // Two fresh half-second samples can straddle one simulation tick.
        // Accept one such boundary error (plus 5 ms scheduling jitter) only
        // after a healthy interval. Two slow reports must still trigger
        // recovery, even when the host has a large prediction window.
        shallow_correction_ = consecutive && prior_us && advanced * 1000000ULL >= 26ULL * interval &&
                              (advanced + prior_ticks) * 1000000ULL + 1150000 >= 30ULL * (interval + prior_us);
        // Use two distinct frontier deltas. Allow for sampling either
        // side of a tick, but never hide a stalled half or a missing report.
        if (consecutive && !missed) {
            keeping_pace_ = prior_us && (advanced + prior_ticks) * 1000000ULL + 500000 >= 30ULL * (interval + prior_us);
            last_ticks_ = advanced;
            last_us_ = interval;
        }
        missed_intervals_ = missed ? std::min(2U, missed_intervals_ + 1) : 0;
        // A reference clock adjustment can move a busy receiver across a
        // report boundary. Preserve the recovery path for a substantial
        // slowdown immediately, or for two consecutive missed intervals.
        relay_progress_ = consecutive && missed_intervals_ < 2 && advanced * 1000000ULL >= 24ULL * interval;
        const auto sample = std::min<std::uint64_t>(1000000, (work - replay) / advanced);
        // A packet stall can slow progress without making a forward tick costly.
        // Require two separate, CPU-heavy intervals below 24 ticks per second.
        const bool slow =
            advanced * 1000000ULL < 24ULL * interval && sample >= 28000 && 5ULL * (work - replay) >= 2ULL * interval;
        slow_intervals_ = slow ? std::min(2U, slow_intervals_ + 1) : 0;
        tick_us_ = tick_us_ ? (3 * tick_us_ + sample + 3) / 4 : sample;
    }
    // Attribute pressure only to late senders. Forward simulation and
    // replay share a thread, so compare the measured combined work to
    // wall time before extrapolating from an individual late packet.
    bool overloaded(unsigned late, unsigned work, unsigned replay, unsigned interval) const {
        if (interval < 100000 || interval > 2000000 || replay > work || late <= 1)
            return false;
        const bool behind = missed_intervals_ >= 2 && 2ULL * work >= interval;
        return saturated(work, replay, interval) || (behind && pressure(late, replay));
    }
    bool isolated_burst() const {
        return saturated_intervals_ == 1 && !missed_intervals_;
    }
    bool keeping_pace() const {
        return keeping_pace_;
    }
    bool direct_headroom(unsigned window, unsigned late, unsigned blocked_ms) const {
        return shallow_correction_ && window >= 12 && late <= window / 4 && !blocked_ms;
    }
    bool relay_progress() const {
        return relay_progress_;
    }
    bool constrained(unsigned late, unsigned work, unsigned replay, unsigned interval) const {
        if (interval < 100000 || interval > 2000000 || replay > work || !late)
            return false;
        return (5ULL * work >= 4ULL * interval && 5ULL * replay > interval) ||
               (missed_intervals_ && busy(late, replay));
    }
    bool forward_bound() const {
        return slow_intervals_ == 2;
    }
    bool pressure(unsigned late, unsigned replay) const {
        return late > 1 && replay >= 33333 && tick_us_ * late > 33333;
    }
    bool busy(unsigned late, unsigned replay) const {
        return late && replay >= 16667 && tick_us_ * late > 16667;
    }
};
} // namespace dkr::online_stability
