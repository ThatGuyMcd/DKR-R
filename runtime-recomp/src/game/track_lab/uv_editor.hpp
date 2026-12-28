#pragma once

#include "workshop.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <numbers>
#include <numeric>
#include <set>
#include <tuple>
#include <utility>

#ifndef DKR_TRACK_LAB_HEADLESS
#include "imgui/imgui.h"
#include "imgui/imgui_internal.h"
#include <SDL_render.h>
#endif

namespace dkr::track_lab {
namespace uv {
struct Coord {
    float u{}, v{};
    Coord operator+(Coord b) const {
        return {u + b.u, v + b.v};
    }
    Coord operator-(Coord b) const {
        return {u - b.u, v - b.v};
    }
    Coord operator*(float k) const {
        return {u * k, v * k};
    }
    bool operator==(const Coord&) const = default;
};
inline float area(Coord a, Coord b) {
    return a.u * b.v - a.v * b.u;
}
inline float norm(Coord a) {
    return std::sqrt(a.u * a.u + a.v * a.v);
}
struct Bounds {
    Coord lo{1e6f, 1e6f}, hi{-1e6f, -1e6f};
    void include(Coord a) {
        lo = {std::min(a.u, lo.u), std::min(a.v, lo.v)};
        hi = {std::max(a.u, hi.u), std::max(a.v, hi.v)};
    }
    Coord span() const {
        return hi - lo;
    }
    Coord centre() const {
        return (hi + lo) * .5f;
    }
    bool empty() const {
        return lo.u > hi.u;
    }
};
inline int& index(Face& f, int j) {
    return j == 0 ? f.a : j == 1 ? f.b : f.c;
}
inline int index(const Face& f, int j) {
    return j == 0 ? f.a : j == 1 ? f.b : f.c;
}
inline Coord get(const Vertex& v) {
    return {v.u, v.v};
}
inline Coord get(const Mesh& m, int i, int k) {
    return get(m.vertices[index(m.faces[i], k)]);
}
inline bool valid(const Mesh& m, int f) {
    if (unsigned(f) >= m.faces.size())
        return false;
    for (int k = 0; k < 3; ++k)
        if (unsigned(index(m.faces[f], k)) >= m.vertices.size())
            return false;
    return true;
}
inline int corner(const Face& f, int vertex) {
    return f.c == vertex ? 2 : f.b == vertex ? 1 : 0;
}
using Mask = std::vector<std::uint8_t>; // Three corner bits per face. Independent of vertex renumbering.
enum class Pick { Corner, Face, Island, Vertex };
enum class Tool { Move, Position, Scale, Turn, Snap, Fit, Stretch, Planar, Box, Road, Unwrap, Pack, Split, Weld, Tile };
struct Command {
    Tool tool{};
    Coord value{};                // distance, target position or scale factors
    float amount{1};              // degrees, snapping step or game units per repeat
    int axis{1}, tile{}, pivot{}; // centre, current corner, tile centre
};
struct Link {
    int other{}, a{}, b{};
};
using Adjacency = std::vector<std::vector<Link>>;
inline Adjacency graph(const Mesh& m, const Mask* selected = nullptr) {
    Adjacency out(m.faces.size());
    std::map<std::tuple<int, int, int>, int> edges;
    for (int i = 0; i < int(m.faces.size()); ++i) {
        if ((selected && (*selected)[i] != 7) || !valid(m, i))
            continue;
        auto f = m.faces[i];
        for (int j = 0; j < 3; ++j) {
            int a = index(f, j), b = index(f, (j + 1) % 3);
            if (a == b)
                continue;
            auto [it, first] = edges.emplace(std::tuple{std::min(a, b), std::max(a, b), f.material}, i);
            if (!first && it->second != i) {
                out[i].push_back({it->second, a, b});
                out[it->second].push_back({i, a, b});
            }
        }
    }
    return out;
}
using Triangles = std::vector<std::array<Coord, 3>>;
inline std::vector<std::vector<int>> charts(const Mesh& m, const Mask& selected, bool unfold, Triangles& target) {
    // Unfold a shared edge by intersecting two circles with radii equal to
    // the remaining edge lengths. Sharp folds start a fresh chart. Packing
    // then gives the charts disjoint spaces, including the six sides of a box.
    auto links = graph(m, &selected);
    std::vector<std::vector<int>> result;
    Mask seen(m.faces.size());
    auto pos = [&](int i) { return m.vertices[i].pos; };
    auto normal = [&](Face f) { return unit(cross(sub(pos(f.b), pos(f.a)), sub(pos(f.c), pos(f.a)))); };
    auto third = [&](int a, int b, int c, Coord x, Coord y, float sign) {
        auto edge = sub(pos(b), pos(a)), arm = sub(pos(c), pos(a));
        float d = std::max(.00001f, length(edge));
        Coord right = (y - x) * (1.f / std::max(.00001f, norm(y - x)));
        float h = length(cross(edge, arm)) / d;
        float t = (edge.x * arm.x + edge.y * arm.y + edge.z * arm.z) / d;
        return x + right * t + Coord{-right.v, right.u} * (sign * h);
    };
    for (int seed = 0; seed < int(m.faces.size()); ++seed)
        if (selected[seed] == 7 && !seen[seed]) {
            std::vector<int> q{seed};
            seen[seed] = 1;
            if (unfold) {
                auto f = m.faces[seed];
                Coord end{length(sub(pos(f.b), pos(f.a))), 0};
                target[seed] = {Coord{}, end, third(f.a, f.b, f.c, {}, end, 1)};
            }
            for (size_t i = 0; i < q.size(); ++i) {
                int here = q[i];
                for (auto [next, a, b] : links[here]) {
                    if (seen[next])
                        continue;
                    if (unfold) {
                        auto old = m.faces[here], f = m.faces[next];
                        Vec3 n = normal(old), v = normal(f);
                        if (n.x * v.x + n.y * v.y + n.z * v.z < .43f)
                            continue;
                        int l = corner(old, a), r = corner(old, b), u = corner(f, a), w = corner(f, b);
                        auto x = target[here][l], y = target[here][r];
                        target[next][u] = x;
                        target[next][w] = y;
                        target[next][3 - u - w] = third(a, b, index(f, 3 - u - w), x, y,
                                                        area(y - x, target[here][3 - l - r] - x) > 0 ? -1.f : 1.f);
                    }
                    seen[next] = 1;
                    q.push_back(next);
                }
            }
            result.push_back(std::move(q));
        }
    return result;
}
inline void pack(const std::vector<std::vector<int>>& groups, Triangles& uv) {
    // Shelf packing at a common texel density. Leave a small gutter between
    // islands and the outer border. Search for the largest scale that fits.
    struct Box {
        int id;
        Bounds b;
        Coord offset;
    };
    std::vector<Box> boxes;
    for (int i = 0; i < int(groups.size()); ++i) {
        Bounds b;
        for (int f : groups[i])
            for (auto x : uv[f])
                b.include(x);
        boxes.push_back({i, b, {}});
    }
    if (boxes.empty())
        return;
    std::stable_sort(boxes.begin(), boxes.end(), [](auto& a, auto& b) { return a.b.span().v > b.b.span().v; });
    float extent = .00001f;
    for (auto& box : boxes)
        extent = std::max({extent, box.b.span().u, box.b.span().v});
    float gap = std::min(.018f, .18f / std::ceil(std::sqrt(float(boxes.size()))));
    auto layout = [&](float k) {
        float x = gap, y = gap, h = 0.f;
        for (auto& box : boxes) {
            auto size = box.b.span() * k;
            if (x + size.u > 1 - gap) {
                x = gap;
                y += h + gap;
                h = 0;
            }
            if (x + size.u > 1 - gap || y + size.v > 1 - gap)
                return false;
            box.offset = {x, y};
            x += size.u + gap;
            h = std::max(h, size.v);
        }
        return true;
    };
    float lo = 0, hi = 1.f / extent;
    for (int i = 0; i < 25; ++i) {
        float mid = (lo + hi) / 2;
        if (layout(mid))
            lo = mid;
        else
            hi = mid;
    }
    layout(lo);
    for (auto& box : boxes)
        for (int f : groups[box.id])
            for (auto& x : uv[f])
                x = box.offset + (x - box.b.lo) * lo;
}
struct Road {
    struct Run {
        Vec3 a, dir, side;
        float len, at;
    };
    std::vector<Run> segments;
    float distance{};
    explicit Road(const std::vector<Point>& path) {
        // Transport across the banking and through vertical stretches, where
        // crossing the direction with global up alone has no usable result.
        Vec3 right{};
        for (size_t i = 0; i < path.size(); ++i) {
            auto& point = path[i];
            auto a = point.pos, d = sub(path[(i + 1) % path.size()].pos, a);
            float len = length(d);
            if (len < .001f)
                continue;
            auto dir = unit(d);
            right = cross(dir, cross(right, dir));
            if (length(right) < .05f)
                right = cross(dir, {0, 1, 0});
            if (length(right) < .05f)
                right = cross(dir, {0, 0, 1});
            right = unit(right);
            float angle = point.bank * std::numbers::pi_v<float> / 180;
            auto side = add(scale(right, std::cos(angle)), scale(cross(dir, right), std::sin(angle)));
            segments.push_back({a, dir, side, len, distance});
            distance += len;
        }
    }
    Coord map(Vec3 p) const {
        Coord result{};
        float best = 1e30f;
        for (auto& s : segments) {
            auto v = sub(p, s.a);
            float t = std::clamp(v.x * s.dir.x + v.y * s.dir.y + v.z * s.dir.z, 0.f, s.len);
            auto r = sub(v, scale(s.dir, t));
            float k = r.x * r.x + r.y * r.y + r.z * r.z;
            if (k < best) {
                best = k;
                result = {r.x * s.side.x + r.y * s.side.y + r.z * s.side.z, s.at + t};
            }
        }
        return result;
    }
};
struct Selection {
    Mask mask, pins;
    bool sync(const Mesh& m) {
        if (mask.size() == m.faces.size() && pins.size() == m.faces.size())
            return false;
        mask.assign(m.faces.size(), 0);
        pins.assign(m.faces.size(), 0);
        return true;
    }
    void pick(const Mesh& m, int i, int k, Pick mode, bool toggle = false) {
        sync(m);
        if (!valid(m, i) || k < 0 || k > 2)
            return;
        if (!toggle)
            std::fill(mask.begin(), mask.end(), 0);
        if (mode == Pick::Corner)
            mask[i] ^= std::uint8_t(1 << k);
        else if (mode == Pick::Vertex) {
            // Move every reference to a UV point together, stopping at
            // material changes and at any previously separated seam.
            const int id = index(m.faces[i], k);
            const bool remove = (mask[i] & (1 << k)) != 0;
            for (size_t n = 0; n < m.faces.size(); ++n)
                if (m.faces[n].material == m.faces[i].material)
                    for (int c = 0; c < 3; ++c)
                        if (index(m.faces[n], c) == id) {
                            if (remove)
                                mask[n] &= ~(1 << c);
                            else
                                mask[n] |= std::uint8_t(1 << c);
                        }
        } else if (mode == Pick::Face)
            mask[i] = mask[i] == 7 ? 0 : 7;
        else {
            auto links = graph(m);
            Mask seen(mask.size());
            bool clear = mask[i] == 7;
            std::vector<int> q{i};
            seen[i] = 1;
            for (size_t n = 0; n < q.size(); ++n) {
                mask[q[n]] = clear ? 0 : 7;
                for (auto e : links[q[n]])
                    if (!seen[e.other]) {
                        seen[e.other] = 1;
                        q.push_back(e.other);
                    }
            }
        }
    }
    Bounds bounds(const Mesh& m) const {
        Bounds box;
        for (int i = 0; i < int(mask.size()); ++i)
            if (mask[i] && valid(m, i))
                for (int k = 0; k < 3; ++k)
                    if (mask[i] & (1 << k))
                        box.include(get(m, i, k));
        return box;
    }
    void pin(bool enable) {
        for (size_t i = 0; i < mask.size(); ++i)
            if (enable)
                pins[i] |= mask[i];
            else
                pins[i] &= ~mask[i];
    }
    bool apply(Project& p, History& h, int face, int& vertex, Command cmd, std::string& message, bool record = true);
};

inline bool Selection::apply(Project& p, History& history, int face, int& vertex, Command cmd, std::string& message,
                             bool record) {
    const auto& m = p.mesh;
    auto fail = [&](const char* why) {
        message = why;
        return false;
    };
    if (sync(m) || !valid(m, face))
        return fail("Pick a face first.");
    auto range = bounds(m);
    if (range.empty())
        return fail("Select UV corners or faces first.");
    auto op = cmd.tool;
    bool chartsOnly = op == Tool::Pack || op == Tool::Unwrap;
    bool facesOnly = chartsOnly || op == Tool::Tile;
    if (op == Tool::Tile && unsigned(cmd.tile) >= p.tiles.size())
        return fail("Choose an existing tile.");
    if (op == Tool::Planar || op == Tool::Box || op == Tool::Road || op == Tool::Snap)
        if (!(cmd.amount > .000001f && cmd.amount < 1e6f))
            return fail("Use a positive spacing.");
    Mask active = mask;
    size_t count = 0;
    for (int i = 0; i < int(mask.size()); ++i) {
        if (!valid(m, i))
            return fail("One of the mesh faces is missing a corner.");
        if (mask[i] && facesOnly && mask[i] != 7)
            return fail("Select whole faces or islands for this tool.");
        if (mask[i] & pins[i]) {
            if (chartsOnly || op == Tool::Weld)
                return fail("Unpin the selected corners before packing or welding.");
            if (op != Tool::Tile)
                active[i] &= ~pins[i];
        }
        if (active[i])
            ++count;
    }
    if (!count)
        return fail("Unpin a corner to edit it.");
    int current = corner(m.faces[face], vertex);
    Coord pivot = cmd.pivot == 1 ? get(m, face, current) : cmd.pivot == 2 ? Coord{.5f, .5f} : range.centre();
    float radians = cmd.amount * std::numbers::pi_v<float> / 180.f;
    auto ground = [](Vec3 pos, int axis) {
        if (axis == 0)
            return Coord{pos.z, -pos.y};
        if (axis == 2)
            return Coord{pos.x, -pos.y};
        return Coord{pos.x, pos.z};
    };
    Mesh out = m;
    Triangles target(m.faces.size());
    std::vector<int> domain(m.faces.size());
    std::vector<Coord> road;
    float lap = 0;
    if (op == Tool::Road) {
        Road path(p.samples.empty() ? p.route : p.samples);
        lap = path.distance;
        if (path.segments.size() < 2)
            return fail("Create a route before projecting along the road.");
        road.resize(m.vertices.size());
        std::vector<bool> done(road.size());
        for (int i = 0; i < int(m.faces.size()); ++i)
            if (active[i]) {
                for (int k = 0; k < 3; ++k) {
                    int id = index(m.faces[i], k);
                    if (!done[id]) {
                        done[id] = true;
                        road[id] = path.map(m.vertices[id].pos);
                    }
                }
            }
    }
    using Key = std::tuple<float, float, float, std::uint32_t, int>;
    auto key = [&](int i, int k) {
        auto& v = m.vertices[index(m.faces[i], k)];
        return Key{v.pos.x, v.pos.y, v.pos.z, v.color, m.faces[i].material};
    };
    struct Sum {
        Coord pos{};
        int n{}, first{-1};
    };
    std::map<Key, Sum> weld;
    for (int i = 0; i < int(m.faces.size()); ++i)
        if (active[i]) {
            auto f = m.faces[i];
            if (op == Tool::Tile)
                out.faces[i].material = cmd.tile;
            int axis = cmd.axis;
            if (op == Tool::Box) {
                auto a = m.vertices[f.a].pos, b = m.vertices[f.b].pos, c = m.vertices[f.c].pos;
                auto n = cross(sub(b, a), sub(c, a));
                axis = std::abs(n.x) > std::abs(n.y) ? 0 : 1;
                if (std::abs(n.z) > std::max(std::abs(n.x), std::abs(n.y)))
                    axis = 2;
                domain[i] = axis;
            }
            bool wraps = false;
            if (op == Tool::Road) {
                float a = road[f.a].v, b = road[f.b].v, c = road[f.c].v;
                wraps = std::max({a, b, c}) - std::min({a, b, c}) > lap * .5f;
            }
            for (int k = 0; k < 3; ++k)
                if (active[i] & (1 << k)) {
                    int j = index(f, k);
                    auto& v = m.vertices[j];
                    auto q = get(v), r = q - pivot;
                    switch (op) {
                    case Tool::Move:
                        q = q + cmd.value;
                        break;
                    case Tool::Position:
                        q = cmd.value + r;
                        break;
                    case Tool::Scale:
                        q = pivot + Coord{r.u * cmd.value.u, r.v * cmd.value.v};
                        break;
                    case Tool::Turn:
                        q = pivot + Coord{r.u * std::cos(radians) - r.v * std::sin(radians),
                                          r.u * std::sin(radians) + r.v * std::cos(radians)};
                        break;
                    case Tool::Snap:
                        q = Coord{std::round(q.u / cmd.amount), std::round(q.v / cmd.amount)} * cmd.amount;
                        break;
                    case Tool::Fit:
                    case Tool::Stretch: {
                        auto s = range.span();
                        if (op == Tool::Fit)
                            s.u = s.v = std::max(s.u, s.v);
                        auto d = q - range.centre();
                        q = {.5f + d.u / std::max(s.u, 1e-7f), .5f + d.v / std::max(s.v, 1e-7f)};
                        break;
                    }
                    case Tool::Planar:
                    case Tool::Box:
                        q = ground(v.pos, axis) * (1 / cmd.amount);
                        break;
                    case Tool::Road:
                        q = road[j];
                        if (wraps && q.v < lap * .5f)
                            q.v += lap;
                        q = q * (1 / cmd.amount) + Coord{.5f, 0};
                        break;
                    case Tool::Weld: {
                        auto& s = weld[key(i, k)];
                        s.pos = s.pos + q;
                        ++s.n;
                        break;
                    }
                    default:
                        break;
                    }
                    target[i][k] = q;
                }
        }
    if (chartsOnly) {
        auto groups = charts(m, active, op == Tool::Unwrap, target);
        pack(groups, target);
        if (op == Tool::Unwrap) {
            for (int g = 0; g < int(groups.size()); ++g) {
                // Reuse identical unfolded corners across neighbouring triangles.
                std::map<int, Coord> first;
                for (int i : groups[g]) {
                    domain[i] = g;
                    for (int k = 0; k < 3; ++k) {
                        auto& value = target[i][k];
                        auto [it, fresh] = first.emplace(index(m.faces[i], k), value);
                        if (!fresh && norm(it->second - value) < .00001f)
                            value = it->second;
                    }
                }
            }
        }
    }
    if (op != Tool::Tile) {
        // Resolve each corner independently. Reuse an original vertex whenever
        // possible. Split only at boundaries or when projections disagree, so
        // adjacent faces outside the selection never change their artwork.
        std::vector<bool> used(m.vertices.size());
        for (int i = 0; i < int(m.faces.size()); ++i)
            for (int k = 0; k < 3; ++k)
                if (!(active[i] & (1 << k)))
                    used[index(m.faces[i], k)] = true;
        std::map<std::tuple<int, int, float, float>, int> copies;
        for (int i = 0; i < int(m.faces.size()); ++i)
            if (active[i]) {
                for (int k = 0; k < 3; ++k)
                    if (active[i] & (1 << k)) {
                        auto q = target[i][k];
                        int* link = nullptr;
                        if (op == Tool::Weld) {
                            auto& match = weld.at(key(i, k));
                            if (match.n <= 1)
                                continue;
                            q = match.pos * (1.f / match.n);
                            link = &match.first;
                        }
                        if (!(std::abs(q.u) < 1e6f && std::abs(q.v) < 1e6f))
                            return fail("Keep UV values below one million repeats.");
                        auto& j = index(out.faces[i], k);
                        if (link && *link >= 0) {
                            j = *link;
                            continue;
                        }
                        auto point = m.vertices[j];
                        if (get(point) == q && op != Tool::Split && op != Tool::Box && op != Tool::Unwrap &&
                            op != Tool::Weld) {
                            // Reserve an unchanged corner so a later projected corner
                            // cannot overwrite it if the two sides straddle a seam.
                            if (get(out.vertices[j]) == q) {
                                used[j] = true;
                                continue;
                            }
                        }
                        auto [it, fresh] = copies.emplace(std::tuple{j, domain[i], q.u, q.v}, j);
                        if (fresh) {
                            if (used[j]) {
                                if (out.vertices.size() >= 200000)
                                    return fail("Too many vertices. Weld some seams first.");
                                it->second = int(out.vertices.size());
                                out.vertices.push_back(point);
                            } else
                                used[j] = true;
                            out.vertices[it->second].u = q.u;
                            out.vertices[it->second].v = q.v;
                        }
                        j = it->second;
                        if (link)
                            *link = j;
                    }
            }
        if (op == Tool::Weld) {
            // Discard only vertices made redundant by this operation.
            std::vector<int> ids(out.vertices.size(), -1);
            for (auto& f : m.faces)
                for (int j : {f.a, f.b, f.c})
                    ids[j] = -2;
            for (auto& f : out.faces)
                for (int j : {f.a, f.b, f.c})
                    ids[j] = 0;
            int n = 0;
            for (size_t i = 0; i < ids.size(); ++i)
                if (ids[i] != -2) {
                    ids[i] = n;
                    out.vertices[n++] = out.vertices[i];
                }
            out.vertices.resize(n);
            for (auto& f : out.faces)
                for (int k = 0; k < 3; ++k)
                    index(f, k) = ids[index(f, k)];
        }
    }
    bool changed = out.vertices.size() != m.vertices.size();
    for (size_t i = 0; !changed && i < m.vertices.size(); ++i)
        changed = get(out.vertices[i]) != get(m.vertices[i]);
    for (size_t i = 0; !changed && i < m.faces.size(); ++i) {
        auto a = m.faces[i], b = out.faces[i];
        changed = a.a != b.a || a.b != b.b || a.c != b.c || a.material != b.material;
    }
    if (!changed)
        return fail("No mapping changed. Check your selection.");
    if (record)
        history.record(p, "Edit texture mapping");
    p.mesh = std::move(out);
    p.customMesh = true;
    vertex = index(p.mesh.faces[face], current);
    message = op == Tool::Unwrap  ? "Unfolded and packed. Check curved areas for overlap."
              : op == Tool::Split ? "Separated shared corners. Move the selection to open a seam."
              : op == Tool::Weld  ? "Joined matching corners at their average UV."
                                  : "Texture mapping updated.";
    return true;
}
} // namespace uv

#ifndef DKR_TRACK_LAB_HEADLESS
namespace uv {
namespace ui = ImGui;
constexpr ImVec4 title{1, .78f, .35f, 1};
constexpr ImVec4 help{.69f, .84f, .89f, 1};
struct Panel {
    Selection selection;
    std::string project;
    int face{-1}, mode{1}, tab{}, projection{}, pivot{}, tile{}, step{5};
    bool multi{}, frame{true}, drag{}, selecting{}, gesture{}, snap{}, uniform{true}, isolate{}, showGrid{true};
    float zoom{280}, units{260}, angle{15};
    Coord centre{.5f, .5f}, cursor{}, start{}, applied{}, position{}, percent{100, 100};
    SDL_Texture* texture{};
    SDL_Renderer* owner{};
    std::array<std::uint32_t, 1024> pixels{};
    bool ready(Project& p, int& f, int& vertex) {
        auto& m = p.mesh;
        if (!valid(m, f)) {
            if (!valid(m, 0))
                return false;
            f = 0;
        }
        if (selection.sync(m) || project != p.id) {
            project = p.id;
            face = -1;
            selection = {};
            selection.sync(m);
        }
        if (face != f) {
            face = f;
            tile = m.faces[f].material;
            selection.pick(m, f, corner(m.faces[f], vertex), Pick(mode), multi);
            frame = true;
            position = selection.bounds(m).centre();
            cursor = {};
            drag = selecting = gesture = false;
        }
        vertex = index(m.faces[f], corner(m.faces[f], vertex));
        return true;
    }
    float increment() const {
        static constexpr float steps[] = {1,       .5f,      .25f,      .125f,     .0625f,
                                          .03125f, 1.f / 64, 1.f / 128, 1.f / 256, 1.f / 1024};
        return steps[step];
    }
    bool run(Project& p, History& h, int f, int& v, std::string& message, Command cmd, bool single = true) {
        cmd.pivot = pivot;
        bool changed = selection.apply(p, h, f, v, cmd, message, single || !gesture);
        if (!single && changed)
            gesture = true;
        if (changed) {
            frame = cmd.tool == Tool::Fit || cmd.tool == Tool::Stretch || cmd.tool == Tool::Planar ||
                    cmd.tool == Tool::Box || cmd.tool == Tool::Road || cmd.tool == Tool::Unwrap ||
                    cmd.tool == Tool::Pack;
            position = selection.bounds(p.mesh).centre();
        }
        return changed;
    }
    void artwork(SDL_Renderer* renderer, ImDrawList* d, const Tile& t, ImVec2 origin, ImVec2 end, ImVec2 zero) {
        // Pre-tile a small sheet. Each cell is a full tile, with UV wrapping
        // even for negative coordinates and long, continuous road strips.
        constexpr int n = 256;
        bool upload = !texture || owner != renderer || pixels != t.pixels;
        if (renderer && (!texture || owner != renderer)) {
            if (texture)
                SDL_DestroyTexture(texture);
            texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, n, n);
            owner = renderer;
            if (texture) {
                SDL_SetTextureScaleMode(texture, SDL_ScaleModeNearest);
                SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
            }
        }
        if (renderer && texture && upload) {
            std::vector<std::uint32_t> sheet(n * n);
            for (int y = 0; y < n; ++y)
                for (int x = 0; x < n; ++x)
                    sheet[y * n + x] = t.pixels[(y % 32) * 32 + x % 32];
            if (SDL_UpdateTexture(texture, nullptr, sheet.data(), n * 4) == 0)
                pixels = t.pixels;
        }
        float repeat = 8 * zoom;
        if (texture && renderer && repeat >= 24) {
            float x0 = zero.x + std::floor((origin.x - zero.x) / repeat) * repeat;
            float y0 = zero.y + std::floor((origin.y - zero.y) / repeat) * repeat;
            for (float y = y0; y < end.y; y += repeat)
                for (float x = x0; x < end.x; x += repeat)
                    d->AddImage(reinterpret_cast<ImTextureID>(texture), {x, y}, {x + repeat, y + repeat}, {0, 0},
                                {1, 1}, IM_COL32(202, 202, 202, 255));
        } else {
            // Low-cost overview when a whole lap occupies just a few pixels
            // per tile, or the renderer cannot allocate an image.
            int stride = std::max(2, int(std::ceil(std::max(end.x - origin.x, end.y - origin.y) / 84.f)));
            for (float y = origin.y; y < end.y; y += stride)
                for (float x = origin.x; x < end.x; x += stride) {
                    auto texel = [&](float delta) {
                        float v = delta / zoom;
                        return std::clamp(int((v - std::floor(v)) * 32), 0, 31);
                    };
                    auto c = t.pixels[texel(y - zero.y) * 32 + texel(x - zero.x)];
                    d->AddRectFilled({x, y}, {x + stride, y + stride},
                                     IM_COL32(c & 255, (c >> 8) & 255, (c >> 16) & 255, (c >> 24) * 3 / 4));
                }
        }
    }
};
inline Panel state;
inline bool button(const char* text) {
    return ui::Button(text, {-1, 0});
}
template <typename Fn> inline void pair(const char* a, const char* b, Fn action) {
    if (ui::Button(a, {(ui::GetContentRegionAvail().x - ui::GetStyle().ItemSpacing.x) * .5f, 0}))
        action(false);
    ui::SameLine();
    if (button(b))
        action(true);
}
inline void slider(const char* label, float& value, float start, float end, const char* format) {
    ui::PushID(label);
    ui::TextUnformatted(label);
    ui::SetNextItemWidth(-1);
    ui::SliderFloat("##Value", &value, start, end, format, ImGuiSliderFlags_AlwaysClamp);
    ui::PopID();
}
inline void hint(const char* line) {
    ui::PushStyleColor(ImGuiCol_Text, help);
    ui::TextWrapped("%s", line);
    ui::PopStyleColor();
}
} // namespace uv

inline void clear_uv() {
    if (uv::state.texture)
        SDL_DestroyTexture(uv::state.texture);
    uv::state = {};
}
inline bool draw_uv_left(Project& p, History& h, int& f, int& v, std::string& message) {
    using namespace uv;
    auto& s = state;
    if (!s.ready(p, f, v)) {
        hint("Add a face in Mesh first.");
        return false;
    }
    ui::PushID("UV selection");
    bool result = false;
    auto& sel = s.selection;
    auto& mask = sel.mask;
    int faces = 0, corners = 0, pinned = 0;
    for (size_t i = 0; i < mask.size(); ++i) {
        faces += mask[i] != 0;
        for (int j = 0; j < 3; ++j) {
            corners += (mask[i] >> j) & 1;
            pinned += (sel.pins[i] >> j) & 1;
        }
    }
    ui::TextColored(title, "UV selection");
    ui::Text("%d face%s   %d corner%s", faces, faces == 1 ? "" : "s", corners, corners == 1 ? "" : "s");
    ui::SetNextItemWidth(-1);
    if (ui::Combo("##Selection", &s.mode, "Single corner\0Face\0Island\0Linked point\0")) {
        sel.pick(p.mesh, f, corner(p.mesh.faces[f], v), uv::Pick(s.mode));
        s.frame = true;
    }
    ui::Checkbox("Add to selection", &s.multi);
    pair("Island", "Tile faces", [&](bool all) {
        if (all) {
            for (int i = 0; i < int(mask.size()); ++i)
                mask[i] = p.mesh.faces[i].material == p.mesh.faces[f].material ? 7 : 0;
        } else
            sel.pick(p.mesh, f, 0, uv::Pick::Island);
        s.frame = true;
    });
    pair("Grow", "Clear", [&](bool clear) {
        if (clear)
            std::fill(mask.begin(), mask.end(), 0);
        else {
            auto links = graph(p.mesh);
            auto before = mask;
            for (int i = 0; i < int(before.size()); ++i)
                if (before[i]) {
                    mask[i] = 7;
                    for (auto l : links[i])
                        mask[l.other] = 7;
                }
        }
    });
    ui::Checkbox("Hide other faces", &s.isolate);
    ui::Separator();
    ui::TextColored(title, "Seams and pins");
    pair("Split", "Weld", [&](bool weld) { result = s.run(p, h, f, v, message, {weld ? Tool::Weld : Tool::Split}); });
    pair("Pin", "Unpin", [&](bool remove) { sel.pin(!remove); });
    if (pinned && button("Clear all pins"))
        std::fill(sel.pins.begin(), sel.pins.end(), 0);
    hint("Split opens a seam. Weld joins matching corners. Pink pins stay put.");
    ui::PopID();
    return result;
}

inline bool draw_uv_right(Project& p, History& h, int& f, int& v, std::string& message) {
    using namespace uv;
    auto& s = state;
    if (!s.ready(p, f, v)) {
        hint("Choose a textured mesh first.");
        return false;
    }
    ui::PushID("UV transform");
    auto active = get(p.mesh.vertices[v]);
    ui::TextColored(title, "UV tools");
    ui::Text("U %.4f   V %.4f", active.u, active.v);
    ui::SetNextItemWidth(-1);
    ui::Combo("##Action", &s.tab, "Move and snap\0Rotate and scale\0Project and unwrap\0Tile and fit\0");
    bool result = false;
    auto run = [&](Command cmd) { result |= s.run(p, h, f, v, message, cmd); };
    if (s.tab < 2) {
        ui::TextUnformatted("Pivot");
        ui::SetNextItemWidth(-1);
        if (ui::Combo("##Pivot", &s.pivot, "Selection centre\0Active corner\0Tile centre\0"))
            s.position = s.pivot == 1 ? active : s.pivot == 2 ? Coord{.5f, .5f} : s.selection.bounds(p.mesh).centre();
    }
    if (s.tab == 0) {
        ui::TextUnformatted("Nudge by");
        ui::SetNextItemWidth(-1);
        ui::Combo(
            "##Nudge", &s.step,
            "1 tile\0Half a tile\0Quarter tile\0Eighth tile\0Two pixels\0One pixel\0Half a pixel\0Quarter pixel\0Eighth pixel\0One UV unit\0");
        ui::Checkbox("Snap drag to step", &s.snap);
        float step = s.increment();
        pair("Left", "Right", [&](bool up) { run({Tool::Move, {up ? step : -step, 0}}); });
        pair("Up", "Down", [&](bool down) { run({Tool::Move, {0, down ? step : -step}}); });
        if (button("Snap to grid"))
            run({Tool::Snap, {}, step});
        ui::Separator();
        ui::TextColored(title, "Place pivot");
        ui::SetNextItemWidth(-1);
        ui::DragFloat("##U", &s.position.u, step, -999999, 999999, "U %.5f");
        ui::SetNextItemWidth(-1);
        ui::DragFloat("##V", &s.position.v, step, -999999, 999999, "V %.5f");
        pair("Read pivot", "Apply", [&](bool apply) {
            if (apply)
                run({Tool::Position, s.position});
            else
                s.position = s.pivot == 1   ? active
                             : s.pivot == 2 ? Coord{.5f, .5f}
                                            : s.selection.bounds(p.mesh).centre();
        });
        hint("One tile runs from 0 to 1. Drag outside it to repeat the art.");
    } else if (s.tab == 1) {
        slider("Turn clockwise", s.angle, -180, 180, "%.1f degrees");
        if (button("Rotate"))
            run({Tool::Turn, {}, s.angle});
        pair("-90 deg", "+90 deg", [&](bool b) { run({Tool::Turn, {}, b ? 90.f : -90.f}); });
        pair("Flip U", "Flip V", [&](bool b) { run({Tool::Scale, b ? Coord{1, -1} : Coord{-1, 1}}); });
        ui::Checkbox("Uniform scale", &s.uniform);
        slider(s.uniform ? "Size" : "Width", s.percent.u, .1f, 500, "%.1f%%");
        if (!s.uniform)
            slider("Height", s.percent.v, .1f, 500, "%.1f%%");
        if (button("Scale"))
            run({Tool::Scale, {s.percent.u * .01f, (s.uniform ? s.percent.u : s.percent.v) * .01f}});
        hint("Scale above 100% to repeat the pattern more often.");
    } else if (s.tab == 2) {
        ui::TextUnformatted("Projection");
        ui::SetNextItemWidth(-1);
        ui::Combo("##Mode", &s.projection, "Top (XZ)\0Front (XY)\0Side (ZY)\0Box\0Along the road\0");
        slider("Units per tile", s.units, 8, 5000, "%.1f");
        if (button("Project selection")) {
            int a = s.projection == 0 ? 1 : s.projection == 1 ? 2 : 0;
            run({s.projection == 3 ? Tool::Box : s.projection == 4 ? Tool::Road : Tool::Planar, {}, s.units, a});
        }
        hint("Box maps each side. Road follows the racing line and the bank angle.");
        ui::Separator();
        if (button("Unwrap and pack"))
            run({Tool::Unwrap});
        if (button("Pack existing islands"))
            run({Tool::Pack});
        hint(
            "Unwrap folds sharp edges apart. Pack fits separate islands onto one tile. Split a seam first on closed shapes.");
    } else {
        ui::TextUnformatted("Texture");
        ui::SetNextItemWidth(-1);
        if (!p.tiles.empty() && ui::BeginCombo("##Tile", ("Tile " + std::to_string(s.tile + 1)).c_str())) {
            for (int i = 0; i < int(p.tiles.size()); ++i) {
                if (ui::Selectable(("Tile " + std::to_string(i + 1)).c_str(), i == s.tile))
                    s.tile = i;
                if (i == s.tile)
                    ui::SetItemDefaultFocus();
            }
            ui::EndCombo();
        }
        if (button("Apply tile to faces"))
            run({Tool::Tile, {}, 1, 1, s.tile});
        ui::Separator();
        if (button("Fit inside one tile"))
            run({Tool::Fit});
        if (button("Stretch to fill tile"))
            run({Tool::Stretch});
        hint("Fit keeps the proportions. Stretch fills both axes from edge to edge.");
    }
    ui::PopID();
    return result;
}

inline bool draw_uv(Project& p, History& history, int& face, int& vertex, std::string& message, bool aim, float width,
                    float height, SDL_Renderer* renderer = nullptr) {
    using namespace uv;
    auto& s = state;
    if (!s.ready(p, face, vertex)) {
        hint("Add a shape or build the road to start mapping textures.");
        return false;
    }
    ui::PushID("UV view");
    auto& sel = s.selection;
    auto& m = p.mesh;
    int material = m.faces[face].material;
    auto step = s.increment();
    float top = ui::GetCursorScreenPos().y;
    if (ui::Button("Fit UVs"))
        s.frame = true;
    ui::SameLine();
    if (ui::Button("One tile")) {
        s.frame = false;
        s.centre = {.5f, .5f};
        s.zoom = std::max(4.f, std::min(width, height - 84) * .83f);
    }
    ui::SameLine();
    ui::Checkbox("Grid", &s.showGrid);
    if (width > 545)
        ui::SameLine();
    auto changeFace = [&](int direction) {
        int n = int(m.faces.size());
        face = (face + n + direction) % n;
        vertex = m.faces[face].a;
        material = m.faces[face].material;
        s.ready(p, face, vertex);
    };
    if (ui::ArrowButton("##PreviousFace", ImGuiDir_Left))
        changeFace(-1);
    ui::SameLine();
    ui::Text("Face %d", face + 1);
    ui::SameLine();
    if (ui::ArrowButton("##NextFace", ImGuiDir_Right))
        changeFace(1);
    ui::SameLine();
    if (ui::Button("Next corner")) {
        int k = (corner(m.faces[face], vertex) + 1) % 3;
        vertex = index(m.faces[face], k);
        if (s.mode != 3)
            s.mode = 0;
        sel.pick(m, face, k, uv::Pick(s.mode), s.multi);
        s.position = sel.bounds(m).centre();
    }
    if (ui::GetWindowWidth() - ui::GetCursorPosX() > 100 && width > 610) {
        ui::SameLine();
        ui::TextColored(title, "Tile %d", material + 1);
    }
    auto start = ui::GetCursorScreenPos();
    float w = std::max(20.f, width),
          hh = std::max(40.f, height - (start.y - top) - ui::GetTextLineHeightWithSpacing() - 10);
    ImVec2 end{start.x + w, start.y + hh}, mid{start.x + w * .5f, start.y + hh * .5f};
    if (s.frame) {
        auto box = sel.bounds(m);
        if (box.empty()) {
            box.include({});
            box.include({1, 1});
        }
        auto span = box.span();
        s.centre = box.centre();
        s.zoom = std::clamp(std::min(w / std::max(span.u, .75f), hh / std::max(span.v, .75f)) * .78f, .002f, 4000.f);
        s.cursor = {};
        s.frame = false;
    }
    ui::InvisibleButton("##map", {w, hh},
                        ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight |
                            ImGuiButtonFlags_MouseButtonMiddle);
    auto& io = ui::GetIO();
    bool hot = ui::IsItemHovered(), held = ui::IsItemActive();
    auto toUV = [&](ImVec2 a) { return s.centre + Coord{a.x - mid.x, a.y - mid.y} * (1 / s.zoom); };
    auto screen = [&](Coord a) {
        auto pos = (a - s.centre) * s.zoom;
        return ImVec2{mid.x + pos.u, mid.y + pos.v};
    };
    bool changed = false;
    float wheel = hot && !aim ? io.MouseWheel : 0;
    Coord nudge{};
    if (aim) {
        auto axis = [](ImGuiKey a, ImGuiKey b) {
            return ui::GetKeyData(b)->AnalogValue - ui::GetKeyData(a)->AnalogValue;
        };
        float speed = std::min(.05f, io.DeltaTime) * 410;
        s.centre = s.centre + Coord{axis(ImGuiKey_GamepadLStickLeft, ImGuiKey_GamepadLStickRight),
                                    axis(ImGuiKey_GamepadLStickUp, ImGuiKey_GamepadLStickDown)} *
                                  (speed / s.zoom);
        s.cursor = s.cursor + Coord{axis(ImGuiKey_GamepadRStickLeft, ImGuiKey_GamepadRStickRight),
                                    axis(ImGuiKey_GamepadRStickUp, ImGuiKey_GamepadRStickDown)} *
                                  speed;
        s.cursor.u = std::clamp(s.cursor.u, 6 - w * .5f, w * .5f - 6);
        s.cursor.v = std::clamp(s.cursor.v, 6 - hh * .5f, hh * .5f - 6);
        wheel = axis(ImGuiKey_GamepadL2, ImGuiKey_GamepadR2) * speed * .034f;
        nudge = {float(ui::IsKeyPressed(ImGuiKey_GamepadDpadRight) - ui::IsKeyPressed(ImGuiKey_GamepadDpadLeft)),
                 float(ui::IsKeyPressed(ImGuiKey_GamepadDpadDown) - ui::IsKeyPressed(ImGuiKey_GamepadDpadUp))};
        if (ui::IsKeyPressed(ImGuiKey_GamepadFaceUp, false))
            s.frame = true;
    } else if (held && (ui::IsMouseDown(1) || ui::IsMouseDown(2)))
        s.centre = s.centre - Coord{io.MouseDelta.x, io.MouseDelta.y} * (1 / s.zoom);
    ImVec2 cursor = aim ? ImVec2{mid.x + s.cursor.u, mid.y + s.cursor.v} : io.MousePos;
    if (wheel) {
        auto at = toUV(cursor);
        s.zoom = std::clamp(s.zoom * std::pow(1.22f, std::clamp(wheel, -6.f, 6.f)), .002f, 24000.f);
        s.centre = s.centre + (at - toUV(cursor));
    }
    s.centre = {std::clamp(s.centre.u, -1e6f, 1e6f), std::clamp(s.centre.v, -1e6f, 1e6f)};
    Coord at = toUV(cursor);
    bool press = aim ? ui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false) : hot && ui::IsMouseClicked(0);
    if (press) {
        int hit = -1, k = 0, priority = -1;
        float best = 144;
        auto probe = [&](int i) {
            if (!valid(m, i) || m.faces[i].material != material || (s.isolate && !sel.mask[i]))
                return;
            Coord a = get(m, i, 0), b = get(m, i, 1), c = get(m, i, 2);
            for (int j = 0; j < 3; ++j) {
                auto diff = (get(m, i, j) - at) * s.zoom;
                float d = diff.u * diff.u + diff.v * diff.v;
                if (d < best) {
                    hit = i;
                    k = j;
                    best = d;
                    priority = 3;
                }
            }
            if (priority == 3 || s.mode == 0 || s.mode == 3)
                return;
            float x = area(b - a, at - a), y = area(c - b, at - b), z = area(a - c, at - c);
            if (((x >= 0 && y >= 0 && z >= 0) || (x <= 0 && y <= 0 && z <= 0)) &&
                std::abs(area(b - a, c - a)) > 1e-10f) {
                int rank = i == face ? 2 : sel.mask[i] ? 1 : 0;
                if (rank > priority) {
                    priority = rank;
                    hit = i;
                    k = 0;
                    auto d = norm(a - at);
                    for (int j = 1; j < 3; ++j)
                        if (norm(get(m, i, j) - at) < d) {
                            d = norm(get(m, i, j) - at);
                            k = j;
                        }
                }
            }
        };
        probe(face);
        for (int i = 0; i < int(m.faces.size()); ++i)
            if (i != face)
                probe(i);
        s.start = at;
        s.applied = {};
        s.gesture = false;
        bool add = s.multi || (!aim && io.KeyCtrl);
        if (hit >= 0 && !(!aim && io.KeyShift)) {
            s.face = face = hit;
            vertex = index(m.faces[face], k);
            if (add || !(sel.mask[hit] & (1 << k)))
                sel.pick(m, hit, k, uv::Pick(s.mode), add);
            s.drag = !aim && !add;
            s.position = sel.bounds(m).centre();
        } else if (!aim)
            s.selecting = true;
    }
    if (s.selecting && (aim || !ui::IsMouseDown(0))) {
        if (!aim) {
            if (!s.multi && !io.KeyCtrl)
                std::fill(sel.mask.begin(), sel.mask.end(), 0);
            Bounds box;
            box.include(s.start);
            box.include(at);
            for (int i = 0; i < int(m.faces.size()); ++i)
                if (m.faces[i].material == material && valid(m, i))
                    for (int k = 0; k < 3; ++k) {
                        auto a = get(m, i, k);
                        if (a.u >= box.lo.u && a.u <= box.hi.u && a.v >= box.lo.v && a.v <= box.hi.v)
                            sel.mask[i] |= std::uint8_t(s.mode == 0 || s.mode == 3 ? 1 << k : 7);
                    }
            if (s.mode == 2) {
                auto links = graph(m);
                std::vector<int> q;
                for (int i = 0; i < int(sel.mask.size()); ++i)
                    if (sel.mask[i] == 7)
                        q.push_back(i);
                for (size_t i = 0; i < q.size(); ++i)
                    for (auto l : links[q[i]])
                        if (sel.mask[l.other] != 7) {
                            sel.mask[l.other] = 7;
                            q.push_back(l.other);
                        }
            }
            s.position = sel.bounds(m).centre();
        }
        s.selecting = false;
    }
    if (!aim && s.drag && ui::IsMouseDragging(0, 2.f)) {
        auto delta = at - s.start;
        if (s.snap)
            delta = Coord{std::round(delta.u / step), std::round(delta.v / step)} * step;
        if (!(delta == s.applied) && s.run(p, history, face, vertex, message, {Tool::Move, delta - s.applied}, false)) {
            s.applied = delta;
            changed = true;
        }
    }
    if (!ui::IsMouseDown(0) || aim)
        s.drag = false;
    if (nudge.u || nudge.v)
        changed |= s.run(p, history, face, vertex, message, {Tool::Move, nudge * step}, false);
    if (!s.drag && (!aim || (!ui::IsKeyDown(ImGuiKey_GamepadDpadLeft) && !ui::IsKeyDown(ImGuiKey_GamepadDpadRight) &&
                             !ui::IsKeyDown(ImGuiKey_GamepadDpadUp) && !ui::IsKeyDown(ImGuiKey_GamepadDpadDown))))
        s.gesture = false;

    auto* d = ui::GetWindowDrawList();
    d->PushClipRect(start, end, true);
    d->AddRectFilled(start, end, IM_COL32(12, 33, 48, 255));
    if (unsigned(material) < p.tiles.size())
        s.artwork(renderer, d, p.tiles[material], start, end, screen({}));
    if (s.showGrid) {
        float interval = s.zoom * (s.snap ? step : 1.f);
        while (interval < 9)
            interval *= 2;
        ImVec2 zero = screen({});
        for (int i = 0; i < 2; ++i) {
            float first = i ? start.y : start.x, limit = i ? end.y : end.x, offset = i ? zero.y : zero.x;
            for (float x = first + std::fmod(offset - first, interval); x < limit; x += interval) {
                float dist = (x - offset) / s.zoom;
                auto col = std::abs(dist - std::round(dist)) < .001f ? IM_COL32(206, 238, 252, 140)
                                                                     : IM_COL32(205, 240, 255, 45);
                d->AddLine(i ? ImVec2{start.x, x} : ImVec2{x, start.y}, i ? ImVec2{end.x, x} : ImVec2{x, end.y}, col);
            }
        }
    }
    d->AddRect(screen({}), screen({1, 1}), IM_COL32(255, 199, 68, 235), 0, 0, 2);
    constexpr auto mint = IM_COL32(63, 255, 215, 255), gold = IM_COL32(255, 204, 86, 255),
                   outline = IM_COL32(2, 20, 34, 245);
    int drawn = 0;
    auto triangle = [&](int i) {
        Coord a = get(m, i, 0), b = get(m, i, 1), c = get(m, i, 2);
        auto lo = toUV(start), hi = toUV(end);
        if (std::max({a.u, b.u, c.u}) < lo.u || std::min({a.u, b.u, c.u}) > hi.u || std::max({a.v, b.v, c.v}) < lo.v ||
            std::min({a.v, b.v, c.v}) > hi.v)
            return;
        ++drawn;
        ImVec2 pts[] = {screen(a), screen(b), screen(c)};
        unsigned char bits = sel.mask[i];
        auto edge = bits ? mint : i == face ? gold : IM_COL32(224, 242, 255, 154);
        if (bits == 7)
            d->AddTriangleFilled(pts[0], pts[1], pts[2], IM_COL32(21, 196, 175, 65));
        if (i == face || bits)
            d->AddPolyline(pts, 3, outline, ImDrawFlags_Closed, 3.f);
        d->AddPolyline(pts, 3, edge, ImDrawFlags_Closed, i == face ? 2.f : 1.15f);
        if (bits || i == face || sel.pins[i] || s.mode == 0 || s.mode == 3) {
            for (int j = 0; j < 3; ++j) {
                bool pinned = (sel.pins[i] & (1 << j)) != 0;
                auto point = pinned ? IM_COL32(255, 107, 161, 255) : bits & (1 << j) ? mint : gold;
                float r = i == face ? 5.f : 3.f;
                if (i == face && index(m.faces[i], j) == vertex)
                    d->AddCircle(pts[j], r + 3, IM_COL32_WHITE, 12, 1.5f);
                d->AddCircleFilled(pts[j], r + 1.5f, outline, 10);
                d->AddCircleFilled(pts[j], r, point, 10);
            }
        }
    };
    // Draw active pieces first in the budget, then the active face on top.
    int limit = io.BackendFlags & ImGuiBackendFlags_RendererHasVtxOffset ? 2400 : 155;
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < int(m.faces.size()) && drawn < limit; ++i)
            if (i != face && m.faces[i].material == material && bool(sel.mask[i]) == (pass == 0) &&
                (!s.isolate || sel.mask[i]) && valid(m, i))
                triangle(i);
    triangle(face);
    if (s.selecting) {
        auto a = screen(s.start);
        ImVec2 lo{std::min(a.x, cursor.x), std::min(a.y, cursor.y)},
            hi{std::max(a.x, cursor.x), std::max(a.y, cursor.y)};
        d->AddRectFilled(lo, hi, IM_COL32(58, 255, 200, 46));
        d->AddRect(lo, hi, mint, 0, 0, 1.7f);
    }
    if (aim) {
        d->AddCircle(cursor, 10, outline, 20, 4);
        d->AddCircle(cursor, 10, IM_COL32_WHITE, 20, 1.8f);
        d->AddCircleFilled(cursor, 2.4f, gold, 10);
    }
    d->PopClipRect();
    if (drawn >= limit)
        hint("Dense view. Zoom in to see every face.");
    else if (aim)
        hint("A select   D-pad nudge   LS pan   RS point   LT / RT zoom");
    else
        hint("Drag to move   Shift + drag to select   Right drag to pan   Wheel to zoom");
    ui::PopID();
    return changed;
}
#endif
} // namespace dkr::track_lab
