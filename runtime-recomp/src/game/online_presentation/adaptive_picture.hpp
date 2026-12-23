#pragma once

#include <cstdint>

namespace dkr::runtime::online_presentation {
// Only the optional second camera pass is expendable. No game ticks, checkpoints,
// input samples or corrected frames may be dropped to catch up.
struct PictureBudget {
    unsigned skipped = 0, pressure = 0, samples = 0, drawn = 0;
    std::uint64_t draw_us = 0, plain_us = 0;

    std::uint64_t recent_us = 0;

    bool expensive() const { return recent_us >= 22000; }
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

// Owned by the thread calling Driver::step. The driver publishes its usual
// presentation flag to the guest worker before that worker begins the tick.
inline thread_local bool omit_forward_picture = false;
struct PictureScope {
    bool prior = omit_forward_picture;
    explicit PictureScope(bool omit) { omit_forward_picture = omit; }
    ~PictureScope() { omit_forward_picture = prior; }
    PictureScope(const PictureScope&) = delete;
    PictureScope& operator=(const PictureScope&) = delete;
};
} // namespace dkr::runtime::online_presentation
