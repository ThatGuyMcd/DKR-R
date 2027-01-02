#pragma once

#include <array>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string_view>
#include "diagnostics/performance_capture.hpp"

namespace dkr::runtime::performance_trace {
// Opt-in, bounded aggregates: no per-frame logging, allocation, private data,
// renderer locks or changes to scheduling. Durations are WALL time, not CPU.
enum class Region {
    SnapshotCopy,
    FullSync,
    GpuFence,
    Readback,
    FriendSnapshot,
    VulkanCompute,
    VulkanGraphics,
    UiBuild,
    BufferUpload,
    BufferUploadWait,
    FramebufferFence,
    WorkloadFence,
    PresentFence,
    TextureFence,
    OtherFence,
    IdleGpuSubmit,
    IdleGpuSkipped,
    OnlineStateCapture,
    OnlineStateApply,
    OnlineStateEncode,
    OnlineStateDecode,
    OnlinePacingView,
    ReplayArchiveWrite,
    ReplayArchiveRead,
    CustomMusicMix,
    LocalSaveCommit,
    CloudSaveSync,
    DecodeSnapshotCopy,
    DisplayListDecode,
    ReplayStreamCopy,
    ReplayCaptureWait,
    OverlayCoverUpload,
    TexturePackScan,
    TexturePackPrepare,
    TexturePackPublish,
    TexturePackDatabaseParse,
    TexturePackDatabaseReuse,
    TexturePackResolve,
    TexturePackMipRead,
    SimulationTick,
    AudioUnderrun,
    PresentDependencyReady,
    PresentDependencyWait,
    WorkloadDependencyReady,
    WorkloadDependencyWait,
    SwapChainAcquire,
    SwapChainWait,
    TexturePackMenuDecode,
    TexturePackMenuBatch,
    TexturePackRetire,
    TexturePackPreloadWait,
    ReplayArchiveQueueWait,
    Count
};
inline Region fence_region(std::string_view name) {
    if (name == "Framebuffer Graphics")
        return Region::FramebufferFence;
    if (name == "Workload Graphics")
        return Region::WorkloadFence;
    if (name == "Present Graphics")
        return Region::PresentFence;
    if (name == "Texture Direct" || name == "Texture Copy" || name == "RT64 Stream Worker")
        return Region::TextureFence;
    return Region::OtherFence;
}
struct Counter {
    std::atomic<std::uint64_t> calls{0}, nanoseconds{0}, bytes{0};
};
inline std::array<Counter, static_cast<std::size_t>(Region::Count)> counters{};
inline bool power_profile() {
    static const bool active = [] {
        const char* value = std::getenv("DKR_POWER_PROFILE");
        return value && value[0] == '1' && value[1] == '\0';
    }();
    return active;
}
inline bool audio_clock_trace() {
    static const bool active = std::getenv("DKR_TRACE_AUDIO_CLOCK") != nullptr;
    return active;
}

inline bool enabled() {
    return power_profile() || performance_capture::active();
}
inline void event(Region region) {
    if (enabled())
        counters[static_cast<std::size_t>(region)].calls.fetch_add(1, std::memory_order_relaxed);
}
// A decoder can block inside FullSync and again after it returns. Collect
// completed spans on this thread only, without differencing global counters.
struct DecodeTimings {
    static inline thread_local DecodeTimings* current = nullptr;
    DecodeTimings* previous = current;
    std::uint64_t total = 0, copy = 0, sync = 0, workload_wait = 0;
    std::uint64_t sync_calls = 0, framebuffer_in = 0, framebuffer_out = 0, readback_in = 0;
    unsigned sync_depth = 0;

    DecodeTimings() {
        current = this;
    }
    DecodeTimings(const DecodeTimings&) = delete;
    DecodeTimings& operator=(const DecodeTimings&) = delete;
    ~DecodeTimings() {
        current = previous;
    }
    void finish(Region region, std::uint64_t ns) {
        if (region == Region::DisplayListDecode)
            total = ns;
        else if (region == Region::DecodeSnapshotCopy)
            copy += ns;
        else if (region == Region::FullSync) {
            if (--sync_depth == 0) {
                sync += ns;
                ++sync_calls;
            }
        } else if (region == Region::FramebufferFence)
            (sync_depth ? framebuffer_in : framebuffer_out) += ns;
        else if (region == Region::Readback && sync_depth)
            readback_in += ns;
        else if (region == Region::WorkloadDependencyWait && !sync_depth)
            workload_wait += ns;
    }
};
class Scope {
    using Clock = std::chrono::steady_clock;
    Counter* counter_;
    Clock::time_point start_{};
    std::uint64_t bytes_;
    const char* save_outcome_ = "unknown";

  public:
    explicit Scope(Region region, std::uint64_t bytes = 0)
        : counter_((enabled() || (region == Region::LocalSaveCommit && audio_clock_trace()))
                       ? &counters[static_cast<std::size_t>(region)]
                       : nullptr),
          bytes_(bytes) {
        if (counter_) {
            if (region == Region::FullSync && DecodeTimings::current)
                ++DecodeTimings::current->sync_depth;
            start_ = Clock::now();
        }
    }
    void set_save_outcome(const char* outcome) {
        save_outcome_ = outcome;
    }
    void set_bytes(std::uint64_t bytes) {
        bytes_ = bytes;
    }
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
    ~Scope() {
        if (!counter_)
            return;
        const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start_).count();
        if (auto* task = DecodeTimings::current)
            task->finish(static_cast<Region>(counter_ - counters.data()), static_cast<std::uint64_t>(elapsed));
        if (counter_ == &counters[static_cast<std::size_t>(Region::LocalSaveCommit)] && audio_clock_trace()) {
            const auto start_ns =
                std::chrono::duration_cast<std::chrono::nanoseconds>(start_.time_since_epoch()).count();
            std::fprintf(stderr, "[save-clock] begin_ns=%lld end_ns=%lld bytes=%llu outcome=%s\n",
                         static_cast<long long>(start_ns), static_cast<long long>(start_ns + elapsed),
                         static_cast<unsigned long long>(bytes_), save_outcome_);
        }
        counter_->nanoseconds.fetch_add(static_cast<std::uint64_t>(elapsed), std::memory_order_relaxed);
        counter_->bytes.fetch_add(bytes_, std::memory_order_relaxed);
        counter_->calls.fetch_add(1, std::memory_order_relaxed);
    }
};
inline constexpr const char* labels[] = {"snapshot-copy",
                                         "full-sync",
                                         "gpu-fence",
                                         "readback",
                                         "friend-snapshot",
                                         "vulkan-compute-pipeline",
                                         "vulkan-graphics-pipeline",
                                         "UI-build",
                                         "buffer-upload",
                                         "buffer-upload-wait",
                                         "fence-framebuffer",
                                         "fence-workload",
                                         "fence-present",
                                         "fence-texture",
                                         "fence-other",
                                         "idle-gpu-submit",
                                         "idle-gpu-skipped",
                                         "online-state-capture",
                                         "online-state-apply",
                                         "online-state-encode",
                                         "online-state-decode",
                                         "online-pacing-view",
                                         "replay-archive-write",
                                         "replay-archive-read",
                                         "custom-music-mix",
                                         "local-save-commit",
                                         "cloud-save-sync",
                                         "decode-snapshot-copy",
                                         "display-list-decode",
                                         "replay-stream-copy",
                                         "replay-capture-wait",
                                         "overlay-cover-upload",
                                         "texture-pack-scan",
                                         "texture-pack-prepare",
                                         "texture-pack-publish",
                                         "texture-pack-database-parse",
                                         "texture-pack-database-reuse",
                                         "texture-pack-resolve",
                                         "texture-pack-mip-read",
                                         "simulation-tick",
                                         "audio-underrun",
                                         "present-dependency-ready",
                                         "present-dependency-wait",
                                         "workload-dependency-ready",
                                         "workload-dependency-wait",
                                         "swap-chain-acquire",
                                         "swap-chain-wait",
                                         "texture-pack-menu-decode",
                                         "texture-pack-menu-batch",
                                         "texture-pack-retire",
                                         "texture-pack-required-preloads",
                                         "replay-archive-queue-wait"};
static_assert(std::size(labels) == static_cast<std::size_t>(Region::Count));
inline void report() {
    if (!enabled())
        return;
    for (std::size_t i = 0; i < counters.size(); ++i) {
        const auto calls = counters[i].calls.load(std::memory_order_relaxed);
        if (calls == 0)
            continue;
        std::fprintf(stderr, "[perf][total] %s calls=%llu wall-ms=%.3f bytes=%llu\n", labels[i],
                     static_cast<unsigned long long>(calls),
                     counters[i].nanoseconds.load(std::memory_order_relaxed) / 1000000.0,
                     static_cast<unsigned long long>(counters[i].bytes.load(std::memory_order_relaxed)));
    }
    // Cumulative totals are approximate while writers are active. Regions may
    // nest or run concurrently: adding their wall times is NOT CPU usage.
}
// Correlate the slowest swapchain intervals with completed work across threads.
// These counters are overlapping wall intervals, with no exclusive attribution.
inline constexpr std::array present_regions{Region::SnapshotCopy,           Region::DecodeSnapshotCopy,
                                            Region::DisplayListDecode,      Region::FullSync,
                                            Region::FramebufferFence,       Region::WorkloadFence,
                                            Region::PresentFence,           Region::TextureFence,
                                            Region::VulkanGraphics,         Region::VulkanCompute,
                                            Region::ReplayArchiveWrite,     Region::ReplayCaptureWait,
                                            Region::TexturePackPublish,     Region::CustomMusicMix,
                                            Region::LocalSaveCommit,        Region::PresentDependencyWait,
                                            Region::WorkloadDependencyWait, Region::SwapChainAcquire,
                                            Region::SwapChainWait};
inline constexpr std::array present_events{Region::SimulationTick, Region::AudioUnderrun};
using PresentDurations = std::array<std::uint64_t, present_regions.size()>;
using PresentEvents = std::array<std::uint64_t, present_events.size()>;

template <std::size_t N>
std::array<std::uint64_t, N> present_samples(const std::array<Region, N>& regions,
                                             std::atomic<std::uint64_t> Counter::*field) {
    std::array<std::uint64_t, N> result{};
    for (std::size_t i = 0; i < regions.size(); ++i)
        result[i] = (counters[static_cast<std::size_t>(regions[i])].*field).load(std::memory_order_relaxed);
    return result;
}
struct PresentStall {
    std::int64_t timestamp_ns = 0;
    double interval_ms = 0;
    PresentDurations completed{};
    PresentEvents events{};
};
inline void record_present() {
    performance_capture::present();
    using Clock = std::chrono::steady_clock;
    // Only the presentation thread calls this. Keep its bounded history local;
    // no cross-thread access to RT64's profiling buffers or renderer locks.
    thread_local Clock::time_point previous{};
    thread_local std::array<double, 300> intervals{};
    thread_local std::size_t count = 0;
    thread_local std::size_t stall_count = 0;
    thread_local std::array<PresentStall, 4> stalls{};
    thread_local PresentDurations previous_durations{};
    thread_local PresentEvents previous_events{};
    if (!enabled()) {
        previous = {};
        if (stall_count)
            stalls.fill({});
        count = stall_count = 0;
        return;
    }
    const auto now = Clock::now();
    const auto durations = present_samples(present_regions, &Counter::nanoseconds);
    const auto events = present_samples(present_events, &Counter::calls);
    if (previous != Clock::time_point{}) {
        const double interval = std::chrono::duration<double, std::milli>(now - previous).count();
        intervals[count++] = interval;
        if (interval > 50.0) {
            const auto slot = std::min_element(stalls.begin(), stalls.end(), [](const auto& left, const auto& right) {
                return left.interval_ms < right.interval_ms;
            });
            ++stall_count;
            if (interval > slot->interval_ms) {
                slot->timestamp_ns =
                    std::chrono::duration_cast<std::chrono::nanoseconds>(now.time_since_epoch()).count();
                slot->interval_ms = interval;
                for (std::size_t i = 0; i < durations.size(); ++i)
                    slot->completed[i] = durations[i] - previous_durations[i];
                for (std::size_t i = 0; i < events.size(); ++i)
                    slot->events[i] = events[i] - previous_events[i];
            }
        }
        if (count == intervals.size()) {
            auto sorted = intervals;
            std::sort(sorted.begin(), sorted.end());
            std::fprintf(stderr, "[perf][present-interval] n=300 ms(p50/p95/p99/max)=%.3f/%.3f/%.3f/%.3f\n",
                         sorted[149], sorted[284], sorted[296], sorted[299]);
            if (const auto low = performance_capture::one_percent_low_fps(sorted))
                std::fprintf(stderr, "[perf][present-low] n=300 worst=3 fps=%.3f\n", *low);
            std::fprintf(stderr, "[perf][present-budget] over-16.667ms=%td over-33.333ms=%td\n",
                         std::count_if(sorted.begin(), sorted.end(), [](double ms) { return ms > 16.667; }),
                         std::count_if(sorted.begin(), sorted.end(), [](double ms) { return ms > 33.333; }));
            for (const auto& stall : stalls) {
                if (stall.interval_ms == 0)
                    continue;
                std::ostringstream line;
                line << "[perf][present-stall] steady-ns=" << stall.timestamp_ns << " interval-ms=" << stall.interval_ms
                     << " over-50ms=" << stall_count << " completed-overlapping-ms";
                for (std::size_t i = 0; i < present_regions.size(); ++i) {
                    if (stall.completed[i] != 0)
                        line << ' ' << labels[static_cast<std::size_t>(present_regions[i])] << '='
                             << stall.completed[i] / 1e6;
                }
                line << " events";
                for (std::size_t i = 0; i < present_events.size(); ++i) {
                    line << ' ' << labels[static_cast<std::size_t>(present_events[i])] << '=' << stall.events[i];
                }
                std::fprintf(stderr, "%s\n", line.str().c_str());
            }
            stalls.fill({});
            count = stall_count = 0;
        }
    }
    previous = now;
    previous_durations = durations;
    previous_events = events;
    // Successful swapchain-return intervals, NOT physical display scanout.
}
using Snapshot = std::array<std::array<std::uint64_t, 3>, static_cast<std::size_t>(Region::Count)>;
inline Snapshot snapshot() {
    Snapshot result{};
    for (std::size_t i = 0; i < counters.size(); ++i)
        result[i] = {counters[i].calls.load(), counters[i].nanoseconds.load(), counters[i].bytes.load()};
    return result;
}
inline std::string describe_delta(const Snapshot& baseline) {
    const auto end = snapshot();
    std::ostringstream out;
    out << "CPU-side regions (WALL time, overlapping/concurrent; not additive CPU utilisation):\n";
    for (std::size_t i = 0; i < end.size(); ++i) {
        out << labels[i] << " calls=" << end[i][0] - baseline[i][0] << " wall-ms=" << (end[i][1] - baseline[i][1]) / 1e6
            << " bytes=" << end[i][2] - baseline[i][2] << "\n";
    }
    return out.str();
}
} // namespace dkr::runtime::performance_trace
