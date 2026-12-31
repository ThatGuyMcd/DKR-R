#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace dkr::library_ui {
inline std::atomic<bool> runtime_intro_visible{false};
// Events and the RT64 card can be on different threads. Keep the owner and
// tick in one word so a stale release cannot cancel a second pad's hold.
class LaunchCancel {
    static constexpr std::uint64_t idle = 1;
    static constexpr std::uint32_t delay = 800;
    std::atomic<std::uint64_t> state_{0};
    static std::uint32_t elapsed(std::uint64_t word, std::uint32_t now) {
        const auto delta = now - std::uint32_t(word);
        return word > idle && delta < 0x80000000U ? delta : 0;
    }

  public:
    void reset() {
        state_.store(0);
    }
    void show() {
        std::uint64_t off = 0;
        state_.compare_exchange_strong(off, idle);
    }
    void press(std::uint32_t owner, std::uint32_t now) {
        auto ready = idle;
        if (owner)
            state_.compare_exchange_strong(ready, (std::uint64_t(owner) << 32) | now);
    }
    void release(std::uint32_t owner) {
        auto word = state_.load();
        if (owner && word >> 32 == owner)
            state_.compare_exchange_strong(word, idle);
    }
    float progress(std::uint32_t now) const {
        return std::min(1.F, float(elapsed(state_.load(), now)) / delay);
    }
    bool consume(std::uint32_t now) {
        auto word = state_.load();
        return elapsed(word, now) >= delay && state_.compare_exchange_strong(word, 0);
    }
};
inline LaunchCancel launch_cancel;
inline std::atomic<bool> warm_opening{false};
inline bool initial_sync(bool online, bool expects_owned, bool owned, bool admitting, std::uint64_t epoch) {
    return online && expects_owned && (!owned || admitting || epoch == 0);
}
inline float handoff_blend(double elapsed) {
    const float t = float(std::clamp(elapsed / .35, 0.0, 1.0));
    return t * t * (3.F - 2.F * t);
}
class RuntimeIntro {
    bool active_ = false, online_ = false, ready_ = false;
    bool shown_ = false;
    double ready_at_ = 0;
    double waiting_since_ = -1;
    double seconds_ = 0;

  public:
    void begin(bool online, double seconds = 0, bool warm = false) {
        warm_opening.store(warm && !online);
        active_ = true;
        shown_ = true;
        online_ = online;
        ready_ = false;
        ready_at_ = 0;
        waiting_since_ = -1;
        seconds_ = seconds;
        launch_cancel.reset();
        runtime_intro_visible = true;
    }
    void clear(bool reset = true) {
        warm_opening.store(false);
        active_ = false;
        ready_ = false;
        if (reset)
            shown_ = false;
        runtime_intro_visible = false;
        launch_cancel.reset();
    }
    bool active() const {
        return active_;
    }
    bool may_begin() const {
        return !shown_;
    }
    bool online() const {
        return online_;
    }
    bool wait_expired(double now) {
        if (!active_ || online_ || ready_)
            return false;
        if (waiting_since_ < 0)
            waiting_since_ = now;
        return now - waiting_since_ >= 10.0;
    }
    double advance(float delta) {
        seconds_ += std::clamp(delta, 0.F, .1F);
        return seconds_;
    }
    // Called only by presentation. These signals never release a game peer.
    float opacity(double now, bool verified_first_frame) {
        if (!active_)
            return 0;
        if (verified_first_frame && !ready_) {
            ready_ = true;
            ready_at_ = now;
        }
        const float alpha = ready_ ? 1.F - handoff_blend(now - ready_at_) : 1.F;
        if (alpha <= 0)
            clear(false);
        return alpha;
    }
};
inline RuntimeIntro runtime_intro;
} // namespace dkr::library_ui
