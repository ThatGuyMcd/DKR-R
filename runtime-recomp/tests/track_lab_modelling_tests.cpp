#include "track_lab/modelling.hpp"
#include "track_lab/scenery.hpp"
#include "track_lab/uv_editor.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>

using namespace dkr::track_lab;
namespace {
unsigned checks;
void check(bool ok, const std::string& why) {
    ++checks;
    if (!ok)
        throw std::runtime_error(why);
}
struct Scene {
    Project p = starter(5, "mesh-test");
    ModelTools tool;
    int face{-1}, vertex{-1};
    History history;
    std::string error;
    bool tryApply(ShapeTool action, Vec3 pivot = {}) {
        return tool.apply(p, history, face, vertex, pivot, action, error);
    }
    void apply(ShapeTool action, Vec3 pivot = {}) {
        if (!tryApply(action, pivot))
            throw std::runtime_error(error);
        check(p.customMesh && unsigned(face) < p.mesh.faces.size() && unsigned(vertex) < p.mesh.vertices.size(),
              "selection in bounds after edit");
    }
    int marked() const {
        return int(std::count(tool.marked.begin(), tool.marked.end(), 1));
    }
    void mark(MaskTool action) {
        tool.select(p.mesh, face, action);
    }
};
void primitives() {
    for (auto kind :
         {ShapeTool::Grid, ShapeTool::Ramp, ShapeTool::Cylinder, ShapeTool::Sphere, ShapeTool::Cone, ShapeTool::Arch}) {
        Scene s;
        s.apply(kind, {60, 25, -50});
        auto& m = s.p.mesh;
        check(!m.faces.empty() && s.marked() == int(m.faces.size()), "all primitive faces marked");
        for (auto f : m.faces) {
            auto a = m.vertices.at(f.a).pos, b = m.vertices.at(f.b).pos, c = m.vertices.at(f.c).pos;
            check(length(cross(sub(b, a), sub(c, a))) > .5f, "primitive faces have area");
        }
        check(s.history.step(s.p, false) && m.faces.empty(), "one undo removes one primitive");
        check(s.history.step(s.p, true) && !m.faces.empty(), "redo restores primitive");
        auto before = m.faces.size();
        check(!s.tryApply(kind, {40000, 0, 0}) && m.faces.size() == before, "out of range shape discarded");
    }
}
void groups() {
    Scene s;
    auto& t = s.tool;
    t.divisions = 3;
    s.apply(ShapeTool::Grid);
    const int gridSize = int(s.p.mesh.faces.size());
    s.p.roadMaterial = 1;
    s.apply(ShapeTool::Cone, {800, 0, 0});
    s.mark(MaskTool::Material);
    check(s.marked() == 6, "match tile mask");
    s.mark(MaskTool::Invert);
    check(s.marked() == gridSize, "invert mask");
    s.mark(MaskTool::Surface);
    check(s.marked() == gridSize + 6, "match surface mask");
    s.face = 0;
    s.mark(MaskTool::Connected);
    check(s.marked() == gridSize, "connected region excludes separate object");
    s.mark(MaskTool::Clear);
    s.mark(MaskTool::Toggle);
    s.mark(MaskTool::Grow);
    check(s.marked() > 1 && s.marked() < gridSize, "grow one ring");
    s.mark(MaskTool::Shrink);
    check(s.marked() == 1, "shrink back");
    s.mark(MaskTool::Connected);
    s.face = gridSize;
    s.apply(ShapeTool::SetMaterial);
    check(s.p.mesh.faces[0].material == 1, "tile from unmarked source face");
    s.apply(ShapeTool::Extrude);
    check(int(s.p.mesh.faces.size()) == gridSize + 6 + 24, "only outside edges get sides");
    t.amount = {500, 0, 0};
    s.apply(ShapeTool::Clone);
    check(s.marked() == gridSize, "select duplicate");
    s.apply(ShapeTool::Flip);
    s.apply(ShapeTool::PlanarUV);
}
void sectionSides() {
    Project p = starter(0, "section-sides");
    auto& faces = p.mesh.faces;
    ModelTools tools;
    History history;
    std::string message;
    auto apply = [&](TextureSides sides) { return set_section_sides(p, history, tools, sides, message); };
    const bool manual = p.customMesh;
    constexpr unsigned imported = originalTriangle | ((drawBackface | 0x80u) << 24) | 0x4010u;
    faces[0].renderFlags = imported;
    p.textureSides = TextureSides::Original;
    p.tiles[faces[0].material].textureSides = TextureSides::Front;
    set_face_sides(faces[2], TextureSides::Front);
    set_face_sides(faces[1], TextureSides::Both);
    const unsigned unmarked = faces[1].renderFlags;
    check(!apply(TextureSides::Front) && history.past.empty(), "empty section makes no edit");
    tools.select(p.mesh, 0, MaskTool::Add);
    tools.select(p.mesh, 2, MaskTool::Add);
    check(apply(TextureSides::Both) && p.customMesh && history.past.size() == 1, "one undo step for a mixed selection");
    check(face_sides(faces[0]) == TextureSides::Both && face_sides(faces[2]) == TextureSides::Both,
          "both sides applied to every marked face");
    check(effective_sides(faces[0], p.tiles, p.textureSides) == TextureSides::Both,
          "section overrides tile and course settings");
    check(!apply(TextureSides::Both) && history.past.size() == 1, "unchanged choices do not dirty history");
    check(history.step(p, false) && p.customMesh == manual && faces[0].renderFlags == imported &&
              face_sides(faces[2]) == TextureSides::Front,
          "undo restores mixed values and route mode");
    check(history.step(p, true) && face_sides(faces[2]) == TextureSides::Both, "redo restores section sides");
    check(apply(TextureSides::Front) && face_sides(faces[0]) == TextureSides::Front &&
              face_sides(faces[2]) == TextureSides::Front && faces[1].renderFlags == unmarked,
          "front only leaves unmarked faces unchanged");
    auto copy = p;
    check(operate(copy, 0, Operation::Divide, 0, {}), "subdivide an overridden triangle");
    check(copy.mesh.faces.back().renderFlags == faces[0].renderFlags &&
              copy.mesh.faces[faces.size()].renderFlags == faces[0].renderFlags,
          "new triangles retain section settings and imported flags");
    check(apply(TextureSides::Inherit) && faces[0].renderFlags == imported &&
              face_sides(faces[2]) == TextureSides::Inherit && faces[1].renderFlags == unmarked,
          "inherit clears only marked overrides and keeps all original bits");
    check(effective_sides(faces[0], p.tiles, p.textureSides) == TextureSides::Front,
          "cleared section falls back to its tile");
    check(history.step(p, false) && face_sides(faces[0]) == TextureSides::Front,
          "clearing section settings is reversible");
    tools.select(p.mesh, 0, MaskTool::Clear);
    check(!apply(TextureSides::Both) && history.future.size() == 1, "cleared selection preserves redo history");
}

void terrain() {
    Scene s;
    s.tool.divisions = 8;
    s.apply(ShapeTool::Grid);
    auto& m = s.p.mesh;
    s.vertex = 40;
    s.face = 54;
    s.tool.size = 180;
    s.apply(ShapeTool::Raise);
    check(m.vertices.at(40).pos.y > 100 && m.vertices.at(0).pos.y == 0, "radial falloff");
    s.apply(ShapeTool::Smooth);
    check(m.vertices.at(40).pos.y < s.tool.height, "height smoothing");
    s.apply(ShapeTool::Roughen);
    s.apply(ShapeTool::Flatten, {0, 35, 0});
    check(std::abs(m.vertices.at(40).pos.y - 35) < .01f, "level brush");
    s.apply(ShapeTool::Lower);
    check(m.vertices.at(40).pos.y < 0, "lower terrain");
}
void transforms() {
    Scene s;
    s.tool.divisions = 3;
    s.apply(ShapeTool::Grid);
    auto& m = s.p.mesh;
    s.tool.amount = {0, 200, 0};
    s.apply(ShapeTool::Move);
    check(m.vertices.front().pos.y == 200, "translate region");
    s.tool.amount = {90, 0, 0};
    s.apply(ShapeTool::Rotate);
    check(std::abs(m.vertices.front().pos.x - 300) < .03f, "rotate around centre");
    s.tool.amount = {50, 100, 50};
    s.apply(ShapeTool::Scale);
    check(std::abs(m.vertices.front().pos.x - 150) < .03f, "scale around centre");
    s.tool.amount = {0, 0, 0};
    auto before = s.history.past.size();
    check(!s.tryApply(ShapeTool::Scale) && s.history.past.size() == before,
          "collapsed edit leaves undo history untouched");
    s.mark(MaskTool::Clear);
    s.mark(MaskTool::Toggle);
    s.tool.isolate = true;
    s.tool.amount = {0, 100, 0};
    auto size = m.vertices.size();
    s.apply(ShapeTool::Move);
    check(m.vertices.size() > size && m.vertices[m.faces[1].a].pos.y == 200, "isolated motion preserves neighbours");
}
void scenery() {
    for (int i : {0, 1, 2, 3, 4, 6}) {
        auto p = starter(i, "test-landscape");
        p.scenery = false;
        regenerate(p);
        const auto original = p.mesh.faces.size();
        const auto gates = p.samples.size();
        check(add_scenery(p, p.theme), "landscape added");
        const auto total = p.mesh.faces.size(), tiles = p.tiles.size();
        check(total > original && total < original + 4100 && p.samples.size() == gates, "bounded art leaves AI intact");
        auto& mesh = p.mesh;
        for (auto j = original; j < total; ++j) {
            auto f = mesh.faces[j];
            check(f.surface == 255 && unsigned(f.material) < tiles, "scenery is non-solid");
            auto a = mesh.vertices.at(f.a).pos, b = mesh.vertices.at(f.b).pos, c = mesh.vertices.at(f.c).pos;
            check(length(cross(sub(b, a), sub(c, a))) > .5f, "decorative triangles have area");
        }
        check(!add_scenery(p, 1) && mesh.faces.size() == total, "no duplicate scenery");
        p.scenery = true;
        regenerate(p);
        check(p.scenery && p.tiles.size() == tiles && mesh.faces.size() == total, "regeneration reuses existing tiles");
    }
    Project empty;
    check(!add_scenery(empty, 0) && empty.tiles.empty(), "empty project is unchanged");
}
void textureMapping() {
    Project p;
    p.tiles.resize(2);
    auto& m = p.mesh;
    m.vertices = {{{0, 0, 0}, 0, 0, 0xff112233}, {{0, 0, 100}, 0, 1}, {{100, 0, 100}, 1, 1}, {{100, 0, 0}, 1, 0}};
    m.faces = {{0, 1, 2, 0, 4, 0x10}, {0, 2, 3, 0, 4, 0x10}};
    History h;
    uv::Selection s;
    std::string note;
    int vertex = 0;
    auto run = [&](uv::Command cmd, bool record = true) { return s.apply(p, h, 0, vertex, cmd, note, record); };
    using uv::Tool;
    using Mode = uv::Pick;
    s.pick(m, 0, 0, Mode::Vertex);
    check(s.mask[0] == 1 && s.mask[1] == 1, "linked point selects all references");
    check(run({Tool::Move, {.25f, .5f}}) && m.vertices.size() == 4 && uv::get(m, 1, 0) == uv::Coord{.25f, .5f},
          "linked point moves both faces without a seam");
    check(h.step(p, false), "undo linked nudge");
    s.pick(m, 0, 0, Mode::Island);
    check(s.mask[0] == 7 && s.mask[1] == 7, "island crosses a shared edge");
    s.pick(m, 0, 0, Mode::Corner);
    check(run({Tool::Move, {.25f, .5f}}), "move one corner");
    check(m.vertices.size() == 5 && vertex == 4 && m.faces[0].a == 4 && m.faces[1].a == 0, "automatic seam splitting");
    check(m.vertices[4].color == 0xff112233 && m.faces[0].surface == 4 && m.faces[0].renderFlags == 0x10,
          "retain tint and collision");
    check(run({Tool::Move, {.25f, .5f}}, false) && h.past.size() == 1 && m.vertices.size() == 5,
          "drag coalesces and reuses seam");
    check(uv::get(m, 0, 0) == uv::Coord{.5f, 1} && uv::get(m, 1, 0) == uv::Coord{}, "adjacent face UV is unchanged");
    check(h.step(p, false) && m.vertices.size() == 4 && !p.customMesh, "one undo restores sharing and route mode");
    check(h.step(p, true) && m.vertices.size() == 5 && p.customMesh, "redo keeps the edit");
    s.pick(m, 0, 0, Mode::Island);
    check(s.mask[1] == 0, "a split edge ends the island");
    s.pick(m, 1, 0, Mode::Face, true);
    check(run({Tool::Weld}) && m.vertices.size() == 4 && m.faces[0].a == m.faces[1].a, "weld equivalent corners");
    check(uv::get(m, 0, 0) == uv::Coord{.25f, .5f}, "weld uses mean UV");
    s.pick(m, 0, 0, Mode::Face);
    check(run({Tool::Split}) && m.vertices.size() == 6, "split without altering UVs");
    s.pin(true);
    check(!run({Tool::Move, {.1f, .1f}}), "pinned selection cannot be nudged");
    s.pin(false);
    s.pick(m, 0, 0, Mode::Corner);
    s.pin(true);
    s.pick(m, 0, 0, Mode::Face);
    auto before = uv::get(m, 0, 0);
    check(run({Tool::Turn, {}, 90}) && uv::get(m, 0, 0) == before, "pin survives rotation");
    check(!run({Tool::Unwrap}), "packing does not move pinned corners");
    s.pin(false);
    s.pick(m, 1, 0, Mode::Face, true);
    check(run({Tool::Unwrap}), "unfold and pack two islands");
    auto box = s.bounds(m);
    check(box.lo.u > 0 && box.lo.v > 0 && box.hi.u < 1 && box.hi.v < 1, "packing leaves a gutter");
    for (int i = 0; i < 2; ++i) {
        auto a = uv::get(m, i, 0), b = uv::get(m, i, 1), c = uv::get(m, i, 2);
        check(std::abs(uv::area(b - a, c - a)) > .01f, "unwrapped triangles have area");
    }
    check(run({Tool::Scale, {-2, .5f}}) && run({Tool::Pack}), "flip scale and repack");
    check(run({Tool::Planar, {}, 50, 1}) && uv::get(m, 0, 2) == uv::Coord{2, 2}, "planar XZ projection");
    check(run({Tool::Position, {3, 2}}) && s.bounds(m).centre() == uv::Coord{3, 2}, "position by selection centre");
    check(run({Tool::Stretch}) && s.bounds(m).span() == uv::Coord{1, 1}, "stretch to tile");
    check(run({Tool::Tile, {}, 1, 1, 1}) && m.faces[0].material == 1 && m.faces[1].material == 1, "retile selection");
    check(!run({Tool::Tile, {}, 1, 1, 2}), "reject unknown material");
    s.pick(m, 0, 0, Mode::Corner);
    check(run({Tool::Move, {.02f, .041f}}) && run({Tool::Snap, {}, 1.f / 32}) &&
              uv::get(m, 0, 0) == uv::Coord{1.f / 32, 1.f / 32},
          "snap to pixels");
    auto n = h.past.size();
    check(!run({Tool::Scale, {2e8f, 2e8f}, 1, 1, 0, 2}) && n == h.past.size(),
          "reject unsafe coordinates without history");
    auto route = starter(0, "uv-test");
    p = std::move(route);
    s.sync(p.mesh);
    s.mask.assign(m.faces.size(), 7);
    vertex = m.faces[0].a;
    check(run({Tool::Road, {}, 260}), "route projection");
    for (size_t i = 0; i < m.faces.size(); ++i) {
        auto a = uv::get(m, int(i), 0), b = uv::get(m, int(i), 1), c = uv::get(m, int(i), 2);
        check(std::max({a.v, b.v, c.v}) - std::min({a.v, b.v, c.v}) < 8, "lap seam does not stretch over entire road");
    }
    check(run({Tool::Box, {}, 200}), "box projection");
    check(run({Tool::Fit}) && s.bounds(m).span().u <= 1.00001f && s.bounds(m).span().v <= 1.00001f,
          "fit all with constant aspect");
}
} // namespace
int main() {
    primitives();
    groups();
    sectionSides();
    terrain();
    transforms();
    scenery();
    textureMapping();
    std::printf("Track Lab modelling %u checks passed\n", checks);
}
