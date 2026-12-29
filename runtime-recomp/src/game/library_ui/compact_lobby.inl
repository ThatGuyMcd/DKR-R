// The authenticated layout check supplies only a copy for presentation.
// No party, directory, voice or chat membership is created.
void PreviewLobby(dkr::runtime::netplay::SessionView& room, int step) {
    using namespace dkr::runtime::netplay;
    constexpr const char* names[] = {"Pit Crew", "LimeRush", "Blue Skies", "DriftKing",
                                     "Acorn", "Star Pilot", "Fast Lane", "Tide Rider"};
    room.host = step != 2;
    room.state = room.host ? ConnectionState::Hosting : ConnectionState::Lobby;
    room.local_slot = room.host ? 0 : 1;
    room.room.name = "DKR-R Grand Prix";
    room.room.rules.maximum_players = 8;
    room.room.visibility = Visibility::Public;
    room.local_online_save_ready = true;
    const int count = step == 1 ? 8 : 6;
    for (int i = 0; i < count; ++i) {
        auto& racer = room.room.players[i];
        racer.slot = i;
        racer.display_name = names[i];
        racer.peer_id = "sample-" + std::to_string(i);
        racer.occupied = racer.compatible = room.online_save_ready[i] = true;
        racer.host = i == 0;
        racer.ready = i != room.local_slot;
    }
    if (step == 3)
        room.pending_joins.push_back({1, "Kite", true, {}, false});
}

bool DrawCompactLobby(float width, const OnlineFrame& frame, bool launched) {
    const auto& view = frame.view;
    auto& state = g_online_page;
    const float height = ImGui::GetContentRegionAvail().y;
    if (width < 815.F || height < 420.F || view.connection_test_active || view.room.rules.development)
        return false;
    if (state.lobby_details) {
        if (OlButton("Back to starting grid", OlTone::Strong)) {
            state.lobby_details = false;
            ImGui::SetScrollY(0.F);
        }
        PaddockGap(10.F);
        return false;
    }
    state.quick_lobby = true;
    const auto origin = ImGui::GetCursorScreenPos();
    const auto maximum = std::clamp<int>(view.room.rules.maximum_players, 2, int(view.room.players.size()));
    int racers = 0, ready = 0;
    for (int i = 0; i < maximum; ++i) {
        const auto& player = view.room.players[i];
        if (player.occupied) {
            ++racers;
            ready += player.ready ? 1 : 0;
        }
    }
    const bool preview = CompactLayoutStep() >= 0;
    const bool watching = OlPartyWatching();
    const std::string caption = watching ? "Watching" : view.host ? "Hosting" : "Joined";
    const std::string status = caption + (view.lobby_locked ? "  /  Locked" : "  /  Open") +
                               "    " + std::to_string(ready) + " of " + std::to_string(racers) + " ready";
    auto* draw = ImGui::GetWindowDrawList();
    PaddockFill(draw, origin, {origin.x + width, origin.y + 72.F}, PaddockRound(11.F), PaddockCol(0x09404B));
    const float actions = view.host ? 387.F : 210.F;
    const float title_width = width - actions - 83.F;
    draw->PushClipRect({origin.x + 11.F, origin.y}, {origin.x + width - 11.F, origin.y + 72.F}, true);
    for (float x = origin.x - 18.F; x < origin.x + width; x += 48.F)
        draw->AddLine({x, origin.y + 72.F}, {x + 48.F, origin.y}, PaddockCol(0x0A4B52), 17.F);
    draw->PopClipRect();
    PaddockFill(draw, {origin.x + 12.F, origin.y + 15.F}, {origin.x + 54.F, origin.y + 57.F},
                PaddockRound(9.F), PaddockCol(0x0B5862));
    OlRoomFlag(draw, {origin.x + 25.F, origin.y + 26.F}, 0x56E1C9);
    const auto font = OlRead(19.F, true, 1.2F);
    const std::string title = view.room.name.empty() ? "Online lobby" : view.room.name;
    const auto short_title = PaddockEllipsize(font, title, title_width);
    PaddockDrawRun(draw, font, {origin.x + 66.F, origin.y + 11.F}, PaddockCol(kOlCream), short_title.data(),
                    short_title.data() + short_title.size());
    OlParagraphAt(draw, {origin.x + 66.F, origin.y + 39.F}, status, 14.F, kOlGoText, title_width);
    const float code_x = origin.x + width - actions;
    const auto code = NormalizeOnlineInvite(view.invite).substr(0U, 5U);
    OlParagraphAt(draw, {code_x, origin.y + 10.F}, "LOBBY CODE", 12.F, kOlSoft, 114.F, true);
    OlParagraphAt(draw, {code_x, origin.y + 30.F}, preview || g_online_hide_lobby_code ? "*****" : code,
                  19.F, kOlAmber, 114.F, true);
    ImGui::SetCursorScreenPos({code_x + 116.F, origin.y + 15.F});
    if (OlButton(g_online_hide_lobby_code || preview ? "Show" : "Hide", OlTone::Plain, 70.F)) {
        g_online_hide_lobby_code = !g_online_hide_lobby_code;
        g_ol_toast.text = OnlineTextForDisplay(g_ol_toast.text);
        SaveSettings();
    }
    if (view.host) {
        ImGui::SameLine(0.F, 8.F);
        if (OlButton("Copy code", OlTone::Plain, 93.F) && CopyOnlineInviteToClipboard(view.invite))
            OlNotify("Lobby code copied.");
        ImGui::SameLine(0.F, 8.F);
        if (OlButton("Invite", OlTone::Strong, 80.F))
            g_open_host_friend_invites = true;
    }
    const float top = origin.y + 84.F;
    const bool requests = view.host && !view.pending_joins.empty();
    const float reserved = requests && width >= 896.F ? 570.F : 514.F;
    const float chat = std::clamp(std::floor(width * .432F), 300.F, std::min(700.F, width - reserved));
    const float grid = width - chat - 14.F;
    const float body = std::max(210.F, height - 183.F);
    ImGui::SetCursorScreenPos({origin.x, top});
    const auto flags = ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NavFlattened;
    // The grid can grow while a save is syncing. Keep approval controls outside its scroll area.
    const float dock = requests && view.pending_joins.size() == 1 && body >= 390.F
                           ? OlJoinDockHeight(grid, frame)
                           : 0.F;
    ImGui::BeginChild("##seats", {grid, body - dock}, false, flags);
    const float inside = std::max(1.F, ImGui::GetContentRegionAvail().x - 3.F);
    const auto line = ImGui::GetCursorScreenPos();
    OlHeading(("Starting grid   " + std::to_string(racers) + " / " + std::to_string(maximum)).c_str(),
              24.F, kOlCream, inside);
    if (OlPartyActive())
        OlParagraphAt(draw, {line.x + inside - 124.F, line.y + 3.F}, std::to_string(OlPartySpectators()) + " watching",
                      14.F, kOlAmber, 124.F);
    PaddockGap(7.F);
    if (requests && dock == 0.F) {
        DrawOlGate(inside, frame, true);
        PaddockGap(5.F);
    }
    DrawOlGrid(inside, frame, true);
    if (racers > dkr::runtime::netplay::minigames::kSeats)
        OlParagraph(dkr::runtime::netplay::minigames::kLobbyNotice, 13.F, kOlSoft, inside);
    if (!view.room.manifest.mod_manifest_hash.empty())
        OlParagraph("This lobby uses mods. Open Lobby options for details.", 13.F, kOlAmber, inside);
    ImGui::EndChild();
    if (dock > 0.F) {
        ImGui::SetCursorScreenPos({origin.x, top + body - dock + 4.F});
        DrawOlGate(grid, frame, true);
    }
    ImGui::SetCursorScreenPos({origin.x + grid + 14.F, top});
    ImGui::BeginChild("##messages-panel", {chat, body}, false, flags);
    DrawSessionChatPanel(ImGui::GetContentRegionAvail().x - 4.F, false, body);
    ImGui::EndChild();
    const float footer = top + body + 9.F;
    const auto voice = dkr::voice::room.view(dkr::voice::Clock::now());
    const bool voice_ok = voice.local < dkr::voice::Seats && !watching && !preview;
    // Reserve 390 px plus 32 px of padding for the host's two primary actions.
    const float voice_width = std::clamp(width - 720.F, 90.F, 170.F);
    const auto voice_name = voice_width < 150.F ? "Voice"
                            : !voice_ok || voice.mode == dkr::voice::Off ? "Voice - Off"
                            : voice.mode == dkr::voice::Nearby         ? "Voice - Proximity"
                                                                       : "Voice - Race";
    ImGui::SetCursorScreenPos({origin.x, footer + 18.F});
    {
        const OlDisabled disabled(!voice_ok);
        if (OlButton(voice_name, OlTone::Plain, voice_width, "Race voice settings", 44.F) && voice_ok)
            ImGui::OpenPopup("##compact-voice");
    }
    if (ImGui::IsPopupOpen("##compact-voice")) {
        const auto size = ImGui::GetIO().DisplaySize;
        ImGui::SetNextWindowSizeConstraints({std::min(395.F, width), 80.F},
                                            {std::min(500.F, width), std::max(100.F, size.y - 60.F)});
        if (dkr::runtime::ui::begin_dialog_popup("##compact-voice")) {
            if (!voice_ok)
                ImGui::CloseCurrentPopup();
            else
                g_session_voice.lobby(std::min(430.F, width - 40.F));
            ImGui::EndPopup();
        }
    }
    const float start_width = std::min(530.F, width - voice_width - 294.F);
    ImGui::SetCursorScreenPos({origin.x + width - start_width - 281.F, footer + 18.F});
    if (OlButton(view.host ? "Close lobby" : "Leave lobby", OlTone::Danger, 120.F, nullptr, 44.F)) {
        if (view.host)
            state.open_close = true;
        else
            dkr::runtime::netplay::session().disconnect("You left the online lobby.");
    }
    ImGui::SameLine(0.F, 8.F);
    if (OlButton("Lobby options", OlTone::Plain, 141.F, "Voice, players, invites, rules and lobby controls", 44.F))
        state.lobby_details = true;
    ImGui::SetCursorScreenPos({origin.x + width - start_width, footer});
    if (OlPartyActive() && (launched || watching || g_ol_party.link.stopping))
        DrawOlPartyStart(start_width, frame);
    else if (!launched)
        DrawOlStartBar(start_width, frame, true);
    else
        OlHeading("Race in progress", 21.F, kOlCream, start_width);
    DrawOlCountdown(origin, {origin.x + width, footer + 80.F}, frame);
    return true;
}
