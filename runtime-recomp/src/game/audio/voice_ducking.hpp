#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <span>

namespace dkr::runtime::audio {
inline constexpr std::array<float, 4> voice_reduction{0.F, .40F, .70F, .85F};
inline constexpr int default_ducking = 2;

// Observe only the decoded, audible remote mix after mute, proximity and volume.
// Require activity in two thirds of a packet to reject isolated clicks and DC.
inline bool audible_voice(std::span<const std::int16_t> samples) {
    const auto n = samples.size() / 3;
    if (!n || n > 1024)
        return false;
    int active = 0;
    for (unsigned i = 0; i < 3; ++i) {
        std::int64_t sum = 0, squares = 0;
        for (const std::int64_t sample : samples.subspan(i * n, n)) {
            sum += sample;
            squares += sample * sample;
        }
        const auto count = static_cast<std::int64_t>(n);
        if (squares * count - sum * sum >= 160 * 160 * count * count)
            ++active;
    }
    return active >= 2;
}

struct VoiceDucking {
    using Clock = std::chrono::steady_clock;
    std::atomic<int> setting{default_ducking};
    std::atomic<Clock::rep> until{0};

    void clear() {
        until.store(0, std::memory_order_relaxed);
    }
    void observe(std::span<const std::int16_t> mixed, Clock::time_point now) {
        if (setting.load(std::memory_order_relaxed) && audible_voice(mixed))
            until.store((now + std::chrono::milliseconds(240)).time_since_epoch().count(), std::memory_order_relaxed);
    }
    float target(Clock::time_point now) const {
        const auto level = std::clamp(setting.load(std::memory_order_relaxed), 0, 3);
        const auto deadline = until.load(std::memory_order_relaxed);
        return deadline && now.time_since_epoch().count() < deadline ? 1.F - voice_reduction[level] : 1.F;
    }
};
inline VoiceDucking voice_ducking;

// This ramp belongs to the output mixer. No simulation timing, voice PCM or saved volume changes.
struct DuckRamp {
    double gain = 1.0, step = 0.0, target = 1.0;
    unsigned remaining = 0;
    void begin(float desired, unsigned rate) {
        if (target == desired)
            return;
        target = desired;
        remaining = std::max(1U, rate * (desired < gain ? 18U : 350U) / 1000U);
        step = (target - gain) / float(remaining);
    }
    float next() {
        if (remaining)
            gain = --remaining ? gain + step : target;
        return static_cast<float>(gain);
    }
};
} // namespace dkr::runtime::audio
