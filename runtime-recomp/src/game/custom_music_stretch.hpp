#pragma once

#include "custom_music_decode.hpp"

#include <algorithm>
#include <cmath>
#include <new>
#include <numbers>

namespace dkr::runtime::custom_music {

// Prepare the faster stream on the existing decoder worker. Both channels use
// the same source offset. Samples play at their original rate; overlapping
// similar waveforms makes up the time difference between successive windows.
inline bool prepare_final_lap(const DecodedMusic& normal, DecodedMusic& fast, const std::atomic<bool>& cancelled,
                              std::string& error) {
    if (cancelled.load(std::memory_order_relaxed)) {
        error = "cancelled";
        return false;
    }
    constexpr std::size_t maximum_frames = 128U * 1024U * 1024U / (2U * sizeof(std::int16_t));
    if (normal.frames > maximum_frames) {
        error = "recording too long for the optional final-lap stream";
        return false;
    }
    const std::size_t frames = static_cast<std::size_t>(normal.frames);
    const std::size_t length = (frames * 25U + 14U) / 28U;
    const std::size_t hop = normal.sample_rate / 50U;
    if (!hop || length < 2U * hop || normal.samples.size() != 2U * frames) {
        error = "recording outside the supported in-memory stretch bounds";
        return false;
    }
    try {
        fast.samples.resize(length * 2U);
    } catch (const std::bad_alloc&) {
        error = "insufficient memory for final-lap playback";
        return false;
    }
    std::copy_n(normal.samples.begin(), 4U * hop, fast.samples.begin());
    const std::size_t stride = std::max<std::size_t>(1, normal.sample_rate / 6000U);
    const std::size_t search = hop / 3U;
    for (std::size_t dst = hop; dst < length; dst += hop) {
        if (cancelled.load(std::memory_order_relaxed)) {
            error = "cancelled";
            return false;
        }
        const auto count = std::min(2U * hop, length - dst);
        const auto overlap = std::min(hop, count);
        const auto centre = std::min((dst * 28U + 12U) / 25U, frames - count);
        const auto left = centre - std::min(search, centre);
        const auto right = std::min(centre + search, frames - count);
        auto best = centre;
        double maximum = -1e300;
        // The destination energy is the same for every candidate. Prefer the
        // nominal source time when the overlap is silence or scores tie.
        auto consider = [&](std::size_t src) {
            double dot = 0.0, energy = 0.0;
            for (std::size_t i = 0; i < overlap; i += stride) {
                for (unsigned channel = 0; channel < 2; ++channel) {
                    const double x = normal.samples[2U * (src + i) + channel];
                    dot += x * fast.samples[2U * (dst + i) + channel];
                    energy += x * x;
                }
            }
            const double score = dot / std::sqrt(1.0 + energy);
            if (score > maximum) {
                maximum = score;
                best = src;
            }
        };
        consider(centre);
        for (auto src = left; src <= right; src += stride)
            consider(src);
        const auto coarse = best;
        const auto first = std::max(left, coarse - std::min(coarse, stride));
        const auto last = std::min(right, coarse + stride);
        for (auto src = first; src <= last; ++src)
            consider(src);
        for (std::size_t i = 0; i < overlap; ++i) {
            const double weight = 0.5 - 0.5 * std::cos(std::numbers::pi * static_cast<double>(i + 1U) / hop);
            for (unsigned ch = 0; ch < 2; ++ch) {
                auto& dest = fast.samples[2U * (dst + i) + ch];
                const double src = normal.samples[2U * (best + i) + ch];
                dest = static_cast<std::int16_t>(std::lround(std::lerp(double(dest), src, weight)));
            }
        }
        std::copy_n(normal.samples.begin() + 2U * (best + overlap), 2U * (count - overlap),
                    fast.samples.begin() + 2U * (dst + overlap));
    }
    fast.frames = length;
    fast.sample_rate = normal.sample_rate;
    return true;
}
} // namespace dkr::runtime::custom_music
