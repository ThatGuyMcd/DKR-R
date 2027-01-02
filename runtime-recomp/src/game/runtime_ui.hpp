#pragma once

#include <filesystem>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

// The launcher requests a handoff. Main performs it only after shutdown.
namespace dkr::runtime::classic {
inline std::filesystem::path pending;
inline unsigned lobby = 0;
} // namespace dkr::runtime::classic

namespace dkr::mods {
struct PreparedModLaunch;
}
namespace dkr::mods::online {
class RuntimeResources;
}
namespace dkr::runtime::rom {
struct Identity;
}

struct SDL_Window;
typedef union SDL_Event SDL_Event;

namespace RT64 {
struct Application;
}

namespace dkr::runtime::ui {

// Launcher thread only. Capacity includes the terminating NUL (maximum 4097).
// Keep stable field IDs in callbacks. The keyboard can outlive the input row.
void request_text_keyboard(const char* heading, const std::string& value, std::size_t capacity,
                           std::function<void(const std::string&)> accept, bool allow_empty = true,
                           std::function<void()> cancel = {});
// Call before EndPopup for a nested editor. The launcher draws root requests.
void draw_text_keyboard();
bool text_keyboard_open();

enum class LifecycleRequest : std::uint8_t {
    None = 0,
    StopGame,
    Exit,
    Restart,
};

struct StartupResult {
    bool start_game = false;
    LifecycleRequest lifecycle_request = LifecycleRequest::None;
    std::filesystem::path rom_path;
    std::filesystem::path launcher_rom_path;
    std::shared_ptr<const dkr::mods::PreparedModLaunch> mods;
};

void configure(const std::filesystem::path& config_directory, bool lab_test = false);
void shutdown_online_mods();
void shutdown_dialog_jobs();
// Game stopped / launch admission only. Empty means a vanilla manifest.
// Throws rather than silently launching if an accepted mod proof is missing.
std::shared_ptr<const dkr::mods::online::RuntimeResources> online_mod_resources();
void persist_settings();
// --self-test-settings: load <directory>/dkr-port-settings.ini (defaults when
// absent), save it back through the normal writer, and report whether the file
// exists afterwards. Touches no other runtime state.
bool self_test_settings(const std::filesystem::path& directory);
// Called only after an explicitly selected renderer backend fails and RT64
// successfully recovers with Automatic. Persist the recovered choice so the
// next launch does not repeat the same failure loop.
void persist_graphics_api_fallback();
// The bounded software return path is used after experimental failure, and
// also after graceful experimental GPU retirement on Windows. It does not
// change the selected graphics API or settings for the next game launch.
StartupResult run_startup_screen(SDL_Window* window, const std::filesystem::path& preselected_rom = {},
                                 bool software_failure_recovery = false);

void prepare_overlay(RT64::Application& application);
void attach(RT64::Application& application);
void detach(RT64::Application& application);
void draw(RT64::Application& application, float packed_hud_aspect = 0.F);
bool draw_replay_video_inputs(RT64::Application& application);
void show_run_return_cover(bool force = false);
bool handle_runtime_event(SDL_Event* event);
// Once per event pump, after the events: captures the pointer for the Modern
// camera's mouse orbit while racing, and lets it go when anything needs it.
void update_camera_mouse();
bool input_capture_active();
void toggle_overlay();
bool overlay_visible();
LifecycleRequest lifecycle_request();
void reset_lifecycle_request();
void report_mod_error(std::string error);
void report_graphics_launch_error(std::string error);
// Main/event thread only, after both experimental game workers have joined.
void report_online_game_end(std::string message, bool lobby_retained);
// --online-host / --online-join <code>: open DKR-R Online and press CREATE LOBBY (then
// copy the new lobby code) or REQUEST TO JOIN once the launcher could do it by hand.
// False for an invalid code.
bool queue_online_launch(bool host, std::string_view join_code);
#if defined(DKR_EXPERIMENTAL_RACE_TEST)
// Isolated diagnostic entry: same manifest/save/host actions as the real UI.
bool configure_owned_online_check(const rom::Identity& identity, const std::filesystem::path& rom, bool host,
                                  unsigned players, std::string& error);
#endif

} // namespace dkr::runtime::ui
