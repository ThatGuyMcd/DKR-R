#pragma once

namespace dkr::runtime::software_pacing {
// The title and logo transitions are presentation-only. The hooks are in
// the offline payload. Never retime a replay or an active online session.
constexpr bool local_title(bool online, bool trial) {
    return !online && !trial;
}

constexpr bool keep_camera_frame(unsigned menu, unsigned active_hold) {
    // A camera change in the loaded title scene needs no framebuffer copy.
    // Do not interfere with a pending load or another intentional blackout.
    return menu == 0 && active_hold == 0;
}

constexpr bool can_defer_title_load(unsigned menu, int delay, unsigned active_hold) {
    return (menu == 0 || menu == 1) && delay == 0 && active_hold == 0;
}

void reset();
} // namespace dkr::runtime::software_pacing
