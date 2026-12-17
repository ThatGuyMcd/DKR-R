#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace dkr::runtime::pipeline_compile_profile {
using Clock = std::chrono::steady_clock;

inline Clock::time_point begin() {
    static const bool enabled = [] {
        const auto* value = std::getenv("DKR_PIPELINE_PROFILE");
        return value && value[0] == '1' && value[1] == '\0';
    }();
    return enabled ? Clock::now() : Clock::time_point{};
}

inline void finish(Clock::time_point start, const char* family, std::uint64_t key) {
    if (start == Clock::time_point{})
        return;
    const auto stop = Clock::now();
    const auto ms = std::chrono::duration<double, std::milli>(stop - start).count();
    if (ms < 5)
        return;
    static std::atomic<unsigned> reported{0};
    if (reported.fetch_add(1, std::memory_order_relaxed) < 96)
        std::fprintf(stderr, "[perf][pipeline-key] family=%s key=%016llx elapsed-ms=%.3f\n", family,
                     static_cast<unsigned long long>(key), ms);
}
} // namespace dkr::runtime::pipeline_compile_profile
