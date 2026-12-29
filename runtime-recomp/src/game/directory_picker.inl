// Room selection is keyed by server ID. Refreshes may reorder the rows.
// A row only selects. Join, review, queue and spectating stay on the existing path.
struct OlBrowserState {
    unsigned generation = 0;
    std::size_t page = 0;
    int filter = 0;
    std::string selected;
    bool watch = false;
};
OlBrowserState g_ol_browser;

// Test-only render data for the authenticated disposable layout check.
// Never inserted into the directory, accepted by matchmaking or shown in a real session.
bool OlDirectoryPreview() {
    return CompactLayoutStep() == 27 && std::getenv("DKR_OWNED_CHECK_ROOMS") != nullptr;
}
std::shared_ptr<const dkr::online::View> OlDirectoryPresentation() {
    if (!OlDirectoryPreview())
        return dkr::online::view();
    static const auto sample = [] {
        auto v = std::make_shared<dkr::online::View>();
        v->signed_in = v->connected = v->count_available = true;
        v->online = 42;
        v->account_name = "TestRacer";
        const char* names[] = {"Dino Domain GP",    "Island Adventure", "Trophy Night",
                               "Dragon Forest Cup", "Banana League",    "Hidden Valley"};
        const char* hosts[] = {"DinoFan", "Coconut", "StarPilot", "Acorn", "DriftKing", "Trail"};
        const unsigned size[] = {3, 2, 6, 1, 5, 3}, ping[] = {32, 50, 60, 118, 155, 10};
        for (unsigned i = 0; i < std::size(names); ++i) {
            dkr::online::Room room;
            room.id = "preview-" + std::to_string(i);
            room.title = names[i];
            room.host = hosts[i];
            room.phase = i == 2 ? "racing" : "waiting";
            room.racers = size[i];
            room.median_rtt_ms = ping[i];
            room.max_racers = i == 1 ? 4 : 8;
            room.max_spectators = 8;
            room.can_join = i != 2;
            room.can_spectate = true;
            room.compatibility = dkr::online::compatibility();
            v->rooms.push_back(std::move(room));
        }
        return v;
    }();
    return sample;
}

std::string OlRevisionLabel(std::string_view id) {
    if (id == "us.v77")
        return "US v1.0";
    if (id == "us.v80")
        return "US v1.1";
    return "Any US ROM";
}

void OlRoomLine(ImVec2 origin, float width, std::string_view label, unsigned colour, float px = 16.F, bool bold = true,
                bool right = false) {
    auto* draw = ImGui::GetWindowDrawList();
    const auto type = OlRead(px, bold, 1.1F);
    const std::string shown = PaddockEllipsize(type, std::string(label), std::max(1.F, width));
    if (right)
        origin.x += width - PaddockMeasure(type, shown);
    PaddockDrawRun(draw, type, origin, PaddockCol(colour), shown.data(), shown.data() + shown.size());
}

void OlRoomFlag(ImDrawList* draw, ImVec2 p, unsigned colour) {
    const auto ink = PaddockCol(colour);
    draw->AddLine({p.x, p.y}, {p.x, p.y + 20.F}, ink, 2.F);
    draw->AddPolyline(std::array<ImVec2, 6>{{p,
                                             {p.x + 8.F, p.y - 1.F},
                                             {p.x + 17.F, p.y + 1.F},
                                             {p.x + 17.F, p.y + 12.F},
                                             {p.x + 8.F, p.y + 10.F},
                                             {p.x, p.y + 11.F}}}
                          .data(),
                      6, ink, ImDrawFlags_None, 2.F);
}

const dkr::online::Room* DrawOlPicker(float width, float height, const dkr::online::View& snapshot,
                                      const std::string& revision) {
    auto& picker = g_ol_browser;
    std::vector<const dkr::online::Room*> matches;
    std::size_t selected = 0;
    for (const auto& lobby : snapshot.rooms) {
        if (!g_directory_website_lobby.empty() && lobby.id != g_directory_website_lobby)
            continue;
        const bool old = lobby.classic_waiting;
        const auto& phase = old ? lobby.classic_phase : lobby.phase;
        const auto& rom = old ? lobby.classic_revision : lobby.revision;
        const bool available = (old ? lobby.classic_can_join : lobby.can_join) && !lobby.locked &&
                               lobby.compatibility == dkr::online::compatibility() &&
                               (!lobby.official || (!revision.empty() && (rom.empty() || rom == revision)));
        if ((picker.filter == 1 && phase != "waiting") || (picker.filter == 2 && phase != "racing") ||
            (picker.filter == 3 && !available))
            continue;
        if (lobby.id == picker.selected)
            selected = matches.size();
        matches.push_back(&lobby);
    }
    constexpr std::size_t count = 5;
    const std::size_t pages = std::max<std::size_t>(1, (matches.size() + count - 1) / count);
    if (!matches.empty() && matches[selected]->id == picker.selected)
        picker.page = selected / count;
    picker.page = std::min(picker.page, pages - 1);
    const auto top = ImGui::GetCursorScreenPos();
    OlHeading("Public lobbies", 29.F, kOlCream, width - 156.F, 1.2F);
    ImGui::SetCursorScreenPos({top.x + width - 144.F, top.y});
    {
        const OlDisabled disabled(picker.page == 0);
        if (OlButton("<##prev-room", OlTone::Plain, 44.F, "Previous page", 38.F) && picker.page > 0)
            --picker.page;
    }
    OlParagraphAt(ImGui::GetWindowDrawList(), {top.x + width - 98.F, top.y + 8.F},
                  std::to_string(picker.page + 1) + " / " + std::to_string(pages), 16.F, kOlCream, 52.F, true, 1.3F,
                  true);
    ImGui::SetCursorScreenPos({top.x + width - 44.F, top.y});
    {
        const OlDisabled disabled(picker.page + 1 >= pages);
        if (OlButton(">##next-room", OlTone::Plain, 44.F, "Next page", 38.F) && picker.page + 1 < pages)
            ++picker.page;
    }
    if (matches.empty()) {
        ImGui::SetCursorScreenPos({top.x, top.y + 55.F});
        OlParagraph("No matching lobbies. Try another status or refresh the list.", 16.F, kOlSoft, width);
        return nullptr;
    }
    const auto begin = picker.page * count;
    if (selected / count != picker.page || matches[selected]->id != picker.selected) {
        selected = begin;
        picker.selected = matches[begin]->id;
        picker.watch = false;
    }
    const float row = std::clamp((height - 97.F) / 5.F, 55.F, 90.F);
    for (auto i = begin; i < std::min(matches.size(), begin + count); ++i) {
        const auto& lobby = *matches[i];
        ImGui::SetCursorScreenPos({top.x, top.y + 51.F + static_cast<float>(i - begin) * (row + 7.F)});
        ImGui::PushID(lobby.id.c_str());
        const auto press = PaddockBeginPress("##pick-room", {width, row});
        ImGui::PopID();
        if (press.pressed && selected != i) {
            picker.selected = lobby.id;
            selected = i;
            picker.watch = false;
        }
        auto* draw = ImGui::GetWindowDrawList();
        const bool active = selected == i, focus = press.hovered || ImGui::IsItemFocused();
        const auto a = press.min;
        const float y = a.y + .5F * row;
        PaddockPanel(draw, a, press.max,
                     {PaddockRound(10.F), PaddockRgb(active || focus ? 0x14485A : 0x103244),
                      PaddockRgb(active || focus ? 0xFFC25C : 0x1D556C), 1.F});
        if (active)
            draw->AddLine({a.x + 3.F, a.y + 8.F}, {a.x + 3.F, a.y + row - 8.F}, PaddockCol(kOlAmber), 4.F);
        PaddockPanel(draw, {a.x + 15.F, y - 21.F}, {a.x + 57.F, y + 21.F},
                     {PaddockRound(10.F), PaddockRgb(0x155063), PaddockRgb(0x448B94), 1.F});
        OlRoomFlag(draw, {a.x + 28.F, y - 9.F}, 0x56E1C9);
        const bool old = lobby.classic_waiting;
        const auto& phase = old ? lobby.classic_phase : lobby.phase;
        const auto& rom = old ? lobby.classic_revision : lobby.revision;
        const bool mismatch = !rom.empty() && revision != rom;
        const float detail = std::min(112.F, width * .24F);
        OlRoomLine({a.x + 71.F, y - 21.F}, width - detail - 184.F, lobby.title, 0xFFFFFF);
        const auto host = lobby.host.empty() && lobby.official ? std::string("DKR-R Official") : lobby.host;
        OlRoomLine({a.x + 71.F, y + 2.F}, width - detail - 184.F,
                   (lobby.track.empty() ? lobby.official ? "Official" : "Player-hosted" : lobby.track) +
                       std::string(" · ") + host,
                   kOlSoft, 14.F, false);
        OlRoomLine({press.max.x - detail - 109.F, y - 9.F}, detail,
                   mismatch       ? OlRevisionLabel(rom)
                   : lobby.locked ? "Locked"
                                  : DirectoryPhase(phase),
                   mismatch || lobby.locked ? kOlError
                   : phase == "racing"      ? kOlAmber
                                            : kOlGoText,
                   16.F, true, true);
        OlRoomLine({press.max.x - 102.F, y - 9.F}, 55.F,
                   std::to_string(old ? lobby.classic_occupied : lobby.racers) + " / " +
                       std::to_string(old ? 4U : lobby.max_racers),
                   kOlCream, 16.F, true, true);
        if (const auto ping = lobby.median_rtt_ms) {
            const int bars = ping < 75 ? 4 : ping < 140 ? 3 : ping < 220 ? 2 : 1;
            for (int k = 0; k < 4; ++k) {
                const auto x = press.max.x - 36.F + k * 6.F;
                draw->AddRectFilled({x, y + 4.F - k * 4.F}, {x + 4.F, y + 9.F},
                                    PaddockCol(k >= bars  ? 0x416572
                                               : bars < 3 ? kOlAmber
                                                          : kOlGoText));
            }
        }
    }
    return matches[selected];
}

OlRoomPress DrawOlSelected(const dkr::online::Room& lobby, const OlRoom& room, float width, float height,
                           bool* compatibility, bool classic, bool watchOnly) {
    auto pressed = OlRoomPress::None;
    OlPanelLook look;
    look.fill = 0x0C373E;
    look.ring = 0x16BDA8;
    look.ring_width = 1.F;
    const auto origin = ImGui::GetCursorScreenPos();
    DrawOlCard(width, look, [&](float inner) {
        const auto a = ImGui::GetCursorScreenPos();
        auto* draw = ImGui::GetWindowDrawList();
        OlParagraph("SELECTED LOBBY", 14.F, kOlSoft, inner - 54.F, true);
        for (int i = 0; i < 8; ++i) {
            const float x = a.x + inner - 48.F + 6.F * i, y = a.y + 3.F + 6.F * (i % 2);
            draw->AddRectFilled({x, y}, {x + 6.F, y + 6.F}, PaddockCol(kOlAmber));
        }
        PaddockGap(8.F);
        OlHeading(PaddockEllipsize(OlSignType(27.F), room.title, inner), 27.F, kOlCream, inner, 1.2F);
        PaddockGap(12.F);
        const auto at = ImGui::GetCursorScreenPos();
        const auto host = lobby.host.empty() && lobby.official ? std::string("DKR-R Official") : lobby.host;
        draw->AddCircleFilled({at.x + 20.F, at.y + 20.F}, 19.F, PaddockCol(0x1857A4));
        draw->AddCircle({at.x + 20.F, at.y + 20.F}, 19.F, PaddockCol(0xFFE086), 0, 2.F);
        std::string initials;
        for (const unsigned char c : host) {
            if (c >= 128 || initials.size() >= 2)
                break;
            initials += static_cast<char>(std::toupper(c));
        }
        OlParagraphAt(draw, {at.x + 1.F, at.y + 11.F}, initials.empty() ? "?" : initials, 15.F, kOlCream, 38.F, true,
                      1.F, true);
        OlRoomLine({at.x + 50.F, at.y}, inner - 134.F, host, 0xFFFFFF);
        OlRoomLine({at.x + 50.F, at.y + 22.F}, inner - 60.F, lobby.official ? "Coordinator" : "Host", kOlSoft, 14.F,
                   false);
        if (lobby.median_rtt_ms)
            OlRoomLine({at.x + inner - 80.F, at.y + 10.F}, 80.F, std::to_string(lobby.median_rtt_ms) + " ms", kOlGoText,
                       15.F, false, true);
        ImGui::Dummy({inner, 48.F});
        const auto fact = [&](const char* key, const std::string& value, unsigned ink = kOlCream) {
            const auto line = ImGui::GetCursorScreenPos();
            OlRoomLine({line.x, line.y + 7.F}, 111.F, key, kOlSoft, 15.F, false);
            OlRoomLine({line.x + 112.F, line.y + 7.F}, inner - 112.F, value, ink, 15.F, true, true);
            if (PaddockMeasure(OlRead(15.F, true, 1.1F), value) > inner - 112.F &&
                ImGui::IsMouseHoveringRect(line, {line.x + inner, line.y + 33.F}))
                ImGui::SetTooltip("%s", value.c_str());
            draw->AddLine({line.x, line.y + 32.F}, {line.x + inner, line.y + 32.F}, PaddockCol(0x195261));
            ImGui::Dummy({inner, 33.F});
        };
        fact("Game", classic                ? "Compatibility Mode"
                     : !lobby.track.empty() ? lobby.track
                     : lobby.official       ? "Adventure / Tracks"
                                            : "Player-hosted");
        fact("Seats", classic ? room.summary
                              : std::to_string(lobby.racers) + " / " + std::to_string(lobby.max_racers) + " racing · " +
                                    std::to_string(lobby.spectators) + " watching");
        fact("Game ROM",
             lobby.official ? OlRevisionLabel(classic ? lobby.classic_revision : lobby.revision) : "Match the host",
             kOlGoText);
        fact("Session mods", !lobby.official   ? "Check with host"
                             : classic         ? "Original"
                             : lobby.selection ? "Tracks + characters"
                             : lobby.kart_pack ? "13 custom karts"
                                               : "Original");
        if (!room.error.empty())
            OlParagraph(room.error, 14.F, kOlError, inner);
        else if ((!classic && (lobby.selection || lobby.kart_pack || lobby.classic_next)) || lobby.locked ||
                 lobby.queued)
            OlParagraph(room.note, 13.F, kOlSoft, inner);
        if (compatibility) {
            PaddockGap(4.F);
            ImGui::Checkbox("Compatibility Mode (4 racers)", compatibility);
        }
        PaddockGap(std::max(6.F, origin.y + height - 112.F - ImGui::GetCursorScreenPos().y));
        const bool canWatch = room.secondary != nullptr || (watchOnly && !room.action_disabled);
        const bool canRace = !watchOnly && !room.action_disabled;
        const float half = (inner - 7.F) / 2;
        auto& watch = g_ol_browser.watch;
        if (!canWatch || classic)
            watch = false;
        else if (!canRace)
            watch = true;
        {
            const OlDisabled disable(!canRace);
            if (OlButton("Racer", !watch && canRace ? OlTone::Selected : OlTone::Plain, half))
                watch = false;
        }
        ImGui::SameLine(0.F, 7.F);
        {
            const OlDisabled disable(!canWatch);
            if (OlButton("Watch race", watch ? OlTone::Selected : OlTone::Plain, half))
                watch = true;
        }
        PaddockGap(7.F);
        const OlDisabled disable(watch ? !canWatch : !canRace);
        if (OlButton(watch && room.secondary ? room.secondary : room.action, OlTone::Join, inner, nullptr, 46.F))
            pressed = watch && room.secondary ? OlRoomPress::Secondary : OlRoomPress::Action;
    });
    return pressed;
}
