using AgentData = lab_agent::Json;
static AgentData coordinates(Vec3 v) {
    return {v.x, v.y, v.z};
}
static AgentData describe(const PropInstance& v) {
    return {{"model", v.model},
            {"position", coordinates(v.pos)},
            {"rotation", coordinates(v.rotation)},
            {"scale", coordinates(v.scale)},
            {"tile", v.material},
            {"surface", v.surface}};
}
bool meshGrant{};
static const PropModel& portable(const Project& course, int copy) {
    auto model = find_prop(course, course.instances.at(copy).model);
    lab_agent::check(model && model->romIndex == -1 && model->spriteIndex == -1 && !model->original &&
                         model->pendingEdits.empty(),
                     "Select a portable model");
    return *model;
}
AgentData mesh_snapshot(const AgentData& args, int copy = -1) const {
    using lab_agent::check;
    const auto& mesh = copy < 0 ? p.mesh : portable(p, copy).mesh;
    if (args.empty())
        return {{"actions",
                 {"mesh.select", "mesh.vertex", "mesh.face", "mesh.split", "mesh.extrude", "undo", "redo",
                  "request.review"}},
                {"vertices", mesh.vertices.size()},
                {"faces", mesh.faces.size()},
                {"tiles", p.tiles.size()},
                {"face", face},
                {"vertex", vertex},
                {"manual", p.customMesh}};
    check(args.size() == 2, "Expected collection and index");
    auto key = lab_agent::name(args, "collection");
    if (key == "vertices") {
        const auto& v = mesh.vertices.at(lab_agent::index(args, "index", mesh.vertices.size()));
        return {{"position", coordinates(v.pos)}, {"u", v.u}, {"v", v.v}};
    }
    check(key == "faces", "Unknown mesh collection");
    const auto& f = mesh.faces.at(lab_agent::index(args, "index", mesh.faces.size()));
    return {{"vertices", {f.a, f.b, f.c}}, {"tile", f.material}, {"surface", f.surface}};
}
std::string edit_mesh(const std::string& action, AgentData args, bool modelEdit = false) {
    using lab_agent::check;
    auto next = p;
    int copy = -1;
    Mesh* selectedMesh = &next.mesh;
    if (modelEdit) {
        copy = lab_agent::index(args, "copy", next.instances.size());
        args.erase("copy");
        auto& original = portable(next, copy);
        if (std::count_if(next.instances.begin(), next.instances.end(),
                          [&](const auto& item) { return item.model == original.id; }) > 1) {
            check(canAddModel(next, original.mesh), "Model budget reached");
            make_unique(next, copy);
        }
        auto it = std::find_if(next.models.begin(), next.models.end(),
                               [&](auto& model) { return model.id == next.instances[copy].model; });
        check(it != next.models.end() && it->revision < 1000000, "Model revision limit");
        ++it->revision;
        selectedMesh = &it->mesh;
    }
    auto& m = *selectedMesh;
    check(prop_edit::valid_mesh(m), "Select a valid course mesh");
    bool moving = action == "mesh.vertex";
    int selected = lab_agent::index(args, "index", moving ? m.vertices.size() : m.faces.size());
    int target = selected, corner = -1;
    if (moving) {
        auto& v = m.vertices[selected];
        auto original = v;
        for (auto& [key, value] : args.items()) {
            if (key == "index")
                continue;
            if (key == "position")
                v.pos = transform_value(value, 30000);
            else if (key == "u" || key == "v")
                (key == "u" ? v.u : v.v) = float(lab_agent::number(value, -128, 128));
            else
                check(false, "Unknown vertex field");
        }
        check(coordinates(v.pos) != coordinates(original.pos) || v.u != original.u || v.v != original.v, "No change");
        target = -1;
        for (size_t j = 0; j < m.faces.size(); ++j) {
            auto& f = m.faces[j];
            if (f.a != selected && f.b != selected && f.c != selected)
                continue;
            if (target < 0)
                target = int(j);
            check(length(prop_edit::normal(m.vertices[f.a].pos, m.vertices[f.b].pos, m.vertices[f.c].pos)) > .001f,
                  "Cannot collapse a face");
        }
        check(target >= 0, "Unused vertex");
        corner = selected;
    } else {
        auto& f = m.faces[selected];
        if (action == "mesh.select") {
            check(args.size() == 1, "Expected face index");
            face = selected;
            vertex = f.a;
            frame();
            return "Face " + std::to_string(selected + 1);
        }
        if (action == "mesh.face") {
            auto original = f;
            for (auto& [key, value] : args.items()) {
                if (key == "index")
                    continue;
                if (key == "tile")
                    f.material = lab_agent::index(args, "tile", next.tiles.size());
                else if (key == "surface") {
                    f.surface = lab_agent::integer(args, "surface", 0, 255);
                    check(std::find(std::begin(surfaces), std::end(surfaces), f.surface) != std::end(surfaces),
                          "Unknown surface");
                } else
                    check(false, "Unknown face field");
            }
            check(original.material != f.material || original.surface != f.surface, "No change");
        } else {
            const bool split = action == "mesh.split";
            check(split || action == "mesh.extrude", "This grant is for mesh editing only");
            check(args.size() == (split ? 1 : 2), "Unexpected arguments");
            float distance = split ? 0.f : float(lab_agent::number(args.at("distance"), -1000, 1000));
            check(edit_faces(m, {selected}, split ? 3 : 0, distance), "Invalid edit or geometry budget exceeded");
            if (split)
                corner = m.faces[selected].c;
        }
        if (corner < 0)
            corner = m.faces[selected].a;
    }
    if (!modelEdit)
        next.customMesh = true;
    else {
        size_t vertices = 0, faces = 0;
        for (const auto& model : next.models) {
            vertices += model.mesh.vertices.size();
            faces += model.mesh.faces.size();
        }
        check(vertices <= 200000 && faces <= 100000, "Model budget reached");
    }
    try {
        (void)scene_mesh(next);
    } catch (const std::runtime_error&) {
        throw std::invalid_argument("Check the scene budget and model bounds");
    }
    record("Agent mesh edit");
    p = std::move(next);
    reviewAgent = true;
    clear_modelling();
    clear_uv();
    if (modelEdit) {
        move(4);
        sceneryMode = true;
        placingProp = false;
        selectedProp = copy;
        activeModel = p.instances[copy].model;
        frame();
        message = "Scenery model changed. Take Over to review and save.";
        return "Scenery " + std::to_string(copy + 1) + " / face " + std::to_string(target + 1);
    }
    vertex = corner;
    face = target;
    frame();
    message = "Manual mesh. Take Over to review and save.";
    return "Face " + std::to_string(face + 1) + " / vertex " + std::to_string(vertex + 1);
}
AgentData course_snapshot(const AgentData& args) const {
    if (meshGrant)
        return mesh_snapshot(args);
    using lab_agent::check;
    if (!args.empty()) {
        if (args.contains("copy")) {
            auto index = lab_agent::index(args, "copy", p.instances.size());
            auto query = args;
            query.erase("copy");
            check(!query.empty(), "Expected collection and index");
            return mesh_snapshot(query, index);
        }
        check(args.size() == 2, "Expected collection and index");
        auto collection = lab_agent::name(args, "collection");
        auto index = [&](size_t count) { return lab_agent::index(args, "index", count); };
        if (collection == "objects") {
            const auto& item = p.objects.at(index(p.objects.size()));
            return {{"type", item.type}, {"position", coordinates(item.pos)}, {"yaw", item.yaw}, {"value", item.value}};
        }
        if (collection == "models") {
            auto& model = p.models.at(index(p.models.size()));
            return {{"id", model.id},
                    {"name", model.name},
                    {"triangles", model.mesh.faces.size()},
                    {"vertices", model.mesh.vertices.size()},
                    {"portable",
                     model.romIndex < 0 && model.spriteIndex < 0 && !model.original && model.pendingEdits.empty()}};
        }
        if (collection == "copies")
            return describe(p.instances.at(index(p.instances.size())));
        if (collection == "points") {
            auto& pt = p.route.at(index(p.route.size()));
            return {{"position", coordinates(pt.pos)},
                    {"width", pt.width},
                    {"bank", pt.bank},
                    {"lane", pt.laneOffset},
                    {"surface", pt.surface}};
        }
        check(false, "Unknown collection");
    }
    AgentData result = {{"actions",
                         {"object.select", "object.place", "object.edit", "object.remove", "request.review",
                          "scene.select", "track.select", "scene.place", "scene.edit", "model.vertex", "model.face",
                          "model.split", "model.extrude", "scene.duplicate", "scene.remove", "undo", "redo"}},
                        {"starters", starter_names},
                        {"models", p.models.size()},
                        {"copies", p.instances.size()},
                        {"objects", p.objects.size()},
                        {"selectedObject", stage == 4 && !sceneryMode ? object : -1},
                        {"objectTypes", AgentData::array()},
                        {"selected", selectedProp},
                        {"points", p.route.size()},
                        {"samplesPerBend", p.steps},
                        {"roadAttributes", uses_gates(p)},
                        {"tiles", p.tiles.size()}};
    for (auto type : kinds)
        if (canPlace(type) && freeSlot(type) >= 0 && p.objects.size() < 512)
            result["objectTypes"].push_back(type);
    if (unsigned(point) < p.route.size()) {
        auto pos = p.route.at(point).pos;
        result.update(AgentData{{"point", point}, {"x", pos.x}, {"y", pos.y}, {"z", pos.z}});
        if (!p.customMesh) {
            for (auto name : {"track.nudge", "track.edit", "track.smooth"})
                result["actions"].push_back(name);
            if ((p.route.size() + 1) * p.steps <= 127)
                result["actions"].push_back("track.insert");
            if (p.route.size() > 4)
                result["actions"].push_back("track.remove");
        }
    }
    if (unsigned(selectedProp) < p.instances.size())
        result["selection"] = describe(p.instances[selectedProp]);
    return result;
}
static Vec3 transform_value(const AgentData& values, float bound, bool scale = false) {
    lab_agent::check(values.is_array() && values.size() == 3, "Expected three coordinates");
    auto component = [&](int i) {
        float value = float(lab_agent::number(values.at(i), -bound, bound));
        lab_agent::check(!scale || std::abs(value) >= .01f, "Scale too small");
        return value;
    };
    return {component(0), component(1), component(2)};
}
void edit_road(const std::string& action, const AgentData& args) {
    using lab_agent::check;
    int i = lab_agent::index(args, "point", p.route.size());
    auto next = p;
    auto& r = next.route;
    const auto n = r.size();
    const bool insert = action == "track.insert";
    if (action == "track.remove") {
        check(args.size() == 1 && n > 4, "Keep at least four bends");
        r.erase(r.begin() + i);
        i = std::min(i, int(r.size()) - 1);
    } else if (action == "track.smooth") {
        check(args.size() == 1, "Expected point only");
        r[i].pos = scale(add(scale(r[i].pos, 2), add(r[(i + 1) % n].pos, r[(i + n - 1) % n].pos)), .25f);
    } else {
        check(insert || action == "track.edit", "Unknown road action");
        if (insert) {
            check((n + 1) * next.steps <= 127, "Too many samples. Reduce samples per bend first");
            Point bend = r[i];
            bend.pos = scale(add(bend.pos, r[(i + 1) % n].pos), .5f);
            r.insert(r.begin() + i + 1, bend);
            ++i;
        }
        auto& bend = r[i];
        for (auto& [key, v] : args.items()) {
            if (key == "point")
                continue;
            if (key == "position")
                bend.pos = transform_value(v, 30000);
            else {
                check(uses_gates(next), "This course has no road attributes");
                if (key == "width")
                    bend.width = float(lab_agent::number(v, 250, 2250));
                else if (key == "bank")
                    bend.bank = float(lab_agent::number(v, -180, 180));
                else if (key == "lane")
                    bend.laneOffset = float(lab_agent::number(v, -562.5, 562.5));
                else if (key == "surface") {
                    bend.surface = lab_agent::integer(args, "surface", 0, 255);
                    check(std::find(std::begin(surfaces), std::end(surfaces), bend.surface) != std::end(surfaces),
                          "Unknown road surface");
                } else
                    check(false, "Unknown road field");
            }
        }
        check(std::abs(bend.laneOffset) <= bend.width * .25f, "Racing line is outside the road. Adjust lane too");
    }
    if (n == r.size()) {
        const auto& a = p.route[i];
        const auto& b = r[i];
        check(coordinates(a.pos) != coordinates(b.pos) || a.width != b.width || a.surface != b.surface ||
                  a.bank != b.bank || a.laneOffset != b.laneOffset,
              "No change");
    }
    for (size_t j = 0; j < r.size(); ++j)
        check(length(sub(r[j].pos, r[(j + 1) % r.size()].pos)) >= 1, "Separate neighbouring bends");
    regenerate(next);
    check(next.samples.size() == r.size() * next.steps, "Check road sampling");
    try {
        (void)scene_mesh(next);
    } catch (const std::runtime_error&) {
        throw std::invalid_argument("Check road bounds and mesh budget");
    }
    record(insert ? "Add bend" : action == "track.remove" ? "Remove bend" : "Shape road");
    p = std::move(next);
    reviewAgent = true;
    move(1);
    point = i;
}
std::string edit_object(const std::string& action, const AgentData& args) {
    using lab_agent::check;
    const bool place = action == "object.place", erase = action == "object.remove", select = action == "object.select";
    check(place || erase || select || action == "object.edit", "Unknown object action");
    int i = place ? int(p.objects.size()) : lab_agent::index(args, "index", p.objects.size());
    if (erase || select) {
        check(args.size() == 1, "Expected an object index");
        if (erase) {
            record("Remove object");
            p.objects.erase(p.objects.begin() + i);
            i = std::min(i, int(p.objects.size()) - 1);
        }
    } else {
        Object item{};
        if (place) {
            item.type = lab_agent::name(args, "type");
            check(p.objects.size() < 512 &&
                      std::find(std::begin(kinds), std::end(kinds), item.type) != std::end(kinds) &&
                      canPlace(item.type),
                  "Object unavailable for this course");
            check(args.contains("position"), "Expected world position");
            item.value = freeSlot(item.type);
            check(item.value >= 0, "No free player slot");
            if (item.type == "zipper")
                item.yaw = 180;
        } else
            item = p.objects.at(i);
        for (const auto& [key, value] : args.items()) {
            if (key == (place ? "type" : "index"))
                continue;
            if (key == "position")
                item.pos = transform_value(value, 30000);
            else if (key == "yaw" && (item.type == "zipper" || slotCount(item.type) > 0 || item.type == "loop_in" ||
                                      item.type == "loop_out"))
                item.yaw = float(lab_agent::number(value, -180, 180));
            else if (key == "value" && (item.type == "balloon" || item.type == "zipper"))
                item.value = lab_agent::integer(args, "value", 0, item.type == "balloon" ? 4 : 2);
            else
                check(false, "Unsupported object field");
        }
        if (!place) {
            const auto& old = p.objects.at(i);
            check(coordinates(old.pos) != coordinates(item.pos) || old.value != item.value || old.yaw != item.yaw,
                  "No change");
        }
        record(place ? "Place object" : "Edit object");
        if (place)
            p.objects.push_back(std::move(item));
        else
            p.objects[i] = std::move(item);
    }
    if (!select)
        reviewAgent = true;
    sceneryMode = false;
    placingProp = false;
    object = i;
    move(4);
    frame();
    return erase ? "Removed object" : "Object " + std::to_string(i + 1);
}
std::string edit_scene(const std::string& action, const AgentData& args) {
    using lab_agent::check;
    bool place = action == "scene.place", duplicate = action == "scene.duplicate", erase = action == "scene.remove";
    check(place || duplicate || erase || action == "scene.edit", "Unknown scenery action");
    int i = place ? -1 : lab_agent::index(args, "index", p.instances.size());
    Project next = p;
    if (erase) {
        check(args.size() == 1, "Expected only index");
        next.instances.erase(next.instances.begin() + i);
        i = next.instances.empty() ? -1 : std::min(i, int(next.instances.size()) - 1);
    } else {
        PropInstance item = place ? PropInstance{} : next.instances.at(i);
        for (const auto& [key, value] : args.items()) {
            check((!place && key == "index") || key == "starter" || key == "model" || key == "position" ||
                      key == "rotation" || key == "scale" || key == "surface" || key == "tile",
                  "Unknown scenery field");
        }
        check(!place || (args.contains("position") && (args.contains("starter") || args.contains("model"))),
              "Choose a model and position");
        check(!(args.contains("starter") && args.contains("model")), "Choose one model");
        if (args.contains("starter")) {
            int slot = lab_agent::index(args, "starter", starter_names.size());
            auto label = starter_names[slot];
            auto found = std::find_if(next.models.begin(), next.models.end(), [&](const auto& m) {
                return m.name == label && m.revision == 1 && m.romIndex == -1 && m.spriteIndex == -1 && !m.original &&
                       m.pendingEdits.empty();
            });
            if (found != next.models.end())
                item.model = found->id;
            else {
                const auto& mesh = asset_ui::starters()[slot];
                check(canAddModel(next, mesh), "Model budget reached");
                item.model = prop_id(next);
                next.models.push_back({item.model, label, mesh});
            }
        } else if (args.contains("model"))
            item.model = lab_agent::name(args, "model");
        const auto* model = find_prop(next, item.model);
        check(model && !model->mesh.faces.empty(), "Missing model");
        if (duplicate) {
            item.group = 0;
            item.pos.x += 100;
        }
        if (args.contains("position"))
            item.pos = transform_value(args.at("position"), 30000);
        if (args.contains("rotation"))
            item.rotation = transform_value(args.at("rotation"), 360);
        if (args.contains("scale"))
            item.scale = transform_value(args.at("scale"), 100, true);
        if (args.contains("tile"))
            item.material = lab_agent::integer(args, "tile", -1, int(next.tiles.size()) - 1);
        if (args.contains("surface")) {
            item.surface = lab_agent::integer(args, "surface", -1, 255);
            check(item.surface <= 18 || item.surface == 255, "Unknown surface");
        }
        check(std::abs(item.pos.x) <= 30000, "Outside course bounds");
        if (place || duplicate) {
            check(next.instances.size() < 10000, "Too many scenery copies");
            i = int(next.instances.size());
            next.instances.push_back(item);
        } else {
            check(describe(item) != describe(next.instances[i]), "No change");
            next.instances[i] = item;
        }
        try {
            (void)scene_mesh(next);
        } catch (const std::runtime_error&) {
            throw std::invalid_argument("Check portable models, transformed bounds and geometry budgets");
        }
    }
    record(erase ? "Delete scenery" : duplicate ? "Duplicate scenery" : place ? "Add scenery" : "Edit scenery");
    p = std::move(next);
    reviewAgent = true;
    move(4);
    sceneryMode = true;
    placingProp = false;
    selectedProp = i;
    if (i >= 0) {
        activeModel = p.instances[i].model;
        recentProps.placed(activeModel);
    }
    frame();
    message = "Agent changes pending review. Undo or Save before leaving.";
    return erase ? "Removed copy" : "Scenery " + std::to_string(i + 1);
}
void show_scene(SDL_Renderer* renderer) {
    ui::Separator();
    bool selected = stage == 4 && sceneryMode && unsigned(selectedProp) < p.instances.size();
    if (meshGrant)
        ui::TextColored(gold, "Mesh   /   Face %d   Vertex %d   /   %zu triangles", face + 1, vertex + 1,
                        p.mesh.faces.size());
    else if (stage == 4 && !sceneryMode && unsigned(object) < p.objects.size()) {
        const auto& item = p.objects[object];
        ui::TextColored(gold, "Object %d   /   %s   /   X %.1f   Y %.1f   Z %.1f   /   Value %d", object + 1,
                        item.type.c_str(), item.pos.x, item.pos.y, item.pos.z, item.value);
    } else if (selected) {
        auto& item = p.instances.at(selectedProp);
        auto* model = find_prop(p, item.model);
        ui::TextColored(gold, "Copy %d   /   %s   /   X %.1f   Y %.1f   Z %.1f", selectedProp + 1,
                        model ? model->name.c_str() : "Missing", item.pos.x, item.pos.y, item.pos.z);
        if (model) {
            auto radius = scenery_radius(*model, item);
            if (!prop_clear(p, item.pos, radius < 0 ? radius : std::max(64.f, radius)))
                ui::TextColored(gold, "Check clearance near the road, grid or route markers.");
        }
    } else if (stage == 1 && unsigned(point) < p.route.size()) {
        auto pos = p.route.at(point).pos;
        ui::TextColored(gold, "%s   /   Point %d   /   X %.1f   Y %.1f   Z %.1f", p.name.c_str(), point + 1, pos.x,
                        pos.y, pos.z);
    } else
        ui::TextColored(gold, "%s   /   %zu scenery copies", p.name.c_str(), p.instances.size());
    ui::TextUnformatted("Auto-save paused. Take Over to review, undo or save before leaving.");
    ViewOptions opts{};
    opts.route = stage == 1;
    if (meshGrant) {
        opts.selectedFace = face;
        opts.selectedVertex = vertex;
    }
    opts.selectedPoint = opts.route ? point : -1;
    attachScene(opts);
    auto area = ui::GetContentRegionAvail();
    view.draw(renderer, p, opts, std::max(1.f, area.x), std::max(1.f, area.y - 8));
    if (selected) {
        auto pos = view.project(p.instances[selectedProp].pos);
        if (pos.visible)
            ui::GetWindowDrawList()->AddCircle({pos.x, pos.y}, 18, IM_COL32(255, 210, 60, 255), 32, 3);
    }
}
