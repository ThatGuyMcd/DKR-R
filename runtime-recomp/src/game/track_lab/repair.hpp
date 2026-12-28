#pragma once

#include "project.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <numbers>
#include <set>
#include <tuple>
#include <unordered_map>
#include <vector>

namespace dkr::track_lab {

struct GeometryRepair {
    int collapsed{}, duplicates{}, flippedPairs{};
};

namespace repair_detail {
// In game space these are signed 16-bit integers. Differences, cross products
// and the scalar triple product all fit exactly in a double's significand.
struct Point3 {
    double x{}, y{}, z{};
    Point3 operator-(Point3 b) const {
        return {x - b.x, y - b.y, z - b.z};
    }
    bool operator==(const Point3&) const = default;
};
inline Point3 raw(const Vertex& v) {
    return {v.pos.x, v.pos.y, v.pos.z};
}
inline Point3 game(Point3 a) {
    return {std::round(a.x), std::round(a.y), std::round(a.z)};
}
inline Point3 normal(Point3 a, Point3 b, Point3 c) {
    auto u = b - a, v = c - a;
    return {u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x};
}
inline double dot(Point3 a, Point3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
inline double squared(Point3 a) {
    return dot(a, a);
}
inline double quality(Point3 a, Point3 b, Point3 c) {
    // Sine squared of the smallest angle, measured as in inspect().
    double x = squared(a - b), y = squared(b - c), z = squared(c - a);
    double denominator = std::max({x * y, y * z, x * z});
    return denominator > 0 ? squared(normal(a, b, c)) / denominator : 0.;
}
inline std::array<int, 3> ids(Face f) {
    return {f.a, f.b, f.c};
}
using Points = std::array<Point3, 4>;
using Vertices = std::array<const Vertex*, 4>;

inline bool affine(const Points& p, const Vertices& v, bool rounded, int width, int height) {
    const auto& [a, b, c, d] = p;
    auto n = normal(a, b, c);
    if (dot(n, d - a) != 0)
        return false;
    // Drop the dominant axis and compare oriented projected areas. The new
    // diagonal lies strictly inside iff both new triangles are positive and
    // the two old triangles were on opposite sides of their common edge.
    int axis = std::abs(n.x) > std::abs(n.y) ? 0 : 1;
    if (std::abs(n.z) > std::max(std::abs(n.x), std::abs(n.y)))
        axis = 2;
    auto area = [&](Point3 x, Point3 y, Point3 z) {
        auto value = normal(x, y, z);
        return axis == 0 ? value.x : axis == 1 ? value.y : value.z;
    };
    const double s = area(a, b, c), wa = area(d, b, c), wb = area(a, d, c), wc = area(a, b, d);
    if (!(s * wa > 0 && s * wb > 0 && s * wc < 0))
        return false;

    // Coplanar positions alone are insufficient. Non-affine UVs or vertex
    // tints would move the crease in a texture or lighting gradient.
    auto same = [&](double x, double y, double z, double w) { return wa * (x - w) + wb * (y - w) + wc * (z - w) == 0; };
    for (int bit = 0; bit < 32; bit += 8) {
        auto channel = [&](int i) { return (v[i]->color >> bit) & 255u; };
        if (!same(channel(0), channel(1), channel(2), channel(3)))
            return false;
    }
    for (int component = 0; component < 2; ++component) {
        auto get = [&](int i) -> double { return component ? v[i]->v : v[i]->u; };
        std::array<double, 4> u{get(0), get(1), get(2), get(3)};
        if (!same(u[0], u[1], u[2], u[3]))
            return false;
        if (!rounded)
            continue;
        // Match the signed fixed-point coordinate range and whole-repeat
        // recentering in export.cpp. A painted tile can revert to 32x32.
        for (int size : {32, component ? height : width}) {
            double scale = 32. * size;
            auto packed = [&](int i) { return std::round(u[i] * scale); };
            if (!same(packed(0), packed(1), packed(2), packed(3)))
                return false;
            for (int i = 0; i < 4; ++i) {
                // Both old and both new triangles must round to identical
                // texels, even in the half-unit case at a wrap boundary.
                int j = (i + 1) % 4, k = (i + 2) % 4;
                double lo = std::min({u[i], u[j], u[k]}), hi = std::max({u[i], u[j], u[k]});
                double shift = lo * scale >= -32768 && hi * scale <= 32767 ? 0 : std::round((lo + hi) * .5);
                if ((lo - shift) * scale < -32768 || (hi - shift) * scale > 32767)
                    return false;
                for (int id : {i, j, k})
                    if (std::round((u[id] - shift) * scale) + shift * scale != packed(id))
                        return false;
            }
            if (size == (component ? height : width))
                break;
        }
    }
    return true;
}

inline double before(const Points& p) {
    return std::min(quality(p[0], p[1], p[2]), quality(p[1], p[0], p[3]));
}
inline double after(const Points& p) {
    return std::min(quality(p[2], p[0], p[3]), quality(p[3], p[1], p[2]));
}

inline double candidate(const Project& p, int a, int b, int c, int d, int material) {
    auto& v = p.mesh.vertices;
    Vertices vertices{&v[a], &v[b], &v[c], &v[d]};
    Points original{raw(v[a]), raw(v[b]), raw(v[c]), raw(v[d])};
    Points rounded{game(original[0]), game(original[1]), game(original[2]), game(original[3])};
    double qualityAfter = after(rounded);
    // Clear the warning threshold with a margin for float arithmetic. Never
    // trade a thin triangle for a different thin triangle elsewhere.
    const double minimum = std::sin(std::numbers::pi / 36) + .00001;
    if (qualityAfter < minimum * minimum || qualityAfter <= before(rounded))
        return 0;
    if (original != rounded) {
        // For fractional coordinates be conservative about proof of
        // coplanarity. A constant axis is exact even for a sub-unit deck.
        const auto& [x, y, z, w] = original;
        if (!((x.x == y.x && x.x == z.x && x.x == w.x) || (x.y == y.y && x.y == z.y && x.y == w.y) ||
              (x.z == y.z && x.z == z.z && x.z == w.z)))
            return 0;
        if (after(original) <= before(original) || !affine(original, vertices, false, 32, 32))
            return 0;
        if (dot(normal(x, y, z), normal(rounded[0], rounded[1], rounded[2])) <= 0)
            return 0;
    }
    int width = 32, height = 32;
    if (unsigned(material) < p.tiles.size()) {
        const auto& source = p.tiles[material].sourceTexture;
        if (source.size() >= 32) {
            width = source[0];
            height = source[1];
        }
    }
    return affine(rounded, vertices, true, width, height) ? qualityAfter : 0;
}

// Count incidence in rounded 3D space, even across independent UV seams.
// A flip itself requires shared vertex IDs and opposite edge winding.
struct EdgeUse {
    int first{-1}, second{-1}, count{};
    void add(int i) {
        if (count == 0)
            first = i;
        if (count == 1)
            second = i;
        ++count;
    }
};
inline std::uint64_t edge(int a, int b) {
    return (std::uint64_t(std::min(a, b)) << 32) | std::uint32_t(std::max(a, b));
}
} // namespace repair_detail

// No moved vertices, regenerated routes or source writes. The editor owns
// the undo snapshot, manual-mesh switch and remapping of the UI selection.
inline GeometryRepair repair_geometry(Project& p) {
    using namespace repair_detail;
    auto& m = p.mesh;
    if (m.faces.empty() || m.vertices.empty() || m.faces.size() > 100000 || m.vertices.size() > 200000)
        return {};
    for (auto& v : m.vertices)
        if (!(std::abs(v.pos.x) <= 32767 && std::abs(v.pos.y) <= 32767 && std::abs(v.pos.z) <= 32767 &&
              std::abs(v.u) < 1e6f && std::abs(v.v) < 1e6f))
            return {};
    GeometryRepair report;
    std::vector<Face> kept;
    kept.reserve(m.faces.size());
    std::vector<int> thin;
    auto sine = std::sin(std::numbers::pi / 36);
    bool hasRoad = false;
    {
        // Canonicalize exact per-corner data for duplicate detection only.
        // A cyclic permutation is redundant. The reverse winding is not.
        using Value = std::tuple<float, float, float, float, float, std::uint32_t>;
        std::map<Value, int> values;
        std::vector<int> labels(m.vertices.size(), -1);
        std::set<std::tuple<int, int, int, int, int, unsigned>> seen;
        for (auto f : m.faces) {
            for (int i : ids(f))
                if (unsigned(i) >= m.vertices.size())
                    return {};
            if (f.surface == 255) {
                kept.push_back(f);
                continue;
            }
            auto a = raw(m.vertices[f.a]), b = raw(m.vertices[f.b]), c = raw(m.vertices[f.c]);
            double q = quality(game(a), game(b), game(c));
            if (q == 0) {
                if (normal(a, b, c) == Point3{}) {
                    ++report.collapsed;
                    continue;
                }
                // A valid authored triangle may disappear only on rounding.
                // Preserve its detail for the creator to decide how to fix.
            } else if (f.surface >= 0 && f.surface <= 18 && f.surface != 17)
                hasRoad = true;
            auto key = ids(f);
            for (int& i : key) {
                if (labels[i] < 0) {
                    const auto& v = m.vertices[i];
                    labels[i] =
                        values.try_emplace(Value{v.pos.x, v.pos.y, v.pos.z, v.u, v.v, v.color}, i).first->second;
                }
                i = labels[i];
            }
            std::rotate(key.begin(), std::min_element(key.begin(), key.end()), key.end());
            if (!seen.emplace(key[0], key[1], key[2], f.material, f.surface, f.renderFlags).second) {
                ++report.duplicates;
                continue;
            }
            if (q > 0 && q < sine * sine)
                thin.push_back(int(kept.size()));
            kept.push_back(f);
        }
    }
    if (!hasRoad)
        return {};
    if (!thin.empty()) {
        std::vector<int> point(m.vertices.size());
        {
            std::map<std::array<int, 3>, int> labels;
            for (int i = 0; i < int(m.vertices.size()); ++i) {
                auto a = game(raw(m.vertices[i]));
                point[i] = labels.try_emplace(std::array<int, 3>{int(a.x), int(a.y), int(a.z)}, i).first->second;
            }
        }
        auto edgeOf = [&](int a, int b) { return edge(point[a], point[b]); };
        std::unordered_map<std::uint64_t, EdgeUse> edges;
        edges.reserve(kept.size() * 2);
        for (int i = 0; i < int(kept.size()); ++i) {
            auto tri = ids(kept[i]);
            for (int j = 0; j < 3; ++j)
                edges[edgeOf(tri[j], tri[(j + 1) % 3])].add(i);
        }
        // Disjoint pairs give deterministic results without rebuilding the
        // adjacency table after each flip. Reserve each new diagonal too.
        std::vector<bool> changed(kept.size());
        for (int i : thin) {
            if (changed[i])
                continue;
            auto f = kept[i];
            int partner = -1;
            double best = 0;
            Face left{}, right{};
            auto t = ids(f);
            for (int j = 0; j < 3; ++j) {
                int a = t[j], b = t[(j + 1) % 3], c = t[(j + 2) % 3];
                const auto& shared = edges.at(edgeOf(a, b));
                if (shared.count != 2)
                    continue;
                int k = shared.first == i ? shared.second : shared.first;
                if (k == i || changed[k])
                    continue;
                auto g = kept[k];
                if (f.material != g.material || f.surface != g.surface || f.renderFlags != g.renderFlags)
                    continue;
                auto other = ids(g);
                for (int h = 0; h < 3; ++h)
                    if (other[h] == b && other[(h + 1) % 3] == a) {
                        int d = other[(h + 2) % 3];
                        if (edges.contains(edgeOf(c, d)))
                            continue;
                        double score = candidate(p, a, b, c, d, f.material);
                        if (score <= best)
                            continue;
                        partner = k;
                        best = score;
                        left = {c, a, d, f.material, f.surface, f.renderFlags};
                        right = {d, b, c, f.material, f.surface, f.renderFlags};
                    }
            }
            if (partner < 0)
                continue;
            edges.try_emplace(edgeOf(left.a, left.c));
            kept[i] = left;
            kept[partner] = right;
            changed[i] = changed[partner] = true;
            ++report.flippedPairs;
        }
    }
    if (report.collapsed || report.duplicates || report.flippedPairs)
        m.faces = std::move(kept);
    return report;
}
} // namespace dkr::track_lab
