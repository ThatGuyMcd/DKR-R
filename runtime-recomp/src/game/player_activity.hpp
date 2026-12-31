#pragma once
#include "achievements.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <mutex>

namespace dkr::play_stats {
struct Pulse {
    std::int64_t second{};
    bool online{};
    bool credit{};
    int result{};
};
inline std::atomic<unsigned> generation{1};
inline std::atomic<bool> enabled{true};
#ifndef __EMSCRIPTEN__
inline std::mutex queue_mutex;
inline std::array<Pulse, 256> buffer{};
inline unsigned used{};
inline void reset_profile() {
    std::lock_guard lock(queue_mutex);
    ++generation;
    used = 0;
}
#endif
// Offline completion and committed netplay frames only. No state in a rollback snapshot.
struct Observer {
    std::int64_t last_ms = -1, last_sec = -1;
    std::uint32_t racer{};
    int map = -1;
    unsigned version{};
    bool running = false, finished = false;
    Pulse update(const runtime::achievements::Sample& s, unsigned port, bool online, std::int64_t ms,
                 std::int64_t utc) {
        const auto it = std::find_if(s.racers.begin(), s.racers.end(), [port](const auto& r) {
            return r.address && static_cast<unsigned>(r.player) == port;
        });
        if (!s.valid || s.mode != 0 || !s.participating(port) || it == s.racers.end()) {
            running = false;
            racer = 0;
            return {};
        }
        if (s.paused) {
            running = false;
            return {};
        }
        const bool same = racer == it->address && map == s.level;
        int result = same && !finished && it->finished && it->total_ticks > 0 && s.race_type == 0
                         ? (it->position == 1 ? 2 : 1)
                         : 0;
        const bool credit =
            same && running && !finished && last_sec + 1 == utc && ms >= last_ms && ms - last_ms <= 1500;
        running = !it->finished;
        finished = it->finished != 0;
        racer = it->address;
        map = s.level;
        last_ms = ms;
        last_sec = utc;
        return {utc - 1, online, credit, result};
    }
};
inline void observe(const runtime::achievements::Sample& sample, unsigned port, bool online) noexcept {
    using namespace std::chrono;
    thread_local Observer observer;
    const unsigned id = generation.load();
    if (!enabled.load())
        return;
    if (observer.version != id) {
        observer = {};
        observer.version = id;
    }
    const auto pulse = observer.update(sample, port, online,
                                       duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count(),
                                       duration_cast<seconds>(system_clock::now().time_since_epoch()).count());
    if (!pulse.credit && !pulse.result)
        return;
#ifdef __EMSCRIPTEN__
    // Volatile MEMFS only. The browser owns storage and opt-in. Retain two ticks so a
    // short polling delay does not lose a finish or count a repeated frame twice.
    thread_local Pulse prior{};
    if (auto* f = std::fopen("/tmp/dkr-activity-v1", "w")) {
        for (const auto& p : {prior, pulse})
            std::fprintf(f, "%lld %d %d %d\n", static_cast<long long>(p.second), int(p.online), int(p.credit),
                         p.result);
        std::fclose(f);
    }
    prior = pulse;
#else
    std::lock_guard lock(queue_mutex);
    if (id == generation.load() && used < buffer.size())
        buffer[used++] = pulse;
#endif
}
} // namespace dkr::play_stats
