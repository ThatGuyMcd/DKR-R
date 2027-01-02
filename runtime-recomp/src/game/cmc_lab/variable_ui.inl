bool browsing_variables{};
char variable_name[97]{};
double initial_number{};

void show_binding(size_t map_index, size_t index) {
    if (graph != map_index) {
        graph = map_index;
        lab.doc.data["editor"]["activeGraphId"] = lab.doc.data.at("graphs").at(graph).at("id");
        edited();
    }
    node = index;
    cancel_wire();
    focus_problem = true;
    page = 2;
}

void add_bound_block(const std::string& id, const char* kind) {
    auto& map = lab.doc.data.at("graphs").at(graph);
    insert_block(map, definition(lab.catalog, kind));
    auto& nodes = map.at("nodes");
    nodes.back().at("params")["id"] = id;
    show_binding(graph, nodes.size() - 1);
    edited();
}

void variable_shelf() {
    auto& doc = lab.doc.data;
    auto& variables = doc.at("variables");
    auto& maps = doc.at("graphs");
    ui::Separator();
    ui::TextColored(sea, "Remember a number");
    ui::TextWrapped("Start laps_done at 0. Use a writer to change it and a reader to use it later. "
                    "All racers share the number across graphs.");
    ui::PushID("variable-shelf");
    ui::SetNextItemWidth(-1);
    ui::InputTextWithHint("##name", "Name, for example laps_done", variable_name, sizeof(variable_name));
    type_text("Variable name", variable_name, sizeof(variable_name));
    ui::InputDouble("Starting number", &initial_number, 1, 10, "%.8g");
    const std::string key(variable_name);
    const bool fresh =
        !key.empty() && key.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") == key.npos &&
        std::none_of(variables.begin(), variables.end(), [&](const auto& v) { return field(v, "id") == key; });
    if (variables.size() >= 128)
        ui::TextWrapped("All 128 slots are in use. Remove an unused number to make room.");
    else if (key.empty() || key.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") != key.npos)
        ui::TextWrapped("Use lowercase letters, digits, underscores or hyphens.");
    else if (!fresh)
        ui::TextWrapped("That name is taken. Choose another name or use its blocks below.");
    else if (!std::isfinite(initial_number))
        ui::TextWrapped("Enter a finite starting number.");
    else if (ui::Button("Create number")) {
        variables.push_back({{"id", key}, {"default", initial_number}});
        variable_name[0] = 0;
        initial_number = 0;
        edited();
    }
    ui::PopID();
    if (graph < maps.size())
        ui::TextWrapped("Add blocks to %s. Connect them on the Blocks page.", field(maps[graph], "name").c_str());
    for (size_t i = 0; i < variables.size(); ++i) {
        auto& entry = variables.at(i);
        const auto id = field(entry, "id");
        ui::PushID(int(i));
        ui::Separator();
        ui::TextColored(sea, "%s", id.c_str());
        if (entry.contains("default"))
            value_field("default", entry);
        else if (ui::Button("Set starting number to zero")) {
            entry["default"] = 0;
            edited();
        }
        if (graph < maps.size() && maps[graph].at("nodes").size() < 500) {
            if (ui::Button("Add reader"))
                add_bound_block(id, "variable");
            if (ui::GetContentRegionAvail().x > ui::CalcTextSize("Add reader    Add writer").x + 6 * ui::GetFontSize())
                ui::SameLine();
            if (ui::Button("Add writer"))
                add_bound_block(id, "set_variable");
        }
        const bool rename = fresh && ui::Button(("Rename to " + key).c_str());
        int uses = 0;
        for (size_t m = 0; m < maps.size(); ++m) {
            auto& nodes = maps.at(m).at("nodes");
            for (size_t n = 0; n < nodes.size(); ++n) {
                auto& item = nodes.at(n);
                const auto kind = field(item, "type");
                if ((kind != "variable" && kind != "set_variable") || field(item.at("params"), "id") != id)
                    continue;
                if (rename)
                    item.at("params")["id"] = key;
                ui::PushID(uses++);
                const auto title = std::string(kind == "variable" ? "Read" : "Write") + "   /   " +
                                   field(maps[m], "name") + "   /   " + std::to_string(n + 1);
                if (ui::Button(title.c_str()))
                    show_binding(m, n);
                ui::PopID();
            }
        }
        if (rename) {
            entry["id"] = key;
            variable_name[0] = 0;
            edited();
            ui::PopID();
            break;
        }
        if (uses)
            ui::TextWrapped("Change the variable on each linked block before removing this number.");
        const bool drop = !uses && ui::Button("Remove unused number");
        ui::PopID();
        if (drop) {
            variables.erase(i);
            edited();
            break;
        }
    }
}
