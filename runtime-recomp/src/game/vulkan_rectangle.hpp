#pragma once

#include <algorithm>
#include <cstdint>
#include <limits>

namespace dkr::runtime::graphics {
// Guest clips can extend into signed widescreen overscan. Clip both edges
// before forming an unsigned extent. A scissor is dynamic state and may be
// set before binding its framebuffer. Clears have a known render area.
struct VulkanRectangle {
    std::int32_t x, y;
    std::uint32_t width, height;

    constexpr bool empty() const {
        return !width || !height;
    }
};

inline constexpr VulkanRectangle vulkan_rectangle(std::int32_t left, std::int32_t top, std::int32_t right,
                                                  std::int32_t bottom, std::uint32_t width = UINT32_MAX,
                                                  std::uint32_t height = UINT32_MAX) {
    constexpr std::uint32_t limit = (std::numeric_limits<std::int32_t>::max)();
    const auto max_x = static_cast<std::int32_t>((std::min)(limit, width));
    const auto max_y = static_cast<std::int32_t>((std::min)(limit, height));
    const auto x = std::clamp(left, 0, max_x);
    const auto y = std::clamp(top, 0, max_y);
    return {x, y, static_cast<std::uint32_t>(std::clamp(right, x, max_x) - x),
            static_cast<std::uint32_t>(std::clamp(bottom, y, max_y) - y)};
}
} // namespace dkr::runtime::graphics
