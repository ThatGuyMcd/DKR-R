#pragma once

#include <algorithm>
#include <array>
#include <limits>
#include <cmath>
#include <cstdint>
#include <vector>

namespace dkr::runtime::audio {

// SDL drains in device callbacks while confirmed PCM arrives in 30 Hz
// blocks. Even a small persistent clock difference accumulates indefinitely.
// Track the mean *before* enqueue, ignoring callback jitter and short bursts.
// Correct only host PCM, never change the emulated audio rate or tick clock.
class OnlineAudioClock {
    double error_ = 0;
    double debt_ = 0;
    std::size_t stable_frames_ = 0;

    // Positive means shorten, negative means lengthen. Request a splice
    // only after accumulating enough error for a short waveform overlap.
    int correction(std::size_t queued, unsigned rate, std::size_t target, std::size_t callback, std::size_t frames) {
        if (rate < 8000 || rate > 48000 || frames < rate / 50 || frames > rate / 20)
            return 0;
        const double expected = double(target) - frames + callback * 0.5;
        const double limit = rate * 0.080;
        const double offset = std::clamp(double(queued) - expected, -limit, limit);
        error_ += (offset - error_) / 8;
        const double deadband = rate * 0.005;
        const double demand = error_ - std::clamp(error_, -deadband, deadband);
        debt_ += std::clamp(demand / 16, -double(frames) / 16, double(frames) / 16);
        const int quantum = int(rate / 160);
        return std::abs(debt_) < quantum ? 0 : (debt_ > 0 ? quantum : -quantum);
    }

  public:
    // An underrun raises the startup reserve. After three uninterrupted
    // seconds give back one tick at a time via the same gradual correction.
    unsigned settle(unsigned blocks, unsigned rate, std::size_t frames) {
        if (blocks <= 3 || !rate) {
            stable_frames_ = 0;
            return blocks;
        }
        stable_frames_ += frames;
        if (stable_frames_ < 3U * rate)
            return blocks;
        stable_frames_ = 0;
        return blocks - 1;
    }

    // Overlap matching parts of the same stereo waveform. A single offset
    // keeps the channels aligned. No pitch shift or block-boundary jump.
    int align(std::vector<std::int16_t>& pcm, std::size_t queued, unsigned rate, std::size_t target,
              std::size_t callback) {
        const auto frames = pcm.size() / 2;
        const int adjust = correction(queued, rate, target, callback, frames);
        if (!adjust)
            return 0;
        const unsigned distance = unsigned(std::abs(adjust));
        const unsigned fade = rate / 250;
        const unsigned start = unsigned(frames / 4);
        const unsigned max_lag = std::min(distance * 2, unsigned(frames) - start - fade);
        std::uint64_t best = std::numeric_limits<std::uint64_t>::max();
        unsigned lag = distance;
        for (unsigned candidate = distance / 2; candidate <= max_lag; ++candidate) {
            std::uint64_t score = 0;
            for (unsigned j = 0; j < fade; j += 2) {
                const unsigned i = (start + j) * 2;
                const auto left = std::int64_t(pcm[i]) - pcm[i + 2 * candidate];
                const auto right = std::int64_t(pcm[i + 1]) - pcm[i + 1 + 2 * candidate];
                score += left * left + right * right;
                if (score > best)
                    break;
            }
            if (score < best ||
                (score == best && std::abs(int(candidate) - int(distance)) < std::abs(int(lag) - int(distance)))) {
                best = score;
                lag = candidate;
            }
        }
        const bool shorten = adjust > 0;
        const unsigned from = shorten ? start : start + lag;
        const unsigned to = shorten ? start + lag : start;
        const auto result = shorten ? frames - lag : frames + lag;
        std::array<std::int16_t, 2 * (48000 / 250)> overlap;
        for (unsigned j = 0; j < fade; ++j) {
            for (unsigned c = 0; c < 2; ++c) {
                const int a = pcm[2 * (from + j) + c], b = pcm[2 * (to + j) + c];
                overlap[2 * j + c] = std::int16_t((a * int(fade - j) + b * int(j)) / int(fade));
            }
        }
        if (shorten) {
            std::move(pcm.begin() + 2 * (to + fade), pcm.end(), pcm.begin() + 2 * (from + fade));
            pcm.resize(result * 2);
        } else {
            pcm.resize(result * 2);
            std::move_backward(pcm.begin() + 2 * (to + fade), pcm.begin() + 2 * frames, pcm.end());
        }
        std::copy_n(overlap.begin(), 2 * fade, pcm.begin() + 2 * from);
        const int applied = shorten ? int(lag) : -int(lag);
        debt_ -= applied;
        return applied;
    }
};
} // namespace dkr::runtime::audio
