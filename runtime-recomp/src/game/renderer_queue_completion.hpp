#pragma once

#include <atomic>
#include <cstdint>

namespace dkr::runtime::renderer_queue_completion {
// RT64's queue layout is shared with translation units from the pinned
// dependency. Keep it intact, and retain the mutex path on older standard
// libraries that do not provide atomic_ref.
#if defined(__cpp_lib_atomic_ref)
static_assert(alignof(std::uint64_t) >= std::atomic_ref<std::uint64_t>::required_alignment);
#endif

inline std::uint64_t load_locked(std::uint64_t& completion) {
#if defined(__cpp_lib_atomic_ref)
    return std::atomic_ref<std::uint64_t>(completion).load(std::memory_order_acquire);
#else
    return completion;
#endif
}

inline bool ready([[maybe_unused]] std::uint64_t& completion, [[maybe_unused]] std::uint64_t target) {
#if defined(__cpp_lib_atomic_ref)
    return target <= std::atomic_ref<std::uint64_t>(completion).load(std::memory_order_acquire);
#else
    return false;
#endif
}

inline void publish_locked(std::uint64_t& completion, std::uint64_t value) {
#if defined(__cpp_lib_atomic_ref)
    std::atomic_ref<std::uint64_t>(completion).store(value, std::memory_order_release);
#else
    completion = value;
#endif
}
} // namespace dkr::runtime::renderer_queue_completion
