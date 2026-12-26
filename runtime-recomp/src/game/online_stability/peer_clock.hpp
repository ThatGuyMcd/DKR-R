#pragma once
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <optional>

namespace dkr::online_stability {
// Presentation pacing only. Auto uses the authenticated host's monotonic
// simulation frontier. Manual mode can infer it from its fixed input lead.
// Neither game time nor any published input is rewritten.
class PeerClock final {
  public:
    using Clock = std::chrono::steady_clock;
    inline static constexpr auto Tick = std::chrono::nanoseconds(33333333);
    void reset() {
        *this = {};
    }
    void observe(std::uint32_t sample, unsigned lead, unsigned rtt_ms, Clock::time_point now) {
        if (sample < lead)
            return;
        observe_frame(sample, sample - lead + 1., rtt_ms, now);
    }
    void observe_frontier(std::uint32_t frame, unsigned rtt_ms, Clock::time_point now) {
        observe_frame(frame, double(frame), rtt_ms, now, true);
    }
    // Whole-frame frontiers cannot tell which part of a tick we are in.
    // In direct Auto racing the host also sends its own controls before
    // each tick. Only the newest accepted zero-lead batch is eligible.
    // The caller verifies ownership and excludes relays and menu steps.
    void observe_arrival(std::uint32_t sample, std::uint32_t local, Clock::time_point due, Clock::time_point now) {
        if (arrivals_ && (sample <= last_input_ || now < input_at_))
            return;
        const auto ahead = std::int64_t(sample) - std::int64_t(local);
        if (ahead < -6 || ahead > 1)
            return;
        const auto remaining = std::chrono::duration_cast<std::chrono::microseconds>(due - now + Tick * ahead).count();
        // On longer direct routes the sample normally arrives several ticks
        // late. Measure phase against the scheduled frontier, never a replay
        // cursor. Reject duplicate batches, stale reports and implausible skew.
        if (reference_rtt_ms_ >= 40 && reference_rtt_ms_ <= 240 && age_ms(now) <= 600) {
            const auto offset = remaining + 500LL * reference_rtt_ms_ - 2000;
            if (offset < -50000 || offset > 50000 || (wan_samples_ && (sample <= wan_frame_ || now < wan_at_)))
                return;
            if (!wan_samples_ || now - wan_at_ > std::chrono::milliseconds(160)) {
                wan_offset_ = int(offset);
                wan_samples_ = 1;
            } else {
                wan_offset_ += std::clamp(int(offset) - wan_offset_, -12000, 12000) / 8;
                wan_samples_ = std::min(8u, wan_samples_ + 1);
            }
            wan_frame_ = sample;
            wan_at_ = now;
            return;
        }
        if (ahead < -1)
            return;
        if (remaining < -15000 || remaining > 45000)
            return;
        if (!arrivals_ || now - input_at_ > std::chrono::milliseconds(120)) {
            window_us_ = int(remaining);
            arrivals_ = 1;
        } else {
            // Limit the influence of a packet arriving in a scheduler burst.
            window_us_ += std::clamp(int(remaining) - window_us_, -6000, 6000) / 4;
            arrivals_ = std::min(8u, arrivals_ + 1);
        }
        last_input_ = sample;
        input_at_ = now;
    }
    bool tracking(Clock::time_point now) const {
        return arrivals_ >= 4 && now >= input_at_ && now - input_at_ < std::chrono::milliseconds(120) &&
               age_ms(now) <= 650 && reference_rtt_ms_ < 15;
    }
    std::chrono::nanoseconds direct_period(std::uint32_t local, Clock::time_point now) const {
        // Retain the host clock as the authority if estimates disagree.
        const auto phase = error(local, now);
        // Refine only within one tick of the authoritative clock. A packet
        // burst cannot reorder ticks, change the lead or force a catch-up.
        if (phase && reference_rtt_ms_ >= 40 && reference_rtt_ms_ <= 240 && age_ms(now) <= 600 && wan_samples_ >= 8 &&
            now >= wan_at_ && now - wan_at_ < std::chrono::milliseconds(120) &&
            std::abs(*phase + .5 - wan_offset_ * .00003) < 1.) {
            const int residual = wan_offset_ - std::clamp(wan_offset_, -3500, 3500);
            return Tick - std::chrono::microseconds(std::clamp(residual / 12, -1000, 1000));
        }
        // On a direct Internet route, the host reports the next whole
        // frame. The one-sided timestamp and a 1.5-tick dead zone can
        // leave one racer doing several more replay steps on every turn.
        // Centre fresh reports between ticks and correct only the excess
        // outside the jitter band. Never change lead or resample controls.
        if (phase && reference_rtt_ms_ >= 40 && reference_rtt_ms_ <= 240 && age_ms(now) <= 600) {
            const double centred = *phase + .5;
            const double excess = centred - std::clamp(centred, -.75, .75);
            return Tick - std::chrono::nanoseconds(std::int64_t(std::clamp(excess * 500000., -1000000., 1000000.)));
        }
        if (!tracking(now) || !phase || *phase <= -1.25 || *phase >= 1.25)
            return period(local, now);
        // Leave each peer a delivery window. Slew by at most 1.25 ms
        // per tick. Never change a tick number, game time or input.
        const int offset = window_us_ - 7000;
        const int shift = std::clamp((offset - std::clamp(offset, -800, 800)) / 6, -1250, 1250);
        return Tick - std::chrono::microseconds(shift);
    }
    std::uint32_t reference_frame() const {
        return sample_;
    }
    unsigned age_ms(Clock::time_point now) const {
        return valid_ && now >= at_
                   ? unsigned(std::min<std::int64_t>(
                         65535, std::chrono::duration_cast<std::chrono::milliseconds>(now - at_).count()))
                   : 65535;
    }

  private:
    void observe_frame(std::uint32_t sample, double frontier, unsigned rtt_ms, Clock::time_point now,
                       bool explicit_frontier = false) {
        if (rtt_ms > 5000 || (valid_ && (sample < sample_ || (!explicit_frontier && sample == sample_) || now < at_)))
            return;
        const auto second = std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count();
        auto& bucket = rtts_[std::uint64_t(second) % rtts_.size()];
        if (bucket.second != second)
            bucket = {second, rtt_ms};
        else if (rtt_ms)
            bucket.minimum = bucket.minimum ? std::min(bucket.minimum, rtt_ms) : rtt_ms;
        unsigned floor = rtt_ms;
        for (const auto& row : rtts_)
            if (row.minimum && second >= row.second && second - row.second < 10)
                floor = floor ? std::min(floor, row.minimum) : row.minimum;
        // Application-level pings can include transient reliable-lane queues.
        // A recent RTT floor avoids mistaking that queue for clock drift.
        reference_rtt_ms_ = floor;
        // Explicit reports contain the next whole tick at the time of polling.
        // The previous tick can be anywhere in its period. Use the midpoint
        // on a short route, otherwise guests trail by half a tick on average.
        const double estimate = frontier + double(floor) * .015 + (explicit_frontier && floor < 40 ? .5 : 0.);
        // A fresh explicit report can show that the host stopped advancing.
        // Extrapolating the old reference through that report would leave a
        // client permanently ahead after an outage. Only inferred input clocks
        // need the older smoothing; the period remains bounded in either case.
        frame_ =
            valid_ && !explicit_frontier ? std::clamp(estimate, projected(now) - 2., projected(now) + 2.) : estimate;
        sample_ = sample;
        at_ = now;
        valid_ = true;
    }

  public:
    std::optional<double> error(std::uint32_t local, Clock::time_point now) const {
        if (!valid_ || now < at_ || now - at_ > std::chrono::seconds(2))
            return {};
        return projected(now) - double(local);
    }
    std::chrono::nanoseconds period(std::uint32_t local, Clock::time_point now, bool auto_relay = false) const {
        const auto phase = error(local, now);
        if (!phase)
            return Tick;
        // On low-latency routes, drifting by even a full tick forces a
        // correction on almost every steering change. Keep a narrow band only
        // for fresh reports. Fall back to conservative correction on stale or
        // long routes. No simulation tick or published input is skipped.
        // On a dedicated relay an early driver can otherwise be three ticks
        // ahead of a late one even though both are inside the wide clock band.
        // Align only fresh, measured Auto routes. A stale or distant clock
        // still gets the conservative correction below.
        const bool fresh = (reference_rtt_ms_ < 40 || (auto_relay && reference_rtt_ms_ <= 200)) && age_ms(now) <= 600;
        const double band = fresh ? .35 : 1.5;
        const double excess = *phase - std::clamp(*phase, -band, band);
        const auto adjustment = std::chrono::nanoseconds(
            std::int64_t(std::clamp(excess * (fresh ? .0024 : .0005), -.001666666, .001666666) * 1.e9));
        return Tick - adjustment;
    }
    unsigned reference_rtt_ms() const {
        return reference_rtt_ms_;
    }

  private:
    double projected(Clock::time_point now) const {
        return frame_ + std::chrono::duration<double>(now - at_).count() * 30.;
    }
    Clock::time_point at_{};
    Clock::time_point input_at_{};
    unsigned arrivals_ = 0;
    std::uint32_t last_input_ = 0;
    int window_us_ = 0;
    Clock::time_point wan_at_{};
    std::uint32_t wan_frame_ = 0;
    unsigned wan_samples_ = 0;
    int wan_offset_ = 0;
    std::uint32_t sample_ = 0;
    double frame_ = 0;
    bool valid_ = false;
    unsigned reference_rtt_ms_ = 0;
    struct Rtt {
        std::int64_t second = -1;
        unsigned minimum = 0;
    };
    std::array<Rtt, 12> rtts_{};
};
} // namespace dkr::online_stability
