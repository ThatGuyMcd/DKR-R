#pragma once
#include <algorithm>
#include <atomic>
#include <cstdint>

namespace dkr::delivery {
enum class Sync : int { Auto, On, Off };
inline std::atomic<Sync> preference{Sync::Auto};
inline std::atomic<Sync> selected{Sync::Auto};
inline std::atomic<int> effective{-1};
inline std::atomic<bool> borderless{false};
inline std::atomic<bool> exclusive{false};
inline std::atomic<bool> window_change_pending{false};
inline std::atomic<bool> grip{false};
inline std::atomic<bool> unsupported{false};
constexpr bool synced(Sync mode, bool exporting) {
    return exporting || mode != Sync::Off;
}
constexpr int window_choice(bool fullscreen, bool frameless, bool exclusive_fullscreen = false) {
    return fullscreen ? (exclusive_fullscreen ? 3 : 1) : (frameless ? 2 : 0);
}
constexpr bool fullscreen_choice(int choice) {
    return choice == 1 || choice == 3;
}
// Deadline slack is only useful when a picture can still finish before the
// source interval ends. Never borrow from the next tick or ignore backpressure.
constexpr bool miss(int64_t elapsed, int64_t expected, int64_t cost, int64_t budget, int64_t period) {
    if (elapsed < 0 || cost < 0 || period <= 0 || elapsed > budget || cost > budget - elapsed)
        return true;
    const int64_t slack = std::min<int64_t>(period / 8, 1500);
    return elapsed > expected + slack;
}
// A blank VI has no motion target. Refresh only its clear and UI on
// additional display slots. Do not consume interpolation buffers for it.
constexpr int clear_slots(unsigned target, unsigned source, bool blank, bool paused, bool capture) {
    if (!blank || paused || capture || !source || target <= source)
        return 1;
    return int(std::min(4u, target / source));
}

// A signalled counter may briefly trail the producer during a healthy
// render. Only carry backpressure into the next tick after a real overrun.
constexpr bool overran(int64_t waited, int64_t elapsed, int64_t cost, int64_t budget) {
    return waited > 0 && (elapsed >= budget || cost > budget - elapsed);
}
enum class Hit { Client, Move, N, S, W, E, NW, NE, SW, SE };
constexpr Hit hit(int x, int y, int w, int h) {
    if (w < 128 || h < 64 || x < 0 || x >= w || y < 0 || y >= h)
        return Hit::Client;
    if (x >= w - 22 && y >= h - 22)
        return Hit::SE;
    if (y < 7)
        return x < 14 ? Hit::NW : (x >= w - 14 ? Hit::NE : Hit::N);
    if (y >= h - 7)
        return x < 14 ? Hit::SW : (x >= w - 14 ? Hit::SE : Hit::S);
    if (x < 7)
        return Hit::W;
    if (x >= w - 7)
        return Hit::E;
    return y < 31 && x >= w / 2 - 48 && x < w / 2 + 48 ? Hit::Move : Hit::Client;
}
} // namespace dkr::delivery
