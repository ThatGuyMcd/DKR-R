#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstddef>
#include <limits>

namespace dkr::runtime::audio {

// Confirmed online PCM arrives in whole 30 Hz ticks, quantised to 16
// samples. Do not base the reserve on the size of the first (variable)
// block. One short initial block must not lower the reserve for a race.
constexpr std::size_t online_prime_frames(unsigned hz, unsigned blocks, std::size_t callback) {
    const auto frames = std::size_t(hz) * std::clamp(blocks, 3U, 5U) / 30;
    return std::max(2 * callback, frames / 16 * 16);
}
// The confirmed mailbox is bounded but SDL's playback queue is not.
// Allow three extra ticks for normal rollback bursts. Once the device is
// further behind, equal production/playback rates cannot close the gap.
constexpr bool stale_online_audio(std::size_t queued, unsigned hz, unsigned blocks, std::size_t callback) {
    return hz && queued > online_prime_frames(hz, blocks, callback) + hz / 10U;
}
struct AudioRestart {
    unsigned left = 0, total = 0;
    void recover(unsigned hz) {
        total = left = std::max(1U, hz / 250);
    }
    float next() {
        if (!left)
            return 1.F;
        --left;
        return 1.F - float(left) / float(total);
    }
};

constexpr float clamp_mix_volume(float volume) {
    return std::clamp(volume, 0.0F, 1.0F);
}

inline std::uint32_t scale_authored_volume(std::uint32_t value, float volume) {
    volume = clamp_mix_volume(volume);
    if (volume >= 0.9999F) {
        return value;
    }
    return static_cast<std::uint32_t>(std::clamp(std::llround(static_cast<double>(value) * static_cast<double>(volume)),
                                                 0LL,
                                                 static_cast<long long>(std::numeric_limits<std::uint32_t>::max())));
}

constexpr float advance_mix_volume(float current, float target, float maximum_step = 0.08F) {
    current = clamp_mix_volume(current);
    target = clamp_mix_volume(target);
    maximum_step = std::max(maximum_step, 0.0F);
    return target > current ? std::min(current + maximum_step, target) : std::max(current - maximum_step, target);
}

} // namespace dkr::runtime::audio
