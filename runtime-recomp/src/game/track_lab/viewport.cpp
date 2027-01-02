#include "viewport.hpp"
#include "props.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <type_traits>

#ifndef DKR_TRACK_LAB_HEADLESS
#include "import.hpp"
#include "imgui/imgui.h"
#include <SDL_render.h>
#endif

namespace dkr::track_lab {
namespace {
using Color = std::uint32_t;
constexpr float pi = 3.14159265f;
constexpr float nearPlane = 2.0f;
constexpr float maxDistance = 200000.0f;
constexpr float emptyDepth = std::numeric_limits<float>::infinity();

Vec3 plus(Vec3 a, Vec3 b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
Vec3 minus(Vec3 a, Vec3 b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
Vec3 scale(Vec3 a, float s) {
    return {a.x * s, a.y * s, a.z * s};
}
float dot(Vec3 a, Vec3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
float length(Vec3 v) {
    return std::sqrt(dot(v, v));
}
Vec3 unit(Vec3 v) {
    return scale(v, 1.f / std::max(length(v), 0.0001f));
}
bool usable(Vec3 p) {
    return std::abs(p.x) < 1e7f && std::abs(p.y) < 1e7f && std::abs(p.z) < 1e7f;
}
float sq(float v) {
    return v * v;
}
float sat(float t) {
    return std::clamp(t, 0.f, 1.f);
}
Vec3 blend(Vec3 a, Vec3 b, float t) {
    return plus(a, scale(minus(b, a), t));
}
Vec3 rgb(Color c) {
    return {float(c & 255), float((c >> 8) & 255), float((c >> 16) & 255)};
}
constexpr Color pack(int r, int g, int b) {
    return Color(r) | (Color(g) << 8) | (Color(b) << 16) | 0xff000000u;
}
Color rgba(Vec3 c) {
    return pack(int(std::clamp(c.x, 0.f, 255.f)), int(std::clamp(c.y, 0.f, 255.f)), int(std::clamp(c.z, 0.f, 255.f)));
}
Color mix(Color a, Color b, float t) {
    return rgba(blend(rgb(a), rgb(b), sat(t)));
}
constexpr Color ink = pack(12, 36, 51), gold = pack(255, 197, 73), mint = pack(91, 255, 203);
constexpr Color lines[] = {pack(255, 238, 90), mint, pack(88, 212, 255), pack(255, 100, 151)};

// Blend red/blue and green/alpha as packed, independent 16-bit pairs.
Color interpolate(Color a, Color b, unsigned weight) {
    constexpr Color mask = 0x00ff00ff;
    const auto rb = (((a & mask) * (256 - weight) + (b & mask) * weight) >> 8) & mask;
    const auto ga = (((a >> 8) & mask) * (256 - weight) + ((b >> 8) & mask) * weight) & (mask << 8);
    return rb | ga;
}
Color filtered(const Tile& tile, float u, float v) {
    const int x = int(std::floor(u - .5f)), y = int(std::floor(v - .5f));
    const unsigned fx = unsigned(sat((u - .5f) - x) * 256), fy = unsigned(sat((v - .5f) - y) * 256);
    const auto at = [&](int i, int j) { return tile.pixels[(i & 31) + 32 * (j & 31)]; };
    return interpolate(interpolate(at(x, y), at(x + 1, y), fx), interpolate(at(x, y + 1), at(x + 1, y + 1), fx), fy);
}

// Comparing immutable snapshots also catches edits to a vector that retained its capacity.
// Coloring, camera, wire and collision changes invalidate the raster. Tool and pointer
// movement alone only redraw the ImGui guides.
template <class T> bool different(const std::vector<T>& a, const std::vector<T>& b) {
    static_assert(std::is_trivially_copyable_v<T>);
    return a.size() != b.size() || (!a.empty() && std::memcmp(a.data(), b.data(), a.size() * sizeof(T)) != 0);
}
struct Camera {
    Vec3 target{};
    float yaw{0.66f}, pitch{0.68f}, distance{6700.f};
    bool plan{};
    Vec3 right{}, up{}, forward{}, eye{};
    float focal{}, w{}, h{};

    void basis(float width, float height) {
        w = width;
        h = height;
        focal = h * 0.982f; // 54 degree vertical field of view
        right = {std::cos(yaw), 0, -std::sin(yaw)};
        forward = plan ? Vec3{0, -1, 0}
                       : Vec3{-std::sin(yaw) * std::cos(pitch), -std::sin(pitch), -std::cos(yaw) * std::cos(pitch)};
        up = cross(right, forward);
        eye = minus(target, scale(forward, distance));
    }
    Vec3 local(Vec3 world) const {
        const auto q = minus(world, eye);
        return {dot(q, right), dot(q, up), dot(q, forward)};
    }
    Vec3 screen(Vec3 p) const {
        const float d = focal / (plan ? distance : p.z);
        return {w * .5f + p.x * d, h * .5f - p.y * d, p.z};
    }
    Vec3 world(float x, float y, float depth) const {
        const float ratio = (plan ? distance : depth) / focal;
        return plus(plus(eye, scale(forward, depth)),
                    plus(scale(right, (x - w * .5f) * ratio), scale(up, (h * .5f - y) * ratio)));
    }
};

struct Corner {
    Vec3 p;
    float u{}, v{};
    Vec3 color;
    float alpha{};
};
Corner cut(Corner a, Corner b) {
    float t = (nearPlane - a.p.z) / (b.p.z - a.p.z);
    auto p = blend(a.p, b.p, t);
    p.z = nearPlane;
    return {p, a.u + (b.u - a.u) * t, a.v + (b.v - a.v) * t, blend(a.color, b.color, t),
            a.alpha + (b.alpha - a.alpha) * t};
}

// Preserve faces that straddle the camera's near plane. A clipped triangle
// becomes a triangle or quad. Carry all material attributes across each cut.
int clip(const std::array<Corner, 3>& in, std::array<Corner, 4>& out) {
    int count = 0;
    auto prev = in.back();
    for (auto cur : in) {
        if ((prev.p.z < nearPlane) != (cur.p.z < nearPlane))
            out[count++] = cut(prev, cur);
        if (cur.p.z >= nearPlane)
            out[count++] = cur;
        prev = cur;
    }
    return count;
}

Color surfaceColor(int surface) {
    switch (surface) {
    case 0:
        return pack(85, 154, 193); // road
    case 1:
        return pack(68, 176, 116);
    case 2:
        return pack(241, 203, 130);
    case 3:
        return pack(255, 151, 54);
    case 4:
        return pack(186, 175, 180);
    case 5:
        return pack(255, 231, 136);
    case 6:
    case 7:
    case 8:
    case 9:
        return lines[surface - 6];
    case 10:
        return pack(144, 230, 255);
    case 13:
        return pack(225, 243, 249);
    case 17:
        return pack(250, 111, 120);
    case 255:
        return pack(71, 80, 98); // visual only
    default:
        return pack(200, 140, 229);
    }
}

struct Handle {
    Vec3 position;
    int index;
    enum Kind { Route, Gate, Object } kind;
};
} // namespace

struct Viewport::State {
    Camera cam;
    float left{}, top{}, width{}, height{};
    int w{}, h{};
    bool dirty{true}, upload{true}, moving{}, fast{};
    bool wire{}, grid{}, collision{};
    TextureSides sides{TextureSides::Both};
    bool gameSides{};
    int selectedFace{-1};
    std::vector<std::uint8_t> marked;
    Mesh mesh;
    std::vector<Tile> tiles;
    std::vector<Handle> handles;
    std::vector<Color> color;
    std::vector<float> depth;
    std::vector<int> faces;
    std::vector<Corner> corners;

#ifndef DKR_TRACK_LAB_HEADLESS
    SDL_Renderer* renderer{};
    SDL_Texture* texture{};
    int textureW{}, textureH{};
#endif

    int at(float x, float y) const {
        if (!(x >= 0 && x < w && y >= 0 && y < h))
            return -1;
        return int(y) * w + int(x);
    }
    ScreenPoint project(Vec3 world) const {
        Vec3 p = cam.local(world);
        if (p.z < nearPlane || !usable(p))
            return {};
        auto s = cam.screen(p);
        const int k = at(s.x, s.y);
        if (k < 0)
            return {};
        return {left + s.x * width / w, top + s.y * height / h, true, depth[k] + std::max(3.f, s.z * .0025f) < s.z};
    }

    // A stylised horizon for perspective view and an optional reference grid.
    // Neither is part of the model, so neither participates in face picking.
    void backdrop() {
        const float horizon = cam.plan ? -float(h) : h * .5f - std::tan(cam.pitch) * cam.focal;
        std::vector<float> ridges(w);
        for (int x = 0; x < w; x++) {
            float t = cam.yaw + std::atan((x - w * .5f) / cam.focal);
            ridges[x] = h * (.072f + .063f * std::sin(11 * t) + .032f * std::cos(21 * t) + .014f * std::sin(62 * t));
        }
        for (int y = 0; y < h; ++y) {
            float v = (y + .5f) / h;
            auto* row = &color[y * w];
            if (cam.plan || grid) {
                std::fill_n(row, w, mix(pack(34, 74, 93), pack(15, 42, 58), v));
            } else if (y < horizon) {
                auto sky = mix(pack(177, 226, 250), pack(62, 136, 216), (horizon - y) * 1.6f / h);
                for (int x = 0; x < w; ++x) {
                    const float d = horizon - y;
                    row[x] = d < ridges[x]                              ? pack(66, 119, 169)
                             : d < .065f * h + .77f * ridges[w - 1 - x] ? pack(108, 162, 204)
                                                                        : sky;
                }
            } else {
                auto sea = mix(pack(66, 164, 204), pack(23, 91, 149), .28f * v + .55f * sat((y - horizon) / h));
                std::fill_n(row, w, sea);
                unsigned seed = (unsigned(y) + 313u) * 73939u;
                seed = (seed ^ (seed >> 13)) * 2246822519u;
                for (unsigned x = seed % 43; x < unsigned(w);) {
                    seed = seed * 1664525u + 1013904223u;
                    unsigned len = 1 + ((seed >> 24) & 15);
                    std::fill_n(row + x, std::min(len, unsigned(w) - x),
                                mix(sea, pack(159, 237, 250), .10f + .09f * ((seed >> 29) & 1u)));
                    x += len + 14 + (seed % 67);
                }
            }
        }
        if (!grid && !cam.plan)
            return;
        // Select a readable grid step at every zoom level.
        const float spacing = std::pow(2.f, std::round(std::log2(cam.distance * 48.f / cam.focal)));
        for (int y = 0; y < h; ++y) {
            const float v = (h * .5f - y - .5f) / cam.focal;
            const float d = cam.plan ? cam.eye.y : -cam.eye.y / (cam.forward.y + v * cam.up.y);
            if (!(d >= nearPlane && d <= cam.distance * 4.f))
                continue;
            auto q = cam.world(.5f, y + .5f, d);
            const auto step = scale(cam.right, (cam.plan ? cam.distance : d) / cam.focal);
            const float edge = .58f * (cam.plan ? cam.distance : d) / cam.focal;
            for (int x = 0; x < w; ++x, q = plus(q, step)) {
                const bool alongX = std::abs(q.z - spacing * std::round(q.z / spacing)) < edge;
                const bool alongZ = std::abs(q.x - spacing * std::round(q.x / spacing)) < edge;
                if (alongX || alongZ) {
                    auto& c = color[w * y + x];
                    const auto tint = std::abs(q.z) < edge   ? pack(255, 139, 121)
                                      : std::abs(q.x) < edge ? pack(101, 204, 248)
                                                             : pack(96, 155, 175);
                    c = mix(c, tint, .5f * sat((4.f - d / cam.distance) * .5f));
                }
            }
        }
    }

    void triangle(Corner a, Corner b, Corner c, int id, float light) {
        const auto face = mesh.faces[id];
        const auto* tile = unsigned(face.material) < tiles.size() ? &tiles[face.material] : nullptr;
        auto p = cam.screen(a.p), q = cam.screen(b.p), r = cam.screen(c.p);
        float denom = (q.x - p.x) * (r.y - p.y) - (q.y - p.y) * (r.x - p.x);
        if (std::abs(denom) < .0001f)
            return;
        const int x0 = int(std::clamp(std::min({p.x, q.x, r.x}), 0.f, float(w)));
        const int x1 = int(std::clamp(std::max({p.x, q.x, r.x}) + 1.f, 0.f, float(w)));
        const int y0 = int(std::clamp(std::min({p.y, q.y, r.y}), 0.f, float(h)));
        const int y1 = int(std::clamp(std::max({p.y, q.y, r.y}) + 1.f, 0.f, float(h)));
        if (x0 >= x1 || y0 >= y1)
            return;
        const float inv = 1.f / denom;
        const float bdx = (r.y - p.y) * inv, bdy = (p.x - r.x) * inv;
        const float cdx = (p.y - q.y) * inv, cdy = (q.x - p.x) * inv;
        float iw[3] = {cam.plan ? 1.f : 1.f / p.z, cam.plan ? 1.f : 1.f / q.z, cam.plan ? 1.f : 1.f / r.z};
        const bool highlight = selectedFace == id;
        const bool inMask = unsigned(id) < marked.size() && marked[id];
        const float edge = highlight ? 1.65f : .62f;
        const float ew0 = edge * std::hypot(bdx + cdx, bdy + cdy);
        const float ew1 = edge * std::hypot(bdx, bdy);
        const float ew2 = edge * std::hypot(cdx, cdy);
        const auto collisionPaint = rgb(surfaceColor(face.surface));
        for (int y = y0; y < y1; ++y) {
            const float by = (y + .5f - p.y) * bdy, cy = (y + .5f - p.y) * cdy;
            for (int x = x0; x < x1; ++x) {
                const float l1 = (x + .5f - p.x) * bdx + by;
                const float l2 = (x + .5f - p.x) * cdx + cy;
                const float l0 = 1.f - l1 - l2;
                if (l0 < -.000001f || l1 < -.000001f || l2 < -.000001f)
                    continue;
                // Perspective correction is needed for the texels, paint and hit depth.
                const auto iz = l0 * iw[0] + l1 * iw[1] + l2 * iw[2];
                if (iz <= 0)
                    continue;
                const float z = cam.plan ? (p.z * l0 + q.z * l1 + r.z * l2) : 1.f / iz;
                const int k = y * w + x;
                if (z >= depth[k])
                    continue;
                const float wa = cam.plan ? l0 : l0 * iw[0] * z;
                const float wb = cam.plan ? l1 : l1 * iw[1] * z;
                const float wc = 1.f - wa - wb;
                Vec3 pixel;
                if (collision) {
                    pixel = scale(collisionPaint, light);
                } else {
                    Color sample = 0xffffffffu;
                    if (tile) {
                        float u = (wa * a.u + wb * b.u + wc * c.u) * 32.f, v = (wa * a.v + wb * b.v + wc * c.v) * 32.f;
                        sample = fast ? tile->pixels[(int(std::floor(u)) & 31) + 32 * (int(std::floor(v)) & 31)]
                                      : filtered(*tile, u, v);
                    }
                    const auto alpha = (sample >> 24) * (wa * a.alpha + wb * b.alpha + wc * c.alpha);
                    if (alpha < 90.f * 255.f)
                        continue;
                    const auto tex = rgb(sample);
                    const auto value = plus(plus(scale(a.color, wa), scale(b.color, wb)), scale(c.color, wc));
                    pixel = scale({tex.x * value.x, tex.y * value.y, tex.z * value.z}, light / 255.f);
                }
                pixel = blend(pixel, {140, 193, 222}, .46f * sat((z - 4300.f) / 20500.f));
                if (highlight)
                    pixel = blend(pixel, {255, 198, 48}, .20f);
                else if (inMask)
                    pixel = blend(pixel, {36, 242, 175}, .36f);
                if ((wire || highlight) && (l0 < ew0 || l1 < ew1 || l2 < ew2)) {
                    pixel = highlight ? rgb(gold) : blend(pixel, {150, 239, 255}, .78f);
                }
                color[k] = rgba(pixel);
                depth[k] = z;
                faces[k] = id;
            }
        }
    }

    void raster() {
        backdrop();
        std::fill(depth.begin(), depth.end(), emptyDepth);
        std::fill(faces.begin(), faces.end(), -1);
        corners.clear();
        corners.reserve(mesh.vertices.size());
        for (const auto& v : mesh.vertices) {
            auto p = cam.local(v.pos);
            corners.push_back({p, std::abs(v.u) < 1e6f ? v.u : 0.f, std::abs(v.v) < 1e6f ? v.v : 0.f, rgb(v.color),
                               float(v.color >> 24)});
        }
        for (size_t i = 0; i < mesh.faces.size(); ++i) {
            auto f = mesh.faces[i];
            if (!collision && f.surface == 17 && !(f.renderFlags & 0x10000u) && selectedFace != int(i) &&
                !(i < marked.size() && marked[i]))
                continue;
            if (unsigned(f.a) >= corners.size() || unsigned(f.b) >= corners.size() || unsigned(f.c) >= corners.size())
                continue;
            const auto& a = corners[f.a];
            const auto& b = corners[f.b];
            const auto& c = corners[f.c];
            if (!usable(a.p) || !usable(b.p) || !usable(c.p))
                continue;
            std::array<Corner, 4> polygon;
            const auto count = clip({a, b, c}, polygon);
            if (count < 3)
                continue;
            auto A = mesh.vertices[f.a].pos, B = mesh.vertices[f.b].pos, C = mesh.vertices[f.c].pos;
            const auto normal = unit(cross(minus(B, A), minus(C, A)));
            if (gameSides && !(triangle_flags(f, effective_sides(f, tiles, sides)) & drawBackface) &&
                dot(normal, cam.plan ? scale(cam.forward, -1.f) : minus(cam.eye, A)) <= 0)
                continue;
            // Keep winding-independent lighting so an inverted bank and a road
            // seen from its underside remain editable.
            const float light = .72f + .32f * std::abs(dot(normal, {.31f, .904f, .289f}));
            for (int j = 2; j < count; ++j)
                triangle(polygon[0], polygon[j - 1], polygon[j], int(i), light);
        }
    }
};

Viewport::Viewport() : state_(std::make_unique<State>()) {}
Viewport::~Viewport() {
    release();
}

void Viewport::orbit(float dx, float dy) {
    auto& s = *state_;
    if (!std::isfinite(dx) || !std::isfinite(dy) || (dx == 0 && dy == 0))
        return;
    s.cam.plan = false;
    s.moving = true;
    s.cam.yaw = std::remainder(s.cam.yaw - dx * .007f, 2.f * pi);
    s.cam.pitch = std::clamp(s.cam.pitch + dy * .006f, -1.56f, 1.56f);
    s.dirty = true;
}

void Viewport::pan(float dx, float dy) {
    auto& s = *state_;
    if (!std::isfinite(dx) || !std::isfinite(dy) || (dx == 0 && dy == 0))
        return;
    s.cam.basis(std::max(s.width, 1.f), std::max(s.height, 1.f));
    auto delta = plus(scale(s.cam.right, -dx), scale(s.cam.up, dy));
    auto q = plus(s.cam.target, scale(delta, s.cam.distance / s.cam.focal));
    if (usable(q)) {
        s.cam.target = q;
        s.moving = true;
        s.dirty = true;
    }
}

void Viewport::zoom(float wheel) {
    if (!std::isfinite(wheel) || wheel == 0)
        return;
    auto& s = *state_;
    s.cam.distance = std::clamp(s.cam.distance * std::exp(-.14f * wheel), 12.f, maxDistance);
    s.moving = true;
    s.dirty = true;
}

void Viewport::frame(Vec3 position, float distance) {
    if (!usable(position) || !std::isfinite(distance))
        return;
    auto& s = *state_;
    s.cam.target = position;
    s.cam.distance = std::clamp(distance, 12.f, maxDistance);
    s.moving = false;
    s.dirty = true;
}
void Viewport::frame(const Project& project, bool fitDrivable) {
    Vec3 lo{emptyDepth, emptyDepth, emptyDepth}, hi{-emptyDepth, -emptyDepth, -emptyDepth};
    auto include = [&](Vec3 p) {
        if (!usable(p))
            return;
        lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
        hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
    };
    auto visit = [&](auto process) {
        // Initial framing omits backdrop geometry. Fit all still includes every
        // vertex, including models with no collidable surfaces.
        bool found = false;
        if (fitDrivable) {
            for (const auto& face : project.mesh.faces) {
                if (face.surface == 255)
                    continue;
                for (int i : {face.a, face.b, face.c})
                    if (i >= 0 && i < int(project.mesh.vertices.size())) {
                        process(project.mesh.vertices[i].pos);
                        found = true;
                    }
            }
        }
        if (!found)
            for (const auto& v : project.mesh.vertices)
                process(v.pos);
    };
    visit(include);
    for (auto& v : project.route)
        include(v.pos);
    for (auto& v : project.objects)
        include(v.pos);
    if (!usable(lo)) {
        frame({}, 4000.f);
        return;
    }
    auto& s = *state_;
    const float ratio = s.width > 0 ? s.height / s.width : 1.f;
    const auto mid = scale(plus(lo, hi), .5f);
    // Fit the projected geometry itself so empty corners of the bounding box
    // don't leave a circular road tiny in plan view.
    s.cam.basis(1, 1);
    float distance = 560.f;
    auto fit = [&](Vec3 position) {
        if (!usable(position))
            return;
        Vec3 p = minus(position, mid);
        const float extent = std::max(std::abs(dot(p, s.cam.right)) * ratio, std::abs(dot(p, s.cam.up)));
        const float z = dot(p, s.cam.forward);
        distance = std::max({distance, 100.f - z, 2.22f * extent - (s.cam.plan ? 0.f : z)});
    };
    visit(fit);
    for (const auto& v : project.route)
        fit(v.pos);
    for (const auto& v : project.objects)
        fit(v.pos);
    frame(mid, distance);
}
void Viewport::top() {
    auto& s = *state_;
    if (s.cam.plan) {
        s.cam.plan = false;
        s.cam.pitch = .68f;
        s.cam.yaw = .66f;
    } else {
        s.cam.plan = true;
        s.cam.pitch = pi * .5f;
        s.cam.yaw = 0;
    }
    s.dirty = true;
}
float Viewport::heading() const {
    return state_->cam.yaw * 180.f / pi;
}
float Viewport::distance() const {
    return state_->cam.distance;
}
Vec3 Viewport::focus() const {
    return state_->cam.target;
}
ScreenPoint Viewport::project(Vec3 position) const {
    return state_->project(position);
}
const Color* Viewport::pixels() const {
    return state_->color.data();
}

bool Viewport::render(const Project& project, const ViewOptions& opt, int width, int height) {
    auto& s = *state_;
    width = std::clamp(width, 1, 8192);
    height = std::clamp(height, 1, 8192);
    s.width = float(width);
    s.height = float(height);
    s.left = 0;
    s.top = 0;
    const float ratio = std::min(1.f, std::sqrt(1000000.f / (width * height)));
    const int w = std::max(1, int(width * ratio)), h = std::max(1, int(height * ratio));
    s.handles.clear();
    auto add = [&](const auto& items, Handle::Kind kind) {
        for (size_t i = 0; i < items.size(); ++i)
            s.handles.push_back({items[i].pos, int(i), kind});
    };
    if (opt.route)
        add(project.route, Handle::Route);
    if (opt.ai)
        add(project.samples, Handle::Gate);
    if (opt.objects) {
        // A chest can sit exactly on its AI node. Pick the node in AI and
        // the chest in Objects. The first handle wins on equal distances.
        const bool editingPath = opt.ai && opt.selectedObject >= 0 &&
                                 unsigned(opt.selectedObject) < project.objects.size() &&
                                 project.objects[opt.selectedObject].type == "node";
        for (bool primary : {true, false})
            for (size_t i = 0; i < project.objects.size(); ++i) {
                const auto& o = project.objects[i];
                if ((editingPath ? o.type == "node" : o.type == "deposit") == primary)
                    s.handles.push_back({o.pos, int(i), Handle::Object});
            }
    }
    if (w != s.w || h != s.h) {
        s.w = w;
        s.h = h;
        s.color.resize(w * h);
        s.depth.resize(w * h);
        s.faces.resize(w * h);
        s.dirty = true;
    }
    Mesh combined;
    if (!opt.scene && !project.instances.empty())
        combined = scene_mesh(project, true);
    const auto& visible = opt.scene ? *opt.scene : (project.instances.empty() ? project.mesh : combined);
    if (different(s.mesh.vertices, visible.vertices) || different(s.mesh.faces, visible.faces)) {
        s.mesh = visible;
        s.dirty = true;
    }
    const auto& visibleTiles = opt.sceneTiles ? *opt.sceneTiles : project.tiles;
    if (!std::equal(
            s.tiles.begin(), s.tiles.end(), visibleTiles.begin(), visibleTiles.end(),
            [](const Tile& a, const Tile& b) { return a.pixels == b.pixels && a.textureSides == b.textureSides; })) {
        s.tiles = visibleTiles;
        s.dirty = true;
    }
    if (opt.marked && opt.marked->size() == project.mesh.faces.size()) {
        if (s.marked != *opt.marked) {
            s.marked = *opt.marked;
            s.dirty = true;
        }
    } else if (!s.marked.empty()) {
        s.marked.clear();
        s.dirty = true;
    }
    const auto sides = opt.gameSides ? project.textureSides : TextureSides::Both;
    if (s.sides != sides || s.gameSides != opt.gameSides) {
        s.gameSides = opt.gameSides;
        s.sides = sides;
        s.dirty = true;
    }
    if (s.wire != opt.wire || s.grid != opt.grid || s.collision != opt.collision ||
        s.selectedFace != opt.selectedFace) {
        s.wire = opt.wire;
        s.grid = opt.grid;
        s.collision = opt.collision;
        s.selectedFace = opt.selectedFace;
        s.dirty = true;
    }
    s.cam.basis(float(w), float(h));
    if (!s.dirty)
        return false;
    s.raster();
    s.dirty = false;
    s.upload = true;
    return true;
}

Pick Viewport::pick(float x, float y) const {
    auto& s = *state_;
    Pick result;
    if (!s.w || !s.h)
        return result;
    float u = (x - s.left) * s.w / s.width, v = (y - s.top) * s.h / s.height;
    const int k = s.at(u, v);
    if (k < 0)
        return result;
    const int face = s.faces[k];
    if (face >= 0) {
        auto f = s.mesh.faces[face];
        result.face = face;
        result.pos = s.cam.world(int(u) + .5f, int(v) + .5f, s.depth[k]);
        result.valid = true;
        float closest = emptyDepth;
        for (int i : {f.a, f.b, f.c}) {
            const auto d = minus(s.mesh.vertices[i].pos, result.pos);
            const float score = dot(d, d);
            if (score < closest) {
                closest = score;
                result.vertex = i;
            }
        }
    } else {
        const Vec3 p = s.cam.world(u, v, 0.f), q = s.cam.world(u, v, 1.f);
        if (std::abs(p.y - q.y) > .00001f) {
            float d = p.y / (p.y - q.y);
            if (d > nearPlane && d < maxDistance * 2) {
                result.pos = s.cam.world(u, v, d);
                result.pos.y = 0;
                result.valid = usable(result.pos);
            }
        }
    }
    float radius[3] = {sq(16.f), sq(16.f), sq(18.f)};
    for (const auto& item : s.handles) {
        const auto pt = s.project(item.position);
        if (!pt.visible || pt.occluded)
            continue;
        float d = sq(pt.x - x) + sq(pt.y - y);
        if (d >= radius[item.kind])
            continue;
        radius[item.kind] = d;
        if (!result.valid) {
            result.pos = item.position;
            result.valid = true;
        }
        if (item.kind == Handle::Route)
            result.point = item.index;
        if (item.kind == Handle::Gate)
            result.gate = item.index;
        if (item.kind == Handle::Object)
            result.object = item.index;
    }
    return result;
}

#ifndef DKR_TRACK_LAB_HEADLESS
namespace {
void halo(ImDrawList* draw, ImVec2 a, ImVec2 b, Color c, float width) {
    draw->AddLine(a, b, IM_COL32(5, 27, 45, 158), width + 2.f);
    draw->AddLine(a, b, c, width);
}
void label(ImDrawList* draw, float x, float y, const char* text, Color c) {
    auto m = ImGui::CalcTextSize(text);
    draw->AddRectFilled({x - m.x * .5f - 5, y - m.y - 5}, {x + m.x * .5f + 5, y + 2}, IM_COL32(7, 31, 46, 236), 4);
    draw->AddText({x - m.x * .5f, y - m.y - 2}, c, text);
}
void pin(ImDrawList* draw, ScreenPoint p, Color c, bool selected) {
    ImVec2 q{p.x, p.y};
    if (selected)
        draw->AddCircle(q, 13, IM_COL32(255, 255, 240, 248), 24, 2.5f);
    draw->AddCircleFilled(q, selected ? 9.f : 7.f, ink, 18);
    draw->AddCircleFilled(q, selected ? 7.f : 5.f, c, 18);
}
void guides(ImDrawList* draw, const Viewport& view, const Project& project, const ViewOptions& opt) {
    auto segment = [&](Vec3 a, Vec3 b, Color c, float width) {
        auto p = view.project(a), q = view.project(b);
        if (!p.visible || !q.visible || (p.occluded && q.occluded))
            return;
        halo(draw, {p.x, p.y}, {q.x, q.y}, c, width);
    };
    auto gate = [&](int i, float offset, float rise) {
        const int n = int(project.samples.size());
        auto& a = project.samples[i];
        auto t = unit(minus(project.samples[(i + 1) % n].pos, project.samples[(i + n - 1) % n].pos));
        const auto side = unit(cross(t, {0, 1, 0}));
        const float angle = a.bank * pi / 180.f;
        return plus(a.pos, plus(scale(side, std::cos(angle) * offset), {0, rise - offset * std::sin(angle), 0}));
    };
    const int n = int(project.samples.size());
    const int count = std::clamp(project.lanes, 1, 4);
    // Keep guide vertex count bounded on imported levels with dense cross-sections.
    const bool manual = arena_nodes(project) && std::any_of(project.objects.begin(), project.objects.end(),
                                                            [](const Object& o) { return o.type == "node"; });
    if (opt.ai && n > 1 && arena_nodes(project)) {
        const auto original = source_guides(project);
        if (!original.links.empty()) {
            for (const auto& link : original.links)
                segment(link[0], link[1], mint, 1.9f);
        } else {
            std::vector<Vec3> nodes;
            for (auto& o : project.objects)
                if (o.type == "node")
                    nodes.push_back(o.pos);
            if (nodes.empty())
                for (auto& sample : project.samples)
                    nodes.push_back(sample.pos);
            for (size_t i = 0; i < std::min<size_t>(nodes.size(), 127); ++i)
                segment(nodes[i], nodes[(i + 1) % nodes.size()], mint, 1.9f);
        }
    }
    if (opt.ai && n > 1 && uses_gates(project)) {
        if (!project.customMesh && project.mode == "race") {
            for (size_t i = 0; i < project.route.size(); ++i) {
                const auto& b = project.route[i];
                if (b.bends.empty() || !b.forkSide)
                    continue;
                size_t end = i + 1;
                while (end < project.route.size() && project.route[end].forkSide == b.forkSide)
                    ++end;
                const auto colour = b.dynamicAI ? gold : b.branchAI ? mint : IM_COL32(155, 160, 178, 210);
                auto last = b.pos;
                for (const auto& bend : b.bends) {
                    segment(last, bend.pos, colour, 3.f);
                    last = bend.pos;
                }
                const auto finish = project.route[end % project.route.size()].pos;
                segment(last, finish, colour, 3.f);
                const auto start = view.project(b.pos), stop = view.project(finish);
                if (start.visible)
                    label(draw, start.x, start.y - 24,
                          b.dynamicAI  ? "Choose each lap"
                          : b.branchAI ? "Shortcut"
                                       : "Players only",
                          colour);
                if (stop.visible)
                    label(draw, stop.x, stop.y - 24, "Rejoin", colour);
            }
        }
        const auto original = source_guides(project);
        auto lane = [&](int i, int l) {
            if (original.lanes.size() == project.samples.size())
                return original.lanes[i][l];
            auto& a = project.samples[i];
            const float w = std::clamp(a.width, 120.f, 2200.f);
            const float offset = std::clamp(a.laneOffset, -w * .25f, w * .25f);
            const float x = (float(l) - 1.5f) * std::min(.155f * w, (w * .45f - std::abs(offset)) * .6f);
            return gate(i, x + offset, 14.f);
        };
        const int step = 1 + n / 250;
        for (int i = 0; i < n; i += step) {
            int j = i + step >= n ? 0 : i + step;
            const float radius = project.samples[i].width * .49f;
            const auto a = gate(i, -radius, 12.f), b = gate(i, radius, 12.f);
            auto c = gate(i, -radius, 185.f), d = gate(i, radius, 185.f);
            auto tint = i == opt.selectedGate ? gold : IM_COL32(153, 255, 225, 191);
            if (i == opt.selectedGate || i % std::max(1, n / 25) == 0) {
                segment(a, c, tint, 1.6f);
                segment(b, d, tint, 1.6f);
                segment(c, d, tint, 1.7f);
            }
            for (int l = 0; l < count; ++l)
                segment(lane(i, l), lane(j, l), lines[l], 2.5f);
        }
    }
    auto numbered = [&](const auto& values, int selected, bool isGate) {
        // Label the current point and leave space around it even in a crowded plan view.
        const auto n = std::min(256, int(values.size()));
        std::vector<ScreenPoint> drawn;
        if (unsigned(selected) < values.size())
            drawn.push_back(view.project(values[selected].pos));
        auto drawPoint = [&](int i, bool current) {
            auto p = view.project(values[i].pos);
            if (!p.visible || p.occluded)
                return;
            const auto c = current ? mint : isGate ? lines[2] : gold;
            if (!current && n > 32) {
                draw->AddCircleFilled({p.x, p.y}, 4.5f, ink, 10);
                draw->AddCircleFilled({p.x, p.y}, 3.f, c, 10);
            } else
                pin(draw, p, c, current);
            bool crowded = std::any_of(drawn.begin(), drawn.end(),
                                       [&](auto q) { return std::abs(q.x - p.x) < 75 && std::abs(q.y - p.y) < 45; });
            if (current || (!crowded && i % std::max(1, n / 12) == 0)) {
                char text[32];
                std::snprintf(text, sizeof(text),
                              current ? (isGate ? (arena_nodes(project) ? "Node %d" : "Gate %d") : "Point %d") : "%d",
                              i + 1);
                label(draw, p.x, p.y - (current ? 18.f : 10.f), text, c);
                drawn.push_back(p);
            }
        };
        for (int i = 0; i < n; ++i)
            if (i != selected)
                drawPoint(i, false);
        if (unsigned(selected) < values.size())
            drawPoint(selected, true);
    };
    if (opt.ai && !manual && (uses_gates(project) || arena_nodes(project)))
        numbered(project.samples, opt.selectedGate, true);
    if (opt.route) {
        if (!project.customMesh && project.mode == "race") {
            const int n = int(project.samples.size());
            int v = (n + 1) * (project.across + 3);
            size_t anchor = 0;
            for (int i = 0; i < n;) {
                int end = i + 1;
                while (end < n && project.samples[end].forkSide == project.samples[i].forkSide)
                    ++end;
                if (project.samples[i].forkSide) {
                    int count = end - i;
                    int rings = count * std::max(1, (8 + count - 1) / count);
                    while (anchor < project.route.size() && !project.route[anchor].forkSide)
                        ++anchor;
                    if (anchor == project.route.size())
                        break;
                    rings = project.route[anchor].branchRings(rings);
                    const int side = project.route[anchor].forkSide;
                    while (anchor < project.route.size() && project.route[anchor].forkSide == side)
                        ++anchor;
                    if (v < 0 || size_t(v + (rings + 1) * 2) > project.mesh.vertices.size())
                        break;
                    auto centre = [&](int j) {
                        return scale(plus(project.mesh.vertices[j].pos, project.mesh.vertices[j + 1].pos), .5f);
                    };
                    for (int k = 0; k < rings; ++k, v += 2)
                        segment(centre(v), centre(v + 2), mint, 3.f);
                    auto pos = view.project(centre(v - 2 * (rings / 2)));
                    if (pos.visible)
                        label(draw, pos.x, pos.y, project.samples[i].forkSide < 0 ? "Left" : "Right", mint);
                    v += 2;
                }
                i = end;
            }
        }
        numbered(project.route, opt.selectedPoint, false);
    }
    if (opt.objects) {
        auto object = [&](int i) {
            const auto& obj = project.objects[i];
            auto p = view.project(obj.pos);
            if (!p.visible || p.occluded)
                return;
            bool current = i == opt.selectedObject;
            bool goal = obj.type == "deposit" || obj.type == "nest";
            bool node = obj.type == "node";
            Color c = goal && unsigned(obj.value) < 4 ? lines[obj.value]
                      : current                       ? mint
                      : node                          ? lines[2]
                      : obj.type == "balloon"         ? lines[3]
                                                      : gold;
            const float angle = obj.yaw * pi / 180.f;
            if (obj.type == "start" || obj.type == "zipper" || obj.type == "loop_in" || obj.type == "loop_out")
                segment(obj.pos, plus(obj.pos, {-125.f * std::sin(angle), 7, -125.f * std::cos(angle)}), c, 2.f);
            ImVec2 q{p.x, p.y};
            pin(draw, p, c, current);
            if (node && !current)
                return;
            if (goal)
                draw->AddCircle(q, current ? 17.f : 12.f, c, 24, 2.f);
            halo(draw, {q.x, q.y - 6}, {q.x, q.y - 20}, c, 1.5f);
            if (goal || current || project.objects.size() <= 15) {
                auto text = obj.type;
                if (goal || obj.type == "start")
                    text = std::string(obj.type == "deposit" ? "Chest "
                                       : goal                ? "Nest "
                                                             : "Start ") +
                           std::to_string(obj.value + 1);
                else if (obj.type == "zipper")
                    text = obj.value == 2 ? "Air zipper" : obj.value == 1 ? "Water zipper" : "Ground zipper";
                label(draw, p.x, p.y - 22.f, text.c_str(), c);
            }
        };
        const auto objectCount = std::min<size_t>(project.objects.size(), 512);
        for (bool goals : {false, true})
            for (size_t i = 0; i < objectCount; ++i) {
                const auto& type = project.objects[i].type;
                if (int(i) != opt.selectedObject && goals == (type == "deposit" || type == "nest"))
                    object(int(i));
            }
        if (unsigned(opt.selectedObject) < project.objects.size())
            object(opt.selectedObject);
    }
    if (unsigned(opt.selectedFace) < project.mesh.faces.size()) {
        auto f = project.mesh.faces[opt.selectedFace];
        for (int i : {f.a, f.b, f.c})
            if (unsigned(i) < project.mesh.vertices.size()) {
                auto p = view.project(project.mesh.vertices[i].pos);
                if (p.visible && !p.occluded)
                    pin(draw, p, i == opt.selectedVertex ? mint : gold, i == opt.selectedVertex);
            }
    } else if (unsigned(opt.selectedVertex) < project.mesh.vertices.size()) {
        auto p = view.project(project.mesh.vertices[opt.selectedVertex].pos);
        if (p.visible && !p.occluded)
            pin(draw, p, mint, true);
    }
}

void axes(ImDrawList* draw, const Camera& camera, ImVec2 origin) {
    const Vec3 vectors[] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    const Color colors[] = {pack(255, 113, 117), mint, pack(93, 190, 254)};
    draw->AddCircleFilled(origin, 44, IM_COL32(6, 30, 45, 117), 30);
    for (int i = 0; i < 3; i++) {
        const char* text = i == 0 ? "X" : i == 1 ? "Y" : "Z";
        const ImVec2 end = {origin.x + dot(vectors[i], camera.right) * 30.f,
                            origin.y - dot(vectors[i], camera.up) * 30.f};
        halo(draw, origin, end, colors[i], 2.f);
        draw->AddCircleFilled(end, 9.f, colors[i], 16);
        auto size = ImGui::CalcTextSize(text);
        draw->AddText({end.x - size.x * .5f, end.y - size.y * .5f}, ink, text);
    }
}
} // namespace

void Viewport::draw(SDL_Renderer* renderer, const Project& project, const ViewOptions& options, float width,
                    float height) {
    auto& s = *state_;
    auto start = ImGui::GetCursorScreenPos();
    width = std::max(1.f, width);
    height = std::max(1.f, height);
    const ImVec2 end{start.x + width, start.y + height};
    ImGui::InvisibleButton("##TrackLabScene", {width, height},
                           ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight |
                               ImGuiButtonFlags_MouseButtonMiddle);
    if (!ImGui::IsItemVisible())
        return;
    // Retain full-size guides and input coordinates during a drag. Render at
    // reduced resolution while the camera moves, then refine the first still frame.
    const bool fast = s.moving && s.w > 0;
    s.moving = false;
    if (fast != s.fast) {
        s.fast = fast;
        s.dirty = true;
    }
    const float scale = fast ? std::min(1.f, std::sqrt(185000.f / (width * height))) : 1.f;
    render(project, options, int(width * scale), int(height * scale));
    s.left = start.x;
    s.top = start.y;
    s.width = width;
    s.height = height;
    auto* draw = ImGui::GetWindowDrawList();
    draw->PushClipRect(start, end, true);
    if (s.renderer != renderer || s.textureW != s.w || s.textureH != s.h)
        release();
    if (!s.texture && renderer) {
        s.texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, s.w, s.h);
        if (s.texture) {
            s.renderer = renderer;
            s.textureW = s.w;
            s.textureH = s.h;
            SDL_SetTextureScaleMode(s.texture, SDL_ScaleModeLinear);
            s.upload = true;
        }
    }
    if (s.texture && s.upload)
        s.upload = SDL_UpdateTexture(s.texture, nullptr, s.color.data(), int(s.w * sizeof(Color))) != 0;
    if (s.texture && !s.upload) {
        draw->AddImage(reinterpret_cast<ImTextureID>(s.texture), start, end);
        guides(draw, *this, project, options);
        if (width > 190 && height > 180)
            axes(draw, s.cam, {start.x + 54.f, start.y + 54.f});
        const ImVec2 aim =
            options.reticle ? ImVec2{start.x + width * .5f, start.y + height * .5f} : ImGui::GetIO().MousePos;
        if (options.brushRadius > 0.f && (options.reticle || ImGui::IsItemHovered())) {
            auto hit = pick(aim.x, aim.y);
            if (hit.face >= 0) {
                const float depth = s.cam.plan ? s.cam.distance : s.cam.local(hit.pos).z;
                const float radius =
                    std::clamp(options.brushRadius * s.cam.focal / depth * s.height / s.h, 3.f, 2.f * height);
                draw->AddCircle(aim, radius, ink, 60, 3.f);
                draw->AddCircle(aim, radius, 0xffffffff, 60, 1.4f);
            }
        }
        if (options.reticle) {
            draw->AddCircle(aim, 10, ink, 20, 3);
            draw->AddCircle(aim, 10, 0xffffffff, 20, 1.5f);
            draw->AddCircleFilled(aim, 2, gold, 10);
        }
    } else {
        draw->AddRectFilled(start, end, ink);
        draw->AddText({start.x + 14, start.y + 14}, gold, "Could not display the scene. Reopen Track Lab to retry.");
    }
    draw->PopClipRect();
}
#endif

void Viewport::release() {
#ifndef DKR_TRACK_LAB_HEADLESS
    auto& s = *state_;
    if (s.texture)
        SDL_DestroyTexture(s.texture);
    s.texture = nullptr;
    s.renderer = nullptr;
    s.textureW = s.textureH = 0;
#endif
}
} // namespace dkr::track_lab
