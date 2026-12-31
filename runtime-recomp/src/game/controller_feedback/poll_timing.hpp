#pragma once

#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string_view>

namespace dkr::input {
// Opt-in, aggregate timings only. Do not log buttons, device identifiers
// or hardware names. Measure individual phases on their calling threads.
class PollTiming {
    using Clock = std::chrono::steady_clock;
    struct Samples {
        std::array<unsigned, 5> buckets{};
        long long longest = 0;
        Clock::time_point next{};
    };
    static bool enabled() {
        static const bool active = [] {
            const auto* value = std::getenv("DKR_INPUT_TIMING");
            return value && std::string_view(value) == "1";
        }();
        return active;
    }
    Clock::time_point start_{};

  public:
    PollTiming() {
        if (enabled())
            start_ = Clock::now();
    }
    template <unsigned Phase> void mark(const char* label) {
        if (!enabled())
            return;
        static thread_local Samples samples;
        const auto now = Clock::now();
        const auto us = std::chrono::duration_cast<std::chrono::microseconds>(now - start_).count();
        ++samples.buckets[us < 1000 ? 0 : us < 4000 ? 1 : us < 8000 ? 2 : us < 16667 ? 3 : 4];
        if (us > samples.longest)
            samples.longest = us;
        if (samples.next == Clock::time_point{})
            samples.next = now + std::chrono::seconds(10);
        if (now >= samples.next) {
            const auto& b = samples.buckets;
            std::fprintf(stderr, "[input][timing] %s peak_us=%lld under1ms=%u 1-4=%u 4-8=%u 8-16.67=%u over=%u\n",
                         label, samples.longest, b[0], b[1], b[2], b[3], b[4]);
            samples = {};
            samples.next = now + std::chrono::seconds(10);
        }
        start_ = now;
    }
};
} // namespace dkr::input
