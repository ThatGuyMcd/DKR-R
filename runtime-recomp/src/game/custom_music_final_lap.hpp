#pragma once

#include "custom_music_decode.hpp"
#include "custom_music_policy.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace dkr::runtime::custom_music {

// The game thread samples the retail latch. Access under the binding mutex.
// A stale high during Reload or a late decode must not trigger a switch.
// Return true only if the caller needs to rewind on a race reset.
enum class FinalCue { WaitForClear, Armed, Fast, Missed };

inline bool observe_final_lap(FinalCue& cue, bool high, bool ready) {
    if (!high) {
        const bool rewind = cue == FinalCue::Fast || cue == FinalCue::Missed;
        cue = FinalCue::Armed;
        return rewind;
    }
    if (cue == FinalCue::Armed)
        cue = ready ? FinalCue::Fast : FinalCue::Missed;
    return false;
}

// Round the two authored boundaries individually. The intro never repeats.
inline LoopRange fast_bounds(LoopRange loop) {
    return {std::round(loop.start * 25.0 / 28.0), std::round(loop.end * 25.0 / 28.0)};
}

inline double fast_cursor(double position, LoopRange loop, LoopRange fast) {
    if (position < loop.start && loop.start > 0.0)
        return position * fast.start / loop.start;
    return fast.start + (position - loop.start) * (fast.end - fast.start) / (loop.end - loop.start);
}

// WSOLA need not choose the same sample phases at the two loop markers.
// Anchor the approach to the loop, both sides of the loop start, and its
// final sample to the authored PCM. Only the decoder worker edits samples.
// A raised cosine returns to the stretched signal within four milliseconds.
inline bool anchor_loop(const DecodedMusic& normal, DecodedMusic& fast, LoopRange loop) {
    const auto bounds = fast_bounds(loop);
    if (fast.sample_rate != normal.sample_rate || normal.samples.size() / 2U != normal.frames ||
        fast.samples.size() / 2U != fast.frames || loop.start < 0.0 || loop.end > normal.frames ||
        bounds.end > fast.frames || bounds.end - bounds.start < 4.0 ||
        (loop.start > 0.0 && bounds.start < 1.0))
        return false;
    const auto start = static_cast<std::size_t>(loop.start);
    const auto end = static_cast<std::size_t>(loop.end);
    const auto first = static_cast<std::size_t>(bounds.start);
    const auto last = static_cast<std::size_t>(bounds.end);
    const auto count = std::min<std::size_t>(fast.sample_rate / 250U, (last - first) / 2U);
    if (count < 2U || end <= start || end - start < 2U * count)
        return false;
    const auto mix = [&](std::size_t dst, std::size_t src, std::size_t i, std::size_t n) {
        const double w = n == 1U ? 1.0 : 0.5 + 0.5 * std::cos(std::numbers::pi * i / (n - 1U));
        for (unsigned ch = 0; ch < 2U; ++ch) {
            auto& x = fast.samples[2U * dst + ch];
            x = static_cast<std::int16_t>(std::lround(std::lerp(double(x), double(normal.samples[2U * src + ch]), w)));
        }
    };
    const auto before = std::min({count, first, start});
    for (std::size_t i = 0; i < before; ++i)
        mix(first - 1U - i, start - 1U - i, i, before);
    for (std::size_t i = 0; i < count; ++i) {
        mix(first + i, start + i, i, count);
        mix(last - 1U - i, end - 1U - i, i, count);
    }
    return true;
}

// Owned by the output thread. Both inputs play at unity pitch. The only
// sample-rate conversion is the ordinary conversion to the output device.
struct FinalMix {
    static constexpr double fade = 0.008;
    bool started = false;
    double position = 0.0;
    double elapsed = 0.0;

    void add(const DecodedMusic& normal, const DecodedMusic& fast, LoopRange loop, double& normal_position,
             float from, float to, float* out, std::size_t frames, std::uint32_t rate) {
        const double step = static_cast<double>(normal.sample_rate) / rate;
        const auto bounds = fast_bounds(loop);
        if (!started) {
            position = fast_cursor(normal_position, loop, bounds);
            started = true;
        }
        const auto gain = [&](std::size_t i) {
            return from + (to - from) * static_cast<float>(i) / static_cast<float>(frames);
        };
        std::size_t i = 0;
        for (; i < frames && elapsed < fade; ++i) {
            elapsed = std::min(fade, elapsed + 1.0 / rate);
            const float weight = static_cast<float>(elapsed / fade);
            const float a = gain(i + 1U) * (1.0F - weight);
            const float b = gain(i + 1U) * weight;
            render(normal.samples.data(), normal.frames, loop, normal_position, step, a, a, out + i * 2U, 1U);
            render(fast.samples.data(), fast.frames, bounds, position, step, b, b, out + i * 2U, 1U);
        }
        if (i < frames)
            render(fast.samples.data(), fast.frames, bounds, position, step, gain(i), to, out + i * 2U, frames - i);
    }
};

} // namespace dkr::runtime::custom_music
