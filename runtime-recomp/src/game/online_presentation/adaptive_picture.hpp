#pragma once

#include <algorithm>
#include <cstdint>

namespace dkr::runtime::online_presentation {
// Only the optional second camera pass is expendable. No game ticks, checkpoints,
// input samples or corrected frames may be dropped to catch up.
struct PictureBudget {
    static constexpr bool eligible(unsigned racers, bool development, bool authority, bool watching) {
        return racers == 8 || (racers >= 2 && racers < 8 && !development && !authority && !watching);
    }
    unsigned skipped = 0, pressure = 0, samples = 0, drawn = 0;
    std::uint64_t draw_us = 0, plain_us = 0;

    std::uint64_t recent_us = 0;

    bool expensive() const {
        return recent_us >= 22000;
    }
    bool omit(bool racing, bool late) const {
        if (!racing)
            return false;
        // Shed only optional draws. Always show at least one of each three
        // consecutive forward ticks, even during continuous overload.
        if (skipped)
            return skipped == 1 && late;
        return late || pressure >= 2;
    }
    void advanced(bool racing, bool omitted, std::uint64_t cost_us) {
        if (!racing) {
            skipped = pressure = 0;
            recent_us = 0;
            return;
        }
        ++samples;
        if (omitted) {
            ++skipped;
            plain_us += cost_us;
        } else {
            skipped = 0;
            ++drawn;
            draw_us += cost_us;
            const auto sample = cost_us > 50000 ? 50000 : cost_us;
            recent_us = recent_us ? (recent_us * 3 + sample) / 4 : sample;
            if (cost_us > 28500)
                pressure += pressure < 5;
            else if (cost_us < 25500 && pressure)
                --pressure;
        }
    }
};

// Only official eight-seat racers use this deadline. Forecast the work of a
// drawn tick (including snapshot publication) and a bare tick independently.
// Spreading optional draws avoids alternating long stalls and bursts of frames.
struct OfficialDrawBudget {
    std::uint64_t drawn_us = 0, bare_us = 0;
    unsigned since_draw = 0;
    std::uint64_t debt_us = 0;
    bool omit(std::uint64_t late_us, bool trailing) const {
        // Never omit more than two consecutive eligible pictures. A single
        // outlier or slow network on a fast machine must not halve its rate.
        if (since_draw >= 2)
            return false;
        const bool at_risk = late_us >= 10500 || (late_us >= 2500 && drawn_us + late_us > 34500);
        if (at_risk || (trailing && drawn_us > 26000))
            return true;
        // Charge only work above the 31.3 ms allowance. Repay the
        // accumulated debt with a cheaper tick rather than switching
        // abruptly from 30 to 15 pictures/s for a marginal overrun.
        const auto saving = drawn_us > bare_us ? drawn_us - bare_us : 0;
        return debt_us >= std::clamp<std::uint64_t>(saving, 3500, 12000);
    }
    void advanced(bool omitted, std::uint64_t elapsed_us) {
        auto& estimate = omitted ? bare_us : drawn_us;
        const auto sample = std::min<std::uint64_t>(50000, elapsed_us);
        estimate = estimate ? (estimate * 3 + sample) / 4 : sample;
        const auto total = debt_us + sample;
        debt_us = total > 31333 ? std::min<std::uint64_t>(24000, total - 31333) : 0;
        since_draw = omitted ? since_draw + 1 : 0;
    }
};

// Owned by the thread calling Driver::step. The driver publishes its usual
// presentation flag to the guest worker before that worker begins the tick.
inline thread_local bool omit_forward_picture = false;
struct PictureScope {
    bool prior = omit_forward_picture;
    explicit PictureScope(bool omit) {
        omit_forward_picture = omit;
    }
    ~PictureScope() {
        omit_forward_picture = prior;
    }
    PictureScope(const PictureScope&) = delete;
    PictureScope& operator=(const PictureScope&) = delete;
};
} // namespace dkr::runtime::online_presentation
