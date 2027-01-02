#pragma once
#include "prop_builder.hpp"
#include "prop_catalog.hpp"
#include "prop_billboard.hpp"
#include "prop_edit.hpp"
#include "prop_uv.hpp"
#include "prop_materials.hpp"
#include "viewport.hpp"
#include "workshop.hpp"
#include "camera_input.hpp"
#include "imgui/imgui.h"
#include "imgui/imgui_internal.h"
#include <future>
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <numeric>
#include <chrono>

namespace dkr::track_lab {
namespace gui = ImGui;
namespace asset_ui {
inline constexpr ImVec4 aqua{.43f, .94f, .82f, 1}, amber{1, .79f, .37f, 1};
inline void title(const char* name) {
    gui::TextColored(amber, "%s", name);
    gui::Separator();
    gui::Spacing();
}
// A small orthographic three-quarter view. Sort by depth so hidden faces don't obscure the silhouette.
inline void thumbnail(const Mesh& mesh, ImVec2 origin, float width, float height) {
    auto draw = gui::GetWindowDrawList();
    draw->AddRectFilled(origin, {origin.x + width, origin.y + height}, IM_COL32(10, 31, 43, 255), 6);
    if (mesh.vertices.empty() || mesh.faces.empty())
        return;
    struct Point2 {
        float x, y, depth;
    };
    std::vector<Point2> corners;
    corners.reserve(mesh.vertices.size());
    float left = 1e9f, right = -1e9f, top = 1e9f, bottom = -1e9f;
    for (auto& vertex : mesh.vertices) {
        auto v = vertex.pos;
        Point2 q{.82f * v.x - .57f * v.z, -.91f * v.y + .23f * v.x + .34f * v.z, .57f * v.x + .45f * v.y + .82f * v.z};
        left = std::min(left, q.x);
        right = std::max(right, q.x);
        top = std::min(top, q.y);
        bottom = std::max(bottom, q.y);
        corners.push_back(q);
    }
    float factor = std::min((width - 8) / std::max(1.f, right - left), (height - 8) / std::max(1.f, bottom - top));
    auto screen = [&](int i) {
        auto v = corners[i];
        return ImVec2{origin.x + width * .5f + factor * (v.x - (right + left) * .5f),
                      origin.y + height * .5f + factor * (v.y - (top + bottom) * .5f)};
    };
    std::vector<int> order(mesh.faces.size());
    std::iota(order.begin(), order.end(), 0);
    auto depth = [&](int k) {
        auto f = mesh.faces[k];
        return corners[f.a].depth + corners[f.b].depth + corners[f.c].depth;
    };
    std::sort(order.begin(), order.end(), [&](int a, int b) { return depth(a) < depth(b); });
    for (int id : order) {
        auto f = mesh.faces[id];
        auto a = screen(f.a), b = screen(f.b), c = screen(f.c);
        if ((b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y) < 0)
            std::swap(b, c);
        auto color = mesh.vertices[f.a].color;
        if (color == 0xffffffffu)
            color = IM_COL32(116, 219, 198, 255);
        draw->AddTriangleFilled(a, b, c, color);
        draw->AddTriangle(a, b, c, IM_COL32(4, 22, 32, 85), .7f);
    }
}
inline bool card(const char* label, const Mesh& mesh, bool chosen, float width = -1, const char* detail = nullptr) {
    if (width <= 0)
        width = std::max(36.f, gui::GetContentRegionAvail().x);
    float side = gui::GetFontSize() * 2.35f;
    auto pos = gui::GetCursorScreenPos();
    auto draw = gui::GetWindowDrawList();
    if (chosen)
        gui::PushStyleColor(ImGuiCol_Button, ImVec4{.07f, .36f, .34f, 1});
    bool hit = gui::Button("##choose", {width, side + 10});
    if (chosen)
        gui::PopStyleColor();
    if (gui::IsItemVisible()) {
        thumbnail(mesh, {pos.x + 5, pos.y + 5}, side, side);
        draw->PushClipRect({pos.x + side + 12, pos.y}, {pos.x + width - 2, pos.y + side + 10}, true);
        draw->AddText({pos.x + side + 13, pos.y + 5 + side * .5f - gui::GetFontSize() * (detail ? 1.03f : .5f)},
                      IM_COL32(247, 249, 236, 255), label);
        if (detail)
            draw->AddText({pos.x + side + 13, pos.y + side * .5f + 6}, IM_COL32(157, 232, 224, 255), detail);
        draw->PopClipRect();
        if (gui::IsItemHovered())
            gui::SetTooltip("%s  /  %zu triangles", label, mesh.faces.size());
    }
    return hit;
}
inline constexpr const char* shapes[] = {"Box", "Cylinder", "Cone", "Sphere", "Arch"};
inline Mesh primitive_mesh(int type, float width, float height, float depth, int sides) {
    constexpr std::uint32_t colours[] = {0xffc5dfa2u, 0xff4ecb95u, 0xff3579ffu, 0xffe5a263u, 0xff62c2ffu};
    auto shape = build_shape(type, width, height, depth, sides);
    if (unsigned(type) < std::size(colours))
        for (auto& v : shape.vertices)
            v.color = colours[type];
    return shape;
}
inline const auto& primitives() {
    static const auto library = [] {
        std::array<Mesh, 5> items;
        for (int i = 0; i < 5; ++i)
            items[i] = asset_ui::primitive_mesh(i, 140, 160, i == 4 ? 42 : 140, 16);
        return items;
    }();
    return library;
}
inline const auto& starters() {
    static const auto library = [] {
        std::array<Mesh, starter_names.size()> a;
        for (size_t i = 0; i < a.size(); ++i)
            a[i] = starter_mesh(i);
        return a;
    }();
    return library;
}
struct ShelfBrowser {
    std::filesystem::path source, loaded;
    std::future<RomShelf> task;
    RomShelf shelf;
    std::map<unsigned, Mesh> previews;
    std::string error;
    int choice{-1};
    bool sprites{};
    std::map<unsigned, Tile> images;
    const Tile& image(unsigned id) {
        auto [it, created] = images.try_emplace(id);
        if (created && shelf.bank) {
            try {
                auto& bank = *shelf.bank;
                auto index = sprite_record(bank, id);
                it->second = rom_detail::first_tile(bank, bank.record(4, sprite_texture(bank, index)));
            } catch (const std::exception&) {
                it->second = {};
            }
        }
        return it->second;
    }
    char query[80]{};
    bool started{};
    void open() {
        if (source.empty() || task.valid())
            return;
        loaded = source;
        started = true;
        error.clear();
        choice = -1;
        previews.clear();
        images.clear();
        shelf = {};
        task = std::async(std::launch::async, [path = loaded] { return read_shelf(path); });
    }
    void refresh() {
        if (task.valid() && task.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            try {
                shelf = task.get();
            } catch (const std::exception&) {
                error = "Could not verify this ROM. Select a supported US revision in the launcher.";
            }
        }
        if (loaded != source && !task.valid()) {
            started = false;
            choice = -1;
            previews.clear();
            images.clear();
            shelf = {};
            error.clear();
            loaded = source;
        }
        if (!started)
            open();
    }
    const Mesh& preview(unsigned id) {
        auto [it, created] = previews.try_emplace(id);
        if (created) {
            try {
                it->second = rom_preview(shelf, id);
            } catch (const std::exception&) {
                it->second = {};
            }
        }
        return it->second;
    }
    void browser() {
        title("ROM objects");
        if (!shelf.bank) {
            if (source.empty())
                gui::TextWrapped("Choose a compatible local ROM in the launcher to see its object models.");
            else if (task.valid())
                gui::TextUnformatted("Verifying local ROM...");
            else {
                gui::TextWrapped("%s", error.c_str());
                if (gui::Button("Try again"))
                    open();
            }
            return;
        }
        gui::TextColored(aqua, "%s    /    %zu models", shelf.revision.c_str(), shelf.rows.size());
        gui::TextColored(aqua, "%zu billboard entries", sprite_names().size());
        bool showModels = gui::RadioButton("3D models", !sprites);
        gui::SameLine();
        bool showSprites = gui::RadioButton("Billboards", sprites);

        if (showModels || showSprites) {
            sprites = showSprites;
            choice = -1;
            query[0] = 0;
        }
        gui::SetNextItemWidth(-1);
        gui::InputTextWithHint("##findrom", "Search by name or ID", query, sizeof(query));
        std::vector<unsigned> visible;
        for (unsigned index = 0; index < (sprites ? sprite_names().size() : shelf.rows.size()); ++index) {
            RomEntry row{sprites ? sprite_names()[index] : shelf.rows[index].name, index};
            char id[16];
            std::snprintf(id, sizeof(id), "%03u", row.index);
            auto label = std::string(id) + " " + row.name;
            if (!*query || ImStristr(label.c_str(), nullptr, query, nullptr))
                visible.push_back(row.index);
        }
        if (!visible.empty() && std::find(visible.begin(), visible.end(), unsigned(choice)) == visible.end())
            choice = visible.front();
        if (*query && gui::Button("Clear search"))
            query[0] = 0;
        gui::Text("%zu %s", visible.size(), visible.size() == 1 ? "result" : "results");
        if (visible.empty()) {
            choice = -1;
            gui::TextWrapped("No matching models.");
            return;
        }
        float stride = gui::GetFontSize() * 2.35f + 10 + gui::GetStyle().ItemSpacing.y;
        gui::BeginChild("##romitems", {0, 0});
        ImGuiListClipper clip;
        clip.Begin(int(visible.size()), stride);
        while (clip.Step()) {
            for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
                auto k = visible[i];
                gui::PushID(int(k));
                if (sprites) {
                    auto at = gui::GetCursorScreenPos();
                    float side = gui::GetFontSize() * 2.35f;
                    if (gui::Button("##sprite", {-1, side + 10}))
                        choice = k;
                    auto list = gui::GetWindowDrawList();
                    auto& tile = image(k);
                    float u = side / 32;
                    list->AddRectFilled({at.x + 5, at.y + 5}, {at.x + side + 5, at.y + side + 5}, 0xff231809);
                    for (int y = 0; y < 32; ++y)
                        for (int x = 0; x < 32; ++x) {
                            unsigned px = tile.pixels[y * 32 + x];
                            if (px >> 24)
                                list->AddRectFilled({at.x + 5 + x * u, at.y + 5 + y * u},
                                                    {at.x + 5 + (x + 1) * u, at.y + 5 + (y + 1) * u}, px);
                        }
                    list->AddText({at.x + side + 14, at.y + 6}, 0xffffffff, sprite_names()[k]);
                    auto text = "Sprite " + std::to_string(k);
                    list->AddText({at.x + side + 14, at.y + side * .5f + 5}, 0xffc5df9f, text.c_str());
                    if (int(k) == choice)
                        list->AddRect(at, gui::GetItemRectMax(), 0xff75f9dd, 5, 0, 2);
                    gui::PopID();
                    continue;
                }
                const auto& m = preview(k);
                auto caption = m.faces.empty() ? std::string("Unavailable") : "ID " + std::to_string(k);
                if (card(shelf.rows[k].name.c_str(), m, int(k) == choice, -1, caption.c_str()))
                    choice = k;
                gui::PopID();
            }
        }
        gui::EndChild();
    }
};
} // namespace asset_ui
struct ModelStudio {
    enum class Screen { Course, Model, Shelf };
    Screen mode{Screen::Course};
    asset_ui::ShelfBrowser rom;
    std::shared_ptr<const mods::AssetBank> loadedBank;
    Viewport viewer;
    Project canvas;
    std::vector<Tile> localArt;
    std::vector<Tile> previewArt;
    bool sprites{};
    bool pinPreview{};
    std::string sourceError;
    PropModel draft;
    std::vector<PropModel> past, future;
    int localFinish{}, primitive{4}, sides{18}, element{3}, axis{}, tile{-1}, surface{255}, uvPlane{};
    float size[3]{440, 340, 96}, shift[3]{}, angles[3]{}, stretch[3]{1, 1, 1};
    float step{5}, amount{24}, uvSize{128}, ink[4]{.33f, .85f, .74f, 1};
    bool solidGrid{true}, wire{}, bothSides{true}, uvMode{}, snap{}, building{}, changed{}, uvGrab{};
    bool sculpt{}, stroke{}, dimensionDrag{};
    bool preserveSeams{true};

    float radius{76}, force{1.5f};
    int currentVertex{-1}, currentFace{-1}, loadedPreview{-1};
    std::vector<int> selection;
    std::vector<int> direct;
    std::vector<std::uint8_t> mask;
    std::string notice;
    char name[96]{"Garden arch"};
    bool shelf() const {
        return mode == Screen::Shelf;
    }
    bool active() const {
        return mode != Screen::Course;
    }
    void clearPick() {
        selection.clear();
        direct.clear();
        currentFace = currentVertex = -1;
    }
    void frame() {
        canvas.mesh = draft.mesh;
        viewer.frame(canvas);
    }
    void remember() {
        size_t weight = draft.mesh.vertices.size() + draft.mesh.faces.size() + 1;
        while (!past.empty() && (past.size() >= 32 || (past.size() + 1) * weight > 600000))
            past.erase(past.begin());
        past.push_back(draft);
        future.clear();
        changed = true;
        building = false;
        notice.clear();
    }
    void timeTravel(bool redo) {
        auto& from = redo ? future : past;
        auto& to = redo ? past : future;
        if (from.empty())
            return;
        to.push_back(std::move(draft));
        draft = std::move(from.back());
        from.pop_back();
        clearPick();
        changed = true;
        building = false;
        notice.clear();
    }
    void begin(Mesh mesh, const std::string& label, Screen screen) {
        mode = screen;
        element = 3;
        axis = 0;
        uvPlane = 0;
        wire = false;
        solidGrid = true;
        canvas = {};
        localArt.clear();
        previewArt.clear();
        draft = {{}, label, std::move(mesh)};
        std::snprintf(name, sizeof(name), "%s", label.c_str());
        panelFocus = 1;

        past.clear();
        future.clear();
        clearPick();
        notice.clear();
        building = changed = false;
        uvMode = false;
        loadedPreview = -1;
        tile = -1;
        localFinish = 0;
        std::fill_n(shift, 3, 0.f);
        std::fill_n(angles, 3, 0.f);
        std::fill_n(stretch, 3, 1.f);
        bothSides = true;
        uvGrab = false;
        surface = 255;
        sculpt = stroke = paintMode = padAim = false;
        tab = 0;
        tile = -1;
        wrapCount = 1;
        stick = {.5f, .5f};
        addPick = false;
        importTile = false;

        frame();
    }
    void create(int type) {
        primitive = type;
        size[0] = type == 4 ? 440 : 160;
        size[1] = type == 4 ? 340 : 160;
        size[2] = type == 4 ? 96 : 160;
        begin(asset_ui::primitive_mesh(type, size[0], size[1], size[2], sides), asset_ui::shapes[type], Screen::Model);
        building = true;
    }
    void openExisting(const PropModel& m) {
        begin(m.mesh, m.name, Screen::Model);
        draft = m;
    }
    void loadRom() {
        rom.refresh();
        if (rom.choice == loadedPreview && loadedBank == rom.shelf.bank && sprites == rom.sprites)
            return;
        loadedBank = rom.shelf.bank;
        sprites = rom.sprites;
        loadedPreview = rom.choice;
        localArt.clear();
        previewArt.clear();
        canvas.tiles.clear();
        draft.mesh = {};
        sourceError.clear();
        if (loadedPreview >= 0) {
            try {
                if (sprites) {
                    draft.name = sprite_names().at(loadedPreview);
                    auto& bank = *rom.shelf.bank;
                    unsigned id = sprite_record(bank, loadedPreview);
                    localArt = {rom_detail::first_tile(bank, bank.record(4, sprite_texture(bank, id)))};
                    draft.mesh = billboard_mesh(180, 180);
                    for (auto& f : draft.mesh.faces)
                        f.renderFlags |= localPropTexture;
                } else {
                    draft.name = rom.shelf.rows[loadedPreview].name;
                    auto stock = rom_preview(rom.shelf, loadedPreview);
                    localArt = rom_tiles(rom.shelf, loadedPreview);
                    draft.mesh = std::move(stock);
                }
            } catch (const std::exception& ex) {
                sourceError = ex.what();
                draft.mesh = {};
                localArt.clear();
            }
        }
        frame();
    }
    void appendPart(Mesh shape, bool offset) {
        if (draft.mesh.vertices.size() + shape.vertices.size() > 200000 ||
            draft.mesh.faces.size() + shape.faces.size() > 24576) {
            notice = "Reduce triangles before adding another part.";
            return;
        }
        remember();
        clearPick();
        auto& m = draft.mesh;
        int base = int(m.vertices.size());
        for (auto v : shape.vertices) {
            if (offset)
                v.pos.x += size[0];
            m.vertices.push_back(v);
        }
        for (auto face : shape.faces) {
            face.a += base;
            face.b += base;
            face.c += base;
            selection.push_back(int(m.faces.size()));
            m.faces.push_back(face);
        }
        element = 3;
        frame();
    }
    void palette() {
        using namespace asset_ui;
        if (shelf()) {
            rom.browser();
            return;
        }
        if (draft.billboard) {
            title("Billboard");
            gui::TextWrapped("Camera-facing in the editor. Choose your picture under Texture.");
            if (!canvas.tiles.empty()) {
                auto spot = gui::GetCursorScreenPos();
                float edge = std::min(160.f, gui::GetContentRegionAvail().x);
                if (unsigned(tile) < canvas.tiles.size()) {
                    textureChip(tile, spot, edge);
                    gui::Dummy({edge, edge});
                }
            }
            if (gui::Button("Frame billboard", {-1, 0}))
                frame();
        }
        title(building ? "Choose a shape" : "Add a part");
        for (int i = 0; i < 5; ++i) {
            gui::PushID(i);
            bool pick = card(shapes[i], primitives()[i], building && i == primitive);
            gui::PopID();
            if (pick) {
                auto shape = asset_ui::primitive_mesh(i, size[0], size[1], size[2], sides);
                if (building) {
                    remember();
                    primitive = i;
                    draft.mesh = std::move(shape);
                    std::snprintf(name, sizeof(name), "%s", shapes[i]);
                    clearPick();
                    frame();
                    building = true;
                } else
                    appendPart(std::move(shape), true);
            }
        }
        gui::Spacing();
        title("Dimensions");
        gui::TextWrapped(building ? "Resize the base before adding parts." : "Set dimensions for the next part.");
        gui::SetNextItemWidth(-1);
        bool change = gui::DragFloat3("##measure", size, 1, 1, 30000, "%.0f", ImGuiSliderFlags_AlwaysClamp);
        gui::TextUnformatted("Width / height / depth");
        gui::SetNextItemWidth(-1);
        change |= gui::SliderInt("##segments", &sides, 3, 64, "%d sides");
        if (change && building) {
            if (!dimensionDrag) {
                remember();
                building = true;
            }
            dimensionDrag = true;
            draft.mesh = asset_ui::primitive_mesh(primitive, size[0], size[1], size[2], sides);
            clearPick();
            frame();
            changed = true;
        }
        if (!gui::IsMouseDown(0))
            dimensionDrag = false;
        if (building && gui::Button("Apply dimensions", {-1, 0}))
            building = false;
        if (!building)
            gui::TextWrapped("Click a shape to add a part. Move it with the transform tools.");
    }
    std::vector<int> points() const {
        if (element == 1 || element == 2) {
            if (!preserveSeams)
                return direct;
            // Shape editing carries coincident UV splits. UV manipulation still edits a single corner.
            std::set<std::array<float, 3>> keys;
            for (int i : direct) {
                auto v = draft.mesh.vertices[i].pos;
                keys.insert({v.x, v.y, v.z});
            }
            std::vector<int> group;
            for (int i = 0; i < int(draft.mesh.vertices.size()); ++i) {
                auto v = draft.mesh.vertices[i].pos;
                if (keys.contains({v.x, v.y, v.z}))
                    group.push_back(i);
            }
            return group;
        }
        if (element == 0) {
            std::vector<int> all(draft.mesh.vertices.size());
            std::iota(all.begin(), all.end(), 0);
            return all;
        }
        std::set<int> ids;
        for (int n : selection) {
            auto f = draft.mesh.faces[n];
            ids.insert({f.a, f.b, f.c});
        }
        return {ids.begin(), ids.end()};
    }
    std::vector<int> faces() const {
        if (element != 0)
            return selection;
        std::vector<int> all(draft.mesh.faces.size());
        std::iota(all.begin(), all.end(), 0);
        return all;
    }
    static void toggle(std::vector<int>& list, int value) {
        auto it = std::find(list.begin(), list.end(), value);
        if (it == list.end())
            list.push_back(value);
        else
            list.erase(it);
    }
    void pick(Pick hit, bool extend) {
        if (hit.face < 0 || unsigned(hit.face) >= draft.mesh.faces.size())
            return;
        if (!extend)
            clearPick();
        currentFace = hit.face;
        currentVertex = hit.vertex;
        auto f = draft.mesh.faces[hit.face];
        if (element == 1 && unsigned(hit.vertex) < draft.mesh.vertices.size())
            toggle(direct, hit.vertex);
        if (element == 2) {
            int a = f.a, b = f.b;
            float best = 1e10f;
            for (auto edge : {std::pair{f.a, f.b}, std::pair{f.b, f.c}, std::pair{f.c, f.a}}) {
                auto start = draft.mesh.vertices[edge.first].pos;
                auto d = sub(draft.mesh.vertices[edge.second].pos, start);
                auto dot = [](Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; };
                auto t = std::clamp(dot(sub(hit.pos, start), d) / std::max(.0001f, dot(d, d)), 0.f, 1.f);
                float distance = length(sub(hit.pos, add(start, scale(d, t))));
                if (distance < best) {
                    best = distance;
                    a = edge.first;
                    b = edge.second;
                }
            }
            for (int i : {a, b})
                if (std::find(direct.begin(), direct.end(), i) == direct.end())
                    direct.push_back(i);
        }
        if (element == 3)
            toggle(selection, hit.face);
    }
    void transform(int action) {
        auto ids = points();
        if (ids.empty()) {
            notice = "Pick a component on the model first.";
            return;
        }
        auto next = draft.mesh;
        Vec3 pivot = draft.pivot;
        if (element != 0) {
            pivot = {};
            for (int index : ids)
                pivot = add(pivot, scale(next.vertices[index].pos, 1.f / ids.size()));
        }
        auto rotate = [](float& x, float& y, float degrees) {
            float a = degrees * .01745329252f;
            float v = x * std::cos(a) - y * std::sin(a);
            y = x * std::sin(a) + y * std::cos(a);
            x = v;
        };
        for (int index : ids) {
            auto& v = next.vertices[index];
            if (action == 1) {
                v.color = gui::ColorConvertFloat4ToU32({ink[0], ink[1], ink[2], ink[3]});
                continue;
            }
            if (action == 2) {
                v.u = (uvPlane == 2 ? v.pos.z : v.pos.x) / uvSize;
                v.v = (uvPlane == 0 ? v.pos.z : v.pos.y) / uvSize;
                continue;
            }
            auto local = sub(v.pos, pivot);
            local.x *= stretch[0];
            local.y *= stretch[1];
            local.z *= stretch[2];
            rotate(local.y, local.z, angles[0]);
            rotate(local.z, local.x, angles[1]);
            rotate(local.x, local.y, angles[2]);
            v.pos = add(add(local, pivot), {shift[0], shift[1], shift[2]});
            if (snap)
                for (auto a : {&v.pos.x, &v.pos.y, &v.pos.z})
                    *a = std::round(*a / step) * step;
            if (!std::isfinite(length(v.pos)) ||
                std::max({std::abs(v.pos.x), std::abs(v.pos.y), std::abs(v.pos.z)}) > 32760) {
                notice = "Move the selection closer to the origin.";
                return;
            }
        }
        if (action == 0 && element == 0 && stretch[0] * stretch[1] * stretch[2] < 0)
            for (auto& f : next.faces)
                std::swap(f.b, f.c);
        remember();
        draft.mesh = std::move(next);
        if (action == 0) {
            std::fill_n(shift, 3, 0.f);
            std::fill_n(angles, 3, 0.f);
            std::fill_n(stretch, 3, 1.f);
        }
    }
    void uvCanvas(float w, float h) {
        float side = std::min(w, h);
        auto at = gui::GetCursorScreenPos();
        gui::InvisibleButton("##uvplot", {side, side});
        auto draw = gui::GetWindowDrawList();
        draw->AddRectFilled(at, {at.x + side, at.y + side}, IM_COL32(9, 26, 39, 255));
        float left = 0, top = 0, right = 1, bottom = 1;
        for (auto& v : draft.mesh.vertices) {
            left = std::min(left, v.u);
            right = std::max(right, v.u);
            top = std::min(top, v.v);
            bottom = std::max(bottom, v.v);
        }
        float s = (side - 24) / std::max({right - left, bottom - top, 1.f});
        auto uv = [&](int i) {
            auto& v = draft.mesh.vertices[i];
            return ImVec2{at.x + 12 + (v.u - left) * s, at.y + 12 + (v.v - top) * s};
        };
        for (int i = 0; i <= 16; i++) {
            float t = side * i / 16;
            draw->AddLine({at.x + t, at.y}, {at.x + t, at.y + side}, 0xff463125);
            draw->AddLine({at.x, at.y + t}, {at.x + side, at.y + t}, 0xff463125);
        }
        int backing = tile;
        auto& mesh = draft.mesh;
        if (unsigned(currentFace) < mesh.faces.size())
            backing = mesh.faces[currentFace].material;
        if (backing < 0 && !mesh.faces.empty())
            backing = mesh.faces.front().material;
        auto origin = uv(0);
        origin.x -= mesh.vertices[0].u * s;
        origin.y -= mesh.vertices[0].v * s;
        draw->PushClipRect(at, {at.x + side, at.y + side}, true);
        if (s >= 8) {
            bool local =
                unsigned(currentFace) < mesh.faces.size() && (mesh.faces[currentFace].renderFlags & localPropTexture);
            if (currentFace < 0 && !mesh.faces.empty() && (mesh.faces.front().renderFlags & localPropTexture) &&
                tile < 0)
                local = true;
            if (local && unsigned(backing) < localArt.size())
                backing += int(canvas.tiles.size());
            int nx = std::clamp(int(std::ceil(right - left)), 1, 3),
                ny = std::clamp(int(std::ceil(bottom - top)), 1, 3);
            for (int x = 0; x < nx; ++x)
                for (int y = 0; y < ny; ++y)
                    textureChip(backing, {origin.x + (x + std::floor(left)) * s, origin.y + (y + std::floor(top)) * s},
                                s);
        }
        for (int n = 0; n < int(mesh.faces.size()); ++n) {
            auto f = mesh.faces[n];
            draw->AddTriangle(uv(f.a), uv(f.b), uv(f.c), mask[n] ? 0xff409fff : 0xffc4bc67, mask[n] ? 2.f : 1.f);
        }
        draw->PopClipRect();
        if (!gui::IsMouseDown(0) && !gui::IsKeyDown(ImGuiKey_GamepadFaceDown))
            uvGrab = false;
        auto pointer = padAim ? cursor(at, side, side) : gui::GetMousePos();
        if (gui::IsItemClicked() || (padAim && pressed(ImGuiKey_GamepadFaceDown))) {
            currentVertex = -1;
            float nearestDistance = 180;
            auto pos = pointer;
            for (int i = 0; i < int(mesh.vertices.size()); ++i) {
                auto a = uv(i);
                float d = (pos.x - a.x) * (pos.x - a.x) + (pos.y - a.y) * (pos.y - a.y);
                if (d < nearestDistance) {
                    nearestDistance = d;
                    currentVertex = i;
                }
            }
        }
        if (unsigned(currentVertex) < mesh.vertices.size()) {
            draw->AddCircleFilled(uv(currentVertex), 6, 0xff4fcfff);
            bool movingUV = padAim && gui::IsKeyDown(ImGuiKey_GamepadFaceDown) && (controls.left_x || controls.left_y);
            if (movingUV || (gui::IsItemActive() && gui::IsMouseDragging(0))) {
                if (!uvGrab) {
                    remember();
                    uvGrab = true;
                }
                auto& v = mesh.vertices[currentVertex];
                auto d = gui::GetIO().MouseDelta;
                if (movingUV) {
                    d = {controls.left_x * gui::GetIO().DeltaTime * side * .35f,
                         controls.left_y * gui::GetIO().DeltaTime * side * .35f};
                    stick.x = std::clamp(stick.x + d.x / side, .001f, .999f);
                    stick.y = std::clamp(stick.y + d.y / side, .001f, .999f);
                }
                v.u = std::clamp(v.u + d.x / s, -999999.f, 999999.f);
                v.v = std::clamp(v.v + d.y / s, -999999.f, 999999.f);
            }
        }
    }
    void viewport(SDL_Renderer* renderer) {
        using namespace asset_ui;
        if (shelf() && loadedPreview >= 0)
            gui::TextColored(amber, "%s   /   ID %03d", draft.name.c_str(), loadedPreview);
        else if (!shelf()) {
            for (int i = 0; i < 4; ++i) {
                if (i)
                    gui::SameLine();
                constexpr const char* kinds[]{"Object", "Vertex", "Edge", "Face"};
                if (gui::RadioButton(kinds[i], element == i)) {
                    element = i;
                    clearPick();
                }
            }
            gui::SameLine();
            if (gui::Button("Select all")) {
                element = 0;
                clearPick();
            }
        }
        gui::TextColored(aqua, "%zu vertices   /   %zu triangles", draft.mesh.vertices.size(), draft.mesh.faces.size());
        if (gui::GetContentRegionAvail().x >= 400)
            gui::SameLine();
        if (gui::Button("Frame"))
            frame();
        gui::SameLine();
        if (gui::Button("Top"))
            viewer.top();
        gui::SameLine();
        gui::Checkbox("Wire", &wire);
        gui::SameLine();
        gui::Checkbox("Grid", &solidGrid);
        if (!shelf()) {
            gui::SameLine();
            if (gui::Checkbox("UV", &uvMode) && uvMode) {
                sculpt = paintMode = false;
                tab = 1;
            }
        }
        if (draft.mesh.faces.empty()) {
            gui::TextWrapped("No static preview is available for this entry.");
            return;
        }
        mask.assign(draft.mesh.faces.size(), 0);
        for (int i : selection)
            if (unsigned(i) < mask.size())
                mask[i] = 1;
        auto space = gui::GetContentRegionAvail();
        float h = std::max(10.f, space.y - gui::GetFrameHeightWithSpacing() * 1.5f);
        if (uvMode) {
            uvCanvas(space.x, h);
            if (controller)
                hints();
            else
                gui::TextColored(aqua, "Drag UV points to map the model.");
            return;
        }
        canvas.mesh = draft.mesh;
        if (!localArt.empty() && previewArt.size() != canvas.tiles.size() + localArt.size()) {
            previewArt = canvas.tiles;
            previewArt.insert(previewArt.end(), localArt.begin(), localArt.end());
        }
        for (auto& face : canvas.mesh.faces) {
            if (face.renderFlags & localPropTexture) {
                face.material =
                    unsigned(face.material) < localArt.size() ? int(canvas.tiles.size()) + face.material : -1;
                continue;
            }
            if (face.material == 0 && !(face.renderFlags & explicitPropTile) &&
                (canvas.mesh.vertices[face.a].color != 0xffffffffu ||
                 canvas.mesh.vertices[face.b].color != 0xffffffffu ||
                 canvas.mesh.vertices[face.c].color != 0xffffffffu))
                face.material = -1;
            if (face.renderFlags & untexturedProp)
                face.material = -1;
        }
        ViewOptions opts{};
        if (!localArt.empty())
            opts.sceneTiles = &previewArt;
        opts.objects = false;
        opts.grid = solidGrid;
        opts.wire = wire;
        opts.selectedFace = currentFace;
        opts.selectedVertex = currentVertex;
        opts.marked = &mask;
        opts.gameSides = !bothSides;
        viewer.draw(renderer, canvas, opts, space.x, h);
        auto& io = gui::GetIO();
        if (gui::IsItemHovered() && io.MouseWheel)
            viewer.zoom(io.MouseWheel);
        auto center = gui::GetItemRectMin();
        auto target = padAim ? cursor(center, space.x, h) : io.MousePos;
        bool held = padAim ? gui::IsKeyDown(ImGuiKey_GamepadFaceDown) && !justSwitched : gui::IsMouseDown(0);
        if (!held)
            stroke = false;
        bool brush = (sculpt || paintMode) && !shelf() && !io.KeyShift;
        if (brush && (gui::IsItemHovered() || padAim)) {
            auto contact = viewer.pick(target.x, target.y);
            if (contact.face >= 0) {
                auto pt = viewer.project(contact.pos);
                auto dx = viewer.project(add(contact.pos, {radius, 0, 0}));
                auto dz = viewer.project(add(contact.pos, {0, 0, radius}));
                auto r = std::clamp(
                    std::max(std::hypot(dx.x - pt.x, dx.y - pt.y), std::hypot(dz.x - pt.x, dz.y - pt.y)), 4.f, 1000.f);
                auto draw = gui::GetWindowDrawList();
                draw->AddCircle(target, r, 0xff79dfef, 40, 2);
                if (held && (padAim || gui::IsItemActive())) {
                    if (!stroke) {
                        remember();
                        stroke = true;
                    }
                    if (paintMode)
                        paint_vertices(draft.mesh, contact.pos, radius, opacity,
                                       gui::ColorConvertFloat4ToU32({ink[0], ink[1], ink[2], ink[3]}));
                    else
                        sculpt_mesh(draft.mesh, contact.face, contact.pos, radius,
                                    ((io.KeyCtrl || (padAim && controls.left_trigger > .45f)) ? -1.f : 1.f) * force *
                                        std::min(1.f, 60 * io.DeltaTime));
                }
            }
        } else if (gui::IsItemActive() && gui::IsMouseDragging(0)) {
            if (io.KeyShift && !sculpt && !paintMode)
                viewer.pan(io.MouseDelta.x, io.MouseDelta.y);
            else
                viewer.orbit(io.MouseDelta.x, io.MouseDelta.y);
        }
        if (!shelf() && !brush && padAim && pressed(ImGuiKey_GamepadFaceDown))
            pick(viewer.pick(target.x, target.y), addPick);
        if (!shelf() && !brush && !padAim && gui::IsItemHovered() && gui::IsMouseReleased(0) &&
            !gui::IsMouseDragPastThreshold(0)) {
            auto hit = viewer.pick(io.MousePos.x, io.MousePos.y);
            pick(hit, io.KeyCtrl);
        }
        if (!shelf()) {
            auto dl = gui::GetWindowDrawList();
            auto dotAt = [&](int i, ImU32 color, float radius) {
                auto pt = viewer.project(draft.mesh.vertices[i].pos);
                if (pt.visible && !pt.occluded)
                    dl->AddCircleFilled({pt.x, pt.y}, radius, color);
            };
            if (element == 1 || element == 2) {
                for (int n = 0; n < int(draft.mesh.vertices.size()); ++n)
                    dotAt(n, 0xffc8d5b7, 3);
                for (int i : direct)
                    dotAt(i, 0xff4bcbff, 5);
            }
        }
        hints();
    }
    bool paintMode{}, importTile{}, padAim{};
    float opacity{.85f}, wrapCount{1};
    int wrapMethod{};
    void textureChip(int index, ImVec2 at, float side) {
        if (unsigned(index) >= canvas.tiles.size() + localArt.size())
            return;
        auto dl = gui::GetWindowDrawList();
        const auto& pixels = unsigned(index) < canvas.tiles.size() ? canvas.tiles[index].pixels
                                                                   : localArt[index - canvas.tiles.size()].pixels;
        float unit = side / 32;
        for (int y = 0; y < 32; ++y)
            for (int x = 0; x < 32;) {
                auto colour = pixels[y * 32 + x];
                int end = x + 1;
                while (end < 32 && pixels[y * 32 + end] == colour)
                    ++end;
                dl->AddRectFilled({at.x + x * unit, at.y + y * unit}, {at.x + end * unit, at.y + (y + 1) * unit},
                                  colour);
                x = end;
            }
    }
    void paintTools() {
        using namespace asset_ui;
        title("Vertex paint");
        if (gui::Checkbox("Paint brush", &paintMode) && paintMode) {
            uvMode = false;
            sculpt = false;
        }
        gui::SetNextItemWidth(-1);
        gui::ColorPicker4("##pigment", ink,
                          ImGuiColorEditFlags_PickerHueBar | ImGuiColorEditFlags_NoInputs |
                              ImGuiColorEditFlags_NoSidePreview);
        constexpr ImU32 colours[] = {0xfff6fff7, 0xff4dbbff, 0xff3254ed, 0xff653dda,
                                     0xffd487b1, 0xffe58a46, 0xffbdd84a, 0xff40762d};
        float b = (gui::GetContentRegionAvail().x - 7 * gui::GetStyle().ItemSpacing.x) / 8;
        for (int i = 0; i < 8; ++i) {
            if (i)
                gui::SameLine();
            gui::PushID(i);
            auto color = gui::ColorConvertU32ToFloat4(colours[i]);
            if (gui::ColorButton("##paint", color, ImGuiColorEditFlags_NoTooltip, {b, std::max(b, 26.f)}))
                std::copy_n(&color.x, 4, ink);
            gui::PopID();
        }
        for (int i = 0; i < 4; ++i) {
            gui::SetNextItemWidth(-1);
            constexpr const char* labels[] = {"Red   %.2f", "Green   %.2f", "Blue   %.2f", "Alpha   %.2f"};
            gui::PushID(i);
            gui::SliderFloat("##rgba", ink + i, 0, 1, labels[i], ImGuiSliderFlags_AlwaysClamp);
            gui::PopID();
        }
        gui::SetNextItemWidth(-1);
        gui::SliderFloat("##paintsize", &radius, 1, 1500, "Radius   %.0f", ImGuiSliderFlags_AlwaysClamp);
        gui::SetNextItemWidth(-1);
        gui::SliderFloat("##opacity", &opacity, .01f, 1.f, "Strength   %.2f", ImGuiSliderFlags_AlwaysClamp);
        if (gui::Button("Fill selection", {-1, 0}))
            transform(1);
        if (gui::Button("Reset selection to white", {-1, 0})) {
            auto ids = points();
            if (!ids.empty()) {
                remember();
                for (int i : ids)
                    draft.mesh.vertices[i].color = 0xffffffffu;
            }
        }
    }
    void textureTools() {
        using namespace asset_ui;
        title("Texture library");
        if (gui::Button("Import image", {-1, 0}))
            importTile = true;
        if (draft.billboard)
            gui::TextWrapped("Use Object mode to cover the entire billboard.");
        if (!localArt.empty()) {
            gui::TextWrapped("Original texture slots");
            localFinish = std::clamp(localFinish, 0, int(localArt.size() - 1));
            if (localArt.size() > 1)
                gui::SliderInt("Original slot", &localFinish, 0, int(localArt.size() - 1));
            auto at = gui::GetCursorScreenPos();
            float edge = std::min(92.f, gui::GetContentRegionAvail().x);
            textureChip(int(canvas.tiles.size()) + localFinish, at, edge);
            gui::Dummy({edge, edge});
        }
        if (!localArt.empty() && gui::Button("Assign original texture", {-1, 0})) {
            auto ids = faces();
            if (ids.empty())
                notice = "Choose a face or switch to Object mode.";
            else {
                remember();
                for (int i : ids) {
                    auto& f = draft.mesh.faces[i];
                    f.material = localFinish;
                    f.renderFlags = (f.renderFlags & ~(untexturedProp | explicitPropTile)) | localPropTexture;
                }
            }
        }
        if (gui::Button("Solid vertex colour", {-1, 0})) {
            auto ids = faces();
            if (ids.empty())
                notice = "Pick a face first.";
            else {
                remember();
                for (int i : ids) {
                    auto& f = draft.mesh.faces[i];
                    f.material = 0;
                    f.renderFlags &= ~(explicitPropTile | localPropTexture);
                    f.renderFlags |= untexturedProp;
                }
                tile = -1;
            }
        }
        gui::TextWrapped("Select a tile, then assign it to the active faces.");
        gui::BeginChild("##tiles", {0, gui::GetFontSize() * 7.f}, true);
        int columns = std::max(1, int(gui::GetContentRegionAvail().x / 72.f));
        float side =
            std::max(32.f, (gui::GetContentRegionAvail().x - (columns - 1) * gui::GetStyle().ItemSpacing.x) / columns);
        for (int n = 0; n < int(canvas.tiles.size()); ++n) {
            if (n % columns)
                gui::SameLine();
            gui::PushID(n);
            auto at = gui::GetCursorScreenPos();
            if (gui::Button("##tile", {side, side}))
                tile = n;
            if (gui::IsItemVisible()) {
                textureChip(n, {at.x + 4, at.y + 4}, side - 8);
                auto dl = gui::GetWindowDrawList();
                if (n == tile)
                    dl->AddRect(at, {at.x + side, at.y + side}, IM_COL32(255, 208, 90, 255), 4, 0, 3);
                if (gui::IsItemHovered())
                    gui::SetTooltip("Tile %d", n);
            }
            gui::PopID();
        }
        gui::EndChild();
        if (tile >= 0)
            gui::TextColored(aqua, "Tile %d   /   32 x 32", tile);
        if (gui::Button("Apply texture", {-1, 0})) {
            auto ids = faces();
            if (ids.empty())
                notice = "Select a face or choose Object.";
            else if (unsigned(tile) >= canvas.tiles.size())
                notice = "Choose a tile first.";
            else {
                remember();
                assign_tile(draft.mesh, ids, tile);
            }
        }
        if (gui::CollapsingHeader("Surface and sides")) {
            gui::SliderInt("Surface", &surface, 0, 18);
            gui::Checkbox("Two sided", &bothSides);
            if (gui::Button("Set face properties", {-1, 0})) {
                auto ids = faces();
                if (!ids.empty()) {
                    remember();
                    for (int id : ids) {
                        auto& f = draft.mesh.faces[id];
                        f.surface = surface;
                        set_face_sides(f, bothSides ? TextureSides::Both : TextureSides::Front);
                    }
                }
            }
        }
        title("UV mapping");
        gui::SetNextItemWidth(-1);
        gui::Combo("##unwrap", &wrapMethod, "Box projection\0Cylinder\0Sphere\0Planar fit\0");
        gui::SetNextItemWidth(-1);
        gui::SliderFloat("##repeat", &wrapCount, .1f, 20.f, "Repeat   %.2f", ImGuiSliderFlags_AlwaysClamp);
        if (gui::Button("Unwrap selection", {-1, 0})) {
            auto ids = faces();
            auto mesh = draft.mesh;
            if (!ids.empty() && model_unwrap(mesh, ids, wrapMethod, wrapCount)) {
                remember();
                draft.mesh = std::move(mesh);
                clearPick();
                uvMode = true;
                sculpt = paintMode = false;
            } else
                notice = "Pick a valid face selection for that mapping.";
        }
        if (gui::Button(uvMode ? "Return to 3D" : "Edit UV coordinates", {-1, 0})) {
            uvMode = !uvMode;
            sculpt = paintMode = false;
        }
        gui::Combo("Plane", &uvPlane, "XZ\0XY\0ZY\0");
        gui::SliderFloat("Repeat", &uvSize, 1, 512);
        if (gui::Button("Project UVs", {-1, 0}))
            transform(2);
        if (unsigned(currentVertex) < draft.mesh.vertices.size()) {
            auto& vertex = draft.mesh.vertices[currentVertex];
            float coords[2]{vertex.u, vertex.v};
            if (gui::DragFloat2("UV", coords, .01f, -5000, 5000)) {
                if (gui::IsItemActivated())
                    remember();
                vertex.u = coords[0];
                vertex.v = coords[1];
            }
        }
    }

    int panelFocus{}, tab{};
    ImVec2 stick{.5f, .5f};
    bool addPick{}, controller{}, justSwitched{};
    CameraInput controls{};
    bool pressed(ImGuiKey key) const {
        return gui::IsKeyPressed(key, false);
    }
    void padInput(bool connected, const CameraInput& input, bool modal) {
        controls = input;
        controller = connected;
        justSwitched = false;
        auto& io = gui::GetIO();
        if (!connected || modal || io.AppFocusLost || io.WantTextInput ||
            gui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId)) {
            padAim = false;
            return;
        }
        if (pressed(ImGuiKey_GamepadL3) || pressed(ImGuiKey_GamepadR3)) {
            panelFocus = pressed(ImGuiKey_GamepadL3) ? 1 : 2;
            padAim = false;
        }
        if (pressed(ImGuiKey_GamepadFaceLeft)) {
            padAim = !padAim;
            justSwitched = true;
            if (!padAim)
                panelFocus = 2;
        }
        if (pressed(ImGuiKey_GamepadFaceRight) && padAim) {
            justSwitched = true;
            padAim = false;
            panelFocus = 2;
        }
        if (pressed(ImGuiKey_GamepadFaceUp))
            frame();
        if (shelf() && (pressed(ImGuiKey_GamepadL1) || pressed(ImGuiKey_GamepadR1))) {
            rom.sprites = pressed(ImGuiKey_GamepadR1);
            rom.choice = -1;
            rom.query[0] = 0;
            panelFocus = 1;
            padAim = false;
        }
        if (!shelf()) {
            if (pressed(ImGuiKey_GamepadL1))
                timeTravel(false);
            if (pressed(ImGuiKey_GamepadR1))
                timeTravel(true);
            if (pressed(ImGuiKey_GamepadStart)) {
                tab = (tab + 1) % 3;
                panelFocus = 2;
                padAim = false;
                paintMode = tab == 2;
                sculpt = uvMode = false;
            }
            if (padAim) {
                if (pressed(ImGuiKey_GamepadDpadLeft) || pressed(ImGuiKey_GamepadDpadRight)) {
                    element = (element + (pressed(ImGuiKey_GamepadDpadLeft) ? 3 : 1)) % 4;
                    clearPick();
                }
                if (pressed(ImGuiKey_GamepadDpadUp))
                    addPick = !addPick;
                if (pressed(ImGuiKey_GamepadDpadDown))
                    clearPick();
            }
        }
        if (!padAim)
            return;
        if (!uvMode) {
            auto axes = input;
            axes.left_x = axes.left_y = 0;
            if (sculpt && gui::IsKeyDown(ImGuiKey_GamepadFaceDown))
                axes.left_trigger = 0;
            drive_camera(viewer, axes, io.DeltaTime);
        }
        auto move = [&](float& value, float d) {
            value = std::clamp(value + d * std::min(io.DeltaTime, .05f) * .7f, .001f, .999f);
        };
        if (!uvMode || !gui::IsKeyDown(ImGuiKey_GamepadFaceDown)) {
            move(stick.x, input.left_x);
            move(stick.y, input.left_y);
        }
    }
    void panel(int number) {
        if (panelFocus != number)
            return;
        gui::SetWindowFocus();
        gui::SetKeyboardFocusHere();
#if IMGUI_VERSION_NUM >= 19140
        gui::SetNavCursorVisible(true);
#else
        gui::GetCurrentContext()->NavDisableHighlight = false;
#endif
        gui::GetCurrentContext()->NavDisableMouseHover = true;
        panelFocus = 0;
    }
    ImVec2 cursor(ImVec2 origin, float w, float h) {
        ImVec2 pos{origin.x + stick.x * w, origin.y + stick.y * h};
        auto dl = gui::GetWindowDrawList();
        dl->AddCircle(pos, 11, 0xff041626, 24, 4.f);
        dl->AddCircle(pos, 11, 0xff83fbde, 24, 2.f);
        dl->AddCircleFilled(pos, 2.5f, 0xff37cfff);
        return pos;
    }
    void hints() {
        if (padAim)
            gui::TextColored(asset_ui::aqua, "%s",
                             shelf()     ? "RS Orbit   LT / RT Zoom   Y Frame   B Browse"
                             : uvMode    ? "LS Cursor   A + LS Move UV   X Panels   LB / RB Undo / Redo"
                             : paintMode ? "LS Cursor   RS Orbit   Hold A Paint   Y Frame   B Panels"
                             : sculpt    ? "LS Cursor   RS Orbit   Hold A Raise   LT + A Lower   B Panels"
                                         : "LS Aim   RS Orbit   A Pick   D-pad Mode   Up Multi   B Panels");
        else if (controller)
            gui::TextColored(asset_ui::aqua, "X Aim   A Choose   L3 Tools   R3 Properties   Y Frame");
        else
            gui::TextColored(asset_ui::aqua, "%s",
                             paintMode && !shelf() ? "Drag to paint   Shift + drag to orbit"
                             : sculpt && !shelf()  ? "Brush to raise   Ctrl to lower   Shift + drag to orbit"
                                                   : "Drag to orbit   Shift + drag to pan   Wheel to zoom");
    }
    void properties(Project& p) {
        using namespace asset_ui;
        if (shelf()) {
            title("Model details");
            if (loadedPreview < 0) {
                gui::TextWrapped("Select a model to inspect it.");
                return;
            }
            gui::TextWrapped("%s", draft.name.c_str());
            gui::Text(sprites ? "Sprite %03d" : "Object model %03d", loadedPreview);
            gui::Text("%zu texture %s", localArt.size(), localArt.size() == 1 ? "slot" : "slots");
            gui::Text("Revision   %s", rom.shelf.revision.c_str());
            gui::Separator();
            gui::TextWrapped("This local copy needs a verified ROM. Races resolve stock billboard textures by ID.");
            gui::Checkbox("Both sides", &bothSides);
            gui::Spacing();
            if (!sourceError.empty())
                gui::TextWrapped("%s", sourceError.c_str());
            if (sprites) {
                gui::TextWrapped(
                    "Camera-facing artwork. A local copy can be recoloured, reshaped and placed on the course.");
                return;
            }
            title("Browse more");
            constexpr unsigned examples[] = {330, 313, 324, 325, 326, 329, 331, 380};
            for (auto index : examples)
                if (index < rom.shelf.rows.size()) {
                    gui::PushID(int(index));
                    if (card(rom.shelf.rows[index].name.c_str(), rom.preview(index), int(index) == loadedPreview)) {
                        rom.choice = index;
                        rom.query[0] = 0;
                    }
                    gui::PopID();
                }
            return;
        }
        if (draft.romIndex >= 0 || draft.spriteIndex >= 0)
            gui::TextColored(aqua, "LOCAL COPY");
        title(draft.billboard ? "Billboard settings" : "Model properties");
        if (draft.spriteIndex < 0 && gui::Checkbox("Face the camera", &draft.billboard))
            changed = true;
        gui::SetNextItemWidth(-1);
        gui::InputTextWithHint("##assetname", "Model name", name, sizeof(name));
        int copies = 0;
        for (auto& i : p.instances)
            if (i.model == draft.id)
                ++copies;
        if (!draft.id.empty())
            gui::TextColored(aqua, "Revision %d   /   %d copies", draft.revision, copies);
        if (!notice.empty())
            gui::TextWrapped("%s", notice.c_str());
        float half = (gui::GetContentRegionAvail().x - gui::GetStyle().ItemSpacing.x) * .5f;
        auto pair = [&](const char* first, const char* second, auto a, auto b) {
            if (gui::Button(first, {half, 0}))
                a();
            gui::SameLine();
            if (gui::Button(second, {-1, 0}))
                b();
        };
        pair("Undo edit", "Redo edit", [&] { timeTravel(false); }, [&] { timeTravel(true); });
        if (element == 1 || element == 2)
            gui::Checkbox("Move seam pairs", &preserveSeams);
        float w = (gui::GetContentRegionAvail().x - 2 * gui::GetStyle().ItemSpacing.x) / 3;
        for (int n = 0; n < 3; ++n) {
            if (n)
                gui::SameLine();
            constexpr const char* names[] = {"Mesh", "Texture", "Paint"};
            if (n == tab)
                gui::PushStyleColor(ImGuiCol_Button, ImVec4{.73f, .25f, .11f, 1});
            bool open = gui::Button(names[n], {w, 0});
            if (n == tab)
                gui::PopStyleColor();
            if (open) {
                tab = n;
                paintMode = tab == 2;
                uvMode = sculpt = false;
            }
        }
        if (tab == 1) {
            textureTools();
            return;
        }
        if (tab == 2) {
            paintTools();
            return;
        }
        if (gui::Checkbox("Sculpt brush", &sculpt) && sculpt)
            uvMode = paintMode = false;
        if (sculpt) {
            gui::SetNextItemWidth(-1);
            gui::SliderFloat("##radius", &radius, 1, 1500, "Radius   %.0f", ImGuiSliderFlags_AlwaysClamp);
            gui::SetNextItemWidth(-1);
            gui::SliderFloat("##force", &force, .1f, 15.f, "Strength   %.1f", ImGuiSliderFlags_AlwaysClamp);
        }
        if (gui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen)) {
            auto vector = [&](const char* id, float* values, float rate, float low, float high) {
                gui::TextUnformatted(id);
                gui::PushID(id);
                gui::SetNextItemWidth(-1);
                gui::DragFloat3("##axes", values, rate, low, high, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                gui::PopID();
            };
            vector("Move   X / Y / Z", shift, 1, -30000, 30000);
            vector("Rotate   X / Y / Z", angles, .5f, -360, 360);
            vector("Scale   X / Y / Z", stretch, .01f, .001f, 100);
            gui::Checkbox("Snap", &snap);
            gui::SameLine();
            gui::SetNextItemWidth(-1);
            gui::DragFloat("##snap", &step, 1, 1, 100, "%.0f units", ImGuiSliderFlags_AlwaysClamp);
            if (gui::Button("Apply transform", {-1, 0}))
                transform(0);
            if (gui::Button("Pivot to selection", {-1, 0})) {
                auto ids = points();
                if (!ids.empty()) {
                    remember();
                    draft.pivot = {};
                    for (int i : ids)
                        draft.pivot = add(draft.pivot, scale(draft.mesh.vertices[i].pos, 1.f / ids.size()));
                }
            }
        }
        if (gui::CollapsingHeader("Mesh tools", ImGuiTreeNodeFlags_DefaultOpen)) {
            auto edit = [&](int op) {
                auto modified = draft.mesh;
                if (edit_faces(modified, faces(), op, op == 5 ? .4f : amount)) {
                    remember();
                    draft.mesh = std::move(modified);
                    clearPick();
                } else
                    notice = "Select a valid face region within the triangle budget.";
            };
            gui::SetNextItemWidth(-1);
            gui::DragFloat("##amt", &amount, 1, -3000, 3000, "Extrude  %.1f");
            pair("Extrude", "Subdivide", [&] { edit(0); }, [&] { edit(3); });
            pair("Flip normals", "Delete faces", [&] { edit(1); }, [&] { edit(2); });
            pair("Smooth", "Split UVs", [&] { edit(5); }, [&] { edit(4); });
            gui::SetNextItemWidth(-1);
            gui::Combo("##axis", &axis, "X axis\0Y axis\0Z axis\0");
            auto mirror = [&](bool copy) {
                auto modified = draft.mesh;
                if (mirror_mesh(modified, axis, copy)) {
                    remember();
                    draft.mesh = std::move(modified);
                    clearPick();
                } else
                    notice = "Mirror would exceed the geometry budget.";
            };
            pair("Mirror", "Mirror copy", [&] { mirror(false); }, [&] { mirror(true); });
        }
    }
};
} // namespace dkr::track_lab
