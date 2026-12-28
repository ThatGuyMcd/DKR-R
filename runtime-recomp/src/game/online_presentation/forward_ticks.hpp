#pragma once

#include <atomic>
#include <cstdint>

namespace dkr::runtime::online_presentation {
// The owned CPU deliberately suppresses offline telemetry while replaying.
// Count successful new ticks at the session boundary, never corrections,
// predictions being re-simulated, idle presents or interpolated frames.
inline std::atomic<std::uint64_t> forward_ticks{0};
} // namespace dkr::runtime::online_presentation
