#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <mutex>

// Local steady-clock measurements only. Renderer submission is not display
// scanout. No input, identity, timestamp or counter enters canonical state.
namespace dkr::online_stability::response {
using Clock = std::chrono::steady_clock;
enum class Stage : unsigned { Assign, Execute, Publish, Renderer, Count };
inline constexpr std::array<unsigned, 16> Limits{1,   5,   10,  17,  34,   50,   67,   100,
                                                 150, 250, 400, 700, 1000, 1500, 2000, UINT32_MAX};
struct Counter {
    std::array<std::uint64_t, Limits.size()> buckets{};
    std::uint64_t count = 0, maximum_us = 0;
    void add(Clock::time_point from, Clock::time_point to) {
        if (to < from)
            return;
        const auto us = std::uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(to - from).count());
        unsigned bucket = 0;
        while ((us + 999) / 1000 > Limits[bucket])
            ++bucket;
        ++buckets[bucket];
        ++count;
        maximum_us = std::max(maximum_us, us);
    }
    unsigned percentile(unsigned percent) const {
        std::uint64_t sum = 0;
        for (unsigned i = 0; i < buckets.size(); ++i) {
            sum += buckets[i];
            if (count && sum >= (count * percent + 99) / 100)
                return Limits[i];
        }
        return 0;
    }
    unsigned p95_ms() const {
        return percentile(95);
    }
};
struct Entry {
    std::uint32_t frame = 0;
    Clock::time_point captured{};
    unsigned stages = 0;
    bool valid = false;
    std::array<std::uint64_t, unsigned(Stage::Count)> age_us{};
    std::uint32_t submitted = 0;
    std::uint64_t queue_us = 0, work_us = 0;
};
struct Delivery {
    Clock::time_point previous{};
    std::uint64_t samples = 0, over40 = 0, over50 = 0, peak_us = 0, queue_us = 0, work_us = 0;
    std::uint64_t superseded = 0, max_same_us = 0, max_later_us = 0;
    std::uint32_t frame = 0;
};
struct Trace {
    std::mutex mutex;
    std::uint64_t epoch = 0, overwritten = 0;
    std::array<Entry, 128> entries{};
    Entry slowest{};
    Delivery delivery{};
    std::array<Counter, unsigned(Stage::Count)> counters{};
    Clock::time_point report_at{};
};
inline Trace& trace() {
    static Trace value;
    return value;
}
inline void reset(std::uint64_t epoch) {
    auto& t = trace();
    std::lock_guard<std::mutex> lock(t.mutex);
    t.epoch = epoch;
    t.entries = {};
    t.slowest = {};
    t.delivery = {};
    t.counters = {};
    t.overwritten = 0;
    t.report_at = {};
}
inline void assigned(std::uint64_t epoch, std::uint32_t frame, Clock::time_point captured, Clock::time_point now) {
    auto& t = trace();
    std::lock_guard<std::mutex> lock(t.mutex);
    if (epoch != t.epoch)
        return;
    auto& row = t.entries[frame % t.entries.size()];
    if (row.valid && !(row.stages & (1U << unsigned(Stage::Renderer))))
        ++t.overwritten;
    row = {frame, captured, 1, true};
    if (now >= captured)
        row.age_us[0] = std::chrono::duration_cast<std::chrono::microseconds>(now - captured).count();
    t.counters[0].add(captured, now);
}
inline void reached(std::uint64_t epoch, std::uint32_t frame, Stage stage, Clock::time_point now = Clock::now(),
                    Clock::time_point queued = {}, Clock::time_point taken = {}) {
    auto& t = trace();
    std::lock_guard<std::mutex> lock(t.mutex);
    if (epoch != t.epoch)
        return;
    // Attribute time only to the actual submitted image. A correction can
    // replace the first published prediction with an entirely new lease.
    std::uint64_t queue_us = 0, work_us = 0;
    if (stage == Stage::Renderer && queued != Clock::time_point{} && queued <= taken && taken <= now) {
        queue_us = std::chrono::duration_cast<std::chrono::microseconds>(taken - queued).count();
        work_us = std::chrono::duration_cast<std::chrono::microseconds>(now - taken).count();
        auto& d = t.delivery;
        if (d.previous != Clock::time_point{} && now >= d.previous) {
            const auto gap = std::uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(now - d.previous).count());
            ++d.samples;
            d.over40 += gap > 40000;
            d.over50 += gap > 50000;
            if (gap > d.peak_us) {
                d.peak_us = gap;
                d.frame = frame;
                d.queue_us = queue_us;
                d.work_us = work_us;
            }
        }
        d.previous = now;
    }
    const auto mask = 1U << unsigned(stage);
    for (auto& row : t.entries)
        if (row.valid && row.frame <= frame && !(row.stages & mask)) {
            // A renderer may skip superseded pictures, but may never count an
            // input before a successful tick has actually consumed its frame.
            if (stage != Stage::Execute && !(row.stages & (1U << unsigned(Stage::Execute))))
                continue;
            if (now < row.captured)
                continue;
            row.stages |= mask;
            row.age_us[unsigned(stage)] =
                std::chrono::duration_cast<std::chrono::microseconds>(now - row.captured).count();
            if (stage == Stage::Renderer) {
                if (row.stages & (1U << unsigned(Stage::Publish))) {
                    // A later frame includes the time spent producing the
                    // replacement. Keep it separate from same-frame waits.
                    auto& d = t.delivery;
                    const bool later = row.frame != frame;
                    d.superseded += later;
                    auto& peak = later ? d.max_later_us : d.max_same_us;
                    const auto began = row.age_us[unsigned(Stage::Publish)];
                    if (row.age_us.back() >= began)
                        peak = std::max(peak, row.age_us.back() - began);
                }
                row.submitted = frame;
                row.queue_us = queue_us;
                row.work_us = work_us;
                if (!t.slowest.valid || row.age_us.back() > t.slowest.age_us.back())
                    t.slowest = row;
            }
            t.counters[unsigned(stage)].add(row.captured, now);
        }
}
inline std::array<Counter, unsigned(Stage::Count)> snapshot() {
    auto& t = trace();
    std::lock_guard<std::mutex> lock(t.mutex);
    return t.counters;
}
inline void report(Clock::time_point now) {
    auto& t = trace();
    std::array<Counter, unsigned(Stage::Count)> counters;
    Entry slowest;
    Delivery delivery;
    std::uint64_t epoch = 0, overwritten = 0;
    {
        std::lock_guard<std::mutex> lock(t.mutex);
        if (t.report_at.time_since_epoch().count() && now < t.report_at)
            return;
        t.report_at = now + std::chrono::seconds(5);
        counters = t.counters;
        epoch = t.epoch;
        overwritten = t.overwritten;
        slowest = t.slowest;
        delivery = t.delivery;
    } // A slow log sink must never hold the renderer's measurement mutex.
    if (slowest.valid)
        std::fprintf(stderr,
                     "[online][slowest-submit] epoch=%llu frame=%u submitted=%u stages=%u assign-us=%llu execute-us=%llu publish-us=%llu submit-us=%llu\n",
                     static_cast<unsigned long long>(epoch), unsigned(slowest.frame), unsigned(slowest.submitted),
                     slowest.stages, static_cast<unsigned long long>(slowest.age_us[0]),
                     static_cast<unsigned long long>(slowest.age_us[1]),
                     static_cast<unsigned long long>(slowest.age_us[2]),
                     static_cast<unsigned long long>(slowest.age_us[3]));
    if (delivery.samples)
        std::fprintf(stderr,
            "[online][handoff] epoch=%llu intervals=%llu over40=%llu over50=%llu peak-us=%llu frame=%u queue-us=%llu work-us=%llu input-frame=%u input-queue-us=%llu input-work-us=%llu superseded=%llu same-max-us=%llu later-max-us=%llu\n",
                     static_cast<unsigned long long>(epoch), static_cast<unsigned long long>(delivery.samples),
                     static_cast<unsigned long long>(delivery.over40), static_cast<unsigned long long>(delivery.over50),
                     static_cast<unsigned long long>(delivery.peak_us), unsigned(delivery.frame),
                     static_cast<unsigned long long>(delivery.queue_us), static_cast<unsigned long long>(delivery.work_us),
                     unsigned(slowest.frame), static_cast<unsigned long long>(slowest.queue_us),
            static_cast<unsigned long long>(slowest.work_us), static_cast<unsigned long long>(delivery.superseded),
            static_cast<unsigned long long>(delivery.max_same_us), static_cast<unsigned long long>(delivery.max_later_us));
    constexpr const char* names[]{"assign", "execute", "publish", "renderer-submit"};
    for (unsigned i = 0; i < counters.size(); ++i) {
        const auto& c = counters[i];
        std::fprintf(
            stderr,
            "[online][response] epoch=%llu stage=%s samples=%llu p95-upper-ms=%u max-us=%llu overwritten=%llu scanout=unmeasured p50-upper-ms=%u p99-upper-ms=%u\n",
            static_cast<unsigned long long>(epoch), names[i], static_cast<unsigned long long>(c.count), c.p95_ms(),
            static_cast<unsigned long long>(c.maximum_us), static_cast<unsigned long long>(overwritten),
            c.percentile(50), c.percentile(99));
    }
}
} // namespace dkr::online_stability::response
