#pragma once
#include "viewport.hpp"
#include <algorithm>
#include <cmath>

namespace dkr::track_lab {
inline bool camera_stage(int stage, bool dialog, bool tiles, bool uv, bool picking) {
    return stage > 0 && stage < 8 && !dialog && !(stage == 3 && (tiles || (uv && !picking)));
}

struct CameraInput {
    float left_x{}, left_y{}, right_x{}, right_y{}, left_trigger{}, right_trigger{};
};

// SDL has already applied the launcher stick dead zones. X only changes the
// target for A. Camera motion must work without activating the centre cursor.
inline void drive_camera(Viewport& view, const CameraInput& pad, float seconds) {
    if (!std::isfinite(seconds) || seconds <= 0)
        return;
    const float step = std::min(seconds, .05f) * 570.f;
    const auto axis = [](float x) { return std::isfinite(x) ? std::clamp(x, -1.f, 1.f) : 0.f; };
    const auto trigger = [&](float x) { return std::max(0.f, (axis(x) - .1f) / .9f); };
    view.orbit(axis(pad.right_x) * step, axis(pad.right_y) * step);
    view.pan(axis(pad.left_x) * step, axis(pad.left_y) * step);
    view.zoom((trigger(pad.right_trigger) - trigger(pad.left_trigger)) * step * .014f);
}
} // namespace dkr::track_lab
