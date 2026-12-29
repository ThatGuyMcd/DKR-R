void DrawLibraryBrowseToolbar(float width, const std::vector<std::string>& categories) {
    const auto at = ImGui::GetCursorScreenPos();
    const bool single = width >= 690.F;
    const bool pair = width >= 436.F;
    const float category = single ? std::clamp(width * .28F, 218.F, 310.F) : pair ? (width - 12.F) * .5F : width;
    const float sort = single ? std::clamp(width * .20F, 178.F, 260.F) : category;
    const float filters = width >= 828.F ? 110.F : 0.F;
    const float search = single ? width - category - sort - 24.F - filters : width;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0.F, 0.F});
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
                        {ImGui::GetStyle().FramePadding.x, std::max(0.F, (44.F - ImGui::GetFontSize()) * .5F)});
    ImGui::BeginGroup();
    StoreField("search", "Search mods, creators or tags", search, 160, false, false, true);
    ImGui::EndGroup();
    const float after_search = ImGui::GetItemRectMax().y;
    const float y = single ? at.y : after_search + 8.F;
    ImGui::SetCursorScreenPos({at.x + (single ? search + 12.F : 0.F), y});
    ImGui::BeginGroup();
    PaddockSelect("Category", "", &g_mod_store.category, categories, category);
    ImGui::EndGroup();
    const float after_category = ImGui::GetItemRectMax().y;
    ImGui::SetCursorScreenPos({at.x + width - sort - filters, pair ? y : after_category + 8.F});
    ImGui::BeginGroup();
    PaddockSelect("Sort by", "", &g_mod_store.sort,
                  LocalisedUi::enum_items({"Featured", "Name", "Top rated", "Recently updated"}), sort);
    if (filters > 0.F) {
        ImGui::SetCursorScreenPos({at.x + width - filters + 12.F, y});
        if (PaddockButton(g_mod_store.featured_only ? "Filters (1)##browse" : "Filters##browse",
                          PaddockButtonKind::Settings, filters - 12.F, 44.F))
            ImGui::OpenPopup("##browse-filters");
        if (dkr::runtime::ui::begin_dialog_popup("##browse-filters")) {
            PaddockCheckbox("##featured-only", "Featured only", &g_mod_store.featured_only, 210.F);
            PaddockGap(8.F);
            if (PaddockButton("Clear filters", PaddockButtonKind::Plain, 210.F)) {
                g_mod_store.fields["search"].clear();
                g_mod_store.category = g_mod_store.sort = 0;
                g_mod_store.featured_only = false;
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
    }
    ImGui::EndGroup();
    const float bottom = std::max({after_search, after_category, ImGui::GetItemRectMax().y});
    ImGui::SetCursorScreenPos(at);
    ImGui::Dummy({width, bottom - at.y});
    ImGui::PopStyleVar(2);
}
