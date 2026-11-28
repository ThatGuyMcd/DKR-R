#pragma once

#include <cstdint>
#include <filesystem>

// Platform glue for the Switch port that is independent of the renderer:
// diagnostics, build identity and memory accounting. The SDL2 audio/input
// paths live in runtime_platform.cpp beside the other host backends.
namespace dkr::switch_platform {

// Horizon free memory from the kernel counters, or 0 when unavailable.
std::uint64_t available_memory_bytes();

// Create every ancestor of `path`. std::filesystem::create_directories tries
// to mkdir the literal "sdmc:" root name, which Horizon rejects; this walks
// the components and ignores EEXIST (and the root-name attempt).
bool ensure_directories(const std::filesystem::path& path);

// Append one line to sdmc:/switch/DKR-R/boot.log. A console has no visible
// stderr, so this file is the diagnostic channel before the runtime log opens.
void log_boot_marker(const char* text);

// The VI window RT64 presents into (nwindowGetDefault, a NWindow*).
void* game_window();

// Configure the VI window for the current operation mode: 1280x720 in
// handheld/tabletop, 1920x1080 docked. Safe before the renderer registers
// swapchain buffers.
void initialise_window();

// Poll the operation mode from the main thread (rate-limited) and mark a
// pending resolution change.
void refresh_window_mode();

// True once the operation mode changed and the swapchain must be rebuilt.
bool window_mode_changed();

// Set the new NWindow dimensions. Only valid after the previous swapchain has
// released its buffers.
void apply_window_mode();

// Current VI render target size (docked 1920x1080, otherwise 1280x720).
void window_size(int& width, int& height);

// Horizon's presentation rate, 60 Hz docked and handheld.
int display_refresh_rate();

// One line each: firmware, applet type, build identity and free memory.
void log_environment();

} // namespace dkr::switch_platform
