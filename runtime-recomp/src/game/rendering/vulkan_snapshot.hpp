#pragma once
#include <cstdint>

namespace dkr::runtime::vulkan_snapshot {
constexpr bool opt_in(const char* value) {
    return value && value[0] == '1' && value[1] == 0;
}
// The renderer consumes a private task snapshot. A default framebuffer
// write would rasterize the scene a second time into a discarded copy.
// Explicit display-list writebacks still take precedence in RT64.
constexpr bool single_raster(bool vulkan, bool probe, bool developer, bool capture, bool online) {
    return vulkan && !probe && !developer && !capture && !online;
}
// Task inputs belong to the renderer and finish uploading in fullSync.
// Only one hardware draw may remain in flight. Software decoders still
// require the current raster before signalling task completion.
constexpr std::uint64_t required_workload(std::uint64_t current, bool hardware) {
    return hardware && current > 0 ? current - 1 : current;
}
} // namespace dkr::runtime::vulkan_snapshot
