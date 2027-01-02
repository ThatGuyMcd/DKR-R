#pragma once
#include "project.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>

namespace dkr::track_lab {
// The model work plane is XY. A closed outline may repeat its first point.
// Return an empty mesh for malformed profiles, never a partial extrusion.
inline Mesh extrude_profile(const std::vector<Vec3>& outline, float depth) {
    if (!std::isfinite(depth) || depth <= 0 || outline.size() < 3 || outline.size() > 513)
        return {};
    int count = static_cast<int>(outline.size());
    if (outline.front().x == outline.back().x && outline.front().y == outline.back().y)
        --count;
    if (count < 3 || count > 512)
        return {};
    auto turn = [](Vec3 a, Vec3 b, Vec3 c) {
        return (double(b.x) - a.x) * (double(c.y) - a.y) - (double(b.y) - a.y) * (double(c.x) - a.x);
    };
    double area = 0;
    for (int i = 0; i < count; ++i) {
        auto a = outline[i], b = outline[(i + 1) % count];
        if (!std::isfinite(a.x) || !std::isfinite(a.y) || turn(a, b, outline[(i + 2) % count]) == 0)
            return {};
        area += turn({}, a, b);
        for (int j = i + 2; j < count; ++j) {
            if (i == 0 && j == count - 1)
                continue;
            auto c = outline[j], d = outline[(j + 1) % count];
            if (std::max(a.x, b.x) < std::min(c.x, d.x) || std::max(c.x, d.x) < std::min(a.x, b.x) ||
                std::max(a.y, b.y) < std::min(c.y, d.y) || std::max(c.y, d.y) < std::min(a.y, b.y))
                continue;
            if (turn(a, b, c) * turn(a, b, d) <= 0 && turn(c, d, a) * turn(c, d, b) <= 0)
                return {};
        }
    }
    if (!area)
        return {};
    Mesh mesh;
    std::vector<int> ring(count);
    std::iota(ring.begin(), ring.end(), 0);
    if (area < 0)
        std::reverse(ring.begin(), ring.end());
    for (float z : {depth / 2, -depth / 2})
        for (int i : ring) {
            auto p = outline[i];
            mesh.vertices.push_back({{p.x, p.y, z}, p.x / 128, p.y / 128});
        }
    // Ear clipping keeps concavities such as the opening under an arch.
    std::iota(ring.begin(), ring.end(), 0);
    auto pos = [&](int i) { return mesh.vertices[i].pos; };
    while (ring.size() >= 3) {
        bool clipped = false;
        for (size_t i = 0; i < ring.size(); ++i) {
            int a = ring[i], b = ring[(i + 1) % ring.size()], c = ring[(i + 2) % ring.size()];
            if (turn(pos(a), pos(b), pos(c)) <= 0)
                continue;
            bool occupied = false;
            for (int p : ring) {
                if (p != a && p != b && p != c && turn(pos(a), pos(b), pos(p)) >= 0 &&
                    turn(pos(b), pos(c), pos(p)) >= 0 && turn(pos(c), pos(a), pos(p)) >= 0) {
                    occupied = true;
                    break;
                }
            }
            if (occupied)
                continue;
            mesh.faces.push_back({a, b, c});
            mesh.faces.push_back({a + count, c + count, b + count});
            ring.erase(ring.begin() + (i + 1) % ring.size());
            clipped = true;
            break;
        }
        if (!clipped)
            return {};
    }
    // Give each wall independent UVs so the end caps retain their projection.
    for (int i = 0; i < count; ++i) {
        auto a = pos(i), b = pos((i + 1) % count);
        float width = std::hypot(b.x - a.x, b.y - a.y) / 128;
        int k = static_cast<int>(mesh.vertices.size());
        mesh.vertices.push_back({a, 0, 0});
        mesh.vertices.push_back({{a.x, a.y, -a.z}, 0, depth / 128});
        mesh.vertices.push_back({{b.x, b.y, -b.z}, width, depth / 128});
        mesh.vertices.push_back({b, width, 0});
        mesh.faces.push_back({k, k + 1, k + 2});
        mesh.faces.push_back({k, k + 2, k + 3});
    }
    return mesh;
}

inline constexpr std::array starter_names{"Palm",     "Boulder", "Arrow sign",    "Buoy",
                                          "Crate",    "Ramp",    "Reed fan",      "Jetty post",
                                          "Sun arch", "Fir",     "Shore lantern", "Course flag"};

inline Mesh starter_mesh(int index) {
    Mesh mesh;
    auto part = [&](std::vector<Vec3> profile, float depth, std::uint32_t color, float angle = 0) {
        auto piece = extrude_profile(profile, depth);
        int base = static_cast<int>(mesh.vertices.size());
        float c = std::cos(angle), s = std::sin(angle);
        for (auto v : piece.vertices) {
            auto p = v.pos;
            v.pos = {p.x * c - p.z * s, p.y, p.x * s + p.z * c};
            v.color = color;
            mesh.vertices.push_back(v);
        }
        for (auto f : piece.faces)
            mesh.faces.push_back({base + f.a, base + f.b, base + f.c});
    };
    switch (index) {
    case 0: // Palm
        part({{-23, 0}, {23, 0}, {12, 222}, {-12, 222}}, 30, 0xff356daa);
        for (int i = 0; i < 7; ++i) {
            float tip = i % 2 ? 182.f : 135.f;
            part({{0, 210}, {88, 214}, {154, tip}, {111, 227}, {56, 249}, {0, 227}}, 34,
                 i % 2 ? 0xff3cb5a5 : 0xff358450, i * 6.2831853f / 7);
        }
        break;
    case 1: // Boulder
        part({{-89, 0}, {68, 0}, {98, 43}, {42, 106}, {-47, 90}, {-102, 36}}, 138, 0xff837b79);
        break;
    case 2: // Arrow sign
        part({{-9, 0}, {9, 0}, {9, 117}, {-9, 117}}, 18, 0xff355b88);
        part({{-85, 92}, {22, 92}, {22, 74}, {90, 120}, {22, 166}, {22, 148}, {-85, 148}}, 26, 0xff25d7ff);
        break;
    case 3: // Buoy, origin at waterline
        part({{-22, -28}, {22, -28}, {44, 12}, {30, 32}, {-30, 32}, {-44, 12}}, 63, 0xff2454ed);
        part({{-19, 32}, {19, 32}, {13, 68}, {-13, 68}}, 24, 0xffdff7ff);
        break;
    case 4: // Crate
        part({{-48, 0}, {48, 0}, {48, 96}, {-48, 96}}, 96, 0xff478dc4);
        for (float x : {-34.f, 34.f})
            part({{x - 6, 0}, {x + 6, 0}, {x + 6, 96}, {x - 6, 96}}, 102, 0xff2a5887);
        break;
    case 5: // Ramp
        part({{-128, 0}, {128, 0}, {128, 80}}, 256, 0xff538cdc);
        break;
    case 6: // Three splayed clumps planted just below the waterline.
        for (int i = 0; i < 3; ++i)
            part({{-48, 94}, {-11, 17}, {-4, -16}, {12, -16}, {41, 76}, {12, 40}, {5, 125}, {-5, 34}}, 12,
                 i == 1 ? 0xff45c2bb : 0xff438d75, i * 2.0943951f);
        break;
    case 7: // Tapered mooring post with rope bands.
        part({{-22, -60}, {22, -60}, {17, 98}, {-17, 98}}, 38, 0xff396492);
        for (float y : {58.f, 72.f})
            part({{-23, y}, {23, y}, {23, y + 9}, {-23, y + 9}}, 46, 0xff92cdf7);
        break;
    case 8: // Clear span of 600 units for the racing line.
        for (float x : {-334.f, 334.f})
            part({{x - 34, 0}, {x + 34, 0}, {x + 28, 330}, {x - 28, 330}}, 80, 0xffbf6523);
        part({{-363, 330}, {363, 330}, {308, 385}, {-308, 385}}, 80, 0xff26b7fe);
        part({{-53, 345}, {0, 305}, {53, 345}, {0, 416}}, 94, 0xff2347ed);
        break;
    case 9:
        part({{-15, 0}, {15, 0}, {15, 82}, {-15, 82}}, 30, 0xff3e568a);
        for (int i = 0; i < 3; ++i) {
            float y = 47.f + i * 63, r = 105.f - i * 22;
            for (float yaw : {0.f, 1.5707963f})
                part({{-r, y}, {0, y + 136}, {r, y}}, 44, i == 2 ? 0xff63cc91 : 0xff449a45, yaw);
        }
        break;
    case 10:
        part({{-10, 0}, {10, 0}, {10, 133}, {-10, 133}}, 20, 0xff502e22);
        part({{-28, 133}, {28, 133}, {40, 206}, {-40, 206}}, 56, 0xff74edff);
        part({{-53, 206}, {53, 206}, {0, 245}}, 84, 0xff6357ce);
        break;
    case 11:
        part({{-6, 0}, {6, 0}, {6, 275}, {-6, 275}}, 12, 0xfffaf7eb);
        part({{6, 172}, {142, 217}, {6, 263}}, 10, 0xff7329f5);
        part({{18, 194}, {90, 217}, {18, 240}}, 14, 0xff23e8ff);
        break;
    }
    return mesh;
}
} // namespace dkr::track_lab
