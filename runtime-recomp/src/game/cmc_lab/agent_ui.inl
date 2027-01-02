// The paired view uses the same registry and document history as the Blocks tab.
// Source grants are made only from a visible SDK example's main.c.
const std::string& paired_source_text() const {
    const auto& draft = lab.doc.data;
    return draft.contains("mainSource") ? draft.at("mainSource").get_ref<const std::string&>() : preview_text;
}
size_t source_cursor{};
bool scroll_source{};
std::string source_before, source_after;
size_t change_offset{};
static std::string source_digest(const std::string& s) {
    return mods::sha256(mods::View(reinterpret_cast<const uint8_t*>(s.data()), s.size()));
}
static bool source_boundary(const std::string& text, size_t i) {
    return i == text.size() || (static_cast<unsigned char>(text[i]) & 0xc0) != 0x80;
}
void source_change(const std::string& oldText, const std::string& newText) {
    size_t start = 0, a = oldText.size(), b = newText.size();
    while (start < a && start < b && oldText[start] == newText[start])
        ++start;
    while (start && (!source_boundary(oldText, start) || !source_boundary(newText, start)))
        --start;
    while (a > start && b > start && oldText[a - 1] == newText[b - 1]) {
        --a;
        --b;
    }
    while (!source_boundary(oldText, a) || !source_boundary(newText, b)) {
        ++a;
        ++b;
    }
    source_before = oldText.substr(start, a - start);
    source_after = newText.substr(start, b - start);
    change_offset = source_cursor = start;
    scroll_source = true;
}
Json source_snapshot(const Json& args) const {
    const auto& text = paired_source_text();
    if (args.empty())
        return {{"actions", {"source.select", "source.replace", "undo", "redo", "request.review"}},
                {"file", "main.c"},
                {"bytes", text.size()},
                {"sha256", source_digest(text)},
                {"limit", 256 * 1024},
                {"offset", source_cursor}};
    lab_agent::check(args.size() == 2 && args.at("collection") == "source", "Expected source and byte offset");
    size_t start = lab_agent::integer(args, "index", 0, int(text.size()));
    auto boundary = [&](size_t i) { return i == text.size() || (static_cast<unsigned char>(text[i]) & 0xc0) != 0x80; };
    lab_agent::check(boundary(start), "Use a UTF-8 character boundary");
    auto end = std::min(start + 512, text.size());
    while (!boundary(end))
        --end;
    return {{"text", text.substr(start, end - start)}, {"next", end}, {"done", end == text.size()}};
}
void set_source_text(const std::string& text) {
    if (text == preview_text)
        lab.doc.data.erase("mainSource");
    else
        lab.doc.data["mainSource"] = text;
    edited();
}
void paired_source() {
    using lab_agent::check;
    agent.bar(
        "cmc", field(lab.doc.data, "projectId"), [&](const Json& args) { return source_snapshot(args); },
        [&](const std::string& action, const Json& args) -> std::string {
            if (action == "undo" || action == "redo") {
                const bool redo = action == "redo";
                check(!(redo ? history.forward : history.back).empty(), "History unavailable");
                auto prior = paired_source_text();
                history.step(lab.doc, redo);
                edited();
                source_change(prior, paired_source_text());
                return "main.c";
            }
            if (action == "source.select") {
                check(args.size() == 1, "Expected offset");
                const auto& current = paired_source_text();
                auto i = size_t(lab_agent::integer(args, "offset", 0, int(current.size())));
                check(source_boundary(current, i), "Invalid UTF-8 offset");
                source_cursor = i;
                scroll_source = true;
                return "main.c at byte " + std::to_string(i);
            }
            check(action == "source.replace" && args.size() == (args.contains("sha256") ? 4 : 3),
                  "Expected source.replace with offset, before and after");
            auto text = paired_source_text();
            if (args.contains("sha256"))
                check(args.at("sha256") == source_digest(text), "Source digest changed. Read the draft again");
            auto offset = size_t(lab_agent::integer(args, "offset", 0, int(text.size())));
            const auto& before = args.at("before").get_ref<const std::string&>();
            const auto& after = args.at("after").get_ref<const std::string&>();
            check(before.size() <= 1536 && after.size() <= 1536 && before != after,
                  "Keep edits within 1536 bytes per side");
            check(text.compare(offset, before.size(), before) == 0, "Source changed. Read the current text");
            check(offset == text.size() || (static_cast<unsigned char>(text[offset]) & 0xc0) != 0x80,
                  "Invalid UTF-8 offset");
            check(after.find(char(0)) == after.npos, "No binary data");
            text.replace(offset, before.size(), after);
            check(!text.empty() && text.size() <= 256 * 1024, "Keep main.c between 1 and 262144 bytes");
            auto next = lab.doc.data;
            next["mainSource"] = text;
            check(next.dump().size() <= max_document, "Project too large");
            history.last = 0;
            auto prior = paired_source_text();
            set_source_text(text);
            source_change(prior, text);
            return "main.c at byte " + std::to_string(offset);
        });
    if (auto kind = agent.take_review(); !kind.empty()) {
        page = 5;
        reviewed_source = false;
        announce("Agent disconnected. Review main.c before you " + kind + ". Compilation needs separate approval.");
        return;
    }
    ui::TextColored(gold, "main.c   /   Draft only   /   Review before compiling");
    if (!source_before.empty() || !source_after.empty()) {
        ui::Text("Last change at byte %zu   /   -%zu bytes   +%zu bytes", change_offset, source_before.size(),
                 source_after.size());
        ui::BeginChild("Last source change", {0, 4.f * ui::GetTextLineHeightWithSpacing()}, true,
                       ImGuiWindowFlags_HorizontalScrollbar);
        ui::TextColored(gold, "Before");
        ui::SameLine();
        ui::TextUnformatted(source_before.empty() ? "(empty)" : source_before.c_str());
        ui::TextColored(sea, "After");
        ui::SameLine();
        ui::TextUnformatted(source_after.empty() ? "(empty)" : source_after.c_str());
        ui::EndChild();
    }
    ui::BeginChild("Agent source", {}, false, ImGuiWindowFlags_HorizontalScrollbar);
    auto& text = paired_source_text();
    const auto line = std::count(text.begin(), text.begin() + std::min(text.size(), source_cursor), '\n');
    ImGuiListClipper clip;
    const int lines = 1 + int(std::count(text.begin(), text.end(), '\n'));
    clip.Begin(lines);
    while (clip.Step()) {
        size_t pos = 0;
        for (int i = 0; i < clip.DisplayEnd; ++i) {
            auto end = text.find('\n', pos);
            if (i >= clip.DisplayStart) {
                ui::TextColored(i == line ? gold : sea, "%d", i + 1);
                ui::SameLine(6.f * ui::GetFontSize());
                if (i == line)
                    ui::PushStyleColor(ImGuiCol_Text, gold);
                ui::TextUnformatted(text.data() + pos, text.data() + (end == text.npos ? text.size() : end));
                if (i == line)
                    ui::PopStyleColor();
            }
            pos = end == text.npos ? text.size() : end + 1;
        }
    }
    if (scroll_source) {
        ui::SetScrollY(std::max(0.f, float(line) * ui::GetTextLineHeightWithSpacing() - ui::GetWindowHeight() * .35f));
        scroll_source = false;
    }
    ui::EndChild();
}
Json graph_snapshot(const Json& args) const {
    using lab_agent::check;
    const auto& doc = lab.doc.data;
    const auto& maps = doc.at("graphs");
    const auto& activeGraph = maps.at(graph);
    auto& nodes = activeGraph.at("nodes");
    auto& edges = activeGraph.at("edges");
    if (!args.empty()) {
        check(args.size() == 2, "Expected collection and index");
        auto key = lab_agent::name(args, "collection");
        auto item = [&](const Json& array) { return array.at(lab_agent::index(args, "index", array.size())); };
        if (key == "catalog")
            return item(lab.catalog);
        if (key == "graphs") {
            const auto g = item(maps);
            return Json{{"id", g.at("id")}, {"nodes", g.at("nodes").size()}, {"edges", g.at("edges").size()}};
        }
        if (key == "nodes")
            return item(nodes);
        if (key == "edges")
            return item(edges);
        if (key == "variables" || key == "settings") {
            check(doc.contains(key), "Empty collection");
            return item(doc.at(key));
        }
        check(false, "Unknown collection");
    }
    return Json{
        {"actions",
         {"request.review", "node.select",     "graph.create",    "graph.select", "node.add",      "node.move",
          "node.remove",    "node.param",      "node.literal",    "wire.connect", "wire.remove",   "variable.add",
          "variable.set",   "variable.rename", "variable.remove", "setting.add",  "setting.range", "setting.rename",
          "setting.remove", "graph.remove",    "cmc.setting",     "undo",         "redo"}},
        {"catalog", lab.catalog.size()},
        {"graphs", maps.size()},
        {"graph", graph},
        {"nodes", nodes.size()},
        {"edges", edges.size()},
        {"node", node < nodes.size() ? field(nodes[node], "id") : ""},
        {"variables", doc.contains("variables") ? doc.at("variables").size() : 0},
        {"settingCount", doc.contains("settings") ? doc.at("settings").size() : 0},
        {"settings", options()},
        {"selected", selectedOption}};
}

void validate_input(const Json& doc, const Json& spec, const Json& value) {
    using lab_agent::check;
    auto kind = field(spec, "type");
    if (kind == "number" || kind == "int") {
        check(kind != "int" || value.is_number_integer(), "Expected integer");
        lab_agent::number(value, spec.value("min", -1e8), spec.value("max", 1e8));
    } else if (kind == "bool")
        check(value.is_boolean(), "Expected boolean");
    else {
        check(value.is_string() && value.get_ref<const std::string&>().size() <= 512 &&
                  value.get_ref<const std::string&>().find(char(0)) == std::string::npos,
              "Expected short text");
        if (kind == "variable" || kind == "setting") {
            const char* key = kind == "variable" ? "variables" : "settings";
            check(doc.contains(key) &&
                      std::any_of(doc.at(key).begin(), doc.at(key).end(), [&](auto& v) { return v.at("id") == value; }),
                  "Unknown binding");
        } else if (kind == "enum") {
            auto& choices = spec.at("choices");
            check(std::find(choices.begin(), choices.end(), value) != choices.end(), "Unknown choice");
        } else if (kind == "json")
            check(Json::accept(value.get_ref<const std::string&>()), "Invalid JSON");
        else
            check(kind == "text", "Unsupported input type");
    }
}

std::string graph_edit(const std::string& action, const Json& args) {
    using lab_agent::check;
    auto key = [&](const char* k) { return lab_agent::name(args, k); };
    auto count = [&](size_t n) { check(args.size() == n, "Unexpected arguments"); };
    auto next = lab.doc.data;
    auto& maps = next.at("graphs");
    size_t selected = graph, focus = node;
    auto& g = maps.at(graph);
    auto& nodes = g.at("nodes");
    auto& edges = g.at("edges");
    auto locate = [&](const std::string& id) {
        for (size_t i = 0; i < nodes.size(); ++i)
            if (nodes.at(i).at("id") == id)
                return i;
        throw std::invalid_argument("Unknown block");
    };
    auto position = [&](Json& n) {
        n["x"] = lab_agent::integer(args, "x", 0, 10000);
        n["y"] = lab_agent::integer(args, "y", 0, 10000);
    };
    std::string label;
    if (action == "node.select") {
        count(1);
        auto id = key("id");
        node = locate(id);
        page = 2;
        fit_graph = true;
        cancel_wire();
        return id;
    }
    if (action == "graph.create" || action == "graph.select") {
        count(1);
        if (action == "graph.create") {
            auto id = key("id");
            check(maps.size() < 32, "Too many graphs");
            selected = maps.size();
            maps.push_back({{"id", id}, {"name", id}, {"nodes", Json::array()}, {"edges", Json::array()}});
        } else
            selected = lab_agent::index(args, "index", maps.size());
        focus = 0;
        next.at("editor")["activeGraphId"] = maps.at(selected).at("id");
        label = field(maps.at(selected), "id");
    } else if (action == "graph.remove") {
        count(1);
        auto idx = lab_agent::index(args, "index", maps.size());
        check(maps.size() > 1 && maps.at(idx).at("nodes").empty() && maps.at(idx).at("edges").empty(),
              "Keep one graph. Only empty graphs can be removed");
        label = field(maps.at(idx), "id");
        maps.erase(idx);
        if (selected > idx)
            --selected;
        else if (selected == idx) {
            selected = std::min(selected, maps.size() - 1);
            focus = 0;
        }
        next.at("editor")["activeGraphId"] = maps.at(selected).at("id");
    } else if (action == "variable.set" || action == "variable.rename" || action == "variable.remove" ||
               action == "setting.range" || action == "setting.rename" || action == "setting.remove") {
        bool option = action.starts_with("setting.");
        count(action == "setting.range" ? 4 : action.ends_with(".remove") ? 1 : 2);
        label = key("id");
        auto& list = next.at(option ? "settings" : "variables");
        auto found = std::find_if(list.begin(), list.end(), [&](auto& v) { return field(v, "id") == label; });
        check(found != list.end(), "Binding not found");
        if (action == "setting.range") {
            check(field(*found, "kind") == "number", "Only numeric options have ranges");
            int lo = lab_agent::integer(args, "min", -1000000, 1000000);
            int hi = lab_agent::integer(args, "max", -1000000, 1000000);
            check(lo < hi, "Empty range");
            (*found)["min"] = lo;
            (*found)["max"] = hi;
            (*found)["default"] = lab_agent::integer(args, "value", lo, hi);
        } else if (action == "variable.set") {
            (*found)["default"] = lab_agent::number(args.at("value"), -1e8, 1e8);
        } else {
            bool remove = action.ends_with(".remove");
            auto replacement = remove ? std::string{} : key("name");
            if (!remove)
                check(
                    replacement.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") == replacement.npos &&
                        std::none_of(list.begin(), list.end(), [&](auto& v) { return field(v, "id") == replacement; }),
                    "Choose a unique lower-case binding ID");
            for (auto& map : maps)
                for (auto& item : map.at("nodes")) {
                    auto type = field(item, "type");
                    const char* parameter = option ? "setting" : "id";
                    if ((option || type == "variable" || type == "set_variable") && item.contains("params") &&
                        field(item.at("params"), parameter) == label) {
                        check(!remove, "Remove bound readers and writers first");
                        item.at("params")[parameter] = replacement;
                    }
                }
            if (remove)
                list.erase(found);
            else {
                if (option && field(*found, "name") == label)
                    (*found)["name"] = replacement;
                (*found)["id"] = replacement;
                label += " > " + replacement;
            }
        }
    } else if (action == "node.add") {
        count(3);
        const auto& spec = definition(lab.catalog, key("type"));
        check(!spec.value("development", false) || next.at("target").value("development", false),
              "Development block unavailable");
        label = insert_block(g, spec);
        focus = nodes.size() - 1;
        position(nodes.back());
    } else if (action == "wire.connect" || action == "wire.remove") {
        count(4);
        auto from = key("from"), to = key("to"), out = key("out"), in = key("in");
        focus = locate(to);
        if (action == "wire.connect") {
            connect(g, lab.catalog, from, out, to, in);
            nodes.at(focus).at("literals").erase(in);
        } else {
            auto edge = std::find(edges.begin(), edges.end(), args);
            check(edge != edges.end(), "Wire not found");
            edges.erase(edge);
        }
        label = from + " > " + to;
    } else if (action == "variable.add" || action == "setting.add") {
        bool variable = action == "variable.add";
        count(variable ? 2 : 4);
        label = key("id");
        check(label.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") == label.npos, "Use a lower-case ID");
        auto& list = next[variable ? "variables" : "settings"];
        if (list.is_null())
            list = Json::array();
        check(list.size() < 128 &&
                  std::none_of(list.begin(), list.end(), [&](auto& entry) { return field(entry, "id") == label; }),
              "Duplicate ID or full list");
        if (variable)
            list.push_back({{"id", label}, {"default", lab_agent::number(args.at("value"), -1e8, 1e8)}});
        else {
            int low = lab_agent::integer(args, "min", -1000000, 1000000),
                high = lab_agent::integer(args, "max", -1000000, 1000000);
            check(low < high, "Empty range");
            list.push_back({{"id", label},
                            {"name", label},
                            {"kind", "number"},
                            {"min", low},
                            {"max", high},
                            {"default", lab_agent::integer(args, "value", low, high)},
                            {"live", false}});
        }
    } else {
        label = key("id");
        focus = locate(label);
        auto& n = nodes.at(focus);
        if (action == "node.remove") {
            count(1);
            remove_block(g, label);
            focus = 0;
        } else if (action == "node.move") {
            count(3);
            position(n);
        } else {
            count(3);
            bool param = action == "node.param";
            check(param || action == "node.literal", "Unsupported block action");
            auto k = key("key");
            auto& ports = definition(lab.catalog, field(n, "type")).at(param ? "params" : "inputs");
            check(ports.contains(k), "Unknown parameter or input");
            if (!param)
                check(std::none_of(edges.begin(), edges.end(),
                                   [&](auto& e) { return e.at("to") == label && e.at("in") == k; }),
                      "Disconnect that wire first");
            auto& values = n.at(param ? "params" : "literals");
            const auto& v = args.at("value");
            if (!param && v.is_null())
                values.erase(k);
            else {
                validate_input(next, param ? ports.at(k) : Json{{"type", ports.at(k)}}, v);
                values[k] = v;
            }
            label += " / " + k;
        }
    }
    check_shape(next);
    check(next.dump().size() <= max_document, "Project too large");
    check(next != lab.doc.data, "No change");
    lab.doc.data = std::move(next);
    graph = selected;
    node = focus;
    page = 2;
    fit_graph = true;
    cancel_wire();
    history.last = 0;
    edited();
    return label;
}
