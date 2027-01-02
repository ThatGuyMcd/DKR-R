#include "workshop.hpp"
#include "props.hpp"
#include "prop_overrides.hpp"
#include "arena.hpp"
#include "import.hpp"
#include "scenery.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <fstream>
#include <map>
#include <set>
#include <json/json.hpp>

namespace dkr::track_lab {
namespace fs = std::filesystem;
using Json = nlohmann::json;
constexpr float pi = std::numbers::pi_v<float>;
Vec3 add(Vec3 a, Vec3 b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
Vec3 sub(Vec3 a, Vec3 b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
Vec3 scale(Vec3 a, float k) {
    return {a.x * k, a.y * k, a.z * k};
}
float length(Vec3 a) {
    return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z);
}
Vec3 unit(Vec3 a) {
    return scale(a, 1 / std::max(0.0001f, length(a)));
}
Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
namespace {
float dot(Vec3 a, Vec3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
std::uint32_t tint(std::uint32_t a, std::uint32_t b, float t) {
    std::uint32_t result = 0;
    for (unsigned shift = 0; shift < 32; shift += 8) {
        int c = int((a >> shift) & 255), d = int((b >> shift) & 255);
        result |= static_cast<std::uint32_t>(std::clamp(std::lround(c + (d - c) * t), 0l, 255l)) << shift;
    }
    return result;
}
int vert(Mesh& m, Vec3 pos, float u = 0, float v = 0, std::uint32_t rgba = 0xffffffff) {
    m.vertices.push_back({pos, u, v, rgba});
    return int(m.vertices.size() - 1);
}
void quad(Mesh& m, int a, int b, int c, int d, int material, int surface, unsigned flags = 0) {
    m.faces.push_back({a, b, c, material, surface, flags});
    m.faces.push_back({a, c, d, material, surface, flags});
}
void box(Mesh& m, Vec3 p, Vec3 r, int mat, int surface) {
    Vec3 o = sub(p, r);
    auto side = [&](Vec3 q, Vec3 u, Vec3 v) {
        auto begin = vert(m, q);
        vert(m, add(q, u), 1, 0);
        vert(m, add(add(q, u), v), 1, 1);
        vert(m, add(q, v), 0, 1);
        quad(m, begin, begin + 1, begin + 2, begin + 3, mat, surface);
    };
    Vec3 x{2 * r.x, 0, 0}, y{0, 2 * r.y, 0}, z{0, 0, 2 * r.z};
    side(o, y, x);
    side(add(o, z), x, y);
    side(o, x, z);
    side(add(o, y), z, x);
    side(o, z, y);
    side(add(o, x), y, z);
}
void make_tiles(Project& p, int style) {
    constexpr std::uint32_t colors[][4] = {{0xff644337, 0xfff9bd39, 0xff1baeff, 0xffa47545},
                                           {0xff755e4c, 0xffc99c39, 0xff1b61ff, 0xfff4bc67},
                                           {0xff4a344b, 0xff9643cb, 0xffaccf35, 0xff753d8b},
                                           {0xff544643, 0xff42beff, 0xff3541de, 0xff3b9b49}};
    auto c = colors[std::clamp(style, 0, 3)];
    p.tiles.resize(6);
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++) {
            int i = y * 32 + x;
            float grain = float((x * 51 + y * 37 + x * y * 41) % 43) / 720.0f;
            p.tiles[0].pixels[i] = tint(c[0], 0xffffffff, grain + ((x == 0 || x == 31) ? 0.12f : 0));
            p.tiles[1].pixels[i] = ((x + y) / 8) % 2 ? 0xffeffaff : c[2];
            p.tiles[2].pixels[i] = (y < 4 || y > 27) ? 0xffffffff : tint(c[1], 0xffffffff, grain);
            p.tiles[3].pixels[i] = tint(c[3], 0xffffffff, grain + float((x / 8 + y / 8) % 2) / 12);
            p.tiles[4].pixels[i] = ((x / 8 + y / 8) % 2) ? 0xff161a23 : 0xffffffff;
            p.tiles[5].pixels[i] = (y + std::abs(x - 16)) % 16 < 6 ? 0xfff0ffff : c[2];
        }
}
Vec3 curve(Vec3 a, Vec3 b, Vec3 c, Vec3 d, float t) {
    // Cubic Hermite interpolation with shared tangents at each anchor.
    auto t2 = t * t, t3 = t2 * t;
    return add(add(scale(b, 2 * t3 - 3 * t2 + 1), scale(c, 3 * t2 - 2 * t3)),
               add(scale(sub(c, a), 0.5f * (t3 - 2 * t2 + t)), scale(sub(d, b), 0.5f * (t3 - t2))));
}
void arena(Project& p) {
    auto& m = p.mesh;
    for (int z = -5; z < 5; z++)
        for (int x = -5; x < 5; x++) {
            int s = 0;
            if (p.mode == "eggs") {
                if (std::abs(x + .5f) < 1 && std::abs(z + .5f) < 1)
                    s = 5;
                for (auto& obj : p.objects)
                    if (obj.type == "nest" && std::abs(obj.pos.x / 400 - x - .5f) < 1 &&
                        std::abs(obj.pos.z / 400 - z - .5f) < 1)
                        s = 6 + obj.value;
            }
            Vec3 a{400.f * x, 0, 400.f * z};
            int i = vert(m, a);
            vert(m, add(a, {0, 0, 400}), 0, 1);
            vert(m, add(a, {400, 0, 400}), 1, 1);
            vert(m, add(a, {400, 0, 0}), 1, 0);
            int tile = s == 5 ? 4 : s > 5 ? 5 : (x + z) % 2 ? 0 : 3;
            if (p.mode == "bananas") {
                const auto center = add(a, {200, 0, 200});
                for (const auto& obj : p.objects)
                    if (obj.type == "deposit" && length(sub(center, obj.pos)) < 390)
                        tile = 4;
                if (length(center) < 400)
                    tile = 5;
            }
            quad(m, i, i + 1, i + 2, i + 3, tile, s);
        }
    for (int side : {-1, 1}) {
        for (int j = -1800; j <= 1800; j += 400) {
            box(m, {side * 2040.f, 145, float(j)}, {40, 145, 200}, 1, 0);
            box(m, {float(j), 145, side * 2040.f}, {200, 145, 40}, 1, 0);
        }
        if (p.mode == "battle") {
            box(m, {side * 860.f, 150, 0}, {160, 150, 400}, 2, 0);
            box(m, {0, 150, side * 860.f}, {400, 150, 160}, 2, 0);
        }
    }
}
} // namespace
Vec3 Point::forkShift(int k, int rings) const {
    int from = rings / 5;
    if (k <= from || k >= rings - from)
        return {};
    Vec3 start{};
    for (int j = 0; j <= 5; ++j) {
        if (j < 5 && !(forkPins & (1u << j)))
            continue;
        const int to = forkRing(j, rings);
        const Vec3 end = j == 5 ? Vec3{} : forkDelta[j];
        if (k <= to) {
            const float u = float(k - from) / float(to - from);
            return add(start, scale(sub(end, start), u * u * (3 - 2 * u)));
        }
        start = end;
        from = to;
    }
    return {};
}

void regenerate(Project& p) {
    const int count = int(p.route.size()), n = count * p.steps;
    if (count < 3 || n < 3 || n > 512 || p.across < 1 || p.across > 10)
        return;
    p.samples.clear();
    p.mesh = {};
    p.customMesh = false;
    // Redistribute the same gate budget across the closed curve. Keep each anchor,
    // including the finish line and the start of each surface, exactly once.
    std::vector<int> divisions(count, p.steps);
    if (p.adaptive && uses_gates(p)) {
        std::vector<float> weight(count);
        for (int i = 0; i < count; i++) {
            auto& a = p.route[(i + count - 1) % count];
            auto& b = p.route[i];
            auto& c = p.route[(i + 1) % count];
            auto& d = p.route[(i + 2) % count];
            Vec3 from = unit(sub(c.pos, a.pos)), to = unit(sub(d.pos, b.pos));
            float curvature = length(sub(from, to));
            float roll = std::abs(c.bank - b.bank) * pi / 180;
            float scaleFactor = std::max(1.f, (b.width + c.width) * .5f);
            weight[i] = std::max(1.f, length(sub(c.pos, b.pos))) + scaleFactor * (curvature + roll) +
                        std::abs(b.width - c.width) * .5f;
            divisions[i] = 1;
        }
        for (int j = count; j < n; j++) {
            int best = 0;
            for (int k = 1; k < count; k++)
                if (weight[k] / divisions[k] > weight[best] / divisions[best])
                    best = k;
            ++divisions[best];
        }
    }
    for (int i = 0; i < count; i++) {
        auto& b = p.route[i];
        auto& c = p.route[(i + 1) % count];
        for (int j = 0; j < divisions[i]; j++) {
            float t = float(j) / divisions[i];
            auto pos = curve(p.route[(i + count - 1) % count].pos, b.pos, c.pos, p.route[(i + 2) % count].pos, t);
            p.samples.push_back({pos, std::lerp(b.width, c.width, t), std::lerp(b.bank, c.bank, t), b.surface,
                                 std::lerp(b.laneOffset, c.laneOffset, t)});
            auto& ring = p.samples.back();
            ring.forkSide = b.forkSide;
            const auto& end = b.forkSide == c.forkSide ? c : b;
            ring.forkWidth = std::lerp(b.forkWidth, end.forkWidth, t);
            ring.forkGap = std::lerp(b.forkGap, end.forkGap, t);
            ring.forkRise = std::lerp(b.forkRise, end.forkRise, t);
        }
    }
    if (!uses_gates(p)) {
        arena(p);
        if (p.scenery)
            p.scenery = add_scenery(p, p.theme);
        return;
    }
    Mesh& m = p.mesh;
    // Parallel transport keeps the road frame defined even through the vertical sections of a loop.
    std::vector<Vec3> tangent(n), right(n);
    for (int i = 0; i < n; i++)
        tangent[i] = unit(sub(p.samples[(i + 1) % n].pos, p.samples[(i + n - 1) % n].pos));
    right[0] = unit(cross(tangent[0], {0, 1, 0}));
    if (length(right[0]) < .5f)
        right[0] = {1, 0, 0};
    auto next = [](Vec3 v, Vec3 a, Vec3 b) {
        Vec3 axis = cross(a, b);
        if (dot(a, b) < -.999f)
            return v;
        return unit(add(add(v, cross(axis, v)), scale(cross(axis, cross(axis, v)), 1 / (1 + dot(a, b)))));
    };
    for (int i = 1; i < n; i++)
        right[i] = next(right[i - 1], tangent[i - 1], tangent[i]);
    auto end = next(right.back(), tangent.back(), tangent[0]);
    float delta = std::atan2(dot(cross(end, right[0]), tangent[0]), dot(end, right[0]));
    const int stride = p.across + 3;
    float travel = 0;
    for (int i = 0; i <= n; i++) {
        auto& node = p.samples[i % n];
        auto dir = tangent[i % n];
        Vec3 side = right[i % n];
        float angle = node.bank * pi / 180 + delta * float(i % n) / n;
        side = add(scale(side, std::cos(angle)), scale(cross(dir, side), std::sin(angle)));
        Vec3 up = unit(cross(side, dir));
        if (i)
            travel += length(sub(node.pos, p.samples[i - 1].pos));
        for (int j = -1; j <= p.across + 1; j++) {
            bool wall = j < 0 || j > p.across;
            auto pos = add(node.pos, scale(side, (std::clamp(float(j) / p.across, 0.f, 1.f) - .5f) * node.width));
            if (wall)
                pos = add(pos, scale(up, 125));
            vert(m, pos, float(j), travel / 260);
        }
        if (!i)
            continue;
        for (int j = 0; j < stride - 1; j++) {
            bool wall = j == 0 || j == stride - 2;
            if (wall && !p.rails)
                continue;
            const auto& start = p.samples[i - 1];
            if (wall && start.forkSide == (j == 0 ? -1 : 1))
                continue;
            int k = (i - 1) * stride + j;
            int material = wall ? 1 : i == 1 ? 4 : start.surface == 3 ? 5 : p.roadMaterial;
            quad(m, k, k + 1, k + 1 + stride, k + stride, material, wall ? 0 : start.surface);
        }
    }
    // Keep the original checkpoint planes, start grid and AI line. Build the two
    // approach aprons from the exact banked edge vertices so their seams agree.
    // The viewport reads consecutive pairs of road vertices. Append the barriers
    // after every branch deck so a second branch keeps its original offsets.
    struct Barrier {
        Vec3 bottom, top;
        float v;
        int side;
    };
    std::vector<std::pair<Barrier, Barrier>> barriers;
    int anchor = 0, anchorRing = 0;
    for (int first = 0; first < n;) {
        while (anchor + 1 < count && anchorRing + divisions[anchor] <= first)
            anchorRing += divisions[anchor++];
        const int side = p.samples[first].forkSide;
        int end = first + 1;
        while (end < n && p.samples[end].forkSide == side)
            ++end;
        if (side) {
            const int edge = side < 0 ? 1 : stride - 2;
            const int segments = end - first;
            const int parts = std::max(1, (8 + segments - 1) / segments);
            const auto& branch = p.route[anchor];
            const int original = parts * segments;
            const int rings = branch.branchRings(original);
            const int apron = original / 5;
            const auto& bends = branch.bends;
            auto mouth = [&](int sample) {
                int i = first + sample / parts;
                auto at = [&](int index) {
                    auto lip = m.vertices[index * stride + edge].pos;
                    auto dir = unit(sub(lip, m.vertices[index * stride + edge - side].pos));
                    return add(lip, scale(dir, p.samples[index].forkWidth * .5f));
                };
                Vec3 start = at(i);
                return add(start, scale(sub(at(i + 1), start), float(sample % parts) / parts));
            };
            const auto entry = mouth(apron), exit = mouth(original - apron);
            std::array<Barrier, 3> prior{};
            int last = -1;
            float distance = 0;
            Vec3 previous{};
            for (int k = 0; k <= rings; ++k) {
                const float sample = k <= apron ? float(k)
                                     : k >= rings - apron
                                         ? float(original - (rings - k))
                                         : apron + float(k - apron) * (original - 2 * apron) / (rings - 2 * apron);
                const int i = first + std::min(int(sample) / parts, segments - 1);
                const float t = (sample - (i - first) * parts) / parts;
                auto between = [&](int j) {
                    const auto a = m.vertices[i * stride + j].pos;
                    return add(a, scale(sub(m.vertices[(i + 1) * stride + j].pos, a), t));
                };
                const auto& a = p.samples[i];
                const auto& b = i + 1 < end ? p.samples[i + 1] : a;
                const int join = std::min(k, rings - k);
                const float split = std::clamp(float(join - apron) / (rings * .5f - apron), 0.f, 1.f);
                const float blend = split * split * (3 - 2 * split);
                const auto lip = between(edge);
                const auto outward = unit(sub(lip, between(edge - side)));
                auto up = unit(sub(between(edge + side), lip));
                auto inner = add(lip, scale(outward, blend * std::lerp(a.forkGap, b.forkGap, t)));
                inner = add(inner, scale(up, blend * std::lerp(a.forkRise, b.forkRise, t)));
                inner = add(inner, p.route[anchor].forkShift(k, rings));
                const float width = std::lerp(a.forkWidth, b.forkWidth, t);
                auto outer = add(inner, scale(outward, width * std::min(1.f, float(join) / apron)));
                int tile = p.roadMaterial, surface = a.surface;
                if (!bends.empty()) {
                    int countB = int(bends.size());
                    int segment = std::clamp((k - apron - 1) / branch.branchSteps, 0, countB);
                    auto& left = bends[std::max(0, segment - 1)];
                    auto& rightB = bends[std::min(segment, countB - 1)];
                    tile = left.tile;
                    surface = left.surface;
                    if (join > apron) {
                        auto at = [&](int j) { return j < 0 ? entry : j >= countB ? exit : bends[j].pos; };
                        auto path = [&](float u) {
                            return curve(at(segment - 2), at(segment - 1), at(segment), at(segment + 1), u);
                        };
                        float u = float(k - apron - segment * branch.branchSteps) / branch.branchSteps;
                        auto dir = unit(sub(path(u + .001f), path(u - .001f)));
                        auto lateral = unit(cross(dir, {0, 1, 0}));
                        if (length(lateral) < .5f)
                            lateral = scale(outward, float(side));
                        float angle =
                            std::lerp(segment ? left.bank : 0.f, segment < countB ? rightB.bank : 0.f, u) * pi / 180;
                        lateral = add(scale(lateral, std::cos(angle)), scale(cross(dir, lateral), std::sin(angle)));
                        up = unit(cross(lateral, dir));
                        float w = std::lerp(segment ? left.width : branch.forkWidth,
                                            segment < countB ? rightB.width : p.route[anchor].forkWidth, u);
                        auto offset = scale(lateral, side * w * .5f);
                        inner = sub(path(u), offset);
                        outer = add(path(u), offset);
                    }
                }
                if (k)
                    distance += length(sub(inner, previous));
                previous = inner;
                if (p.rails || (!bends.empty() && branch.branchRails)) {
                    auto wall = [&](int lane, Vec3 base, int facing, bool enabled) {
                        Barrier current{base, add(base, scale(up, 125)), distance / 260, facing};
                        if (k && enabled)
                            barriers.emplace_back(prior[lane], current);
                        prior[lane] = current;
                    };
                    // Only the outer edge needs a wall while the roads share a seam.
                    const bool separated = k > apron && k <= rings - apron;
                    wall(0, outer, side, branch.branchRails);
                    wall(1, inner, -side, separated && branch.branchRails);
                    wall(2, lip, side, separated && p.rails);
                }
                int v = vert(m, side < 0 ? outer : inner, 0, distance / 260, 0xffe3adff);
                vert(m, side < 0 ? inner : outer, 1, distance / 260, 0xffe3adff);
                if (k > 1)
                    m.faces.push_back({last, last + 1, v + 1, tile, surface});
                if (k && k < rings)
                    m.faces.push_back({last, v + 1, v, tile, surface});
                last = v;
            }
        }
        first = end;
    }
    for (const auto& [a, b] : barriers) {
        // Match the winding, height and material of the main road walls.
        const bool left = a.side < 0;
        const int base = vert(m, left ? a.top : a.bottom, 0, a.v);
        vert(m, left ? a.bottom : a.top, 1, a.v);
        vert(m, left ? b.bottom : b.top, 1, b.v);
        vert(m, left ? b.top : b.bottom, 0, b.v);
        quad(m, base, base + 1, base + 2, base + 3, 1, 0);
    }
    if (p.scenery)
        p.scenery = add_scenery(p, p.theme);
}
Project starter(int preset, std::string id) {
    Project p{};
    p.id = std::move(id);
    static constexpr const char* titles[] = {"First lap",    "Glacier Run",  "Neon Switchback", "Fort Square",
                                             "Nest Gardens", "Blank canvas", "Orbit Pass",      "Banana Bank"};
    if (preset < 0 || preset >= int(std::size(titles)))
        preset = 0;
    p.name = titles[preset];
    p.description = "Made in Track Lab";
    p.mode = preset == 3 ? "battle" : preset == 4 ? "eggs" : preset == 7 ? "bananas" : "race";
    if (p.mode == "eggs") {
        p.defaultVehicle = 2;
        p.vehicles = 4;
    } else if (p.mode == "bananas") {
        p.vehicles = 3;
    }
    p.theme = preset == 6 ? 1 : preset % 4;
    p.scenery = preset == 1 || preset == 6;
    make_tiles(p, p.theme);
    const int count = preset == 2 ? 12 : 8;
    for (int i = 0; i < count; i++) {
        float t = 2 * pi * i / count;
        float r = p.mode == "race" ? 2200 : 1420;
        if (preset == 2)
            r += 540 * std::cos(3 * t);
        Vec3 v{float(r * std::cos(t)), preset == 1 ? 200 * std::sin(t * 2) : 0, -r * std::sin(t)};
        p.route.push_back({v, 760, preset == 1 ? -9.f : 0.f});
    }
    if (preset == 6) {
        // Taper the entry to keep the entire road within the loop trigger.
        // Ease lateral displacement at the tangent points so the kart can align.
        p.route.clear();
        constexpr float r = 560, shift = 500, exitX = 2600 - shift;
        auto point = [&](float x, float z, float width, int surface = 0) {
            p.route.push_back({{x, 0, z}, width, 0, surface});
        };
        point(2600, 2500, 680, 3);
        point(2600, 1300, 480, 3);
        point(2600, 560, 370);
        point(2600, 300, 350);
        point(2600, 0, 350);
        for (int i = 1; i <= 12; i++) {
            const float u = i / 12.f, t = 2 * pi * u;
            const float lateral = (u < .125f   ? 4 * u * u
                                   : u > .875f ? .875f - 4 * (1 - u) * (1 - u)
                                               : u - .0625f) /
                                  .875f;
            p.route.push_back({{2600 - shift * lateral, r * (1 - std::cos(t)), -r * std::sin(t)}, 350});
        }
        point(exitX, -300, 350);
        point(exitX, -560, 370);
        point(exitX, -1300, 480);
        point(exitX, -2300, 680);
        point(850, -3550, 720);
        point(-1650, -3200, 720);
        point(-2800, 0, 720);
        point(-1500, 3600, 720);
        point(950, 4650, 720);
        point(2250, 4280, 720);
        point(2600, 3680, 720);
        point(2600, 3170, 720);
        p.objects = {{"loop_in", {2600, 12, 510}}, {"loop_out", {exitX, 12, -410}}, {"zipper", {2600, 8, 1400}, 180}};
    }
    if (p.mode == "eggs") {
        for (int i = -1; i <= 1; i++)
            p.objects.push_back({"egg", {200.f * i, 25, 0}});
        for (int i = 0; i < 8; i++) {
            float t = i * pi / 4;
            p.objects.push_back({"balloon", {1000 * std::cos(t), 34, -1000 * std::sin(t)}, 0, i % 2 ? 0 : 2});
        }
        for (int i = 0; i < 4; i++)
            p.objects.push_back({"nest", {i % 2 ? 1200.f : -1200.f, 20, i / 2 ? 1200.f : -1200.f}, 0, i});
    }
    if (p.mode == "bananas") {
        // Each quarter of the arena ring starts at its bank. Keep the two
        // pickup lanes and the balloon node separate from those destinations.
        for (int i = 0; i < 8; ++i) {
            const auto anchor = p.route[i].pos;
            if (i % 2 == 0)
                p.objects.push_back({"deposit", add(anchor, {0, 12, 0}), 0, i / 2});
            else
                p.objects.push_back({"balloon", add(anchor, {0, 34, 0}), 0, (i / 2) % 2 ? 2 : 0});
            const float t = (i + .5f) * pi / 4;
            for (float radius : {1420.f, 520.f})
                p.objects.push_back({"banana", {radius * std::cos(t), 24, -radius * std::sin(t)}});
        }
    }
    regenerate(p);
    if (preset == 5) {
        p.mesh = {};
        p.customMesh = true;
    } else if (p.mode != "eggs" && preset != 6 && preset != 7) {
        for (int i = 0; i < count; i += 2) {
            auto a = p.route[i].pos;
            a.y += 44;
            p.objects.push_back({i % 4 ? "balloon" : "banana", a, 0, i % 4});
        }
    }
    return p;
}
namespace {
// Preserve the actual model when changing rules. Seed objectives on the
// existing route, then let the creator refine them in the Objects stage.
void seed_banks(Project& p) {
    const auto nodes = arena_route(p);
    if (nodes.size() < 4)
        return;
    for (int i = 0; i < 4; ++i)
        p.objects.push_back({"deposit", nodes[i * nodes.size() / 4].pos, 0, i});
    // Supply a full set of respawning pickups even if the old race only had
    // a couple. Never stack new ones on a bank or another collectable.
    const auto count = std::min<size_t>(12, nodes.size());
    for (size_t i = 0; i < count; ++i) {
        auto pos = nodes[(2 * i + 1) * nodes.size() / (2 * count)].pos;
        pos.y += 12;
        if (std::none_of(p.objects.begin(), p.objects.end(), [&](const Object& o) {
                return (o.type == "deposit" || o.type == "banana" || o.type == "balloon") &&
                       length(sub(pos, o.pos)) < 180;
            }))
            p.objects.push_back({"banana", pos});
    }
}

// Pick an upward-facing triangle near each proposed objective. Existing
// painted egg surfaces take priority. Leave specials (boosts, water, etc.)
// alone and report any missing pads in Check instead of guessing a floor.
Vec3 egg_floor(Project& p, Vec3 target, int surface) {
    struct Candidate {
        int face;
        Vec3 center;
    };
    std::vector<Candidate> candidates;
    bool painted = false;
    for (int i = 0; i < int(p.mesh.faces.size()); ++i) {
        const auto& f = p.mesh.faces[i];
        if (f.surface != surface && f.surface != 0)
            continue;
        auto a = p.mesh.vertices.at(f.a).pos, b = p.mesh.vertices.at(f.b).pos, c = p.mesh.vertices.at(f.c).pos;
        if (unit(cross(sub(b, a), sub(c, a))).y < .75f)
            continue;
        painted |= f.surface == surface;
        candidates.push_back({i, scale(add(a, add(b, c)), 1.f / 3)});
    }
    float closest = 1e6f;
    Vec3 floor = target;
    for (const auto& candidate : candidates) {
        if (painted && p.mesh.faces[candidate.face].surface != surface)
            continue;
        float distance = length(sub(candidate.center, target));
        if (distance < closest) {
            closest = distance;
            floor = candidate.center;
        }
    }
    if (!painted)
        for (const auto& candidate : candidates) {
            auto d = sub(candidate.center, floor);
            if (std::abs(d.y) < 75 && length(d) < 340)
                p.mesh.faces[candidate.face].surface = surface;
        }
    return floor;
}

void seed_eggs(Project& p) {
    Vec3 middle{};
    for (const auto& s : p.samples)
        middle = add(middle, s.pos);
    middle = scale(middle, 1.f / p.samples.size());
    const auto source = egg_floor(p, middle, 5);
    for (int i = -1; i <= 1; ++i)
        p.objects.push_back({"egg", add(source, {i * 44.f, 25, 0})});
    for (int i = 0; i < 4; ++i) {
        auto target = p.samples[(2 * i + 1) * p.samples.size() / 8].pos;
        auto pad = egg_floor(p, target, 6 + i);
        p.objects.push_back({"nest", add(pad, {0, 20, 0}), 0, i});
    }
}
} // namespace

bool change_mode(Project& p, const std::string& mode, std::string& message) {
    if (!valid_mode(mode) || (mode == "boss" && boss_vehicle(p.boss) < 0)) {
        message = "Choose a game mode and a valid setup.";
        return false;
    }
    if (mode == p.mode)
        return true;
    if (p.samples.size() < 4) {
        message = "Add four route points before changing mode.";
        return false;
    }
    Project next = p;
    next.mode = mode;
    if (mode == "boss") {
        next.defaultVehicle = boss_vehicle(p.boss);
        next.vehicles = 1 << next.defaultVehicle;
    }
    next.customMesh = true;
    next.sourceStructure.clear();
    next.sourceCollectables.clear();
    std::erase_if(next.objects, [&](const Object& o) {
        if (o.type == "start")
            return start_slots(p) != start_slots(next) || p.mode == "eggs" || mode == "eggs";
        if (o.type == "node")
            return !arena_nodes(next);
        if (o.type == "loop_in" || o.type == "loop_out" || o.type == "checkpoint")
            return !uses_gates(next);
        return o.type == "deposit" || o.type == "egg" || o.type == "nest";
    });
    if (arena_nodes(next) && p.mode == "bananas")
        for (auto& o : next.objects)
            if (o.type == "node" && o.value >= 4)
                o.value = 0;
    if (mode == "eggs")
        seed_eggs(next);
    else if (mode == "bananas")
        seed_banks(next);
    if ((mode == "eggs" || arena_nodes(next)) &&
        std::none_of(next.objects.begin(), next.objects.end(), [](const Object& o) { return o.type == "balloon"; })) {
        for (int i = 0; i < 4; ++i) {
            auto pos = next.samples[(2 * i + 1) * next.samples.size() / 8].pos;
            next.objects.push_back({"balloon", add(pos, {0, 34, 0}), 0, i % 2 ? 0 : 2});
        }
    }
    if (next.objects.size() > 512) {
        message = "Free up space for the new objectives. Keep the total under 513 objects.";
        return false;
    }
    p = std::move(next);
    message = std::string(mode_name(p.mode)) + " ready to edit. Check starts, AI and objectives before driving.";
    if (mode == "eggs")
        message = "Check the egg source, nests and matching floor surfaces before driving.";
    if (mode == "hub")
        message = "Offline free drive. Use Exit ROM to leave.";
    return true;
}

bool operate(Project& p, int index, Operation op, float amount, Vec3 center) {
    auto& m = p.mesh;
    if (m.vertices.size() > 90000 || m.faces.size() > 62000 || !std::isfinite(amount))
        return false;
    if (op == Operation::Box) {
        box(m, center, {amount, amount, amount}, p.roadMaterial, 0);
        p.customMesh = true;
        return true;
    }
    if (index < 0 || index >= int(m.faces.size()))
        return false;
    auto f = m.faces[index];
    auto a = m.vertices.at(f.a), b = m.vertices.at(f.b), c = m.vertices.at(f.c);
    auto normal = unit(cross(sub(b.pos, a.pos), sub(c.pos, a.pos)));
    auto mid = scale(add(a.pos, add(b.pos, c.pos)), 1.f / 3);
    if (op == Operation::Delete)
        m.faces.erase(m.faces.begin() + index);
    else if (op == Operation::Flip)
        std::swap(m.faces[index].a, m.faces[index].c);
    else if (op == Operation::Divide) {
        int i = vert(m, mid, (a.u + b.u + c.u) / 3, (a.v + b.v + c.v) / 3,
                     tint(tint(a.color, b.color, .5f), c.color, 1.f / 3));
        m.faces[index].c = i;
        m.faces.push_back({f.b, f.c, i, f.material, f.surface, f.renderFlags});
        m.faces.push_back({f.c, f.a, i, f.material, f.surface, f.renderFlags});
    } else if (op == Operation::ProjectUV) {
        for (int i : {f.a, f.b, f.c}) {
            auto& v = m.vertices[i];
            v.u = v.pos.x / amount;
            v.v = v.pos.z / amount;
        }
    } else if (op == Operation::Merge) {
        // Weld coincident vertices only. Keep different textures and colours at intentional seams.
        std::map<std::tuple<long, long, long, float, float, std::uint32_t>, int> lookup;
        std::vector<Vertex> kept;
        auto collapse = [&](int& i) {
            auto v = m.vertices.at(i);
            auto [it, added] = lookup.emplace(
                std::make_tuple(std::lround(v.pos.x), std::lround(v.pos.y), std::lround(v.pos.z), v.u, v.v, v.color),
                int(kept.size()));
            if (added)
                kept.push_back(v);
            i = it->second;
        };
        for (auto& t : m.faces) {
            collapse(t.a);
            collapse(t.b);
            collapse(t.c);
        }
        m.vertices = std::move(kept);
    } else if (op == Operation::Smooth) {
        for (int i : {f.a, f.b, f.c}) {
            std::set<int> ring;
            for (auto t : m.faces)
                if (t.a == i || t.b == i || t.c == i)
                    ring.insert({t.a, t.b, t.c});
            Vec3 average{};
            for (int j : ring)
                average = add(average, m.vertices[j].pos);
            m.vertices[i].pos = add(scale(m.vertices[i].pos, .75f), scale(average, .25f / ring.size()));
        }
    } else {
        int idx = int(m.vertices.size());
        for (auto v : {a, b, c}) {
            v.pos =
                op == Operation::Inset ? add(scale(mid, .32f), scale(v.pos, .68f)) : add(v.pos, scale(normal, amount));
            m.vertices.push_back(v);
        }
        Face top{idx, idx + 1, idx + 2, f.material, f.surface, f.renderFlags};
        if (op == Operation::Duplicate)
            m.faces.push_back(top);
        else {
            m.faces[index] = top;
            quad(m, f.a, f.b, idx + 1, idx, f.material, f.surface, f.renderFlags);
            quad(m, f.b, f.c, idx + 2, idx + 1, f.material, f.surface, f.renderFlags);
            quad(m, f.c, f.a, idx, idx + 2, f.material, f.surface, f.renderFlags);
        }
    }
    p.customMesh = true;
    return true;
}
bool brush(Project& p, int face, Vec3 center, float radius, float strength, std::uint32_t ink, bool visibleOnly) {
    auto& m = p.mesh;
    if (face < 0 || face >= int(m.faces.size()) || radius <= 0)
        return false;
    auto f = m.faces[face];
    std::vector<bool> allowed(m.vertices.size(), !visibleOnly);
    if (visibleOnly) {
        auto a = m.vertices[f.a].pos;
        auto normal = unit(cross(sub(m.vertices[f.b].pos, a), sub(m.vertices[f.c].pos, a)));
        for (auto t : m.faces)
            if (t.surface == f.surface && t.material == f.material) {
                for (int i : {t.a, t.b, t.c})
                    if (std::abs(dot(sub(m.vertices[i].pos, a), normal)) < std::min(28.f, radius * .15f))
                        allowed[i] = true;
            }
    }
    bool changed = false;
    for (size_t i = 0; i < m.vertices.size(); i++)
        if (allowed[i]) {
            auto& v = m.vertices[i];
            float t = 1 - length(sub(center, v.pos)) / radius;
            if (t > 0) {
                auto c = tint(v.color, ink, t * strength);
                changed |= v.color != c;
                v.color = c;
            }
        }
    p.customMesh |= changed;
    return changed;
}
void paint_tile(Tile& tile, int x, int y, int size, std::uint32_t ink, bool flood) {
    if (x < 0 || y < 0 || x >= 32 || y >= 32)
        return;
    auto& pix = tile.pixels;
    if (flood) {
        auto old = pix[y * 32 + x];
        if (old == ink)
            return;
        tile.edit_pixels();
        std::vector<int> fill{y * 32 + x};
        while (!fill.empty()) {
            int i = fill.back();
            fill.pop_back();
            if (pix[i] != old)
                continue;
            pix[i] = ink;
            // The pencil wraps at tile boundaries. Fill follows the same neighbours.
            fill.push_back(i % 32 ? i - 1 : i + 31);
            fill.push_back(i % 32 == 31 ? i - 31 : i + 1);
            fill.push_back((i + 992) % 1024);
            fill.push_back((i + 32) % 1024);
        }
    } else {
        size = std::clamp(size, 0, 31);
        for (int j = -size; j <= size; j++)
            for (int i = -size; i <= size; i++)
                if (i * i + j * j <= size * size) {
                    auto& pixel = pix[((y + j + 32) % 32) * 32 + (x + i + 32) % 32];
                    if (pixel != ink) {
                        tile.edit_pixels();
                        pixel = ink;
                    }
                }
    }
}
bool parse_colour(std::string_view text, std::uint32_t& result) {
    if (text.starts_with('#'))
        text.remove_prefix(1);
    if (text.size() != 6 && text.size() != 8)
        return false;
    std::uint32_t rgba = text.size() == 6 ? 0xff000000 : 0;
    for (size_t i = 0; i < text.size(); i++) {
        char c = text[i];
        unsigned value;
        if (c >= '0' && c <= '9')
            value = c - '0';
        else if (c >= 'a' && c <= 'f')
            value = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F')
            value = c - 'A' + 10;
        else
            return false;
        rgba |= value << ((i / 2) * 8 + (i % 2 ? 0 : 4));
    }
    result = rgba;
    return true;
}
void tile_line(Tile& tile, int x, int y, int endX, int endY, int size, std::uint32_t ink) {
    if (std::min({x, y, endX, endY}) < 0 || std::max({x, y, endX, endY}) >= 32)
        return;
    int dx = std::abs(endX - x), dy = -std::abs(endY - y);
    const int stepX = x < endX ? 1 : -1, stepY = y < endY ? 1 : -1;
    int error = dx + dy;
    while (true) {
        paint_tile(tile, x, y, size, ink);
        if (x == endX && y == endY)
            break;
        int e = 2 * error;
        if (e >= dy) {
            error += dy;
            x += stepX;
        }
        if (e <= dx) {
            error += dx;
            y += stepY;
        }
    }
}
bool valid_slug(std::string_view id) {
    if (id.empty() || id.size() > 48 || id.front() == '-' || id.back() == '-')
        return false;
    for (char c : id)
        if (!(c >= 'a' && c <= 'z') && !(c >= '0' && c <= '9') && c != '-')
            return false;
    if (id == "con" || id == "prn" || id == "aux" || id == "nul")
        return false;
    return !(id.size() == 4 && (id.starts_with("com") || id.starts_with("lpt")) && id.back() >= '0' &&
             id.back() <= '9');
}
std::vector<Issue> inspect(const Project& p) {
    std::vector<Issue> result;
    auto addIssue = [&](bool block, std::string s, int i = -1) { result.push_back({block, std::move(s), i}); };
    if (!valid_slug(p.id) || p.name.empty())
        addIssue(true, "Give the course a name and a valid ID.");
    if (!valid_mode(p.mode))
        addIssue(true, "Choose a supported game mode.");
    if (!valid_vehicles(p))
        addIssue(true, p.mode == "boss" ? "Choose a boss setup and its matching vehicle."
                                        : "Enable at least one vehicle and choose one of them as the default.");
    if (p.mode == "eggs" && (p.vehicles & 3))
        addIssue(false, "Egg AI was designed for planes. Keep eggs, balloons and nests low for ground vehicles.");
    if (arena_nodes(p) && (p.vehicles & 4))
        addIssue(false, "Arena AI follows ground nodes. Test plane access to pickups and targets at low altitude.");
    if ((p.vehicles & 6) &&
        std::any_of(p.objects.begin(), p.objects.end(), [](const Object& o) { return o.type == "loop_in"; }))
        addIssue(false, "Loops use car handling. Test the entrance and exit in every allowed vehicle.");
    if (p.mesh.faces.empty())
        addIssue(true, "Add road faces or generate a road from the route.");
    size_t triangles = p.mesh.faces.size(), vertices = p.mesh.vertices.size();
    size_t unresolved = 0;
    for (const auto& item : p.instances) {
        auto model = find_prop(p, item.model);
        if (!model || (model->romIndex < 0 && model->mesh.faces.empty()))
            ++unresolved;
        else {
            triangles += model->mesh.faces.size();
            vertices += model->mesh.vertices.size();
        }
    }
    if (unresolved)
        addIssue(true, std::to_string(unresolved) +
                           " missing scenery copies. Replace or delete them under Objects > Scenery.");
    if (vertices > 200000)
        addIssue(true, "Reduce the compiled scene by " + std::to_string(vertices - 200000) + " vertices.");
    if (!unresolved && vertices <= 200000 && triangles <= 24576 && !p.instances.empty()) {
        try {
            Project preview;
            preview.tiles = p.tiles;
            if (std::any_of(p.models.begin(), p.models.end(), [](const auto& m) { return m.spriteIndex >= 0; })) {
                auto local = p;
                prepare_race_sprites(local);
                preview.mesh = scene_mesh(local);
                preview.tiles = std::move(local.tiles);
            } else
                preview.mesh = scene_mesh(p);
            bind_prop_colours(preview, p.mesh.faces.size());
        } catch (const std::exception& e) {
            addIssue(true, e.what());
        }
    }
    if (triangles > 24576)
        addIssue(true, "Reduce course and scenery by " + std::to_string(triangles - 24576) + " triangles.");
    if (triangles > 3500)
        addIssue(false, "Dense mesh. Watch segment and memory limits at export.");
    if (p.laps < 1 || p.laps > 5)
        addIssue(true, "Choose between 1 and 5 laps.");
    if (p.objects.size() > 512)
        addIssue(true, "Keep 512 objects or fewer.");
    if (p.samples.size() < 4 || p.samples.size() > 4096)
        addIssue(true, "Make a closed route with at least four samples.");
    const bool originalMaps = reuse_maps(p);
    std::vector<Vec3> manual;
    int starts = 0;
    const int slots = start_slots(p);
    std::set<int> assigned;
    for (const auto& o : p.objects) {
        if ((uses_gates(p) && o.type == "checkpoint") || (arena_nodes(p) && o.type == "node"))
            manual.push_back(o.pos);
        if (o.type == "start") {
            ++starts;
            if (o.value >= 0 && o.value < slots)
                assigned.insert(o.value);
        }
    }
    if (!originalMaps) {
        const auto gates = manual.empty() ? p.samples.size() : manual.size();
        if ((uses_gates(p) || arena_nodes(p)) && (gates < 4 || gates > 127))
            addIssue(true, arena_nodes(p) ? "Use 4 to 127 arena nodes." : "Use 4 to 127 gates.");
        if (p.mode == "bananas") {
            std::array<int, 4> banks;
            const auto error = deposit_nodes(p, banks);
            if (!error.empty())
                addIssue(true, error);
        }
        if (arena_nodes(p) &&
            std::none_of(p.objects.begin(), p.objects.end(), [](const Object& o) { return o.type == "balloon"; }))
            addIssue(false, "Place weapon balloons near AI nodes so opponents can find them.");
        for (const auto& o : p.objects) {
            if ((o.type == "node" && !arena_nodes(p)) ||
                ((o.type == "checkpoint" || o.type == "loop_in" || o.type == "loop_out") && !uses_gates(p)) ||
                ((o.type == "egg" || o.type == "nest") && p.mode != "eggs") ||
                (o.type == "deposit" && p.mode != "bananas")) {
                addIssue(true, "Remove the " + o.type + " object or change to its game mode.");
                break;
            }
            if (o.type == "zipper" && (o.value < 0 || o.value > 2)) {
                addIssue(true, "Choose Ground, Water or Air for each zipper.");
                break;
            }
        }
        if (starts && starts != slots)
            addIssue(true, "Place all " + std::to_string(slots) + " starts or remove them for an automatic grid.");
        else if (starts && assigned.size() != size_t(slots))
            addIssue(true, "Each racer needs a different start slot.");
    }
    if (p.mode == "eggs") {
        if (std::none_of(p.objects.begin(), p.objects.end(), [](auto& o) { return o.type == "balloon"; }))
            addIssue(true, "Place a weapon balloon. Egg AI needs one to keep playing.");
        bool egg = false;
        int nests = 0;
        std::set<int> nest;
        for (auto& o : p.objects) {
            egg |= o.type == "egg";
            if (o.type == "nest") {
                ++nests;
                nest.insert(o.value);
            }
        }
        if (!originalMaps && (!egg || nests != 4 || nest != std::set<int>{0, 1, 2, 3}))
            addIssue(true, "Place at least one egg source and four different nests.");
        for (int k = 5; k <= 9; ++k)
            if (std::none_of(p.mesh.faces.begin(), p.mesh.faces.end(), [&](const Face& f) { return f.surface == k; }))
                addIssue(!originalMaps, k == 5 ? "Paint an egg source surface."
                                               : "Paint the surface for nest " + std::to_string(k - 5) + ".");
    }
    for (auto& v : p.mesh.vertices)
        if (std::max({std::abs(v.pos.x), std::abs(v.pos.y), std::abs(v.pos.z)}) > 32767) {
            addIssue(true, "A vertex is outside the game world. Move it closer.");
            break;
        }
    auto rounded = [](Vec3 v) { return Vec3{std::round(v.x), std::round(v.y), std::round(v.z)}; };
    int thin = 0, flat = 0;
    int firstThin = -1, firstFlat = -1;
    for (int i = 0; i < int(p.mesh.faces.size()); i++) {
        auto f = p.mesh.faces[i];
        if (f.surface == 255)
            continue;
        auto a = rounded(p.mesh.vertices.at(f.a).pos), b = rounded(p.mesh.vertices.at(f.b).pos),
             c = rounded(p.mesh.vertices.at(f.c).pos);
        float area = length(cross(sub(b, a), sub(c, a)));
        float x = length(sub(b, a)), y = length(sub(c, b)), z = length(sub(a, c));
        if (area == 0) {
            if (!flat++)
                firstFlat = i;
        } else if (area / std::max({x * y, y * z, x * z}) < std::sin(pi / 36)) {
            if (!thin++)
                firstThin = i;
        }
    }
    if (flat)
        addIssue(true,
                 (flat == 1 ? "One face collapses" : std::to_string(flat) + " faces collapse") +
                     " in game coordinates. Move a corner or remove the face.",
                 firstFlat);
    if (thin)
        addIssue(false,
                 (thin == 1 ? "One thin triangle" : std::to_string(thin) + " thin triangles") +
                     " below 5 degrees. Inspect in wire view.",
                 firstThin);
    if (uses_gates(p)) {
        auto pos = [&](size_t i) { return manual.empty() ? p.samples[i].pos : manual[i]; };
        const auto n = manual.empty() ? p.samples.size() : manual.size();
        bool overlap = false, steep = false;
        for (size_t i = 0; i < n; ++i) {
            auto d = sub(pos((i + 1) % n), pos(i));
            overlap |= length(d) < 10;
            steep |= std::abs(d.y) > length(d) * .55f;
        }
        if (overlap)
            addIssue(!originalMaps, "Two gates overlap. Check their positions in AI.");
        if (steep)
            addIssue(false, "Steep road. Verify loop surfaces, wheel contact and camera in the game.");
    }
    return result;
}
void History::record(const Project& p, std::string action) {
    size_t cost = p.mesh.vertices.size() + p.mesh.faces.size() + p.instances.size();
    for (const auto& model : p.models)
        cost += model.mesh.vertices.size() + model.mesh.faces.size();
    while (past.size() >= 40 || (!past.empty() && past.size() * cost > 800000))
        past.pop_front();
    past.push_back({std::move(action), p});
    future.clear();
}
bool History::step(Project& p, bool redo) {
    auto& from = redo ? future : past;
    auto& to = redo ? past : future;
    if (from.empty())
        return false;
    to.push_back({from.back().name, std::move(p)});
    p = std::move(from.back().data);
    from.pop_back();
    return true;
}
namespace {
Json encode(const Project& p) {
    Json data = {{"schema", 1},
                 {"id", p.id},
                 {"name", p.name},
                 {"author", p.author},
                 {"description", p.description},
                 {"laps", p.laps},
                 {"steps", p.steps},
                 {"lanes", p.lanes},
                 {"rails", p.rails},
                 {"mode", p.mode},
                 {"defaultVehicle", p.defaultVehicle},
                 {"vehicles", p.vehicles},
                 {"boss", p.boss},
                 {"textureSides", int(p.textureSides)},
                 {"music", p.music},
                 {"lesson", p.lesson},
                 {"material", p.roadMaterial},
                 {"song", p.musicId},
                 {"manual", p.customMesh},
                 {"scenery", p.scenery},
                 {"theme", p.theme},
                 {"across", p.across},
                 {"header", p.sourceHeader},
                 {"originalSong", p.sourceMusic},
                 {"source", p.base},
                 {"structure", p.sourceStructure},
                 {"collectables", p.sourceCollectables},
                 {"route", Json::array()},
                 {"samples", Json::array()},
                 {"objects", Json::array()},
                 {"vertices", Json::array()},
                 {"faces", Json::array()},
                 {"tiles", Json::array()}};
    if (std::any_of(p.tiles.begin(), p.tiles.end(), [](const Tile& t) { return !t.objMaterial.empty(); }))
        for (const auto& tile : p.tiles)
            data["objMaterials"].push_back(tile.objMaterial);
    data["adaptive"] = p.adaptive;
    data["palette"] = p.palette;
    auto points = [&](const char* key, const std::vector<Point>& pts) {
        for (auto& v : pts) {
            Json row = Json::array({v.pos.x, v.pos.y, v.pos.z, v.width, v.bank, v.surface, v.laneOffset});
            if (v.forkSide)
                row = Json::array({v.pos.x, v.pos.y, v.pos.z, v.width, v.bank, v.surface, v.laneOffset, v.forkSide,
                                   v.forkWidth, v.forkGap, v.forkRise});
            if (v.forkSide && v.forkPins) {
                Json pins = Json::array();
                for (unsigned slot = 0; slot < 5; ++slot) {
                    const auto d = v.forkDelta[slot];
                    if (v.forkPins & (1u << slot))
                        pins.push_back(Json::array({slot, d.x, d.y, d.z}));
                }
                row.push_back(std::move(pins));
            }
            data[key].push_back(std::move(row));
        }
    };
    for (size_t i = 0; i < p.route.size(); ++i) {
        const auto& b = p.route[i];
        if (!b.forkSide || b.bends.empty())
            continue;
        Json bends = Json::array();
        for (const auto& v : b.bends)
            bends.push_back(Json::array({v.pos.x, v.pos.y, v.pos.z, v.width, v.bank, v.surface, v.laneOffset, v.tile}));
        data["branches"].push_back(Json::array({i, b.branchAI, b.branchRails, b.branchSteps, bends, b.dynamicAI,
                                                b.preference, b.difficulty, b.aiVehicles}));
    }
    points("route", p.route);
    points("samples", p.samples);
    for (auto& v : p.mesh.vertices)
        data["vertices"].push_back(Json::array({v.pos.x, v.pos.y, v.pos.z, v.u, v.v, v.color}));
    for (auto& f : p.mesh.faces)
        data["faces"].push_back(Json::array({f.a, f.b, f.c, f.material, f.surface, f.renderFlags}));
    if (!p.models.empty() || !p.instances.empty()) {
        data["schema"] = 2;
        auto& models = data["models"] = Json::array();
        auto& instances = data["instances"] = Json::array();
        for (const auto& model : p.models) {
            auto& pivot = model.pivot;
            Json item{{"id", model.id},
                      {"name", model.name},
                      {"pivot", {pivot.x, pivot.y, pivot.z}},
                      {"revision", model.revision},
                      {"favourite", model.favourite}};
            if (model.billboard)
                item["billboard"] = true;
            if (model.spriteIndex != -1) {
                prop_overrides::check(model.billboard && model.spriteIndex >= 0 && model.spriteIndex < 193 &&
                                      model.romIndex == -1);
                data["schema"] = 3;
                item["spriteIndex"] = model.spriteIndex;
            }
            if (model.romIndex != -1) {
                prop_overrides::check(model.romIndex >= 0 && model.romIndex < 390);
                data["schema"] = 3;
                item["romIndex"] = model.romIndex;
                auto edits = prop_overrides::encode(model);
                if (!edits.is_null()) {
                    prop_overrides::validate(edits, p.tiles.size());
                    item["edits"] = std::move(edits);
                }
                models.push_back(std::move(item));
                continue;
            }
            prop_overrides::check(!model.original && model.pendingEdits.empty());
            item["vertices"] = Json::array();
            item["faces"] = Json::array();
            for (auto& v : model.mesh.vertices)
                item["vertices"].push_back({v.pos.x, v.pos.y, v.pos.z, v.u, v.v, v.color});
            for (auto& f : model.mesh.faces) {
                if (f.renderFlags & localPropTexture)
                    prop_overrides::check(model.spriteIndex >= 0 && f.material == 0);
                item["faces"].push_back({f.a, f.b, f.c, f.material, f.surface, f.renderFlags});
            }
            models.push_back(std::move(item));
        }
        for (const auto& i : p.instances)
            instances.push_back({i.model, i.pos.x, i.pos.y, i.pos.z, i.rotation.x, i.rotation.y, i.rotation.z,
                                 i.scale.x, i.scale.y, i.scale.z, i.group, i.material, i.surface});
    }
    for (auto& o : p.objects)
        data["objects"].push_back(Json::array({o.type, o.pos.x, o.pos.y, o.pos.z, o.yaw, o.value}));
    for (auto& t : p.tiles) {
        data["tiles"].push_back(t.pixels);
        data["tileSides"].push_back(int(t.textureSides));
        data["hd"].push_back(t.hdPath);
        data["baseTextures"].push_back(t.sourceTexture);
    }
    for (const auto& code : p.includedCodes)
        data["includedCodes"].push_back({{"digest", code.digest}, {"settings", Json::parse(code.settings)}});
    return data;
}
void require(bool valid) {
    if (!valid)
        throw std::runtime_error("The project has incomplete or unsupported data. The open draft is safe.");
}
Project decode(const Json& j) {
    require(j.at("schema") == 1 || j.at("schema") == 2 || j.at("schema") == 3);
    Project p;
    if (j.contains("includedCodes")) {
        const auto& codes = j.at("includedCodes");
        require(codes.is_array() && codes.size() <= 8);
        for (const auto& entry : codes) {
            const auto digest = entry.at("digest").get<std::string>();
            const auto& settings = entry.at("settings");
            require(entry.size() == 2 && digest.size() == 64 &&
                    digest.find_first_not_of("0123456789abcdef") == digest.npos && settings.is_object() &&
                    settings.dump().size() <= 65536);
            require(std::none_of(p.includedCodes.begin(), p.includedCodes.end(),
                                 [&](const auto& row) { return row.digest == digest; }));
            p.includedCodes.push_back({digest, settings.dump()});
        }
    }
    j.at("id").get_to(p.id);
    j.at("name").get_to(p.name);
    j.at("author").get_to(p.author);
    j.at("description").get_to(p.description);
    j.at("mode").get_to(p.mode);
    const int sides = j.value("textureSides", int(TextureSides::Both));
    require(sides >= 0 && sides <= int(TextureSides::Original));
    p.textureSides = static_cast<TextureSides>(sides);
    j.at("music").get_to(p.music);
    j.at("source").get_to(p.base);
    p.sourceHeader = j.value("header", std::vector<std::uint8_t>{});
    p.sourceMusic = j.value("originalSong", std::string{});
    p.sourceStructure = j.value("structure", std::vector<std::uint8_t>{});
    p.sourceCollectables = j.value("collectables", std::vector<std::uint8_t>{});
    p.laps = j.at("laps");
    p.steps = j.at("steps");
    p.lanes = j.at("lanes");
    p.rails = j.at("rails");
    p.lesson = j.at("lesson");
    p.roadMaterial = j.at("material");
    p.musicId = j.at("song");
    p.customMesh = j.at("manual");
    p.scenery = j.value("scenery", false);
    p.adaptive = j.value("adaptive", false);
    p.palette = j.value("palette", std::vector<std::uint32_t>{});
    require(p.palette.size() <= 256);
    p.theme = j.at("theme");
    p.across = j.at("across");
    require(valid_slug(p.id) && p.name.size() <= 160 && p.author.size() <= 400 && p.description.size() <= 4096);
    require(p.steps >= 1 && p.steps <= 32 && p.across >= 1 && p.across <= 10 && p.lesson >= 0 && p.lesson <= 9);
    require(valid_mode(p.mode));
    if (j.contains("boss"))
        require(j.at("boss").is_number_integer() && j.at("boss") >= 0 && j.at("boss") <= 9);
    p.boss = j.value("boss", 0);
    // Old projects only recorded the mode. An imported course can still
    // recover its complete selection from the original level header.
    if (j.contains("vehicles") || j.contains("defaultVehicle") || p.mode == "boss") {
        for (auto key : {"vehicles", "defaultVehicle"})
            require(j.at(key).is_number_integer() && j.at(key) >= 0 && j.at(key) <= 7);
        p.defaultVehicle = j.at("defaultVehicle");
        p.vehicles = j.at("vehicles");
        require(valid_vehicles(p));
    } else {
        if (p.sourceHeader.size() == 200) {
            p.defaultVehicle = p.sourceHeader[0x4d];
            p.vehicles = p.sourceHeader[0x4e];
        }
        if (p.sourceHeader.size() != 200 || !valid_vehicles(p)) {
            p.defaultVehicle = p.mode == "eggs" ? 2 : 0;
            p.vehicles = 1 << p.defaultVehicle;
        }
    }
    auto pos = [](const Json& a, int i = 0) {
        Vec3 v{a.at(i), a.at(i + 1), a.at(i + 2)};
        require(length(v) < 150000);
        return v;
    };
    auto points = [&](const char* key, std::vector<Point>& out) {
        for (auto& a : j.at(key)) {
            Point v{pos(a), a.at(3), a.at(4), a.at(5), a.at(6)};
            if (a.size() > 7) {
                require((a.size() == 11 || a.size() == 12) && a.at(7).is_number_integer() &&
                        (a.at(7) == 1 || a.at(7) == -1));
                if (a.size() == 12) {
                    require(a.at(11).is_array() && a.at(11).size() <= 5);
                    for (const auto& pin : a.at(11)) {
                        require(pin.is_array() && pin.size() == 4 && pin.at(0).is_number_integer() && pin.at(0) >= 0 &&
                                pin.at(0) < 5);
                        const unsigned slot = pin.at(0);
                        require(!(v.forkPins & (1u << slot)));
                        v.forkDelta[slot] = pos(pin, 1);
                        v.forkPins |= 1u << slot;
                    }
                }
                v.forkSide = a.at(7);
                v.forkWidth = a.at(8);
                v.forkGap = a.at(9);
                v.forkRise = a.at(10);
                require(v.forkWidth >= 250 && v.forkWidth <= 900 && v.forkGap >= 50 && v.forkGap <= 800 &&
                        v.forkRise >= -350 && v.forkRise <= 350);
            }
            require(std::isfinite(v.width) && std::isfinite(v.bank) && std::isfinite(v.laneOffset));
            out.push_back(v);
        }
    };
    points("route", p.route);
    points("samples", p.samples);
    require(p.route.size() <= 512 && p.samples.size() <= 512);
    for (auto& a : j.at("tiles")) {
        require(a.size() == 1024);
        p.tiles.push_back({a.get<decltype(Tile::pixels)>()});
    }
    if (j.contains("branches")) {
        const auto& branches = j.at("branches");
        require(branches.is_array() && branches.size() <= p.route.size());
        for (const auto& row : branches) {
            require(row.is_array() && (row.size() == 5 || row.size() == 9) && row.at(0).is_number_unsigned());
            auto& b = p.route.at(row.at(0).get<size_t>());
            require(b.forkSide && b.bends.empty());
            b.branchAI = row.at(1);
            b.branchRails = row.at(2);
            b.branchSteps = row.at(3);
            if (row.size() == 9) {
                b.dynamicAI = row.at(5);
                b.preference = row.at(6);
                b.difficulty = row.at(7);
                b.aiVehicles = row.at(8);
                require(!(b.branchAI && b.dynamicAI) && b.preference >= 0 && b.preference <= 100 && b.difficulty >= 0 &&
                        b.difficulty <= 3 && b.aiVehicles >= 0 && b.aiVehicles <= 7);
            }
            require(b.branchSteps >= 1 && b.branchSteps <= 16);
            require(row.at(4).is_array() && !row.at(4).empty() && row.at(4).size() <= 127);
            for (const auto& r : row.at(4)) {
                require(r.is_array() && r.size() == 8);
                BranchBend v{pos(r), r.at(3), r.at(4), r.at(5), r.at(6), r.at(7)};
                require(v.width >= 250 && v.width <= 2250 && std::abs(v.bank) <= 180 && v.surface >= 0 &&
                        v.surface <= 255 && std::abs(v.laneOffset) <= v.width * .25f &&
                        unsigned(v.tile) < p.tiles.size());
                b.bends.push_back(v);
            }
        }
    }
    if (j.contains("objMaterials")) {
        const auto& names = j.at("objMaterials");
        require(names.is_array() && names.size() == p.tiles.size());
        for (size_t i = 0; i < p.tiles.size(); ++i) {
            names.at(i).get_to(p.tiles[i].objMaterial);
            require(p.tiles[i].objMaterial.size() <= 256);
        }
    }
    if (j.contains("tileSides")) {
        const auto& overrides = j.at("tileSides");
        require(overrides.is_array() && overrides.size() == p.tiles.size());
        for (size_t i = 0; i < p.tiles.size(); ++i) {
            int value = overrides.at(i).get<int>();
            require(value == int(TextureSides::Both) || value == int(TextureSides::Front) ||
                    value == int(TextureSides::Inherit));
            p.tiles[i].textureSides = static_cast<TextureSides>(value);
        }
    }
    if (j.contains("baseTextures")) {
        const auto& originals = j.at("baseTextures");
        require(originals.size() == p.tiles.size());
        for (size_t i = 0; i < p.tiles.size(); i++) {
            require(originals.at(i).size() <= 4128);
            originals.at(i).get_to(p.tiles[i].sourceTexture);
        }
    }
    if (j.contains("hd")) {
        const auto& hd = j.at("hd");
        require(hd.size() == p.tiles.size());
        for (size_t i = 0; i < p.tiles.size(); i++)
            hd.at(i).get_to(p.tiles[i].hdPath);
    }
    require(!p.tiles.empty() && p.tiles.size() <= 512 && p.roadMaterial >= 0 && p.roadMaterial < int(p.tiles.size()));
    auto read_mesh = [&](const Json& source, Mesh& mesh, bool localSprite = false) {
        require(source.at("vertices").is_array() && source.at("faces").is_array());
        require(source.at("vertices").size() <= 200000 && source.at("faces").size() <= 100000);
        for (auto& a : source.at("vertices")) {
            Vertex v{pos(a), a.at(3), a.at(4), a.at(5)};
            require(std::abs(v.u) < 1e6f && std::abs(v.v) < 1e6f);
            mesh.vertices.push_back(v);
        }
        for (auto& a : source.at("faces")) {
            Face f{a.at(0), a.at(1), a.at(2), a.at(3), a.at(4)};
            if (a.size() > 5)
                f.renderFlags = a.at(5);
            require(std::min({f.a, f.b, f.c, f.material}) >= 0 &&
                    std::max({f.a, f.b, f.c}) < int(mesh.vertices.size()));
            if (f.renderFlags & localPropTexture)
                require(localSprite && f.material == 0);
            else
                require(f.material < int(p.tiles.size()));
            mesh.faces.push_back(f);
        }
    };
    read_mesh(j, p.mesh);
    if (j.at("schema") != 1) {
        require(j.at("models").is_array() && j.at("models").size() <= 1024 && j.at("instances").is_array() &&
                j.at("instances").size() <= 10000);
        size_t vertices = 0, faces = 0;
        for (const auto& item : j.at("models")) {
            PropModel model;
            item.at("id").get_to(model.id);
            item.at("name").get_to(model.name);
            item.at("revision").get_to(model.revision);
            item.at("favourite").get_to(model.favourite);
            model.pivot = pos(item.at("pivot"));
            require(valid_slug(model.id) && !find_prop(p, model.id) && model.name.size() <= 160 && model.revision > 0);
            model.billboard = item.value("billboard", false);
            if (item.contains("spriteIndex")) {
                require(j.at("schema") == 3 && model.billboard && !item.contains("romIndex"));
                model.spriteIndex = prop_overrides::integer(item.at("spriteIndex"), 0, 192);
            }
            if (item.contains("romIndex")) {
                require(j.at("schema") == 3 && !item.contains("faces") && !item.contains("vertices"));
                model.romIndex = prop_overrides::integer(item.at("romIndex"), 0, 389);
                if (item.contains("edits")) {
                    const auto& edits = item.at("edits");
                    prop_overrides::validate(edits, p.tiles.size());
                    model.pendingEdits = edits.dump();
                    vertices += edits.at("vertexCount").get<size_t>();
                    faces += edits.at("faceCount").get<size_t>();
                }
            } else {
                require(!item.contains("edits"));
                read_mesh(item, model.mesh, model.spriteIndex >= 0);
            }
            for (const auto& face : model.mesh.faces)
                require(face.surface >= 0 && (face.surface <= 18 || face.surface == 255));
            vertices += model.mesh.vertices.size();
            faces += model.mesh.faces.size();
            require(vertices <= 200000 && faces <= 100000);
            p.models.push_back(std::move(model));
        }
        for (const auto& a : j.at("instances")) {
            require(a.is_array() && a.size() == 13 && a.at(10).is_number_integer() && a.at(11).is_number_integer() &&
                    a.at(12).is_number_integer());
            PropInstance item{a.at(0), pos(a, 1), pos(a, 4), pos(a, 7), a.at(10), a.at(11), a.at(12)};
            require(std::abs(item.scale.x) <= 100 && std::abs(item.scale.y) <= 100 && std::abs(item.scale.z) <= 100);
            require(valid_slug(item.model) && item.material >= -1 && item.material < int(p.tiles.size()) &&
                    item.surface >= -1 && (item.surface <= 18 || item.surface == 255) && item.group >= 0 &&
                    item.group <= 10000 && item.scale.x != 0 && item.scale.y != 0 && item.scale.z != 0);
            p.instances.push_back(item);
        }
    }
    for (auto& a : j.at("objects")) {
        Object o{a.at(0), pos(a, 1), a.at(4), a.at(5)};
        require(std::isfinite(o.yaw) && o.type.size() < 80);
        p.objects.push_back(o);
    }
    require(p.mesh.vertices.size() <= 200000 && p.mesh.faces.size() <= 100000 && p.objects.size() <= 10000);
    return p;
}
} // namespace
bool open_project(const fs::path& file, Project& p, std::string& message) {
    try {
        require(fs::is_regular_file(file) && fs::file_size(file) < 32 * 1024 * 1024);
        std::ifstream stream(file, std::ios::binary);
        Project candidate = decode(Json::parse(stream));
        p = std::move(candidate);
        message = "Opened " + p.name;
        return true;
    } catch (const std::exception& e) {
        message = e.what();
        return false;
    }
}
bool save_project(const Project& p, const fs::path& file, std::string& message) {
    try {
        if (!file.parent_path().empty())
            fs::create_directories(file.parent_path());
        auto temp = file;
        temp += ".writing";
        auto prev = file;
        prev += ".previous";
        require(!fs::is_symlink(file) && !fs::is_symlink(temp) && !fs::is_symlink(prev));
        {
            std::ofstream stream(temp, std::ios::binary | std::ios::trunc);
            // Write the title first so the project browser can read a bounded header.
            stream << "{\"title\":" << Json(p.name).dump() << ",\n" << encode(p).dump().substr(1);
            stream.close();
            if (!stream)
                throw std::runtime_error("Could not save the project. Check free disk space.");
        }
        Project reopened;
        if (!open_project(temp, reopened, message))
            return false;
        if (fs::exists(file))
            fs::copy_file(file, prev, fs::copy_options::overwrite_existing);
        if (fs::exists(file) && (!p.models.empty() || !p.instances.empty())) {
            auto backup = file;
            backup += ".before-scenery";
            require(!fs::is_symlink(backup));
            std::ifstream previous(file, std::ios::binary);
            if (!fs::exists(backup) && Json::parse(previous).at("schema") == 1)
                fs::copy_file(file, backup);
        }
        fs::rename(temp, file);
        message = "Saved " + p.name;
        return true;
    } catch (const std::exception& e) {
        message = e.what();
        return false;
    }
}
} // namespace dkr::track_lab
