#pragma once

#include "project.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>

namespace dkr::track_lab {
// Conservative plan-view exclusion. Include the closing segment, even for
// imported courses whose editable route and sampled road differ.
inline bool prop_clear(const Project& p, Vec3 pos, float radius) {
    if (!std::isfinite(radius) || radius < 0 || !std::isfinite(pos.x) || !std::isfinite(pos.y) || !std::isfinite(pos.z))
        return false;
    for (const auto& object : p.objects) {
        if ((object.type == "start" || object.type == "node" || object.type == "checkpoint") &&
            std::hypot(pos.x - object.pos.x, pos.z - object.pos.z) <= radius + 128.f)
            return false;
    }
    const auto& path = p.samples.empty() ? p.route : p.samples;
    for (std::size_t i = 0; i < path.size(); ++i) {
        const auto& a = path[i];
        const auto& b = path[(i + 1) % path.size()];
        const float dx = b.pos.x - a.pos.x, dz = b.pos.z - a.pos.z;
        const float length2 = dx * dx + dz * dz;
        const float x = pos.x - a.pos.x, z = pos.z - a.pos.z;
        const float t = length2 > 0 ? std::clamp((x * dx + z * dz) / length2, 0.f, 1.f) : 0.f;
        if (std::hypot(x - t * dx, z - t * dz) <= radius + .5f * std::lerp(a.width, b.width, t))
            return false;
    }
    return true;
}

// Generate a preview without touching the project. Positive verge follows the
// workshop's right vector. Scatter varies the outward offset and heading.
inline std::vector<PropInstance> prop_row(const Project& p, const PropInstance& prototype, float spacing, float verge,
                                          float scatter = 0, std::uint32_t seed = 1, float clearance = 64) {
    const auto& path = p.samples.empty() ? p.route : p.samples;
    if (path.size() < 2 || !std::isfinite(spacing) || spacing <= 0 || !std::isfinite(verge) ||
        !std::isfinite(scatter) || scatter < 0)
        return {};
    std::vector<PropInstance> row;
    std::mt19937 rng(seed);
    auto random_fraction = [&] { return float(rng() >> 8) / 16777216.f; };
    // Carry the distance to the next copy across sample boundaries. Limit
    // candidate work even when every position is excluded on a tight bend.
    double next = 0;
    int candidates = 0;
    for (std::size_t i = 0; i < path.size(); ++i) {
        const auto& a = path[i];
        const auto& b = path[(i + 1) % path.size()];
        const float dx = b.pos.x - a.pos.x, dz = b.pos.z - a.pos.z;
        const float length = std::hypot(dx, dz);
        if (length <= 0 || !std::isfinite(length))
            continue;
        for (; next < length; next += spacing) {
            if (++candidates > 1024)
                return row;
            const float t = float(next / length);
            const float offset = std::copysign(
                .5f * std::lerp(a.width, b.width, t) + std::abs(verge) + scatter * random_fraction(), verge);
            PropInstance copy = prototype;
            copy.pos = {std::lerp(a.pos.x, b.pos.x, t) - dz / length * offset, std::lerp(a.pos.y, b.pos.y, t),
                        std::lerp(a.pos.z, b.pos.z, t) + dx / length * offset};
            copy.rotation.y += std::atan2(dx, dz) * 180.f / std::numbers::pi_v<float>;
            if (scatter > 0)
                copy.rotation.y += random_fraction() * 360.f;
            if (prop_clear(p, copy.pos, clearance))
                row.push_back(copy);
        }
        next -= length;
    }
    return row;
}
} // namespace dkr::track_lab
