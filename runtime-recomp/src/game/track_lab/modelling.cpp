#include "modelling.hpp"
#include "viewport.hpp"

#ifndef DKR_TRACK_LAB_HEADLESS
#include "imgui/imgui.h"
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <numeric>
#include <utility>

namespace dkr::track_lab {
namespace {
constexpr float pi = 3.14159265359f;
using Mask = std::vector<std::uint8_t>;
std::array<int, 3> corners(Face f) {
    return {f.a, f.b, f.c};
}
bool valid(const Mesh& m, Face f) {
    for (auto v : corners(f))
        if (unsigned(v) >= m.vertices.size())
            return false;
    return true;
}
Mask pointMask(const Mesh& m, const Mask& marked) {
    Mask result(m.vertices.size());
    for (size_t i = 0; i < m.faces.size(); ++i)
        if (marked[i] && valid(m, m.faces[i])) {
            for (int k : corners(m.faces[i]))
                result[k] = 1;
        }
    return result;
}
bool selected(const Mask& mask) {
    return std::find(mask.begin(), mask.end(), 1) != mask.end();
}
Vec3 snapped(Vec3 p) {
    return {std::round(p.x), std::round(p.y), std::round(p.z)};
}
bool collapsed(const Mesh& mesh, Face f) {
    const auto a = snapped(mesh.vertices[f.a].pos), b = snapped(mesh.vertices[f.b].pos),
               c = snapped(mesh.vertices[f.c].pos);
    return length(cross(sub(b, a), sub(c, a))) < .5f;
}
bool fit(Vec3 p) {
    return std::abs(p.x) <= 32767.f && std::abs(p.y) <= 32767.f && std::abs(p.z) <= 32767.f;
}
bool newShape(ShapeTool how) {
    return how >= ShapeTool::Grid;
}
bool terrain(ShapeTool how) {
    return how >= ShapeTool::Raise && how <= ShapeTool::Roughen;
}
std::pair<float, float> plane(Vec3 v, int axis) {
    if (axis == 0)
        return {v.z, v.y};
    if (axis == 2)
        return {v.x, v.y};
    return {v.x, v.z};
}

void primitive(Mesh& m, ShapeTool kind, const ModelTools& t, Vec3 origin, int material) {
    const int n = std::clamp(t.divisions, 3, 48);
    const float d = std::clamp(t.size, 32.f, 12000.f), h = std::clamp(t.height, 16.f, 9000.f), r = d * .5f;
    auto point = [&](Vec3 local, float u, float v) {
        m.vertices.push_back({add(origin, local), u, v});
        return int(m.vertices.size()) - 1;
    };
    auto tri = [&](int a, int b, int c) { m.faces.push_back({a, b, c, material, 0}); };
    auto quad = [&](int a, int b, int c, int e) {
        tri(a, b, c);
        tri(a, c, e);
    };
    if (kind == ShapeTool::Grid || kind == ShapeTool::Ramp) {
        const int stride = n + 1;
        for (int z = 0; z <= n; z++)
            for (int x = 0; x <= n; x++) {
                const float u = float(x) / n, v = float(z) / n;
                const float rise = kind == ShapeTool::Ramp ? h * v * v : 0.f;
                int i = point({(u - .5f) * d, rise, (.5f - v) * d}, u * d / 240, v * d / 240);
                if (z && x)
                    quad(i - stride - 1, i - stride, i, i - 1);
            }
        return;
    }
    if (kind == ShapeTool::Arch) {
        // A half-ring with thickness and depth, including solid end caps.
        const float thickness = r * .22f, depth = d * .12f;
        int first = int(m.vertices.size());
        for (int i = 0; i <= n; i++) {
            const float u = float(i) / n, a = pi * u;
            for (int j = 0; j < 4; ++j) {
                const bool inside = j == 1 || j == 2;
                float radius = r - (inside ? thickness : 0.f);
                point({std::cos(a) * radius, std::sin(a) * radius * h / r, j >= 2 ? -depth : depth}, u * 4.f, float(j));
            }
            const int k = first + 4 * i;
            if (i)
                for (int j = 0; j < 4; ++j) {
                    const int next = (j + 1) % 4;
                    quad(k - 4 + j, k + j, k + next, k - 4 + next);
                }
        }
        int last = first + 4 * n;
        quad(first, first + 1, first + 2, first + 3);
        quad(last + 3, last + 2, last + 1, last);
        return;
    }
    if (kind == ShapeTool::Sphere) {
        const int bands = std::max(3, n / 2);
        const int bottom = point({0, 0, 0}, .5f, 0), top = point({0, h, 0}, .5f, 1);
        for (int y = 1; y < bands; ++y) {
            float v = float(y) / bands, lat = (v - .5f) * pi;
            for (int x = 0; x <= n; ++x) {
                float u = float(x) / n, a = 2 * pi * u, rad = r * std::cos(lat);
                int i = point({rad * std::cos(a), h * .5f * (1 + std::sin(lat)), rad * std::sin(a)}, u, v);
                if (!x)
                    continue;
                if (y == 1)
                    tri(bottom, i - 1, i);
                else
                    quad(i - n - 2, i - 1, i, i - n - 1);
                if (y == bands - 1)
                    tri(top, i, i - 1);
            }
        }
        return;
    }
    const auto bottom = point({0, 0, 0}, .5f, .5f), top = point({0, h, 0}, .5f, .5f);
    const bool cone = kind == ShapeTool::Cone;
    int a = 0, b = 0;
    for (int i = 0; i <= n; ++i) {
        float u = float(i) / n, angle = u * 2 * pi;
        const auto base = point({r * std::cos(angle), 0, r * std::sin(angle)}, u, 0);
        const auto rim = cone ? top : point({r * std::cos(angle), h, r * std::sin(angle)}, u, 1);
        if (i) {
            tri(bottom, a, base);
            if (cone)
                tri(a, top, base);
            else {
                quad(a, b, rim, base);
                tri(top, rim, b);
            }
        }
        a = base;
        b = rim;
    }
}

// Split the selected region only at its boundary. Interior seams stay shared.
void detach(Mesh& m, const Mask& mask) {
    Mask outside(m.faces.size());
    for (size_t i = 0; i < mask.size(); i++)
        outside[i] = !mask[i];
    const auto shared = pointMask(m, outside);
    std::vector<int> ids(m.vertices.size(), -1);
    for (size_t i = 0; i < mask.size(); i++)
        if (mask[i]) {
            auto& f = m.faces[i];
            for (auto* k : {&f.a, &f.b, &f.c})
                if (shared[*k]) {
                    auto& id = ids[*k];
                    if (id < 0) {
                        id = int(m.vertices.size());
                        auto v = m.vertices[*k];
                        m.vertices.push_back(v);
                    }
                    *k = id;
                }
        }
}

bool duplicateRegion(Mesh& m, Mask& marked, bool extrude, Vec3 delta, float height) {
    struct Boundary {
        int a{}, b{}, material{}, surface{}, count{};
        unsigned flags{};
    };
    std::map<std::pair<int, int>, Boundary> edges;
    std::vector<int> copies(m.vertices.size(), -1);
    if (extrude) {
        Vec3 normal{};
        for (size_t i = 0; i < marked.size(); i++)
            if (marked[i]) {
                auto f = m.faces[i];
                auto& verts = m.vertices;
                normal = add(normal, cross(sub(verts[f.b].pos, verts[f.a].pos), sub(verts[f.c].pos, verts[f.a].pos)));
                auto ids = corners(f);
                for (int j = 0; j < 3; j++) {
                    auto a = ids[j], b = ids[(j + 1) % 3];
                    auto& e = edges[std::minmax(a, b)];
                    e = {a, b, f.material, f.surface, e.count + 1, f.renderFlags};
                    if (e.count > 2)
                        return false;
                }
            }
        if (length(normal) < .001f)
            return false;
        delta = scale(unit(normal), height);
    }
    if (length(delta) < .5f)
        return false;
    size_t first = m.faces.size();
    for (size_t i = 0; i < marked.size(); ++i)
        if (marked[i]) {
            auto f = m.faces[i];
            for (auto ptr : {&f.a, &f.b, &f.c}) {
                auto& index = copies[*ptr];
                if (index == -1) {
                    auto v = m.vertices[*ptr];
                    v.pos = add(v.pos, delta);
                    index = int(m.vertices.size());
                    m.vertices.push_back(v);
                }
                *ptr = index;
            }
            if (extrude)
                m.faces[i] = f;
            else
                m.faces.push_back(f);
        }
    for (auto& [key, e] : edges)
        if (e.count == 1) {
            m.faces.push_back({e.a, e.b, copies[e.b], e.material, e.surface, e.flags});
            m.faces.push_back({e.a, copies[e.b], copies[e.a], e.material, e.surface, e.flags});
        }
    if (extrude)
        marked.resize(m.faces.size());
    else {
        marked.assign(m.faces.size(), 0);
        std::fill(marked.begin() + first, marked.end(), 1);
    }
    return true;
}
} // namespace

void ModelTools::select(const Mesh& m, int face, MaskTool how) {
    if (marked.size() != m.faces.size())
        marked.assign(m.faces.size(), 0);
    if (how == MaskTool::Clear || how == MaskTool::All) {
        std::fill(marked.begin(), marked.end(), how == MaskTool::All);
        return;
    }
    if (how == MaskTool::Invert) {
        for (auto& v : marked)
            v = !v;
        return;
    }
    if (unsigned(face) >= m.faces.size())
        return;
    const auto current = m.faces[face];
    if (how == MaskTool::Toggle || how == MaskTool::Add) {
        marked[face] = how == MaskTool::Add || !marked[face];
        return;
    }
    if (how == MaskTool::Material || how == MaskTool::Surface) {
        for (size_t i = 0; i < marked.size(); i++)
            marked[i] = how == MaskTool::Material ? m.faces[i].material == current.material
                                                  : m.faces[i].surface == current.surface;
        return;
    }
    if (how == MaskTool::Connected) {
        std::vector<std::vector<int>> adjacent(m.vertices.size());
        for (size_t i = 0; i < m.faces.size(); i++)
            if (valid(m, m.faces[i]))
                for (int v : corners(m.faces[i]))
                    adjacent[v].push_back(int(i));
        std::vector<int> work{face};
        marked.assign(m.faces.size(), 0);
        marked[face] = 1;
        while (!work.empty()) {
            int at = work.back();
            work.pop_back();
            if (!valid(m, m.faces[at]))
                continue;
            for (auto v : corners(m.faces[at])) {
                for (int i : adjacent[v])
                    if (!marked[i]) {
                        marked[i] = 1;
                        work.push_back(i);
                    }
                adjacent[v].clear();
            }
        }
        return;
    }
    if (!selected(marked))
        marked[face] = 1;
    auto previous = marked;
    if (how == MaskTool::Shrink)
        for (auto& f : previous)
            f = !f;
    auto points = pointMask(m, previous);
    for (size_t i = 0; i < marked.size(); i++)
        if (valid(m, m.faces[i]))
            for (int v : corners(m.faces[i]))
                if (points[v])
                    marked[i] = how == MaskTool::Grow;
}

bool ModelTools::apply(Project& p, History& history, int& face, int& vertex, Vec3 focus, ShapeTool how,
                       std::string& message) {
    auto fail = [&](std::string why) {
        message = std::move(why);
        return false;
    };
    const auto& src = p.mesh;
    if (!newShape(how) && unsigned(face) >= src.faces.size())
        return fail("Choose a face first.");
    if (p.tiles.empty())
        return fail("Make a texture tile first.");
    for (const auto& f : src.faces)
        if (!valid(src, f))
            return fail("Fix missing vertices before editing.");
    Mesh m = src;
    auto mask = marked;
    if (mask.size() != m.faces.size())
        mask.assign(m.faces.size(), 0);
    if (!selected(mask) && !newShape(how))
        mask[face] = 1;
    const auto material = std::clamp(p.roadMaterial, 0, int(p.tiles.size()) - 1);
    if (newShape(how)) {
        size_t first = m.faces.size();
        primitive(m, how, *this, focus, material);
        mask.assign(m.faces.size(), 0);
        std::fill(mask.begin() + first, mask.end(), 1);
    } else if (how == ShapeTool::Extrude || how == ShapeTool::Clone) {
        if (!duplicateRegion(m, mask, how == ShapeTool::Extrude, amount, height))
            return fail("Use an open patch for Extrude, or choose an offset for Copy.");
    } else if (how == ShapeTool::Flip || how == ShapeTool::SetMaterial || how == ShapeTool::SetSurface) {
        auto base = m.faces[face];
        for (size_t i = 0; i < mask.size(); ++i)
            if (mask[i]) {
                auto& f = m.faces[i];
                if (how == ShapeTool::Flip)
                    std::swap(f.a, f.c);
                if (how == ShapeTool::SetMaterial)
                    f.material = base.material;
                if (how == ShapeTool::SetSurface)
                    f.surface = base.surface;
            }
    } else {
        if (isolate || how == ShapeTool::PlanarUV)
            detach(m, mask);
        auto points = pointMask(m, mask);
        Vec3 centre{};
        int count = 0;
        for (size_t i = 0; i < points.size(); i++)
            if (points[i]) {
                centre = add(centre, m.vertices[i].pos);
                ++count;
            }
        if (!count)
            return fail("Mark some faces first.");
        centre = scale(centre, 1.f / count);
        const Vec3 pivot = terrain(how) && unsigned(vertex) < m.vertices.size() ? m.vertices[vertex].pos : centre;
        std::vector<Vec3> sums;
        std::vector<int> weights;
        if (how == ShapeTool::Smooth) {
            sums.resize(m.vertices.size());
            weights.resize(m.vertices.size());
            for (size_t i = 0; i < mask.size(); i++)
                if (mask[i]) {
                    auto ids = corners(m.faces[i]);
                    for (int a : ids)
                        for (int b : ids)
                            if (a != b) {
                                sums[a] = add(sums[a], m.vertices[b].pos);
                                weights[a]++;
                            }
                }
        }
        const float rad = amount.x * pi / 180.f, c = std::cos(rad), s = std::sin(rad);
        bool changed = false;
        for (size_t i = 0; i < points.size(); i++)
            if (points[i]) {
                auto& v = m.vertices[i];
                const auto old = v.pos;
                auto q = sub(v.pos, pivot);
                if (how == ShapeTool::PlanarUV) {
                    auto [u, t] = plane(q, axis);
                    v.u = u / std::max(size, 1.f);
                    v.v = t / std::max(size, 1.f);
                    changed = true;
                } else if (how == ShapeTool::Move)
                    v.pos = add(v.pos, amount);
                else if (how == ShapeTool::Rotate) {
                    if (axis == 0)
                        v.pos = add(pivot, {q.x, q.y * c - q.z * s, q.y * s + q.z * c});
                    if (axis == 1)
                        v.pos = add(pivot, {q.x * c + q.z * s, q.y, q.z * c - q.x * s});
                    if (axis == 2)
                        v.pos = add(pivot, {q.x * c - q.y * s, q.x * s + q.y * c, q.z});
                } else if (how == ShapeTool::Scale)
                    v.pos = add(pivot, scale({q.x * amount.x, q.y * amount.y, q.z * amount.z}, .01f));
                else if (terrain(how)) {
                    const float k = std::clamp(1.f - std::hypot(q.x, q.z) / std::max(size, 1.f), 0.f, 1.f);
                    const float falloff = k * k * (3.f - 2.f * k),
                                weight = std::clamp(strength * .01f, 0.f, 1.f) * falloff;
                    if (how == ShapeTool::Raise)
                        v.pos.y += height * weight;
                    if (how == ShapeTool::Lower)
                        v.pos.y -= height * weight;
                    if (how == ShapeTool::Smooth && weights[i])
                        v.pos.y += (sums[i].y / weights[i] - v.pos.y) * weight;
                    if (how == ShapeTool::Flatten)
                        v.pos.y += (focus.y - v.pos.y) * weight;
                    if (how == ShapeTool::Roughen)
                        v.pos.y += height * weight * std::sin(old.x * .021f + old.z * .031f) *
                                   std::cos(old.x * .017f - old.z * .018f);
                }
                changed |= old.x != v.pos.x || old.y != v.pos.y || old.z != v.pos.z;
            }
        if (!changed)
            return fail("No vertices moved. Adjust the amount or terrain radius.");
    }
    if (m.faces.size() > 24576 || m.vertices.size() > 200000)
        return fail("This edit is too large. Try fewer divisions or a smaller selection.");
    for (auto& v : m.vertices)
        if (!fit(v.pos) || !std::isfinite(v.u) || !std::isfinite(v.v))
            return fail("The edit would move geometry outside the level.");
    for (size_t i = 0; i < m.faces.size(); ++i) {
        if (collapsed(m, m.faces[i]) && (i >= src.faces.size() || !collapsed(src, src.faces[i])))
            return fail("This edit would flatten a triangle to a line. Try a smaller move or fewer divisions.");
    }
    constexpr const char* names[] = {"Move faces",     "Rotate faces",    "Scale faces",   "Copy faces",
                                     "Extrude region", "Flip faces",      "Project UVs",   "Match tile",
                                     "Match surface",  "Raise terrain",   "Lower terrain", "Smooth heights",
                                     "Level terrain",  "Roughen terrain", "Terrain grid",  "Cylinder",
                                     "Cone",           "Sphere",          "Arch",          "Ramp"};
    auto name = names[int(how)];
    history.record(p, name);
    p.mesh = std::move(m);
    p.customMesh = true;
    marked = std::move(mask);
    if (unsigned(face) >= marked.size() || !marked[face])
        face = int(std::find(marked.begin(), marked.end(), 1) - marked.begin());
    auto f = p.mesh.faces.at(face);
    if (vertex != f.a && vertex != f.b && vertex != f.c)
        vertex = f.a;
    message = std::string(name) + " applied. Use Undo to restore.";
    return true;
}

bool set_section_sides(Project& p, History& history, const ModelTools& tools, TextureSides sides,
                       std::string& message) {
    const auto& mask = tools.marked;
    auto& faces = p.mesh.faces;
    if (mask.size() != faces.size() || !selected(mask)) {
        message = "Mark some faces first.";
        return false;
    }
    if (sides != TextureSides::Inherit && sides != TextureSides::Both && sides != TextureSides::Front) {
        message = "Choose Inherit, Both sides or Front only.";
        return false;
    }
    // One selection is one undo step. Keep the source triangle byte, batch
    // flags, geometry and every unmarked face exactly as they were.
    bool changed = false;
    for (size_t i = 0; i < faces.size(); ++i) {
        if (!mask[i] || face_sides(faces[i]) == sides)
            continue;
        if (!changed)
            history.record(p, "Section sides");
        set_face_sides(faces[i], sides);
        changed = true;
    }
    if (!changed)
        return false;
    p.customMesh = true;
    message = sides == TextureSides::Inherit ? "Marked faces now follow their tile settings."
                                             : "Section sides updated. Preview the result in Test.";
    return true;
}

#ifndef DKR_TRACK_LAB_HEADLESS
namespace {
namespace ui = ImGui;
struct Panel {
    std::string id;
    ModelTools tools;
    int lastFace{-1}, tab{}, shape{}, op{};
    Vec3 translation{0, 120, 0}, percent{110, 110, 110};
    float degrees{15};
    bool addNext{};
};
Panel panel;
bool sectionSides(Project& p, History& history, const ModelTools& tools, std::string& message) {
    constexpr TextureSides options[] = {TextureSides::Inherit, TextureSides::Both, TextureSides::Front};
    constexpr const char* labels[] = {"Inherit", "Both sides", "Front only"};
    bool any = false, mixed = false, changed = false;
    auto current = TextureSides::Inherit;
    for (size_t i = 0; i < tools.marked.size(); ++i) {
        if (!tools.marked[i])
            continue;
        auto side = face_sides(p.mesh.faces[i]);
        if (any && side != current) {
            mixed = true;
            break;
        }
        any = true;
        current = side;
    }
    const char* preview = !any ? "Mark faces first" : mixed ? "Mixed" : labels[0];
    if (any && !mixed)
        for (int i = 0; i < 3; ++i)
            if (options[i] == current)
                preview = labels[i];
    ui::TextUnformatted("Section sides");
    ui::BeginDisabled(!any);
    ui::SetNextItemWidth(-1);
    if (ui::BeginCombo("##SectionSides", preview)) {
        for (int i = 0; i < 3; ++i) {
            bool active = !mixed && current == options[i];
            if (ui::Selectable(labels[i], active))
                changed = set_section_sides(p, history, tools, options[i], message);
            if (active)
                ui::SetItemDefaultFocus();
        }
        ui::EndCombo();
    }
    ui::EndDisabled();
    return changed;
}
bool fullButton(const char* title) {
    return ui::Button(title, {-1.f, 0});
}
void slider(const char* name, float& n, float lo, float hi, const char* fmt = "%.0f") {
    ui::TextUnformatted(name);
    ui::PushID(name);
    ui::SetNextItemWidth(-1);
    ui::SliderFloat("##value", &n, lo, hi, fmt, ImGuiSliderFlags_AlwaysClamp);
    ui::PopID();
}
template <class F> void pair(const char* a, const char* b, F run) {
    float half = (ui::GetContentRegionAvail().x - ui::GetStyle().ItemSpacing.x) * .5f;
    if (ui::Button(a, {half, 0}))
        run(false);
    ui::SameLine();
    if (fullButton(b))
        run(true);
}
void vectorControls(Vec3& v, bool scaling) {
    float lo = scaling ? 5.f : -3500.f, hi = scaling ? 300.f : 3500.f;
    const char* fmt = scaling ? "%.0f%%" : "%.0f";
    slider("X", v.x, lo, hi, fmt);
    slider("Height", v.y, lo, hi, fmt);
    slider("Z", v.z, lo, hi, fmt);
}
void axes(int& axis) {
    ui::TextUnformatted("Axis");
    ui::SetNextItemWidth(-1);
    ui::Combo("##Axis", &axis, "X\0Y (vertical)\0Z\0");
}
} // namespace
void clear_modelling() {
    panel = {};
}
void show_selection(ViewOptions& options) {
    options.marked = &panel.tools.marked;
}

bool draw_modelling(Project& p, History& history, int& face, int& vertex, Vec3 focus, std::string& message) {
    ui::PushID("Additional modelling tools");
    if (panel.id != p.id || panel.tools.marked.size() != p.mesh.faces.size()) {
        clear_modelling();
        panel.id = p.id;
        panel.tools.marked.resize(p.mesh.faces.size());
    }
    auto& t = panel.tools;
    auto mark = [&](MaskTool action) { t.select(p.mesh, face, action); };
    if (panel.addNext && panel.lastFace != face)
        mark(MaskTool::Add);
    panel.lastFace = face;
    bool changed = false;
    auto apply = [&](ShapeTool action) { changed |= t.apply(p, history, face, vertex, focus, action, message); };
    const auto count = std::count(t.marked.begin(), t.marked.end(), 1);
    const bool picked = unsigned(face) < p.mesh.faces.size();
    ui::TextColored({1, .79f, .37f, 1}, "Advanced mesh");
    if (picked)
        ui::Text("Face %d   /   %d marked", face + 1, int(count));
    else
        ui::TextUnformatted("No face selected");
    ui::SetNextItemWidth(-1);
    ui::Combo("##MeshAction", &panel.tab, "Select faces\0Transform\0Surface and UV\0Terrain brush\0Add shape\0");
    ui::Separator();
    if (panel.tab == 0) {
        ui::TextWrapped("Tap a face in the view. Green faces move together.");
        if (ui::Checkbox("Add as I pick", &panel.addNext) && panel.addNext)
            mark(MaskTool::Add);
        if (fullButton(picked && t.marked[face] ? "Unmark face" : "Mark face"))
            mark(MaskTool::Toggle);
        changed |= sectionSides(p, history, t, message);
        if (fullButton("Connected faces"))
            mark(MaskTool::Connected);
        pair("Same tile", "Surface", [&](bool b) { mark(b ? MaskTool::Surface : MaskTool::Material); });
        pair("Grow", "Shrink", [&](bool b) { mark(b ? MaskTool::Shrink : MaskTool::Grow); });
        pair("All", "Invert", [&](bool b) { mark(b ? MaskTool::Invert : MaskTool::All); });
        if (fullButton("Clear selection")) {
            mark(MaskTool::Clear);
            panel.addNext = false;
        }
        if (fullButton("Transform selection"))
            panel.tab = 1;
    } else if (panel.tab == 1) {
        ui::SetNextItemWidth(-1);
        ui::Combo("##Transform", &panel.op, "Move\0Rotate\0Scale\0Copy and move\0Extrude region\0");
        if (panel.op == 0 || panel.op == 3) {
            vectorControls(panel.translation, false);
            t.amount = panel.translation;
        }
        if (panel.op == 1) {
            axes(t.axis);
            slider("Angle", panel.degrees, -180, 180, "%.1f degrees");
            t.amount.x = panel.degrees;
        }
        if (panel.op == 2) {
            vectorControls(panel.percent, true);
            t.amount = panel.percent;
        }
        if (panel.op == 4)
            slider("Depth", t.height, 5, 2400);
        if (panel.op < 3)
            ui::Checkbox("Split shared edges", &t.isolate);
        constexpr ShapeTool actions[] = {ShapeTool::Move, ShapeTool::Rotate, ShapeTool::Scale, ShapeTool::Clone,
                                         ShapeTool::Extrude};
        if (fullButton("Apply transform"))
            apply(actions[panel.op]);
        ui::TextWrapped(panel.op == 4 ? "The marked area rises along its average normal."
                                      : "Rotate and scale around the middle of the selection.");
    } else if (panel.tab == 2) {
        changed |= sectionSides(p, history, t, message);
        ui::TextWrapped("These settings apply to the marked faces. Inherit uses each tile's setting.");
        ui::Separator();
        ui::TextWrapped("Pick a source face. Copy its art or driving surface onto the marked area.");
        if (fullButton("Match tile"))
            apply(ShapeTool::SetMaterial);
        if (fullButton("Match surface"))
            apply(ShapeTool::SetSurface);
        if (fullButton("Flip normals"))
            apply(ShapeTool::Flip);
        axes(t.axis);
        slider("Units per repeat", t.size, 32, 4096);
        if (fullButton("Project texture"))
            apply(ShapeTool::PlanarUV);
        ui::TextWrapped("Projection separates the UV boundary so neighbouring faces keep their art.");
    } else if (panel.tab == 3) {
        slider("Radius", t.size, 32, 4200);
        slider("Height", t.height, 1, 640);
        slider("Strength", t.strength, 1, 100, "%.0f%%");
        pair("Raise", "Lower", [&](bool b) { apply(b ? ShapeTool::Lower : ShapeTool::Raise); });
        pair("Smooth", "Roughen", [&](bool b) { apply(b ? ShapeTool::Roughen : ShapeTool::Smooth); });
        if (fullButton("Level to focus"))
            apply(ShapeTool::Flatten);
        ui::TextWrapped("Pick a corner in the marked area. Heights fade out towards the edge of the brush.");
    } else {
        ui::SetNextItemWidth(-1);
        ui::Combo("##Primitive", &panel.shape, "Terrain grid\0Cylinder\0Cone\0Sphere\0Arch\0Ramp\0");
        slider("Width", t.size, 64, 4800);
        if (panel.shape != 0)
            slider("Height", t.height, 16, 2400);
        ui::TextUnformatted("Divisions");
        ui::SetNextItemWidth(-1);
        ui::SliderInt("##ShapeDetail", &t.divisions, 3, 48, "%d", ImGuiSliderFlags_AlwaysClamp);
        constexpr ShapeTool shapes[] = {ShapeTool::Grid,   ShapeTool::Cylinder, ShapeTool::Cone,
                                        ShapeTool::Sphere, ShapeTool::Arch,     ShapeTool::Ramp};
        if (fullButton("Place at focus"))
            apply(shapes[panel.shape]);
        ui::TextWrapped("Pan to place the centre. The new solid shape is marked for the next edit.");
    }
    if (panel.tab != 0 && fullButton("Edit selection"))
        panel.tab = 0;
    ui::PopID();
    return changed;
}
#endif
} // namespace dkr::track_lab
