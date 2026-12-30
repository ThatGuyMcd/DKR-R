// Keep account text beside the heading when space permits.
void DrawSharedPageHeader(float width, const char* title, const std::string& subtitle, float action_width,
                          const std::function<void()>& actions) {
    const auto at = ImGui::GetCursorScreenPos();
    const bool side = width >= action_width + 340.F;
    ImGui::BeginGroup();
    DrawPageHeading(title);
    const float remaining = width - action_width - ImGui::GetItemRectSize().x - 40.F;
    if (!subtitle.empty() && side && remaining >= 100.F) {
        const auto type = PaddockReading(14.F, false, 1.55F);
        const auto text = dkr::localisation::source(subtitle);
        const auto shown = PaddockEllipsize(type, text, remaining);
        ImGui::SetCursorScreenPos({at.x + ImGui::GetItemRectSize().x + 16.F, at.y + 19.F});
        PaddockText(type, PaddockRgb(0xABC0CC), shown, remaining);
        if (shown != text && ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", text.data());
    } else if (!subtitle.empty()) {
        PaddockGap(9.F);
        PaddockText(PaddockReading(14.F, false, 1.55F), PaddockRgb(0xABC0CC), dkr::localisation::source(subtitle),
                    side ? width - action_width - 24.F : width);
    }
    ImGui::EndGroup();
    const float title_height = ImGui::GetItemRectSize().y;
    ImGui::SetCursorScreenPos({side ? at.x + width - action_width : at.x, side ? at.y : at.y + title_height + 12.F});
    ImGui::BeginGroup();
    actions();
    ImGui::EndGroup();
    const float action_height = ImGui::GetItemRectSize().y;
    const float height = side ? std::max(title_height, action_height) : title_height + 12.F + action_height;
    FinishPageHeader(at, at.y + height);
}
