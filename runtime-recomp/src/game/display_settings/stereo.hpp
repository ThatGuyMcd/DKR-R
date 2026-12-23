#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace dkr::display {
enum class StereoMode { Off, SideBySide, RedCyan };
struct Stereo {
    StereoMode mode = StereoMode::Off;
    int separation = 4;   // Full distance between eye centres in world units.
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
    return {{{offset * (cr * cy + sp * sr * sy), -offset * sr * std::cos(pitch),
              offset * (sp * sr * cy - cr * sy)}}, offset / settings.convergence};
}
} // namespace dkr::display
