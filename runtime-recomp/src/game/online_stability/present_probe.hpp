#pragma once
#if defined(_WIN32)
#include <atomic>
#include <cstdlib>

namespace dkr::online_stability {
// Only the private multi-process graphics check requests final UI readback.
// The callback runs on the present thread after the HUD and ImGui overlays.
struct PresentProbe {
    using Copy = void (*)(void*);
    inline static std::atomic<Copy> pending{nullptr};
    static bool enabled() {
        static const bool requested = std::getenv("DKR_OWNED_CHECK_LOCAL_SIGNAL") &&
                                      std::getenv("DKR_ONLINE_RENDER_PROBE") &&
                                      std::getenv("DKR_ONLINE_RENDER_SERIES") &&
                                      std::getenv("DKR_OWNED_CHECK_PRESENT");
        return requested;
    }
};
} // namespace dkr::online_stability
#endif
