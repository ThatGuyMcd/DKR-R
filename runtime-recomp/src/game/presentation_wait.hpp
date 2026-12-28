#pragma once
#include <chrono>
#include <thread>
#include <cstdlib>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace dkr::runtime {
inline constexpr std::chrono::microseconds presentation_tail_guard(bool android) {
    return android ? std::chrono::microseconds(250) : std::chrono::microseconds(2000);
}
// Reuse a high-resolution timer without changing global timer resolution.
#if defined(_WIN32) && !defined(DKR_PRESENTATION_LEGACY_WAIT)
class PresentationTimer {
  public:
    PresentationTimer()
        : handle_(CreateWaitableTimerExW(nullptr, nullptr, 0x00000002 /* CREATE_WAITABLE_TIMER_HIGH_RESOLUTION */,
                                         TIMER_ALL_ACCESS)) {}
    ~PresentationTimer() {
        if (handle_)
            CloseHandle(handle_);
    }
    PresentationTimer(const PresentationTimer&) = delete;
    PresentationTimer& operator=(const PresentationTimer&) = delete;
    bool wait(std::chrono::nanoseconds remaining) {
        if (!handle_)
            return false;
        if (remaining.count() <= 0)
            return true;
        LARGE_INTEGER due{};
        // Negative = relative. Round up so the kernel wait cannot finish early
        // merely from truncation to Windows' 100 ns units.
        due.QuadPart = -(remaining.count() / 100 + (remaining.count() % 100 != 0));
        // Bound a missed signal. The caller still checks the monotonic
        // deadline and falls back to its ordinary sleep on failure.
        const auto ms = std::chrono::ceil<std::chrono::milliseconds>(remaining).count();
        const DWORD timeout = ms > 60000 ? 60002u : static_cast<DWORD>(ms) + 2u;
        return SetWaitableTimerEx(handle_, &due, 0, nullptr, nullptr, nullptr, 0) &&
               WaitForSingleObject(handle_, timeout) == WAIT_OBJECT_0;
    }

  private:
    HANDLE handle_;
};

// The VI scheduler already computes an absolute deadline. Avoid rounding every
// wait up to a whole millisecond. Never advance the scheduler on an early wake.
template <class Clock, class Duration> bool wait_for_retrace(std::chrono::time_point<Clock, Duration> deadline) {
    thread_local PresentationTimer timer;
    auto now = Clock::now();
    while (now < deadline) {
        if (!timer.wait(std::chrono::ceil<std::chrono::nanoseconds>(deadline - now)))
            return false;
        now = Clock::now();
    }
    return true;
}
#endif

template <class Clock, class Duration>
void coarse_presentation_wait(std::chrono::time_point<Clock, Duration> deadline) {
#if defined(_WIN32) && !defined(DKR_PRESENTATION_LEGACY_WAIT)
    // One reusable high-resolution kernel timer per presentation thread avoids
    // spending most of a 1 ms scheduler quantum in the precision spin tail.
    // Unsupported timer flags or OS errors fall back to the proven 2 ms path.
    static const bool use_native_timer = [] {
        const char* legacy = std::getenv("DKR_LEGACY_PRESENT_WAIT");
        return !(legacy && legacy[0] == '1' && legacy[1] == '\0');
    }();
    if (use_native_timer) {
        thread_local PresentationTimer timer;
        const auto remaining = deadline - Clock::now() - std::chrono::microseconds(500);
        if (timer.wait(std::chrono::duration_cast<std::chrono::nanoseconds>(remaining)))
            return;
    }
#endif
    // Android's old 2 ms tail wakes for many calibrated micro-sleeps/spins per
    // frame. Keep the same deadline/precision path, but sleep through most of
    // that tail. No simulation clocks, images or user FPS settings change.
    const auto coarse_deadline = deadline - presentation_tail_guard(
#if defined(__ANDROID__) || (defined(__linux__) && !defined(__EMSCRIPTEN__))
                                                true
#else
                                                false
#endif
                                            );
    if (Clock::now() < coarse_deadline)
        std::this_thread::sleep_until(coarse_deadline);
}
} // namespace dkr::runtime
