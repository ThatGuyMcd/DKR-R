// Project-owned Horizon implementation of RT64's ApplicationWindow interface.
// The pinned desktop implementation assumes an SDL window and window manager;
// the console presents into the default VI window instead. Mirrors the Android
// replacement (src/android/android_rt64_window.cpp).
#include "hle/rt64_application_window.h"

#include "switch_platform.h"

#include <cstdio>

namespace RT64 {
ApplicationWindow* ApplicationWindow::HookedApplicationWindow = nullptr;

ApplicationWindow::ApplicationWindow() : listener(nullptr) {}

ApplicationWindow::~ApplicationWindow() {
    if (HookedApplicationWindow == this)
        HookedApplicationWindow = nullptr;
}

void ApplicationWindow::setup(RenderWindow window, Listener* sink, uint32_t) {
    windowHandle = window != nullptr ? window : static_cast<RenderWindow>(dkr::switch_platform::game_window());
    listener = sink;
    fullScreen = true;
    detectRefreshRate();
}

void ApplicationWindow::setup(const char*, Listener* sink) {
    int width = 0;
    int height = 0;
    dkr::switch_platform::window_size(width, height);
    std::fprintf(stderr, "[switch][graphics] VI window %dx%d, no SDL window manager\n", width, height);
    setup(static_cast<RenderWindow>(dkr::switch_platform::game_window()), sink, 0);
}

void ApplicationWindow::setFullScreen(bool) {
    // The VI window always covers the display; Horizon owns dock/undock.
    fullScreen = true;
}

void ApplicationWindow::makeResizable() {}

void ApplicationWindow::detectRefreshRate() {
    refreshRate = static_cast<uint32_t>(dkr::switch_platform::display_refresh_rate());
}

uint32_t ApplicationWindow::getRefreshRate() const {
    return refreshRate;
}

bool ApplicationWindow::detectWindowMoved() {
    return false;
}

void ApplicationWindow::sdlCheckFilterInstallation() {
    // No SDL window message pump on Horizon; input arrives through SDL events
    // serviced by runtime_platform.cpp.
}

int ApplicationWindow::sdlEventFilter(void* data, SDL_Event* event) {
    auto* window = static_cast<ApplicationWindow*>(data);
    if (window != nullptr && window->listener != nullptr && window->listener->sdlEventFilter(event))
        return 0;
    return 1;
}
} // namespace RT64
