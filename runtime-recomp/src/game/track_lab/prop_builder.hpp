#pragma once

#include "prop_shapes.hpp"
#include <numbers>

namespace dkr::track_lab {
// The bottom of each primitive sits on the XZ plane. Dimensions are full extents;
// the arch has a flat foot on either side so a path can pass through its centre.
inline Mesh build_shape(int kind, float width, float height, float depth, int sides) {
    auto valid = [](float n) { return std::isfinite(n) && n >= 1 && n <= 30000; };
    if (kind < 0 || kind > 4 || !valid(width) || !valid(height) || !valid(depth) || sides < 3 || sides > 64)
        return {};
    const float x = width * .5f, z = depth * .5f;
    constexpr float pi = std::numbers::pi_v<float>;
    if (kind == 0)
        return extrude_profile({{-x, 0}, {x, 0}, {x, height}, {-x, height}}, depth);
    if (kind == 4) {
        std::vector<Vec3> profile{{x, 0}};
        int spans = (sides + 1) / 2 * 2;
        auto arc = [&](int i, float radius) {
            float angle = pi * i / spans;
            float u = i == 0 ? 1.f : i == spans ? -1.f : std::cos(angle);
            float v = i == 0 || i == spans ? 0.f : std::sin(angle);
            return Vec3{x * radius * u, height * (.55f + .45f * radius * v), 0};
        };
        for (int i = 0; i <= spans; ++i)
            profile.push_back(arc(i, 1));
        profile.push_back({-x, 0});
        profile.push_back({-.75f * x, 0});
        for (int i = spans; i >= 0; --i)
            profile.push_back(arc(i, .75f));
        profile.push_back({.75f * x, 0});
        return extrude_profile(profile, depth);
    }

    Mesh mesh;
    auto vertex = [&](Vec3 p, float u, float v) {
        int index = int(mesh.vertices.size());
        mesh.vertices.push_back({p, u, v});
        return index;
    };
    auto circle = [&](int i, float y, float radius) {
        float angle = i == sides ? 0.f : 2 * pi * i / sides;
        return Vec3{x * radius * std::cos(angle), y, z * radius * std::sin(angle)};
    };
    // Split the longitude seam, and duplicate the tip for each UV wedge.
    const bool sphere = kind == 3, cone = kind == 2;
    const int bands = sphere ? ((sides + 3) / 4) * 2 : 1;
    int previous = -1;
    for (int j = 0; j <= bands; ++j) {
        float t = float(j) / bands;
        float y = height * (sphere ? .5f * (1 - std::cos(pi * t)) : t);
        bool bottomPole = sphere && j == 0, topPole = (sphere || cone) && j == bands;
        int current = int(mesh.vertices.size());
        if (!bottomPole && !topPole)
            for (int i = 0; i <= sides; ++i)
                vertex(circle(i, y, sphere ? std::sin(pi * t) : 1.f), float(i) / sides, 1 - t);
        if (j > 0)
            for (int i = 0; i < sides; ++i) {
                float mid = (i + .5f) / sides;
                int a = previous + i, b = current + i;
                if (sphere && j == 1)
                    mesh.faces.push_back({vertex({}, mid, 1), b, b + 1});
                else if (topPole)
                    mesh.faces.push_back({a, vertex({0, height, 0}, mid, 0), a + 1});
                else {
                    mesh.faces.push_back({a, b, a + 1});
                    mesh.faces.push_back({a + 1, b, b + 1});
                }
            }
        previous = current;
    }
    if (!sphere) {
        // The caps have separate planar UVs and opposite outward normals.
        for (int end = 0; end <= (cone ? 0 : 1); ++end) {
            int centre = vertex({0, end * height, 0}, .5f, .5f);
            for (int i = 0; i < sides; ++i) {
                auto v = circle(i, end * height, 1);
                vertex(v, .5f + v.x / width, .5f + v.z / depth);
            }
            for (int i = 0; i < sides; ++i) {
                int a = centre + 1 + i, b = centre + 1 + (i + 1) % sides;
                mesh.faces.push_back({centre, end ? b : a, end ? a : b});
            }
        }
    }
    return mesh;
}
} // namespace dkr::track_lab
