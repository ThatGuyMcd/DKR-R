#pragma once

#include "diagnostics/track_performance.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace dkr::runtime::gpu_workload_profile {
inline constexpr std::uint32_t SetupDone = 2;
inline constexpr std::uint32_t PairCount = 4;
constexpr std::uint32_t pair_start(std::uint32_t pair) {
    return SetupDone + 1 + pair * 2;
}
constexpr std::uint32_t pair_end(std::uint32_t pair) {
    return pair_start(pair) + 1;
}
inline bool enabled() {
    static const bool active = [] {
        const auto* flag = std::getenv("DKR_RENDER_PASS_PROFILE");
        return flag && flag[0] == '1' && flag[1] == '\0';
    }();
    return active;
}
inline bool available(bool timestamps_supported) {
    return timestamps_supported && enabled();
}
inline std::uint32_t query_count(bool profile_passes) {
    return profile_passes ? pair_end(PairCount - 1) + 1 : 2;
}

inline void sample(const std::uint64_t* times, std::uint32_t count) {
    const auto ms = [&](std::uint32_t first, std::uint32_t last) {
        return times[last] >= times[first] ? double(times[last] - times[first]) / 1e6 : 0.0;
    };
    struct Window {
        std::size_t index = 0;
        track_performance::Samples total{}, setup{}, draws{}, residual{};
        std::array<track_performance::Samples, PairCount> pairs{};
        std::uint32_t max_pairs = 0;
    };
    thread_local Window window;
    const auto entry = window.index++;
    const auto total = ms(0, 1);
    const auto setup = ms(0, SetupDone);
    double draws = 0;
    for (std::uint32_t pair = 0; pair < PairCount; ++pair) {
        const auto value = pair < count ? ms(pair_start(pair), pair_end(pair)) : 0.0;
        window.pairs[pair][entry] = value;
        draws += value;
    }
    window.total[entry] = total;
    window.setup[entry] = setup;
    window.draws[entry] = draws;
    window.residual[entry] = std::max(0.0, total - setup - draws);
    window.max_pairs = std::max(window.max_pairs, count);
    if (window.index != track_performance::kSamples)
        return;

    std::fprintf(stderr,
                 "[perf][gpu-passes] samples=%zu max-pairs=%u workload-ms(p50/p99)=%.3f/%.3f "
                 "setup-ms(p99)=%.3f framebuffer-draw-ms(p99)=%.3f remainder-ms(p99)=%.3f "
                 "pair-ms(p99)=%.3f/%.3f/%.3f/%.3f\n",
                 window.index, window.max_pairs, track_performance::summarize(window.total).median,
                 track_performance::summarize(window.total).p99, track_performance::summarize(window.setup).p99,
                 track_performance::summarize(window.draws).p99, track_performance::summarize(window.residual).p99,
                 track_performance::summarize(window.pairs[0]).p99, track_performance::summarize(window.pairs[1]).p99,
                 track_performance::summarize(window.pairs[2]).p99, track_performance::summarize(window.pairs[3]).p99);
    window.index = 0;
    window.max_pairs = 0;
}
} // namespace dkr::runtime::gpu_workload_profile
