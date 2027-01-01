#pragma once

#include "../performance_trace.hpp"
#include "../renderer_benchmark_trace.hpp"
#include <optional>

namespace dkr::runtime::renderer_benchmark {
// Construct before the decode timer so CSV writes occur after it closes.
// id..dependency is the inclusive workload range for this task. A stereo
// submission can generate more than one workload. Times are wall nanoseconds.
template <class State> class DecodeTrace {
    const State& state_;
    std::uint64_t first_ = 0;
    std::optional<performance_trace::DecodeTimings> timings_;

  public:
    DecodeTrace(const State& state, bool eligible) : state_(state) {
        if (eligible && performance_trace::power_profile() && output()) {
            first_ = state.workloadId + 1;
            timings_.emplace();
        }
    }
    ~DecodeTrace() {
        if (!timings_)
            return;
        const auto& t = *timings_;
        const std::uint64_t last = state_.workloadId;
        record("decode_wall", first_, last, t.total, t.copy, t.sync, t.workload_wait);
        // Inside-sync waits and readbacks are already part of sync above.
        record("decode_sync", first_, last, t.sync_calls, t.framebuffer_in, t.framebuffer_out, t.readback_in);
    }
};
} // namespace dkr::runtime::renderer_benchmark
