void DrawOlSessionLinks(float width) {
    const bool requested = std::exchange(g_online_page.open_grid_transfer, false);
    if (OlManagedRoom())
        return;
    namespace watch = dkr::runtime::spectators;
    namespace links = dkr::runtime::netplay::links;
    auto* session = &dkr::runtime::netplay::session();
    auto hub = watch::party_link(session);
    struct Snapshot {
        links::Scope scope;
        std::map<links::Pair, links::Sample> samples;
        std::map<links::Id, links::Capacity> capacity;
        links::Handover handover;
        std::set<links::Id> introduced;
        std::string status;
        bool finished = false, directory_public = false;
    };
    Snapshot state;
    watch::PartySnapshot roster;
    bool host = false, waiting = false;
    std::uint64_t local = 0;
    {
        std::scoped_lock lock(hub->mutex);
        if (!hub->enabled || !hub->admitted || hub->coordinator || hub->host_routes_only)
            return;
        state.scope = hub->links.scope;
        state.samples = hub->links.samples;
        state.capacity = hub->links.capacity;
        state.handover = hub->links.handover;
        state.status = hub->links.status;
        state.finished = hub->links.finished;
        state.directory_public = hub->links.directory_public;
        for (const auto& [id, intro] : hub->links.introduced)
            state.introduced.insert(id);
        roster = hub->party.snapshot();
        host = hub->host;
        local = hub->local;
        waiting = !hub->launch && !hub->running && !hub->stopping;
    }
    auto name = [&](std::uint64_t id) {
        const auto at =
            std::find_if(roster.members.begin(), roster.members.end(), [&](const auto& m) { return m.id == id; });
        return at == roster.members.end() ? std::string("Player") : at->name;
    };
    constexpr const char* choices = "Host transfer###session-host-panel";
    static links::Id last_room = 0, last_serial = 0, selected = 0, reviewed_generation = 0;
    static bool reviewing = false, focus_picker = false, focus_cancel = false;
    const auto& offered = state.handover.proposal();
    const bool incoming = offered && state.handover.phase() == links::Phase::Offered && offered->successor == local;
    const bool new_offer = incoming && (state.scope.room != last_room || offered->serial != last_serial);
    // Back dismisses the panel without voting. Keep an unanswered offer reachable.
    const bool reopen = waiting && incoming && !new_offer && !ImGui::IsPopupOpen(choices) &&
                        OlButton("Review host offer", OlTone::Plain);
    if (waiting && ((requested && host) || new_offer || reopen)) {
        last_room = state.scope.room;
        last_serial = offered ? offered->serial : 0;
        selected = 0;
        reviewing = false;
        focus_picker = host;
        focus_cancel = false;
        ImGui::OpenPopup(choices);
    }
    if (!state.status.empty())
        OlParagraph(state.status, 14.F, kOlSoft, width);
    if (state.finished && state.handover.phase() == links::Phase::Committed && offered)
        OlParagraph("Host changed. " + name(offered->successor) + " is hosting.", 15.F, kOlCream, width, true);
    if (!ImGui::IsPopupOpen(choices))
        return;
    const auto* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, {.5F, .5F});
    ImGui::SetNextWindowSize({std::min(850.F, vp->WorkSize.x - 32.F), std::min(440.F, vp->WorkSize.y - 32.F)});
    if (!BeginPaddockModalWindow(choices, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings))
        return;
    const bool back =
        !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId) &&
        (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false) || ImGui::IsKeyPressed(ImGuiKey_Escape, false));
    if (last_room != state.scope.room || !waiting) {
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }
    ImGui::BeginChild("##host-links", {0.F, -62.F}, false);
    DrawOlFeature(
        std::max(1.F, ImGui::GetContentRegionAvail().x - 8.F), host ? "Choose a new lobby host" : "Transfer details",
        "", [&](float inner) {
            const auto now = links::Clock::now();
            unsigned active = 0;
            for (const auto& [pair, sample] : state.samples)
                if (pair.first == local && links::input_pair(state.scope, pair.first, pair.second) &&
                    sample.observations && now - sample.measured < std::chrono::seconds(2))
                    ++active;
            OlParagraph(std::to_string(active) + " measured direct racer connections", 14.F, kOlSoft, inner);
            const auto best = links::recommend(state.scope, state.samples, state.capacity, now);
            if (best) {
                OlParagraph("Suggested host: " + name(best->member), 16.F, kOlCream, inner, true);
                OlParagraph(best->reason, 14.F, kOlSoft, inner);
            }
            const auto phase = state.handover.phase();
            const bool active_transfer = phase == links::Phase::Offered || phase == links::Phase::Preparing ||
                                         phase == links::Phase::Committing ||
                                         (phase == links::Phase::Committed && !state.finished);
            if (!state.status.empty())
                OlParagraph(state.status, 14.F, kOlSoft, inner);
            if (state.finished && phase == links::Phase::Committed) {
                const auto& committed = state.handover.proposal();
                if (committed)
                    OlParagraph("Host changed. " + name(committed->successor) + " is hosting.", 15.F, kOlCream, inner,
                                true);
            }
            if (active_transfer) {
                reviewing = false;
                if (offered)
                    OlParagraph("Proposed host: " + name(offered->successor), 16.F, kOlCream, inner, true);
                OlParagraph(state.handover.status(), 15.F, kOlCream, inner, true);
                const auto& proposal = state.handover.proposal();
                if (proposal && proposal->successor == local && phase == links::Phase::Offered) {
                    const bool hidden = state.directory_public && dkr::online::view()->hidden;
                    if (hidden)
                        OlParagraph("Turn off Appear offline before accepting this public lobby.", 14.F, kOlSoft,
                                    inner);
                    {
                        const OlDisabled disabled(hidden);
                        if (OlButton("Accept transfer", OlTone::Go)) {
                            std::scoped_lock lock(hub->mutex);
                            if (hub->links.handover.proposal() == proposal &&
                                hub->links.handover.phase() == links::Phase::Offered)
                                hub->links.consent = true;
                        }
                    }
                    if (inner >=
                        OlButtonWidth("Accept transfer", OlTone::Go) + OlButtonWidth("Decline transfer") + 10.F)
                        ImGui::SameLine(0.F, 10.F);
                    else
                        PaddockGap(6.F);
                    if (OlButton("Decline transfer")) {
                        std::scoped_lock lock(hub->mutex);
                        if (hub->links.handover.proposal() == proposal &&
                            hub->links.handover.phase() == links::Phase::Offered)
                            hub->links.consent = false;
                    }
                    ImGui::SetItemDefaultFocus();
                }
                if (host && (phase == links::Phase::Offered || phase == links::Phase::Preparing) &&
                    OlButton("Cancel transfer")) {
                    std::scoped_lock lock(hub->mutex);
                    if (hub->links.handover.proposal() == proposal && hub->links.handover.phase() == phase)
                        hub->links.cancel = true;
                }
            } else if (host && waiting) {
                const bool supported = links::valid(state.scope) && state.scope.host == local &&
                                       state.scope.members.size() == roster.members.size() &&
                                       std::all_of(state.scope.members.begin(), state.scope.members.end(),
                                                   [](const auto& m) { return m.capable; });
                if (!supported) {
                    reviewing = false;
                    OlParagraph("Waiting for every player to confirm host-transfer support.", 14.F, kOlSoft, inner);
                    return;
                }
                std::vector<std::string> labels;
                std::vector<links::Id> ids;
                for (const auto& member : roster.members) {
                    if (member.id == local || !member.connected)
                        continue;
                    ids.push_back(member.id);
                    labels.push_back(member.name + (member.role == watch::Role::Spectator ? " (spectator)" : ""));
                }
                if (ids.empty()) {
                    reviewing = false;
                    OlParagraph("Another player needs to join before you can transfer host.", 15.F, kOlSoft, inner);
                    return;
                }
                if (reviewing && (reviewed_generation != roster.generation ||
                                  std::find(ids.begin(), ids.end(), selected) == ids.end())) {
                    reviewing = false;
                    focus_picker = true;
                    selected = 0;
                    OlNotify("The lobby changed. Choose the player again.");
                }
                if (!reviewing) {
                    if (!selected && best)
                        selected = best->member;
                    const auto at = std::find(ids.begin(), ids.end(), selected);
                    int index = at == ids.end() ? 0 : int(at - ids.begin());
                    if (std::exchange(focus_picker, false))
                        ImGui::SetKeyboardFocusHere();
                    OlSelect("host-successor", "Transfer to", &index, labels, inner);
                    selected = ids[index];
                    PaddockGap(8.F);
                    if (OlButton("Review transfer", OlTone::Plain)) {
                        reviewed_generation = roster.generation;
                        reviewing = true;
                        focus_cancel = true;
                    }
                    return;
                }
                OlParagraph("Offer the lobby to " + name(selected) + "?", 17.F, kOlCream, inner, true);
                OlParagraph("Stay connected until they accept and the transfer finishes.", 15.F, kOlSoft, inner);
                PaddockGap(8.F);
                if (std::exchange(focus_cancel, false))
                    ImGui::SetKeyboardFocusHere();
                if (OlButton("Choose another player")) {
                    reviewing = false;
                    focus_picker = true;
                    return;
                }
                if (inner >=
                    OlButtonWidth("Choose another player") + OlButtonWidth("Offer transfer", OlTone::Go) + 10.F)
                    ImGui::SameLine(0.F, 10.F);
                for (const auto& member : roster.members)
                    if (member.id == selected && member.id != local && member.connected) {
                        ImGui::PushID(std::to_string(member.id).c_str());
                        if (OlButton("Offer transfer", OlTone::Go)) {
                            bool owns_save = false;
                            {
                                std::scoped_lock lock(hub->mutex);
                                owns_save = hub->links.save_owner == local;
                            }
                            std::vector<std::uint8_t> paks, records;
                            std::string error;
                            if (owns_save) {
                                std::vector<std::uint8_t> seed;
                                std::filesystem::path owner;
                                if (!dkr::runtime::saves::read_online_adventure(true, state.scope.room, seed, owner,
                                                                                error) ||
                                    !dkr::runtime::saves::read_experimental_online_paks(true, state.scope.room, paks,
                                                                                        error)) {
                                    OlNotify(error);
                                    ImGui::PopID();
                                    continue;
                                }
                                const auto path = owner.parent_path() / "custom-records-v1.bin";
                                std::error_code ec;
                                if (std::filesystem::exists(path, ec)) {
                                    const auto size = std::filesystem::file_size(path, ec);
                                    if (ec || size > 20 + 8192 * 76)
                                        error = "The online records could not be prepared for transfer.";
                                    else {
                                        std::ifstream input(path, std::ios::binary);
                                        records.resize(std::size_t(size));
                                        if (!input.read(reinterpret_cast<char*>(records.data()),
                                                        std::streamsize(records.size())) ||
                                            !dkr::runtime::saves::records::valid(records))
                                            error = "The online records need recovery before transferring host.";
                                    }
                                }
                            }
                            if (error.empty() && !OlManagedRoom()) {
                                std::scoped_lock lock(hub->mutex);
                                if (!hub->enabled || !hub->admitted || !hub->host || hub->coordinator ||
                                    hub->host_routes_only || hub->launch || hub->running || hub->stopping ||
                                    hub->local != local || hub->links.scope != state.scope ||
                                    hub->party.snapshot().generation != reviewed_generation ||
                                    (hub->links.save_owner == local) != owns_save ||
                                    hub->links.handover.phase() != phase || hub->links.request) {
                                    error = "The lobby changed. Review the transfer again.";
                                } else {
                                    if (owns_save) {
                                        hub->links.save_paks = std::move(paks);
                                        hub->links.save_records = std::move(records);
                                    }
                                    hub->links.request = member.id;
                                }
                                reviewing = false;
                                focus_picker = true;
                            }
                            if (!error.empty())
                                OlNotify(error);
                        }
                        ImGui::PopID();
                        PaddockGap(4.F);
                    }
            }
        });
    ImGui::EndChild();
    if (OlButton("Back") || back) {
        if (reviewing) {
            reviewing = false;
            focus_picker = true;
        } else
            ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
    PaddockGap(12.F);
}
void DrawOlJoiningProgress(float width, const OnlineFrame& frame) {
    DrawOlSessionLinks(width);
    if (frame.view.host)
        return; // The host retains the existing approval cards.
    const auto rows = dkr::online_stability::control(&dkr::runtime::netplay::session())->joins();
    if (rows.empty())
        return;
    DrawOlFeature(width, "Joining players", "Session preparation is approved by the host.", [&](float inner) {
        for (const auto& row : rows) {
            ImGui::PushID(std::to_string(row.request).c_str());
            OlParagraph(row.name, 16.F, kOlCream, inner, true);
            OlParagraph(dkr::online_stability::stage_text(row.stage), 14.F, kOlSoft, inner);
            if (row.total && (row.stage == dkr::online_stability::Stage::Downloading ||
                              row.stage == dkr::online_stability::Stage::Queued)) {
                char label[96]{};
                std::snprintf(label, sizeof(label), "%.1f / %.1f MiB", double(row.received) / (1024 * 1024),
                              double(row.total) / (1024 * 1024));
                ImGui::ProgressBar(std::clamp(float(row.received) / float(row.total), 0.F, 1.F), {inner, 24.F}, label);
            }
            PaddockGap(8.F);
            ImGui::PopID();
        }
    });
    PaddockGap(16.F);
}
void DrawOlLiveDelay(float width) {
    const auto view = dkr::online_stability::control(&dkr::runtime::netplay::session())->delay();
    if (!view.requested)
        return;
    const auto text = std::string("Dynamic Input Delay: ") + std::to_string(view.frames) + " frames (" +
                      std::to_string((view.frames * 1000 + 15) / 30) + " ms added) - " + view.reason;
    OlParagraph(text, 14.F, kOlSoft, width);
}
