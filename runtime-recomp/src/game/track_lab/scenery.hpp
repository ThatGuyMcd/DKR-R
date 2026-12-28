#pragma once

#include "project.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace dkr::track_lab {
namespace scenery_detail {
using Tint = std::uint32_t; // RRGGBB in the palette, converted to RGBA bytes when written.
struct Palette {
    Tint deep, shallows, foam, stone, ridge, light, crest, evergreen, needles;
};
inline constexpr Palette colors[]{
    {0x075f95, 0x16d3cc, 0xb2fff1, 0x483057, 0xaa6254, 0xffc56a, 0xffe79a, 0x08747c, 0x82ee81},
    {0x164893, 0x25bfed, 0xa0ffff, 0x23366f, 0x4967ae, 0x65caff, 0xf5ffff, 0x10335d, 0x34c8c2},
    {0x311455, 0x6c4fd4, 0x36faff, 0x321460, 0x92289f, 0xff61af, 0xffdaa0, 0x36279e, 0xff586d},
    {0x154664, 0x3aabbe, 0xb8edc0, 0x3c3153, 0xa66160, 0xffbc6a, 0xabdf55, 0x0c5d50, 0x5ded83}};
inline Tint rgba(Tint a, Tint b, float t, float gain = 1.f) {
    t = std::clamp(t, 0.f, 1.f);
    Tint out = 0xff000000u;
    for (int k = 0; k < 3; ++k) {
        unsigned shift = 16 - 8 * k;
        float x = float((a >> shift) & 255), y = float((b >> shift) & 255);
        out |= Tint(std::clamp((x + (y - x) * t) * gain, 0.f, 255.f)) << (8 * k);
    }
    return out;
}

// The two small, seamless grayscale textures let vertex tint supply the entire
// palette. Every theme uses the same tiles when artists regenerate a route.
inline std::array<Tile, 2> textures() {
    std::array<Tile, 2> tiles{};
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            int i = y * 32 + x;
            unsigned fleck = (x * 71 + y * 59 + x * y * 23) % 29;
            float u = x * std::numbers::pi_v<float> / 16, v = y * std::numbers::pi_v<float> / 16;
            float h = std::sin(5 * v + std::sin(2 * u) + .5f * std::cos(u - v)) +
                      .75f * std::sin(9 * v + std::cos(3 * u + 2 * v));
            unsigned wave = h > 1.f ? 255 : unsigned(209 + 14 * h + fleck * .55f);
            tiles[0].pixels[i] = 0xff000000u | wave * 0x010101u;
            tiles[1].pixels[i] = 0xff000000u | (239 + fleck / 2) * 0x010101u;
        }
    return tiles;
}
struct Patch {
    float x, z, r;
};
inline float sq(float a) {
    return a * a;
}
inline bool intersects(Patch q, Vec3 a, Vec3 b, Vec3 c) {
    // A side-on loop projects to a line. Measure all three edges, including
    // collapsed ones, before testing the interior of an ordinary triangle.
    auto edge = [&](Vec3 p, Vec3 s) {
        float x = s.x - p.x, z = s.z - p.z;
        float t = std::clamp(((q.x - p.x) * x + (q.z - p.z) * z) / std::max(.0001f, x * x + z * z), 0.f, 1.f);
        return sq(q.x - p.x - t * x) + sq(q.z - p.z - t * z) < sq(q.r);
    };
    if (edge(a, b) || edge(b, c) || edge(c, a))
        return true;
    auto sign = [&](Vec3 p, Vec3 s) { return (s.x - p.x) * (q.z - p.z) - (s.z - p.z) * (q.x - p.x); };
    float u = sign(a, b), v = sign(b, c), w = sign(c, a);
    return (u > 0 && v > 0 && w > 0) || (u < 0 && v < 0 && w < 0);
}
struct Builder {
    const Project& p;
    const Palette& pal;
    int material;
    Mesh mesh{};
    std::vector<Patch> islands{};
    float base{};
    unsigned seed = 0x826195ea;
    float noise(float lo, float hi) {
        seed = 1664525u * seed + 1013904223u;
        return lo + (hi - lo) * float(seed >> 8) / 16777216.f;
    }
    bool free(Patch q) const {
        for (auto other : islands)
            if (sq(other.x - q.x) + sq(other.z - q.z) < sq(other.r + q.r + 30))
                return false;
        q.r += 215;
        for (auto& o : p.objects)
            if (sq(o.pos.x - q.x) + sq(o.pos.z - q.z) < sq(q.r))
                return false;
        for (auto& f : p.mesh.faces) {
            const auto& v = p.mesh.vertices;
            if (intersects(q, v[f.a].pos, v[f.b].pos, v[f.c].pos))
                return false;
        }
        return true;
    }
    int vert(float x, float y, float z, Tint color) {
        int index = int(mesh.vertices.size());
        mesh.vertices.push_back({{x, y, z}, (x + y * .6f) / 530.f, (z + y * .8f) / 420.f, color});
        return index;
    }
    void face(int a, int b, int c, int tile = 1) {
        mesh.faces.push_back({a, b, c, material + tile, 255});
    }
    void quad(int a, int b, int c, int d, int tile = 1) {
        face(a, b, c, tile);
        face(a, c, d, tile);
    }
    // A faceted skirt. Adjacent rings share their vertices, preserving clean
    // boundaries for connected selection, displacement and vertex painting.
    int ring(Patch q, float y, int n, Tint a, Tint b, float phase, float rough, float relief) {
        int start = int(mesh.vertices.size());
        for (int i = 0; i < n; ++i) {
            float angle = phase + 2 * std::numbers::pi_v<float> * i / n;
            float d = q.r * noise(1 - rough, 1);
            float py = y + noise(-relief, relief);
            float tint = noise(.08f, .95f);
            vert(q.x + d * std::cos(angle), py, q.z + d * std::sin(angle), rgba(a, b, tint, noise(.89f, 1.11f)));
        }
        return start;
    }
    void band(int lower, int upper, int n) {
        for (int i = 0; i < n; ++i) {
            int j = (i + 1) % n;
            quad(lower + i, upper + i, upper + j, lower + j);
        }
    }
    void cap(int lower, int tip, int n) {
        for (int i = 0; i < n; ++i)
            face(lower + i, tip, lower + (i + 1) % n);
    }
    void fir(float x, float y, float z, float height) {
        float phase = noise(0, 4);
        int trunk = ring({x, z, .051f * height}, y - 12, 4, pal.stone, pal.ridge, phase, 0, 0);
        cap(trunk, vert(x, y + height * .47f, z, rgba(pal.stone, pal.stone, 0)), 4);
        for (int level = 0; level < 3; ++level) {
            float radius = height * (.25f - .046f * level);
            float h = y + height * (.18f + level * .205f);
            bool pale = level == 2 && &pal == &colors[1];
            int skirt = ring({x, z, radius}, h, 6, pale ? pal.light : pal.evergreen, pale ? pal.crest : pal.needles,
                             phase + .2f * level, .15f, height * .035f);
            int tip = vert(x, h + .425f * height, z, rgba(pal.needles, pal.crest, pale ? 1.f : .45f));
            cap(skirt, tip, 6);
        }
    }
    void peak(Patch q, float floor, float height) {
        float phase = noise(0, 2), dx = noise(-.31f, .31f) * q.r, dz = noise(-.31f, .31f) * q.r;
        int foot = ring(q, floor - 23, 6, pal.stone, pal.ridge, phase, .23f, 0);
        int high = ring({q.x + dx * .5f, q.z + dz * .5f, q.r * .51f}, floor + height * .58f, 6, pal.ridge, pal.light,
                        phase + .17f, .34f, height * .14f);
        band(foot, high, 6);
        int rim = int(mesh.vertices.size());
        for (int i = 0; i < 6; ++i) {
            auto v = mesh.vertices[high + i];
            v.color = rgba(pal.crest, pal.light, noise(0, .65f));
            mesh.vertices.push_back(v);
        }
        cap(rim, vert(q.x + dx, floor + height, q.z + dz, rgba(pal.crest, pal.crest, 0)), 6);
    }
    void island(Patch q, float height, float summit, int trees) {
        islands.push_back(q);
        float phase = noise(0, 6);
        float shelf = base + height;
        int n = trees > 0 ? 9 : 5;
        int low = ring(q, base - 45, n, pal.stone, pal.ridge, phase, .14f, 0);
        int high = ring({q.x, q.z, q.r * .83f}, shelf - std::min(54.f, height * .32f), n, pal.ridge, pal.light,
                        phase + .12f, .09f, height * .06f);
        int top = ring({q.x, q.z, q.r * .73f}, shelf, n, pal.crest, pal.crest, phase + .12f, .04f, 0);
        band(low, high, n);
        band(high, top, n);
        cap(top, vert(q.x, shelf, q.z, rgba(pal.crest, pal.crest, 0)), n);
        if (summit > 0) {
            peak({q.x - .11f * q.r, q.z - .21f * q.r, q.r * .4f}, shelf, summit);
            peak({q.x + .26f * q.r, q.z - .16f * q.r, q.r * .265f}, shelf, summit * noise(.46f, .83f));
        }
        for (int i = 0; i < trees; ++i) {
            float a = (i + noise(.32f, .7f)) * std::numbers::pi_v<float> / trees;
            float d = q.r * noise(.33f, .51f);
            fir(q.x + d * std::cos(a), shelf, q.z + d * std::sin(a), q.r * noise(.49f, .91f));
        }
    }
    void water(float x, float z, float r, float depth) {
        constexpr int grid = 18;
        // Widen the outermost wave band to hide the edge from a racing camera.
        auto extent = [](int i, float centre, float radius) {
            if (i == 0)
                return std::max(-32700.f, centre - radius - 5700.f);
            if (i == grid)
                return std::min(32700.f, centre + radius + 5700.f);
            return centre + radius * (2.f * (i - 1) / (grid - 2) - 1);
        };
        for (int j = 0; j <= grid; ++j)
            for (int i = 0; i <= grid; ++i) {
                float px = extent(i, x, r), pz = extent(j, z, depth);
                float distance = 2000;
                for (auto& q : islands)
                    distance = std::min(distance, std::sqrt(sq(px - q.x) + sq(pz - q.z)) - q.r);
                float shimmer = noise(.1f, .39f);
                Tint color = distance < 100
                                 ? rgba(pal.shallows, pal.foam, (100 - distance) / 420.f)
                                 : rgba(pal.deep, pal.shallows, shimmer + std::max(0.f, 1 - distance / 950.f) * .74f);
                int k = vert(px, base, pz, color);
                mesh.vertices.back().u = px / 550.f;
                mesh.vertices.back().v = pz / 460.f;
                if (i && j)
                    quad(k - grid - 2, k - 1, k, k - grid - 1, 0);
            }
    }
    bool build() {
        float minX = 33000, maxX = -33000, minZ = 33000, maxZ = -33000;
        base = 33000;
        for (auto& f : p.mesh.faces)
            for (int i : {f.a, f.b, f.c}) {
                if (i < 0 || i >= int(p.mesh.vertices.size()))
                    return false;
                Vec3 a = p.mesh.vertices[i].pos;
                if (!std::isfinite(a.x) || !std::isfinite(a.y) || !std::isfinite(a.z))
                    return false;
                minX = std::min(minX, a.x);
                maxX = std::max(maxX, a.x);
                minZ = std::min(minZ, a.z);
                maxZ = std::max(maxZ, a.z);
                base = std::min(base, a.y - 225.f);
            }
        if (minX < -30300 || minZ < -30300 || maxX > 30300 || maxZ > 30300 || base < -32600 || base > 30000)
            return false;
        float x = (minX + maxX) / 2, z = (minZ + maxZ) / 2;
        float rx = (maxX - minX) / 2, rz = (maxZ - minZ) / 2;
        for (int i = -1; i < 14; ++i) {
            float a = (i + noise(-.12f, .12f)) * std::numbers::pi_v<float> / 7;
            float u = std::cos(a), v = std::sin(a);
            float back = std::clamp(-.62f * u - .79f * v, 0.f, 1.f);
            float gap = noise(885.f, 1250.f);
            Patch q{x + u * (rx + gap), z + v * (rz + gap), noise(425, 780) + back * 175};
            if (i < 0)
                q = {x, z, 920};
            while (q.r > 275 && !free(q))
                q.r *= .77f;
            if (q.r <= 275)
                continue;
            if (i < 0)
                back = .45f;
            float shelf = noise(115.f, 365.f) + back * 280.f;
            float peakHeight = back < .11f ? 0 : noise(1210.f, 1910.f) * back;
            island(q, shelf, peakHeight, i < 0 ? 6 : 2 + (i % 3));
        }
        for (int i = 0; i < 80 && islands.size() < 30; ++i) {
            Patch q{x + noise(-rx - 1250, rx + 1250), z + noise(-rz - 1250, rz + 1250), noise(95, 255)};
            if (free(q))
                island(q, noise(45, 111), 0, 0);
        }
        if (islands.empty())
            return false;
        water(x, z, rx + 2150, rz + 2150);
        return true;
    }
};
} // namespace scenery_detail

// Append only, leaving route, collision, AI and manual-edit mode untouched.
// Caller records undo and chooses whether the scenery follows road rebuilds.
inline bool add_scenery(Project& p, int theme) {
    using namespace scenery_detail;
    if (p.mesh.faces.empty() || p.mesh.faces.size() > 20500 || p.mesh.vertices.size() > 194000 || p.tiles.size() > 255)
        return false;
    const auto pair = textures();
    int first = int(p.tiles.size());
    for (int i = 0; i + 1 < first; ++i) {
        if (p.tiles[i].pixels == pair[0].pixels && p.tiles[i + 1].pixels == pair[1].pixels &&
            p.tiles[i].hdPath.empty() && p.tiles[i + 1].hdPath.empty()) {
            for (auto& f : p.mesh.faces)
                if (f.material == i || f.material == i + 1)
                    return false;
            first = i;
        }
    }
    if (first > 253)
        return false;
    Builder b{p, colors[std::clamp(theme, 0, 3)], first};
    if (!b.build())
        return false;
    int offset = int(p.mesh.vertices.size());
    if (first == int(p.tiles.size()))
        p.tiles.insert(p.tiles.end(), pair.begin(), pair.end());
    p.mesh.vertices.insert(p.mesh.vertices.end(), b.mesh.vertices.begin(), b.mesh.vertices.end());
    for (auto f : b.mesh.faces) {
        f.a += offset;
        f.b += offset;
        f.c += offset;
        p.mesh.faces.push_back(f);
    }
    return true;
}
} // namespace dkr::track_lab
