// Included inside Panel. Uses the same document, history and port rules as the inspector.
// The graph itself owns x/y. Panning and zooming are view operations,
// so browsing a saved mod never marks its project dirty.
float zoom = 1.f;
ImVec2 pan{};
bool fit_graph = true;
bool drag_changed = false;

static void studio_heading(const char* label) {
    auto* font = dkr::lab_ui::title_font;
    const float size = ui::GetFontSize() * 1.12f;
    if (font && font->CalcTextSizeA(size, 10000.f, 0.f, label).x <= ui::GetContentRegionAvail().x) {
        ui::GetWindowDrawList()->AddText(font, size, ui::GetCursorScreenPos(), ui::GetColorU32(gold), label);
        ui::Dummy({0.f, size});
        return;
    }
    ui::PushTextWrapPos(0.f);
    ui::TextColored(gold, "%s", label);
    ui::PopTextWrapPos();
}

void arrange_graph(Json& blocks, const Json& wires) {
    // Stable dependency columns. Keep cyclic or disconnected drafts editable.
    std::map<std::string, size_t> ids;
    std::vector<std::vector<size_t>> next(blocks.size());
    std::vector<int> incoming(blocks.size()), depth(blocks.size());
    for (size_t i = 0; i < blocks.size(); ++i)
        ids.emplace(field(blocks[i], "id"), i);
    for (const auto& wire : wires) {
        auto a = ids.find(field(wire, "from")), b = ids.find(field(wire, "to"));
        if (a != ids.end() && b != ids.end()) {
            next[a->second].push_back(b->second);
            ++incoming[b->second];
        }
    }
    std::deque<size_t> ready;
    for (size_t i = 0; i < blocks.size(); ++i)
        if (!incoming[i])
            ready.push_back(i);
    while (!ready.empty()) {
        const auto i = ready.front();
        ready.pop_front();
        for (auto j : next[i]) {
            depth[j] = std::max(depth[j], depth[i] + 1);
            if (!--incoming[j])
                ready.push_back(j);
        }
    }
    std::array<int, 38> bottom{};
    std::vector<std::pair<int, int>> positions;
    for (size_t i = 0; i < blocks.size(); ++i) {
        const auto& spec = definition(lab.catalog, field(blocks[i], "type"));
        const int height = 74 + 22 * int(std::max(spec.at("inputs").size(), spec.at("outputs").size()));
        int col = depth[i] % int(bottom.size());
        if (bottom[col] + height > 10000)
            col = int(std::min_element(bottom.begin(), bottom.end()) - bottom.begin());
        if (bottom[col] + height > 10000)
            return;
        positions.emplace_back(18 + col * 260, 18 + bottom[col]);
        bottom[col] += height;
    }
    bool moved = false;
    for (size_t i = 0; i < blocks.size(); ++i) {
        auto& b = blocks[i];
        const auto [x, y] = positions[i];
        if (b.value("x", 0.f) != x || b.value("y", 0.f) != y) {
            b["x"] = x;
            b["y"] = y;
            moved = true;
        }
    }
    if (moved)
        edited();
    fit_graph = true;
}

static const char* socket_label(const std::string& pin) {
    if (pin == "in")
        return "Start";
    if (pin == "next")
        return "Next";
    if (pin == "body")
        return "Repeat";
    if (pin == "condition")
        return "If true";
    if (pin == "amount")
        return "Amount";
    if (pin == "racer")
        return "Racer";
    if (pin == "value")
        return "Value";
    return pin.c_str();
}

static ImU32 wire_colour(const std::string& kind) {
    if (kind == "exec")
        return IM_COL32(66, 226, 197, 255);
    if (kind == "bool")
        return IM_COL32(236, 147, 255, 255);
    if (kind == "racer")
        return IM_COL32(115, 190, 255, 255);
    return IM_COL32(255, 194, 72, 255);
}

struct Destination {
    std::string block, pin;
};

std::optional<Destination> diagram(Json& blocks, const Json& wires) {
    std::optional<Destination> destination;
    if (blocks.empty()) {
        ui::TextWrapped("Choose a start event from the library to begin.");
        return {};
    }
    const auto em = ui::GetFontSize();
    const auto area = ui::GetContentRegionAvail();
    const float width = std::max(1.f, area.x);
    const float height = std::max(8 * em, area.y);
    const auto top = ui::GetCursorScreenPos();
    struct Card {
        ImVec2 point;
        std::string title;
        std::string id;
        const Json* spec;
        float height;
    };
    std::vector<Card> cards;
    std::map<std::string, size_t> by_id;
    constexpr float card_width = 206;
    ImVec2 extent{1, 1};
    for (const auto& block : blocks) {
        const auto& spec = definition(lab.catalog, field(block, "type"));
        const auto* hint = guide(spec);
        const ImVec2 p{block.value("x", 0.f), block.value("y", 0.f)};
        const auto rows = std::max(spec.at("inputs").size(), spec.at("outputs").size());
        const float h = 39.f + 22.f * float(rows);
        const auto key = field(block, "id");
        by_id.emplace(key, cards.size());
        cards.push_back({p, !advanced && hint ? hint->label : field(spec, "name"), key, &spec, h});
        extent.x = std::max(extent.x, p.x + card_width + 15);
        extent.y = std::max(extent.y, p.y + h + 15);
    }
    const float scale = em / 18.f;
    if (fit_graph) {
        zoom = std::clamp(std::min(width / extent.x, height / extent.y) / scale, .36f, 1.35f);
        pan = {(width - extent.x * scale * zoom) * .5f, (height - extent.y * scale * zoom) * .5f};
        fit_graph = false;
    }
    const float z = zoom * scale;
    auto& io = ui::GetIO();
    const bool over = ui::IsWindowHovered() && ui::IsMouseHoveringRect(top, {top.x + width, top.y + height});
    if (over && io.MouseWheel != 0) {
        zoom = std::clamp(zoom * std::pow(1.15f, io.MouseWheel), .36f, 2.2f);
        const float ratio = zoom * scale / z;
        pan.x += (io.MousePos.x - top.x - pan.x) * (1 - ratio);
        pan.y += (io.MousePos.y - top.y - pan.y) * (1 - ratio);
    }
    if (over && (ui::IsMouseDragging(2) || ui::IsMouseDragging(1))) {
        pan.x += io.MouseDelta.x;
        pan.y += io.MouseDelta.y;
    }
    if (node >= cards.size())
        node = 0;
    const auto center = [&](const Card& card) {
        pan = {width * .5f - (card.point.x + card_width * .5f) * z,
               height * .5f - (card.point.y + card.height * .5f) * z};
    };
    if (focus_problem)
        center(cards[node]);
    const auto screen = [&](const Card& card, float x, float y) {
        return ImVec2{top.x + pan.x + (card.point.x + x) * z, top.y + pan.y + (card.point.y + y) * z};
    };
    const auto port_position = [&](const Card& card, bool out, const std::string& name) {
        int i = 0;
        for (const auto& [key, value] : card.spec->at(out ? "outputs" : "inputs").items()) {
            if (key == name)
                break;
            ++i;
        }
        return screen(card, out ? card_width : 0.f, 45.f + 22.f * i);
    };
    auto* draw = ui::GetWindowDrawList();
    const auto limit = ImVec2{top.x + width, top.y + height};
    draw->PushClipRect(top, limit, true);
    draw->AddRectFilled(top, limit, IM_COL32(6, 24, 35, 255));
    const float step = std::max(13.f, 28.f * z);
    for (float x = top.x + std::fmod(pan.x, step); x < limit.x; x += step)
        for (float y = top.y + std::fmod(pan.y, step); y < limit.y; y += step)
            draw->AddCircleFilled({x, y}, 1.f, IM_COL32(40, 77, 92, 220), 4);
    for (const auto& wire : wires) {
        const auto a = by_id.find(field(wire, "from")), b = by_id.find(field(wire, "to"));
        if (a == by_id.end() || b == by_id.end())
            continue;
        const auto& start = cards[a->second];
        const auto port = field(wire, "out");
        const auto from = port_position(start, true, port);
        const auto to = port_position(cards[b->second], false, field(wire, "in"));
        const float bend = std::max(18.f * z, std::abs(to.x - from.x) * .45f);
        const auto colour = wire_colour(field(start.spec->at("outputs"), port.c_str()));
        draw->AddBezierCubic(from, {from.x + bend, from.y}, {to.x - bend, to.y}, to, colour,
                             node == a->second || node == b->second ? 3.f : 1.6f);
    }
    const auto cursor = ui::GetCursorPos();
    for (size_t i = 0; i < cards.size(); ++i) {
        const auto& c = cards[i];
        const auto p = screen(c, 0, 0), q = screen(c, card_width, c.height);
        ui::SetCursorScreenPos(p);
        ui::PushID(c.id.c_str());
        if (focus_problem && i == node) {
            ui::SetKeyboardFocusHere();
            focus_problem = false;
        }
        ui::PushStyleColor(ImGuiCol_Button, ImVec4{0, 0, 0, 0});
        ui::Button("##node", {card_width * z, c.height * z});
        ui::PopStyleColor();
        if (ui::IsItemActivated() || (ui::IsItemFocused() && ui::GetIO().NavVisible))
            node = i;
        if (ui::IsItemFocused() && io.NavVisible && !ui::IsMouseDown(0) &&
            (p.x < top.x || p.y < top.y || q.x > limit.x || q.y > limit.y))
            center(c);
        if (ui::IsItemActive() && ui::IsMouseDragging(0) && !ui::IsKeyDown(ImGuiKey_GamepadFaceDown)) {
            auto& pos = blocks[i];
            pos["x"] = std::clamp(int(std::lround(c.point.x + io.MouseDelta.x / z)), 0, 10000);
            pos["y"] = std::clamp(int(std::lround(c.point.y + io.MouseDelta.y / z)), 0, 10000);
            drag_changed = true;
        }
        if (ui::IsItemDeactivated() && drag_changed) {
            edited();
            drag_changed = false;
        }
        const bool selected = i == node;
        const auto kind = field(*c.spec, "kind");
        const bool branch = c.spec->at("inputs").contains("condition") || kind == "condition";
        const ImU32 accent = kind == "event"                       ? IM_COL32(255, 170, 183, 255)
                             : branch                              ? IM_COL32(250, 173, 255, 255)
                             : c.spec->at("inputs").contains("in") ? ui::GetColorU32(sea)
                                                                   : IM_COL32(136, 207, 255, 255);
        if (ui::IsItemHovered())
            ui::SetTooltip("%s", c.title.c_str());
        ui::PopID();
        if (q.x < top.x || p.x > limit.x || q.y < top.y || p.y > limit.y)
            continue;
        draw->AddRectFilled(p, q, IM_COL32(12, 46, 62, 255), 7);
        const ImU32 header = kind == "event"                       ? IM_COL32(89, 47, 68, 255)
                             : branch                              ? IM_COL32(71, 52, 99, 255)
                             : c.spec->at("inputs").contains("in") ? IM_COL32(9, 84, 77, 255)
                                                                   : IM_COL32(22, 66, 97, 255);
        draw->AddRectFilled(p, screen(c, card_width, 30), header, 7);
        draw->AddRect(p, q, selected ? ui::GetColorU32(gold) : IM_COL32(60, 113, 130, 255), 7, 0, selected ? 3 : 1);
        draw->AddRectFilled(p, screen(c, 4, 30), accent);
        draw->PushClipRect(p, q, true);
        draw->AddText(ui::GetFont(), std::max(14.f, 17 * z), screen(c, 9, 6), accent, c.title.c_str());
        draw->PopClipRect();
        for (bool out : {false, true}) {
            for (const auto& [name, kind] : c.spec->at(out ? "outputs" : "inputs").items()) {
                auto pt = port_position(c, out, name);
                const auto colour = wire_colour(kind.get<std::string>());
                const auto* label = advanced ? name.c_str() : socket_label(name);
                const float px = std::max(12.f, 14 * z);
                const float length = ui::GetFont()->CalcTextSizeA(px, 1000, 0, label).x;
                const bool hot = over && ui::IsItemHovered() && std::abs(io.MousePos.y - pt.y) <= 10.f * z &&
                                 std::abs(io.MousePos.x - pt.x) < 68.f * z;
                if (hot) {
                    ui::SetTooltip("%s: %s", out ? "Start here" : "Connect here", label);
                    if (ui::IsMouseClicked(0)) {
                        if (out) {
                            start_wire(c.id, name);
                        } else if (!source.empty()) {
                            destination = Destination{c.id, name};
                        }
                    }
                }
                const bool armed = out && c.id == source && output == name;
                if (armed || hot)
                    draw->AddCircle(pt, std::max(6.f, 9 * z), ui::GetColorU32(gold), 16, 2);
                draw->AddCircleFilled(pt, std::max(3.f, 5 * z), colour);
                draw->PushClipRect({p.x + (out ? 104 : 0) * z, p.y}, {p.x + (out ? 206 : 102) * z, q.y}, true);
                draw->AddText(ui::GetFont(), px, {pt.x + (out ? -9 * z - length : 9 * z), pt.y - px * .5f}, colour,
                              label);
                draw->PopClipRect();
            }
        }
    }
    draw->PopClipRect();
    ui::SetCursorPos(cursor);
    ui::Dummy({width, height});
    return destination;
}
