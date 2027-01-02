#include "vehicle_lighting/check.hpp"
#include "launcher_themes/corner_atlas.hpp"
#include "library_ui/control_layout.hpp"
#include "library_ui/dialog_jobs.hpp"
#include "library_ui/online_invite.hpp"
#include "library_ui/finish_review.hpp"
#include "library_ui/surface_policy.hpp"
#include "launcher/dialog_style.hpp"
#include "launcher_themes/button_pattern_ui.hpp"
#include "library_ui/handoff.hpp"
#include "library_ui/launcher_fade.hpp"
#include "library_ui/automatic_start.hpp"
#include "library_ui/navigation_icons.hpp"
#include "localisation/choice.hpp"
#include "localisation/save_preview.hpp"
#include "localisation/service.hpp"
#include "crash_reports/reporting.hpp"
#include "diagnostic_logs/native.hpp"
#include "diagnostic_logs/panel.hpp"
#include "controller_feedback/settings.hpp"
#include "library_ui/policy.hpp"
#include "library_ui/presentation.hpp"
#include "launcher_themes/settings.hpp"
#include "launcher_themes/system.hpp"
#include "launcher_themes/session.hpp"
#include "launcher_themes/draw.hpp"
#include "launcher_themes/art_sdl.hpp"
#include "launcher_themes/greeting.hpp"
#include "character_portraits/character_portraits.hpp"
#include "netplay/netplay_manifest_builder.hpp"
#include "netplay/session_chat/chat.hpp"
#include "netplay/session_chat/feed_policy.hpp"
#include "netplay/session_chat/settings.hpp"
#include "netplay/session_chat/input_policy.hpp"
#include "netplay/peer_relay/settings.hpp"
#include "online_stability/wait_notice.hpp"
#include "online_stability/present_probe.hpp"
#include "online_stability/control.hpp"
#include "online_profile/display_name_save.hpp"
#include "online_profile/lobby_contact.hpp"
#include "online_profile/profile_bridge.hpp"
#include "mod_store/community_policy.hpp"
#include "mod_store/overlay_images.hpp"
#include "mod_store/install_notice.hpp"
#include "water_style/appearance.hpp"
#include "display_settings/policy.hpp"
#include "sound_settings/policy.hpp"
#include "overlay_settings/policy.hpp"
#include "session_content/policy.hpp"
#include "time_trial/session.hpp"
#include "time_trial/options.hpp"
#include "time_trial/ghost_file.hpp"
#include "analog_driving/settings.hpp"
#include "look_behind/policy.hpp"
#include "file_picker/client.hpp"
#include "library_ui/rom_browser.hpp"
#include "diagnostics.hpp"
#include "netplay/online_directory.hpp"
#include "platform/linux_keyring.hpp"
#include "assessment.hpp"
#include "netplay/rollback_check.hpp"
#include "lobby/lobby_adapter.hpp"
#include "rollback_policy.hpp"
#include "lobby/invite_handoff.hpp"
#include <deque>
#include "party_link.hpp"
#include "custom_records.hpp"
#include "online_presentation/test_receive_delay.hpp"
#include "online_stability/qualification_delivery.hpp"
#include "runtime_ui.hpp"
#include "netplay/classic_resource.hpp"
#include "netplay/classic_session.hpp"
#include "rendering/graphics_launch.hpp"
#include "software_renderer.hpp"
#include "achievements.hpp"
#include "player_stats/player_stats.hpp"
#include <cfloat>
#include <ctime>
#include <utility>
#include "textures/texture_dump.hpp"
#include "shared_saves.hpp"
#include "mod_store/mod_store.hpp"
#include "launcher/launcher_sign_in_qr.hpp"
#include "mod_store/mod_store_install.hpp"
#include <bit>
#include "launcher/launcher_copy_policy.hpp"
#include "lobby/lobby_privacy_policy.hpp"
#include "online_view_policy.hpp"
#include <charconv>
#include "runtime_portable.hpp"
#include "updates/update_service.hpp"
#include "updates/update_process.hpp"
#include "rendering/render_power_policy.hpp"
#include "performance_trace.hpp"
#include "platform/mobile_graphics_preset.hpp"
#if defined(__ANDROID__)
#include "../android/android_platform.hpp"
#endif
#if defined(__ANDROID__) || defined(DKR_IOS)
#include "../android/mobile_ui.hpp"
#endif
#if defined(DKR_IOS)
#include "../ios/ios_platform.hpp"
#include "../ios/ios_event_queue.hpp"
#endif
#include "launcher/runtime_mipmap_modal.hpp"

#include "game_registration.hpp"
#include "generated/jumpman_font.h"
#include "generated/racing_banana_font.h"
#include "generated/selawik_font.h"
#include "audio/countdown_tone_policy.hpp"
#include "custom_tracks.hpp"
#include "launcher/launcher_render_policy.hpp"
#include "startup_flow.hpp"
#include "launcher/launcher_frame_policy.hpp"
#include "launcher/launcher_performance.hpp"
#include "launcher/launcher_solid_geometry.hpp"
#include "launcher/launcher_panel_cache.hpp"
#include "magic_code_policy.hpp"
#include "modern_camera_policy.hpp"
#include "rom_revision.hpp"
#include "revision_addresses.hpp"
#include "mods/online_game_pak.hpp"
#include "mods/online_preparation_notice.hpp"
#include "mods/legacy_mod_library.hpp"
#include "mods/magic_codes_menu.hpp"
#include "runtime_legacy_mods.hpp"
#include "soundtrack/runtime.hpp"
#include "mods/legacy_mod_launch.hpp"
#include "vehicles/vehicle_library.hpp"
#include "vehicle_protocol.hpp"
#include "mods/legacy_mod_browser.hpp"
#include "mods/online_mod_runtime.hpp"
#include "mods/online_library.hpp"
#include "netplay/online_mod_sync_link.hpp"
#include "netplay/session_chat/voice.hpp"
#include "audio/voice_ducking.hpp"
#include "netplay/session_chat/race_faces.hpp"
#include "netplay/session_chat/platform.hpp"
#include "netplay/session_chat/map_anchor.hpp"
#include "runtime_enhancements.hpp"
#include "enhanced_water_settings.hpp"
#include "modern_camera.hpp"
#include "camera/camera_runtime.hpp"
#include "mods/sdk2_bridge.hpp"
#include "runtime_hud_layout.hpp"
#include "hud_layout_editor.hpp"
#include "hud_basic_settings.hpp"
#include "runtime_audio_controls.hpp"
#include "rendering/runtime_crt_overlay.hpp"
#include "runtime_input.hpp"
#include "runtime_magic_codes.hpp"
#include "runtime_code_mods.hpp"
#include "runtime_netplay.hpp"
#include "netplay/friend_service.hpp"
#include "netplay/netplay_build_identity.hpp"
#include "netplay/experimental_runtime_admission.hpp"
#include "netplay/experimental_runtime_presence.hpp"
#include "netplay/determinism_contract.hpp"
#include "netplay/experimental_latency.hpp"
#include "netplay/minigame_seats.hpp"
#if defined(DKR_EXPERIMENTAL_RACE_TEST)
#include "netplay/check_names.hpp"
#include "netplay/experimental_rollback.hpp"
#include "netplay/check_course.hpp"
#include "netplay/experimental_runtime.hpp"
#include "netplay/experimental_performance.hpp"
#include "netplay/secure_channel.hpp"
#endif
#include "netplay/netplay_pacing_policy.hpp"
#include "runtime_platform.hpp"
#include "display_delivery.hpp"
#include "runtime_support.hpp"
#include "diagnostics/startup_performance.hpp"
#include "diagnostics/runtime_telemetry.hpp"
#include "textures/runtime_texture_packs.hpp"
#include "save_manager.hpp"
#include "runtime_save_routing.hpp"
#include "personal_adventure_paths.hpp"
#include "cloud_saves/progress.hpp"
#include "textures/texture_pack_browser_policy.hpp"
#include "launcher/ui_notification_policy.hpp"
#include "virtual_pak.hpp"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <Windows.h>
#include <Unknwn.h>
#include <oaidl.h>
#endif

#include "gui/rt64_inspector.h"
#include "hle/rt64_application.h"
#include "hle/rt64_present_queue.h"
#include "render/rt64_shader_library.h"
#include "render/rt64_generated_mip_config.h"
#include "imgui/imgui.h"
#include "cmc_lab/editor.hpp"
#include "cmc_lab/test_runner.hpp"
#include "track_lab/included_drive.hpp"
#include "track_lab/editor.hpp"
#include "imgui/imgui_internal.h"
#include "display_settings/stereo_hud.hpp"
#include "imgui/imgui_impl_sdl2_custom.h"
#include "imgui/backends/imgui_impl_sdlrenderer2.h"
bool DkrReviewInputText(const char*, char*, size_t, const ImVec2&);
#include "nfd.h"
#include "ultramodern/config.hpp"
#include "ultramodern/ultramodern.hpp"
#include "stb/stb_image.h"

#include "soundtrack/library.hpp"
#include <SDL.h>
#include "launcher/launcher_gpu.hpp"
#ifdef _WIN32
#include <SDL_syswm.h>
#endif
#if defined(__APPLE__)
#include <SDL_syswm.h>
extern "C" bool dkr_show_metal_layer(void* ns_window_ptr, void* layer_ptr);
#endif

#include <algorithm>
#include <atomic>
#include <array>
#include <chrono>
#include <cfloat>
#include <cctype>
#include <cmath>
#include <cstring>
#include <deque>
#include <cstdlib>
#include <cstdio>
#include <exception>
#include <fstream>
#include <functional>
#include <future>
#include <iomanip>
#include <initializer_list>
#include <iterator>
#include <map>
#include <tuple>
#include <mutex>
#include <functional>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#include "discord_presence.hpp"

#if DKR_RUNTIME_HAS_RT64
extern "C" {
extern const char SpeedrunningHudPreview[];
extern const std::size_t SpeedrunningHudPreview_size;
}
#endif

namespace {

// A single bounded checker texture replaces the old per-frame, per-strip
// tessellation. It lives in ImGui's existing font atlas, so the launcher and
// RT64 overlay use the same cached artwork without another renderer resource.
// Leave one full checker period for the font atlas packer's padded border.
// The atlas itself is 2048 px wide; 1984 is 31 exact 64 px pattern periods and
// therefore packs without a separate renderer texture or a partial tile.
constexpr int kRaceButtonAtlasWidth = 2048;
constexpr int kRaceButtonPatternWidth = dkr::launcher_themes::ButtonPatternWidth;
constexpr int kRaceButtonPatternHeight = dkr::launcher_themes::ButtonPatternHeight;
constexpr int kRaceButtonPatternCell = 32;
int g_race_button_pattern_rect = -1;
// Scopes that restyle the shared button: the paddock's flat buttons (MODS /
// HACKS and its modals) and the sidebar rail's softer hover.
int g_race_button_flat = 0;
ImFont* g_race_button_flat_font = nullptr;
int g_race_button_sidebar = 0;

} // namespace

namespace ImGui {

// Racing's periods nearly touch and a trailing "..." reads as an underscore.
// `spread` em of tracking goes after each of its periods, less the last
// (.play-ellipsis in the launcher study), after a .04 em lead-in.
bool RaceLabelHasEllipsis(const char* begin, const char* end) {
    return end - begin >= 3 && std::memcmp(end - 3, "...", 3U) == 0;
}

float RaceLabelWidth(ImFont* font, float size, const char* begin, const char* end, float spread) {
    const float plain = font->CalcTextSizeA(size, FLT_MAX, 0.0F, begin, end).x;
    if (spread <= 0.0F || !RaceLabelHasEllipsis(begin, end))
        return plain;
    return plain + size * (0.04F + spread * 2.0F);
}

void DrawRaceLabel(ImDrawList* draw, ImFont* font, float size, ImVec2 at, ImU32 colour, const char* begin,
                   const char* end, float spread) {
    if (spread <= 0.0F || !RaceLabelHasEllipsis(begin, end)) {
        draw->AddText(font, size, at, colour, begin, end);
        return;
    }
    const char* dots = end - 3;
    draw->AddText(font, size, at, colour, begin, dots);
    float x = at.x + font->CalcTextSizeA(size, FLT_MAX, 0.0F, begin, dots).x + size * 0.04F;
    const float advance = font->CalcTextSizeA(size, FLT_MAX, 0.0F, dots, dots + 1).x;
    for (int dot = 0; dot < 3; ++dot) {
        draw->AddText(font, size, {x, at.y}, colour, dots, dots + 1);
        x += advance + size * spread;
    }
}

// The checker, border and label plate of a hovered or focused race button.
// `amount` fades the checker and plate in; `plate_scale` grows the plate.
// The label uses `font` at `font_size` when given, else the current font.
void DrawRaceButtonHover(const char* label, ImVec2 minimum, ImVec2 maximum, float amount, float plate_scale,
                         ImFont* font = nullptr, float font_size = 0.0F, float ellipsis_spread = 0.0F) {
    if (amount <= 0.0F)
        return;
    ImDrawList* draw = GetWindowDrawList();
    const float width = maximum.x - minimum.x;
    const float height = maximum.y - minimum.y;
    const float rounding = std::clamp(GetStyle().FrameRounding, 0.0F, std::min(width, height) * 0.5F);
    const auto faded = [amount](int r, int g, int b, int a) {
        return IM_COL32(r, g, b, static_cast<int>(std::lround(a * amount)));
    };
    auto* atlas = GetIO().Fonts;
    auto* pattern = g_race_button_pattern_rect >= 0 ? atlas->GetCustomRectByIndex(g_race_button_pattern_rect) : nullptr;
    if (pattern && pattern->IsPacked() && atlas->TexID && atlas->TexWidth > 0 && atlas->TexHeight > 0)
        dkr::launcher_themes::draw_button_pattern(draw, minimum, maximum, *pattern, rounding, amount, GetTime());
    else
        draw->AddRectFilled(minimum, maximum, faded(226, 112, 25, 255), rounding);
    draw->AddRect(minimum, maximum, faded(255, 218, 99, 245), rounding, 0, 1.5F);
    const char* rendered_end = FindRenderedTextEnd(label);
    if (font == nullptr)
        font = GetFont();
    if (font_size <= 0.0F)
        font_size = GetFontSize();
    const ImVec2 text_size{RaceLabelWidth(font, font_size, label, rendered_end, ellipsis_spread),
                           font->CalcTextSizeA(font_size, FLT_MAX, 0.0F, label, rendered_end).y};
    const ImVec2 text_position{minimum.x + (width - text_size.x) * GetStyle().ButtonTextAlign.x,
                               minimum.y + (height - text_size.y) * GetStyle().ButtonTextAlign.y};
    const float plate_padding_x = std::clamp(height * 0.22F, 8.0F, 15.0F);
    const float plate_padding_y = std::clamp(height * 0.09F, 3.0F, 6.0F);
    ImVec2 plate_min{text_position.x - plate_padding_x, text_position.y - plate_padding_y};
    ImVec2 plate_max{text_position.x + text_size.x + plate_padding_x, text_position.y + text_size.y + plate_padding_y};
    plate_min.x = std::max(plate_min.x, minimum.x + 5.0F);
    plate_max.x = std::min(plate_max.x, maximum.x - 5.0F);
    plate_min.y = std::max(plate_min.y, minimum.y + 4.0F);
    plate_max.y = std::min(plate_max.y, maximum.y - 4.0F);
    if (plate_scale < 1.0F) {
        const ImVec2 centre{(plate_min.x + plate_max.x) * 0.5F, (plate_min.y + plate_max.y) * 0.5F};
        plate_min = {centre.x + (plate_min.x - centre.x) * plate_scale,
                     centre.y + (plate_min.y - centre.y) * plate_scale};
        plate_max = {centre.x + (plate_max.x - centre.x) * plate_scale,
                     centre.y + (plate_max.y - centre.y) * plate_scale};
    }
    const float plate_rounding = std::min((plate_max.y - plate_min.y) * 0.5F, 9.0F);

    // Give the label its own stable contrast surface. This deliberately does
    // not share the checker animation, so readability is identical at every
    // animation phase and for both mouse hover and controller focus.
    draw->AddRectFilled(plate_min, plate_max, faded(7, 28, 39, 242), plate_rounding);
    draw->AddRect(plate_min, plate_max, faded(255, 204, 75, 225), plate_rounding, 0, 1.0F);
    draw->PushClipRect({minimum.x + 5.0F, minimum.y + 4.0F}, {maximum.x - 5.0F, maximum.y - 4.0F}, true);
    DrawRaceLabel(draw, font, font_size, {text_position.x + 1.0F, text_position.y + 1.0F}, IM_COL32(0, 0, 0, 185),
                  label, rendered_end, ellipsis_spread);
    DrawRaceLabel(draw, font, font_size, text_position, IM_COL32(255, 249, 222, 255), label, rendered_end,
                  ellipsis_spread);
    draw->PopClipRect();
}

// The sidebar's rail buttons: the checker fades in (and snaps out), and the
// buttons sit on a small drop shadow and sink slightly while pressed.
bool DkrSidebarRaceButton(const char* label, const ImVec2& size) {
    ImDrawList* draw = GetWindowDrawList();
    const ImGuiStyle& style = GetStyle();
    const char* rendered_end = FindRenderedTextEnd(label);
    const ImVec2 label_size = CalcTextSize(label, rendered_end, true);
    const ImVec2 origin = GetCursorScreenPos();
    const ImVec2 item_size =
        CalcItemSize(size, label_size.x + style.FramePadding.x * 2.0F, label_size.y + style.FramePadding.y * 2.0F);
    const float rounding = std::clamp(style.FrameRounding, 0.0F, std::min(item_size.x, item_size.y) * 0.5F);
    const int first_vertex = draw->VtxBuffer.Size;
    draw->AddRectFilled({origin.x, origin.y + 2.0F}, {origin.x + item_size.x, origin.y + item_size.y + 2.0F},
                        GetColorU32(IM_COL32(0, 0, 0, 89)), rounding);
    const ImVec4 resting = GetStyleColorVec4(ImGuiCol_Button);
    const ImVec4 text = GetStyleColorVec4(ImGuiCol_Text);
    PushStyleColor(ImGuiCol_ButtonHovered, resting);
    PushStyleColor(ImGuiCol_ButtonActive, resting);
    PushStyleColor(ImGuiCol_Text, IM_COL32(0, 0, 0, 0));
    const bool pressed = Button(label, size);
    PopStyleColor(3);
    const ImGuiID id = GetItemID();
    const ImVec2 minimum = GetItemRectMin();
    const ImVec2 maximum = GetItemRectMax();
    const bool lit = IsItemHovered() || (IsItemFocused() && GetIO().NavVisible);
    const bool held = IsItemActive() && IsItemHovered();

    // Soft in, instant out, like the launcher study's CSS transitions.
    ImGuiStorage* storage = GetStateStorage();
    const float step = GetIO().DeltaTime;
    float& hover = *storage->GetFloatRef(ImHashStr("sidebar-hover", 0, id), 0.0F);
    hover = lit ? std::min(hover + step / 0.12F, 1.0F) : 0.0F;
    float& edge = *storage->GetFloatRef(ImHashStr("sidebar-edge", 0, id), 0.0F);
    edge = lit ? std::min(edge + step / 0.15F, 1.0F) : std::max(edge - step / 0.15F, 0.0F);
    float& sink = *storage->GetFloatRef(ImHashStr("sidebar-sink", 0, id), 0.0F);
    sink = held ? std::min(sink + step / 0.15F, 1.0F) : std::max(sink - step / 0.15F, 0.0F);
    const auto ease = [](float t) { return 1.0F - (1.0F - t) * (1.0F - t) * (1.0F - t); };

    const float inset = rounding * 0.6F;
    draw->AddRectFilled({minimum.x + inset, minimum.y + 1.0F}, {maximum.x - inset, minimum.y + 2.0F},
                        GetColorU32(IM_COL32(255, 255, 255, 36)));
    if (edge > 0.0F) {
        draw->AddRect(minimum, maximum, GetColorU32(IM_COL32(255, 218, 99, static_cast<int>(245.0F * ease(edge)))),
                      rounding, 0, 1.0F);
    }
    const float faded = ease(hover);
    if (lit) {
        DrawRaceButtonHover(label, minimum, maximum, faded, 0.9F + 0.1F * faded);
    } else {
        const ImVec2 text_position{minimum.x + (maximum.x - minimum.x - label_size.x) * style.ButtonTextAlign.x,
                                   minimum.y + (maximum.y - minimum.y - label_size.y) * style.ButtonTextAlign.y};
        draw->PushClipRect(minimum, maximum, true);
        draw->AddText({text_position.x, text_position.y + 2.0F}, GetColorU32(IM_COL32(0, 0, 0, 56)), label,
                      rendered_end);
        draw->AddText(text_position, GetColorU32(text), label, rendered_end);
        draw->PopClipRect();
    }
    const float scale = 1.0F - 0.04F * ease(sink);
    if (scale < 0.9999F) {
        const ImVec2 centre{(minimum.x + maximum.x) * 0.5F, (minimum.y + maximum.y) * 0.5F};
        for (int index = first_vertex; index < draw->VtxBuffer.Size; ++index) {
            ImVec2& position = draw->VtxBuffer[index].pos;
            position.x = centre.x + (position.x - centre.x) * scale;
            position.y = centre.y + (position.y - centre.y) * scale;
        }
    }
    return pressed;
}

// Keep every launcher and in-game overlay button on the same racing-themed
// interaction primitive. The checker layer is painted after the ordinary
// ImGui button so existing sizing, navigation, disabled-state and activation
// behaviour remain untouched.
bool DkrRaceButton(const char* label, const ImVec2& size = ImVec2(0.0F, 0.0F)) {
    // A paddock scope has already pushed its calm, flat button colours.
    if (g_race_button_flat > 0) {
        if (g_race_button_flat_font != nullptr)
            PushFont(g_race_button_flat_font);
        const bool pressed = Button(label, size);
        if (g_race_button_flat_font != nullptr)
            PopFont();
        return pressed;
    }
    if (g_race_button_sidebar > 0)
        return DkrSidebarRaceButton(label, size);
    const bool pressed = Button(label, size);
    if (!IsItemHovered() && !IsItemFocused())
        return pressed;

    const ImVec2 minimum = GetItemRectMin();
    const ImVec2 maximum = GetItemRectMax();
    if (maximum.x <= minimum.x || maximum.y <= minimum.y)
        return pressed;
    DrawRaceButtonHover(label, minimum, maximum, 1.0F, 1.0F);
    return pressed;
}

} // namespace ImGui

// Route existing ImGui::Button calls through the shared primitive without
// changing call sites or widget IDs.
#define Button DkrRaceButton
#include "localisation/imgui_ui.hpp"

namespace {

using ultramodern::renderer::Antialiasing;
using ultramodern::renderer::AspectRatio;
using ultramodern::renderer::GraphicsApi;
using ultramodern::renderer::GraphicsConfig;
using ultramodern::renderer::HighPrecisionFramebuffer;
using ultramodern::renderer::HUDRatioMode;
using ultramodern::renderer::RefreshRate;
using ultramodern::renderer::Resolution;
using ultramodern::renderer::WindowMode;

std::filesystem::path g_config_directory;
std::filesystem::path g_lab_test_file;
std::filesystem::path g_lab_scratch;
void FinishLabTest(const std::string& reason = {}) {
    if (g_lab_test_file.empty())
        return;
    const bool ran = dkr::runtime::custom_tracks::end_lab_preview();
    dkr::track_lab::report_test(std::exchange(g_lab_test_file, {}), ran, reason);
    if (!g_lab_scratch.empty()) {
        std::error_code ignored;
        std::filesystem::remove_all(std::exchange(g_lab_scratch, {}), ignored);
    }
}
bool g_skip_intro = false;
int g_skip_intro_destination = 0;
dkr::mods::ModLibrary g_legacy_imports;
auto& g_code_library = dkr::runtime::magic_menu::library();
dkr::mods::ModLaunch g_mod_launch;
std::unique_ptr<dkr::runtime::netplay::DirectModSyncLink> g_online_mod_link;
std::unique_ptr<dkr::mods::online::ModSync> g_online_mod_sync;
dkr::mods::online::SyncSettings g_online_mod_settings;
std::filesystem::path g_online_mod_selected_rom;
dkr::runtime::rom::Identity g_online_mod_identity;
bool g_online_allow_spectators = dkr::runtime::netplay::rollback_policy::spectators, g_online_join_watching = false;
void ConfigurePartyJoin() {
    dkr::runtime::spectators::request_party_join(&dkr::runtime::netplay::session(), g_online_join_watching);
}
struct OnlineHostRequest {
    bool spectators = g_online_allow_spectators;

    dkr::runtime::netplay::Rules rules = dkr::runtime::netplay::rollback_policy::default_rules();
    dkr::runtime::netplay::CompatibilityManifest manifest;
    dkr::runtime::saves::OnlineSaveSeedMode save_mode;
    std::string room, name;
    std::optional<std::string> cloud_account; // Set once the pre-host check is scheduled.
    bool content_enabled = dkr::session_content::next_enabled.load();
};
std::optional<OnlineHostRequest> g_online_mod_host_request;
bool g_online_mod_watching = false;
dkr::mods::online::PreparationNotice g_online_mod_notice;
std::string g_legacy_import_status;
std::atomic<bool> g_overlay_visible{false};
// This is a one-shot navigation request, not a redraw flag. The overlay is
// drawn every presented frame while it is visible. Setting this for ordinary
// SDL events forces ImGui back onto the selected sidebar button after every
// mouse click or gamepad direction, which makes the content panel impossible
// to operate once the RT64 inspector owns the in-game UI.
std::atomic<bool> g_overlay_focus_requested{false};
std::atomic<dkr::runtime::ui::LifecycleRequest> g_lifecycle_request{dkr::runtime::ui::LifecycleRequest::None};
std::mutex g_inspector_guard;
RT64::Inspector* g_inspector = nullptr;
#if defined(DKR_IOS)
dkr::runtime::ios::UiEventQueue g_ios_ui_events;
#endif
std::atomic<int> g_overlay_page{0};
std::atomic<int> g_overlay_last_rendered_page{-1};
// Shoulder buttons exclusively own this ten-entry rail. Entries 0-7 switch
// pages immediately; Restart and Exit require an explicit A press.
std::atomic<int> g_overlay_sidebar_selection{0};
std::atomic<int> g_overlay_sidebar_action{0};
ImFont* g_font_heading = nullptr;
ImFont* g_font_title = nullptr;
ImFont* g_font_controls = nullptr;
ImFont* g_font_fps = nullptr;
std::uint64_t g_font_generation = 0;
std::array<int, 2> g_brand_logo_rects{{-1, -1}};
constexpr int kOnlineGuideVersion = 1;
int g_online_guide_acknowledged_version = 0;
bool g_online_guide_opened_this_run = false;
// The launcher has its own monotonic animation clock. Its renderer is retired
// before game handoff; the existing SDL window ownership is unchanged.
double g_launcher_animation_seconds = -1.0;

double UiAnimationSeconds() {
    return g_launcher_animation_seconds >= 0.0 ? g_launcher_animation_seconds : ImGui::GetTime();
}
bool g_online_guide_do_not_show_again = true;
bool g_online_guide_reopen_requested = false;
#if defined(DKR_IOS)
RefreshRate g_modern_refresh_mode = RefreshRate::Display;
#elif defined(__ANDROID__)
// Conservative first-use defaults only. The settings loader restores all
// existing choices, and explicit presets below disclose the quality tradeoff.
RefreshRate g_modern_refresh_mode = RefreshRate::Manual;
#else
RefreshRate g_modern_refresh_mode = RefreshRate::Display;
#endif
int g_modern_refresh_target = 60;
bool g_launcher_auto_scale = true;
int g_launcher_scale_percent = 100;
float g_launcher_scale = 1.F;
bool g_launcher_scale_dirty = false;
#if defined(DKR_IOS)
Resolution g_modern_resolution = Resolution::Original2x;
#elif defined(__ANDROID__)
Resolution g_modern_resolution = Resolution::Original2x;
#else
Resolution g_modern_resolution = Resolution::Auto;
#endif
AspectRatio g_modern_aspect = AspectRatio::Expand;
Antialiasing g_modern_antialiasing = Antialiasing::None;
#if defined(DKR_IOS)
HighPrecisionFramebuffer g_modern_high_precision_fb = HighPrecisionFramebuffer::On;
#elif defined(__ANDROID__)
HighPrecisionFramebuffer g_modern_high_precision_fb = HighPrecisionFramebuffer::Off;
#else
HighPrecisionFramebuffer g_modern_high_precision_fb = HighPrecisionFramebuffer::On;
#endif
int g_modern_downsample = 1;
#if defined(__ANDROID__)
int g_accurate_resolution_scale = 2;
#else
int g_accurate_resolution_scale = 1;
#endif
bool g_fps_overlay_enabled = false;
int g_fps_overlay_position = 1;
int g_fps_overlay_detail = 1;
bool g_fps_overlay_single_row = false;
bool g_fps_custom_frame_time = true;
bool g_fps_custom_simulation = true;
bool g_fps_custom_graphics = false;
bool g_fps_custom_vi = false;
bool g_fps_custom_interpolation = false;
bool g_fps_custom_audio = false;
bool g_fps_custom_target = true;
bool g_fps_custom_resolution = false;
ImVec4 g_fps_fill_colour{0.96F, 0.18F, 0.10F, 1.0F};
ImVec4 g_fps_outline_colour{1.0F, 0.58F, 0.04F, 1.0F};
int g_fps_font_size = 24;
bool g_crt_enabled = false;
int g_crt_filter_index = 0;
int g_crt_scale_mode = 0;
float g_crt_strength = 0.35F;
std::string g_crt_status;
std::string g_texture_pack_status;
struct TextureImportState {
    bool running = false;
    bool finished = false;
    bool succeeded = false;
    bool commit_started = false;
    bool modal_visible = false;
    float progress = 0.0F;
    std::string stage;
    std::string result;
};
std::mutex g_texture_import_mutex;
std::atomic<bool> g_texture_import_cancel_requested{false};
TextureImportState g_texture_import_state;
// Keep the worker last so it is stopped and joined before the state, cancel
// flag, and mutex it can still touch are destroyed during application exit.
std::jthread g_texture_import_worker;
char g_texture_pack_search[160]{};
int g_texture_pack_sort = static_cast<int>(dkr::runtime::texture_browser::SortMode::Priority);
int g_texture_pack_state_filter = 0;
int g_texture_pack_compatibility_filter = 0;
int g_texture_pack_type_filter = 0;
int g_texture_pack_visibility_filter = 0;
std::string g_texture_pack_manage_id;
std::string g_texture_pack_remove_id;
std::string g_texture_pack_remove_name;
// Set when an action in Track Lab (import, arm, play) switched the presentation
// profile to Modern on the player's behalf. Shown in Track Lab and Graphics,
// cleared when the player changes the profile there by hand.
std::string g_track_lab_modern_notice;
// A Track Lab "Manage" button asks the shared single-pack modal to open.
bool g_texture_pack_manage_request = false;
std::string g_track_import_status;
struct ModBrowserState {
    char search[160]{};
    int sort = 0, state = 0, compatibility = 0, visibility = 0, format = 0, duplicates = 0;
    std::string source, manage_id, remove_id, hide_id;
    std::shared_ptr<const dkr::mods::TrackCatalogView> snapshot;
    std::vector<dkr::mods::browser::Card> all;
    std::map<std::string, dkr::mods::browser::DuplicateMatch> duplicate_matches;
    std::vector<std::pair<std::string, std::string>> native_name_sources;
    // Shown cards: >= 0 indexes `all`, < 0 the native tracks (-1 is the first).
    std::vector<int> shown;
    std::string filter_key, layout_key;
    std::vector<float> row_heights;
};
std::array<ModBrowserState, 2> g_mod_browsers;
unsigned g_mod_browser_revision = 0;
int g_online_offline_section = 0;
int g_online_active_section = 0;
char g_online_player_name[25] = "Racer";
char g_online_room_name[49] = "DKR-R Grand Prix";
char g_online_invite[1024]{};
char g_online_code_entry[6]{};
char g_online_profile_name[25] = "Racer";
std::string g_discord_choice_account, g_discord_avatar_url;
bool g_profile_share_picture = true;
void DrawOlDisplayName(float, bool);
void DrawOlDisplayNameStatus(float);
void DrawOlStoreProfileName(float, bool);
bool SaveOlDisplayName(std::string_view);
bool g_online_hide_lobby_code = false;
char g_friend_code_entry[128]{};
char g_friend_search[64]{};
char g_friend_search_edit[64]{};
char g_friend_nickname[25]{};
enum class TextEntryTarget {
    None,
    LobbyName,
    OnlineProfileName,
    FriendNickname,
    TexturePackSearch,
    CustomTrackSearch,
    CustomCharacterSearch,
    HudPresetName,
    Custom,
};
char g_hud_preset_name[49]{};
TextEntryTarget g_text_entry_target = TextEntryTarget::None;
char g_text_entry_edit[4097]{};
char g_text_entry_custom[4097]{};
std::string g_text_entry_heading;
bool g_text_entry_chat = false;
std::function<void(const std::string&)> g_text_entry_accept;
std::function<void(const std::string&)> g_text_entry_cancel;
std::size_t g_text_entry_capacity = 0;
int g_text_entry_depth = 0;
int g_text_entry_frame = -1;
bool g_text_entry_lowercase = false;
bool g_text_entry_allow_empty = true;
bool g_text_entry_keyboard_pending = false;
bool g_friend_code_keyboard_pending = false;
bool g_friend_search_keyboard_pending = false;
int g_friend_invite_lifetime = 0;
int g_friend_invite_minutes = 60;
int g_friend_filter = 0;
int g_friend_sort = 0;
bool g_friend_online_notifications = true;
int g_friend_online_notification_position = 3;
std::string g_friend_action_identity;
bool g_friend_remove_pending = false;
bool g_friend_block_pending = false;
std::map<std::string, dkr::runtime::ui_notifications::FriendOnlineTransitionGate> g_friend_presence_notifications;
dkr::runtime::ui_notifications::Queue g_online_notifications;
std::set<std::uint64_t> g_seen_friend_lobby_invites;
std::optional<dkr::runtime::netplay::FriendLobbyInviteView> g_joining_friend_invite;
bool InviteNoticeArrival(const dkr::runtime::netplay::FriendLobbyInviteView&);
void RequestLobbyInvitation(std::uint64_t, const std::string&);
void DeclineLobbyInvitation(std::uint64_t, const std::string&);
void PumpInviteLauncher(bool, bool);
bool InviteUiVisible();
void DrawInviteUi(float& occupied, bool example);
void DrawInviteInbox(float);

bool g_open_host_friend_invites = false;
bool g_online_code_keyboard_pending = false;
std::atomic<bool> g_online_code_keyboard_visible{false};
std::atomic<bool> g_online_code_keyboard_cancel_requested{false};
// The frame the Online lobby panel drew the start countdown itself.
int g_online_countdown_panel_frame = -1;
int g_online_host_control = static_cast<int>(dkr::runtime::netplay::HostControlPolicy::GuidedUntilCharacterSelect);
constexpr int kDefaultHostRacers = static_cast<int>(dkr::runtime::netplay::kSupportedOnlinePlayers);
int g_online_maximum_players = kDefaultHostRacers;
int g_online_synchronization = static_cast<int>(dkr::runtime::netplay::SynchronizationMode::Rollback);
bool g_online_experimental_rollback = true;
bool g_online_automatic_backend = false;
#if defined(DKR_EXPERIMENTAL_RACE_TEST)
std::filesystem::path g_online_experimental_rom;
#if defined(DKR_EXPERIMENTAL_FULL_SCENES)
bool g_online_experimental_adventure = false;
#endif
#endif
dkr::runtime::netplay::SynchronizationMode CurrentOnlineSynchronization() {
    return dkr::runtime::netplay::rollback_policy::mode;
}
int g_online_rollback_window = dkr::runtime::netplay::rollback_policy::prediction_window;
bool g_online_automatic_delay = dkr::runtime::netplay::rollback_policy::automatic_delay;
int g_online_manual_delay = dkr::runtime::netplay::rollback_policy::input_delay;
bool g_online_record_replay = dkr::runtime::netplay::rollback_policy::record_replay;
bool g_online_development = dkr::runtime::netplay::rollback_policy::development;
// Host "Full detail" rule for the next lobby (Rules::full_detail), off by default.
bool g_online_full_detail = false;
// Host "Adventure" rule for the next lobby (Rules::adventure, JOINTVENTURE for
// 2 to 8 racers), off by default: a lobby plays Tracks unless the host picks it.
int g_sdk2_tools_key = SDL_SCANCODE_F2;
bool g_sdk2_key_capture = false, g_sdk2_tools_chord = true;
struct SdkShortcutDraft {
    int key = SDL_SCANCODE_UNKNOWN;
    bool chord = true;
    bool active = false;
    bool cancel = false;
} g_sdk2_shortcut;
std::map<SDL_JoystickID, unsigned> g_sdk2_chord_held;
bool g_online_development_consent = false;
bool g_online_development_prompted = false;
std::uint64_t g_online_development_room = 0;
int g_online_save_seed_mode = static_cast<int>(dkr::runtime::saves::OnlineSaveSeedMode::ContinuePreviousSession);
bool g_shared_online_policy_loaded = false;
int g_online_input_profile = 0;
// A local capture device name. An empty setting follows the system default.
std::string g_voice_input_device;
std::string g_online_action_status;
std::string g_online_error_notification;
std::string g_last_online_error;
bool g_online_error_was_active = false;
std::chrono::steady_clock::time_point g_online_error_started{};
dkr::runtime::netplay::OnlineFailure g_online_failure_modal{};
std::string g_online_failure_modal_message;
bool g_online_failure_modal_requested = false;
bool g_online_failure_modal_active = false;
bool g_network_overlay_enabled = false;
int g_network_overlay_position = 0;
int g_network_overlay_detail = 1;
bool g_network_overlay_single_row = false;
bool g_controller_input_overlay_enabled = false;
int g_controller_input_overlay_position = 2;
ImVec2 g_fps_overlay_extent{};
ImVec2 g_network_overlay_extent{};
std::future<dkr::runtime::support::SystemSummary> g_support_summary_future;
std::optional<dkr::runtime::support::SystemSummary> g_support_summary;
bool g_support_summary_requested = false;
std::string g_support_action_status;
bool g_patch_notes_requested = false;

constexpr int kPagePlay = 0;
constexpr int kPageGraphics = 1;
constexpr int kPageSound = 2;
constexpr int kPageControls = 3;
constexpr int kPageSaveManager = 4;
constexpr int kPageOnlineMp = 5;
constexpr int kPageModsHacks = 6;
constexpr int kPageAbout = 7;
constexpr int kPageTextures = 8;
constexpr int kPageAchievements = 9;
constexpr int kPageModLibrary = dkr::library_ui::LibraryPage;
constexpr int kMenuPageCount = dkr::library_ui::PageCount;
// Stable page IDs, explicit visual order for both pointer and controller use.
constexpr auto kSidebarOrder = dkr::library_ui::SidebarOrder;
int StepSidebarSelection(int current, int direction) {
    current = dkr::library_ui::sidebar_parent(current);
    const auto found = std::find(kSidebarOrder.begin(), kSidebarOrder.end(), current);
    const int index = found == kSidebarOrder.end() ? 0 : static_cast<int>(found - kSidebarOrder.begin());
    return kSidebarOrder[(index + direction + static_cast<int>(kSidebarOrder.size())) % kSidebarOrder.size()];
}

struct CrtFilterEntry {
    std::string label;
    std::filesystem::path path;
    bool built_in = false;
};

std::vector<CrtFilterEntry> g_crt_filters;

#ifndef DKR_RELEASE_VERSION
#define DKR_RELEASE_VERSION "development"
#endif
#ifndef DKR_NETWORK_RELEASE_VERSION
#define DKR_NETWORK_RELEASE_VERSION "development"
#endif
enum class CaptureDevice { None, Keyboard, Controller };
CaptureDevice g_capture_device = CaptureDevice::None;
int g_capture_action = -1;
bool g_capture_popup_pending = false;
bool g_capture_finished = false;
std::size_t g_selected_player = 0;
int g_controls_section = 0;
constexpr int kShortcutCaptureAction = -2;
constexpr int kAssignControllerCaptureAction = -3;
constexpr std::size_t kShortcutActionCount = static_cast<std::size_t>(dkr::runtime::input::ShortcutAction::Count);
constexpr std::array<const char*, kShortcutActionCount> kShortcutSettingNames{
    "quick_restart", "toggle_overlay", "toggle_texture_pack", "toggle_fullscreen", "recenter_gyro"};
bool g_capture_secondary_controller = false;
dkr::runtime::input::ShortcutAction g_capture_shortcut_action = dkr::runtime::input::ShortcutAction::QuickRestart;
std::array<int, 2> g_shortcut_capture_sources{dkr::runtime::input::kUnbound, dkr::runtime::input::kUnbound};
int g_shortcut_capture_count = 0;
std::chrono::steady_clock::time_point g_shortcut_capture_deadline{};
std::string g_save_manager_status;
bool g_play_offline_after_leave = false;
struct AdventureView {
    dkr::runtime::saves::SaveInfo info;
    std::optional<dkr::runtime::saves::codec::SaveImage> image;
};
struct SaveManagerViewCache {
    bool valid = false;
    std::chrono::steady_clock::time_point next_refresh{};
    std::array<AdventureView, 2> adventures{};
    std::array<dkr::runtime::saves::SaveInfo, dkr::runtime::saves::kControllerPakCount> controller_paks{};
};
SaveManagerViewCache g_save_manager_view_cache;
std::uint64_t g_save_cache_revision = 0;

void InvalidateSaveManagerViewCache() {
    g_save_manager_view_cache.valid = false;
    ++g_save_cache_revision;
}

const SaveManagerViewCache& CachedSaveManagerView() {
    static std::future<std::pair<std::uint64_t, SaveManagerViewCache>> pending;
    const auto now = std::chrono::steady_clock::now();
    if (pending.valid() && pending.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        try {
            auto result = pending.get();
            if (result.first == g_save_cache_revision)
                g_save_manager_view_cache = std::move(result.second);
        } catch (const std::exception& e) {
            g_save_manager_status = e.what();
        }
    }
    if (!pending.valid() && (!g_save_manager_view_cache.valid || now >= g_save_manager_view_cache.next_refresh)) {
        pending = std::async(std::launch::async, [generation = g_save_cache_revision] {
            namespace saves = dkr::runtime::saves;
            SaveManagerViewCache view;
            for (const bool modded : {false, true}) {
                auto& adventure = view.adventures[modded];
                adventure.info = saves::adventure_info(modded);
                saves::codec::SaveImage image;
                std::string error;
                if (adventure.info.valid && saves::load_adventure(image, error, modded))
                    adventure.image = std::move(image);
            }
            for (int port = 0; port < saves::kControllerPakCount; ++port)
                view.controller_paks[port] = saves::controller_pak_info(port);
            view.valid = true;
            view.next_refresh = std::chrono::steady_clock::now() + std::chrono::seconds(2);
            return std::pair{generation, std::move(view)};
        });
    }
    return g_save_manager_view_cache;
}

std::string g_magic_codes_status;
bool g_online_compatibility_sync_requested = false;
std::string g_controller_mapping_status;
bool g_controller_mapping_popup_pending = false;
bool g_controller_mapping_completion_saved = false;
#include "shared_save_jobs.inl"

bool HandleInputCaptureEvent(SDL_Event* event);

struct RomCatalogEntry {
    std::filesystem::path path;
    std::string label;
    std::string key;
};

constexpr ImVec4 kBackground{0.02F, 0.20F, 0.45F, 1.0F};
constexpr ImVec4 kPanel{0.025F, 0.20F, 0.43F, 1.0F};
constexpr ImVec4 kPanelSoft{0.05F, 0.34F, 0.62F, 1.0F};
constexpr ImVec4 kText{1.0F, 0.965F, 0.855F, 1.0F};
constexpr ImVec4 kMuted{0.69F, 0.79F, 0.80F, 1.0F};
constexpr ImVec4 kAccent{0.10F, 0.76F, 0.64F, 1.0F};
constexpr ImVec4 kWarm{1.0F, 0.67F, 0.08F, 1.0F};
constexpr ImVec4 kRaceRed{0.91F, 0.18F, 0.13F, 1.0F};
constexpr ImVec4 kRaceBlue{0.04F, 0.43F, 0.63F, 1.0F};
constexpr ImVec4 kCream{1.0F, 0.94F, 0.76F, 1.0F};
// One visual shell for startup and the in-game menu. The backdrop remains
// surface-specific; panel readability and borders must not drift apart.
constexpr ImVec4 kMenuNavSurface{9.F / 255.F, 31.F / 255.F, 45.F / 255.F, .97F};
constexpr ImVec4 kMenuNavBorder{1.F, 186.F / 255.F, 35.F / 255.F, 1.F};
constexpr ImVec4 kMenuContentSurface{9.F / 255.F, 24.F / 255.F, 35.F / 255.F, 1.F};
constexpr ImVec4 kMenuContentBorder{18.F / 255.F, 141.F / 255.F, 134.F / 255.F, 1.F};

#include "launcher/runtime_ui_paddock.inl"
int PinnedLayoutStep();
int LibraryLayoutStep();

// Both the launcher and the race menu draw their heading and tabs in the
// outer panel. Only the part below those controls may consume wheel or
// directional scrolling. Each section owns a separate ImGui scroll position.
class PageScrollBody {
    float& width_;
    const float outer_;
    bool active_ = false;

  public:
    PageScrollBody(const char* page, int section, float& width, bool enabled = true) : width_(width), outer_(width) {
        // EndChild advances the parent by its own item spacing. Leaving too
        // little room here also triggers the shared page's end padding.
        const float clearance = std::max(10.F, ImGui::GetStyle().ItemSpacing.y + 2.F);
        const float height = ImGui::GetContentRegionAvail().y - clearance;
        // If the tabs alone fill the screen, retain scrolling as an escape
        // hatch for tiny windows and oversized translated text.
        if (!enabled || height < 108.F)
            return;
        active_ = true;
        ImGui::PushID(section);
        ImGui::BeginChild(page, {width, height}, false, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NavFlattened);
        width_ = std::max(1.F, width - ImGui::GetStyle().ScrollbarSize - 3.F);
        ImGui::PushItemWidth(width_);
        ImGui::PushTextWrapPos(width_);
    }
    PageScrollBody(const PageScrollBody&) = delete;
    PageScrollBody& operator=(const PageScrollBody&) = delete;
    void finish() {
        if (!active_)
            return;
        const int step = std::max(PinnedLayoutStep(), LibraryLayoutStep());
        if (step >= 0) {
            const auto* panel = ImGui::GetCurrentWindow();
            const auto* parent = panel->ParentWindow;
            const auto maximum = ImGui::GetScrollMaxY();
            std::fprintf(stderr, "[pinned-panel] step=%d top=%.0f parent=%.0f parent-max=%.0f scroll=%.0f max=%.0f\n",
                         step, panel->Pos.y, parent->Scroll.y, parent->ScrollMax.y, ImGui::GetScrollY(), maximum);
            ImGui::SetScrollY(step % 2 ? maximum : 0.F);
        }
        ImGui::PopTextWrapPos();
        ImGui::PopItemWidth();
        ImGui::EndChild();
        ImGui::PopID();
        width_ = outer_;
        active_ = false;
    }
    ~PageScrollBody() {
        finish();
    }
};
#include "localisation/literal_ui.inl"
#include "localisation/font_ui.inl"

// A page asks the launcher or overlay to show another page (-1: none).
int g_page_navigation_request = -1;

std::string PathUtf8(const std::filesystem::path& path) {
    const auto value = path.u8string();
    return {value.begin(), value.end()};
}

std::filesystem::path RuntimeAssetPath(const std::filesystem::path& relative) {
#if defined(_WIN32)
    if (!dkr::runtime::portable::application_directory().empty()) {
        const auto candidate = dkr::runtime::portable::application_directory() / relative;
        std::error_code error;
        if (std::filesystem::is_regular_file(candidate, error))
            return candidate;
    }
#endif
    if (char* base = SDL_GetBasePath(); base != nullptr) {
        const std::filesystem::path candidate = std::filesystem::path(base) / relative;
        SDL_free(base);
        std::error_code error;
        if (std::filesystem::is_regular_file(candidate, error)) {
            return candidate;
        }
    }
    const std::filesystem::path candidate = std::filesystem::current_path() / relative;
    std::error_code error;
    return std::filesystem::is_regular_file(candidate, error) ? candidate : std::filesystem::path{};
}

std::array<std::filesystem::path, 2> BrandLogoPaths() {
    return {
        RuntimeAssetPath("assets/ui/Icons/DKR-R-Spinning-Icon.png"),
        RuntimeAssetPath("assets/ui/Icons/DKR-R-Short-Logo.png"),
    };
}

std::filesystem::path LauncherBackgroundPath() {
    return RuntimeAssetPath("assets/ui/Backgrounds/DKR-R-Launcher-Background.png");
}

struct LauncherBackgroundTexture {
    SDL_Texture* texture = nullptr;
    SDL_Texture* mirrored = nullptr;
    SDL_Surface* source = nullptr;
    std::array<SDL_Texture*, 2> scaled{};
    int attempted_width = 0;
    int attempted_height = 0;
    std::uint64_t cache_rebuilds = 0;
    std::uint64_t tiles_submitted = 0;
    int width = 0;
    int height = 0;
};

SDL_Texture* MirroredBackgroundTexture(SDL_Renderer* renderer, SDL_Surface* source) {
    SDL_Surface* mirror = SDL_CreateRGBSurfaceWithFormat(0, source->w, source->h, 32, SDL_PIXELFORMAT_RGBA32);
    if (mirror == nullptr)
        return nullptr;
    for (int y = 0; y < source->h; ++y) {
        const auto* input = static_cast<const Uint32*>(source->pixels) + y * (source->pitch / 4);
        auto* output = static_cast<Uint32*>(mirror->pixels) + y * (mirror->pitch / 4);
        std::reverse_copy(input, input + source->w, output);
    }
    SDL_Texture* texture = SDL_CreateTextureFromSurface(renderer, mirror);
    if (texture != nullptr)
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE);
    SDL_FreeSurface(mirror);
    return texture;
}

void ReleaseLauncherBackground(LauncherBackgroundTexture& background) {
    for (SDL_Texture* texture : background.scaled) {
        if (texture != nullptr)
            SDL_DestroyTexture(texture);
    }
    if (background.mirrored != nullptr)
        SDL_DestroyTexture(background.mirrored);
    if (background.texture != nullptr)
        SDL_DestroyTexture(background.texture);
    if (background.source != nullptr)
        SDL_FreeSurface(background.source);
    background = {};
}

void PrepareLauncherBackground(LauncherBackgroundTexture& background, SDL_Renderer* renderer, int width, int height) {
    if (background.source == nullptr || width <= 0 || height <= 0 ||
        (width == background.attempted_width && height == background.attempted_height))
        return;
    background.attempted_width = width;
    background.attempted_height = height;
    // Bound memory on huge/docked displays. The original-size positive-UV
    // textures remain a safe fallback; never retry a failed allocation per frame.
    for (SDL_Texture*& texture : background.scaled) {
        if (texture != nullptr)
            SDL_DestroyTexture(texture);
        texture = nullptr;
    }
    if (static_cast<std::uint64_t>(width) * height > 16U * 1024U * 1024U)
        return;
    SDL_Surface* scaled = SDL_CreateRGBSurfaceWithFormat(0, width, height, 32, SDL_PIXELFORMAT_RGBA32);
    if (scaled == nullptr)
        return;
    if (SDL_BlitScaled(background.source, nullptr, scaled, nullptr) == 0) {
        background.scaled[0] = SDL_CreateTextureFromSurface(renderer, scaled);
        background.scaled[1] = MirroredBackgroundTexture(renderer, scaled);
        if (background.scaled[0] != nullptr && background.scaled[1] != nullptr) {
            SDL_SetTextureBlendMode(background.scaled[0], SDL_BLENDMODE_NONE);
            ++background.cache_rebuilds;
        } else {
            for (SDL_Texture*& texture : background.scaled) {
                if (texture != nullptr)
                    SDL_DestroyTexture(texture);
                texture = nullptr;
            }
        }
    }
    SDL_FreeSurface(scaled);
}

LauncherBackgroundTexture
LoadLauncherBackground(SDL_Renderer* renderer, bool software_return = false,
                       dkr::launcher_themes::Theme theme = dkr::launcher_themes::Theme::Original) {
    LauncherBackgroundTexture result{};
    if (renderer == nullptr)
        return result;

    const std::filesystem::path path = LauncherBackgroundPath();
    if (path.empty()) {
        std::fprintf(stderr, "[boot][ui] DKR-R launcher background was not found beside the runtime\n");
        return result;
    }

    int channels = 0;
    stbi_uc* pixels = stbi_load(PathUtf8(path).c_str(), &result.width, &result.height, &channels, STBI_rgb_alpha);
    if (pixels == nullptr || result.width <= 0 || result.height <= 0) {
        std::fprintf(stderr, "[boot][ui] launcher background could not be loaded: %s\n",
                     stbi_failure_reason() != nullptr ? stbi_failure_reason() : "unknown image error");
        if (pixels != nullptr)
            stbi_image_free(pixels);
        result.width = 0;
        result.height = 0;
        return result;
    }

    dkr::launcher_themes::tint(
        std::span<unsigned char>(pixels, std::size_t(result.width) * std::size_t(result.height) * 4), result.width,
        result.height, theme);
    result.texture =
        SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, result.width, result.height);
    if (result.texture == nullptr ||
        SDL_UpdateTexture(result.texture, nullptr, pixels, result.width * STBI_rgb_alpha) != 0) {
        std::fprintf(stderr, "[boot][ui] launcher background texture creation failed: %s\n", SDL_GetError());
        if (result.texture != nullptr)
            SDL_DestroyTexture(result.texture);
        result.texture = nullptr;
        result.width = 0;
        result.height = 0;
    } else {
        SDL_SetTextureBlendMode(result.texture, SDL_BLENDMODE_NONE);
#if !defined(__linux__)
        if (software_return) {
#endif
            result.source = SDL_CreateRGBSurfaceWithFormat(0, result.width, result.height, 32, SDL_PIXELFORMAT_RGBA32);
            if (result.source != nullptr) {
                for (int y = 0; y < result.height; ++y) {
                    std::memcpy(static_cast<Uint8*>(result.source->pixels) + y * result.source->pitch,
                                pixels + static_cast<std::size_t>(y) * result.width * 4U,
                                static_cast<std::size_t>(result.width) * 4U);
                }
                SDL_SetSurfaceBlendMode(result.source, SDL_BLENDMODE_NONE);
                result.mirrored = MirroredBackgroundTexture(renderer, result.source);
            }
#if !defined(__linux__)
        }
#endif
    }
    stbi_image_free(pixels);
    return result;
}

void RefreshCrtFilters() {
    static constexpr std::array<std::pair<const char*, const char*>, 6> built_ins{{
        {"Soft scanlines", "scanlines-soft.png"},
        {"Shadow mask", "shadow-mask.png"},
        {"Aperture grille", "aperture-grille.png"},
        {"Perfect CRT 240p Bright", "Perfect_CRT-240p-BRT.png"},
        {"Perfect CRT 240p", "Perfect_CRT-240p.png"},
        {"Perfect CRT", "Perfect_CRT.png"},
    }};
    g_crt_filters.clear();
    for (const auto& [label, file] : built_ins) {
        g_crt_filters.push_back({label, RuntimeAssetPath(std::filesystem::path("assets/filters") / file), true});
    }

    const std::filesystem::path custom_directory = g_config_directory / "filters";
    std::error_code error;
    std::filesystem::create_directories(custom_directory, error);
    std::vector<std::filesystem::path> custom_paths;
    if (!error) {
        for (const auto& entry : std::filesystem::directory_iterator(custom_directory, error)) {
            if (error)
                break;
            if (!entry.is_regular_file(error))
                continue;
            std::string extension = entry.path().extension().string();
            std::transform(extension.begin(), extension.end(), extension.begin(),
                           [](unsigned char value) { return static_cast<char>(std::tolower(value)); });
            if (extension == ".png")
                custom_paths.push_back(entry.path());
        }
    }
    std::sort(custom_paths.begin(), custom_paths.end());
    for (const auto& path : custom_paths) {
        g_crt_filters.push_back({path.stem().string() + " (Custom)", path, false});
    }
    if (g_crt_filters.empty()) {
        g_crt_filter_index = 0;
    } else {
        g_crt_filter_index = std::clamp(g_crt_filter_index, 0, static_cast<int>(g_crt_filters.size()) - 1);
    }
}

void LoadBrandLogoIntoAtlas() {
    g_brand_logo_rects = {{-1, -1}};
    g_race_button_pattern_rect = -1;
    struct LoadedLogo {
        stbi_uc* pixels = nullptr;
        int width = 0;
        int height = 0;
        int rect_index = -1;
    };
    std::array<LoadedLogo, 2> logos{};
    const auto paths = BrandLogoPaths();
    ImFontAtlas* atlas = ImGui::GetIO().Fonts;
    atlas->TexDesiredWidth = std::max(atlas->TexDesiredWidth, kRaceButtonAtlasWidth);
    for (std::size_t index = 0; index < logos.size(); ++index) {
        if (paths[index].empty())
            continue;
        int channels = 0;
        logos[index].pixels = stbi_load(PathUtf8(paths[index]).c_str(), &logos[index].width, &logos[index].height,
                                        &channels, STBI_rgb_alpha);
        if (logos[index].pixels == nullptr || logos[index].width <= 0 || logos[index].height <= 0) {
            std::fprintf(stderr, "[boot][ui] launcher logo face %zu could not be loaded: %s\n", index,
                         stbi_failure_reason() != nullptr ? stbi_failure_reason() : "unknown image error");
            if (logos[index].pixels != nullptr) {
                stbi_image_free(logos[index].pixels);
                logos[index].pixels = nullptr;
            }
            continue;
        }
        logos[index].rect_index = atlas->AddCustomRectRegular(logos[index].width, logos[index].height);
    }
    const int corner_rect_index =
        atlas->AddCustomRectRegular(dkr::launcher_themes::ArtWidth, dkr::launcher_themes::ArtHeight);
    const int pattern_rect_index = atlas->AddCustomRectRegular(kRaceButtonPatternWidth, kRaceButtonPatternHeight);

    unsigned char* pixels = nullptr;
    int atlas_width = 0;
    int atlas_height = 0;
    atlas->GetTexDataAsRGBA32(&pixels, &atlas_width, &atlas_height);
    for (std::size_t index = 0; index < logos.size(); ++index) {
        LoadedLogo& logo = logos[index];
        ImFontAtlasCustomRect* rect = logo.rect_index >= 0 ? atlas->GetCustomRectByIndex(logo.rect_index) : nullptr;
        const bool fits = pixels != nullptr && logo.pixels != nullptr && rect != nullptr && rect->IsPacked() &&
                          rect->X + rect->Width <= atlas_width && rect->Y + rect->Height <= atlas_height;
        if (!fits) {
            if (logo.pixels != nullptr) {
                std::fprintf(stderr, "[boot][ui] launcher logo face %zu would not fit the font atlas\n", index);
            }
        } else {
            for (int row = 0; row < logo.height; ++row) {
                const auto* source_row = logo.pixels + static_cast<std::size_t>(row) * logo.width * 4U;
                auto* destination_row = pixels + (static_cast<std::size_t>(rect->Y + row) * atlas_width + rect->X) * 4U;
                std::memcpy(destination_row, source_row, static_cast<std::size_t>(logo.width) * 4U);
            }
            g_brand_logo_rects[index] = logo.rect_index;
        }
        if (logo.pixels != nullptr)
            stbi_image_free(logo.pixels);
    }
    ImFontAtlasCustomRect* pattern =
        pattern_rect_index >= 0 ? atlas->GetCustomRectByIndex(pattern_rect_index) : nullptr;
    const bool pattern_fits = pixels != nullptr && pattern != nullptr && pattern->IsPacked() &&
                              pattern->X + pattern->Width <= atlas_width &&
                              pattern->Y + pattern->Height <= atlas_height;
    if (pattern_fits) {
        dkr::launcher_themes::fill_button_patterns(pixels, atlas_width, pattern->X, pattern->Y);
        std::fprintf(stderr, "[ui][button-patterns] cached seasonal tiles=20\n");
        g_race_button_pattern_rect = pattern_rect_index;
    } else {
        std::fprintf(stderr, "[boot][ui] racing button pattern would not fit the font atlas\n");
    }
    dkr::launcher_themes::fill_corner_atlas(atlas, pixels, atlas_width, corner_rect_index);
    atlas->TexPixelsUseColors = true;
}

std::filesystem::path SettingsPath() {
    return g_config_directory / "dkr-port-settings.ini";
}

std::filesystem::path LastRomPath() {
    return g_config_directory / "last-rom.txt";
}

std::filesystem::path RomCatalogPath() {
    return g_config_directory / "rom-catalog.txt";
}

bool ReplaceSettingsFile(const std::filesystem::path& temporary, const std::filesystem::path& destination) {
#if defined(_WIN32)
    return MoveFileExW(temporary.c_str(), destination.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
    std::error_code error;
    std::filesystem::rename(temporary, destination, error);
    return !error;
#endif
}

void ApplyStyle() {
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 0.0F;
    style.ChildRounding = 18.0F;
    style.FrameRounding = 12.0F;
    style.PopupRounding = 16.0F;
    style.ScrollbarRounding = 12.0F;
    style.GrabRounding = 12.0F;
    style.WindowPadding = {0.0F, 0.0F};
    style.FramePadding = {16.0F, 11.0F};
    style.ItemSpacing = {12.0F, 13.0F};
    style.WindowBorderSize = 0.0F;
    style.ChildBorderSize = 2.0F;
    style.FrameBorderSize = 1.0F;
    style.Colors[ImGuiCol_WindowBg] = kBackground;
    style.Colors[ImGuiCol_ChildBg] = kPanel;
    style.Colors[ImGuiCol_Border] = {0.16F, 0.42F, 0.44F, 1.0F};
    style.Colors[ImGuiCol_Text] = kText;
    style.Colors[ImGuiCol_TextDisabled] = kMuted;
    style.Colors[ImGuiCol_FrameBg] = kPanelSoft;
    style.Colors[ImGuiCol_FrameBgHovered] = {0.09F, 0.28F, 0.33F, 1.0F};
    style.Colors[ImGuiCol_FrameBgActive] = {0.10F, 0.36F, 0.38F, 1.0F};
    style.Colors[ImGuiCol_Button] = kRaceBlue;
    style.Colors[ImGuiCol_ButtonHovered] = {0.98F, 0.43F, 0.08F, 1.0F};
    style.Colors[ImGuiCol_ButtonActive] = kRaceRed;
    style.Colors[ImGuiCol_CheckMark] = kAccent;
    style.Colors[ImGuiCol_SliderGrab] = kWarm;
    style.Colors[ImGuiCol_SliderGrabActive] = kRaceRed;
    style.Colors[ImGuiCol_Header] = {0.04F, 0.38F, 0.43F, 1.0F};
    style.Colors[ImGuiCol_HeaderHovered] = {0.98F, 0.43F, 0.08F, 1.0F};
    style.Colors[ImGuiCol_HeaderActive] = kRaceRed;
    style.Colors[ImGuiCol_Separator] = {0.95F, 0.55F, 0.08F, 0.75F};
    // Controller navigation must read as a deliberate selection, even over
    // the blue half of the racing backdrop. Warm yellow is shared with the
    // start lights and remains distinct from every card and button colour.
    style.Colors[ImGuiCol_NavHighlight] = {1.0F, 0.82F, 0.12F, 1.0F};
}

constexpr int kLauncherMaxPercent = 300;
float LauncherDpiScale(SDL_Window* window) {
#ifdef _WIN32
    SDL_SysWMinfo info{};
    SDL_VERSION(&info.version);
    if (window && SDL_GetWindowWMInfo(window, &info) && info.subsystem == SDL_SYSWM_WINDOWS) {
        using QueryDpi = UINT(WINAPI*)(HWND);
        static const auto query =
            reinterpret_cast<QueryDpi>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow"));
        if (query)
            return std::max(1.F, static_cast<float>(query(info.info.win.window)) / 96.F);
    }
#else
    (void)window;
#endif
    return 1.F;
}

void LoadLauncherFonts(SDL_Window* launcher = nullptr) {
    const auto localisation_started = std::chrono::steady_clock::now();
    ++g_font_generation;
    ImGuiIO& io = ImGui::GetIO();
    static constexpr ImWchar kLauncherGlyphRanges[] = {
        0x0020,
        0x00FF, // Basic Latin and Latin-1 Supplement.
        0,
    };
    static constexpr ImWchar kLauncherNonDigitGlyphRanges[] = {
        0x0020, 0x002F, 0x003A, 0x00FF, 0,
    };
    static constexpr ImWchar kJumpmanDigitGlyphRanges[] = {
        0x0030,
        0x0039,
        0,
    };

    const auto merge_fallback = [&](float size, const ImWchar* ranges) {
        ImFontConfig fallback_config{};
        fallback_config.MergeMode = true;
        fallback_config.PixelSnapH = true;
        fallback_config.OversampleH = 1;
        fallback_config.OversampleV = 1;
        fallback_config.SizePixels = size;
        fallback_config.RasterizerMultiply = 1.35F;
        fallback_config.GlyphRanges = ranges;
        io.Fonts->AddFontDefault(&fallback_config);
    };
    const auto merge_jumpman_digits = [&](float size) -> bool {
        // Jumpman's glyphs occupy substantially less of their em square than
        // Racing Banana. Merge them from a larger source size so digits have
        // the same visual cap height as the surrounding launcher text.
        constexpr float kJumpmanVisualScale = 1.42F;
        ImFontConfig config{};
        config.FontDataOwnedByAtlas = false;
        config.MergeMode = true;
        config.PixelSnapH = true;
        config.OversampleH = 2;
        config.OversampleV = 2;
        config.GlyphRanges = kJumpmanDigitGlyphRanges;
        return io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(dkr_jumpman_font),
                                              static_cast<int>(dkr_jumpman_font_size), size * kJumpmanVisualScale,
                                              &config, kJumpmanDigitGlyphRanges) != nullptr;
    };
    const auto add_racing_font = [&](float size) -> ImFont* {
        ImFontConfig config{};
        config.FontDataOwnedByAtlas = false;
        config.OversampleH = 2;
        config.OversampleV = 2;
        config.GlyphRanges = kLauncherNonDigitGlyphRanges;
        ImFont* font = io.Fonts->AddFontFromMemoryTTF(const_cast<char*>(dkr_racing_banana_font),
                                                      static_cast<int>(dkr_racing_banana_font_size), size, &config,
                                                      kLauncherNonDigitGlyphRanges);
        if (font != nullptr) {
            if (!merge_jumpman_digits(size)) {
                merge_fallback(size, kJumpmanDigitGlyphRanges);
            }
            merge_fallback(size, kLauncherNonDigitGlyphRanges);
        }
        return font;
    };

    // Controls retain the highly legible default face for words and symbols,
    // while Jumpman owns every digit. Building the base without 0-9 is
    // important because ImGui deliberately refuses to overwrite an existing
    // glyph during a MergeMode font addition.
    ImFontConfig control_config{};
    control_config.SizePixels = 21.0F;
    control_config.OversampleH = 2;
    control_config.OversampleV = 2;
    control_config.PixelSnapH = true;
    control_config.RasterizerMultiply = 1.20F;
    control_config.GlyphRanges = kLauncherNonDigitGlyphRanges;
    g_font_controls = io.Fonts->AddFontDefault(&control_config);
    if (g_font_controls != nullptr && !merge_jumpman_digits(21.0F)) {
        merge_fallback(21.0F, kJumpmanDigitGlyphRanges);
    }

    ImFont* body_font = add_racing_font(19.0F);
    if (body_font == nullptr) {
        ImFontConfig fallback_config{};
        fallback_config.SizePixels = 19.0F;
        fallback_config.GlyphRanges = kLauncherNonDigitGlyphRanges;
        body_font = io.Fonts->AddFontDefault(&fallback_config);
        if (body_font != nullptr && !merge_jumpman_digits(19.0F)) {
            merge_fallback(19.0F, kJumpmanDigitGlyphRanges);
        }
        std::fprintf(stderr, "[boot][ui] Racing Banana body font could not be loaded; using fallback\n");
    }
    io.FontDefault = body_font;
    if (g_font_controls == nullptr) {
        g_font_controls = body_font;
    }
    for (std::size_t index = 0U; index < kPaddockSignSizes.size(); ++index) {
        g_paddock_sign[index] = add_racing_font(kPaddockSignSizes[index]);
    }
    LoadPaddockReadingFonts(io.Fonts);
    LoadPaddockMonoFonts(io.Fonts);

    const auto add_jumpman_font = [&](float size) -> ImFont* {
        ImFontConfig config{};
        config.FontDataOwnedByAtlas = false;
        config.OversampleH = 2;
        config.OversampleV = 2;
        config.GlyphRanges = kLauncherGlyphRanges;
        ImFont* font = io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(dkr_jumpman_font),
                                                      static_cast<int>(dkr_jumpman_font_size), size, &config,
                                                      kLauncherGlyphRanges);
        if (font != nullptr) {
            merge_fallback(size, kLauncherGlyphRanges);
        }
        return font;
    };
    g_font_heading = add_jumpman_font(58.0F);
    g_font_title = add_jumpman_font(68.0F);
    g_font_fps = add_jumpman_font(24.0F);
    if (g_font_heading == nullptr || g_font_title == nullptr) {
        std::fprintf(stderr, "[boot][ui] Jumpman heading font could not be loaded; using body font\n");
        g_font_heading = body_font;
        g_font_title = body_font;
    }
    if (g_font_fps == nullptr) {
        g_font_fps = g_font_controls != nullptr ? g_font_controls : body_font;
    }
#ifdef _WIN32
    // Extra glyph resolution without changing logical advances, HUD sizes or pointer coordinates.
    if (launcher && LauncherDpiScale(launcher) > 1.F) {
        for (auto& face : io.Fonts->ConfigData) {
            face.RasterizerDensity = 2.F;
            face.OversampleH = face.OversampleV = 1;
        }
    }
#else
    (void)launcher;
#endif
    MergeLocalisationFonts(io.Fonts);
    LoadBrandLogoIntoAtlas();
    std::fprintf(
        stderr, "[ui][localisation] language=%s fonts=%d atlas=%dx%d build_ms=%.1f\n",
        dkr::localisation::active().data(), io.Fonts->Fonts.Size, io.Fonts->TexWidth, io.Fonts->TexHeight,
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - localisation_started).count());
#if defined(__ANDROID__) || defined(DKR_IOS)
    dkr::runtime::mobile::install_context();
#endif
}

class ControlFontScope {
  public:
    explicit ControlFontScope(bool pad_popup = false)
        : font_pushed_(g_font_controls != nullptr), padding_pushed_(pad_popup) {
        if (font_pushed_) {
            ImGui::PushFont(g_font_controls);
        }
        if (padding_pushed_) {
            // WindowPadding is sampled when BeginCombo creates its popup; it
            // does not disturb the already-open launcher card. This leaves a
            // comfortable cap above the first row and below the last row.
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0F, 12.0F));
        }
    }

    ~ControlFontScope() {
        if (padding_pushed_) {
            ImGui::PopStyleVar();
        }
        if (font_pushed_) {
            ImGui::PopFont();
        }
    }

    ControlFontScope(const ControlFontScope&) = delete;
    ControlFontScope& operator=(const ControlFontScope&) = delete;

  private:
    bool font_pushed_ = false;
    bool padding_pushed_ = false;
};

bool ControlCombo(const char* label, int* current_item, const char* items_separated_by_zeros,
                  int popup_max_height_in_items = -1) {
    const ControlFontScope scope(true);
    return ImGui::Combo(label, current_item, items_separated_by_zeros, popup_max_height_in_items);
}

bool ControlCombo(const char* label, int* current_item, bool (*items_getter)(void*, int, const char**), void* data,
                  int items_count, int popup_max_height_in_items = -1) {
    const ControlFontScope scope(true);
    return ImGui::Combo(label, current_item, items_getter, data, items_count, popup_max_height_in_items);
}

bool ControlSliderInt(const char* label, int* value, int minimum, int maximum, const char* format = "%d",
                      ImGuiSliderFlags flags = ImGuiSliderFlags_None) {
    const ControlFontScope scope;
    return ImGui::SliderInt(label, value, minimum, maximum, format, flags);
}

void PushHeadingFont(bool title = false) {
    ImFont* font = title ? g_font_title : g_font_heading;
    if (font != nullptr) {
        ImGui::PushFont(font);
    }
}

void PopHeadingFont(bool title = false) {
    if ((title ? g_font_title : g_font_heading) != nullptr) {
        ImGui::PopFont();
    }
}

#include "localisation/tracked_text_ui.inl"

void DrawPageHeading(const char* text, bool title = false, float size_override = 0.0F) {
    text = dkr::localisation::source(text ? text : "").data();
    ImFont* font = title ? g_font_title : g_font_heading;
    if (font == nullptr || text == nullptr) {
        ImGui::TextUnformatted(text != nullptr ? text : "");
        return;
    }
    const ImVec2 position = ImGui::GetCursorScreenPos();
    const float available_width = std::max(ImGui::GetContentRegionAvail().x, 1.0F);
    float size = size_override > 0.0F ? size_override : font->FontSize;
#if defined(__ANDROID__) || defined(DKR_IOS)
    size = std::min(size, 36.0F);
#endif
    float tracking = size * (title ? 0.03F : 0.04F);
    float width = TrackedTextWidth(font, size, text, tracking);
    if (width > available_width) {
        const float fit = std::clamp(available_width / width, 0.62F, 1.0F);
        size *= fit;
        tracking *= fit;
        width = TrackedTextWidth(font, size, text, tracking);
    }
    const ImVec2 extent = font->CalcTextSizeA(size, FLT_MAX, 0.0F, text);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float outline = std::clamp(size * 0.055F, 2.0F, 4.0F);
    const ImU32 orange = ImGui::ColorConvertFloat4ToU32(kWarm);
    const ImU32 red = ImGui::ColorConvertFloat4ToU32(kRaceRed);
    constexpr std::array<ImVec2, 8> directions{{
        {-1.0F, 0.0F},
        {1.0F, 0.0F},
        {0.0F, -1.0F},
        {0.0F, 1.0F},
        {-0.72F, -0.72F},
        {0.72F, -0.72F},
        {-0.72F, 0.72F},
        {0.72F, 0.72F},
    }};
    for (const ImVec2 direction : directions) {
        AddTrackedText(draw, font, size, {position.x + direction.x * outline, position.y + direction.y * outline},
                       orange, text, tracking);
    }
    AddTrackedText(draw, font, size, position, red, text, tracking);
    ImGui::Dummy({std::min(width, available_width), extent.y + outline + 2.0F});
}

// Keep the first tab at the same offset even when a page has no actions.
// Stacked actions on narrow layouts may extend the header.
void FinishPageHeader(ImVec2 origin, float bottom) {
    ImGui::SetCursorScreenPos(origin);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0.F, 0.F});
    ImGui::Dummy({0.F, std::max(64.F, bottom - origin.y) + 10.F});
    ImGui::PopStyleVar();
}

void PaintPageAction(const PaddockPress& press, bool warm) {
    PaddockPanelStyle panel;
    panel.radii = {8.F, 16.F, 8.F, 8.F};
    panel.fill =
        PaddockMix(PaddockRgb(warm ? 0xB94B1A : 0x086D91), PaddockRgb(warm ? 0xD65B1E : 0x0785A6), press.hover);
    panel.border = PaddockMix(PaddockRgb(warm ? 0xFFD06B : 0x4DD9E7), PaddockRgb(0xFFE39C), press.hover);
    panel.border_width = 2.F;
    panel.drop = PaddockRgb(warm ? 0x5E240F : 0x033851);
    panel.drop_offset = 3.F;
    panel.highlight = PaddockRgb(0xFFFFFF, 38U);
    panel.highlight_width = 2.F;
    PaddockPanel(ImGui::GetWindowDrawList(), press.min, press.max, panel);
}

bool PageHeaderButton(const char* label, float width, float height = 44.F, const char* hint = nullptr,
                      bool disabled = false) {
    const auto caption = dkr::localisation::label(label);
    const char* start = caption.c_str();
    const std::string_view text(start, static_cast<std::size_t>(PaddockLabelEnd(start) - start));
    ImGui::BeginDisabled(disabled);
    const auto press = PaddockBeginPress(start, {width, height});
    PaintPageAction(press, text == "?");
    const float room = std::max(1.F, width - 14.F);
    auto type = PaddockSign(text == "?" ? 22.F : 16.F, 1.F);
    if (PaddockMeasure(type, text) > room)
        type = PaddockReading(14.F, true, 1.2F);
    const auto shown = PaddockEllipsize(type, text, room);
    const ImVec2 at{press.min.x + std::round((width - PaddockMeasure(type, shown)) * .5F),
                    press.min.y + std::round((height - type.line) * .5F)};
    auto* draw = ImGui::GetWindowDrawList();
    PaddockDrawRun(draw, type, {at.x, at.y + 2.F}, PaddockCol(0x000000, 70U), shown.data(),
                   shown.data() + shown.size());
    PaddockDrawRun(draw, type, at, PaddockCol(0xFFF6DA), shown.data(), shown.data() + shown.size());
    PaddockEndPress(press, 9.F);
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) || press.focused) {
        if (hint)
            ImGui::SetTooltip("%s", dkr::localisation::source(hint).data());
        else if (shown != text)
            ImGui::SetTooltip("%s", std::string(text).c_str());
    }
    return press.pressed;
}

void RememberModernGraphics(const GraphicsConfig& config) {
    g_modern_resolution = config.res_option;
    g_modern_aspect = config.ar_option == AspectRatio::Original ? AspectRatio::Original : AspectRatio::Expand;
    g_modern_antialiasing = config.msaa_option;
    g_modern_high_precision_fb = config.hpfb_option;
    g_modern_downsample = std::clamp(config.ds_option, 1, 8);
    if (config.rr_option == RefreshRate::Display || config.rr_option == RefreshRate::Manual) {
        g_modern_refresh_mode = config.rr_option;
        g_modern_refresh_target = dkr::runtime::enhancements::clamp_presentation_rate(config.rr_manual_value);
    }
}

void ApplyProfileGraphics(GraphicsConfig& config, dkr::runtime::enhancements::PresentationProfile profile) {
    if (profile == dkr::runtime::enhancements::PresentationProfile::Modern &&
        !dkr::runtime::software_renderer::accurate_required()) {
        config.res_option = g_modern_resolution;
        config.ar_option = g_modern_aspect;
        config.msaa_option = g_modern_antialiasing;
        config.hpfb_option = g_modern_high_precision_fb;
        config.hr_option = HUDRatioMode::Original;
        config.ds_option = g_modern_downsample;
        config.rr_option = g_modern_refresh_mode;
        config.rr_manual_value = g_modern_refresh_target;
        return;
    }

    // Accurate is enforced again inside the renderer. These launcher values
    // make the effective state explicit and ensure stale Modern preferences do
    // not leak into a pre-launch configuration snapshot.
    config.ar_option = AspectRatio::Original;
    config.msaa_option = Antialiasing::None;
    config.hpfb_option = HighPrecisionFramebuffer::Auto;
    config.hr_option = HUDRatioMode::Original;
    config.rr_option = RefreshRate::Original;
    config.rr_manual_value = 30;
#if defined(__ANDROID__)
    // Accurate retains original timing/HUD, not desktop-resolution GPU cost.
    dkr::runtime::mobile_graphics::apply_accurate_budget(config);
#endif
    config.res_option = Resolution::Original;
    // Carry the fixed scale through the same render-config updates as Modern.
    // Accurate treats this as internal resolution with no downsampling.
    namespace software = dkr::runtime::software_renderer;
    switch (software::requested.load()) {
    case software::Mode::CpuOnly:
        config.ds_option = software::clamp_cpu_scale(software::cpu_scale.load());
        break;
    case software::Mode::GpuAssisted:
        config.ds_option = software::clamp_assisted_scale(software::assisted_scale.load());
        break;
    default:
        config.ds_option = g_accurate_resolution_scale;
        break;
    }
}

// The Sound page's volumes: Master, then the four-part island mix. A muted
// channel plays at 0 while its level is kept for the slider and the settings
// file (sound_muted), so unmuting brings it straight back.
constexpr std::size_t kSoundChannelCount = 5U;
std::array<bool, kSoundChannelCount> g_sound_muted{};
std::array<float, kSoundChannelCount> g_sound_kept_level{1.0F, 1.0F, 1.0F, 1.0F, 1.0F};
// The last hand-made EQ curve in whole dB, kept so trying a preset never
// loses it (eq_custom).
std::optional<std::array<int, 3>> g_eq_custom;

float SoundChannelVolume(std::size_t channel) {
    switch (channel) {
    case 0:
        return dkr::runtime::platform::master_volume();
    case 1:
        return dkr::runtime::audio::music_volume();
    case 2:
        return dkr::runtime::audio::sound_effects_volume();
    case 3:
        return dkr::runtime::audio::vehicle_volume();
    default:
        return dkr::runtime::audio::nature_volume();
    }
}

void SetSoundChannelVolume(std::size_t channel, float volume) {
    switch (channel) {
    case 0:
        dkr::runtime::platform::set_master_volume(volume);
        break;
    case 1:
        dkr::runtime::audio::set_music_volume(volume);
        break;
    case 2:
        dkr::runtime::audio::set_sound_effects_volume(volume);
        break;
    case 3:
        dkr::runtime::audio::set_vehicle_volume(volume);
        break;
    default:
        dkr::runtime::audio::set_nature_volume(volume);
        break;
    }
}

float SoundLevel(std::size_t channel) {
    return g_sound_muted[channel] ? g_sound_kept_level[channel] : SoundChannelVolume(channel);
}

// Moving a muted slider unmutes it, like the system mixer.
void SetSoundLevel(std::size_t channel, float level) {
    g_sound_muted[channel] = false;
    SetSoundChannelVolume(channel, level);
}

void SetSoundMuted(std::size_t channel, bool muted) {
    if (g_sound_muted[channel] == muted)
        return;
    if (muted) {
        g_sound_kept_level[channel] = SoundChannelVolume(channel);
        SetSoundChannelVolume(channel, 0.0F);
    } else {
        SetSoundChannelVolume(channel, g_sound_kept_level[channel]);
    }
    g_sound_muted[channel] = muted;
}

dkr::sound::Settings SoundSettingsSnapshot() {
    dkr::sound::Settings settings;
    for (std::size_t channel = 0; channel < kSoundChannelCount; ++channel) {
        settings.level[channel] = SoundLevel(channel);
        if (g_sound_muted[channel])
            settings.muted |= 1U << channel;
    }
    settings.custom_curve = g_eq_custom;
    settings.multiplayer_race_music = dkr::runtime::enhancements::multiplayer_race_music_requested();
    settings.bass = dkr::runtime::platform::bass_gain();
    settings.mid = dkr::runtime::platform::mid_gain();
    settings.treble = dkr::runtime::platform::treble_gain();
    return settings;
}

// Volumes load as levels; muted channels go silent once all are read.
void ApplyLoadedSound(const dkr::sound::Loaded& loaded) {
    for (std::size_t channel = 0; channel < kSoundChannelCount; ++channel) {
        if (loaded.level[channel])
            SetSoundChannelVolume(channel, *loaded.level[channel]);
    }
    if (loaded.custom_curve)
        g_eq_custom = loaded.custom_curve;
    if (loaded.multiplayer_race_music)
        dkr::runtime::enhancements::set_multiplayer_race_music_enabled(*loaded.multiplayer_race_music);
    if (loaded.bass)
        dkr::runtime::platform::set_bass_gain(*loaded.bass);
    if (loaded.mid)
        dkr::runtime::platform::set_mid_gain(*loaded.mid);
    if (loaded.treble)
        dkr::runtime::platform::set_treble_gain(*loaded.treble);
    for (std::size_t channel = 0; channel < kSoundChannelCount; ++channel) {
        SetSoundMuted(channel, (loaded.muted & (1U << channel)) != 0U);
    }
}

dkr::overlay::Settings OverlaySettingsSnapshot() {
    const auto colour = [](const ImVec4& value) { return dkr::overlay::Colour{value.x, value.y, value.z, value.w}; };
    dkr::overlay::Settings settings;
    settings.fps_enabled = g_fps_overlay_enabled;
    settings.fps_position = g_fps_overlay_position;
    settings.fps_detail = g_fps_overlay_detail;
    settings.fps_single_row = g_fps_overlay_single_row;
    settings.fps_custom = {g_fps_custom_frame_time, g_fps_custom_simulation,    g_fps_custom_graphics,
                           g_fps_custom_vi,         g_fps_custom_interpolation, g_fps_custom_audio,
                           g_fps_custom_target,     g_fps_custom_resolution};
    settings.fps_font_size = g_fps_font_size;
    settings.fps_fill = colour(g_fps_fill_colour);
    settings.fps_outline = colour(g_fps_outline_colour);
    settings.network_enabled = g_network_overlay_enabled;
    settings.network_position = g_network_overlay_position;
    settings.network_detail = g_network_overlay_detail;
    settings.network_single_row = g_network_overlay_single_row;
    settings.controller_input_enabled = g_controller_input_overlay_enabled;
    settings.controller_input_position = g_controller_input_overlay_position;
    return settings;
}

void ApplyLoadedOverlays(const dkr::overlay::Settings& loaded) {
    const auto colour = [](const dkr::overlay::Colour& value) { return ImVec4{value.r, value.g, value.b, value.a}; };
    g_fps_overlay_enabled = loaded.fps_enabled;
    g_fps_overlay_position = loaded.fps_position;
    g_fps_overlay_detail = loaded.fps_detail;
    g_fps_overlay_single_row = loaded.fps_single_row;
    g_fps_custom_frame_time = loaded.fps_custom[0];
    g_fps_custom_simulation = loaded.fps_custom[1];
    g_fps_custom_graphics = loaded.fps_custom[2];
    g_fps_custom_vi = loaded.fps_custom[3];
    g_fps_custom_interpolation = loaded.fps_custom[4];
    g_fps_custom_audio = loaded.fps_custom[5];
    g_fps_custom_target = loaded.fps_custom[6];
    g_fps_custom_resolution = loaded.fps_custom[7];
    g_fps_font_size = loaded.fps_font_size;
    g_fps_fill_colour = colour(loaded.fps_fill);
    g_fps_outline_colour = colour(loaded.fps_outline);
    g_network_overlay_enabled = loaded.network_enabled;
    g_network_overlay_position = loaded.network_position;
    g_network_overlay_detail = loaded.network_detail;
    g_network_overlay_single_row = loaded.network_single_row;
    g_controller_input_overlay_enabled = loaded.controller_input_enabled;
    g_controller_input_overlay_position = loaded.controller_input_position;
}

struct WindowPreview {
    WindowMode previous = WindowMode::Windowed;
    bool decorated = true;
    bool exclusive = false;
    Uint64 deadline = 0;
    bool start(SDL_Window* win, WindowMode old_mode, int choice) {
        if (deadline ||
            !dkr::runtime::launcher::apply_window_mode(win, dkr::delivery::fullscreen_choice(choice), choice == 3))
            return false;
        previous = old_mode;
        decorated = !dkr::delivery::borderless.load();
        exclusive = dkr::delivery::exclusive.load();
        deadline = SDL_GetTicks64() + 15000;
        return true;
    }
};
WindowPreview g_display_preview;

void DrawWindowGrip() {
    if (!dkr::delivery::grip.load(std::memory_order_relaxed) || dkr::runtime::time_trial::exporting_video())
        return;
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    auto* canvas = ImGui::GetForegroundDrawList();
    const float x = size.x * 0.5f;
    canvas->AddRectFilled({x - 31, 11}, {x + 31, 21}, IM_COL32(2, 23, 36, 195), 5);
    canvas->AddRectFilled({x - 28, 13}, {x + 28, 19}, IM_COL32(248, 232, 184, 244), 3);
    for (float inset : {8.f, 13.f, 18.f})
        canvas->AddLine({size.x - inset, size.y - 4}, {size.x - 4, size.y - inset}, IM_COL32(245, 217, 142, 255), 2);
}

void SaveSettings() {
    std::error_code error;
    std::filesystem::create_directories(g_config_directory, error);
    if (error) {
        std::fprintf(stderr, "[boot][settings] failed to create settings directory: %s\n", error.message().c_str());
        return;
    }
    const auto& config = ultramodern::renderer::get_graphics_config();
    const std::filesystem::path settings_path = SettingsPath();
    const std::filesystem::path temporary_path = settings_path.string() + ".tmp";
    {
        std::ofstream output(temporary_path, std::ios::trunc);
        if (!output) {
            std::fprintf(stderr, "[boot][settings] failed to open temporary settings file\n");
            return;
        }
        output << "settings_version=" << dkr::runtime::enhancements::kCurrentSettingsVersion << '\n';
        output << "skip_intro=" << (g_skip_intro ? 1 : 0) << '\n';
        output << "skip_intro_destination=" << g_skip_intro_destination << '\n';
        output << "presentation_profile=" << static_cast<int>(dkr::runtime::enhancements::presentation_profile())
               << '\n';
        output << "display_sync=" << static_cast<int>(dkr::delivery::selected.load()) << '\n';
        output << "window_borderless="
               << static_cast<int>(g_display_preview.deadline ? !g_display_preview.decorated
                                                              : dkr::delivery::borderless.load())
               << '\n';
        output << "window_exclusive="
               << static_cast<int>(g_display_preview.deadline ? g_display_preview.exclusive
                                                              : dkr::delivery::exclusive.load())
               << '\n';
        output << "window_mode="
               << static_cast<int>(g_display_preview.deadline ? g_display_preview.previous : config.wm_option) << '\n';
        output << "resolution=" << static_cast<int>(config.res_option) << '\n';
        output << "aspect=" << static_cast<int>(config.ar_option) << '\n';
        output << "antialiasing=" << static_cast<int>(config.msaa_option) << '\n';
        output << "high_precision_fb=" << static_cast<int>(config.hpfb_option) << '\n';
        output << "graphics_api=" << static_cast<int>(config.api_option) << '\n';
        namespace software = dkr::runtime::software_renderer;
        const auto render_mode = software::requested.load();
        if (render_mode != software::Mode::Hardware)
            output << "software_rendering=" << static_cast<int>(render_mode) << '\n';
        if (render_mode == software::Mode::CpuOnly || software::cpu_scale.load() != 1)
            output << "cpu_software_resolution_scale=" << software::cpu_scale.load() << '\n';
        if (render_mode == software::Mode::GpuAssisted || software::assisted_scale.load() != 1)
            output << "gpu_software_resolution_scale=" << software::assisted_scale.load() << '\n';
        output << "refresh_rate=" << static_cast<int>(config.rr_option) << '\n';
        output << "refresh_rate_target=" << dkr::runtime::enhancements::clamp_presentation_rate(config.rr_manual_value)
               << '\n';
        output << "modern_refresh_rate=" << static_cast<int>(g_modern_refresh_mode) << '\n';
        output << "launcher_auto_scale=" << int(g_launcher_auto_scale) << '\n';
        output << "launcher_scale_percent=" << g_launcher_scale_percent << '\n';
        output << "modern_refresh_target="
               << dkr::runtime::enhancements::clamp_presentation_rate(g_modern_refresh_target) << '\n';
        dkr::display::save(output);
        output << "accurate_resolution_scale=" << g_accurate_resolution_scale << '\n';
        output << "session_mods=" << unsigned(dkr::session_content::next_enabled.load()) << '\n';
        output << "modern_resolution=" << static_cast<int>(g_modern_resolution) << '\n';
        output << "modern_aspect=" << static_cast<int>(g_modern_aspect) << '\n';
        output << "modern_antialiasing=" << static_cast<int>(g_modern_antialiasing) << '\n';
        output << "modern_high_precision_fb=" << static_cast<int>(g_modern_high_precision_fb) << '\n';
        // Keep older launchers able to read the shared backend preference.
        output << "modern_graphics_api=" << static_cast<int>(config.api_option) << '\n';
        output << "modern_downsample=" << g_modern_downsample << '\n';
        output << "modern_anisotropy=" << dkr::runtime::enhancements::anisotropy_level() << '\n';
        output << "modern_texture_lod_bias_hundredths=" << dkr::runtime::enhancements::texture_lod_bias_hundredths()
               << '\n';
        output << "modern_generate_texture_mipmaps="
               << (dkr::runtime::enhancements::generated_mipmaps_requested() ? 1 : 0) << '\n';
        output << "gpu_keep_awake=" << (dkr::runtime::render_power::gpu_keep_awake.load() ? 1 : 0) << '\n';
        dkr::overlay::save(output, OverlaySettingsSnapshot());
        output << "crt_enabled=" << (g_crt_enabled ? 1 : 0) << '\n';
        output << "crt_filter_index=" << g_crt_filter_index << '\n';
        output << "crt_scale_mode=" << g_crt_scale_mode << '\n';
        output << "crt_strength=" << static_cast<int>(std::clamp(g_crt_strength, 0.0F, 1.0F) * 1000.0F) << '\n';
        dkr::sound::save(output, SoundSettingsSnapshot());
        output << "maximum_detail=" << (dkr::runtime::enhancements::maximum_detail_requested() ? 1 : 0) << '\n';
        output << "modern_fov_offset=" << dkr::runtime::enhancements::fov_offset() << '\n';
        dkr::runtime::driving::save(output);
        output << "standalone_look_behind=" << dkr::runtime::look_behind::enabled.load() << '\n';
        output << "modern_camera=" << (dkr::runtime::modern_camera::requested() ? 1 : 0) << '\n';
        output << "modern_look_back=" << (dkr::runtime::modern_camera::look_back_requested() ? 1 : 0) << '\n';
        output << "magic_codes_persistent=" << dkr::runtime::magic_codes::persistent_mask() << '\n';
        output << "modern_view_distance_multiplier=" << dkr::runtime::enhancements::view_distance_multiplier() << '\n';
        output << "modern_scenery_settings_version=2\n";
        output << "modern_keep_hub_scenery=" << (dkr::runtime::enhancements::keep_hub_scenery_requested() ? 1 : 0)
               << '\n';
        output << "modern_keep_track_scenery=" << (dkr::runtime::enhancements::keep_track_scenery_requested() ? 1 : 0)
               << '\n';
        output << "modern_keep_minigame_scenery="
               << (dkr::runtime::enhancements::keep_minigame_scenery_requested() ? 1 : 0) << '\n';
        output << "modern_split_screen_full_detail="
               << (dkr::runtime::enhancements::split_screen_full_detail_requested() ? 1 : 0) << '\n';
        output << "modern_scenery_retention_mode="
               << static_cast<int>(dkr::runtime::enhancements::scenery_retention_mode()) << '\n';
        output << "modern_animated_scenery_distance_multiplier="
               << dkr::runtime::enhancements::animated_scenery_distance_multiplier() << '\n';
        output << "modern_billboard_effect_distance_multiplier="
               << dkr::runtime::enhancements::billboard_effect_distance_multiplier() << '\n';
        output << "modern_water_lava_detail_multiplier=" << dkr::runtime::enhancements::water_lava_detail_multiplier()
               << '\n';
        dkr::runtime::water::style::save_setting(output);
        output << "enhanced_water_quality=" << int(dkr::runtime::water::enhanced::requested_quality.load()) << '\n';
        output << "enhanced_water_reflections=" << int(dkr::runtime::water::enhanced::requested_reflection.load())
               << '\n';
        output << "enhanced_water_wakes=" << int(dkr::runtime::water::enhanced::wakes_enabled.load()) << '\n';
        output << "enhanced_water_spray=" << int(dkr::runtime::water::enhanced::spray_enabled.load()) << '\n';
        for (const auto& setting : dkr::runtime::water::enhanced::tuning_settings)
            output << setting.key << '=' << setting.value->load() << '\n';
        output << "enhanced_water_track_colours=" << int(dkr::runtime::water::enhanced::use_track_colours.load())
               << '\n';
        output << "enhanced_water_timings=" << int(dkr::runtime::water::enhanced::timing_enabled.load()) << '\n';
        output << "modern_extended_culling=" << (dkr::runtime::enhancements::extended_culling_requested() ? 1 : 0)
               << '\n';
        output << "modern_frustum_guard_percent=" << dkr::runtime::enhancements::frustum_guard_percent() << '\n';
        output << "memory_pak=" << (dkr::runtime::pak::enabled() ? 1 : 0) << '\n';
        output << "rumble=" << (dkr::runtime::platform::rumble_enabled() ? 1 : 0) << '\n';
        output << "rumble_strength=" << dkr::runtime::platform::rumble_strength() << '\n';
        output << "stick_deadzone=" << dkr::runtime::input::stick_deadzone() << '\n';
        output << "stick_anti_deadzone=" << dkr::runtime::input::stick_anti_deadzone() << '\n';
        output << "stick_sensitivity=" << dkr::runtime::input::stick_sensitivity() << '\n';
        output << "stick_curve=" << dkr::runtime::input::stick_curve() << '\n';
        output << "stick_x_inverted=" << (dkr::runtime::input::stick_x_inverted() ? 1 : 0) << '\n';
        output << "stick_y_inverted=" << (dkr::runtime::input::stick_y_inverted() ? 1 : 0) << '\n';
        constexpr std::array<const char*, 3> vehicle_names{"car", "hovercraft", "plane"};
        for (std::size_t index = 0; index < vehicle_names.size(); ++index) {
            const auto vehicle = static_cast<dkr::runtime::input::VehicleClass>(index);
            output << "stick_x_inverted_" << vehicle_names[index] << '='
                   << (dkr::runtime::input::vehicle_stick_x_inverted(vehicle) ? 1 : 0) << '\n';
            output << "stick_y_inverted_" << vehicle_names[index] << '='
                   << (dkr::runtime::input::vehicle_stick_y_inverted(vehicle) ? 1 : 0) << '\n';
        }
        output << "trigger_threshold=" << dkr::runtime::input::trigger_threshold() << '\n';
        const auto quick_keyboard = dkr::runtime::input::quick_restart_keyboard_binding();
        const auto quick_controller = dkr::runtime::input::quick_restart_controller_binding();
        output << "quick_restart_enabled=" << (dkr::runtime::input::quick_restart_enabled() ? 1 : 0) << '\n';
        output << "quick_restart_keyboard_primary=" << quick_keyboard.primary << '\n';
        output << "quick_restart_keyboard_secondary=" << quick_keyboard.secondary << '\n';
        output << "quick_restart_controller_primary=" << quick_controller.primary << '\n';
        output << "quick_restart_controller_secondary=" << quick_controller.secondary << '\n';
        for (std::size_t index = 0; index < kShortcutSettingNames.size(); ++index) {
            const auto action = static_cast<dkr::runtime::input::ShortcutAction>(index);
            const auto keyboard = dkr::runtime::input::shortcut_keyboard_binding(action);
            const auto controller = dkr::runtime::input::shortcut_controller_binding(action);
            output << "shortcut." << kShortcutSettingNames[index] << ".keyboard_primary=" << keyboard.primary << '\n';
            output << "shortcut." << kShortcutSettingNames[index] << ".keyboard_secondary=" << keyboard.secondary
                   << '\n';
            output << "shortcut." << kShortcutSettingNames[index] << ".controller_primary=" << controller.primary
                   << '\n';
            output << "shortcut." << kShortcutSettingNames[index] << ".controller_secondary=" << controller.secondary
                   << '\n';
        }
        output << "gyro_enabled=" << (dkr::runtime::input::gyro_enabled() ? 1 : 0) << '\n';
        output << "gyro_sensitivity=" << dkr::runtime::input::gyro_sensitivity() << '\n';
        output << "gyro_y_sensitivity=" << dkr::runtime::input::gyro_y_sensitivity() << '\n';
        output << "gyro_deadzone=" << dkr::runtime::input::gyro_deadzone() << '\n';
        output << "gyro_inverted=" << (dkr::runtime::input::gyro_inverted() ? 1 : 0) << '\n';
        output << "gyro_y_inverted=" << (dkr::runtime::input::gyro_y_inverted() ? 1 : 0) << '\n';
        output << "gyro_axis=" << static_cast<int>(dkr::runtime::input::gyro_axis()) << '\n';
        for (std::size_t player = 0; player < dkr::runtime::input::kPlayerCount; ++player) {
            const std::string prefix = "player" + std::to_string(player + 1U) + ".gyro_";
            output << prefix << "enabled=" << (dkr::runtime::input::gyro_enabled(player) ? 1 : 0) << '\n';
            output << prefix << "sensitivity=" << dkr::runtime::input::gyro_sensitivity(player) << '\n';
            output << prefix << "y_sensitivity=" << dkr::runtime::input::gyro_y_sensitivity(player) << '\n';
            output << prefix << "deadzone=" << dkr::runtime::input::gyro_deadzone(player) << '\n';
            output << prefix << "inverted=" << (dkr::runtime::input::gyro_inverted(player) ? 1 : 0) << '\n';
            output << prefix << "y_inverted=" << (dkr::runtime::input::gyro_y_inverted(player) ? 1 : 0) << '\n';
            output << prefix << "axis=" << static_cast<int>(dkr::runtime::input::gyro_axis(player)) << '\n';
        }
        output << "discord_choice_account=" << g_discord_choice_account << '\n';
        output << "profile_share_picture=" << (g_profile_share_picture ? 1 : 0) << '\n';
        output << "discord_avatar_url=" << g_discord_avatar_url << '\n';
        output << "online_player_name=" << g_online_player_name << '\n';
        output << "online_hide_lobby_code=" << (g_online_hide_lobby_code ? 1 : 0) << '\n';
        output << "online_local_view=" << unsigned(dkr::runtime::online_view::requested_layout.load()) << '\n';
        output << "online_racer_labels=" << unsigned(dkr::runtime::online_view::requested_labels.load()) << '\n';
        output << "online_label_size=" << dkr::runtime::online_view::requested_label_size.load() << '\n';
        namespace speed = dkr::runtime::speedrunning;
        for (std::size_t i = 0; i < speed::settings.size(); ++i)
            output << speed::prefix << speed::settings[i].key << '=' << speed::options.get(speed::Option(i)) << '\n';
        output << "online_room_name=" << g_online_room_name << '\n';
        output << "online_host_control=" << g_online_host_control << '\n';
        output << "online_allow_spectators=" << (g_online_allow_spectators ? 1 : 0) << '\n';
        output << "online_maximum_players=" << g_online_maximum_players << '\n';
        output << "online_synchronization=" << 0 << '\n';
        output << "online_experimental_rollback=" << 1 << '\n';
        output << "online_automatic_backend=" << 0 << '\n';
#if defined(DKR_EXPERIMENTAL_FULL_SCENES)
        output << "online_experimental_adventure=" << (g_online_experimental_adventure ? 1 : 0) << '\n';
#endif
        output << "online_rollback_window=" << g_online_rollback_window << '\n';
        dkr::launcher_themes::save(output);
        dkr::feedback::save_settings(output);
        output << "skip_launcher=" << (dkr::library_ui::skip_launcher ? 1 : 0) << '\n';
        output << "launcher_language=" << dkr::localisation::preference() << '\n';
        output << "sidebar_navigation=" << int(dkr::library_ui::sidebar_input.load()) << '\n';
        dkr::chat::save_settings(output);
        dkr::relay::save_settings(output);
        output << "online_automatic_delay=" << (g_online_automatic_delay ? 1 : 0) << '\n';
        output << "online_manual_delay=" << g_online_manual_delay << '\n';
        output << "sdk2_tools_key=" << g_sdk2_tools_key << '\n';
        output << "sdk2_tools_chord=" << (g_sdk2_tools_chord ? 1 : 0) << '\n';
        output << "online_development=" << (g_online_development ? 1 : 0) << '\n';
        output << "online_full_detail=" << (g_online_full_detail ? 1 : 0) << '\n';
        output << "online_record_replay=" << (g_online_record_replay ? 1 : 0) << '\n';
        output << "online_save_policy=2\n";
        output << "online_save_seed_mode=" << g_online_save_seed_mode << '\n';
        output << "online_input_profile=" << g_online_input_profile << '\n';
        output << "voice_ducking=" << dkr::runtime::audio::voice_ducking.setting.load() << '\n';
        if (!g_voice_input_device.empty())
            output << "voice_input_device=" << g_voice_input_device << '\n';
        output << "friend_online_notifications=" << (g_friend_online_notifications ? 1 : 0) << '\n';
        output << "friend_online_notification_position=" << g_friend_online_notification_position << '\n';
        output << "online_guide_acknowledged_version=" << g_online_guide_acknowledged_version << '\n';
        output << "input_backend=" << static_cast<int>(dkr::runtime::platform::requested_input_backend()) << '\n';
        output << "controller_assignment_mode="
               << static_cast<int>(dkr::runtime::platform::controller_assignment_mode()) << '\n';
        output << "keyboard_player=" << dkr::runtime::input::keyboard_player() << '\n';
        // A file with this key was saved by a build that reloads bindings as written.
        output << "controller_binding_version=1\n";
        const auto controller_assignments = dkr::runtime::platform::controller_assignment_keys();
        for (std::size_t player = 0; player < dkr::runtime::input::kPlayerCount; ++player) {
            output << "player" << (player + 1U) << ".controller_key=" << controller_assignments[player] << '\n';
            output << "player" << (player + 1U)
                   << ".allow_background_inputs=" << (dkr::runtime::input::background_input_enabled(player) ? 1 : 0)
                   << '\n';
            for (std::size_t index = 0; index < dkr::runtime::input::action_count(); ++index) {
                const auto action = static_cast<dkr::runtime::input::Action>(index);
                output << "player" << (player + 1U) << ".keyboard_binding."
                       << dkr::runtime::input::action_identifier(action) << '='
                       << dkr::runtime::input::keyboard_binding(player, action) << '\n';
                output << "player" << (player + 1U) << ".controller_binding."
                       << dkr::runtime::input::action_identifier(action) << '='
                       << dkr::runtime::input::controller_binding(player, action) << '\n';
                output << "player" << (player + 1U) << ".controller_binding_secondary."
                       << dkr::runtime::input::action_identifier(action) << '='
                       << dkr::runtime::input::secondary_controller_binding(player, action) << '\n';
            }
        }
        // This must be the final record. A truncated settings file is never allowed
        // to reactivate experimental presentation features.
        output << "settings_complete=1\n";
        output.flush();
        if (!output) {
            std::fprintf(stderr, "[boot][settings] failed while writing settings\n");
            output.close();
            std::filesystem::remove(temporary_path, error);
            return;
        }
    }
    if (!ReplaceSettingsFile(temporary_path, settings_path)) {
        std::fprintf(stderr, "[boot][settings] failed to replace settings file\n");
        std::filesystem::remove(temporary_path, error);
    }
}

// Custom tracks and their HD textures are Modern-only by policy. An action that
// needs Modern - importing a track, arming one, playing one - switches to it
// live rather than sending the player to the Graphics page, and leaves a note
// saying what changed and how to undo it. Opening Track Lab changes nothing;
// only these actions do. Returns true when it actually switched.
bool SwitchToModernGraphics() {
    using dkr::runtime::enhancements::PresentationProfile;
    if (dkr::runtime::software_renderer::accurate_required())
        return false;
    if (dkr::runtime::enhancements::presentation_profile() == PresentationProfile::Modern) {
        return false;
    }
    GraphicsConfig config = ultramodern::renderer::get_graphics_config();
    dkr::runtime::enhancements::set_presentation_profile(PresentationProfile::Modern);
    ApplyProfileGraphics(config, PresentationProfile::Modern);
    ultramodern::renderer::set_graphics_config(config);
    SaveSettings();
    return true;
}

bool EnsureModernForTracks() {
    if (!SwitchToModernGraphics())
        return false;
    g_track_lab_modern_notice = "Switched to Modern - custom tracks and their HD textures need it. "
                                "Change back in Graphics.";
    std::fprintf(stderr, "[track-lab] presentation switched to Modern for custom "
                         "tracks\n");
    return true;
}

bool LoadPlayerBindingSetting(const std::string& key, int number) {
    if (key.rfind("player", 0) != 0) {
        return false;
    }

    for (std::size_t player = 0; player < dkr::runtime::input::kPlayerCount; ++player) {
        const std::string player_prefix = "player" + std::to_string(player + 1U);
        const std::string background_input_key = player_prefix + ".allow_background_inputs";
        if (key == background_input_key) {
            dkr::runtime::input::set_background_input_enabled(player, number != 0);
            return true;
        }

        const std::string keyboard_prefix = player_prefix + ".keyboard_binding.";
        const std::string controller_prefix = player_prefix + ".controller_binding.";
        const std::string controller_secondary_prefix = player_prefix + ".controller_binding_secondary.";
        const bool keyboard = key.rfind(keyboard_prefix, 0) == 0;
        const bool controller = key.rfind(controller_prefix, 0) == 0;
        const bool controller_secondary = key.rfind(controller_secondary_prefix, 0) == 0;
        if (!keyboard && !controller && !controller_secondary) {
            continue;
        }

        const std::string identifier = key.substr(keyboard               ? keyboard_prefix.size()
                                                  : controller_secondary ? controller_secondary_prefix.size()
                                                                         : controller_prefix.size());
        for (std::size_t index = 0; index < dkr::runtime::input::action_count(); ++index) {
            const auto action = static_cast<dkr::runtime::input::Action>(index);
            if (identifier != dkr::runtime::input::action_identifier(action)) {
                continue;
            }
            if (keyboard) {
                dkr::runtime::input::set_keyboard_binding(player, action, number);
            } else if (controller_secondary) {
                dkr::runtime::input::restore_secondary_controller_binding(player, action, number);
            } else {
                dkr::runtime::input::restore_controller_binding(player, action, number);
            }
            return true;
        }
        return true;
    }
    return true;
}

bool LoadLegacyBindingSetting(const std::string& key, int number) {
    const bool keyboard = key.rfind("keyboard_binding.", 0) == 0;
    const bool controller = key.rfind("controller_binding.", 0) == 0;
    if (!keyboard && !controller) {
        return false;
    }

    const std::size_t prefix = keyboard ? 17U : 19U;
    const std::string identifier = key.substr(prefix);
    for (std::size_t index = 0; index < dkr::runtime::input::action_count(); ++index) {
        const auto action = static_cast<dkr::runtime::input::Action>(index);
        if (identifier != dkr::runtime::input::action_identifier(action)) {
            continue;
        }
        if (keyboard) {
            dkr::runtime::input::set_keyboard_binding(action, number);
        } else {
            dkr::runtime::input::set_controller_binding(action, number);
        }
        break;
    }
    return true;
}

void LoadSettings() {
    g_voice_input_device.clear();
    dkr::runtime::audio::voice_ducking.setting = dkr::runtime::audio::default_ducking;
    dkr::library_ui::skip_launcher = false;
    dkr::runtime::speedrunning::options.reset();
    dkr::localisation::detect_system_language();
    g_skip_intro = false;
    g_skip_intro_destination = 0;
    GraphicsConfig config = ultramodern::renderer::get_graphics_config();
    int settings_version = 0;
    bool settings_complete = false;
    auto profile = dkr::runtime::enhancements::PresentationProfile::Accurate;
    namespace software = dkr::runtime::software_renderer;
    auto render_mode = software::Mode::Hardware;
    std::optional<int> cpu_resolution_scale;
    int gpu_resolution_scale = 1;
    GraphicsApi legacy_modern_api = GraphicsApi::Auto;
    bool profile_value_valid = true;
    bool migrated = false;
    int controller_binding_version = 0;
    bool modern_scenery_settings_v2 = false;
    bool has_automatic_backend_setting = false;
    bool has_rollback_optin_setting = false;
    bool has_legacy_backend_setting = false;
    std::array<dkr::runtime::input::ShortcutBinding, kShortcutActionCount> shortcut_keyboard{};
    std::array<dkr::runtime::input::ShortcutBinding, kShortcutActionCount> shortcut_controller{};
    for (std::size_t index = 0; index < shortcut_keyboard.size(); ++index) {
        const auto action = static_cast<dkr::runtime::input::ShortcutAction>(index);
        shortcut_keyboard[index] = dkr::runtime::input::shortcut_keyboard_binding(action);
        shortcut_controller[index] = dkr::runtime::input::shortcut_controller_binding(action);
    }
    auto assignment_mode = dkr::runtime::platform::controller_assignment_mode();
    auto controller_assignments = dkr::runtime::platform::controller_assignment_keys();
    dkr::sound::Loaded sound_loaded;
    dkr::overlay::Settings overlay_loaded = OverlaySettingsSnapshot();
    for (std::size_t channel = 0; channel < kSoundChannelCount; ++channel) {
        SetSoundMuted(channel, false);
    }
    g_eq_custom.reset();
    std::ifstream input(SettingsPath());
    std::string line;
    while (std::getline(input, line)) {
        const std::size_t separator = line.find('=');
        if (separator == std::string::npos) {
            continue;
        }
        const std::string key = line.substr(0, separator);
        const std::string value = line.substr(separator + 1);
        if (key == "voice_ducking") {
            int level = 0;
            const auto parsed = std::from_chars(value.data(), value.data() + value.size(), level);
            if (parsed.ec == std::errc{} && parsed.ptr == value.data() + value.size() && level >= 0 && level <= 3)
                dkr::runtime::audio::voice_ducking.setting = level;
            continue;
        }
        if (key == "voice_input_device") {
            if (value.find_first_of("\r\n\0", 0, 3) == std::string::npos)
                g_voice_input_device = value;
            continue;
        }
        if (key == "skip_launcher") {
            dkr::library_ui::skip_launcher = dkr::library_ui::parse_skip_launcher(value);
            continue;
        }
        if (key == "launcher_language") {
            dkr::localisation::select(value);
            continue;
        }
        if (key == "skip_intro") {
            g_skip_intro = dkr::runtime::startup::parse_skip_intro(value);
            continue;
        }
        if (key == "skip_intro_destination") {
            g_skip_intro_destination = static_cast<int>(dkr::runtime::startup::parse_destination(value));
            continue;
        }
        if (key == "online_hide_lobby_code") {
            g_online_hide_lobby_code = value == "1";
            continue;
        }
        if (key == "sdk2_tools_key") {
            int scancode = 0;
            const auto parsed = std::from_chars(value.data(), value.data() + value.size(), scancode);
            if (parsed.ec == std::errc{} && parsed.ptr == value.data() + value.size() &&
                scancode >= SDL_SCANCODE_UNKNOWN && scancode < SDL_NUM_SCANCODES)
                g_sdk2_tools_key = scancode;
            continue;
        }
        if (key == "sdk2_tools_chord") {
            g_sdk2_tools_chord = value == "1";
            continue;
        }
        if (key == "online_development") {
            g_online_development = value == "1";
            continue;
        }
        if (key == "online_full_detail") {
            g_online_full_detail = value == "1";
            continue;
        }
        if (key == "online_local_view") {
            dkr::runtime::online_view::requested_layout = value == "1" ? dkr::runtime::online_view::Layout::MyRacer
                                                                       : dkr::runtime::online_view::Layout::SplitScreen;
            continue;
        }
        if (key == "online_racer_labels") {
            dkr::runtime::online_view::requested_labels = value == "2" ? dkr::runtime::online_view::Labels::Off
                                                          : value == "1"
                                                              ? dkr::runtime::online_view::Labels::Position
                                                              : dkr::runtime::online_view::Labels::NameAndPosition;
            continue;
        }
        if (key == "online_label_size") {
            unsigned size = 100;
            const auto parsed = std::from_chars(value.data(), value.data() + value.size(), size);
            if (parsed.ec == std::errc{} && parsed.ptr == value.data() + value.size())
                dkr::runtime::online_view::requested_label_size = std::clamp(size, 75U, 150U);
            continue;
        }
        if (dkr::runtime::speedrunning::options.parse(key, value))
            continue;
        bool controller_key = false;
        for (std::size_t player = 0; player < dkr::runtime::input::kPlayerCount; ++player) {
            const std::string expected = "player" + std::to_string(player + 1U) + ".controller_key";
            if (key == expected) {
                controller_assignments[player] = value;
                controller_key = true;
                break;
            }
        }
        if (controller_key) {
            continue;
        }
        const auto copy_online_text = [](char* destination, std::size_t capacity, const std::string& text) {
            const std::size_t length = std::min(text.size(), capacity - 1U);
            std::memcpy(destination, text.data(), length);
            destination[length] = '\0';
        };
        if (key == "discord_choice_account") {
            if (value.size() <= 80 &&
                value.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-") ==
                    value.npos)
                g_discord_choice_account = value;
            continue;
        }
        if (key == "profile_share_picture") {
            g_profile_share_picture = value != "0";
            continue;
        }
        if (key == "discord_avatar_url") {
            if (dkr::profile::avatar_url(value))
                g_discord_avatar_url = value;
            continue;
        }
        if (key == "online_player_name") {
            copy_online_text(g_online_player_name, sizeof(g_online_player_name), value);
            continue;
        }
        if (key == "online_room_name") {
            copy_online_text(g_online_room_name, sizeof(g_online_room_name), value);
            continue;
        }
        if (key == "online_save_policy") {
            g_shared_online_policy_loaded = value == "2";
            continue;
        }
        try {
            if (dkr::sound::load(key, value, sound_loaded))
                continue;
        } catch (...) {
            std::fprintf(stderr, "[boot][settings] ignored malformed setting %s\n", key.c_str());
            continue;
        }
        bool player_gyro_key = false;
        for (std::size_t player = 0; player < dkr::runtime::input::kPlayerCount; ++player) {
            const std::string prefix = "player" + std::to_string(player + 1U) + ".gyro_";
            if (!key.starts_with(prefix))
                continue;
            const std::string field = key.substr(prefix.size());
            try {
                if (field == "enabled") {
                    dkr::runtime::input::set_gyro_enabled(std::stoi(value) != 0, player);
                } else if (field == "sensitivity") {
                    dkr::runtime::input::set_gyro_sensitivity(std::stof(value), player);
                } else if (field == "y_sensitivity") {
                    dkr::runtime::input::set_gyro_y_sensitivity(std::stof(value), player);
                } else if (field == "deadzone") {
                    dkr::runtime::input::set_gyro_deadzone(std::stof(value), player);
                } else if (field == "inverted") {
                    dkr::runtime::input::set_gyro_inverted(std::stoi(value) != 0, player);
                } else if (field == "y_inverted") {
                    dkr::runtime::input::set_gyro_y_inverted(std::stoi(value) != 0, player);
                } else if (field == "axis") {
                    dkr::runtime::input::set_gyro_axis(std::stoi(value) ==
                                                               static_cast<int>(dkr::runtime::input::GyroAxis::Yaw)
                                                           ? dkr::runtime::input::GyroAxis::Yaw
                                                           : dkr::runtime::input::GyroAxis::Roll,
                                                       player);
                }
            } catch (...) {
                std::fprintf(stderr, "[boot][settings] ignored malformed per-player gyro setting %s\n", key.c_str());
            }
            player_gyro_key = true;
            break;
        }
        if (player_gyro_key)
            continue;
        try {
            const int number = std::stoi(value);
            if (dkr::feedback::load_setting(key, number))
                continue;
            if (key == "sidebar_navigation") {
                dkr::library_ui::sidebar_input.store(number == 1 ? dkr::library_ui::SidebarInput::Dpad
                                                                 : dkr::library_ui::SidebarInput::Shoulders);
                continue;
            }
            if (dkr::launcher_themes::load(key, number))
                continue;
            if (dkr::chat::load_setting(key, number) || dkr::relay::load_setting(key, number))
                continue;
            if (dkr::display::load(key, number))
                continue;
            if (dkr::overlay::load(key, number, overlay_loaded))
                continue;
            if (dkr::runtime::driving::load(key, number))
                continue;
            if (key == "session_mods") {
                dkr::session_content::next_enabled = number != 0;
                continue;
            }
            if (dkr::runtime::water::style::load_setting(key, number) ||
                dkr::runtime::water::enhanced::load_tuning(key, number))
                continue;
            if (key == "enhanced_water_timings") {
                dkr::runtime::water::enhanced::timing_enabled.store(number != 0);
                continue;
            }
            if (key == "enhanced_water_quality") {
                dkr::runtime::water::enhanced::set_quality(number);
                continue;
            }
            if (key == "enhanced_water_reflections") {
                dkr::runtime::water::enhanced::set_reflection(number);
                continue;
            }
            if (key == "enhanced_water_wakes") {
                dkr::runtime::water::enhanced::wakes_enabled.store(number != 0);
                continue;
            }
            if (key == "enhanced_water_spray") {
                dkr::runtime::water::enhanced::spray_enabled.store(number != 0);
                continue;
            }
            // Keep the opt-in independent of the legacy 0/1 setting (and of
            // the long compatibility parser below).
            if (key == "online_allow_spectators") {
                g_online_allow_spectators = number != 0;
                continue;
            }
            if (key == "online_experimental_rollback") {
                has_rollback_optin_setting = true;
                g_online_experimental_rollback = number == 1;
                has_legacy_backend_setting = true;
                continue;
            }
            if (key == "online_automatic_backend" && (number == 0 || number == 1)) {
                g_online_automatic_backend = number == 1;
                has_automatic_backend_setting = true;
                continue;
            }
#if defined(DKR_EXPERIMENTAL_FULL_SCENES)
            if (key == "online_experimental_adventure") {
                g_online_experimental_adventure = number == 1;
                continue;
            }
#endif
            bool shortcut_setting = false;
            for (std::size_t index = 0; index < kShortcutSettingNames.size(); ++index) {
                const std::string prefix = "shortcut." + std::string(kShortcutSettingNames[index]) + ".";
                if (key == prefix + "keyboard_primary") {
                    shortcut_keyboard[index].primary = number;
                } else if (key == prefix + "keyboard_secondary") {
                    shortcut_keyboard[index].secondary = number;
                } else if (key == prefix + "controller_primary") {
                    shortcut_controller[index].primary = number;
                } else if (key == prefix + "controller_secondary") {
                    shortcut_controller[index].secondary = number;
                } else {
                    continue;
                }
                shortcut_setting = true;
                break;
            }
            if (shortcut_setting)
                continue;
            if (key == "standalone_look_behind") {
                dkr::runtime::look_behind::enabled = number != 0;
                continue;
            }
            if (key == "modern_camera") {
                dkr::runtime::modern_camera::set_enabled(number != 0);
                continue;
            }
            if (key == "modern_look_back") {
                dkr::runtime::modern_camera::set_look_back_enabled(number != 0);
                continue;
            }
            if (key == "gpu_keep_awake") {
                dkr::runtime::render_power::gpu_keep_awake.store(number != 0);
                continue;
            }
            if (key == "settings_version") {
                settings_version = number;
            } else if (key == "settings_complete") {
                settings_complete = number == 1;
            } else if (key == "presentation_profile") {
                profile = dkr::runtime::enhancements::normalise_presentation_profile(number);
                profile_value_valid =
                    number == static_cast<int>(dkr::runtime::enhancements::PresentationProfile::Accurate) ||
                    number == static_cast<int>(dkr::runtime::enhancements::PresentationProfile::Modern);
            } else if (key == "display_sync" && number >= 0 && number <= 2) {
                dkr::delivery::selected.store(static_cast<dkr::delivery::Sync>(number));
            } else if (key == "window_borderless" && (number == 0 || number == 1)) {
                dkr::delivery::borderless.store(number != 0);
#if defined(_WIN32) || (defined(__linux__) && !defined(__ANDROID__) && !defined(__EMSCRIPTEN__))
            } else if (key == "window_exclusive" && (number == 0 || number == 1)) {
                dkr::delivery::exclusive.store(number != 0);
#endif
            } else if (key == "window_mode" && number >= 0 && number < 2) {
                config.wm_option = static_cast<WindowMode>(number);
            } else if (key == "resolution" && number >= 0 && number < 3) {
                config.res_option = static_cast<Resolution>(number);
            } else if (key == "aspect" && number >= 0 && number < 2) {
                config.ar_option = static_cast<AspectRatio>(number);
            } else if (key == "antialiasing" && number >= 0 && number < 4) {
                config.msaa_option = static_cast<Antialiasing>(number);
            } else if (key == "high_precision_fb" && number >= 0 && number < 3) {
                config.hpfb_option = static_cast<HighPrecisionFramebuffer>(number);
            } else if (key == "software_rendering") {
                render_mode = software::load_mode(number);
            } else if (key == "cpu_software_resolution_scale" && software::supported) {
                cpu_resolution_scale = number;
            } else if (key == "gpu_software_resolution_scale" && software::supported) {
                gpu_resolution_scale = number;
            } else if (key == "graphics_api" && number >= 0 && number < 4) {
                config.api_option = static_cast<GraphicsApi>(number);
            } else if (key == "refresh_rate" && number >= 0 && number < 3) {
                config.rr_option = static_cast<RefreshRate>(number);
            } else if (key == "refresh_rate_target") {
                config.rr_manual_value = dkr::runtime::enhancements::clamp_presentation_rate(number);
            } else if (key == "modern_refresh_rate" && number >= static_cast<int>(RefreshRate::Display) &&
                       number <= static_cast<int>(RefreshRate::Manual)) {
                g_modern_refresh_mode = static_cast<RefreshRate>(number);
            } else if (key == "launcher_auto_scale") {
                g_launcher_auto_scale = number != 0;
            } else if (key == "launcher_scale_percent") {
                g_launcher_scale_percent = std::clamp(number, 75, kLauncherMaxPercent);
            } else if (key == "modern_refresh_target") {
                g_modern_refresh_target = dkr::runtime::enhancements::clamp_presentation_rate(number);
            } else if (key == "modern_resolution" && number >= 0 && number < 3) {
                g_modern_resolution = static_cast<Resolution>(number);
            } else if (key == "modern_aspect" && number >= 0 && number < 2) {
                g_modern_aspect = static_cast<AspectRatio>(number);
            } else if (key == "modern_antialiasing" && number >= 0 && number < 4) {
                g_modern_antialiasing = static_cast<Antialiasing>(number);
            } else if (key == "modern_high_precision_fb" && number >= 0 && number < 3) {
                g_modern_high_precision_fb = static_cast<HighPrecisionFramebuffer>(number);
            } else if (key == "modern_graphics_api" && number >= 0 && number < 4) {
                legacy_modern_api = static_cast<GraphicsApi>(number);
            } else if (key == "modern_downsample") {
                g_modern_downsample = std::clamp(number, 1, 8);
            } else if (key == "accurate_resolution_scale") {
                g_accurate_resolution_scale = dkr::display::clamp_accurate_scale(number);
            } else if (key == "online_host_control") {
                g_online_host_control = number >= 0 && number <= 2 ? number : 0;
            } else if (key == "online_maximum_players") {
                g_online_maximum_players = number >= 2 && number <= kDefaultHostRacers ? number : kDefaultHostRacers;
            } else if (key == "online_synchronization") {
                g_online_synchronization = std::clamp(number, 0, 1);
                has_legacy_backend_setting = true;
            } else if (key == "online_rollback_window") {
                g_online_rollback_window =
                    number >= 2 && number <= 20 ? number : dkr::runtime::netplay::rollback_policy::prediction_window;
            } else if (key == "online_automatic_delay") {
                g_online_automatic_delay =
                    number == 0 || number == 1 ? number != 0 : dkr::runtime::netplay::rollback_policy::automatic_delay;
            } else if (key == "online_manual_delay") {
                g_online_manual_delay =
                    number >= 0 && number <= 9 ? number : dkr::runtime::netplay::rollback_policy::input_delay;
            } else if (key == "online_record_replay") {
                g_online_record_replay =
                    number == 0 || number == 1 ? number != 0 : dkr::runtime::netplay::rollback_policy::record_replay;
            } else if (key == "online_save_seed_mode") {
                g_online_save_seed_mode = std::clamp(number, 0, 2);
            } else if (key == "online_input_profile") {
                g_online_input_profile = std::clamp(number, 0, 3);
                dkr::runtime::platform::set_online_input_profile(static_cast<std::size_t>(g_online_input_profile));
            } else if (key == "friend_online_notifications") {
                g_friend_online_notifications = number != 0;
            } else if (key == "friend_online_notification_position") {
                g_friend_online_notification_position = std::clamp(number, 0, 3);
            } else if (key == "online_guide_acknowledged_version") {
                g_online_guide_acknowledged_version = std::clamp(number, 0, kOnlineGuideVersion);
            } else if (key == "modern_anisotropy") {
                dkr::runtime::enhancements::set_anisotropy_level(number);
            } else if (key == "modern_texture_lod_bias_hundredths") {
                dkr::runtime::enhancements::set_texture_lod_bias_hundredths(number);
            } else if (key == "modern_generate_texture_mipmaps") {
                dkr::runtime::enhancements::set_generated_mipmaps_requested(number != 0);
            } else if (key == "crt_enabled") {
                g_crt_enabled = number != 0;
            } else if (key == "crt_filter_index") {
                g_crt_filter_index = std::max(number, 0);
            } else if (key == "crt_scale_mode") {
                g_crt_scale_mode = std::clamp(number, 0, 1);
            } else if (key == "crt_strength") {
                g_crt_strength = std::clamp(number, 0, 1000) / 1000.0F;
            } else if (key == "maximum_detail") {
                dkr::runtime::enhancements::set_maximum_detail_enabled(number != 0);
            } else if (key == "modern_fov_offset") {
                dkr::runtime::enhancements::set_fov_offset(number);
            } else if (key == "magic_codes_persistent") {
                dkr::runtime::magic_codes::set_persistent_mask(static_cast<std::uint32_t>(std::max(number, 0)));
            } else if (key == "modern_view_distance_multiplier") {
                dkr::runtime::enhancements::set_view_distance_multiplier(number);
            } else if (key == "modern_scenery_settings_version") {
                modern_scenery_settings_v2 = number >= 2;
            } else if (key == "modern_split_screen_full_detail") {
                dkr::runtime::enhancements::set_split_screen_full_detail_enabled(number != 0);
            } else if (key == "modern_keep_hub_scenery") {
                dkr::runtime::enhancements::set_keep_hub_scenery_enabled(number != 0);
                if (number != 0 && !modern_scenery_settings_v2) {
                    // This key meant "keep all scenery rendered" before the
                    // granular controls existed. Preserve that intent once,
                    // then persist the scoped v2 representation.
                    dkr::runtime::enhancements::set_keep_track_scenery_enabled(true);
                    dkr::runtime::enhancements::set_keep_minigame_scenery_enabled(true);
                    dkr::runtime::enhancements::set_scenery_retention_mode(
                        dkr::runtime::enhancements::SceneryRetentionMode::VisibleAndAdjacent);
                    dkr::runtime::enhancements::set_water_lava_detail_multiplier(
                        dkr::runtime::enhancements::kMaximumWaterLavaDetailMultiplier);
                    migrated = true;
                }
            } else if (key == "modern_keep_track_scenery") {
                dkr::runtime::enhancements::set_keep_track_scenery_enabled(number != 0);
            } else if (key == "modern_keep_minigame_scenery") {
                dkr::runtime::enhancements::set_keep_minigame_scenery_enabled(number != 0);
            } else if (key == "modern_scenery_retention_mode") {
                dkr::runtime::enhancements::set_scenery_retention_mode(
                    dkr::runtime::enhancements::normalise_scenery_retention_mode(number));
            } else if (key == "modern_animated_scenery_distance_multiplier") {
                dkr::runtime::enhancements::set_animated_scenery_distance_multiplier(number);
            } else if (key == "modern_billboard_effect_distance_multiplier") {
                dkr::runtime::enhancements::set_billboard_effect_distance_multiplier(number);
            } else if (key == "modern_water_lava_detail_multiplier") {
                dkr::runtime::enhancements::set_water_lava_detail_multiplier(number);
            } else if (key == "modern_extended_culling") {
                dkr::runtime::enhancements::set_extended_culling_enabled(number != 0);
            } else if (key == "modern_frustum_guard_percent") {
                dkr::runtime::enhancements::set_frustum_guard_percent(number);
            } else if (key == "memory_pak") {
                dkr::runtime::pak::set_enabled(number != 0);
            } else if (key == "rumble") {
                dkr::runtime::platform::set_rumble_enabled(number != 0);
            } else if (key == "rumble_strength") {
                dkr::runtime::platform::set_rumble_strength(std::stof(value));
            } else if (key == "stick_deadzone") {
                dkr::runtime::input::set_stick_deadzone(std::stof(value));
            } else if (key == "stick_anti_deadzone") {
                dkr::runtime::input::set_stick_anti_deadzone(std::stof(value));
            } else if (key == "stick_sensitivity") {
                dkr::runtime::input::set_stick_sensitivity(std::stof(value));
            } else if (key == "stick_curve") {
                dkr::runtime::input::set_stick_curve(std::stof(value));
            } else if (key == "stick_x_inverted") {
                dkr::runtime::input::set_stick_x_inverted(number != 0);
            } else if (key == "stick_y_inverted") {
                dkr::runtime::input::set_stick_y_inverted(number != 0);
            } else if (key == "stick_x_inverted_car") {
                dkr::runtime::input::set_vehicle_stick_x_inverted(dkr::runtime::input::VehicleClass::Car, number != 0);
            } else if (key == "stick_x_inverted_hovercraft") {
                dkr::runtime::input::set_vehicle_stick_x_inverted(dkr::runtime::input::VehicleClass::Hovercraft,
                                                                  number != 0);
            } else if (key == "stick_x_inverted_plane") {
                dkr::runtime::input::set_vehicle_stick_x_inverted(dkr::runtime::input::VehicleClass::Plane,
                                                                  number != 0);
            } else if (key == "stick_y_inverted_car") {
                dkr::runtime::input::set_vehicle_stick_y_inverted(dkr::runtime::input::VehicleClass::Car, number != 0);
            } else if (key == "stick_y_inverted_hovercraft") {
                dkr::runtime::input::set_vehicle_stick_y_inverted(dkr::runtime::input::VehicleClass::Hovercraft,
                                                                  number != 0);
            } else if (key == "stick_y_inverted_plane") {
                dkr::runtime::input::set_vehicle_stick_y_inverted(dkr::runtime::input::VehicleClass::Plane,
                                                                  number != 0);
            } else if (key == "trigger_threshold") {
                dkr::runtime::input::set_trigger_threshold(std::stof(value));
            } else if (key == "quick_restart_enabled") {
                dkr::runtime::input::set_quick_restart_enabled(number != 0);
            } else if (key == "quick_restart_keyboard_primary") {
                shortcut_keyboard[0].primary = number;
            } else if (key == "quick_restart_keyboard_secondary") {
                shortcut_keyboard[0].secondary = number;
            } else if (key == "quick_restart_controller_primary") {
                shortcut_controller[0].primary = number;
            } else if (key == "quick_restart_controller_secondary") {
                shortcut_controller[0].secondary = number;
            } else if (key == "gyro_enabled") {
                dkr::runtime::input::set_gyro_enabled(number != 0);
            } else if (key == "gyro_sensitivity") {
                dkr::runtime::input::set_gyro_sensitivity(std::stof(value));
            } else if (key == "gyro_y_sensitivity") {
                dkr::runtime::input::set_gyro_y_sensitivity(std::stof(value));
            } else if (key == "gyro_deadzone") {
                dkr::runtime::input::set_gyro_deadzone(std::stof(value));
            } else if (key == "gyro_inverted") {
                dkr::runtime::input::set_gyro_inverted(number != 0);
            } else if (key == "gyro_y_inverted") {
                dkr::runtime::input::set_gyro_y_inverted(number != 0);
            } else if (key == "gyro_axis") {
                dkr::runtime::input::set_gyro_axis(number == static_cast<int>(dkr::runtime::input::GyroAxis::Yaw)
                                                       ? dkr::runtime::input::GyroAxis::Yaw
                                                       : dkr::runtime::input::GyroAxis::Roll);
            } else if (key == "input_backend") {
                const auto backend = number == static_cast<int>(dkr::runtime::platform::InputBackend::SDL2Compatibility)
                                         ? dkr::runtime::platform::InputBackend::SDL2Compatibility
                                     : number == static_cast<int>(dkr::runtime::platform::InputBackend::SDL3Native)
                                         ? dkr::runtime::platform::InputBackend::SDL3Native
                                         : dkr::runtime::platform::InputBackend::Automatic;
                dkr::runtime::platform::set_requested_input_backend(backend);
            } else if (key == "controller_assignment_mode") {
                assignment_mode = number == static_cast<int>(dkr::runtime::controllers::AssignmentMode::Manual)
                                      ? dkr::runtime::controllers::AssignmentMode::Manual
                                      : dkr::runtime::controllers::AssignmentMode::Automatic;
            } else if (key == "keyboard_player") {
                dkr::runtime::input::set_keyboard_player(number);
            } else if (key == "controller_binding_version") {
                controller_binding_version = number;
            } else if (LoadPlayerBindingSetting(key, number)) {
            } else if (LoadLegacyBindingSetting(key, number)) {
            }
        } catch (...) {
            std::fprintf(stderr, "[boot][settings] ignored malformed setting %s\n", key.c_str());
        }
    }
    // Windows cannot atomically replace the settings file while this reader
    // still owns an open handle. Migration may call SaveSettings below, so
    // release the read handle before attempting that replacement.
    input.close();
    // A file without the key may still hold what the v1.0.14 and v1.0.15 reload
    // did to it. It is checked this once; later choices are the player's.
    if (controller_binding_version < 1) {
        std::size_t restored = 0;
        for (std::size_t player = 0; player < dkr::runtime::input::kPlayerCount; ++player) {
            restored += dkr::runtime::input::repair_reload_unbound_defaults(
                player, dkr::runtime::driving::profile(static_cast<unsigned>(player)).enabled);
        }
        if (restored != 0) {
            std::fprintf(stderr, "[boot][settings] restored %zu controller bindings an earlier version unbound\n",
                         restored);
        }
        migrated = true;
    }
    // Canonicalize legacy backend flags after reading the complete file.
    // Retain valid delay/player/development preferences, not the removed modes.
    const bool migrated_rollback_backend = !has_legacy_backend_setting || !has_automatic_backend_setting ||
                                           !has_rollback_optin_setting || g_online_synchronization != 0 ||
                                           !g_online_experimental_rollback || g_online_automatic_backend;
    g_online_synchronization = 0;
    g_online_experimental_rollback = true;
    g_online_automatic_backend = false;
    migrated |= migrated_rollback_backend; // Persist only after every setting owner has loaded.
    ApplyLoadedSound(sound_loaded);
    ApplyLoadedOverlays(overlay_loaded);
    if (settings_version < 8) {
        // The former global gamepad map becomes the starting point for every
        // local player. Keyboard ownership remains Player 1, matching all
        // existing single-player settings and avoiding duplicate key input.
        for (std::size_t player = 1; player < dkr::runtime::input::kPlayerCount; ++player) {
            dkr::runtime::input::copy_bindings(0U, player);
        }
        dkr::runtime::input::set_keyboard_player(0);
        assignment_mode = dkr::runtime::controllers::AssignmentMode::Automatic;
        migrated = true;
    }
    if (settings_version == 8 && settings_complete && profile_value_valid) {
        // Version 9 adds secondary controller bindings, per-vehicle axis
        // direction, configurable shortcuts, and online overlay preferences.
        // Every addition is opt-in or begins from the established v8 value.
        migrated = true;
    }
    dkr::runtime::platform::restore_controller_assignments(assignment_mode, controller_assignments);
    for (std::size_t index = 0; index < shortcut_keyboard.size(); ++index) {
        const auto action = static_cast<dkr::runtime::input::ShortcutAction>(index);
        dkr::runtime::input::set_shortcut_keyboard_binding(action, shortcut_keyboard[index]);
        dkr::runtime::input::set_shortcut_controller_binding(action, shortcut_controller[index]);
    }
    // Early launcher builds defaulted to 8x MSAA, which can turn busy races
    // GPU-bound at high desktop resolutions. Migrate that one legacy default
    // to 2x; users can still explicitly choose 4x or 8x afterwards.
    if (settings_version < 2 && config.msaa_option == Antialiasing::MSAA8X) {
        config.msaa_option = Antialiasing::MSAA2X;
        migrated = true;
        std::fprintf(stderr, "[boot][settings] migrated legacy MSAA 8x default to 2x\n");
    }
    const auto resolved_profile =
        dkr::runtime::enhancements::resolve_settings_profile(settings_version, settings_complete, profile);
    if (settings_version < dkr::runtime::enhancements::kOldestCompatibleSettingsVersion ||
        settings_version > dkr::runtime::enhancements::kCurrentSettingsVersion || !settings_complete ||
        !profile_value_valid) {
        // Every settings file from before the hardened profile boundary, and
        // every truncated v4 write, becomes Accurate. Preserve the old refresh
        // preference as Modern's remembered value without activating it.
        if (config.rr_option == RefreshRate::Display || config.rr_option == RefreshRate::Manual) {
            g_modern_refresh_mode = config.rr_option;
            g_modern_refresh_target = dkr::runtime::enhancements::clamp_presentation_rate(config.rr_manual_value);
        }
        RememberModernGraphics(config);
        profile = resolved_profile;
        migrated = true;
        if (settings_version >= 4 && !settings_complete) {
            std::fprintf(stderr, "[boot][settings] incomplete settings file; "
                                 "falling back to Accurate\n");
        }
    }
    if (settings_version == 6 && settings_complete && profile_value_valid) {
        // Version 7 adds only opt-in controls. Preserve the proven v6 profile
        // and initialise the new shortcut as disabled.
        dkr::runtime::input::set_quick_restart_enabled(false);
        migrated = true;
    }
    if (!dkr::display::loaded)
        migrated = true;
    dkr::display::migrate(int(g_modern_resolution), int(g_modern_aspect), g_modern_downsample);
    // Older Accurate profiles wrote Auto to graphics_api even when the
    // player had selected a hardware backend in Modern.
    if (config.api_option == GraphicsApi::Auto)
        config.api_option = legacy_modern_api;
    const bool legacy_cpu_scale = render_mode == software::Mode::CpuOnly && !cpu_resolution_scale;
    software::cpu_scale.store(
        software::clamp_cpu_scale(cpu_resolution_scale.value_or(legacy_cpu_scale ? g_accurate_resolution_scale : 1)));
    software::assisted_scale.store(software::clamp_assisted_scale(gpu_resolution_scale));
    software::requested.store(render_mode);
    migrated |= legacy_cpu_scale;
    profile = software::accurate_required() ? decltype(profile)::Accurate : resolved_profile;
    dkr::runtime::enhancements::set_presentation_profile(profile);
    ApplyProfileGraphics(config, profile);
    config.developer_mode = false;
    ultramodern::renderer::set_graphics_config(config);
    if (migrated) {
        SaveSettings();
    }
}

void SaveLastRom(const std::filesystem::path& path) {
    std::ofstream output(LastRomPath(), std::ios::trunc);
    output << PathUtf8(path);
}

std::optional<std::filesystem::path> LoadLastRom() {
    std::ifstream input(LastRomPath());
    std::string path;
    std::getline(input, path);
    if (path.empty()) {
        return std::nullopt;
    }
    return std::filesystem::u8path(path);
}

std::string Lowercase(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char character) { return static_cast<char>(std::tolower(character)); });
    return value;
}

std::filesystem::path NormalizeRomPath(const std::filesystem::path& path) {
    std::error_code error;
    std::filesystem::path normalized = std::filesystem::weakly_canonical(path, error);
    if (!error) {
        return normalized;
    }
    error.clear();
    normalized = std::filesystem::absolute(path, error);
    return error ? path.lexically_normal() : normalized.lexically_normal();
}

std::string RomPathKey(const std::filesystem::path& path) {
    std::string key = PathUtf8(NormalizeRomPath(path));
#if defined(_WIN32)
    key = Lowercase(std::move(key));
#endif
    return key;
}

bool IsInternalRomCachePath(const std::filesystem::path& path) {
    return !path.empty() && RomPathKey(path.parent_path()) == RomPathKey(g_config_directory / "rom-cache");
}

std::string RomCatalogLabel(const dkr::runtime::rom::Identity& identity) {
    switch (identity.revision) {
    case dkr::runtime::rom::Revision::UsV77:
        return "Diddy Kong Racing - US v1.0";
    case dkr::runtime::rom::Revision::UsV80:
        return "Diddy Kong Racing - US v1.1";
    case dkr::runtime::rom::Revision::JpnV79:
    case dkr::runtime::rom::Revision::PalV80:
        return std::string(dkr::runtime::rom::revision_name(identity.revision));
    default:
        return "Unsupported Diddy Kong Racing revision";
    }
}

bool SaveRomCatalog(const std::vector<RomCatalogEntry>& catalog) {
    std::error_code error;
    std::filesystem::create_directories(g_config_directory, error);
    if (error) {
        return false;
    }
    const std::filesystem::path destination = RomCatalogPath();
    std::filesystem::path temporary = destination;
    temporary += ".tmp";
    {
        std::ofstream output(temporary, std::ios::trunc);
        if (!output) {
            return false;
        }
        for (const RomCatalogEntry& entry : catalog) {
            output << PathUtf8(entry.path) << '\n';
        }
        output.flush();
        if (!output) {
            output.close();
            std::filesystem::remove(temporary, error);
            return false;
        }
    }
    if (!ReplaceSettingsFile(temporary, destination)) {
        std::filesystem::remove(temporary, error);
        return false;
    }
    return true;
}

std::vector<RomCatalogEntry> LoadRomCatalog() {
    std::vector<RomCatalogEntry> catalog;
    std::ifstream input(RomCatalogPath());
    if (!input) {
        return catalog;
    }
    bool cleaned = false;
    std::string encoded_path;
    while (std::getline(input, encoded_path)) {
        if (!encoded_path.empty() && encoded_path.back() == '\r') {
            encoded_path.pop_back();
        }
        if (encoded_path.empty()) {
            cleaned = true;
            continue;
        }
        const std::filesystem::path path = NormalizeRomPath(std::filesystem::u8path(encoded_path));
        const std::string key = RomPathKey(path);
        if (IsInternalRomCachePath(path)) {
            cleaned = true;
            continue;
        }
        if (std::any_of(catalog.begin(), catalog.end(),
                        [&](const RomCatalogEntry& entry) { return entry.key == key; })) {
            cleaned = true;
            continue;
        }
        std::error_code file_error;
        if (!std::filesystem::is_regular_file(path, file_error) || file_error) {
            cleaned = true;
            continue;
        }
        const auto identity = dkr::runtime::rom::inspect(path);
        if (dkr::runtime::rom::is_temporarily_disabled(identity.revision)) {
            cleaned = true;
            continue;
        }
        const std::string label =
            identity.supported() ? RomCatalogLabel(identity) : "Imported Game Pak - " + PathUtf8(path.filename());
        catalog.push_back({path, label, key});
    }
    if (cleaned) {
        input.close();
        SaveRomCatalog(catalog);
    }
    return catalog;
}

void RememberRomInCatalog(const std::filesystem::path& path, const dkr::runtime::rom::Identity& identity,
                          std::vector<RomCatalogEntry>& catalog) {
    const std::filesystem::path normalized = NormalizeRomPath(path);
    if (IsInternalRomCachePath(normalized)) {
        return;
    }
    const std::string key = RomPathKey(normalized);
    const std::string label = RomCatalogLabel(identity);
    const auto existing =
        std::find_if(catalog.begin(), catalog.end(), [&](const RomCatalogEntry& entry) { return entry.key == key; });
    if (existing == catalog.end()) {
        catalog.push_back({normalized, label, key});
        SaveRomCatalog(catalog);
        return;
    }
    if (existing->path != normalized || existing->label != label) {
        existing->path = normalized;
        existing->label = label;
        existing->key = key;
        SaveRomCatalog(catalog);
    }
}

void CommitRomSelection(const std::filesystem::path& path, const dkr::runtime::rom::Identity& identity,
                        std::filesystem::path& selected, std::vector<RomCatalogEntry>& catalog, std::string& status,
                        dkr::runtime::rom::Revision& revision) {
    selected = NormalizeRomPath(path);
    revision = identity.revision;
    g_mod_browser_revision = identity.revision == dkr::runtime::rom::Revision::UsV80   ? 2U
                             : identity.revision == dkr::runtime::rom::Revision::UsV77 ? 1U
                                                                                       : 0U;
    if (dkr::runtime::saves::select_personal_adventure(identity.revision)) {
        InvalidateSaveManagerViewCache();
    }
    SaveLastRom(selected);
    RememberRomInCatalog(selected, identity, catalog);
    status = dkr::runtime::rom::describe(identity) + ". Ready to race!";
}

bool SelectCatalogRom(const RomCatalogEntry& entry, std::filesystem::path& selected,
                      std::vector<RomCatalogEntry>& catalog, std::string& status,
                      dkr::runtime::rom::Revision& revision) {
    std::string error;
    dkr::runtime::rom::Identity identity{};
    if (!dkr::runtime::ValidateRomForLauncher(entry.path, identity, error)) {
        status = error;
        const std::string invalid_key = RomPathKey(entry.path);
        std::erase_if(catalog, [&](const RomCatalogEntry& candidate) { return candidate.key == invalid_key; });
        SaveRomCatalog(catalog);
        return false;
    }
    CommitRomSelection(entry.path, identity, selected, catalog, status, revision);
    return true;
}

#if defined(DKR_IOS)
// Files and Open In put ROMs in Documents. The container path changes when the
// app is reinstalled, so the remembered absolute paths can't be the only record.
void AddDocumentsRomsToCatalog(std::vector<RomCatalogEntry>& catalog) {
    std::error_code error;
    const std::filesystem::path documents = dkr::runtime::ios::documents_directory();
    if (documents.empty()) {
        return;
    }
    std::filesystem::directory_iterator it(documents, error);
    for (; !error && it != std::filesystem::directory_iterator(); it.increment(error)) {
        std::error_code entry_error;
        if (!it->is_regular_file(entry_error) || entry_error || !dkr::library_ui::is_rom_file(it->path())) {
            continue;
        }
        std::string validation_error;
        dkr::runtime::rom::Identity identity{};
        if (dkr::runtime::ValidateRomForLauncher(it->path(), identity, validation_error)) {
            RememberRomInCatalog(it->path(), identity, catalog);
        }
    }
}
#endif

bool ImportCrtFilterWithDialog() {
    // The Vulkan Inspector pool reserves one descriptor for the font atlas and
    // provides 63 image descriptors. Six are used by the built-in masks, so
    // cap the imported catalogue before a live session can exhaust the pool.
    // Uploaded masks are deliberately retained until renderer shutdown to
    // avoid freeing an image that an in-flight presentation still references.
    constexpr std::size_t maximum_crt_filters = 63;
    if (g_crt_filters.size() >= maximum_crt_filters) {
        g_crt_status = "The CRT filter library is full. Remove a custom filter from the "
                       "local filters folder before importing another.";
        return false;
    }
    if (NFD_Init() != NFD_OKAY) {
        g_crt_status = "The system file picker could not be initialized.";
        return false;
    }
    nfdu8char_t* result = nullptr;
    const nfdfilteritem_t filters[] = {{"PNG image", "png"}};
    const nfdresult_t dialog = NFD_OpenDialogU8(&result, filters, 1, nullptr);
    if (dialog != NFD_OKAY) {
        if (dialog == NFD_ERROR)
            g_crt_status = NFD_GetError();
        NFD_Quit();
        return false;
    }
    const std::filesystem::path source = std::filesystem::u8path(result);
    NFD_FreePathU8(result);
    NFD_Quit();

    std::error_code error;
    constexpr std::uintmax_t maximum_filter_bytes = 64U * 1024U * 1024U;
    const std::uintmax_t size = std::filesystem::file_size(source, error);
    if (error || size == 0 || size > maximum_filter_bytes) {
        g_crt_status = "Choose a valid PNG filter no larger than 64 MB.";
        return false;
    }
    const std::filesystem::path custom_directory = g_config_directory / "filters";
    std::filesystem::create_directories(custom_directory, error);
    if (error) {
        g_crt_status = "The custom filter folder could not be created.";
        return false;
    }
    std::string stem = source.stem().string();
    if (stem.empty())
        stem = "custom-filter";
    std::filesystem::path destination = custom_directory / (stem + ".png");
    for (int suffix = 2; std::filesystem::exists(destination, error) && suffix < 1000; ++suffix) {
        destination = custom_directory / (stem + "-" + std::to_string(suffix) + ".png");
    }
    std::filesystem::copy_file(source, destination, std::filesystem::copy_options::none, error);
    if (error) {
        g_crt_status = "The custom filter could not be imported: " + error.message();
        return false;
    }
    RefreshCrtFilters();
    for (std::size_t index = 0; index < g_crt_filters.size(); ++index) {
        if (g_crt_filters[index].path == destination) {
            g_crt_filter_index = static_cast<int>(index);
            break;
        }
    }
    g_crt_enabled = true;
    g_crt_status = "Imported " + destination.filename().string() + ".";
    SaveSettings();
    return true;
}

bool TexturePackImportRunning() {
    std::scoped_lock lock(g_texture_import_mutex);
    return g_texture_import_state.running;
}

bool StartTexturePackImport(const std::filesystem::path& source,
                            const dkr::runtime::texture_packs::TrackPackOwner* owner = nullptr,
                            const std::filesystem::path& import_temp = {}) {
    {
        std::scoped_lock lock(g_texture_import_mutex);
        if (g_texture_import_state.running || dkr::store::installations().view()->busy)
            return false;
    }
    std::optional<dkr::runtime::texture_packs::TrackPackOwner> owner_copy;
    if (owner != nullptr) {
        owner_copy = *owner;
    }
    const std::filesystem::path import_temp_copy = import_temp;

    // A completed jthread remains joinable until joined. Retire it before
    // assigning the next worker, outside the state mutex so its final update
    // can never deadlock against this thread.
    if (g_texture_import_worker.joinable()) {
        g_texture_import_worker.join();
    }

    g_texture_import_cancel_requested.store(false, std::memory_order_release);
    {
        std::scoped_lock lock(g_texture_import_mutex);
        g_texture_import_state = {};
        g_texture_import_state.running = true;
        g_texture_import_state.modal_visible = true;
        g_texture_import_state.progress = 0.0F;
        g_texture_import_state.stage = "Preparing texture-pack import";
    }

    g_texture_import_worker = std::jthread([source, owner_copy, import_temp_copy](std::stop_token stop_token) {
        std::string status;
        const auto progress = [stop_token](const dkr::runtime::texture_packs::ImportProgress& update) {
            {
                std::scoped_lock lock(g_texture_import_mutex);
                g_texture_import_state.progress = update.fraction;
                g_texture_import_state.stage = update.stage;
                g_texture_import_state.commit_started = update.commit_started;
            }
            if (update.commit_started)
                return true;
            return !stop_token.stop_requested() && !g_texture_import_cancel_requested.load(std::memory_order_acquire);
        };
        bool imported = false;
        try {
            imported = dkr::runtime::texture_packs::import_archive(source, status, progress,
                                                                   owner_copy ? &*owner_copy : nullptr);
        } catch (const std::exception& exception) {
            status = "Texture-pack import stopped safely: ";
            status += exception.what();
        } catch (...) {
            status = "Texture-pack import stopped safely because archive "
                     "processing raised an unknown error.";
        }
        if (!import_temp_copy.empty()) {
            dkr::runtime::custom_tracks::discard_install_temp(import_temp_copy);
        }
        std::scoped_lock lock(g_texture_import_mutex);
        g_texture_import_state.running = false;
        g_texture_import_state.finished = true;
        g_texture_import_state.succeeded = imported;
        g_texture_import_state.result = status;
        if (imported) {
            g_texture_import_state.progress = 1.0F;
            g_texture_import_state.stage = "Texture pack imported";
        } else if (g_texture_import_state.stage.empty()) {
            g_texture_import_state.stage = "Texture-pack import stopped";
        }
    });
    return true;
}

// A native file or folder picker is modal: it pumps its own message loop for as
// long as the player browses. The in-game overlay is drawn on the graphics
// thread, inside update_screen, so a picker opened there stalls every graphics
// task in flight - the game's scheduler then drops the late completion and
// main_game_loop waits on it forever. Pickers, and the file work that follows
// them, therefore run on their own thread; the job hands back a completion
// that PumpDialogJob runs on the UI thread on a later frame.
dkr::library_ui::DialogJobs g_dialog_jobs;

bool DialogJobRunning() {
    return SharedSaveBusy() || g_dialog_jobs.busy();
}

bool StartDialogJob(std::function<std::function<void()>()> job) {
    return g_dialog_jobs.start([job = std::move(job)] {
        std::function<void()> finish;
        try {
            finish = job();
        } catch (const std::exception& exception) {
            const std::string message = std::string("The picker stopped safely: ") + exception.what();
            finish = [message] {
                g_track_import_status = message;
                g_texture_pack_status = message;
            };
        } catch (...) {
            finish = [] {
                g_track_import_status = "The picker stopped safely.";
                g_texture_pack_status = "The picker stopped safely.";
            };
        }
        return finish;
    });
}

// Runs a finished job's completion. Called once per frame on the UI thread.
void PumpDialogJob() {
    g_dialog_jobs.pump();
}

// A folder picker, for the dialog-job thread (which owns its own COM
// initialization). False with an empty error means the player cancelled.
bool PickFolder(std::filesystem::path& chosen, std::string& error) {
    if (NFD_Init() != NFD_OKAY) {
        error = "The system folder picker could not be initialized.";
        return false;
    }
    nfdu8char_t* result = nullptr;
    const nfdresult_t dialog = NFD_PickFolderU8(&result, nullptr);
    if (dialog == NFD_OKAY) {
        chosen = std::filesystem::u8path(result);
        NFD_FreePathU8(result);
    } else if (dialog == NFD_ERROR) {
        error = NFD_GetError();
    }
    NFD_Quit();
    return dialog == NFD_OKAY;
}

bool ImportTexturePackWithDialog() {
    if (TexturePackImportRunning())
        return false;
    return StartDialogJob([]() -> std::function<void()> {
        if (NFD_Init() != NFD_OKAY) {
            return [] { g_texture_pack_status = "The system file picker could not be initialized."; };
        }
        nfdu8char_t* result = nullptr;
        const nfdfilteritem_t filters[] = {
            {"Texture-pack archive", "zip,rtz"},
        };
        const nfdresult_t dialog = NFD_OpenDialogU8(&result, filters, 1, nullptr);
        std::filesystem::path source;
        std::string error;
        if (dialog == NFD_OKAY) {
            source = std::filesystem::u8path(result);
            NFD_FreePathU8(result);
        } else if (dialog == NFD_ERROR) {
            error = NFD_GetError();
        }
        NFD_Quit();
        if (source.empty()) {
            return [error] {
                if (!error.empty())
                    g_texture_pack_status = error;
            };
        }
        return [source] { StartTexturePackImport(source); };
    });
}

void ImportLegacyModWithDialog() {
    if (g_legacy_imports.snapshot().busy || dkr::store::installations().view()->busy)
        return;
    if (NFD_Init() != NFD_OKAY) {
        g_legacy_import_status = "The system file picker could not be initialized.";
        return;
    }
    nfdu8char_t* result = nullptr;
    const nfdfilteritem_t filters[] = {{"Legacy DKR patch or archive", "xdelta,zip"}};
    const auto dialog = NFD_OpenDialogU8(&result, filters, 1, nullptr);
    std::filesystem::path source;
    if (dialog == NFD_OKAY) {
        source = std::filesystem::u8path(result);
        NFD_FreePathU8(result);
    } else if (dialog == NFD_ERROR) {
        g_legacy_import_status = NFD_GetError();
    }
    NFD_Quit();
    if (source.empty())
        return;
    std::vector<std::filesystem::path> roms;
    for (const auto& entry : LoadRomCatalog()) {
        if (roms.size() == 8)
            break;
        roms.push_back(entry.path);
    }
    g_legacy_import_status.clear();
    g_legacy_imports.import_file(std::move(source), std::move(roms));
}

void ImportVehicleWithDialog();
void ReleaseVehicleTextures();
void ImportMagicCodeWithDialog() {
    if (g_code_library.view()->busy)
        return;
    if (NFD_Init() != NFD_OKAY) {
        g_legacy_import_status = "The file picker could not open.";
        return;
    }
    nfdu8char_t* result = nullptr;
    const nfdfilteritem_t filters[] = {{"Custom Magic Code", "nrm,dkrcode"}};
    const auto dialog = NFD_OpenDialogU8(&result, filters, 1, nullptr);
    std::filesystem::path source;
    if (dialog == NFD_OKAY) {
        source = std::filesystem::u8path(result);
        NFD_FreePathU8(result);
    } else if (dialog == NFD_ERROR)
        g_legacy_import_status = NFD_GetError();
    NFD_Quit();
    if (!source.empty())
        g_code_library.import_file(std::move(source));
}

bool ImportAdventureWithDialog(bool modded) {
    if (SharedSaveBusy())
        return false;
    if (NFD_Init() != NFD_OKAY) {
        g_save_manager_status = "The system file picker could not be opened.";
        return false;
    }
    nfdu8char_t* result = nullptr;
    const nfdfilteritem_t filters[] = {{"DKR Adventure save", "bin,eep"}};
    const auto dialog = NFD_OpenDialogU8(&result, filters, 1, nullptr);
    if (dialog == NFD_OKAY) {
        g_shared_save_import = {std::filesystem::u8path(result), 0, 0, modded};
        NFD_FreePathU8(result);
    } else if (dialog == NFD_ERROR)
        g_save_manager_status = NFD_GetError();
    NFD_Quit();
    return dialog == NFD_OKAY;
}

bool ExportAdventureWithDialog(
    const std::filesystem::path& source = {},
    dkr::runtime::saves::StoredSaveKind kind = dkr::runtime::saves::StoredSaveKind::Adventure) {
    if (NFD_Init() != NFD_OKAY) {
        g_save_manager_status = "The system file picker could not be initialized.";
        return false;
    }
    nfdu8char_t* result = nullptr;
    const bool pak = kind == dkr::runtime::saves::StoredSaveKind::ControllerPak;
    const nfdfilteritem_t filters[] = {{pak ? "DKR Controller Pak" : "DKR stored save", pak ? "mpk" : "bin"}};
    const nfdresult_t dialog =
        NFD_SaveDialogU8(&result, filters, 1, nullptr,
                         pak                                                             ? "dkr-controller-pak.mpk"
                         : kind == dkr::runtime::saves::StoredSaveKind::ExperimentalPaks ? "dkr-online-paks.bin"
                                                                                         : "dkr-adventure-save.bin");
    bool exported = false;
    if (dialog == NFD_OKAY) {
        auto destination = std::filesystem::u8path(result);
        NFD_FreePathU8(result);
        if (destination.extension().empty()) {
            destination += pak ? ".mpk" : ".bin";
        }
        std::string error;
        const auto selected = source.empty() ? dkr::runtime::saves::adventure_info().path : source;
        exported = BeginSharedSaveJob(
            [selected, destination, kind](std::string& error) {
                return dkr::runtime::saves::export_stored_save(selected, destination, kind, error);
            },
            "Save exported.");
        g_save_manager_status = exported ? "Exporting save..." : error;
    } else if (dialog == NFD_ERROR) {
        g_save_manager_status = NFD_GetError();
    }
    NFD_Quit();
    return exported;
}

bool ImportSaveBundleWithDialog(bool modded) {
    if (SharedSaveBusy())
        return false;
    if (NFD_Init() != NFD_OKAY) {
        g_save_manager_status = "The system file picker could not be opened.";
        return false;
    }
    nfdu8char_t* result = nullptr;
    const nfdfilteritem_t filters[] = {{"DKR-R save bundle", "dkrsave"}};
    const auto dialog = NFD_OpenDialogU8(&result, filters, 1, nullptr);
    if (dialog == NFD_OKAY) {
        g_shared_save_import = {std::filesystem::u8path(result), 1, 0, modded};
        NFD_FreePathU8(result);
    } else if (dialog == NFD_ERROR)
        g_save_manager_status = NFD_GetError();
    NFD_Quit();
    return dialog == NFD_OKAY;
}

bool ExportSaveBundleWithDialog(bool modded) {
    if (NFD_Init() != NFD_OKAY) {
        g_save_manager_status = "The system file picker could not be initialized.";
        return false;
    }
    nfdchar_t* result = nullptr;
    const nfdfilteritem_t filters[] = {{"DKR-R save bundle", "dkrsave"}};
    const nfdresult_t dialog =
        NFD_SaveDialogU8(&result, filters, 1, nullptr, modded ? "dkr-modded.dkrsave" : "dkr-vanilla.dkrsave");
    bool exported = false;
    if (dialog == NFD_OKAY) {
        auto destination = std::filesystem::u8path(result);
        NFD_FreePathU8(result);
        if (destination.extension().empty()) {
            destination += ".dkrsave";
        }
        std::string error;
        exported = BeginSharedSaveJob(
            [destination, modded](std::string& error) {
                return dkr::runtime::saves::export_bundle(destination, error, modded);
            },
            "Save bundle exported.");
        g_save_manager_status = exported ? "Exporting save bundle..." : error;
    } else if (dialog == NFD_ERROR) {
        g_save_manager_status = NFD_GetError();
    }
    NFD_Quit();
    return exported;
}

bool ImportControllerMappingsWithDialog() {
    if (NFD_Init() != NFD_OKAY) {
        g_controller_mapping_status = "The system file picker could not be initialized.";
        return false;
    }
    nfdu8char_t* result = nullptr;
    const nfdfilteritem_t filters[] = {
        {"SDL controller mappings", "txt,db"},
    };
    const nfdresult_t dialog = NFD_OpenDialogU8(&result, filters, 1, nullptr);
    bool imported = false;
    if (dialog == NFD_OKAY) {
        const std::filesystem::path source = std::filesystem::u8path(result);
        NFD_FreePathU8(result);
        imported = dkr::runtime::platform::import_controller_mappings(source, g_controller_mapping_status);
    } else if (dialog == NFD_ERROR) {
        g_controller_mapping_status = NFD_GetError();
    }
    NFD_Quit();
    return imported;
}

bool ExportControllerMappingsWithDialog() {
    if (NFD_Init() != NFD_OKAY) {
        g_controller_mapping_status = "The system file picker could not be initialized.";
        return false;
    }
    nfdu8char_t* result = nullptr;
    const nfdfilteritem_t filters[] = {
        {"SDL controller mappings", "txt"},
    };
    const nfdresult_t dialog = NFD_SaveDialogU8(&result, filters, 1, nullptr, "dkr-r-controller-mappings.txt");
    bool exported = false;
    if (dialog == NFD_OKAY) {
        std::filesystem::path destination = std::filesystem::u8path(result);
        NFD_FreePathU8(result);
        if (destination.extension().empty()) {
            destination += ".txt";
        }
        exported = dkr::runtime::platform::export_controller_mappings(destination, g_controller_mapping_status);
    } else if (dialog == NFD_ERROR) {
        g_controller_mapping_status = NFD_GetError();
    }
    NFD_Quit();
    return exported;
}

void DrawRaceBadge(const char* label, const ImVec4& color, float width = 0.0F);

bool BeginPaddedChild(const char* id, const ImVec2& size, bool border = true, ImGuiWindowFlags flags = 0,
                      const ImVec2& padding = {18.0F, 16.0F}) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, padding);
    const bool visible = ImGui::BeginChild(id, size, border, flags);
    ImGui::PopStyleVar();
    return visible;
}

#include "launcher/runtime_messages_ui.inl"

bool BeginPaddedModal(const char* name, ImGuiWindowFlags flags = 0, const ImVec2& padding = {26.0F, 24.0F}) {
#if defined(__ANDROID__) || defined(DKR_IOS)
    dkr::runtime::mobile::constrain_modal();
    flags &= ~(ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    if (g_paddock_modal_windows > 0)
        return BeginPaddockModalWindow(name, flags);
#else
    if (g_paddock_modal_windows > 0) {
        if (ImGui::IsPopupOpen(name)) {
            const ImVec2 screen = ImGui::GetMainViewport()->WorkSize;
            ImGui::SetNextWindowSizeConstraints({0.F, 0.F},
                                                {std::max(1.F, screen.x - 24.F), std::max(1.F, screen.y - 40.F)});
        }
        return BeginPaddockModalWindow(name,
                                       flags & ~(ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse));
    }
#endif
        // Fit smaller screens without changing normal-size layouts. Let the
        // dialog scroll if needed so its actions remain reachable by controller.
#if !defined(__ANDROID__) && !defined(DKR_IOS)
    flags &= ~(ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowSizeConstraints({0.0F, 0.0F},
                                        {std::max(screen.x - 24.0F, 1.0F), std::max(screen.y - 40.0F, 1.0F)});
#endif
    const bool visible = dkr::runtime::ui::begin_dialog_modal(name, nullptr, flags, padding);
    if (visible)
        g_paddock_modal_frame = ImGui::GetFrameCount();
    return visible;
}

void DrawTexturePackImportModal() {
    TextureImportState state;
    {
        std::scoped_lock lock(g_texture_import_mutex);
        state = g_texture_import_state;
    }
    if (!state.modal_visible)
        return;

    constexpr const char* popup_name = "Importing texture pack";
    ImGui::OpenPopup(popup_name);
    ImGui::SetNextWindowSize({540.0F, 0.0F}, ImGuiCond_Appearing);
    const PaddockFlatScope paddock;
    if (!BeginPaddockModalWindow(popup_name, ImGuiWindowFlags_AlwaysAutoResize)) {
        return;
    }

    if (!state.running)
        PaddockText(PaddockReading(16.F, true), PaddockRgb(0xFFF5D8),
                    state.succeeded ? "TEXTURE PACK IMPORTED" : "TEXTURE PACK COULDN'T BE IMPORTED",
                    ImGui::GetContentRegionAvail().x);
    ImGui::Dummy({0.0F, 8.0F});
    ImGui::TextWrapped("%s", state.stage.empty() ? "Inspecting the selected archive..."
                                                 : dkr::runtime::copy::progress(state.stage).c_str());
    ImGui::Dummy({0.0F, 8.0F});
    ImGui::ProgressBar(std::clamp(state.progress, 0.0F, 1.0F), {ImGui::GetContentRegionAvail().x, 28.0F});

    if (state.running) {
        ImGui::Dummy({0.0F, 10.0F});
        if (state.commit_started) {
            ImGui::TextDisabled("Finishing installation...");
        } else if (ImGui::Button("CANCEL IMPORT", {170.0F, 42.0F})) {
            g_texture_import_cancel_requested.store(true, std::memory_order_release);
        }
    } else {
        ImGui::Dummy({0.0F, 10.0F});
        if (!state.result.empty()) {
            if (state.succeeded)
                ImGui::TextWrapped("%s", state.result.c_str());
            else
                DrawIssue(state.result, dkr::runtime::copy::Area::Textures);
        }
        ImGui::Dummy({0.0F, 8.0F});
        if (ImGui::Button(state.succeeded ? "DONE" : "CLOSE", {170.0F, 42.0F})) {
            g_texture_pack_status = state.result;
            {
                std::scoped_lock lock(g_texture_import_mutex);
                g_texture_import_state.modal_visible = false;
            }
            ImGui::CloseCurrentPopup();
        }
    }
    ImGui::EndPopup();
}

void DrawLegacyModImportModal() {
    g_legacy_imports.tick();
    const auto state = g_legacy_imports.snapshot();
    if (!state.modal)
        return;
    constexpr const char* name = "Import and manage mods";
    ImGui::OpenPopup(name);
    ImGui::SetNextWindowSize({std::min(600.0F, ImGui::GetIO().DisplaySize.x - 48.0F), 0.0F}, ImGuiCond_Appearing);
    if (!BeginPaddedModal(name, ImGuiWindowFlags_AlwaysAutoResize))
        return;
    ImGui::TextUnformatted(state.busy ? "PREPARING MODS" : "MOD LIBRARY");
    ImGui::Dummy({0.0F, 8.0F});
    if (state.busy) {
        const auto cursor = ImGui::GetCursorScreenPos();
        const float angle = static_cast<float>(ImGui::GetTime() * 4.0);
        auto* draw = ImGui::GetWindowDrawList();
        draw->PathArcTo({cursor.x + 12.0F, cursor.y + 12.0F}, 9.0F, angle, angle + 4.5F, 24);
        draw->PathStroke(ImGui::GetColorU32(kWarm), 0, 3.0F);
        ImGui::Dummy({28.0F, 26.0F});
        ImGui::TextWrapped("%s", dkr::runtime::copy::progress(state.stage).c_str());
        if (state.imports_total) {
            ImGui::ProgressBar(static_cast<float>(state.imports_completed) / state.imports_total, {-1.0F, 0.0F});
            ImGui::Text("Source imports completed: %u of %u", state.imports_completed, state.imports_total);
        }
        if (state.total)
            ImGui::Text("Patch %u of %u", state.completed, state.total);
        ImGui::TextWrapped("Cancel stops before the next installation. Completed imports are kept.");
        ImGui::Dummy({0.0F, 10.0F});
        if (ImGui::Button("CANCEL OPERATION", {ImGui::GetContentRegionAvail().x, 42.0F}))
            g_legacy_imports.cancel();
    } else {
        if (!state.succeeded)
            DrawIssue(state.result, dkr::runtime::copy::Area::Mods);
        else {
            ImGui::TextUnformatted("Mods updated.");
            DrawTechnicalDetails(state.result, "Import results");
        }
        ImGui::Dummy({0.0F, 10.0F});
        if (ImGui::Button("DONE", {ImGui::GetContentRegionAvail().x, 42.0F})) {
            g_legacy_imports.dismiss();
            ImGui::CloseCurrentPopup();
        }
    }
    ImGui::EndPopup();
}

void DrawPaddockLegacyModImportModal() {
    const PaddockFlatScope paddock;
    ++g_paddock_modal_windows;
    DrawLegacyModImportModal();
    --g_paddock_modal_windows;
}

void DrawModLaunchModal() {
    const auto state = g_mod_launch.snapshot();
    static bool hidden = false;
    if (!state.modal || !state.busy)
        hidden = false;
    if (!state.modal)
        return;
    if (hidden) {
        const auto* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos({vp->WorkPos.x + vp->WorkSize.x - 16.F, vp->WorkPos.y + 16.F}, ImGuiCond_Always,
                                {1.F, 0.F});
        if (ImGui::Begin("##launch-progress", nullptr,
                         ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                             ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing)) {
            if (PaddockButton("Show launch progress", PaddockButtonKind::Settings))
                hidden = false;
        }
        ImGui::End();
        return;
    }
    constexpr const char* name = "Preparing custom game";
    ImGui::OpenPopup(name);
    ImGui::SetNextWindowSize({std::min(640.0F, ImGui::GetIO().DisplaySize.x - 48.0F), 0}, ImGuiCond_Appearing);
    if (!BeginPaddockModalWindow(name, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings))
        return;
    if (state.busy) {
        const auto cursor = ImGui::GetCursorScreenPos();
        const float angle = static_cast<float>(ImGui::GetTime() * 4.0);
        auto* draw = ImGui::GetWindowDrawList();
        draw->PathArcTo({cursor.x + 12, cursor.y + 12}, 9, angle, angle + 4.5F, 24);
        draw->PathStroke(ImGui::GetColorU32(kWarm), 0, 3);
        ImGui::Dummy({28, 26});
        ImGui::TextWrapped("%s", dkr::runtime::copy::progress(state.stage).c_str());
        if (PaddockButton("Hide", PaddockButtonKind::Plain)) {
            hidden = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (PaddockButton("Cancel launch", PaddockButtonKind::Destructive)) {
            g_mod_launch.cancel();
            ImGui::CloseCurrentPopup();
        }
    } else {
        const auto area = dkr::runtime::copy::runtime_error_area(state.error);
        ImGui::TextUnformatted("THE GAME COULDN'T CONTINUE");
        DrawIssue(state.error, area);
        if (area == dkr::runtime::copy::Area::Mods)
            ImGui::TextWrapped("Check Installed Mods or disable the affected mods, then try again.");
        else if (area == dkr::runtime::copy::Area::Saves)
            ImGui::TextWrapped("Check the affected save in Save Manager before trying again.");
        if (ImGui::Button("BACK TO LAUNCHER", {ImGui::GetContentRegionAvail().x, 42})) {
            g_mod_launch.dismiss();
            ImGui::CloseCurrentPopup();
        }
    }
    ImGui::EndPopup();
}

// Diagnostic markers execute in draw-list order, not while building the UI.
// They leave renderer state untouched and exist only with profiling enabled.
struct LauncherDrawProfileRange {
    SDL_Renderer* renderer;
    dkr::runtime::launcher::Profile* profile;
    dkr::runtime::launcher::Profile::Phase phase;
    std::chrono::steady_clock::time_point started{};
    static void begin(const ImDrawList*, const ImDrawCmd* command) {
        auto& range = *static_cast<LauncherDrawProfileRange*>(command->UserCallbackData);
        SDL_RenderFlush(range.renderer);
        range.started = std::chrono::steady_clock::now();
    }
    static void end(const ImDrawList*, const ImDrawCmd* command) {
        auto& range = *static_cast<LauncherDrawProfileRange*>(command->UserCallbackData);
        SDL_RenderFlush(range.renderer);
        range.profile->add(range.phase, range.started, std::chrono::steady_clock::now());
    }
};

struct CachedLauncherPanelDraw {
    SDL_Renderer* renderer;
    SDL_Texture* texture;
    SDL_Rect bounds, clip;
    static void draw(const ImDrawList*, const ImDrawCmd* command) {
        const auto& panel = *static_cast<CachedLauncherPanelDraw*>(command->UserCallbackData);
        SDL_Rect previous{};
        const bool clipped = SDL_RenderIsClipEnabled(panel.renderer) == SDL_TRUE;
        SDL_RenderGetClipRect(panel.renderer, &previous);
        SDL_RenderSetClipRect(panel.renderer, &panel.clip);
        SDL_RenderCopy(panel.renderer, panel.texture, nullptr, &panel.bounds);
        SDL_RenderSetClipRect(panel.renderer, clipped ? &previous : nullptr);
    }
};

void RenderRecoveryDrawData(SDL_Renderer* renderer, ImDrawData* data) {
    // SDL 2.26.3's software triangle sampler stores texture_coordinate*area
    // in a signed 32-bit SDL_Point BEFORE its 64-bit interpolation. A large
    // cloud/atlas triangle at high resolution can overflow and read outside
    // the texture during SDL_RenderPresent. Bound the input geometry here;
    // never modify the dependency or the normal accelerated launcher.
    if (!data || data->DisplaySize.x <= 0 || data->DisplaySize.y <= 0)
        return;
    SDL_Rect previous_view{}, previous_clip{};
    SDL_RenderGetViewport(renderer, &previous_view);
    SDL_RenderGetClipRect(renderer, &previous_clip);
    const bool clipped = SDL_RenderIsClipEnabled(renderer) == SDL_TRUE;
    SDL_BlendMode previous_blend{};
    SDL_GetRenderDrawBlendMode(renderer, &previous_blend);
    SDL_RenderSetViewport(renderer, nullptr);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    struct Vertex {
        SDL_FPoint position;
        SDL_Color color;
        SDL_FPoint uv;
    };
    // Axis-aligned images are copies, not a reason to rasterize thousands of
    // tiny triangles. Validate BOTH triangles and their shared diagonal before
    // taking this path; glyphs, gradients and rotated images remain geometry.
    const auto copy_quad = [&](SDL_Texture* texture, int tw, int th, const std::array<Vertex, 6>& v,
                               auto&& flush_geometry) {
        if (!texture || tw <= 0 || th <= 0)
            return false;
        float left = v[0].position.x, right = left, top = v[0].position.y, bottom = top;
        for (const auto& vertex : v) {
            left = (std::min)(left, vertex.position.x);
            right = (std::max)(right, vertex.position.x);
            top = (std::min)(top, vertex.position.y);
            bottom = (std::max)(bottom, vertex.position.y);
            if (std::memcmp(&vertex.color, &v[0].color, sizeof(SDL_Color)) != 0)
                return false;
        }
        if (right <= left || bottom <= top)
            return false;
        std::array<SDL_FPoint, 4> uv{};
        unsigned corners = 0, triangles[2]{};
        for (unsigned i = 0; i < v.size(); ++i) {
            const auto p = v[i].position;
            if ((p.x != left && p.x != right) || (p.y != top && p.y != bottom))
                return false;
            const unsigned corner = p.y == top ? (p.x == left ? 0 : 1) : (p.x == right ? 2 : 3);
            const unsigned bit = 1U << corner;
            if (triangles[i / 3] & bit)
                return false;
            triangles[i / 3] |= bit;
            if (corners & bit) {
                if (uv[corner].x != v[i].uv.x || uv[corner].y != v[i].uv.y)
                    return false;
            } else
                uv[corner] = v[i].uv;
            corners |= bit;
        }
        const unsigned diagonal = triangles[0] & triangles[1];
        if (corners != 15 || (diagonal != 5 && diagonal != 10) || uv[0].x != uv[3].x || uv[1].x != uv[2].x ||
            uv[0].y != uv[1].y || uv[2].y != uv[3].y)
            return false;
        const float u0 = (std::min)(uv[0].x, uv[1].x), u1 = (std::max)(uv[0].x, uv[1].x);
        const float v0 = (std::min)(uv[0].y, uv[3].y), v1 = (std::max)(uv[0].y, uv[3].y);
        const int x0 = int(std::round(u0 * tw)), x1 = int(std::round(u1 * tw));
        const int y0 = int(std::round(v0 * th)), y1 = int(std::round(v1 * th));
        // Copy sampling has integer source texels, like SDL's ordinary software
        // image-copy path. Backgrounds are pre-scaled to window resolution, so
        // clipping rounds by at most half a screen pixel (no resolution drop).
        // The font atlas never uses this path: keep sub-texel glyph sampling.
        if (x0 < 0 || x1 > tw || y0 < 0 || y1 > th || x1 <= x0 || y1 <= y0)
            return false;
        SDL_Rect source{x0, y0, x1 - x0, y1 - y0};
        SDL_FRect destination{left, top, right - left, bottom - top};
        Uint8 r = 255, g = 255, b = 255, a = 255;
        if (SDL_GetTextureColorMod(texture, &r, &g, &b) != 0 || SDL_GetTextureAlphaMod(texture, &a) != 0)
            return false;
        flush_geometry();
        const auto color = v[0].color;
        SDL_SetTextureColorMod(texture, color.r, color.g, color.b);
        SDL_SetTextureAlphaMod(texture, color.a);
        const auto flip = static_cast<SDL_RendererFlip>((uv[0].x > uv[1].x ? SDL_FLIP_HORIZONTAL : 0) |
                                                        (uv[0].y > uv[3].y ? SDL_FLIP_VERTICAL : 0));
        const bool copied = (flip == SDL_FLIP_NONE
                                 ? SDL_RenderCopyF(renderer, texture, &source, &destination)
                                 : SDL_RenderCopyExF(renderer, texture, &source, &destination, 0, nullptr, flip)) == 0;
        SDL_SetTextureColorMod(texture, r, g, b);
        SDL_SetTextureAlphaMod(texture, a);
        return copied;
    };
    const auto midpoint = [](const Vertex& a, const Vertex& b) {
        return Vertex{{(a.position.x + b.position.x) * 0.5F, (a.position.y + b.position.y) * 0.5F},
                      {Uint8((unsigned(a.color.r) + b.color.r) / 2), Uint8((unsigned(a.color.g) + b.color.g) / 2),
                       Uint8((unsigned(a.color.b) + b.color.b) / 2), Uint8((unsigned(a.color.a) + b.color.a) / 2)},
                      {(a.uv.x + b.uv.x) * 0.5F, (a.uv.y + b.uv.y) * 0.5F}};
    };
    std::vector<Vertex> batch;
    batch.reserve(1536);
    for (int n = 0; n < data->CmdListsCount; ++n) {
        const auto* list = data->CmdLists[n];
        for (const auto& command : list->CmdBuffer) {
            if (command.UserCallback) {
                if (command.UserCallback == ImDrawCallback_ResetRenderState) {
                    SDL_RenderSetViewport(renderer, nullptr);
                    SDL_RenderSetClipRect(renderer, nullptr);
                } else
                    command.UserCallback(list, &command);
                continue;
            }
            if (command.IdxOffset > unsigned(list->IdxBuffer.Size) ||
                command.ElemCount > unsigned(list->IdxBuffer.Size) - command.IdxOffset || command.ElemCount % 3)
                continue;
            const auto scale = data->FramebufferScale, origin = data->DisplayPos;
            const float left = (std::max)(0.0F, (command.ClipRect.x - origin.x) * scale.x);
            const float top = (std::max)(0.0F, (command.ClipRect.y - origin.y) * scale.y);
            const float right = (std::min)(data->DisplaySize.x * scale.x, (command.ClipRect.z - origin.x) * scale.x);
            const float bottom = (std::min)(data->DisplaySize.y * scale.y, (command.ClipRect.w - origin.y) * scale.y);
            if (right <= left || bottom <= top)
                continue;
            SDL_Rect clip{int(left), int(top), int(right - left), int(bottom - top)};
            SDL_RenderSetClipRect(renderer, &clip);
            auto* texture = reinterpret_cast<SDL_Texture*>(command.TextureId);
            int tw = 0, th = 0;
            if (texture && (SDL_QueryTexture(texture, nullptr, nullptr, &tw, &th) != 0 || tw > 65535 || th > 65535))
                continue;
            const auto flush = [&] {
                if (batch.empty())
                    return;
                SDL_RenderGeometryRaw(renderer, texture, &batch[0].position.x, sizeof(Vertex), &batch[0].color,
                                      sizeof(Vertex), &batch[0].uv.x, sizeof(Vertex), int(batch.size()), nullptr, 0, 0);
                batch.clear();
            };
            const auto emit = [&](auto&& self, Vertex a, Vertex b, Vertex c, unsigned depth) -> void {
                const float span =
                    (std::max)({std::abs(a.position.x - b.position.x), std::abs(a.position.y - b.position.y),
                                std::abs(a.position.x - c.position.x), std::abs(a.position.y - c.position.y),
                                std::abs(b.position.x - c.position.x), std::abs(b.position.y - c.position.y)});
                if (texture && span > 64.0F) {
                    if (depth == 12)
                        return; // Bounded failure, never an unsafe triangle.
                    const auto ab = midpoint(a, b), bc = midpoint(b, c), ca = midpoint(c, a);
                    self(self, a, ab, ca, depth + 1);
                    self(self, ab, b, bc, depth + 1);
                    self(self, ca, bc, c, depth + 1);
                    self(self, ab, bc, ca, depth + 1);
                    return;
                }
                batch.push_back(a);
                batch.push_back(b);
                batch.push_back(c);
                if (batch.size() >= 1536)
                    flush();
            };
            for (unsigned i = 0; i < command.ElemCount; i += 3) {
                if (texture && command.TextureId != ImGui::GetIO().Fonts->TexID && command.ElemCount - i >= 6) {
                    std::array<Vertex, 6> quad{};
                    bool valid = true;
                    for (unsigned j = 0; j < quad.size(); ++j) {
                        const auto index =
                            std::uint64_t(list->IdxBuffer[command.IdxOffset + i + j]) + command.VtxOffset;
                        if (index >= unsigned(list->VtxBuffer.Size)) {
                            valid = false;
                            break;
                        }
                        const auto& source = list->VtxBuffer[int(index)];
                        quad[j] = {{(source.pos.x - origin.x) * scale.x, (source.pos.y - origin.y) * scale.y},
                                   {Uint8(source.col), Uint8(source.col >> 8), Uint8(source.col >> 16),
                                    Uint8(source.col >> 24)},
                                   {source.uv.x, source.uv.y}};
                        valid = valid && std::isfinite(quad[j].position.x) && std::isfinite(quad[j].position.y) &&
                                std::abs(quad[j].position.x) < 32768 && std::abs(quad[j].position.y) < 32768 &&
                                std::isfinite(quad[j].uv.x) && std::isfinite(quad[j].uv.y) && quad[j].uv.x >= 0 &&
                                quad[j].uv.x <= 1 && quad[j].uv.y >= 0 && quad[j].uv.y <= 1;
                    }
                    // Flush earlier geometry first: image copies must keep the
                    // original ImGui ordering, clipping and alpha composition.
                    if (valid && copy_quad(texture, tw, th, quad, flush)) {
                        i += 3;
                        continue;
                    }
                }
                Vertex v[3];
                bool valid = true;
                for (unsigned j = 0; j < 3; ++j) {
                    const auto index = std::uint64_t(list->IdxBuffer[command.IdxOffset + i + j]) + command.VtxOffset;
                    if (index >= unsigned(list->VtxBuffer.Size)) {
                        valid = false;
                        break;
                    }
                    const auto& source = list->VtxBuffer[int(index)];
                    v[j] = {
                        {(source.pos.x - origin.x) * scale.x, (source.pos.y - origin.y) * scale.y},
                        {Uint8(source.col), Uint8(source.col >> 8), Uint8(source.col >> 16), Uint8(source.col >> 24)},
                        {source.uv.x, source.uv.y}};
                    valid = valid && std::isfinite(v[j].position.x) && std::isfinite(v[j].position.y) &&
                            std::abs(v[j].position.x) < 32768 && std::abs(v[j].position.y) < 32768 &&
                            std::isfinite(v[j].uv.x) && std::isfinite(v[j].uv.y) &&
                            (!texture || (v[j].uv.x >= 0 && v[j].uv.x <= 1 && v[j].uv.y >= 0 && v[j].uv.y <= 1));
                }
                if (valid)
                    emit(emit, v[0], v[1], v[2], 0);
            }
            flush();
        }
    }
    SDL_RenderSetViewport(renderer, &previous_view);
    SDL_RenderSetClipRect(renderer, clipped ? &previous_clip : nullptr);
    SDL_SetRenderDrawBlendMode(renderer, previous_blend);
}

void RenderLauncherDrawData(SDL_Renderer* renderer, ImDrawData* data, dkr::runtime::launcher::Profile& profile,
                            dkr::runtime::launcher::PanelCache& panel_cache, bool software_failure_recovery = false) {
    if (dkr::runtime::launcher::accelerated_renderer(renderer)) {
        ImGui_ImplSDLRenderer2_RenderDrawData(data);
        return;
    }
#if defined(__linux__) || defined(_WIN32)
#if defined(_WIN32)
    // Share the proven software solid/panel adapter only on the returned
    // recovery launcher. Initial/ordinary Windows launchers stay accelerated.
    if (!software_failure_recovery) {
        ImGui_ImplSDLRenderer2_RenderDrawData(data);
        return;
    }
#endif
    // SDL supports untextured geometry with the same per-vertex colours and
    // alpha. Avoid the software texture sampler for ImGui's solid shapes.
    // This adapter is launcher-only; the shared backend and RT64 stay intact.
    if (data == nullptr)
        return;
    const auto font_texture = ImGui::GetIO().Fonts->TexID;
    const auto white_uv = ImGui::GetIO().Fonts->TexUvWhitePixel;
    panel_cache.next_frame();
    float scale_x = 1, scale_y = 1;
    SDL_RenderGetScale(renderer, &scale_x, &scale_y);
    const bool cache_coordinates_supported = scale_x == 1 && scale_y == 1 && data->FramebufferScale.x == 1 &&
                                             data->FramebufferScale.y == 1 && data->DisplayPos.x == 0 &&
                                             data->DisplayPos.y == 0;
    std::deque<CachedLauncherPanelDraw> panel_draws;
    std::vector<ImVector<ImDrawCmd>> original_commands(data->CmdListsCount);
    std::vector<LauncherDrawProfileRange> ranges;
    if (profile.enabled())
        ranges.resize(data->CmdListsCount);
    for (int list_index = 0; list_index < data->CmdListsCount; ++list_index) {
        auto* list = data->CmdLists[list_index];
        ImVector<ImDrawCmd> replacement;
        replacement.reserve(list->CmdBuffer.Size);
        if (profile.enabled()) {
            using P = dkr::runtime::launcher::Profile;
            const std::string_view name = list->_OwnerName != nullptr ? list->_OwnerName : "";
            const auto phase = name == "DKR-R Startup"                                   ? P::Root
                               : name.find("launcher-nav") != std::string_view::npos     ? P::Sidebar
                               : name.find("launcher-content") != std::string_view::npos ? P::Content
                                                                                         : P::OtherLists;
            ranges[list_index] = {renderer, &profile, phase};
            ImDrawCmd marker;
            marker.UserCallback = LauncherDrawProfileRange::begin;
            marker.UserCallbackData = &ranges[list_index];
            replacement.push_back(marker);
        }
        for (const auto& command : list->CmdBuffer) {
            if (command.UserCallback != nullptr || command.TextureId != font_texture || command.ElemCount % 3 != 0 ||
                command.IdxOffset > static_cast<unsigned>(list->IdxBuffer.Size) ||
                command.ElemCount > static_cast<unsigned>(list->IdxBuffer.Size) - command.IdxOffset) {
                replacement.push_back(command);
                continue;
            }
            for (unsigned offset = 0; offset < command.ElemCount;) {
                const auto solid_at = [&](unsigned i) {
                    return dkr::runtime::launcher::is_solid_triangle(
                        list->VtxBuffer.Data, static_cast<std::size_t>(list->VtxBuffer.Size),
                        list->IdxBuffer.Data + command.IdxOffset + i, command.VtxOffset, white_uv);
                };
                const bool solid = solid_at(offset);
                const unsigned begin = offset;
                do {
                    offset += 3;
                } while (offset < command.ElemCount && solid_at(offset) == solid);
                auto run = command;
                run.IdxOffset += begin;
                run.ElemCount = offset - begin;
                if (solid)
                    run.TextureId = 0;
                if (solid && cache_coordinates_supported && run.ElemCount <= 4096) {
                    std::vector<SDL_Vertex> vertices;
                    vertices.reserve(run.ElemCount);
                    for (unsigned i = 0; i < run.ElemCount; ++i) {
                        const auto& source = list->VtxBuffer[run.VtxOffset + list->IdxBuffer[run.IdxOffset + i]];
                        SDL_Vertex vertex{};
                        vertex.position = {source.pos.x, source.pos.y};
                        std::memcpy(&vertex.color, &source.col, sizeof(vertex.color));
                        vertices.push_back(vertex);
                    }
                    if (auto* cached = panel_cache.find(renderer, std::move(vertices))) {
                        const float left = std::max(run.ClipRect.x, 0.0F);
                        const float top = std::max(run.ClipRect.y, 0.0F);
                        const float right = std::min(run.ClipRect.z, data->DisplaySize.x);
                        const float bottom = std::min(run.ClipRect.w, data->DisplaySize.y);
                        if (right > left && bottom > top) {
                            panel_draws.push_back({renderer,
                                                   cached->texture,
                                                   cached->bounds,
                                                   {static_cast<int>(left), static_cast<int>(top),
                                                    static_cast<int>(right - left), static_cast<int>(bottom - top)}});
                            run.UserCallback = CachedLauncherPanelDraw::draw;
                            run.UserCallbackData = &panel_draws.back();
                        }
                    }
                }
                replacement.push_back(run);
            }
        }
        if (profile.enabled()) {
            ImDrawCmd marker;
            marker.UserCallback = LauncherDrawProfileRange::end;
            marker.UserCallbackData = &ranges[list_index];
            replacement.push_back(marker);
        }
        original_commands[list_index].swap(list->CmdBuffer);
        list->CmdBuffer.swap(replacement);
    }
    SDL_BlendMode old_blend{};
    SDL_GetRenderDrawBlendMode(renderer, &old_blend);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    if (software_failure_recovery)
        RenderRecoveryDrawData(renderer, data);
    else
        ImGui_ImplSDLRenderer2_RenderDrawData(data);
    SDL_SetRenderDrawBlendMode(renderer, old_blend);
    for (int i = 0; i < data->CmdListsCount; ++i) {
        data->CmdLists[i]->CmdBuffer.swap(original_commands[i]);
    }
#else
    (void)renderer;
    (void)profile;
    (void)panel_cache;
    if (software_failure_recovery)
        RenderRecoveryDrawData(renderer, data);
    else
        ImGui_ImplSDLRenderer2_RenderDrawData(data);
#endif
}

void DrawLinuxSoftwarePanelUnderlay(const ImVec2& size, const ImVec4& color) {
#if defined(__linux__)
    // Keep this underlay on Linux as a guard for software-renderer fallback and
    // fractional scaling. A simple axis-aligned rounded rectangle beneath the
    // normal ImGui child prevents raster seams from exposing or folding the
    // checkerboard through the content panel.
    if (size.x <= 0.0F || size.y <= 0.0F)
        return;
    const ImVec2 minimum = ImGui::GetCursorScreenPos();
    const ImVec2 maximum{minimum.x + size.x, minimum.y + size.y};
    const float radius = std::min(18.0F, std::max(std::min(size.x, size.y) * 0.5F, 0.0F));
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImU32 fill = ImGui::ColorConvertFloat4ToU32(color);
    draw->AddRectFilled({minimum.x + radius, minimum.y}, {maximum.x - radius, maximum.y}, fill);
    draw->AddRectFilled({minimum.x, minimum.y + radius}, {maximum.x, maximum.y - radius}, fill);
    const float half = radius * 0.5F;
    draw->AddRectFilled({minimum.x + half, minimum.y + half}, {maximum.x - half, maximum.y - half}, fill);
#else
    (void)size;
    (void)color;
#endif
}

#include "library_ui/rom_browser_ui.inl"
#include "library_ui/rom_browser_files.inl"

bool BeginMainWindow(const char* name, ImGuiWindowFlags extra = 0) {
    ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->Pos);
    ImGui::SetNextWindowSize(viewport->Size);
    return ImGui::Begin(name, nullptr,
                        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                            ImGuiWindowFlags_NoBringToFrontOnFocus | extra);
}

void DrawLauncherBackdrop(LauncherBackgroundTexture& background, SDL_Renderer* renderer, double scroll_distance,
                          bool software_return = false) {
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetWindowPos();
    const ImVec2 size = ImGui::GetWindowSize();
    const ImVec2 viewport_max{origin.x + size.x, origin.y + size.y};

    // A quiet fallback keeps development builds usable if the packaged asset
    // is missing. Release packages always stage the cloud texture.
    if (background.texture == nullptr || background.width <= 0 || background.height <= 0 || size.x <= 0.0F ||
        size.y <= 0.0F) {
        draw->AddRectFilledMultiColor(origin, viewport_max, IM_COL32(28, 127, 224, 255), IM_COL32(62, 165, 239, 255),
                                      IM_COL32(93, 188, 242, 255), IM_COL32(55, 150, 231, 255));
        return;
    }

    // Scale uniformly from the viewport height. This fills every aspect ratio
    // without distorting the artwork; wide screens reveal additional mirrored
    // tiles while narrow screens naturally crop the sides.
    constexpr float kCoverOverscan = 1.03F;
    const float scale = (size.y / static_cast<float>(background.height)) * kCoverOverscan;
    const float tile_width = static_cast<float>(background.width) * scale;
    const float tile_height = static_cast<float>(background.height) * scale;
    if (tile_width <= 0.0F || tile_height <= 0.0F)
        return;

#if !defined(__linux__)
    if (software_return) {
#endif
        const ImVec2 pixel_scale = ImGui::GetIO().DisplayFramebufferScale;
        PrepareLauncherBackground(background, renderer,
                                  static_cast<int>(std::ceil(tile_width * std::max(pixel_scale.x, 1.0F))),
                                  static_cast<int>(std::ceil(tile_height * std::max(pixel_scale.y, 1.0F))));
#if !defined(__linux__)
    }
#endif
    draw->PushClipRect(origin, viewport_max, true);
    for (const auto& tile :
         dkr::runtime::launcher::background_tiles(size.x, size.y, tile_width, tile_height, scroll_distance)) {
        SDL_Texture* texture = background.texture;
        bool flip_uv = tile.mirrored;
        if (background.scaled[0] != nullptr) {
            texture = background.scaled[tile.mirrored ? 1 : 0];
            flip_uv = false;
        } else if (tile.mirrored && background.mirrored != nullptr) {
            texture = background.mirrored;
            flip_uv = false;
        }
        draw->AddImage(reinterpret_cast<ImTextureID>(texture), {origin.x + tile.left, origin.y + tile.top},
                       {origin.x + tile.right, origin.y + tile.bottom}, {flip_uv ? 1.0F - tile.u0 : tile.u0, tile.v0},
                       {flip_uv ? 1.0F - tile.u1 : tile.u1, tile.v1});
        ++background.tiles_submitted;
    }
    draw->PopClipRect();
}

void DrawRaceBadge(const char* label, const ImVec4& color, float width) {
    // Badges communicate status; they are deliberately not ImGui buttons so
    // keyboard/gamepad navigation never wastes a stop on non-actions.
    const ImVec2 text_size = ImGui::CalcTextSize(label);
    const ImVec2 badge_size{width > 0.0F ? width : text_size.x + 20.0F, 30.0F};
    const ImVec2 position = ImGui::GetCursorScreenPos();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(position, {position.x + badge_size.x, position.y + badge_size.y},
                        ImGui::ColorConvertFloat4ToU32(color), 15.0F);
    draw->AddText({position.x + std::max((badge_size.x - text_size.x) * 0.5F, 0.0F),
                   position.y + std::max((badge_size.y - text_size.y) * 0.5F, 0.0F)},
                  ImGui::GetColorU32(ImGuiCol_Text), label);
    ImGui::Dummy(badge_size);
}

void DrawStartingLights(bool ready) {
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 cursor = ImGui::GetCursorScreenPos();
    draw->AddRectFilled(cursor, {cursor.x + 42.0F, cursor.y + 112.0F}, IM_COL32(12, 25, 34, 255), 21.0F);
    const ImU32 off = IM_COL32(78, 91, 91, 255);
    draw->AddCircleFilled({cursor.x + 21.0F, cursor.y + 24.0F}, 9.0F, ready ? off : IM_COL32(236, 54, 39, 255));
    draw->AddCircleFilled({cursor.x + 21.0F, cursor.y + 56.0F}, 9.0F, ready ? off : IM_COL32(255, 174, 24, 255));
    draw->AddCircleFilled({cursor.x + 21.0F, cursor.y + 88.0F}, 9.0F, ready ? IM_COL32(32, 218, 129, 255) : off);
    ImGui::Dummy({42.0F, 112.0F});
}

void BrandBlock(float available_width, float maximum_size = 230.0F, bool animate_as_coin = true) {
    const float phase =
        animate_as_coin ? static_cast<float>(UiAnimationSeconds()) * (2.0F * 3.14159265358979323846F / 4.8F) : 0.0F;
    const float facing = animate_as_coin ? std::cos(phase) : 1.0F;
    // Swap faces only while the coin is edge-on, so the change is hidden by
    // the deliberately narrow silhouette rather than flashing mid-rotation.
    const std::size_t face = animate_as_coin && facing < 0.0F && g_brand_logo_rects[1] >= 0 ? 1U : 0U;
    if (g_brand_logo_rects[face] >= 0) {
        ImFontAtlas* atlas = ImGui::GetIO().Fonts;
        const ImFontAtlasCustomRect* rect = atlas->GetCustomRectByIndex(g_brand_logo_rects[face]);
        if (rect != nullptr && rect->IsPacked() && atlas->TexID != nullptr && atlas->TexWidth > 0 &&
            atlas->TexHeight > 0) {
            const float block_size = std::max(std::min(available_width, maximum_size), 1.0F);
            const float natural_aspect = static_cast<float>(rect->Width) / static_cast<float>(rect->Height);
            float image_width = std::min(available_width, block_size * natural_aspect);
            float image_height = image_width / natural_aspect;
            if (image_height > block_size) {
                image_height = block_size;
                image_width = image_height * natural_aspect;
            }
            const float face_width = image_width * (animate_as_coin ? 0.06F + 0.94F * std::abs(facing) : 1.0F);
            const float indent = std::max((available_width - block_size) * 0.5F, 0.0F);
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + indent);
            const ImVec2 block_min = ImGui::GetCursorScreenPos();
            const float image_left = block_min.x + (block_size - face_width) * 0.5F;
            const float image_top = block_min.y + (block_size - image_height) * 0.5F;
            ImVec2 uv_min{};
            ImVec2 uv_max{};
            atlas->CalcCustomRectUV(rect, &uv_min, &uv_max);
            ImDrawList* draw = ImGui::GetWindowDrawList();
            const float perspective_tilt = animate_as_coin ? std::sin(phase) * image_height * 0.022F : 0.0F;
            const float brightness = animate_as_coin ? 0.72F + 0.28F * std::abs(facing) : 1.0F;
            const int tint = static_cast<int>(std::round(brightness * 255.0F));
            draw->AddImageQuad(atlas->TexID, {image_left, image_top + perspective_tilt},
                               {image_left + face_width, image_top - perspective_tilt},
                               {image_left + face_width, image_top + image_height + perspective_tilt},
                               {image_left, image_top + image_height - perspective_tilt}, uv_min, {uv_max.x, uv_min.y},
                               uv_max, {uv_min.x, uv_max.y}, IM_COL32(tint, tint, tint, 255));
            ImGui::Dummy({block_size, block_size});
            return;
        }
    }

    // Keep startup usable when a development tree has not staged its visual
    // assets yet; packaged builds always carry both coin faces beside the runtime.
    ImGui::PushStyleColor(ImGuiCol_Text, kWarm);
    PushHeadingFont();
    ImGui::TextUnformatted("DKR-R");
    PopHeadingFont();
    ImGui::PopStyleColor();
    PushHeadingFont(true);
    ImGui::TextWrapped("DIDDY KONG RACING RECOMPILED");
    PopHeadingFont(true);
}

using dkr::library_ui::MenuPanelLayout;

MenuPanelLayout CalculateMenuPanelLayout(ImVec2 available) {
    return dkr::library_ui::menu_panel_layout(available.x, available.y);
}

struct SidebarLayout {
    float padding = 24.0F;
    float logo_size = 190.0F;
    float button_height = 46.0F;
    float brand_gap = 18.0F;
    float action_section_gap = 16.0F;
    float action_gap = 8.0F;
    float item_spacing_y = 8.0F;
};

SidebarLayout CalculateSidebarLayout(float panel_height, float panel_width) {
    // Reserve a fixed block across both faces so the navigation never moves during a turn.
    if (panel_height >= dkr::library_ui::CompactRailHeight) {
        const float logo = std::round(std::clamp(panel_height - 668.F, 92.F, 156.F));
        return {13.F, logo, 46.F, 0.F, 10.F, 0.F, 9.F};
    }
    SidebarLayout result{};
    result.padding = std::clamp(panel_height * 0.020F, 10.0F, 16.0F);
    result.item_spacing_y = 6.F;
    result.brand_gap = 10.F;
    result.action_section_gap = 10.F;
    result.action_gap = 6.F;

    constexpr float kMinimumLogoSize = 48.0F;
    constexpr float kMinimumButtonHeight = 30.0F;
    constexpr float kButtonCount = static_cast<float>(kSidebarOrder.size() - 1);
    constexpr float kItemSpacingCount = kButtonCount + 3.0F;
    const float desired_logo = std::min(112.F, std::max(panel_width - result.padding * 2.0F, kMinimumLogoSize));
    constexpr float desired_button = 40.F;
    const float fixed_height = dkr::library_ui::NavigationToggleHeight + result.padding * 2.0F + result.brand_gap +
                               result.action_section_gap + result.action_gap +
                               result.item_spacing_y * kItemSpacingCount;
    const float content_budget = std::max(panel_height - fixed_height, 1.0F);

    result.logo_size =
        std::min(desired_logo, std::max(kMinimumLogoSize, content_budget - kButtonCount * kMinimumButtonHeight));
    result.button_height =
        std::min(desired_button, std::max(kMinimumButtonHeight, (content_budget - result.logo_size) / kButtonCount));

    // If an unusually short window forces both controls to their minimum,
    // give the buttons priority and use the remaining height for the logo.
    const float used_height = result.logo_size + result.button_height * kButtonCount;
    if (used_height > content_budget) {
        result.logo_size = std::max(1.0F, content_budget - result.button_height * kButtonCount);
    }
    return result;
}

// The gap before RESTART / EXIT, with a faint hairline across its middle.
void SidebarActionGap(float width, float gap) {
    const float spacing = ImGui::GetStyle().ItemSpacing.y;
    const ImVec2 cursor = ImGui::GetCursorScreenPos();
    const float previous_bottom = cursor.y - spacing;
    const float next_top = cursor.y + gap + spacing;
    const float y = std::floor((previous_bottom + next_top) * 0.5F);
    ImGui::GetWindowDrawList()->AddRectFilled({cursor.x + 6.0F, y}, {cursor.x + width - 6.0F, y + 1.0F},
                                              ImGui::GetColorU32(IM_COL32(255, 171, 20, 89)));
    ImGui::Dummy({0.0F, gap});
}

// Play and its subpages use the same active stripe and fill as the other routes.
void PushSidebarButtonColour(bool current) {
    ImGui::PushStyleColor(ImGuiCol_Button, current ? IM_COL32(232, 51, 35, 255) : IM_COL32(14, 109, 155, 255));
}

void DrawSidebarCurrentStripe() {
    const ImVec2 minimum = ImGui::GetItemRectMin();
    const ImVec2 maximum = ImGui::GetItemRectMax();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float rounding = std::clamp(ImGui::GetStyle().FrameRounding, 0.0F, (maximum.y - minimum.y) * 0.5F);
    const ImVec2 inner_min{minimum.x + 1.0F, minimum.y + 1.0F};
    const ImVec2 inner_max{maximum.x - 1.0F, maximum.y - 1.0F};
    draw->PushClipRect(inner_min, {inner_min.x + 5.0F, inner_max.y}, true);
    draw->AddRectFilled(inner_min, inner_max, IM_COL32(7, 28, 39, 217), std::max(rounding - 1.0F, 0.0F));
    draw->PopClipRect();
    draw->PushClipRect(inner_min, {inner_min.x + 3.0F, inner_max.y}, true);
    draw->AddRectFilled(inner_min, inner_max, ImGui::GetColorU32(kCream), std::max(rounding - 1.0F, 0.0F));
    draw->PopClipRect();
}

bool SidebarButton(const char* label, int page, int& sidebar_selection, float width = -1.0F, float height = 46.0F) {
    const auto caption = dkr::localisation::label(label);
    label = caption.c_str();
    const bool current = dkr::library_ui::sidebar_parent(sidebar_selection) == page;
    PushSidebarButtonColour(current);
    const bool pressed = ImGui::Button(label, {width, height});
    ImGui::PopStyleColor();
    if (current)
        DrawSidebarCurrentStripe();
    if (pressed) {
        g_overlay_page = page;
        sidebar_selection = page;
        g_overlay_sidebar_selection.store(page, std::memory_order_release);
    }
    return pressed;
}

bool LauncherSidebarButton(const char* label, int target_page, int& page, int& sidebar_selection, float width,
                           float height = 46.0F) {
    const auto caption = dkr::localisation::label(label);
    label = caption.c_str();
    const bool current = dkr::library_ui::sidebar_parent(sidebar_selection) == target_page;
    PushSidebarButtonColour(current);
    const bool pressed = ImGui::Button(label, {width, height});
    ImGui::PopStyleColor();
    if (current)
        DrawSidebarCurrentStripe();
    if (pressed) {
        page = target_page;
        sidebar_selection = target_page;
    }
    return pressed;
}

const char* SupportPresentationName() {
    return dkr::runtime::enhancements::presentation_profile() == dkr::runtime::enhancements::PresentationProfile::Modern
               ? "Modern"
               : "Accurate";
}

const char* SupportGraphicsApiName(GraphicsApi api) {
    switch (dkr::runtime::software_renderer::requested.load()) {
    case dkr::runtime::software_renderer::Mode::CpuOnly:
        return dkr::runtime::graphics_launch::api_name(dkr::runtime::graphics_launch::GraphicsApi::Software);
    case dkr::runtime::software_renderer::Mode::GpuAssisted:
        return dkr::runtime::graphics_launch::api_name(dkr::runtime::graphics_launch::GraphicsApi::GpuAssisted);
    default:
        break;
    }
    if (api == GraphicsApi::D3D12)
        return "Direct3D 12";
    if (api == GraphicsApi::Vulkan)
        return "Vulkan";
#if defined(__APPLE__)
    if (api != GraphicsApi::Auto)
        return "Metal";
#endif
    return "Automatic";
}

std::size_t EnabledTexturePackCount() {
    static std::uint64_t cached_generation = 0U;
    static std::size_t cached_count = 0U;
    const std::uint64_t current_generation = dkr::runtime::texture_packs::generation();
    if (current_generation != cached_generation) {
        const auto packs = dkr::runtime::texture_packs::snapshot(true);
        cached_count = static_cast<std::size_t>(
            std::count_if(packs.begin(), packs.end(),
                          [](const dkr::runtime::texture_packs::PackInfo& pack) { return pack.enabled; }));
        cached_generation = current_generation;
    }
    return cached_count;
}

void PollSupportSystemSummary() {
    if (!g_support_summary_requested) {
        g_support_summary_requested = true;
        g_support_summary_future =
            std::async(std::launch::async, [] { return dkr::runtime::support::collect_system_summary(); });
    }
    if (g_support_summary || !g_support_summary_future.valid() ||
        g_support_summary_future.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready) {
        return;
    }
    try {
        g_support_summary = g_support_summary_future.get();
    } catch (...) {
        g_support_action_status = "System details could not be collected. Settings can still be exported.";
    }
}

std::string BuildSupportReport() {
    const GraphicsConfig config = ultramodern::renderer::get_graphics_config();
    const bool modern =
        dkr::runtime::enhancements::presentation_profile() == dkr::runtime::enhancements::PresentationProfile::Modern;
    std::ostringstream report;
    report << "DKR-R Support Summary\n"
           << "=====================\n"
           << "Release: " << DKR_RELEASE_VERSION << '\n'
           << "Presentation style: " << SupportPresentationName() << '\n'
           << "Window mode: " << (static_cast<int>(config.wm_option) == 1 ? "Fullscreen" : "Windowed") << '\n'
           << "Aspect ratio: " << (static_cast<int>(config.ar_option) == 0 ? "Original 4:3" : "Fit to window") << '\n'
           << "Graphics API: " << SupportGraphicsApiName(config.api_option) << '\n'
           << "Presentation target: ";
    if (!modern) {
        report << "Original 30 FPS\n";
    } else if (config.rr_option == RefreshRate::Manual) {
        report << std::clamp(config.rr_manual_value, 30, 500) << " FPS\n";
    } else {
        report << "Match display\n";
    }
    report << "HUD size: " << std::lround(dkr::runtime::hud::global_scale() * 100.0F) << "%\n"
           << "Enabled texture packs: " << EnabledTexturePackCount() << '\n'
           << "Online synchronization: " << dkr::runtime::netplay::rollback_policy::name(CurrentOnlineSynchronization())
           << '\n'
           << "Diagnostic logging: " << (dkr::runtime::support::diagnostic_logging_enabled() ? "On" : "Off") << '\n'
           << "Crash dumps: " << (dkr::runtime::support::crash_dumps_enabled() ? "On" : "Off")
           << "\n\nSystem\n------\n";
    if (g_support_summary) {
        report << "Operating system: " << g_support_summary->operating_system << '\n'
               << "CPU: " << g_support_summary->cpu << '\n'
               << "Memory: " << g_support_summary->memory << '\n'
               << "GPU: " << g_support_summary->gpu << '\n'
               << "Boot drive type: " << g_support_summary->boot_drive << '\n'
               << "DKR-R drive type: " << g_support_summary->application_drive << '\n';
    } else {
        report << "System details are still being collected.\n";
    }
    report << "\nPrivacy\n-------\n"
           << "This report intentionally excludes Game Pak paths, save data, "
              "usernames, device identifiers, friend codes and lobby codes.\n";
    return report.str();
}

void DrawComingSoonPage(const char* heading, const char* card_id, const char* description, const char* workshop_note,
                        float width) {
    DrawPageHeading(heading);
    ImGui::TextDisabled("A new route is being prepared for DKR-R.");
    ImGui::Dummy({0.0F, 16.0F});
    ImGui::PushStyleColor(ImGuiCol_ChildBg, {0.045F, 0.18F, 0.25F, 0.96F});
    BeginPaddedChild(card_id, {width, 286.0F}, true, ImGuiWindowFlags_NoScrollbar, {24.0F, 22.0F});
    ImGui::PushTextWrapPos(std::max(width - 24.0F, 1.0F));
    ImGui::PushStyleColor(ImGuiCol_Text, kWarm);
    PushHeadingFont(true);
    ImGui::TextUnformatted("COMING SOON");
    PopHeadingFont(true);
    ImGui::PopStyleColor();
    ImGui::Dummy({0.0F, 10.0F});
    ImGui::TextWrapped("%s", description);
    ImGui::Dummy({0.0F, 14.0F});
    ImGui::Separator();
    ImGui::Dummy({0.0F, 10.0F});
    ImGui::PushStyleColor(ImGuiCol_Text, kMuted);
    ImGui::TextWrapped("%s", workshop_note);
    ImGui::TextWrapped("This feature isn't available.");
    ImGui::PopStyleColor();
    ImGui::PopTextWrapPos();
    ImGui::EndChild();
    ImGui::PopStyleColor();
}

dkr::runtime::netplay::CompatibilityManifest BuildNetplayManifest(const dkr::runtime::rom::Identity& identity) {
    using namespace dkr::runtime::netplay;
    // Only gathers the inputs; netplay/netplay_manifest_builder.cpp decides what they mean.
    ManifestInputs inputs;
    inputs.source_release_version = DKR_NETWORK_RELEASE_VERSION;
    inputs.revision = identity.revision == dkr::runtime::rom::Revision::UsV80 ? Revision::UsV80 : Revision::UsV77;
    inputs.canonical_rom_hash = identity.canonical_xxh3;
    inputs.patch_policy = DKR_PATCH_POLICY_SHA256;
    inputs.magic_codes = dkr::runtime::magic_codes::selected_mask();
    std::vector<std::uint8_t> canonical_save;
    std::string save_error;
    if (dkr::runtime::saves::canonical_adventure_bytes(canonical_save, save_error))
        inputs.adventure_save = std::span<const std::uint8_t>(canonical_save);
    inputs.architecture = build_architecture();
    inputs.floating_point_mode = floating_point_contract();
#if defined(DKR_EXPERIMENTAL_RACE_TEST)
    inputs.owned_engine_hash = experimental::runtime_engine_identity(identity.revision);
#endif
    CompatibilityManifest manifest = build_netplay_manifest(inputs);
    // Once per run, for whoever is bringing up a new platform: what this build
    // tells its peers, and which clause it misses if it cannot race them.
    static const bool reported = [&manifest] {
        std::fprintf(stderr, "[online][contract] architecture=%s contract=%s\n", manifest.architecture.c_str(),
                     manifest.floating_point_mode.c_str());
        for (const auto& clause : kStrictIeee754Clauses)
            if (!clause.holds)
                std::fprintf(stderr, "[online][contract] not met: %.*s\n", int(clause.requirement.size()),
                             clause.requirement.data());
        return true;
    }();
    (void)reported;
    return manifest;
}

const char* OnlineRouteName(dkr::runtime::netplay::Route route) {
    using dkr::runtime::netplay::Route;
    switch (route) {
    case Route::Lan:
        return "LAN";
    case Route::Direct:
        return "DIRECT";
    case Route::Relay:
        return "RELAY";
    default:
        return "MEASURING";
    }
}

std::string NormalizeOnlineInvite(std::string_view invite) {
    std::string unquoted;
    unquoted.reserve(invite.size());
    for (const char character : invite) {
        if (!std::isspace(static_cast<unsigned char>(character))) {
            unquoted.push_back(character);
        }
    }
    if (unquoted.size() >= 2U && ((unquoted.front() == '"' && unquoted.back() == '"') ||
                                  (unquoted.front() == '\'' && unquoted.back() == '\''))) {
        unquoted = unquoted.substr(1U, unquoted.size() - 2U);
    }

    std::string normalized;
    normalized.reserve(unquoted.size());
    for (const char character : unquoted) {
        if (character == '-')
            continue;
        normalized.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(character))));
    }
    return normalized;
}

std::string OnlineInviteLobbyToken(std::string_view invite) {
    const std::string normalized = NormalizeOnlineInvite(invite);
    return dkr::runtime::netplay::valid_quick_join_code(normalized) ? normalized : std::string{};
}

bool SetOnlineInvite(std::string_view invite) {
    const std::string normalized = NormalizeOnlineInvite(invite);
    if (normalized.empty() || normalized.size() >= sizeof(g_online_invite) ||
        !dkr::runtime::netplay::valid_quick_join_code(normalized)) {
        g_online_invite[0] = '\0';
        return false;
    }
    const std::size_t length = normalized.size();
    std::memcpy(g_online_invite, normalized.data(), length);
    g_online_invite[length] = '\0';
    return true;
}

void RequestOnlineCodeKeyboard() {
    constexpr std::string_view kCodeAlphabet = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    const std::string normalized = NormalizeOnlineInvite(g_online_invite);
    std::size_t length = 0U;
    for (const char character : normalized) {
        if (length >= sizeof(g_online_code_entry) - 1U)
            break;
        if (kCodeAlphabet.find(character) != std::string_view::npos) {
            g_online_code_entry[length++] = character;
        }
    }
    g_online_code_entry[length] = '\0';
    g_online_code_keyboard_pending = true;
}

int FilterOnlineCodeCharacter(ImGuiInputTextCallbackData* data) {
    constexpr std::string_view kCodeAlphabet = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    if (data == nullptr || data->EventChar > 0x7FU)
        return 1;
    const char character = static_cast<char>(std::toupper(static_cast<unsigned char>(data->EventChar)));
    if (kCodeAlphabet.find(character) == std::string_view::npos)
        return 1;
    data->EventChar = static_cast<ImWchar>(character);
    return 0;
}

void AppendOnlineCodeCharacter(char character) {
    const std::size_t length = std::strlen(g_online_code_entry);
    if (length >= sizeof(g_online_code_entry) - 1U)
        return;
    g_online_code_entry[length] = character;
    g_online_code_entry[length + 1U] = '\0';
}

void BackspaceOnlineCodeCharacter() {
    const std::size_t length = std::strlen(g_online_code_entry);
    if (length > 0U)
        g_online_code_entry[length - 1U] = '\0';
}

std::string OnlineTextForDisplay(std::string_view text) {
    auto active = OnlineInviteLobbyToken(dkr::runtime::netplay::session().presentation_view().invite);
    static std::string previous;
    if (!active.empty())
        previous = active;
    else
        active = previous;
    const auto joining = OnlineInviteLobbyToken(g_online_invite);
    return dkr::runtime::ui::privacy::redact(text, g_online_hide_lobby_code, {active, joining});
}

bool CopyOnlineInviteToClipboard(std::string_view invite) {
    const std::string normalized = NormalizeOnlineInvite(invite);
    if (normalized.empty() || SDL_SetClipboardText(normalized.c_str()) != 0) {
        g_online_action_status = std::string("The Quick Join code was not copied: ") + SDL_GetError();
        return false;
    }
    char* clipboard = SDL_GetClipboardText();
    const std::string copied = clipboard != nullptr ? NormalizeOnlineInvite(clipboard) : std::string{};
    if (clipboard != nullptr)
        SDL_free(clipboard);
    if (copied != normalized) {
        g_online_action_status =
            "The system clipboard did not retain the Quick Join code. Nothing was shared; copy it again.";
        return false;
    }
    g_online_action_status =
        "Quick Join code copied and verified for lobby " + OnlineInviteLobbyToken(normalized) + ".";
    return true;
}

bool PasteOnlineInviteFromClipboard() {
    char* clipboard = SDL_GetClipboardText();
    const std::string pasted = clipboard != nullptr ? NormalizeOnlineInvite(clipboard) : std::string{};
    if (clipboard != nullptr)
        SDL_free(clipboard);
    if (!SetOnlineInvite(pasted)) {
        g_online_action_status = "The clipboard does not contain a valid five-character Quick Join code.";
        return false;
    }
    g_online_action_status =
        "Quick Join code " + OnlineInviteLobbyToken(g_online_invite) + " verified. Request host approval when ready.";
    return true;
}

bool FinishOnlineLobby(const OnlineHostRequest& request, std::string mod_digest, std::uint32_t manifest_bytes) {
    using namespace dkr::runtime::netplay;
    const auto& rules = request.rules;
    if (request.spectators && rules.synchronization != SynchronizationMode::ExperimentalRollback) {
        g_online_action_status =
            "Choose Rollback for a spectator-capable lobby, or turn spectator support off in Host settings.";
        return false;
    }
    // Fail before creating/changing an online save directory. A new label
    // must never silently start the old implementation under an experiment.
    if (const char* reason = dkr::runtime::netplay::rollback_policy::admission_error(
            rules.synchronization, session().owned_backend_available())) {
        g_online_action_status = reason;
        return false;
    }
    std::string error;
    std::vector<std::uint8_t> online_save;
    auto manifest = request.manifest;
    if (!request.content_enabled) {
        if (!mod_digest.empty()) {
            g_online_action_status = "Vanilla lobby cannot admit a mod profile.";
            return false;
        }
        manifest.magic_codes_hash = 0;
        manifest.gameplay_settings_hash = stable_hash("0:retail-simulation-30");
    }
    manifest.mod_manifest_hash = mod_digest;
    if (!mod_digest.empty()) {
        const auto prepared = g_online_mod_sync ? g_online_mod_sync->snapshot() : dkr::mods::online::SyncView{};
        const auto resources = std::static_pointer_cast<const dkr::mods::online::RuntimeResources>(prepared.runtime);
        if (!resources || !prepared.profile || prepared.profile->digest != mod_digest) {
            g_online_action_status = "Prepare the host's mods before creating the lobby.";
            return false;
        }
        manifest.owned_resources_hash = resources->fingerprint();
    }
    if (session().view().state != ConnectionState::Offline) {
        g_online_action_status = "Another lobby became active during preparation. Leave it before hosting.";
        return false;
    }
    session().configure_manifest(manifest);
    if (!session().configure_mod_admission(std::move(mod_digest), manifest_bytes)) {
        g_online_action_status = "The prepared mod list could not be verified. Refresh Installed Mods and try again.";
        std::fprintf(stderr, "[lobby-start] phase=host-profile outcome=rejected bytes=%u\n", manifest_bytes);
        return false;
    }
    const auto save_mode = request.save_mode;
    if (!dkr::runtime::saves::prepare_host_online_adventure(save_mode, online_save, error,
                                                            manifest.mod_manifest_hash)) {
        g_online_action_status = error;
        return false;
    }
    session().configure_session_save(std::move(online_save), dkr::runtime::saves::install_synchronized_online_adventure,
                                     dkr::runtime::saves::read_online_adventure);
    dkr::runtime::spectators::request_party_host(
        &session(), request.spectators && rules.synchronization == SynchronizationMode::ExperimentalRollback);
    if (!session().host(0U, {}, request.room, ConnectionMethod::QuickJoin, request.name, rules, error)) {
        dkr::runtime::saves::discard_staged_host_online_adventure();
        g_online_action_status = error;
        return false;
    }
    if (!dkr::runtime::saves::bind_staged_host_online_adventure(session().view().match_id, error)) {
        session().disconnect(error);
        dkr::runtime::saves::discard_staged_host_online_adventure();
        g_online_action_status = error;
        return false;
    }
    dkr::session_content::host_enabled = request.content_enabled;
    return true;
}
#include "launcher/runtime_online_mods_ui.inl"

struct TextEntrySpec {
    char* value = nullptr;
    std::size_t capacity = 0U;
    const char* heading = "ENTER TEXT";
    const char* hint = "TEXT";
    const char* accept = "SAVE";
    bool allow_empty = false;
};

TextEntrySpec GetTextEntrySpec(TextEntryTarget target) {
    switch (target) {
    case TextEntryTarget::HudPresetName:
        return {g_hud_preset_name, sizeof(g_hud_preset_name), "NAME HUD PRESET", "PRESET NAME", "SAVE PRESET", false};
    case TextEntryTarget::LobbyName:
        return {g_online_room_name, sizeof(g_online_room_name), "ENTER LOBBY NAME",
                "LOBBY NAME",       "USE LOBBY NAME",           false};
    case TextEntryTarget::OnlineProfileName:
        return {g_online_profile_name, sizeof(g_online_profile_name),
                "ENTER DISPLAY NAME",  "DISPLAY NAME",
                "USE DISPLAY NAME",    false};
    case TextEntryTarget::FriendNickname:
        return {g_friend_nickname, sizeof(g_friend_nickname), "SET FRIEND NICKNAME",
                "FRIEND NICKNAME", "SAVE NICKNAME",           true};
    case TextEntryTarget::TexturePackSearch:
        return {g_texture_pack_search,  sizeof(g_texture_pack_search),
                "SEARCH TEXTURE PACKS", "TEXTURE PACK NAME",
                "APPLY SEARCH",         true};
    case TextEntryTarget::CustomTrackSearch:
        return {g_mod_browsers[0].search, sizeof(g_mod_browsers[0].search),
                "SEARCH CUSTOM TRACKS",   "TRACK OR PACK NAME",
                "APPLY SEARCH",           true};
    case TextEntryTarget::CustomCharacterSearch:
        return {g_mod_browsers[1].search,
                sizeof(g_mod_browsers[1].search),
                "SEARCH CUSTOM CHARACTERS",
                "CHARACTER OR PACK NAME",
                "APPLY SEARCH",
                true};
    case TextEntryTarget::Custom:
        return {g_text_entry_custom,
                g_text_entry_capacity,
                g_text_entry_heading.c_str(),
                "Enter text",
                g_text_entry_chat ? "Send" : "Apply",
                g_text_entry_allow_empty};
    case TextEntryTarget::None:
        break;
    }
    return {};
}

std::size_t TextEntryPrefix(const char* text, std::size_t length, std::size_t maximum) {
    auto bytes = std::min(length, maximum);
    while (bytes > 0 && (static_cast<unsigned char>(text[bytes]) & 0xC0U) == 0x80U)
        --bytes;
    return bytes;
}

void RequestTextEntryKeyboard(TextEntryTarget target) {
    const TextEntrySpec spec = GetTextEntrySpec(target);
    if (spec.value == nullptr || spec.capacity == 0U)
        return;
    const std::size_t length =
        TextEntryPrefix(spec.value, std::strlen(spec.value), std::min(spec.capacity, sizeof(g_text_entry_edit)) - 1U);
    std::memcpy(g_text_entry_edit, spec.value, length);
    g_text_entry_edit[length] = '\0';
    g_text_entry_target = target;
    g_text_entry_keyboard_pending = true;
    g_text_entry_depth = GImGui->BeginPopupStack.Size;
}

// Copy the value, never a pointer into a temporary field or a movable cup.
// Callers re-resolve their stable package/cup ID when accepting the edit.
void RequestCustomTextKeyboard(const char* heading, const std::string& value, std::size_t capacity,
                               std::function<void(const std::string&)> accept, bool allow_empty = true,
                               bool chat = false, std::function<void(const std::string&)> cancel = {}) {
    g_text_entry_chat = chat;
    g_text_entry_capacity = std::clamp(capacity, std::size_t(1), sizeof(g_text_entry_custom));
    const auto length = TextEntryPrefix(value.c_str(), value.size(), g_text_entry_capacity - 1);
    std::memcpy(g_text_entry_custom, value.data(), length);
    g_text_entry_custom[length] = '\0';
    g_text_entry_heading = heading;
    g_text_entry_accept = std::move(accept);
    g_text_entry_cancel = std::move(cancel);
    g_text_entry_allow_empty = allow_empty;
    RequestTextEntryKeyboard(TextEntryTarget::Custom);
}

void CommitTextEntry() {
    const TextEntryTarget target = g_text_entry_target;
    const TextEntrySpec spec = GetTextEntrySpec(target);
    if (spec.value == nullptr || spec.capacity == 0U)
        return;
    const std::size_t length = TextEntryPrefix(g_text_entry_edit, std::strlen(g_text_entry_edit), spec.capacity - 1U);
    std::memcpy(spec.value, g_text_entry_edit, length);
    spec.value[length] = '\0';

    if (target == TextEntryTarget::Custom && g_text_entry_accept) {
        g_text_entry_cancel = {};
        auto accept = std::move(g_text_entry_accept);
        accept(std::string(spec.value));
    }

    if (target == TextEntryTarget::HudPresetName)
        dkr::runtime::hud::editor::accept_preset_name(g_hud_preset_name);

    if (target == TextEntryTarget::FriendNickname) {
        std::string error;
        if (!dkr::runtime::netplay::friend_service().set_friend_nickname(g_friend_action_identity, g_friend_nickname,
                                                                         error)) {
            g_online_action_status = error;
        } else {
            g_online_action_status = "Friend nickname saved.";
        }
    } else if (target == TextEntryTarget::LobbyName) {
        SaveSettings();
    }
}

void DrawTextEntryKeyboard() {
    constexpr const char* kPopupName = "ENTER DKR-R TEXT";
    const std::string kAlphabet = g_text_entry_lowercase ? "1234567890qwertyuiopasdfghjkl'zxcvbnm,.-_!?/:@+()&"
                                                         : "1234567890QWERTYUIOPASDFGHJKL'ZXCVBNM,.-_!?/:@+()&";
    constexpr int kColumns = 10;

    // A keyboard belongs to its invoking modal, not the launcher behind it.
    if (GImGui->BeginPopupStack.Size != g_text_entry_depth || g_text_entry_frame == ImGui::GetFrameCount() ||
        g_text_entry_target == TextEntryTarget::None)
        return;
    ImGui::PushOverrideID(0x4B455953);
    struct KeyboardScope {
        ~KeyboardScope() {
            ImGui::PopID();
        }
    } keyboard_scope;

    if (g_text_entry_keyboard_pending) {
        ImGui::OpenPopup(kPopupName);
        g_text_entry_keyboard_pending = false;
    }
    if (!ImGui::IsPopupOpen(kPopupName)) {
        g_text_entry_target = TextEntryTarget::None;
        g_text_entry_accept = {};
        g_text_entry_cancel = {};
        return;
    }
    g_text_entry_frame = ImGui::GetFrameCount();

    const TextEntrySpec spec = GetTextEntrySpec(g_text_entry_target);
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    const bool compact = display.y < 700.0F;
    ImGui::SetNextWindowSize(
        {std::min(760.0F, std::max(display.x - 32.0F, 1.0F)), std::min(548.0F, std::max(display.y - 32.0F, 1.0F))},
        ImGuiCond_Appearing);
    if (!BeginPaddedModal(kPopupName,
                          ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoTitleBar,
                          {18.F, 16.F})) {
        return;
    }

    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {8.F, 6.F});
    const float content = ImGui::GetContentRegionAvail().x;
    const bool chat_keyboard = g_text_entry_target == TextEntryTarget::Custom && g_text_entry_chat;
    const auto chat_before = chat_keyboard ? std::hash<std::string_view>{}(g_text_entry_edit) : 0;
    const auto shortcut = [chat_keyboard](ImGuiKey key) {
        if (!chat_keyboard || ImGui::IsWindowAppearing() || !ImGui::IsWindowFocused())
            return false;
        const auto owner = ImGui::GetID("chat-shortcuts");
        ImGui::SetKeyOwner(key, owner, ImGuiInputFlags_LockThisFrame);
        return ImGui::IsKeyPressed(key, owner, ImGuiInputFlags_None);
    };
    const bool symbols = shortcut(ImGuiKey_GamepadR1);
    PaddockText(PaddockSign(23.F, 1.18F), PaddockRgb(0xFFF5D8), dkr::localisation::source(spec.heading), content);
    if (!compact)
        PaddockText(PaddockReading(15.F, false, 1.2F), PaddockRgb(0xB9D2DF),
                    dkr::localisation::source(
                        chat_keyboard
                            ? "D-pad move   A type   B back   X delete   Y space   LB case   RB symbols   Start send"
                            : "D-pad to select. A to enter."),
                    content);
    ImGui::SetNextItemWidth(-1.0F);
    {
        const ControlFontScope scope;
        ImGui::InputTextWithHint("##general-text-entry", spec.hint, g_text_entry_edit, spec.capacity);
    }
    const float spacing = compact ? 4.0F : 6.0F;
    const float key_width = std::max((ImGui::GetContentRegionAvail().x - spacing * static_cast<float>(kColumns - 1)) /
                                         static_cast<float>(kColumns),
                                     1.0F);
    const float key_height = compact ? 30.0F : 38.0F;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {spacing, spacing});
    for (std::size_t index = 0U; index < kAlphabet.size(); ++index) {
        char key_label[2]{kAlphabet[index], '\0'};
        // Each key is a literal glyph. The launcher action highlight and
        // string localisation would obscure punctuation and the active key.
        if (symbols && index == 40U)
            ImGui::SetKeyboardFocusHere();
        ImGui::PushID(static_cast<int>(index));
        const auto key = PaddockBeginPress("##character", {key_width, key_height});
        auto* list = ImGui::GetWindowDrawList();
        const auto type = PaddockReading(18.F, true, 1.2F);
        const bool selected = key.focused || key.hovered;
        PaddockFill(list, key.min, key.max, PaddockRound(6.F), PaddockCol(selected ? 0xA53421 : 0x103E52));
        PaddockStroke(list, key.min, key.max, PaddockRound(6.F), PaddockCol(selected ? 0xFFBF49 : 0x2D728D),
                      selected ? 2.F : 1.F);
        PaddockDrawRun(list, type,
                       {key.min.x + (key_width - PaddockMeasure(type, key_label)) * .5F,
                        key.min.y + (key_height - type.line) * .5F},
                       PaddockCol(0xFFF5D8), key_label, key_label + 1);
        PaddockEndPress(key, 6.F, .98F);
        ImGui::PopID();
        if (key.pressed) {
            const std::size_t length = std::strlen(g_text_entry_edit);
            if (length < spec.capacity - 1U) {
                g_text_entry_edit[length] = kAlphabet[index];
                g_text_entry_edit[length + 1U] = '\0';
            }
        }
        if (index == 10U && ImGui::IsWindowAppearing()) {
            ImGui::SetItemDefaultFocus();
        }
        if ((index + 1U) % static_cast<std::size_t>(kColumns) != 0U) {
            ImGui::SameLine();
        }
    }
    ImGui::PopStyleVar();

    ImGui::Dummy({0.0F, 8.0F});
    const float action_gap = ImGui::GetStyle().ItemSpacing.x;
    const float action_region_width = ImGui::GetContentRegionAvail().x;
    const float edit_action_width = std::max((action_region_width - action_gap * 3.0F) / 4.0F, 1.0F);
    const float finish_action_width = std::max((action_region_width - action_gap) * 0.5F, 1.0F);
    const float action_height = compact ? 32.0F : 44.0F;
    if (PaddockButton("Space", PaddockButtonKind::Plain, edit_action_width, action_height) ||
        shortcut(ImGuiKey_GamepadFaceUp)) {
        const std::size_t length = std::strlen(g_text_entry_edit);
        if (length < spec.capacity - 1U) {
            g_text_entry_edit[length] = ' ';
            g_text_entry_edit[length + 1U] = '\0';
        }
    }
    ImGui::SameLine();
    if (PaddockButton("Backspace", PaddockButtonKind::Plain, edit_action_width, action_height) ||
        shortcut(ImGuiKey_GamepadFaceLeft)) {
        const std::size_t length = std::strlen(g_text_entry_edit);
        if (length > 0U) {
            auto previous = length - 1U;
            while (previous > 0U && (static_cast<unsigned char>(g_text_entry_edit[previous]) & 0xC0U) == 0x80U)
                --previous;
            g_text_entry_edit[previous] = '\0';
        }
    }
    ImGui::SameLine();
    if (PaddockButton("Clear", PaddockButtonKind::Plain, edit_action_width, action_height)) {
        g_text_entry_edit[0] = '\0';
    }
    ImGui::SameLine();
    if (PaddockButton(g_text_entry_lowercase ? "abc" : "ABC", PaddockButtonKind::Plain, edit_action_width,
                      action_height) ||
        shortcut(ImGuiKey_GamepadL1))
        g_text_entry_lowercase = !g_text_entry_lowercase;
    ImGui::Dummy({0.0F, 4.0F});
    const auto cancel_id = ImGui::GetID("keyboard-cancel");
    if (chat_keyboard && chat_before != std::hash<std::string_view>{}(g_text_entry_edit))
        dkr::chat::channel(&dkr::runtime::netplay::session())
            ->editing(std::string_view(g_text_entry_edit).find_first_not_of(" \t\r\n") != std::string_view::npos);
    ImGui::SetKeyOwner(ImGuiKey_GamepadFaceRight, cancel_id, ImGuiInputFlags_LockThisFrame);
    const bool cancel = ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, cancel_id, ImGuiInputFlags_None) ||
                        ImGui::IsKeyPressed(ImGuiKey_Escape, false);
    if (PaddockButton("Cancel", PaddockButtonKind::Plain, finish_action_width, action_height) || cancel) {
        if (g_text_entry_target == TextEntryTarget::Custom && g_text_entry_cancel) {
            auto save_draft = std::move(g_text_entry_cancel);
            save_draft(g_text_entry_edit);
        }
        g_text_entry_target = TextEntryTarget::None;
        g_text_entry_accept = {};
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    const bool can_accept =
        chat_keyboard ? std::string_view(g_text_entry_edit).find_first_not_of(" \t\r\n") != std::string_view::npos
                      : spec.allow_empty || g_text_entry_edit[0] != '\0';
    ImGui::BeginDisabled(!can_accept);
    if (PaddockButton(spec.accept, PaddockButtonKind::Primary, finish_action_width, action_height) ||
        (can_accept && !cancel && g_text_entry_target != TextEntryTarget::None && shortcut(ImGuiKey_GamepadStart))) {
        CommitTextEntry();
        g_text_entry_target = TextEntryTarget::None;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();
    ImGui::PopStyleVar();
    ImGui::EndPopup();
}

// Codes deliberately exclude ambiguous characters. Keep their places on
// the keyboard so a letter is always in the same spot, even with a pad.
template <typename Append> void DrawLobbyKeys(bool codes, Append append, bool quick_join = false) {
    constexpr std::string_view rows[] = {"1234567890", "QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM"};
    const float gap = ImGui::GetIO().DisplaySize.y < 700.F ? 5.F : 7.F;
    const float left = ImGui::GetCursorPosX();
    const float width = std::max(1.F, (ImGui::GetContentRegionAvail().x - gap * 9.F) / 10.F);
    const float height = ImGui::GetIO().DisplaySize.y < 700.F ? 32.F : (quick_join ? 46.F : 42.F);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {gap, gap});
    const auto draw_row = [&](std::string_view row) {
        ImGui::SetCursorPosX(left + (10.F - static_cast<float>(row.size())) * (width + gap) * .5F);
        for (std::size_t i = 0; i < row.size(); ++i) {
            if (i)
                ImGui::SameLine();
            const char ch = row[i];
            const bool allowed = !codes || std::string_view("10IO").find(ch) == std::string_view::npos;
            const char label[2]{ch, '\0'};
            ImGui::PushID(static_cast<int>(ch));
            ImGui::BeginDisabled(!allowed);
            const auto key = PaddockBeginPress("##character", {width, height});
            auto* draw = ImGui::GetWindowDrawList();
            const auto type = PaddockReading(18.F, true, 1.2F);
            const bool focused = allowed && key.focused;
            if (quick_join && allowed)
                PaddockFill(draw, {key.min.x, key.min.y + 2.F}, {key.max.x, key.max.y + 2.F}, PaddockRound(8.F),
                            PaddockCol(0x031623));
            const unsigned idle = quick_join ? 0x14394D : 0x103E52;
            PaddockFill(draw, key.min, key.max, PaddockRound(quick_join ? 8.F : 6.F),
                        PaddockCol(focused       ? 0xA53421
                                   : !allowed    ? 0x092739
                                   : key.hovered ? 0x19596C
                                                 : idle));
            PaddockStroke(draw, key.min, key.max, PaddockRound(6.F), PaddockCol(focused ? 0xFFBF49 : 0x2D728D),
                          focused ? 2.F : 1.F);
            PaddockDrawRun(
                draw, type,
                {key.min.x + (width - PaddockMeasure(type, label)) * .5F, key.min.y + (height - type.line) * .5F},
                PaddockCol(allowed ? 0xFFF5D8 : 0x7396A2), label, label + 1);
            PaddockEndPress(key, 6.F, .98F);
            if (ch == 'Q' && ImGui::IsWindowAppearing())
                ImGui::SetItemDefaultFocus();
            if (allowed && key.pressed)
                append(ch);
            ImGui::EndDisabled();
            ImGui::PopID();
        }
    };
    for (const auto row : rows)
        draw_row(row);
    if (!codes)
        draw_row("'-_.");
    ImGui::PopStyleVar();
    ImGui::SetCursorPosX(left);
}

bool LobbyKeyShortcut(ImGuiKey key) {
    if (!ImGui::IsWindowFocused() || ImGui::IsWindowAppearing())
        return false;
    const auto owner = ImGui::GetID("lobby-keys");
    ImGui::SetKeyOwner(key, owner, ImGuiInputFlags_LockThisFrame);
    return ImGui::IsKeyPressed(key, owner, ImGuiInputFlags_None);
}

bool BeginLobbyKeyboard(const char* name) {
    const ImVec2 size = ImGui::GetMainViewport()->WorkSize;
    const float width = std::max(1.F, std::min(680.F, size.x - 32.F));
    ImGui::SetNextWindowSizeConstraints({width, 0.F}, {width, std::max(1.F, size.y - 32.F)});
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, {.5F, .5F});
    return BeginPaddockModalWindow(name, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings |
                                             ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove);
}

// The Host / Quick Join keyboard edits the five boxes only. Request to join
// remains the sole admission action, even when Start closes this popup.
bool LobbyCodeAction(const char* label, float width, float height, bool back = false, bool done = false) {
    const auto press = PaddockBeginPress(label, {width, height});
    auto* draw = ImGui::GetWindowDrawList();
    const auto text = PaddockReading(16.F, true, 1.2F);
    const ImU32 ink = PaddockCol(done ? 0x081F2F : 0xFFF9DD);
    const float mid = (press.min.y + press.max.y) * .5F;
    const auto radius = PaddockRound(8.F);
    PaddockFill(draw, {press.min.x, press.min.y + 2.F}, {press.max.x, press.max.y + 2.F}, radius,
                PaddockCol(done ? 0xA15A15 : 0x031623));
    PaddockFill(draw, press.min, press.max, radius,
                PaddockCol(done            ? 0xFFC65D
                           : press.hovered ? 0x19596C
                           : back          ? 0x14394D
                                           : 0x0D5773));
    PaddockStroke(draw, press.min, press.max, radius, PaddockCol(done ? 0xFFE29A : back ? 0x37647B : 0x148BB0), 1.F);
    if (back)
        PaddockChevron(draw, {press.min.x + 23.F, mid}, 135.F, 11.F, ink, 1.6F);
    PaddockDrawRun(
        draw, text,
        {press.min.x + (width - PaddockMeasure(text, label)) * .5F + (back ? 8.F : 0.F), mid - text.line * .5F}, ink,
        label, PaddockLabelEnd(label));
    PaddockEndPress(press, 8.F);
    return press.pressed;
}

void DrawOnlineCodeKeyboard() {
    constexpr const char* kPopupName = "ENTER QUICK JOIN CODE";

    if (g_online_code_keyboard_pending) {
        ImGui::OpenPopup(kPopupName);
        g_online_code_keyboard_pending = false;
    }

    const ImVec2 display_size = ImGui::GetIO().DisplaySize;
    const bool compact_keyboard = display_size.y < 700.0F;
    const auto* viewport = ImGui::GetMainViewport();
    const float padding = compact_keyboard ? 14.F : 28.F;
    const float width = std::max(1.F, std::min(680.F, viewport->WorkSize.x - 32.F));
    ImGui::SetNextWindowSizeConstraints({width, 0.F}, {width, std::max(1.F, viewport->WorkSize.y - 32.F)});
    ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Always, {.5F, .5F});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {padding, padding});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 18.F);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 2.F);
    ImGui::PushStyleColor(ImGuiCol_PopupBg, PaddockRgb(0x0C3046));
    ImGui::PushStyleColor(ImGuiCol_Border, PaddockRgb(0x3494AC));
    const bool opened =
        ImGui::BeginPopupModal(kPopupName, nullptr,
                               ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove |
                                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(3);
    if (!opened) {
        if (!ImGui::IsPopupOpen(kPopupName)) {
            g_online_code_keyboard_visible.store(false, std::memory_order_release);
        }
        return;
    }

    g_paddock_modal_frame = ImGui::GetFrameCount();
    g_online_code_keyboard_visible.store(true, std::memory_order_release);
    if (g_online_code_keyboard_cancel_requested.exchange(false, std::memory_order_acq_rel)) {
        ImGui::CloseCurrentPopup();
        g_online_code_keyboard_visible.store(false, std::memory_order_release);
        ImGui::EndPopup();
        return;
    }

    const float gap = compact_keyboard ? 8.F : 18.F;
    const float left = ImGui::GetCursorPosX();
    const float inner = ImGui::GetContentRegionAvail().x;
    const float height = compact_keyboard ? 34.F : 42.F;
    const auto origin = ImGui::GetCursorScreenPos();
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {6.F, gap});
    PaddockText(PaddockSign(30.F, 1.F), PaddockRgb(0xFFF0C2), "LOBBY CODE", std::max(1.F, inner - 56.F));
    for (int i = 0; i < 2; ++i)
        PaddockChecker(ImGui::GetWindowDrawList(), {origin.x + inner - 48.F, origin.y + 9.F + i * 6.F}, 8, 6.F,
                       i ? 0xFFBF50 : 0x0C3046, i ? 0x0C3046 : 0xFFBF50);
    ImGui::SetNextItemWidth(-1.0F);
    {
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {12.F, std::max(1.F, (height - ImGui::GetFontSize()) * .5F)});
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8.F);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.F);
        ImGui::PushStyleColor(ImGuiCol_FrameBg, PaddockRgb(0x061F2E));
        ImGui::PushStyleColor(ImGuiCol_Border, PaddockRgb(0x3B657A));
        ImGui::InputTextWithHint(
            "##quick-join-code-entry", "Five characters", g_online_code_entry, sizeof(g_online_code_entry),
            ImGuiInputTextFlags_CharsUppercase | ImGuiInputTextFlags_CallbackCharFilter, FilterOnlineCodeCharacter);
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar(3);
    }
    DrawLobbyKeys(true, AppendOnlineCodeCharacter, true);
    const float erase = std::min(inner, 200.F);
    ImGui::SetCursorPosX(left + inner - erase);
    if (LobbyCodeAction("Delete", erase, height) || LobbyKeyShortcut(ImGuiKey_GamepadFaceLeft))
        BackspaceOnlineCodeCharacter();
    if (LobbyKeyShortcut(ImGuiKey_GamepadFaceUp))
        g_online_code_entry[0] = '\0';
    const bool cancel = LobbyCodeAction("Back", 95.F, height, true) || LobbyKeyShortcut(ImGuiKey_GamepadFaceRight) ||
                        ImGui::IsKeyPressed(ImGuiKey_Escape);
    ImGui::SameLine(left + inner - 70.F);
    const bool done = LobbyCodeAction("Done", 70.F, height, false, true) || LobbyKeyShortcut(ImGuiKey_GamepadStart);
    ImGui::PopStyleVar();
    if (done || cancel) {
        if (!cancel) {
            static_assert(sizeof(g_online_invite) >= sizeof(g_online_code_entry));
            std::memcpy(g_online_invite, g_online_code_entry, std::strlen(g_online_code_entry) + 1U);
        }
        ImGui::CloseCurrentPopup();
        g_online_code_keyboard_visible.store(false, std::memory_order_release);
    }
    ImGui::EndPopup();
}

void CopyFriendCodeToClipboard(std::string_view code) {
    const std::string normalized = dkr::runtime::netplay::normalize_friend_code(code);
    const std::string clipboard_text(code);
    if (normalized.empty() || SDL_SetClipboardText(clipboard_text.c_str()) != 0) {
        g_online_action_status = "The Friend Code could not be copied.";
        return;
    }
    g_online_action_status = "Friend Code copied. Share it only with racers you trust.";
}

void PasteFriendCodeFromClipboard() {
    char* clipboard = SDL_GetClipboardText();
    if (clipboard == nullptr) {
        g_online_action_status = "The clipboard does not contain a Friend Code.";
        return;
    }
    const std::string normalized = dkr::runtime::netplay::normalize_friend_code(clipboard);
    SDL_free(clipboard);
    if (normalized.empty() || normalized.size() >= sizeof(g_friend_code_entry)) {
        g_online_action_status = "The clipboard does not contain a valid Friend Code.";
        return;
    }
    if (normalized.size() == 8U) {
        const std::string formatted = "DKR-" + normalized;
        std::memcpy(g_friend_code_entry, formatted.data(), formatted.size());
        g_friend_code_entry[formatted.size()] = '\0';
    } else {
        // Legacy codes remain pasteable even though new codes use the short
        // controller-friendly format.
        std::memcpy(g_friend_code_entry, normalized.data(), normalized.size());
        g_friend_code_entry[normalized.size()] = '\0';
    }
}

void DrawFriendCodeKeyboard() {
    constexpr const char* kPopupName = "ADD A DKR-R FRIEND";
    if (g_friend_code_keyboard_pending) {
        if (g_friend_code_entry[0] == '\0') {
            std::memcpy(g_friend_code_entry, "DKR-", 5U);
        }
        ImGui::OpenPopup(kPopupName);
        g_friend_code_keyboard_pending = false;
    }
    if (!BeginLobbyKeyboard(kPopupName)) {
        return;
    }
    PaddockText(
        PaddockReading(16.F), PaddockRgb(0xFFF5D8),
        dkr::localisation::source("Enter the 8 characters of the Friend Code. The DKR- prefix is added automatically."),
        ImGui::GetContentRegionAvail().x);
    ImGui::SetNextItemWidth(-1.0F);
    {
        const ControlFontScope scope;
        ImGui::InputText("##friend-code", g_friend_code_entry, sizeof(g_friend_code_entry),
                         ImGuiInputTextFlags_CharsUppercase);
    }
    ImGui::Dummy({0.F, 6.F});
    DrawLobbyKeys(true, [](char ch) {
        const std::size_t length = std::strlen(g_friend_code_entry);
        const bool short_entry = std::string_view(g_friend_code_entry).starts_with("DKR-");
        if (length + 1U < sizeof(g_friend_code_entry) && (!short_entry || length < 12U)) {
            g_friend_code_entry[length] = ch;
            g_friend_code_entry[length + 1U] = '\0';
        }
    });
    ImGui::Dummy({0.0F, 6.0F});
    const float action_gap = ImGui::GetStyle().ItemSpacing.x;
    const float action_width = std::max((ImGui::GetContentRegionAvail().x - action_gap * 3.0F) * 0.25F, 1.0F);
    if (PaddockButton("PASTE", PaddockButtonKind::Plain, action_width)) {
        PasteFriendCodeFromClipboard();
    }
    ImGui::SameLine();
    if (PaddockButton("BACKSPACE", PaddockButtonKind::Plain, action_width) ||
        LobbyKeyShortcut(ImGuiKey_GamepadFaceLeft)) {
        const std::size_t length = std::strlen(g_friend_code_entry);
        const std::size_t minimum = std::string_view(g_friend_code_entry).starts_with("DKR-") ? 4U : 0U;
        if (length > minimum)
            g_friend_code_entry[length - 1U] = '\0';
    }
    ImGui::SameLine();
    if (PaddockButton("CANCEL", PaddockButtonKind::Plain, action_width) ||
        LobbyKeyShortcut(ImGuiKey_GamepadFaceRight) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }
    ImGui::SameLine();
    const bool valid = dkr::runtime::netplay::valid_friend_code(g_friend_code_entry);
    ImGui::BeginDisabled(!valid);
    if (PaddockButton("SEND REQUEST", PaddockButtonKind::Confirm, action_width) && valid) {
        std::string error;
        if (dkr::runtime::netplay::friend_service().submit_friend_code(g_friend_code_entry, error)) {
            g_friend_code_entry[0] = '\0';
            g_online_action_status = "Friend request saved. Waiting for delivery.";
            ImGui::CloseCurrentPopup();
        } else {
            g_online_action_status = error;
        }
    }
    ImGui::EndDisabled();
    ImGui::EndPopup();
}

void RequestFriendSearchKeyboard() {
    std::memcpy(g_friend_search_edit, g_friend_search, sizeof(g_friend_search_edit));
    g_friend_search_edit[sizeof(g_friend_search_edit) - 1U] = '\0';
    g_friend_search_keyboard_pending = true;
}

void AppendFriendSearchCharacter(char character) {
    const std::size_t length = std::strlen(g_friend_search_edit);
    if (length >= sizeof(g_friend_search_edit) - 1U)
        return;
    g_friend_search_edit[length] = character;
    g_friend_search_edit[length + 1U] = '\0';
}

void DrawFriendSearchKeyboard() {
    constexpr const char* kPopupName = "SEARCH DKR-R FRIENDS";

    if (g_friend_search_keyboard_pending) {
        ImGui::OpenPopup(kPopupName);
        g_friend_search_keyboard_pending = false;
    }

    const ImVec2 display = ImGui::GetIO().DisplaySize;
    const bool compact = display.y < 700.0F;
    if (!BeginLobbyKeyboard(kPopupName)) {
        return;
    }
    PaddockText(PaddockReading(16.F), PaddockRgb(0xFFF5D8),
                dkr::localisation::source("Find a racer by name or nickname."), ImGui::GetContentRegionAvail().x);
    ImGui::Dummy({0.0F, 8.0F});
    ImGui::SetNextItemWidth(-1.0F);
    {
        const ControlFontScope scope;
        ImGui::InputTextWithHint("##friend-search-edit", "FRIEND NAME", g_friend_search_edit,
                                 sizeof(g_friend_search_edit));
    }
    ImGui::Dummy({0.0F, 8.0F});

    DrawLobbyKeys(false, AppendFriendSearchCharacter);

    ImGui::Dummy({0.0F, 8.0F});
    constexpr const char* space_label = "SPACE";
    constexpr const char* backspace_label = "BACKSPACE";
    constexpr const char* clear_label = "CLEAR";
    constexpr const char* cancel_label = "CANCEL";
    constexpr const char* search_label = "SEARCH";
    const float action_gap = ImGui::GetStyle().ItemSpacing.x;
    const float action_width = std::max((ImGui::GetContentRegionAvail().x - action_gap * 4.0F) * 0.20F, 1.0F);
    const float action_height = compact ? 38.0F : 44.0F;
    if (PaddockButton(space_label, PaddockButtonKind::Plain, action_width, action_height) ||
        LobbyKeyShortcut(ImGuiKey_GamepadFaceUp)) {
        AppendFriendSearchCharacter(' ');
    }
    ImGui::SameLine();
    if (PaddockButton(backspace_label, PaddockButtonKind::Plain, action_width, action_height) ||
        LobbyKeyShortcut(ImGuiKey_GamepadFaceLeft)) {
        const std::size_t length = std::strlen(g_friend_search_edit);
        if (length > 0U)
            g_friend_search_edit[length - 1U] = '\0';
    }
    ImGui::SameLine();
    if (PaddockButton(clear_label, PaddockButtonKind::Plain, action_width, action_height)) {
        g_friend_search_edit[0] = '\0';
    }
    ImGui::SameLine();
    const bool cancel = PaddockButton(cancel_label, PaddockButtonKind::Plain, action_width, action_height) ||
                        LobbyKeyShortcut(ImGuiKey_GamepadFaceRight) || ImGui::IsKeyPressed(ImGuiKey_Escape);
    if (cancel) {
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if ((PaddockButton(search_label, PaddockButtonKind::Confirm, action_width, action_height) ||
         LobbyKeyShortcut(ImGuiKey_GamepadStart)) &&
        !cancel) {
        std::memcpy(g_friend_search, g_friend_search_edit, sizeof(g_friend_search));
        g_friend_search[sizeof(g_friend_search) - 1U] = '\0';
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

std::string FriendDisplayLabel(const dkr::runtime::netplay::FriendView& racer) {
    return racer.nickname.empty() ? racer.display_name : racer.nickname;
}

std::string LowerAscii(std::string_view text) {
    std::string result(text);
    std::transform(result.begin(), result.end(), result.begin(),
                   [](char value) { return static_cast<char>(std::tolower(static_cast<unsigned char>(value))); });
    return result;
}

const char* FriendLobbyInviteStatusLabel(dkr::runtime::netplay::FriendLobbyInviteStatus status) {
    using dkr::runtime::netplay::FriendLobbyInviteStatus;
    switch (status) {
    case FriendLobbyInviteStatus::Sent:
        return "SENT";
    case FriendLobbyInviteStatus::Delivered:
        return "DELIVERED";
    case FriendLobbyInviteStatus::Accepted:
        return "ACCEPTED";
    case FriendLobbyInviteStatus::Declined:
        return "DECLINED";
    case FriendLobbyInviteStatus::Expired:
        return "EXPIRED";
    case FriendLobbyInviteStatus::Cancelled:
        return "CANCELLED";
    }
    return "UNKNOWN";
}

dkr::runtime::netplay::FriendLobbyAdvertisement FriendLobbyFromSession(const dkr::runtime::netplay::SessionView& view) {
    using namespace dkr::runtime::netplay;
    FriendLobbyAdvertisement advertisement{};
    advertisement.hosting = session().presentation_active() && view.host &&
                            (view.state == ConnectionState::Hosting || view.state == ConnectionState::Lobby) &&
                            !view.lobby_locked && valid_quick_join_code(view.invite);
    advertisement.quick_join_code = advertisement.hosting ? view.invite : std::string{};
    advertisement.maximum_players = view.room.rules.maximum_players;
    advertisement.synchronization =
        view.room.rules.synchronization == SynchronizationMode::ExperimentalRollback
            ? "Rollback"
            : (view.room.rules.synchronization == SynchronizationMode::Rollback ? "Rollback" : "Lockstep");
    advertisement.compatibility = DKR_NETWORK_RELEASE_VERSION;
    for (const Player& player : view.room.players) {
        if (player.occupied)
            ++advertisement.players;
    }
    return advertisement;
}

void UpdateFriendPresenceNotification() {
    const auto snapshot = dkr::runtime::netplay::friend_service().snapshot();
    const auto& racers = snapshot->friends;
    const auto now = std::chrono::steady_clock::now();
    // Only announce transitions for invitations we actually saw pending.
    // Never replay old acceptances from an initial account snapshot.
    using InviteStatus = dkr::runtime::netplay::FriendLobbyInviteStatus;
    using InviteKey = std::pair<std::uint64_t, std::string>;
    static std::set<InviteKey> pending_invitations;
    std::set<InviteKey> waiting;
    for (const auto& invite : snapshot->outgoing_lobby_invites) {
        if (!invite.invite_id || invite.incoming)
            continue;
        const auto friend_row = std::find_if(
            racers.begin(), racers.end(), [&](const auto& racer) { return racer.identity == invite.friend_identity; });
        if (friend_row == racers.end() || friend_row->blocked)
            continue;
        const InviteKey key{invite.invite_id, invite.friend_identity};
        if (invite.status == InviteStatus::Sent || invite.status == InviteStatus::Delivered)
            waiting.insert(key);
        if (invite.status == InviteStatus::Accepted && pending_invitations.erase(key) && g_friend_online_notifications)
            g_online_notifications.push(dkr::runtime::ui_notifications::Kind::LobbyInvite, "INVITATION ACCEPTED",
                                        FriendDisplayLabel(*friend_row) + " accepted your invitation.", now);
    }
    pending_invitations.swap(waiting);
    std::set<std::string> current;
    for (const auto& racer : racers) {
        if (racer.blocked)
            continue;
        current.insert(racer.identity);
        auto [entry, inserted] = g_friend_presence_notifications.try_emplace(racer.identity);
        (void)inserted;
        if (entry->second.update(racer.online, now) && g_friend_online_notifications) {
            g_online_notifications.push(dkr::runtime::ui_notifications::Kind::FriendOnline, "FRIEND ONLINE",
                                        FriendDisplayLabel(racer) + " is online and ready to race.", now);
        }
    }
    for (auto iterator = g_friend_presence_notifications.begin(); iterator != g_friend_presence_notifications.end();) {
        if (!current.contains(iterator->first)) {
            iterator = g_friend_presence_notifications.erase(iterator);
        } else {
            ++iterator;
        }
    }
}

void PumpDirectoryJoin() {
    using namespace dkr::runtime::netplay;
    auto& online = session();
    if (!online.active() && !OnlineModSelectionLocked() && !SharedSaveBusy()) {
        dkr::online::Bootstrap bootstrap;
        if (dkr::online::take_bootstrap(&online, bootstrap)) {
            g_online_join_watching = bootstrap.watch;
            ConfigurePartyJoin();
            std::string error;
            if (!online.join_friend_invite(bootstrap.code, g_online_player_name, bootstrap.admission, error)) {
                dkr::online::cancel_join();
                g_online_action_status = error;
            }
        }
    }
    const auto url = dkr::store::service().take_browser_url();
    if (!url.empty())
        SDL_OpenURL(url.c_str());
    dkr::online::hidden(friend_service().appear_offline());
}
void PumpFriendPresence() {
    PumpDirectoryJoin();
    // Presence has its own worker and does not need to be rebuilt at display
    // refresh rate. A 100 ms frontend cadence keeps notifications responsive
    // while avoiding lock/copy work on every launcher or overlay frame.
    static auto next_pump = std::chrono::steady_clock::time_point{};
    const auto now = std::chrono::steady_clock::now();
    if (now < next_pump)
        return;
    next_pump = now + std::chrono::milliseconds{100};

    using namespace dkr::runtime::netplay;
    const SessionView view = session().presentation_view();
    if (g_joining_friend_invite && view.invite == g_joining_friend_invite->lobby_code) {
        if (view.state == ConnectionState::Lobby || view.state == ConnectionState::Loading ||
            view.state == ConnectionState::Running) {
            FriendLobbyInviteView confirmed;
            std::string error;
            if (!friend_service().respond_lobby_invite(g_joining_friend_invite->invite_id, true, confirmed, error))
                g_online_action_status = error;
            g_joining_friend_invite.reset();
        }
    } else if (g_joining_friend_invite && view.state != ConnectionState::Offline) {
        g_joining_friend_invite.reset();
    }
    const FriendLobbyAdvertisement advertisement = FriendLobbyFromSession(view);
    friend_service().pump(advertisement);
    UpdateFriendPresenceNotification();
    const auto snapshot = friend_service().snapshot();
    std::set<std::uint64_t> current_invites;
    for (const FriendLobbyInviteView& invite : snapshot->incoming_lobby_invites) {
        current_invites.insert(invite.invite_id);
        if (invite.status != FriendLobbyInviteStatus::Delivered ||
            g_seen_friend_lobby_invites.contains(invite.invite_id)) {
            continue;
        }
        if (InviteNoticeArrival(invite))
            g_seen_friend_lobby_invites.insert(invite.invite_id);
    }
    std::erase_if(g_seen_friend_lobby_invites, [&](auto id) { return !current_invites.contains(id); });
}

void PumpDirectSessionIfDue() {
    // DirectSession's network worker already services the transport on its own
    // bounded wait. This call is only a low-latency wake hint, so issuing it at
    // frame rate merely causes needless mutex traffic while the launcher idles.
    static auto next_pump = std::chrono::steady_clock::time_point{};
    const auto now = std::chrono::steady_clock::now();
    if (now < next_pump)
        return;
    next_pump = now + std::chrono::milliseconds{50};
    dkr::runtime::netplay::session().pump();
}

void DrawFpsOverlay(const RT64::Application& application) {
    if (!g_fps_overlay_enabled) {
        g_fps_overlay_extent = {};
        return;
    }
    const auto measured = dkr::runtime::telemetry::metrics();
    std::vector<std::string> fields;
    char buffer[128]{};
    std::snprintf(buffer, sizeof(buffer), "%.0f FPS", measured.presented_fps);
    fields.emplace_back(buffer);

    bool frame_time = false;
    bool simulation = false;
    bool graphics = false;
    bool vi = false;
    bool interpolation = false;
    bool audio = false;
    bool target = false;
    bool resolution = false;
    if (g_fps_overlay_detail == 1) {
        frame_time = simulation = target = true;
    } else if (g_fps_overlay_detail == 2) {
        frame_time = simulation = graphics = vi = interpolation = audio = target = resolution = true;
    } else if (g_fps_overlay_detail == 3) {
        frame_time = g_fps_custom_frame_time;
        simulation = g_fps_custom_simulation;
        graphics = g_fps_custom_graphics;
        vi = g_fps_custom_vi;
        interpolation = g_fps_custom_interpolation;
        audio = g_fps_custom_audio;
        target = g_fps_custom_target;
        resolution = g_fps_custom_resolution;
    }
    const auto add_rate = [&](bool enabled, const char* format, double value) {
        if (!enabled)
            return;
        std::snprintf(buffer, sizeof(buffer), format, value);
        fields.emplace_back(buffer);
    };
    add_rate(frame_time, "%.2f MS", measured.frame_time_ms);
    add_rate(simulation, "SIM %.1f HZ", measured.simulation_hz);
    add_rate(graphics, "GFX %.1f HZ", measured.graphics_hz);
    add_rate(vi, "VI %.1f HZ", measured.vi_hz);
    add_rate(interpolation, "INTERP %.1f HZ", measured.interpolated_hz);
    add_rate(audio, "AUDIO %.0f HZ", measured.audio_frames_per_second);
    if (target) {
        using Rate = RT64::UserConfiguration::RefreshRate;
        const auto refresh = application.userConfig.refreshRate;
        const int rate = refresh == Rate::Original ? 30
                         : refresh == Rate::Manual ? application.userConfig.refreshRateTarget
                                                   : static_cast<int>(ultramodern::get_display_refresh_rate());
        std::snprintf(buffer, sizeof(buffer), "TARGET %d FPS", rate);
        fields.emplace_back(buffer);
    }
    if (resolution) {
        int width = 0;
        int height = 0;
        if (auto* window = static_cast<SDL_Window*>(dkr::runtime::platform::sdl_window()); window != nullptr) {
            SDL_GetWindowSize(window, &width, &height);
        }
        std::snprintf(buffer, sizeof(buffer), "%d X %d", width, height);
        fields.emplace_back(buffer);
    }
    if (g_fps_overlay_single_row && fields.size() > 1U) {
        std::string row = fields.front();
        for (std::size_t index = 1; index < fields.size(); ++index) {
            row += "  |  ";
            row += fields[index];
        }
        fields.assign(1U, std::move(row));
    }

    const ImVec2 display = ImGui::GetIO().DisplaySize;
    constexpr float margin = 18.0F;
    ImVec2 position{margin, margin};
    ImVec2 pivot{0.0F, 0.0F};
    if (g_fps_overlay_position == 1 || g_fps_overlay_position == 3) {
        position.x = display.x - margin;
        pivot.x = 1.0F;
    }
    if (g_fps_overlay_position >= 2) {
        position.y = display.y - margin;
        pivot.y = 1.0F;
    }
    ImGui::SetNextWindowPos(position, ImGuiCond_Always, pivot);
    ImGui::SetNextWindowBgAlpha(0.70F);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 12.0F);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {14.0F, 10.0F});
    ImGui::PushStyleColor(ImGuiCol_WindowBg, {0.025F, 0.08F, 0.12F, 0.82F});
    ImGui::PushStyleColor(ImGuiCol_Border, kWarm);
    if (ImGui::Begin("##dkr-r-fps-overlay", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs |
                         ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoSavedSettings)) {
        ImFont* font = g_font_fps != nullptr ? g_font_fps : ImGui::GetFont();
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const ImU32 fill = ImGui::ColorConvertFloat4ToU32(g_fps_fill_colour);
        const ImU32 outline = ImGui::ColorConvertFloat4ToU32(g_fps_outline_colour);
        const float font_size = static_cast<float>(std::clamp(g_fps_font_size, 16, 64));
        const float edge = std::clamp(font_size * 0.0625F, 1.0F, 4.0F);
        for (const std::string& field : fields) {
            const ImVec2 at = ImGui::GetCursorScreenPos();
            const ImVec2 extent = font->CalcTextSizeA(font_size, FLT_MAX, 0.0F, field.c_str());
            draw->AddText(font, font_size, {at.x - edge, at.y}, outline, field.c_str());
            draw->AddText(font, font_size, {at.x + edge, at.y}, outline, field.c_str());
            draw->AddText(font, font_size, {at.x, at.y - edge}, outline, field.c_str());
            draw->AddText(font, font_size, {at.x, at.y + edge}, outline, field.c_str());
            draw->AddText(font, font_size, at, fill, field.c_str());
            ImGui::Dummy({extent.x, extent.y + 2.0F});
        }
        g_fps_overlay_extent = ImGui::GetWindowSize();
    }
    ImGui::End();
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(2);
}

float OverlayStackOffset(int position, bool include_fps, bool include_network) {
    float result = 0.0F;
    if (include_fps && g_fps_overlay_enabled && g_fps_overlay_position == position && g_fps_overlay_extent.y > 0.0F) {
        result += g_fps_overlay_extent.y + 8.0F;
    }
    if (include_network && g_network_overlay_enabled && g_network_overlay_position == position &&
        g_network_overlay_extent.y > 0.0F) {
        result += g_network_overlay_extent.y + 8.0F;
    }
    return result;
}

void DrawStatusOverlay(const char* id, std::vector<std::string> fields, int position, float stack_offset,
                       ImVec4 fill_colour, ImVec4 outline_colour, ImVec2& extent) {
    if (fields.empty()) {
        extent = {};
        return;
    }
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    constexpr float margin = 18.0F;
    ImVec2 at{margin, margin};
    ImVec2 pivot{0.0F, 0.0F};
    if (position == 1 || position == 3) {
        at.x = display.x - margin;
        pivot.x = 1.0F;
    }
    if (position >= 2) {
        at.y = display.y - margin - stack_offset;
        pivot.y = 1.0F;
    } else {
        at.y += stack_offset;
    }
    ImGui::SetNextWindowPos(at, ImGuiCond_Always, pivot);
    ImGui::SetNextWindowBgAlpha(0.76F);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 12.0F);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {14.0F, 10.0F});
    ImGui::PushStyleColor(ImGuiCol_WindowBg, {0.025F, 0.08F, 0.12F, 0.86F});
    ImGui::PushStyleColor(ImGuiCol_Border, kWarm);
    if (ImGui::Begin(id, nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs |
                         ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoSavedSettings)) {
        ImFont* font = g_font_fps != nullptr ? g_font_fps : ImGui::GetFont();
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const ImU32 fill = ImGui::ColorConvertFloat4ToU32(fill_colour);
        const ImU32 outline = ImGui::ColorConvertFloat4ToU32(outline_colour);
        constexpr float font_size = 20.0F;
        constexpr float edge = 1.5F;
        for (const std::string& field : fields) {
            const ImVec2 cursor = ImGui::GetCursorScreenPos();
            const ImVec2 text_extent = font->CalcTextSizeA(font_size, FLT_MAX, 0.0F, field.c_str());
            draw->AddText(font, font_size, {cursor.x - edge, cursor.y}, outline, field.c_str());
            draw->AddText(font, font_size, {cursor.x + edge, cursor.y}, outline, field.c_str());
            draw->AddText(font, font_size, {cursor.x, cursor.y - edge}, outline, field.c_str());
            draw->AddText(font, font_size, {cursor.x, cursor.y + edge}, outline, field.c_str());
            draw->AddText(font, font_size, cursor, fill, field.c_str());
            ImGui::Dummy({text_extent.x, text_extent.y + 2.0F});
        }
        extent = ImGui::GetWindowSize();
    }
    ImGui::End();
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(2);
}

void DrawNetworkOverlay() {
    using namespace dkr::runtime::netplay;
    if (!g_network_overlay_enabled || !session().presentation_active()) {
        g_network_overlay_extent = {};
        return;
    }
    const SessionView view = session().presentation_view();
    std::vector<std::string> fields;
    char buffer[192]{};
#if defined(DKR_EXPERIMENTAL_RACE_TEST)
    const auto owned = experimental::runtime_view();
    if (owned.active) {
        std::snprintf(buffer, sizeof(buffer), "ONLINE ROLLBACK  %u MS  DELAY %u", view.network_rtt_ms,
                      view.input_delay_frames);
        fields.emplace_back(buffer);
        if (g_network_overlay_detail >= 1) {
            std::snprintf(buffer, sizeof(buffer), "SCENE EPOCH %llu  FRAME %u  CONFIRMED %u",
                          static_cast<unsigned long long>(owned.epoch), owned.frame, owned.confirmed);
            fields.emplace_back(buffer);
        }
        if (g_network_overlay_detail >= 2) {
            std::snprintf(buffer, sizeof(buffer), "ROLLBACKS %u  REPLAYED %u  WAIT %d", owned.corrections,
                          owned.replayed, int(owned.wait));
            fields.emplace_back(buffer);
        }
    } else {
#endif
        std::snprintf(
            buffer, sizeof(buffer), "ONLINE %s  %u MS",
            view.room.rules.synchronization == SynchronizationMode::ExperimentalRollback
                ? "ROLLBACK"
                : (view.room.rules.synchronization == SynchronizationMode::Rollback ? "ROLLBACK" : "LOCKSTEP"),
            view.network_rtt_ms);
        fields.emplace_back(buffer);
        if (g_network_overlay_detail >= 1) {
            std::snprintf(buffer, sizeof(buffer), "JITTER %u MS  LOSS %.1f%%  DELAY %u", view.network_jitter_ms,
                          view.network_loss_percent, view.input_delay_frames);
            fields.emplace_back(buffer);
            std::snprintf(buffer, sizeof(buffer), "AUTH %u R%u  PRED 0X%02X", view.authoritative_input_frame,
                          view.authoritative_input_revision, view.authoritative_predicted_mask);
            fields.emplace_back(buffer);
        }
        if (g_network_overlay_detail >= 2) {
            const auto rollback = rollback_metrics();
            std::snprintf(buffer, sizeof(buffer), "ROLLBACKS %u  REPLAYED %u  MAX %u", rollback.rollback_count,
                          rollback.replayed_frames, rollback.largest_rollback);
            fields.emplace_back(buffer);
            std::snprintf(buffer, sizeof(buffer), "CORRECTIONS %u  STALLS %u  QUEUE %zu/%zu", view.input_corrections,
                          view.input_stalls, view.outbound_queue_high_water, view.rollback_queue_high_water);
            fields.emplace_back(buffer);
            const auto phase_name = [](FrameDebtPhase phase) {
                switch (phase) {
                case FrameDebtPhase::Frontend:
                    return "FRONTEND";
                case FrameDebtPhase::LoadingBarrier:
                    return "LOADING";
                case FrameDebtPhase::GameplayStartBarrier:
                    return "START GATE";
                case FrameDebtPhase::Gameplay:
                    return "GAMEPLAY";
                case FrameDebtPhase::RecoveryBarrier:
                    return "RECOVERY";
                case FrameDebtPhase::FinishBarrier:
                    return "FINISH GATE";
                case FrameDebtPhase::PostRace:
                    return "RESULTS";
                case FrameDebtPhase::Inactive:
                    break;
                }
                return "INACTIVE";
            };
            const FrameDebtSample& debt = rollback.frame_debt;
            if (debt.valid) {
                std::snprintf(buffer, sizeof(buffer),
                              "FRAME DEBT %u/%u  %s E%u/S%u  PACE %u HZ  SCTP C/A/R/S %zu/%zu/%zu/%zu", debt.debt,
                              rollback.target_frame_debt, phase_name(debt.phase), rollback.input_epoch,
                              rollback.scene_epoch, rollback.pacing_target_hz, view.control_transport_buffered_bytes,
                              view.authority_transport_buffered_bytes, view.realtime_transport_buffered_bytes,
                              view.replica_transport_buffered_bytes);
            } else if (debt.intentionally_parked) {
                std::snprintf(buffer, sizeof(buffer), "FRAME DEBT HELD  %s  SCTP C/A/R/S %zu/%zu/%zu/%zu",
                              phase_name(debt.phase), view.control_transport_buffered_bytes,
                              view.authority_transport_buffered_bytes, view.realtime_transport_buffered_bytes,
                              view.replica_transport_buffered_bytes);
            } else {
                std::snprintf(buffer, sizeof(buffer), "FRAME DEBT N/A  %s  SCTP C/A/R/S %zu/%zu/%zu/%zu",
                              phase_name(debt.phase), view.control_transport_buffered_bytes,
                              view.authority_transport_buffered_bytes, view.realtime_transport_buffered_bytes,
                              view.replica_transport_buffered_bytes);
            }
            fields.emplace_back(buffer);
            std::snprintf(buffer, sizeof(buffer), "PEER DEBT %u  RECOVERING %u  HOST HOLDS %llu  PROGRESS %s/%u MS",
                          view.maximum_peer_frame_debt, view.recovering_peer_count,
                          static_cast<unsigned long long>(view.host_backpressure_events),
                          view.peer_progress_known ? "LIVE" : "N/A", view.oldest_peer_progress_age_ms);
            fields.emplace_back(buffer);
            std::snprintf(buffer, sizeof(buffer), "QUEUED %zu B / %u MS  CHECKPOINT %zu B  PUMP MAX %llu US",
                          view.pending_outbound_bytes, view.oldest_outbound_age_ms,
                          view.checkpoint_transport_buffered_bytes,
                          static_cast<unsigned long long>(view.maximum_network_pump_us));
            fields.emplace_back(buffer);
            std::snprintf(buffer, sizeof(buffer), "REPAIR TX/RX/BATCH %llu/%llu/%llu  LATE INPUT %llu",
                          static_cast<unsigned long long>(view.commit_repair_requests_sent),
                          static_cast<unsigned long long>(view.commit_repair_requests_received),
                          static_cast<unsigned long long>(view.commit_repair_batches_sent),
                          static_cast<unsigned long long>(view.late_inputs_discarded));
            fields.emplace_back(buffer);
            std::snprintf(buffer, sizeof(buffer), "INPUT ECHO/CONSUME %u/%u MS (%llu SAMPLES)  LIMIT WAITS %llu",
                          view.local_input_echo_ms, view.local_input_consume_ms,
                          static_cast<unsigned long long>(view.measured_input_echoes),
                          static_cast<unsigned long long>(view.prediction_limit_waits));
            fields.emplace_back(buffer);
            std::snprintf(buffer, sizeof(buffer), "LOCAL CONSUME P50/95/99/MAX %u/%u/%u/%u MS (%llu)",
                          view.input_consume_latency.p50_ms, view.input_consume_latency.p95_ms,
                          view.input_consume_latency.p99_ms, view.input_consume_latency.maximum_ms,
                          static_cast<unsigned long long>(view.input_consume_latency.samples));
            fields.emplace_back(buffer);
            std::snprintf(buffer, sizeof(buffer),
                          "HOST ECHO P95 %u MS  ENQUEUE P95 %u MS  PREDICTED/MISMATCH/SUPERSEDED %llu/%llu/%llu",
                          view.input_echo_latency.p95_ms, view.input_enqueue_latency.p95_ms,
                          static_cast<unsigned long long>(view.predicted_local_samples),
                          static_cast<unsigned long long>(view.mismatched_local_samples),
                          static_cast<unsigned long long>(view.superseded_local_samples));
            fields.emplace_back(buffer);
            std::snprintf(buffer, sizeof(buffer), "INPUT REFRESH / OLD-DUP REVISION %llu / %llu",
                          static_cast<unsigned long long>(view.refreshed_input_samples),
                          static_cast<unsigned long long>(view.stale_input_revisions));
            fields.emplace_back(buffer);
            std::snprintf(buffer, sizeof(buffer), "REPLICA REQUEST/MISS/WINDOW/DECODE %llu/%llu/%llu/%llu",
                          static_cast<unsigned long long>(view.live_replica_requests_sent),
                          static_cast<unsigned long long>(view.live_replica_request_misses),
                          static_cast<unsigned long long>(view.live_replica_window_rejections),
                          static_cast<unsigned long long>(view.live_replica_decode_failures));
            fields.emplace_back(buffer);
            std::snprintf(buffer, sizeof(buffer), "PACKETS %llu / %llu",
                          static_cast<unsigned long long>(view.packets_sent),
                          static_cast<unsigned long long>(view.packets_received));
            fields.emplace_back(buffer);
        }
#if defined(DKR_EXPERIMENTAL_RACE_TEST)
    }
#endif
    if (g_network_overlay_single_row && fields.size() > 1U) {
        std::string row = fields.front();
        for (std::size_t index = 1; index < fields.size(); ++index) {
            row += "  |  ";
            row += fields[index];
        }
        fields.assign(1U, std::move(row));
    }
    DrawStatusOverlay("##dkr-r-network-overlay", std::move(fields), g_network_overlay_position,
                      OverlayStackOffset(g_network_overlay_position, true, false), kCream, kRaceBlue,
                      g_network_overlay_extent);
}

std::string InputButtonSummary(std::uint16_t buttons) {
    struct Label {
        std::uint16_t mask;
        const char* text;
    };
    constexpr std::array<Label, 14> labels{{{0x8000, "A"},
                                            {0x4000, "B"},
                                            {0x2000, "Z"},
                                            {0x1000, "START"},
                                            {0x0800, "DU"},
                                            {0x0400, "DD"},
                                            {0x0200, "DL"},
                                            {0x0100, "DR"},
                                            {0x0020, "L"},
                                            {0x0010, "R"},
                                            {0x0008, "CU"},
                                            {0x0004, "CD"},
                                            {0x0002, "CL"},
                                            {0x0001, "CR"}}};
    std::string result;
    for (const Label& label : labels) {
        if ((buttons & label.mask) == 0U)
            continue;
        if (!result.empty())
            result += '+';
        result += label.text;
    }
    return result.empty() ? "-" : result;
}

void DrawControllerInputOverlay() {
    using namespace dkr::runtime::netplay;
    static ImVec2 extent{};
    if (!g_controller_input_overlay_enabled || !session().presentation_active()) {
        extent = {};
        return;
    }
    const SessionView view = session().presentation_view();
    if (view.state != ConnectionState::Running || view.local_slot >= view.room.players.size()) {
        extent = {};
        return;
    }
    std::vector<std::string> fields;
    char buffer[224]{};
    const PackedInput& local = view.local_input_submitted;
    std::snprintf(buffer, sizeof(buffer), "LOCAL P%u  X%+d Y%+d  %s", static_cast<unsigned>(view.local_slot + 1U),
                  static_cast<int>(local.stick_x), static_cast<int>(local.stick_y),
                  InputButtonSummary(local.buttons).c_str());
    fields.emplace_back(buffer);
    if (view.authoritative_inputs_valid) {
        for (std::size_t slot = 0; slot < view.room.players.size(); ++slot) {
            if (!view.room.players[slot].occupied)
                continue;
            const PackedInput& input = view.authoritative_inputs[slot];
            std::snprintf(buffer, sizeof(buffer), "HOST P%zu  X%+d Y%+d  %s", slot + 1U,
                          static_cast<int>(input.stick_x), static_cast<int>(input.stick_y),
                          InputButtonSummary(input.buttons).c_str());
            fields.emplace_back(buffer);
        }
    } else {
        fields.emplace_back("WAITING FOR PLAYER 1 COMMIT");
    }
    DrawStatusOverlay("##dkr-r-controller-input-overlay", std::move(fields), g_controller_input_overlay_position,
                      OverlayStackOffset(g_controller_input_overlay_position, true, true), kCream, kAccent, extent);
}

const char* OnlineFailureSummary(dkr::runtime::netplay::OnlineFailureCode code) {
    using dkr::runtime::netplay::OnlineFailureCode;
    switch (code) {
    case OnlineFailureCode::ProtocolMismatch:
    case OnlineFailureCode::BuildMismatch:
    case OnlineFailureCode::PatchPolicyMismatch:
        return "DKR-R versions don't match.";
    case OnlineFailureCode::GamePakMismatch:
        return "ROM versions don't match.";
    case OnlineFailureCode::GameplaySettingsMismatch:
        return "Required game settings don't match.";
    case OnlineFailureCode::MagicCodesMismatch:
        return "Magic Codes don't match.";
    case OnlineFailureCode::SaveMismatch:
        return "Couldn't sync the online save.";
    case OnlineFailureCode::SimulationRateMismatch:
        return "Game update rates don't match.";
    case OnlineFailureCode::PlatformMismatch:
        return "These builds can't play together.";
    case OnlineFailureCode::InvitationExpired:
        return "This lobby code has expired.";
    case OnlineFailureCode::InvitationInvalid:
        return "This lobby code isn't valid.";
    case OnlineFailureCode::HostUnreachable:
        return "Couldn't reach the host.";
    case OnlineFailureCode::RequestRejected:
        return "The host declined your request.";
    case OnlineFailureCode::Blocked:
        return "This player is blocked.";
    case OnlineFailureCode::LobbyFull:
        return "This lobby is full.";
    case OnlineFailureCode::LobbyLocked:
        return "This lobby isn't accepting players.";
    case OnlineFailureCode::BaselineFailure:
        return "Couldn't sync the starting game state.";
    case OnlineFailureCode::DeterminismFailure:
        return "The game lost sync.";
    case OnlineFailureCode::RecoveryFailure:
        return "Game sync couldn't be restored.";
    case OnlineFailureCode::FinishBarrierTimeout:
        return "Couldn't sync the race results.";
    case OnlineFailureCode::TransportFailure:
        return "Connection lost.";
    default:
        return "The online session couldn't continue.";
    }
}

bool UpdateOnlineErrorNotification() {
    using dkr::runtime::netplay::ConnectionState;
    const auto view = dkr::runtime::netplay::session().presentation_view();
    const bool failed = view.state == ConnectionState::Failed && !view.status.empty();
    if (failed && (!g_online_error_was_active || view.status != g_last_online_error)) {
        g_last_online_error = view.status;
        g_online_error_started = std::chrono::steady_clock::now();
        g_online_failure_modal = dkr::runtime::netplay::classify_online_failure(view.status);
        g_online_error_notification = OnlineFailureSummary(g_online_failure_modal.code);
        g_online_failure_modal_message = view.status;
        g_online_failure_modal_requested = true;
    }
    g_online_error_was_active = failed;
    if (!failed)
        g_last_online_error.clear();
    if (g_online_error_notification.empty() || g_online_error_started.time_since_epoch().count() == 0) {
        return false;
    }
    return std::chrono::steady_clock::now() - g_online_error_started < std::chrono::seconds(10);
}

const char* OnlineFailureRecoveryText(dkr::runtime::netplay::OnlineFailureCode code) {
    using dkr::runtime::netplay::OnlineFailureCode;
    switch (code) {
    case OnlineFailureCode::ProtocolMismatch:
    case OnlineFailureCode::BuildMismatch:
    case OnlineFailureCode::PatchPolicyMismatch:
        return "Everyone needs the same DKR-R version. Update and reconnect.";
    case OnlineFailureCode::GamePakMismatch:
        return "Choose the same ROM version as the host, then reconnect.";
    case OnlineFailureCode::GameplaySettingsMismatch:
        return "Match the host's required game settings, then rejoin.";
    case OnlineFailureCode::MagicCodesMismatch:
        return "Match the Magic Codes listed below, then reconnect.";
    case OnlineFailureCode::SaveMismatch:
        return "Rejoin to sync the online save. If it fails again, the host should check their Online save in Save Manager. Don't replace offline saves.";
    case OnlineFailureCode::SimulationRateMismatch:
        return "Game update rates don't match. Check Details and make sure everyone uses the same DKR-R version.";
    case OnlineFailureCode::PlatformMismatch:
        return "These builds can't play together. Use matching releases and check Details.";
    case OnlineFailureCode::InvitationExpired:
    case OnlineFailureCode::InvitationInvalid:
        return "Ask the host for a new lobby code.";
    case OnlineFailureCode::HostUnreachable:
        return "Check that the host is online and the code is current. Allow DKR-R through your firewall if needed, then retry.";
    case OnlineFailureCode::RequestRejected:
        return "The host declined your request. Ask them before trying again.";
    case OnlineFailureCode::Blocked:
        return "The host must unblock this player before they can join.";
    case OnlineFailureCode::LobbyFull:
        return "This lobby is full. Try again when a player leaves.";
    case OnlineFailureCode::LobbyLocked:
        return "This lobby isn't accepting players. Ask the host to unlock it or wait for the game to finish.";
    case OnlineFailureCode::BaselineFailure:
        return "Return to the lobby and let the host start again. If it repeats, keep the logs for support.";
    case OnlineFailureCode::DeterminismFailure:
        return "The game lost sync. Return to the lobby and try again.";
    case OnlineFailureCode::RecoveryFailure:
        return "Game sync couldn't be restored. Return to the lobby and try again.";
    case OnlineFailureCode::FinishBarrierTimeout:
        return "Couldn't sync the race results. Return to the lobby and try again.";
    case OnlineFailureCode::TransportFailure:
        return "Connection lost. Check your connection and rejoin.";
    case OnlineFailureCode::None:
    case OnlineFailureCode::Unknown:
    default:
        return "The session couldn't continue. Check Details, then return to Online.";
    }
}

void DrawMagicCodeDifferences(const dkr::runtime::netplay::OnlineFailure& failure) {
    if (!failure.has_magic_code_details)
        return;
    const std::uint64_t host_only = failure.expected_magic_codes & ~failure.candidate_magic_codes;
    const std::uint64_t racer_only = failure.candidate_magic_codes & ~failure.expected_magic_codes;
    if (host_only == 0U && racer_only == 0U)
        return;

    ImGui::Separator();
    ImGui::TextUnformatted("MAGIC CODE DIFFERENCES");
    for (const auto& definition : dkr::runtime::magic_codes::kMagicCodeDefinitions) {
        const std::uint64_t bit = dkr::runtime::magic_codes::magic_code_bit(definition.internal_index);
        if ((host_only & bit) != 0U) {
            ImGui::BulletText("ENABLE: %s - %s", definition.phrase, definition.effect);
        } else if ((racer_only & bit) != 0U) {
            ImGui::BulletText("DISABLE: %s - %s", definition.phrase, definition.effect);
        }
    }
}

void DrawOnlineFailureModal() {
    constexpr const char* kPopupName = "DKR-R Online needs attention";
    if (g_online_failure_modal_requested) {
        ImGui::OpenPopup(kPopupName);
        g_online_failure_modal_requested = false;
    }

    const ImVec2 display = ImGui::GetIO().DisplaySize;
    const PaddockFlatScope paddock;
    const bool details = g_online_failure_modal.has_magic_code_details ||
                         dkr::runtime::netplay::session().presentation_view().compatibility_sync_offer.has_value();
    const ImVec2 size{std::min(display.x - 32.F, 700.F), std::min(display.y - 40.F, details ? 570.F : 400.F)};
    ImGui::SetNextWindowSize(size, ImGuiCond_Always);
    if (!BeginPaddockModalWindow(kPopupName, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings)) {
        g_online_failure_modal_active = false;
        return;
    }
    g_online_failure_modal_active = true;

    PaddockHeading("Session ended", 23.F, 0xFFF0C2, ImGui::GetContentRegionAvail().x, 1.2F);
    ImGui::Dummy({0.0F, 4.0F});

    const float footer_height = 58.0F;
    ImGui::PushStyleColor(ImGuiCol_ChildBg, PaddockRgb(0x082536));
    if (BeginPaddedChild("##online-failure-help", {0.0F, -(footer_height + ImGui::GetStyle().ItemSpacing.y)}, true)) {
        ImGui::PushTextWrapPos(0.0F);
        ImGui::TextWrapped("%s", OnlineFailureSummary(g_online_failure_modal.code));
        DrawTechnicalDetails(OnlineTextForDisplay(g_online_failure_modal_message));
        ImGui::Dummy({0.0F, 8.0F});
        ImGui::TextColored(kWarm, "WHAT TO DO");
        ImGui::TextWrapped("%s", OnlineFailureRecoveryText(g_online_failure_modal.code));
        DrawMagicCodeDifferences(g_online_failure_modal);
        const auto session_view = dkr::runtime::netplay::session().presentation_view();
        if (session_view.compatibility_sync_offer.has_value()) {
            ImGui::Separator();
            ImGui::TextColored(kAccent, "MATCH HOST SETTINGS");
            ImGui::TextWrapped(
                "Match the host's ROM and Magic Codes, then reconnect. The required ROM must already be in your library; ROM files aren't downloaded.");
        }
        ImGui::PopTextWrapPos();
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();

    const auto session_view = dkr::runtime::netplay::session().presentation_view();
    if (session_view.compatibility_sync_offer.has_value()) {
        if (ImGui::Button("SYNC WITH HOST & RETRY", {280.0F, 42.0F})) {
            g_online_compatibility_sync_requested = true;
            g_online_failure_modal_active = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
    }
    const float button_width = 150.0F;
    if (ImGui::Button("GOT IT", {button_width, 42.0F})) {
        g_online_failure_modal_active = false;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void DrawOnlineErrorNotification() {
    const auto now = std::chrono::steady_clock::now();
    const float elapsed = std::chrono::duration<float>(now - g_online_error_started).count();
    if (elapsed < 0.0F || elapsed >= 10.0F || g_online_error_notification.empty()) {
        return;
    }

    // Remain fully legible for eight seconds, then fade smoothly during the
    // final two. This is a non-modal warning: the persistent error remains in
    // Online MP, while gameplay/overlay controls stay usable underneath it.
    const float alpha = elapsed <= 8.0F ? 1.0F : std::clamp((10.0F - elapsed) / 2.0F, 0.0F, 1.0F);
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    const float width = std::clamp(display.x * 0.70F, 340.0F, 900.0F);
    ImGui::SetNextWindowPos({display.x * 0.5F, display.y - 24.0F}, ImGuiCond_Always, {0.5F, 1.0F});
    ImGui::SetNextWindowSize({width, 0.0F}, ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.94F * alpha);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, alpha);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 14.0F);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {18.0F, 14.0F});
    ImGui::PushStyleColor(ImGuiCol_WindowBg, {0.12F, 0.025F, 0.025F, 0.96F});
    ImGui::PushStyleColor(ImGuiCol_Border, kRaceRed);
    if (ImGui::Begin("##dkr-r-online-error-notification", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoInputs |
                         ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::PushStyleColor(ImGuiCol_Text, kWarm);
        if (g_font_title != nullptr)
            ImGui::PushFont(g_font_title);
        ImGui::TextUnformatted("SESSION ENDED");
        if (g_font_title != nullptr)
            ImGui::PopFont();
        ImGui::PopStyleColor();
        ImGui::Dummy({0.0F, 4.0F});
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width - 36.0F);
        ImGui::TextWrapped("%s", g_online_error_notification.c_str());
        ImGui::PopTextWrapPos();
    }
    ImGui::End();
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(3);
}

void DrawOnlineStartCountdown() {
    const auto view = dkr::runtime::netplay::session().presentation_view();
    static std::uint32_t observed_generation = 0U;
    static std::uint32_t sounded_second = 0U;
    if (!view.launch_countdown_active || view.launch_countdown_remaining_ms == 0U) {
        sounded_second = 0U;
        return;
    }

    if (observed_generation != view.launch_countdown_generation) {
        observed_generation = view.launch_countdown_generation;
        sounded_second = 0U;
    }
    const std::uint32_t second = std::clamp((view.launch_countdown_remaining_ms + 999U) / 1000U, 1U, 5U);
    if (second != sounded_second) {
        sounded_second = second;
        const auto tone = dkr::runtime::ui_cues::online_launch_tone(second);
        if (tone) {
            dkr::runtime::platform::request_ui_tone(tone.frequency_hz, tone.duration_ms);
        }
    }

    if (g_online_countdown_panel_frame == ImGui::GetFrameCount())
        return;
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    const float maximum_width = std::max(280.0F, display.x - 32.0F);
    const float width = std::min(std::clamp(display.x * 0.58F, 460.0F, 900.0F), maximum_width);
    ImGui::SetNextWindowPos({display.x * 0.5F, display.y * 0.42F}, ImGuiCond_Always, {0.5F, 0.5F});
    ImGui::SetNextWindowSize({width, 0.0F}, ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.94F);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 18.0F);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {24.0F, 20.0F});
    ImGui::PushStyleColor(ImGuiCol_WindowBg, {0.025F, 0.08F, 0.12F, 0.97F});
    ImGui::PushStyleColor(ImGuiCol_Border, kAccent);
    if (ImGui::Begin("##dkr-r-online-start-countdown", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoInputs |
                         ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoSavedSettings)) {
        const char* heading = "DKR-R ONLINE STARTING IN...";
        if (g_font_title != nullptr)
            ImGui::PushFont(g_font_title);
        ImGui::PushStyleColor(ImGuiCol_Text, kWarm);
        const float heading_width = ImGui::CalcTextSize(heading).x;
        const float heading_available = ImGui::GetContentRegionAvail().x;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0F, (heading_available - heading_width) * 0.5F));
        ImGui::TextUnformatted(heading);
        ImGui::PopStyleColor();
        if (g_font_title != nullptr)
            ImGui::PopFont();
        ImGui::Dummy({0.0F, 8.0F});
        char number[2]{static_cast<char>('0' + second), '\0'};
        if (g_font_title != nullptr)
            ImGui::PushFont(g_font_title);
        ImGui::SetWindowFontScale(3.6F);
        const float number_width = ImGui::CalcTextSize(number).x;
        const float number_available = ImGui::GetContentRegionAvail().x;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0F, (number_available - number_width) * 0.5F));
        ImGui::PushStyleColor(ImGuiCol_Text, kRaceRed);
        ImGui::TextUnformatted(number);
        ImGui::PopStyleColor();
        ImGui::SetWindowFontScale(1.0F);
        if (g_font_title != nullptr)
            ImGui::PopFont();
    }
    ImGui::End();
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(2);
}

const char* OnlineWaitReasonLabel(dkr::runtime::netplay::OnlineWaitReason reason) {
    using dkr::runtime::netplay::OnlineWaitReason;
    switch (reason) {
    case OnlineWaitReason::Loading:
        return "Syncing game...";
    case OnlineWaitReason::RaceStart:
        return "Syncing race start...";
    case OnlineWaitReason::Transition:
        return "Syncing next screen...";
    case OnlineWaitReason::RaceFinish:
        return "Syncing results...";
    case OnlineWaitReason::Recovery:
        return "Restoring game sync...";
    case OnlineWaitReason::ClientCatchUp:
        return "Waiting for a player to catch up...";
    case OnlineWaitReason::Cutscene:
        return "Syncing cutscene...";
    case OnlineWaitReason::None:
    default:
        return nullptr;
    }
}

bool OnlineWaitingActive(const dkr::runtime::netplay::SessionView& view) {
    const bool launch_wait = view.launch_stage == dkr::runtime::netplay::LaunchStage::Preparing ||
                             view.launch_stage == dkr::runtime::netplay::LaunchStage::Committing ||
                             view.launch_stage == dkr::runtime::netplay::LaunchStage::Releasing ||
                             (view.launch_countdown_active && view.launch_countdown_remaining_ms == 0U);
    return launch_wait ||
#if defined(DKR_EXPERIMENTAL_RACE_TEST)
           (dkr::runtime::netplay::experimental::runtime_view().active &&
            dkr::runtime::netplay::experimental::runtime_view().wait !=
                dkr::runtime::netplay::experimental::PumpWait::None &&
            dkr::runtime::netplay::experimental::runtime_view().wait !=
                dkr::runtime::netplay::experimental::PumpWait::FramePacing) ||
#endif
           dkr::runtime::netplay::online_wait_reason() != dkr::runtime::netplay::OnlineWaitReason::None;
}

void DrawMipmapLoadingModal() {
    dkr::runtime::ui::draw_mipmap_loading_modal();
}

// Transient device and background-work notices stay in the middle band on
// the right. Social actions, achievements and the race HUD use the corners.
std::string TakeLobbyHostChange() {
    namespace links = dkr::runtime::netplay::links;
    static links::Id room = 0, serial = 0;
    auto& session = dkr::runtime::netplay::session();
    if (!session.active()) {
        room = serial = 0;
        return {};
    }
    auto hub = dkr::runtime::spectators::party_link(&session);
    if (!hub)
        return {};
    std::unique_lock lock(hub->mutex, std::try_to_lock);
    if (!lock || !hub->enabled || !hub->links.finished || hub->links.handover.phase() != links::Phase::Committed)
        return {};
    const auto& committed = hub->links.handover.proposal();
    if (!committed || (room == committed->before.room && serial == committed->serial))
        return {};
    room = committed->before.room;
    serial = committed->serial;
    if (committed->successor == hub->local)
        return "You are now hosting.";
    const auto roster = hub->party.snapshot();
    for (const auto& member : roster.members)
        if (member.id == committed->successor)
            return member.name + " is hosting.";
    return "The transfer is complete.";
}
void DrawRaceStatusNotice(bool menu) {
    static double next_sample = 0., until = 0.;
    static int last_frame = -2;
    static std::uint64_t pack_generation = 0;
    static std::vector<std::pair<std::string, std::size_t>> packs;
    static std::array<bool, 4> connected{};
    static bool syncing = false, sending = false, device_notice = false;
    static const char* title = nullptr;
    static std::string detail;
    const double now = ImGui::GetTime();
    const int frame = ImGui::GetFrameCount();
    const bool reset = last_frame + 1 != frame;
    last_frame = frame;
    if (reset || now >= next_sample) {
        next_sample = now + .5;
        std::string lost;
        for (std::size_t i = 0; i < connected.size(); ++i) {
            const auto device = dkr::runtime::platform::player_controller_status(i);
            if (connected[i] && !device.connected) {
                if (!lost.empty())
                    lost += ", ";
                lost += "P" + std::to_string(i + 1);
            }
            connected[i] = device.connected;
        }
        bool packs_changed = false;
        const auto generation = dkr::runtime::texture_packs::generation();
        if (reset || generation != pack_generation) {
            decltype(packs) enabled;
            for (const auto& pack : dkr::runtime::texture_packs::snapshot(true))
                if (pack.enabled)
                    enabled.emplace_back(pack.id, pack.priority);
            packs_changed = packs != enabled;
            packs = std::move(enabled);
            pack_generation = generation;
        }
        const auto cloud = dkr::store::service().view();
        const bool sync = cloud->cloud_sync == dkr::cloud_saves::SyncStatus::Syncing;
        const bool report = dkr::crash_reports::view().sending;
        if (const auto host = menu ? std::string{} : TakeLobbyHostChange(); !host.empty()) {
            title = "HOST CHANGED";
            detail = host;
            until = now + 4.;
        } else if (reset) {
            title = nullptr;
        } else if (!lost.empty()) {
            title = "CONTROLLER DISCONNECTED";
            detail = "Reconnect " + lost + " or choose another device in Controls.";
            until = now + 5.;
        } else if (packs_changed) {
            title = "TEXTURE PACKS";
            detail = packs.empty() ? "Original textures" : std::to_string(packs.size()) + " enabled";
            until = now + 3.;
        } else if (sync && !syncing) {
            title = "CLOUD SAVES";
            detail = "Syncing saves...";
            until = now + 2.;
        } else if (report && !sending) {
            title = "CRASH REPORT";
            detail = "Sending report...";
            until = now + 2.;
        } else if ((syncing && !sync && detail == "Syncing saves...") ||
                   (sending && !report && detail == "Sending report...")) {
            title = nullptr;
        }
        device_notice = title && std::string_view(title) == "CONTROLLER DISCONNECTED";
        syncing = sync;
        sending = report;
    }
    if ((menu && !device_notice) || !title || now >= until)
        return;
    const auto* vp = ImGui::GetMainViewport();
    const float width = std::max(1.F, std::min(350.F, vp->WorkSize.x - 40.F));
    ImGui::SetNextWindowPos({vp->WorkPos.x + vp->WorkSize.x - 20.F, vp->WorkPos.y + vp->WorkSize.y * .50F},
                            ImGuiCond_Always, {1.F, .5F});
    ImGui::SetNextWindowSize({width, 0.F});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 12.F);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {16.F, 12.F});
    ImGui::PushStyleColor(ImGuiCol_WindowBg, PaddockRgb(0x0A202D, 238));
    if (ImGui::Begin("##race-status", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                         (menu ? 0 : ImGuiWindowFlags_NoInputs) | ImGuiWindowFlags_NoSavedSettings |
                         ImGuiWindowFlags_NoFocusOnAppearing)) {
        PaddockText(PaddockReading(13.F, true), PaddockRgb(0x81E5CF), title, width - 32.F);
        PaddockText(PaddockReading(15.F, true), PaddockRgb(0xFFF6DA), detail, width - 32.F);
        if (menu && device_notice && PaddockButton("Controls", PaddockButtonKind::Settings)) {
            g_page_navigation_request = kPageControls;
            until = 0.;
        }
    }
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
}

void DrawOnlineWaitingNotification(const dkr::runtime::netplay::SessionView& view) {
    using dkr::runtime::netplay::LaunchStage;
    const auto runtime_reason = dkr::runtime::netplay::online_wait_reason();
    std::uint64_t runtime_generation = dkr::runtime::netplay::online_wait_episode();
    const char* reason = nullptr;
    bool launch_wait = true;
    if (view.launch_countdown_active && view.launch_countdown_remaining_ms == 0U) {
        reason = "Waiting for host...";
    } else {
        switch (view.launch_stage) {
        case LaunchStage::Preparing:
            reason = "Checking players...";
            break;
        case LaunchStage::Committing:
            reason = "Preparing game...";
            break;
        case LaunchStage::Releasing:
            reason = "Starting game...";
            break;
        default:
            launch_wait = false;
            reason = OnlineWaitReasonLabel(runtime_reason);
            break;
        }
    }

#if defined(DKR_EXPERIMENTAL_RACE_TEST)
    const auto owned = dkr::runtime::netplay::experimental::runtime_view();
    if (owned.active) {
        using dkr::runtime::netplay::experimental::PumpWait;
        runtime_generation = owned.epoch * 16 + unsigned(owned.wait);
        if (owned.initial_admission) {
            reason = "Syncing game...";
            launch_wait = true;
        } else
            switch (owned.wait) {
            case PumpWait::OwnerInput:
                reason = "Waiting for player input...";
                break;
            case PumpWait::Confirmation:
                reason = "Syncing next screen...";
                break;
            case PumpWait::ScenePeers:
                reason = "Waiting for players to load...";
                break;
            case PumpWait::ScenePreparation:
                reason = "Loading next screen...";
                break;
            case PumpWait::PresentationDrain:
                reason = "Updating display...";
                break;
            default:
                reason = nullptr;
                break;
            }
    }
#endif
    // The text outlives the wait it describes while the notice lingers.
    static dkr::online_stability::WaitNotice notice;
    static const char* shown_reason = nullptr;
    static std::uint64_t observed_generation = 0U;
    const bool restart = observed_generation != runtime_generation;
    observed_generation = runtime_generation;
    if (reason != nullptr)
        shown_reason = reason;
    if (!notice.visible(reason != nullptr, reason != nullptr && launch_wait, restart,
                        std::chrono::steady_clock::now()) ||
        shown_reason == nullptr)
        return;
    reason = shown_reason;

    const ImVec2 display = ImGui::GetIO().DisplaySize;
    const float width = std::max(1.F, std::min(display.x - 32.F, ImGui::CalcTextSize(reason).x + 84.F));
    ImGui::SetNextWindowPos({display.x * 0.5F, display.y - 28.0F}, ImGuiCond_Always, {0.5F, 1.0F});
    ImGui::SetNextWindowSize({width, 0.0F}, ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.95F);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 14.0F);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {18.0F, 14.0F});
    ImGui::PushStyleColor(ImGuiCol_WindowBg, {0.025F, 0.08F, 0.12F, 0.97F});
    ImGui::PushStyleColor(ImGuiCol_Border, kAccent);
    if (ImGui::Begin("##dkr-r-online-waiting", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoInputs |
                         ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoSavedSettings)) {
        const ImVec2 spinner_center{ImGui::GetCursorScreenPos().x + 11.0F,
                                    ImGui::GetCursorScreenPos().y + ImGui::GetTextLineHeight() * 0.5F};
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const float angle = static_cast<float>(ImGui::GetTime() * 4.5);
        draw->PathArcTo(spinner_center, 8.0F, angle, angle + 4.7F, 18);
        draw->PathStroke(ImGui::ColorConvertFloat4ToU32(kWarm), false, 3.0F);
        ImGui::Dummy({24.0F, 1.0F});
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Text, PaddockRgb(0xFFF6DA));
        ImGui::TextWrapped("%s", reason);
        ImGui::PopStyleColor();
    }
    ImGui::End();
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(2);
}

#if defined(DKR_EXPERIMENTAL_RACE_TEST)
// A racer without a seat in the running minigame: say why they are watching.
// At the bottom edge, between the item slot and the minimap: the watched
// racer's HUD fills the top.
void DrawMinigameWatchNotice() {
    if (!dkr::runtime::netplay::experimental::runtime_view().watching_minigame)
        return;
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    const float width = std::min(std::clamp(display.x * 0.46F, 360.0F, 680.0F), std::max(280.0F, display.x - 32.0F));
    ImGui::SetNextWindowPos({display.x * 0.5F, display.y - 18.0F}, ImGuiCond_Always, {0.5F, 1.0F});
    ImGui::SetNextWindowSize({width, 0.0F}, ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.76F);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 14.0F);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {18.0F, 10.0F});
    ImGui::PushStyleColor(ImGuiCol_WindowBg, {0.025F, 0.08F, 0.12F, 0.86F});
    ImGui::PushStyleColor(ImGuiCol_Border, kAccent);
    if (ImGui::Begin("##dkr-r-minigame-watching", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoInputs |
                         ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::PushStyleColor(ImGuiCol_Text, kWarm);
        ImGui::TextWrapped("%s", dkr::runtime::netplay::minigames::kWatchingNotice);
        ImGui::PopStyleColor();
        ImGui::PushStyleColor(ImGuiCol_Text, kMuted);
        ImGui::TextWrapped("%s", "D-pad left/right: racer. C-up: camera. You race again after it.");
        ImGui::PopStyleColor();
    }
    ImGui::End();
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(2);
}
#endif

bool OnlineNotificationActive() {
    return InviteUiVisible() || g_online_notifications.current(std::chrono::steady_clock::now()) != nullptr;
}

void DrawSavingProgress() {
    const auto* viewport = ImGui::GetMainViewport();
    const ImVec2 position{viewport->WorkPos.x + 16.F, viewport->WorkPos.y + viewport->WorkSize.y - 52.F};
    const auto caption = dkr::localisation::source("Saving Progress");
    const auto type = PaddockReading(14.F, true, 1.3F);
    auto* draw = ImGui::GetForegroundDrawList();
    draw->AddRectFilled(position, {position.x + PaddockMeasure(type, caption) + 43.F, position.y + 36.F},
                        PaddockCol(0x092737, 224), 8.F);
    const float angle = float(std::fmod(ImGui::GetTime(), 1.0)) * 6.2831853F;
    draw->PathArcTo({position.x + 16.F, position.y + 18.F}, 6.F, angle, angle + 4.6F, 16);
    draw->PathStroke(PaddockCol(0x67DCC3), 0, 1.8F);
    PaddockDrawRun(draw, type, {position.x + 30.F, position.y + (36.F - type.line) * 0.5F}, PaddockCol(0xFFF6DA),
                   caption.data(), caption.data() + caption.size());
}

void DrawCommunityNotification(float& occupied);
void DrawOnlineNotification(bool example = false, bool community = false) {
    float occupied = 0.F;
    DrawInviteUi(occupied, example);
    if (community && !example)
        DrawCommunityNotification(occupied);
    const auto now = std::chrono::steady_clock::now();
    std::optional<dkr::runtime::ui_notifications::Queue> sample;
    if (example) {
        sample.emplace();
        const auto at = now - std::chrono::seconds(1);
        sample->push(dkr::runtime::ui_notifications::Kind::FriendOnline, "FRIEND ONLINE", "Blue Skies", at);
        sample->push(dkr::runtime::ui_notifications::Kind::FriendOnline, "FRIEND ONLINE", "Acorn", at);
    }
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    const float width = std::min(std::max(1.F, display.x - 36.F), std::clamp(display.x * .30F, 330.F, 430.F));
    const int position = std::clamp(g_friend_online_notification_position, 0, 3);
    constexpr std::array names{"##dkr-r-online-notification", "##dkr-r-online-second", "##dkr-r-online-third"};
    for (std::size_t index = 0; index < names.size(); ++index) {
        const float stack_offset = OverlayStackOffset(position, true, true) + occupied;
        if (stack_offset + 150.F > display.y)
            break;
        const auto* notification = (sample ? *sample : g_online_notifications).row(index, now);
        if (notification == nullptr)
            break;
        const float alpha = dkr::runtime::ui_notifications::Queue::alpha(*notification, now);
        constexpr float margin = 18.0F;
        ImVec2 at{margin, margin + stack_offset};
        ImVec2 pivot{0.0F, 0.0F};
        if (position == 1 || position == 3) {
            at.x = display.x - margin;
            pivot.x = 1.0F;
        }
        if (position >= 2) {
            at.y = display.y - margin - stack_offset;
            pivot.y = 1.0F;
        }
        ImGui::SetNextWindowPos(at, ImGuiCond_Always, pivot);
        ImGui::SetNextWindowSize({width, 0.0F}, ImGuiCond_Always);
        ImGui::SetNextWindowBgAlpha(0.94F * alpha);
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, alpha);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 14.0F);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {17.F, 12.F});
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.F);
        ImGui::PushStyleColor(ImGuiCol_WindowBg, PaddockRgb(0x0A202D, 244));
        ImGui::PushStyleColor(ImGuiCol_Border, kAccent);
        if (ImGui::Begin(names[index], nullptr,
                         ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoInputs |
                             ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoSavedSettings)) {
            PaddockText(PaddockSign(18.F, 1.16F), PaddockRgb(0xFFD075), notification->title, width - 34.F);
            PaddockText(PaddockReading(16.F, true, 1.2F), PaddockRgb(0xEFFBFF), notification->message, width - 34.F);
        }
        occupied += std::max(ImGui::GetWindowHeight(), ImGui::GetCursorPosY() + 14.F) + 10.F;
        ImGui::End();
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar(4);
    }
}

void DrawTexturePackRemovalModal() {
    const float display_width = std::max(ImGui::GetIO().DisplaySize.x, 1.0F);
    const float minimum_width = std::min(480.0F, display_width - 36.0F);
    ImGui::SetNextWindowSizeConstraints({std::max(minimum_width, 280.0F), 0.0F},
                                        {std::min(680.0F, display_width - 18.0F), FLT_MAX});
    if (!BeginPaddedModal("Remove texture pack?", ImGuiWindowFlags_AlwaysAutoResize)) {
        return;
    }
    ImGui::TextUnformatted("REMOVE TEXTURE PACK?");
    ImGui::Separator();
    ImGui::TextWrapped("%s", g_texture_pack_remove_name.c_str());
    ImGui::Dummy({0.0F, 6.0F});
    ImGui::TextWrapped("Hide keeps the pack installed. Restore it using the Hidden filter.");
    ImGui::Dummy({0.0F, 8.0F});
    ImGui::PushStyleColor(ImGuiCol_Text, kRaceRed);
    ImGui::TextUnformatted("DELETION CAN'T BE UNDONE");
    ImGui::PopStyleColor();
    ImGui::TextWrapped("Delete removes DKR-R's installed copy. Your original archive is kept.");
    ImGui::Dummy({0.0F, 12.0F});
    const float available = std::max(ImGui::GetContentRegionAvail().x, 1.0F);
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    const bool compact = available < 560.0F;
    const float action_width = compact ? available : std::max((available - gap * 2.0F) / 3.0F, 1.0F);
    if (ImGui::Button("CANCEL", {action_width, 44.0F})) {
        ImGui::CloseCurrentPopup();
    }
    if (!compact)
        ImGui::SameLine();
    if (ImGui::Button("HIDE FROM LIST", {action_width, 44.0F})) {
        dkr::runtime::texture_packs::set_hidden(g_texture_pack_remove_id, true, g_texture_pack_status);
        ImGui::CloseCurrentPopup();
    }
    if (!compact)
        ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Button, {0.45F, 0.09F, 0.10F, 1.0F});
    if (ImGui::Button("DELETE COMPLETELY", {action_width, 44.0F})) {
        dkr::runtime::texture_packs::delete_managed(g_texture_pack_remove_id, g_texture_pack_status);
        ImGui::CloseCurrentPopup();
    }
    ImGui::PopStyleColor();
    ImGui::EndPopup();
}

std::string FormatManagedTexturePackSize(std::uintmax_t bytes) {
    constexpr std::array<const char*, 5> units{{"B", "KB", "MB", "GB", "TB"}};
    double value = static_cast<double>(bytes);
    std::size_t unit = 0U;
    while (value >= 1024.0 && unit + 1U < units.size()) {
        value /= 1024.0;
        ++unit;
    }
    char result[64]{};
    std::snprintf(result, sizeof(result), unit == 0U ? "%.0f %s" : "%.1f %s", value, units[unit]);
    return result;
}

std::string g_texture_modern_request;
bool RequestTexturePackToggle(const dkr::runtime::texture_packs::PackInfo& pack) {
    if (!pack.enabled && !dkr::runtime::enhancements::modern_presentation_enabled()) {
        g_texture_modern_request = pack.id;
        return true;
    }
    dkr::runtime::texture_packs::set_enabled(pack.id, !pack.enabled);
    return false;
}

void DrawTextureGraphicsPrompt() {
    constexpr auto popup = "Texture pack warning";
    if (g_texture_modern_request.empty())
        return;
    if (!ImGui::IsPopupOpen(popup))
        ImGui::OpenPopup(popup);
    const auto screen = ImGui::GetMainViewport()->WorkSize;
    const float panel = std::min(540.F, screen.x - 24.F);
    ImGui::SetNextWindowSizeConstraints({panel, 0.F}, {panel, screen.y - 32.F});
    if (!BeginPaddockModalWindow(popup, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings))
        return;
    const auto packs = dkr::runtime::texture_packs::snapshot();
    const auto pack = std::find_if(packs.begin(), packs.end(), [](const auto& p) {
        return p.id == g_texture_modern_request && p.compatible && !p.hidden;
    });
    const float width = ImGui::GetContentRegionAvail().x;
    const bool allowed = !dkr::runtime::software_renderer::accurate_required();
    if (pack != packs.end()) {
        PaddockText(PaddockReading(18.F, true), PaddockRgb(0xFFF6DA), pack->name, width);
        PaddockGap(8.F);
        PaddockText(
            PaddockReading(16.F, false), PaddockRgb(0xFFB6AD),
            allowed
                ? "Accurate mode uses the original textures. Switch to Modern to see this pack in-game."
                : "This renderer requires Accurate mode. Choose a renderer that supports Modern in Graphics to use texture packs.",
            width);
    } else {
        PaddockText(PaddockReading(16.F, false), PaddockRgb(0xFFB6AD), "This pack is no longer available.", width);
    }
    PaddockGap(14.F);
    bool close = PaddockButton("Cancel", PaddockButtonKind::Plain, width);
    ImGui::SetItemDefaultFocus();
    if (pack != packs.end() && !close) {
        if (allowed) {
            PaddockGap(6.F);
            if (PaddockButton("Switch to Modern & enable", PaddockButtonKind::Primary, width)) {
                SwitchToModernGraphics();
                if (dkr::runtime::enhancements::modern_presentation_enabled())
                    dkr::runtime::texture_packs::set_enabled(pack->id, true);
                close = true;
            }
        }
        if (!close) {
            PaddockGap(6.F);
            if (PaddockButton("Enable for later", PaddockButtonKind::Plain, width)) {
                dkr::runtime::texture_packs::set_enabled(pack->id, true);
                close = true;
            }
        }
    }
    if (close || ImGui::IsKeyPressed(ImGuiKey_Escape) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight)) {
        g_texture_modern_request.clear();
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

bool DrawTexturePackManagementModal(const std::vector<dkr::runtime::texture_packs::PackInfo>& packs) {
    constexpr const char* kPopupName = "Manage texture pack";
    const float display_width = std::max(ImGui::GetIO().DisplaySize.x, 1.0F);
    ImGui::SetNextWindowSizeConstraints({std::min(540.0F, display_width - 36.0F), 0.0F},
                                        {std::min(720.0F, display_width - 18.0F), FLT_MAX});
    if (!BeginPaddedModal(kPopupName, ImGuiWindowFlags_AlwaysAutoResize)) {
        return false;
    }

    const auto match =
        std::find_if(packs.begin(), packs.end(), [](const auto& pack) { return pack.id == g_texture_pack_manage_id; });
    if (match == packs.end()) {
        ImGui::TextUnformatted("MANAGE TEXTURE PACK");
        ImGui::Separator();
        ImGui::TextWrapped("This texture pack is no longer present in DKR-R's managed library.");
        if (ImGui::Button("CLOSE", {150.0F, 42.0F})) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
        return false;
    }

    const auto& pack = *match;
    ImGui::TextUnformatted("MANAGE TEXTURE PACK");
    ImGui::Separator();
    ImGui::TextWrapped("%s", pack.name.c_str());
    ImGui::Dummy({0.0F, 5.0F});

    ImGui::PushStyleColor(ImGuiCol_Text, pack.compatible && !pack.hidden ? kAccent : kWarm);
    ImGui::TextUnformatted(pack.hidden ? "HIDDEN" : (pack.enabled ? "ACTIVE" : "INACTIVE"));
    ImGui::SameLine();
    ImGui::TextUnformatted("  -  ");
    ImGui::SameLine();
    ImGui::TextUnformatted(pack.compatible ? "COMPATIBLE" : "INCOMPATIBLE");
    ImGui::PopStyleColor();

    if (ImGui::BeginTable("texture-pack-information", 2,
                          ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH)) {
        const auto detail_row = [](const char* label, const std::string& value) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextDisabled("%s", label);
            ImGui::TableSetColumnIndex(1);
            ImGui::TextWrapped("%s", value.c_str());
        };
        detail_row("TYPE", dkr::runtime::texture_packs::format_name(pack.format));
        detail_row("PRIORITY",
                   std::to_string(pack.priority) + (pack.priority == 1U ? " (highest)" : " (lower number wins)"));
        detail_row("INSTALLED SIZE", FormatManagedTexturePackSize(pack.managed_size_bytes));
        detail_row("TEXTURES", std::to_string(pack.image_count));
        detail_row("VISIBILITY", pack.hidden ? "Hidden" : "Visible");
        ImGui::EndTable();
    }

    if (ImGui::CollapsingHeader("Folder and pack details")) {
        ImGui::TextWrapped("%s", PathUtf8(pack.path).c_str());
        if (!pack.detail.empty())
            ImGui::TextWrapped("%s", pack.detail.c_str());
    }

    ImGui::Dummy({0.0F, 8.0F});
    const float available = std::max(ImGui::GetContentRegionAvail().x, 1.0F);
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    // The normal 540px modal has room for a two-column action grid. Only stack
    // on genuinely narrow viewports; this keeps every option visible within a
    // 1280x800 Steam Deck window without shrinking the labels.
    const bool compact = available < 440.0F;
    const float action_width = compact ? available : std::max((available - gap) * 0.5F, 1.0F);

    ImGui::BeginDisabled(pack.hidden || !pack.compatible);
    if (ImGui::Button(pack.enabled ? "DEACTIVATE PACK" : "ACTIVATE PACK", {action_width, 42.0F})) {
        if (RequestTexturePackToggle(pack))
            ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();
    if (!compact)
        ImGui::SameLine();
    if (ImGui::Button(pack.hidden ? "RESTORE TO LIBRARY" : "HIDE FROM LIBRARY", {action_width, 42.0F})) {
        dkr::runtime::texture_packs::set_hidden(pack.id, !pack.hidden, g_texture_pack_status);
    }

    std::error_code path_error;
    const std::filesystem::path managed_location =
        std::filesystem::is_directory(pack.path, path_error) ? pack.path : pack.path.parent_path();
    if (ImGui::Button("OPEN FOLDER", {action_width, 42.0F})) {
        if (dkr::runtime::support::open_directory(managed_location, g_texture_pack_status)) {
            g_texture_pack_status = "Texture-pack folder opened.";
        }
    }
    if (!compact)
        ImGui::SameLine();
    if (ImGui::Button("REFRESH PACK DETAILS", {action_width, 42.0F})) {
        dkr::runtime::texture_packs::request_refresh();
    }

    bool request_removal = false;
    ImGui::PushStyleColor(ImGuiCol_Button, {0.45F, 0.09F, 0.10F, 1.0F});
    if (ImGui::Button("REMOVE PACK...", {action_width, 42.0F})) {
        g_texture_pack_remove_id = pack.id;
        g_texture_pack_remove_name = pack.name;
        request_removal = true;
        ImGui::CloseCurrentPopup();
    }
    ImGui::PopStyleColor();
    if (!compact)
        ImGui::SameLine();
    if (ImGui::Button("CLOSE", {action_width, 42.0F})) {
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
    return request_removal;
}

#include "library_ui/installed_toolbar.inl"
#include "launcher/runtime_mod_library_ui.inl"
#include "library_ui/header_layout.inl"
void DrawToolIntro(std::string_view, float);
void DrawInstalledAnalogueSettings(const dkr::mods::code::LibraryItem&);
void LibraryCancelAnalogueCapture();
void DrawSessionAnalogueCard(float);
#include "launcher/runtime_code_mods_ui.inl"
bool StoreVehiclesBusy();
std::shared_ptr<const void> StoreVehiclesSnapshot();
void StoreRefreshVehicles();
dkr::store::Json StoreVehicleInventory();
void OpenModLibrary(int);
#include "mod_store/mod_store_ui.inl"
#include "library_ui/installed_covers.inl"
#include "vehicles/vehicle_ui.inl"
#include "mod_store/vehicle_store_ui.inl"
#include "mods/sdk2_tools_ui.inl"

// A Magic Code as a painted sign: its phrase on the header board, then what it
// does and where it applies (.im-magic-cell in the launcher study).
struct MagicCodeCard {
    const dkr::runtime::magic_codes::MagicCodeDefinition* definition = nullptr;
    bool enabled = false;
};

float MeasureMagicCodeCard(const MagicCodeCard& card, float width) {
    const PaddockType label = PaddockSign(20.0F, 1.25F);
    const PaddockType effect = PaddockReading(14.0F, false, 1.55F);
    const PaddockType where = PaddockReading(11.0F, false, 1.55F);
    const float label_height =
        std::max(PaddockTextHeight(label, card.definition->phrase, width - 28.0F - 34.0F), 24.0F);
    const float header = std::max(66.0F, 16.0F + label_height + 13.0F + 2.0F);
    const float body = 16.0F + PaddockTextHeight(effect, card.definition->effect, width - 32.0F) + 14.0F + 1.0F +
                       10.0F + PaddockTextHeight(where, card.definition->availability, width - 32.0F) + 12.0F;
    return std::ceil(2.0F + header + body + 2.0F);
}

void DrawMagicCodeCard(const MagicCodeCard& card, ImVec2 origin, float width, float height, bool diagnostics) {
    using namespace dkr::runtime::magic_codes;
    const MagicCodeDefinition& definition = *card.definition;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImGui::PushID(static_cast<int>(definition.internal_index));
    const float on = PaddockEase(PaddockTween(ImGui::GetID("magic-on"), card.enabled, 0.16F, 0.16F));
    const ImVec2 end{origin.x + width, origin.y + height};
    PaddockPanelStyle panel;
    panel.radii = {10.0F, 22.0F, 10.0F, 10.0F};
    panel.fill = PaddockRgb(0x0C3047);
    panel.drop = PaddockRgb(0x041822);
    panel.drop_offset = 5.0F;
    panel.ring = PaddockRgb(0x071E2D);
    panel.ring_width = 2.0F;
    panel.border_width = 2.0F;
    PaddockPanel(draw, origin, end, panel);

    const PaddockType label = PaddockSign(20.0F, 1.25F);
    const float label_width = width - 28.0F - 34.0F;
    const float label_height = std::max(PaddockTextHeight(label, definition.phrase, label_width), 24.0F);
    const float header = std::max(66.0F, 16.0F + label_height + 13.0F + 2.0F);
    const ImVec2 board_min{origin.x + 2.0F, origin.y + 2.0F};
    const ImVec2 board_max{end.x - 2.0F, origin.y + 2.0F + header};
    PaddockFill(draw, board_min, board_max, {8.0F, 20.0F, 0.0F, 0.0F},
                PaddockApply(PaddockMix(PaddockRgb(0x085B78), PaddockRgb(0x79601C), on)));
    draw->AddRectFilled({board_min.x, board_max.y - 2.0F}, board_max, PaddockCol(0x042338));
    const bool checker_on = card.enabled;
    PaddockChecker(draw, {board_min.x + 12.0F, board_min.y}, 8, 6.0F, checker_on ? 0x675016U : 0x074961U,
                   checker_on ? 0xFFE29AU : 0xA5DCE5U);

    // The whole board is the checkbox.
    const float content_top = board_min.y + 16.0F;
    const float content_height = header - 16.0F - 13.0F - 2.0F;
    const float check_height = std::max({42.0F, label_height, 24.0F});
    ImGui::SetCursorScreenPos({board_min.x + 12.0F, content_top + (content_height - check_height) * 0.5F});
    bool enabled = card.enabled;
    if (PaddockCheckbox("##magic", definition.phrase, &enabled, width - 28.0F, PaddockCheckKind::Magic, &label,
                        0xFFF3CB)) {
        std::string error;
        if (set_enabled(definition.internal_index, enabled, error)) {
            SaveSettings();
            g_magic_codes_status = enabled
                                       ? std::string(definition.phrase) + (magic_code_is_one_shot(definition)
                                                                               ? " queued until its native action runs."
                                                                               : " will be active on launch.")
                                       : std::string(definition.phrase) + " disabled.";
        } else {
            g_magic_codes_status = error;
        }
    }
    const bool focused = ImGui::IsItemFocused() && ImGui::GetIO().NavVisible;

    const float left = origin.x + 16.0F;
    const float inner = width - 32.0F;
    const PaddockType effect = PaddockReading(14.0F, false, 1.55F);
    const PaddockType where = PaddockReading(11.0F, false, 1.55F);
    PaddockTextStyle effect_style;
    effect_style.colour = PaddockCol(diagnostics ? 0xFFBBA6U : 0xDAE8EEU);
    PaddockTextAt(draw, effect, {left, board_max.y + 16.0F}, inner, definition.effect, effect_style);
    const float where_height = PaddockTextHeight(where, definition.availability, inner);
    const float where_top = end.y - 2.0F - 12.0F - where_height;
    PaddockDashes(draw, {left, where_top - 11.0F}, inner, PaddockCol(0x356078), 1.0F);
    PaddockTextStyle where_style;
    where_style.colour = PaddockCol(diagnostics ? 0xFFBBA6U : 0xADC8D6U);
    PaddockTextAt(draw, where, {left, where_top}, inner, definition.availability, where_style);

    const ImU32 border = PaddockMix(PaddockRgb(0x387E9A), PaddockRgb(0xFFC453), on);
    PaddockStroke(draw, origin, end, panel.radii, PaddockApply(border), 2.0F);
    if (focused) {
        draw->AddRect({origin.x - 4.0F, origin.y - 4.0F}, {end.x + 4.0F, end.y + 4.0F}, PaddockCol(0xFFE293), 14.0F, 0,
                      2.0F);
    }
    ImGui::PopID();
}

void DrawMagicCodeGrid(float width, bool diagnostics, int enter_index) {
    using namespace dkr::runtime::magic_codes;
    const auto mask = selected_mask();
    std::vector<MagicCodeCard> cards;
    for (const auto& definition : kMagicCodeDefinitions) {
        if (magic_code_is_diagnostic(definition) != diagnostics)
            continue;
        cards.push_back({&definition, magic_code_enabled(mask, definition.internal_index)});
    }
    if (cards.empty())
        return;
    constexpr float kGap = 12.0F;
    const int fit = width >= 650.F ? 2 : 1;
    const int columns = std::min(fit, static_cast<int>(cards.size()));
    const float card_width = std::floor((width - kGap * (columns - 1)) / columns);
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    float y = origin.y;
    for (std::size_t first = 0U; first < cards.size(); first += columns) {
        const std::size_t last = std::min(first + columns, cards.size());
        float height = 0.0F;
        for (std::size_t index = first; index < last; ++index) {
            height = std::max(height, MeasureMagicCodeCard(cards[index], card_width));
        }
        if (ImGui::IsRectVisible({origin.x, y}, {origin.x + width, y + height + 5.0F})) {
            for (std::size_t index = first; index < last; ++index) {
                PaddockEnter enter(enter_index + static_cast<int>(index));
                DrawMagicCodeCard(cards[index], {origin.x + (card_width + kGap) * (index - first), y}, card_width,
                                  height, diagnostics);
            }
        }
        y += height + kGap;
    }
    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy({width, y - kGap - origin.y + 5.0F});
}

void DrawMagicCodesSection(float width, bool lobby_active) {
    using namespace dkr::runtime::magic_codes;
    const auto mask = selected_mask();
    std::size_t selected = 0U;
    for (const auto& definition : kMagicCodeDefinitions) {
        if (magic_code_enabled(mask, definition.internal_index))
            ++selected;
    }
    {
        PaddockEnter enter(2);
        PaddockInlineNote(std::to_string(selected) + (selected == 1U ? " code selected" : " codes selected"),
                          "Conflicting codes are turned off automatically.", width);
        PaddockGap(18.0F);
    }
    {
        PaddockEnter enter(3);
        const bool was_open = g_mods_page.disclosures.contains("code-rules");
        bool open = was_open;
        PaddockDisclosure disclosure("##code-rules", "When codes apply", open, width);
        if (disclosure.Open()) {
            const PaddockType body = PaddockReading(13.0F, false, 1.55F);
            PaddockText(body, PaddockRgb(0xABC0CC), "Changes apply next game. Each code lists its supported modes.",
                        disclosure.Inner());
            PaddockGap(13.0F);
            PaddockText(body, PaddockRgb(0xABC0CC),
                        "One-time codes stay queued until used. Let the game save after receiving a Golden Balloon.",
                        disclosure.Inner());
        }
        disclosure.End();
        if (open != was_open) {
            if (open)
                g_mods_page.disclosures.insert("code-rules");
            else
                g_mods_page.disclosures.erase("code-rules");
        }
        PaddockGap(16.0F);
    }
    if (lobby_active) {
        PaddockText(PaddockReading(14.0F, false, 1.55F), PaddockRgb(0xFFF6DA),
                    "Leave the lobby to change Magic Codes. Pending offline actions stay queued.", width);
        PaddockGap(13.0F);
    }
    ImGui::BeginDisabled(lobby_active);
    PaddockGap(8.0F);
    {
        PaddockEnter enter(4);
        PaddockSeparatorText("RACE MODIFIERS", width);
    }
    PaddockGap(16.0F);
    DrawMagicCodeGrid(width, false, 5);
    PaddockGap(13.0F);
    {
        PaddockEnter enter(7);
        const bool was_open = g_mods_page.disclosures.contains("diagnostics");
        bool open = was_open;
        PaddockDisclosure disclosure("##diagnostics", "Advanced: diagnostic codes", open, width);
        if (disclosure.Open())
            DrawMagicCodeGrid(disclosure.Inner(), true, 7);
        disclosure.End();
        if (open != was_open) {
            if (open)
                g_mods_page.disclosures.insert("diagnostics");
            else
                g_mods_page.disclosures.erase("diagnostics");
        }
        PaddockGap(16.0F);
        PaddockGap(6.0F);
        if (PaddockButton("CLEAR ALL MAGIC CODES", PaddockButtonKind::Flat, width)) {
            std::string error;
            if (clear_all(error)) {
                SaveSettings();
                g_magic_codes_status = "Magic Codes cleared.";
            } else {
                g_magic_codes_status = error;
            }
        }
    }
    ImGui::EndDisabled();
    const auto pending_queue_error = queue_error();
    if (!pending_queue_error.empty()) {
        PaddockGap(13.0F);
        PaddockText(PaddockReading(13.0F, false, 1.55F), PaddockRgb(0xFFBBA6),
                    "Magic Code queue could not be saved: " + pending_queue_error +
                        ". A completed action may still be queued on the next launch.",
                    width);
    }
    PaddockFeedback(g_magic_codes_status, width);
}

// The player points the folder picker at the track's .dkrmap, at its own
// folder, or at the folder that holds both it and its <track>-hd.zip. This
// turns any of those into the thing install() takes: a .dkrmap directory or a
// .zip. Empty return means nothing usable was there.
std::filesystem::path ResolveTrackSource(const std::filesystem::path& chosen) {
    namespace fs = std::filesystem;
    std::error_code code;
    const std::string extension = dkr::runtime::texture_browser::lower_ascii(chosen.extension().string());
    if (extension == ".dkrmap" || extension == ".zip") {
        return chosen;
    }
    if (fs::is_regular_file(chosen / "manifest.json", code)) {
        return chosen; // a .dkrmap folder that is not named one
    }
    // A parent folder: take the single .dkrmap inside, else a lone track .zip.
    fs::path dkrmap;
    fs::path zip;
    int dkrmap_count = 0;
    for (const auto& item : fs::directory_iterator(chosen, code)) {
        if (item.is_directory(code) &&
            dkr::runtime::texture_browser::lower_ascii(item.path().extension().string()) == ".dkrmap") {
            dkrmap = item.path();
            ++dkrmap_count;
        } else if (zip.empty() && item.is_regular_file(code) &&
                   dkr::runtime::texture_browser::lower_ascii(item.path().extension().string()) == ".zip") {
            zip = item.path();
        }
    }
    if (dkrmap_count == 1) {
        return dkrmap;
    }
    if (dkrmap_count == 0 && !zip.empty()) {
        return zip;
    }
    return {};
}

// The second half of a track import, back on the UI thread: hand any HD pack to
// the texture-pack worker, report, and switch to Modern when it has to.
void FinishTrackImport(const dkr::runtime::custom_tracks::InstallOutcome& outcome) {
    namespace tracks_ns = dkr::runtime::custom_tracks;
    if (!outcome.hd_pack_archive.empty()) {
        const dkr::runtime::texture_packs::TrackPackOwner owner{outcome.track_id, outcome.hd_pack_digest};
        // The worker imports the pack (born enabled) and clears the temp.
        // Importing inline instead would convert the pack on the graphics
        // thread and stall it exactly as a picker does, so when a texture-pack
        // import is already running, skip; the player can import the folder
        // again once it is free.
        if (StartTexturePackImport(outcome.hd_pack_archive, &owner, outcome.temp_root)) {
            g_track_import_status =
                "Installed " + outcome.track_id + " and its HD textures. They load the next time the game starts.";
        } else {
            tracks_ns::discard_install_temp(outcome.temp_root);
            g_track_import_status = "Installed " + outcome.track_id +
                                    ". Another texture-pack "
                                    "import is already running - import this folder again in a "
                                    "moment to pick up its HD textures.";
        }
    } else {
        tracks_ns::discard_install_temp(outcome.temp_root);
        g_track_import_status = outcome.hd_pack_mismatch
                                    ? "Installed " + outcome.track_id +
                                          ". Its -hd.zip is from a different export and was left out - "
                                          "re-export the pair together."
                                    : "Installed " + outcome.track_id + ".";
    }

    EnsureModernForTracks();
    g_mods_page.section = kModsSectionLibrary;
    g_mods_page.category = 0;
    g_mods_page.entered_at = PaddockClock();
    ResetLibraryFilters(g_mod_browsers[0]);
}

// A discarded completion (launcher closes during import) still owns the
// extraction directory until the UI hands it to the texture importer.
std::function<void()> TrackImportCompletion(dkr::runtime::custom_tracks::InstallOutcome outcome) {
    struct Pending {
        dkr::runtime::custom_tracks::InstallOutcome outcome;
        bool consumed = false;
        ~Pending() {
            if (!consumed)
                dkr::runtime::custom_tracks::discard_install_temp(outcome.temp_root);
        }
    };
    auto pending = std::make_shared<Pending>();
    pending->outcome = std::move(outcome);
    return [pending] {
        if (!std::exchange(pending->consumed, true))
            FinishTrackImport(pending->outcome);
    };
}

// A track is a folder or a zip, so this is a folder picker rather than a file
// picker. The picker and the copy run on the dialog-job thread - see
// StartDialogJob for why they must never run on the graphics thread - and
// FinishTrackImport completes the import back on the UI thread.
void ImportTrackWithDialog() {
    const bool started = StartDialogJob([]() -> std::function<void()> {
        namespace tracks_ns = dkr::runtime::custom_tracks;
        std::filesystem::path chosen;
        std::string error;
        if (!PickFolder(chosen, error)) {
            return [error] { g_track_import_status = error; };
        }
        const std::filesystem::path source = ResolveTrackSource(chosen);
        if (source.empty()) {
            return [] {
                g_track_import_status = "Pick the track's .dkrmap, its folder, or the folder that "
                                        "holds both it and its -hd.zip.";
            };
        }
        tracks_ns::InstallOutcome outcome;
        if (!tracks_ns::install(source, error, &outcome)) {
            return [error] { g_track_import_status = error; };
        }
        return TrackImportCompletion(std::move(outcome));
    });
    g_track_import_status = started ? "Choose the track in the folder picker..." : "A picker is already open.";
}

void ChooseWorkingFolderWithDialog() {
    const bool started = StartDialogJob([]() -> std::function<void()> {
        std::filesystem::path chosen;
        std::string error;
        if (!PickFolder(chosen, error)) {
            return [error] { g_track_import_status = error; };
        }
        // The folder holds .dkrmap directories; it is not one itself. Accept
        // either, so picking the track folder by mistake still works.
        dkr::runtime::custom_tracks::set_working_directory(chosen.extension() == ".dkrmap" ? chosen.parent_path()
                                                                                           : chosen);
        const std::size_t found = dkr::runtime::custom_tracks::tracks().size();
        return [found] {
            g_track_import_status =
                found == 0 ? "No .dkrmap folders found there yet." : std::to_string(found) + " track(s) loaded.";
        };
    });
    g_track_import_status = started ? "Choose the folder in the folder picker..." : "A picker is already open.";
}

// A track shipped as a ZIP takes the same install path as a folder; only the
// picker differs. Like every picker it runs on the dialog-job thread.
void ImportTrackZipWithDialog() {
    const bool started = StartDialogJob([]() -> std::function<void()> {
        namespace tracks_ns = dkr::runtime::custom_tracks;
        if (NFD_Init() != NFD_OKAY) {
            return [] { g_track_import_status = "The system file picker could not be initialized."; };
        }
        nfdu8char_t* result = nullptr;
        const nfdfilteritem_t filters[] = {{"DKR-R track", "zip"}};
        const nfdresult_t dialog = NFD_OpenDialogU8(&result, filters, 1, nullptr);
        std::filesystem::path source;
        std::string error;
        if (dialog == NFD_OKAY) {
            source = std::filesystem::u8path(result);
            NFD_FreePathU8(result);
        } else if (dialog == NFD_ERROR) {
            error = NFD_GetError();
        }
        NFD_Quit();
        if (source.empty()) {
            return [error] { g_track_import_status = error; };
        }
        tracks_ns::InstallOutcome outcome;
        if (!tracks_ns::install(source, error, &outcome)) {
            return [error] { g_track_import_status = error; };
        }
        return TrackImportCompletion(std::move(outcome));
    });
    g_track_import_status = started ? "Choose the track ZIP in the file picker..." : "A picker is already open.";
}

// A working-folder track's <track>-hd.zip goes to the texture-pack importer,
// filed against the track like an imported copy's pack.
void InstallWorkingHdPack(const dkr::runtime::custom_tracks::Track& track,
                          const dkr::runtime::custom_tracks::HdPack& hd) {
    const dkr::runtime::texture_packs::TrackPackOwner owner{track.id, hd.digest};
    if (StartTexturePackImport(hd.sibling_archive, &owner)) {
        g_track_import_status =
            "Installing HD textures for " + track.name + ". The track stays in your working folder.";
        EnsureModernForTracks();
    } else {
        g_track_import_status = "Another texture-pack import is already running. Try again in a moment.";
    }
}

std::string PathLeaf(const std::filesystem::path& path) {
    return PathUtf8(path.filename());
}

bool IsWorkingFolderTrack(const dkr::runtime::custom_tracks::Track& track, const std::filesystem::path& working) {
    if (working.empty())
        return false;
    std::error_code error;
    return std::filesystem::equivalent(track.source.parent_path(), working, error) ||
           track.source.parent_path() == working;
}

std::vector<DkrLibraryTrack> BuildDkrLibrary(const std::vector<dkr::runtime::custom_tracks::Track>& tracks) {
    namespace tracks_ns = dkr::runtime::custom_tracks;
    namespace packs_ns = dkr::runtime::texture_packs;
    std::vector<DkrLibraryTrack> library;
    library.reserve(tracks.size());
    for (const tracks_ns::Track& track : tracks) {
        DkrLibraryTrack entry;
        entry.id = track.id;
        entry.name = track.name.empty() ? track.id : track.name;
        entry.author = track.author;
        entry.source = PathLeaf(track.source);
        entry.installed = tracks_ns::is_installed(track);
        for (const auto& payload : track.entries)
            entry.bytes += payload.bytes.size();
        entry.enabled = track.enabled;
        entry.kept_online = track.kept_online;
        if (!track.hd_pack_file.empty()) {
            const packs_ns::TrackPackState pack = packs_ns::track_pack_state(track.id, track.hd_pack_digest);
            entry.hd_textures = pack.installed && pack.enabled;
            if (pack.installed)
                entry.hd_pack_id = pack.pack_id;
        }
        library.push_back(std::move(entry));
    }
    return library;
}

// A plain paddock card that grows with what is drawn inside it.
template <typename Content> void DrawTaskCard(float width, bool testing, Content&& content) {
    PaddockBox box(width, {20.0F, 20.0F});
    content(box.Inner());
    box.End([testing](ImDrawList* draw, ImVec2 a, ImVec2 b) {
        PaddockPanelStyle panel;
        panel.radii = PaddockRound(14.0F);
        panel.fill = PaddockRgb(0x122A37);
        panel.ring = testing ? PaddockRgb(0x54C9AD, 128U) : PaddockRgb(0xFFFFFF, 18U);
        panel.ring_width = 1.0F;
        PaddockPanel(draw, a, b, panel);
    });
}

void DrawTaskHeading(std::string_view text, float width) {
    PaddockHeading(text, 23.0F, 0xFFF0C2, width);
    PaddockGap(8.0F);
}

void DrawTaskParagraph(std::string_view text, float width) {
    PaddockText(PaddockReading(13.0F, false, 1.6F), PaddockRgb(0xABC0CC), text, width);
    PaddockGap(13.0F);
}

void DrawToolIntro(std::string_view text, float width) {
    PaddockText(PaddockReading(14.0F, false, 1.55F), PaddockRgb(0xABC0CC), text, width);
    PaddockGap(24.0F);
}

// A heading with a link on the right (.mods-library-heading).
bool DrawHeadingWithLink(std::string_view heading, const char* link, bool link_disabled, float width) {
    const PaddockType type = PaddockSign(23.0F, 1.25F);
    const float link_width = PaddockButtonWidth(link, PaddockButtonKind::Link);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float height = std::max(type.line, 42.0F);
    PaddockTextStyle style;
    style.colour = PaddockCol(0xFFF0C2);
    style.shadow = PaddockCol(0x031623);
    PaddockTextAt(ImGui::GetWindowDrawList(), type, {at.x, at.y + (height - type.line) * 0.5F},
                  width - link_width - 12.0F, heading, style);
    ImGui::SetCursorScreenPos({at.x + width - link_width, at.y + (height - 42.0F) * 0.5F});
    ImGui::BeginDisabled(link_disabled);
    const bool pressed = PaddockButton(link, PaddockButtonKind::Link);
    ImGui::EndDisabled();
    ImGui::SetCursorScreenPos(at);
    ImGui::Dummy({width, height});
    return pressed;
}

void DrawTrackLabTrack(const dkr::runtime::custom_tracks::Track& track, float width, const std::string& armed,
                       bool locked, bool in_game) {
    namespace tracks_ns = dkr::runtime::custom_tracks;
    namespace packs_ns = dkr::runtime::texture_packs;
    const bool is_armed = !armed.empty() && armed == track.id;
    const std::int32_t level = tracks_ns::resolved_level_id(track.id);
    const tracks_ns::HdPack hd = tracks_ns::hd_pack(track.id);
    const bool declares_pack = !hd.file.empty();
    const packs_ns::TrackPackState pack_state =
        declares_pack ? packs_ns::track_pack_state(track.id, hd.digest) : packs_ns::TrackPackState{};
    const bool pack_ready = pack_state.installed && pack_state.enabled;
    const bool published = tracks_ns::track_textures_published(track.id);
    const bool needs_relaunch = pack_ready && !published;

    ImGui::PushID(track.id.c_str());
    DrawTaskCard(width, is_armed, [&](float inner) {
        const char* action = is_armed ? "STOP TESTING" : declares_pack && pack_ready ? "PLAY IN HD" : "RACE THIS";
        const PaddockButtonKind kind = is_armed ? PaddockButtonKind::Stop : PaddockButtonKind::Flat;
        const float action_width = PaddockButtonWidth(action, kind);
        const float info_width = std::max(inner - action_width - 20.0F, 1.0F);

        // The name, who made it and what artwork it brings.
        const ImVec2 row = ImGui::GetCursorScreenPos();
        ImGui::BeginGroup();
        PaddockHeading(track.name, 23.0F, 0xFFF0C2, info_width);
        PaddockGap(5.0F);
        const PaddockType muted = PaddockReading(14.0F, false, 1.55F);
        const std::string author = track.author.empty() ? "unknown author" : track.author;
        PaddockText(muted, PaddockRgb(0xABC0CC),
                    level >= 0 ? author + "  -  level " + std::to_string(level)
                               : author + "  -  level assigned at launch",
                    info_width);
        const tracks_ns::ArtworkSummary art = tracks_ns::artwork(track.id);
        if (art.textures > 0U || art.minimap) {
            std::string line;
            if (art.textures > 0U) {
                line = std::to_string(art.textures) + (art.textures == 1U ? " texture" : " textures");
                if (art.translucent > 0U)
                    line += ", " + std::to_string(art.translucent) + " see-through";
                if (art.animated > 0U)
                    line += ", " + std::to_string(art.animated) + " animated";
            }
            if (art.minimap)
                line += line.empty() ? "own minimap" : ", own minimap";
            PaddockGap(5.0F);
            PaddockText(muted, PaddockRgb(0xABC0CC), line, info_width);
        }
        ImGui::EndGroup();
        const float info_height = ImGui::GetItemRectSize().y;
        ImGui::SetCursorScreenPos({row.x + inner - action_width, row.y + std::max((info_height - 42.0F) * 0.5F, 0.0F)});
        ImGui::BeginDisabled(locked || (!track.enabled && !is_armed));
        if (PaddockButton(action, kind)) {
            if (is_armed) {
                tracks_ns::arm_track_override(std::string{});
            } else {
                tracks_ns::arm_track_override(track.id);
                EnsureModernForTracks();
                // From the launcher there is no process to relaunch, so skipping
                // the menus on the coming boot is how the track's textures load.
                if (needs_relaunch && !in_game)
                    tracks_ns::set_auto_boot(true);
            }
        }
        ImGui::EndDisabled();
        ImGui::SetCursorScreenPos(row);
        ImGui::Dummy({inner, std::max(info_height, 42.0F)});

        if (!track.enabled) {
            PaddockGap(10.0F);
            PaddockText(PaddockReading(13.0F, false, 1.5F), PaddockRgb(0xABC0CC),
                        "Turn this track on in My mods before testing.", inner);
        }

        // One status line for the track's HD pack.
        if (declares_pack) {
            const char* hd_line = "HD textures: pack not installed";
            unsigned colour = 0xABC0CC;
            if (pack_ready && published) {
                hd_line = "HD textures: ready";
                colour = 0x1AC2A3;
            } else if (pack_ready) {
                hd_line = "HD textures: restart to load";
                colour = 0xFFAB14;
            } else if (hd.sibling_mismatch || (pack_state.installed && !pack_state.digest_matches)) {
                hd_line = "HD textures: pack does not match this export";
                colour = 0xFFAB14;
            } else if (pack_state.installed) {
                hd_line = "HD textures: pack disabled";
            }
            PaddockGap(10.0F);
            const ImVec2 line = ImGui::GetCursorScreenPos();
            ImDrawList* draw = ImGui::GetWindowDrawList();
            draw->AddRectFilled(line, {line.x + inner, line.y + 1.0F}, PaddockCol(0xFFFFFF, 18U));
            const bool can_install =
                !hd.sibling_archive.empty() && (!pack_state.installed || !pack_state.digest_matches);
            const char* install = pack_state.installed ? "Update HD textures" : "Install HD textures";
            float buttons = 0.0F;
            if (pack_state.installed)
                buttons += PaddockButtonWidth("Manage", PaddockButtonKind::Flat) + 12.0F;
            if (can_install)
                buttons += PaddockButtonWidth(install, PaddockButtonKind::Flat) + 12.0F;
            const PaddockType status_type = PaddockReading(12.0F, false, 1.5F);
            const float top = line.y + 11.0F;
            const float row_height = buttons > 0.0F ? 42.0F : status_type.line;
            PaddockTextStyle style;
            style.colour = PaddockCol(colour);
            PaddockTextAt(draw, status_type, {line.x, top + (row_height - status_type.line) * 0.5F}, inner - buttons,
                          hd_line, style);
            float x = line.x + inner;
            ImGui::BeginDisabled(locked);
            if (can_install) {
                x -= PaddockButtonWidth(install, PaddockButtonKind::Flat);
                ImGui::SetCursorScreenPos({x, top});
                if (PaddockButton(install, PaddockButtonKind::Flat)) {
                    InstallWorkingHdPack(track, hd);
                }
                x -= 12.0F;
            }
            ImGui::EndDisabled();
            if (pack_state.installed) {
                x -= PaddockButtonWidth("Manage", PaddockButtonKind::Flat);
                ImGui::SetCursorScreenPos({x, top});
                if (PaddockButton("Manage", PaddockButtonKind::Flat)) {
                    g_texture_pack_manage_id = pack_state.pack_id;
                    g_texture_pack_manage_request = true;
                }
            }
            ImGui::SetCursorScreenPos(line);
            ImGui::Dummy({inner, 11.0F + row_height});
        }

        // The 3D texture table is published once at boot, so a track added
        // since needs a relaunch. In game that is one click.
        if (needs_relaunch && in_game && track.enabled) {
            PaddockGap(12.0F);
            if (PaddockButton("RESTART & PLAY IN HD", PaddockButtonKind::Primary, inner)) {
                tracks_ns::arm_track_override(track.id);
                EnsureModernForTracks();
                tracks_ns::set_auto_boot(true);
                SaveSettings();
                g_lifecycle_request.store(dkr::runtime::ui::LifecycleRequest::Restart, std::memory_order_release);
                g_overlay_visible.store(false, std::memory_order_release);
            }
        }
    });
    ImGui::PopID();
}

enum class LabEntry { None, Track, Code };
bool g_cmc_lab_open = false;
LabEntry g_lab_focus = LabEntry::None;

void ReturnToLab(LabEntry entry) {
    g_mods_page.section = kModsSectionTrackLab;
    g_mods_page.last_frame = ImGui::GetFrameCount();
    g_lab_focus = entry;
}

bool DrawLabCard(float width, const char* name, const char* description, const char* action, LabEntry entry,
                 bool locked) {
    bool pressed = false;
    DrawTaskCard(width, false, [&](float inner) {
        DrawTaskHeading(name, inner);
        DrawTaskParagraph(description, inner);
        ImGui::BeginDisabled(locked);
        if (entry != LabEntry::None && g_lab_focus == entry && !locked) {
            ImGui::SetKeyboardFocusHere();
            g_lab_focus = LabEntry::None;
        }
        pressed = PaddockButton(action, locked ? PaddockButtonKind::Plain : PaddockButtonKind::Confirm, inner);
        ImGui::EndDisabled();
    });
    return pressed && !locked;
}

// Track Lab: author tools for .dkrmap tracks read in place from a working
// folder. Arming a track sends every race the player starts to it.
void DrawTrackLabSection(float width, bool locked, const std::vector<dkr::runtime::custom_tracks::Track>& tracks,
                         bool launcher) {
    namespace tracks_ns = dkr::runtime::custom_tracks;
    const std::filesystem::path working = tracks_ns::working_directory();
    const std::string armed = tracks_ns::armed_track_id();
    const bool in_game = g_overlay_visible.load(std::memory_order_acquire);
    const bool picking = DialogJobRunning();
    const bool lab_locked = locked || picking;
    if (launcher && !in_game) {
        auto& service = dkr::store::service();
        service.refresh_track_lab_access();
        const bool row = width >= 780.F;
        const float card = row ? std::floor((width - 2 * kModsCardGap) / 3.F) : width;
        const auto next = [row] {
            if (row)
                ImGui::SameLine(0.F, kModsCardGap);
            else
                PaddockGap(kModsCardGap);
        };
        const bool open = DrawLabCard(card, "Track Lab", "Build and test race tracks.", "Open Track Lab",
                                      LabEntry::Track, lab_locked);
        next();
        if (DrawLabCard(card, "CMC Lab", "Create custom Magic Codes.", "Open CMC Lab", LabEntry::Code,
                        lab_locked || g_code_library.view()->busy))
            g_cmc_lab_open = true;
        next();
        DrawLabCard(card, "Character Lab", "Details to be confirmed.", "TBC", LabEntry::None, true);

        PaddockGap(kModsCardGap);
        DrawTaskCard(width, false, [&](float inner) {
            DrawTaskHeading("Track projects", inner);
            DrawTaskParagraph("Create and test tracks offline. Sign in with Discord to send a private mod request.",
                              inner);
            ImGui::BeginDisabled(lab_locked);
            const bool local_available = dkr::store::track_lab_access(*service.view());
            const bool side = local_available && inner >= 420.F;
            const float action = side ? (inner - 10.F) * .5F : inner;
            const bool tour = PaddockButton("Guided first lap", PaddockButtonKind::Plain, action);
            if (side)
                ImGui::SameLine(0.F, 10.F);
            const bool local =
                local_available && PaddockButton("Open local projects", PaddockButtonKind::Plain, action);
            const bool bundled =
                PaddockButton("Review and race a track ZIP with Magic Codes", PaddockButtonKind::Plain, inner);
            ImGui::EndDisabled();
            if ((open || tour || local || bundled) && !lab_locked) {
                const auto fresh = service.view();
                if (!local && dkr::store::track_lab_access(*fresh))
                    dkr::track_lab::enter(g_config_directory, fresh->lab.account, fresh->lab.session, tour);
                else
                    dkr::track_lab::enter(g_config_directory, "@local", 0, tour);
                if (bundled)
                    dkr::track_lab::browse_included_course();
            }
        });
    } else {
        DrawTaskParagraph("Return to the launcher to open Track Lab or CMC Lab.", width);
    }
    std::vector<const tracks_ns::Track*> watched;
    for (const auto& track : tracks) {
        if (IsWorkingFolderTrack(track, working))
            watched.push_back(&track);
    }
    const bool auto_boot = tracks_ns::auto_boot_enabled();

    {
        PaddockEnter enter(2);
        // Track Lab draws in Accurate too - the list and arming. Every arm path
        // goes through Modern first, so Accurate never loads a custom track.
        if (!dkr::runtime::enhancements::modern_presentation_enabled()) {
            PaddockGap(14.0F);
            PaddockAlert("Track previews use Modern graphics.", width);
            PaddockGap(14.0F);
        }
        PaddockFeedback(g_track_lab_modern_notice, width);
    }
    {
        PaddockEnter enter(3);
        PaddockGap(20.0F);
        DrawTaskCard(width, false, [&](float inner) {
            DrawTaskHeading("Work on a track", inner);
            DrawTaskParagraph(
                "Choose a working folder for your tracks. Re-export in place, then Rescan to load changes.", inner);
            DrawTaskParagraph("Track files stay in this folder. HD texture packs are installed separately.", inner);
            if (!working.empty())
                PaddockFeedback("Watching: " + PathUtf8(working), inner);
            ImGui::BeginDisabled(lab_locked);
            if (PaddockButton(working.empty() ? "Choose working folder" : "Change folder",
                              PaddockButtonKind::Settings)) {
                ChooseWorkingFolderWithDialog();
            }
            if (!working.empty()) {
                ImGui::SameLine(0.0F, 10.0F);
                if (PaddockButton("Stop watching", PaddockButtonKind::Settings)) {
                    tracks_ns::set_working_directory({});
                    tracks_ns::arm_track_override(std::string{});
                    tracks_ns::set_auto_boot(false);
                }
            }
            ImGui::EndDisabled();
        });
        PaddockGap(26.0F);
    }
    {
        PaddockEnter enter(4);
        DrawFriendlyStatus(g_track_import_status, width, dkr::runtime::copy::Area::Mods);
        const std::string heading = "Test tracks (" + std::to_string(watched.size()) + ")";
        if (DrawHeadingWithLink(heading, "Rescan tracks", lab_locked || working.empty(), width)) {
            tracks_ns::reload();
            const std::size_t found = tracks_ns::tracks().size();
            g_track_import_status = std::to_string(found) + " track(s) after rescan.";
        }
        PaddockGap(20.0F);
    }
    {
        PaddockEnter enter(5);
        if (watched.empty()) {
            PaddockBox box(width, {24.0F, 48.0F});
            const PaddockType heading = PaddockSign(23.0F, 1.25F);
            const ImVec2 at = ImGui::GetCursorScreenPos();
            PaddockTextStyle heading_style;
            heading_style.colour = PaddockCol(0xFFF0C2);
            heading_style.shadow = PaddockCol(0x031623);
            heading_style.centre = true;
            float y = PaddockTextAt(ImGui::GetWindowDrawList(), heading, at, box.Inner(), "No test tracks yet",
                                    heading_style, true) +
                      13.0F;
            PaddockTextStyle body_style;
            body_style.colour = PaddockCol(0xABC0CC);
            body_style.centre = true;
            y += PaddockTextAt(ImGui::GetWindowDrawList(), PaddockReading(14.0F, false, 1.55F), {at.x, at.y + y},
                               box.Inner(), "Choose the folder containing your .dkrmap tracks to start testing.",
                               body_style) +
                 13.0F;
            ImGui::Dummy({box.Inner(), y});
            box.End([](ImDrawList* draw, ImVec2 a, ImVec2 b) {
                PaddockPanelStyle panel;
                panel.radii = PaddockRound(14.0F);
                panel.fill = PaddockRgb(0xFFFFFF, 4U);
                panel.ring = PaddockRgb(0xFFFFFF, 13U);
                panel.ring_width = 1.0F;
                PaddockPanel(draw, a, b, panel);
            });
        } else {
            DrawToolIntro(
                "Select a track to preview. Stop testing or choose a course in Track Select to return to normal play.",
                width);
            for (std::size_t index = 0U; index < watched.size(); ++index) {
                if (index != 0U)
                    PaddockGap(12.0F);
                DrawTrackLabTrack(*watched[index], width, armed, lab_locked, in_game);
            }
        }
    }
    // Shown whenever it could matter, so a setting left over from a removed
    // track can always be turned off.
    if (!watched.empty() || auto_boot || !armed.empty()) {
        PaddockEnter enter(6);
        PaddockGap(22.0F);
        PaddockBox box(width, {18.0F, 18.0F});
        bool boot = auto_boot;
        ImGui::BeginDisabled(lab_locked);
        if (PaddockCheckbox("##auto-boot", "Skip the menus on every launch", &boot, box.Inner())) {
            tracks_ns::set_auto_boot(boot);
        }
        ImGui::EndDisabled();
        PaddockGap(6.0F);
        PaddockText(PaddockReading(13.0F, false, 1.55F), PaddockRgb(0xABC0CC),
                    "Start directly in this track as Diddy. Quit the race to reach the menus; L+Z reloads the track.",
                    box.Inner());
        if (!armed.empty()) {
            const auto found = std::find_if(tracks.begin(), tracks.end(),
                                            [&armed](const tracks_ns::Track& track) { return track.id == armed; });
            PaddockFeedback("Selected for testing: " + (found != tracks.end() ? found->name : armed), box.Inner());
        }
        box.End([](ImDrawList* draw, ImVec2 a, ImVec2 b) {
            PaddockFill(draw, a, b, PaddockRound(12.0F), PaddockCol(0xFFFFFF, 4U));
        });
    }
}

// One shared single-pack modal, reachable from a texture browser card's
// MANAGE button and from a Track Lab "Manage" line. Both pages render it, and
// it is only touched when it might be open.
void DrawSharedTexturePackModal() {
    if (dkr::store::installations().view()->busy)
        return;
    DrawTextureGraphicsPrompt();
    if (!g_texture_pack_manage_request && !ImGui::IsPopupOpen("Manage texture pack") &&
        !ImGui::IsPopupOpen("Remove texture pack?")) {
        return;
    }
    if (g_texture_pack_manage_request) {
        ImGui::OpenPopup("Manage texture pack");
        g_texture_pack_manage_request = false;
    }
    const bool request_remove_modal = DrawTexturePackManagementModal(dkr::runtime::texture_packs::snapshot(true));
    if (request_remove_modal)
        ImGui::OpenPopup("Remove texture pack?");
    DrawTexturePackRemovalModal();
}

// A disclosure whose open state lives with the page.
template <typename Content>
void DrawPageDisclosure(const std::string& key, const std::string& label, float width, Content&& content) {
    const bool was_open = g_mods_page.disclosures.contains(key);
    bool open = was_open;
    PaddockDisclosure disclosure(("##" + key).c_str(), label.c_str(), open, width);
    if (disclosure.Open())
        content(disclosure.Inner());
    disclosure.End();
    if (open != was_open) {
        if (open)
            g_mods_page.disclosures.insert(key);
        else
            g_mods_page.disclosures.erase(key);
    }
}

void DrawModHelpSection(float width, const dkr::mods::ModLibraryView& mods, bool locked) {
    using dkr::mods::TrackCatalog;
    const PaddockType note = PaddockReading(13.0F, false, 1.6F);
    const bool library_locked = locked || mods.busy;
    {
        PaddockEnter enter(2);
        PaddockGap(20.0F);
        const bool two_columns = width >= 640.0F;
        const float card_width = two_columns ? std::floor((width - 16.0F) * 0.5F) : width;
        const float text_width = card_width - 40.0F;
        const PaddockType heading = PaddockSign(23.0F, 1.25F);
        constexpr std::array<std::string_view, 3> steps{{
            "Import a patch or native track.",
            "Choose the required ROM in Play to prepare legacy patches.",
            "Turn tracks on in My mods to add them to Track Select.",
        }};
        constexpr std::array<std::string_view, 2> safety{{
            "Normal mods share your personal save. Development tools stay separate.",
            "Hiding disables a mod. Removing it keeps saves and original source files.",
        }};
        const auto list_height = [&] {
            float height = 0.0F;
            for (std::size_t index = 0U; index < steps.size(); ++index) {
                if (index != 0U)
                    height += 10.0F;
                height += PaddockTextHeight(note, steps[index], text_width - 18.0F);
            }
            return height;
        };
        const float heading_a = PaddockTextHeight(heading, "From import to race", text_width, true);
        const float heading_b = PaddockTextHeight(heading, "Your progress stays safe", text_width, true);
        const float card_a = 40.0F + heading_a + 8.0F + list_height();
        const float card_b = 40.0F + heading_b + 8.0F + PaddockTextHeight(note, safety[0], text_width) + 13.0F +
                             PaddockTextHeight(note, safety[1], text_width);
        const float shared = two_columns ? std::max(card_a, card_b) : 0.0F;
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        const auto card = [&](ImVec2 at, float min_height, const auto& content) {
            ImGui::SetCursorScreenPos(at);
            PaddockBox box(card_width, {20.0F, 20.0F}, min_height);
            content(box.Inner());
            return box.End([](ImDrawList* draw, ImVec2 a, ImVec2 b) {
                PaddockPanelStyle panel;
                panel.radii = PaddockRound(14.0F);
                panel.fill = PaddockRgb(0x122A37);
                panel.ring = PaddockRgb(0xFFFFFF, 18U);
                panel.ring_width = 1.0F;
                PaddockPanel(draw, a, b, panel);
            });
        };
        const float first = card(origin, shared, [&](float inner) {
            DrawTaskHeading("From import to race", inner);
            for (std::size_t index = 0U; index < steps.size(); ++index) {
                if (index != 0U)
                    PaddockGap(10.0F);
                const ImVec2 at = ImGui::GetCursorScreenPos();
                const std::string number = std::to_string(index + 1U) + ". ";
                const float number_width = PaddockMeasure(note, number);
                PaddockDrawRun(ImGui::GetWindowDrawList(), note, {at.x + 18.0F - number_width, at.y},
                               PaddockCol(0xABC0CC), number.data(), number.data() + number.size());
                ImGui::SetCursorScreenPos({at.x + 18.0F, at.y});
                PaddockText(note, PaddockRgb(0xABC0CC), steps[index], inner - 18.0F);
                ImGui::SetCursorScreenPos({at.x, ImGui::GetCursorScreenPos().y});
                ImGui::Dummy({0.0F, 0.0F});
            }
        });
        const ImVec2 second_at =
            two_columns ? ImVec2{origin.x + card_width + 16.0F, origin.y} : ImVec2{origin.x, origin.y + first + 16.0F};
        const float second = card(second_at, shared, [&](float inner) {
            DrawTaskHeading("Your progress stays safe", inner);
            DrawTaskParagraph(safety[0], inner);
            PaddockText(note, PaddockRgb(0xABC0CC), safety[1], inner);
        });
        const float total = two_columns ? std::max(first, second) : first + 16.0F + second;
        ImGui::SetCursorScreenPos(origin);
        ImGui::Dummy({width, total});
        PaddockGap(26.0F);
    }
    {
        PaddockEnter enter(4);
        ImGui::BeginDisabled(library_locked);
        const ImVec2 at = ImGui::GetCursorScreenPos();
        float x = at.x;
        float y = at.y;
        constexpr std::array<const char*, 4> actions{
            {"Refresh library", "Turn off legacy tracks", "Turn off all characters", "Prepare all imports again"}};
        for (std::size_t index = 0U; index < actions.size(); ++index) {
            const float button = PaddockButtonWidth(actions[index], PaddockButtonKind::Settings);
            if (x > at.x && x + button > at.x + width) {
                x = at.x;
                y += 52.0F;
            }
            ImGui::SetCursorScreenPos({x, y});
            const bool no_sources = (!mods.imports || mods.imports->items.empty()) &&
                                    (!mods.tracks || mods.tracks->tracks.empty()) &&
                                    (!mods.characters || mods.characters->tracks.empty());
            ImGui::BeginDisabled(index == 3U && (g_mod_browser_revision == 0U || no_sources));
            if (PaddockButton(actions[index], PaddockButtonKind::Settings)) {
                if (index == 0U) {
                    g_legacy_imports.refresh();
                } else if (index == 3U) {
                    if (!g_legacy_imports.prepare_all_reviews(ModReviewRoms()))
                        g_legacy_import_status =
                            "No saved imports available. Choose the required ROM and import the original patch again.";
                } else {
                    g_legacy_imports.disable_all(index == 1U ? TrackCatalog::Kind::Track
                                                             : TrackCatalog::Kind::Character);
                }
            }
            ImGui::EndDisabled();
            x += button + 10.0F;
        }
        ImGui::EndDisabled();
        ImGui::SetCursorScreenPos(at);
        ImGui::Dummy({width, y + 42.0F - at.y});
        PaddockGap(14.0F);
        PaddockText(
            PaddockReading(13.0F, false, 1.55F), PaddockRgb(0xABC0CC),
            "Rebuild mods from their saved imports. Existing selections and saves are kept. New versions start disabled.",
            width);
        PaddockGap(10.0F);
        if (!mods.result.empty()) {
            if (!mods.succeeded)
                DrawIssue(mods.result, dkr::runtime::copy::Area::Mods);
            else
                DrawTechnicalDetails(mods.result, "Import results");
        }
    }
    {
        PaddockEnter enter(5);
        PaddockGap(16.0F);
        PaddockHeading("Legacy import history", 23.0F, 0xFFF0C2, width);
        PaddockGap(8.0F);
        DrawToolIntro("Prepare again for your current ROM or to restore removed mods. Hidden mods stay hidden.", width);
    }
    PaddockEnter enter(6);
    if (mods.imports == nullptr || mods.imports->items.empty()) {
        PaddockText(PaddockReading(14.0F, false, 1.55F), PaddockRgb(0xFFF6DA),
                    "No imports yet. Start with Import mods.", width);
        return;
    }
    // Group every item under its review, in first-seen order.
    std::vector<std::string> order;
    std::map<std::string, std::vector<const dkr::mods::ImportReviewItem*>> groups;
    for (const auto& item : mods.imports->items) {
        auto [found, added] = groups.try_emplace(item.review);
        if (added)
            order.push_back(item.review);
        found->second.push_back(&item);
    }
    for (std::size_t group = 0U; group < order.size(); ++group) {
        const auto& items = groups[order[group]];
        std::string title;
        for (const auto* item : items) {
            if (!title.empty())
                title += ", ";
            title += item->name;
        }
        ImGui::PushID(static_cast<int>(group));
        DrawPageDisclosure("import-" + order[group], title, width, [&](float inner) {
            for (const auto* item : items) {
                PaddockGap(12.0F);
                PaddockText(PaddockReading(14.0F, true, 1.55F), PaddockRgb(0xFFF6DA), item->name + " / " + item->kind,
                            inner);
                for (std::string warning : item->warnings) {
                    for (std::size_t at = warning.find("Game Pak"); at != std::string::npos;
                         at = warning.find("Game Pak", at)) {
                        warning.replace(at, 8U, "ROM");
                    }
                    PaddockGap(4.0F);
                    if (dkr::runtime::copy::looks_like_error(warning))
                        DrawIssue(warning, dkr::runtime::copy::Area::Mods);
                    else
                        DrawTechnicalDetails(warning, "Compatibility note");
                }
                PaddockGap(12.0F);
            }
            ImGui::BeginDisabled(library_locked || g_mod_browser_revision == 0U);
            if (PaddockButton("Prepare this import again", PaddockButtonKind::Settings)) {
                g_legacy_imports.prepare_review(order[group], ModReviewRoms());
            }
            ImGui::EndDisabled();
        });
        ImGui::PopID();
        PaddockGap(16.0F);
    }
}

void DrawModsLibrarySection(float width, const dkr::mods::ModLibraryView& mods, bool mods_locked,
                            const std::vector<DkrLibraryTrack>& dkr_tracks) {
    const bool locked = mods_locked || mods.busy || g_vehicle_library.view()->busy;
    const std::size_t track_count = g_library_controls_check ? 8 : g_mod_browsers[0].all.size() + dkr_tracks.size();
    const std::size_t character_count = g_library_controls_check ? 8 : g_mod_browsers[1].all.size();
    const auto code_count = LibraryConsistencyView(g_code_library.view())->items.size();
    const auto vehicle_count = LibraryConsistencyView(g_vehicle_library.view())->items.size();
    const std::array<std::size_t, 4> counts{track_count, character_count, code_count, vehicle_count};
    if (g_mods_page.pick_populated && !g_library_controls_check) {
        const auto first = std::find_if(counts.begin(), counts.end(), [](std::size_t n) { return n != 0; });
        if (first != counts.end()) {
            if (!counts[std::clamp(g_mods_page.category, 0, 3)])
                g_mods_page.category = static_cast<int>(first - counts.begin());
            g_mods_page.pick_populated = false;
        }
    }
    g_installed_bar = {};
    if (width >= 820.F) {
        const char* names[] = {"Tracks", "Characters", "Custom Magic Codes", "Vehicles"};
        for (std::size_t i = 0; i < counts.size(); ++i)
            g_installed_bar.labels.emplace_back(std::string(dkr::localisation::source(names[i])) + " (" +
                                                std::to_string(counts[i]) + ")");
        g_installed_bar.category = g_mods_page.category;
        g_installed_bar.locked = locked;
    } else {
        PaddockEnter enter(0);
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float refresh = PaddockButtonWidth("Refresh library", PaddockButtonKind::Link);
        const bool stacked_refresh = width < 850.F || width - refresh < 680.F;
        const float categories = stacked_refresh ? width : width - refresh - 12.F;
        const int chosen =
            DrawLibraryCategories(g_mods_page.category, track_count, character_count,
                                  LibraryConsistencyView(g_code_library.view())->items.size(),
                                  LibraryConsistencyView(g_vehicle_library.view())->items.size(), categories);
        float row = ImGui::GetItemRectSize().y;
        if (chosen != g_mods_page.category) {
            g_mods_page.pick_populated = false;
            g_mods_page.category = chosen;
            g_mods_page.entered_at = PaddockClock();
        }
        ImGui::SetCursorScreenPos(
            {at.x + width - refresh, stacked_refresh ? at.y + row + 8.F : at.y + (row - 42.F) * .5F});
        if (stacked_refresh)
            row += 50.0F;
        ImGui::BeginDisabled(locked);
        if (PaddockButton("Refresh library##library", PaddockButtonKind::Link)) {
            g_legacy_imports.refresh();
            g_code_library.refresh();
            g_vehicle_library.job();
            dkr::runtime::custom_tracks::reload();
        }
        ImGui::EndDisabled();
        ImGui::SetCursorScreenPos(at);
        ImGui::Dummy({width, row});
        PaddockGap(10.F);
    }
    if (g_mods_page.category == 3) {
        DrawVehicleLibrary(width, locked);
    } else if (g_mods_page.category == 2) {
        DrawCustomMagicCodeLibrary(width, locked);
    } else {
        const bool characters = g_mods_page.category == 1;
        if (!characters)
            DrawFriendlyStatus(g_track_import_status, width, dkr::runtime::copy::Area::Mods);
        DrawModCardBrowser(width, characters, mods, mods_locked, dkr_tracks,
                           [] { g_mods_page.request_import_chooser = true; });
    }
    if (!g_installed_bar.labels.empty() && g_installed_bar.category != g_mods_page.category) {
        g_mods_page.pick_populated = false;
        g_mods_page.category = g_installed_bar.category;
        g_mods_page.entered_at = PaddockClock();
    }
    if (g_installed_bar.refresh && !locked) {
        g_legacy_imports.refresh();
        g_code_library.refresh();
        g_vehicle_library.job();
        dkr::runtime::custom_tracks::reload();
    }
    g_installed_bar = {};
}

// Card caches follow the library snapshots; PLAY reads them too.
void RefreshModBrowserCards(const dkr::mods::ModLibraryView& mods) {
    static std::uint64_t names_generation = 0;
    const auto current_names = dkr::store::library_names_generation();
    const bool names_changed = names_generation != current_names;
    names_generation = current_names;
    for (const bool characters : {false, true}) {
        auto& browser = g_mod_browsers[characters ? 1 : 0];
        const auto snapshot = characters ? mods.characters : mods.tracks;
        if (browser.snapshot != snapshot || names_changed) {
            browser.snapshot = snapshot;
            browser.all = snapshot != nullptr ? dkr::mods::browser::cards(*snapshot, characters)
                                              : std::vector<dkr::mods::browser::Card>{};
            for (auto& card : browser.all) {
                const auto category = characters ? "characters" : "tracks";
                card.item.name = dkr::store::library_display_name(card.item.patch, category, card.item.name);
                card.item.source_name =
                    dkr::store::library_display_name(card.item.patch, category, card.item.source_name);
                std::set<std::string> sources;
                for (const auto& source : card.sources)
                    sources.insert(dkr::store::library_display_name(card.item.patch, category, source));
                card.sources = std::move(sources);
            }
            browser.filter_key.clear();
        }
    }
}

void DrawModLibraryPage(float, bool);
void DrawTexturesPage(float, bool);

void DrawModsHacks(float available_width, bool game_running = false) {
    namespace tracks_ns = dkr::runtime::custom_tracks;
    // Always open a usable section. Explicit links still take precedence.
    const int frame = ImGui::GetFrameCount();
    if (g_mods_page.context != ImGui::GetCurrentContext() || g_mods_page.last_frame != frame - 1) {
        g_mods_page.context = ImGui::GetCurrentContext();
        g_mods_page.section = std::exchange(g_mods_page.entry_section, -1);
        g_mods_page.pick_populated = g_mods_page.section < 0;
        if (g_mods_page.section < 0)
            g_mods_page.section = kModsSectionLibrary;
        g_mods_page.filters_open = false;
        g_mods_page.disclosures.clear();
    }
    g_mods_page.last_frame = frame;
    if (g_mods_page.section >= int(dkr::library_ui::ModsSections.size()))
        g_mods_page.section = kModsSectionLibrary;

    float width = std::max(available_width, 1.F);
    const float indent = std::floor((available_width - width) * 0.5F);
    if (indent > 0.0F)
        ImGui::Indent(indent);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0.0F, 0.0F});

    const auto mods = g_legacy_imports.snapshot();
    const bool lobby = dkr::runtime::netplay::session().active();
    const bool mods_locked = game_running || lobby || g_mod_launch.snapshot().modal || OnlineModSelectionLocked() ||
                             g_vehicle_library.view()->busy;
    const bool picking = DialogJobRunning();
    const unsigned revision = g_mod_browser_revision;
    const std::vector<tracks_ns::Track> tracks = tracks_ns::tracks();
    const std::vector<DkrLibraryTrack> dkr_tracks = BuildDkrLibrary(tracks);
    const std::string armed = tracks_ns::armed_track_id();
    const auto go_to_play = [] { g_page_navigation_request = kPagePlay; };
    // Card caches follow the library snapshots even while My mods is closed.
    RefreshModBrowserCards(mods);

    const bool inline_rom = width >= 880.F;
    bool session_details = false;
    const bool show_session = width >= 850.F;
    DrawSharedPageHeader(
        width, "INSTALLED MODS", {},
        PaddockImportButtonWidth("Import mods") + (inline_rom ? 154.F : 0.F) + (show_session ? 156.F : 0.F), [&] {
            if (show_session) {
                session_details = PageHeaderButton("Session mods", 144.F, 56.F);
                ImGui::SameLine(0, 12.F);
            }
            if (inline_rom) {
                if (PageHeaderButton(revision ? "Go to Play" : "Choose ROM", 142.F, 56.F))
                    go_to_play();
                if (ImGui::IsItemHovered() || ImGui::IsItemFocused())
                    ImGui::SetTooltip("%s", dkr::localisation::source(dkr::store::LegacyRomInstallNotice).data());
                ImGui::SameLine(0, 12.F);
            }
            ImGui::BeginDisabled(mods_locked || mods.busy || picking);
            if (PaddockImportButton("Import mods", std::min(width, PaddockImportButtonWidth("Import mods"))))
                g_mods_page.request_import_chooser = true;
            ImGui::EndDisabled();
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                ImGui::SetTooltip("%s", dkr::localisation::source(dkr::store::LegacyRomInstallNotice).data());
        });
    // The section switcher.
    {
        const ImVec2 at = ImGui::GetCursorScreenPos();
        constexpr auto& labels = dkr::library_ui::ModsSections;
        const float tab_height = PaddockSectionTabHeight();
        float required = 10.F * (labels.size() - 1U);
        for (const auto* label : labels)
            required += PaddockSectionTabWidth(label);
        const float extra = std::max(0.F, std::floor((width - required) / labels.size()));
        float x = at.x;
        float y = at.y;
        const auto draw_tab = [&](const char* label, bool open) {
            const float tab = PaddockSectionTabWidth(label) + extra;
            if (x > at.x && x + tab > at.x + width) {
                x = at.x;
                y += tab_height + 10.0F;
            }
            ImGui::SetCursorScreenPos({x, y});
            x += tab + 10.0F;
            return PaddockSectionTab(label, open, tab);
        };
        for (int visual = 0; visual < static_cast<int>(labels.size()); ++visual) {
            const int index = dkr::library_ui::ModsSectionOrder[visual];
            if (draw_tab(labels[visual], g_mods_page.section == index)) {
                g_mods_page.section = index;
                g_mods_page.entered_at = PaddockClock();
            }
        }
        const float bottom = y + tab_height + 10.F;
        ImGui::GetWindowDrawList()->AddRectFilled({at.x, bottom}, {at.x + width, bottom + 2.0F}, PaddockCol(0x24495B));
        ImGui::SetCursorScreenPos(at);
        ImGui::Dummy({width, bottom + 2.0F - at.y});
    }

    if (!show_session)
        session_details = PaddockButton("Session mods", PaddockButtonKind::Settings, width);
    constexpr const char* session_title = "Session mods###installed-session-review";
    if (session_details)
        ImGui::OpenPopup(session_title);
    if (ImGui::IsPopupOpen(session_title)) {
        const auto* viewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowSize({std::min(710.F, viewport->WorkSize.x - 32.F), 0.F});
        ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Always, {.5F, .5F});
        if (BeginPaddockModalWindow(session_title,
                                    ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {10.F, 12.F});
            const float inner = ImGui::GetContentRegionAvail().x;
            const bool enabled = dkr::session_content::next_enabled.load();
            const bool frozen = mods_locked || mods.busy || picking;
            PaddockText(PaddockReading(16.F), PaddockRgb(0xDAEAF2),
                        frozen ? "Session settings are locked." : "Choose which mods to use for the next game.", inner);
            ImGui::BeginDisabled(frozen);
            if (PaddockCompactSwitch("###installed-session-mods", enabled) && !frozen) {
                dkr::session_content::next_enabled = !enabled;
                SaveSettings();
            }
            ImGui::SameLine();
            PaddockText(PaddockReading(16.F, true), PaddockRgb(0xFFF6DA), "Enable session mods",
                        std::max(1.F, ImGui::GetContentRegionAvail().x));
            ImGui::EndDisabled();
            const bool paired = inner >= 420.F;
            const bool single_row = inner >= 600.F;
            const float cell = single_row ? (inner - 20.F) / 3.F : paired ? (inner - 10.F) * .5F : inner;
            const bool my_mods = PaddockButton("My mods", PaddockButtonKind::Settings, cell);
            if (paired)
                ImGui::SameLine(0.F, 10.F);
            const bool codes = PaddockButton("Magic Codes", PaddockButtonKind::Settings, cell);
            if (single_row)
                ImGui::SameLine(0.F, 10.F);
            const bool custom_codes =
                PaddockButton("Custom codes", PaddockButtonKind::Settings, single_row ? cell : inner);
            if (my_mods || codes || custom_codes) {
                g_mods_page.section = codes ? kModsSectionMagic : kModsSectionLibrary;
                if (custom_codes) {
                    g_mods_page.category = 2;
                    g_mods_page.pick_populated = false;
                }
                g_mods_page.entered_at = PaddockClock();
                ImGui::CloseCurrentPopup();
            }
            const auto review = g_online_mod_sync ? g_online_mod_sync->snapshot() : dkr::mods::online::SyncView{};
            if (review.manifest) {
                if (ImGui::CollapsingHeader("Required mods")) {
                    ImGui::BeginChild("##required", {0.F, 100.F}, true);
                    for (const auto& mod : review.manifest->content)
                        ImGui::TextWrapped("%s", mod.name.c_str());
                    for (const auto& code : review.manifest->code)
                        ImGui::TextWrapped("%s · %s", code.name.c_str(), code.version.c_str());
                    ImGui::EndChild();
                }
                if (review.host_files && ImGui::CollapsingHeader("Missing files")) {
                    ImGui::BeginChild("##missing", {0.F, 90.F}, true);
                    for (const auto& mod : review.manifest->content)
                        if (review.host_files->contains(mod.payload))
                            ImGui::TextWrapped("%s", mod.name.c_str());
                    for (const auto& code : review.manifest->code)
                        if (review.host_files->contains(code.payload))
                            ImGui::TextWrapped("%s · %s", code.name.c_str(), code.version.c_str());
                    ImGui::EndChild();
                }
            } else {
                PaddockText(PaddockReading(15.F), PaddockRgb(0xABC0CC),
                            "Required mods and missing files appear when a lobby offers content.", inner);
            }
            if (PaddockButton("Back") || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false) ||
                ImGui::IsKeyPressed(ImGuiKey_Escape, false))
                ImGui::CloseCurrentPopup();
            ImGui::PopStyleVar();
            ImGui::EndPopup();
        }
    }
    // Use a separate ROM line only if the header cannot fit both actions.
    if (!inline_rom) {
        const ImVec2 at = ImGui::GetCursorScreenPos();
        std::size_t enabled = 0U;
        for (const auto& snapshot : {mods.tracks, mods.characters}) {
            if (snapshot == nullptr)
                continue;
            std::set<std::string> counted;
            for (const auto& item : snapshot->tracks) {
                if (item.enabled && !item.hidden && counted.insert(item.id).second)
                    ++enabled;
            }
        }
        const std::string status = revision != 0U
                                       ? dkr::localisation::plural("library.legacy_enabled", enabled)
                                       : std::string(dkr::localisation::source("Choose a ROM to prepare legacy mods."));
        const char* link = revision != 0U ? "Go to Play" : "Choose ROM";
        const PaddockType type = PaddockReading(13.0F, false, 1.55F);
        const PaddockType link_type = PaddockReading(14.0F, true, 1.5F);
        const float link_width = PaddockMeasure(link_type, dkr::localisation::source(link));
        const bool side_by_side = width - link_width - 24.0F >= 300.0F;
        const float text_width = side_by_side ? width - link_width - 24.0F : width;
        const float text_height = PaddockTextHeight(type, status, text_width);
        float height = 4.0F;
        if (side_by_side) {
            const float row = std::max(text_height, 40.0F);
            PaddockTextStyle style;
            style.colour = PaddockCol(0xC3D3DC);
            PaddockTextAt(ImGui::GetWindowDrawList(), type, {at.x, at.y + 4.0F + (row - text_height) * 0.5F},
                          text_width, status, style);
            ImGui::SetCursorScreenPos({at.x + width - link_width, at.y + 4.0F + (row - 40.0F) * 0.5F});
            if (PaddockTextLink(dkr::localisation::label(link)))
                go_to_play();
            height += row;
        } else {
            ImGui::SetCursorScreenPos({at.x, at.y + 4.0F});
            PaddockText(type, PaddockRgb(0xC3D3DC), status, width);
            PaddockGap(12.0F);
            if (PaddockTextLink(dkr::localisation::label(link)))
                go_to_play();
            height += text_height + 12.0F + 40.0F;
        }
        height += 4.F;
        ImGui::GetWindowDrawList()->AddRectFilled({at.x, at.y + height}, {at.x + width, at.y + height + 1.0F},
                                                  PaddockCol(0x325365));
        ImGui::SetCursorScreenPos(at);
        ImGui::Dummy({width, height + 1.0F});
    }

    // The armed Track Lab track.
    if (!armed.empty()) {
        const auto found = std::find_if(tracks.begin(), tracks.end(),
                                        [&armed](const tracks_ns::Track& track) { return track.id == armed; });
        const std::string name = found != tracks.end() ? found->name : armed;
        const ImVec2 at = ImGui::GetCursorScreenPos();
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const PaddockType type = PaddockReading(14.0F, false, 1.5F);
        const PaddockType strong = PaddockReading(14.0F, true, 1.5F);
        constexpr std::string_view lead = "Track Lab test: ";
        const float text_top = at.y + 8.0F + (42.0F - type.line) * 0.5F;
        PaddockDrawRun(draw, type, {at.x, text_top}, PaddockCol(0xC6DCE6), lead.data(), lead.data() + lead.size());
        const std::string shown = PaddockEllipsize(strong, name, width - 160.0F - PaddockMeasure(type, lead));
        PaddockDrawRun(draw, strong, {at.x + PaddockMeasure(type, lead), text_top}, PaddockCol(0xFFE4A5), shown.data(),
                       shown.data() + shown.size());
        const float stop = PaddockButtonWidth("Stop testing", PaddockButtonKind::Link);
        ImGui::SetCursorScreenPos({at.x + width - stop, at.y + 8.0F});
        ImGui::BeginDisabled(mods_locked || mods.busy);
        if (PaddockButton("Stop testing##armed", PaddockButtonKind::Link)) {
            tracks_ns::arm_track_override(std::string{});
            tracks_ns::set_auto_boot(false);
        }
        ImGui::EndDisabled();
        draw->AddRectFilled({at.x, at.y + 58.0F}, {at.x + width, at.y + 59.0F}, PaddockCol(0x325365));
        ImGui::SetCursorScreenPos(at);
        ImGui::Dummy({width, 59.0F});
    }

    // What needs attention.
    bool mismatch = false;
    if (revision != 0U) {
        for (const auto& browser : g_mod_browsers) {
            for (const auto& card : browser.all) {
                if (card.item.enabled && !card.item.hidden && !dkr::mods::browser::compatible(card, revision)) {
                    mismatch = true;
                }
            }
        }
    }
    if (mismatch) {
        PaddockGap(14.0F);
        PaddockAlert("Prepare the affected mods for the selected ROM.", width);
    }
    if (mods_locked) {
        PaddockGap(10.F);
        PaddockText(PaddockReading(14.F, false, 1.5F), PaddockRgb(0xB0C9CC),
                    "Mod changes apply next game. Return to the launcher and leave your lobby to change them.", width);
    }
    if (mods.busy) {
        PaddockGap(14.0F);
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const PaddockType type = PaddockReading(14.0F, false, 1.5F);
        PaddockSpinner(ImGui::GetWindowDrawList(), {at.x + 10.0F, at.y + type.line * 0.5F}, 8.0F, 2.0F,
                       PaddockCol(0xFFAB14));
        ImGui::SetCursorScreenPos({at.x + 30.0F, at.y});
        PaddockText(type, PaddockRgb(0xFFD388), dkr::runtime::copy::progress(mods.stage), width - 30.0F);
    }
    if (!mods.busy && !mods.succeeded && !mods.result.empty()) {
        PaddockGap(14.0F);
        DrawIssue(mods.result, dkr::runtime::copy::Area::Mods);
    }
    if (!g_legacy_import_status.empty())
        DrawFriendlyStatus(g_legacy_import_status, width, dkr::runtime::copy::Area::Mods);

    if (g_mods_page.section >= 0) {
        PaddockGap(12.0F);
        PageScrollBody section_body("##installed-tools", g_mods_page.section, width,
                                    g_mods_page.section != kModsSectionLibrary &&
                                        g_mods_page.section != dkr::library_ui::TexturesSection);
        const bool tools_locked = mods_locked;
        if (g_mods_page.section == kModsSectionLibrary) {
            DrawModsLibrarySection(width, mods, mods_locked, dkr_tracks);
        } else if (g_mods_page.section == dkr::library_ui::TexturesSection) {
            PaddockEnter enter(0);
            DrawTexturesPage(width, true);
        } else {
            constexpr std::array<std::array<const char*, 2>, 4> titles{{
                {{"", ""}},
                {{"Magic Codes", "Choose a race modifier. Enabled codes apply on your next launch."}},
                {{"The Lab", "Choose a workspace to start a project or continue where you left off."}},
                {{"Help & imports", "Manage your library, review imports and prepare mods for a different ROM."}},
            }};
            const auto& [title, description] = titles[static_cast<std::size_t>(g_mods_page.section)];
            {
                PaddockEnter enter(0);
                PaddockHeading(title, 30.0F, 0xFFCD67, width);
                PaddockGap(8.0F);
            }
            {
                PaddockEnter enter(1);
                DrawToolIntro(description, width);
            }
            if (g_mods_page.section == kModsSectionMagic) {
                DrawMagicCodesSection(width, dkr::runtime::netplay::session().presentation_active());
            } else if (g_mods_page.section == kModsSectionTrackLab) {
                DrawTrackLabSection(width, tools_locked || mods.busy, tracks, !game_running);
            } else {
                PaddockText(PaddockReading(14.F, false, 1.5F), PaddockRgb(0xFFC15A),
                            dkr::localisation::source(dkr::store::LegacyRomInstallNotice), width);
                PaddockGap(12.F);
                DrawModHelpSection(width, mods, mods_locked);
                PaddockGap(16.F);
                const auto codes = g_code_library.view();
                const auto editor_link = [&](std::string_view id, const char* title) {
                    const auto found = std::find_if(codes->items.begin(), codes->items.end(), [&](const auto& item) {
                        return item.id == id && item.selected && item.approved && item.compatibility.empty();
                    });
                    if (found == codes->items.end())
                        return;
                    ImGui::BeginDisabled(mods_locked || picking || codes->busy);
                    if (PaddockButton(title, PaddockButtonKind::Settings, std::min(width, 360.F))) {
                        g_code_details = found->digest;
                        g_code_scroll_to_settings = true;
                        g_code_details_request = true;
                    }
                    ImGui::EndDisabled();
                    PaddockGap(8.F);
                };
                editor_link("dkr_custom_trophies", "Custom Trophy Races");
                editor_link(dkr::library_ui::AnalogueId, "Analogue Acceleration & Braking");
                ImGui::BeginDisabled(!game_running || !dkr::sdk2::available());
                if (PaddockImportButton("Custom Magic Code tools",
                                        std::min(width, PaddockImportButtonWidth("Custom Magic Code tools")))) {
                    dkr::sdk2::tools_open = true;
                    g_overlay_visible = false;
                }
                ImGui::EndDisabled();
            }
        }
    }

    ImGui::PopStyleVar();
    if (indent > 0.0F)
        ImGui::Unindent(indent);

    DrawModImportChooser({revision != 0U, mods_locked || mods.busy || picking, [] { ImportLegacyModWithDialog(); },
                          [] { ImportTrackWithDialog(); }, [] { ImportTrackZipWithDialog(); }, go_to_play,
                          [] { ImportMagicCodeWithDialog(); }, [] { ImportVehicleWithDialog(); },
                          [] { ImportTexturePackWithDialog(); }});
    DrawDkrTrackDetails(dkr_tracks, revision != 0U, mods_locked || mods.busy || picking);
    DrawCustomMagicCodeDetails(mods_locked || picking);
    DrawVehicleDetails(mods_locked || picking);
    if (!g_mods_page.uninstall_track_request.empty()) {
        const std::string id = std::exchange(g_mods_page.uninstall_track_request, {});
        if (!mods_locked && !mods.busy && !picking) {
            std::string error;
            g_track_import_status = tracks_ns::uninstall(id, error)
                                        ? "Track uninstalled. Source files, saves and HD texture packs were kept."
                                        : error;
        }
    }
    if (!g_mods_page.manage_pack_request.empty()) {
        g_texture_pack_manage_id = g_mods_page.manage_pack_request;
        g_texture_pack_manage_request = true;
        g_mods_page.manage_pack_request.clear();
    }
    const PaddockFlatScope paddock;
    ++g_paddock_modal_windows;
    DrawSharedTexturePackModal();
    --g_paddock_modal_windows;
}

bool BeginSettingsDialog(const char*, std::string_view, float, unsigned, unsigned = 0U);
float SettingsDialogInner();
void EndSettingsDialog();
#include "launcher/launcher_sign_in_ui.inl"
bool SettingsDropdown(const char*, std::string_view, int*, std::initializer_list<const char*>, float, bool,
                      std::string_view);
void DrawPlayUpdateButton(float);
#include "cloud_saves/play_ui.inl"
namespace graphics_check = dkr::runtime::graphics_launch;
bool PlayNoticeButton(const char* label);
float PlayNoticeButtonWidth(const char* label);
graphics_check::Check g_graphics_check;
std::string g_graphics_launch_error;
bool g_graphics_error_requested = false;
bool g_graphics_details_open = false;

void RequestGraphicsCompatibilityWarning() {
    g_graphics_launch_error.clear();
    g_graphics_error_requested = true;
}

void DrawGraphicsCompatibility(float width) {
    if constexpr (!graphics_check::desktop)
        return;
    const auto& result = g_graphics_check.result();
    if (result.status == graphics_check::Status::Ready) {
        PaddockText(PaddockReading(14.F), PaddockRgb(0x72DDC6U),
                    std::string(graphics_check::api_name(result.api)) + " ready | " + result.adapter, width);
        if (!g_graphics_check.fallback_notice().empty())
            PaddockText(PaddockReading(14.F), PaddockRgb(0xFFCF80U), g_graphics_check.fallback_notice(), width);
    } else if (result.status == graphics_check::Status::Checking) {
        PaddockText(PaddockReading(14.F), PaddockRgb(0xB0C9CCU), "Checking graphics compatibility...", width);
    } else if (PlayNoticeButton("GRAPHICS COMPATIBILITY")) {
        RequestGraphicsCompatibilityWarning();
    }
}

void DrawGraphicsLaunchError() {
    if (std::exchange(g_graphics_error_requested, false)) {
        g_graphics_details_open = false;
        ImGui::OpenPopup("Graphics startup");
    }
    const auto& result = g_graphics_check.result();
    const auto& alternate = g_graphics_check.alternate();
    const auto& adapters = g_graphics_check.adapters();
    const bool preflight = g_graphics_launch_error.empty();
    const auto& install_message = g_graphics_check.software_install_message();
    const bool installing = g_graphics_check.software_install_active();
    const bool installed = !install_message.empty() && result.status == graphics_check::Status::Ready;
    const std::string_view title = installing  ? "Setting up CPU Renderer"
                                   : installed ? "CPU Renderer Ready"
                                   : preflight ? graphics_check::failure_title(result, alternate)
                                               : "Graphics startup failed";
    if (!BeginSettingsDialog("Graphics startup", title, 690.F, 0x0B2433, 0x812B21))
        return;
    const float width = SettingsDialogInner();
    const auto body = PaddockReading(16.F, false, 1.4F);
    const auto detail_type = PaddockReading(14.F, false, 1.4F);
    const auto muted = PaddockRgb(0xBFD4DBU);
    PaddockText(body, PaddockRgb(0xFFF0C9U),
                dkr::localisation::source(preflight ? graphics_check::explanation(result.status)
                                                    : "DKR-R stopped while starting the game."),
                width);
    if (!adapters.empty()) {
        PaddockGap(12.F);
        PaddockBox hardware(width, {14.F, 11.F});
        PaddockText(
            detail_type, muted,
            dkr::localisation::source(adapters.size() == 1 ? "Detected graphics card" : "Detected graphics cards"),
            hardware.Inner());
        const auto& name = adapters.front().name;
        const auto label = adapters.size() == 1 ? name : name + " (+" + std::to_string(adapters.size() - 1) + ")";
        PaddockText(PaddockReading(20.F, true, 1.35F), PaddockRgb(0xFFF0C9U), label, hardware.Inner());
        hardware.End([](ImDrawList* draw, ImVec2 min, ImVec2 max) {
            PaddockFill(draw, min, max, PaddockRound(10.F), PaddockCol(0x102F40U));
            PaddockStroke(draw, min, max, PaddockRound(10.F), PaddockCol(0x365766U), 1.F);
        });
    }
    if (preflight && result.status == graphics_check::Status::MissingDevice) {
        PaddockGap(12.F);
        PaddockText(detail_type, muted,
                    dkr::localisation::source("DKR-R needs a supported graphics card and driver. If this PC has "
                                              "another graphics card, select it in your system graphics settings."),
                    width);
    }
    if (preflight && g_graphics_check.can_install_software_renderer()) {
        PaddockGap(12.F);
        PaddockText(detail_type, muted, "Install Mesa Lavapipe to run the game in CPU Only mode.", width);
        if (PaddockButton("Install CPU Renderer", PaddockButtonKind::Primary, std::min(width, 225.F), 42.F))
            g_graphics_check.install_software_renderer();
    }
    if (!install_message.empty()) {
        PaddockGap(8.F);
        PaddockText(detail_type, installed ? PaddockRgb(0x72DDC6U) : muted, install_message, width);
    }
    PaddockGap(14.F);
    if (PlayNoticeButton(g_graphics_details_open ? "Hide technical details" : "Technical details"))
        g_graphics_details_open = !g_graphics_details_open;

    std::string diagnostic = "DKR-R " DKR_RELEASE_VERSION "\n";
    diagnostic += preflight ? graphics_check::describe(result) : "Graphics startup failed.";
    if (preflight && alternate)
        diagnostic += "\n\n" + graphics_check::describe(*alternate);
    for (const auto& adapter : adapters) {
        diagnostic += "\n\nDetected graphics adapter: " + adapter.name + "\n" + adapter.device_id;
        if (!adapter.driver.empty())
            diagnostic += "\nDriver: " + adapter.driver;
    }
    if (g_graphics_details_open) {
        PaddockGap(7.F);
        if (ImGui::BeginChild("Graphics diagnostic", {width, 116.F}, ImGuiChildFlags_Border)) {
            PaddockText(detail_type, muted, diagnostic, ImGui::GetContentRegionAvail().x);
            if (!preflight)
                PaddockText(detail_type, muted, g_graphics_launch_error, ImGui::GetContentRegionAvail().x);
        }
        ImGui::EndChild();
    }

    PaddockGap(8.F);
    const auto go_to = [](int page) {
        g_page_navigation_request = page;
        ImGui::CloseCurrentPopup();
    };
    if (PaddockButton("Back to Play", PaddockButtonKind::Primary, std::min(width, 155.F), 42.F))
        go_to(kPagePlay);
    if (width >= 155.F + 8.F + PlayNoticeButtonWidth("Copy details"))
        ImGui::SameLine(0.F, 8.F);
    if (PlayNoticeButton("Copy details"))
        SDL_SetClipboardText(diagnostic.c_str());

    PaddockGap(8.F);
    if (preflight && alternate && alternate->status == graphics_check::Status::Ready) {
        const auto use = std::string("Use ") + graphics_check::api_name(alternate->api) + " for next launch";
        if (PlayNoticeButton(use.c_str()) && g_graphics_check.use_alternate())
            go_to(kPagePlay);
    } else if (PlayNoticeButton("Graphics settings")) {
        go_to(kPageGraphics);
    }
    EndSettingsDialog();
}

#include "launcher/runtime_play_ui.inl"
// A negative result means normal operation. Only the authenticated, disposable
// layout checker may select a local presentation fixture.
int CompactLayoutStep();
#include "launcher/runtime_online_ui.inl"
#include "lobby/invite_ui.inl"

std::string FormatRecordTime(std::uint16_t frames) {
    if (frames == 0U) {
        return "No personal record yet";
    }
    const unsigned minutes = frames / (60U * 60U);
    const unsigned remainder = frames % (60U * 60U);
    const unsigned seconds = remainder / 60U;
    const unsigned hundredths = ((remainder % 60U) * 100U) / 60U;
    char result[32]{};
    std::snprintf(result, sizeof(result), "%02u:%02u:%02u", minutes, seconds, hundredths);
    return result;
}

#include "launcher/runtime_settings_ui.inl"
#include "localisation/settings_ui.inl"
#include "launcher/runtime_sound_ui.inl"
#include "launcher/runtime_camera_tuning_ui.inl"
void DrawCrtOverlaySection(float);
#include "launcher/runtime_graphics_ui.inl"
#include "launcher/runtime_saves_ui.inl"
#define DrawTexturesPage DrawTexturesPageWithoutDump
#include "launcher/runtime_details_ui.inl"
#undef DrawTexturesPage
#include "textures/texture_dump_ui.inl"
#include "player_stats/achievement_ui.inl"

std::string ShortcutBindingName(CaptureDevice device, dkr::runtime::input::ShortcutBinding binding) {
    const auto source_name = [device](int source) {
        return device == CaptureDevice::Keyboard ? dkr::runtime::input::keyboard_binding_name(source)
                                                 : dkr::runtime::input::controller_binding_name(source);
    };
    if (binding.primary == dkr::runtime::input::kUnbound) {
        return "Unbound";
    }
    std::string name = source_name(binding.primary);
    if (binding.secondary != dkr::runtime::input::kUnbound) {
        name += " + ";
        name += source_name(binding.secondary);
    }
    return name;
}

const char* ShortcutActionLabel(dkr::runtime::input::ShortcutAction action) {
    using dkr::runtime::input::ShortcutAction;
    switch (action) {
    case ShortcutAction::QuickRestart:
        return "QUICK RACE RESTART";
    case ShortcutAction::ToggleOverlay:
        return "OPEN / CLOSE DKR-R MENU";
    case ShortcutAction::ToggleTexturePack:
        return "TOGGLE TEXTURE PACK";
    case ShortcutAction::ToggleFullscreen:
        return "WINDOWED / FULLSCREEN";
    case ShortcutAction::RecenterGyro:
        return "RECENTER GYRO";
    default:
        return "SHORTCUT";
    }
}

void CommitShortcutCapture() {
    dkr::runtime::input::ShortcutBinding binding{g_shortcut_capture_sources[0], g_shortcut_capture_count > 1
                                                                                    ? g_shortcut_capture_sources[1]
                                                                                    : dkr::runtime::input::kUnbound};
    if (g_capture_device == CaptureDevice::Keyboard) {
        dkr::runtime::input::set_shortcut_keyboard_binding(g_capture_shortcut_action, binding);
    } else if (g_capture_device == CaptureDevice::Controller) {
        dkr::runtime::input::set_shortcut_controller_binding(g_capture_shortcut_action, binding);
    }
    SaveSettings();
    g_capture_finished = true;
}

void BeginShortcutCapture(CaptureDevice device, dkr::runtime::input::ShortcutAction action) {
    g_capture_action = kShortcutCaptureAction;
    g_capture_device = device;
    g_capture_shortcut_action = action;
    g_capture_popup_pending = true;
    g_capture_finished = false;
    g_shortcut_capture_sources = {dkr::runtime::input::kUnbound, dkr::runtime::input::kUnbound};
    g_shortcut_capture_count = 0;
    g_shortcut_capture_deadline = {};
}

void DrawControllerMappingModal() {
    constexpr const char* kMappingPopup = "SET UP CONTROLLER";
    const auto progress = dkr::runtime::platform::controller_mapping_progress();
    if (g_controller_mapping_popup_pending || (progress.visible && !ImGui::IsPopupOpen(kMappingPopup))) {
        ImGui::OpenPopup(kMappingPopup);
        g_controller_mapping_popup_pending = false;
    }
    if (!progress.visible) {
        // Escape can cancel capture in the event handler before this frame is
        // drawn. Close the already-open modal explicitly so its ImGui popup
        // state cannot leak into the next setup session.
        if (ImGui::IsPopupOpen(kMappingPopup) &&
            BeginPaddedModal(kMappingPopup, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings)) {
            ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        return;
    }
    if (progress.complete && progress.success && !g_controller_mapping_completion_saved) {
        SaveSettings();
        g_controller_mapping_completion_saved = true;
    }

    const ImVec2 display_size = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowSize({std::min(620.0F, display_size.x - 32.0F), std::min(420.0F, display_size.y - 32.0F)},
                             ImGuiCond_Appearing);
    if (!BeginPaddedModal(kMappingPopup, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings)) {
        return;
    }

    PushHeadingFont();
    ImGui::TextUnformatted(progress.success ? "CONTROLLER READY" : "N64 CONTROLLER SETUP");
    PopHeadingFont();
    ImGui::TextWrapped("%s", progress.controller_name.c_str());
    if (progress.capturing) {
        const float fraction =
            progress.total > 0U ? static_cast<float>(progress.step) / static_cast<float>(progress.total) : 0.0F;
        const std::string overlay = "Control " + std::to_string(std::min(progress.step + 1U, progress.total)) + " of " +
                                    std::to_string(progress.total);
        ImGui::ProgressBar(fraction, {-1.0F, 28.0F}, overlay.c_str());
        ImGui::Dummy({0.0F, 8.0F});
        ImGui::TextColored(kWarm, "%s", progress.prompt.c_str());
    }
    if (!progress.message.empty()) {
        if ((progress.complete && !progress.success) || dkr::runtime::copy::looks_like_error(progress.message))
            DrawIssue(progress.message, dkr::runtime::copy::Area::Controller);
        else
            ImGui::TextWrapped("%s", progress.message.c_str());
    }
    ImGui::Dummy({0.0F, 12.0F});
    if (progress.capturing) {
        if (ImGui::Button("CANCEL SETUP", {-1.0F, 46.0F})) {
            dkr::runtime::platform::cancel_controller_mapping();
            ImGui::CloseCurrentPopup();
        }
    } else {
        const char* button = progress.success ? "DONE" : "CLOSE";
        if (ImGui::Button(button, {-1.0F, 46.0F})) {
            dkr::runtime::platform::dismiss_controller_mapping();
            ImGui::CloseCurrentPopup();
        }
    }
    ImGui::EndPopup();
}
bool g_feedback_live_surface = false;
void DrawFeedbackSettings(float, const std::function<void()>&);
std::size_t LibraryCapturePlayer();
#include "launcher/runtime_controls_ui.inl"
#include "library_ui/analogue_details.inl"
#include "library_ui/page.inl"
#include "library_ui/navigation_check.inl"
#include "library_ui/navigation_ui.inl"
#include "controller_feedback/ui.inl"

bool DrawSessionConfirmation(bool restart, bool in_game) {
    const char* popup = restart ? "Restart DKR-R?" : "Quit DKR-R?";
    if (!BeginSettingsDialog(popup, restart ? "Restart DKR-R?" : "Exit DKR-R?", 580.F))
        return false;
    const float width = SettingsDialogInner();
    DetailText(restart ? "Close the current session and restart the application."
                       : "Exit DKR-R and return to the desktop?",
               width);
    if (in_game)
        DetailText("Unsaved progress may be lost.", width, kSetWarm);
    PaddockGap(12.F);
    const float action = std::max(1.F, std::min(196.F, (width - 12.F) * .5F));
    const bool cancel = PaddockButton("Cancel", PaddockButtonKind::Plain, action) ||
                        (ImGui::IsWindowFocused() && (ImGui::IsKeyPressed(ImGuiKey_Escape, false) ||
                                                      ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false)));
    ImGui::SetItemDefaultFocus();
    ImGui::SameLine(0.F, std::max(0.F, width - 2.F * action));
    const bool confirm = SavesRaceButton(restart ? "RESTART DKR-R" : "EXIT DKR-R", action, SavesTone::Danger);
    if (cancel || confirm)
        ImGui::CloseCurrentPopup();
    EndSettingsDialog();
    return confirm && !cancel;
}

bool HandleInputCaptureEvent(SDL_Event* event) {
    const auto mapping = dkr::runtime::platform::controller_mapping_progress();
    if (mapping.capturing) {
        if (event != nullptr && event->type == SDL_KEYDOWN && event->key.repeat == 0 &&
            event->key.keysym.scancode == SDL_SCANCODE_ESCAPE) {
            dkr::runtime::platform::cancel_controller_mapping();
            return true;
        }
        return dkr::runtime::platform::handle_controller_mapping_event(event);
    }
    if (event == nullptr || g_capture_action == -1 || g_capture_finished) {
        return false;
    }
    if (g_capture_action == kShortcutCaptureAction) {
        if (event->type == SDL_KEYDOWN && event->key.repeat == 0 && event->key.keysym.scancode == SDL_SCANCODE_ESCAPE) {
            g_capture_finished = true;
            return true;
        }
        int source = dkr::runtime::input::kUnbound;
        if (g_capture_device == CaptureDevice::Keyboard && event->type == SDL_KEYDOWN && event->key.repeat == 0) {
            source = static_cast<int>(event->key.keysym.scancode);
        } else if (g_capture_device == CaptureDevice::Controller && event->type == SDL_CONTROLLERBUTTONDOWN &&
                   event->cbutton.which == dkr::runtime::platform::controller_instance_for_player(0U)) {
            source = dkr::runtime::input::encode_controller_button(event->cbutton.button);
        }
        if (source != dkr::runtime::input::kUnbound &&
            (g_shortcut_capture_count == 0 || source != g_shortcut_capture_sources[0])) {
            g_shortcut_capture_sources[g_shortcut_capture_count++] = source;
            if (g_shortcut_capture_count >= 2) {
                CommitShortcutCapture();
            } else {
                g_shortcut_capture_deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(800);
            }
            return true;
        }
        return false;
    }
    if (g_capture_action == kAssignControllerCaptureAction) {
        if (event->type == SDL_KEYDOWN && event->key.repeat == 0 && event->key.keysym.scancode == SDL_SCANCODE_ESCAPE) {
            g_capture_finished = true;
            return true;
        }
        if (event->type == SDL_CONTROLLERBUTTONDOWN &&
            dkr::runtime::platform::assign_controller(LibraryCapturePlayer(), event->cbutton.which)) {
            SaveSettings();
            g_capture_finished = true;
            return true;
        }
        if (event->type == SDL_JOYBUTTONDOWN &&
            dkr::runtime::platform::begin_controller_mapping(event->jbutton.which, LibraryCapturePlayer())) {
            g_capture_finished = true;
            g_controller_mapping_popup_pending = true;
            g_controller_mapping_completion_saved = false;
            return true;
        }
        return false;
    }
    using dkr::runtime::input::Action;
    const auto action = static_cast<Action>(g_capture_action);
    if (event->type == SDL_KEYDOWN && event->key.repeat == 0) {
        if (event->key.keysym.scancode == SDL_SCANCODE_ESCAPE) {
            g_capture_finished = true;
            return true;
        }
        if (g_capture_device == CaptureDevice::Keyboard) {
            dkr::runtime::input::set_keyboard_binding(LibraryCapturePlayer(), action,
                                                      static_cast<int>(event->key.keysym.scancode));
            SaveSettings();
            g_capture_finished = true;
            return true;
        }
    }
    if (g_capture_device == CaptureDevice::Controller && event->type == SDL_CONTROLLERBUTTONDOWN &&
        event->cbutton.which == dkr::runtime::platform::controller_instance_for_player(LibraryCapturePlayer())) {
        const int source = dkr::runtime::input::encode_controller_button(event->cbutton.button);
        if (g_capture_secondary_controller) {
            dkr::runtime::input::set_secondary_controller_binding(LibraryCapturePlayer(), action, source);
        } else {
            dkr::runtime::input::set_controller_binding(LibraryCapturePlayer(), action, source);
        }
        SaveSettings();
        g_capture_finished = true;
        return true;
    }
    if (g_capture_device == CaptureDevice::Controller && event->type == SDL_CONTROLLERAXISMOTION &&
        event->caxis.which == dkr::runtime::platform::controller_instance_for_player(LibraryCapturePlayer()) &&
        std::abs(event->caxis.value) >= 20000) {
        const int source = dkr::runtime::input::encode_controller_axis(event->caxis.axis, event->caxis.value > 0);
        if (g_capture_secondary_controller) {
            dkr::runtime::input::set_secondary_controller_binding(LibraryCapturePlayer(), action, source);
        } else {
            dkr::runtime::input::set_controller_binding(LibraryCapturePlayer(), action, source);
        }
        SaveSettings();
        g_capture_finished = true;
        return true;
    }
    return false;
}

#include "library_ui/motion_ui.inl"

#include "library_ui/shared_page_ui.inl"

void DrawOverlayContent(float content_width) {
    LauncherContentEnter content_enter([] { return g_overlay_page.load(); });
    DrawSharedUiPage(content_width, g_overlay_page.load(), true);
}

} // namespace

void dkr::runtime::ui::request_text_keyboard(const char* heading, const std::string& value, std::size_t capacity,
                                             std::function<void(const std::string&)> accept, bool allow_empty,
                                             std::function<void()> cancel) {
    if (text_keyboard_open())
        return;
    RequestCustomTextKeyboard(heading, value, capacity, std::move(accept), allow_empty, false,
                              [cancel = std::move(cancel)](const std::string&) {
                                  if (cancel)
                                      cancel();
                              });
}

void dkr::runtime::ui::draw_text_keyboard() {
    DrawTextEntryKeyboard();
}

bool dkr::runtime::ui::text_keyboard_open() {
    // Keep the closing press from also navigating Back in the underlying editor.
    return g_text_entry_target != TextEntryTarget::None || g_text_entry_frame == ImGui::GetFrameCount();
}

void dkr::runtime::ui::shutdown_dialog_jobs() {
    g_dialog_jobs.close();
    if (g_texture_import_worker.joinable()) {
        g_texture_import_worker.request_stop();
        g_texture_import_worker.join();
    }
}

void dkr::runtime::ui::configure(const std::filesystem::path& config_directory, bool lab_test) {
    g_dialog_jobs.reopen();
    LibraryNavigationCheckLauncherInit(config_directory);
    g_config_directory = config_directory;
    dkr::runtime::achievements::configure(config_directory);
#if defined(__ANDROID__) || defined(DKR_IOS)
    dkr::runtime::mobile::configure(config_directory);
#endif
    // Resolve only beside this executable, never from a mod or the CWD.
    std::filesystem::path mod_worker;
#if defined(__ANDROID__)
    if (const char* directory = std::getenv("DKR_ANDROID_NATIVE_LIBS")) {
        const auto candidate = std::filesystem::path(directory) / "libDKR-R-ModWorker.so";
        std::error_code error;
        if (candidate.is_absolute() && std::filesystem::is_regular_file(candidate, error))
            mod_worker = candidate;
    }
#else
    if (char* base = SDL_GetBasePath()) {
        std::filesystem::path executable_directory = std::filesystem::u8path(base);
        SDL_free(base);
        // SDL returns a trailing separator. Remove it before parent_path(),
        // otherwise an AppImage's usr/bin/ parent is still usr/bin, not usr.
        if (executable_directory.filename().empty())
            executable_directory = executable_directory.parent_path();
#if defined(_WIN32)
        if (!dkr::runtime::portable::application_directory().empty())
            executable_directory = dkr::runtime::portable::application_directory();
        constexpr const char* worker_name = "DKR-R-ModWorker.exe";
#else
        constexpr const char* worker_name = "DKR-R-ModWorker";
#endif
        for (const auto& parent : {executable_directory, executable_directory.parent_path()}) {
            const auto candidate = parent / "libexec" / "dkr-r" / worker_name;
            std::error_code error;
            if (std::filesystem::is_regular_file(candidate, error)) {
                // Online mod storage checks reject any link component (the
                // .app's Resources/libexec, a clone under a symlinked folder).
                const auto resolved = std::filesystem::weakly_canonical(candidate, error);
                mod_worker = error ? candidate : resolved;
                break;
            }
        }
    }
#endif
    g_legacy_imports.configure(config_directory / "mods" / "legacy", mod_worker);
    g_code_library.configure(config_directory / "mods" / "custom-magic-codes", DKR_RELEASE_VERSION);
    g_vehicle_library.configure(config_directory / "mods" / "vehicles");
#if defined(_WIN32)
    constexpr const char* update_helper_name = "DKR-R-Updater.exe";
#else
    constexpr const char* update_helper_name = "DKR-R-Updater";
#endif
    if (!lab_test)
        dkr::updates::configure(config_directory, dkr::runtime::portable::application_directory(),
                                mod_worker.parent_path() / update_helper_name, DKR_RELEASE_VERSION);
    shutdown_online_mods();
    if (!lab_test) {
        g_online_mod_settings = {config_directory / "online-mods", mod_worker, {}};
        g_online_mod_link =
            std::make_unique<dkr::runtime::netplay::DirectModSyncLink>(dkr::runtime::netplay::session());
        g_online_mod_sync = std::make_unique<dkr::mods::online::ModSync>(*g_online_mod_link);
        dkr::online_stability::bind_mod_sync(g_online_mod_link.get(), &dkr::runtime::netplay::session());
    }
    dkr::runtime::hud::configure(config_directory);
    // Checksum repair is explicit; never bless unknown payload damage at startup.
    dkr::runtime::magic_codes::configure(config_directory);
    dkr::runtime::texture_packs::configure(config_directory);
    dkr::runtime::netplay::session().configure_artifact_directory(config_directory / "netplay" / "replays");
    RefreshCrtFilters();
    LoadSettings();
    if (trial::exporting_video() && !dkr::runtime::software_renderer::accurate_required()) {
        using namespace ultramodern::renderer;
        auto graphics = get_graphics_config();
        graphics.rr_option = RefreshRate::Manual;
        graphics.rr_manual_value = 60;
        dkr::runtime::enhancements::set_texture_lod_bias_hundredths(0);
        dkr::runtime::enhancements::set_generated_mipmaps_requested(true);
        dkr::runtime::enhancements::set_anisotropy_level(16);
        dkr::runtime::enhancements::set_presentation_profile(dkr::runtime::enhancements::PresentationProfile::Modern);
        dkr::display::preference.aspect = dkr::display::Aspect::Wide;
        dkr::display::preference.height = 0;
        dkr::display::publish();
        set_graphics_config(graphics);
    }
    if (!g_shared_online_policy_loaded)
        g_online_save_seed_mode = int(dkr::runtime::saves::OnlineSaveSeedMode::ContinuePreviousSession);
    if (lab_test) {
        LoadCameraTuning();
        return;
    }
    dkr::store::installations().configure(g_config_directory, DKR_RELEASE_VERSION, mod_worker);
    dkr::store::service().configure(g_config_directory, DKR_RELEASE_VERSION);
    dkr::online::configure(g_config_directory);
    LoadCameraTuning();
    dkr::runtime::netplay::friend_service().configure(config_directory, g_online_player_name);
    const std::string profile_name = dkr::runtime::netplay::friend_service().display_name();
    const auto copy_profile_name = [&](char* destination, std::size_t capacity) {
        const std::size_t length = std::min(profile_name.size(), capacity - 1U);
        std::memcpy(destination, profile_name.data(), length);
        destination[length] = '\0';
    };
    copy_profile_name(g_online_profile_name, sizeof(g_online_profile_name));
    copy_profile_name(g_online_player_name, sizeof(g_online_player_name));
    if (!g_crt_filters.empty()) {
        g_crt_filter_index = std::clamp(g_crt_filter_index, 0, static_cast<int>(g_crt_filters.size()) - 1);
    }
}

void dkr::runtime::ui::persist_settings() {
    SaveSettings();
}

bool dkr::runtime::ui::self_test_settings(const std::filesystem::path& directory) {
    g_config_directory = directory;
    LoadSettings();
    SaveSettings();
    std::error_code error;
    return std::filesystem::is_regular_file(SettingsPath(), error);
}

void dkr::runtime::ui::persist_graphics_api_fallback() {
    GraphicsConfig config = ultramodern::renderer::get_graphics_config();
    config.api_option = GraphicsApi::Auto;
    ultramodern::renderer::set_graphics_config(config);
    SaveSettings();
    std::fprintf(stderr, "[boot][settings] unavailable graphics API recovered to Automatic\n");
}

namespace {
using TransitionFrame = std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)>;
TransitionFrame run_return_frame(nullptr, SDL_FreeSurface);
bool run_return_cover_shown = false;

TransitionFrame CaptureTransitionFrame(SDL_Renderer* renderer) {
    TransitionFrame frame(nullptr, SDL_FreeSurface);
    int width = 0, height = 0;
    if (!SDL_GetRendererOutputSize(renderer, &width, &height) && width > 0 && width <= 8192 && height > 0 &&
        height <= 4320) {
        frame.reset(SDL_CreateRGBSurfaceWithFormat(0, width, height, 32, SDL_PIXELFORMAT_RGBA32));
        if (frame && SDL_RenderReadPixels(renderer, nullptr, SDL_PIXELFORMAT_RGBA32, frame->pixels, frame->pitch))
            frame.reset();
    }
    return frame;
}
} // namespace

void dkr::runtime::ui::show_run_return_cover(bool force) {
    if (!run_return_cover_shown && run_return_frame && (force || trial::launcher_return_opacity() >= 1.F)) {
        dkr::runtime::platform::show_startup_cover(run_return_frame.get(), true);
        run_return_cover_shown = true;
    }
}

dkr::runtime::ui::StartupResult dkr::runtime::ui::run_startup_screen(SDL_Window* window,
                                                                     const std::filesystem::path& preselected_rom,
                                                                     bool software_failure_recovery) {
    const bool returning_to_lab = !g_lab_test_file.empty();
    bool awaiting_lab_access = returning_to_lab;
    FinishLabTest();
    graphics_check::use_once(graphics_check::GraphicsApi::Auto);
    auto last_graphics_config = graphics_check::requested_api();
    if constexpr (graphics_check::desktop)
        g_graphics_check.request(last_graphics_config, software_failure_recovery);
    if (trial::take_restart_request() && g_previous_time_trial_request) {
        g_time_trial_request = std::exchange(g_previous_time_trial_request, std::nullopt);
    } else {
        if (g_previous_time_trial_request && g_previous_time_trial_request->mode == trial::Mode::Record) {
            ApplyReplayRetention(trial::last_result());
            g_open_speedrunning_result = true;
            if (!RunPreference(RunOption::RememberSetup))
                g_run_setup = {};
        }
        g_previous_time_trial_request.reset();
        DeleteRankedPlayback(std::exchange(g_ranked_playback_file, {}));
    }
    StartupResult result{};
    dkr::runtime::startup::prepare_launch(false, false, false);
    if (window == nullptr) {
        graphics_check::show_native_warning("The Launcher could not create a window.");
        return result;
    }
    dkr::runtime::startup_performance::mark("launcher-enter");

    // The game surface may need replacing on return. A standalone launcher
    // capture already owns its SDL window and has no game surface to retire.
    if (window == dkr::runtime::platform::sdl_window()) {
        window =
            static_cast<SDL_Window*>(dkr::runtime::platform::prepare_window_for_launcher(software_failure_recovery));
        if (!window) {
            graphics_check::show_native_warning("The Launcher could not open its window.");
            return result;
        }
    }
    SDL_SetWindowTitle(window, "DKR-R - Diddy Kong Racing Recompiled");
    const auto launcher_renderer_started_at = dkr::runtime::startup_performance::Clock::now();
    bool software_gl = false;
#if defined(__linux__) && !defined(__ANDROID__)
    SDL_Renderer* renderer = dkr::runtime::launcher::create_linux_launcher_renderer(window, software_gl);
#else
    SDL_Renderer* renderer = nullptr;
    struct ReturnFramebufferHint {
        std::optional<std::string> previous;
        bool active = false;
        void disable_acceleration() {
            const char* hint = SDL_GetHint(SDL_HINT_FRAMEBUFFER_ACCELERATION);
            if (hint)
                previous = hint;
            active = true;
            SDL_SetHintWithPriority(SDL_HINT_FRAMEBUFFER_ACCELERATION, "0", SDL_HINT_OVERRIDE);
        }
        ~ReturnFramebufferHint() {
            if (!active)
                return;
            if (previous)
                SDL_SetHintWithPriority(SDL_HINT_FRAMEBUFFER_ACCELERATION, previous->c_str(), SDL_HINT_OVERRIDE);
            else
                SDL_ResetHint(SDL_HINT_FRAMEBUFFER_ACCELERATION);
        }
    } return_framebuffer_hint;
    // An experimental return (graceful or failed) has retired both native GPU
    // owners. Do not recreate the D3D9 presentation path that an injected RTSS
    // hook crashed on in the Oct 2 host dumps. Initial startup, legacy returns
    // and RT64 settings are unaffected.
    if (!software_failure_recovery) {
        renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    }
#if defined(_WIN32)
    else {
        // Select D3D11 explicitly on the FRESH return window, never D3D9.
        // Passing -1 for software is not enough: SDL may accelerate its window
        // framebuffer internally with the same D3D9 path that crashed before.
        for (int driver = 0; driver < SDL_GetNumRenderDrivers(); ++driver) {
            SDL_RendererInfo info{};
            if (SDL_GetRenderDriverInfo(driver, &info) == 0 && info.name &&
                std::string_view(info.name) == "direct3d11") {
                renderer = SDL_CreateRenderer(window, driver, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
                break;
            }
        }
    }
#endif
    if (renderer == nullptr) {
        // Retain the hint through resize and renderer destruction, not just
        // initial creation: SDL can recreate its framebuffer after a resize.
        if (software_failure_recovery)
            return_framebuffer_hint.disable_acceleration();
        renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
        // The software window surface is created on first drawing, not
        // necessarily in CreateRenderer. Materialize it under the GDI hint.
        if (renderer && software_failure_recovery)
            SDL_GetWindowSurface(window);
    }
#endif
    dkr::runtime::startup_performance::report("launcher-renderer-create", launcher_renderer_started_at);
    if (renderer == nullptr) {
        std::fprintf(stderr, "[boot][launcher] SDL renderer failed: %s\n", SDL_GetError());
        graphics_check::show_native_warning(std::string("The Launcher could not start its graphics renderer.\n") +
                                            SDL_GetError());
        return result;
    }
#if defined(__APPLE__)
    // Also restore stacking when returning from the game to an existing
    // launcher view. Non-Metal fallback renderers do not have a Metal layer.
    if (void* layer = SDL_RenderGetMetalLayer(renderer)) {
        SDL_SysWMinfo info{};
        SDL_VERSION(&info.version);
        if (SDL_GetWindowWMInfo(window, &info)) {
#if defined(DKR_IOS)
            dkr_show_metal_layer(info.info.uikit.window, layer);
#else
            dkr_show_metal_layer(info.info.cocoa.window, layer);
#endif
        }
    }
#endif
    SDL_RendererInfo renderer_info{};
    if (SDL_GetRendererInfo(renderer, &renderer_info) == 0) {
        std::fprintf(stderr,
                     "[boot][launcher] SDL renderer=%s accelerated=%s "
                     "window-flags=0x%08X\n",
                     renderer_info.name != nullptr ? renderer_info.name : "unknown",
                     (renderer_info.flags & SDL_RENDERER_ACCELERATED) != 0 ? "yes" : "no",
                     static_cast<unsigned>(SDL_GetWindowFlags(window)));
    }
    const bool sdl_software = (renderer_info.flags & SDL_RENDERER_ACCELERATED) == 0;
    const bool cpu_rasterizer = sdl_software || software_gl;
    const bool bounded_software_return = software_failure_recovery && sdl_software;
    if (software_failure_recovery)
        std::fprintf(stderr, "[rollback][recovery] fresh launcher return renderer=%s bounded-software=%d\n",
                     renderer_info.name ? renderer_info.name : "unknown", int(bounded_software_return));

    g_rom_browser = {};
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    const auto launcher_assets_started_at = dkr::runtime::startup_performance::Clock::now();
    LoadLauncherFonts(window);
    LibraryInstallNavigationHook(false);
    ApplyStyle();
    ImGui_ImplSDL2_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer2_Init(renderer);
    dkr::store::service().gameplay(false);
    std::string cloud_sync_attempted;
    const auto request_cloud_sync = [&](bool force,
                                        dkr::cloud_saves::SyncScope scope = dkr::cloud_saves::SyncScope::All) {
        if (SharedSaveBusy())
            return false;
        const auto account = EnabledCloudSaveAccount();
        if (account.empty() || (!force && cloud_sync_attempted == account) || !RunCloudSaveSync(account, scope))
            return false;
        if (scope == dkr::cloud_saves::SyncScope::All)
            cloud_sync_attempted = account;
        return true;
    };
    bool cloud_return_pending = !preselected_rom.empty();
    g_mod_store_renderer = renderer;
    g_store_in_game = false;
    g_character_portrait_renderer = renderer;
    int launcher_display_refresh_rate = 60;
    const int launcher_display = SDL_GetWindowDisplayIndex(window);
    SDL_DisplayMode launcher_display_mode{};
    if (launcher_display >= 0 && SDL_GetCurrentDisplayMode(launcher_display, &launcher_display_mode) == 0 &&
        launcher_display_mode.refresh_rate > 0) {
        launcher_display_refresh_rate = std::clamp(launcher_display_mode.refresh_rate, 30, 240);
    }
    const int launcher_interactive_refresh_rate = std::min(launcher_display_refresh_rate, 60);
    const int launcher_quiet_refresh_rate =
        dkr::runtime::launcher::refresh_target(true, true, false, false, launcher_display_refresh_rate, cpu_rasterizer);
    std::fprintf(stderr,
                 "[boot][launcher] refresh targets interactive=%dHz quiet=%dHz "
                 "unfocused=10Hz hidden=event-driven\n",
                 launcher_interactive_refresh_rate, launcher_quiet_refresh_rate);

    LibraryCancelAnalogueCapture();
    dkr::launcher_themes::SystemSettings launcher_region;
    launcher_region.refresh(0.0, true, true);
    dkr::launcher_themes::ArtTexture launcher_art(renderer);
    dkr::launcher_themes::Session launcher_theme;
    launcher_theme.tick(0.0, true, true, dkr::launcher_themes::preferences, dkr::launcher_themes::local_date);
    dkr::launcher_themes::displayed = launcher_theme.theme();
    dkr::launcher_themes::next_switch = launcher_theme.next();
    LauncherBackgroundTexture launcher_background =
        LoadLauncherBackground(renderer, bounded_software_return, launcher_theme.theme());
    std::fprintf(stderr,
                 "[launcher][theme] region=%s active=%s; automatic local calendar; cached cloud tint; launcher only\n",
                 launcher_region.country().empty() ? "unspecified" : launcher_region.country().c_str(),
                 dkr::launcher_themes::Names[int(launcher_theme.theme())]);
    dkr::runtime::startup_performance::report("launcher-assets-load", launcher_assets_started_at);
    const auto launcher_animation_epoch = std::chrono::steady_clock::now();
    constexpr auto kLauncherInteractionWindow = std::chrono::milliseconds{850};
    auto launcher_last_activity = launcher_animation_epoch;
    auto launcher_controller_activity = std::chrono::steady_clock::time_point::min();
    dkr::runtime::launcher::FrameSchedule launcher_schedule;
    dkr::runtime::launcher::Profile launcher_profile;
    dkr::runtime::launcher::PanelCache launcher_panel_cache;
    using LauncherProfile = dkr::runtime::launcher::Profile;
    LauncherDrawProfileRange background_profile{renderer, &launcher_profile, LauncherProfile::Background};
    LauncherDrawProfileRange underlay_profile{renderer, &launcher_profile, LauncherProfile::Underlay};
    auto launcher_previous_frame = launcher_animation_epoch;
    double launcher_background_scroll = 0.0;
    std::uint64_t launcher_rendered_frames = 0U;
    std::uint64_t launcher_interactive_frames = 0U;
    std::uint64_t launcher_quiet_frames = 0U;
    std::uint64_t launcher_unfocused_frames = 0U;
    std::uint64_t launcher_hidden_wakes = 0U;
    std::uint64_t launcher_total_vertices = 0U;
    std::uint64_t launcher_total_indices = 0U;
    std::uint64_t launcher_peak_vertices = 0U;
    std::uint64_t launcher_ui_build_microseconds = 0U;
    std::uint64_t launcher_present_microseconds = 0U;
    auto launcher_recovery_reported_at = launcher_animation_epoch;
    std::uint64_t launcher_recovery_reported_frames = 0U;
    std::uint64_t launcher_recovery_reported_present_us = 0U;

    dkr::cmc_lab::TestRunner cmc_test;
    dkr::lab_ui::modal_renderer = BeginPaddockModalWindow;
    dkr::lab_ui::draw_tab = [](const char* label, bool active, float width, float height) {
        const auto press = PaddockBeginPress(label, {width, height});
        auto* draw = ImGui::GetWindowDrawList();
        PaddockTabPanel(draw, press, active ? 1.F : 0.F);
        const auto* end = PaddockLabelEnd(label);
        auto type = PaddockSign(height * .49F, 1.F);
        const float natural = std::max(1.F, PaddockMeasure(type, label, end));
        if (natural > width - 10.F)
            type = PaddockSign(std::max(10.F, height * .49F * (width - 10.F) / natural), 1.F);
        const float x = std::round(press.min.x + (width - PaddockMeasure(type, label, end)) * .5F);
        const float y = std::round(press.min.y + (height - type.line) * .5F);
        draw->PushClipRect(press.min, press.max, true);
        PaddockDrawRun(draw, type, {x, y + 2.F}, PaddockCol(0x031623), label, end);
        PaddockDrawRun(draw, type, {x, y}, PaddockCol(0xFFF2C8), label, end);
        draw->PopClipRect();
        PaddockEndPress(press, 12.F);
        return press.pressed;
    };
    dkr::runtime::custom_tracks::IncludedDrive included_drive;
    std::filesystem::path selected_rom;
    auto selected_revision = dkr::runtime::rom::Revision::Unsupported;
    g_mod_browser_revision = 0;
    std::filesystem::path online_manifest_rom;
    std::filesystem::path host_sync_rom;
    dkr::runtime::rom::Identity online_manifest_identity{};
    std::optional<dkr::runtime::netplay::CompatibilityManifest> online_manifest;
    std::string rom_status = kRomChoosePrompt;
    bool rom_ready = false;
    const auto rom_catalog_started_at = dkr::runtime::startup_performance::Clock::now();
    std::vector<RomCatalogEntry> rom_catalog = LoadRomCatalog();
#if defined(DKR_IOS)
    AddDocumentsRomsToCatalog(rom_catalog);
#endif
    dkr::runtime::startup_performance::report("rom-catalog-load", rom_catalog_started_at);
    std::optional<std::filesystem::path> initial_rom =
        !preselected_rom.empty() ? std::optional<std::filesystem::path>{preselected_rom} : LoadLastRom();
    if (initial_rom && IsInternalRomCachePath(*initial_rom)) {
        const auto cached = dkr::runtime::rom::inspect(*initial_rom);
        initial_rom.reset();
        if (dkr::runtime::rom::is_temporarily_disabled(cached.revision)) {
            SaveLastRom({});
            rom_status = dkr::runtime::rom::describe(cached);
        } else if (cached.supported()) {
            for (const auto& entry : rom_catalog) {
                const auto imported = dkr::runtime::rom::inspect(entry.path);
                if (imported.supported() && imported.canonical_xxh3 == cached.canonical_xxh3) {
                    initial_rom = entry.path;
                    break;
                }
            }
        }
    }
    if (initial_rom.has_value()) {
        std::string error;
        dkr::runtime::rom::Identity identity{};
        if (dkr::runtime::ValidateRomForLauncher(*initial_rom, identity, error)) {
            CommitRomSelection(*initial_rom, identity, selected_rom, rom_catalog, rom_status, selected_revision);
            rom_ready = true;
        } else if (dkr::runtime::rom::is_temporarily_disabled(identity.revision)) {
            SaveLastRom({});
            rom_status = error;
        } else {
            rom_status = "Couldn't find the previous ROM. Choose it again.";
        }
    }
    if (!rom_ready && !rom_catalog.empty()) {
        const RomCatalogEntry fallback = rom_catalog.front();
        rom_ready = SelectCatalogRom(fallback, selected_rom, rom_catalog, rom_status, selected_revision);
    }

    int page = 0;
    if (!dkr::runtime::time_trial::last_result().message.empty())
        page = dkr::library_ui::LeaderboardsPage;
    if (returning_to_lab) {
        page = kPageModsHacks;
        g_mods_page.entry_section = kModsSectionTrackLab;
        dkr::store::service().refresh_track_lab_access(true);
    }
    int last_rendered_page = -1;
    int sidebar_selection = 0;
    bool focus_content = true;
    bool running = true;
    dkr::library_ui::AutomaticStart automatic_start(
        !returning_to_lab && dkr::library_ui::skip_launcher && !LibraryStartupCheckEnabled() && !g_online_launch_host &&
            g_online_launch_code.empty(),
        dkr::library_ui::startup_screen_seen, !preselected_rom.empty(), software_failure_recovery);
    dkr::library_ui::LauncherFade launch_fade;
    TransitionFrame trial_handoff_image(nullptr, SDL_FreeSurface);
    TransitionFrame next_return_frame(nullptr, SDL_FreeSurface);
    bool return_frame_captured = false;
    std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> return_fade(
        run_return_cover_shown && run_return_frame ? SDL_CreateTextureFromSurface(renderer, run_return_frame.get())
                                                   : nullptr,
        SDL_DestroyTexture);
    if (return_fade)
        SDL_SetTextureBlendMode(return_fade.get(), SDL_BLENDMODE_BLEND);
    run_return_frame.reset();
    run_return_cover_shown = false;
    double return_fade_started = -1;
    dkr::library_ui::runtime_intro.clear();
    bool online_start_pending = false;
    bool launch_requested = false;
    std::filesystem::path mod_launch_rom;
    const auto lab_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(12);
    const auto lab_verified = [] {
        // The offline workspace never supplies an account ID or a review capability.
        if (dkr::track_lab::owns_editor("@local", 0))
            return true;
        const auto user = dkr::store::service().view();
        return dkr::store::track_lab_access(*user) && dkr::track_lab::owns_editor(user->lab.account, user->lab.session);
    };
    // Events may arrive between redraw deadlines. Retain actions until the
    // next ImGui frame consumes them, including controller modal requests.
    bool request_quit_popup = false;
    bool request_restart_popup = false;
    dkr::library_ui::invites::Inbox invites(g_config_directory);
    while (running) {
        g_legacy_imports.tick();
        const bool lobby_active = dkr::runtime::netplay::session().active();
        if (auto code = invites.receive(); !code.empty() && !lobby_active && !g_online_launch_host &&
                                           g_online_launch_code.empty() && !OnlineModSelectionLocked()) {
            dkr::runtime::ui::queue_online_launch(false, code);
            SDL_RaiseWindow(static_cast<SDL_Window*>(dkr::runtime::platform::sdl_window()));
        }
        dkr::runtime::saves::set_online_save_protection(lobby_active);
        if (cloud_return_pending) {
            using dkr::cloud_saves::SyncScope;
            if (request_cloud_sync(true, lobby_active ? SyncScope::PublishHostedOnline : SyncScope::All))
                cloud_return_pending = false;
        }
        if (g_play_offline_after_leave && !dkr::runtime::netplay::session().active()) {
            g_play_offline_after_leave = false;
            launch_requested = true;
        }
        const auto launcher_services_started = std::chrono::steady_clock::now();
        // Hash only the already-imported catalog on a worker. Applying the
        // authenticated offer still happens exclusively on this UI thread.
        using MatchingRom = std::optional<std::pair<RomCatalogEntry, dkr::runtime::rom::Identity>>;
        static std::future<MatchingRom> compatibility_scan;
        static dkr::runtime::netplay::SessionView scanned_offer;
        static std::filesystem::path scanned_selection;
        if (!dkr::store::installations().view()->busy && dkr::store::installations().view()->ready &&
            g_online_compatibility_sync_requested && !compatibility_scan.valid()) {
            g_online_compatibility_sync_requested = false;
            scanned_offer = dkr::runtime::netplay::session().view();
            scanned_selection = selected_rom;
            if (scanned_offer.state != dkr::runtime::netplay::ConnectionState::Failed ||
                !scanned_offer.compatibility_sync_offer || scanned_offer.invite.empty()) {
                g_online_action_status =
                    "The authenticated host sync offer expired. Enter the current Quick Join code again.";
            } else {
                const auto expected = *scanned_offer.compatibility_sync_offer;
                compatibility_scan = std::async(std::launch::async, [catalog = rom_catalog, expected]() -> MatchingRom {
                    for (const auto& entry : catalog) {
                        dkr::runtime::rom::Identity identity{};
                        std::string error;
                        if (!dkr::runtime::ValidateRomForLauncher(entry.path, identity, error) ||
                            !dkr::runtime::rom::supports_online_and_speedrunning(identity.revision))
                            continue;
                        const auto revision = identity.revision == dkr::runtime::rom::Revision::UsV80
                                                  ? dkr::runtime::netplay::Revision::UsV80
                                                  : dkr::runtime::netplay::Revision::UsV77;
                        if (revision == expected.revision && identity.canonical_xxh3 == expected.canonical_rom_hash)
                            return std::make_pair(entry, identity);
                    }
                    return {};
                });
                g_online_action_status = "Checking your ROM library...";
            }
        }
        if (!dkr::store::installations().view()->busy && dkr::store::installations().view()->ready &&
            compatibility_scan.valid() &&
            compatibility_scan.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            MatchingRom matching_rom;
            try {
                matching_rom = compatibility_scan.get();
            } catch (...) {
            }
            g_online_compatibility_sync_requested = false;
            auto& online = dkr::runtime::netplay::session();
            const auto failed_view = online.view();
            if (failed_view.state != dkr::runtime::netplay::ConnectionState::Failed ||
                !failed_view.compatibility_sync_offer || failed_view.invite != scanned_offer.invite ||
                selected_rom != scanned_selection ||
                dkr::runtime::netplay::manifest_hash(*failed_view.compatibility_sync_offer) !=
                    dkr::runtime::netplay::manifest_hash(*scanned_offer.compatibility_sync_offer)) {
                g_online_action_status =
                    "Host sync cancelled: the lobby offer or selected Game Pak changed during validation.";
            } else {
                const auto expected = *failed_view.compatibility_sync_offer;

                if (!matching_rom || std::ranges::none_of(rom_catalog, [&](const RomCatalogEntry& entry) {
                        return entry.key == matching_rom->first.key;
                    })) {
                    g_online_action_status =
                        "The host's ROM version isn't in your library. ROM files aren't downloaded.";
                } else {
                    const std::uint32_t previous_persistent = dkr::runtime::magic_codes::persistent_mask();
                    const std::uint32_t previous_one_shot = dkr::runtime::magic_codes::queued_one_shot_mask();
                    const auto previous_manifest = online_manifest;
                    const std::string invitation = failed_view.invite;
                    std::string sync_error;
                    if ((expected.magic_codes_hash >> 32U) != 0U) {
                        sync_error = "The host supplied an invalid Magic Code compatibility value.";
                    }
                    const std::uint32_t expected_codes = static_cast<std::uint32_t>(expected.magic_codes_hash);

                    bool applied = sync_error.empty();
                    if (applied) {
                        dkr::runtime::magic_codes::set_persistent_mask(
                            expected_codes & dkr::runtime::magic_codes::kPersistentMagicCodeMask);
                    }
                    if (applied) {
                        applied = dkr::runtime::magic_codes::set_queued_one_shot_mask(
                            expected_codes & dkr::runtime::magic_codes::kOneShotMagicCodeMask, sync_error);
                    }
                    if (applied) {
                        auto candidate = BuildNetplayManifest(matching_rom->second);
                        const std::string remaining = dkr::runtime::netplay::session_content_sync_incompatibility(
                            expected, candidate, !expected.mod_manifest_hash.empty());
                        if (!remaining.empty()) {
                            sync_error = "The host also differs in a setting that cannot be changed safely: " +
                                         dkr::runtime::netplay::online_failure_display_message(remaining);
                            applied = false;
                        } else {
                            online.disconnect("Applying the authenticated host compatibility offer.");
                            online.configure_manifest(candidate);
#if defined(DKR_EXPERIMENTAL_RACE_TEST)
                            online.enable_owned_backend(
                                dkr::runtime::netplay::experimental::runtime_available(matching_rom->second.revision));
#endif
                            std::vector<std::uint8_t> canonical_save;
                            std::string save_error;
                            dkr::runtime::saves::canonical_adventure_bytes(canonical_save, save_error);
                            online.configure_session_save(std::move(canonical_save),
                                                          dkr::runtime::saves::install_synchronized_online_adventure);
                            host_sync_rom = matching_rom->first.path;
                            online_manifest_rom = host_sync_rom;
                            online_manifest_identity = matching_rom->second;
                            online_manifest = candidate;
                            const bool friend_context =
                                g_joining_friend_invite && g_joining_friend_invite->lobby_code == invitation &&
                                g_joining_friend_invite->expires_unix > static_cast<std::uint64_t>(std::time(nullptr));
                            ConfigurePartyJoin();
                            const bool joined =
                                friend_context
                                    ? online.join_friend_invite(invitation, g_online_player_name,
                                                                g_joining_friend_invite->admission, sync_error)
                                    : online.join(invitation, g_online_player_name, sync_error);
                            if (!joined) {
                                applied = false;
                            }
                        }
                    }

                    if (!applied) {
                        online.disconnect("The one-click compatibility sync was rolled back safely.");
                        dkr::runtime::magic_codes::set_persistent_mask(previous_persistent);
                        std::string restore_error;
                        dkr::runtime::magic_codes::set_queued_one_shot_mask(previous_one_shot, restore_error);
                        host_sync_rom.clear();
                        online_manifest_rom = selected_rom;
                        online_manifest_identity =
                            rom_ready ? dkr::runtime::rom::inspect(selected_rom) : dkr::runtime::rom::Identity{};
                        online_manifest = previous_manifest;
                        if (previous_manifest) {
                            online.configure_manifest(*previous_manifest);
                        }
                        SaveSettings();
                        g_online_action_status = "One-click host sync made no lasting changes: " +
                                                 (sync_error.empty() ? "the retry could not be started." : sync_error);
                    } else {
                        SaveSettings();
                        g_online_failure_modal_active = false;
                        g_online_action_status = "Host settings matched. Reconnecting...";
                    }
                }
            }
        }
        if (!host_sync_rom.empty() && !dkr::runtime::netplay::session().active()) {
            host_sync_rom.clear();
            online_manifest.reset();
        }
        const auto& online_rom = host_sync_rom.empty() ? selected_rom : host_sync_rom;
        if (online_rom != online_manifest_rom) {
            online_manifest_identity = dkr::runtime::rom::inspect(online_rom);
            online_manifest_rom = online_rom;
            online_manifest.reset();
        }
        const bool online_rom_ready =
            rom_ready && dkr::runtime::rom::supports_online_and_speedrunning(online_manifest_identity.revision);
        // Selecting a ROM is not the only thing that changes compatibility.
        // Rebuild an OFFLINE manifest after Magic Code edits; a live lobby's
        // accepted manifest must remain immutable through launch and play.
        if (online_manifest && dkr::runtime::magic_codes::magic_code_manifest_needs_refresh(
                                   dkr::runtime::netplay::session().active(), online_manifest->magic_codes_hash,
                                   dkr::runtime::magic_codes::selected_mask())) {
            online_manifest.reset();
        }
        // ROM revision is game-core data, not frontend ownership. Keep this
        // launcher, its window, input routing and online session alive for
        // every supported revision; the matching game engine is selected only
        // after the player explicitly starts the game.
#if defined(DKR_EXPERIMENTAL_RACE_TEST)
        if (online_rom_ready &&
            dkr::runtime::netplay::session().view().state == dkr::runtime::netplay::ConnectionState::Offline)
            dkr::runtime::netplay::session().enable_owned_backend(
                dkr::runtime::netplay::experimental::runtime_available(online_manifest_identity.revision));
#endif
        if (online_rom_ready && !online_manifest &&
            dkr::runtime::netplay::session().view().state == dkr::runtime::netplay::ConnectionState::Offline) {
            const auto candidate = BuildNetplayManifest(online_manifest_identity);
            if (!online_manifest || *online_manifest != candidate) {
                dkr::runtime::netplay::session().configure_manifest(candidate);
                std::vector<std::uint8_t> canonical_save;
                std::string save_error;
                dkr::runtime::saves::canonical_adventure_bytes(canonical_save, save_error);
                dkr::runtime::netplay::session().configure_session_save(
                    std::move(canonical_save), dkr::runtime::saves::install_synchronized_online_adventure);
                online_manifest = candidate;
            }
        }
        PumpDirectSessionIfDue();
        PumpFriendPresence();
        g_online_mod_selected_rom = online_rom_ready ? online_rom : std::filesystem::path{};
        g_online_mod_identity = online_rom_ready ? online_manifest_identity : dkr::runtime::rom::Identity{};
        PumpOnlineMods();
        PumpInviteLauncher(online_rom_ready, online_rom_ready && online_manifest.has_value());
        if (online_rom_ready && !online_start_pending && !SharedSaveBusy() &&
            dkr::runtime::netplay::session().consume_launch_request()) {
            dkr::runtime::startup_performance::mark("launcher-online-launch-requested");
            online_start_pending = true;
        }
        if (online_start_pending && !dkr::runtime::netplay::session().active()) {
            online_start_pending = false;
            launch_fade.clear();
        }
        if constexpr (graphics_check::desktop) {
            const auto requested = graphics_check::requested_api();
            if (requested != last_graphics_config && !g_graphics_check.software_install_active()) {
                last_graphics_config = requested;
                g_graphics_check.request(requested);
            }
            g_graphics_check.poll();
        }
        const auto graphics_status = g_graphics_check.result().status;
        const bool graphics_ready = !graphics_check::desktop || graphics_status == graphics_check::Status::Ready;
        const bool graphics_pending = graphics_check::desktop && graphics_status == graphics_check::Status::Checking;
        const auto report_graphics_block = [&] {
            RequestGraphicsCompatibilityWarning();
            std::fprintf(stderr, "[graphics][check] launch blocked\n");
            launch_fade.clear();
        };
        if (online_start_pending && !graphics_ready && !graphics_pending) {
            online_start_pending = false;
            dkr::runtime::netplay::session().fail_runtime_start("Graphics compatibility check failed on this device.");
            report_graphics_block();
        }
        if (online_start_pending && graphics_ready && launch_fade.started() && launch_fade.finished(PaddockClock())) {
            result.start_game = true;
            result.rom_path = online_rom;
            dkr::library_ui::runtime_intro.begin(true, launcher_theme.seconds());
            running = false;
            continue;
        }
        constexpr int launcher_page_count = kMenuPageCount;
        constexpr int launcher_sidebar_count = kMenuPageCount + 3;
        if (!dkr::library_ui::is_content_page(page)) {
            page = kPagePlay;
        }
        const auto launcher_events_started = std::chrono::steady_clock::now();
        launcher_profile.add(LauncherProfile::Services, launcher_services_started, launcher_events_started);
        dkr::runtime::platform::pump_input_backend_events();
        SDL_Event event{};
        const auto process_launcher_event = [&](SDL_Event& event) {
#if defined(__ANDROID__) || defined(DKR_IOS)
            if (dkr::runtime::mobile::event(event, false)) {
                launcher_last_activity = std::chrono::steady_clock::now();
                return;
            }
#endif
            const bool input_activity =
                event.type == SDL_MOUSEMOTION || event.type == SDL_MOUSEBUTTONDOWN || event.type == SDL_MOUSEBUTTONUP ||
                event.type == SDL_MOUSEWHEEL || event.type == SDL_KEYDOWN || event.type == SDL_KEYUP ||
                event.type == SDL_TEXTINPUT ||
                (event.type == SDL_CONTROLLERAXISMOTION && std::abs(static_cast<int>(event.caxis.value)) >= 8192) ||
                event.type == SDL_CONTROLLERBUTTONDOWN || event.type == SDL_CONTROLLERBUTTONUP ||
                (event.type == SDL_WINDOWEVENT &&
                 (event.window.event == SDL_WINDOWEVENT_FOCUS_GAINED ||
                  event.window.event == SDL_WINDOWEVENT_RESTORED || event.window.event == SDL_WINDOWEVENT_SHOWN ||
                  event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED));
            if (input_activity) {
                launcher_last_activity = std::chrono::steady_clock::now();
                if (event.type == SDL_CONTROLLERAXISMOTION || event.type == SDL_CONTROLLERBUTTONDOWN ||
                    event.type == SDL_CONTROLLERBUTTONUP) {
                    launcher_controller_activity = launcher_last_activity;
                }
            }
            dkr::runtime::platform::update_fullscreen_cursor(&event);
            ImGui_ImplSDL2_ProcessEvent(&event);
            if (dkr::runtime::invites::dialog() &&
                (event.type == SDL_KEYDOWN || event.type == SDL_KEYUP || event.type == SDL_TEXTINPUT ||
                 event.type == SDL_MOUSEMOTION || event.type == SDL_MOUSEBUTTONDOWN ||
                 event.type == SDL_MOUSEBUTTONUP || event.type == SDL_MOUSEWHEEL ||
                 event.type == SDL_CONTROLLERBUTTONDOWN || event.type == SDL_CONTROLLERBUTTONUP ||
                 event.type == SDL_CONTROLLERAXISMOTION)) {
                if ((event.type == SDL_KEYDOWN && !event.key.repeat &&
                     event.key.keysym.scancode == SDL_SCANCODE_ESCAPE) ||
                    (event.type == SDL_CONTROLLERBUTTONDOWN && event.cbutton.button == SDL_CONTROLLER_BUTTON_B))
                    dkr::runtime::invites::cancel_dialog();
                return;
            }
            if (HandleInputCaptureEvent(&event)) {
                return;
            }
            if ((dkr::track_lab::editing() || g_cmc_lab_open) && !automatic_start.active() && !online_start_pending) {
                if (dkr::track_lab::editing() &&
                    (event.type == SDL_CONTROLLERDEVICEREMOVED ||
                     (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_FOCUS_LOST)))
                    dkr::track_lab::interrupt();
                if (event.type == SDL_QUIT ||
                    (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_CLOSE))
                    running = false;
                dkr::runtime::platform::handle_window_shortcut(&event, false);
                return;
            }
            LibrarySidebarEvent(event);
            if (dkr::runtime::platform::handle_window_shortcut(&event, false)) {
                return;
            }
            if ((automatic_start.active() || online_start_pending || (g_time_trial_request && launch_fade.started())) &&
                HandleLaunchCancel(event))
                return;
            if ((automatic_start.active() || online_start_pending) &&
                (event.type == SDL_KEYDOWN || event.type == SDL_CONTROLLERBUTTONDOWN))
                return;
            if (event.type == SDL_QUIT ||
                (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_CLOSE)) {
                running = false;
            }
            const bool code_keyboard_visible = g_online_code_keyboard_visible.load(std::memory_order_acquire);
            if (code_keyboard_visible &&
                ((event.type == SDL_KEYDOWN && event.key.repeat == 0 &&
                  event.key.keysym.scancode == SDL_SCANCODE_ESCAPE) ||
                 (event.type == SDL_CONTROLLERBUTTONDOWN && event.cbutton.button == SDL_CONTROLLER_BUTTON_B))) {
                g_online_code_keyboard_cancel_requested.store(true, std::memory_order_release);
                return;
            }
            if (dkr::runtime::hud::editor::active() &&
                (event.type == SDL_CONTROLLERDEVICEREMOVED ||
                 (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_FOCUS_LOST)))
                dkr::runtime::hud::editor::interrupt_move();
            if (event.type == SDL_CONTROLLERBUTTONDOWN && !dkr::runtime::hud::editor::active()) {
                if (!g_rom_browser.open && !code_keyboard_visible && event.cbutton.button == SDL_CONTROLLER_BUTTON_A &&
                    sidebar_selection >= launcher_page_count) {
                    if (dkr::library_ui::sidebar_input_blocked.load())
                        return;
                    if (sidebar_selection == dkr::library_ui::SidebarToggle)
                        dkr::library_ui::sidebar_toggle_requested.store(true);
                    else if (sidebar_selection == launcher_page_count) {
                        request_restart_popup = true;
                    } else {
                        request_quit_popup = true;
                    }
                } else if (!g_rom_browser.open && page == kPagePlay && !player_page::open && rom_ready &&
                           event.cbutton.button == SDL_CONTROLLER_BUTTON_START && !LibrarySidebarInputBlocked()) {
                    launch_requested = true;
                }
            }
        };
        while (SDL_PollEvent(&event) != 0) {
            process_launcher_event(event);
        }
        dkr::runtime::platform::update_fullscreen_cursor();
        launcher_profile.add(LauncherProfile::Events, launcher_events_started, std::chrono::steady_clock::now());
        if (!running)
            break;

        bool draw_launcher_corners = false;
        const Uint32 launcher_window_flags = SDL_GetWindowFlags(window);
        const bool launcher_window_visible = (launcher_window_flags & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED)) == 0U;
        const bool launcher_window_focused =
            launcher_window_visible && (launcher_window_flags & SDL_WINDOW_INPUT_FOCUS) != 0U;
        const auto animation_now = std::chrono::steady_clock::now();
        g_launcher_animation_seconds = std::chrono::duration<double>(animation_now - launcher_animation_epoch).count();
        constexpr double kBackgroundScrollPixelsPerSecond = 12.5;
        launcher_region.refresh(g_launcher_animation_seconds, launcher_window_visible, launcher_window_focused);
        if (launcher_theme.tick(g_launcher_animation_seconds, launcher_window_visible, launcher_window_focused,
                                dkr::launcher_themes::preferences, dkr::launcher_themes::local_date)) {
            auto next_background = LoadLauncherBackground(renderer, bounded_software_return, launcher_theme.theme());
            if (!next_background.texture) {
                ReleaseLauncherBackground(next_background);
                next_background = LoadLauncherBackground(renderer, bounded_software_return);
            }
            ReleaseLauncherBackground(launcher_background);
            launcher_background = next_background;
            std::fprintf(stderr, "[launcher][theme] active=%s; cached cloud tint; launcher only\n",
                         dkr::launcher_themes::Names[int(launcher_theme.theme())]);
        }
        dkr::launcher_themes::displayed = launcher_theme.theme();
        dkr::launcher_themes::next_switch = launcher_theme.next();
        launcher_background_scroll = launcher_theme.seconds() * kBackgroundScrollPixelsPerSecond;

        {
            const auto preparation = g_mod_launch.snapshot();
            const bool busy = SharedSaveBusy() || dkr::crash_reports::view().consent.choice == -1 ||
                              g_legacy_imports.snapshot().busy || g_code_library.view()->busy ||
                              g_vehicle_library.view()->busy || bool(g_vehicle_library.view()->pending) ||
                              dkr::store::installations().view()->busy;
            const auto action =
                online_start_pending
                    ? dkr::library_ui::AutomaticStart::Action::None
                    : automatic_start.poll({rom_ready, dkr::runtime::netplay::session().active(), busy,
                                            preparation.modal, preparation.busy, !preparation.error.empty()});
            if (action == dkr::library_ui::AutomaticStart::Action::Start) {
                automatic_start.loading_mods(AutomaticStartHasMods());
                std::fprintf(stderr, "[launcher][automatic-start] preparing selected ROM through normal Play flow\n");
                launch_requested = true;
            } else if (action == dkr::library_ui::AutomaticStart::Action::ShowLauncher)
                launch_fade.clear();
            if (action == dkr::library_ui::AutomaticStart::Action::ShowLauncher)
                std::fprintf(stderr, "[launcher][automatic-start] showing launcher reason=%s\n",
                             !preparation.error.empty() ? "preparation-error"
                             : !rom_ready               ? "rom-selection"
                                                        : "cancel-or-recover");
        }
        if (g_time_trial_request && !graphics_ready && !graphics_pending) {
            g_time_trial_request.reset();
            DeleteRankedPlayback(std::exchange(g_ranked_playback_file, {}));
            report_graphics_block();
        }
        const bool trial_fade_finished =
            graphics_ready && g_time_trial_request && launch_fade.started() && launch_fade.finished(PaddockClock());
        const bool capture_return_frame = trial_fade_finished && !return_frame_captured;
        if (trial_fade_finished && !capture_return_frame) {
            auto trial = std::move(*g_time_trial_request);
            g_time_trial_request.reset();
            if (dkr::runtime::netplay::session().active()) {
                g_time_trial_message = "Leave your lobby to start Time Trial.";
            } else if (!online_rom_ready) {
                g_time_trial_message = "Select a US v1.0 or US v1.1 ROM in Play first.";
            } else if (const auto trial_rom = TimeTrialRom(trial, selected_rom, rom_catalog);
                       !trial_rom.empty() && LaunchTimeTrial(trial)) {
                g_time_trial_message.clear();
                result.start_game = true;
                result.rom_path = trial_rom;
                dkr::runtime::startup::prepare_launch(false, false, false, dkr::runtime::startup::Destination{});
                dkr::library_ui::runtime_intro.begin(false, launcher_theme.seconds());
                dkr::runtime::platform::show_startup_cover(trial_handoff_image.get());
                run_return_frame = std::move(next_return_frame);
                dkr::runtime::time_trial::enable_launcher_return();
                g_ranked_podium_started = -1;
                g_theatre_controls = true;
                g_theatre_inputs = RunPreference(RunOption::ReplayInputs) != 0;
                g_theatre_controller_corner = -1;
                g_theatre_activity = SDL_GetTicks64();
                std::fprintf(stderr, "[startup][time-trial] shared starting screen\n");
                g_previous_time_trial_request = std::move(trial);
                running = false;
                continue;
            }
            trial_handoff_image.reset();
            next_return_frame.reset();
            return_frame_captured = false;
            DeleteRankedPlayback(std::exchange(g_ranked_playback_file, {}));
        }
        if (dkr::track_lab::editing()) {
            dkr::store::service().refresh_track_lab_access();
            const bool online =
                online_start_pending || dkr::runtime::netplay::session().active() || OnlineModSelectionLocked();
            const auto fresh = dkr::store::service().view();
            awaiting_lab_access = awaiting_lab_access && !lab_verified() && fresh->lab_checking &&
                                  std::chrono::steady_clock::now() < lab_deadline;
            if ((!lab_verified() && !awaiting_lab_access) || online) {
                awaiting_lab_access = false;
                if (!g_lab_test_file.empty()) {
                    launch_requested = false;
                    automatic_start.cancel();
                    g_mod_launch.cancel();
                    FinishLabTest("Testing stopped. Check your account and offline status.");
                }
                dkr::track_lab::leave();
            } else if (!g_lab_test_file.empty() && !launch_requested && !automatic_start.active() &&
                       !g_mod_launch.snapshot().busy) {
                FinishLabTest("Test cancelled. Your draft is safe.");
            }
        }
        if (launch_requested && dkr::crash_reports::view().consent.choice == -1)
            launch_requested = false;
        if (launch_requested && !graphics_ready && !graphics_pending) {
            launch_requested = false;
            automatic_start.cancel();
            report_graphics_block();
        }
        if (launch_requested && graphics_ready && !DialogJobRunning()) {
            launch_requested = false;
            if (!dkr::runtime::netplay::session().active() && !OnlineModSelectionLocked() &&
                !dkr::store::installations().view()->busy && dkr::store::installations().view()->ready &&
                !g_legacy_imports.snapshot().busy && !g_code_library.view()->busy && !g_mod_launch.snapshot().modal) {
                mod_launch_rom = selected_rom;
                if (!automatic_start.active()) {
                    automatic_start.manual(AutomaticStartHasMods());
                    std::fprintf(stderr, "[startup][manual] shared starting screen\n");
                }
                request_cloud_sync(true);
                g_mod_launch.start(g_config_directory, mod_launch_rom, false);
            }
        }
        if (const auto prepared = g_mod_launch.snapshot(); prepared.modal && prepared.prepared && !prepared.busy &&
                                                           !SharedSaveBusy() && launch_fade.finished(PaddockClock())) {
            if (!graphics_ready) {
                if (!graphics_pending) {
                    g_mod_launch.dismiss();
                    automatic_start.cancel();
                    report_graphics_block();
                }
            } else if (!g_lab_test_file.empty() && !lab_verified()) {
                g_mod_launch.dismiss();
                automatic_start.cancel();
                FinishLabTest("Sign in again to resume private testing.");
                dkr::track_lab::leave();
            } else if (dkr::runtime::netplay::session().active()) {
                // Online may have begun while the launch modal owned the selection.
                g_mod_launch.dismiss();
                rom_status = "Custom launch cancelled because an online lobby became active.";
            } else {
                dkr::runtime::startup_performance::mark("launcher-local-launch-requested");
                result.start_game = true;
                result.rom_path = mod_launch_rom;
                result.mods = prepared.prepared;
                dkr::library_ui::runtime_intro.begin(false, launcher_theme.seconds(), true);
                dkr::runtime::startup::prepare_launch(
                    g_skip_intro, false,
                    dkr::runtime::custom_tracks::auto_boot_enabled() &&
                        !dkr::runtime::custom_tracks::armed_track_id().empty(),
                    static_cast<dkr::runtime::startup::Destination>(g_skip_intro_destination));
                g_mod_launch.dismiss();
                running = false;
                continue;
            }
        }

        const bool launcher_interaction_recent = animation_now - launcher_last_activity <= kLauncherInteractionWindow;
        const bool launcher_controller_recent =
            launcher_controller_activity != std::chrono::steady_clock::time_point::min() &&
            animation_now - launcher_controller_activity <= kLauncherInteractionWindow;
        const int launcher_frame_rate = dkr::runtime::launcher::refresh_target(
            launcher_window_visible, launcher_window_focused, launcher_interaction_recent, launcher_controller_recent,
            launcher_display_refresh_rate, cpu_rasterizer);
        const int launcher_wait_ms = launcher_schedule.wait_ms(animation_now, launcher_frame_rate);
        if (launcher_wait_ms > 0) {
            if (!launcher_window_visible)
                ++launcher_hidden_wakes;
            // Input interrupts the wait, not the redraw budget. Services run
            // on every wake (at most 50 ms between waits), even while hidden.
            if (SDL_WaitEventTimeout(&event, launcher_wait_ms) != 0) {
                process_launcher_event(event);
            }
            continue;
        }
        const auto launcher_frame_started = std::chrono::steady_clock::now();
        launcher_schedule.started(launcher_frame_started, launcher_frame_rate);
        if (launcher_rendered_frames > 0) {
            launcher_profile.add(LauncherProfile::Frame, launcher_previous_frame, launcher_frame_started);
        }
        launcher_previous_frame = launcher_frame_started;
        if (!launcher_window_focused && !launcher_controller_recent) {
            ++launcher_unfocused_frames;
        } else if (launcher_interaction_recent) {
            ++launcher_interactive_frames;
        } else {
            ++launcher_quiet_frames;
        }

        const auto launcher_ui_build_started = std::chrono::steady_clock::now();
        ImGui_ImplSDLRenderer2_NewFrame();
        // In the 3D editor poll the assigned controller once through the
        // launcher. A second SDL poll would also scroll the tool panels.
        const bool camera_input = dkr::track_lab::camera_input();
        if (camera_input)
            ImGui::GetIO().ConfigFlags &= ~ImGuiConfigFlags_NavEnableGamepad;
        else
            ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
        ImGui_ImplSDL2_NewFrame();
        auto& launcher_io = ImGui::GetIO();
        const ImVec2 window_points = launcher_io.DisplaySize;
        const ImVec2 device_scale = launcher_io.DisplayFramebufferScale;
#if !defined(__ANDROID__) && !defined(DKR_IOS)
        // Keep the slider stationary until release. Leave at least 1024 x 640 layout units where possible.
        if (!launcher_io.MouseDown[0] && window_points.x > 0 && window_points.y > 0) {
            const float fit = std::min(window_points.x / 1280.F, window_points.y / 800.F);
            // Per-monitor Windows returns physical pixels. Apply the larger of the
            // available-space scale and Windows preference once, never multiply them.
            const float dpi = LauncherDpiScale(window);
            const float automatic = dpi > 1.F ? std::max(fit, dpi) : fit;
            const float preferred = g_launcher_auto_scale ? automatic : g_launcher_scale_percent / 100.F;
            g_launcher_scale = std::clamp(preferred, .5F, std::clamp(fit * 1.25F, .5F, kLauncherMaxPercent / 100.F));
            if (g_launcher_scale_dirty) {
                SaveSettings();
                g_launcher_scale_dirty = false;
            }
        }
#endif
        const float zoom = g_launcher_scale;
        launcher_io.DisplaySize = {window_points.x / zoom, window_points.y / zoom};
        launcher_io.DisplayFramebufferScale = {device_scale.x * zoom, device_scale.y * zoom};
        // SDL motion and cursor polling both enqueue window coordinates.
        const auto scale_pointer = [](float factor) {
            if (factor == 1.F)
                return;
            for (auto& e : ImGui::GetCurrentContext()->InputEventsQueue) {
                if (e.Type == ImGuiInputEventType_MousePos && e.MousePos.PosX > -FLT_MAX &&
                    e.MousePos.PosY > -FLT_MAX) {
                    e.MousePos.PosX *= factor;
                    e.MousePos.PosY *= factor;
                }
            }
        };
        scale_pointer(1.F / zoom);
        ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
        dkr::runtime::platform::update_ui_gamepad_navigation(camera_input);
        if (camera_input && !launcher_window_focused)
            dkr::library_ui::navigation_connected.store(0, std::memory_order_relaxed);
        const bool editing = dkr::track_lab::editing() || g_cmc_lab_open;
        g_library_navigation[0].editor_owns_input = editing;
        if (dkr::track_lab::canvas_input())
            ImGui::GetIO().ConfigFlags &= ~ImGuiConfigFlags_NavEnableGamepad;
        ImGui::NewFrame();
        scale_pointer(zoom); // Deferred events must remain in window coordinates.
        if (const int step = LibraryTakeSidebarStep(false); step && !editing) {
            sidebar_selection = StepSidebarSelection(sidebar_selection, step);
            if (sidebar_selection < launcher_page_count) {
                page = sidebar_selection;
                focus_content = true;
            } else {
                // Restart, Exit and the navigation toggle take focus away from the page.
                ImGui::SetWindowFocus(nullptr);
            }
        }
        if (LibraryTakeContentMotion(false) && !editing)
            sidebar_selection = dkr::library_ui::sidebar_parent(page);
        int hud_viewport_width = 0;
        int hud_viewport_height = 0;
        SDL_GetWindowSize(window, &hud_viewport_width, &hud_viewport_height);
        dkr::runtime::hud::set_viewport_extent(hud_viewport_width, hud_viewport_height);
        // The opaque cloud backdrop (or opaque missing-asset fallback) covers
        // this entire undecorated window. Drawing ImGui's background underneath
        // it wastes a full software-rendered viewport every frame.
        if (!automatic_start.active() && !online_start_pending && !(g_time_trial_request && launch_fade.started()))
            dkr::library_ui::launch_cancel.reset();
        if (capture_return_frame) {
            DrawAutomaticStart(automatic_start, launcher_background, renderer, launcher_background_scroll,
                               bounded_software_return, launcher_theme.theme(), launcher_theme.seconds(), nullptr,
                               false, true);
        } else if (g_time_trial_request && launch_fade.started()) {
            dkr::mods::ModLaunchView trial_status;
            trial_status.stage = g_time_trial_request->mode == trial::Mode::Watch ? "Opening replay..."
                                 : !g_time_trial_request->ghost.empty()           ? "Loading ghost..."
                                                                                  : "Starting run...";
            if (DrawAutomaticStart(automatic_start, launcher_background, renderer, launcher_background_scroll,
                                   bounded_software_return, launcher_theme.theme(), launcher_theme.seconds(),
                                   &trial_status)) {
                g_time_trial_request.reset();
                DeleteRankedPlayback(std::exchange(g_ranked_playback_file, {}));
                launch_fade.clear();
            }
        } else if (online_start_pending && launch_fade.started()) {
            if (DrawAutomaticStart(automatic_start, launcher_background, renderer, launcher_background_scroll,
                                   bounded_software_return, launcher_theme.theme(), launcher_theme.seconds(), nullptr,
                                   true)) {
                online_start_pending = false;
                launch_fade.clear();
                dkr::runtime::netplay::session().disconnect("Game startup cancelled.");
            }
        } else if (automatic_start.active() || LibraryStartupCheckEnabled())
            DrawAutomaticStartFrame(automatic_start, launcher_background, renderer, launcher_background_scroll,
                                    bounded_software_return, launcher_theme.theme(), launcher_theme.seconds());
        else if (awaiting_lab_access) {
            BeginMainWindow("Track Lab return");
            ImGui::TextUnformatted("Checking Mod Library access...");
            ImGui::End();
        } else if (g_cmc_lab_open) {
            dkr::lab_ui::title_font = g_font_title;
            BeginMainWindow("DKR-R CMC Lab", ImGuiWindowFlags_NoBackground);
            DrawLauncherBackdrop(launcher_background, renderer, launcher_background_scroll, bounded_software_return);
            ImGui::PushFont(PaddockReading(16.F, true).font);
            if (auto report = cmc_test.poll())
                dkr::cmc_lab::report_test(*report);
            // A test starts only from this frame's explicit offline confirmation.
            const bool can_test = rom_ready && selected_rom.is_absolute() && graphics_ready &&
                                  g_config_directory.is_absolute() && !cmc_test.busy() && !DialogJobRunning() &&
                                  !g_mod_launch.snapshot().modal && !g_legacy_imports.snapshot().busy &&
                                  !g_code_library.view()->busy && g_lab_test_file.empty() && !g_time_trial_request &&
                                  !automatic_start.active() && !online_start_pending && !OnlineModSelectionLocked() &&
                                  !dkr::runtime::netplay::session().active();
            dkr::cmc_lab::set_test_available(can_test);
            const bool closed = dkr::cmc_lab::draw_editor(renderer, g_config_directory);
            if (auto request = dkr::cmc_lab::take_test_request(); request && !closed && can_test)
                cmc_test.start(g_config_directory, selected_rom, std::move(*request));
            dkr::cmc_lab::set_test_available(false);
            DrawTextEntryKeyboard();
            ImGui::PopFont();
            ImGui::End();
            if (closed) {
                g_cmc_lab_open = false;
                ReturnToLab(LabEntry::Code);
            }
        } else if (dkr::track_lab::editing() && lab_verified()) {
            BeginMainWindow("DKR-R Track Lab", ImGuiWindowFlags_NoBackground);
            DrawLauncherBackdrop(launcher_background, renderer, launcher_background_scroll, bounded_software_return);
            const bool playable =
                rom_ready && graphics_ready && !DialogJobRunning() && !g_mod_launch.snapshot().modal &&
                !g_legacy_imports.snapshot().busy && !g_code_library.view()->busy && g_lab_test_file.empty() &&
                dkr::store::installations().view()->ready && !dkr::store::installations().view()->busy &&
                !OnlineModSelectionLocked() && !dkr::runtime::netplay::session().active();
            ImGui::PushFont(PaddockReading(16.F, true).font);
            auto [file, vehicle, bundled] =
                dkr::track_lab::draw_editor(renderer, playable && !included_drive.busy(), PaddockSign(22.F).font,
                                            g_font_title, rom_ready ? selected_rom : std::filesystem::path{});
            included_drive.draw(bundled ? file : std::filesystem::path{},
                                playable && dkr::track_lab::editing() && !cmc_test.busy() && !g_time_trial_request &&
                                    !automatic_start.active() && !online_start_pending,
                                graphics_ready, g_config_directory, selected_rom,
                                dkr::mods::online::asset_revision(selected_revision), DKR_RELEASE_VERSION);
            if (bundled || included_drive.busy())
                file.clear();
            ImGui::PopFont();
            ImGui::End();
            if (!dkr::track_lab::editing())
                ReturnToLab(LabEntry::Track);
            if (!file.empty() && playable && lab_verified()) {
                std::string error;
                const auto scratch = g_config_directory / "track-lab" / "sessions" /
                                     std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
                if (!dkr::runtime::enhancements::modern_presentation_enabled()) {
                    error = "Choose Modern in Graphics before a local test.";
                } else if (dkr::runtime::custom_tracks::begin_lab_preview(file, scratch, error, vehicle)) {
                    g_lab_scratch = scratch;
                    g_lab_test_file = file;
                    launch_requested = true;
                }
                if (!launch_requested) {
                    dkr::track_lab::report_test(file, false, error);
                }
            }
        } else {
            BeginMainWindow("DKR-R Startup", ImGuiWindowFlags_NoBackground);
            if (launcher_profile.enabled())
                ImGui::GetWindowDrawList()->AddCallback(LauncherDrawProfileRange::begin, &background_profile);
            DrawLauncherBackdrop(launcher_background, renderer, launcher_background_scroll, bounded_software_return);
            dkr::launcher_themes::weather(ImGui::GetWindowDrawList(), ImGui::GetMainViewport()->Pos,
                                          ImGui::GetMainViewport()->Size, launcher_theme.theme(),
                                          launcher_theme.seconds(), dkr::launcher_themes::preferences.calendar);
            if (launcher_profile.enabled())
                ImGui::GetWindowDrawList()->AddCallback(LauncherDrawProfileRange::end, &background_profile);
            if (const int requested = std::exchange(g_page_navigation_request, -1);
                dkr::library_ui::is_content_page(requested)) {
                focus_content |= page != requested;
                page = requested;
                sidebar_selection = dkr::library_ui::sidebar_parent(page);
            }
#if defined(__ANDROID__) || defined(DKR_IOS)
            dkr::runtime::mobile::menu(page, false, request_restart_popup, request_quit_popup);
            dkr::runtime::mobile::begin_content();
            const float right_inner_width = ImGui::GetContentRegionAvail().x;
            if (page != last_rendered_page) {
                ImGui::SetScrollY(0);
                last_rendered_page = page;
            }
#else
            const MenuPanelLayout menu = CalculateMenuPanelLayout(ImGui::GetContentRegionAvail());
            const float outer_margin = menu.margin;
            const float content_height = menu.height;
            const float sidebar_width = menu.sidebar_width;
            const float content_x = menu.content_x;
            const float right_width = menu.content_width;
            const float panel_padding = menu.padding;
            const float right_inner_width = menu.inner_width;
            ImGui::SetCursorPos({outer_margin, outer_margin});
            ImGui::PushStyleColor(ImGuiCol_ChildBg, kMenuNavSurface);
            ImGui::PushStyleColor(ImGuiCol_Border, kMenuNavBorder);
            const SidebarLayout sidebar_layout = CalculateSidebarLayout(content_height, sidebar_width);
            ImGui::BeginChild("launcher-nav", {sidebar_width, content_height}, true,
                              ImGuiWindowFlags_NavFlattened | ImGuiWindowFlags_NoScrollbar |
                                  ImGuiWindowFlags_NoScrollWithMouse);
            const float nav_padding = sidebar_layout.padding;
            const float nav_inner_width = sidebar_width - nav_padding * 2.0F;
            ImGui::SetCursorPos({nav_padding, nav_padding});
            ImGui::PushTextWrapPos(sidebar_width - nav_padding);
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,
                                {ImGui::GetStyle().ItemSpacing.x, sidebar_layout.item_spacing_y});
            ImGui::BeginGroup();
            BrandBlock(nav_inner_width, sidebar_layout.logo_size);
            if (sidebar_layout.brand_gap > 0.F)
                ImGui::Dummy({0.0F, sidebar_layout.brand_gap});
            const auto sidebar_position = dkr::library_ui::sidebar_placement(
                ImGui::GetWindowSize().y, nav_padding, ImGui::GetCursorPosY(), sidebar_layout.button_height,
                sidebar_layout.item_spacing_y, sidebar_layout.action_section_gap, sidebar_layout.action_gap,
                kSidebarOrder.size() - 3);
            ImGui::SetCursorPosY(sidebar_position.navigation);
            ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true);
            ++g_race_button_sidebar;
            LibraryNavigationCheckRoute(false, page);
            if (!g_launcher_layout_root.empty())
                sidebar_selection = dkr::library_ui::sidebar_parent(page);
            if (LibraryRedirectTextures(page))
                sidebar_selection = page;
            LauncherSidebarButton("PLAY", 0, page, sidebar_selection, nav_inner_width, sidebar_layout.button_height);
            LauncherSidebarButton("DKR-R ONLINE", kPageOnlineMp, page, sidebar_selection, nav_inner_width,
                                  sidebar_layout.button_height);
            LauncherSidebarButton("MOD LIBRARY", kPageModLibrary, page, sidebar_selection, nav_inner_width,
                                  sidebar_layout.button_height);
            LauncherSidebarButton("INSTALLED MODS", kPageModsHacks, page, sidebar_selection, nav_inner_width,
                                  sidebar_layout.button_height);
            LauncherSidebarButton("GRAPHICS", kPageGraphics, page, sidebar_selection, nav_inner_width,
                                  sidebar_layout.button_height);
            LauncherSidebarButton("SOUND", kPageSound, page, sidebar_selection, nav_inner_width,
                                  sidebar_layout.button_height);
            LauncherSidebarButton("CONTROLS", kPageControls, page, sidebar_selection, nav_inner_width,
                                  sidebar_layout.button_height);
            LauncherSidebarButton("ABOUT DKR-R", kPageAbout, page, sidebar_selection, nav_inner_width,
                                  sidebar_layout.button_height);
            ImGui::SetCursorPosY(sidebar_position.actions - sidebar_layout.action_section_gap -
                                 sidebar_layout.item_spacing_y - dkr::library_ui::NavigationToggleHeight);
            DrawSidebarNavigationToggle(nav_inner_width, sidebar_selection);
            ImGui::SetCursorPosY(sidebar_position.actions - sidebar_layout.action_section_gap -
                                 sidebar_layout.item_spacing_y);
            SidebarActionGap(nav_inner_width, sidebar_layout.action_section_gap);
            ImGui::PushStyleColor(ImGuiCol_Button, sidebar_selection == launcher_page_count
                                                       ? ImVec4{1.0F, 0.58F, 0.04F, 1.0F}
                                                       : ImVec4{0.92F, 0.43F, 0.06F, 1.0F});
            if (ImGui::Button("RESTART DKR-R", {nav_inner_width, sidebar_layout.button_height})) {
                sidebar_selection = launcher_page_count;
                request_restart_popup = true;
            }
            ImGui::PopStyleColor();
            ImGui::Dummy({0.0F, sidebar_layout.action_gap});
            ImGui::PushStyleColor(ImGuiCol_Button, sidebar_selection == launcher_page_count + 1 ? kWarm : kRaceRed);
            if (ImGui::Button("EXIT DKR-R", {nav_inner_width, sidebar_layout.button_height})) {
                sidebar_selection = launcher_page_count + 1;
                request_quit_popup = true;
            }
            ImGui::PopStyleColor();
            --g_race_button_sidebar;
            ImGui::PopItemFlag();
            ImGui::EndGroup();
            ImGui::PopStyleVar();
            ImGui::PopTextWrapPos();
            ImGui::EndChild();
            ImGui::PopStyleColor(2);
            ImGui::SetCursorPos({content_x, outer_margin});
            // Every launcher tab shares the same translucent surface. Card and
            // control colours stay independent so their contrast is unchanged.
            if (launcher_profile.enabled())
                ImGui::GetWindowDrawList()->AddCallback(LauncherDrawProfileRange::begin, &underlay_profile);
            DrawLinuxSoftwarePanelUnderlay({right_width, content_height}, kMenuContentSurface);
            if (launcher_profile.enabled())
                ImGui::GetWindowDrawList()->AddCallback(LauncherDrawProfileRange::end, &underlay_profile);
            ImGui::PushStyleColor(ImGuiCol_ChildBg, kMenuContentSurface);
            ImGui::PushStyleColor(ImGuiCol_Border, kMenuContentBorder);
            ImGui::BeginChild("launcher-content", {right_width, content_height}, true, ImGuiWindowFlags_NavFlattened);
            if (page != last_rendered_page) {
                ImGui::SetScrollY(0.0F);
                last_rendered_page = page;
            }
            ImGui::SetCursorPos({panel_padding, menu.top_padding});
            ImGui::PushItemWidth(right_inner_width);
            ImGui::PushTextWrapPos(panel_padding + right_inner_width);
            ImGui::BeginGroup();
            if (focus_content) {
                ImGui::SetKeyboardFocusHere();
                focus_content = false;
            }
#endif
            const PaddockLauncherTypographyScope launcher_typography;
            const bool update_handoff =
                dkr::updates::service() && dkr::updates::service()->snapshot().state == dkr::updates::State::Preparing;
            ImGui::BeginDisabled(update_handoff);
            const PlayPageContext play_context{selected_rom, rom_status,       rom_ready,
                                               rom_catalog,  launch_requested, selected_revision};
            g_launcher_rom = &play_context;
#if defined(DKR_EXPERIMENTAL_RACE_TEST)
            g_online_experimental_rom = online_rom_ready ? online_rom : std::filesystem::path{};
#endif
            {
                LauncherContentEnter content_enter([&] { return page; });
                DrawSharedUiPage(right_inner_width, page, false, &play_context);
            }
            g_launcher_rom = nullptr;
#if defined(__ANDROID__) || defined(DKR_IOS)
            dkr::runtime::mobile::end_content();
#else
            ImGui::EndGroup();
            ImGui::PopTextWrapPos();
            ImGui::PopItemWidth();
            ImGui::EndChild();
            ImGui::PopStyleColor(2);
#endif
            if (g_rom_browser.open) {
                const bool accepted = DrawRomBrowser(g_rom_browser, rom_ready, [&](const auto& candidate) {
                    return candidate
                               ? AcceptBrowserRom(*candidate, selected_rom, rom_catalog, rom_status, selected_revision)
                               : SelectRomWithDialog(selected_rom, rom_catalog, rom_status, selected_revision);
                });
                rom_ready |= accepted;
            }
            ImGui::EndDisabled();
            DrawUpdateNotice(result, running);
            if (request_restart_popup) {
                LibraryOpenRailConfirmation(false, "Restart DKR-R?");
                request_restart_popup = false;
            }
            if (request_quit_popup) {
                LibraryOpenRailConfirmation(false, "Quit DKR-R?");
                request_quit_popup = false;
            }
            const bool restart = DrawSessionConfirmation(true, false);
            if (restart || DrawSessionConfirmation(false, false)) {
                SaveSettings();
                result.lifecycle_request = restart ? LifecycleRequest::Restart : LifecycleRequest::Exit;
                running = false;
            }
            ImGui::End();
            draw_launcher_corners = CompactLayoutStep() != 10 && CompactLayoutStep() != 28;
        }
        if (automatic_start.active() || online_start_pending)
            DrawLauncherFade(launch_fade, PaddockClock());
        PumpDialogJob();
        PumpSharedSaveJob();
        if (!launch_requested && !automatic_start.active() && !online_start_pending && !OnlineModSelectionLocked() &&
            !dkr::runtime::netplay::session().active())
            request_cloud_sync(false);
        PumpModStoreLauncher(launch_requested || automatic_start.active() || online_start_pending || !running);
        DrawTexturePackImportModal();
        DrawPaddockLegacyModImportModal();
        LibraryManualHandoffRequest(rom_ready && !g_legacy_imports.snapshot().busy && !g_code_library.view()->busy &&
                                        !g_vehicle_library.view()->busy && dkr::store::installations().view()->ready &&
                                        !dkr::store::installations().view()->busy,
                                    launch_requested);
        if (!dkr::library_ui::inline_preparation(automatic_start.active(), g_mod_launch.snapshot().modal,
                                                 !g_mod_launch.snapshot().error.empty()))
            DrawModLaunchModal();
        DrawOnlineModModal();
        PumpSessionChatUi();
        DrawDiscordProfilePrompt();
        DrawSessionAnalogueModal();
        LibraryFinishUiFrame();
        PumpFeedbackUi(true);
        const bool keyboard_check = CompactLayoutStep() == 28;
        if (keyboard_check && g_text_entry_target == TextEntryTarget::None)
            RequestCustomTextKeyboard("RACE CHAT", "", 257, [](const std::string&) {}, false, true);
        DrawTextEntryKeyboard();
        const bool hud_check = CompactLayoutStep() == 10;
        if (hud_check || keyboard_check) {
            const auto* viewport = ImGui::GetMainViewport();
            ImGui::SetNextWindowPos(viewport->Pos);
            ImGui::SetNextWindowSize(viewport->Size);
            ImGui::PushStyleColor(ImGuiCol_WindowBg, PaddockRgb(0x071C29));
            ImGui::Begin("##hud-check", nullptr,
                         ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoSavedSettings |
                             ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing);
            ImGui::SetCursorPos({viewport->Size.x * .5F - 100.F, viewport->Size.y * .5F});
            ImGui::TextDisabled("HUD layout check");
            ImGui::End();
            ImGui::PopStyleColor();
            if (hud_check) {
                trial::Progress example{};
                example.started = true;
                example.clock = 261;
                example.lap = 1;
                DrawTimeTrialHud(false, &example);
            }
        }
        DrawCommunityEvents();
        DrawOnlineNotification(hud_check, true);
        DrawOlToast();
        DrawOnlineStartCountdown();
        if (!online_start_pending)
            DrawOnlineWaitingNotification(dkr::runtime::netplay::session().presentation_view());
        const bool show_online_error = UpdateOnlineErrorNotification();
        DrawOnlineFailureModal();
        if (show_online_error) {
            DrawOnlineErrorNotification();
        }

        DrawCrashReportingConsent();
        DrawGraphicsLaunchError();
        DrawLauncherSignIn();
        if (!launch_requested && !online_start_pending && !automatic_start.active())
            player_page::sharing_prompt();
#if defined(__ANDROID__) || defined(DKR_IOS)
        if (dkr::runtime::mobile::editing()) {
            dkr::runtime::mobile::draw_controls(false);
            dkr::runtime::mobile::editor();
        }
#endif
        DrawAchievementToast(hud_check);
        if (g_display_preview.deadline) {
            const auto now = SDL_GetTicks64();
            const char* prompt = "Keep this window mode?";
            ImGui::OpenPopup(prompt);
            bool restore = now >= g_display_preview.deadline;
            bool keep = false;
            if (BeginSettingsDialog(prompt, prompt, 590.F)) {
                const auto width = SettingsDialogInner();
                const auto cfg = ultramodern::renderer::get_graphics_config();
                const auto mode =
                    cfg.wm_option == WindowMode::Fullscreen
                        ? (dkr::delivery::exclusive.load() ? "Exclusive Fullscreen" : "Fullscreen Borderless")
                        : (dkr::delivery::borderless.load() ? "Windowed Borderless" : "Windowed");
                const auto remaining = restore ? 0ULL : g_display_preview.deadline - now;
                DetailText("The previous mode will return automatically unless you confirm.", width);
                DetailText(std::string("Window mode  /  ") + mode, width);
                DetailText("Reverting in " + std::to_string((remaining + 999) / 1000) + " s", width);
                ImGui::ProgressBar(std::clamp(static_cast<float>(remaining) / 15000.F, 0.F, 1.F), {width, 8.F}, "");
                PaddockGap(18.F);
                const float action = std::min(192.F, std::max(1.F, (width - 10.F) * .5F));
                restore |= PaddockButton("Revert", PaddockButtonKind::Plain, action) ||
                           ImGui::IsKeyPressed(ImGuiKey_Escape, false) ||
                           ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false);
                ImGui::SetItemDefaultFocus();
                ImGui::SameLine(0.F, std::max(0.F, width - 2.F * action));
                keep = PaddockButton("Keep changes", PaddockButtonKind::Primary, action);
                if (restore || keep)
                    ImGui::CloseCurrentPopup();
                EndSettingsDialog();
            }
            if (restore || keep) {
                if (restore) {
                    auto config = ultramodern::renderer::get_graphics_config();
                    config.wm_option = g_display_preview.previous;
                    dkr::delivery::borderless.store(!g_display_preview.decorated);
                    dkr::delivery::exclusive.store(g_display_preview.exclusive);
                    if (!dkr::runtime::launcher::apply_window_mode(window, config.wm_option == WindowMode::Fullscreen,
                                                                   g_display_preview.exclusive)) {
                        dkr::runtime::launcher::apply_window_mode(window, false, false);
                        config.wm_option = WindowMode::Windowed;
                        dkr::delivery::borderless.store(false);
                    }
                    ultramodern::renderer::set_graphics_config(config);
                }
                g_display_preview.deadline = 0;
                SaveSettings();
            }
        }
        ApplyPaddockModalDim();
        if (draw_launcher_corners && g_paddock_modal_frame != ImGui::GetFrameCount())
            dkr::launcher_themes::atlas_corners(ImGui::GetForegroundDrawList(), ImGui::GetMainViewport()->Pos,
                                                ImGui::GetMainViewport()->Size, launcher_theme.theme(),
                                                dkr::launcher_themes::preferences.calendar);
        DrawWindowGrip();
        ImGui::Render();
        const auto launcher_ui_build_finished = std::chrono::steady_clock::now();
        ImDrawData* launcher_draw_data = ImGui::GetDrawData();
        if (launcher_draw_data && zoom != 1.F) {
            // Return to SDL points, retaining the backend DPI factor for the renderer.
            launcher_draw_data->DisplaySize = window_points;
            launcher_draw_data->FramebufferScale = device_scale;
            launcher_draw_data->ScaleClipRects({zoom, zoom});
            for (auto* list : launcher_draw_data->CmdLists) {
                for (auto& vertex : list->VtxBuffer) {
                    vertex.pos.x *= zoom;
                    vertex.pos.y *= zoom;
                }
            }
        }
        if (launcher_draw_data != nullptr) {
            launcher_total_vertices += static_cast<std::uint64_t>(std::max(launcher_draw_data->TotalVtxCount, 0));
            launcher_total_indices += static_cast<std::uint64_t>(std::max(launcher_draw_data->TotalIdxCount, 0));
            launcher_peak_vertices = std::max(
                launcher_peak_vertices, static_cast<std::uint64_t>(std::max(launcher_draw_data->TotalVtxCount, 0)));
        }
        launcher_ui_build_microseconds +=
            static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(
                                           launcher_ui_build_finished - launcher_ui_build_started)
                                           .count());
        const auto launcher_present_started = launcher_ui_build_finished;
        SDL_SetRenderDrawColor(renderer, 6, 9, 14, 255);
        SDL_RenderClear(renderer);
#if defined(__APPLE__)
        // With a non-1 render scale the ImGui SDL backend stops applying
        // FramebufferScale itself (clips included), so SDL scales clips and
        // geometry together. Refresh each frame for Retina and display moves.
        if (launcher_draw_data != nullptr)
            SDL_RenderSetScale(renderer, launcher_draw_data->FramebufferScale.x,
                               launcher_draw_data->FramebufferScale.y);
#endif
        RenderLauncherDrawData(renderer, launcher_draw_data, launcher_profile, launcher_panel_cache,
                               bounded_software_return);
        if (capture_return_frame) {
            // Prepare the matching cover off-screen while the normal start
            // frame stays visible. The game and launcher never share textures.
            next_return_frame = CaptureTransitionFrame(renderer);
            return_frame_captured = true;
            continue;
        }
        // SDL's software backend normally executes its queued drawing inside
        // Present. Flush only in the opt-in profiler to separate those costs.
        if (launcher_profile.enabled())
            SDL_RenderFlush(renderer);
        const auto launcher_draw_finished = std::chrono::steady_clock::now();
        if (!launch_requested && !automatic_start.active() && !online_start_pending && !g_time_trial_request)
            launch_fade.clear();
        if (!g_time_trial_request)
            trial_handoff_image.reset();
        if (g_time_trial_request && launch_fade.started() && !trial_handoff_image &&
            launch_fade.opacity(PaddockClock()) < .25F) {
            trial_handoff_image = CaptureTransitionFrame(renderer);
        }
        if ((launch_requested && !automatic_start.active()) ||
            ((online_start_pending || g_time_trial_request) && !launch_fade.started()))
            launch_fade.capture(renderer, PaddockClock());
        LibraryCaptureHandoff(renderer, launch_fade, automatic_start.active());
        LauncherLayoutCheckCapture(renderer, page);
        if (return_fade) {
            const double now = PaddockClock();
            if (return_fade_started < 0)
                return_fade_started = now;
            const double opacity = 1.0 - std::clamp((now - return_fade_started) / .24, 0.0, 1.0);
            if (opacity > 0) {
                SDL_SetTextureAlphaMod(return_fade.get(), static_cast<Uint8>(255 * opacity));
                SDL_RenderCopy(renderer, return_fade.get(), nullptr, nullptr);
            } else {
                return_fade.reset();
            }
        }
        SDL_RenderPresent(renderer);
        const auto launcher_present_finished = std::chrono::steady_clock::now();
        launcher_present_microseconds += static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(launcher_present_finished - launcher_present_started)
                .count());
        ++launcher_rendered_frames;
        if (launcher_rendered_frames == 1U) {
            dkr::runtime::platform::finish_run_return_cover();
            if (software_failure_recovery &&
                !(SDL_GetWindowFlags(window) & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED))) {
                SDL_RaiseWindow(window);
                SDL_PumpEvents();
            }
            dkr::runtime::startup_performance::mark("launcher-first-frame-presented");
            if (auto* updates = dkr::updates::service()) {
                updates->launcher_ready();
                updates->startup();
            }
        }
        if (software_failure_recovery &&
            launcher_present_finished - launcher_recovery_reported_at >= std::chrono::seconds{5}) {
            const auto frames = launcher_rendered_frames - launcher_recovery_reported_frames;
            const auto draw_us = launcher_present_microseconds - launcher_recovery_reported_present_us;
            std::fprintf(
                stderr, "[rollback][recovery] launcher-responsive frames=%llu avg-draw=%.3fms panel-cache-hits=%llu\n",
                static_cast<unsigned long long>(frames), frames ? double(draw_us) / double(frames) / 1000.0 : 0.0,
                static_cast<unsigned long long>(launcher_panel_cache.hits()));
            launcher_recovery_reported_at = launcher_present_finished;
            launcher_recovery_reported_frames = launcher_rendered_frames;
            launcher_recovery_reported_present_us = launcher_present_microseconds;
        }
        if (ImGui::IsAnyItemActive()) {
            launcher_last_activity = launcher_present_finished;
        }
        launcher_profile.add(LauncherProfile::Build, launcher_ui_build_started, launcher_ui_build_finished);
        launcher_profile.add(LauncherProfile::Draw, launcher_present_started, launcher_draw_finished);
        launcher_profile.add(LauncherProfile::Present, launcher_draw_finished, launcher_present_finished);
        launcher_profile.report(
            page, static_cast<int>(ImGui::GetIO().DisplaySize.x * ImGui::GetIO().DisplayFramebufferScale.x),
            static_cast<int>(ImGui::GetIO().DisplaySize.y * ImGui::GetIO().DisplayFramebufferScale.y),
            launcher_window_flags, launcher_frame_rate);
    }

    if (result.start_game && g_graphics_check.result().status == graphics_check::Status::Ready)
        graphics_check::use_once(g_graphics_check.launch_override(), g_graphics_check.result().max_render_scale);
    g_launcher_animation_seconds = -1.0;
    g_dialog_jobs.close();
    if (result.start_game)
        g_dialog_jobs.reopen();
    if (auto* updates = dkr::updates::service())
        updates->cancel();
    g_mod_launch.abandon();
    if (!result.start_game)
        shutdown_online_mods();

    std::fprintf(stderr, "[perf][launcher-background] cache-rebuilds=%llu tiles=%llu\n",
                 static_cast<unsigned long long>(launcher_background.cache_rebuilds),
                 static_cast<unsigned long long>(launcher_background.tiles_submitted));
    dkr::track_lab::release_renderer();
    if (!result.start_game || g_lab_test_file.empty()) {
        FinishLabTest();
        dkr::track_lab::leave();
    }
    launcher_art.release();
    ReleaseLauncherBackground(launcher_background);
    std::fprintf(stderr, "[perf][launcher-panels] cache-builds=%llu cache-hits=%llu\n",
                 static_cast<unsigned long long>(launcher_panel_cache.builds()),
                 static_cast<unsigned long long>(launcher_panel_cache.hits()));
    launcher_panel_cache.clear();
    g_voice_test.stop();
    g_session_voice.close();
    ImGui_ImplSDLRenderer2_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
    while (SharedSaveBusy()) {
        PumpSharedSaveJob();
        SDL_PumpEvents();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    dkr::store::service().gameplay(true);
    dkr::store::installations().safe_to_write(false);
    StopCommunityRequests();
    community_ui::update_presence(true);
    ReleaseAchievementAudio();
    ReleaseTextureDumpTextures();
    ReleaseDiscordProfileTexture();
    ReleaseCharacterPortraits();
    ReleaseModStoreTextures();
    launch_fade.clear();
    return_fade.reset();
    SDL_DestroyRenderer(renderer);
    const auto launcher_elapsed_microseconds = std::chrono::duration_cast<std::chrono::microseconds>(
                                                   std::chrono::steady_clock::now() - launcher_animation_epoch)
                                                   .count();
    const double launcher_average_vertices =
        launcher_rendered_frames > 0U
            ? static_cast<double>(launcher_total_vertices) / static_cast<double>(launcher_rendered_frames)
            : 0.0;
    const double launcher_average_indices =
        launcher_rendered_frames > 0U
            ? static_cast<double>(launcher_total_indices) / static_cast<double>(launcher_rendered_frames)
            : 0.0;
    const double launcher_average_build_ms = launcher_rendered_frames > 0U
                                                 ? static_cast<double>(launcher_ui_build_microseconds) /
                                                       static_cast<double>(launcher_rendered_frames) / 1000.0
                                                 : 0.0;
    const double launcher_average_present_ms = launcher_rendered_frames > 0U
                                                   ? static_cast<double>(launcher_present_microseconds) /
                                                         static_cast<double>(launcher_rendered_frames) / 1000.0
                                                   : 0.0;
    std::fprintf(stderr,
                 "[perf][launcher] elapsed=%.2fs frames=%llu interactive=%llu "
                 "quiet=%llu unfocused=%llu hidden-wakes=%llu "
                 "avg-vertices=%.0f avg-indices=%.0f peak-vertices=%llu "
                 "avg-build=%.3fms avg-present=%.3fms\n",
                 static_cast<double>(launcher_elapsed_microseconds) / 1000000.0,
                 static_cast<unsigned long long>(launcher_rendered_frames),
                 static_cast<unsigned long long>(launcher_interactive_frames),
                 static_cast<unsigned long long>(launcher_quiet_frames),
                 static_cast<unsigned long long>(launcher_unfocused_frames),
                 static_cast<unsigned long long>(launcher_hidden_wakes), launcher_average_vertices,
                 launcher_average_indices, static_cast<unsigned long long>(launcher_peak_vertices),
                 launcher_average_build_ms, launcher_average_present_ms);
    std::fprintf(stderr, "[boot][launcher] handoff complete window-flags=0x%08X\n",
                 static_cast<unsigned>(SDL_GetWindowFlags(window)));
    g_shared_play = {selected_rom, rom_status, rom_ready, false, std::move(rom_catalog), selected_revision};
    result.launcher_rom_path = selected_rom;
    return result;
}

namespace {
// Owned by the active renderer, including while its queue has no overlay.
// Never leave last frame's draw lists in the present queue while hidden.
std::unique_ptr<RT64::Inspector> g_idle_inspector;
RT64::Application* g_inspector_owner = nullptr;

std::unique_ptr<RT64::Inspector> CreateGameInspector(RT64::Application& application) {
    auto inspector = std::make_unique<RT64::Inspector>(application.device.get(), application.swapChain.get(),
                                                       application.chosenGraphicsAPI,
                                                       static_cast<SDL_Window*>(dkr::runtime::platform::sdl_window()));
    inspector->setIniPath(g_config_directory / "dkr-port-ui.ini");
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    LoadLauncherFonts();
    LibraryInstallNavigationHook(true);
    return inspector;
}

void HideGameInspector(RT64::Application& application, bool retiring) {
    std::scoped_lock guard(g_inspector_guard);
    if (g_inspector_owner != &application)
        return;
    g_inspector = nullptr;
#if defined(DKR_IOS)
    g_ios_ui_events.clear();
#endif
    if (application.presentQueue != nullptr) {
        std::scoped_lock present_lock(application.presentQueue->inspectorMutex);
        dkr::store::overlay::release();
        dkr::runtime::crt::release();
        dkr::runtime::hud::editor::cancel();
        auto& visible = application.presentQueue->inspector;
        if (!retiring && visible) {
            // Event delivery and presentation are excluded by the two locks.
            // A release during gameplay will never be delivered to this UI.
            ImGuiIO& io = ImGui::GetIO();
            io.ClearEventsQueue();
            io.ClearInputKeys();
            ImGui::ClearActiveID();
            // Keep the installed hook, but forget its repeat and confirmation state.
            g_library_navigation[1] = {};
            g_library_navigation[1].context = ImGui::GetCurrentContext();
            if (!ImGui::GetCurrentContext()->OpenPopupStack.empty())
                ImGui::ClosePopupToLevel(0, false);
            if (auto* data = ImGui::GetDrawData())
                data->Clear();
            g_idle_inspector = std::move(visible);
            return;
        }
        visible.reset();
    }
    g_idle_inspector.reset();
    g_inspector_owner = nullptr;
}
} // namespace

void dkr::runtime::ui::prepare_overlay(RT64::Application& application) {
#if defined(_WIN32) || (defined(__linux__) && !defined(__ANDROID__))
    if (!application.presentQueue || !application.device || !application.swapChain)
        return;
    // The renderer is still private. Build its atlas before gameplay, without
    // publishing an event target or holding the presentation lock.
    std::scoped_lock guard(g_inspector_guard);
    if (g_inspector_owner)
        return;
    g_idle_inspector = CreateGameInspector(application);
    g_inspector_owner = &application;
#else
    (void)application;
#endif
}

void dkr::runtime::ui::attach(RT64::Application& application) {
    if (!application.presentQueue || !application.device || !application.swapChain)
        return;
    std::scoped_lock guard(g_inspector_guard);
    if (g_inspector || (g_inspector_owner && g_inspector_owner != &application))
        return;
    if (!g_idle_inspector)
        g_idle_inspector = CreateGameInspector(application);
    std::scoped_lock present_lock(application.presentQueue->inspectorMutex);
    g_inspector_owner = &application;
    application.presentQueue->inspector = std::move(g_idle_inspector);
    g_inspector = application.presentQueue->inspector.get();
#if defined(DKR_IOS)
    g_ios_ui_events.clear();
#endif
    dkr::store::service().gameplay(true);
    dkr::store::installations().safe_to_write(false);
    std::fprintf(stderr, "[boot][ui] in-game overlay attached (F1/Escape/Back)\n");
}

void dkr::runtime::ui::detach(RT64::Application& application) {
    HideGameInspector(application, true);
}

bool dkr::runtime::ui::draw_replay_video_inputs(RT64::Application& application) {
    if (application.presentQueue == nullptr || application.framebufferGraphicsWorker == nullptr)
        return false;
    if (application.presentQueue->inspector == nullptr)
        attach(application);
    auto* inspector = application.presentQueue->inspector.get();
    if (inspector == nullptr)
        return false;
    inspector->newFrame(application.framebufferGraphicsWorker.get());
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4{.035F, .10F, .17F, 1.F});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.F);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {10.F, 8.F});
    const auto state = dkr::runtime::time_trial::progress();
    if (state.adventure != dkr::runtime::time_trial::Adventure::None)
        DrawTimeTrialHud(true);
    DrawReplayInputViewer(state, true);
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
    inspector->endFrame();
    return true;
}

void dkr::runtime::ui::draw(RT64::Application& application, float packed_hud_aspect) {
    // Publish only an atomic value; the raster worker snapshots it into the
    // next pass's push constants. No GPU resources or samplers are rebuilt.
    // Keep this before visibility checks so closing the overlay or changing
    // presentation profile cannot leave a stale bias in the running renderer.
    RT64::setDefaultSamplerMipLODBias(dkr::runtime::enhancements::effective_texture_lod_bias());
    RT64::setGeneratedMipSampling(dkr::runtime::enhancements::modern_presentation_enabled());
    if (application.presentQueue == nullptr || application.framebufferGraphicsWorker == nullptr) {
        return;
    }
    if (dkr::runtime::time_trial::exporting_video())
        // Capture builds only the controller overlay before each authored present.
        return;
    PumpFriendPresence();
    if (!g_overlay_visible.load() && !dkr::sdk2::tools_open.load() && !dkr::runtime::magic_menu::selection())
        LibraryCancelAnalogueCapture();
    if (g_store_overlay_test && std::chrono::steady_clock::now() >= g_store_overlay_test_after) {
        g_overlay_visible = true;
        g_overlay_page = kPageModLibrary;
    }
    PumpFeedbackUi();
    const bool show_starting_game =
        dkr::library_ui::runtime_intro.active() ||
        (dkr::runtime::netplay::session().runtime_view().active &&
         dkr::runtime::netplay::session().runtime_view().state == dkr::runtime::netplay::ConnectionState::Loading);
    const auto magic_code = dkr::runtime::magic_menu::selection();
    const bool show_overlay = g_overlay_visible.load(std::memory_order_acquire) && !magic_code;
    const bool show_time_trial = dkr::runtime::time_trial::active();
    const bool show_fps = g_fps_overlay_enabled;
    const bool show_crt = g_crt_enabled && g_crt_strength > 0.0F &&
                          dkr::runtime::enhancements::modern_presentation_enabled() && g_crt_filter_index >= 0 &&
                          g_crt_filter_index < static_cast<int>(g_crt_filters.size());
    const bool show_online_error = UpdateOnlineErrorNotification();
    const bool show_online_failure_modal = g_online_failure_modal_requested || g_online_failure_modal_active;
    const bool show_online_notification = OnlineNotificationActive() || InviteUiVisible();
    const bool show_network = g_network_overlay_enabled && dkr::runtime::netplay::session().presentation_active();
    const bool show_controller_input =
        g_controller_input_overlay_enabled && dkr::runtime::netplay::session().presentation_active();
    const auto online_session_view = dkr::runtime::netplay::session().presentation_view();
    const bool show_online_countdown =
        online_session_view.launch_countdown_active && online_session_view.launch_countdown_remaining_ms > 0U;
    const bool show_online_waiting = OnlineWaitingActive(online_session_view);
    const bool show_achievement_toast = AchievementToastVisible();
    const bool show_saving_progress = !show_overlay && dkr::cloud_saves::progress_writes.visible();
    const bool show_mipmap_loading = dkr::runtime::texture_warm::show_feedback(
        RT64::mipLoadingVisible(), RT64::MipConfiguration::blockingWait.load());
    const bool show_camera_tuning = CameraTuningVisible();
    const bool show_session_chat =
        dkr::runtime::netplay::session().presentation_active() &&
        (dkr::chat::show_feed.load() || dkr::chat::typing.load() || dkr::chat::open_requested.load());
    const bool keep_owned_ui = dkr::runtime::netplay::experimental::owned_runtime_active();
    if (
#if defined(__ANDROID__) || defined(DKR_IOS)
        false && // Touch Menu remains available, even when all other overlays are off.
#endif
        !dkr::delivery::grip.load(std::memory_order_relaxed) && !show_starting_game && !show_achievement_toast &&
        !show_saving_progress && !show_overlay && !show_fps && !show_crt && !show_online_error &&
        !show_online_failure_modal && !show_online_notification && !show_network && !show_controller_input &&
        !show_online_countdown && !show_online_waiting && !show_mipmap_loading && !show_camera_tuning &&
        !show_session_chat && !show_time_trial && !keep_owned_ui && !magic_code && !dkr::sdk2::tools_open.load() &&
        !dkr::sdk2::debug_available()) {
        if (application.presentQueue->inspector != nullptr) {
#if defined(_WIN32) || (defined(__linux__) && !defined(__ANDROID__))
            HideGameInspector(application, false);
#else
            detach(application);
#endif
        }
        return;
    }
    if (application.presentQueue->inspector == nullptr) {
        attach(application);
        if (show_overlay) {
            g_overlay_focus_requested.store(true, std::memory_order_release);
        }
    }
    if (application.presentQueue->inspector == nullptr) {
        return;
    }
    if (show_starting_game || show_overlay || magic_code || dkr::runtime::time_trial::watching() ||
        show_camera_tuning || dkr::chat::typing.load() || dkr::runtime::invites::dialog()) {
        dkr::runtime::platform::update_ui_gamepad_navigation();
    }
    RT64::Inspector* inspector = application.presentQueue->inspector.get();
    dkr::runtime::performance_trace::Scope ui_measure(dkr::runtime::performance_trace::Region::UiBuild);
#if defined(DKR_IOS)
    {
        auto pending = g_ios_ui_events.take();
        std::scoped_lock frame_lock(inspector->frameMutex);
        if (pending.reset_inputs)
            ImGui::GetIO().ClearInputKeys();
        for (auto& event : pending.events)
            inspector->handleSdlEvent(&event);
    }
#endif
    inspector->newFrame(application.framebufferGraphicsWorker.get());
    if (show_overlay)
        if (const int step = LibraryTakeSidebarStep(true)) {
            const int selected = StepSidebarSelection(g_overlay_sidebar_selection.load(), step);
            g_overlay_sidebar_selection.store(selected);
            if (selected < kMenuPageCount) {
                g_overlay_page.store(selected);
                g_overlay_focus_requested.store(true);
            } else {
                ImGui::SetWindowFocus(nullptr);
            }
        }
    if (show_overlay && LibraryTakeContentMotion(true))
        g_overlay_sidebar_selection.store(dkr::library_ui::sidebar_parent(g_overlay_page.load()));
    dkr::store::overlay::begin(application);
    if (show_overlay)
        StoreOverlayTestFrame();
    ApplyStyle();
    if (DrawRuntimeReturningFromRun() || DrawRuntimeStartingGame(application)) {
        DrawOnlineFailureModal();
        if (show_online_error)
            DrawOnlineErrorNotification();
        dkr::store::overlay::end();
        inspector->endFrame();
        return;
    }
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    if (show_crt) {
        const CrtFilterEntry& filter = g_crt_filters[static_cast<std::size_t>(g_crt_filter_index)];
        dkr::runtime::crt::draw(application, filter.path,
                                g_crt_scale_mode == 1 ? dkr::runtime::crt::ScaleMode::Tile
                                                      : dkr::runtime::crt::ScaleMode::Stretch,
                                g_crt_strength, g_crt_status);
    }
    bool draw_overlay_corners = false;
    if (show_overlay && dkr::runtime::hud::editor::review_active()) {
        BeginMainWindow("DKR-R HUD Review", ImGuiWindowFlags_NoBackground);
        dkr::runtime::hud::editor::draw_review();
        ImGui::End();
    } else if (show_overlay) {
        static dkr::launcher_themes::SystemSettings overlay_region;
        static dkr::launcher_themes::Session overlay_theme;
        overlay_region.refresh(ImGui::GetTime(), true, !ImGui::GetIO().AppFocusLost);
        overlay_theme.tick(ImGui::GetTime(), true, !ImGui::GetIO().AppFocusLost, dkr::launcher_themes::preferences,
                           dkr::launcher_themes::local_date);
        dkr::launcher_themes::displayed = overlay_theme.theme();
        dkr::launcher_themes::next_switch = overlay_theme.next();
        BeginMainWindow("DKR-R Overlay", ImGuiWindowFlags_NoBackground);
        draw_overlay_corners = true;
        const PaddockLauncherTypographyScope overlay_typography;
        bool request_quit_popup = false;
        bool request_restart_popup = false;
        constexpr int overlay_sidebar_count = kMenuPageCount + 3;
        int sidebar_selection =
            std::clamp(g_overlay_sidebar_selection.load(std::memory_order_acquire), 0, overlay_sidebar_count - 1);
        const int sidebar_action = g_overlay_sidebar_action.exchange(0, std::memory_order_acq_rel);
        if (sidebar_action == 1) {
            request_restart_popup = true;
        } else if (sidebar_action == 2) {
            request_quit_popup = true;
        }
        bool focus_selected_page = g_overlay_focus_requested.exchange(false, std::memory_order_acq_rel);
        if (const int requested = std::exchange(g_page_navigation_request, -1);
            dkr::library_ui::is_content_page(requested)) {
            focus_selected_page |= g_overlay_page.load(std::memory_order_relaxed) != requested;
            g_overlay_page.store(requested, std::memory_order_relaxed);
            sidebar_selection = dkr::library_ui::sidebar_parent(requested);
            g_overlay_sidebar_selection.store(sidebar_selection, std::memory_order_release);
        }
        if (focus_selected_page && g_overlay_page.load(std::memory_order_relaxed) == kPagePlay) {
            g_play_page.focus = PlayPageState::Focus::Start;
            g_play_page.play_requested = false;
        }
#if defined(__ANDROID__) || defined(DKR_IOS)
        int mobile_page = g_overlay_page.load(std::memory_order_relaxed);
        dkr::runtime::mobile::menu(mobile_page, true, request_restart_popup, request_quit_popup);
        g_overlay_page.store(mobile_page, std::memory_order_relaxed);
        dkr::runtime::mobile::begin_content();
        const float content_inner_width = ImGui::GetContentRegionAvail().x;
        DrawOverlayContent(content_inner_width);
        dkr::runtime::mobile::end_content();
#else
        const MenuPanelLayout menu = CalculateMenuPanelLayout(ImGui::GetContentRegionAvail());
        const float overlay_margin = menu.margin;
        const float sidebar_width = menu.sidebar_width;
        const float overlay_height = menu.height;
        const float content_x = menu.content_x;
        const float content_panel_width = menu.content_width;
        ImGui::SetCursorPos({overlay_margin, overlay_margin});
        ImGui::PushStyleColor(ImGuiCol_ChildBg, kMenuNavSurface);
        ImGui::PushStyleColor(ImGuiCol_Border, kMenuNavBorder);
        const SidebarLayout sidebar_layout = CalculateSidebarLayout(overlay_height, sidebar_width);
        ImGui::BeginChild("overlay-nav", {sidebar_width, overlay_height}, true,
                          ImGuiWindowFlags_NavFlattened | ImGuiWindowFlags_NoScrollbar |
                              ImGuiWindowFlags_NoScrollWithMouse);
        const float nav_padding = sidebar_layout.padding;
        ImGui::SetCursorPos({nav_padding, nav_padding});
        const float nav_inner_width = sidebar_width - nav_padding * 2.0F;
        ImGui::PushTextWrapPos(sidebar_width - nav_padding);
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,
                            {ImGui::GetStyle().ItemSpacing.x, sidebar_layout.item_spacing_y});
        ImGui::BeginGroup();
        BrandBlock(nav_inner_width, sidebar_layout.logo_size);
        if (sidebar_layout.brand_gap > 0.F)
            ImGui::Dummy({0.0F, sidebar_layout.brand_gap});
        const auto sidebar_position = dkr::library_ui::sidebar_placement(
            ImGui::GetWindowSize().y, nav_padding, ImGui::GetCursorPosY(), sidebar_layout.button_height,
            sidebar_layout.item_spacing_y, sidebar_layout.action_section_gap, sidebar_layout.action_gap,
            kSidebarOrder.size() - 3);
        ImGui::SetCursorPosY(sidebar_position.navigation);
        // The sidebar is a shoulder-button rail. Excluding its widgets from
        // ImGui navigation keeps the D-pad entirely inside the content panel.
        ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true);
        ++g_race_button_sidebar;
        LibraryNavigationCheckOverlayRoute();
        SidebarButton("PLAY", 0, sidebar_selection, nav_inner_width, sidebar_layout.button_height);
        SidebarButton("DKR-R ONLINE", kPageOnlineMp, sidebar_selection, nav_inner_width, sidebar_layout.button_height);
        SidebarButton("MOD LIBRARY", kPageModLibrary, sidebar_selection, nav_inner_width, sidebar_layout.button_height);
        SidebarButton("INSTALLED MODS", kPageModsHacks, sidebar_selection, nav_inner_width,
                      sidebar_layout.button_height);
        SidebarButton("GRAPHICS", kPageGraphics, sidebar_selection, nav_inner_width, sidebar_layout.button_height);
        SidebarButton("SOUND", kPageSound, sidebar_selection, nav_inner_width, sidebar_layout.button_height);
        SidebarButton("CONTROLS", kPageControls, sidebar_selection, nav_inner_width, sidebar_layout.button_height);
        SidebarButton("ABOUT DKR-R", kPageAbout, sidebar_selection, nav_inner_width, sidebar_layout.button_height);
        ImGui::SetCursorPosY(sidebar_position.actions - sidebar_layout.action_section_gap -
                             sidebar_layout.item_spacing_y - dkr::library_ui::NavigationToggleHeight);
        DrawSidebarNavigationToggle(nav_inner_width, sidebar_selection);
        ImGui::SetCursorPosY(sidebar_position.actions - sidebar_layout.action_section_gap -
                             sidebar_layout.item_spacing_y);
        SidebarActionGap(nav_inner_width, sidebar_layout.action_section_gap);
        ImGui::PushStyleColor(ImGuiCol_Button, sidebar_selection == kMenuPageCount ? ImVec4{1.0F, 0.58F, 0.04F, 1.0F}
                                                                                   : ImVec4{0.92F, 0.43F, 0.06F, 1.0F});
        if (ImGui::Button("RESTART DKR-R", {nav_inner_width, sidebar_layout.button_height})) {
            sidebar_selection = kMenuPageCount;
            g_overlay_sidebar_selection.store(sidebar_selection, std::memory_order_release);
            request_restart_popup = true;
        }
        ImGui::PopStyleColor();
        ImGui::Dummy({0.0F, sidebar_layout.action_gap});
        ImGui::PushStyleColor(ImGuiCol_Button, sidebar_selection == kMenuPageCount + 1 ? kWarm : kRaceRed);
        const bool leave_island_pressed = ImGui::Button("EXIT DKR-R", {nav_inner_width, sidebar_layout.button_height});
        if (leave_island_pressed) {
            sidebar_selection = kMenuPageCount + 1;
            g_overlay_sidebar_selection.store(sidebar_selection, std::memory_order_release);
            request_quit_popup = true;
        }
        ImGui::PopStyleColor();
        --g_race_button_sidebar;
        ImGui::PopItemFlag();
        ImGui::EndGroup();
        ImGui::PopStyleVar();
        ImGui::PopTextWrapPos();
        ImGui::EndChild();
        ImGui::PopStyleColor(2);
        ImGui::SetCursorPos({content_x, overlay_margin});
        ImGui::PushStyleColor(ImGuiCol_ChildBg, kMenuContentSurface);
        ImGui::PushStyleColor(ImGuiCol_Border, kMenuContentBorder);
        ImGui::BeginChild("overlay-content", {content_panel_width, overlay_height}, true,
                          ImGuiWindowFlags_NavFlattened);
        const int overlay_content_page = g_overlay_page.load(std::memory_order_relaxed);
        if (g_overlay_last_rendered_page.exchange(overlay_content_page, std::memory_order_acq_rel) !=
            overlay_content_page) {
            ImGui::SetScrollY(0.0F);
        }
        const float content_padding = menu.padding;
        const float content_inner_width = menu.inner_width;
        ImGui::SetCursorPos({content_padding, menu.top_padding});
        ImGui::PushItemWidth(content_inner_width);
        ImGui::PushTextWrapPos(content_padding + content_inner_width);
        ImGui::BeginGroup();
        if (focus_selected_page) {
            ImGui::SetKeyboardFocusHere();
        }
        DrawOverlayContent(content_inner_width);
        ImGui::EndGroup();
        ImGui::PopTextWrapPos();
        ImGui::PopItemWidth();
        ImGui::EndChild();
        ImGui::PopStyleColor(2);
#endif
        if (request_quit_popup) {
            // Open the modal in the same parent ID scope where it is rendered.
            // Opening it inside overlay-nav creates a different ImGui popup ID,
            // which made the Exit to Desktop button appear to do nothing.
            LibraryOpenRailConfirmation(true, "Quit DKR-R?");
        }
        if (request_restart_popup) {
            LibraryOpenRailConfirmation(true, "Restart DKR-R?");
        }
        const bool restart = DrawSessionConfirmation(true, true);
        if (restart || DrawSessionConfirmation(false, true)) {
            SaveSettings();
            using Request = dkr::runtime::ui::LifecycleRequest;
            g_lifecycle_request.store(restart ? Request::Restart : Request::Exit, std::memory_order_release);
            g_overlay_visible.store(false, std::memory_order_release);
            ultramodern::quit();
        }
        ImGui::End();
    }
    {
        // Match launcher modal text without enlarging FPS/network notifications
        // or the game HUD. These dialogs render outside the content child.
        const PaddockLauncherTypographyScope modal_typography(show_overlay);
        if (g_store_in_game)
            StorePolishModals();
        PumpDialogJob();
        PumpSharedSaveJob();
        DrawTexturePackImportModal();
        DrawPaddockLegacyModImportModal();
        PumpSessionChatUi();
        DrawDiscordProfilePrompt();
        if (show_overlay)
            DrawLauncherSignIn();
        DrawSessionAnalogueModal();
        PumpFeedbackUi(true);
        DrawTextEntryKeyboard();
    }
    if (magic_code)
        DrawGameMagicCodeSettings(*magic_code);
    // Over the race, not the menu: the panel is for tuning while driving.
    if (show_camera_tuning && !show_overlay)
        DrawCameraTuningPanel();
    DrawSdk2Debug();
    if (dkr::sdk2::tools_open.load())
        DrawSdk2Tools();
    LibraryFinishUiFrame();
    DrawFpsOverlay(application);
    DrawNetworkOverlay();
    DrawWindowGrip();
    DrawSessionChatOverlay(show_overlay);
    DrawRaceFaces();
    // The compact grid already owns the voice controls for this frame.
    const bool grid_has_voice = show_overlay && g_online_page.context == ImGui::GetCurrentContext() &&
                                g_online_page.last_frame == ImGui::GetFrameCount() && g_online_page.quick_lobby;
    if (!grid_has_voice)
        g_session_voice.overlay(show_overlay);
    DrawControllerInputOverlay();
    DrawRaceStatusNotice(show_overlay);
    DrawOnlineStartCountdown();
    DrawOnlineWaitingNotification(online_session_view);
#if defined(DKR_EXPERIMENTAL_RACE_TEST)
    if (!show_overlay)
        DrawMinigameWatchNotice();
#endif
    DrawMipmapLoadingModal();
    DrawOnlineFailureModal();
    if (show_online_error)
        DrawOnlineErrorNotification();
    if (show_online_notification)
        DrawOnlineNotification();
    if (show_overlay)
        DrawOlToast();
    DrawCrashReportingConsent();
    ApplyPaddockModalDim();
    if (draw_overlay_corners && g_paddock_modal_frame != ImGui::GetFrameCount())
        dkr::launcher_themes::atlas_corners(ImGui::GetForegroundDrawList(), ImGui::GetMainViewport()->Pos,
                                            ImGui::GetMainViewport()->Size, dkr::launcher_themes::displayed,
                                            dkr::launcher_themes::preferences.calendar);
#if defined(__ANDROID__) || defined(DKR_IOS)
    dkr::runtime::mobile::draw_controls(show_overlay);
    dkr::runtime::mobile::editor();
#endif
    DrawPinnedAchievement();
    DrawAchievementToast();
    ImDrawList* saving_only = nullptr;
    if (show_saving_progress) {
        if (packed_hud_aspect > 0 && ImGui::GetForegroundDrawList()->VtxBuffer.empty())
            saving_only = ImGui::GetForegroundDrawList();
        DrawSavingProgress();
    }
    if (show_time_trial && !show_overlay) {
        DrawTimeTrialHud();
        if (!show_starting_game && dkr::runtime::time_trial::watching())
            DrawReplayTheatre();
    }
    if (show_time_trial)
        DrawRankedPodium();
    DrawSpeedrunningRestartConfirmation();
#if defined(_WIN32)
    if (dkr::online_stability::PresentProbe::enabled()) {
        ImGui::GetForegroundDrawList()->AddCallback(
            [](const ImDrawList*, const ImDrawCmd* cmd) {
                if (auto capture = dkr::online_stability::PresentProbe::pending.exchange(nullptr))
                    capture(cmd->UserCallbackData);
            },
            &application);
    }
#endif
    dkr::store::overlay::end();
    if (!dkr::delivery::grip.load() && packed_hud_aspect > 0 && !show_overlay && !show_starting_game && !magic_code &&
        !show_mipmap_loading && !show_camera_tuning && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup)) {
        // Inspector::newFrame owns frameMutex until endFrame. Finalize once
        // while it is held. ImGui::Render is idempotent for this frame.
        ImGui::Render();
        dkr::display::pack_passive_hud(ImGui::GetDrawData(), packed_hud_aspect, saving_only);
    }
    inspector->endFrame();
}

void dkr::runtime::ui::update_camera_mouse() {
    if (dkr::chat::captures_game_input())
        return;
    if (dkr::runtime::invites::capture() && !g_overlay_visible.load())
        return;
    UpdateCameraMouseOrbit();
}

static bool ForwardInspectorEvent(SDL_Event* event) {
#if defined(DKR_IOS)
    // UIKit presentation may wait for the main thread while the renderer holds
    // frameMutex. Keep the main event pump free to service that presentation.
    return g_ios_ui_events.push(*event);
#else
    std::scoped_lock guard(g_inspector_guard);
    if (!g_inspector)
        return false;
    std::scoped_lock frame_lock(g_inspector->frameMutex);
    // RT64's ImGui backend owns normal pointer, keyboard and gamepad event
    // delivery. Keep the current content item selected during navigation.
    return g_inspector->handleSdlEvent(event);
#endif
}

bool dkr::runtime::ui::handle_runtime_event(SDL_Event* event) {
    if (event == nullptr) {
        return false;
    }
    const auto practice = trial::practice_phase();
    if (practice != trial::PracticePhase::None && !g_overlay_visible.load()) {
        const auto key =
            event->type == SDL_KEYDOWN && !event->key.repeat ? event->key.keysym.scancode : SDL_SCANCODE_UNKNOWN;
        const int button = event->type == SDL_CONTROLLERBUTTONDOWN ? event->cbutton.button : -1;
        if (practice == trial::PracticePhase::Ready &&
            (key == SDL_SCANCODE_SPACE || button == SDL_CONTROLLER_BUTTON_A)) {
            trial::drive_takeover();
            return true;
        }
        if ((key == SDL_SCANCODE_F6 || button == SDL_CONTROLLER_BUTTON_LEFTSTICK) && trial::retry_takeover())
            return true;
        if (practice != trial::PracticePhase::Driving &&
            (key == SDL_SCANCODE_ESCAPE || button == SDL_CONTROLLER_BUTTON_B)) {
            trial::theatre_exit();
            return true;
        }
    }
    if (dkr::runtime::time_trial::watching() && HandleTheatreInput(*event))
        return true;
    if (trial::restart_confirmation_pending() &&
        ((event->type == SDL_KEYDOWN && event->key.keysym.scancode == SDL_SCANCODE_ESCAPE) ||
         (event->type == SDL_CONTROLLERBUTTONDOWN && event->cbutton.button == SDL_CONTROLLER_BUTTON_B))) {
        trial::confirm_restart(false);
        return true;
    }
    if (dkr::library_ui::runtime_intro_visible.load() && HandleLaunchCancel(*event))
        return true;
    if (HandleSessionChatEvent(event))
        return true;
    if (dkr::runtime::invites::dialog()) {
        if ((event->type == SDL_KEYDOWN && !event->key.repeat && event->key.keysym.scancode == SDL_SCANCODE_ESCAPE) ||
            (event->type == SDL_CONTROLLERBUTTONDOWN && event->cbutton.button == SDL_CONTROLLER_BUTTON_B)) {
            dkr::runtime::invites::cancel_dialog();
            return true;
        }
        std::scoped_lock guard(g_inspector_guard);
        if (!g_inspector)
            return true;
        std::scoped_lock frame_lock(g_inspector->frameMutex);
        g_inspector->handleSdlEvent(event);
        return true;
    }

#if defined(__ANDROID__) || defined(DKR_IOS)
    if (dkr::runtime::mobile::event(*event, !overlay_visible()))
        return true;
#endif
    if (CameraTuningVisible() && !g_online_code_keyboard_visible.load() && event->type == SDL_KEYDOWN &&
        event->key.repeat == 0 && event->key.keysym.scancode == SDL_SCANCODE_ESCAPE) {
        dkr::runtime::camera::editor_open.store(false);
        return true;
    }
    if (g_sdk2_key_capture && event->type == SDL_KEYDOWN && !event->key.repeat) {
        if (event->key.keysym.scancode != SDL_SCANCODE_ESCAPE)
            g_sdk2_shortcut.key = event->key.keysym.scancode;
        g_sdk2_key_capture = false;
        return true;
    }
    if (g_sdk2_shortcut.active && dkr::sdk2::tools_open.load() && event->type == SDL_KEYDOWN && !event->key.repeat &&
        event->key.keysym.scancode == SDL_SCANCODE_ESCAPE) {
        g_sdk2_shortcut.cancel = true;
        return true;
    }
    if (dkr::sdk2::available() && g_sdk2_tools_chord &&
        (event->type == SDL_CONTROLLERBUTTONDOWN || event->type == SDL_CONTROLLERBUTTONUP)) {
        const auto button = event->cbutton.button;
        const unsigned flag = button == SDL_CONTROLLER_BUTTON_BACK ? 1U : button == SDL_CONTROLLER_BUTTON_Y ? 2U : 0U;
        if (flag) {
            auto& held = g_sdk2_chord_held[event->cbutton.which];
            const auto previous = held;
            if (event->type == SDL_CONTROLLERBUTTONDOWN)
                held |= flag;
            else
                held &= ~flag;
            if (held == 3 && previous != 3 && !g_sdk2_shortcut.active) {
                dkr::sdk2::tools_open = !dkr::sdk2::tools_open.load();
                g_overlay_visible = false;
                return true;
            }
        }
    }
    if (!g_sdk2_shortcut.active && g_sdk2_tools_key != SDL_SCANCODE_UNKNOWN && dkr::sdk2::available() &&
        event->type == SDL_KEYDOWN && !event->key.repeat && event->key.keysym.scancode == g_sdk2_tools_key) {
        dkr::sdk2::tools_open = !dkr::sdk2::tools_open.load();
        return true;
    }
    if (dkr::sdk2::tools_open.load() && g_text_entry_target == TextEntryTarget::None && event->type == SDL_KEYDOWN &&
        !event->key.repeat && event->key.keysym.scancode == SDL_SCANCODE_ESCAPE) {
        // Let the focused tools dialog consume Back before the parent window.
        // The normal overlay shortcut below would otherwise take this key.
        ForwardInspectorEvent(event);
        return true;
    }
    if (HandleInputCaptureEvent(event)) {
        return true;
    }
    if (g_overlay_visible.load())
        LibrarySidebarEvent(*event);
    const bool code_keyboard_visible = g_online_code_keyboard_visible.load(std::memory_order_acquire);
    if (code_keyboard_visible &&
        ((event->type == SDL_KEYDOWN && event->key.repeat == 0 && event->key.keysym.scancode == SDL_SCANCODE_ESCAPE) ||
         (event->type == SDL_CONTROLLERBUTTONDOWN && event->cbutton.button == SDL_CONTROLLER_BUTTON_B))) {
        g_online_code_keyboard_cancel_requested.store(true, std::memory_order_release);
        return true;
    }
    if (dkr::runtime::hud::editor::active() &&
        (event->type == SDL_CONTROLLERDEVICEREMOVED ||
         (event->type == SDL_WINDOWEVENT && event->window.event == SDL_WINDOWEVENT_FOCUS_LOST)))
        dkr::runtime::hud::editor::interrupt_move();
    if (!dkr::runtime::time_trial::watching() && !dkr::runtime::hud::editor::active() &&
        !dkr::runtime::magic_menu::selection() && event->type == SDL_KEYDOWN && event->key.repeat == 0 &&
        event->key.keysym.scancode == SDL_SCANCODE_ESCAPE) {
        toggle_overlay();
        return true;
    }
    if (HandleCameraMouseOrbit(*event)) {
        return true;
    }
    if (!dkr::runtime::hud::editor::active() && event->type == SDL_KEYDOWN && event->key.repeat == 0 &&
        event->key.keysym.scancode == SDL_SCANCODE_F7) {
        ToggleCameraTuning();
        return true;
    }
    if (g_overlay_visible.load(std::memory_order_acquire) && !dkr::runtime::hud::editor::active() &&
        !code_keyboard_visible && event->type == SDL_CONTROLLERBUTTONDOWN) {
        if (event->cbutton.button == SDL_CONTROLLER_BUTTON_A) {
            const int selected = g_overlay_sidebar_selection.load(std::memory_order_relaxed);
            if (dkr::library_ui::sidebar_input_blocked.load())
                return false;
            if (selected == dkr::library_ui::SidebarToggle) {
                dkr::library_ui::sidebar_toggle_requested.store(true);
                return true;
            }
            if (selected == kMenuPageCount) {
                g_overlay_sidebar_action.store(1, std::memory_order_release);
                return true;
            }
            if (selected == kMenuPageCount + 1) {
                g_overlay_sidebar_action.store(2, std::memory_order_release);
                return true;
            }
        }
        if (event->cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_UP ||
            event->cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_DOWN ||
            event->cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_LEFT ||
            event->cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_RIGHT) {
            // D-pad events continue to the ImGui content panel; sidebar items
            // carry NoNav and therefore cannot steal this focus.
        }
    }
#if !defined(DKR_IOS)
    // The SDL ImGui backend polls controller axes itself. During a race the
    // inspector stays attached even with the overlay hidden. Don't block the
    // next physical input poll on its frame lock for unused axis events.
    if (event->type == SDL_CONTROLLERAXISMOTION && !g_overlay_visible.load() &&
        dkr::runtime::netplay::experimental::owned_runtime_active() && !input_capture_active() &&
        !dkr::sdk2::tools_open.load() && !CameraTuningVisible())
        return false;
#endif
    return ForwardInspectorEvent(event);
}

bool dkr::runtime::ui::input_capture_active() {
    const auto phase = trial::practice_phase();
    if (phase != trial::PracticePhase::None && phase != trial::PracticePhase::Driving)
        return true;
    return dkr::library_ui::runtime_intro_visible.load() || dkr::runtime::time_trial::watching() ||
           trial::restart_confirmation_pending() || dkr::chat::captures_game_input() ||
           static_cast<bool>(dkr::runtime::magic_menu::selection()) ||
#if defined(__ANDROID__) || defined(DKR_IOS)
           dkr::runtime::mobile::editing() ||
#endif
           dkr::runtime::invites::dialog() || dkr::runtime::hud::editor::active() ||
           (g_capture_action != -1 && !g_capture_finished) ||
           dkr::runtime::platform::controller_mapping_progress().capturing ||
           g_online_code_keyboard_visible.load(std::memory_order_acquire);
}

void dkr::runtime::ui::toggle_overlay() {
    if (dkr::runtime::magic_menu::selection())
        return;
#if defined(__ANDROID__) || defined(DKR_IOS)
    dkr::runtime::mobile::clear();
#endif
    if (dkr::runtime::hud::editor::active()) {
        dkr::runtime::hud::editor::request_back();
        return;
    }
    if (!g_overlay_visible.load(std::memory_order_acquire))
        dkr::runtime::invites::focus_visible();
    const bool next = !g_overlay_visible.load(std::memory_order_acquire);
    g_overlay_page = 0;
    g_overlay_last_rendered_page.store(-1, std::memory_order_release);
    g_overlay_sidebar_selection.store(0, std::memory_order_release);
    g_overlay_sidebar_action.store(0, std::memory_order_release);
    g_overlay_visible.store(next, std::memory_order_release);
    g_overlay_focus_requested.store(next, std::memory_order_release);
}

bool dkr::runtime::ui::overlay_visible() {
    return dkr::runtime::invites::capture() || g_overlay_visible.load(std::memory_order_acquire) ||
           dkr::sdk2::tools_open.load();
}

dkr::runtime::ui::LifecycleRequest dkr::runtime::ui::lifecycle_request() {
    return g_lifecycle_request.load(std::memory_order_acquire);
}

void dkr::runtime::ui::reset_lifecycle_request() {
    g_lifecycle_request.store(LifecycleRequest::None, std::memory_order_release);
}

void dkr::runtime::ui::report_mod_error(std::string error) {
    g_mod_launch.report_error(std::move(error));
}

void dkr::runtime::ui::report_graphics_launch_error(std::string error) {
    g_graphics_launch_error = std::move(error);
    g_graphics_error_requested = true;
}

void dkr::runtime::ui::shutdown_online_mods() {
    // Explicitly join while DirectSession is alive, outside any SDL/network
    // locks. Never let cross-translation-unit static destruction own this.
    g_online_mod_sync.reset();
    dkr::online_stability::unbind_mod_sync(g_online_mod_link.get());
    g_online_mod_link.reset();
    g_online_mod_host_request.reset();
    g_online_mod_watching = false;
}

std::shared_ptr<const dkr::mods::online::RuntimeResources> dkr::runtime::ui::online_mod_resources() {
    const auto network = netplay::session().view();
    const auto& digest = network.room.manifest.mod_manifest_hash;
    if (digest.empty())
        return {};
    if (!g_online_mod_sync)
        throw dkr::mods::Error("The accepted online mods have no local preparation owner.");
    const auto proof = g_online_mod_sync->snapshot();
    if ((proof.phase != dkr::mods::online::SyncPhase::HostReady &&
         proof.phase != dkr::mods::online::SyncPhase::Verified) ||
        !proof.profile || !proof.runtime || proof.profile->digest != digest)
        throw dkr::mods::Error("The accepted lobby's mod resources are not locally verified. Rejoin the lobby.");
    return std::static_pointer_cast<const dkr::mods::online::RuntimeResources>(proof.runtime);
}

bool dkr::runtime::ui::queue_online_launch(bool host, std::string_view join_code) {
    if ((host && !join_code.empty()) || (!host && join_code.size() != 5))
        return false;
    const std::string code = NormalizeOnlineInvite(join_code);
    if (!host && !dkr::runtime::netplay::valid_quick_join_code(code))
        return false;
    g_online_launch_host = host;
    g_online_launch_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(60);
    g_online_launch_code = host ? std::string{} : code;
    g_page_navigation_request = kPageOnlineMp;
    g_online_page.section = OlSection::Play;
    return true;
}

void dkr::runtime::ui::report_online_game_end(std::string message, bool lobby_retained) {
    if (dkr::runtime::invites::return_pending())
        return;
    g_page_navigation_request = kPageOnlineMp;
    g_online_page.section = lobby_retained ? OlSection::Lobby : OlSection::Play;
    g_online_page.was_active = lobby_retained;
    g_online_page.was_joining = false;
    g_online_page.open_match_end = true;
    g_online_page.match_end_lobby_retained = lobby_retained;
    g_online_page.match_end_notice = std::move(message);
    g_online_error_notification.clear();
    g_online_failure_modal_requested = false;
    g_online_failure_modal_active = false;
}

#if defined(DKR_EXPERIMENTAL_RACE_TEST)
namespace {
// DKR_OWNED_CHECK_MODS: install every .nrm/.dkrcode in the directory through the
// ordinary Custom Magic Code library (import, select, approve, enable), as if
// the player had done it in the Mods page. Self-test only.
bool g_owned_check_mods = false;
// DKR_OWNED_CHECK_TRACKS_DIR: the Track Lab packages the self-test installed into its fresh profile.
bool g_owned_check_tracks = false;
bool InstallOwnedCheckMods(const std::filesystem::path& directory, std::string& error) {
    const auto wait = [&] {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(60);
        while (g_code_library.view()->busy || g_legacy_imports.snapshot().busy) {
            g_legacy_imports.tick();
            if (std::chrono::steady_clock::now() >= deadline) {
                error = "The mod library did not finish its work in time.";
                return false;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        return true;
    };
    std::vector<std::filesystem::path> files;
    for (const auto& entry : std::filesystem::directory_iterator(directory))
        if (entry.is_regular_file() && (entry.path().extension() == ".nrm" || entry.path().extension() == ".dkrcode"))
            files.push_back(entry.path());
    std::ranges::sort(files);
    if (files.empty()) {
        error = "DKR_OWNED_CHECK_MODS holds no .nrm or .dkrcode file: " + directory.string();
        return false;
    }
    for (const auto& file : files) {
        if (!wait() || !g_code_library.import_file(file) || !wait()) {
            if (error.empty())
                error = "Could not import " + file.string();
            return false;
        }
        if (!g_code_library.view()->error.empty()) {
            error = "Importing " + file.string() + " failed: " + g_code_library.view()->error;
            return false;
        }
    }
    const auto items = g_code_library.view()->items;
    if (items.size() < files.size()) {
        error = "The mod library kept fewer packages than DKR_OWNED_CHECK_MODS holds.";
        return false;
    }
    for (const auto& item : items) {
        if (!wait() || !g_code_library.select(item.digest) || !wait() || !g_code_library.approve(item.digest, true) ||
            !wait() || !g_code_library.enable(item.digest, true) || !wait()) {
            if (error.empty())
                error = "Could not enable " + item.id;
            return false;
        }
        std::fprintf(stderr, "[check][mods] installed id=%s version=%s digest=%s\n", item.id.c_str(),
                     item.version.c_str(), item.digest.c_str());
    }
    return true;
}
// Installs every .dkrmap folder or archive in `directory` into the self-test's disposable custom-tracks folder.
// Those are the courses the host then offers, exactly as an enabled library would.
bool InstallOwnedCheckTracks(const std::filesystem::path& directory, std::string& error) {
    std::vector<std::filesystem::path> packages;
    for (const auto& entry : std::filesystem::directory_iterator(directory))
        if (entry.path().extension() == ".dkrmap" || (entry.is_regular_file() && entry.path().extension() == ".zip"))
            packages.push_back(entry.path());
    std::ranges::sort(packages);
    if (packages.empty()) {
        error = "DKR_OWNED_CHECK_TRACKS_DIR holds no .dkrmap folder or .zip archive: " + directory.string();
        return false;
    }
    for (const auto& package : packages) {
        std::string reason;
        if (!dkr::runtime::custom_tracks::install(package, reason)) {
            error = "Could not install " + package.filename().string() + ": " + reason;
            return false;
        }
        std::fprintf(stderr, "[check][tracks] installed %s\n", package.filename().string().c_str());
    }
    return true;
}
} // namespace
bool dkr::runtime::ui::configure_owned_online_check(const rom::Identity& identity, const std::filesystem::path& rom,
                                                    bool host, unsigned players, std::string& error) {
    // `[check][state]` cadence in confirmed frames (1 to 100, default 30), for
    // host and joiner alike; only this self-test entry point ever turns it on.
    {
        unsigned every = 30;
        if (const char* text = std::getenv("DKR_OWNED_CHECK_STATE_EVERY"); text && *text) {
            unsigned number = 0;
            bool valid = true;
            for (const char* at = text; *at; ++at) {
                valid = valid && *at >= '0' && *at <= '9' && number <= 100;
                number = number * 10 + unsigned(*at - '0');
            }
            if (valid && number >= 1 && number <= 100)
                every = number;
        }
        dkr::runtime::netplay::experimental::set_check_state_log_interval(every);
    }
    // Self-test hooks for the live cross-architecture state check.
    {
        // DKR_OWNED_CHECK_MY_RACER=1: show this peer's own racer full screen
        // (the local presentation pass) instead of the split screen.
        if (const char* mine = std::getenv("DKR_OWNED_CHECK_MY_RACER"); mine && mine[0] == '1' && !mine[1])
            dkr::runtime::online_view::requested_layout = dkr::runtime::online_view::Layout::MyRacer;
        const char* verify = std::getenv("DKR_OWNED_CHECK_VERIFY");
        dkr::runtime::netplay::experimental::set_check_verify_forced(verify && std::string_view(verify) == "1");
        unsigned corrupt = 0;
        if (const char* text = std::getenv("DKR_OWNED_CHECK_CORRUPT_STATE_AT"); text && *text) {
            bool valid = true;
            for (const char* at = text; *at; ++at) {
                valid = valid && *at >= '0' && *at <= '9' && corrupt < 10000000U;
                corrupt = corrupt * 10 + unsigned(*at - '0');
            }
            if (!valid)
                corrupt = 0;
        }
        dkr::runtime::netplay::experimental::set_check_corrupt_state_at(corrupt);
    }
    if (const char* mods = std::getenv("DKR_OWNED_CHECK_MODS"); mods && *mods) {
        const std::filesystem::path directory = std::filesystem::u8path(mods);
        std::error_code status;
        if (!directory.is_absolute() || !std::filesystem::is_directory(directory, status)) {
            error = "DKR_OWNED_CHECK_MODS must be an absolute path to an existing directory.";
            return false;
        }
        // The fresh-profile launcher starts asynchronous library scans; let them finish first.
        const auto ready = std::chrono::steady_clock::now() + std::chrono::seconds(30);
        while (g_vehicle_library.view()->busy || g_legacy_imports.snapshot().busy || g_code_library.view()->busy) {
            g_legacy_imports.tick();
            if (std::chrono::steady_clock::now() >= ready) {
                error = "The isolated mod library scan timed out.";
                return false;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        if (!InstallOwnedCheckMods(directory, error))
            return false;
        g_owned_check_mods = true;
        // Mod preparation checks the lobby against the Game Pak this run was started with.
        g_online_mod_selected_rom = rom;
    }
    // DKR_OWNED_CHECK_CHARACTERS_DIR: a copy of a prepared character library (a profile's mods/legacy folder).
    // Every disposable profile takes it over, which saves each joiner the minutes of preparing the same characters;
    // with DKR_OWNED_CHECK_CHARACTERS_DOWNLOAD=1 only the host does and joiners get them through the lobby.
    if (const char* characters = std::getenv("DKR_OWNED_CHECK_CHARACTERS_DIR"); characters && *characters) {
        const std::filesystem::path directory = std::filesystem::u8path(characters);
        std::error_code status;
        if (!directory.is_absolute() || !std::filesystem::is_directory(directory, status)) {
            error = "DKR_OWNED_CHECK_CHARACTERS_DIR must be an absolute path to an existing directory.";
            return false;
        }
        const char* download = std::getenv("DKR_OWNED_CHECK_CHARACTERS_DOWNLOAD");
        if (host || !download || std::string_view(download) != "1") {
            // Digest-named folders nest past MAX_PATH; use the library's own long-path form.
            std::filesystem::copy(
                dkr::mods::private_storage_path(directory),
                dkr::mods::private_storage_path(g_config_directory / "mods" / "legacy"),
                std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing, status);
            if (status) {
                error = "Could not copy the character library: " + status.message();
                return false;
            }
            g_legacy_imports.refresh();
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(60);
            while (g_legacy_imports.snapshot().busy && std::chrono::steady_clock::now() < deadline) {
                g_legacy_imports.tick();
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        }
        g_owned_check_mods = true;
        g_online_mod_selected_rom = rom;
    }
    if (const char* tracks = std::getenv("DKR_OWNED_CHECK_TRACKS_DIR"); tracks && *tracks) {
        const std::filesystem::path directory = std::filesystem::u8path(tracks);
        std::error_code status;
        if (!directory.is_absolute() || !std::filesystem::is_directory(directory, status)) {
            error = "DKR_OWNED_CHECK_TRACKS_DIR must be an absolute path to an existing directory.";
            return false;
        }
        // Only the host offers courses. Isolated loopback tests can preinstall
        // the same private course on joiners without publishing it to the Library.
        const char* fixture = std::getenv("DKR_OWNED_CHECK_PREINSTALL_TRACKS");
        const bool preinstall =
            fixture && std::string_view(fixture) == "1" && std::getenv("DKR_OWNED_CHECK_LOCAL_SIGNAL");
        if ((host || preinstall) && !InstallOwnedCheckTracks(directory, error))
            return false;
        g_owned_check_tracks = true;
        // Mod preparation checks the lobby against the Game Pak this run was started with.
        g_online_mod_selected_rom = rom;
    }
    if (const char* track = std::getenv("DKR_OWNED_CHECK_TRACK"); track && *track) {
        namespace check = dkr::runtime::netplay::experimental;
        const std::string_view text(track);
        const int world =
            text.size() == 1 && text[0] >= '0' && text[0] <= '0' + check::kCheckCourseCustomRow ? text[0] - '0' : -1;
        if (world < 0) {
            error = "DKR_OWNED_CHECK_TRACK must be a world index 0 to 3 (a fresh save unlocks one track per world), "
                    "or 4 for the first DKR_OWNED_CHECK_TRACKS_DIR course.";
            return false;
        }
        if (world == check::kCheckCourseCustomRow && !g_owned_check_tracks) {
            error = "DKR_OWNED_CHECK_TRACK=4 races the first Track Lab course, so it needs DKR_OWNED_CHECK_TRACKS_DIR.";
            return false;
        }
        check::set_check_course_world(world);
        if (world == check::kCheckCourseCustomRow)
            std::fprintf(stderr, "[check][course] steering to the first Track Lab course (default vehicle)\n");
        else
            std::fprintf(stderr, "[check][course] steering to world %d (first track, default vehicle)\n", world);
    }
    // DKR_OWNED_CHECK_ADVENTURE=1: Game Select's Adventure and a new save
    // (experimental_runtime.cpp's scripted menus; online owned sessions have
    // JOINTVENTURE on by themselves). DKR_OWNED_CHECK_JV_ROUTE then takes exits
    // on the lead's behalf (probe_jointventure.cpp).
    if (const char* adventure = std::getenv("DKR_OWNED_CHECK_ADVENTURE");
        adventure && std::string_view(adventure) == "1")
        std::fprintf(stderr, "[check][jointventure] Game Select picks Adventure, a new save\n");
    if (const char* minigame = std::getenv("DKR_OWNED_CHECK_MINIGAME"); minigame && *minigame) {
        namespace check = dkr::runtime::netplay::experimental;
        if (minigame[1] || minigame[0] < '0' || minigame[0] >= '0' + check::kCheckCourseWorlds) {
            error = "DKR_OWNED_CHECK_MINIGAME must be a world index 0 to 3.";
            return false;
        }
        check::g_check_minigame_world.store(minigame[0] - '0');
        std::fprintf(stderr, "[check][minigame] steering to the minigame of world %c, then to a race\n", minigame[0]);
    }
    if (const char* missing = std::getenv("DKR_OWNED_CHECK_MISSING_TARGET");
        missing && std::string_view(missing) == "1")
        dkr::online_presentation::test_fixture::missing_gpu_target = true;
    if (const char* delay = std::getenv("DKR_OWNED_CHECK_RECEIVE_MS")) {
        const unsigned value = unsigned(std::strtoul(delay, nullptr, 10));
        dkr::online_presentation::test_receive_delay::arm(value, 15);
        std::fprintf(stderr, "[online][isolated-check] receive-delay-ms=%u jitter-ms=15; test profile only\n", value);
    }
    if (const char* full = std::getenv("DKR_OWNED_CHECK_DELIVERY_MS")) {
        const unsigned delay = unsigned(std::strtoul(full, nullptr, 10));
        const auto number = [](const char* key) {
            const char* v = std::getenv(key);
            return v ? unsigned(std::strtoul(v, nullptr, 10)) : 0U;
        };
        if (!dkr::online_stability::qualification_delivery::arm(delay, number("DKR_OWNED_CHECK_JITTER_MS"),
                                                                number("DKR_OWNED_CHECK_SPIKE_MS"),
                                                                number("DKR_OWNED_CHECK_LOSS_EVERY"))) {
            error = "Invalid isolated full-lobby delivery profile";
            return false;
        }
        std::fprintf(stderr, "[online][isolated-check] all-route-delivery-ms=%u; disposable-profile only\n", delay);
    }
    auto& online = netplay::session();
    if (!identity.supported() || players < 2 || players > netplay::kSupportedOnlinePlayers ||
        !online.enable_owned_backend(netplay::experimental::runtime_available(identity.revision))) {
        error = "Invalid isolated owned online check.";
        return false;
    }
    if (const char* test = std::getenv("DKR_OWNED_CHECK_MOD_STORE"); test && std::string_view(test) == "1") {
        g_store_overlay_test = true;
        g_store_overlay_test_after = std::chrono::steady_clock::now() + std::chrono::seconds(70);
    }
    LibraryNavigationCheckInit();
    // This function is reachable only after the NEW isolated-profile check.
    // Compare the public Modern preset without altering a real user's setup.
    if (const char* modern = std::getenv("DKR_OWNED_CHECK_MODERN");
        modern && std::string_view(modern) == "1" && !software_renderer::accurate_required()) {
        auto config = ultramodern::renderer::get_graphics_config();
        enhancements::set_presentation_profile(enhancements::PresentationProfile::Modern);
        ApplyProfileGraphics(config, enhancements::PresentationProfile::Modern);
        if (const char* api = std::getenv("DKR_OWNED_CHECK_API"); api && std::string_view(api) == "Vulkan")
            config.api_option = GraphicsApi::Vulkan;
        // Private isolated checks only: an explicit comparable FPS target.
        if (const char* rate = std::getenv("DKR_OWNED_CHECK_FPS")) {
            const std::string_view text(rate);
            if (text == "60" || text == "120" || text == "180") {
                config.rr_option = ultramodern::renderer::RefreshRate::Manual;
                config.rr_manual_value = std::atoi(rate);
            }
        }
        if (const char* focus = std::getenv("DKR_OWNED_CHECK_FULLSCREEN"); focus && std::string_view(focus) == "1") {
            config.ar_option = ultramodern::renderer::AspectRatio::Expand;
            dkr::runtime::online_view::requested_layout = dkr::runtime::online_view::Layout::MyRacer;
        }
        if (const char* match = std::getenv("DKR_OWNED_CHECK_MATCH_WINDOW"); match && std::string_view(match) == "1") {
            dkr::display::preference = {dkr::display::Aspect::Window, 0, 1};
            dkr::display::publish();
            dkr::runtime::hud::set_mode(dkr::runtime::hud::LayoutMode::FitToViewport);
        } else if (const char* hd = std::getenv("DKR_OWNED_CHECK_HD"); hd && std::string_view(hd) == "1") {
            dkr::display::preference = {dkr::display::Aspect::Wide, 1080, 1};
            dkr::display::publish();
        }
        ultramodern::renderer::set_graphics_config(config);
    }
    online.configure_manifest(BuildNetplayManifest(identity));
    // The diagnostic requires a new, empty profile. Seed only the in-memory
    // session save; never create or replace a single-player save for this check.
    auto bytes = saves::codec::blank_bytes();
    online.configure_session_save(std::move(bytes), saves::install_synchronized_online_adventure);
    if (!host && std::getenv("DKR_OWNED_CHECK_WATCH") &&
        std::string_view(std::getenv("DKR_OWNED_CHECK_WATCH")) == "1") {
        dkr::runtime::spectators::request_party_join(&online, true);
        std::fprintf(stderr, "[spectator][qualification] watch=1; fresh-profile=1\n");
        return true;
    }
    if (std::getenv("DKR_OWNED_CHECK_CARS") || std::getenv("DKR_OWNED_CHECK_ROAD_WHEELS") || g_owned_check_mods ||
        g_owned_check_tracks) {
        g_online_mod_identity = identity;
        dkr::runtime::vehicles::lighting::owned_car_check = std::getenv("DKR_OWNED_CHECK_CARS") != nullptr;
        dkr::runtime::vehicles::lighting::owned_road_wheel_check =
            std::getenv("DKR_OWNED_CHECK_ROAD_WHEELS") != nullptr;
        dkr::runtime::vehicles::lighting::owned_check_pump = [] {
            PumpOnlineMods();
            if (!g_online_mod_sync)
                return;
            const auto view = g_online_mod_sync->snapshot();
            if (view.phase == dkr::mods::online::SyncPhase::Review && view.manifest) {
                const bool cars_only = view.manifest->code.empty() && !view.manifest->content.empty() &&
                                       std::ranges::all_of(view.manifest->content, [](const auto& content) {
                                           return content.kind == dkr::mods::online::CarContent;
                                       });
                // This check accepts data-only cars from its disposable local
                // host. It never auto-approves executable code or keeps mods.
                const bool characters_only = dkr::runtime::vehicles::lighting::owned_road_wheel_check &&
                                             view.manifest->code.empty() && !view.manifest->content.empty() &&
                                             std::ranges::all_of(view.manifest->content, [](const auto& content) {
                                                 return content.kind == dkr::mods::online::Kind::Character;
                                             });
                // DKR_OWNED_CHECK_MODS or DKR_OWNED_CHECK_TRACKS_DIR: this peer accepts the lobby's
                // exact offer, code included.
                if (g_owned_check_mods || g_owned_check_tracks)
                    g_online_mod_sync->consent(true, false, view.offer);
                else
                    g_online_mod_sync->consent(cars_only || characters_only, false);
            }
        };
    }
    // This entry point is guarded by the NEW disposable-profile requirement.
    // Explicit qualification values never replace a player's saved settings.
    auto qualification_number = [](const char* name, int fallback, int minimum, int maximum) {
        const char* value = std::getenv(name);
        if (!value || !*value)
            return fallback;
        unsigned number = 0;
        for (const char* at = value; *at; ++at) {
            if (*at < '0' || *at > '9' || number > 100)
                return fallback;
            number = number * 10 + unsigned(*at - '0');
        }
        return number >= unsigned(minimum) && number <= unsigned(maximum) ? int(number) : fallback;
    };
    // Disposable local peers can exercise real thumbnail delivery without
    // reading any signed-in profile, downloading a picture or opening a mic.
    const auto badge = qualification_number("DKR_OWNED_CHECK_BADGE", 0, 0, 8);
    if (const char* local = std::getenv("DKR_OWNED_CHECK_LOCAL_SIGNAL");
        badge && local && std::string_view(local) == "1") {
        constexpr unsigned digits[] = {0, 0x24, 0x5d, 0x6d, 0x2e, 0x6b, 0x7b, 0x25, 0x7f};
        constexpr unsigned colours[] = {0,        0xb72035, 0x2457bc, 0x037860, 0xb74d06,
                                        0x7533c3, 0x006981, 0xa22079, 0x282d47};
        dkr::faces::Image mark{};
        const unsigned colour = colours[badge];
        mark.fill(dkr::faces::pixel((colour >> 16) & 255, (colour >> 8) & 255, colour & 255));
        for (unsigned y = 3; y < 15; ++y)
            for (unsigned x = 5; x < 13; ++x) {
                const unsigned segment = y < 5 ? 1 : y >= 13 ? 64 : (y == 8 || y == 9) ? 8 : 0;
                const unsigned side = x < 7 ? (y < 9 ? 2 : 16) : x >= 11 ? (y < 9 ? 4 : 32) : 0;
                if (digits[badge] & (segment | side))
                    mark[y * dkr::faces::Size + x] = 0xffff;
            }
        // Optional, fixed-size RGB565 fixture for the local eight-peer display
        // check. Never read the signed-in profile or accept a file or URL.
        if (const char* raw = std::getenv("DKR_OWNED_CHECK_BADGE_565"); raw && *raw) {
            const std::string_view hex(raw);
            if (hex.size() != mark.size() * 4) {
                error = "Invalid test portrait size.";
                return false;
            }
            for (std::size_t i = 0; i < mark.size(); ++i) {
                const auto* first = raw + i * 4;
                const auto result = std::from_chars(first, first + 4, mark[i], 16);
                if (result.ec != std::errc{} || result.ptr != first + 4) {
                    error = "Invalid test portrait pixel.";
                    return false;
                }
            }
        }
        dkr::faces::room.own(true, mark);
        dkr::runtime::online_view::requested_label_size = 150;
        dkr::runtime::online_view::requested_labels = dkr::runtime::online_view::Labels::NameAndPosition;
    }
    if (!host) {
        dkr::runtime::spectators::request_party_join(&online, false);
        return true;
    }
    g_online_experimental_rollback = true;
    g_online_maximum_players = int(players);
    g_online_automatic_delay =
        std::getenv("DKR_OWNED_CHECK_DYNAMIC") && std::string_view(std::getenv("DKR_OWNED_CHECK_DYNAMIC")) == "1";
    g_online_allow_spectators =
        !(std::getenv("DKR_OWNED_CHECK_PARTY") && std::string_view(std::getenv("DKR_OWNED_CHECK_PARTY")) == "0");
    g_online_manual_delay = 1;
    g_online_rollback_window = 6;
    g_online_manual_delay = qualification_number("DKR_OWNED_CHECK_DELAY", 1, 0, 9);
    g_online_rollback_window = qualification_number("DKR_OWNED_CHECK_WINDOW", 6, 2, 20);
    std::fprintf(stderr, "[rollback][qualification] auto=%u delay=%u window=%u fresh-profile=1\n",
                 unsigned(g_online_automatic_delay), unsigned(g_online_manual_delay),
                 unsigned(g_online_rollback_window));
    g_online_save_seed_mode = int(saves::OnlineSaveSeedMode::Fresh);
    OnlineHostRequest request;
    request.manifest = BuildNetplayManifest(identity);
    request.rules.maximum_players = std::uint8_t(players);
    request.rules.synchronization = netplay::SynchronizationMode::ExperimentalRollback;
    request.rules.automatic_input_delay = g_online_automatic_delay;
    request.rules.manual_input_delay = std::uint8_t(g_online_manual_delay);
    request.rules.rollback_window = std::uint8_t(g_online_rollback_window);
    // DKR_OWNED_CHECK_FULL_DETAIL=1: the self-test host creates a Full detail lobby.
    if (const char* full = std::getenv("DKR_OWNED_CHECK_FULL_DETAIL"); full && full[0] == '1' && !full[1])
        request.rules.full_detail = true;
    // DKR_OWNED_CHECK_ADVENTURE=1: the self-test host creates an Adventure lobby.
    if (const char* adventure = std::getenv("DKR_OWNED_CHECK_ADVENTURE");
        adventure && adventure[0] == '1' && !adventure[1])
        request.rules.adventure = true;
    request.save_mode = saves::OnlineSaveSeedMode::Fresh;
    // DKR_OWNED_CHECK_CLEARED=1: the disposable profile gets a save with every course cleared and the lobby
    // copies it, so Track Select offers each vehicle a track allows. DKR_OWNED_CHECK_MINIGAME needs the four keys.
    const char* cleared = std::getenv("DKR_OWNED_CHECK_CLEARED");
    const bool all_cleared = cleared && std::string_view(cleared) == "1";
    const bool keys = netplay::experimental::check_minigame_world() >= 0;
    if (all_cleared || keys) {
        saves::codec::SaveImage image;
        if (!saves::codec::decode(saves::codec::blank_bytes(), image, &error))
            return false;
        if (all_cleared)
            image.slots[0].course_status.fill(2);
        if (keys)
            image.slots[0].keys = 0x1E; // One bit for each world, from 1.
        if (!saves::commit_adventure(image, error))
            return false;
        request.save_mode = saves::OnlineSaveSeedMode::CopySinglePlayer;
    }
    request.room = g_online_room_name;
    request.name = netplay::check_names::choose();
    std::fprintf(stderr, "[check][name] %s\n", request.name.c_str());
    if (std::getenv("DKR_OWNED_CHECK_CARS") || std::getenv("DKR_OWNED_CHECK_ROAD_WHEELS") || g_owned_check_mods ||
        g_owned_check_tracks) {
        // The fresh-profile launcher starts asynchronous library scans. Let
        // those release their ordinary library locks before freezing cars.
        const auto ready = std::chrono::steady_clock::now() + std::chrono::seconds(30);
        while (g_vehicle_library.view()->busy || g_legacy_imports.snapshot().busy || g_code_library.view()->busy) {
            g_legacy_imports.tick();
            if (std::chrono::steady_clock::now() >= ready) {
                error = "The isolated car library scan timed out.";
                return false;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        auto settings = OnlineModSettings();
        std::vector<std::filesystem::path> labs;
        if (g_owned_check_tracks)
            for (const auto& track : dkr::runtime::custom_tracks::tracks())
                if (track.enabled)
                    labs.push_back(track.source);
        if (!g_online_mod_sync ||
            !g_online_mod_sync->prepare_host(
                settings, g_config_directory / "mods" / "legacy", std::move(labs),
                std::string(dkr::mods::online::asset_revision(identity.revision)), true,
                OnlineModRuntimePreparation(settings.imported_roms, request.rules.synchronization))) {
            error = "The isolated car preparation could not start.";
            return false;
        }
        g_online_mod_host_request = request;
        return true;
    }
    if (!FinishOnlineLobby(request, {}, 0)) {
        error = g_online_action_status;
        return false;
    }
    return true;
}
#endif
