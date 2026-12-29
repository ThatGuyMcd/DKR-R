// Uses the retained launcher's native controls, cards, fonts and focus handling.
bool g_directory_friends_view = false;
std::string g_directory_website_lobby;
// Pre-race spectators wait locally for a confirmed race. Never present
// them as a ready driver, consume a controller, or bypass pack review.
struct WatchStart {
    std::string room;
    unsigned account;
    dkr::online::Clock::time_point until;
};
std::optional<WatchStart> g_watch_start;
void WatchWhenRunning(const std::string& room, unsigned account) {
    g_watch_start = WatchStart{room, account, dkr::online::Clock::now() + std::chrono::minutes(3)};
}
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
        } else if (OlButton("Sign in with Discord", OlTone::Join, inner, nullptr, 46.F)) {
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
    const auto directory = dkr::online::view();
    if (!directory->public_desired)
        return "Unlisted. Invite friends or share the 5-character lobby code.";
    if (!directory->signed_in || !directory->connected)
        return "Sign in and connect to publish your lobby.";
    return "Signed-in players worldwide can find your lobby and ask to join.";
}
float DirectoryVisibilityHeight(float width) {
    return OlParagraphHeight("Lobby visibility", 14.F, width, true, 1.4F) + 6.F + 44.F + 8.F +
           OlParagraphHeight(DirectoryVisibilityNote(), 15.F, width) + 10.F;
}
void DrawOlDirectoryVisibility(float width, bool disabled, bool compact = false) {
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
    if (!compact) {
        PaddockGap(8.F);
        OlParagraph(DirectoryVisibilityNote(), 15.F, kOlSoft, width);
    }
    PaddockGap(10.F);
}
// The old and new simulations must never share a socket. Only launch a
// companion from the local release. Pass only a validated official number.
static unsigned g_classic_lobby = 0;
static std::uint64_t g_classic_generation = 0;
static bool StartClassicCompanion(unsigned lobby) {
    if (lobby < 1 || lobby > 3)
        return false;
#if defined(_WIN32) || (defined(__linux__) && !defined(__ANDROID__) && !defined(__EMSCRIPTEN__))
    try {
#ifdef _WIN32
        const auto root = dkr::runtime::portable::application_directory() / "Classic";
#else
        // Derive the private runtime from the actual mapped executable. Never
        // search next to a downloaded AppImage or use a path sent by a peer.
        const auto self = std::filesystem::read_symlink("/proc/self/exe");
        const auto root = self.parent_path().parent_path() / "lib/dkr-r/classic";
#endif
        if (!root.is_absolute())
            return false;
        dkr::updates::require_private_tree(root);
        const auto verify = [&](const char* name, const char* digest) {
            if (dkr::updates::hash_file(root / name, 128U * 1024U * 1024U) != digest)
                throw std::runtime_error("Unexpected Compatibility Mode release.");
        };
#ifdef _WIN32
        dkr::updates::require_private_tree(root / "libexec");
        dkr::updates::require_private_tree(root / "libexec/dkr-r");
        dkr::updates::require_private_tree(root / "libexec/dkr-r/software-vulkan");
        verify("DKR-R.exe", "a0efe44205677343d78ff692eaeaaf7d1e2bec2a0e7bb286332ea89c787a89e1");
        verify("libexec/dkr-r/DKR-R-FilePicker.exe",
               "81cda1c0ffa293fef36d83937370fc42b6e7fb2b6080d5d26e29783765ae03d1");
        verify("libexec/dkr-r/DKR-R-InputHost.exe", "63e872d19ed8bc09c6524d3e3bcf88d36db4d69c72d150fff0f28f43f40e3ece");
        verify("libexec/dkr-r/DKR-R-ModWorker.exe", "7c3a1f43f29b806bd1a33a73d9048f1fcb9f2a1b85aab2cfe0b10fe037d79d4c");
        verify("libexec/dkr-r/DKR-R-Runtime.exe", "19b79ae01b34ba846f9745378069df721c50ed3ea925098312f6da549b3a7d45");
        verify("libexec/dkr-r/DKR-R-Updater.exe", "490290def8337268d2a5921f34707e2ce0d533ca505ddf199c5bbb292512ec37");
        verify("libexec/dkr-r/dxcompiler.dll", "15304a82c8a61db615a83961d8967a5c468ae7ce77b86d8e9b3dec60f7ae2166");
        verify("libexec/dkr-r/dxil.dll", "2c70d034d38b06c6a1161efb9246cce296be248ff52eff6c1b587ce150e5f36d");
        verify("libexec/dkr-r/SDL2.dll", "0dd1ea6a6bf86a01a9ef0cff4247c446760f955e276e874a9db8e51ab8afe99f");
        verify("libexec/dkr-r/SDL3.dll", "776f167327710ec3a09ab31389e13358149dd59946c81942f9ae44f0c8679a92");
        verify("libexec/dkr-r/software-vulkan/vulkan-1.dll",
               "8ab7041f22ae4d71f2388373c560beb1816d2e124f3afe10cdfd66b6d0aec2b1");
        verify("libexec/dkr-r/software-vulkan/vulkan_lvp.dll",
               "ed801c8c08f085ddc4b006fbd7f5e5470cfb9a371575b5595aa2d21941687b2f");
        const auto exe = root / "DKR-R.exe";
#else
        const auto exe = root / "usr/bin/DKR-R";
        dkr::updates::require_private_tree(root / "usr");
        dkr::updates::require_private_tree(root / "usr/bin");
#if defined(__aarch64__)
        verify("usr/bin/DKR-R", "dc768b85a7f9615168af90ca3ea2434935df2f53408b76741b6bb232f3270827");
#else
        verify("usr/bin/DKR-R", "00444fa603e3abf35ce339cc73f9c68a0bf9c55d34f0bdd50e7c0f3414c0ea69");
#endif
#endif
        dkr::runtime::classic::pending = exe;
        dkr::runtime::classic::lobby = lobby;
        return true;
    } catch (const std::exception&) {
        return false;
    }
#else
    return false;
#endif
}

static void OpenClassicLobby(unsigned lobby) {
    if (StartClassicCompanion(lobby)) {
        g_classic_lobby = 0;
        ultramodern::quit();
    } else {
        g_classic_lobby = lobby;
        g_classic_generation = dkr::online::view()->connection_generation;
    }
}

#include "community_events.inl"

static void DrawOlCatalogueChoices(const dkr::online::View& snapshot, const dkr::online::Room& lobby, float inner) {
    using Check = dkr::online::View::Catalogue::Check;
    const auto& page = snapshot.catalogue;
#ifdef __EMSCRIPTEN__
    const bool review = false;
#else
    const bool review = snapshot.enabled && snapshot.connected && snapshot.signed_in && !snapshot.joining &&
                        lobby.browse_catalogue && lobby.max_racers == 8 && page.room == lobby.id &&
                        ((lobby.official == 2 && lobby.id == "official-2") ||
                         (lobby.official == 3 && lobby.id == "official-3")) &&
                        std::any_of(page.choices.begin(), page.choices.end(),
                                    [](const auto& choice) { return !choice.choice_key.empty(); });
#endif
    const bool idle = lobby.phase == "waiting" && !lobby.locked && !lobby.classic_waiting && !lobby.classic_next &&
                      !lobby.racers && !lobby.queued && !lobby.spectators;
    const bool matching = lobby.revision.empty() || lobby.revision == page.revision;
    const bool pending = review && (page.check == Check::Pending || page.check == Check::Reviewing ||
                                    page.check == Check::Confirming);
    OlParagraph(review ? "Check availability without installing mods or reserving a seat."
                       : "Browsing does not install any mods.",
                14.F, kOlSoft, inner);
    if (review && !matching)
        OlParagraph("Select the lobby's ROM revision to check these choices.", 14.F, kOlAmber, inner);
    else if (review && !idle)
        OlParagraph("You can check choices when the lobby is empty and waiting.", 14.F, kOlAmber, inner);
    if (page.choices.empty())
        OlParagraph("No matching choices on this page.", 14.F, kOlSoft, inner);
    for (const auto& choice : page.choices) {
        const bool can_check = review && idle && matching && !choice.choice_key.empty();
        const bool selected = can_check && choice.choice_key == page.checked_key && page.check != Check::None;
        std::string text;
        for (const auto& entry : choice.items) {
            if (!text.empty())
                text += "  +  ";
            text += entry.kind == "course" ? "Track  " : "Character  ";
            text += entry.title;
            if (can_check)
                text += "  (Edition " + entry.version + ")";
        }
        text += "  |  " + std::to_string((choice.bytes + 1023) / 1024) + " KiB";
        PaddockGap(can_check ? 12.F : 6.F);
        OlParagraph(text, 14.F, selected ? kOlCream : kOlSoft, inner);
        if (!can_check)
            continue;
        ImGui::PushID(choice.choice_key.c_str());
        PaddockGap(6.F);
        if (selected && pending) {
            OlParagraph(page.check == Check::Confirming ? "Updating this lobby..." : "Checking these editions...",
                        14.F, kOlAmber, inner);
        } else if (selected && page.check == Check::Available) {
            OlParagraph("Available for this lobby. The lobby setup is unchanged.", 14.F, kOlGoText, inner);
            if (OlButton("Review choice", OlTone::Plain, inner) &&
                !dkr::online::review_candidate(snapshot, choice.choice_key))
                OlNotify("Check availability again before reviewing.");
        } else if (selected && page.check == Check::Reviewed) {
            const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
                                  page.review_deadline - dkr::online::Clock::now()).count();
            OlParagraph(lobby.title + "  |  " + page.revision + "  |  " + std::to_string(choice.bytes) + " bytes",
                        14.F, kOlCream, inner);
            OlParagraph("Apply these editions to this empty public lobby. Everyone who joins will need them. "
                        "You can review the download when you join.",
                        14.F, kOlSoft, inner);
            if (left > 0) {
                OlParagraph("Review expires in " + std::to_string((left + 999) / 1000) + " s", 14.F, kOlAmber, inner);
                if (OlButton("Apply to lobby", OlTone::Strong, inner) &&
                    !dkr::online::confirm_candidate(snapshot, choice.choice_key))
                    OlNotify("The review expired or changed. Check availability again.");
            }
        } else if (selected && page.check == Check::Confirmed) {
            OlParagraph("Lobby updated. Choose Join to review the download and take a seat.", 14.F, kOlGoText, inner);
        } else if (selected && page.check == Check::Failed) {
            OlParagraph("Could not verify these editions. Refresh the choices and try again.", 14.F, kOlAmber, inner);
            if (OlButton("Refresh choices", OlTone::Plain, inner))
                dkr::online::request_catalogue(page.room, page.revision);
        } else {
            const OlDisabled disabled(pending);
            if (OlButton("Check availability", OlTone::Plain, inner) && !pending &&
                !dkr::online::request_candidate(snapshot, choice.choice_key))
                OlNotify("The lobby or catalogue changed. Reopen the choices and try again.");
        }
        ImGui::PopID();
    }
    if (!page.cursor.empty()) {
        PaddockGap(8.F);
        const OlDisabled disabled(pending);
        if (OlButton("Next choices") && !pending)
            dkr::online::request_catalogue(lobby.id, page.revision, true);
    }
}

#include "directory_picker.inl"

void DrawOlPublicLobbies(float width, const OnlineFrame& frame) {
    if (!dkr::runtime::classic::pending.empty())
        return;
    const auto snapshot = OlDirectoryPresentation();
    struct KartReview {
        std::string room, revision;
        std::uint64_t channel;
        unsigned account;
        bool watch, keep;
    };
    static std::optional<KartReview> review;
    if (g_watch_start &&
        (!snapshot->signed_in || !frame.launcher || !frame.rom_ready ||
         snapshot->account_generation != g_watch_start->account || dkr::online::Clock::now() >= g_watch_start->until))
        g_watch_start.reset();
    if (review && (frame.active || !frame.launcher || !frame.rom_ready || !snapshot->connected ||
                   !snapshot->signed_in || snapshot->joining || review->channel != snapshot->connection_generation ||
                   review->account != snapshot->account_generation))
        review.reset();
    if (frame.active || !frame.launcher || !snapshot->connected || !snapshot->signed_in ||
        g_classic_generation != snapshot->connection_generation)
        g_classic_lobby = 0;
    if (!OlDirectoryPreview() && frame.launcher && !frame.active && !frame.busy && snapshot->connected && !snapshot->joining) {
        using Clock = dkr::online::Clock;
        static auto next = Clock::now() + std::chrono::seconds(8);
        if (Clock::now() >= next) {
            next = Clock::now() + std::chrono::seconds(g_watch_start ? 3 : 8);
            dkr::online::refresh_official_rooms();
        }
    }
    if (g_classic_lobby && !snapshot->joining) {
        DrawOlFeature(width, "Compatibility Mode", "4 racers with v1.0.20 and v1.0.21", [&](float inner) {
            OlParagraph("Could not open Compatibility Mode for Public Lobby " + std::to_string(g_classic_lobby) +
                            ". Reinstall DKR-R or choose the same lobby in the Web Launcher.",
                        15.F, kOlSoft, inner);
            if (OlButton("Retry Compatibility Mode", OlTone::Go, inner))
                OpenClassicLobby(g_classic_lobby);
            if (OlButton("Open Web Launcher", OlTone::Plain, inner)) {
                if (SDL_OpenURL("https://positron-portal.com/dkr-r/play/#online") != 0)
                    OlNotify("Could not open the Web Launcher.");
            }
            if (OlButton("Back to public lobbies", OlTone::Plain, inner))
                g_classic_lobby = 0;
        });
        return;
    }
    if (snapshot->joining && snapshot->official_grid) {
        const auto& grid = *snapshot->official_grid;
        if (grid.classic_available && frame.launcher && !frame.active && !frame.busy && frame.rom_ready) {
            for (unsigned number = 1; number <= 3; ++number) {
                if (snapshot->official_room == "official-" + std::to_string(number) &&
                    dkr::online::take_classic_handoff(*snapshot, number)) {
                    OpenClassicLobby(number);
                    return;
                }
            }
        }
        DrawOlFeature(
            width, "Official starting grid", "Select Ready once. The lobby connects everyone and starts automatically.",
            [&](float inner) {
                PaddockGap(14.F);
                const auto room = std::find_if(snapshot->rooms.begin(), snapshot->rooms.end(),
                                               [&](const auto& entry) { return entry.id == snapshot->official_room; });
                OlParagraph((room != snapshot->rooms.end() ? room->title : snapshot->official_room) + "  |  " +
                                std::to_string(grid.players.size()) + " / 8 racers",
                            16.F, kOlCream, inner);
                bool ready = false;
                for (const auto& player : grid.players) {
                    PaddockGap(10.F);
                    if (player.local)
                        ready = player.ready;
                    const auto start = ImGui::GetCursorScreenPos();
                    const float badge = OlPlatformWidth(player.platform);
                    const bool beside = badge > 0.F && inner >= badge + 160.F;
                    OlParagraph(player.name + (player.local ? " (You)" : "") +
                                    (player.ready ? "  |  Ready" : "  |  Waiting"),
                                16.F, player.ready ? kOlGoText : kOlSoft, beside ? inner - badge : inner);
                    if (beside) {
                        DrawOlPlatforms(ImGui::GetWindowDrawList(), {start.x + inner - badge + 6.F, start.y + 3.F},
                                        player.platform);
                    } else if (badge > 0.F && inner >= 16.F) {
                        DrawOlPlatforms(ImGui::GetWindowDrawList(), ImGui::GetCursorScreenPos(), player.platform, inner);
                        ImGui::Dummy({inner, 18.F});
                    }
                }
                PaddockGap(16.F);
                if (grid.placing) {
                    OlParagraph("Ready confirmed. Connecting the group and checking the session...", 15.F, kOlAmber,
                                inner);
                    return;
                }
                const auto remaining =
                    std::chrono::duration_cast<std::chrono::milliseconds>(grid.deadline - dkr::online::Clock::now())
                        .count();
                const auto profile = dkr::runtime::platform::online_input_profile();
                const bool input = dkr::runtime::platform::player_controller_status(profile).connected ||
                                   dkr::runtime::input::keyboard_player() == static_cast<int>(profile);
                if (!ready && !input)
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
                if (room != snapshot->rooms.end() && room->max_racers == 8 && !room->classic_waiting &&
                    OlButton("Switch to spectator", OlTone::Plain, inner)) {
                    WatchWhenRunning(snapshot->official_room, snapshot->account_generation);
                    dkr::online::cancel_join();
                }
                PaddockGap(8.F);
                if (OlButton("Leave grid", OlTone::Plain, inner))
                    dkr::online::cancel_join();
            });
        return;
    }
    if (snapshot->joining && !snapshot->official_room.empty()) {
        DrawOlFeature(width, "Public lobbies", "", [&](float inner) {
            const auto room = std::find_if(snapshot->rooms.begin(), snapshot->rooms.end(),
                                           [&](const auto& item) { return item.id == snapshot->official_room; });
            const auto name = room == snapshot->rooms.end() ? std::string("the public lobby") : room->title;
            OlParagraph("Joining " + name + "...", 20.F, kOlCream, inner);
            PaddockGap(8.F);
            OlParagraph("Waiting for the coordinator to confirm your place.", 15.F, kOlSoft, inner);
            PaddockGap(12.F);
            if (OlButton("Cancel request"))
                dkr::online::cancel_join();
        });
        return;
    }
    const auto draw = [&](float inner) {
            const bool wide = inner >= 775.F && frame.launcher && snapshot->signed_in;
            auto& picker = g_ol_browser;
            if (picker.generation != snapshot->account_generation) {
                picker = {};
                picker.generation = snapshot->account_generation;
            }
            if (!snapshot->connected) {
                OlParagraph(snapshot->status, 15.F, kOlSoft, inner);
                if (wide)
                    DrawOlDirectoryAccount(inner);
                return;
            }
            if (!snapshot->error.empty()) {
                OlParagraph(snapshot->error, 15.F, kOlError, inner);
                PaddockGap(8.F);
            }
            const auto find_link = [&] {
                if (!OlButton("Find lobby from website"))
                    return;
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
            };
            if (!wide) {
                PaddockGap(12.F);
                find_link();
                PaddockGap(12.F);
            }
            if (!g_directory_website_lobby.empty()) {
                if (OlButton("Show all public lobbies"))
                    g_directory_website_lobby.clear();
                PaddockGap(12.F);
                const bool found = std::any_of(snapshot->rooms.begin(), snapshot->rooms.end(),
                                               [](const auto& room) { return room.id == g_directory_website_lobby; });
                if (!g_directory_website_lobby.empty() && !found) {
                    PaddockGap(8.F);
                    OlParagraph("This lobby is no longer public or available.", 15.F, kOlSoft, inner);
                    return;
                }
            }
            if (!wide && snapshot->rooms.empty()) {
                OlParagraph("No public lobbies are available. Create a lobby and choose Public to host one.", 15.F,
                            kOlSoft, inner);
                return;
            }
            const auto& entries = snapshot->rooms;
            const bool official = !entries.empty() && entries.front().official;
            std::string revision;
            if (official && frame.rom_ready && !g_online_mod_selected_rom.empty()) {
                const auto id =
                    dkr::runtime::rom::revision_id(g_online_mod_identity.revision);
                if (id == "dkr.us.v77" || id == "dkr.us.v80")
                    revision = id.substr(4);
            }
            if (g_watch_start && official && !frame.active && !frame.busy && !snapshot->joining) {
                const auto found = std::find_if(entries.begin(), entries.end(), [&](const auto& entry) {
                    return entry.id == g_watch_start->room && entry.official && entry.max_racers == 8;
                });
                const bool listed = found != entries.end();
                if (listed && (found->classic_waiting || found->compatibility != dkr::online::compatibility() ||
                               (!found->revision.empty() && found->revision != revision))) {
                    g_watch_start.reset();
                    OlParagraph("The lobby or ROM changed. Choose an available race.", 15.F, kOlError, inner);
                } else if (listed && found->can_spectate && found->phase == "racing" && !found->locked &&
                           snapshot->connected && !revision.empty()) {
                    g_watch_start.reset();
                    if (found->kart_pack)
                        review = KartReview{
                            found->id, revision, snapshot->connection_generation, snapshot->account_generation,
                            true,      false};
                    else
                        dkr::online::request_join(found->id, {}, true, {}, revision, {}, found->selection);
                    return;
                } else {
                    OlParagraph("Spectator standby  |  Waiting for " +
                                    (listed ? found->title : std::string("the public lobby")) +
                                    " to start with a free spectator slot. Keep this page open.",
                                16.F, kOlCream, inner);
                    if (OlButton("Cancel spectating", OlTone::Plain, inner))
                        g_watch_start.reset();
                    return;
                }
            }
            if (review) {
                const auto found = std::find_if(entries.begin(), entries.end(), [&](const auto& entry) {
                    return entry.id == review->room && entry.official && entry.kart_pack && !entry.locked &&
                           !entry.classic_waiting && (entry.revision.empty() || entry.revision == revision) &&
                           (review->watch ? entry.can_spectate && entry.phase == "racing"
                                          : entry.can_join || entry.can_queue);
                });
                if (revision != review->revision || found == entries.end()) {
                    review.reset();
                    OlParagraph("The lobby or ROM changed. Select a lobby again.", 15.F, kOlAmber, inner);
                    return;
                }
                OlParagraph(found->title + "  |  Review 13 custom karts", 20.F, kOlCream, inner);
                PaddockGap(10.F);
                OlParagraph(
                    "One 641 KiB Mod Library pack. Verified files are reused. Your offline selection and save stay unchanged.",
                    16.F, kOlSoft, inner);
                PaddockGap(10.F);
                OlParagraph(
                    "MKDS Standard Kart, Brute, Speedliner, Gold Mantis, Mushmellow, ROB-LGS, Rambi Rider, Dry Bomber, Tyrant, Power Flower, B-Dasher, DragonFly and Egg 1.",
                    15.F, kOlCream, inner);
                PaddockGap(12.F);
                ImGui::Checkbox("Keep downloaded karts for offline play", &review->keep);
                PaddockGap(12.F);
                if (OlButton(review->watch ? "Approve pack and spectate" : "Approve pack and join", OlTone::Go,
                             inner)) {
                    dkr::online::request_join(review->room, {}, review->watch, {}, revision, review->keep);
                    review.reset();
                }
                PaddockGap(8.F);
                if (OlButton("Back to lobbies", OlTone::Plain, inner))
                    review.reset();
                return;
            }
            const auto tools = ImGui::GetCursorScreenPos();
            if (wide) {
                OlButton("Public", OlTone::Selected, 76.F);
                ImGui::SameLine(0.F, 7.F);
                if (OlButton("Friends", OlTone::Plain, 86.F)) {
                    g_directory_friends_view = true;
                    return;
                }
                ImGui::SameLine(0.F, 7.F);
                static const std::vector<std::string> statuses{"Any status", "Waiting", "Racing", "Joinable"};
                if (OlSelect("directory-phase", nullptr, &picker.filter, statuses, 137.F)) {
                    picker.page = 0;
                    picker.selected.clear();
                }
                ImGui::SetCursorScreenPos({tools.x + 321.F, tools.y});
                if (OlButton("Refresh", OlTone::Plain, 82.F, "Refresh rooms"))
                    dkr::online::refresh_official_rooms();
                ImGui::SetCursorScreenPos({tools.x + inner - 363.F, tools.y});
                if (OlButton("+  Host or join with code", OlTone::Plain, 214.F))
                    g_online_page.section = OlSection::Play;
                ImGui::SetCursorScreenPos({tools.x + inner - 141.F, tools.y});
            }
            const dkr::online::Room* best = nullptr;
            if (official && frame.launcher && !revision.empty() && !frame.active && !snapshot->joining &&
                g_directory_website_lobby.empty()) {
                for (const auto& row : entries) {
                    const auto& required = row.classic_waiting ? row.classic_revision : row.revision;
                    const bool available = row.classic_waiting ? row.classic_can_join
                                                               : row.can_join && !row.locked && row.phase == "waiting";
                    if (row.official == 1 && available && (required.empty() || required == revision) &&
                        row.compatibility == dkr::online::compatibility())
                        best = &row;
                }
            }
            if (wide || best) {
                const OlDisabled noQuick(!best);
                if (OlButton(wide ? "Quick race" : best->classic_waiting ? "Quick Race (Compatibility Mode)" : "Quick Race",
                             wide ? OlTone::Strong : OlTone::Go, wide ? 141.F : inner,
                             best && best->classic_waiting ? "Compatibility Mode" : "No mods") && best) {
                    AnnounceQuickRace(revision, best->classic_waiting);
                    if (best->classic_waiting)
                        OpenClassicLobby(best->official);
                    else
                        dkr::online::request_join(best->id, {}, false, {}, revision);
                }
            }
            const auto pageWidth = inner;
            const auto top = ImVec2{tools.x, tools.y + 55.F};
            const float cardHeight = std::clamp(ImGui::GetContentRegionAvail().y - 92.F, 404.F, 570.F);
            const float cardWidth = std::max(321.F, std::floor(.388F * pageWidth));
            const dkr::online::Room* chosen = nullptr;
            if (wide) {
                ImGui::SetCursorScreenPos(top);
                chosen = DrawOlPicker(pageWidth - cardWidth - 14.F, cardHeight, *snapshot, revision);
                inner = cardWidth;
                ImGui::SetCursorScreenPos({top.x + pageWidth - cardWidth, top.y});
            }
            for (const auto& lobby : entries) {
                if (wide && &lobby != chosen)
                    continue;
                if (!g_directory_website_lobby.empty() && lobby.id != g_directory_website_lobby)
                    continue;
                const bool compatible = lobby.compatibility == dkr::online::compatibility();
                const bool can_join =
                    frame.launcher && (frame.rom_ready || OlDirectoryPreview()) && !frame.active && !snapshot->joining && compatible;
                OlRoom room;
                room.id = "public-" + lobby.id;
                room.title = lobby.title;
                room.tag = DirectoryPhase(lobby.phase);
                room.summary = std::to_string(lobby.racers) + " / " + std::to_string(lobby.max_racers) + " racers";
                if (lobby.max_spectators)
                    room.summary += "  |  " + std::to_string(lobby.spectators) + " / " +
                                    std::to_string(lobby.max_spectators) + " spectators";
                room.note = "Player-hosted  |  " + lobby.host;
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
                // Compatibility Mode chooses the legacy protocol. Expanded sessions leave
                // Adventure and Tracks to the synchronised Game Select screen.
                const bool can_choose_classic = lobby.official && !lobby.classic_waiting && !lobby.classic_next &&
                                                lobby.classic_selectable && lobby.classic_can_join && !lobby.locked &&
                                                lobby.can_join && lobby.phase == "waiting" && !lobby.racers &&
                                                !lobby.queued && !lobby.spectators && !revision.empty() &&
                                                (lobby.classic_revision.empty() || lobby.classic_revision == revision);
                ImGui::PushID(lobby.id.c_str());
                const auto classic_key = ImGui::GetID("classic_protocol");
                auto* storage = ImGui::GetStateStorage();
                bool classic = can_choose_classic && storage->GetBool(classic_key);
                if (!can_choose_classic && storage->GetBool(classic_key))
                    storage->SetBool(classic_key, false);
                ImGui::PopID();
                const bool classic_primary = lobby.official && (lobby.classic_waiting || classic);
                if (classic_primary) {
                    room.tag = DirectoryPhase(lobby.classic_phase);
                    room.summary = "Compatibility Mode  |  " + std::to_string(lobby.classic_occupied) + " / 4 seats";
                    if (lobby.classic_queued)
                        room.summary += "  |  " + std::to_string(lobby.classic_queued) + " queued";
                    room.note = lobby.classic_revision.empty() ? "Any supported US ROM" : lobby.classic_revision;
                    const bool mismatch =
                        revision.empty() || (!lobby.classic_revision.empty() && lobby.classic_revision != revision);
                    if (mismatch && compatible)
                        room.error = "Select a matching US ROM to enter this race.";
                    room.action = lobby.classic_can_join    ? "Join"
                                  : lobby.classic_can_queue ? "Join queue"
                                                            : "Unavailable";
                    room.action_disabled =
                        !can_join || mismatch || (!lobby.classic_can_join && !lobby.classic_can_queue);
                    room.secondary = nullptr;
                } else if (lobby.official) {
                    room.note =
                        lobby.region + "  |  " + (lobby.revision.empty() ? "Any supported US ROM" : lobby.revision);
                    if (lobby.kart_pack)
                        room.note = "13 custom karts  |  641 KiB pack  |  Review before downloading";
                    else if (lobby.selection)
                        room.note = "Tracks and characters  |  Up to " +
                                    std::to_string((lobby.selection->bytes + 1023) / 1024) +
                                    " KiB  |  Review before downloading";
                    else if (lobby.official == 1)
                        room.note = "No mods  |  " + room.note;
                    if (!lobby.track.empty())
                        room.note += "  |  " + lobby.track;
                    if (lobby.classic_next)
                        room.note += "  |  Players are waiting for Compatibility Mode next race.";
                    if (lobby.median_rtt_ms)
                        room.note += "  |  Racers' median ping " + std::to_string(lobby.median_rtt_ms) + " ms";
                    if (lobby.queued)
                        room.summary += "  |  " + std::to_string(lobby.queued) + " queued";
                    const bool mismatch = revision.empty() || (!lobby.revision.empty() && revision != lobby.revision);
                    if (mismatch && compatible)
                        room.error = "Select a matching US ROM to enter this race.";
                    const bool view =
                        lobby.phase == "racing" && lobby.can_spectate && can_join && !mismatch && !lobby.locked;
                    const bool standby = can_join && !mismatch && !lobby.locked && lobby.max_racers == 8 &&
                                         lobby.phase == "waiting" && lobby.racers && !lobby.classic_next;
                    room.secondary = view ? "Watch / Rejoin" : standby ? "Watch when race starts" : nullptr;
                    room.action = lobby.classic_next ? "Compatibility Mode next"
                                  : lobby.can_join   ? "Join"
                                  : lobby.can_queue  ? "Join queue"
                                                     : "Unavailable";
                    room.action_disabled =
                        !can_join || mismatch || lobby.locked || (!lobby.can_join && !lobby.can_queue);
                }
                if (!wide)
                    PaddockGap(16.F);
                auto* choice = can_choose_classic && can_join ? &classic : nullptr;
                const auto pressed = wide ? DrawOlSelected(lobby, room, inner, cardHeight, choice, classic_primary,
                                                          !lobby.official && watch)
                                          : DrawOlRoom(room, inner, choice);
                if (lobby.browse_catalogue && can_join && !classic_primary && !lobby.locked && !revision.empty() &&
                    pressed != OlRoomPress::Action && pressed != OlRoomPress::Secondary) {
                    ImGui::PushID(lobby.id.c_str());
                    const auto open_key = ImGui::GetID("catalogue-open");
                    const auto& page = snapshot->catalogue;
                    const bool open = storage->GetBool(open_key) && page.room == lobby.id && page.revision == revision;
                    PaddockGap(8.F);
                    if (OlButton(open ? "Hide tracks and characters" : "Browse tracks and characters")) {
                        if (open || dkr::online::request_catalogue(lobby.id, revision))
                            storage->SetBool(open_key, !open);
                    }
                    if (open) {
                        PaddockGap(8.F);
                        if (page.loading) {
                            OlParagraph("Loading choices...", 14.F, kOlSoft, inner);
                        } else if (page.failed) {
                            OlParagraph("The catalogue is unavailable. You can still use the lobby.", 14.F, kOlSoft, inner);
                            if (OlButton("Retry catalogue"))
                                dkr::online::request_catalogue(lobby.id, revision);
                        } else {
                            DrawOlCatalogueChoices(*snapshot, lobby, inner);
                        }
                    }
                    ImGui::PopID();
                }
                if (OlDirectoryPreview())
                    continue;
                if (can_choose_classic && can_join && classic != classic_primary)
                    storage->SetBool(classic_key, classic);
                if (classic_primary && pressed == OlRoomPress::Action) {
                    storage->SetBool(classic_key, false);
                    OpenClassicLobby(lobby.official);
                } else if (pressed == OlRoomPress::Action || pressed == OlRoomPress::Secondary) {
                    const bool spectate =
                        (!lobby.official && watch) || (!classic_primary && pressed == OlRoomPress::Secondary);
                    if (lobby.official && spectate && lobby.phase == "waiting") {
                        WatchWhenRunning(lobby.id, snapshot->account_generation);
                        return;
                    }
                    if (lobby.official && lobby.kart_pack && !classic_primary) {
                        review = KartReview{
                            lobby.id, revision, snapshot->connection_generation, snapshot->account_generation,
                            spectate, false};
                        ImGui::SetScrollHereY(0.5F);
                    } else {
                        dkr::online::request_join(lobby.id, {}, spectate, {},
                                                  lobby.official ? revision : std::string{}, {},
                                                  classic_primary ? std::nullopt : lobby.selection);
                    }
                }
            }
            if (wide) {
                const float y = std::max(top.y + cardHeight, ImGui::GetCursorScreenPos().y) + 13.F;
                ImGui::GetWindowDrawList()->AddLine({top.x, y}, {top.x + pageWidth, y}, PaddockCol(0x265267));
                OlRoomLine({top.x, y + 23.F}, pageWidth - 529.F,
                           "Your controls · Player " + std::to_string(g_online_input_profile + 1) + " / " +
                               OlRevisionLabel(revision), kOlSoft, 14.F, false);
                ImGui::SetCursorScreenPos({top.x + pageWidth - 518.F, y + 11.F});
                find_link();
                ImGui::SetCursorScreenPos({top.x + pageWidth - 300.F, y + 11.F});
                if (OlButton("Before you race", OlTone::Plain, 156.F))
                    ImGui::OpenPopup("Before you race##directory");
                ImGui::SameLine(0.F, 8.F);
                if (OlButton("Connection", OlTone::Plain, 136.F))
                    ImGui::OpenPopup("Connection##directory");
                if (dkr::runtime::ui::begin_dialog_popup("Before you race##directory")) {
                    DrawOlSidebarReadiness(425.F, frame);
                    ImGui::EndPopup();
                }
                if (dkr::runtime::ui::begin_dialog_popup("Connection##directory")) {
                    DrawOlGuideCard(392.F, frame);
                    ImGui::EndPopup();
                }
            }
    };
    if (width >= 775.F && frame.launcher && snapshot->signed_in) {
        draw(width);
    } else {
        DrawOlFeature(width, "Public lobbies",
                      "The first racer to join chooses Adventure or Tracks after character select.", draw);
    }
}
