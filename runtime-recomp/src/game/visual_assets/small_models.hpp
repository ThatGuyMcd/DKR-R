#pragma once
#include "geometry.hpp"

namespace dkr::visual {
inline bool rotor(Shape shape) {
    return shape == Shape::Fan || shape == Shape::Propeller;
}
inline bool single_mesh(Shape shape) {
    return shape == Shape::Model || shape == Shape::Wheel || rotor(shape);
}

namespace detail {
constexpr float turn = 2 * std::numbers::pi_v<float>;
inline unsigned tint(unsigned rgb, float light, float gloss = 0) {
    unsigned result = 0;
    for (unsigned shift : {0U, 8U, 16U})
        result |= unsigned(std::clamp(float((rgb >> shift) & 255) * light + gloss, 0.F, 255.F)) << shift;
    return result;
}
// A profile starts or ends at a single pole. No collapsed quads at the tips.
struct Lathe {
    Mesh& m;
    unsigned sides;
    bool vertical = false;
    unsigned last = 0, count = 0, ring = 0;

    void row(float radius, float axis, unsigned colour, bool shiny = false) {
        if (sides == 0)
            return;
        const unsigned start = unsigned(m.vertices.size()), n = radius == 0 ? 1U : sides;
        for (unsigned i = 0; i < sides + (n != 1); ++i) {
            const float a = turn * (i % sides) / sides, x = std::cos(a), y = std::sin(a);
            const float light = n == 1 ? 1 : .87F + .16F * (vertical ? y : -y) - .13F * x;
            const float shine = shiny && n > 1 ? std::pow(std::max(0.F, .8F * y - .6F * x), 12.F) * 128 : 0;
            const float u = (i + (n == 1 ? .5F : 0.F)) / sides;
            m.vertices.push_back({radius * x, vertical ? axis : radius * y, vertical ? radius * y : axis, u, ring / 7.F,
                                  tint(colour, light, shine)});
        }
        if (count) {
            for (unsigned i = 0; i < sides; ++i) {
                const unsigned j = i + 1;
                if (count == 1)
                    m.indices.insert(m.indices.end(), {last + i, start + j, start + i});
                else if (n == 1)
                    m.indices.insert(m.indices.end(), {last + i, last + j, start + i});
                else
                    join(m, last + i, last + j, start + i, start + j);
            }
        }
        last = start;
        count = n;
        ++ring;
    }
};
} // namespace detail

// Local XY is the rotor disc. Z runs along the vehicle, independently of
// camera-facing frame selection. Both sprite variants use the same rest pose.
// Part zero is the moving hub and blades. The optional duct is stationary.
inline std::vector<Mesh> make_rotor(Shape shape, unsigned lod, const Options& opt, float radius) {
    using namespace detail;
    const bool fan = shape == Shape::Fan;
    std::vector<Mesh> parts(fan ? 2 : 1);
    Mesh& m = parts.front();
    m.solid = true;
    const unsigned n = lod ? 6U : 8U + opt.quality;
    if (fan) {
        parts.back().solid = true;
        Lathe duct{parts.back(), n};
        duct.row(.80F, -.23F, 0x354055);
        duct.row(.98F, -.23F, 0x365179);
        if (!lod)
            duct.row(1, -.13F, 0xc6d7ec, true);
        if (!lod) {
            duct.row(1, .01F, 0x375784);
        }
        duct.row(1, .15F, 0xd2e6ff);
        if (!lod)
            duct.row(.95F, .23F, 0xf2fcff, true);
        duct.row(.80F, .23F, 0x9daec6);
        duct.row(.80F, -.23F, 0x354055);
    }
    Lathe hub{m, lod || fan ? 5U : 7U};
    hub.row(0, -.17F, 0x2e3143);
    hub.row(.225F, -.13F, 0x672233);
    hub.row(.225F, .10F, 0xed343a, true);
    if (!lod)
        hub.row(.155F, fan ? .21F : .31F, 0xff684a);
    const float tip = fan ? .24F : .38F;
    if (!lod) {
        hub.row(.094F, tip, 0x761329);
        hub.row(.074F, tip + .021F, 0xffbf25);
    }
    hub.row(0, tip + .039F, 0xfff4af);
    // Closed diamond sections describe the leading edge, crown, trailing
    // edge and back. Twist decreases towards the swept, painted tips.
    for (unsigned b = 0; b < 3; ++b) {
        const float a = turn * b / 3, c = std::cos(a), s = std::sin(a);
        const unsigned first = unsigned(m.vertices.size());
        auto section = [&](float reach, float sweep, float half, float pitch, unsigned rgb) {
            for (unsigned column = 0; column <= 4; ++column) {
                const unsigned side = column % 4;
                const float u = side == 0 ? -half : side == 2 ? half : 0.F;
                const float x = u + sweep, y = reach * (fan ? (lod ? .71F : .755F) : 1);
                const float z = pitch * u + (side == 1 ? .052F : side == 3 ? -.052F : 0);
                const unsigned color = tint(rgb, side == 1 ? 1.F : side == 2 ? .54F : .76F, side == 1 ? 24 : 0);
                m.vertices.push_back({x * c - y * s, x * s + y * c, z, column * .25F, reach, color});
            }
            unsigned k = unsigned(m.vertices.size()) - 5;
            if (k != first)
                for (unsigned i = 0; i < 4; ++i)
                    join(m, k - 5 + i, k - 4 + i, k + i, k + i + 1);
        };
        section(.14F, 0, .077F, .76F, fan ? 0x9c1026 : 0x415276);
        if (!lod)
            section(.61F, .06F, fan ? .189F : .133F, .39F, fan ? 0xf42828 : 0xd9ecff);
        section(.83F, .12F, fan ? .135F : .10F, .22F, fan ? 0xff5932 : 0xf7faff);
        unsigned k = unsigned(m.vertices.size()) - 5;
        if (!fan) {
            // A hard paint boundary, with no extra coplanar faces.
            for (unsigned j = 0; j < 5; ++j) {
                auto v = m.vertices[k + j];
                v.color = j == 1 ? 0x84ff41 : 0x14912d;
                m.vertices.push_back(v);
            }
            section(.988F, .12F, .051F, .15F, 0x48ea17);
            k += 10;
        }
        const unsigned cap = unsigned(m.vertices.size());
        for (unsigned j = 0; j < 4; ++j) {
            auto tip = m.vertices[k + j];
            tip.u = j == 1 || j == 2 ? 1.F : 0.F;
            tip.v = j >= 2 ? 1.F : 0.F;
            m.vertices.push_back(tip);
        }
        join(m, cap, cap + 1, cap + 3, cap + 2);
    }
    for (auto& part : parts)
        for (auto& v : part.vertices) {
            v.x *= radius;
            v.y *= radius;
            v.z *= fan ? radius : -radius;
        }
    return parts;
}

// Sample the authored alpha outline, then use the original tile itself as
// the material. Opposite sides share the original projection. The narrow
// tie and string keep their irregular cutout instead of becoming a cylinder.
inline Mesh make_balloon(std::span<const Rect> tiles, unsigned part, unsigned lod, float view = 0) {
    Mesh m;
    const auto& tile = tiles[part];
    if (part == 2) {
        for (float v : {0.F, 1.F})
            for (float u : {0.F, 1.F})
                m.vertices.push_back({tile.x + u * tile.w, tile.top - v * tile.h, 0, u, v, 0xffffff});
        join(m, 0, 1, 2, 3);
        return m;
    }
    const unsigned n = lod ? 8 : 12;
    const std::array<float, 5> heights =
        part == 0 ? std::array{0.F, .09F, .31F, .64F, 1.F} : std::array{0.F, .35F, .67F, .88F, 1.F};
    unsigned prior = 0;
    for (unsigned row = 0; row < heights.size(); ++row) {
        if (lod && (row == 1 || row == 3))
            continue;
        const auto& source = part == 1 && row == 0 ? tiles.front() : tile;
        const float t = part == 1 && row == 0 ? 1.F : heights[row];
        const float y = std::round(t * source.h);
        const auto span = source.silhouette[unsigned(y)];
        const float mid = source.x + source.w * (span[0] + span[1]) * .5F;
        const float width = std::max(.25F, source.w * (span[1] - span[0]) * .5F);
        const unsigned start = unsigned(m.vertices.size());
        for (unsigned i = 0; i < n; ++i) {
            // In the per-viewport billboard basis project the source onto
            // the visible hemisphere. A flat sprite contains no back artwork.
            // Keeping the projection independent of longitude avoids a
            // mirrored seam, including when a camera crosses the rear pole.
            const float a = detail::turn * i / n + view;
            const float x = mid + std::cos(a) * width;
            const float shade = 241.F + 14.F * std::abs(std::sin(a));
            m.vertices.push_back({x, source.top - y, std::sin(a) * width, std::clamp((x - tile.x) / tile.w, 0.F, 1.F),
                                  row ? y / tile.h : 0, grey(shade)});
            if (row) {
                const unsigned j = (i + 1) % n;
                join(m, prior + i, prior + j, start + i, start + j);
            }
        }
        if ((part == 0 && row == 0) || (part == 1 && row == 4)) {
            // A separate polar cap uses the end texels without pinching
            // every triangle into the same horizontal UV line.
            const unsigned center = unsigned(m.vertices.size());
            const float cap_v = row ? 1.F - .5F / tile.h : .5F / tile.h;
            m.vertices.push_back({mid, source.top - y, 0, (mid - tile.x) / tile.w, cap_v, 0xffffff});
            for (unsigned i = 0; i < n; ++i) {
                auto p = m.vertices[start + i];
                p.v = cap_v + .5F * (p.z / width) / tile.h;
                m.vertices.push_back(p);
            }
            for (unsigned i = 0; i < n; ++i)
                m.indices.insert(m.indices.end(), {center, center + 1 + i, center + 1 + (i + 1) % n});
        }
        prior = start;
    }
    return m;
}
} // namespace dkr::visual
