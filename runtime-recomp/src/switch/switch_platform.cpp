// Switch diagnostics and lifecycle. Nothing here touches the renderer, so the
// same TU serves the RT64-off M1 build and the product build.
#include "switch_platform.h"

extern "C" {
#include <switch.h>
}

#include <cstdio>
#include <cerrno>
#include <atomic>
#include <sys/stat.h>

namespace dkr::switch_platform {
namespace {
constexpr const char* kBootDirectory = "sdmc:/switch/DKR-R";
constexpr const char* kBootLog = "sdmc:/switch/DKR-R/boot.log";
} // namespace

bool ensure_directories(const std::filesystem::path& path) {
    bool good = true;
    std::filesystem::path current;
    for (const auto& part : path) {
        current /= part;
        // POSIX path grammar treats "sdmc:" as a plain component, but it is
        // the mount root on Horizon; never try to mkdir it.
        const auto text = current.native();
        if (!text.empty() && text.back() == ':')
            continue;
        if (mkdir(current.c_str(), 0777) != 0 && errno != EEXIST) {
            struct stat status {};
            if (stat(current.c_str(), &status) != 0 || !S_ISDIR(status.st_mode))
                good = false;
        }
    }
    return good;
}

void log_boot_marker(const char* text) {
    // Plain C calls: this runs from an ELF constructor, possibly before the
    // C++ runtime is ready, and must never throw.
    mkdir(kBootDirectory, 0777);
    std::FILE* file = std::fopen(kBootLog, "a");
    if (file == nullptr)
        return;
    std::fprintf(file, "%s\n", text);
    std::fclose(file);
}

namespace {
// Target VI resolution follows the operation mode: 1080p docked, 720p in
// handheld and tabletop. Written by the main thread, read by the present
// thread when it decides whether the swapchain needs rebuilding.
std::atomic<int> g_vi_width{1280};
std::atomic<int> g_vi_height{720};
std::atomic<int> g_vi_mode{-1};
std::atomic<bool> g_vi_mode_pending{false};

void set_target_mode(int mode) {
    const bool docked = mode == static_cast<int>(AppletOperationMode_Console);
    g_vi_width.store(docked ? 1920 : 1280, std::memory_order_relaxed);
    g_vi_height.store(docked ? 1080 : 720, std::memory_order_relaxed);
}
} // namespace

void* game_window() {
    return nwindowGetDefault();
}

void initialise_window() {
    const int mode = static_cast<int>(appletGetOperationMode());
    g_vi_mode.store(mode, std::memory_order_relaxed);
    set_target_mode(mode);
    const u32 width = static_cast<u32>(g_vi_width.load(std::memory_order_relaxed));
    const u32 height = static_cast<u32>(g_vi_height.load(std::memory_order_relaxed));
    const Result rc = nwindowSetDimensions(nwindowGetDefault(), width, height);
    g_vi_mode_pending.store(false, std::memory_order_release);
    std::fprintf(stderr, "[boot][switch] VI mode=%s resolution=%ux%u%s\n",
                 mode == static_cast<int>(AppletOperationMode_Console) ? "docked" : "handheld", width, height,
                 R_SUCCEEDED(rc) ? "" : " (set failed)");
}

void refresh_window_mode() {
    // appletGetOperationMode is an IPC call; once per second is enough for
    // dock/undock and avoids per-frame service traffic.
    static unsigned poll = 0;
    if ((poll++ % 30) != 0)
        return;
    const int mode = static_cast<int>(appletGetOperationMode());
    if (mode == g_vi_mode.load(std::memory_order_relaxed))
        return;
    g_vi_mode.store(mode, std::memory_order_relaxed);
    set_target_mode(mode);
    g_vi_mode_pending.store(true, std::memory_order_release);
    std::fprintf(stderr, "[boot][switch] operation mode changed; pending resolution %dx%d\n",
                 g_vi_width.load(std::memory_order_relaxed), g_vi_height.load(std::memory_order_relaxed));
}

bool window_mode_changed() {
    return g_vi_mode_pending.load(std::memory_order_acquire);
}

void apply_window_mode() {
    const u32 width = static_cast<u32>(g_vi_width.load(std::memory_order_relaxed));
    const u32 height = static_cast<u32>(g_vi_height.load(std::memory_order_relaxed));
    const Result rc = nwindowSetDimensions(nwindowGetDefault(), width, height);
    g_vi_mode_pending.store(false, std::memory_order_release);
    std::fprintf(stderr, "[boot][switch] VI resolution applied %ux%u%s\n", width, height,
                 R_SUCCEEDED(rc) ? "" : " (set failed)");
}

void window_size(int& width, int& height) {
    width = g_vi_width.load(std::memory_order_relaxed);
    height = g_vi_height.load(std::memory_order_relaxed);
}

int display_refresh_rate() {
    // Horizon presents the VI layer at 60 Hz in both docked and handheld
    // modes; the environment exposes no per-mode refresh query.
    return 60;
}

std::uint64_t available_memory_bytes() {
    u64 total = 0;
    u64 used = 0;
    if (R_FAILED(svcGetSystemInfo(&total, InfoType_TotalMemorySize, 0, 0)) ||
        R_FAILED(svcGetSystemInfo(&used, InfoType_UsedMemorySize, 0, 0)) || total <= used)
        return 0;
    return total - used;
}

void log_environment() {
    const u32 version = hosversionGet();
    const AppletType applet = appletGetAppletType();
    char marker[256]{};
    std::snprintf(marker, sizeof(marker), "[boot][switch] firmware %u.%u.%u applet=%d free=%llu MiB build=%s",
                  HOSVER_MAJOR(version), HOSVER_MINOR(version), HOSVER_MICRO(version), static_cast<int>(applet),
                  static_cast<unsigned long long>(available_memory_bytes() / (1024ULL * 1024ULL)),
                  DKR_RELEASE_VERSION);
    log_boot_marker(marker);
    std::fprintf(stderr, "%s\n", marker);
    std::fprintf(stderr, "[boot][switch] fixed layout: ROM sdmc:/switch/DKR-R/dkr.z64, data sdmc:/switch/DKR-R\n");
}

} // namespace dkr::switch_platform
