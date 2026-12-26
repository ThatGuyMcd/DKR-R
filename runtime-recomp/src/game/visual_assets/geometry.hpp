#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <string>
#include <vector>

namespace dkr::visual {
enum class Shape { Model, Paint, Conifer, Crown, Bush, Fronds, Flower, Blades, Wheel, Prop, Relief };
struct Options {
    unsigned quality = 1;
    float depth = 1, density = 1, width = 1, distance = 1;
    bool vegetation = true, wheels = true, diagnostics = false;
};
struct Vertex {
    float x, y, z, u, v;
    std::uint32_t color;
};
struct Mesh {
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    std::uint64_t texture = 0;
    bool solid = false;
};
struct Rect {
    float x, top, w, h;
    // Left and right visible texel on each scanline. Empty masks retain
    // their original alpha test and use the authored rectangle.
    std::vector<std::array<float, 2>> silhouette;
    std::vector<std::array<int, 3>> runs{};
};
inline std::uint32_t grey(float shade) {
    return std::uint32_t(std::clamp(shade, 0.F, 255.F)) * 0x010101U;
}
inline void join(Mesh& m, unsigned a, unsigned b, unsigned c, unsigned d) {
    m.indices.insert(m.indices.end(), {a, b, c, b, d, c});
}
// Merge contiguous solid voxels on each scanline. Empty gaps in an
// animated flag or propeller stay open and front/back use the original UVs.
inline Mesh extrude(const Rect& r, const Options& opt, unsigned lod) {
    Mesh m;
    const int step = lod ? 3 : (opt.quality == 0 ? 2 : 1);
    for (const auto& [y, left, right] : r.runs) {
        if (y % step)
            continue;
        float top = std::max(0.F, float(y) - .5F), bottom = std::min(r.h, top + step);
        float a = std::max(0.F, left - .5F), b = std::min(r.w, right + .5F);
        float z = std::clamp(.26F * (b - a), .8F, 4.F) * opt.depth;
        const unsigned base = unsigned(m.vertices.size());
        for (float depth : {-z, z})
            for (float row : {top, bottom})
                for (float x : {a, b})
                    m.vertices.push_back({r.x + x, r.top - row, depth, std::clamp(x, float(left), float(right)) / r.w,
                                          std::clamp(row / r.h, 0.F, 1.F),
                                          grey((depth < 0 ? 212.F : 252.F) - (row == bottom ? 23.F : 0.F))});
        join(m, base, base + 1, base + 2, base + 3);
        join(m, base + 4, base + 5, base + 6, base + 7);
        for (const auto& edge : std::array<std::array<unsigned, 2>, 4>{{{0, 1}, {2, 3}, {0, 2}, {1, 3}}}) {
            unsigned i = base + edge[0], j = base + edge[1];
            join(m, i, j, i + 4, j + 4);
        }
    }
    return m;
}
inline Mesh revolve(const Rect& r, Shape shape, const Options& opt, unsigned lod) {
    Mesh m;
    constexpr float tau = 2 * std::numbers::pi_v<float>;
    const auto resolution = std::clamp(unsigned(float((8U + opt.quality * 6U)) * opt.density) / (1 + lod), 5U, 32U);
    if (shape == Shape::Relief && !r.runs.empty()) {
        auto volume = extrude(r, opt, lod);
        if (!volume.indices.empty())
            return volume;
    }
    if (shape == Shape::Wheel) {
        // Axle is X in car space. The hubs are recessed on both sides.
        m.solid = true;
        constexpr std::array<std::array<float, 3>, 13> section{{{-.27F, 0, 135},
                                                                {-.39F, .19F, 235},
                                                                {-.31F, .39F, 80},
                                                                {-.4F, .52F, 220},
                                                                {-.43F, .61F, 48},
                                                                {-.41F, .91F, 34},
                                                                {-.32F, 1, 40},
                                                                {.32F, 1, 40},
                                                                {.41F, .91F, 37},
                                                                {.43F, .61F, 48},
                                                                {.4F, .52F, 220},
                                                                {.31F, .25F, 94},
                                                                {.39F, 0, 215}}};
        const unsigned n = resolution * 2;
        const float radius = r.h * .5F;
        for (unsigned j = 0; j < section.size(); ++j) {
            for (unsigned i = 0; i < n; ++i) {
                const float a = tau * float(i) / n;
                const auto [x, t, c] = section[j];
                float s = c * (.85F + .15F * std::cos(a));
                if ((j == 6 || j == 7) && (i & 1))
                    s *= .62F;
                const auto red = std::min(255U, unsigned(s * 4.9F));
                const auto tint = t < .6F ? (unsigned(s) << 16 | unsigned(.78F * s) << 8 | unsigned(.18F * s))
                                          : (red << 16 | unsigned(1.15F * s) << 8 | unsigned(1.32F * s));
                m.vertices.push_back(
                    {x * radius * opt.width, t * radius * std::cos(a), t * radius * std::sin(a), 0, 0, tint});
                if (j) {
                    unsigned k = j * n + i, l = j * n + (i + 1) % n;
                    join(m, k - n, l - n, k, l);
                }
            }
        }
        return m;
    }
    if (shape == Shape::Blades || shape == Shape::Flower || shape == Shape::Fronds) {
        const unsigned blades = std::max(3U, resolution / 2);
        const unsigned rows = lod ? 3 : 7;
        for (unsigned i = 0; i < blades; ++i) {
            const float angle = tau * i / blades;
            const float c = std::cos(angle), s = std::sin(angle);
            for (unsigned j = 0; j <= rows; ++j) {
                const float t = float(j) / rows;
                const float bend = (1 - t) * (1 - t) * r.w * opt.depth *
                                   (shape == Shape::Blades   ? .22F
                                    : shape == Shape::Fronds ? .55F
                                                             : .25F);
                const float half = r.w * (shape == Shape::Fronds ? .27F : shape == Shape::Blades ? .19F : .38F);
                for (unsigned side = 0; side < 2; ++side) {
                    float x = half * (side ? 1 : -1);
                    m.vertices.push_back(
                        {x * c + bend * s, r.top - t * r.h, -x * s + bend * c, float(side), t, grey(248 - 38 * t)});
                }
                if (j) {
                    auto k = unsigned(m.vertices.size()) - 4;
                    join(m, k, k + 1, k + 2, k + 3);
                }
            }
        }
        return m;
    }
    const unsigned rows = std::min<unsigned>(std::max(2U, unsigned(r.h)), lod ? 5 : 12);
    for (unsigned j = 0; j <= rows; ++j) {
        float t = float(j) / rows, left = 0, right = 1;
        if (!r.silhouette.empty()) {
            const auto bounds = r.silhouette[std::size_t(std::lround(t * (r.silhouette.size() - 1)))];
            left = bounds[0];
            right = bounds[1];
        }
        const float mid = (left + right) * .5F;
        const float radius = std::max(.5F, (right - left) * r.w * .5F);
        for (unsigned i = 0; i < resolution; ++i) {
            float a = tau * i / resolution;
            float depth = (shape == Shape::Bush ? .74F : shape == Shape::Crown ? .88F : 1.F) * opt.depth;
            float lobe = 1.F + .07F * std::cos((shape == Shape::Conifer ? 7.F : 5.F) * a + 3 * t);
            float x = std::cos(a) * radius;
            m.vertices.push_back({r.x + mid * r.w + x * lobe, r.top - r.h * t, depth * radius * std::sin(a) * lobe,
                                  std::clamp(mid + x / r.w, 0.F, 1.F), t,
                                  grey(226.F + 23.F * std::sin(a + .8F) - 11 * t)});
            if (j) {
                unsigned k = j * resolution + i, l = j * resolution + (i + 1) % resolution;
                join(m, k - resolution, l - resolution, k, l);
            }
        }
    }
    return m;
}
} // namespace dkr::visual
