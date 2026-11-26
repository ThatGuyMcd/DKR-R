#pragma once
// devkitPro's switch SDL2 is 2.0.14. The renderer-enabled game sources use a
// few later SDL2 entry points; provide Switch-appropriate shims so the input,
// timing and launcher code compiles unchanged. Keep this additive: newer
// portlibs still use the real declarations.
#include <SDL.h>

#ifdef __cplusplus
extern "C" {
#endif

#if !SDL_VERSION_ATLEAST(2, 0, 16)
static inline float SDL_GameControllerGetSensorDataRate(SDL_GameController* controller, SDL_SensorType type) {
    (void)controller;
    (void)type;
    return 0.0f; // Motion steering is an M3 feature; no rate is advertised.
}
#endif

#if !SDL_VERSION_ATLEAST(2, 0, 18)
static inline Uint64 SDL_GetTicks64(void) {
    return (Uint64)SDL_GetTicks();
}
static inline SDL_bool SDL_GameControllerHasRumble(SDL_GameController* controller) {
    (void)controller;
    return SDL_FALSE;
}
static inline SDL_bool SDL_ResetHint(const char* name) {
    (void)name;
    return SDL_FALSE;
}
#endif

#if !SDL_VERSION_ATLEAST(2, 0, 22)
static inline SDL_Window* SDL_RenderGetWindow(SDL_Renderer* renderer) {
    (void)renderer;
    return NULL; // The launcher layout self-test never runs on Horizon.
}
#endif

#if !SDL_VERSION_ATLEAST(2, 26, 0)
static inline int SDL_GameControllerGetSensorDataWithTimestamp(SDL_GameController* controller, SDL_SensorType type,
                                                               Uint64* timestamp_us, float* data, int num_values) {
    if (timestamp_us != NULL)
        *timestamp_us = SDL_GetTicks64() * 1000ULL;
    return SDL_GameControllerGetSensorData(controller, type, data, num_values);
}
#endif

#if !SDL_VERSION_ATLEAST(2, 0, 17)
// The software launcher renderer needs triangles, which SDL 2.0.14 does not
// expose. It never runs on Horizon (there is no SDL video surface); the
// definitions in switch_sdl_render_stubs.cpp refuse the draw.
typedef struct SDL_Vertex {
    SDL_FPoint position;
    SDL_Color color;
    SDL_FPoint tex_coord;
} SDL_Vertex;

int SDL_RenderGeometry(SDL_Renderer* renderer, SDL_Texture* texture, const SDL_Vertex* vertices, int num_vertices,
                       const int* indices, int num_indices);
int SDL_RenderGeometryRaw(SDL_Renderer* renderer, SDL_Texture* texture, const float* xy, int xy_stride,
                          const SDL_Color* color, int color_stride, const float* uv, int uv_stride, int num_vertices,
                          const void* indices, int num_indices, int size_indices);
#endif

#ifdef __cplusplus
}
#endif
