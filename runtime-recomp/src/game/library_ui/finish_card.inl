std::string FinishDifference(std::int64_t ticks) {
    // Round a clock measured in sixtieths to the nearest hundredth.
    const auto hundredths = (std::abs(ticks) * 100 + 30) / 60;
    char value[32]{};
    std::snprintf(value, sizeof(value), "%lld.%02lld s", static_cast<long long>(hundredths / 100),
                  static_cast<long long>(hundredths % 100));
    return value;
}

struct FinishAction {
    enum Kind { None, Race, Watch } kind = None;
    std::filesystem::path file;
    unsigned lap = 0;
};

void DrawFinishSplits(const LocalReplay& run, const LocalReplay* previous, unsigned review_lap, float width) {
    if (run.lap_times.empty())
        return;
    const bool show_reference = previous && width >= 405.F;
    const float time_column = width * (previous ? .18F : .35F);
    const float best_column = width * .44F;
    const float change_column = width * (show_reference ? .68F : .56F);
    auto* draw = ImGui::GetWindowDrawList();
    auto row = [&](unsigned lap, float height) {
        const auto at = ImGui::GetCursorScreenPos();
        const bool highlight = lap && lap == review_lap;
        draw->AddRectFilled(at, {at.x + width, at.y + height - 1},
                            PaddockCol(highlight ? 0x334035
                                       : lap     ? 0x102F40
                                                 : 0x153B4E),
                            4.F);
        if (highlight)
            draw->AddRectFilled(at, {at.x + 3.F, at.y + height - 1}, PaddockCol(kOlAmber), 2.F);
        auto cell = [&](float offset, std::string_view text, unsigned colour) {
            const auto type = OlRead(lap ? 16.F : 13.F, !lap || highlight, 1.2F);
            PaddockDrawRun(draw, type, {at.x + offset + 9.F, at.y + (height - type.line) * .5F}, PaddockCol(colour),
                           text.data(), text.data() + text.size());
        };
        if (!lap) {
            cell(0, dkr::localisation::source("Lap"), kOlSoft);
            cell(time_column, dkr::localisation::source("This run"), kOlSoft);
            if (show_reference)
                cell(best_column, dkr::localisation::source("Previous best"), kOlSoft);
            if (previous)
                cell(change_column, dkr::localisation::source("Difference"), kOlSoft);
        } else {
            cell(0, std::to_string(lap), kOlInk);
            cell(time_column, RunClock(run.lap_times[lap - 1]), kOlCream);
            if (previous) {
                const auto best = previous->lap_times[lap - 1];
                if (show_reference)
                    cell(best_column, RunClock(best), kOlInk);
                const auto delta = std::int64_t(run.lap_times[lap - 1]) - best;
                cell(change_column, delta == 0 ? "Even" : FinishDifference(delta) + (delta > 0 ? " slower" : " faster"),
                     delta == 0  ? kOlSoft
                     : delta > 0 ? kOlAmber
                                 : kOlGoText);
            } else if (run.lap_times[lap - 1] == run.best_lap) {
                cell(width * .65F, dkr::localisation::source("Best lap"), kOlGoText);
            }
        }
        ImGui::Dummy({width, height});
    };
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0.F, 0.F});
    row(0, 26.F);
    for (unsigned lap = 1; lap <= run.lap_times.size(); ++lap)
        row(lap, 33.F);
    ImGui::PopStyleVar();
}

FinishAction DrawTrackFinish(float width, const LocalReplay& run, const LocalReplay* previous, bool retained,
                             bool ready) {
    const auto loss =
        previous ? dkr::library_ui::largest_lap_loss(run.lap_times, previous->lap_times) : dkr::library_ui::LapLoss{};
    FinishAction action;
    const bool summary = RunPreference(RunOption::FinishSummary);
    // The normal card has 18 px of padding on each side. Keep its original
    // breakpoint, but give the next Start Run row room on short displays.
    const bool compact = summary && width >= 780.F + 2.F * 18.F && ImGui::GetIO().DisplaySize.y < 960.F;
    DrawOlCard(
        width, OlPanelLook{},
        [&](float inner) {
            // The finish panel lives below the fixed tabs. At handheld heights,
            // leave the next start controls on screen until splits are requested.
            static bool expanded = false;
            const char* toggle = expanded ? "Hide splits" : "Show splits";
            const float toggle_width = OlButtonWidth(toggle);
            if (compact) {
                const float info_width = std::max(1.F, inner - toggle_width - 12.F);
                const auto text = "Last run  /  " + run.course + "  /  " + RunClock(run.time);
                ImGui::BeginGroup();
                OlParagraph(text, 17.F, kOlCream, info_width, true);
                OlText(run.racer + "  /  " + run.vehicle, 14.F, kOlSoft, info_width);
                ImGui::EndGroup();
                ImGui::SameLine(0.F, 12.F);
                if (OlButton(toggle, OlTone::Plain, toggle_width))
                    expanded = !expanded;
            }
            if (!compact || expanded) {
                const bool side_by_side = summary && inner >= 640.F;
                const float left = side_by_side ? std::clamp(inner * .42F, 268.F, 500.F) : inner;
                ImGui::BeginGroup();
                OlText("Last run   /   " + run.racer + "   /   " + run.vehicle, 15.F, kOlSoft, left);
                OlHeading(run.course, 28.F, kOlCream, left, 1.2F);
                if (summary) {
                    PaddockText(OlSignType(38.F, 1.2F), PaddockRgb(kOlInk), RunClock(run.time), left);
                    const auto delta = previous ? run.time - previous->time : 0;
                    const std::string verdict = !previous    ? "First recorded time"
                                                : delta == 0 ? "Matched your personal best"
                                                : delta > 0  ? FinishDifference(delta) + " off your best"
                                                             : "Personal best by " + FinishDifference(delta);
                    OlText(verdict, 18.F, delta > 0 ? kOlAmber : kOlGoText, left, true);
                }
                if (run.beat_ghost)
                    DrawRaceBadge("GHOST BEATEN", {.11F, .29F, .24F, 1.F});
                ImGui::EndGroup();
                if (summary) {
                    if (side_by_side)
                        ImGui::SameLine(0.F, 22.F);
                    ImGui::BeginGroup();
                    DrawFinishSplits(run, previous, loss.lap, side_by_side ? inner - left - 22.F : inner);
                    ImGui::EndGroup();
                }
            } else if (run.beat_ghost)
                DrawRaceBadge("GHOST BEATEN", {.11F, .29F, .24F, 1.F});
            if (!retained)
                OlText("Your replay retention setting kept the personal best.", 14.F, kOlSoft, inner);
            PaddockGap(8.F);
            {
                const OlDisabled busy(!ready);
                if (ready && std::exchange(g_focus_finish_action, false))
                    ImGui::SetKeyboardFocusHere();
                const char* race = previous ? "Race my best" : "Race this run";
                const float primary = std::min(inner, OlSectionTabWidth(race, 22.F) + 12.F);
                if (OlCta(race, OlCtaColour::Green, primary)) {
                    const auto& ghost = previous && (!retained || previous->time <= run.time) ? *previous : run;
                    action = {FinishAction::Race, ghost.file};
                }
                float used = primary;
                auto watch = [&](const std::string& label, unsigned lap) {
                    const float button = OlButtonWidth(label.c_str());
                    if (used + 8.F + button <= inner) {
                        ImGui::SameLine(0.F, 8.F);
                        used += 8.F + button;
                    } else {
                        used = button;
                    }
                    if (OlButton(label.c_str(), OlTone::Plain, std::min(inner, button), nullptr, 52.F))
                        action = {FinishAction::Watch, run.file, lap};
                };
                if (retained) {
                    if (loss.lap)
                        watch("Watch lap " + std::to_string(loss.lap), loss.lap);
                    watch("Watch Replay", 0);
                }
            }
            if (retained && RunPreference(RunOption::PostPrompt) && !g_leaderboard_layout_check)
                DrawReplayPosting(run, inner, true);
        },
        compact ? 10.F : 18.F);
    if (!compact)
        PaddockGap(8.F);
    return action;
}
