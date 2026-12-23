// Uses the retained launcher's native controls, cards, fonts and focus handling.
bool g_directory_friends_view = false;
std::string g_directory_website_lobby;
unsigned g_classic_requested_lobby = 0;
dkr::online::Clock::time_point g_classic_request_deadline{};
const char* DirectoryPhase(const std::string& phase) {
    if (phase == "offline")
        return "Unavailable";
    if (phase == "starting")
        return "Starting";
    if (phase == "testing")
        return "Testing connection";
    if (phase == "loading")
        return "Loading";
    if (phase == "racing")
        return "Racing";
    if (phase == "returning")
        return "Returning to lobby";
    return "Waiting";
}
void DrawOlDirectoryAccount(float inner) {
    const auto online = dkr::online::view();
    const auto account = dkr::store::service().view();
    if (!online->signed_in) {
        OlParagraph("Sign in with Discord for public lobbies.", 14.F, kOlSoft, inner);
        PaddockGap(8.F);
        if (account->signing_in) {
            if (OlButton("Cancel sign-in", OlTone::Plain, inner))
                dkr::store::service().cancel_login();
        } else if (OlButton("Sign in with Discord", OlTone::Go, inner)) {
            dkr::online::connect(true);
            dkr::store::service().login();
        }
        bool remember = account->remember;
#ifdef _WIN32
        const bool secure_remember = true;
#else
        const bool secure_remember = true;
#endif
        if (secure_remember) {
            PaddockGap(8.F);
            if (OlSwitchRow(
                    "##directory-remember", "Keep me signed in",
                    "Uses the system credential store when available. Linux without a keyring saves a file readable only by your Linux user.",
                    &remember, inner, false))
                dkr::store::service().remember(remember);
        } else
            OlParagraph("Session-only sign-in. A desktop keyring is unavailable.", 12.5F, kOlSoft, inner);
        if (account->signing_in) {
            PaddockGap(8.F);
            OlParagraph(account->status, 12.5F, kOlSoft, inner);
        }
        if (!account->error.empty()) {
            PaddockGap(8.F);
            OlParagraph(account->error, 12.5F, kOlError, inner);
        }
    } else if (online->enabled && online->connected) {
        if (OlButton("Disconnect Online", OlTone::Plain, inner))
            dkr::online::connect(false);
    } else if (online->enabled) {
        if (OlButton("Reconnect Online", OlTone::Go, inner))
            dkr::online::connect(true);
    } else if (OlButton("Connect Online", OlTone::Go, inner))
        dkr::online::connect(true);
    if (online->signed_in && account->status == "Signed in with Discord." && !account->error.empty()) {
        PaddockGap(8.F);
        OlParagraph(account->error, 12.5F, kOlError, inner);
    }
    if (!online->error.empty()) {
        PaddockGap(8.F);
        OlParagraph(online->error, 12.5F, kOlError, inner);
    }
    if (online->joining) {
        PaddockGap(8.F);
        if (online->official_grid)
            OlParagraph(online->official_grid->placing ? "Preparing the official lobby..."
                                                       : "Check the starting grid in Open lobbies.",
                        14.F, kOlSoft, inner);
        else
            OlParagraph("Contacting the host...", 14.F, kOlSoft, inner);
        if ((!online->official_grid || !online->official_grid->placing) && OlButton("Cancel join"))
            dkr::online::cancel_join();
    }
}
const char* DirectoryVisibilityNote() {
    return dkr::online::view()->public_desired ? "Visible worldwide to signed-in players."
                                               : "Unlisted. Friends or a lobby code are required.";
}
float DirectoryVisibilityHeight(float width) {
    return OlParagraphHeight("Lobby visibility", 14.F, width, true, 1.4F) + 6.F + 44.F + 8.F +
           OlParagraphHeight(DirectoryVisibilityNote(), 15.F, width) + 10.F;
}
void DrawOlDirectoryVisibility(float width, bool disabled) {
    const auto snapshot = dkr::online::view();
    int value = snapshot->public_desired ? 1 : 0;
    {
        const OlDisabled locked(disabled);
        if (OlSelect("directory-visibility", "Lobby visibility", &value, {"Private", "Public"}, width)) {
            if (value && dkr::runtime::netplay::friend_service().appear_offline())
                OlNotify("Turn off Appear offline before publishing a public lobby.");
            else
                dkr::online::visibility(value != 0);
        }
    }
    PaddockGap(8.F);
    OlParagraph(DirectoryVisibilityNote(), 15.F, kOlSoft, width);
    PaddockGap(10.F);
}
void DrawOlPublicLobbies(float width, const OnlineFrame& frame) {
    const auto snapshot = dkr::online::view();
    // The expanded launcher sends only a number. Re-resolve it in this
    // directory and use the same racer request as the normal lobby card.
    if (!frame.launcher || frame.active || frame.busy || snapshot->joining)
        g_classic_requested_lobby = 0;
    if (g_classic_requested_lobby) {
        const auto title = "Compatibility Mode  |  Public Lobby " + std::to_string(g_classic_requested_lobby);
        if (dkr::online::Clock::now() >= g_classic_request_deadline) {
            g_classic_requested_lobby = 0;
            OlNotify(title + " timed out. Choose a lobby to try again.");
        } else if (!snapshot->signed_in || !snapshot->connected || !frame.rom_ready ||
                   g_online_mod_selected_rom.empty() || snapshot->rooms.empty()) {
            DrawOlFeature(width, title.c_str(), "Up to 4 racers", [&](float inner) {
                const char* hint = "Checking the Compatibility Mode lobby...";
                if (!snapshot->signed_in)
                    hint = "Sign in with Discord to continue.";
                else if (!snapshot->connected)
                    hint = "Connect to DKR-R Online to continue.";
                else if (!frame.rom_ready || g_online_mod_selected_rom.empty())
                    hint = "Select a supported US ROM to continue.";
                OlParagraph(hint, 15.F, kOlSoft, inner);
                if (OlButton("Cancel join", OlTone::Plain, inner))
                    g_classic_requested_lobby = 0;
            });
            return;
        } else {
            const unsigned number = std::exchange(g_classic_requested_lobby, 0U);
            const auto room = std::find_if(snapshot->rooms.begin(), snapshot->rooms.end(),
                                           [number](const auto& entry) { return entry.official == number; });
            const auto id = dkr::runtime::rom::revision_id(g_online_mod_identity.revision);
            if (room == snapshot->rooms.end() || room->id != "official-" + std::to_string(number) ||
                room->max_racers != 4 || room->locked || room->phase == "offline" ||
                room->compatibility != dkr::online::compatibility() ||
                (!(room->can_join && room->phase == "waiting" && room->racers < 4) && !room->can_queue)) {
                OlNotify(title + " is unavailable. Choose another lobby.");
            } else if ((id != "dkr.us.v77" && id != "dkr.us.v80") ||
                       (!room->revision.empty() && room->revision != id.substr(4))) {
                OlNotify(title + " requires a matching US ROM.");
            } else {
                dkr::online::request_join(room->id, {}, false, {}, std::string(id.substr(4)));
                return;
            }
        }
    }
    if (snapshot->joining && snapshot->official_grid) {
        const auto& grid = *snapshot->official_grid;
        DrawOlFeature(
            width, "Official starting grid", "Ready up to race. The server location is chosen for the group.",
            [&](float inner) {
                PaddockGap(14.F);
                const auto room = std::find_if(snapshot->rooms.begin(), snapshot->rooms.end(),
                                               [&](const auto& entry) { return entry.id == snapshot->official_room; });
                OlParagraph((room != snapshot->rooms.end() ? room->title : snapshot->official_room) + "  |  " +
                                std::to_string(grid.players.size()) + " / 4 racers",
                            16.F, kOlCream, inner);
                bool ready = false;
                for (const auto& player : grid.players) {
                    PaddockGap(10.F);
                    if (player.local)
                        ready = player.ready;
                    OlParagraph(player.name + (player.local ? " (You)" : "") +
                                    (player.ready ? "  |  Ready" : "  |  Waiting"),
                                16.F, player.ready ? kOlGoText : kOlSoft, inner);
                }
                PaddockGap(16.F);
                if (grid.placing) {
                    OlParagraph("Choosing the server and starting the lobby...", 15.F, kOlAmber, inner);
                    return;
                }
                const auto remaining =
                    std::chrono::duration_cast<std::chrono::milliseconds>(grid.deadline - dkr::online::Clock::now())
                        .count();
                const auto profile = dkr::runtime::platform::online_input_profile();
                const bool input = dkr::runtime::platform::player_controller_status(profile).connected ||
                                   dkr::runtime::input::keyboard_player() == static_cast<int>(profile);
                if (grid.next_race)
                    OlParagraph("Your Compatibility Mode race starts after the current race ends.", 15.F, kOlAmber, inner);
                else if (!ready && !input)
                    OlParagraph("Connect a controller or assign a keyboard before readying.", 15.F, kOlError, inner);
                else if (remaining > 0)
                    OlParagraph("Starting in " + std::to_string((remaining + 999) / 1000) + " s", 15.F, kOlAmber,
                                inner);
                else
                    OlParagraph(grid.players.size() < 2 ? "Waiting for another racer."
                                                        : "Waiting for racers to ready up.",
                                15.F, kOlSoft, inner);
                PaddockGap(12.F);
                if (OlCta(ready ? "CANCEL READY" : "READY TO RACE", ready ? OlCtaColour::Blue : OlCtaColour::Green,
                          inner, !ready && (!input || !frame.rom_ready || frame.active)))
                    dkr::online::official_ready(grid.id, !ready);
                PaddockGap(10.F);
                if (OlButton("Leave grid", OlTone::Plain, inner))
                    dkr::online::cancel_join();
            });
        return;
    }
    DrawOlFeature(width, "Public lobbies", "Find players worldwide. The host still approves entry.", [&](float inner) {
        if (!snapshot->connected) {
            OlParagraph(snapshot->status, 15.F, kOlSoft, inner);
            return;
        }
        if (OlButton("Find lobby from website")) {
            constexpr std::string_view prefix = "https://positron-portal.com/dkr-r/#lobby=";
            const char* clipboard = ImGui::GetClipboardText();
            const std::string_view link = clipboard != nullptr ? clipboard : "";
            const auto id = link.starts_with(prefix) ? link.substr(prefix.size()) : std::string_view{};
            const bool valid = id.size() == 32 && std::all_of(id.begin(), id.end(), [](char ch) {
                                   return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f');
                               });
            if (valid)
                g_directory_website_lobby = id;
            else
                OlNotify("Copy a public lobby link from the DKR-R website first.");
        }
        if (!g_directory_website_lobby.empty()) {
            if (OlButton("Show all public lobbies"))
                g_directory_website_lobby.clear();
            const bool found = std::any_of(snapshot->rooms.begin(), snapshot->rooms.end(),
                                           [](const auto& room) { return room.id == g_directory_website_lobby; });
            if (!g_directory_website_lobby.empty() && !found) {
                PaddockGap(8.F);
                OlParagraph("This lobby is no longer public or available.", 15.F, kOlSoft, inner);
                return;
            }
        }
        if (snapshot->rooms.empty()) {
            OlParagraph("No public lobbies are available. Create a lobby and choose Public to host one.", 15.F, kOlSoft,
                        inner);
            return;
        }
        const auto& entries = snapshot->rooms;
        const bool official = !entries.empty() && entries.front().official;
        std::string revision;
        if (official && frame.rom_ready && !g_online_mod_selected_rom.empty()) {
            const auto id =
                dkr::runtime::rom::revision_id(dkr::runtime::rom::inspect(g_online_mod_selected_rom).revision);
            if (id == "dkr.us.v77" || id == "dkr.us.v80")
                revision = id.substr(4);
        }
        if (official && frame.launcher && !revision.empty() && !frame.active && !snapshot->joining &&
            g_directory_website_lobby.empty()) {
            const dkr::online::Room* best = nullptr;
            for (const auto& row : entries) {
                if (row.official && row.can_join && !row.locked && row.phase == "waiting" &&
                    (row.revision.empty() || row.revision == revision) &&
                    row.compatibility == dkr::online::compatibility() && (!best || row.racers > best->racers))
                    best = &row;
            }
            if (best && OlButton("Quick Race", OlTone::Go, inner))
                dkr::online::request_join(best->id, {}, false, {}, revision);
        }
        for (const auto& lobby : entries) {
            if (!g_directory_website_lobby.empty() && lobby.id != g_directory_website_lobby)
                continue;
            const bool compatible = lobby.compatibility == dkr::online::compatibility();
            const bool can_join =
                frame.launcher && frame.rom_ready && !frame.active && !snapshot->joining && compatible;
            OlRoom room;
            room.id = "public-" + lobby.id;
            room.title = lobby.title;
            room.tag = DirectoryPhase(lobby.phase);
            room.summary = std::to_string(lobby.racers) + " / " + std::to_string(lobby.max_racers) + " racers";
            if (lobby.max_spectators)
                room.summary += "  |  " + std::to_string(lobby.spectators) + " / " +
                                std::to_string(lobby.max_spectators) + " spectators";
            room.note = "Hosted by " + lobby.host;
            if (!compatible)
                room.error = "A different DKR-R network build is required.";
            else if (lobby.locked)
                room.note += ". The lobby is locked.";
            else if (lobby.phase == "racing" && lobby.can_spectate)
                room.note += ". Spectator places are available.";
            else if (lobby.phase != "waiting")
                room.note += ". Joining is paused while the lobby changes state.";
            const bool watch = !lobby.can_join && lobby.can_spectate;
            room.action = watch ? "Spectate" : "Request to join";
            room.action_disabled = !can_join || (!lobby.can_join && !lobby.can_spectate);
            if (can_join && lobby.can_join && lobby.can_spectate)
                room.secondary = "Spectate";
            if (lobby.official) {
                room.note = lobby.region + "  |  " + (lobby.revision.empty() ? "Any supported US ROM" : lobby.revision);
                if (!lobby.track.empty())
                    room.note += "  |  " + lobby.track;
                if (lobby.median_rtt_ms)
                    room.note += "  |  Racers' median ping " + std::to_string(lobby.median_rtt_ms) + " ms";
                if (lobby.queued)
                    room.summary += "  |  " + std::to_string(lobby.queued) + " queued";
                const bool mismatch = revision.empty() || (!lobby.revision.empty() && revision != lobby.revision);
                if (mismatch && compatible)
                    room.error = "Select a matching US ROM to enter this race.";
                room.action = lobby.can_join ? "Join race" : lobby.can_queue ? "Join queue" : "Unavailable";
                room.action_disabled = !can_join || mismatch || lobby.locked || (!lobby.can_join && !lobby.can_queue);
            }
            PaddockGap(16.F);
            const auto pressed = DrawOlRoom(room, inner);
            if (pressed == OlRoomPress::Action || pressed == OlRoomPress::Secondary)
                dkr::online::request_join(lobby.id, {}, (!lobby.official && watch) || pressed == OlRoomPress::Secondary,
                                          {}, lobby.official ? revision : std::string{});
        }
    });
}
