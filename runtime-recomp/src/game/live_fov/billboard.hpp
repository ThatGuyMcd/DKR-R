#pragma once
#include "../camera_clearance_policy.hpp"
#include <numbers>

namespace dkr::runtime::presentation {
// DKR projects the anchor through the view-projection matrix, but supplies
// the sprite offsets as a separate affine matrix in clip space. Match the
// lens change of the world, relative to *this level's* authored lens.
inline float billboard_scale(WorldProjection p) {
    if (!(p.authored_fov >= 1 && p.authored_fov < 120 && p.effective_fov >= 1 && p.effective_fov < 120) ||
        p.viewport_layout > 3 || p.authored_fov == p.effective_fov)
        return 1.F;
    constexpr double half_degree = std::numbers::pi / 360;
    return float(std::tan(p.authored_fov * half_degree) / std::tan(p.effective_fov * half_degree));
}

template <class Matrix> bool perspective_anchor(const Matrix& m) {
    return float(m[0][3]) != 0 || float(m[1][3]) != 0 || float(m[2][3]) != 0;
}

// Always operate on a local copy. Changing the anchor, depth, W or the
// source matrix here breaks multi-tile sprites and subsequent draws.
template <class Matrix> void project_billboard(Matrix& m, float factor) {
    if (factor == 1.F || perspective_anchor(m))
        return;
    for (unsigned row = 0; row < 3; ++row)
        for (unsigned col = 0; col < 2; ++col)
            m[row][col] = float(m[row][col]) * factor;
}
} // namespace dkr::runtime::presentation
