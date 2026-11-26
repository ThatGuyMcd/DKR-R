// Switch diagnostics and lifecycle. Nothing here touches the renderer, so the
// same TU serves the RT64-off M1 build and the product build.
#include "switch_platform.h"

extern "C" {
#include <switch.h>
}

#include <cstdio>
#include <cerrno>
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

void* game_window() {
    return nwindowGetDefault();
}

void window_size(int& width, int& height) {
    u32 vi_width = 0;
    u32 vi_height = 0;
    if (R_SUCCEEDED(nwindowGetDimensions(nwindowGetDefault(), &vi_width, &vi_height)) && vi_width != 0 &&
        vi_height != 0) {
        width = static_cast<int>(vi_width);
        height = static_cast<int>(vi_height);
        return;
    }
    width = 1280;
    height = 720;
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
