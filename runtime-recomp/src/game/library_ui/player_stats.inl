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
        const float span = (width - 36.F) / 4;
        const std::string figures[] = {duration(sum(totals)), std::to_string(seconds(totals, "finishes")),
                                       std::to_string(seconds(totals, "wins")),
                                       connected ? std::to_string(p.remote.at("records").size()) : "-"};
        constexpr const char* titles[] = {"Total playtime", "Races finished", "Wins", "Personal bests"};
        for (int i = 0; i < 4; i++) {
            const ImVec2 a{start.x + (span + 12.F) * i, start.y};
            ImGui::GetWindowDrawList()->AddRectFilled(a, {a.x + span, a.y + 84.F}, PaddockCol(i ? 0x0E3042 : 0x0B393F),
                                                      12.F);
            ImGui::SetCursorScreenPos({a.x + 14.F, a.y + 10.F});
            text(figures[i], span - 22.F, 0x69E6D0, 25.F);
            PaddockGap(5.F);
            text(titles[i], span - 22.F, 0xFFF0C6, 15.F);
        }
        ImGui::SetCursorScreenPos(start);
        ImGui::Dummy({width, 103.F});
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
} // namespace player_page
