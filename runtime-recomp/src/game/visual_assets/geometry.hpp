#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <span>
#include <string>
#include <vector>

namespace dkr::visual {
enum class Shape {
    Model,
    Paint,
    Conifer,
    Crown,
    Bush,
    Fronds,
    Flower,
    Blades,
    Wheel,
    Prop,
    Relief,
    Fan,
    Propeller,
    Balloon
};
struct Options {
    unsigned quality = 1;
    float depth = 1, density = 1, width = 1, distance = 1;
    bool vegetation = true, wheels = true, diagnostics = false;
    unsigned tyre_rgb = 0xc82b36;
    bool detailed_parts = false;
};
// Match the order in the Billboard++ manifest. The final selection is
// composed from the three 8-bit controls at session start.
inline constexpr std::array tyre_palette{0xc82b36U, 0x252635U, 0xe7eef8U, 0x2054dcU, 0x13c9e0U,
                                         0x4fb92eU, 0xffcf1dU, 0xff7926U, 0xaf52dfU, 0xfa619fU};
constexpr unsigned tyre_colour(unsigned choice, unsigned custom) {
    if (choice == tyre_palette.size())
        return custom & 0xffffffU;
    return choice < tyre_palette.size() ? tyre_palette[choice] : tyre_palette.front();
}
struct Vertex {
    float x, y, z, u, v;
    std::uint32_t color;
};
struct Mesh {
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    std::uint64_t texture = 0;
    bool solid = false;
    // Only materials bound to a native sprite have a pack lookup key.
    std::uint64_t rice_alias = 0;
    unsigned opacity = 255;
};
struct EmblemSelection {
    const void* cache = nullptr;
    std::uint64_t generation = 0, alias = 0;
    bool enabled = false;
    template <class Cache> std::uint64_t resolve(const Mesh& m, Cache* current) {
        if (!m.rice_alias || !current)
            return m.texture;
        const auto revision = current->getReplacementGeneration();
        if (current != cache || revision != generation || m.rice_alias != alias) {
            cache = current;
            generation = revision;
            alias = m.rice_alias;
            enabled = current->hasReplacement(alias);
        }
        return enabled ? alias : m.texture;
    }
};
struct Rect {
    float x, top, w, h;
    // Left and right visible texel on each scanline. Empty masks retain
    // their original alpha test and use the authored rectangle.
    std::vector<std::array<float, 2>> silhouette;
    std::vector<std::array<int, 3>> runs{};
};
// Sprite and attachment draws carry the native lighting in primitive RGB.
// Modulate the authored vertex colour once, before texturing and fog.
inline std::uint8_t lit_channel(std::uint32_t rgb, float light) {
    return std::uint8_t(float(rgb & 255U) * std::clamp(light, 0.F, 1.F) + .5F);
}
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
                    m.vertices.push_back({r.x + x, r.top - row, depth, std::clamp(x, left - .25F, right + .25F) / r.w,
                                          std::clamp(row / r.h, 0.F, 1.F),
                                          grey((depth < 0 ? 212.F : 252.F) - (row == bottom ? 23.F : 0.F))});
        join(m, base, base + 1, base + 2, base + 3);
        join(m, base + 4, base + 5, base + 6, base + 7);
        for (const auto& edge : std::array<std::array<unsigned, 2>, 4>{{{0, 1}, {2, 3}, {0, 2}, {1, 3}}}) {
            unsigned i = base + edge[0], j = base + edge[1];
            // Give the return a narrow strip inside the opaque run. Sharing
            // the front/back UVs made the entire side sample a single line.
            auto va = m.vertices[i + 4], vb = m.vertices[j + 4];
            if (edge[1] - edge[0] == 1) {
                const float inset = (edge[0] ? -.25F : .25F) / r.h;
                va.v += inset;
                vb.v += inset;
            } else {
                const float inset = (edge[0] ? -.25F : .25F) / r.w;
                va.u += inset;
                vb.u += inset;
            }
            unsigned next = unsigned(m.vertices.size());
            m.vertices.push_back(va);
            m.vertices.push_back(vb);
            join(m, i, j, next, next + 1);
        }
    }
    return m;
}
inline bool opaque_texel(std::uint8_t low, unsigned format) {
    // Plane propellers use IA8. Retain antialiased blade edges but exclude
    // transparent padding. RGBA16 stores a single alpha bit.
    return format == 0 ? low >= 96 : format == 5 ? (low & 15) != 0 : (low & 1) != 0;
}
inline bool foliage(Shape shape) {
    return shape >= Shape::Conifer && shape <= Shape::Blades;
}
// The native quad has no depth. Its affine Z row changes clip Z alone,
// which pushes a positive canopy bulge through the far plane. Derive the
// camera-facing Z and W increments together from the current world MVP.
// The anchor, the two screen axes and flat tile seams stay untouched.
template <class Matrix> void project_sprite_depth(Matrix& local, const Matrix& world, float scale) {
    float ww = 0, wz = 0;
    for (unsigned row = 0; row < 3; ++row) {
        const float w = float(world[row][3]);
        ww += w * w;
        wz += w * float(world[row][2]);
    }
    float dz = 0, dw = 0;
    if (ww > 1e-12F && std::isfinite(ww) && std::isfinite(wz)) {
        // Local positive Z faces the viewer. Orthographic draws retain
        // native sprite depth if no perspective axis can be recovered.
        const float norm = std::sqrt(ww);
        dz = -scale * (wz / norm);
        dw = -scale * norm;
    }
    local[2][2] = dz;
    local[2][3] = dw;
}
// One shallow curved surface in the original sprite's coordinate system.
// Tiles are texture pages, not individual plants. Keep every alpha gap and
// share the same depth and lighting at every overlapping row.
inline Mesh canopy(const Rect& tile, std::span<const Rect> tiles, Shape shape, const Options& opt, unsigned lod) {
    float left = tile.x, right = tile.x + tile.w, top = tile.top, base = tile.top - tile.h;
    for (const auto& r : tiles) {
        left = std::min(left, r.x);
        right = std::max(right, r.x + r.w);
        top = std::max(top, r.top);
        base = std::min(base, r.top - r.h);
    }
    const float width = right - left, height = top - base;
    const float bulge = std::min(width, height) * opt.depth * (shape == Shape::Conifer ? .16F : .12F);
    const unsigned steps = std::clamp(unsigned((6 + opt.quality * 4) * opt.density) / (1 + lod), 3U, 24U);
    const auto rows = std::max(2U, unsigned(std::ceil(steps * tile.h / height)));
    // Use the same horizontal grid on every tile. Insert tile cut points on
    // all rows so even unequal-width neighbours share exactly the same edges.
    std::vector<float> xs{tile.x, tile.x + tile.w};
    auto add = [&](float x) {
        if (tile.x < x && x < tile.x + tile.w)
            xs.push_back(x);
    };
    for (unsigned i = 1; i < steps; ++i)
        add(left + width * i / steps);
    for (const auto& r : tiles) {
        add(r.x);
        add(r.x + r.w);
    }
    std::sort(xs.begin(), xs.end());
    xs.erase(std::unique(xs.begin(), xs.end()), xs.end());
    Mesh m;
    const auto stride = unsigned(xs.size());
    for (unsigned j = 0; j <= rows; ++j) {
        const float v = float(j) / rows, y = tile.top - v * tile.h;
        const float t = (top - y) / height;
        const float arc = 4 * t * (1 - t);
        for (unsigned i = 0; i < stride; ++i) {
            const float x = xs[i], u = (x - tile.x) / tile.w;
            const float side = 2 * (x - left) / width - 1;
            const float z = bulge * arc * (1 - side * side);
            m.vertices.push_back({x, y, z, u, v, grey(249 - 12 * t - 8 * side * side)});
            if (i && j) {
                unsigned k = unsigned(m.vertices.size()) - 1;
                join(m, k - stride - 1, k - stride, k - 1, k);
            }
        }
    }
    return m;
}
inline Mesh revolve(const Rect& r, Shape shape, const Options& opt, unsigned lod) {
    if (foliage(shape))
        return canopy(r, {&r, 1}, shape, opt, lod);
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
        // Machined hub, raised bead, soft shoulders and a pair of
        // recessed tread channels. Keep the far mesh and older packages cheap.
        constexpr std::array<std::array<float, 3>, 35> polished{
            {{-.41F, 0, 255},     {-.415F, .108F, 245}, {-.39F, .154F, 136}, {-.37F, .20F, 238},  {-.33F, .27F, 160},
             {-.316F, .40F, 56},  {-.38F, .45F, 187},   {-.415F, .49F, 251}, {-.42F, .54F, 155},  {-.42F, .60F, 24},
             {-.435F, .74F, 44},  {-.402F, .89F, 38},   {-.35F, .96F, 40},   {-.27F, .998F, 43},  {-.154F, 1, 40},
             {-.128F, .962F, 19}, {-.102F, 1, 40},      {0, 1, 40},          {.102F, 1, 40},      {.128F, .962F, 19},
             {.154F, 1, 40},      {.27F, .998F, 43},    {.35F, .96F, 40},    {.402F, .89F, 38},   {.435F, .74F, 44},
             {.42F, .60F, 24},    {.42F, .54F, 155},    {.415F, .49F, 251},  {.38F, .45F, 187},   {.316F, .40F, 56},
             {.33F, .27F, 160},   {.37F, .20F, 238},    {.39F, .154F, 136},  {.415F, .108F, 245}, {.41F, 0, 255}}};
        const bool detailed = opt.detailed_parts && !lod;
        using Profile = std::span<const std::array<float, 3>>;
        const auto profile = detailed ? Profile{polished} : Profile{section};
        const unsigned n = detailed ? 24U + opt.quality * 8U : resolution * 2, stride = n + 1;
        const float radius = r.h * .5F;
        for (unsigned j = 0; j < profile.size(); ++j) {
            for (unsigned i = 0; i <= n; ++i) {
                const float a = tau * float(i % n) / n;
                const auto [x, t, c] = profile[j];
                float s = c * (.89F + .11F * std::cos(a));
                if (detailed && t > .98F) {
                    // Chevron tread, swept forward along the centre line.
                    s *= .86F + .14F * std::cos(12.F * a + 6.F * std::abs(x));
                } else if (!detailed && (j == 6 || j == 7) && (i & 1))
                    s *= .81F;
                if (detailed && t > .19F && t < .45F)
                    s = std::min(255.F, s * (.83F + .44F * std::cos(6.F * a)));
                // The road tyre sprite is cherry red with a gold hub.
                // Carry a broad reflection around the rounded shoulders.
                const float reflection = 103.F * std::pow(std::max(0.F, std::cos(a + .65F)), 7.F);
                const auto paint = [&](unsigned shift) {
                    return unsigned(std::min(255.F, float((opt.tyre_rgb >> shift) & 255U) * s / 42.F + reflection));
                };
                const auto tint = t < .6F ? (unsigned(s) << 16 | unsigned(.78F * s) << 8 | unsigned(.18F * s))
                                          : (paint(16) << 16 | paint(8) << 8 | paint(0));
                const float u = t ? float(i) / n : (std::min(i, n - 1) + .5F) / n;
                m.vertices.push_back({x * radius * opt.width, t * radius * std::cos(a), t * radius * std::sin(a), u,
                                      float(j) / (profile.size() - 1), tint});
                if (j && i) {
                    unsigned k = j * stride + i - 1, p = k - stride;
                    if (j > 1)
                        m.indices.insert(m.indices.end(), {p, p + 1, k});
                    if (t)
                        m.indices.insert(m.indices.end(), {j == 1 ? p : p + 1, k + 1, k});
                }
            }
        }
        return m;
    }
    // Front and rear share the source projection. Both silhouettes need a
    // vertex on their meridian, even at the coarsest quality.
    const unsigned columns = resolution + (resolution & 1U);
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
        for (unsigned i = 0; i < columns; ++i) {
            float a = tau * i / columns;
            float depth = (shape == Shape::Bush ? .74F : shape == Shape::Crown ? .88F : 1.F) * opt.depth;
            float lobe = 1.F + .07F * std::cos((shape == Shape::Conifer ? 7.F : 5.F) * a + 3 * t);
            float x = std::cos(a) * radius;
            m.vertices.push_back({r.x + mid * r.w + x * lobe, r.top - r.h * t, depth * radius * std::sin(a) * lobe,
                                  std::clamp(mid, radius / r.w, 1.F - radius / r.w) + x / r.w, t,
                                  grey(226.F + 23.F * std::sin(a + .8F) - 11 * t)});
            if (j) {
                unsigned k = j * columns + i, l = j * columns + (i + 1) % columns;
                join(m, k - columns, l - columns, k, l);
            }
        }
    }
    return m;
}
} // namespace dkr::visual
