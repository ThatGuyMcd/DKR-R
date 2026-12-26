#pragma once
#include "software_renderer.hpp"

#include <algorithm>
#include <cstdint>

namespace dkr::runtime::render_resources {
constexpr std::uint32_t image_count(std::uint32_t requested, std::uint32_t minimum, std::uint32_t maximum) {
    const auto count = std::max(requested, minimum);
    return maximum == 0 ? count : std::min(count, std::max(minimum, maximum));
}
struct Workers {
    std::uint32_t raster, uber, texture;
};
inline Workers workers(std::uint32_t available, bool mobile) {
    // These pools coexist with simulation, presentation, audio and networking.
    // Bound burst parallelism, but never remove an essential worker.
    const bool cpu_raster = software_renderer::selecting_device;
    // hardware_concurrency can include processors outside a game's affinity
    // mask, even with a real GPU. Do not oversubscribe the shader workers.
    if (!mobile || cpu_raster)
        available = std::min(available, software_renderer::available_cpu_threads());
    available = std::max(available, 1U);
    return {std::clamp(available / 2, 1U, (mobile || cpu_raster) ? 2U : 4U),
            std::clamp(available > 2 ? available - 2 : 1U, 1U, mobile ? 2U : 4U),
            std::clamp(available / 4, 1U, mobile ? 1U : 2U)};
}
} // namespace dkr::runtime::render_resources
