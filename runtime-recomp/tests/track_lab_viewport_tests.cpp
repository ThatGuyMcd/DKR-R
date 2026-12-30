#include "track_lab/viewport.hpp"
#include "track_lab/camera_input.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <stdexcept>

using namespace dkr::track_lab;
namespace {
unsigned checks;
void check(bool condition, const char* message) {
    ++checks;
    if (!condition)
        throw std::runtime_error(message);
}
void deck(Project& p, float y, int material) {
    auto& m = p.mesh;
    int n = int(m.vertices.size());
    m.vertices.push_back({{-250, y, -200}, 0, 0});
    m.vertices.push_back({{250, y, -200}, 1, 0});
    m.vertices.push_back({{0, y, 300}, .5f, 1});
    m.faces.push_back({n, n + 1, n + 2, material});
}
void layers() {
    Project p;
    deck(p, 75, 0);
    deck(p, 0, 1);
    p.tiles.resize(2);
    p.tiles[0].pixels.fill(0xff0000ff);
    p.tiles[1].pixels.fill(0xffff0000);
    p.route = {{{0, 0, 0}}, {{0, 75, 0}}};
    p.objects = {{"zipper", {0, 75, 0}}};
    p.samples = p.route;
    ViewOptions opt;
    opt.route = true;
    opt.ai = true;
    Viewport v;
    check(!v.pick(0, 0).valid, "empty view has no hit");
    v.frame(Vec3{0, 0, 0}, 600);
    v.top();
    check(v.render(p, opt, 300, 300), "first render produces pixels");
    check(!v.render(p, opt, 300, 300), "unchanged preview must reuse pixels");
    auto a = v.pick(150, 150);
    check(a.valid && a.face == 0 && std::abs(a.pos.y - 75) < .01f, "select the bridge above the lower road");
    check(a.point == 1 && a.gate == 1 && a.object == 0, "select only visible markers");
    check(a.vertex >= 0 && a.vertex < 3, "pick a vertex on the bridge");
    check(v.project({0, 0, 0}).occluded && !v.project({0, 75, 0}).occluded, "report occlusion for overlays");
    auto sample = [&]() { return v.pixels()[150 * 300 + 150] & 0xffffffu; };
    check(sample() == 255, "near red deck draws over farther blue deck");
    std::swap(p.mesh.faces[0], p.mesh.faces[1]);
    check(v.render(p, opt, 300, 300) && v.pick(150, 150).face == 1 && sample() == 255, "draw order independent");
    opt.ai = opt.objects = opt.route = false;
    check(!v.render(p, opt, 300, 300), "toggle handles without rerendering geometry");
    auto b = v.pick(150, 150);
    check(b.gate == -1 && b.point == -1 && b.object == -1, "hidden handles cannot intercept clicks");
    p.tiles[0].pixels.fill(0);
    check(v.render(p, opt, 300, 300), "tile edits invalidate cached pixels");
    check(v.pick(150, 150).face == 0 && sample() == 0xff0000, "alpha cutout allows selection below");
    opt.collision = true;
    check(v.render(p, opt, 300, 300) && v.pick(150, 150).face == 1, "collision view exposes invisible geometry");
    opt.collision = false;
    p.tiles[0].pixels.fill(0xffffffff);
    p.mesh.faces[1].surface = 17;
    check(v.render(p, opt, 300, 300) && v.pick(150, 150).face == 0,
          "invisible walls do not cover the track in art view");
    p.mesh.faces[1].renderFlags = 0x10000u;
    check(v.render(p, opt, 300, 300) && v.pick(150, 150).face == 1,
          "visible imported walls keep their artwork in the preview");
    p.mesh.faces[1].renderFlags = 0;
    opt.collision = true;
    check(v.render(p, opt, 300, 300) && v.pick(150, 150).face == 1,
          "invisible walls remain selectable in collision view");
    p.mesh.faces[1].surface = 0;
    opt.collision = false;
    v.render(p, opt, 300, 300);
    for (int i = 0; i < 3; i++)
        p.mesh.vertices[i].color = 0xff00ff00;
    check(v.render(p, opt, 300, 300) && sample() == 0xff00, "vertex paint invalidates pixels");
    for (int i = 0; i < 3; i++)
        p.mesh.vertices[i].pos.y = -50.f;
    check(v.render(p, opt, 300, 300) && sample() == 0xff0000, "moving surface updates depth");
    opt.selectedFace = 0;
    check(v.render(p, opt, 300, 300) && sample() != 0xff0000, "face selection highlighted");
    opt.wire = true;
    check(v.render(p, opt, 300, 300), "wire toggle updates raster");
}

void roadUnderside() {
    Project p;
    deck(p, 75, 0);
    p.tiles.resize(1);
    constexpr std::uint32_t red = 0xff0000ffu;
    p.tiles[0].pixels.fill(red);
    Viewport v;
    v.frame(Vec3{0, 75, 0}, 600);
    auto checkSide = [&](bool below) {
        check(v.render(p, {}, 300, 300), "changing winding or orbit redraws the deck");
        check(v.pixels()[150 * 300 + 150] == red, "opaque road texture appears on both sides");
        auto hit = v.pick(150, 150);
        check(hit.valid && hit.face == 0 && std::abs(hit.pos.y - 75) < .01f,
              "both sides pick the road at its actual height");
        auto upper = v.project({0, 110, 0}), lower = v.project({0, 40, 0});
        check(upper.visible && lower.visible && upper.occluded == below && lower.occluded != below,
              "the road occludes only the point behind it");
    };
    auto& face = p.mesh.faces.front();
    checkSide(false);
    std::swap(face.b, face.c);
    checkSide(false);
    v.orbit(0, -230);
    checkSide(true);
    std::swap(face.b, face.c);
    checkSide(true);
}

void gameFaceCulling() {
    Project p;
    deck(p, 75, 0);
    auto& face = p.mesh.faces.front();
    std::swap(face.b, face.c); // Upward road, front side visible from above.
    constexpr std::uint32_t red = 0xff0000ffu;
    p.tiles.resize(1);
    p.tiles[0].pixels.fill(red);
    p.textureSides = TextureSides::Front;
    Viewport v;
    v.frame(Vec3{0, 75, 0}, 600);
    ViewOptions options;
    options.gameSides = true;
    auto preview = [&](bool visible) {
        check(v.render(p, options, 300, 300), "preview change invalidates cached pixels");
        check((v.pixels()[150 * 300 + 150] == red) == visible, "game-side texture visibility");
        check(v.pick(150, 150).face == (visible ? 0 : -1), "game preview picks only the visible side");
        check(!v.render(p, options, 300, 300), "unchanged side preview reuses cached pixels");
    };
    preview(true);
    v.orbit(0, -230);
    preview(false);
    // Keep the camera still. Switching tools or changing the project policy
    // must also refresh both the texture and the selection buffer.
    options.gameSides = false;
    preview(true);
    options.gameSides = true;
    preview(false);
    p.textureSides = TextureSides::Both;
    preview(true);
    p.textureSides = TextureSides::Front;
    preview(false);
    p.tiles[0].textureSides = TextureSides::Both;
    preview(true);
    set_face_sides(face, TextureSides::Front);
    preview(false);
    options.gameSides = false;
    preview(true);
    options.gameSides = true;
    preview(false);
    set_face_sides(face, TextureSides::Inherit);
    preview(true);
    p.tiles[0].textureSides = TextureSides::Inherit;
    preview(false);
    p.textureSides = TextureSides::Original;
    face.renderFlags = originalTriangle | (drawBackface << 24);
    preview(true);
    face.renderFlags = originalTriangle;
    preview(false);
    std::swap(face.b, face.c);
    preview(true);
    v.top();
    preview(false);
    std::swap(face.b, face.c);
    preview(true);
}

void controllerCamera() {
    for (int stage = 0; stage <= 8; ++stage) {
        check(camera_stage(stage, false, false, false, false) == (stage > 0 && stage < 8), "3D stages only");
        check(!camera_stage(stage, true, false, false, false), "modal captures input");
    }
    check(!camera_stage(3, false, true, false, false), "tile panel owns input");
    check(!camera_stage(3, false, false, true, false), "UV panel owns input");
    check(camera_stage(3, false, false, true, true), "3D face picking allows orbit");
    Project p;
    deck(p, 0, 0);
    for (int hz : {30, 60, 90, 120}) {
        Viewport v;
        v.frame(p);
        v.render(p, {}, 640, 480);
        const float dt = 1.f / hz;
        const auto centre = v.focus();
        const auto distance = v.distance();
        drive_camera(v, {0, 0, 0, 0, 0, .09f}, dt);
        check(v.distance() == distance, "trigger noise cannot zoom");
        drive_camera(v, {.7f, -.3f}, dt);
        check(v.focus().x != centre.x || v.focus().z != centre.z, "pan without cursor");
        v.render(p, {}, 640, 480);
        auto before = v.project(p.mesh.vertices[0].pos);
        drive_camera(v, {0, 0, .8f, -.5f}, dt);
        v.render(p, {}, 640, 480);
        auto after = v.project(p.mesh.vertices[0].pos);
        check(before.x != after.x || before.y != after.y, "orbit without cursor");
        for (int f = 0; f < hz; ++f)
            drive_camera(v, {0, 0, 0, 0, 0, .55f}, dt);
        check(std::abs(v.distance() / distance - std::exp(-.14f * 570.f * .014f * .5f)) < .0001f,
              "zoom speed is independent of refresh rate");
        drive_camera(v, {0, 0, 0, 0, 1, 0}, 10);
        check(v.distance() < distance, "bounded movement after a long frame");
    }
}
void camera() {
    Viewport v;
    Project p;
    deck(p, 0, 0);
    v.frame(p);
    v.render(p, {}, 640, 480);
    for (const auto& vertex : p.mesh.vertices)
        check(v.project(vertex.pos).visible, "fit shows every vertex");
    for (int k = 0; k < 10; k++) {
        v.orbit(80, 0);
        v.render(p, {}, 500, 360);
        auto spot = v.project({-20, 0, -50});
        auto hit = v.pick(spot.x, spot.y);
        check(spot.visible && hit.face == 0, "surface remains selectable during orbit");
        check(std::abs(hit.pos.x + 20) < 5 && std::abs(hit.pos.z + 50) < 5 && std::abs(hit.pos.y) < .02f,
              "perspective-correct world position");
    }
    auto anchor = v.focus();
    auto before = v.project(anchor);
    v.pan(16, 21);
    v.render(p, {}, 500, 360);
    auto after = v.project(anchor);
    check(std::abs(after.x - before.x - 16) < .15f && std::abs(after.y - before.y - 21) < .15f,
          "pan sensitivity matches drag");
    auto distance = v.distance();
    v.zoom(1);
    check(v.distance() < distance, "positive wheel moves in");
    v.zoom(-1);
    check(std::abs(v.distance() - distance) < .01f, "symmetric zoom");
    v.top();
    v.render(p, {}, 3840, 2160);
    auto low = v.project({0, -50, 0}), high = v.project({0, 120, 0});
    check(low.visible && low.x == high.x && low.y == high.y, "orthographic plan");
    check(v.pick(low.x, low.y).face == 0, "scaled high DPI picking");
    check(!v.pick(-1, 0).valid && !v.pick(3840, 800).valid, "outside viewport");
    auto empty = v.pick(30, 30);
    check(empty.valid && empty.face == -1 && empty.pos.y == 0, "empty space resolves to the ground");
    const auto nan = std::numeric_limits<float>::quiet_NaN();
    v.orbit(nan, nan);
    v.zoom(nan);
    v.pan(nan, nan);
    check(!v.render(p, {}, 3840, 2160), "ignore invalid input");
    check(!v.pick(nan, 100).valid, "invalid cursor is ignored");
}

void framing() {
    Viewport v;
    Project p;
    deck(p, 0, 0);
    deck(p, -4000, 0);
    p.mesh.faces.back().surface = 255;
    v.frame(p, true);
    check(v.focus().y == 0, "centre on drivable surfaces when opening a new project");
    v.frame(p);
    check(v.focus().y == -2000, "fit all includes the backdrop");
}

void clipping() {
    Project p;
    p.mesh.vertices = {{{-80, 0, 50}}, {{80, 0, 50}}, {{0, 150, -160}}};
    p.mesh.faces = {{0, 1, 2}, {-1, 0, 0}, {2, 2, 2}, {0, 1, 999}};
    Viewport v;
    v.top();
    v.frame(Vec3{0, 0, 0}, 100);
    v.render(p, {}, 240, 240);
    check(v.pick(120, 120).face == 0, "near plane crossing must clip instead of dropping triangle");
    p.mesh.vertices[0].pos.y = 200;
    p.mesh.vertices[1].pos.y = 200;
    v.render(p, {}, 240, 240);
    check(v.pick(120, 120).face == -1, "reject invalid, degenerate and behind-eye triangles");
    p.mesh.vertices[0].pos.y = std::numeric_limits<float>::infinity();
    v.render(p, {}, 0, 0);
    check(v.pick(0, 0).face == -1, "minimised view and malformed input");
}
} // namespace

int main() {
    layers();
    roadUnderside();
    gameFaceCulling();
    controllerCamera();
    camera();
    framing();
    clipping();
    std::printf("Track Lab viewport %u checks passed\n", checks);
}
