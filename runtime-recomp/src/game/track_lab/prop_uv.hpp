#pragma once
#include "prop_edit.hpp"
#include <array>
#include <numbers>
#include <tuple>

namespace dkr::track_lab {
// Repeat is a tile count. Angular mappings use the entire model's axis even
// when the user selects one side of it. Planar and box fit the selection.
inline bool model_unwrap(Mesh& mesh, const std::vector<int>& faces, int mode, float repeat) {
    if (!prop_edit::valid_mesh(mesh) || mode < 0 || mode > 3 || !(repeat >= .01f && repeat <= 1024))
        return false;
    std::vector<bool> selected(mesh.faces.size(), faces.empty()), reserved(mesh.vertices.size());
    for (int i : faces) {
        if (unsigned(i) >= mesh.faces.size())
            return false;
        selected[i] = true;
    }
    using Coords = std::array<float, 3>;
    auto xyz = [](Vec3 pos) { return Coords{pos.x, pos.y, pos.z}; };
    Coords lo{32760, 32760, 32760}, hi{-32760, -32760, -32760}, areas{};
    auto dominant = [](Coords n) { return int(std::max_element(n.begin(), n.end()) - n.begin()); };
    auto normal = [&](Face f) {
        auto n = prop_edit::normal(mesh.vertices[f.a].pos, mesh.vertices[f.b].pos, mesh.vertices[f.c].pos);
        return Coords{std::abs(n.x), std::abs(n.y), std::abs(n.z)};
    };
    bool angular = mode == 1 || mode == 2;
    for (size_t i = 0; i < mesh.faces.size(); ++i) {
        auto f = mesh.faces[i];
        for (int id : {f.a, f.b, f.c}) {
            if (!selected[i]) {
                reserved[id] = true;
                if (!angular)
                    continue;
            }
            auto p = xyz(mesh.vertices[id].pos);
            for (int axis = 0; axis < 3; ++axis) {
                lo[axis] = std::min(lo[axis], p[axis]);
                hi[axis] = std::max(hi[axis], p[axis]);
            }
        }
        if (selected[i]) {
            auto n = normal(f);
            if (!n[dominant(n)])
                return false;
            for (int axis = 0; axis < 3; ++axis)
                areas[axis] += n[axis];
        }
    }
    Mesh out = mesh;
    // Use the original index once when no unselected face needs it. Clones
    // retain vertex paint and can be shared by neighbours on the same chart.
    std::map<std::tuple<int, float, float>, int> copies;
    for (size_t i = 0; i < mesh.faces.size(); ++i) {
        if (!selected[i])
            continue;
        auto& f = out.faces[i];
        int* corners[]{&f.a, &f.b, &f.c};
        Coords u{}, v{};
        auto n = normal(f);
        int axis = mode == 3 ? dominant(areas) : dominant(n);
        bool cap = mode == 1 && n[0] == 0 && n[2] == 0;
        int pole = -1;
        for (int k = 0; k < 3; ++k) {
            auto p = xyz(mesh.vertices[*corners[k]].pos);
            auto fit = [&](int a) { return hi[a] == lo[a] ? .5f : (p[a] - lo[a]) / (hi[a] - lo[a]); };
            if (!angular || cap) {
                u[k] = fit(axis == 0 ? 2 : 0);
                v[k] = 1 - fit(axis == 1 ? 2 : 1);
            } else {
                constexpr float pi = std::numbers::pi_v<float>;
                float x = p[0] - (lo[0] + hi[0]) * .5f, z = p[2] - (lo[2] + hi[2]) * .5f;
                float y = p[1] - (lo[1] + hi[1]) * .5f;
                float r = std::hypot(x, z);
                if (r <= 1e-6f * std::max(hi[0] - lo[0], hi[2] - lo[2]))
                    pole = k;
                u[k] = .5f + std::atan2(z, x) / (2 * pi);
                v[k] = mode == 1 ? 1 - fit(1) : .5f - std::atan2(y, r) / pi;
            }
        }
        if (angular && !cap) {
            // Unwrap relative to the first non-pole corner, then choose the
            // pole longitude halfway between the two incident meridians.
            float origin = u[pole == 0 ? 1 : 0];
            for (float& a : u)
                a -= std::round(a - origin);
            if (pole >= 0)
                u[pole] = .5f * (u[(pole + 1) % 3] + u[(pole + 2) % 3]);
            if (*std::min_element(u.begin(), u.end()) < 0)
                for (float& a : u)
                    ++a;
        }
        for (int k = 0; k < 3; ++k) {
            auto& id = *corners[k];
            auto vertex = mesh.vertices[id];
            vertex.u = u[k] * repeat;
            vertex.v = v[k] * repeat;
            if (!std::isfinite(vertex.u) || !std::isfinite(vertex.v))
                return false;
            auto [it, fresh] = copies.try_emplace(std::tuple{id, vertex.u, vertex.v}, id);
            if (fresh) {
                if (reserved[id]) {
                    if (out.vertices.size() >= prop_edit::vertex_limit)
                        return false;
                    it->second = int(out.vertices.size());
                    out.vertices.push_back(vertex);
                } else {
                    reserved[id] = true;
                    out.vertices[id] = vertex;
                }
            }
            id = it->second;
        }
    }
    mesh = std::move(out);
    return true;
}
} // namespace dkr::track_lab
