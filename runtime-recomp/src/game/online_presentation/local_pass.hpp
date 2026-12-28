#pragma once
// Local presentation pass (docs/notes/2026-12-18-online-8p-phases-d-e-plan.md,
// phase E step 3). The owned engine draws the canonical split screen for the
// simulation, then redraws one full-screen view of this player's racer from a
// snapshot and restores every byte before the tick continues. Nothing here is
// read by the simulation; a leak would show up as a cross-peer hash mismatch.
#include <atomic>

namespace dkr::runtime::online_presentation {
// The port whose racer this machine shows (spectators: the watched racer).
// Port 4 is P5 in an eight-player race. Device-local, never checkpointed.
inline std::atomic<unsigned> local_port{4};
// Set by the rollback timeline around ticks whose frame can be shown: one that
// advances the newest frame, and the last frame of a correction. Replays
// before it never run the extra pass.
inline std::atomic<bool> presentation_tick{false};
// While the extra pass draws, its racer carries player index 0 and player 1's
// racer carries this port instead; kNoPass outside the pass.
// Renderer preference only. The local render executes on a restored copy;
// ordinary simulation and intermediate replays must never consult this.
inline std::atomic<bool> maximum_racer_detail{false};
inline constexpr unsigned kNoPass = ~0U;
inline std::atomic<unsigned> drawing_port{kNoPass};
// A routing-only host validates the canonical frame but has no camera.
// A displayed racer or spectator retains the renderer's live port selection.
class DedicatedHostView {
    bool hidden_;
    unsigned previous_;

  public:
    explicit DedicatedHostView(bool hidden)
        : hidden_(hidden), previous_(hidden ? local_port.exchange(kNoPass, std::memory_order_relaxed) : kNoPass) {}
    ~DedicatedHostView() {
        if (hidden_)
            local_port.store(previous_, std::memory_order_relaxed);
    }
    DedicatedHostView(const DedicatedHostView&) = delete;
    DedicatedHostView& operator=(const DedicatedHostView&) = delete;
};
// The player a racer's index stands for, inside the pass or not.
inline unsigned simulated_player(unsigned index) {
    const auto port = drawing_port.load(std::memory_order_relaxed);
    return port == kNoPass ? index : index == 0U ? port : index == port ? 0U : index;
}
} // namespace dkr::runtime::online_presentation
