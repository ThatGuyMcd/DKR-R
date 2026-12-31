// The authenticated layout check supplies only a copy for presentation.
// No party, directory, voice or chat membership is created.
void PreviewLobby(dkr::runtime::netplay::SessionView& room, int step) {
    using namespace dkr::runtime::netplay;
    constexpr const char* names[] = {"Pit Crew", "LimeRush",   "Blue Skies", "DriftKing",
                                     "Acorn",    "Star Pilot", "Fast Lane",  "Tide Rider"};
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

void DrawGridTransferButton(float width, const OnlineFrame& frame) {
    if (!frame.view.host || !OlPartyActive() || OlManagedRoom() || OlPartyLive())
        return;
    const OlDisabled disabled(OlPartyChanging(frame) || frame.busy);
    if (OlButton("Host transfer", OlTone::Plain, width, "Choose a new player to host this lobby"))
        g_online_page.open_grid_transfer = true;
}

void DrawGridOptions(float width, const OnlineFrame& frame) {
    using namespace dkr::runtime::netplay;
    const auto& view = frame.view;
    const auto directory = dkr::online::view();
    OlHeading("Lobby options", 24.F, kOlCream, width);
    PaddockGap(8.F);
    OlParagraph(OlRulesLine(view.room.rules), 15.F, kOlSoft, width);
    if (!view.room.manifest.mod_manifest_hash.empty() && g_online_mod_sync) {
        const auto mods = g_online_mod_sync->snapshot();
        if (mods.manifest) {
            const auto count = [&](dkr::mods::online::Kind kind) {
                return std::count_if(mods.manifest->content.begin(), mods.manifest->content.end(),
                                     [&](const auto& item) { return item.kind == kind; });
            };
            using Kind = dkr::mods::online::Kind;
            OlParagraph(std::to_string(count(Kind::Track) + count(Kind::TrackLab)) + " tracks, " +
                            std::to_string(count(Kind::Character)) + " characters, " +
                            std::to_string(count(static_cast<Kind>(3))) + " vehicles, " +
                            std::to_string(mods.manifest->code.size()) + " Magic Codes.",
                        15.F, kOlGoText, width);
        }
        OlParagraph("Your offline mods and saves stay separate.", 14.F, kOlSoft, width);
    }
    PaddockGap(12.F);
    DrawOlLobbyToolbar(width, frame);
    if (OlHasTestResults(frame) && OlButton("View test results", OlTone::Plain, width))
        g_online_page.open_results = true;
    if (view.host && !OlManagedRoom()) {
        PaddockGap(10.F);
        DrawOlDirectoryVisibility(width, frame.busy || !directory || !directory->connected ||
                                             dkr::online::hosting_mode(&session()) != 2);
        bool locked = view.lobby_locked;
        if (OlSwitchRow("##grid-lock", "Lock lobby", "Prevents new players joining.", &locked, width, false,
                        OlPartyActive() ? OlPartyChanging(frame) : frame.busy)) {
            std::string error;
            if (!session().set_lobby_locked(locked, error))
                OlNotify(error);
        }
        DrawGridTransferButton(width, frame);
    }
    if (!view.host && directory && !directory->official_room.empty() && frame.launcher && !frame.busy &&
        !OlPartyWatching() && !OlPartyLive() && !view.launch_countdown_active &&
        OlButton("Switch to spectator", OlTone::Plain, width)) {
        WatchWhenRunning(directory->official_room, directory->account_generation);
        session().disconnect("Waiting to spectate this race.");
    }
    DrawOlPartySpectators(width, frame);
}

bool DrawCompactLobby(float width, const OnlineFrame& frame, bool launched) {
    const auto& view = frame.view;
    auto& state = g_online_page;
    const float height = ImGui::GetContentRegionAvail().y;
    if (width < 815.F || height < 420.F || view.connection_test_active || view.room.rules.development)
        return false;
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
    const std::string status = caption + (view.lobby_locked ? "  /  Locked" : "  /  Open") + "    " +
                               std::to_string(ready) + " of " + std::to_string(racers) + " ready";
    auto* draw = ImGui::GetWindowDrawList();
    PaddockFill(draw, origin, {origin.x + width, origin.y + 72.F}, PaddockRound(11.F), PaddockCol(0x09404B));
    const float actions = view.host ? 387.F : 210.F;
    const float title_width = width - actions - 83.F;
    draw->PushClipRect({origin.x + 11.F, origin.y}, {origin.x + width - 11.F, origin.y + 72.F}, true);
    for (float x = origin.x - 18.F; x < origin.x + width; x += 48.F)
        draw->AddLine({x, origin.y + 72.F}, {x + 48.F, origin.y}, PaddockCol(0x0A4B52), 17.F);
    draw->PopClipRect();
    PaddockFill(draw, {origin.x + 12.F, origin.y + 15.F}, {origin.x + 54.F, origin.y + 57.F}, PaddockRound(9.F),
                PaddockCol(0x0B5862));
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
    OlParagraphAt(draw, {code_x, origin.y + 30.F}, preview || g_online_hide_lobby_code ? "*****" : code, 19.F, kOlAmber,
                  114.F, true);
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
    // The live party card includes two lines of status above the race actions.
    const bool party_actions = OlPartyActive() && (launched || watching || g_ol_party.link.stopping);
    const float footer_height = party_actions ? 166.F : 90.F;
    const float body = height - (top - origin.y) - 9.F - footer_height;
    ImGui::SetCursorScreenPos({origin.x, top});
    const auto flags = ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NavFlattened;
    // The grid can grow while a save is syncing. Keep approval controls outside its scroll area.
    const float dock =
        requests && view.pending_joins.size() == 1 && body >= 390.F ? OlJoinDockHeight(grid, frame) : 0.F;
    ImGui::BeginChild(state.lobby_details ? "##grid-options" : "##seats", {grid, body - dock}, false, flags);
    const float inside = std::max(1.F, ImGui::GetContentRegionAvail().x - 3.F);
    if (state.lobby_details) {
        if (requests && dock == 0.F)
            DrawOlGate(inside, frame, true);
        DrawGridOptions(inside, frame);
    } else {
        const auto line = ImGui::GetCursorScreenPos();
        OlHeading(("Starting grid   " + std::to_string(racers) + " / " + std::to_string(maximum)).c_str(), 24.F,
                  kOlCream, inside);
        if (OlPartyActive())
            OlParagraphAt(draw, {line.x + inside - 124.F, line.y + 3.F},
                          std::to_string(OlWatchingCount()) + " watching", 14.F, kOlAmber, 124.F);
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
    }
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
    const auto voice_name = voice_width < 150.F                          ? "Voice"
                            : !voice_ok || voice.mode == dkr::voice::Off ? "Voice - Off"
                            : voice.mode == dkr::voice::Nearby           ? "Voice - Proximity"
                                                                         : "Voice - Race";
    const float button_y = footer + (party_actions ? 80.F : 18.F);
    ImGui::SetCursorScreenPos({origin.x, button_y});
    {
        const OlDisabled disabled(!voice_ok);
        if (OlButton(voice_name, OlTone::Plain, voice_width, "Race voice settings", 44.F) && voice_ok)
            ImGui::OpenPopup("##compact-voice");
    }
    if (ImGui::IsPopupOpen("##compact-voice")) {
        // Anchor the bottom edge every frame. Changing mode or microphone
        // controls can expand an already-open popup, including on Steam Deck.
        const auto* vp = ImGui::GetMainViewport();
        const float edge = std::min(button_y - 10.F, vp->WorkPos.y + vp->WorkSize.y - 14.F);
        const float popup_width = std::min(476.F, vp->WorkSize.x - 28.F);
        const float left =
            std::clamp(origin.x, vp->WorkPos.x + 14.F,
                       std::max(vp->WorkPos.x + 14.F, vp->WorkPos.x + vp->WorkSize.x - popup_width - 14.F));
        ImGui::SetNextWindowPos({left, edge}, ImGuiCond_Always, {0.F, 1.F});
        ImGui::SetNextWindowSizeConstraints({popup_width, 80.F},
                                            {popup_width, std::max(80.F, edge - vp->WorkPos.y - 14.F)});
        if (dkr::runtime::ui::begin_dialog_popup("##compact-voice")) {
            if (!voice_ok)
                ImGui::CloseCurrentPopup();
            else
                g_session_voice.lobby(std::min(430.F, ImGui::GetContentRegionAvail().x));
            ImGui::EndPopup();
        }
    }
    const float start_width = std::min(530.F, width - voice_width - 294.F);
    ImGui::SetCursorScreenPos({origin.x + width - start_width - 281.F, button_y});
    if (OlButton(view.host ? "Close lobby" : "Leave lobby", OlTone::Danger, 120.F, nullptr, 44.F)) {
        if (view.host)
            state.open_close = true;
        else
            dkr::runtime::netplay::session().disconnect("You left the online lobby.");
    }
    ImGui::SameLine(0.F, 8.F);
    if (OlButton(state.lobby_details ? "Back to grid" : "Lobby options", OlTone::Plain, 141.F,
                 state.lobby_details ? "Show the starting grid" : "Players, invites, rules and lobby controls", 44.F))
        state.lobby_details = !state.lobby_details;
    ImGui::SetCursorScreenPos({origin.x + width - start_width, footer});
    if (party_actions)
        DrawOlPartyStart(start_width, frame);
    else if (!launched)
        DrawOlStartBar(start_width, frame, true);
    else
        OlHeading("Race in progress", 21.F, kOlCream, start_width);
    DrawOlCountdown(origin, {origin.x + width, footer + 80.F}, frame);
    return true;
}
