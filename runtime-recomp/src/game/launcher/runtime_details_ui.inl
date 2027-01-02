// Included by runtime_ui.cpp inside its UI namespace, after
// runtime_saves_ui.inl. Presentation only: texture packs, CRT overlays, links
// and support tools go through the same helpers as before.
//
// TEXTURES and ABOUT DKR-R in the look of tools/launcher-html
// (pages/textures.js, pages/about.js, styles/launcher-details.css): the
// launcher's own sections and cards, set in the reading face.

// .launcher-detail-page p: 16 / 1.5, 13 px under each paragraph.
template <class T> void DetailText(T&& raw, float width, unsigned colour = kSetText, float after = 13.0F) {
    const auto text = LocalisedUi::copy(std::forward<T>(raw));
    if (text.empty())
        return;
    PaddockText(PaddockReading(16.0F, false, 1.5F), PaddockRgb(colour), text, width);
    PaddockGap(after);
}

// A 600 18 px heading (h2 / h3 on the detail pages).
template <class T> void DetailHeading(T&& raw, float width, unsigned colour = kSetText, float after = 13.0F) {
    const auto text = LocalisedUi::copy(std::forward<T>(raw));
    PaddockText(PaddockReading(18.0F, true, 1.4F), PaddockRgb(colour), text, width);
    PaddockGap(after);
}

// A launcher race button (.race-button) on a detail page; blue unless told.
bool DetailRaceButton(const char* label, float width, unsigned fill = 0x0A6EA1, bool disabled = false) {
    RaceButtonLook look;
    look.fill = fill;
    look.hover_in = 0.12F;
    OlDisabled scope(disabled, 0.6F);
    return PaddockRaceButton(label, {width, 44.0F}, look) && !disabled;
}

// Two race buttons side by side, or stacked on a narrow panel
// (.launcher-detail-actions).
template <typename Left, typename Right> void DetailActionPair(float width, bool stacked, Left&& left, Right&& right) {
    const float half = stacked ? width : std::floor((width - 12.0F) * 0.5F);
    left(half);
    if (stacked)
        PaddockGap(12.0F);
    else
        ImGui::SameLine(0.0F, 12.0F);
    right(stacked ? width : width - half - 12.0F);
}

// A detail card (.card): 18 x 20 px of padding inside a 2 px border.
template <typename Content> float DetailCard(float width, ImVec2 padding, Content&& content, float min_height = 0.0F) {
    PaddockBox box(width, {padding.x + 2.0F, padding.y + 2.0F}, min_height);
    content(box.Inner());
    return box.End([](ImDrawList* draw, ImVec2 a, ImVec2 b) {
        PaddockPanel(draw, a, b, {PaddockRound(18.0F), PaddockRgb(0x0B2E40, 245U), PaddockRgb(kSetBorder), 2.0F});
    });
}

// A wide section sign over a heavy hairline (.texture-disclosure).
bool DetailSectionSign(const char* label, bool& open, float width) {
    PaddockGap(22.0F);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    if (PaddockSectionTab(label, open, width, false, true))
        open = !open;
    const float bottom = at.y + PaddockSectionTabHeight() + 16.0F;
    ImGui::GetWindowDrawList()->AddRectFilled({at.x, bottom}, {at.x + width, bottom + 2.0F}, PaddockCol(0x24495B));
    ImGui::SetCursorScreenPos(at);
    ImGui::Dummy({width, bottom + 2.0F - at.y});
    PaddockGap(16.0F);
    return open;
}

// ------------------------------------------------------------ textures

bool g_texture_filters_open = false;

void DrawTexturePackToolbar(float width) {
    static const std::vector<std::string> kState{"All", "On", "Off"};
    static const std::vector<std::string> kSort{"Name A-Z",     "Name Z-A",     "Largest first", "Smallest first",
                                                "Newest first", "Oldest first", "Type",          "Priority"};
    DrawInstalledToolbar(
        width,
        [](float available) {
            if (PaddockSearch("##texture-search", g_texture_pack_search, sizeof(g_texture_pack_search),
                              "Search texture packs...", available) == PaddockFieldResult::GamepadActivated)
                RequestTextEntryKeyboard(TextEntryTarget::TexturePackSearch);
        },
        g_texture_pack_state_filter, kState, g_texture_pack_sort, kSort);
    const int count = int(g_texture_pack_compatibility_filter != 0) + int(g_texture_pack_type_filter != 0) +
                      int(g_texture_pack_visibility_filter != 0);
    std::vector<InstalledResultAction> actions;
    actions.push_back({count ? "Filters (" + std::to_string(count) + ")##textures" : "Filters##textures",
                       g_texture_filters_open ? PaddockButtonKind::SettingsSelected : PaddockButtonKind::Settings,
                       [] { g_texture_filters_open = !g_texture_filters_open; }});
    constexpr int default_sort = static_cast<int>(dkr::runtime::texture_browser::SortMode::Priority);
    if (count || g_texture_pack_state_filter || g_texture_pack_sort != default_sort || g_texture_pack_search[0])
        actions.push_back({"Clear filters##textures", PaddockButtonKind::Link, [] {
                               g_texture_pack_search[0] = '\0';
                               g_texture_pack_state_filter = 0;
                               g_texture_pack_sort = default_sort;
                               g_texture_pack_compatibility_filter = g_texture_pack_type_filter = 0;
                               g_texture_pack_visibility_filter = 0;
                           }});
    DrawInstalledResults(
        width,
        dkr::localisation::source("Enable multiple packs. Lower priority numbers win when textures overlap.").data(),
        actions);
}

void DrawTexturePackLibrary(float width) {
    using namespace dkr::runtime;
    using namespace dkr::runtime::texture_browser;
    texture_packs::request_background_refresh();

    if (g_texture_filters_open) {
        struct Filter {
            const char* id;
            const char* label;
            int* value;
            std::vector<SettingsChoice> items;
        };
        const std::array<Filter, 3> kFilters{{
            {"compatibility",
             "Compatibility",
             &g_texture_pack_compatibility_filter,
             {"All", "Compatible", "Incompatible"}},
            {"type",
             "Type",
             &g_texture_pack_type_filter,
             {"All", "Native RT64", "Rice / RT64 Bridge", "Legacy Rice", "Legacy Jabo"}},
            {"visibility",
             "Visibility",
             &g_texture_pack_visibility_filter,
             {"Visible", "All", "Hidden", "Track packs"}},
        }};
        const int per_row = width >= 700.0F ? 3 : width >= 460.0F ? 2 : 1;
        const float column =
            std::floor((width - 12.0F * static_cast<float>(per_row - 1)) / static_cast<float>(per_row));
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const PaddockType label_type = PaddockReading(14.0F, false, 1.5F);
        float row_top = at.y;
        for (std::size_t index = 0; index < kFilters.size(); ++index) {
            const int slot = static_cast<int>(index) % per_row;
            if (slot == 0 && index > 0U)
                row_top += label_type.line + 7.0F + 52.0F + 12.0F;
            ImGui::SetCursorScreenPos({at.x + (column + 12.0F) * static_cast<float>(slot), row_top});
            ImGui::BeginGroup();
            PaddockText(label_type, PaddockRgb(kSetMuted), kFilters[index].label, column);
            PaddockGap(7.0F);
            SettingsDropdown(kFilters[index].id, {}, kFilters[index].value, kFilters[index].items, column);
            ImGui::EndGroup();
        }
        ImGui::SetCursorScreenPos({at.x, row_top + label_type.line + 7.0F + 52.0F});
        ImGui::Dummy({width, 0.0F});
    }

    Filters filters{};
    filters.query = g_texture_pack_search;
    filters.state = static_cast<StateFilter>(std::clamp(g_texture_pack_state_filter, 0, 2));
    filters.compatibility = static_cast<CompatibilityFilter>(std::clamp(g_texture_pack_compatibility_filter, 0, 2));
    filters.visibility = static_cast<VisibilityFilter>(std::clamp(g_texture_pack_visibility_filter, 0, 3));
    switch (std::clamp(g_texture_pack_type_filter, 0, 4)) {
    case 1:
        filters.format = texture_packs::Format::NativeRt64;
        break;
    case 2:
        filters.format = texture_packs::Format::RiceRt64;
        break;
    case 3:
        filters.format = texture_packs::Format::LegacyRice;
        break;
    case 4:
        filters.format = texture_packs::Format::LegacyJabo;
        break;
    default:
        filters.format = texture_packs::Format::Unknown;
        break;
    }
    // The library and its filtered view change only with the library or a
    // filter, not every frame.
    struct LibraryCache {
        std::uint64_t generation = 0U, names_generation = 0U;
        std::string query;
        std::array<int, 5> filters{-1, -1, -1, -1, -1};
        std::vector<texture_packs::PackInfo> all;
        std::vector<texture_packs::PackInfo> shown;
    };
    static LibraryCache cache;
    const std::uint64_t generation = texture_packs::generation();
    const std::array<int, 5> current{
        std::clamp(g_texture_pack_sort, 0, 7), std::clamp(g_texture_pack_state_filter, 0, 2),
        std::clamp(g_texture_pack_compatibility_filter, 0, 2), std::clamp(g_texture_pack_type_filter, 0, 4),
        std::clamp(g_texture_pack_visibility_filter, 0, 3)};
    const auto names_generation = dkr::store::library_names_generation();
    if (cache.generation != generation || cache.names_generation != names_generation) {
        cache.names_generation = names_generation;
        cache.all = texture_packs::snapshot(true);
        cache.generation = generation;
        cache.filters[0] = -1;
    }
    if (cache.filters != current || cache.query != g_texture_pack_search) {
        if (cache.filters[0] >= 0)
            ImGui::SetScrollY(0.F);
        cache.shown = select(cache.all, filters, static_cast<SortMode>(current[0]));
        cache.filters = current;
        cache.query = g_texture_pack_search;
    }

    PaddockGap(16.0F);
    const std::string count =
        std::to_string(cache.shown.size()) + (cache.shown.size() == 1U ? " PACK SHOWN" : " PACKS SHOWN");
    PaddockText(PaddockReading(13.0F, true, 1.5F), PaddockRgb(kSetMuted), count, width);
    PaddockGap(16.0F);
    const bool busy = TexturePackImportRunning() || DialogJobRunning() || dkr::store::installations().view()->busy;
    DetailActionPair(
        width, width <= 520.0F,
        [&](float cell) {
            if (DetailRaceButton("IMPORT TEXTURE PACK", cell, 0x0A6EA1, busy))
                ImportTexturePackWithDialog();
        },
        [&](float cell) {
            if (DetailRaceButton("REFRESH PACKS", cell, 0x0A6EA1, busy))
                texture_packs::request_refresh();
        });
    PaddockGap(16.0F);

    if (cache.shown.empty()) {
        DetailText(cache.all.empty() ? "No texture packs have been imported yet."
                                     : "No texture packs match the current search and filters.",
                   width, kSetMuted);
    } else {
        // The library (.texture-library): cards of at least 260 px, 14 apart;
        // a row's cards share the tallest one's height.
        const int columns = std::max(1, static_cast<int>((width + 14.0F) / (260.0F + 14.0F)));
        const float column =
            std::floor((width - 14.0F * static_cast<float>(columns - 1)) / static_cast<float>(columns));
        const PaddockType name_type = PaddockReading(16.0F, true, 1.5F);
        const PaddockType detail_type = PaddockReading(16.0F, false, 1.5F);
        const bool priority_stacked =
            column - 32.0F < PaddockRaceButtonWidth("HIGHER", 16.0F) + PaddockRaceButtonWidth("LOWER", 16.0F) + 8.0F;
        const float priority_actions_height = priority_stacked ? 96.0F : 44.0F;
        const ImVec2 at = ImGui::GetCursorScreenPos();
        float row_top = at.y;
        for (std::size_t first = 0; first < cache.shown.size(); first += static_cast<std::size_t>(columns)) {
            const std::size_t last = std::min(cache.shown.size(), first + static_cast<std::size_t>(columns));
            float name_height = 44.0F;
            float type_height = detail_type.line;
            for (std::size_t index = first; index < last; ++index) {
                name_height = std::max(name_height,
                                       PaddockTextHeight(name_type, cache.shown[index].name, column - 32.0F - 36.0F));
                type_height = std::max(
                    type_height, PaddockTextHeight(detail_type, texture_packs::format_name(cache.shown[index].format),
                                                   column - 32.0F));
            }
            const float card_height = 16.0F + name_height + 8.0F + type_height + 10.0F + detail_type.line + 8.0F +
                                      priority_actions_height + 12.0F + 44.0F + 16.0F;
            for (std::size_t index = first; index < last; ++index) {
                const auto& pack = cache.shown[index];
                ImGui::PushID(pack.id.c_str());
                const ImVec2 card{at.x + (column + 14.0F) * static_cast<float>(index - first), row_top};
                ImDrawList* draw = ImGui::GetWindowDrawList();
                PaddockPanel(draw, card, {card.x + column, card.y + card_height},
                             {PaddockRound(18.0F), PaddockRgb(0x0B2E40, 245U), PaddockRgb(kSetBorder), 2.0F});
                ImGui::SetCursorScreenPos({card.x + 16.0F, card.y + 16.0F});
                bool enabled = pack.enabled;
                if (SettingsCheck("##enabled", pack.name, &enabled, column - 32.0F, {},
                                  busy || pack.hidden || !pack.compatible)) {
                    RequestTexturePackToggle(pack);
                }
                ImGui::SetCursorScreenPos({card.x + 16.0F, card.y + 16.0F + name_height + 8.0F});
                const std::string type = texture_packs::format_name(pack.format);
                PaddockText(detail_type, PaddockRgb(pack.compatible ? 0x1AC2A3U : kSetWarm), type, column - 32.0F);
                if (!pack.compatible && ImGui::IsItemHovered())
                    ImGui::SetTooltip("This pack can't be enabled. Open Manage for details.");
                const float priority_y = card.y + 16.0F + name_height + 8.0F + type_height + 10.0F;
                ImGui::SetCursorScreenPos({card.x + 16.0F, priority_y});
                PaddockText(detail_type, PaddockRgb(pack.priority == 1U ? kSetWarm : kSetText),
                            "Priority " + std::to_string(pack.priority), column - 32.0F);
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("Lower numbers win. Sorting and filtering don't change priority.");
                }
                const ImVec2 actions{card.x + 16.0F, priority_y + detail_type.line + 8.0F};
                const float action_width =
                    priority_stacked ? column - 32.0F : std::floor((column - 32.0F - 8.0F) * 0.5F);
                RaceButtonLook priority_look;
                priority_look.font_px = 16.0F;
                const auto priority_button = [&](const char* label, ImVec2 position, bool disabled) {
                    ImGui::SetCursorScreenPos(position);
                    OlDisabled scope(disabled, 0.6F);
                    return PaddockRaceButton(label, {action_width, 44.0F}, priority_look) && !disabled;
                };
                if (priority_button("HIGHER", actions, busy || pack.priority <= 1U)) {
                    texture_packs::set_priority(pack.id, pack.priority - 1U, g_texture_pack_status);
                }
                const ImVec2 lower_at = priority_stacked ? ImVec2{actions.x, actions.y + 52.0F}
                                                         : ImVec2{actions.x + action_width + 8.0F, actions.y};
                if (priority_button("LOWER", lower_at,
                                    busy || pack.priority == 0U || pack.priority >= cache.all.size())) {
                    texture_packs::set_priority(pack.id, pack.priority + 1U, g_texture_pack_status);
                }
                ImGui::SetCursorScreenPos({card.x + 16.0F, card.y + card_height - 16.0F - 44.0F});
                if (DetailRaceButton("MANAGE...", column - 32.0F, 0x0A6EA1, busy)) {
                    g_texture_pack_manage_id = pack.id;
                    g_texture_pack_manage_request = true;
                }
                ImGui::PopID();
            }
            row_top += card_height + 14.0F;
        }
        ImGui::SetCursorScreenPos({at.x, row_top - 14.0F});
        ImGui::Dummy({width, 0.0F});
    }
    if (!g_texture_pack_status.empty()) {
        PaddockGap(16.0F);
        DrawFriendlyStatus(g_texture_pack_status, width, dkr::runtime::copy::Area::Textures);
    }
    const std::string texture_status = texture_packs::status();
    if (!texture_status.empty()) {
        PaddockGap(g_texture_pack_status.empty() ? 16.0F : 0.0F);
        if (texture_status != g_texture_pack_status)
            DrawFriendlyStatus(texture_status, width, dkr::runtime::copy::Area::Textures);
    }
}

void DrawCrtOverlaySection(float width) {
    bool crt = g_crt_enabled;
    if (SettingsCheck("##crt-enabled", "Enable CRT filter", &crt, width)) {
        g_crt_enabled = crt;
        SaveSettings();
    }
    PaddockGap(8.0F);
    DetailText("Applies to the game image, not the menus.", width, kSetMuted);
    if (g_crt_enabled) {
        const float field = std::min(width, 680.0F);
        if (!g_crt_filters.empty()) {
            std::vector<SettingsChoice> filters;
            for (const auto& filter : g_crt_filters)
                filters.push_back({filter.label, {}, false});
            if (SettingsDropdown("crt-filter", "Filter image", &g_crt_filter_index, filters, field))
                SaveSettings();
            PaddockGap(13.0F);
        }
        if (SettingsDropdown("crt-scaling", "Scaling", &g_crt_scale_mode,
                             {"Stretch to viewport", "Tile at native size"}, field)) {
            SaveSettings();
        }
        PaddockGap(13.0F);
        int density = static_cast<int>(std::round(std::clamp(g_crt_strength, 0.0F, 1.0F) * 100.0F));
        if (SettingsRange("##crt-density", "Filter strength", &density, 0, 100, field,
                          [](int value) { return SettingsRangeValue{std::to_string(value), "%"}; })) {
            g_crt_strength = static_cast<float>(density) / 100.0F;
            SaveSettings();
        }
        PaddockGap(13.0F);
    }
    if (DetailRaceButton("IMPORT CUSTOM CRT FILTER", width))
        ImportCrtFilterWithDialog();
    if (!g_crt_status.empty()) {
        PaddockGap(13.0F);
        DrawFriendlyStatus(g_crt_status, width, dkr::runtime::copy::Area::Textures);
    }
}

void DrawTexturesPage(float width, bool embedded = false) {
    const bool modern = dkr::runtime::enhancements::modern_presentation_enabled();
    ++g_settings_regular_labels;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0.0F, 0.0F});
    {
        if (!modern) {
            DetailText(std::string("Using texture packs in-game: ") +
                           dkr::localisation::source("Requires Modern graphics.").data(),
                       width, kSetMuted);
            PaddockGap(12.F);
        }
        DrawTexturePackLibrary(width);
    }
    ImGui::PopStyleVar();
    --g_settings_regular_labels;
    // The pack modals are shared with MODS / HACKS and keep its look.
    const PaddockFlatScope paddock;
    ++g_paddock_modal_windows;
    if (!embedded)
        DrawSharedTexturePackModal();
    --g_paddock_modal_windows;
}

// ------------------------------------------------------------ about

// A titled part of the page (.about-section-title): a hairline 20 px above.
void AboutSectionTitle(std::string_view text, float width) {
    PaddockGap(28.0F);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddRectFilled(at, {at.x + width, at.y + 1.0F}, PaddockCol(kSetBorder));
    PaddockGap(1.0F + 20.0F);
    DetailHeading(text, width, kSetText, 16.0F);
}

void DrawAboutPatchNotes() {
    constexpr const char* kPopup = "##patch-notes";
    if (g_patch_notes_requested) {
        ImGui::OpenPopup(kPopup);
        g_patch_notes_requested = false;
    }
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    const float width = std::min(900.0F, display.x - 32.0F);
    const float height = std::min(std::max(display.y * 0.85F, 360.0F), display.y - 32.0F);
    ImGui::SetNextWindowSize({width, height}, ImGuiCond_Always);
    ImGui::SetNextWindowPos({display.x * 0.5F, display.y * 0.5F}, ImGuiCond_Always, {0.5F, 0.5F});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {26.0F, 26.0F});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 16.0F);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 2.0F);
    ImGui::PushStyleColor(ImGuiCol_PopupBg, PaddockRgb(0x0B2E40));
    ImGui::PushStyleColor(ImGuiCol_Border, PaddockRgb(kSetBorder));
    const bool visible = ImGui::BeginPopupModal(kPopup, nullptr,
                                                ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                                    ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar |
                                                    ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(3);
    if (!visible)
        return;
    g_paddock_modal_frame = ImGui::GetFrameCount();
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0.0F, 0.0F});
    const float inner = width - 52.0F;
    PaddockText(PaddockSign(19.0F, 1.2F, 0.0F), PaddockRgb(kSetText), "RELEASE NOTES", inner);
    PaddockGap(13.0F);
    {
        const ImVec2 at = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddRectFilled(at, {at.x + inner, at.y + 1.0F}, PaddockCol(kSetWarm));
        PaddockGap(1.0F + 22.0F);
    }
    constexpr std::array<std::pair<const char*, const char*>, 7> kNotes{{
        {"QUICK START",
         "Skip opening logos and choose the start menu or character select. Portable mode keeps data beside DKR-R."},
        {"ONLINE",
         "Online play uses Rollback. Lobby mods can be downloaded from the host and kept for offline play. Online saves stay separate."},
        {"CUSTOM MODS",
         "Browse custom characters with L / R, use custom tracks, compare duplicate mods and prepare saved imports again. Some custom features need additional support."},
        {"GRAPHICS",
         "Enhanced water, reflections, waterfalls and lava, with separate lava lighting and quality controls. Widescreen track menus and custom-row backgrounds."},
        {"TEXTURES AND CONTROLS",
         "Mix texture packs using priorities. Switch controller backends without closing the game. Adjust bindings, steering and gyro."},
        {"SAVES AND SOUND",
         "Manage offline, online and modded saves separately. Back up, transfer and edit progress. Adjust sound levels and music for 3-4 player races."},
        {"LAUNCHER AND UPDATES",
         "Shorter settings help and clearer dialogs, with technical details available when needed. Check for updates from Play or About; downloads and installation stay optional."},
    }};
    const float footer = 24.0F + 44.0F;
    ImGui::BeginChild("##patch-body", {inner, std::max(ImGui::GetContentRegionAvail().y - footer, 80.0F)}, false,
                      ImGuiWindowFlags_NavFlattened);
    const float text_width = inner - ImGui::GetStyle().ScrollbarSize - 8.0F;
    DetailText("DKR-R " + std::string(DKR_RELEASE_VERSION), text_width, kSetMuted);
    for (std::size_t index = 0; index < kNotes.size(); ++index) {
        if (index > 0U)
            PaddockGap(11.0F);
        DetailHeading(kNotes[index].first, text_width, kSetWarm);
        DetailText(kNotes[index].second, text_width);
    }
    ImGui::EndChild();
    PaddockGap(24.0F);
    const float close_width = PaddockRaceButtonWidth("CLOSE PATCH NOTES");
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + inner - close_width);
    if (DetailRaceButton("CLOSE PATCH NOTES", close_width))
        ImGui::CloseCurrentPopup();
    ImGui::PopStyleVar();
    ImGui::EndPopup();
}

// Text-sized actions stay on one row. A narrow viewport scrolls horizontally
// rather than clipping labels or growing into several full-width rows.
void DrawSupportActionRow(float width) {
    enum class Action { Export, Logs, Dumps, Reports, Performance, StartupLogs };
    struct Button {
        const char* label;
        const char* hint;
        Action action;
    };
    constexpr Button buttons[]{
#if defined(__ANDROID__)
        {"PERFORMANCE", "Record a performance report", Action::Performance},
        {"STARTUP LOGS", "Export Android startup logs", Action::StartupLogs},
#endif
        {"EXPORT SUMMARY", "Save a support summary", Action::Export},
        {"LOGS", "Open the logs folder", Action::Logs},
        {"CRASH DUMPS", "Open the crash dumps folder", Action::Dumps},
        {"REPORTS", "Open saved support reports", Action::Reports},
    };
    constexpr float gap = 8.0F;
    constexpr float font = 17.0F;
    float total = -gap;
    for (const Button& button : buttons)
        total += PaddockRaceButtonWidth(button.label, font) + gap;
    const float height = 44.0F + (total > width ? ImGui::GetStyle().ScrollbarSize + 2.0F : 0.0F);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0.0F, 0.0F});
    ImGui::SetNextWindowContentSize({total, 44.0F});
    if (ImGui::BeginChild("##support-actions", {width, height}, false,
                          ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_NavFlattened |
                              ImGuiWindowFlags_NoBackground)) {
        RaceButtonLook look;
        look.font_px = font;
        look.hover_in = 0.12F;
        for (std::size_t index = 0; index < std::size(buttons); ++index) {
            const Button& button = buttons[index];
            if (index != 0U)
                ImGui::SameLine(0.0F, gap);
            const bool pressed =
                PaddockRaceButton(button.label, {PaddockRaceButtonWidth(button.label, font), 44.0F}, look);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", button.hint);
            if (!pressed)
                continue;
            switch (button.action) {
            case Action::Export: {
                std::filesystem::path output;
                std::string error;
                g_support_action_status = dkr::runtime::support::export_report(BuildSupportReport(), output, error)
                                              ? "Support report saved."
                                              : error;
                break;
            }
            case Action::Logs:
                dkr::runtime::support::open_directory(dkr::runtime::support::log_directory(), g_support_action_status);
                break;
            case Action::Dumps:
                dkr::runtime::support::open_directory(dkr::runtime::support::crash_dump_directory(),
                                                      g_support_action_status);
                break;
            case Action::Reports:
                dkr::runtime::support::open_directory(dkr::runtime::support::support_report_directory(),
                                                      g_support_action_status);
                break;
#if defined(__ANDROID__)
            case Action::Performance:
                dkr::runtime::android::performance_tools();
                break;
            case Action::StartupLogs:
                dkr::runtime::android::export_diagnostics();
                break;
#endif
            default:
                break;
            }
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
#if defined(__ANDROID__)
    PaddockGap(8.0F);
    DetailText("Review logs before sharing; they may contain paths and session details.", width, kSetMuted, 0.0F);
#endif
}

#include "../crash_reports/ui.inl"
#include "../diagnostic_logs/ui.inl"

void DrawAboutSupport(float width) {
    PollSupportSystemSummary();
    static bool storage = false;
    const float half = std::max(1.F, (width - 8.F) * .5F);
    const auto widest = [](bool compact) {
        return std::max(PaddockSectionTabWidth("System information", compact),
                        PaddockSectionTabWidth("Storage & reports", compact));
    };
    const bool compact = widest(false) > half;
    const bool stack = compact && widest(true) > half;
    const float tab_width = stack ? width : half;
    if (PaddockSectionTab("System information", !storage, tab_width, compact))
        storage = false;
    if (!stack)
        ImGui::SameLine(0.F, 8.F);
    if (PaddockSectionTab("Storage & reports", storage, tab_width, compact))
        storage = true;
    PaddockGap(12.F);
    AboutSectionTitle(storage ? "Storage & reports   2 / 2" : "Support summary   1 / 2", width);
#if defined(_WIN32) || (defined(__linux__) && !defined(__ANDROID__))
    DrawManualLogs(width);
#else
    DetailText("System information and tools for reporting problems.", width, kSetMuted, 0.0F);
#endif
    PaddockGap(8.F);
    DetailCard(width, {20.0F, 18.0F}, [&](float inner) {
        // The facts (.launcher-detail-facts): a muted label, then its value.
        const GraphicsConfig config = ultramodern::renderer::get_graphics_config();
        char hud[32]{};
        std::snprintf(hud, sizeof(hud), "%.0f%%", static_cast<double>(dkr::runtime::hud::global_scale() * 100.0F));
        std::vector<std::pair<std::string, std::string>> facts{
            {"Release", DKR_RELEASE_VERSION},
            {"Presentation", SupportPresentationName()},
            {"Graphics API", SupportGraphicsApiName(config.api_option)},
            {"HUD size", hud},
            {"Enabled texture packs", std::to_string(EnabledTexturePackCount())},
            {"Online synchronization", dkr::runtime::netplay::rollback_policy::name(CurrentOnlineSynchronization())},
        };
#if defined(__ANDROID__)
        facts.push_back({"Android build", dkr::runtime::android::build_identity()});
#elif defined(DKR_IOS)
        facts.push_back({"iOS build", dkr::runtime::ios::build_identity()});
#endif
        if (g_support_summary) {
            facts.push_back({"OS", g_support_summary->operating_system});
            facts.push_back({"CPU", g_support_summary->cpu});
            facts.push_back({"Memory", g_support_summary->memory});
            facts.push_back({"GPU", g_support_summary->gpu});
            if (storage)
                facts = {{"Storage",
                          "boot " + g_support_summary->boot_drive + "; DKR-R " + g_support_summary->application_drive}};
        } else {
            facts.push_back({"System", "Collecting system details..."});
        }
        // minmax(120px, 1fr) minmax(0, 2fr) with a 16 px gap.
        const float label_width = std::max(120.0F, std::floor((inner - 16.0F) / 3.0F));
        const float value_width = std::max(inner - label_width - 16.0F, 1.0F);
        const PaddockType type = PaddockReading(16.0F, false, 1.5F);
        for (std::size_t index = 0; index < facts.size(); ++index) {
            if (index > 0U)
                PaddockGap(8.0F);
            const ImVec2 at = ImGui::GetCursorScreenPos();
            PaddockText(type, PaddockRgb(kSetMuted), facts[index].first, label_width);
            const float label_bottom = ImGui::GetItemRectMax().y;
            ImGui::SetCursorScreenPos({at.x + label_width + 16.0F, at.y});
            PaddockText(type, PaddockRgb(kSetText), facts[index].second, value_width);
            const float bottom = std::max(label_bottom, ImGui::GetItemRectMax().y);
            ImGui::SetCursorScreenPos({at.x, bottom});
            ImGui::Dummy({inner, 0.0F});
        }
        if (!storage)
            return;
        PaddockGap(20.0F);
        DrawCrashReportingSettings(inner);
        bool logging = dkr::runtime::support::diagnostic_logging_enabled();
        if (SettingsCheck("##diagnostic-logging", "Extra diagnostic logging", &logging, inner)) {
            dkr::runtime::support::set_diagnostic_logging_enabled(logging);
            g_support_action_status = logging ? "Extra logging enabled from the next launch."
                                              : "Extra logging disabled from the next launch.";
        }
        PaddockGap(8.0F);
        bool dumps = dkr::runtime::support::crash_dumps_enabled();
        if (SettingsCheck("##crash-dumps", "Create crash dumps", &dumps, inner)) {
            dkr::runtime::support::set_crash_dumps_enabled(dumps);
            g_support_action_status = dumps ? "Crash dumps are enabled." : "Crash dumps are disabled.";
        }
        PaddockGap(16.0F);
        DrawSupportActionRow(inner);
        if (!g_support_action_status.empty()) {
            PaddockGap(16.0F);
            DrawFriendlyStatus(g_support_action_status, inner);
        }
        PaddockGap(16.0F);
    });
}

#include "runtime_updates_ui.inl"

// The About overview mirrors the two-column action grid on the Web Launcher.
// Retain the existing updater, release notes, support tools and credits.
static bool AboutAction(const char* label, float width) {
    const auto text = dkr::localisation::source(label);
    const auto type = PaddockReading(16.F, true, 1.3F);
    const float available = std::max(1.F, width - 54.F);
    const float height = std::max(76.F, PaddockTextHeight(type, text, available) + 22.F);
    const PaddockPress p = PaddockBeginPress(label, {width, height});
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const auto radius = PaddockRound(10.F);
    PaddockFill(draw, p.min, p.max, radius, PaddockMix(PaddockRgb(0x0D2D3F), PaddockRgb(0x164961), p.hover));
    PaddockStroke(draw, p.min, p.max, radius, PaddockCol(p.focused ? 0xFFBF55 : kSetBorder), 1.F);
    const float mid = (p.min.y + p.max.y) * .5F, right = p.max.x - 20.F;
    const float top = std::max(p.min.y + 8.F, mid - PaddockTextHeight(type, text, available) * .5F);
    PaddockTextStyle style;
    style.colour = PaddockCol(kSetText);
    PaddockTextAt(draw, type, {p.min.x + 14.F, top}, available, text, style);
    const ImVec2 arrow[] = {{right - 4.F, mid - 6.F}, {right + 2.F, mid}, {right - 4.F, mid + 6.F}};
    draw->AddPolyline(arrow, 3, PaddockCol(kSetText), ImDrawFlags_None, 2.F);
    PaddockEndPress(p, 10.F, .99F);
    return p.pressed;
}

static void AboutOverview(float width, bool help) {
    constexpr std::array<const char*, 9> labels{"Release information", "View release notes",   "Quick start",
                                                "Online guide",        "Official GitHub page", "Troubleshooting",
                                                "Custom mods guide",   "Graphics guide",       "Section help"};
    constexpr std::array<const char*, 9> body{
        "A native recompile of Diddy Kong Racing with modern graphics, online play and mods.",
        "",
        "Choose Add a ROM on Play, select your supported ROM and choose Start game. Startup lets you choose where the game opens.",
        "Open DKR-R Online and sign in with Discord. Choose an open lobby or Host / Quick Join. Review any required mods before joining. Choose Ready to race when you are ready.",
        "",
        "Check that your ROM is supported. If a problem began after installing mods, try starting with Session mods off. Open Support for system details, logs and reporting tools.",
        "Install a mod in Mod Library or import a local package in Installed Mods. Review and enable the items you want, then turn on Session mods on Play before starting.",
        "Choose your presentation style in Graphics. Modern provides additional resolution and frame-rate options. Use Performance presets to adjust the load on your device.",
        "Overview contains the getting-started guides. Check Updates for new builds, Support for diagnostic tools and Credits for contributors."};
    static int guide = 0;
    int requested = help ? 8 : -1;
    const std::string version = "DKR-R " + std::string(DKR_RELEASE_VERSION);
    PaddockGap(10.F);
    SettingsCardTitle(version, width);
    PaddockGap(16.F);
    SettingsColumns items(width, width < 640.F, 12.F);
    for (int i = 0; i < 8; ++i) {
        items.Begin();
        if (AboutAction(labels[i], items.column))
            requested = i;
        items.End();
    }
    items.Finish();
    PaddockGap(std::max(16.F, ImGui::GetContentRegionAvail().y - 60.F));
    const ImVec2 rule = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddRectFilled(rule, {rule.x + width, rule.y + 1.F}, PaddockCol(kSetBorder));
    PaddockGap(10.F);
    if (width >= 520.F) {
        const auto at = ImGui::GetCursorScreenPos();
        ImGui::SetCursorScreenPos({at.x, at.y + 10.F});
        DetailText("Use Help for details about this section.", width - 185.F, kSetMuted, 0.F);
        ImGui::SetCursorScreenPos({at.x + width - 170.F, at.y});
    }
    if (SettingsButton(labels[8], std::min(width, 170.F)))
        requested = 8;
    constexpr const char* popup = "##about-guide";
    if (requested == 1)
        g_patch_notes_requested = true;
    else if (requested == 4)
        SDL_OpenURL("https://github.com/ThatGuyMcd/DKR-R");
    else if (requested >= 0) {
        guide = requested;
        ImGui::OpenPopup(popup);
    }
    const auto display = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowSize(
        {std::clamp(display.x - 32.F, 180.F, 610.F), std::clamp(display.y - 32.F, 140.F, guide ? 290.F : 402.F)});
    ImGui::SetNextWindowPos({display.x * .5F, display.y * .5F}, ImGuiCond_Always, {.5F, .5F});
    if (dkr::runtime::ui::begin_dialog_modal(popup, nullptr,
                                             ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                                 ImGuiWindowFlags_NoSavedSettings)) {
        g_paddock_modal_frame = ImGui::GetFrameCount();
        const float inner = ImGui::GetContentRegionAvail().x;
        SettingsCardTitle(labels[guide], inner);
        PaddockGap(10.F);
        ImGui::BeginChild("##about-reading", {0.F, std::max(30.F, ImGui::GetContentRegionAvail().y - 60.F)});
        if (!guide)
            DetailHeading(version, ImGui::GetContentRegionAvail().x, kSetWarm);
        DetailText(body[guide], ImGui::GetContentRegionAvail().x);
        if (!guide) {
            const float text_width = ImGui::GetContentRegionAvail().x;
            DetailHeading("CREATED BY THATGUYMCD", text_width, kSetWarm);
            DetailText("Official downloads are available on GitHub.", text_width);
            DetailText("Requires your own legally obtained, supported Diddy Kong Racing ROM.", text_width, kSetMuted);
        }
        ImGui::EndChild();
        PaddockGap(10.F);
        if (SettingsButton("Close", inner) || ImGui::IsKeyPressed(ImGuiKey_Escape, false) ||
            ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

void DrawAboutPage(float width, bool support) {
    struct Credit {
        const char* name;
        const char* repository;
    };
    constexpr std::array<Credit, 9> kTechnology{{
        {"N64Recomp", "https://github.com/N64Recomp/N64Recomp"},
        {"N64ModernRuntime", "https://github.com/N64Recomp/N64ModernRuntime"},
        {"RT64", "https://github.com/rt64/rt64"},
        {"Monocypher", "https://github.com/LoupVaillant/Monocypher"},
        {"Mbed TLS", "https://github.com/Mbed-TLS/mbedtls"},
        {"GekkoNet", "https://github.com/HeatXD/GekkoNet"},
        {"Diddy Kong Racing Decomp", "https://github.com/DavidSM64/Diddy-Kong-Racing"},
        {"Golden Balloon - HUD layout reference", "https://github.com/akratch/goldenballoon"},
        {"Wave Race 64 Recomp - enhanced-water rendering reference (MIT)",
         "https://github.com/elliotttate/wave-race-64-recomp"},
    }};
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0.0F, 0.0F});
    const auto title = ImGui::GetCursorScreenPos();
    DrawPageHeading("ABOUT DKR-R", false, std::min(57.F, width * .095F));
    const auto title_end = ImGui::GetCursorScreenPos();
    bool help = false;
    if (width >= 640.F) {
        ImGui::SetCursorScreenPos({title.x + width - 188.F, title.y + 18.F});
        DetailText("DKR-R " + std::string(DKR_RELEASE_VERSION), 130.F, kSetText, 0.F);
        ImGui::SetCursorScreenPos({title.x + width - 44.F, title.y + 6.F});
        help = PageHeaderButton("?##about-help", 44.F);
        ImGui::SetCursorScreenPos(title_end);
    }
    FinishPageHeader(title, title_end.y);
    constexpr std::array<const char*, 4> sections{"Overview", "Updates", "Support", "Credits"};
    constexpr std::array<const char*, 3> basic{"Overview", "Updates", "Credits"};
    static int section = 0;
    if (PinnedLayoutStep() >= 0)
        section = 3;
    if (!support && section == 2)
        section = 0;
    if (help)
        section = 0;
    if (support)
        section = LauncherCategoryTabs("about-sections", sections, {}, section, width);
    else {
        const int tab = LauncherCategoryTabs("about-sections", basic, {}, section == 3 ? 2 : section, width);
        section = tab == 2 ? 3 : tab;
    }
    PaddockGap(10.F);
    PageScrollBody body("##about-content", section, width);
    if (section == 0) {
        AboutOverview(width, help);
    } else if (section == 1) {
        DrawUpdatesCard(width);
    } else if (section == 2 && support) {
        DrawAboutSupport(width);
    } else {
        AboutSectionTitle("Credits", width);
        DetailCard(width, {20.0F, 18.0F}, [&](float inner) {
            DetailHeading("GITHUB CONTRIBUTORS", inner, kSetWarm);
            DetailText("ThatGuyMcd, swhitt, MattOl, alaughlin, Stasi and actuallyitsnathaniel", inner);
            PaddockGap(12.F);
            DetailHeading("MODDING TOOLS", inner, kSetWarm);
            DetailText("MattOl created the Track Lab Blender plug-in and the built-in Track Lab editor.", inner);
            DetailText("Syeo created Character Studio.", inner);
            PaddockGap(12.F);
            DetailHeading("MOD LIBRARY CREATORS", inner, kSetWarm);
            DetailText("Esthesium, g00b, Lukas, MattOl, MrMartley64, Smol Bobcat, Sr.gu, Stasi, Syeo and ThatGuyMcd",
                       inner);
            PaddockGap(12.F);
            DetailHeading("SPECIAL THANKS", inner, kSetWarm);
            DetailText("ChRoNbOx for the controller fixes, Stasi for Character Select and donkeyhigh for the hosting "
                       "and joining options.",
                       inner);
            DetailText(
                "Delmaru for the achievement inspiration, Syeo for custom vehicles and jt87 for the early Mac fork.",
                inner);
            PaddockGap(12.F);
            DetailHeading("POOTERMAN - DKR-R ICON", inner, kSetWarm);
            DetailText("DKR-R\xE2\x80\x99s application icon was created by POOTERMAN.", inner);
            if (DetailRaceButton("VISIT POOTERMAN ON DEVIANTART", inner))
                SDL_OpenURL("https://www.deviantart.com/pooterman");
            PaddockGap(26.0F);
            DetailHeading("CORE TECHNOLOGY AND RESEARCH", inner, kSetWarm);
            // .about-technology: the name, then a 190 px button (stacked when narrow).
            const bool stacked = inner <= 520.0F;
            for (const Credit& credit : kTechnology) {
                ImGui::PushID(credit.repository);
                const ImVec2 at = ImGui::GetCursorScreenPos();
                const PaddockType type = PaddockReading(16.0F, false, 1.5F);
                if (stacked) {
                    PaddockText(type, PaddockRgb(kSetText), credit.name, inner);
                    PaddockGap(8.0F);
                    if (DetailRaceButton("VISIT GITHUB", inner))
                        SDL_OpenURL(credit.repository);
                } else {
                    // Keep long acknowledgements clear of the fixed-width action.
                    const float label_width = inner - 206.0F;
                    const float label_height = PaddockTextHeight(type, credit.name, label_width);
                    const float row_height = std::max(44.0F, label_height);
                    ImGui::SetCursorScreenPos({at.x, at.y + (row_height - label_height) * 0.5F});
                    PaddockText(type, PaddockRgb(kSetText), credit.name, label_width);
                    ImGui::SetCursorScreenPos({at.x + inner - 190.0F, at.y + (row_height - 44.0F) * 0.5F});
                    if (DetailRaceButton("VISIT GITHUB", 190.0F))
                        SDL_OpenURL(credit.repository);
                    ImGui::SetCursorScreenPos({at.x, at.y + row_height});
                }
                PaddockGap(12.0F);
                ImGui::PopID();
            }
            DetailText("Thanks to all developers and contributors.", inner, kSetMuted, 0.0F);
            PaddockGap(12.0F);
            DetailText(
                "Thanks to elliotttate and the Wave Race contributors for the enhanced-water rendering reference.",
                inner, kSetMuted, 0.0F);
            PaddockGap(26.0F);
            DetailHeading("DKR-R HDR TEXTURE PACK PROJECT", inner, kSetWarm);
            DetailText("A community project re-imagining Diddy Kong Racing in crisp HD while remaining faithful to the "
                       "original art direction. Project lead: sr.gu. Thank you to every artist, tester and contributor "
                       "involved.",
                       inner);
            if (DetailRaceButton("JOIN THE DKR-R HDR DISCORD", inner))
                SDL_OpenURL("https://discord.gg/AMWfXdBjNP");
        });
    }
    body.finish();
    ImGui::PopStyleVar();
    DrawAboutPatchNotes();
}
