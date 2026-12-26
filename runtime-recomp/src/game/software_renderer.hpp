#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <string>
#include <thread>
#include <utility>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__linux__) && !defined(__ANDROID__)
#include <cstdlib>
#include <sched.h>
#endif

namespace dkr::runtime::software_renderer {

#if (defined(_WIN32) && (defined(_M_X64) || defined(__x86_64__))) || (defined(__linux__) && !defined(__ANDROID__))
inline constexpr bool supported = true;
#else
inline constexpr bool supported = false;
#endif

// The values are persisted as software_rendering. 1 is the original CPU mode.
enum class Mode { Hardware = 0, CpuOnly = 1, GpuAssisted = 2 };
inline std::atomic<Mode> requested{Mode::Hardware};
inline std::atomic<Mode> active{Mode::Hardware};
inline constexpr int cpu_max_scale = 2;
inline constexpr int assisted_max_scale = 8;
inline std::atomic<int> cpu_scale{1};
inline std::atomic<int> assisted_scale{1};
inline std::atomic<int> active_assisted_limit{0};

constexpr Mode load_mode(int value) {
    return supported && (value == int(Mode::CpuOnly) || value == int(Mode::GpuAssisted)) ? static_cast<Mode>(value)
                                                                                         : Mode::Hardware;
}

constexpr int clamp_cpu_scale(int scale) {
    return std::clamp(scale, 1, cpu_max_scale);
}

constexpr int clamp_assisted_scale(int scale, int limit = assisted_max_scale) {
    return std::clamp(scale, 1, std::clamp(limit, 1, assisted_max_scale));
}

inline bool accurate_required() {
    return supported && (requested.load(std::memory_order_relaxed) != Mode::Hardware ||
                         active.load(std::memory_order_relaxed) != Mode::Hardware);
}

inline std::uint32_t available_cpu_threads() {
#if defined(_WIN32)
    // On a multi-group machine a single affinity mask can cover only one group.
    if (GetActiveProcessorGroupCount() == 1) {
        DWORD_PTR allowed = 0;
        DWORD_PTR system = 0;
        if (GetProcessAffinityMask(GetCurrentProcess(), &allowed, &system) && allowed != 0) {
            std::uint32_t count = 0;
            for (; allowed != 0; allowed &= allowed - 1)
                ++count;
            return count;
        }
    }
#elif defined(__linux__) && !defined(__ANDROID__)
    cpu_set_t allowed;
    if (sched_getaffinity(0, sizeof(allowed), &allowed) == 0) {
        const auto count = CPU_COUNT(&allowed);
        if (count > 0)
            return static_cast<std::uint32_t>(count);
    }
#endif
    return std::max(std::thread::hardware_concurrency(), 1U);
}

constexpr std::uint32_t raster_workers(std::uint32_t available, int scale) {
    // A larger framebuffer has more parallel tile work. Keep capacity for
    // simulation, audio and presentation on CPUs with fewer available threads.
    const auto minimum = available >= 2 ? 2U : 1U;
    return std::clamp(available / 2, minimum, scale > 1 ? 6U : 4U);
}

// RT64 opens the adapter synchronously on the thread running setup. Keep the
// CPU-only filter scoped to that operation, including isolated probe launches.
inline thread_local bool selecting_device = false;

class DeviceSelection {
  public:
    explicit DeviceSelection(bool use_software, [[maybe_unused]] bool prepare_trial = false)
        : previous_(std::exchange(selecting_device, use_software)) {
#if defined(_WIN32)
        if (use_software && GetEnvironmentVariableW(L"LP_NUM_THREADS", nullptr, 0) == 0) {
            const auto workers = raster_workers(available_cpu_threads(), cpu_scale.load());
            worker_override_ = SetEnvironmentVariableW(L"LP_NUM_THREADS", std::to_wstring(workers).c_str()) != FALSE;
        }
#elif defined(__linux__) && !defined(__ANDROID__)
        if (use_software && prepare_trial) {
            // Lavapipe may compile native code on the first draw. Its workers
            // read these throughout the game process, including after setup.
            setenv("DKR_CPU_TITLE_PREP", "1", 0);
            setenv("GALLIVM_PERF", "nopt", 0);
        }
        if (use_software && std::getenv("LP_NUM_THREADS") == nullptr) {
            // Limit Lavapipe's raster workers at device creation, as on
            // Windows. Preserve a worker count explicitly set by the user.
            const auto available = available_cpu_threads();
            const auto workers = prepare_trial && available == 4 ? 3U : raster_workers(available, cpu_scale.load());
            worker_override_ = setenv("LP_NUM_THREADS", std::to_string(workers).c_str(), 0) == 0;
        }
#endif
    }

    ~DeviceSelection() {
#if defined(_WIN32)
        if (worker_override_)
            SetEnvironmentVariableW(L"LP_NUM_THREADS", nullptr);
#elif defined(__linux__) && !defined(__ANDROID__)
        if (worker_override_)
            unsetenv("LP_NUM_THREADS");
#endif
        selecting_device = previous_;
    }

    DeviceSelection(const DeviceSelection&) = delete;
    DeviceSelection& operator=(const DeviceSelection&) = delete;

  private:
    bool previous_;
#if defined(_WIN32) || (defined(__linux__) && !defined(__ANDROID__))
    bool worker_override_ = false;
#endif
};

} // namespace dkr::runtime::software_renderer
