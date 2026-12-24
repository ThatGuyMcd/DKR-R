// Patch-pipeline adapters for Road Shadows. Read contact geometry while the game
// clips it. Only the last vehicle shadow's render buffers may be rewritten.
#include "road_receiver.hpp"
namespace dkr::road {
using U = std::uint32_t;
struct Query {
    const U* symbols = nullptr;
    U object = 0, shadow = 0, racer = 0, texture = 0;
    int triangles = 0, vertices = 0, batches = 0;
    short yaw = 0, pitch = 0;
    bool loop = false;
    V pos{}, up{};
    Foot foot{};
    int count = 0;
    Face faces[32]{};
};
static thread_local Query contact;
enum Slot {
    Tail,
    Triangles,
    Vertices,
    Index,
    Batches,
    Points,
    Faces,
    Owner,
    Surface,
    Opacity,
    Width,
    Range,
    Texture,
    Mode
};
static bool valid(U p, U length) {
    return !(p & 3) && p >= 0x80000400U && p <= 0x80800000U - length;
}
struct Memory {
    std::uint8_t* rdram;
    U word(U p) const {
        return static_cast<U>(read_word(rdram, p));
    }
    float real(U p) const {
        return std::bit_cast<float>(word(p));
    }
    short half(U p) const {
        return static_cast<short>(MEM_H(0, rdram_address(p)));
    }
    unsigned byte(U p) const {
        return static_cast<std::uint8_t>(MEM_B(0, rdram_address(p)));
    }
    void put(U p, int n) const {
        MEM_H(0, rdram_address(p)) = static_cast<std::uint16_t>(n);
    }
    V vec(U p) const {
        return {real(p), real(p + 4), real(p + 8)};
    }
};
static void begin(Memory m, U obj, U water, const U* s) {
    contact.object = 0;
    if (water || !valid(obj, 104) || m.word(s[Mode]) || m.word(s[Index]) > 1 || m.half(obj + 72) != 1)
        return;
    const U racer = m.word(obj + 100), shadow = m.word(obj + 80);
    if (!valid(racer, 0x1e8) || !valid(shadow, 16) || !valid(m.word(shadow + 4), 4) || m.byte(racer + 2) >= 8 ||
        m.byte(racer + 0x1d6) > 4)
        return;
    const auto p = m.vec(obj + 12);
    if (!(mag(p.x) < 32700 && mag(p.y) < 32700 && mag(p.z) < 32700))
        return;
    const auto tri = m.word(s[Triangles]), vtx = m.word(s[Vertices]), batch = m.word(s[Tail]);
    if (tri > 798 || vtx > 1996 || batch >= 399)
        return;
    auto& q = contact;
    q.symbols = s;
    q.object = obj;
    q.shadow = shadow;
    q.racer = racer;
    q.texture = m.word(shadow + 4);
    q.triangles = int(tri);
    q.vertices = int(vtx);
    q.batches = int(batch);
    q.count = 0;
    q.yaw = m.half(obj);
    q.pitch = m.half(obj + 2);
    q.pos = p;
    q.loop = m.byte(racer + 0x1d6) == 4;
    q.up = q.loop ? kart_up(q.yaw, q.pitch, m.half(obj + 4)) : V{0, 1, 0};
    q.foot = {};
    q.foot.distance = 8192;
}
static void candidate(Memory m, U p) {
    auto& q = contact;
    if (!q.object || m.word(q.symbols[Owner]) != q.object || !valid(p, 48))
        return;
    const auto address = m.word(q.symbols[Surface]);
    if (!valid(address, 16))
        return;
    const Plane plane{m.vec(address), m.real(address + 12)};
    Pt points[3]{};
    for (unsigned i = 0; i < 3; i++) {
        points[i].x = m.real(p + 16 * i);
        points[i].z = m.real(p + 16 * i + 8);
    }
    if (!q.loop && q.count < 32) {
        auto& face = q.faces[q.count];
        face.plane = plane;
        for (int i = 0; i < 3; i++)
            face.xyz[i] = points[i];
    }
    if (q.count <= 32)
        ++q.count;
    consider(&q.foot, q.pos, q.up, plane, points);
}
static void finish(Memory m) {
    auto& q = contact;
    const auto obj = q.object;
    q.object = 0;
    if (!obj)
        return;
    const auto* s = q.symbols;
    const U sh = q.shadow;
    if (m.word(s[Owner]) != obj || m.word(obj + 80) != sh || m.word(sh + 4) != q.texture ||
        m.word(s[Texture]) != q.texture || m.half(sh + 8) != q.batches || m.word(s[Tail]) != U(m.half(sh + 10)) ||
        m.word(s[Tail]) < U(q.batches) || m.word(s[Triangles]) < U(q.triangles) || m.word(s[Vertices]) < U(q.vertices))
        return;
    const U b = m.word(s[Batches]), v = m.word(s[Points]), t = m.word(s[Faces]);
    if (!valid(b, 400 * 8) || !valid(v, 2000 * 10) || !valid(t, 800 * 16))
        return;
    const int width = int(m.byte(q.texture));
    const float range = m.real(s[Range]) * 8, opacity = m.real(s[Opacity]), radius = m.real(s[Width]);
    if (width < 1 || width > 128 ||
        !(radius > 0 && radius < 128 && opacity >= 0 && opacity <= 1 && range > 0 && range < 1e8f))
        return;
    auto& f = q.foot;
    const auto wheels = m.byte(q.racer + 0x1e2);
    if (q.loop && wheels >= 2 && wheels <= 4 && (!f.found || f.distance > 14)) {
        f.distance = 5;
        f.normal = q.up;
        f.centre = mad(q.pos, q.up, -5);
        f.found = 1;
    }
    if (!frame(&f, q.yaw, q.pitch, q.loop) || f.distance >= range) {
        m.put(sh + 8, -1);
        return;
    }
    float alpha = clamp((range - f.distance) / (range * .875f), 0, 1) * opacity;
    float size = radius * .70710678f / (1 + .005f * f.distance);
    if (!q.loop && q.count > 0 && q.count <= 32) {
        const float reduced = footprint(q.faces, q.count, &f, size);
        if (reduced < 1) {
            m.put(sh + 8, -1);
            return;
        }
        alpha *= clamp(reduced * 1.5f / size, 0, 1);
        size = reduced;
    }
    const auto centre = mad(f.centre, f.normal, clamp(.4f * f.distance, 0, 1.7f));
    if (!(size > 0 && size < 96 && mag(centre.x) < 32600 && mag(centre.y) < 32600 && mag(centre.z) < 32600 &&
          alpha >= 0 && alpha <= 1))
        return;
    const auto rounded = [](float x) { return int(x < 0 ? x - .5f : x + .5f); };
    V quad[4];
    for (int i = 0; i < 4; ++i) {
        quad[i] = mad(mad(centre, f.right, (i == 1 || i == 2) ? size : -size), f.back, i >= 2 ? size : -size);
        if (!(mag(quad[i].x) < 32767 && mag(quad[i].y) < 32767 && mag(quad[i].z) < 32767))
            return;
    }
    for (int i = 0; i < 4; ++i) {
        const U out = v + 10 * (q.vertices + i);
        m.put(out, rounded(quad[i].x));
        m.put(out + 2, rounded(quad[i].y));
        m.put(out + 4, rounded(quad[i].z));
        m.put(out + 6, 0xffff);
        m.put(out + 8, 0xff00 | int(alpha * 255));
    }
    const int uv = width * 32;
    const int indices[16] = {0x4000, 0x0102, 0, 0, uv, 0, uv, uv, 0x4000, 0x0203, 0, 0, uv, uv, 0, uv};
    for (int i = 0; i < 16; i++)
        m.put(t + 16 * q.triangles + 2 * i, indices[i]);
    const U out = b + 8 * q.batches;
    write_word(m.rdram, out, static_cast<std::int32_t>(q.texture));
    m.put(out + 4, q.triangles);
    m.put(out + 6, q.vertices);
    m.put(sh + 10, q.batches + 1);
    write_word(m.rdram, s[Tail], q.batches + 1);
    write_word(m.rdram, s[Triangles], q.triangles + 2);
    write_word(m.rdram, s[Vertices], q.vertices + 4);
}
} // namespace dkr::road
extern "C" void dkr_road_shadow_begin(std::uint8_t* rdram, recomp_context* ctx, const std::uint32_t* symbols) {
    dkr::road::begin({rdram}, static_cast<std::uint32_t>(ctx->r4), static_cast<std::uint32_t>(ctx->r5), symbols);
}
extern "C" void dkr_road_shadow_candidate(std::uint8_t* rdram, recomp_context* ctx) {
    dkr::road::candidate({rdram}, static_cast<std::uint32_t>(ctx->r4));
}
extern "C" void dkr_road_shadow_finish(std::uint8_t* rdram) {
    dkr::road::finish({rdram});
}
