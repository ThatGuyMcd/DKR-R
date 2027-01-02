// Included by the launcher's public lobby page. Network work never runs on the UI thread.
namespace community_ui {
using Json = dkr::store::Json;
using Clock = std::chrono::steady_clock;
struct Notice {
    std::string title, rom, mode;
    Clock::time_point expires;
};
struct Board {
    bool open = false, creating = false, more = false;
    bool attendance = false;
    int offset = 0;
    std::string owner, error, thread, cancel, app;
    std::array<char, 321> title{};
    std::array<char, 17> start{};
    std::array<char, 2001> details{}, comment{};
    std::array<char, 601> media{}, link{};
    Json events = Json::array(), comments = Json::array(), guests = Json::array();
    std::set<std::string> seen, hidden_comments;
    std::vector<Notice> notices;
    Clock::time_point next{};
    Clock::time_point web_until{};
    std::string web;
};
Board board;
bool share_desktop = false, share_web = false;
void update_presence(bool playing = false) {
    std::string description;
    if (share_desktop) {
        if (playing)
            description = "Playing on Desktop";
        else if (dkr::runtime::netplay::session().active())
            description = "In an online lobby";
        else
            description = "In the launcher";
    }
    if (share_web && !playing && !dkr::runtime::netplay::session().active() && Clock::now() < board.web_until)
        description = board.web;
    dkr::presence::client.update(description.empty() ? std::string{} : board.app, description);
}
struct Request {
    Json input;
    std::future<Json> result;
    std::stop_source stop;
};
std::vector<Request> requests;
std::string account() {
    const auto view = dkr::store::service().view();
    return view && view->user.is_object() ? view->user.value("id", "") : "";
}
bool pending(bool pulse = false) {
    for (const auto& job : requests) {
        const auto& op = job.input.at("action");
        if ((op == "pulse") == pulse && op != "quick")
            return true;
    }
    return false;
}
void send(Json input) {
    const auto owner = account();
    if (owner.empty() || owner != board.owner) {
        board.error = "Sign in with Discord to use Events.";
        return;
    }
    if (requests.size() >= 3)
        return;
    input["accountId"] = owner;
    input["offset"] = board.offset;
    Request req{input, {}, {}};
    try {
        req.result = std::async(std::launch::async, [input, stop = req.stop.get_token()] {
            return dkr::store::service().community(input, stop);
        });
        requests.push_back(std::move(req));
    } catch (const std::system_error&) {
        board.error = "Events are temporarily unavailable.";
    }
}
void collect(const Json& in, const Json& out) {
    if (in.at("accountId").get<std::string>() != board.owner)
        return;
    if (in.at("action") == "quick")
        return;
    if (in.at("action") == "pulse") {
        const auto now = out.at("serverTime").get<std::int64_t>();
        board.app = out.value("discordApplicationId", "");
        const auto web = out.value("web", "");
        board.web = web == "race"    ? "Playing in the Web Launcher"
                    : web == "lobby" ? "In a Web lobby"
                                     : "In the Web Launcher";
        board.web_until = web.empty() ? Clock::time_point{} : Clock::now() + std::chrono::seconds(45);
        auto notice = [&](std::string key, std::string title, std::string rom, std::string mode, int seconds) {
            if (seconds > 0 && board.notices.size() < 8 && board.seen.insert(key).second)
                board.notices.push_back({title, rom, mode, Clock::now() + std::chrono::seconds(seconds)});
        };
        for (auto& row : out.at("reminders")) {
            const auto left = row.at("starts").get<std::int64_t>() - now;
            const auto suffix = left <= 0 ? " starts now" : " starts in " + std::to_string((left + 59) / 60) + " min";
            notice(row.value("id", "") + (left <= 0 ? "-now" : "-soon"), row.value("title", "") + suffix, "", "", 45);
        }
        for (auto& row : out.at("races")) {
            const auto created = row.at("created").get<std::int64_t>();
            notice("race-" + std::to_string(created),
                   row.value("name", "") + " is looking for a race in Public Lobby 1.", row.value("rom", ""),
                   row.value("mode", ""), int(created + 90 - now));
            break;
        }
        if (board.seen.size() > 512)
            board.seen.erase(board.seen.begin());
        return;
    }
    board.error.clear();
    if (out.contains("events")) {
        board.events = out.at("events");
        board.more = out.value("more", false);
        board.cancel.clear();
        if (out.contains("created")) {
            board.creating = false;
            board.title = {};
            board.details = {};
            board.start = {};
            board.link = {};
            board.media = {};
        }
    }
    if (out.contains("comments")) {
        board.thread = in.at("event").get<std::string>();
        board.comments = out.at("comments");
        board.guests = out.at("attending");
        board.comment = {};
        for (auto& e : board.events)
            if (e.at("id").get<std::string>() == board.thread && board.comments.size() < 50)
                e["comments"] = board.comments.size();
    }
}
void poll() {
    const auto owner = account();
    if (owner != board.owner) {
        for (auto& job : requests)
            job.stop.request_stop();
        board = {};
        share_desktop = share_web = false;
        board.owner = owner;
    }
    for (auto it = requests.begin(); it != requests.end();) {
        if (it->result.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
            ++it;
            continue;
        }
        try {
            collect(it->input, it->result.get());
        } catch (const std::exception&) {
            const auto op = it->input.at("action");
            if (op != "pulse" && op != "quick" && it->input.at("accountId") == owner)
                board.error = "Request failed. Check your details and connection, then refresh.";
        }
        it = requests.erase(it);
    }
    if (!owner.empty() && Clock::now() >= board.next && !pending(true)) {
        board.next = Clock::now() + std::chrono::seconds(30);
        send({{"action", "pulse"}, {"paired", share_web}});
    }
}
void create() {
    PaddockHeading("Organise an event", 23.F, 0xFFF0C2, ImGui::GetContentRegionAvail().x);
    ImGui::TextWrapped("Use local time. Everyone signed in can see this event.");
    const auto field = [](const char* label, const char* hint, auto& value) {
        ImGui::TextUnformatted(label);
        ImGui::PushID(label);
        ImGui::SetNextItemWidth(-1.F);
        ImGui::InputTextWithHint("##value", hint, value.data(), value.size());
        ImGui::PopID();
    };
    field("Event name", "Name", board.title);
    field("Start date and time", "YYYY-MM-DD HH:MM", board.start);
    ImGui::TextUnformatted("Details");
    ImGui::InputTextMultiline("##details", board.details.data(), board.details.size(), {-1.F, 82.F});
    field("Image or video URL", "Optional", board.media);
    field("Related link", "Optional", board.link);
    if (PaddockButton("Cancel", PaddockButtonKind::Plain))
        board.creating = false;
    if (ImGui::GetContentRegionAvail().x > 320.F)
        ImGui::SameLine(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - 160.F);
    if (PaddockButton("POST EVENT", PaddockButtonKind::Confirm, 160.F) && board.creating) {
        std::tm local{};
        local.tm_isdst = -1;
        std::istringstream stream(board.start.data());
        stream >> std::get_time(&local, "%Y-%m-%d %H:%M");
        const auto starts = std::mktime(&local);
        char check[17]{};
        std::strftime(check, sizeof(check), "%Y-%m-%d %H:%M", &local);
        if (stream.fail() || !board.title[0] || starts <= std::time(nullptr) ||
            std::string(check) != board.start.data()) {
            board.error = "Enter a name and valid future date and time.";
            return;
        }
        board.offset = 0;
        send({{"action", "create"},
              {"title", board.title.data()},
              {"details", board.details.data()},
              {"starts", starts},
              {"media", board.media.data()},
              {"link", board.link.data()}});
    }
}
void show(Json& row) {
    const auto id = row.value("id", "");
    ImGui::PushID(id.c_str());
    ImGui::Separator();
    const auto start = row.value("starts", std::time_t{});
    char date[80]{};
    if (const auto* local = std::localtime(&start))
        std::strftime(date, sizeof(date), "%a %d %b %Y  %H:%M", &*local);
    ImGui::TextColored({1, .79f, .35f, 1}, "%s", date);
    ImGui::TextWrapped("%s  ·  %s", row.value("title", "").c_str(), row.value("name", "").c_str());
    ImGui::TextWrapped("%s", row.value("details", "").c_str());
    for (auto field : {"media", "link"}) {
        const auto url = row.value(field, "");
        if (!url.starts_with("https://"))
            continue;
        ImGui::TextWrapped("%s", url.c_str());
        if (ImGui::Button(field[0] == 'm' ? "Open image or video" : "Open link"))
            SDL_OpenURL(url.c_str());
    }
    auto toggle = [&](const char* key, const char* count, const char* action, const char* yes, const char* no) {
        bool value = row.value(key, 0) != 0;
        const auto label = std::string(value ? yes : no) + " (" + std::to_string(row.value(count, 0)) + ")";
        if (ImGui::Button(label.c_str()))
            send({{"action", action}, {"event", id}, {"value", !value}});
    };
    toggle("liked", "likes", "like", "Unlike", "Like");
    ImGui::SameLine();
    toggle("going", "attending", "rsvp", "Going", "RSVP");
    ImGui::SameLine();
    if (ImGui::Button("Attendance")) {
        board.attendance = true;
        send({{"action", "thread"}, {"event", id}});
    }
    if (ImGui::GetContentRegionAvail().x > 500.F)
        ImGui::SameLine();
    if (ImGui::Button(("Comments (" + std::to_string(row.value("comments", 0)) + ")").c_str())) {
        board.attendance = false;
        send({{"action", "thread"}, {"event", id}});
    }
    if (row.value("manageable", 0)) {
        if (ImGui::GetContentRegionAvail().x > 660.F)
            ImGui::SameLine();
        if (ImGui::Button("Cancel event")) {
            board.cancel = id;
            ImGui::OpenPopup("Cancel event?");
        }
        if (ImGui::IsPopupOpen("Cancel event?")) {
            const auto* vp = ImGui::GetMainViewport();
            ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, {.5F, .5F});
            ImGui::SetNextWindowSize({std::min(640.F, vp->WorkSize.x - 32.F), 0.F});
            if (BeginPaddockModalWindow("Cancel event?", ImGuiWindowFlags_AlwaysAutoResize)) {
                ImGui::TextWrapped("%s", row.value("title", "").c_str());
                ImGui::TextWrapped("%s", date);
                PaddockGap(18.F);
                const bool keep = PaddockButton("Keep") || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false);
                if (ImGui::IsWindowAppearing())
                    ImGui::SetItemDefaultFocus();
                if (ImGui::GetContentRegionAvail().x > 320.F)
                    ImGui::SameLine(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - 160.F);
                const bool cancel = PaddockButton("Cancel event", PaddockButtonKind::Destructive, 160.F);
                if (cancel && !keep && board.cancel == id && !pending())
                    send({{"action", "cancel"}, {"event", id}});
                if (cancel || keep || board.cancel != id) {
                    board.cancel.clear();
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            } else if (!ImGui::IsPopupOpen("Cancel event?"))
                board.cancel.clear();
        }
    }
    if (board.thread == id) {
        const auto popup = board.attendance ? "Event attendance" : "Event comments";
        if (!ImGui::IsPopupOpen(popup))
            ImGui::OpenPopup(popup);
        const auto* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, {.5F, .5F});
        ImGui::SetNextWindowSize({std::min(680.F, vp->WorkSize.x - 32.F), std::min(540.F, vp->WorkSize.y - 32.F)});
        if (BeginPaddockModalWindow(popup, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings)) {
            ImGui::TextWrapped("%s", row.value("title", "").c_str());
            if (!board.error.empty())
                ImGui::TextWrapped("%s", board.error.c_str());
            ImGui::BeginChild("##event-thread", {0.F, board.attendance ? -64.F : -114.F}, false);
            if (board.attendance) {
                toggle("liked", "likes", "like", "Unlike", "Like");
                ImGui::SameLine();
                toggle("going", "attending", "rsvp", "Going", "RSVP");
                if (board.guests.empty())
                    ImGui::TextWrapped("No guests listed yet.");
                for (const auto& person : board.guests)
                    ImGui::TextWrapped("Going · %s", person.value("name", "").c_str());
            } else {
                if (board.comments.empty())
                    ImGui::TextWrapped("No comments yet.");
                for (const auto& c : board.comments) {
                    const auto key = id + "/" + c.at("id").dump();
                    ImGui::PushID(key.c_str());
                    if (board.hidden_comments.contains(key)) {
                        ImGui::TextWrapped("Hidden for you this session.");
                        if (ImGui::SmallButton("Show"))
                            board.hidden_comments.erase(key);
                    } else {
                        ImGui::TextWrapped("%s · %s", c.value("name", "").c_str(), c.value("body", "").c_str());
                        if (ImGui::SmallButton("Hide for me"))
                            board.hidden_comments.insert(key);
                        if (c.value("removable", 0)) {
                            ImGui::SameLine();
                            if (ImGui::SmallButton("Remove"))
                                send({{"action", "remove"}, {"event", id}, {"comment", c.at("id")}});
                        }
                    }
                    ImGui::PopID();
                    ImGui::Separator();
                }
            }
            ImGui::EndChild();
            if (!board.attendance) {
                ImGui::SetNextItemWidth(-1.F);
                ImGui::InputTextWithHint("##comment", "Write a comment", board.comment.data(), board.comment.size());
            }
            const bool back = PaddockButton("Back") ||
                              (!ImGui::IsAnyItemActive() && (ImGui::IsKeyPressed(ImGuiKey_Escape, false) ||
                                                             ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false)));
            ImGui::SameLine();
            if (back) {
                board.thread.clear();
                board.comment = {};
                ImGui::CloseCurrentPopup();
            } else if (board.attendance) {
                if (PaddockButton("Comments")) {
                    board.attendance = false;
                    ImGui::CloseCurrentPopup();
                }
            } else if (PaddockButton("Post comment", PaddockButtonKind::Confirm) && board.comment[0]) {
                send({{"action", "comment"}, {"event", id}, {"body", board.comment.data()}});
            }
            ImGui::EndPopup();
        }
    }
    ImGui::PopID();
}
void join(const Notice& n) {
    const auto snapshot = dkr::online::view();
    if (!snapshot->connected || !snapshot->signed_in || snapshot->joining ||
        dkr::runtime::netplay::session().active() || g_online_mod_selected_rom.empty() || OnlineModSelectionLocked())
        return OlNotify("Finish setup or leave your current lobby first.");
    const auto rev = dkr::runtime::rom::revision_id(dkr::runtime::rom::inspect(g_online_mod_selected_rom).revision);
    if (rev != "dkr." + n.rom)
        return OlNotify("This race needs the same US ROM revision.");
    for (const auto& entry : snapshot->rooms) {
        if (entry.official != 1 || entry.id != "official-1" || entry.locked || entry.kart_pack ||
            entry.compatibility != dkr::online::compatibility())
            continue;
        g_page_navigation_request = kPageOnlineMp;
        g_online_page.section = OlSection::Lobbies;
        if (n.mode == "compatibility" && entry.classic_waiting && entry.classic_can_join &&
            (entry.classic_revision.empty() || entry.classic_revision == n.rom))
            return OpenClassicLobby({1, entry.id, n.rom, snapshot->connection_generation, snapshot->account_generation},
                                    n.rom);
        if (n.mode == "expanded" && !entry.classic_waiting && entry.can_join && entry.phase == "waiting" &&
            (entry.revision.empty() || entry.revision == n.rom))
            return dkr::online::request_join(entry.id, {}, false, {}, n.rom);
    }
    OlNotify("That race changed. Check Public Lobby 1.");
}
} // namespace community_ui
void StopCommunityRequests() {
    for (auto& job : community_ui::requests)
        job.stop.request_stop();
    community_ui::requests.clear();
}
void OpenCommunityEvents() {
    using namespace community_ui;
    board.open = true;
    if (!pending())
        send({{"action", "list"}});
}
void AnnounceQuickRace(const std::string& revision, bool classic) {
    community_ui::send({{"action", "quick"}, {"rom", revision}, {"mode", classic ? "compatibility" : "expanded"}});
}
void DrawCommunityEvents() {
    using namespace community_ui;
    poll();
    update_presence();
    const auto size = ImGui::GetIO().DisplaySize;
    if (board.open) {
        ImGui::SetNextWindowSize({std::min(760.F, size.x * .95F), size.y * .78F}, ImGuiCond_Appearing);
        ImGui::SetNextWindowPos({size.x * .5F, size.y * .5F}, ImGuiCond_Appearing, {.5F, .5F});
        if (dkr::runtime::ui::begin_dialog_window("Community events", &board.open,
                                                  ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollWithMouse |
                                                      ImGuiWindowFlags_NoScrollbar)) {
            if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !ImGui::GetIO().WantTextInput &&
                (ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false)))
                board.open = false;
            if (!board.error.empty())
                ImGui::TextWrapped("%s", board.error.c_str());
            const bool waiting = pending();
            ImGui::BeginDisabled(waiting || board.owner.empty());
            if (PaddockSectionTab("Upcoming", !board.creating)) {
                board.creating = false;
                board.offset = 0;
                send({{"action", "list"}});
            }
            ImGui::SameLine(0.F, 8.F);
            if (PaddockSectionTab("Organise", board.creating))
                board.creating = true;
            if (waiting) {
                ImGui::SameLine();
                ImGui::TextUnformatted("Updating…");
            }
            ImGui::BeginChild(board.creating ? "##organise-event" : "##upcoming-events", {0.F, 0.F});
            if (board.creating)
                create();
            else {
                if (board.events.empty() && !waiting)
                    ImGui::TextWrapped("No sessions scheduled yet.");
                for (auto& item : board.events)
                    show(item);
                if (board.offset > 0 && ImGui::Button("Previous")) {
                    board.offset -= 20;
                    send({{"action", "list"}});
                }
                if (board.more && ImGui::Button("Next")) {
                    board.offset += 20;
                    send({{"action", "list"}});
                }
            }
            ImGui::EndChild();
            ImGui::EndDisabled();
        }
        ImGui::End();
    }
}

void DrawCommunityNotification(float& occupied) {
    using namespace community_ui;
    const auto now = Clock::now();
    std::erase_if(board.notices, [now](const auto& notice) { return notice.expires <= now; });
    if (board.notices.empty())
        return;

    const auto& notice = board.notices.front();
    const bool race = !notice.rom.empty();
    const auto size = ImGui::GetIO().DisplaySize;
    const int position = std::clamp(g_friend_online_notification_position, 0, 3);
    const float offset = OverlayStackOffset(position, true, true) + occupied;
    if (offset + 232.F > size.y)
        return;
    const bool right = position == 1 || position == 3, bottom = position >= 2;
    const float width = std::min(std::max(1.F, size.x - 36.F), std::clamp(size.x * .30F, 330.F, 430.F));
    ImGui::SetNextWindowPos({right ? size.x - 18.F : 18.F, bottom ? size.y - 18.F - offset : 18.F + offset},
                            ImGuiCond_Always, {right ? 1.F : 0.F, bottom ? 1.F : 0.F});
    ImGui::SetNextWindowSize({width, 0});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 14.F);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {17.F, 12.F});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.F);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, PaddockRgb(0x0A202D, 244));
    ImGui::PushStyleColor(ImGuiCol_Border, kAccent);
    ImGui::SetNextWindowBgAlpha(.94F);
    bool selected = false, dismiss = false;
    if (ImGui::Begin("##community-notice", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                         ImGuiWindowFlags_NoFocusOnAppearing)) {
        PaddockText(PaddockSign(18.F, 1.16F), PaddockRgb(0xFFD075), race ? "QUICK RACE" : "COMMUNITY EVENT",
                    width - 34.F);
        PaddockText(PaddockReading(16.F, true, 1.2F), PaddockRgb(0xEFFBFF), notice.title, width - 34.F);
        if (race && notice.mode == "compatibility")
            PaddockText(PaddockReading(14.F, false, 1.2F), PaddockRgb(0xB9D2DF), "Compatibility Mode", width - 34.F);
        ImGui::Dummy({0, 8});
        const float button = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * .5F;
        selected = PaddockButton(race ? "Join" : "View events", PaddockButtonKind::Confirm, button, 40.F);
        ImGui::SameLine();
        dismiss = PaddockButton("Dismiss", PaddockButtonKind::Plain, button, 40.F);
    }
    occupied += std::max(ImGui::GetWindowHeight(), ImGui::GetCursorPosY() + 14.F) + 10.F;
    ImGui::End();
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(3);
    if (selected) {
        if (race)
            join(notice);
        else
            OpenCommunityEvents();
    }
    if (selected || dismiss)
        board.notices.erase(board.notices.begin());
}
