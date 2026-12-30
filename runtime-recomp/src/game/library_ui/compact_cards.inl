// Only the grid's presentation changes. Listing data, navigation and install
// actions use the existing Library owners.
bool g_compact_card_capture = false;
std::string StoreGridTitle(const std::string& title, float width) {
    const auto type = PaddockReading(18.F, true, 1.25F);
    const auto lines = PaddockWrap(type, title, width);
    if (lines.size() <= 2)
        return title;
    std::string shown(lines[0].begin, lines[0].end);
    shown += '\n';
    shown +=
        PaddockEllipsize(type, std::string_view(lines[1].begin, title.data() + title.size() - lines[1].begin), width);
    return shown;
}

void StoreGridMetadata(const std::string& text, float width) {
    const auto type = PaddockReading(12.5F, false, 1.45F);
    const auto shown = PaddockEllipsize(type, text, width);
    PaddockText(type, PaddockRgb(0xBDCFD9), shown, width);
    if (shown != text && ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", text.c_str());
}

void StoreGridCard(const StoreJson& row, float width, float title_height) {
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0.F, 0.F});
    {
        StorePanel card(width);
        const auto inner = card.inner();
        StoreCardCover(row, inner, std::clamp(inner * .50F, 92.F, 145.F), true);
        const auto title = StoreText(row, "title", 200), shown = StoreGridTitle(title, inner);
        const auto at = ImGui::GetCursorScreenPos();
        const auto press = PaddockBeginPress("##title", {inner, title_height});
        PaddockTextStyle style;
        style.colour = PaddockCol(press.hover > .1F ? 0xFFCD67 : 0xFFF6DA);
        PaddockTextAt(ImGui::GetWindowDrawList(), PaddockReading(18.F, true, 1.25F), at, inner, shown, style);
        PaddockEndPress(press, 4.F);
        if (shown != title && (ImGui::IsItemHovered() || ImGui::IsItemFocused()))
            ImGui::SetTooltip("%s", title.c_str());
        if (press.pressed)
            StoreOpenMod(row, true);
        PaddockGap(3.F);
        StoreGridMetadata(StoreText(row, "author", 100) + "  ·  " + StoreText(row, "version", 80), inner);
        StoreGridMetadata(StoreRating(row) + "  ·  " +
                              dkr::localisation::format(
                                  "library.counts", {{"downloads", dkr::store::community::count(row, "downloadCount")},
                                                     {"comments", dkr::store::community::count(row, "commentCount")}}),
                          inner);
        PaddockGap(8.F);
        const float gap = 8.F;
        const bool side = inner >= 218.F;
        const float half = side ? std::floor((inner - gap) * .5F) : inner;
        const auto footer = ImGui::GetCursorScreenPos();
        StoreDownloadButton(row, StoreCurrentRelease(row), half, true);
        const float after_install = ImGui::GetCursorScreenPos().y;
        if (side)
            ImGui::SetCursorScreenPos({footer.x + half + gap, footer.y});
        else
            PaddockGap(gap);
        if (StoreButton("Details##listing", half))
            StoreOpenMod(row, true);
        const auto bottom = std::max(after_install, ImGui::GetCursorScreenPos().y);
        ImGui::SetCursorScreenPos(footer);
        ImGui::Dummy({inner, bottom - footer.y});
    }
    ImGui::PopStyleVar();
}
