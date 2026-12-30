// Shared by My mods and Controls. Keep the same type, colours, focus feedback
// and wrapping; Controls simply omits the library item-count badges.
int LauncherCategoryTabs(const char* id, std::span<const char* const> labels, std::span<const std::string> counts,
                         int current, float available) {
    const PaddockType type = PaddockSign(available < 1100.F ? 17.F : 19.F, 1.4F);
    const PaddockType badge = PaddockReading(12.F, true, 1.5F);
    const bool show_counts = counts.size() == labels.size();
    const float height = PaddockTabHeight(type), limit = std::max(1.F, available - 8.F);
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    std::vector<ImVec2> positions;
    std::vector<float> widths;
    float x = 4.F, y = 0.F, total = 0;
    for (std::size_t i = 0; i < labels.size(); ++i) {
        const float count = show_counts ? 9.F + std::max(23.F, PaddockMeasure(badge, counts[i]) + 12.F) : 0;
        const float width =
            std::min(limit, std::ceil(28.F + PaddockMeasure(type, dkr::localisation::source(labels[i])) + count));
        if (x > 4.F && x + width + 4.F > available) {
            x = 4.F;
            y += height + 8.F;
        }
        positions.push_back({origin.x + x, origin.y + y});
        widths.push_back(width);
        x += width + 8.F;
        total = std::max(total, x - 4.F);
    }
    if (labels.empty())
        return current;
    auto* draw = ImGui::GetWindowDrawList();
    // Share each row independently so translated labels can still wrap.
    for (std::size_t first = 0; first < positions.size();) {
        auto end = first + 1;
        while (end < positions.size() && positions[end].y == positions[first].y)
            ++end;
        const float right = positions[end - 1].x + widths[end - 1];
        const float extra = std::max(0.F, origin.x + available - 4.F - right) / float(end - first);
        for (auto i = first; i < end; ++i) {
            positions[i].x += extra * float(i - first);
            widths[i] += extra;
        }
        first = end;
    }
    int selected = current;
    ImGui::PushID(id);
    for (std::size_t i = 0; i < labels.size(); ++i) {
        ImGui::SetCursorScreenPos(positions[i]);
        ImGui::PushID(int(i));
        const auto press = PaddockBeginPress(labels[i], {widths[i], height});
        if (press.pressed)
            selected = int(i);
        const float on = PaddockEase(PaddockTween(PaddockKey("category", press.id), current == int(i), .15F, .15F));
        PaddockTabPanel(draw, press, on);
        const auto ink = PaddockApply(PaddockMix(PaddockRgb(0xFFF2C8), PaddockRgb(0xFFF5D5), on));
        const float count = show_counts ? std::max(23.F, PaddockMeasure(badge, counts[i]) + 12.F) : 0;
        const auto label = PaddockEllipsize(type, dkr::localisation::source(labels[i]),
                                            std::max(1.F, widths[i] - 28.F - (show_counts ? count + 9.F : 0)));
        const float top = std::round(press.min.y + (height - type.line) * .5F);
        draw->PushClipRect(press.min, press.max, true);
        const float label_x = show_counts ? press.min.x + 14.F
                                          : std::floor((press.min.x + press.max.x - PaddockMeasure(type, label)) * .5F);
        PaddockDrawRun(draw, type, {label_x, top + 2.F}, PaddockCol(0x031623), label.data(),
                       label.data() + label.size());
        PaddockDrawRun(draw, type, {label_x, top}, ink, label.data(), label.data() + label.size());
        if (show_counts) {
            const float bx = press.max.x - 14.F - count, by = press.min.y + (height - badge.line) * .5F;
            PaddockFill(draw, {bx, by}, {bx + count, by + badge.line}, PaddockRound(5.F), PaddockCol(0xFFFFFF, 13U));
            PaddockDrawRun(draw, badge, {bx + (count - PaddockMeasure(badge, counts[i])) * .5F, by}, ink,
                           counts[i].data(), counts[i].data() + counts[i].size());
        }
        draw->PopClipRect();
        PaddockEndPress(press, 8.F);
        ImGui::PopID();
    }
    ImGui::PopID();
    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy({std::max(available, total), y + height + 4.F});
    return selected;
}
