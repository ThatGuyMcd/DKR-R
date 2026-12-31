#pragma once
#include "project.hpp"
#include <algorithm>
#include <cmath>

namespace dkr::track_lab {
// Slot zero is both a real course texture and the old coloured-prop default.
// Only an explicit selection of tile zero needs this editor-only bit. Leave
// inherited sidedness, imported triangle flags and collision surfaces intact.
constexpr unsigned explicitPropTile = 0x100000u;
constexpr unsigned untexturedProp = 0x200000u;
static_assert((explicitPropTile & (0xffffu | 0x10000u | originalTriangle | sideMask | 0xff000000u)) == 0);

inline bool assign_tile(Mesh& mesh, const std::vector<int>& faceIDs, int tile) {
    // Check the whole selection first so a stale face cannot cause a partial edit.
    if (tile < 0 || tile >= 512 ||
        std::any_of(faceIDs.begin(), faceIDs.end(), [&](int id) { return unsigned(id) >= mesh.faces.size(); }))
        return false;
    bool changed = false;
    for (int id : faceIDs) {
        auto& face = mesh.faces[id];
        const unsigned flags = (face.renderFlags & ~(explicitPropTile | untexturedProp | localPropTexture)) |
                               (tile == 0 ? explicitPropTile : 0u);
        changed |= face.material != tile || face.renderFlags != flags;
        face.material = tile;
        face.renderFlags = flags;
    }
    return changed;
}

inline void paint_vertices(Mesh& mesh, Vec3 position, float radius, float strength, std::uint32_t rgba) {
    if (!std::isfinite(radius) || !std::isfinite(strength) || radius <= 0 || strength <= 0)
        return;
    strength = std::min(1.f, strength);
    for (auto& vertex : mesh.vertices) {
        const auto v = vertex.pos;
        const float distance = std::hypot(v.x - position.x, v.y - position.y, v.z - position.z);
        if (!(distance < radius))
            continue;
        const float t = 1.f - distance / radius;
        const float weight = strength * t * t * (3.f - 2.f * t);
        // Interpolate all four channels, allowing the artist to paint alpha down as well as up.
        std::uint32_t color = 0;
        for (unsigned shift = 0; shift < 32; shift += 8) {
            const int from = (vertex.color >> shift) & 255, to = (rgba >> shift) & 255;
            color |= static_cast<std::uint32_t>(std::lround(from + (to - from) * weight)) << shift;
        }
        vertex.color = color;
    }
}
} // namespace dkr::track_lab
