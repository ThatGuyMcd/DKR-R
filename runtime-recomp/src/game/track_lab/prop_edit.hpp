#pragma once
#include "project.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <utility>

namespace dkr::track_lab {
namespace prop_edit {
constexpr int vertex_limit = 200000, face_limit = 24576;
inline bool valid_mesh(const Mesh& mesh) {
    if (mesh.vertices.size() > vertex_limit || mesh.faces.empty() || mesh.faces.size() > face_limit)
        return false;
    for (auto& vertex : mesh.vertices) {
        auto v = vertex.pos;
        if (!std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.z) || !std::isfinite(vertex.u) ||
            !std::isfinite(vertex.v) || std::max({std::abs(v.x), std::abs(v.y), std::abs(v.z)}) > 32760)
            return false;
    }
    for (auto f : mesh.faces) {
        if (std::min({f.a, f.b, f.c}) < 0 || size_t(std::max({f.a, f.b, f.c})) >= mesh.vertices.size() || f.a == f.b ||
            f.a == f.c || f.b == f.c)
            return false;
    }
    return true;
}
inline Vec3 difference(Vec3 a, Vec3 b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
inline Vec3 normal(Vec3 a, Vec3 b, Vec3 c) {
    auto u = difference(b, a), v = difference(c, a);
    return {u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x};
}
inline Vertex centroid(Vertex a, Vertex b, Vertex c) {
    auto mean = [](float x, float y, float z) { return (x + y + z) / 3; };
    Vertex out{{mean(a.pos.x, b.pos.x, c.pos.x), mean(a.pos.y, b.pos.y, c.pos.y), mean(a.pos.z, b.pos.z, c.pos.z)},
               mean(a.u, b.u, c.u),
               mean(a.v, b.v, c.v),
               0};
    for (unsigned shift = 0; shift < 32; shift += 8) {
        auto channel = [&](Vertex v) { return (v.color >> shift) & 255u; };
        out.color |= ((channel(a) + channel(b) + channel(c) + 1) / 3) << shift;
    }
    return out;
}
// Keep each selected vertex shared across its cap. Opposite directed edges
// cancel inside a region, leaving only the outer boundaries and holes.
inline bool extrude_region(Mesh& mesh, const std::vector<int>& selected, float distance) {
    struct Edge {
        int from, to, face;
        bool paired{};
    };
    std::map<std::pair<int, int>, Edge> edges;
    std::map<int, Vec3> normals;
    for (int index : selected) {
        auto f = mesh.faces[index];
        auto n = normal(mesh.vertices[f.a].pos, mesh.vertices[f.b].pos, mesh.vertices[f.c].pos);
        int v[]{f.a, f.b, f.c};
        for (int i = 0; i < 3; ++i) {
            int a = v[i], b = v[(i + 1) % 3];
            auto& sum = normals[a];
            sum.x += n.x;
            sum.y += n.y;
            sum.z += n.z;
            auto [it, fresh] = edges.try_emplace(std::minmax(a, b), Edge{a, b, index});
            if (!fresh) {
                if (it->second.paired || it->second.from == a)
                    return false;
                it->second.paired = true;
            }
        }
    }
    auto walls = std::count_if(edges.begin(), edges.end(), [](const auto& e) { return !e.second.paired; });
    if (walls == 0 || mesh.faces.size() + 2 * walls > face_limit ||
        mesh.vertices.size() + normals.size() > vertex_limit)
        return false;
    std::map<int, int> cap;
    for (auto [id, n] : normals) {
        float length = std::hypot(n.x, n.y, n.z);
        if (length <= 1e-7f)
            return false;
        auto v = mesh.vertices[id];
        v.pos.x += distance * n.x / length;
        v.pos.y += distance * n.y / length;
        v.pos.z += distance * n.z / length;
        cap[id] = int(mesh.vertices.size());
        mesh.vertices.push_back(v);
    }
    for (int index : selected) {
        auto& f = mesh.faces[index];
        f.a = cap.at(f.a);
        f.b = cap.at(f.b);
        f.c = cap.at(f.c);
    }
    for (auto& entry : edges) {
        auto e = entry.second;
        if (e.paired)
            continue;
        auto f = mesh.faces[e.face];
        f.a = e.from;
        f.b = e.to;
        f.c = cap.at(e.to);
        mesh.faces.push_back(f);
        f.b = f.c;
        f.c = cap.at(e.from);
        mesh.faces.push_back(f);
    }
    return true;
}
inline void relax_region(Mesh& mesh, const std::vector<int>& selected, float weight) {
    std::map<int, std::set<int>> rings;
    for (int id : selected) {
        auto& f = mesh.faces[id];
        for (int i : {f.a, f.b, f.c})
            rings.try_emplace(i);
    }
    for (auto& f : mesh.faces) {
        for (int i : {f.a, f.b, f.c})
            if (auto it = rings.find(i); it != rings.end())
                for (int j : {f.a, f.b, f.c})
                    if (i != j)
                        it->second.insert(j);
    }
    // Evaluate the entire pass against the original coordinates.
    const auto before = mesh.vertices;
    for (auto& [i, ring] : rings) {
        Vec3 avg{};
        for (int j : ring) {
            auto v = before[j].pos;
            avg.x += v.x;
            avg.y += v.y;
            avg.z += v.z;
        }
        auto& v = mesh.vertices[i].pos;
        v.x = std::lerp(v.x, avg.x / ring.size(), weight);
        v.y = std::lerp(v.y, avg.y / ring.size(), weight);
        v.z = std::lerp(v.z, avg.z / ring.size(), weight);
    }
}
} // namespace prop_edit

// 0 region extrusion, 1 reverse winding, 2 delete, 3 triangle fan,
// 4 detach UV corners, 5 relax. Commit only a complete, bounded edit.
inline bool edit_faces(Mesh& mesh, const std::vector<int>& selected, int action, float amount) {
    using namespace prop_edit;
    if (action < 0 || action > 5 || !std::isfinite(amount) || selected.empty() || selected.size() > mesh.faces.size() ||
        !valid_mesh(mesh))
        return false;
    std::vector<bool> chosen(mesh.faces.size());
    for (int id : selected) {
        if (unsigned(id) >= mesh.faces.size() || chosen[id])
            return false;
        chosen[id] = true;
    }
    Mesh next = mesh;
    if (action == 0) {
        if (std::abs(amount) < .001f || !extrude_region(next, selected, amount))
            return false;
    } else if (action == 2) {
        next.faces.clear();
        for (size_t i = 0; i < chosen.size(); ++i)
            if (!chosen[i])
                next.faces.push_back(mesh.faces[i]);
    } else if (action == 5) {
        if (amount <= 0 || amount > 1)
            return false;
        relax_region(next, selected, amount);
    } else {
        if (action == 3 && (mesh.faces.size() + 2 * selected.size() > face_limit ||
                            mesh.vertices.size() + selected.size() > vertex_limit))
            return false;
        if (action == 4 && mesh.vertices.size() + 3 * selected.size() > vertex_limit)
            return false;
        for (int id : selected) {
            Face f = mesh.faces[id];
            if (action == 1)
                std::swap(next.faces[id].b, next.faces[id].c);
            else if (action == 3) {
                int at = int(next.vertices.size());
                next.vertices.push_back(centroid(mesh.vertices[f.a], mesh.vertices[f.b], mesh.vertices[f.c]));
                next.faces[id].c = at;
                auto triangle = f;
                triangle.a = f.b;
                triangle.b = f.c;
                triangle.c = at;
                next.faces.push_back(triangle);
                triangle.a = f.c;
                triangle.b = f.a;
                next.faces.push_back(triangle);
            } else {
                auto& face = next.faces[id];
                for (int* corner : {&face.a, &face.b, &face.c}) {
                    next.vertices.push_back(mesh.vertices[*corner]);
                    *corner = int(next.vertices.size()) - 1;
                }
            }
        }
    }
    if (!valid_mesh(next))
        return false;
    mesh = std::move(next);
    return true;
}
// Move coincident UV corners together. Validate the whole stroke before committing it.
inline bool sculpt_mesh(Mesh& mesh, int index, Vec3 hit, float radius, float distance) {
    if (unsigned(index) >= mesh.faces.size() || !std::isfinite(radius) || radius <= 0 || !std::isfinite(distance) ||
        !distance)
        return false;
    auto f = mesh.faces[index];
    auto n = prop_edit::normal(mesh.vertices.at(f.a).pos, mesh.vertices.at(f.b).pos, mesh.vertices.at(f.c).pos);
    float length = std::hypot(n.x, n.y, n.z);
    if (!std::isfinite(length) || length < 1e-6f)
        return false;
    std::vector<std::pair<size_t, Vec3>> changes;
    for (size_t i = 0; i < mesh.vertices.size(); ++i) {
        auto v = mesh.vertices[i].pos;
        float d = std::hypot(v.x - hit.x, v.y - hit.y, v.z - hit.z);
        if (!(d < radius))
            continue;
        float t = 1 - d / radius;
        float k = distance * t * t * (3 - 2 * t) / length;
        v = {v.x + k * n.x, v.y + k * n.y, v.z + k * n.z};
        if (!std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.z) ||
            std::max({std::abs(v.x), std::abs(v.y), std::abs(v.z)}) > 32760)
            return false;
        changes.emplace_back(i, v);
    }
    for (auto& [i, v] : changes)
        mesh.vertices[i].pos = v;
    return !changes.empty();
}
// Preserve UVs on their source corners. A reflection reverses winding.
inline bool mirror_mesh(Mesh& mesh, int axis, bool duplicate) {
    using namespace prop_edit;
    if (axis < 0 || axis > 2 || !valid_mesh(mesh) ||
        (duplicate && (mesh.vertices.size() * 2 > vertex_limit || mesh.faces.size() * 2 > face_limit)))
        return false;
    Mesh next = duplicate ? mesh : Mesh{};
    int base = int(next.vertices.size());
    for (auto v : mesh.vertices) {
        auto& value = axis == 0 ? v.pos.x : axis == 1 ? v.pos.y : v.pos.z;
        value = -value;
        next.vertices.push_back(v);
    }
    for (auto f : mesh.faces) {
        std::swap(f.b, f.c);
        f.a += base;
        f.b += base;
        f.c += base;
        next.faces.push_back(f);
    }
    mesh = std::move(next);
    return true;
}
} // namespace dkr::track_lab
