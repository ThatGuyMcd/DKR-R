#include "../display_settings/ui.inl"
// Included by runtime_ui.cpp inside its UI namespace, after
// runtime_settings_ui.inl. Presentation only: every setting goes through the
// same renderer configuration and enhancement calls as before.
//
// Keep the controls under the same headings in the launcher and the race
// menu. Accurate still exposes display, presets and performance metrics.

struct GraphicsPageState {
    int section = 0;
    ImGuiContext* context = nullptr;
    int last_frame = -100;
    bool distances_open = false;
    bool display_detail = false;
    // Restoring the defaults can be undone until the next graphics change or
    // until the page is left.
    bool can_undo = false;
    std::string status;
    bool hud_save_failed = false;
};
GraphicsPageState g_graphics_page;

SettingsRangeValue GraphicsTimes(int value) {
    return {std::to_string(value), "x"};
}

// A colour swatch field for the performance overlay's text.
bool GraphicsColourField(const char* id, std::string_view label, ImVec4& colour, float width) {
    SettingsLabel(label, width);
    ImGui::PushID(id);
    const PaddockPress press = PaddockBeginPress("##swatch", {width, 52.0F});
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const PaddockRadii radii = PaddockRound(8.0F);
    PaddockFill(draw, press.min, press.max, radii, PaddockMix(PaddockRgb(0x061D2C), PaddockRgb(0x0A2A3D), press.hover));
    PaddockStroke(draw, press.min, press.max, radii,
                  PaddockMix(PaddockRgb(0x2F6A86), PaddockRgb(0x5A97B1), press.hover), 1.0F);
    const ImVec2 swatch{press.min.x + 12.0F, press.min.y + 12.0F};
    PaddockFill(draw, swatch, {swatch.x + 28.0F, swatch.y + 28.0F}, PaddockRound(6.0F),
                ImGui::ColorConvertFloat4ToU32(colour));
    PaddockStroke(draw, swatch, {swatch.x + 28.0F, swatch.y + 28.0F}, PaddockRound(6.0F), PaddockRgb(0xFFFFFF, 60U),
                  1.0F);
    char hex[16]{};
    std::snprintf(hex, sizeof(hex), "#%02X%02X%02X", static_cast<int>(colour.x * 255.0F + 0.5F),
                  static_cast<int>(colour.y * 255.0F + 0.5F), static_cast<int>(colour.z * 255.0F + 0.5F));
    const PaddockType type = PaddockReading(16.0F, true, 1.25F);
    PaddockDrawRun(draw, type, {swatch.x + 28.0F + 12.0F, std::round(press.min.y + (52.0F - type.line) * 0.5F)},
                   PaddockRgb(0xFFFFFF), hex, hex + std::strlen(hex));
    PaddockEndPress(press, 8.0F, 0.98F);
    if (press.pressed)
        ImGui::OpenPopup("##colour");
    bool changed = false;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {12.0F, 12.0F});
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 12.0F);
    ImGui::PushStyleColor(ImGuiCol_PopupBg, PaddockRgb(0x071C29));
    ImGui::PushStyleColor(ImGuiCol_Border, PaddockRgb(0x3C6478));
    if (ImGui::BeginPopup("##colour")) {
        changed = ImGui::ColorPicker4("##picker", &colour.x,
                                      ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreviewHalf |
                                          ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoSidePreview);
        ImGui::EndPopup();
    }
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(2);
    ImGui::PopID();
    return changed;
}

void DrawGraphicsPage(float available_width, bool live) {
    namespace enh = dkr::runtime::enhancements;
    namespace software = dkr::runtime::software_renderer;
    GraphicsPageState& state = g_graphics_page;
    const int frame = ImGui::GetFrameCount();
    const bool entered = state.context != ImGui::GetCurrentContext() || state.last_frame != frame - 1;
    if (entered) {
        state.context = ImGui::GetCurrentContext();
        state.display_detail = false;
        state.can_undo = false;
        state.status.clear();
    }
    state.last_frame = frame;

    GraphicsConfig config = ultramodern::renderer::get_graphics_config();
    bool changed = false;
    if (!live) {
        const auto& io = ImGui::GetIO();
        dkr::display::output_width = unsigned(std::max(1.F, io.DisplaySize.x * io.DisplayFramebufferScale.x));
        dkr::display::output_height = unsigned(std::max(1.F, io.DisplaySize.y * io.DisplayFramebufferScale.y));
    }
    const bool owned_camera_settings_deferred = dkr::runtime::netplay::experimental::owned_runtime_active();
    int window = dkr::delivery::window_choice(config.wm_option == WindowMode::Fullscreen,
                                              dkr::delivery::borderless.load(), dkr::delivery::exclusive.load());
    bool apply_live_window = false;

    // Both menu surfaces use the same full-width responsive cards.
    float width = std::max(available_width, 1.0F);
    // Container queries on the content panel.
    const bool stacked = available_width <= 850.0F;
    const bool single = available_width <= 540.0F;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0.0F, 0.0F});

    if (entered)
        state.section = 0;
    const bool undo_available = state.can_undo;
    const float actions = undo_available ? 426.F : 314.F;
    DrawSharedPageHeader(width, "GRAPHICS", {}, actions, [&] {
        if (PageHeaderButton("Presets##graphics", 108.F, 44.F))
            state.section = 1;
        if (width >= 268.F)
            ImGui::SameLine(0.F, 8.F);
        const bool accurate = !enh::modern_options_visible(enh::presentation_profile());
        ImGui::BeginDisabled(accurate);
        if (PageHeaderButton("Restore original##graphics", 150.F, 44.F)) {
            RememberModernGraphics(config);
            enh::set_presentation_profile(enh::PresentationProfile::Accurate);
            ApplyProfileGraphics(config, enh::PresentationProfile::Accurate);
            ultramodern::renderer::set_graphics_config(config);
            SaveSettings();
            state.can_undo = true;
            state.status = "Original graphics restored. Modern settings kept.";
            state.section = 0;
        }
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) || ImGui::IsItemFocused())
            ImGui::SetTooltip("%s", dkr::localisation::source(
                                        accurate ? "Already using Accurate graphics."
                                                 : "Switch to Accurate graphics. Your Modern settings are kept.")
                                        .data());
        if (undo_available) {
            if (width >= actions)
                ImGui::SameLine(0.F, 8.F);
            if (PageHeaderButton("UNDO", 104.F, 44.F,
                                 software::accurate_required() ? "Software modes only support Accurate." : nullptr,
                                 software::accurate_required())) {
                enh::set_presentation_profile(enh::PresentationProfile::Modern);
                ApplyProfileGraphics(config, enh::PresentationProfile::Modern);
                ultramodern::renderer::set_graphics_config(config);
                SaveSettings();
                state.can_undo = false;
                state.status = "Previous graphics settings restored.";
                state.section = 0;
            }
        }
        if (width >= actions)
            ImGui::SameLine(0.F, 8.F);
        if (PageHeaderButton("?##graphics-help", 40.F, 44.F))
            ImGui::OpenPopup("##graphics-help");
        if (dkr::runtime::ui::begin_dialog_popup("##graphics-help")) {
            SettingsHelp("Changes apply while playing unless marked otherwise.", std::min(width, 365.F));
            SettingsHelp("Switch to Accurate graphics. Your Modern settings are kept.", std::min(width, 365.F));
            ImGui::EndPopup();
        }
    });
    int profile = static_cast<int>(enh::presentation_profile());
    int resolution = static_cast<int>(config.res_option);
    int aspect = static_cast<int>(config.ar_option);
    int aa = static_cast<int>(config.msaa_option);
    int hpfb = static_cast<int>(config.hpfb_option);
    int downsample = std::clamp(config.ds_option, 1, 4);
    bool modern = enh::modern_options_visible(enh::presentation_profile());
    // Route numbers are stable for existing navigation and layout checks.
    constexpr const char* sections[] = {
        "Display",      "Performance", "HUD & Camera", "Scenery",
#if defined(DKR_ENHANCED_WATER)
        "Water & Lava",
#endif
        "Advanced",
    };
    constexpr int routes[] = {0, 1, 2, 4,
#if defined(DKR_ENHANCED_WATER)
                              5,
#endif
                              3};
    static_assert(std::size(routes) == std::size(sections));
    const std::span<const char* const> available(sections, modern ? std::size(sections) : 2U);
    const auto* current = std::find(routes, routes + available.size(), state.section);
    const int index = current == routes + available.size() ? 0 : static_cast<int>(current - routes);
    state.section = routes[LauncherCategoryTabs("graphics-sections", available, {}, index, width)];
    PaddockGap(10.F);
    PageScrollBody body("##graphics-fields", state.section, width);
    if (!state.status.empty()) {
        SettingsHelp(state.status, width, kSetWarm);
        PaddockGap(8.F);
    }
#if !defined(__ANDROID__) && !defined(DKR_IOS)
    if (!live && state.section == 0) {
        SettingsCard(width, [&](float inner) {
            SettingsCardHead("Launcher Scaling Adjustment", "Resize menus and text without changing the game or HUD.",
                             inner);
            if (SettingsCheck("##launcher-auto", "Automatic scaling", &g_launcher_auto_scale, inner,
                              "Fit the launcher to your window. Turn off to choose a size.")) {
                if (!g_launcher_auto_scale)
                    g_launcher_scale_percent =
                        std::clamp(int(std::lround(g_launcher_scale * 100.F)), 75, kLauncherMaxPercent);
                g_launcher_scale_dirty = true;
            }
            PaddockGap(10.F);
            const int actual = int(std::lround(g_launcher_scale * 100.F));
            int percent = g_launcher_auto_scale ? actual : g_launcher_scale_percent;
            if (SettingsRange(
                    "##launcher-scale", "Launcher size", &percent, 75, kLauncherMaxPercent, inner,
                    [](int value) { return SettingsRangeValue{std::to_string(value), "%"}; },
                    "Release to apply. Smaller windows limit the maximum size.", g_launcher_auto_scale)) {
                g_launcher_scale_percent = percent;
                g_launcher_scale_dirty = true;
            }
            if (!g_launcher_auto_scale && actual != percent)
                SettingsHelp("Current size: " + std::to_string(actual) + "%", inner);
            PaddockGap(10.F);
            if (SettingsButton("Reset to automatic")) {
                g_launcher_auto_scale = true;
                g_launcher_scale_percent = 100;
                g_launcher_scale_dirty = true;
            }
        });
        PaddockGap(10.F);
    }
#endif
    if (state.section == 1)
        SettingsCard(width, [&](float inner) {
            SettingsCardHead("Performance presets", "Choose a preset, then select Apply.", inner);
            namespace graphics_presets = dkr::runtime::mobile_graphics;
#if defined(__ANDROID__)
            constexpr bool low_load = true;
#else
        constexpr bool low_load = false;
#endif
            std::vector<SettingsChoice> preset_choices{{"Battery"}, {"Balanced"}, {"Quality"}};
            if (low_load) {
                preset_choices.push_back({"Low load - 30 FPS"});
                preset_choices.push_back({"Low load - 60 FPS"});
            }
            // Shown when the saved settings match no preset; not something Apply can set.
            const int custom = static_cast<int>(preset_choices.size());
            preset_choices.push_back({"Custom", {}, true});
            const auto applied = enh::modern_presentation_enabled()
                                     ? graphics_presets::matching_preset(config, dkr::display::preference,
                                                                         enh::anisotropy_level(), low_load)
                                     : std::nullopt;
            const int applied_index = applied ? static_cast<int>(*applied) : custom;
            // Follow the saved settings, but keep a pending pick until it is applied.
            static int preset = 1;
            static int synced = -1;
            if (applied_index != synced) {
                preset = applied_index;
                synced = applied_index;
            }
            SettingsDropdown("performance-preset", "Preset", &preset, preset_choices, inner);
            PaddockGap(8.0F);
            SettingsHelp("Battery: 480p / 30 FPS. Balanced: 480p / 60 FPS. Quality: display resolution / 60 FPS.",
                         inner);
#if defined(__ANDROID__)
            SettingsHelp("Low load uses 240p for slower devices.", inner);
#endif
            PaddockGap(12.0F);
            if (SettingsRaceButton("APPLY PRESET", preset == custom || software::accurate_required(),
                                   software::accurate_required() ? "Graphics presets require Modern graphics."
                                                                 : nullptr)) {
                if (!enh::modern_presentation_enabled()) {
                    enh::set_presentation_profile(enh::PresentationProfile::Modern);
                    ApplyProfileGraphics(config, enh::PresentationProfile::Modern);
                }
                const auto chosen = static_cast<graphics_presets::Preset>(preset);
                graphics_presets::apply_preset(config, dkr::display::preference, chosen);
                dkr::display::loaded = true;
                dkr::display::publish();
                enh::set_anisotropy_level(graphics_presets::preset_anisotropy(chosen));
                RememberModernGraphics(config);
                profile = static_cast<int>(enh::PresentationProfile::Modern);
                resolution = static_cast<int>(config.res_option);
                aspect = static_cast<int>(config.ar_option);
                aa = static_cast<int>(config.msaa_option);
                hpfb = static_cast<int>(config.hpfb_option);
                downsample = config.ds_option;
                modern = true;
                changed = true;
            }
            PaddockGap(8.0F);
            SettingsHelp("Applying a preset replaces these graphics settings. Filtering applies next game.", inner);
        });
    if (state.section == 1)
        PaddockGap(12.F);
    if (state.section == 0 || state.section == 1 || state.section == 3)
        SettingsCard(width, [&](float inner) {
            if (state.section == 0) {
                if (!modern)
                    state.display_detail = false;
                const auto title = ImGui::GetCursorScreenPos();
                SettingsCardTitle("Game display", inner);
                const auto below = ImGui::GetCursorScreenPos();
                if (modern) {
                    if (inner > 620.F)
                        ImGui::SetCursorScreenPos({title.x + inner - 322.F, title.y});
                    else
                        PaddockGap(8.F);
                    if (SettingsButton(state.display_detail ? "3D & restore" : "Display & timing", 166.F))
                        state.display_detail = !state.display_detail;
                    if (inner >= 330.F)
                        ImGui::SameLine(0.F, 8.F);
                    if (SettingsButton("<##prev-display", 40.F))
                        state.display_detail = !state.display_detail;
                    ImGui::SameLine(0.F, 10.F);
                    SettingsButton(state.display_detail ? "2 / 2" : "1 / 2", 50.F, true, SettingsButtonTone::Plain,
                                   false, nullptr, 3.F);
                    ImGui::SameLine(0.F, 8.F);
                    if (SettingsButton(">##next-display", 40.F))
                        state.display_detail = !state.display_detail;
                    ImGui::SetCursorScreenPos({title.x, std::max(below.y, ImGui::GetCursorScreenPos().y)});
                }
                PaddockGap(14.F);
                const bool detail = state.display_detail;
                SettingsColumns fields(inner, single, 12.F, 2);
                g_display_field_hint.clear();
                g_inline_display_choices = true;
                if (!detail) {
                    fields.Begin();
                    const bool accurate_only = software::accurate_required();
                    if (SettingsDropdown(
                            "presentation", "Presentation style", &profile, {"Accurate", "Modern"}, fields.column,
                            accurate_only,
                            accurate_only
                                ? "Software modes only support Accurate."
                                : "Accurate uses the original 30 FPS presentation. Modern enables graphics enhancements.")) {
                        // The player is choosing the profile by hand now; retire any note
                        // that Track Lab switched it for them.
                        g_track_lab_modern_notice.clear();
                        const auto old_profile = enh::presentation_profile();
                        if (old_profile == enh::PresentationProfile::Modern)
                            RememberModernGraphics(config);
                        const auto next_profile = static_cast<enh::PresentationProfile>(profile);
                        enh::set_presentation_profile(next_profile);
                        ApplyProfileGraphics(config, next_profile);
                        resolution = static_cast<int>(config.res_option);
                        aspect = static_cast<int>(config.ar_option);
                        aa = static_cast<int>(config.msaa_option);
                        hpfb = static_cast<int>(config.hpfb_option);
                        downsample = std::clamp(config.ds_option, 1, 4);
                        changed = true;
                    }
                    if (!g_track_lab_modern_notice.empty()) {
                        PaddockGap(8.0F);
                        SettingsHelp(g_track_lab_modern_notice, fields.column, 0xFFCF83);
                    }
                    fields.End();
                    {
                        fields.Begin();
                        std::vector<SettingsChoice> choices{{"Automatic (recommended)"}};
                        std::vector<GraphicsApi> hardware{GraphicsApi::Auto};
#if defined(_WIN32)
                        choices.push_back({"Direct3D 12"});
                        hardware.push_back(GraphicsApi::D3D12);
#endif
#if defined(__APPLE__)
                        choices.push_back({"Metal"});
                        hardware.push_back(GraphicsApi::Metal);
#elif defined(_WIN32) || defined(__linux__) || defined(__ANDROID__)
                choices.push_back({"Vulkan"});
                hardware.push_back(GraphicsApi::Vulkan);
#endif
                        const int cpu_choice = static_cast<int>(choices.size());
                        const int assisted_choice = cpu_choice + 1;
                        if constexpr (software::supported) {
                            choices.push_back({graphics_check::api_name(graphics_check::GraphicsApi::Software)});
                            choices.push_back({graphics_check::api_name(graphics_check::GraphicsApi::GpuAssisted)});
                        }
                        const auto current = std::find(hardware.begin(), hardware.end(), config.api_option);
                        int api_choice = current == hardware.end() ? 0 : static_cast<int>(current - hardware.begin());
                        const auto mode = software::requested.load();
                        if (mode == software::Mode::CpuOnly)
                            api_choice = cpu_choice;
                        else if (mode == software::Mode::GpuAssisted)
                            api_choice = assisted_choice;
                        std::string_view api_help = "Leave on Automatic unless troubleshooting. Applies next game.";
                        if constexpr (software::supported)
                            api_help =
                                "Both software modes use Accurate. GPU Assisted uses the GPU when compatible. Applies next game.";
                        if (SettingsDropdown("graphics-api", "Graphics API", &api_choice, choices, fields.column,
                                             choices.size() == 1, api_help)) {
                            const auto next = api_choice == cpu_choice        ? software::Mode::CpuOnly
                                              : api_choice == assisted_choice ? software::Mode::GpuAssisted
                                                                              : software::Mode::Hardware;
                            software::requested.store(next);
                            if (next != software::Mode::Hardware) {
                                if (modern)
                                    RememberModernGraphics(config);
                                enh::set_presentation_profile(enh::PresentationProfile::Accurate);
                                ApplyProfileGraphics(config, enh::PresentationProfile::Accurate);
                                profile = static_cast<int>(enh::PresentationProfile::Accurate);
                            } else {
                                config.api_option = hardware[api_choice];
                            }
                            changed = true;
                        }
                        fields.End();
                    }
                    modern = enh::modern_options_visible(enh::presentation_profile());

                    fields.Begin();
#if defined(_WIN32) || (defined(__linux__) && !defined(__ANDROID__) && !defined(__EMSCRIPTEN__))
                    const bool locked = live && (owned_camera_settings_deferred || dkr::runtime::time_trial::active());
                    if (SettingsDropdown(
                            "window-mode", "Window mode", &window,
                            {"Windowed", "Fullscreen Borderless", "Windowed Borderless", "Exclusive Fullscreen"},
                            fields.column, locked,
                            locked ? "Change window mode after this session."
                                   : "Drag the top grip or resize from the edges in Windowed Borderless.")) {
                        const bool full = dkr::delivery::fullscreen_choice(window);
                        if (live ||
                            g_display_preview.start(static_cast<SDL_Window*>(dkr::runtime::platform::sdl_window()),
                                                    config.wm_option, window)) {
                            config.wm_option = full ? WindowMode::Fullscreen : WindowMode::Windowed;
                            if (full)
                                dkr::delivery::exclusive.store(window == 3);
                            else
                                dkr::delivery::borderless.store(window == 2);
                            apply_live_window = live;
                            changed = true;
                        } else {
                            state.status = "Unable to switch window mode. The previous mode was kept.";
                        }
                    }
                    if (dkr::delivery::unsupported.load())
                        SettingsHelp("Window dragging is unavailable here. Using normal borders.", fields.column);
                    fields.End();
                    fields.Begin();
                    int sync = static_cast<int>(dkr::delivery::selected.load());
                    if (SettingsDropdown(
                            "display-sync", "V-Sync", &sync, {"Auto", "On", "Off"}, fields.column, false,
                            "Auto uses synchronised output. Off allows tearing where supported. Applies next game.")) {
                        dkr::delivery::selected.store(static_cast<dkr::delivery::Sync>(sync));
                        changed = true;
                    }
                    if (live && dkr::delivery::effective.load() >= 0)
                        SettingsHelp(dkr::delivery::effective.load() ? "Current renderer sync: On"
                                                                     : "Current renderer sync: Off requested",
                                     fields.column);
#else
            changed |= SettingsDropdown("window-mode", "Window mode", &window, {"Windowed", "Fullscreen"}, fields.column,
                                        false, "");
            config.wm_option = window == 1 ? WindowMode::Fullscreen : WindowMode::Windowed;
#endif
                    fields.End();

                    if (modern) {
                        fields.Begin();
                        if (DrawDisplayChoices(fields.column, false)) {
                            resolution = 2;
                            downsample = 1;
                            changed = true;
                        }
                        fields.End();
                    }
                    if (enh::modern_presentation_enabled()) {
                        int refresh_mode = g_modern_refresh_mode == RefreshRate::Manual ? 1 : 0;
                        fields.Begin();
                        if (SettingsDropdown("presentation-rate", "Frame rate", &refresh_mode,
                                             {"Match display", "Manual target"}, fields.column, false,
                                             "Matches your screen's refresh rate.")) {
                            g_modern_refresh_mode = refresh_mode == 0 ? RefreshRate::Display : RefreshRate::Manual;
                            config.rr_option = g_modern_refresh_mode;
                            changed = true;
                        }
                        fields.End();
                        {
                            fields.Begin();
                            if (SettingsRange(
                                    "##refresh-target", "Frame-rate target", &g_modern_refresh_target, 30, 500,
                                    fields.column,
                                    [](int value) { return SettingsRangeValue{std::to_string(value), "FPS"}; },
                                    "Higher targets use more CPU and GPU power.",
                                    g_modern_refresh_mode != RefreshRate::Manual)) {
                                g_modern_refresh_target = enh::clamp_presentation_rate(g_modern_refresh_target);
                                config.rr_manual_value = g_modern_refresh_target;
                                changed = true;
                            }
                            fields.End();
                        }
                        config.rr_option = g_modern_refresh_mode;
                        config.rr_manual_value = g_modern_refresh_target;
                    } else {
                        config.rr_option = RefreshRate::Original;
                        config.rr_manual_value = 30;
                        fields.Begin();
                        const auto mode = software::requested.load();
                        const auto active = software::active.load();
                        if (mode == software::Mode::CpuOnly) {
                            int scale = software::cpu_scale.load();
                            if (SettingsRange("##cpu-resolution", "Resolution", &scale, 1, software::cpu_max_scale,
                                              fields.column, GraphicsTimes, "1x is 320 x 240. 2x is 640 x 480.")) {
                                software::cpu_scale.store(scale);
                                changed = true;
                            }
                        } else if (mode == software::Mode::GpuAssisted) {
                            const auto& checked = g_graphics_check.result();
                            const int tested_limit = active == software::Mode::GpuAssisted
                                                         ? software::active_assisted_limit.load()
                                                     : checked.status == graphics_check::Status::Ready &&
                                                             checked.api == graphics_check::GraphicsApi::GpuAssisted
                                                         ? checked.max_render_scale
                                                         : 0;
                            const int limit = tested_limit > 0 ? tested_limit : software::assisted_max_scale;
                            int scale = software::clamp_assisted_scale(software::assisted_scale.load(), limit);
                            if (SettingsRange("##assisted-resolution", "Resolution", &scale, 1, limit, fields.column,
                                              GraphicsTimes,
                                              "6x is 1920 x 1440. 8x is 2560 x 1920 on compatible hardware.")) {
                                software::assisted_scale.store(scale);
                                changed = true;
                            }
                            if (!g_graphics_check.fallback_notice().empty())
                                PaddockText(PaddockReading(14.F), PaddockRgb(0xFFCF80U),
                                            "GPU assistance unavailable. CPU Only uses its saved 1x or 2x resolution.",
                                            fields.column);
                            else if (live && active == software::Mode::CpuOnly)
                                PaddockText(PaddockReading(14.F), PaddockRgb(0xBFD4DBU),
                                            "This game is using CPU Only. GPU Assisted applies next game.",
                                            fields.column);
                        } else {
                            changed |= SettingsRange("##accurate-resolution", "Resolution",
                                                     &g_accurate_resolution_scale, dkr::display::MinimumAccurateScale,
                                                     dkr::display::MaximumAccurateScale, fields.column, GraphicsTimes,
                                                     "1x is 320 x 240. Higher resolutions use more processing power.");
                        }
                        fields.End();
                    }
                }
#if defined(_WIN32) || (defined(__linux__) && !defined(__ANDROID__))
                if (modern && !software::accurate_required()) {
                    using namespace dkr::display;
                    auto stereo = preference.stereo;
                    int stereo_mode = int(stereo.mode);
                    bool edited = false;
                    if (!detail) {
                        fields.Begin();
                        edited = SettingsDropdown(
                            "display-stereo", "Stereoscopic 3D", &stereo_mode, {"Off", "Side by side", "Red/cyan"},
                            fields.column, false,
                            "Two views for local single-player driving. Uses hardware graphics at the game frame rate.");
                        fields.End();
                        stereo.mode = StereoMode(stereo_mode);
                    } else if (stereo.mode != StereoMode::Off) {
                        fields.Begin();
                        edited |= SettingsRange(
                            "##eye-distance", "Eye separation", &stereo.separation, 0, 12, fields.column,
                            [](int n) { return SettingsRangeValue{std::to_string(n), "units"}; },
                            "Lower values reduce the depth effect. Zero aligns the two eyes.");
                        fields.End();
                        fields.Begin();
                        edited |= SettingsRange(
                            "##eye-focus", "Convergence", &stereo.convergence, 128, 2048, fields.column,
                            [](int n) { return SettingsRangeValue{std::to_string(n), "units"}; },
                            "Objects at this distance appear on the screen plane.");
                        SettingsHelp(stereo.mode == StereoMode::SideBySide
                                         ? "Use half-width side-by-side mode on your display. Left eye first."
                                         : "Wear red/cyan glasses with red over the left eye.",
                                     fields.column);
                        fields.End();
                    }
                    if (edited) {
                        preference.stereo = bounded(stereo);
                        publish();
                        changed = true;
                    }
                }
#endif
                if (detail) {
                    if (modern) {
                        fields.Begin();
                        if (DrawDisplayChoices(fields.column, true)) {
                            aspect = dkr::display::preference.aspect == dkr::display::Aspect::Original ? 0 : 1;
                            changed = true;
                        }
                        fields.End();
                    }
                }
                g_inline_display_choices = false;
                fields.Finish();
                PaddockGap(14.F);
                const auto footer = ImGui::GetCursorScreenPos();
                const bool split_footer = modern && inner >= 510.F;
                const float text_width = split_footer ? inner - 190.F : inner;
                const auto fallback = dkr::localisation::source(
                    modern ? "Modern graphics. Some changes apply next game." : "Accurate graphics.");
                PaddockText(SetHelpType(), PaddockRgb(kSetMuted),
                            g_display_field_hint.empty() ? fallback : std::string_view(g_display_field_hint),
                            text_width);
                if (modern) {
                    const float bottom = ImGui::GetCursorScreenPos().y;
                    if (split_footer)
                        ImGui::SetCursorScreenPos({footer.x + inner - 170.F, footer.y});
                    else
                        PaddockGap(10.F);
                    if (SettingsButton(detail ? "Previous group" : "Next group", std::min(170.F, inner)))
                        state.display_detail = !detail;
                    ImGui::SetCursorScreenPos({footer.x, std::max(bottom, ImGui::GetCursorScreenPos().y)});
                    ImGui::Dummy({inner, 0.F});
                }
            } else if (state.section == 1) {
                SettingsCardHead("Display overlay", "", inner);
                bool fps_overlay = g_fps_overlay_enabled;
                if (SettingsCheck("##fps-overlay", "Show performance overlay", &fps_overlay, inner,
                                  "Show FPS and performance details.")) {
                    g_fps_overlay_enabled = fps_overlay;
                    SaveSettings();
                }
                if (g_fps_overlay_enabled) {
                    PaddockGap(16.0F);
                    SettingsColumns overlay(inner, single, 12.F, 3);
                    overlay.Begin();
                    if (SettingsDropdown("fps-position", "Overlay position", &g_fps_overlay_position,
                                         {"Top left", "Top right", "Bottom left", "Bottom right"}, overlay.column)) {
                        SaveSettings();
                    }
                    overlay.End();
                    overlay.Begin();
                    if (SettingsDropdown("fps-detail", "Detail preset", &g_fps_overlay_detail,
                                         {"FPS only", "Standard", "Detailed", "Custom"}, overlay.column)) {
                        SaveSettings();
                    }
                    overlay.End();
                    overlay.Begin();
                    int fps_layout = g_fps_overlay_single_row ? 1 : 0;
                    if (SettingsDropdown("fps-layout", "Metric layout", &fps_layout, {"Stacked", "Single row"},
                                         overlay.column)) {
                        g_fps_overlay_single_row = fps_layout == 1;
                        SaveSettings();
                    }
                    overlay.End();
                    overlay.Begin();
                    if (SettingsRange("##fps-font", "Font size", &g_fps_font_size, 16, 64, overlay.column,
                                      [](int value) { return SettingsRangeValue{std::to_string(value), "px"}; })) {
                        SaveSettings();
                    }
                    overlay.End();
                    overlay.Begin();
                    if (GraphicsColourField("fps-fill", "Font fill colour", g_fps_fill_colour, overlay.column)) {
                        SaveSettings();
                    }
                    overlay.End();
                    overlay.Begin();
                    if (GraphicsColourField("fps-outline", "Font outline colour", g_fps_outline_colour,
                                            overlay.column)) {
                        SaveSettings();
                    }
                    overlay.End();
                    overlay.Finish();
                    if (g_fps_overlay_detail == 3) {
                        PaddockGap(16.0F);
                        SettingsColumns metrics(inner, single, 8.0F);
                        const std::array<std::pair<const char*, bool*>, 8> kMetrics{{
                            {"Frame time", &g_fps_custom_frame_time},
                            {"Simulation rate", &g_fps_custom_simulation},
                            {"Graphics task rate", &g_fps_custom_graphics},
                            {"VI rate", &g_fps_custom_vi},
                            {"Interpolated frame rate", &g_fps_custom_interpolation},
                            {"Audio sample rate", &g_fps_custom_audio},
                            {"Presentation target", &g_fps_custom_target},
                            {"Viewport resolution", &g_fps_custom_resolution},
                        }};
                        bool custom_changed = false;
                        for (const auto& [label, flag] : kMetrics) {
                            metrics.Begin();
                            ImGui::PushID(label);
                            custom_changed |= SettingsCheck("##metric", label, flag, metrics.column);
                            ImGui::PopID();
                            metrics.End();
                        }
                        metrics.Finish();
                        if (custom_changed)
                            SaveSettings();
                    }
                }

                return;
            }
            if (!modern) {
                ApplyProfileGraphics(config, enh::PresentationProfile::Accurate);
                PaddockGap(16.0F);
                PaddockInlineNote("Original 4:3 with a 30 FPS target.",
                                  software::accurate_required()
                                      ? "Modern graphics are unavailable in software modes."
                                      : "Switch to Modern to customise graphics, HUD and scenery.",
                                  inner);
                return;
            }
            config.res_option = static_cast<Resolution>(resolution);
            config.ar_option = static_cast<AspectRatio>(aspect);

            if (state.section != 3) {
                config.msaa_option = static_cast<Antialiasing>(aa);
                config.hpfb_option = static_cast<HighPrecisionFramebuffer>(hpfb);
                config.hr_option = HUDRatioMode::Original;
                config.ds_option = downsample;
                return;
            }
            SettingsCardHead("Graphics quality", "", inner);
            SettingsColumns renderer(inner, single);
            renderer.Begin();
            changed |=
                SettingsDropdown("anti-aliasing", "Anti-aliasing", &aa, {"None", "MSAA 2x", "MSAA 4x", "MSAA 8x"},
                                 renderer.column, false, "Smooths jagged edges. Higher levels use more GPU power.");
            renderer.End();
            renderer.Begin();
            {
                constexpr std::array<int, 5> kAnisotropyLevels{1, 2, 4, 8, 16};
                int anisotropy_index = 0;
                for (std::size_t index = 0; index < kAnisotropyLevels.size(); ++index) {
                    if (kAnisotropyLevels[index] == enh::anisotropy_level()) {
                        anisotropy_index = static_cast<int>(index);
                    }
                }
                if (SettingsDropdown("anisotropic", "Anisotropic filtering", &anisotropy_index,
                                     {"1x (off)", "2x", "4x", "8x", "16x"}, renderer.column, false,
                                     "Keeps textures sharper at an angle. Applies next game.")) {
                    enh::set_anisotropy_level(kAnisotropyLevels[static_cast<std::size_t>(anisotropy_index)]);
                    changed = true;
                }
            }
            renderer.End();
            renderer.Begin();
            changed |= SettingsDropdown("high-precision", "Colour precision", &hpfb, {"Automatic", "On", "Off"},
                                        renderer.column, false, "Reduces colour banding in effects and fades.");
            renderer.End();

            renderer.Begin();
            {
                int bias = static_cast<int>(std::lround(enh::texture_lod_bias() * 20.0F));
                if (SettingsRange(
                        "##lod-bias", "Texture sharpness (LOD bias)", &bias, -40, 40, renderer.column,
                        [](int value) {
                            char text[16]{};
                            std::snprintf(text, sizeof(text), "%+.2f", static_cast<double>(value) / 20.0);
                            return SettingsRangeValue{text, ""};
                        },
                        "Negative values sharpen mipmapped textures; positive values soften them.")) {
                    enh::set_texture_lod_bias_hundredths(bias * 5);
                    changed = true;
                }
            }
            renderer.End();
            renderer.Finish();

            PaddockGap(16.0F);
            bool generate_mips = enh::generated_mipmaps_requested();
            if (SettingsCheck("##mipmaps", "Reduce texture shimmering", &generate_mips, inner,
                              "Smooths distant textures. Applies next game.")) {
                enh::set_generated_mipmaps_requested(generate_mips);
                changed = true;
            }
            {
                ImGui::Indent(36.0F);
                PaddockGap(4.0F);
                if (generate_mips != RT64::generatedMipSessionEnabled())
                    SettingsHelp("Change pending. Applies next game.", inner - 36.0F, kSetText);
                const auto stats = RT64::generatedMipStatistics();
                char uploads[256]{};
                std::snprintf(uploads, sizeof(uploads),
                              "Texture uploads this game: %llu generated originals, %llu generated replacements, "
                              "%llu authored mip chains, %llu single-level.",
                              static_cast<unsigned long long>(stats.originals),
                              static_cast<unsigned long long>(stats.replacements),
                              static_cast<unsigned long long>(stats.authored),
                              static_cast<unsigned long long>(stats.singleLevel));
                DrawTechnicalDetails(uploads, "Texture diagnostics", std::max(1.F, inner - 36.F));
                ImGui::Unindent(36.0F);
            }

            config.msaa_option = static_cast<Antialiasing>(aa);
            config.hpfb_option = static_cast<HighPrecisionFramebuffer>(hpfb);
            config.hr_option = HUDRatioMode::Original;
            config.ds_option = downsample;
        });

    if (changed) {
        if (modern)
            RememberModernGraphics(config);
        ultramodern::renderer::set_graphics_config(config);
        if (apply_live_window)
            dkr::delivery::window_change_pending.store(true);
        SaveSettings();
        state.can_undo = false;
        state.status.clear();
    }

    // ------------------------------------------------------------ hud, scenery
    if (modern && state.section == 2) {
        SettingsCardPair(
            "graphics-camera", width, stacked, 14.F,
            [&](float inner) {
                SettingsCardHead("HUD & effects", "", inner);
                namespace hud = dkr::runtime::hud;
                int hud_layout = hud::basic_mode(hud::mode()) == hud::LayoutMode::FitToViewport ? 1 : 0;
                if (SettingsDropdown("hud-layout", "HUD layout", &hud_layout, {"4:3", "Fit to window"}, inner, false,
                                     "Choose the HUD area for one or two players and personal online views.")) {
                    state.hud_save_failed = !hud::apply_basic_mode(hud_layout == 1 ? hud::LayoutMode::FitToViewport
                                                                                   : hud::LayoutMode::Original);
                }
                if (state.hud_save_failed) {
                    PaddockGap(6.0F);
                    SettingsHelp("Could not save HUD settings. The previous layout is still active.", inner, 0xFFCF83);
                }
                PaddockGap(16.0F);
                int fov_offset = enh::fov_offset();
                ImGui::BeginDisabled(owned_camera_settings_deferred);
                if (SettingsRange(
                        "##fov", "Field of view", &fov_offset, enh::kMinimumFovOffset, enh::kMaximumFovOffset, inner,
                        [](int value) {
                            return SettingsRangeValue{value > 0   ? "+" + std::to_string(value)
                                                      : value < 0 ? "-" + std::to_string(-value)
                                                                  : "0",
                                                      "\xC2\xB0"};
                        },
                        "See more of the track. Racing only.")) {
                    enh::set_fov_offset(fov_offset);
                    SaveSettings();
                }
                PaddockGap(16.0F);
                ImGui::EndDisabled();
                const auto camera_provider = dkr::runtime::camera::activation();
                SettingsHelp("ModernCamera++ is available as an optional mod in Installed Mods.", inner);
                bool rear = dkr::runtime::look_behind::enabled.load();
                if (SettingsCheck(
                        "standalone-look-behind", "Look behind", &rear, inner,
                        "Hold your Look back binding while racing. Works offline and online, without ModernCamera++.")) {
                    dkr::runtime::look_behind::enabled = rear;
                    SaveSettings();
                }
                PaddockGap(12.F);
                if (SettingsButton("Camera++ settings (F7)", inner,
                                   !live || !camera_provider || !camera_provider->editor, SettingsButtonTone::Plain,
                                   false, "Available in-game when a camera mod supplies an editor.")) {
                    OpenCameraTuning();
                    g_overlay_visible.store(false, std::memory_order_release);
                }
            },
            [&](float inner) {
                SettingsCardHead("CRT filter", "", inner);
                DrawCrtOverlaySection(inner);
            });
    }
    if (modern && state.section == 4) {
        SettingsCard(width, [&](float inner) {
            SettingsCardHead("Vehicles & scenery", "Higher detail can reduce performance.", inner);
#if defined(DKR_EXPERIMENTAL_RACE_TEST)
            bool diagnostics = dkr::runtime::netplay::experimental::performance::enabled();
            if (SettingsCheck("##rollback-diagnostics", "Record performance details", &diagnostics, inner,
                              "Records performance details in the log. Enable before starting a match.")) {
                dkr::runtime::netplay::experimental::performance::set_enabled(diagnostics);
            }
            PaddockGap(16.0F);
#endif
            if (owned_camera_settings_deferred) {
                SettingsHelp(
                    "These detail and scenery choices are yours alone. Online play keeps the shared course geometry and wave grid unchanged.",
                    inner);
                PaddockGap(16.0F);
            }
            SettingsColumns visibility(inner, single, 10.F);
            const auto check = [&](const char* id, const char* label, bool value, auto setter, const char* help,
                                   bool disabled = false) {
                visibility.Begin();
                const auto at = ImGui::GetCursorScreenPos();
                const float label_width = std::max(1.F, visibility.column - 96.F);
                const auto type = PaddockReading(15.F, true, 1.25F);
                const auto copy = dkr::localisation::source(label);
                const float text_height = PaddockTextHeight(type, copy, label_width);
                const float height = std::max(44.F, text_height);
                const float y = at.y + (height - text_height) * .5F;
                PaddockTextAt(ImGui::GetWindowDrawList(), type, {at.x, y}, label_width, copy,
                              PaddockTextStyle{.colour = PaddockCol(kSetText)});
                ImGui::SetCursorScreenPos({at.x + visibility.column - 82.F, at.y + (height - 44.F) * .5F});
                ImGui::BeginDisabled(disabled);
                if (PaddockCompactSwitch(id, value)) {
                    setter(!value);
                    SaveSettings();
                }
                ImGui::EndDisabled();
                if (ImGui::IsItemFocused() || ImGui::IsMouseHoveringRect(at, {at.x + visibility.column, at.y + height}))
                    ImGui::SetTooltip("%s", dkr::localisation::source(help).data());
                ImGui::SetCursorScreenPos(at);
                ImGui::Dummy({visibility.column, height});
                visibility.End();
            };
            check(
                "##max-detail", "Maximum vehicle detail", enh::maximum_detail_requested(),
                enh::set_maximum_detail_enabled,
                "Use the highest-detail characters and vehicles in every view, online and offline. Split-screen uses more graphics power."
#if !defined(DKR_LOCAL_MODEL_DETAIL)
                ,
                owned_camera_settings_deferred
#endif
            );
            check("##hub-scenery", "Keep hub scenery rendered", enh::keep_hub_scenery_requested(),
                  enh::set_keep_hub_scenery_enabled, "Keep visible hub scenery from disappearing.");
            check("##track-scenery", "Keep track and boss scenery rendered", enh::keep_track_scenery_requested(),
                  enh::set_keep_track_scenery_enabled, "Keep visible race and boss scenery from disappearing.");
            check("##minigame-scenery", "Keep minigame and battle scenery rendered",
                  enh::keep_minigame_scenery_requested(), enh::set_keep_minigame_scenery_enabled,
                  "Keep visible minigame scenery from disappearing.");
            check("##split-full-detail", "Full detail in split screen", enh::split_screen_full_detail_requested(),
                  enh::set_split_screen_full_detail_enabled,
                  "Local 2 to 4 player split screen: maximum vehicle detail, all scenery kept and the sky in every "
                  "view, like one player. Offline only; weather stays off. Uses more graphics power.");
            check("##ultrawide", "Reduce wide-screen scenery pop-in", enh::extended_culling_requested(),
                  enh::set_extended_culling_enabled, "Keeps scenery visible near wide-screen edges.");
            visibility.Finish();
            if (enh::extended_culling_requested()) {
                PaddockGap(16.0F);
                ImGui::Indent(36.0F);
                int guard = enh::frustum_guard_percent();
                if (SettingsRange(
                        "##guard", "Visibility margin", &guard, 0, 20, inner - 36.0F,
                        [](int value) { return SettingsRangeValue{std::to_string(value), "%"}; },
                        "Extra scenery around the edges of the view.")) {
                    enh::set_frustum_guard_percent(guard);
                    SaveSettings();
                }
                ImGui::Unindent(36.0F);
            }
            PaddockGap(18.0F);
            if (!SettingsDisclosure("##distances", "View distances", state.distances_open, inner))
                return;
            PaddockGap(16.0F);
            const auto distance = [&](const char* id, const char* label, int value, int maximum, auto setter,
                                      bool disabled = false) {
                ImGui::BeginDisabled(disabled);
                if (SettingsRange(id, label, &value, enh::kMinimumViewDistanceMultiplier, maximum, inner,
                                  GraphicsTimes)) {
                    setter(value);
                    SaveSettings();
                }
                ImGui::EndDisabled();
                PaddockGap(16.0F);
            };
            distance("##view-distance", "Scenery and object distance", enh::view_distance_multiplier(),
                     enh::kMaximumViewDistanceMultiplier, enh::set_view_distance_multiplier);
            int retention = static_cast<int>(enh::scenery_retention_mode());
            if (SettingsDropdown("retention", "Scenery coverage", &retention,
                                 {"Original", "Current area", "Visible + neighbouring areas", "Full forward view"},
                                 inner)) {
                enh::set_scenery_retention_mode(enh::normalise_scenery_retention_mode(retention));
                SaveSettings();
            }
            PaddockGap(16.0F);
            distance("##animated-distance", "Animated scenery distance", enh::animated_scenery_distance_multiplier(),
                     enh::kMaximumAnimatedSceneryMultiplier, enh::set_animated_scenery_distance_multiplier);
            distance("##billboard-distance", "Sprites and effects distance",
                     enh::billboard_effect_distance_multiplier(), enh::kMaximumBillboardEffectMultiplier,
                     enh::set_billboard_effect_distance_multiplier);
            distance("##water-distance", "Water and lava detail distance", enh::water_lava_detail_multiplier(),
                     enh::kMaximumWaterLavaDetailMultiplier, enh::set_water_lava_detail_multiplier,
                     owned_camera_settings_deferred);
            SettingsHelp("Higher distances and coverage can reduce performance. Scenery behind the camera is not kept.",
                         inner);
        });
    }

#if defined(DKR_ENHANCED_WATER)
    // Shared by launcher and in-game overlay; these are local renderer
    // preferences, not synchronized water physics or guest settings.
    if (state.section == 5)
        SettingsCard(width, [&](float inner) {
            namespace water = dkr::runtime::water::enhanced;
            SettingsCardHead("Water and lighting", "Customise water, reflections and lava.", inner);
            SettingsColumns surface(inner, single, 10.F);
            ImGui::BeginDisabled(!enh::modern_options_visible(enh::presentation_profile()));
            surface.Begin();
            int quality = int(water::requested_quality.load());
            int preset = water::preset();
            if (SettingsDropdown("water-quality", "Water preset", &preset,
                                 {"Original", "Performance", "Balanced", "High", "Custom"}, surface.column)) {
                water::apply_preset(preset);
                quality = int(water::requested_quality.load());
                SaveSettings();
            }
            surface.End();
            int reflections = int(water::requested_reflection.load());
            ImGui::BeginDisabled(quality == 0);
            surface.Begin();
            {
                const auto draw_style = [](float inner) {
#include "../water_style/settings_ui.inl"
                };
                draw_style(surface.column);
            }
            surface.End();
            surface.Begin();
            if (SettingsDropdown("water-reflections", "Reflections", &reflections,
                                 {"Sky", "Screen-space", "Hardware ray tracing"}, surface.column)) {
                water::set_reflection(reflections);
                SaveSettings();
            }
            surface.End();
            surface.Begin();
            bool wakes = water::wakes_enabled.load();
            if (SettingsCheck("##water-wakes", "Racer wakes", &wakes, surface.column)) {
                water::wakes_enabled.store(wakes);
                SaveSettings();
            }
            surface.End();
            surface.Begin();
            bool spray = water::spray_enabled.load();
            if (SettingsCheck("##water-spray", "Water spray", &spray, surface.column)) {
                water::spray_enabled.store(spray);
                SaveSettings();
            }
            surface.End();
            surface.Finish();
            PaddockGap(12.F);
            static bool lava_advanced = false;
            if (SettingsDisclosure("##lava-lighting", "Lava lighting", lava_advanced, inner)) {
                bool lava_enabled = water::lava_lighting_enabled.load() != 0;
                if (SettingsCheck("##lava-lighting-enabled", "Nearby lava glow", &lava_enabled, inner)) {
                    water::lava_lighting_enabled.store(lava_enabled ? 1 : 0);
                    SaveSettings();
                }
                SettingsHelp(
                    "Adds lava glow to nearby walls and ground. Turning it off keeps enhanced water and the lava surface.",
                    inner);
                PaddockGap(12.0F);
                ImGui::BeginDisabled(!lava_enabled);
                const auto lava_percent = [&](const char* id, const char* label, std::atomic<int>& setting, int low,
                                              int high, const char* help) {
                    int value = setting.load();
                    if (SettingsRange(
                            id, label, &value, low, high, inner,
                            [](int v) { return SettingsRangeValue{std::to_string(v), "%"}; }, help)) {
                        setting.store(value);
                        SaveSettings();
                    }
                    PaddockGap(12.0F);
                };
                lava_percent("##lava-intensity", "Lighting intensity", water::lava_lighting, 0, 300,
                             "Brightness of the surrounding glow. Zero turns it off.");
                lava_percent("##lava-range", "Light range", water::lava_light_range, 25, 200,
                             "How far the glow reaches.");
                ImGui::EndDisabled();
                lava_percent("##lava-surface-brightness", "Lava brightness", water::lava_surface_brightness, 25, 200,
                             "Brightness of the molten surface.");
                lava_percent("##lava-pulse", "Pulse strength", water::lava_pulse_strength, 0, 100,
                             "Blends yellow-white heat into orange-red heat. Zero keeps a steady colour.");
                lava_percent("##lava-speed", "Pulse speed", water::lava_pulse_speed, 25, 200,
                             "How quickly the glow pulses.");
                SettingsHelp("Nearby glow is lightweight. It doesn't use ray-traced lighting.", inner);
            }
            PaddockGap(16.0F);
            static bool water_advanced = false;
            if (SettingsDisclosure("##water-advanced", "Advanced water settings", water_advanced, inner)) {
                const auto detail = [&](const char* id, const char* label, std::atomic<int>& setting) {
                    int value = setting.load() + 1;
                    if (SettingsDropdown(id, label, &value, {"Preset default", "Low", "Medium", "High"}, inner)) {
                        setting.store(value - 1);
                        SaveSettings();
                    }
                    PaddockGap(12.0F);
                };
                detail("water-reflection-detail", "Reflection detail", water::reflection_detail);
                detail("water-wake-detail", "Wake quality", water::wake_detail);
                detail("water-spray-detail", "Spray detail", water::spray_detail);
                const auto percent = [&](const char* id, const char* label, std::atomic<int>& setting, int low,
                                         int high, const char* help) {
                    int value = setting.load();
                    if (SettingsRange(
                            id, label, &value, low, high, inner,
                            [](int v) { return SettingsRangeValue{std::to_string(v), "%"}; }, help)) {
                        setting.store(value);
                        SaveSettings();
                    }
                    PaddockGap(12.0F);
                };
                percent("##water-ray-range", "Hardware reflection distance", water::reflection_distance, 25, 200,
                        "How far reflected objects can appear. Longer distances use more GPU power.");
                percent("##water-reflect-strength", "Reflection strength", water::reflection_strength, 0, 200,
                        "Brightness of reflections. Zero turns reflections off.");
                percent("##water-roughness", "Surface roughness", water::roughness_scale, 25, 200,
                        "Higher values soften reflections and highlights.");
                percent("##water-ripple-strength", "Fine ripple strength", water::ripple_scale, 0, 200,
                        "Strength of small surface ripples.");
                percent("##water-foam-strength", "Foam intensity", water::foam_scale, 0, 200,
                        "Amount of surface and shoreline foam.");
                percent("##water-wake-strength", "Wake visibility", water::wake_strength, 0, 200,
                        "Visibility of trails behind racers.");
                percent("##water-clarity", "Water clarity", water::clarity_scale, 25, 200,
                        "How clearly you can see below the surface.");
                percent("##water-refraction", "Refraction strength", water::refraction_scale, 0, 200,
                        "Strength of underwater distortion.");
                percent("##water-waterfall", "Waterfall flowing detail", water::waterfall_detail, 0, 200,
                        "Brightness of flowing waterfall detail. Zero uses the original artwork.");
                bool track_colours = water::use_track_colours.load();
                if (SettingsCheck("##water-track-colours", "Use track colours", &track_colours, inner)) {
                    water::use_track_colours.store(track_colours);
                    SaveSettings();
                }
                PaddockGap(12.0F);
                if (!track_colours) {
                    percent("##water-red", "Water tint: red", water::tint_red, 0, 200,
                            "100% keeps the original red component.");
                    percent("##water-green", "Water tint: green", water::tint_green, 0, 200,
                            "100% keeps the original green component.");
                    percent("##water-blue", "Water tint: blue", water::tint_blue, 0, 200,
                            "100% keeps the original blue component.");
                }
                if (SettingsButton("Reset water appearance")) {
                    water::reset_appearance();
                    dkr::runtime::water::style::reset();
                    SaveSettings();
                }
                PaddockGap(8.0F);
                if (SettingsButton("Reset water quality")) {
                    water::reset_tuning();
                    SaveSettings();
                }
                PaddockGap(12.0F);
                bool timings = water::timing_enabled.load();
                if (SettingsCheck("##water-timings", "Record water performance", &timings, inner,
                                  "Records water performance in the log. Applies next game.")) {
                    water::timing_enabled.store(timings);
                    SaveSettings();
                }
                PaddockGap(12.0F);
                SettingsHelp("Water presets don't change resolution, frame-rate targets or the reflection method.",
                             inner);
            }
            ImGui::EndDisabled();
            ImGui::EndDisabled();
            PaddockGap(16.0F);
            const int active = water::active_reflection.load();
            if (quality != 0 && active >= 0 && active != reflections)
                SettingsHelp(active == 0   ? "Current water reflections: sky."
                             : active == 1 ? "Current water reflections: screen-space."
                                           : "Current water reflections: hardware ray tracing.",
                             inner);
            if (water::scratch_fallbacks.load())
                SettingsHelp("Water rendering needed a fallback earlier in this game. Details are in the log.", inner);
            if (reflections == int(water::Reflection::Hardware)) {
                const int capability = water::hardware_ray_capability.load();
                SettingsHelp(capability < 0    ? "Hardware support is checked when the game starts."
                             : capability == 0 ? "Hardware ray tracing isn't supported. Using screen-space reflections."
                                               : "",
                             inner);
                PaddockGap(8.0F);
            }
        });
#endif

    body.finish();
    ImGui::PopStyleVar();
}
