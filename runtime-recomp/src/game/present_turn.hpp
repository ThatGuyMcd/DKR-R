#pragma once
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <thread>

namespace dkr::delivery {
// Advisory only. The existing renderer locks still protect every image.
// On a slow Vulkan draw the render thread can reacquire workloadMutex
// before the presenter it just woke. Give that specific waiter first use.
inline std::atomic<const void*> pending_queue{nullptr};
inline std::atomic<std::uint64_t> pending_frame{0};
inline bool turn_enabled() {
#if defined(__linux__) && !defined(__ANDROID__)
    static const bool enabled = [] {
        const char* flag = std::getenv("DKR_PRESENT_TURN");
        return !flag || *flag != '0';
    }();
    return enabled;
#else
    return false;
#endif
}
struct PresentTurn {
    const void* queue = nullptr;
    PresentTurn(const void* source, std::uint64_t frame) {
        const void* empty = nullptr;
        if (turn_enabled() && source && pending_queue.compare_exchange_strong(empty, source)) {
            queue = source;
            pending_frame.store(frame, std::memory_order_release);
        }
    }
    PresentTurn(const PresentTurn&) = delete;
    PresentTurn& operator=(const PresentTurn&) = delete;
    ~PresentTurn() {
        if (queue)
            pending_queue.store(nullptr, std::memory_order_release);
    }
};
inline void claimed_turn(const void* queue) {
    if (turn_enabled() && pending_queue.load(std::memory_order_acquire) == queue)
        pending_frame.store(UINT64_MAX, std::memory_order_release);
}
inline void offer_turn(const void* queue, std::uint64_t frame) {
    if (!turn_enabled() || !queue || pending_queue.load(std::memory_order_acquire) != queue ||
        pending_frame.load(std::memory_order_acquire) != frame)
        return;
    // Do not wait for GPU completion or require a presenter to make progress.
    // A dropped, paused or resized frame must not block the next draw.
    const auto limit = std::chrono::steady_clock::now() + std::chrono::microseconds(140);
    do {
        std::this_thread::yield();
    } while (pending_queue.load(std::memory_order_acquire) == queue &&
             pending_frame.load(std::memory_order_acquire) == frame && std::chrono::steady_clock::now() < limit);
}
} // namespace dkr::delivery
