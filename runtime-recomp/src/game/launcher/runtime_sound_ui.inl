// Included by runtime_ui.cpp inside its UI namespace, after
// runtime_online_ui.inl. Presentation only: volumes, the EQ and the 3-4 player
// music option go through the same audio settings as before.
//
// SOUND in the look of tools/launcher-html (pages/sound.js, styles/sound.css):
// Master leads and the island mix sits under it; every volume has a mute that
// keeps its level; the EQ starts from presets and remembers a hand-made
// curve. A on a slider (Enter on a keyboard) is the row's quick action: mute on
// a volume, back to 0 dB on a band. Accurate keeps only Master, as before.

// ------------------------------------------------------------ palette

constexpr unsigned kSndText = 0xFFF6DA;  // --text
constexpr unsigned kSndMuted = 0xB0C9CC; // --muted
constexpr unsigned kSndFocus = 0xFFD11F;
constexpr unsigned kSndMuteRed = 0xFFA396;

struct SoundPreset {
    const char* id;
    const char* label;
    std::array<int, 3> eq; // bass, mid, treble in dB
    const char* about;
};

constexpr std::array<SoundPreset, 4> kSoundPresets{{
    {"flat", "Flat", {0, 0, 0}, "The original game sound."},
    {"bass", "Bass boost", {5, 1, 0}, "Fuller engines and music. Best on headphones and bigger speakers."},
    {"clear", "Clear", {-2, 2, 4}, "Crisper effects that cut through the music. Good on small speakers."},
    {"warm", "Warm", {2, 0, -4}, "Softer highs for long sessions and late nights."},
}};
constexpr const char* kSoundCustomAbout = "Your own curve. Try any preset; pick Custom to get it back.";

struct SoundPageState {
    int section = 0;
    ImGuiContext* context = nullptr;
    int last_frame = -100;
    // The last Reset mix, so it can be undone until the mix is touched again
    // or the page is left.
    std::optional<std::array<float, 4>> undo_levels;
    std::array<bool, 4> undo_muted{};
};
SoundPageState g_sound_page;

std::array<int, 3> SoundCurve() {
    return {static_cast<int>(std::lround(dkr::runtime::platform::bass_gain())),
            static_cast<int>(std::lround(dkr::runtime::platform::mid_gain())),
            static_cast<int>(std::lround(dkr::runtime::platform::treble_gain()))};
}

void SetSoundCurve(const std::array<int, 3>& eq) {
    dkr::runtime::platform::set_bass_gain(static_cast<float>(eq[0]));
    dkr::runtime::platform::set_mid_gain(static_cast<float>(eq[1]));
    dkr::runtime::platform::set_treble_gain(static_cast<float>(eq[2]));
}

const SoundPreset* MatchSoundPreset(const std::array<int, 3>& eq) {
    for (const SoundPreset& preset : kSoundPresets) {
        if (preset.eq == eq)
            return &preset;
    }
    return nullptr;
}

bool SoundMixIsOriginal() {
    for (std::size_t channel = 1; channel < kSoundChannelCount; ++channel) {
        if (std::lround(SoundLevel(channel) * 100.0F) != 100 || g_sound_muted[channel]) {
            return false;
        }
    }
    return true;
}

// Racing has no lower case or minus sign: numbers stay in the race font and
// units in the reading face (.snd-value small).
void DrawSoundValue(ImDrawList* draw, float right, float mid_y, std::string_view number, std::string_view unit,
                    float number_px) {
    const PaddockType digits = PaddockSign(number_px, 1.0F, 0.0F);
    const PaddockType unit_type = PaddockReading(13.0F, true, 1.0F);
    const float unit_width = PaddockMeasure(unit_type, unit);
    const float number_width = PaddockMeasure(digits, number);
    const float left = std::round(right - unit_width - 2.0F - number_width);
    // The digits' line box is centred on the row; the unit shares its baseline.
    const float top = std::round(mid_y - digits.line * 0.5F);
    const float baseline = top + (digits.line - digits.content) * 0.5F + digits.ascent;
    PaddockDrawRun(draw, digits, {left, top}, PaddockCol(kSndText), number.data(), number.data() + number.size());
    PaddockDrawRun(
        draw, unit_type,
        {left + number_width + 2.0F, baseline - (unit_type.line - unit_type.content) * 0.5F - unit_type.ascent},
        PaddockCol(kSndMuted), unit.data(), unit.data() + unit.size());
}

// The speaker shows the level, like the system tray: two waves, one, none, or
// crossed out (pages/sound.js speakerIcon, a 24 px view box).
void DrawSoundSpeaker(ImDrawList* draw, ImVec2 at, ImU32 colour, int waves, bool crossed) {
    const auto p = [&](float x, float y) { return ImVec2{at.x + x, at.y + y}; };
    draw->AddRectFilled(p(3.5F, 9.2F), p(6.7F, 14.8F), colour);
    draw->AddQuadFilled(p(6.7F, 9.2F), p(11.5F, 5.0F), p(11.5F, 19.0F), p(6.7F, 14.8F), colour);
    constexpr float kSpread = 0.775F; // asin(2.8 / 4): both arcs span +-44.4 degrees
    if (waves >= 1 && !crossed) {
        draw->PathArcTo(p(12.143F, 12.0F), 4.0F, -kSpread, kSpread, 12);
        draw->PathStroke(colour, 0, 2.0F);
    }
    if (waves >= 2 && !crossed) {
        draw->PathArcTo(p(12.087F, 12.0F), 8.0F, -kSpread, kSpread, 16);
        draw->PathStroke(colour, 0, 2.0F);
    }
    if (crossed) {
        draw->AddLine(p(15.5F, 9.5F), p(20.5F, 14.5F), colour, 2.0F);
        draw->AddLine(p(20.5F, 9.5F), p(15.5F, 14.5F), colour, 2.0F);
        for (const ImVec2 cap : {p(15.5F, 9.5F), p(20.5F, 14.5F), p(20.5F, 9.5F), p(15.5F, 14.5F)}) {
            draw->AddCircleFilled(cap, 1.0F, colour, 8);
        }
    }
}

// The mute button leading a volume row. Pointer only: the D-pad reaches mute
// through A on the slider, so a row is one stop.
bool DrawSoundMuteButton(const char* id, ImVec2 at, bool muted, float level) {
    ImGui::SetCursorScreenPos(at);
    ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true);
    const PaddockPress press = PaddockBeginPress(id, {44.0F, 44.0F});
    ImGui::PopItemFlag();
    if (dkr::runtime::ui::tooltip_target())
        ImGui::SetTooltip("%s", muted ? "Unmute" : "Mute");
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImU32 fill = muted ? PaddockMix(PaddockRgb(0xFF6E5A, 36U), PaddockRgb(0xFF6E5A, 56U), press.hover)
                             : PaddockMix(PaddockRgb(0x075576), PaddockRgb(0x0D7494), press.hover);
    PaddockFill(draw, press.min, press.max, PaddockRound(10.0F), PaddockApply(fill));
    const ImU32 ink = muted ? PaddockCol(kSndMuteRed)
                            : PaddockApply(PaddockMix(PaddockRgb(0xA9C8D1), PaddockRgb(0xFFFFFF), press.hover));
    const int percent = static_cast<int>(std::lround(level * 100.0F));
    DrawSoundSpeaker(draw, {press.min.x + 10.0F, press.min.y + 10.0F}, ink,
                     percent == 0   ? 0
                     : percent < 50 ? 1
                                    : 2,
                     muted);
    PaddockEndPress(press, 10.0F, 0.9F);
    return press.pressed;
}

// A row's own surface: hover tint, and the focus ring of its slider.
void DrawSoundRowSurface(ImVec2 a, ImVec2 b, bool master, bool hovered, bool focused) {
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const PaddockRadii radii = PaddockRound(12.0F);
    if (focused) {
        PaddockFill(draw, a, b, radii, PaddockCol(0xFFFFFF, 15U));
        draw->AddRect({a.x - 1.5F, a.y - 1.5F}, {b.x + 1.5F, b.y + 1.5F}, PaddockCol(kSndFocus), 13.5F, 0, 3.0F);
    } else if (master || hovered) {
        PaddockFill(draw, a, b, radii, PaddockCol(hovered ? 0x18475B : 0x10384A));
    }
}

struct SoundRowLayout {
    float label_x = 0.0F;
    float label_width = 0.0F;
    float slider_x = 0.0F;
    float slider_width = 0.0F;
    float slider_y = 0.0F; // top of the 44 px slider
    float value_right = 0.0F;
    float label_mid = 0.0F; // vertical centre of the label and value
    float height = 0.0F;
};

// Mute | label | slider | value on one line (.snd-row); a narrow panel puts
// the slider on its own line under the other three.
SoundRowLayout LayoutSoundRow(ImVec2 at, float width, bool narrow, bool band, bool master) {
    SoundRowLayout row;
    const float pad_left = band ? 12.0F : master ? 8.0F : 4.0F;
    const float pad_right = master ? 16.0F : 12.0F;
    const float lead = band ? 0.0F : 44.0F + 14.0F;
    row.label_x = at.x + pad_left + lead;
    row.value_right = at.x + width - pad_right;
    if (narrow) {
        const float top = band ? 8.0F : 4.0F;
        row.label_mid = at.y + top + 22.0F;
        row.slider_x = at.x + pad_left;
        row.slider_y = at.y + top + 44.0F;
        row.slider_width = width - pad_left - pad_right;
        row.label_width = row.value_right - 72.0F - row.label_x;
        row.height = top + 44.0F + 44.0F + 6.0F;
        return row;
    }
    row.height = band ? 52.F : 60.F;
    row.label_mid = at.y + row.height * 0.5F;
    // minmax(6.5em, 9.5em) and minmax(4em, 6em) at 16 px: the most there is room for.
    row.label_width = band ? 96.F : std::clamp(width * .20F, 160.F, 191.F);
    row.slider_x = row.label_x + row.label_width + 14.0F;
    row.slider_width = std::max(row.value_right - 72.0F - 14.0F - row.slider_x, 40.0F);
    row.slider_y = at.y + (row.height - 44.0F) * 0.5F;
    return row;
}

void DrawSoundRowLabel(const SoundRowLayout& row, std::string_view label, bool master, float alpha) {
    label = dkr::localisation::source(label);
    const PaddockType type = master ? PaddockReading(19.0F, true, 1.2F) : PaddockReading(16.0F, true, 1.2F);
    const std::string shown = PaddockEllipsize(type, label, row.label_width);
    PaddockDrawRun(ImGui::GetWindowDrawList(), type, {row.label_x, std::round(row.label_mid - type.line * 0.5F)},
                   PaddockCol(kSndText, static_cast<unsigned>(255.0F * alpha)), shown.data(),
                   shown.data() + shown.size());
}

// One volume: Master (the biggest thing on the page) or a mix channel.
// Returns true when the mix changed.
bool DrawSoundVolumeRow(std::size_t channel, const char* label, ImVec2 at, float width, bool narrow, bool silenced) {
    const bool master = channel == 0U;
    const SoundRowLayout row = LayoutSoundRow(at, width, narrow, false, master);
    const ImVec2 row_max{at.x + width, at.y + row.height};
    const bool muted = g_sound_muted[channel];
    const float level = SoundLevel(channel);
    ImGui::PushID(label);
    const bool row_hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
                             ImGui::IsMouseHoveringRect(at, row_max);
    const ImGuiID slider_id = ImGui::GetID("##level");
    const bool slider_focused = ImGui::GetFocusID() == slider_id && ImGui::GetIO().NavVisible;
    DrawSoundRowSurface(at, row_max, true, row_hovered, slider_focused);
    ImGui::GetWindowDrawList()->AddRect(at, row_max, PaddockCol(0x235D71), 12.F);

    bool changed = false;
    if (DrawSoundMuteButton(
            "##mute",
            {at.x + (master ? 8.0F : 4.0F), narrow ? row.label_mid - 22.0F : at.y + (row.height - 44.0F) * 0.5F}, muted,
            level)) {
        SetSoundMuted(channel, !muted);
        changed = true;
    }
    const float dim = !master && silenced ? 0.5F : 1.0F;
    DrawSoundRowLabel(row, label, master, dim);

    PaddockRangeLook look;
    look.groove = 8.F;
    look.thumb = 21.F;
    if (muted) {
        look.fill = 0x5D7682;
        look.ring = 0x7D949D;
    }
    // 5 % steps, like the study's range input.
    int steps = static_cast<int>(std::lround(level * 20.0F));
    ImGui::SetCursorScreenPos({row.slider_x, row.slider_y});
    if (dim < 1.0F)
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * dim);
    const PaddockRangeResult slider = PaddockRange("##level", &steps, 0, 20, row.slider_width, look);
    if (dim < 1.0F)
        ImGui::PopStyleVar();
    if (slider.changed) {
        SetSoundLevel(channel, static_cast<float>(steps) / 20.0F);
        changed = true;
    } else if (slider.activated) {
        SetSoundMuted(channel, !muted);
        changed = true;
    }

    ImDrawList* draw = ImGui::GetWindowDrawList();
    if (g_sound_muted[channel]) {
        PaddockType tag = PaddockReading(12.0F, true, 1.0F);
        tag.tracking = 1.2F;
        const float tag_width = PaddockMeasure(tag, "MUTED") - tag.tracking;
        PaddockDrawRun(draw, tag,
                       {std::round(row.value_right - tag_width), std::round(row.label_mid - tag.line * 0.5F)},
                       PaddockCol(kSndMuteRed, static_cast<unsigned>(255.0F * dim)), "MUTED", "MUTED" + 5);
    } else {
        if (dim < 1.0F)
            ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * dim);
        DrawSoundValue(draw, row.value_right, row.label_mid,
                       std::to_string(static_cast<int>(std::lround(SoundLevel(channel) * 100.0F))), "%",
                       master ? 25.0F : 20.0F);
        if (dim < 1.0F)
            ImGui::PopStyleVar();
    }
    ImGui::PopID();
    ImGui::SetCursorScreenPos(at);
    ImGui::Dummy({width, row.height});
    return changed;
}

// One EQ band: boosts and cuts grow out of a 0 dB centre mark.
void DrawSoundBandRow(std::size_t band, const char* label, ImVec2 at, float width, bool narrow) {
    const SoundRowLayout row = LayoutSoundRow(at, width, narrow, true, false);
    const ImVec2 row_max{at.x + width, at.y + row.height};
    ImGui::PushID(label);
    const bool row_hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
                             ImGui::IsMouseHoveringRect(at, row_max);
    const ImGuiID slider_id = ImGui::GetID("##band");
    const bool slider_focused = ImGui::GetFocusID() == slider_id && ImGui::GetIO().NavVisible;
    DrawSoundRowSurface(at, row_max, false, row_hovered, slider_focused);
    DrawSoundRowLabel(row, label, false, 1.0F);

    std::array<int, 3> eq = SoundCurve();
    int db = eq[band];
    PaddockRangeLook look;
    look.bipolar = true;
    ImGui::SetCursorScreenPos({row.slider_x, row.slider_y});
    const PaddockRangeResult slider = PaddockRange("##band", &db, -12, 12, row.slider_width, look);
    if (slider.activated || slider.reset)
        db = 0;
    if (db != eq[band]) {
        eq[band] = db;
        SetSoundCurve(eq);
        // A hand-made curve is kept, so trying a preset never loses it.
        if (MatchSoundPreset(eq) == nullptr)
            g_eq_custom = eq;
        SaveSettings();
    }
    const std::string number = db > 0 ? "+" + std::to_string(db) : db < 0 ? "-" + std::to_string(-db) : "0";
    DrawSoundValue(ImGui::GetWindowDrawList(), row.value_right, row.label_mid, number, "dB", 20.0F);
    ImGui::PopID();
    ImGui::SetCursorScreenPos(at);
    ImGui::Dummy({width, row.height});
}

// .snd-link: the card's quiet action (Reset mix / Undo reset).
bool DrawSoundLinkButton(const char* label, bool disabled, const char* hint) {
    const auto type = PaddockReading(14.F, true, 1.F);
    const float width = std::ceil(PaddockMeasure(type, dkr::localisation::source(label))) + 30.F;
    return PageHeaderButton(label, width, 44.F, hint, disabled);
}

// An EQ preset: the MODS / HACKS painted sign without its chevron; the preset
// in use is the red sign (.snd-chip).
float SoundChipWidth(const char* label) {
    label = dkr::localisation::source(label).data();
    const PaddockType type = PaddockSign(18.0F, 1.4F);
    return std::ceil(PaddockMeasure(type, label, PaddockLabelEnd(label)) + 24.0F + 4.0F);
}

bool DrawSoundChip(const char* label, bool selected, float width) {
    const auto caption = dkr::localisation::label(label);
    label = caption.c_str();
    const PaddockType type = PaddockSign(18.0F, 1.4F);
    const char* end = PaddockLabelEnd(label);
    const float height = std::ceil(type.line + 20.0F + 4.0F);
    const PaddockPress press = PaddockBeginPress(label, {width, height});
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const auto state = [&](unsigned resting, unsigned hover, unsigned chosen) {
        return selected ? PaddockRgb(chosen) : PaddockMix(PaddockRgb(resting), PaddockRgb(hover), press.hover);
    };
    PaddockPanelStyle panel;
    panel.radii = {8.0F, 16.0F, 8.0F, 8.0F};
    panel.fill = state(0x075478, 0x08698F, 0xAA3322);
    panel.border = state(0x2987AA, 0xFFCA56, 0xFFC454);
    panel.border_width = 2.0F;
    panel.drop = PaddockRgb(0x03121C);
    panel.drop_offset = 3.0F;
    panel.highlight = PaddockRgb(0xFFFFFF, 20U);
    panel.highlight_width = 2.0F;
    PaddockPanel(draw, press.min, press.max, panel);
    const ImU32 text = PaddockApply(state(0xFFF2C8, 0xFFF7DC, 0xFFF5D5));
    const float text_width = PaddockMeasure(type, label, end);
    const ImVec2 at{std::round(press.min.x + (width - text_width) * 0.5F),
                    std::round(press.min.y + (height - type.line) * 0.5F)};
    PaddockDrawRun(draw, type, {at.x, at.y + 2.0F}, PaddockCol(0x031623), label, end);
    PaddockDrawRun(draw, type, at, text, label, end);
    PaddockEndPress(press, 12.0F);
    return press.pressed;
}

// A card's heading, its caption, and optionally its own action on the right
// (.snd-head). Returns the head's height.
template <typename Action>
float DrawSoundCardHead(const char* title, std::string_view caption, float width, float action_width, Action&& action) {
    title = dkr::localisation::source(title).data();
    caption = dkr::localisation::source(caption);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float text_width = std::max(width - (action_width > 0.0F ? action_width + 16.0F : 0.0F), 1.0F);
    ImGui::BeginGroup();
    PaddockText(PaddockSign(26.0F, 1.05F, 0.02F), PaddockRgb(kSndText), title, text_width, true);
    PaddockGap(6.0F);
    PaddockText(PaddockReading(14.0F, false, 1.45F), PaddockRgb(kSndMuted), caption, text_width);
    ImGui::EndGroup();
    float height = ImGui::GetItemRectSize().y;
    if (action_width > 0.0F) {
        ImGui::SetCursorScreenPos({at.x + width - action_width, at.y});
        action();
        height = std::max(height, 44.0F);
    }
    ImGui::SetCursorScreenPos(at);
    ImGui::Dummy({width, height});
    return height;
}

// One of the Sound page's cards (.card.snd-card): 20 x 22 px of padding
// inside a 2 px border, 18 px corners.
template <typename Content> void DrawSoundCard(float width, Content&& content) {
    PaddockBox box(width, {24.0F, 20.0F});
    PaddockGap(2.0F);
    content(box.Inner());
    box.End([](ImDrawList* draw, ImVec2 a, ImVec2 b) {
        PaddockPanel(draw, a, b, {PaddockRound(18.0F), PaddockRgb(0x0B2E40, 245U), PaddockRgb(0x296B70), 2.0F});
    });
}

void DrawCompactMusicSetting(float width) {
    const auto at = ImGui::GetCursorScreenPos();
    const auto type = PaddockReading(16.F, true);
    const bool enabled = dkr::runtime::enhancements::multiplayer_race_music_requested();
    ImGui::SetCursorScreenPos({at.x, at.y + 10.F});
    PaddockText(type, PaddockRgb(kSndText), "Multiplayer music", width - 94.F);
    ImGui::SetCursorScreenPos({at.x + width - 82.F, at.y});
    if (PaddockCompactSwitch("##snd-music34", enabled)) {
        dkr::runtime::enhancements::set_multiplayer_race_music_enabled(!enabled);
        SaveSettings();
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", dkr::localisation::source(dkr::runtime::netplay::session().presentation_active()
                                                              ? "Play music in races with 3 to 8 players."
                                                              : "Play music in 3-4 player races.")
                                    .data());
}

void DrawSoundtrackShortcut(float width, bool live) {
    const auto codes = g_code_library.view();
    const auto found = std::find_if(codes->items.begin(), codes->items.end(), [](const auto& item) {
        return item.id == dkr::runtime::soundtrack::PackageId && item.selected;
    });
    const bool installed = found != codes->items.end();
    DrawSoundCard(width, [&](float inner) {
        DrawSoundCardHead("Custom Soundtracks",
                          installed ? "Choose music for courses, hubs and boss races."
                                    : "Find Custom Soundtracks in the Mod Library to change race music.",
                          inner, 0.F, [] {});
        PaddockGap(16.F);
        ImGui::BeginDisabled(live || codes->busy);
        if (OlButton(installed ? "Soundtrack settings" : "Browse Mod Library", OlTone::Go, std::min(inner, 320.F))) {
            if (installed) {
                g_mods_page.entry_section = g_mods_page.section = 0;
                g_mods_page.category = 2;
                g_code_details = found->digest;
                g_code_details_request = true;
                g_page_navigation_request = kPageModsHacks;
            } else {
                g_page_navigation_request = kPageModLibrary;
            }
        }
        ImGui::EndDisabled();
        if (live)
            SettingsHelp("Return to the launcher to change soundtracks.", inner);
    });
}

void DrawSoundMicrophone(float width, bool entered) {
    static std::vector<std::string> inputs;
    auto& test = g_voice_test;
    test.shown = true;
    const auto view = dkr::voice::room.view(dkr::voice::Clock::now());
    const bool locked = VoiceInputTest::armed(view);
    if (entered) {
        test.stop();
        inputs = VoiceInputNames();
    }
    ImGui::PushID("sound-microphone");
    DrawSoundCard(width, [&](float inner) {
        DrawSoundCardHead("Microphone", "Choose the input for Race Voice and Proximity.", inner, 0.F, [] {});
        PaddockGap(10.F);
        int ducking = dkr::runtime::audio::voice_ducking.setting.load();
        if (OlSelect("voice-ducking", "Game audio ducking", &ducking,
                     {"Off", "Light (40%)", "Normal (70%)", "Strong (85%)"}, inner)) {
            dkr::runtime::audio::voice_ducking.setting = ducking;
            SaveSettings();
        }
        OlParagraph("Lower music and effects while other players speak. Your microphone stays at its usual level.",
                    14.F, kSndMuted, inner);
        PaddockGap(12.F);
        std::vector<std::string> labels{"System default"};
        int selected = 0;
        for (const auto& name : inputs) {
            if (std::count(inputs.begin(), inputs.end(), name) != 1)
                continue;
            if (name == g_voice_input_device)
                selected = int(labels.size());
            labels.push_back(name);
        }
        const int missing = !g_voice_input_device.empty() && !selected ? int(labels.size()) : -1;
        if (missing >= 0) {
            selected = missing;
            labels.push_back("Unavailable - " + g_voice_input_device);
        }
        if (OlSelect("input", "Input device", &selected, labels, inner, locked) && !locked && selected != missing) {
            test.stop();
            g_voice_input_device = selected ? labels[selected] : "";
            SaveSettings();
        }
        PaddockGap(12.F);
        const bool stack = inner < 360.F;
        const float button = stack ? inner : (inner - 10.F) * .5F;
        {
            const OlDisabled unavailable(locked || selected == missing);
            if (OlButton(test.device ? "Stop test" : "Test microphone", OlTone::Plain, button)) {
                if (test.device)
                    test.stop();
                else
                    test.start(view);
            }
        }
        if (stack)
            PaddockGap(8.F);
        else
            ImGui::SameLine(0.F, 10.F);
        if (OlButton("Refresh devices", OlTone::Plain, button)) {
            test.stop();
            inputs = VoiceInputNames();
        }
        PaddockGap(12.F);
        if (test.device) {
            const auto at = ImGui::GetCursorScreenPos();
            auto* draw = ImGui::GetWindowDrawList();
            draw->AddRectFilled(at, {at.x + inner, at.y + 10.F}, PaddockCol(0x061D2C), 5.F);
            if (test.level > 0.F)
                draw->AddRectFilled(at, {at.x + inner * test.level, at.y + 10.F},
                                    PaddockCol(test.level > .98F ? kSndMuteRed : kOlGo), 5.F);
            ImGui::Dummy({inner, 10.F});
            PaddockGap(6.F);
        }
        if (locked)
            OlParagraph("Choose Listen only or turn Race Voice off before changing or testing your input.", 14.F,
                        kSndMuted, inner);
        else if (selected == missing)
            OlParagraph("Reconnect your microphone and refresh, or select another input.", 14.F, kOlAmber, inner);
        else if (test.device)
            OlParagraph(test.detected ? "Input detected. The meter shows your live level."
                                      : "Speak into your microphone to check the level.",
                        14.F, kSndText, inner);
        else if (*test.result)
            OlParagraph(test.result, 14.F, kSndText, inner);
        else
            OlParagraph("Test for 10 seconds. Only you see the level. Audio is never saved or sent to the lobby.", 14.F,
                        kSndMuted, inner);
    });
    ImGui::PopID();
}

void DrawSoundPage(float available_width, bool live = false) {
    SoundPageState& state = g_sound_page;
    const int frame = ImGui::GetFrameCount();
    const bool entered = state.context != ImGui::GetCurrentContext() || state.last_frame != frame - 1;
    if (entered) {
        state.context = ImGui::GetCurrentContext();
        state.undo_levels.reset();
    }
    state.last_frame = frame;
    const bool modern =
        dkr::runtime::enhancements::modern_options_visible(dkr::runtime::enhancements::presentation_profile());
    const bool owned_category_mix_deferred = dkr::runtime::netplay::experimental::owned_runtime_active();
    // Both menu surfaces use the same full-width responsive cards.
    float width = std::max(available_width, 1.0F);
    // Container query: narrow panels put each slider under its label.
    const bool narrow = width <= 600.0F;
    // A focus request for the page (a new page, LB / RB) lands on Master,
    // not on the setting above it.
    const bool focus_master =
        entered && GImGui->NavMoveScoringItems && (GImGui->NavMoveFlags & ImGuiNavMoveFlags_FocusApi) != 0;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0.0F, 0.0F});

    const auto header = ImGui::GetCursorScreenPos();
    DrawPageHeading("SOUND", false, std::min(width * .13F, 57.F));
    const char* help = dkr::localisation::source("Adjust volume and sound.").data();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", help);
    const float heading_end = ImGui::GetCursorScreenPos().y;
    if (entered || (!modern && state.section == 1))
        state.section = 0;
    if (modern && state.section == 0) {
        const auto button_width = [&](const char* title) {
            return std::ceil(PaddockMeasure(PaddockReading(14.F, true, 1.F), dkr::localisation::source(title))) + 30.F;
        };
        const float needed = button_width("Reset mix") + button_width("Undo reset") + 64.F;
        const bool side = width >= needed + 202.F;
        ImGui::SetCursorScreenPos({side ? header.x + width - needed : header.x, side ? header.y + 5.F : heading_end});
        ImGui::BeginGroup();
        const auto reset = [&] {
            const bool original = SoundMixIsOriginal();
            const bool requested = DrawSoundLinkButton(
                "Reset mix", original || owned_category_mix_deferred,
                owned_category_mix_deferred ? "Individual volumes aren't available in this online mode."
                : original                  ? "The mix is already at 100%."
                                            : "Reset individual volumes to 100%. Master stays unchanged.");
            if (width >= needed)
                ImGui::SameLine(0.F, 10.F);
            const bool undo = DrawSoundLinkButton("Undo reset", !state.undo_levels || owned_category_mix_deferred,
                                                  "Restore the previous mix.");
            if (width >= needed)
                ImGui::SameLine(0.F, 10.F);
            if (PageHeaderButton("?##sound-help", 44.F, 44.F, help))
                OlNotify(help);
            if ((!requested && !undo) || owned_category_mix_deferred)
                return;
            if (undo && state.undo_levels) {
                for (std::size_t index = 0; index < 4U; ++index) {
                    SetSoundLevel(index + 1U, (*state.undo_levels)[index]);
                    SetSoundMuted(index + 1U, state.undo_muted[index]);
                }
                state.undo_levels.reset();
                OlNotify("Mix restored.");
            } else {
                std::array<float, 4> levels{};
                for (std::size_t index = 0; index < 4U; ++index) {
                    levels[index] = SoundLevel(index + 1U);
                    state.undo_muted[index] = g_sound_muted[index + 1U];
                    SetSoundLevel(index + 1U, 1.0F);
                    SetSoundMuted(index + 1U, false);
                }
                state.undo_levels = levels;
                OlNotify("Mix back to 100%. Master is unchanged.");
            }
            SaveSettings();
        };
        reset();
        ImGui::EndGroup();
        ImGui::SetCursorScreenPos({header.x, std::max(heading_end, ImGui::GetItemRectMax().y)});
    }
    FinishPageHeader(header, ImGui::GetCursorScreenPos().y);
    constexpr std::array<const char*, 4> full{"Mixer", "Equaliser", "Microphone", "Soundtracks"};
    constexpr std::array<const char*, 3> classic{"Mixer", "Microphone", "Soundtracks"};
    const int previous = state.section;
    if (modern) {
        state.section = LauncherCategoryTabs("sound-sections", full, {}, state.section, width);
    } else {
        const int index = LauncherCategoryTabs("sound-sections", classic, {}, std::max(state.section - 1, 0), width);
        state.section = index == 0 ? 0 : index + 1;
    }
    if (previous == 2 && state.section != 2)
        g_voice_test.stop();
    PaddockGap(state.section == 0 ? 27.F : 12.F);
    PageScrollBody body("##sound-fields", state.section, width, state.section != 0);
    if (state.section == 3) {
        DrawSoundtrackShortcut(width, live);
        body.finish();
        ImGui::PopStyleVar();
        return;
    }
    if (state.section == 2) {
        DrawSoundMicrophone(width, entered || previous != state.section);
        body.finish();
        ImGui::PopStyleVar();
        return;
    }
    if (state.section == 0) {
        const auto mixer = [&](float inner) {
            bool mix_changed = false;
            const auto at = ImGui::GetCursorScreenPos();
            PaddockHeading("Volume", 29.F, kSndText, narrow ? inner : inner - 270.F);
            if (modern) {
                if (!narrow)
                    ImGui::SetCursorScreenPos({at.x + inner - 264.F, at.y - 4.F});
                DrawCompactMusicSetting(std::min(264.F, inner));
            }
            ImGui::SetCursorScreenPos({at.x, std::max(ImGui::GetCursorScreenPos().y, at.y + 40.F) + 10.F});
            const bool master_silent = g_sound_muted[0] || std::lround(SoundLevel(0U) * 100.0F) == 0;
            if (focus_master)
                ImGui::SetKeyboardFocusHere();
            const ImVec2 master_at = ImGui::GetCursorScreenPos();
            if (DrawSoundVolumeRow(0U, "Master", master_at, inner, narrow, false)) {
                SaveSettings();
            }
            if (!modern) {
                PaddockGap(10.0F);
                PaddockText(PaddockReading(14.0F, false, 1.45F), PaddockRgb(kSndMuted),
                            "Switch to Modern to adjust the mix and equaliser.", inner);
                return;
            }

            PaddockGap(12.F);
            if (master_silent) {
                SettingsHelp(g_sound_muted[0] ? "Master is muted." : "Master volume is 0%.", inner);
                PaddockGap(8.F);
            }
            if (owned_category_mix_deferred) {
                SettingsHelp(
                    "Individual volumes aren't available in this online mode. Master volume and equaliser still work.",
                    inner);
                PaddockGap(10.0F);
            }
            ImGui::BeginDisabled(owned_category_mix_deferred);
            constexpr std::array<const char*, 4> kChannels{{"Music", "Sound effects", "Vehicles", "Nature & ambience"}};
            for (std::size_t index = 0; index < kChannels.size(); ++index) {
                if (index > 0U)
                    PaddockGap(12.F);
                if (DrawSoundVolumeRow(index + 1U, kChannels[index], ImGui::GetCursorScreenPos(), inner, narrow,
                                       master_silent)) {
                    mix_changed = true;
                }
            }
            if (mix_changed) {
                state.undo_levels.reset();
                SaveSettings();
            }
            ImGui::EndDisabled();
        };
        mixer(width);
        PaddockGap(18.F);
        if (!narrow)
            PaddockGap(std::max(0.F, ImGui::GetContentRegionAvail().y - 64.F));
        const auto foot = ImGui::GetCursorScreenPos();
        const auto hint = "Mute an individual channel without losing its level.";
        if (!narrow) {
            ImGui::SetCursorScreenPos({foot.x, foot.y + 10.F});
            PaddockText(PaddockReading(15.F), PaddockRgb(kSndMuted), hint, width - 218.F);
            ImGui::SetCursorScreenPos({foot.x + width - 205.F, foot.y});
        }
        if (OlButton("Test microphone", OlTone::Plain, std::min(205.F, width)))
            state.section = 2;
        ImGui::PopStyleVar();
        return;
    }

    // ------------------------------------------------------------ equalizer
    DrawSoundCard(width, [&](float inner) {
        DrawSoundCardHead("Equaliser", "Choose a preset or adjust the bands.", inner, 0.0F, [] {});
        PaddockGap(4.0F + 10.0F);

        const std::array<int, 3> eq = SoundCurve();
        const SoundPreset* preset = MatchSoundPreset(eq);
        const bool custom_kept = g_eq_custom && MatchSoundPreset(*g_eq_custom) == nullptr;
        std::vector<const char*> chips;
        for (const SoundPreset& entry : kSoundPresets)
            chips.push_back(entry.label);
        if (preset == nullptr || custom_kept)
            chips.push_back("Custom");
        // Natural widths, wrapping like the MODS / HACKS bars; narrow panels
        // stretch each row to fill (flex: 1 1 110px).
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        float x = 0.0F;
        float y = 0.0F;
        const float chip_height = std::ceil(PaddockSign(18.0F, 1.4F).line + 24.0F);
        for (const char* label : chips) {
            float chip_width = narrow ? std::max(SoundChipWidth(label), 110.0F) : SoundChipWidth(label);
            if (x > 0.0F && x + chip_width > inner) {
                x = 0.0F;
                y += chip_height + 10.0F;
            }
            ImGui::SetCursorScreenPos({origin.x + x, origin.y + y});
            const bool is_custom = std::strcmp(label, "Custom") == 0;
            const bool selected =
                is_custom ? preset == nullptr : preset != nullptr && std::strcmp(preset->label, label) == 0;
            if (DrawSoundChip(label, selected, chip_width)) {
                if (is_custom) {
                    if (g_eq_custom)
                        SetSoundCurve(*g_eq_custom);
                } else {
                    for (const SoundPreset& entry : kSoundPresets) {
                        if (std::strcmp(entry.label, label) == 0)
                            SetSoundCurve(entry.eq);
                    }
                }
                SaveSettings();
            }
            x += chip_width + 10.0F;
        }
        ImGui::SetCursorScreenPos({origin.x, origin.y + y + chip_height});
        ImGui::Dummy({inner, 0.0F});
        PaddockGap(10.0F);

        // "<strong>Flat</strong> · The original game sound."
        {
            const SoundPreset* shown = MatchSoundPreset(SoundCurve());
            const std::string name = shown != nullptr ? shown->label : "Custom";
            const std::string rest = std::string(" \xC2\xB7 ") + (shown != nullptr ? shown->about : kSoundCustomAbout);
            const PaddockType bold = PaddockReading(14.0F, true, 1.45F);
            const PaddockType plain = PaddockReading(14.0F, false, 1.45F);
            const ImVec2 at = ImGui::GetCursorScreenPos();
            ImDrawList* draw = ImGui::GetWindowDrawList();
            PaddockDrawRun(draw, bold, at, PaddockCol(kSndText), name.data(), name.data() + name.size());
            const float lead = PaddockMeasure(bold, name);
            const auto lines = PaddockWrap(plain, rest, std::max(inner - lead, 1.0F));
            PaddockTextStyle style;
            style.colour = PaddockCol(kSndMuted);
            PaddockDrawLines(draw, plain, {at.x + lead, at.y}, inner - lead, lines, style);
            ImGui::Dummy({inner, plain.line * static_cast<float>(std::max<std::size_t>(lines.size(), 1U))});
        }
        PaddockGap(10.0F + 4.0F);

        constexpr std::array<const char*, 3> kBands{{"Bass", "Mid", "Treble"}};
        for (std::size_t band = 0; band < kBands.size(); ++band) {
            if (band > 0U)
                PaddockGap(2.0F);
            const ImVec2 at = ImGui::GetCursorScreenPos();
            DrawSoundBandRow(band, kBands[band], {at.x - 12.0F, at.y}, inner + 24.0F, narrow);
        }
    });
    body.finish();
    ImGui::PopStyleVar();
}
