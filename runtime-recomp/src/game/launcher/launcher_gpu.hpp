#pragma once
#include "launcher_render_policy.hpp"

#include <SDL.h>
#include <cstdio>
#include <cstring>

namespace dkr::runtime::launcher {

// Switch on the SDL window thread. SDL's desktop flag includes the exclusive
// bit, so comparing only SDL_WINDOW_FULLSCREEN loses fullscreen-to-fullscreen changes.
inline bool apply_window_mode(SDL_Window* window, bool full, bool exclusive) {
    if (!window)
        return false;
    const Uint32 previous = SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN_DESKTOP;
    const Uint32 target = !full ? 0U : exclusive ? SDL_WINDOW_FULLSCREEN : SDL_WINDOW_FULLSCREEN_DESKTOP;
    if (previous == target && (full || !(SDL_GetWindowFlags(window) & SDL_WINDOW_BORDERLESS)))
        return true;
    SDL_DisplayMode desktop{};
    if (target == SDL_WINDOW_FULLSCREEN) {
        const int monitor = SDL_GetWindowDisplayIndex(window);
        if (monitor < 0 || SDL_GetDesktopDisplayMode(monitor, &desktop) != 0)
            return false;
    }
    SDL_DisplayMode saved{};
    const bool restore_mode = previous == SDL_WINDOW_FULLSCREEN && SDL_GetWindowDisplayMode(window, &saved) == 0;
    if (previous && SDL_SetWindowFullscreen(window, 0) != 0)
        return false;
    // Do not leave a borderless window style underneath the fullscreen surface.
    if (SDL_GetWindowFlags(window) & SDL_WINDOW_BORDERLESS)
        SDL_SetWindowBordered(window, SDL_TRUE);
    if (SDL_SetWindowDisplayMode(window, target == SDL_WINDOW_FULLSCREEN ? &desktop : nullptr) == 0 &&
        (!target || SDL_SetWindowFullscreen(window, target) == 0)) {
        // A replacement surface can inherit the fullscreen client rectangle
        // as its windowed bounds. Keep the restored title bar on this monitor.
        if (!target && !(SDL_GetWindowFlags(window) & SDL_WINDOW_MAXIMIZED)) {
            SDL_Rect area{};
            int x, y, w, h;
            SDL_GetWindowPosition(window, &x, &y);
            SDL_GetWindowSize(window, &w, &h);
            if (SDL_GetDisplayUsableBounds(SDL_GetWindowDisplayIndex(window), &area) == 0 &&
                (w >= area.w || h >= area.h || y < area.y + 32)) {
                w = SDL_min(w, SDL_max(800, area.w - 48));
                h = SDL_min(h, SDL_max(600, area.h - 96));
                SDL_SetWindowSize(window, w, h);
                SDL_SetWindowPosition(window, area.x + (area.w - w) / 2, area.y + (area.h - h) / 2);
            }
        }
        return true;
    }
    std::fprintf(stderr, "[window] display mode change failed: %s\n", SDL_GetError());
    SDL_SetWindowDisplayMode(window, restore_mode ? &saved : nullptr);
    if (previous)
        SDL_SetWindowFullscreen(window, previous);
    return false;
}

inline bool linux_acceleration_requested() {
    const char* override = SDL_getenv("DKR_LINUX_ACCELERATED_LAUNCHER");
    return !override || std::strcmp(override, "0") != 0;
}

// Called on the window owner thread, after the previous renderer and all its
// workers have retired. Never convert a live GL/Vulkan surface in place.
inline bool replace_surface_window(SDL_Window*& window, Uint32 api, const char* reason) {
    if (!window || SDL_GetRenderer(window)) {
        std::fprintf(stderr, "[boot][window] refused %s with a live SDL renderer\n", reason);
        return false;
    }
    int x, y, width, height;
    SDL_GetWindowPosition(window, &x, &y);
    SDL_GetWindowSize(window, &width, &height);
    const Uint32 flags = SDL_GetWindowFlags(window);
    const Uint32 old_id = SDL_GetWindowID(window);
    auto* next = SDL_CreateWindow("DKR-R - Diddy Kong Racing Recompiled", x, y, width, height,
                                  SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_HIDDEN | api);
    if (!next) {
        std::fprintf(stderr, "[boot][window] %s allocation failed; original retained: %s\n", reason, SDL_GetError());
        return false;
    }
    if (flags & SDL_WINDOW_FULLSCREEN)
        SDL_SetWindowFullscreen(window, 0);
    SDL_DestroyWindow(window);
    window = next;
    SDL_SetWindowMinimumSize(window, 800, 600);
    if (flags & SDL_WINDOW_MAXIMIZED)
        SDL_MaximizeWindow(window);
    const auto fullscreen = flags & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_FULLSCREEN_DESKTOP);
    if (fullscreen && !apply_window_mode(window, true, fullscreen == SDL_WINDOW_FULLSCREEN))
        std::fprintf(stderr, "[boot][window] %s fullscreen restore failed: %s\n", reason, SDL_GetError());
    if (!(flags & SDL_WINDOW_HIDDEN))
        SDL_ShowWindow(window);
    if (flags & SDL_WINDOW_MINIMIZED)
        SDL_MinimizeWindow(window);
    std::fprintf(stderr, "[boot][window] %s retired=%u replacement=%u flags=0x%08X\n", reason, unsigned(old_id),
                 unsigned(SDL_GetWindowID(window)), unsigned(SDL_GetWindowFlags(window)));
    return true;
}

inline SDL_Renderer* create_linux_launcher_renderer(SDL_Window* window, bool& software_gl) {
    SDL_Renderer* renderer = nullptr;
    const bool requested = linux_acceleration_requested();
    if (requested && !(SDL_GetWindowFlags(window) & SDL_WINDOW_VULKAN)) {
        renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
        if (!renderer)
            std::fprintf(stderr, "[boot][launcher] acceleration failed: %s; trying software\n", SDL_GetError());
    }
    if (!renderer) {
        std::fprintf(stderr, "[boot][launcher] CPU fallback reason=%s\n",
                     !requested                                         ? "explicit override"
                     : (SDL_GetWindowFlags(window) & SDL_WINDOW_VULKAN) ? "launcher surface unavailable"
                                                                        : "accelerated renderer unavailable");
        renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    }
    // SDL's accelerated flag describes the API, not the physical GPU. Record
    // Mesa's rasterizer too, so llvmpipe is never mistaken for hardware proof.
    if (renderer && SDL_GL_GetCurrentContext()) {
        using GetString = const unsigned char* (*)(unsigned);
        const auto get_string = reinterpret_cast<GetString>(SDL_GL_GetProcAddress("glGetString"));
        const auto* device = get_string ? reinterpret_cast<const char*>(get_string(0x1F01)) : nullptr; // GL_RENDERER
        software_gl = device && software_gl_rasterizer(device);
        std::fprintf(stderr, "[boot][launcher] GL rasterizer=%s\n", device ? device : "unknown");
    }
    return renderer;
}

inline bool accelerated_renderer(SDL_Renderer* renderer) {
    SDL_RendererInfo info{};
    return renderer && SDL_GetRendererInfo(renderer, &info) == 0 && (info.flags & SDL_RENDERER_ACCELERATED);
}

} // namespace dkr::runtime::launcher
