#include "../library_ui/play_tools.inl"
#include "../library_ui/greeting_ui.inl"
// Included by runtime_ui.cpp inside its UI namespace, after
// runtime_mod_library_ui.inl. Presentation only: ROM selection, launch and
// Track Lab changes go through the same launcher helpers as before.
//
// PLAY in the look of tools/launcher-html (pages/play.js, styles/pages.css):
// the ROM pass, what changes START, and START itself.

// ------------------------------------------------------------ race buttons

// A launcher race button painted in the paddock's CSS pixels (.race-button),
// so pages can give it depth, a soft hover and their own press feedback.
struct RaceButtonLook {
    unsigned fill = 0x0A6EA1;   // --blue
    unsigned border = 0x296B70; // --border
    unsigned border_alpha = 255U;
    unsigned text = 0xFFF6DA;
    float font_px = 19.0F;
    float drop = 0.0F; // box-shadow: 0 <drop> 0 <drop_colour>
    unsigned drop_colour = 0x000000;
    unsigned highlight_alpha = 0U; // box-shadow: inset 0 1px 0 #fff<alpha>
    unsigned ring_alpha = 0U;      // box-shadow: 0 0 0 1px #fff<alpha>
    float hover_in = 0.0F;         // checker fade-in; 0 is instant
    float ellipsis_spread = 0.0F;
    bool sink = false;       // presses down into its base, no scale
    bool text_shadow = true; // text-shadow: 0 2px 0 #00000038
};

bool PaddockRaceButton(const char* label, ImVec2 size, const RaceButtonLook& look) {
    const auto caption = dkr::localisation::label(label);
    label = caption.c_str();
    const PaddockPress press = PaddockBeginPress(label, size, 0.15F, 0.15F);
    const bool lit = press.hovered || press.focused;
    const float amount = look.hover_in > 0.0F
                             ? PaddockEase(PaddockTween(PaddockKey("race-hover", press.id), lit, look.hover_in, 0.0F))
                             : (lit ? 1.0F : 0.0F);
    const float sunk =
        look.sink
            ? PaddockEase(PaddockTween(PaddockKey("race-sink", press.id), press.held && press.hovered, 0.08F, 0.2F))
            : 0.0F;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float offset = 2.0F * sunk;
    const ImVec2 a{press.min.x, press.min.y + offset};
    const ImVec2 b{press.max.x, press.max.y + offset};
    const PaddockRadii radii = PaddockRound(12.0F);
    if (look.ring_alpha != 0U) {
        PaddockStroke(draw, {press.min.x - 1.0F, press.min.y - 1.0F}, {press.max.x + 1.0F, press.max.y + 1.0F},
                      PaddockRound(13.0F), PaddockCol(0xFFFFFF, look.ring_alpha), 1.0F);
    }
    if (look.drop > 0.0F) {
        const float drop = look.drop - offset;
        PaddockFill(draw, {a.x, a.y + drop}, {b.x, b.y + drop}, radii, PaddockCol(look.drop_colour));
    }
    PaddockFill(draw, a, b, radii, PaddockCol(look.fill));
    if (look.highlight_alpha != 0U) {
        draw->PushClipRect({a.x, a.y + 1.0F}, {b.x, a.y + 2.0F}, true);
        PaddockFill(draw, {a.x + 1.0F, a.y + 1.0F}, {b.x - 1.0F, b.y - 1.0F}, PaddockRound(11.0F),
                    PaddockCol(0xFFFFFF, look.highlight_alpha));
        draw->PopClipRect();
    }
    const ImU32 border = PaddockMix(PaddockRgb(look.border, look.border_alpha), PaddockRgb(0xFFDA63), press.hover);
    PaddockStroke(draw, a, b, radii, PaddockApply(border), 1.0F);

    const PaddockType type = PaddockSign(look.font_px, 1.0F, 0.0F);
    const char* end = PaddockLabelEnd(label);
    if (lit && amount > 0.0F) {
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 12.0F);
        ImGui::DrawRaceButtonHover(label, a, b, amount, look.hover_in > 0.0F ? 0.9F + 0.1F * amount : 1.0F, type.font,
                                   type.size, look.ellipsis_spread);
        ImGui::PopStyleVar();
    } else {
        const float text_width = ImGui::RaceLabelWidth(type.font, type.size, label, end, look.ellipsis_spread);
        const float text_height = type.font->CalcTextSizeA(type.size, FLT_MAX, 0.0F, label, end).y;
        const ImVec2 at{std::round(a.x + (b.x - a.x - text_width) * 0.5F),
                        std::round(a.y + (b.y - a.y - text_height) * 0.5F)};
        draw->PushClipRect(a, b, true);
        if (look.text_shadow) {
            ImGui::DrawRaceLabel(draw, type.font, type.size, {at.x, at.y + 2.0F}, PaddockCol(0x000000, 56U), label, end,
                                 look.ellipsis_spread);
        }
        ImGui::DrawRaceLabel(draw, type.font, type.size, at, PaddockCol(look.text), label, end, look.ellipsis_spread);
        draw->PopClipRect();
    }
    PaddockEndPress(press, 12.0F, look.sink ? 1.0F : 0.96F);
    return press.pressed;
}

float PaddockRaceButtonWidth(const char* label, float font_px = 19.0F, float ellipsis_spread = 0.0F) {
    const auto caption = dkr::localisation::label(label);
    label = caption.c_str();
    const PaddockType type = PaddockSign(font_px, 1.0F, 0.0F);
    const char* end = PaddockLabelEnd(label);
    return std::ceil(ImGui::RaceLabelWidth(type.font, type.size, label, end, ellipsis_spread) + 32.0F + 2.0F);
}

// ------------------------------------------------------------ play page

constexpr const char* kRomChoosePrompt = "Choose your Diddy Kong Racing ROM.";

struct PlayPageContext {
    std::filesystem::path& selected_rom;
    std::string& rom_status;
    bool& rom_ready;
    std::vector<RomCatalogEntry>& rom_catalog;
    bool& launch_requested;
    dkr::runtime::rom::Revision& selected_revision;
};

// The launcher's ROM selection while a launcher frame is being drawn; the
// in-game overlay has none.
const PlayPageContext* g_launcher_rom = nullptr;

enum class RomSelectResult { None, Switched, Add };
// Defined in runtime_settings_ui.inl.
RomSelectResult DrawRomSelect(const char* id, float width, bool compact, bool disabled, const char* reason);

// Something that changes what START does, shown right above it.
struct PlayNotice {
    std::string key;
    std::string title;
    std::string body;
    bool warning = false;
    std::string action;
};

struct PlayPageState {
    int section = 0;
    bool section_changed = false;
    ImGuiContext* context = nullptr;
    int last_frame = -100;
    bool was_ready = false;
    double arrived_at = -10.0; // a ROM was just loaded (PaddockClock)
    // The last ROM removed from the list and where it sat, so Remove can be
    // undone while the page stays open.
    std::filesystem::path removed;
    std::size_t removed_index = 0;
    bool notices_known = false; // nothing animates on page load
    std::set<std::string> shown;
    std::map<std::string, double> entered;
    std::optional<PlayNotice> leaving;
    bool play_requested = false;
    bool quit_requested = false;
    float leaving_height = 0.0F;
    double leaving_at = -10.0;
    enum class Focus { None, Start, Browse, Rom } focus = Focus::None;
};
PlayPageState g_play_page;

// Content that fades up by `offset` px after `delay` seconds.
class PaddockFadeUp {
  public:
    PaddockFadeUp(double started_at, float delay, float duration, float offset)
        : draw_(ImGui::GetWindowDrawList()), first_vertex_(draw_->VtxBuffer.Size), started_at_(started_at),
          delay_(delay), duration_(duration), offset_(offset) {}
    PaddockFadeUp(const PaddockFadeUp&) = delete;
    PaddockFadeUp& operator=(const PaddockFadeUp&) = delete;
    ~PaddockFadeUp() {
        const float elapsed = static_cast<float>(PaddockClock() - started_at_) - delay_;
        const float progress = PaddockEase(elapsed / duration_);
        if (progress >= 1.0F)
            return;
        for (int vertex = first_vertex_; vertex < draw_->VtxBuffer.Size; ++vertex) {
            ImDrawVert& v = draw_->VtxBuffer[vertex];
            v.pos.y += offset_ * (1.0F - progress);
            const ImU32 alpha = (v.col >> IM_COL32_A_SHIFT) & 0xFFU;
            v.col =
                (v.col & ~IM_COL32_A_MASK) | (static_cast<ImU32>(std::lround(alpha * progress)) << IM_COL32_A_SHIFT);
        }
    }

  private:
    ImDrawList* draw_;
    int first_vertex_;
    double started_at_;
    float delay_;
    float duration_;
    float offset_;
};

// .play-text-button: an underlined action on the dark ROM card.
float PlayTextButtonWidth(const char* label) {
    const auto caption = dkr::localisation::label(label);
    label = caption.c_str();
    return std::ceil(PaddockMeasure(PaddockReading(14.0F, true, 1.0F), label, PaddockLabelEnd(label)) + 16.0F);
}

bool PlayTextButton(const char* label, bool destructive) {
    const auto caption = dkr::localisation::label(label);
    label = caption.c_str();
    const PaddockType type = PaddockReading(14.0F, true, 1.0F);
    const char* end = PaddockLabelEnd(label);
    const PaddockPress press = PaddockBeginPress(label, {PlayTextButtonWidth(label), 44.0F});
    ImDrawList* draw = ImGui::GetWindowDrawList();
    PaddockFill(draw, press.min, press.max, PaddockRound(6.0F),
                PaddockCol(0xFFFFFF, static_cast<unsigned>(16.0F * press.hover)));
    const ImU32 colour = PaddockCol(destructive ? 0xFFAA97U : 0x54C9ADU);
    const float top = std::round(press.min.y + (44.0F - type.line) * 0.5F);
    PaddockDrawRun(draw, type, {press.min.x + 8.0F, top}, colour, label, end);
    const float baseline = top + (type.line - type.content) * 0.5F + type.ascent;
    draw->AddRectFilled({press.min.x + 8.0F, std::round(baseline + 4.0F)},
                        {press.max.x - 8.0F, std::round(baseline + 5.0F)}, colour);
    PaddockEndPress(press, 6.0F);
    return press.pressed;
}

// The action of a launch notice (.play-notice .mods-button).
float PlayNoticeButtonWidth(const char* label) {
    const auto caption = dkr::localisation::label(label);
    label = caption.c_str();
    return std::ceil(PaddockMeasure(PaddockReading(13.0F, true, 1.4F), label, PaddockLabelEnd(label)) + 32.0F);
}

bool PlayNoticeButton(const char* label) {
    const auto caption = dkr::localisation::label(label);
    label = caption.c_str();
    const PaddockType type = PaddockReading(13.0F, true, 1.4F);
    const char* end = PaddockLabelEnd(label);
    const PaddockPress press = PaddockBeginPress(label, {PlayNoticeButtonWidth(label), 42.0F});
    ImDrawList* draw = ImGui::GetWindowDrawList();
    PaddockStroke(draw, {press.min.x - 1.0F, press.min.y - 1.0F}, {press.max.x + 1.0F, press.max.y + 1.0F},
                  PaddockRound(7.0F), PaddockCol(0xFFFFFF, static_cast<unsigned>(31.0F + 20.0F * press.hover)), 1.0F);
    PaddockFill(draw, press.min, press.max, PaddockRound(6.0F),
                PaddockCol(0xFFFFFF, static_cast<unsigned>(15.0F + 10.0F * press.hover)));
    PaddockDrawRun(draw, type, {press.min.x + 16.0F, std::round(press.min.y + (42.0F - type.line) * 0.5F)},
                   PaddockCol(0xEAF3F5), label, end);
    PaddockEndPress(press, 6.0F);
    return press.pressed;
}

struct PlayNoticeLayout {
    float height = 0.0F;
    bool one_row = true;
    float text_width = 0.0F;
    float title_height = 0.0F;
};

PlayNoticeLayout MeasurePlayNotice(const PlayNotice& notice, float width) {
    const PaddockType strong = PaddockReading(15.0F, true, 1.4F);
    const PaddockType body = PaddockReading(14.0F, false, 1.5F);
    const float inner = width - 20.0F - 12.0F;
    const float button = PlayNoticeButtonWidth(notice.action.c_str());
    PlayNoticeLayout layout;
    layout.one_row = 320.0F + 20.0F + button <= inner;
    layout.text_width = layout.one_row ? inner - 20.0F - button : inner;
    layout.title_height = PaddockTextHeight(strong, notice.title, layout.text_width, true);
    const float text = layout.title_height + 2.0F + PaddockTextHeight(body, notice.body, layout.text_width);
    layout.height = layout.one_row ? 13.0F + std::max(text, 42.0F) + 13.0F : 13.0F + text + 12.0F + 42.0F + 13.0F;
    return layout;
}

// Draws a notice at the cursor; returns whether its action was pressed.
bool DrawPlayNotice(const PlayNotice& notice, float width, bool locked) {
    const PlayNoticeLayout layout = MeasurePlayNotice(notice, width);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const ImVec2 end{at.x + width, at.y + layout.height};
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const unsigned fill = notice.warning ? 0x42341DU : 0x092E42U;
    const unsigned stripe = notice.warning ? 0xFFAB14U : 0xFFC453U;
    // box-shadow: inset 3px 0 follows the rounded corners.
    PaddockFill(draw, at, end, PaddockRound(18.0F), PaddockCol(stripe));
    draw->PushClipRect(at, end, true);
    PaddockFill(draw, {at.x + 3.0F, at.y}, {end.x + 3.0F, end.y}, PaddockRound(18.0F), PaddockCol(fill));
    draw->PopClipRect();

    const PaddockType strong = PaddockReading(15.0F, true, 1.4F);
    const PaddockType body = PaddockReading(14.0F, false, 1.5F);
    const float text_height = layout.title_height + 2.0F + PaddockTextHeight(body, notice.body, layout.text_width);
    const float text_top =
        layout.one_row ? at.y + 13.0F + std::round((std::max(text_height, 42.0F) - text_height) * 0.5F) : at.y + 13.0F;
    PaddockTextStyle title_style;
    title_style.colour = PaddockCol(notice.warning ? 0xFFECCBU : 0xFFE4A5U);
    PaddockTextAt(draw, strong, {at.x + 20.0F, text_top}, layout.text_width, notice.title, title_style, true);
    PaddockTextStyle body_style;
    body_style.colour = PaddockCol(notice.warning ? 0xFFDC9AU : 0xC7DCE6U);
    PaddockTextAt(draw, body, {at.x + 20.0F, text_top + layout.title_height + 2.0F}, layout.text_width, notice.body,
                  body_style);

    const float button = PlayNoticeButtonWidth(notice.action.c_str());
    const ImVec2 button_at = layout.one_row
                                 ? ImVec2{end.x - 12.0F - button, at.y + std::round((layout.height - 42.0F) * 0.5F)}
                                 : ImVec2{at.x + 20.0F, end.y - 13.0F - 42.0F};
    ImGui::SetCursorScreenPos(button_at);
    ImGui::BeginDisabled(locked);
    const std::string id = notice.action + "##" + notice.key;
    const bool pressed = PlayNoticeButton(id.c_str());
    ImGui::EndDisabled();
    ImGui::SetCursorScreenPos(at);
    ImGui::Dummy({width, layout.height});
    return pressed;
}

void DrawPlayLights(ImDrawList* draw, ImVec2 at, bool ready, double arrived_at) {
    // A ROM just loaded: the lights run red, amber, green once.
    const float t = static_cast<float>(PaddockClock() - arrived_at);
    const bool arriving = ready && t >= 0.0F && t < 0.56F;
    PaddockFill(draw, at, {at.x + 42.0F, at.y + 112.0F}, PaddockRound(21.0F), PaddockCol(0x0C1922));
    const ImU32 off = PaddockRgb(0x4E5B5B);
    const auto ease_in = [](float x) {
        x = std::clamp(x, 0.0F, 1.0F);
        return x * x * x;
    };
    ImU32 red = ready ? off : PaddockRgb(0xEC3627);
    ImU32 amber = ready ? off : PaddockRgb(0xFFAE18);
    ImU32 green = ready ? PaddockRgb(0x20DA81) : off;
    float green_scale = 1.0F;
    if (arriving) {
        red = PaddockMix(PaddockRgb(0xEC3627), off, ease_in((t - 0.12F) / 0.12F));
        amber = PaddockMix(PaddockRgb(0xFFAE18), off, ease_in((t - 0.24F) / 0.12F));
        const float grow = PaddockEase((t - 0.36F) / 0.2F);
        green = PaddockMix(off, PaddockRgb(0x20DA81), grow);
        green_scale = 0.6F + 0.4F * grow;
    }
    draw->AddCircleFilled({at.x + 21.0F, at.y + 24.0F}, 9.0F, PaddockApply(red), 24);
    draw->AddCircleFilled({at.x + 21.0F, at.y + 56.0F}, 9.0F, PaddockApply(amber), 24);
    draw->AddCircleFilled({at.x + 21.0F, at.y + 88.0F}, 9.0F * green_scale, PaddockApply(green), 24);
}

void RemoveSelectedRom(const PlayPageContext& play) {
    const std::string key = RomPathKey(play.selected_rom);
    const auto found = std::find_if(play.rom_catalog.begin(), play.rom_catalog.end(),
                                    [&](const RomCatalogEntry& entry) { return entry.key == key; });
    g_play_page.removed_index = found == play.rom_catalog.end()
                                    ? play.rom_catalog.size()
                                    : static_cast<std::size_t>(found - play.rom_catalog.begin());
    g_play_page.removed = play.selected_rom;
    std::erase_if(play.rom_catalog, [&](const RomCatalogEntry& entry) { return entry.key == key; });
    SaveRomCatalog(play.rom_catalog);
    play.selected_rom.clear();
    play.selected_revision = dkr::runtime::rom::Revision::Unsupported;
    play.rom_ready = false;
    play.rom_status = kRomChoosePrompt;
    g_mod_browser_revision = 0U;
    while (!play.rom_catalog.empty() && !play.rom_ready) {
        const RomCatalogEntry next = play.rom_catalog.front();
        play.rom_ready =
            SelectCatalogRom(next, play.selected_rom, play.rom_catalog, play.rom_status, play.selected_revision);
    }
    if (!play.rom_ready)
        SaveLastRom({});
}

void UndoRemoveRom(const PlayPageContext& play) {
    const std::filesystem::path path = std::exchange(g_play_page.removed, {});
    std::string error;
    dkr::runtime::rom::Identity identity{};
    if (!dkr::runtime::ValidateRomForLauncher(path, identity, error)) {
        play.rom_status = error;
        return;
    }
    CommitRomSelection(path, identity, play.selected_rom, play.rom_catalog, play.rom_status, play.selected_revision);
    // Back where it was in the list.
    const std::string key = RomPathKey(play.selected_rom);
    const auto found = std::find_if(play.rom_catalog.begin(), play.rom_catalog.end(),
                                    [&](const RomCatalogEntry& entry) { return entry.key == key; });
    if (found != play.rom_catalog.end()) {
        const RomCatalogEntry entry = *found;
        play.rom_catalog.erase(found);
        const std::size_t index = std::min(g_play_page.removed_index, play.rom_catalog.size());
        play.rom_catalog.insert(play.rom_catalog.begin() + static_cast<std::ptrdiff_t>(index), entry);
        SaveRomCatalog(play.rom_catalog);
    }
    play.rom_ready = true;
}

std::vector<PlayNotice> BuildPlayNotices(bool rom_ready) {
    namespace tracks_ns = dkr::runtime::custom_tracks;
    std::vector<PlayNotice> notices;
    if (!dkr::session_content::next_enabled.load())
        return notices;
    const std::string armed = tracks_ns::armed_track_id();
    if (!armed.empty()) {
        std::string name = armed;
        for (const auto& track : tracks_ns::tracks()) {
            if (track.id == armed) {
                name = track.name;
                break;
            }
        }
        notices.push_back({"test", dkr::localisation::format("play.track_preview", {{"name", name}}),
                           tracks_ns::auto_boot_enabled()
                               ? std::string(dkr::localisation::source("Starts directly in this track as Diddy."))
                               : std::string(dkr::localisation::source("Uses Modern graphics.")),
                           false, "Stop testing"});
    }
    if (rom_ready && g_mod_browser_revision != 0U) {
        std::vector<std::string> names;
        for (const auto& browser : g_mod_browsers) {
            for (const auto& card : browser.all) {
                if (card.item.enabled && !card.item.hidden &&
                    !dkr::mods::browser::compatible(card, g_mod_browser_revision)) {
                    names.push_back(card.item.name);
                }
            }
        }
        if (!names.empty()) {
            std::string list;
            for (const auto& name : names)
                list += (list.empty() ? "" : ", ") + name;
            notices.push_back({"mods", dkr::localisation::plural("play.mods_prepare", names.size()),
                               dkr::localisation::format("play.mods_prepare_help", {{"names", list}}), true,
                               "Open Mods"});
        }
    }
    return notices;
}

void DrawLanguageSetting(float);
#include "../library_ui/save_indicator.inl"
#include "../library_ui/automatic_ui.inl"
#include "../library_ui/handoff_ui.inl"

void DrawPlayPortableSetting(float width, bool entered, bool live) {
    if (!dkr::runtime::portable::supported())
        return;
    // Inspect only on page entry or an explicit click, never per-frame I/O.
    static bool portable_enabled = false;
    static std::string portable_status;
    if (entered)
        portable_enabled = dkr::runtime::portable::enabled();
    ImGui::BeginDisabled(live);
    if (PaddockCheckbox("##portable-mode", "Portable mode", &portable_enabled, width)) {
        if (!dkr::runtime::portable::set_enabled(portable_enabled, portable_status))
            portable_enabled = dkr::runtime::portable::enabled();
        else
            portable_status.clear();
    }
    ImGui::EndDisabled();
    const auto help = PaddockReading(13.F, false, 1.4F);
    PaddockText(help, PaddockRgb(0xB0C9CC), "Keep saves and settings beside DKR-R.", width);
    if (!portable_status.empty())
        DrawIssue(portable_status, dkr::runtime::copy::Area::Portable);
    if (portable_enabled != dkr::runtime::portable::enabled_at_startup()) {
        PaddockGap(4.F);
        PaddockText(help, PaddockRgb(0xFFAB14), "Restart DKR-R to apply.", width);
        PaddockText(help, PaddockRgb(0xB0C9CC), "Existing saves aren't moved automatically.", width);
    }
    PaddockGap(6.F);
}

void SettingsLabel(std::string_view label, float width);
void DrawOlProfileAvatar(ImDrawList*, ImVec2, float, std::string_view, const std::string&, bool);

void DrawPlayDiscordAccount(float width, bool locked) {
    auto& store = dkr::store::service();
    const auto account = store.view();
    if (account->user.is_null()) {
        ImGui::BeginDisabled(locked);
        if (account->signing_in) {
            StoreNote(account->status, width);
            PaddockGap(6.F);
            const auto cancel = dkr::localisation::label("Cancel sign-in");
            const auto kind = PaddockButtonKind::Plain;
            if (PaddockButton(cancel.c_str(), kind, std::min(width, PaddockButtonWidth(cancel.c_str(), kind)), 44.F))
                store.cancel_login();
        } else {
            constexpr float gap = 12.F;
            const auto login = dkr::localisation::label("Log in with Discord");
            const auto kind = PaddockButtonKind::Primary;
            const float button_width = std::min(width, PaddockButtonWidth(login.c_str(), kind));
            if (PaddockButton(login.c_str(), kind, button_width, 44.F))
                store.login();
            const bool paired = width - button_width - gap >= 145.F;
            if (paired)
                ImGui::SameLine(0.F, gap);
            bool remember = account->remember;
            const std::string stay_logged_in(dkr::localisation::source("Stay logged in"));
            if (PaddockCheckbox("##play-discord-remember", stay_logged_in.c_str(), &remember,
                                paired ? width - button_width - gap : width))
                store.remember(remember);
            PaddockGap(6.F);
            const auto other_device = dkr::localisation::label("Sign in on another device");
            if (PaddockButton(other_device.c_str(), PaddockButtonKind::Plain,
                              std::min(width, PaddockButtonWidth(other_device.c_str(), PaddockButtonKind::Plain)),
                              44.F))
                store.login(dkr::store::SignInMode::AnotherDevice);
        }
        ImGui::EndDisabled();
    } else {
        const auto profile = account->user.find("discordProfile");
        std::string name = dkr::store::text(account->user, "displayName", 96);
        std::string avatar;
        const auto discord_id = dkr::store::text(account->user, "discordId", 22);
        if (profile != account->user.end()) {
            const auto discord_name = dkr::store::text(*profile, "displayName", 96);
            if (!discord_name.empty())
                name = discord_name;
            avatar = dkr::store::text(*profile, "avatarUrl", 180);
        }
        const float size = std::min(42.F, width * .2F);
        constexpr float gap = 10.F;
        DrawOlProfileAvatar(ImGui::GetWindowDrawList(), ImGui::GetCursorScreenPos(), size, name, avatar, false);
        ImGui::Dummy({size, size});
        ImGui::SameLine(0.F, gap);
        ImGui::BeginGroup();
        const float text_width = std::max(1.F, width - size - gap);
        PaddockText(PaddockReading(16.F, true, 1.25F), PaddockRgb(0xFFF4D3),
                    name.empty() ? dkr::localisation::source("Signed in with Discord") : name, text_width);
        if (!discord_id.empty())
            StoreNote("Discord ID " + discord_id, text_width);
        ImGui::EndGroup();
    }
    if (!account->sign_in_error.empty()) {
        PaddockGap(4.F);
        PaddockText(PaddockReading(13.F, false, 1.45F), PaddockRgb(0xFFAA97), account->sign_in_error, width);
    }
}

void DrawPlayLaunchOptions(float width, bool entered, bool live) {
    constexpr float gap = 14.F;
    const bool paired = width >= 470.F;
    const float column = paired ? (width - gap) * .5F : width;
    const auto at = ImGui::GetCursorScreenPos();
    const float fields_x = paired ? at.x + column + gap : at.x;
    const auto draw_skip_intro = [&] {
        ImGui::BeginDisabled(live);
        if (PaddockCheckbox("##skip-intro", "Skip intro", &g_skip_intro, column))
            SaveSettings();
        ImGui::EndDisabled();
    };

    ImGui::BeginGroup();
    DrawPlayPortableSetting(column, entered, live);
    DrawSkipLauncherSetting(column);
    ImGui::EndGroup();
    const float startup_bottom = ImGui::GetItemRectMax().y;

    if (paired) {
        ImGui::SetCursorScreenPos({fields_x, at.y});
    } else {
        PaddockGap(6.F);
        draw_skip_intro();
        PaddockGap(10.F);
    }

    ImGui::BeginGroup();
    DrawLanguageSetting(column);
    const float pair_top = std::max(startup_bottom, ImGui::GetCursorScreenPos().y) + 8.F;
    float skip_y = pair_top;
    if (g_skip_intro) {
        ImGui::SetCursorScreenPos({fields_x, pair_top});
        SettingsLabel("Start at", column);
        // Match the centres of the 42 px checkbox row and the 52 px field.
        skip_y = ImGui::GetCursorScreenPos().y + 5.F;
        if (SettingsDropdown("skip-intro-destination", {}, &g_skip_intro_destination,
                             {"Start menu", "Character select"}, column, live, {}))
            SaveSettings();
        PaddockGap(5.F);
        PaddockText(PaddockReading(13.F, false, 1.4F), PaddockRgb(0xB0C9CC), "Offline launches only.", column);
    }
    ImGui::EndGroup();

    if (paired) {
        ImGui::SetCursorScreenPos({at.x, skip_y});
        draw_skip_intro();
    }
}

#include "../library_ui/play_launch_bar.inl"
#include "../library_ui/play_compact.inl"

void DrawPlayPage(float available_width, const PlayPageContext& play, bool live = false) {
    namespace tracks_ns = dkr::runtime::custom_tracks;
    PlayPageState& state = g_play_page;
    const int frame = ImGui::GetFrameCount();
    const bool entered = state.context != ImGui::GetCurrentContext() || state.last_frame != frame - 1;
    if (entered) {
        player_page::open = player_page::restore = false;
        state.context = ImGui::GetCurrentContext();
        state.section = 0;
        state.section_changed = true;
        state.removed.clear();
        state.notices_known = false;
        state.shown.clear();
        state.entered.clear();
        state.leaving.reset();
        state.play_requested = false;
        state.quit_requested = false;
        state.arrived_at = -10.0;
        state.focus = (live || play.rom_ready) ? PlayPageState::Focus::Start : PlayPageState::Focus::Browse;
        state.was_ready = play.rom_ready;
    }
    state.last_frame = frame;
    if (play.rom_ready && !state.was_ready) {
        state.arrived_at = PaddockClock();
        state.focus = PlayPageState::Focus::Start;
    }
    state.was_ready = play.rom_ready;

    RefreshModBrowserCards(g_legacy_imports.snapshot());
    const bool imports_busy = g_legacy_imports.snapshot().busy || g_code_library.view()->busy;
    const bool launch_modal = g_mod_launch.snapshot().modal;
    const bool lobby = dkr::runtime::netplay::session().active();
    const bool can_focus =
        ImGui::GetCurrentContext()->OpenPopupStack.empty() && (live || dkr::crash_reports::view().consent.choice != -1);

    float width = std::max(available_width, 1.0F);
    if (!live && std::exchange(player_page::privacy_requested, false)) {
        player_page::open = true;
        player_page::section = 3;
    }
    if (player_page::open) {
        player_page::draw(width, can_focus);
        return;
    }
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0.0F, 0.0F});

    {
        const ImVec2 header = ImGui::GetCursorScreenPos();
        const float action = std::min(width, PaddockImportButtonWidth("Check for updates"));
        ImGui::BeginGroup();
        DrawPageHeading("PLAY", false, 53.F);
        ImGui::EndGroup();
        const auto heading_size = ImGui::GetItemRectSize();
        const float heading_height = heading_size.y;
        const auto layout = dkr::runtime::copy::play_header(width, action, heading_height);
        ImGui::SetCursorScreenPos({header.x + layout.action_x, header.y + layout.action_y});
        ImGui::BeginDisabled(live);
        DrawPlayUpdateButton(action);
        ImGui::EndDisabled();
        const float header_height = DrawPlayPresence(header, width, layout, heading_size.x);
        FinishPageHeader(header, header.y + header_height);
    }
    const bool compact = width >= 720.F;
    if (compact)
        DrawPlaySections(width, state);
    const auto launch_summary = PlayLaunchSummary(play, live);
    const bool inline_summary = !live && width >= 900.F;
    const float launch_height = inline_summary ? 70.F : PlayLaunchBarHeight(width, launch_summary);
    const float body_height = std::max(1.F, ImGui::GetContentRegionAvail().y - launch_height);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0.F, 0.F});
    const float body_width =
        std::max(1.F, PanelFooterBounds(ImGui::GetCurrentWindow()).Max.x - ImGui::GetCursorScreenPos().x);
    ImGui::BeginChild("play-scroll", {body_width, body_height}, false,
                      ImGuiWindowFlags_NavFlattened | ImGuiWindowFlags_NoBackground);
    ImGui::PopStyleVar();
    LibraryNavigationScrollWindow(ImGui::GetCurrentWindow());
    width = std::max(1.F, std::min(available_width, ImGui::GetContentRegionAvail().x - 8.F));
    if (compact) {
        DrawCompactPlay(width, play, state, live, lobby, launch_modal, can_focus);
    } else {
        player_page::entry(width);
        PaddockGap(10.F);
        if (play.rom_ready)
            DrawLauncherFeatured(width, live);

        // The ROM pass: status, the ROM list, and the actions for it.
        {
            const bool ready = play.rom_ready;
            const std::size_t count = play.rom_catalog.size();
            const ImVec2 at = ImGui::GetCursorScreenPos();
            ImDrawList* draw = ImGui::GetWindowDrawList();
            constexpr float panel_padding = 20.F, column_gap = 24.F;
            constexpr float light_width = 42.F, light_gap = 16.F;
            constexpr float pass_chrome = 2.F * panel_padding + light_width + light_gap;
            constexpr float rom_picker_width = 560.0F;
            const bool side = width >= 720.F;
            const float inner = std::max(1.F, width - 2.F * panel_padding);
            const float options_width = side ? std::clamp(inner * .48F, 318.F, 690.F) : inner;
            const float slot_width = side ? width - options_width - panel_padding - column_gap : width;
            const float content_width = std::min(slot_width, rom_picker_width + pass_chrome);
            const float content_x = at.x + std::floor((slot_width - content_width) * .5F);
            ImDrawListSplitter pass_layers;
            pass_layers.Split(draw, 2);
            pass_layers.SetCurrentChannel(draw, 1);
            const float content_left = content_x + panel_padding;
            const float body_x = content_left + light_width + light_gap;
            const float body_width = std::max(content_width - pass_chrome, 1.0F);
            const PaddockType heading = PaddockSign(19.0F, 1.0F, 0.0F);
            const PaddockType file_type = PaddockReading(15.0F, true, 1.5F);
            const PaddockType meta_type = PaddockReading(14.0F, false, 1.5F);
            PaddockType pick_label = PaddockReading(11.0F, true, 1.0F);
            pick_label.tracking = 11.0F * 0.12F;
            const std::string removed_note =
                state.removed.empty()
                    ? std::string{}
                    : dkr::localisation::format("play.rom_removed", {{"file", PathUtf8(state.removed.filename())}});
            std::string meta;
            unsigned meta_colour = 0xB0C9CC;
            if (!removed_note.empty()) {
                meta = removed_note;
            } else if (!ready && !play.rom_status.empty() && play.rom_status != kRomChoosePrompt) {
                meta = play.rom_status;
                meta_colour = 0xFFAA97;
            } else if (count == 1U) {
                meta = "";
            } else if (count > 1U) {
                meta = dkr::localisation::plural("play.rom_count", count);
            } else {
                meta = dkr::localisation::source("Accepted files: .z64, .n64, .v64");
            }
            const char* primary = count > 0U ? "ADD A ROM...##rom" : "BROWSE FOR ROM...##rom";
            const char* secondary = !state.removed.empty() ? "Undo##rom"
                                    : count > 0U && ready  ? "Remove from list##rom"
                                                           : nullptr;
            const float primary_width = std::max(168.F, PaddockRaceButtonWidth(primary, 19.F, .12F));
            const float secondary_width = secondary != nullptr ? PlayTextButtonWidth(secondary) : 0.F;
            constexpr float action_gap = 12.F;
            const float content_inner = std::max(1.F, content_width - 2.F * panel_padding);
            const float actions_width = primary_width + (secondary ? action_gap + secondary_width : 0.F);
            const bool actions_row = actions_width <= content_inner;
            const float action_x =
                actions_row ? std::max(content_left, body_x - std::max(0.F, actions_width - body_width)) : body_x;
            const float actions_height = actions_row || !secondary ? 46.F : 46.F + 6.F + 44.F;
            const float pick_width = std::min(body_width, rom_picker_width);
            const float pick_height = 4.0F + pick_label.line + 6.0F + 60.0F + 8.0F;
            const auto no_rom = dkr::localisation::source("Choose a Diddy Kong Racing ROM to start.");
            const float detail_height = count > 0U ? pick_height : PaddockTextHeight(file_type, no_rom, body_width);
            const float meta_height = PaddockTextHeight(meta_type, meta, body_width);
            // The border turns green with the last light.
            const float since = static_cast<float>(PaddockClock() - state.arrived_at);
            ImU32 border = PaddockRgb(ready ? 0x1AC2A3U : 0xE82E21U);
            if (ready && since >= 0.0F && since < 0.56F) {
                border = PaddockMix(PaddockRgb(0xE82E21), PaddockRgb(0x1AC2A3), PaddockEase((since - 0.36F) / 0.2F));
            }
            PaddockPanelStyle panel;
            panel.radii = PaddockRound(18.0F);
            panel.fill = PaddockRgb(0x0B2E40, 245U);
            panel.border = border;
            panel.border_width = 2.0F;
            DrawPlayLights(draw, {content_left, at.y + panel_padding}, ready, state.arrived_at);

            float y = at.y + 2.0F + 20.0F + 6.0F;
            const auto title = dkr::localisation::source(ready ? "Ready to race" : "ROM not loaded");
            PaddockDrawRun(draw, heading, {body_x, y}, PaddockCol(ready ? 0x1AC2A3U : 0xFFAA97U), title.data(),
                           title.data() + title.size());
            y += heading.line + 8.0F;
            // Use the same readable controller focus accent as the other tabs.
            ImGui::PushStyleColor(ImGuiCol_NavHighlight, PaddockRgb(0xFFD11F));
            if (count > 0U) {
                // The ROM list: every Game Pak DKR-R has accepted, one pick away.
                y += 4.0F;
                PaddockDrawRun(draw, pick_label, {body_x, y}, PaddockCol(0xB0C9CC), "GAME ROM", "GAME ROM" + 8);
                y += pick_label.line + 6.0F;
                ImGui::SetCursorScreenPos({body_x, y});
                if (state.focus == PlayPageState::Focus::Rom && can_focus) {
                    ImGui::GetCurrentContext()->NavDisableHighlight = false;
                    ImGui::SetKeyboardFocusHere();
                    state.focus = PlayPageState::Focus::None;
                }
                const RomSelectResult picked = DrawRomSelect(
                    "play-rom", pick_width, false, live || lobby || launch_modal, "Locked while you are in a lobby.");
                if (picked == RomSelectResult::Switched) {
                    state.removed.clear();
                    if (play.rom_ready)
                        state.arrived_at = PaddockClock();
                    state.focus = PlayPageState::Focus::Rom;
                }
                y += 60.0F + 8.0F;
            } else {
                PaddockTextStyle file_style;
                file_style.colour = PaddockCol(0xFFF6DA);
                PaddockTextAt(draw, file_type, {body_x, y}, body_width, no_rom, file_style);
                y += detail_height;
            }
            y += 2.0F;
            PaddockTextStyle meta_style;
            meta_style.colour = PaddockCol(meta_colour);
            PaddockTextAt(draw, meta_type, {body_x, y}, body_width, meta, meta_style);
            y += meta_height + 10.F;

            ImGui::SetCursorScreenPos({action_x, y});
            if (state.focus == PlayPageState::Focus::Browse && can_focus && !live && !lobby && !launch_modal) {
                ImGui::GetCurrentContext()->NavDisableHighlight = false;
                ImGui::SetKeyboardFocusHere();
                state.focus = PlayPageState::Focus::None;
            }
            RaceButtonLook look;
            look.fill = count > 0U ? 0x0A6EA1U : 0x1AC2A3U;
            look.hover_in = 0.12F;
            look.ellipsis_spread = 0.12F;
            ImGui::BeginDisabled(live || lobby || launch_modal);
            const float action_width = std::clamp(content_left + content_inner - action_x, 1.F, primary_width);
            if (PaddockRaceButton(primary, {action_width, 46.F}, look)) {
                OpenRomBrowser(play.selected_rom);
            }
            if (secondary != nullptr) {
                ImGui::SetCursorScreenPos(actions_row ? ImVec2{action_x + primary_width + action_gap, y + 1.F}
                                                      : ImVec2{body_x, y + 46.F + 6.F});
                if (state.removed.empty()) {
                    ImGui::BeginDisabled(lobby || launch_modal);
                    if (PlayTextButton(secondary, true)) {
                        RemoveSelectedRom(play);
                        state.was_ready = play.rom_ready;
                        state.focus = play.rom_ready ? PlayPageState::Focus::Rom : PlayPageState::Focus::Browse;
                    }
                    ImGui::EndDisabled();
                } else if (PlayTextButton(secondary, false)) {
                    UndoRemoveRom(play);
                    state.arrived_at = PaddockClock();
                    state.focus = PlayPageState::Focus::Rom;
                }
            }
            ImGui::EndDisabled();
            ImGui::PopStyleColor();
            ImGui::SetCursorScreenPos({content_left, y + actions_height + 14.F});
            ImGui::BeginGroup();
            const auto revision = live ? dkr::runtime::revision_addresses::selected_revision() : play.selected_revision;
            DrawPlaySaveSummary(content_inner, live, launch_modal, revision);
            if (!live)
                DrawGraphicsCompatibility(content_inner);
            ImGui::EndGroup();
            const float resume_bottom = ImGui::GetItemRectMax().y;

            const float options_x = side ? at.x + width - panel_padding - options_width : at.x + panel_padding;
            const float options_y = side ? at.y + panel_padding : resume_bottom + 6.F;
            ImGui::SetCursorScreenPos({options_x, options_y});
            ImGui::BeginGroup();
            if (!live) {
                DrawPlayDiscordAccount(options_width, lobby || launch_modal);
                PaddockGap(12.F);
            }
            DrawPlayLaunchOptions(options_width, entered, live);
            ImGui::EndGroup();
            const float tools_y = std::max(resume_bottom, ImGui::GetItemRectMax().y) + 8.F;
            const float tools_width = std::max(1.F, width - 36.F);
            ImGui::SetCursorScreenPos({at.x + 18.F, tools_y + 10.F});
            DrawPlayTools(tools_width, live);
            const float final_height = ImGui::GetItemRectMax().y + 18.F - at.y;
            draw->AddLine({at.x + 18.F, tools_y}, {at.x + width - 18.F, tools_y}, PaddockCol(0x325365));
            if (side)
                draw->AddLine({options_x - column_gap * .5F, at.y + panel_padding},
                              {options_x - column_gap * .5F, tools_y - 8.F}, PaddockCol(0x325365));
            pass_layers.SetCurrentChannel(draw, 0);
            PaddockPanel(draw, at, {at.x + width, at.y + final_height}, panel);
            pass_layers.Merge(draw);
            ImGui::SetCursorScreenPos(at);
            ImGui::Dummy({width, final_height});
        }
    }
    // Anything that changes what START does sits directly above it.
    std::vector<PlayNotice> notices = live ? std::vector<PlayNotice>{} : BuildPlayNotices(play.rom_ready);
    {
        const double now = PaddockClock();
        int entering = 0;
        for (const PlayNotice& notice : notices) {
            if (state.notices_known && !state.shown.contains(notice.key)) {
                state.entered[notice.key] = now + 0.1 * entering++;
            }
        }
        state.shown.clear();
        for (const PlayNotice& notice : notices)
            state.shown.insert(notice.key);
        state.notices_known = true;
    }
    // A dismissed notice fades up first, then its row closes so START glides up.
    // Only the Track Lab test (always the first notice) can be dismissed here.
    if (state.leaving) {
        const float t = static_cast<float>(PaddockClock() - state.leaving_at);
        if (t >= 0.3F || std::any_of(notices.begin(), notices.end(),
                                     [&](const PlayNotice& notice) { return notice.key == state.leaving->key; })) {
            state.leaving.reset();
        } else {
            const float row = (state.leaving_height + 16.0F) * (1.0F - PaddockEase((t - 0.1F) / 0.2F));
            const ImVec2 at = ImGui::GetCursorScreenPos();
            ImDrawList* draw = ImGui::GetWindowDrawList();
            const float fade = std::clamp(t / 0.15F, 0.0F, 1.0F);
            if (fade < 1.0F && row > 0.5F) {
                draw->PushClipRect(at, {at.x + width, at.y + row}, true);
                const int first = draw->VtxBuffer.Size;
                ImGui::SetCursorScreenPos({at.x, at.y + 16.0F});
                ImGui::BeginDisabled();
                ImGui::PushID("leaving");
                DrawPlayNotice(*state.leaving, width, true);
                ImGui::PopID();
                ImGui::EndDisabled();
                for (int vertex = first; vertex < draw->VtxBuffer.Size; ++vertex) {
                    ImDrawVert& v = draw->VtxBuffer[vertex];
                    v.pos.y -= 8.0F * fade * fade;
                    const ImU32 alpha = (v.col >> IM_COL32_A_SHIFT) & 0xFFU;
                    v.col = (v.col & ~IM_COL32_A_MASK) |
                            (static_cast<ImU32>(std::lround(alpha * (1.0F - fade * fade))) << IM_COL32_A_SHIFT);
                }
                draw->PopClipRect();
            }
            ImGui::SetCursorScreenPos(at);
            ImGui::Dummy({width, row});
        }
    }

    const bool mods_locked = lobby || launch_modal || imports_busy;
    for (const PlayNotice& notice : notices) {
        PaddockGap(16.0F);
        const auto entered_at = state.entered.find(notice.key);
        std::optional<PaddockFadeUp> fade;
        if (entered_at != state.entered.end())
            fade.emplace(entered_at->second, 0.0F, 0.3F, 12.0F);
        const float before = ImGui::GetCursorScreenPos().y;
        if (DrawPlayNotice(notice, width, notice.key == "test" && mods_locked)) {
            if (notice.key == "test") {
                state.leaving = notice;
                state.leaving_height = ImGui::GetCursorScreenPos().y - before;
                state.leaving_at = PaddockClock();
                tracks_ns::arm_track_override(std::string{});
                tracks_ns::set_auto_boot(false);
                state.focus = PlayPageState::Focus::Start;
            } else {
                g_mods_page.entry_section = kModsSectionLibrary;
                g_page_navigation_request = kPageModsHacks;
            }
        }
    }
    // START.
    if (!compact)
        PaddockGap(32.F);
    PlayLaunchBodyCheck();
    ImGui::EndChild();
    width = std::max(1.F, available_width);
    const float row_width = inline_summary ? std::clamp(width * .76F, 680.F, 940.F)
                            : live         ? PlayLaunchRowWidth(width)
                                           : std::min(width, std::max(680.F, PlayLaunchRowWidth(width)));
    DrawPlayLaunchSummary(width, launch_summary, row_width, inline_summary);
    {
        const bool can_start =
            live || (play.rom_ready && !imports_busy && !launch_modal && !g_play_offline_after_leave);
        const bool can_quit = live && !lobby;
        if (!can_quit)
            state.quit_requested = false;
        const ImVec2 start = ImGui::GetCursorScreenPos();
        const float button_width =
            live && lobby ? row_width
                          : std::max(1.F, (row_width - kPlayLaunchActionGap) * (inline_summary ? .427F : .5F));
        const float speed_width = row_width - button_width - kPlayLaunchActionGap;
        if (!live)
            ImGui::SetCursorScreenPos({start.x + speed_width + kPlayLaunchActionGap, start.y});
        const auto fit = [&](const char* label, RaceButtonLook look, float available) {
            const float natural = PaddockRaceButtonWidth(label, look.font_px) - 34.F;
            look.font_px *= std::clamp((available - 34.F) / std::max(1.F, natural), .45F, 1.F);
            return look;
        };
        constexpr const char* speedrunning_label = "Speedrunning & Leaderboards###play-speedrunning";
        const char* start_label =
            dkr::library_ui::play_action_label(live, lobby, dkr::session_content::next_enabled.load());
        RaceButtonLook look;
        look.font_px = 21.F;
        look.hover_in = 0.12F;
        if (can_start) {
            look.fill = 0x1AC2A3;
            look.drop = 4.0F;
            look.drop_colour = 0x0B6A58;
            look.highlight_alpha = 51U;
            look.sink = true;
        } else {
            // Disabled START reads as unavailable rather than as a faded primary.
            look.fill = 0x1C3440;
            look.border_alpha = 0U;
            look.text = 0x8FA6AD;
            look.ring_alpha = 20U;
        }
        if (state.focus == PlayPageState::Focus::Start && can_start && can_focus) {
            ImGui::GetCurrentContext()->NavDisableHighlight = false;
            ImGui::SetKeyboardFocusHere();
            state.focus = PlayPageState::Focus::None;
        }
        ImGui::PushStyleVar(ImGuiStyleVar_DisabledAlpha, 1.0F);
        ImGui::BeginDisabled(!can_start);
        if (PaddockRaceButton(start_label, {button_width, kPlayStartHeight}, fit(start_label, look, button_width))) {
            if (!live && lobby)
                ImGui::OpenPopup("Leave lobby and play offline?");
            else
                state.play_requested = true;
        }
        // Let the launcher or overlay consume the whole confirm press before
        // the game can see that same button.
        const bool confirm_released = !ImGui::IsKeyDown(ImGuiKey_GamepadFaceDown) &&
                                      !ImGui::IsKeyDown(ImGuiKey_Space) && !ImGui::IsKeyDown(ImGuiKey_Enter) &&
                                      !ImGui::IsKeyDown(ImGuiKey_KeypadEnter);
        if (state.play_requested && can_start && can_focus && confirm_released) {
            state.play_requested = false;
            if (live)
                g_overlay_visible.store(false, std::memory_order_release);
            else
                play.launch_requested = true;
        }
        ImGui::EndDisabled();
        PlayLaunchButtonCheck(can_start);
        if (can_quit) {
            ImGui::SameLine(0.F, kPlayLaunchActionGap);
            RaceButtonLook quit = look;
            quit.fill = 0x9E1C24;
            quit.border = 0xFF8A80;
            quit.border_alpha = 255U;
            quit.text = 0xFFF1EE;
            quit.ring_alpha = 0U;
            quit.drop_colour = 0x5A0E14;
            constexpr const char* quit_label = "EXIT ROM###play-exit-rom";
            if (PaddockRaceButton(quit_label, {button_width, kPlayStartHeight}, fit(quit_label, quit, button_width)))
                ImGui::OpenPopup("Exit ROM?");
            if (PlayLaunchLayoutCheck())
                g_play_launch_geometry.exit_rom = {ImGui::GetItemRectMin(), ImGui::GetItemRectMax()};
            LibraryNavigationPinnedAction(ImGui::GetItemID(), true);
        }
        // Wait for release so the same press cannot launch another game.
        if (state.quit_requested && can_quit && can_focus && confirm_released) {
            state.quit_requested = false;
            SaveSettings();
            g_lifecycle_request.store(dkr::runtime::ui::LifecycleRequest::StopGame, std::memory_order_release);
            g_overlay_visible.store(false, std::memory_order_release);
            ultramodern::quit();
        }
        if (!live) {
            ImGui::SetCursorScreenPos(start);
            RaceButtonLook speedrunning = look;
            speedrunning.fill = 0xB74712;
            speedrunning.border = 0xFFCE72;
            speedrunning.border_alpha = 255U;
            speedrunning.text = 0xFFF6DA;
            speedrunning.ring_alpha = 0U;
            speedrunning.drop = 4.F;
            speedrunning.drop_colour = 0x6F2E12;
            speedrunning.highlight_alpha = 51U;
            speedrunning.sink = true;
            if (PaddockRaceButton(speedrunning_label, {speed_width, kPlayStartHeight},
                                  fit(speedrunning_label, speedrunning, speed_width)))
                g_page_navigation_request = dkr::library_ui::LeaderboardsPage;
            PlaySpeedrunningButtonCheck();
        }
        ImGui::PopStyleVar();
    }
    if (BeginSettingsDialog("Exit ROM?", "EXIT ROM?", 620.0F, 0x5A0E14)) {
        PaddockText(PaddockReading(16.0F, false, 1.45F), PaddockRgb(0xB0C9CC),
                    "Stop the game and go back to DKR-R's menu? Unsaved progress may be lost.", SettingsDialogInner());
        PaddockGap(20.0F);
        if (!live || lobby || PlayNoticeButton("CANCEL"))
            ImGui::CloseCurrentPopup();
        ImGui::SameLine();
        if (PlayNoticeButton("EXIT ROM") && live && !lobby) {
            state.quit_requested = true;
            ImGui::CloseCurrentPopup();
        }
        EndSettingsDialog();
    }
    if (BeginSettingsDialog("Leave lobby and play offline?", "LEAVE LOBBY & PLAY OFFLINE?", 620.0F, 0x06336E)) {
        PaddockText(
            PaddockReading(16.0F, false, 1.45F), PaddockRgb(0xB0C9CC),
            "Leave this lobby and start offline? If you're the host, the lobby closes for everyone. Online progress stays separate.",
            SettingsDialogInner());
        PaddockGap(20.0F);
        if (PlayNoticeButton("CANCEL"))
            ImGui::CloseCurrentPopup();
        ImGui::SameLine();
        if (PlayNoticeButton("LEAVE & PLAY OFFLINE")) {
            dkr::runtime::netplay::session().disconnect("Left the lobby to play offline.");
            g_play_offline_after_leave = true;
            ImGui::CloseCurrentPopup();
        }
        EndSettingsDialog();
    }
    ImGui::PopStyleVar();
}
