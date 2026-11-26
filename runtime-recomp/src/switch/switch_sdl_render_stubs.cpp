// The DKR launcher paints with SDL's software renderer, which needs
// SDL_RenderGeometry (SDL 2.0.17+). devkitPro's switch SDL2 is 2.0.14 and the
// launcher never runs on Horizon, so these entry points refuse the draw and the
// ImGui SDL-renderer backend is replaced by no-ops. The in-game overlay is drawn
// by RT64 through plume, not this backend.
#include <SDL.h>

#if !SDL_VERSION_ATLEAST(2, 0, 17)
#include "sdl_compat.h"

extern "C" int SDL_RenderGeometry(SDL_Renderer*, SDL_Texture*, const SDL_Vertex*, int, const int*, int) {
    return -1;
}

extern "C" int SDL_RenderGeometryRaw(SDL_Renderer*, SDL_Texture*, const float*, int, const SDL_Color*, int,
                                     const float*, int, int, const void*, int, int) {
    return -1;
}
#endif

#include "imgui/backends/imgui_impl_sdlrenderer2.h"

bool ImGui_ImplSDLRenderer2_Init(SDL_Renderer*) {
    return false;
}

void ImGui_ImplSDLRenderer2_Shutdown() {}

void ImGui_ImplSDLRenderer2_NewFrame() {}

void ImGui_ImplSDLRenderer2_RenderDrawData(ImDrawData*) {}

bool ImGui_ImplSDLRenderer2_CreateFontsTexture() {
    return false;
}

void ImGui_ImplSDLRenderer2_DestroyFontsTexture() {}

bool ImGui_ImplSDLRenderer2_CreateDeviceObjects() {
    return false;
}

void ImGui_ImplSDLRenderer2_DestroyDeviceObjects() {}
