// These controls share the launcher's existing settings, session and save services.
float DrawPlayPresence(ImVec2 origin, float width, const dkr::runtime::copy::HeaderLayout& layout, float title) {
    const auto online = dkr::online::view();
    const std::string label =
        online->connected && online->count_available
            ? std::to_string(online->online) + (online->online == 1 ? " player online" : " players online")
            : std::string(dkr::localisation::source("Players online unavailable"));
    const auto type = PaddockReading(15.F, true, 1.25F);
    const float size = PaddockMeasure(type, label);
    const float left = layout.action_x - 18.F - size;
    const bool fits = !layout.stacked && left >= title + 46.F;
    auto greeting = layout;
    if (fits)
        greeting.action_x = left - 30.F;
    const float header = DrawPlayHolidayGreeting(origin, width, greeting, title);
    if (fits && header == layout.height) {
        auto* draw = ImGui::GetWindowDrawList();
        const float y = origin.y + layout.height * .5F;
        draw->AddCircleFilled({origin.x + left - 15.F, y}, 5.F, PaddockCol(online->connected ? 0x59E2C5 : 0x638695));
        PaddockDrawRun(draw, type, {origin.x + left, y - type.line * .5F}, PaddockCol(0x83F2DA), label.data(),
                       label.data() + label.size());
    }
    return header;
}

bool g_play_choose_run = false;

void DrawPlaySections(float width, PlayPageState& state) {
    constexpr std::array labels{"Start###play-home", "Startup###play-startup", "Account###play-account",
                                "Speedrunning###play-runs"};
    constexpr std::array weights{.216F, .241F, .244F, .299F};
    const auto at = ImGui::GetCursorScreenPos();
    float x = at.x;
    for (int i = 0; i < 4; ++i) {
        const float w = i == 3 ? at.x + width - x : std::floor((width - 21.F) * weights[i]);
        ImGui::SetCursorScreenPos({x, at.y});
        RaceButtonLook look;
        const bool current = i == state.section;
        look.fill = current ? 0xA53421 : 0x08506A;
        look.border = current ? 0xFFBF49 : 0x1289A7;
        look.drop = current ? 3.F : 1.F;
        look.drop_colour = current ? 0xFFBF49 : 0x031522;
        look.font_px = std::min(18.F, 18.F * w / PaddockRaceButtonWidth(labels[i], 18.F));
        if (PaddockRaceButton(labels[i], {w, 43.F}, look)) {
            if (state.section != i) {
                state.section = i;
                state.section_changed = true;
            }
        }
        x += w + 7.F;
    }
    ImGui::GetWindowDrawList()->AddLine({at.x, at.y + 57.F}, {at.x + width, at.y + 57.F}, PaddockCol(0x295468));
    ImGui::SetCursorScreenPos(at);
    ImGui::Dummy({width, 72.F});
}

bool PlayShortcut(float width, int index, const char* id, const char* name, const char* detail) {
    const auto press = PaddockBeginPress(id, {width, 65.F});
    const auto a = press.min, b = press.max;
    auto* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(a, b, PaddockCol(press.hovered || press.focused ? 0x155673 : 0x0E3042), 10.F);
    draw->AddRect(a, b, PaddockCol(press.focused ? 0xFFD11F : 0x23536A), 10.F);
    const ImVec2 centre{a.x + 36.F, a.y + 32.F};
    draw->AddRectFilled({a.x + 15.F, a.y + 11.F}, {a.x + 57.F, a.y + 53.F}, PaddockCol(0x155164), 10.F);
    const auto ink = PaddockCol(0x6BE5D3);
    auto point = [centre](float x, float y) { return ImVec2{centre.x + x, centre.y + y}; };
    if (index == 3) {
        for (int i = 0; i < 3; i++)
            draw->AddRectFilled(point(-10.F + 8.F * i, 2.F - 6.F * i), point(-5.F + 8.F * i, 10.F), ink, 1.F);
    } else if (index == 0) {
        draw->AddRect(point(-10, -10), point(10, 10), ink, 2.F, 0, 2.F);
        draw->AddRect(point(-5, -10), point(4, -3), ink, 0.F, 0, 1.5F);
        draw->AddRect(point(-6, 2), point(6, 10), ink, 0.F, 0, 1.5F);
    } else if (index == 1) {
        for (int i = 0; i < 10; ++i) {
            const float r = (i % 2) ? 6.F : 11.F;
            draw->PathLineTo(point(r * std::sin(i * .62831853F), -r * std::cos(i * .62831853F)));
        }
        draw->PathStroke(ink, ImDrawFlags_Closed, 2.F);
    } else {
        draw->AddCircle(point(0, -5), 5.F, ink, 16, 2.F);
        draw->PathArcTo(point(0, 11), 9.F, 3.14159F, 6.28318F, 16);
        draw->PathStroke(ink, 0, 2.F);
    }
    for (int line = 0; line < 2; ++line) {
        const auto type = PaddockReading(line ? 14.F : 16.F, line == 0, 1.25F);
        const auto label = PaddockEllipsize(type, dkr::localisation::source(line ? detail : name), width - 108.F);
        PaddockDrawRun(draw, type, {a.x + 70.F, a.y + (line ? 35.F : 11.F)}, PaddockCol(line ? 0xB0CDDF : 0xF6FCFF),
                       label.data(), label.data() + label.size());
    }
    draw->AddLine({b.x - 27.F, centre.y - 6.F}, {b.x - 21.F, centre.y}, ink, 2.F);
    draw->AddLine({b.x - 21.F, centre.y}, {b.x - 27.F, centre.y + 6.F}, ink, 2.F);
    PaddockEndPress(press, 10.F);
    return press.pressed;
}

#include "player_stats.inl"

void DrawCompactPlay(float width, const PlayPageContext& play, PlayPageState& state, bool live, bool lobby,
                     bool launch_modal, bool can_focus) {
    const bool changed = state.section_changed;
    if (changed)
        ImGui::SetScrollY(0.F);
    state.section_changed = false;
    const bool locked = live || lobby || launch_modal;
    const auto revision = live ? dkr::runtime::revision_addresses::selected_revision() : play.selected_revision;
    if (state.section == 3) {
        PaddockText(PaddockSign(22.F, 1.2F), PaddockRgb(0xFFF0C2), "SPEEDRUNNING & LEADERBOARDS", width);
        PaddockGap(12.F);
        const auto origin = ImGui::GetCursorScreenPos();
        const float card = std::floor((width - 16.F) * .5F);
        const float inner = card - 40.F;
        const auto heading = PaddockSign(24.F, 1.2F);
        const auto body = PaddockReading(16.F);
        const std::array titles{"SPEEDRUNNING", "LEADERBOARDS"};
        const std::array descriptions{"Choose a route, see the rules and start a timed run.",
                                      "Top racers, track times and your own results."};
        const std::array actions{"CHOOSE A RUN", "BROWSE RESULTS"};
        constexpr float top = 32.F, gap = 10.F, button_inset = 70.F;
        float height = std::max(230.F, ImGui::GetContentRegionAvail().y - 10.F);
        for (int i = 0; i < 2; ++i) {
            const float text = PaddockTextHeight(heading, dkr::localisation::source(titles[i]), inner) + gap +
                               PaddockTextHeight(body, dkr::localisation::source(descriptions[i]), inner);
            height = std::max(height, top + std::ceil(text) + 18.F + button_inset);
        }
        for (int i = 0; i < 2; ++i) {
            const ImVec2 a{origin.x + i * (card + 16.F), origin.y};
            const ImVec2 b{a.x + card, a.y + height};
            auto* draw = ImGui::GetWindowDrawList();
            PaddockFill(draw, a, b, PaddockRound(14.F), PaddockCol(i ? 0x0C3046 : 0x093944));
            PaddockStroke(draw, a, b, PaddockRound(14.F), PaddockCol(i ? 0x30677D : 0x277A76), 1.F);
            // A group keeps each new line at this card's inset instead of the window's left edge.
            ImGui::SetCursorScreenPos({a.x + 20.F, a.y + top});
            ImGui::BeginGroup();
            PaddockText(heading, PaddockRgb(0xFFF0C2), dkr::localisation::source(titles[i]), inner);
            PaddockGap(gap);
            PaddockText(body, PaddockRgb(0xDAEAF2), dkr::localisation::source(descriptions[i]), inner);
            ImGui::EndGroup();
            ImGui::SetCursorScreenPos({a.x + 20.F, b.y - button_inset});
            RaceButtonLook look;
            look.fill = i ? 0xAD480F : 0x087361;
            look.border = i ? 0xFFB662 : 0x34D5B3;
            look.font_px = std::min(19.F, 19.F * inner / PaddockRaceButtonWidth(actions[i], 19.F));
            if (PaddockRaceButton(actions[i], {inner, 48.F}, look)) {
                g_play_choose_run = i == 0;
                g_page_navigation_request = dkr::library_ui::LeaderboardsPage;
            }
        }
        ImGui::SetCursorScreenPos(origin);
        ImGui::Dummy({width, height});
        return;
    }
    if (state.section == 1) {
        DrawPlayLaunchOptions(width, changed, live);
        PaddockGap(16.F);
        DrawPlaySaveSummary(width, live, launch_modal, revision);
        if (!live)
            DrawGraphicsCompatibility(width);
        return;
    }
    if (state.section == 2) {
        if (!live)
            DrawPlayDiscordAccount(width, lobby || launch_modal);
        DrawPlaySaveSummary(width, live, launch_modal, revision);
        return;
    }
    DrawLauncherFeatured(width, live, true);
    const auto at = ImGui::GetCursorScreenPos();
    const float card = std::floor((width - 15.F) * .5F);
    const float inner = card - 36.F;
    const float height = std::max(367.F, ImGui::GetContentRegionAvail().y - 14.F);
    const float left = at.x + 18.F;
    auto* draw = ImGui::GetWindowDrawList();
    ImDrawListSplitter layers;
    layers.Split(draw, 2);
    layers.SetCurrentChannel(draw, 1);
    ImGui::SetCursorScreenPos({left, at.y + 16.F});
    ImGui::BeginGroup();
    PaddockHeading(live ? "Current game" : "Ready to race", 29.F, 0xFFF0C6, inner);
    PaddockGap(9.F);
    const bool has_roms = !play.rom_catalog.empty();
    if (has_roms) {
        if (state.focus == PlayPageState::Focus::Rom && can_focus) {
            ImGui::SetKeyboardFocusHere();
            state.focus = PlayPageState::Focus::None;
        }
        if (DrawRomSelect("play-rom", inner, false, locked, "Locked while you are in a lobby.") ==
            RomSelectResult::Switched) {
            state.removed.clear();
            state.focus = PlayPageState::Focus::Rom;
        }
        if (!live)
            PaddockGap(10.F);
    }
    const auto status =
        !state.removed.empty()
            ? dkr::localisation::format("play.rom_removed", {{"file", PathUtf8(state.removed.filename())}})
        : !play.rom_ready && !play.rom_status.empty() && play.rom_status != kRomChoosePrompt ? play.rom_status
        : !has_roms ? std::string(dkr::localisation::source("Accepted files: .z64, .n64, .v64"))
                    : std::string{};
    if (live) {
        PaddockText(PaddockReading(16.F, true), PaddockRgb(0x7DF0D9),
                    SessionModsCaption(dkr::session_content::running_modded.load()), inner);
        PaddockGap(6.F);
    } else if (!status.empty()) {
        PaddockText(PaddockReading(14.F), PaddockRgb(has_roms ? 0xFFBC92 : 0xB0CDDF), status, inner);
        PaddockGap(6.F);
    }
    if (state.focus == PlayPageState::Focus::Browse && can_focus && !locked) {
        ImGui::GetCurrentContext()->NavDisableHighlight = false;
        ImGui::SetKeyboardFocusHere();
        state.focus = PlayPageState::Focus::None;
    }
    ImGui::BeginDisabled(locked);
    if (!live && PaddockImportButton("Add a ROM...##rom", std::min(inner * .5F, 176.F), false, false, 0, true))
        OpenRomBrowser(play.selected_rom);
    if (!live && (!state.removed.empty() || (has_roms && play.rom_ready))) {
        ImGui::SameLine(0.F, 8.F);
        if (state.removed.empty()) {
            if (PlayTextButton("Remove from list##rom", true)) {
                RemoveSelectedRom(play);
                state.was_ready = play.rom_ready;
                state.focus = play.rom_ready ? PlayPageState::Focus::Rom : PlayPageState::Focus::Browse;
            }
        } else if (PlayTextButton("Undo##rom", false)) {
            UndoRemoveRom(play);
            state.focus = PlayPageState::Focus::Rom;
        }
    }
    ImGui::EndDisabled();
    PaddockGap(6.F);
    const auto row = ImGui::GetCursorScreenPos();
    ImGui::SetCursorScreenPos({left, row.y + 10.F});
    PaddockText(PaddockReading(16.F, true), PaddockRgb(0xFFF6DA), live ? "Mods for next game" : "Session mods",
                inner - 90.F);
    ImGui::SetCursorScreenPos({left + inner - 82.F, row.y});
    const bool mods = dkr::session_content::next_enabled.load();
    if (PaddockCompactSwitch("###play-session-mods", mods)) {
        dkr::session_content::next_enabled = !mods;
        SaveSettings();
    }
    ImGui::SetCursorScreenPos({left, row.y + 46.F});
    DrawPlaySaveSummary(inner, live, launch_modal, revision, std::max(96.F, at.y + height - row.y - 64.F));
    const float bottom = std::max(at.y + height, ImGui::GetCursorScreenPos().y + 18.F);
    ImGui::EndGroup();
    const float right = at.x + width - card;
    ImGui::SetCursorScreenPos({right + 18.F, at.y + 16.F});
    ImGui::BeginGroup();
    PaddockHeading("My game", 29.F, 0xFFF0C6, inner);
    PaddockGap(12.F);
    if (PlayShortcut(inner, 0, "###play-saves", "Save Manager", "Progress, backups and cloud saves"))
        g_page_navigation_request = kPageSaveManager;
    PaddockGap(14.F);
    if (PlayShortcut(inner, 1, "###play-achievements", "Achievements", "Collection and pinned goals"))
        g_page_navigation_request = kPageAchievements;
    PaddockGap(14.F);
    if (live) {
        if (PlayShortcut(inner, 2, "###play-leaderboards", "Leaderboards", "Times and records"))
            g_page_navigation_request = dkr::library_ui::LeaderboardsPage;
    } else if (PlayShortcut(inner, 2, "###play-profile", "Discord account", "Profile and sign-in")) {
        state.section = 2;
        state.section_changed = true;
    }
    PaddockGap(10.F);
    player_page::entry(inner);
    ImGui::EndGroup();
    layers.SetCurrentChannel(draw, 0);
    for (int i = 0; i < 2; ++i) {
        const ImVec2 a{i ? right : at.x, at.y}, b{a.x + card, bottom};
        draw->AddRectFilled(a, b, PaddockCol(i ? 0x0D2D3D : 0x0B393F), 14.F);
        draw->AddRect(a, b, PaddockCol(i ? 0x206976 : 0x18B99E), 14.F);
    }
    layers.Merge(draw);
    ImGui::SetCursorScreenPos(at);
    ImGui::Dummy({width, bottom - at.y});
}
