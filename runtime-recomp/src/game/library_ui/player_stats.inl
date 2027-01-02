// The Play page owns this subview so returning preserves the ROM and session choices.
namespace player_page {
using namespace dkr::play_stats;
inline bool open = false, restore = false, account = false;
inline int section = 0, period = 0;
inline std::string identity;
inline std::string duration(std::int64_t s) {
    if (s >= 3600)
        return std::to_string(s / 3600) + "h " + std::to_string(s / 60 % 60) + "m";
    return std::to_string(s >= 60 ? s / 60 : s) + (s >= 60 ? "m" : "s");
}
inline std::string time_text(std::int64_t tick) {
    if (tick <= 0)
        return "-";
    char value[48]{};
    std::snprintf(value, sizeof(value), "%lld:%02d.%02d", static_cast<long long>(tick / 3600), int(tick / 60 % 60),
                  int(tick % 60 * 100 / 60));
    return value;
}
inline void text(const std::string& value, float width, unsigned colour = 0xDAEAF2, float size = 16.F) {
    PaddockText(PaddockReading(size, true), PaddockRgb(colour), value.c_str(), width);
}
inline bool button(const char* title, float width, bool selected = false) {
    RaceButtonLook look;
    look.fill = selected ? 0xA53421 : 0x08506A;
    look.border = selected ? 0xFFBF49 : 0x1289A7;
    look.font_px = std::min(17.F, 17.F * width / std::max(1.F, PaddockRaceButtonWidth(title, 17.F)));
    return PaddockRaceButton(title, {width, 40.F}, look);
}
inline void entry(float width) {
    if (restore) {
        ImGui::SetKeyboardFocusHere();
        restore = false;
    }
    if (PlayShortcut(width, 3, "###play-stats", "Player Stats", "Playtime, records and privacy")) {
        open = true;
        section = 0;
        account = false;
        const auto current = panel.view();
        panel.request(*current, Change::refresh);
    }
}
inline std::int64_t seconds(const Data& row, const char* name) {
    const auto it = row.find(name);
    return it != row.end() && it->is_number_integer() ? it->get<std::int64_t>() : 0;
}
inline std::int64_t sum(const Data& r) {
    return seconds(r, "offline") + seconds(r, "hosted") + seconds(r, "public");
}
inline void chart(const Data& days, float width) {
    using namespace std::chrono;
    const auto today = floor<std::chrono::days>(system_clock::now()).time_since_epoch().count();
    const auto group = [](std::int64_t day) -> std::int64_t {
        if (period == 0)
            return day;
        if (period == 1)
            return (day + 3) / 7;
        const year_month_day date{sys_days{std::chrono::days(day)}};
        return int(date.year()) * 12 + unsigned(date.month()) - 1;
    };
    constexpr const char* periods[] = {"Daily", "Weekly", "Monthly"};
    for (int i = 0; i < 3; ++i) {
        if (i)
            ImGui::SameLine(0, 8.F);
        if (button(periods[i], (width - 16.F) / 3, i == period))
            period = i;
    }
    std::array<std::int64_t, 7> values{};
    for (const auto& r : days) {
        const auto index = 6 + group(seconds(r, "day")) - group(today);
        if (index >= 0 && index < 7)
            values[index] += sum(r);
    }
    PaddockGap(10.F);
    const auto origin = ImGui::GetCursorScreenPos();
    auto* draw = ImGui::GetWindowDrawList();
    const float stride = width / 7.F, peak = std::max(1.F, float(*std::max_element(values.begin(), values.end())));
    std::int64_t total = 0;
    for (int i = 0; i < 7; ++i) {
        const float x = origin.x + i * stride, y = origin.y + 128.F, h = 92.F * float(values[i]) / peak;
        if (h > 0)
            draw->AddRectFilled({x + 6.F, y - h}, {x + stride - 6.F, y}, PaddockCol(i == 6 ? 0xFFC558 : 0x5FE5CB), 4.F);
        ImGui::SetCursorScreenPos({x + 6.F, y - h - 24.F});
        text(duration(values[i]), stride - 4.F, 0xFFF1C8, 14.F);
        const auto k = group(today) - 6 + i;
        const year_month_day date{sys_days{std::chrono::days(period == 1 ? k * 7 - 3 : today - 6 + i)}};
        const auto label = period == 2
                               ? std::to_string(k % 12 + 1) + "/" + std::to_string(k / 12 % 100)
                               : std::to_string(unsigned(date.day())) + "/" + std::to_string(unsigned(date.month()));
        ImGui::SetCursorScreenPos({x + 6.F, y + 6.F});
        text(label, stride - 4.F, 0xB0CDDF, 14.F);
        total += values[i];
    }
    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy({width, 165.F});
    text(duration(total) + "  /  Last seven periods (UTC)", width, 0x7DF0D9);
}
inline bool privacy_requested = false;
inline Choices choice;
inline void draw_choices(const dkr::play_stats::Screen& p, float width) {
    const auto& prefs = p.local.at("prefs");
    const auto rev = prefs.value("rev", std::int64_t{});
    if (choice.account != p.account || choice.revision != rev)
        choice = {p.local.value("track", false) && p.local.value("trackChosen", false),
                  prefs.value("sync", false),
                  prefs.value("share", false),
                  prefs.value("platform", false),
                  p.account,
                  rev};
    text("What would you like to track and share?", width, 0xFFF0C6, 19.F);
    const auto note = [&](const char* msg) { text(msg, width, 0xC9DDE4, 15.F); };
    ImGui::BeginDisabled(p.busy);
    ImGui::Checkbox("Track on this device", &choice.track);
    note(
        "Builds your personal history on this device. Counts active time by day and mode (offline, hosted or public), finishes and wins. Excludes pauses, replays and spectating.");
    ImGui::Checkbox("Sync privately across devices", &choice.sync);
    note(
        "Combines stats across devices. DKR-R links play start and end times, mode, when races ended and whether you won to your account ID. Turning sync off keeps past history.");
    if (!choice.sync)
        choice.share = false;
    ImGui::BeginDisabled(!choice.sync);
    ImGui::Checkbox("Include my time in community totals", &choice.share);
    ImGui::EndDisabled();
    note(
        "Shows the community how much people play. Only combined playtime for groups of at least five is shown, never your individual history.");
    ImGui::Checkbox("Share my platform", &choice.platform);
    note(
        "Helps show which platforms people play on. DKR-R uses device type, operating system and client for platform charts. Your latest setup counts for 30 days.");
    note(
        "Only tracking is device-specific. Sharing choices apply across your account. Player Stats does not collect your real name, email address or Discord messages.");
    text("Change these later in Play > My Game > Player Stats > Privacy.", width, 0xFFCF68, 15.F);
    if (!p.status.empty())
        text(p.status, width, 0xFFB6AD);
    if (PaddockButton("Save choices", PaddockButtonKind::Primary, width))
        panel.review(p, choice);
    if (PaddockButton("No tracking or sharing", PaddockButtonKind::Plain, width)) {
        choice.track = choice.sync = choice.share = choice.platform = false;
        panel.review(p, choice);
    }
    ImGui::EndDisabled();
}
inline void draw(float width, bool can_focus) {
    const auto current = panel.view();
    const auto& p = *current;
    if (p.account != identity) {
        identity = p.account;
        account = false;
    }
    const bool connected = !p.account.empty() && p.remote.contains("activity");
    if (!connected)
        account = false;
    DrawPageHeading("PLAYER STATS", false, 47.F);
    ImGui::SameLine(std::max(width - 170.F, 1.F));
    if (button("Back to Play", 164.F, true) || (can_focus && (ImGui::IsKeyPressed(ImGuiKey_Escape, false) ||
                                                              ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false)))) {
        open = false;
        restore = true;
    }
    PaddockGap(14.F);
    constexpr const char* names[] = {"Overview", "Race records", "My devices", "Privacy"};
    for (int i = 0; i < 4; ++i) {
        if (i)
            ImGui::SameLine(0, 8.F);
        if (button(names[i], (width - 24.F) / 4.F, i == section))
            section = i;
    }
    PaddockGap(14.F);
    if (p.local.empty()) {
        text("Opening local activity...", width);
        return;
    }
    if (!p.account.empty()) {
        const float action = std::min(182.F, (width - 16.F) / 3.F);
        if (button("This device", action, !account))
            account = false;
        ImGui::SameLine(0, 8.F);
        ImGui::BeginDisabled(!connected);
        if (button("Synced account", action, account))
            account = true;
        ImGui::EndDisabled();
        ImGui::SameLine(0, 8.F);
        ImGui::BeginDisabled(p.busy);
        if (button("Refresh", action))
            panel.request(p, Change::refresh);
        ImGui::EndDisabled();
        PaddockGap(9.F);
    }
    text(!p.status.empty()                          ? p.status
         : p.busy                                   ? "Updating private records..."
         : p.account.empty()                        ? "Guest  /  Local only"
         : p.local.at("prefs").value("sync", false) ? "Private profile  /  Sync on"
                                                    : "Private profile  /  Local only",
         width, 0x7DF0D9);
    PaddockGap(12.F);
    ImGui::BeginChild("##player-body", {width, 0.F}, false, ImGuiWindowFlags_NavFlattened);
    LibraryNavigationScrollWindow(ImGui::GetCurrentWindow());
    width = std::max(1.F, ImGui::GetContentRegionAvail().x - 10.F);
    const auto& data = account ? p.remote.at("activity") : p.local;
    const auto& totals = data.at("totals");
    if (section == 0) {
        const auto start = ImGui::GetCursorScreenPos();
        constexpr float gap = 12.F, inset = 14.F;
        const int columns = width >= 716.F ? 4 : width >= 352.F ? 2 : 1;
        const float span = (width - gap * (columns - 1)) / columns;
        const float inner = std::max(1.F, span - 2 * inset);
        const std::string figures[] = {duration(sum(totals)), std::to_string(seconds(totals, "finishes")),
                                       std::to_string(seconds(totals, "wins")),
                                       connected ? std::to_string(p.remote.at("records").size()) : "-"};
        constexpr const char* titles[] = {"Total playtime", "Races finished", "Wins", "Personal bests"};
        // ImGui advances to the body margin after each text item. Keep
        // both lines anchored to their own card, including wrapped values.
        float row_y = start.y;
        for (int first = 0; first < 4; first += columns) {
            float height = 84.F;
            for (int i = first; i < first + columns; ++i) {
                const float value_h = PaddockTextHeight(PaddockReading(25.F, true), figures[i], inner);
                const float title_h = PaddockTextHeight(PaddockReading(15.F, true), titles[i], inner);
                height = std::max(height, 25.F + value_h + title_h);
            }
            for (int i = first; i < first + columns; ++i) {
                const ImVec2 a{start.x + (span + gap) * (i - first), row_y};
                ImGui::GetWindowDrawList()->AddRectFilled(a, {a.x + span, a.y + height},
                                                          PaddockCol(i ? 0x0E3042 : 0x0B393F), 12.F);
                ImGui::SetCursorScreenPos({a.x + inset, a.y + 10.F});
                const float used = PaddockText(PaddockReading(25.F, true), PaddockRgb(0x69E6D0), figures[i], inner);
                ImGui::SetCursorScreenPos({a.x + inset, a.y + 15.F + used});
                text(titles[i], inner, 0xFFF0C6, 15.F);
            }
            row_y += height + gap;
        }
        ImGui::SetCursorScreenPos(start);
        ImGui::Dummy({width, row_y - start.y + 7.F});
        const float left = width > 720.F ? width * .56F : width;
        ImGui::BeginGroup();
        PaddockHeading("Playtime", 24.F, 0xFFF0C6, left);
        PaddockGap(10.F);
        chart(data.at("days"), left);
        ImGui::EndGroup();
        if (left < width)
            ImGui::SameLine(left + 24.F);
        else
            PaddockGap(18.F);
        ImGui::BeginGroup();
        const auto right = left < width ? width - left - 24.F : width;
        PaddockHeading("Where I play", 24.F, 0xFFF0C6, right);
        for (auto key : {"offline", "public", "hosted"}) {
            PaddockGap(19.F);
            const auto n = seconds(totals, key);
            text(std::string(*key == 'o'   ? "Offline"
                             : *key == 'p' ? "Public lobbies"
                                           : "Player-hosted") +
                     "   " + duration(n),
                 right);
            PaddockGap(7.F);
            ImGui::ProgressBar(float(n) / std::max(1.F, float(sum(totals))), {right, 9.F}, "");
        }
        PaddockGap(18.F);
        text(duration(seconds(totals, "public") + seconds(totals, "hosted")) + " online", right, 0x7DF0D9);
        ImGui::EndGroup();
    } else if (section == 1) {
        PaddockHeading("Verified race records", 24.F, 0xFFF0C6, width);
        PaddockGap(12.F);
        if (!connected)
            text("Sign in with Discord on Play to load your personal bests.", width);
        else {
            text(std::to_string(seconds(p.remote, "unlocked")) + " achievements  /  " +
                     std::to_string(p.remote.at("activeDays").size()) + " sign-in days in the last 30 days",
                 width);
            if (p.remote.at("records").empty())
                text("No published results yet.", width);
            for (const auto& r : p.remote.at("records")) {
                PaddockGap(16.F);
                text(r.value("title", "Course") + " / " + r.value("vehicle", ""), width, 0xFFCF68);
                text("Runs " + std::to_string(seconds(r, "runs")) + "    First " + time_text(seconds(r, "original")) +
                         "    Best lap " + time_text(seconds(r, "lap")) + "    Best finish " +
                         time_text(seconds(r, "best")) + "    Improved " +
                         time_text(seconds(r, "original") - seconds(r, "best")),
                     width);
            }
        }
    } else if (section == 2) {
        PaddockHeading("Detected platform", 24.F, 0xFFF0C6, width);
        PaddockGap(12.F);
        text(device_name(p.device), width, 0x7DF0D9);
        PaddockGap(24.F);
        PaddockHeading("Playtime by setup", 24.F, 0xFFF0C6, width);
        if (!account) {
            PaddockGap(14.F);
            text("This device  /  " + duration(sum(totals)), width);
        } else if (data.at("devices").empty())
            text("No shared device activity yet.", width);
        else
            for (const auto& d : data.at("devices")) {
                PaddockGap(12.F);
                text(device_name(d.value("label", "")) + "  /  " + duration(seconds(d, "seconds")), width);
            }
    } else if (needs_review(p)) {
        if (connected)
            draw_choices(p, width);
        else {
            text("Tracking is paused until your sharing preferences load.", width);
            if (!p.busy && button("Retry", std::min(240.F, width)))
                panel.request(p, Change::refresh);
        }
    } else {
        const auto& prefs = p.local.at("prefs");
        auto toggle = [&](Change command, const char* label, const char* hint, bool value, bool allow = true) {
            ImGui::BeginDisabled(!allow || p.busy);
            if (button((std::string(label) + (value ? "  /  On" : "  /  Off")).c_str(), std::min(width, 374.F), value))
                panel.request(p, command);
            ImGui::EndDisabled();
            PaddockGap(5.F);
            text(hint, width);
            PaddockGap(18.F);
        };
        toggle(Change::track, "Track on this device",
               "Count active gameplay only. Replays, spectators and pauses are excluded.",
               p.local.value("track", true));
        toggle(Change::sync, "Sync my activity",
               "Save new playtime, finishes and wins privately across signed-in devices.", prefs.value("sync", false),
               connected);
        toggle(Change::share, "Share community totals",
               "Include synced time in community totals for groups of five or more.", prefs.value("share", false),
               connected && prefs.value("sync", false));
        toggle(Change::platform, "Share detected platform",
               "Include device and system with activity. Your latest setup contributes to platform charts for 30 days.",
               prefs.value("platform", false), connected);
        text("Sync preferences apply across your account. Turning sync off keeps earlier history.", width, 0xFFCF68);
    }
    ImGui::EndChild();
}
// A guest never inherits the last signed-in account's choices.
inline void sharing_prompt() {
    constexpr auto title = "Player Stats";
    static std::string deferred, prompted_account;
    const auto current = panel.view();
    const auto& p = *current;
    if (p.account.empty()) {
        deferred.clear();
        choice = {};
    }
    const bool visible = ImGui::IsPopupOpen(title);
    const bool review = needs_review(p) && p.account != deferred;
    if (!visible) {
        if (!review || p.busy || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup) ||
            dkr::crash_reports::view().consent.choice == -1 || !p.remote.contains("activity"))
            return;
        prompted_account = p.account;
        ImGui::OpenPopup(title);
    }
    const auto screen = ImGui::GetIO().DisplaySize;
    const float panel_width = std::min(660.F, screen.x - 32.F);
    ImGui::SetNextWindowSizeConstraints({panel_width, 0.F}, {panel_width, screen.y - 32.F});
    if (!BeginPaddockModalWindow(title, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings))
        return;
    if (!review || p.account != prompted_account) {
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }
    const float width = ImGui::GetContentRegionAvail().x;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {8.F, 6.F});
    draw_choices(p, width);
    ImGui::BeginDisabled(p.busy);
    if (PaddockButton("Open Player Stats > Privacy", PaddockButtonKind::Plain, width)) {
        deferred = p.account;
        privacy_requested = true;
        g_page_navigation_request = kPagePlay;
        ImGui::CloseCurrentPopup();
    }
    if (PaddockButton("Ask next time", PaddockButtonKind::Plain, width) ||
        (!p.busy && (ImGui::IsKeyPressed(ImGuiKey_Escape) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight)))) {
        deferred = p.account;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();
    ImGui::PopStyleVar();
    ImGui::EndPopup();
}
} // namespace player_page
