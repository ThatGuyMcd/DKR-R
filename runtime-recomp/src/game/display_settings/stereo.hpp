#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace dkr::display {
enum class StereoMode { Off, SideBySide, RedCyan };
// The original camera follows the car through the loop while the game
// temporarily replaces its vehicle ID. Exclude finish cameras and other vehicles.
constexpr bool native_car_loop(unsigned camera, unsigned vehicle, unsigned previous) {
    constexpr unsigned loop_camera = 6, loop_vehicle = 4, car = 0;
    return camera == loop_camera && vehicle == loop_vehicle && previous == car;
}
struct Stereo {
    StereoMode mode = StereoMode::Off;
    int separation = 4; // Full distance between eye centres in world units.
    int convergence = 384;
    bool operator==(const Stereo&) const = default;
};
constexpr Stereo bounded(Stereo s) {
    if (unsigned(s.mode) > unsigned(StereoMode::RedCyan))
        s.mode = StereoMode::Off;
    s.separation = std::clamp(s.separation, 0, 12);
    s.convergence = std::clamp(s.convergence, 128, 2048);
    return s;
}
struct Eye {
    std::array<float, 3> translation{};
    float slope = 0;
};
// First row of DKR's inverse view matrix. The SDK yaw is pi minus
// the native camera yaw. Native pitch and roll invert for that matrix.
inline Eye eye(Stereo settings, bool right, float yaw, float pitch, float roll) {
    const float offset = (right ? .5F : -.5F) * settings.separation;
    const float sy = std::sin(yaw), cy = std::cos(yaw), sp = std::sin(pitch);
    const float sr = std::sin(roll), cr = std::cos(roll);
    return {{{offset * (cr * cy + sp * sr * sy), -offset * sr * std::cos(pitch), offset * (sp * sr * cy - cr * sy)}},
            offset / settings.convergence};
}
} // namespace dkr::display
