#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <span>
#include <vector>

namespace dkr::runtime::audio {

// Keep the SDL queue and feedback in source-frame units. SDL2's internal
// resampler rounds each packet independently on some backends. Carry the
// fractional frame across submissions, including short blocks after a stall.
class DeviceRate {
    static constexpr unsigned radius = 8;
    static constexpr unsigned phases = 256;
    using Frame = std::array<std::int16_t, 2>;
    using Kernel = std::array<float, 2 * radius>;

    unsigned source_ = 1, device_ = 1;
    std::uint64_t remainder_ = 0;
    std::array<Frame, 2 * radius> history_{};
    unsigned head_ = 0;
    std::array<Kernel, phases + 1> kernels_{};
    std::vector<std::int16_t> output_;

    static double sinc(double x) {
        const auto angle = x * std::numbers::pi;
        return x == 0 ? 1.0 : std::sin(angle) / angle;
    }

  public:
    void reset() {
        history_ = {};
        head_ = 0;
        remainder_ = 0;
    }

    void configure(unsigned source, unsigned device) {
        reset();
        source_ = source;
        device_ = device;
        if (source == device)
            return;
        // A causal windowed sinc delays both channels by seven source frames.
        const double cutoff = std::min(1.0, double(device) / source);
        for (unsigned phase = 0; phase <= phases; ++phase) {
            auto& kernel = kernels_[phase];
            double sum = 0;
            for (unsigned tap = 0; tap < kernel.size(); ++tap) {
                const double x = double(tap) - (radius - 1) - double(phase) / phases;
                kernel[tap] = float(sinc(x * cutoff) * sinc(x / radius));
                sum += kernel[tap];
            }
            for (auto& weight : kernel)
                weight = float(weight / sum);
        }
    }

    std::size_t source_frames(std::size_t frames) const {
        return (std::uint64_t(frames) * source_ + device_ - 1) / device_;
    }

    std::span<const std::int16_t> convert(std::span<const std::int16_t> input) {
        if (source_ == device_)
            return input;
        const auto frames = (remainder_ + input.size() / 2 * std::uint64_t(device_)) / source_;
        output_.resize(2 * frames);
        std::size_t position = 0;
        for (std::size_t i = 0; i + 1 < input.size(); i += 2) {
            head_ = (head_ + history_.size() - 1) % history_.size();
            history_[head_] = {input[i], input[i + 1]};
            remainder_ += device_;
            while (remainder_ >= source_) {
                remainder_ -= source_;
                const auto& kernel = kernels_[(remainder_ * phases + device_ / 2) / device_];
                float left = 0, right = 0;
                for (unsigned tap = 0; tap < kernel.size(); ++tap) {
                    const auto& frame = history_[(head_ + tap) % history_.size()];
                    left += frame[0] * kernel[tap];
                    right += frame[1] * kernel[tap];
                }
                output_[position++] = std::int16_t(std::clamp(std::lround(left), -32768L, 32767L));
                output_[position++] = std::int16_t(std::clamp(std::lround(right), -32768L, 32767L));
            }
        }
        return output_;
    }
};

} // namespace dkr::runtime::audio
