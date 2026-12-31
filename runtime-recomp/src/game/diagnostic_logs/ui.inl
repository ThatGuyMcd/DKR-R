// Included inside the launcher's UI namespace beside the existing Support actions.
#if defined(_WIN32) || (defined(__linux__) && !defined(__ANDROID__))
void DrawManualLogs(float width) {
    using namespace dkr::diagnostics;
    using Backend = dkr::store::ManualLogs;
    // Construct the service first so it outlives the last delivery worker.
    static Panel panel = [] {
        (void)dkr::store::service();
        return Panel(DKR_RELEASE_VERSION, Backend::platform(), Backend::post, Backend::enabled());
    }();
    auto& flow = panel.session;
    constexpr auto dialog = "##manual-diagnostic-logs";
    const bool compact = width < 570.F;
    const float button = compact ? width : 264.F;
    if (DetailRaceButton(Panel::title, button)) {
        flow.open(dkr::runtime::support::log_directory(), Backend::current());
        ImGui::OpenPopup(dialog);
    }
    if (!compact) {
        ImGui::SameLine(0.F, 14.F);
        DetailText("Choose what to share with support.", width - button - 14.F, kSetMuted, 0.F);
    }
    PaddockGap(12.F);
    if (!ImGui::IsPopupOpen(dialog)) {
        if (flow.stage != Stage::Closed) {
            flow.poll(Backend::current());
            flow.close();
        }
        return;
    }
    if (!BeginSettingsDialog(dialog, Panel::title, 800.F))
        return;
    const auto account = Backend::current();
    flow.poll(account);
    const auto stage = flow.stage;
    const float inner = SettingsDialogInner();
    const float body = std::clamp(ImGui::GetIO().DisplaySize.y - 448.F, 96.F, 370.F);
    const bool back_key =
        ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false);
    static Stage previous = Stage::Closed;
    const bool changed = previous != stage || ImGui::IsWindowAppearing();
    previous = stage;
    ImGui::PushID(int(stage));
    if (stage == Stage::Select) {
        DetailHeading(panel.enabled ? "1 / 3    Choose sessions" : "1 / 2    Choose sessions", inner, kSetWarm);
        DetailText("Choose the current, previous or one earlier session. Times are local.", inner, kSetMuted);
        if (flow.entries.empty()) {
            DetailText(flow.message.empty() ? "No readable DKR-R session logs were found." : flow.message, inner);
        } else {
            const float rows = std::min(body, 28.F + 44.F * float(flow.entries.size()));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {16.F, 12.F});
            if (ImGui::BeginChild("##sessions", {inner, rows}, true)) {
                if (changed)
                    ImGui::SetScrollY(0.F);
                for (std::size_t i = 0; i < flow.entries.size(); ++i) {
                    auto& file = flow.entries[i];
                    bool selected = file.selected;
                    ImGui::PushID(int(i));
                    if (SettingsCheck("##pick", file.label, &selected, ImGui::GetContentRegionAvail().x))
                        flow.toggle(i);
                    ImGui::PopID();
                }
            }
            ImGui::EndChild();
            ImGui::PopStyleVar();
            PaddockGap(12.F);
            DetailText(flow.message.empty()
                           ? "Only technical events and counters appear in the preview. Nothing has been sent."
                           : flow.message,
                       inner, flow.message.empty() ? kSetMuted : kSetWarm);
        }
    } else if (stage == Stage::Preview) {
        const auto& report = flow.preview;
        DetailHeading(panel.enabled ? "2 / 3    Check the report" : "2 / 2    Check the report", inner, kSetWarm);
        const char* platform = report.platform == "steamdeck" ? "Steam Deck"
                               : report.platform == "windows" ? "Windows"
                                                              : "Linux";
        DetailText("DKR-R " + report.version + "   /   " + platform + "   /   " + std::to_string(report.body.size()) +
                       " bytes including the report reference",
                   inner);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {16.F, 14.F});
        if (ImGui::BeginChild("##preview", {inner, body}, true)) {
            if (changed)
                ImGui::SetScrollY(0.F);
            ImGui::PushTextWrapPos(0.F);
            for (const auto& log : report.logs) {
                DetailHeading(log.name, ImGui::GetContentRegionAvail().x, kSetWarm, 4.F);
                DetailText(std::to_string(log.omitted) + (log.omitted == 1 ? " line omitted" : " lines omitted") +
                               (log.cropped ? "   /   Older content trimmed" : ""),
                           ImGui::GetContentRegionAvail().x, kSetMuted, 6.F);
                ImGui::PushFont(PaddockMono(16.F).font);
                ImGui::TextUnformatted(log.text.data(), log.text.data() + log.text.size());
                ImGui::PopFont();
                if (&log != &report.logs.back())
                    PaddockGap(16.F);
            }
            ImGui::PopTextWrapPos();
        }
        ImGui::EndChild();
        ImGui::PopStyleVar();
        PaddockGap(12.F);
        if (!panel.enabled)
            DetailText("Preview only. The support service is not enabled in this build.", inner, kSetWarm);
        else if (!account)
            DetailText("Sign in with Discord on the Play page, then reopen this report to send it.", inner, kSetWarm);
        else
            DetailText("Check the text above. No crash dumps, saves or ROMs are included.", inner, kSetMuted);
    } else if (stage == Stage::Confirm) {
        DetailHeading("3 / 3    Send the reviewed report?", inner, kSetWarm);
        DetailText("Your signed-in account will submit the previewed logs to DKR-R staff in the private "
                   "#dkr-logs-and-crashdumps Discord channel.",
                   inner);
        DetailText("The service schedules deletion after 7 days. Staff may keep copies. Sending this report does "
                   "not change your automatic crash settings.",
                   inner);
        DetailText("Only send if you are comfortable sharing this report. Back returns to the preview.", inner,
                   kSetMuted);
    } else if (stage == Stage::Sent) {
        DetailHeading("Report received", inner, 0x81E3AE);
        DetailText("Give this report ID to the staff member who asked for your logs.", inner);
        ImGui::PushFont(PaddockMono(16.F).font);
        ImGui::TextWrapped("%s", flow.message.c_str());
        ImGui::PopFont();
        PaddockGap(12.F);
        if (DetailRaceButton("Copy report ID", std::min(inner, 280.F)))
            ImGui::SetClipboardText(flow.message.c_str());
        PaddockGap(12.F);
    } else if (stage == Stage::Failed) {
        DetailHeading("Report not confirmed", inner, kSetWarm);
        DetailText(flow.message, inner);
        if (flow.retry)
            DetailText("Retry uses the same report and reference. No automatic retries.", inner, kSetMuted);
    } else if (flow.busy()) {
        const unsigned value = flow.progress.load();
        DetailText(flow.cancelling           ? "Cancelling..."
                   : stage == Stage::Listing ? "Finding your session logs..."
                   : stage == Stage::Reading ? "Preparing a private preview..."
                   : value >= 100            ? "Waiting for a staff delivery receipt..."
                                             : "Sending the approved report...",
                   inner);
        if (stage == Stage::Sending) {
            ImGui::ProgressBar(float(value) / 100.F, {inner, 16.F});
            PaddockGap(12.F);
            DetailText("Cancel stops the request. A report already delivered cannot be recalled here.", inner,
                       kSetMuted);
        }
    }
    const auto* next = panel.action(account);
    const float cell = next ? (inner - 12.F) * .5F : inner;
    if (changed)
        ImGui::SetKeyboardFocusHere();
    const bool back = DetailRaceButton(
        flow.busy()                                                                                          ? "Cancel"
        : stage == Stage::Sent || stage == Stage::Select || (stage == Stage::Failed && flow.entries.empty()) ? "Close"
                                                                                                             : "Back",
        cell, 0x0A6EA1, flow.cancelling);
    if (next) {
        ImGui::SameLine(0.F, 12.F);
        if (DetailRaceButton(next, cell, 0x13705C) && !back_key && !back)
            panel.activate(account);
    }
    if ((back || back_key) && !flow.cancelling)
        flow.back();
    ImGui::PopID();
    if (flow.stage == Stage::Closed)
        ImGui::CloseCurrentPopup();
    EndSettingsDialog();
}
#endif
