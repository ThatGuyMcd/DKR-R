#pragma once
// Local presentation pass (docs/notes/2026-12-18-online-8p-phases-d-e-plan.md,
// phase E step 3). The owned engine draws the canonical split screen for the
// simulation, then redraws one full-screen view of this player's racer from a
// snapshot and restores every byte before the tick continues. Nothing here is
// read by the simulation; a leak would show up as a cross-peer hash mismatch.
#include <atomic>

namespace dkr::runtime::online_presentation {
// The port whose racer this machine shows (spectators: the watched racer).
// 4 or more: no local pass. Device-local, never sent or checkpointed.
inline std::atomic<unsigned> local_port{4};
// Set by the rollback timeline around ticks that advance the newest frame;
// replayed and corrected frames never run the extra pass.
inline std::atomic<bool> presentation_tick{false};
} // namespace dkr::runtime::online_presentation
