#pragma once
#include "hud_group_layout.hpp"
#include <cstdint>

namespace dkr::runtime::hud::groups {
struct TextureRectangle {
    int ulx, uly, lrx, lry;
    std::int16_t dsdx, dtdy;
};
// Transform the authored 320-wide HUD into a rectangle spanning the entire
// display. The edge offset is already in t. Scale it around the centre along
// with the position, leaving height and vertical sampling independent.
inline Transform full_surface_rectangle(Transform t, float aspect) {
    if (!(aspect > 4.F / 3.F))
        return t;
    const float ratio = (4.F / 3.F) / aspect;
    t.scale_y = t.y_scale();
    t.scale *= ratio;
    t.x = 160.F + (t.x - 160.F) * ratio;
    return t;
}
inline TextureRectangle transform_rectangle(const Transform& t, int ulx, int uly, int lrx, int lry, std::int16_t dsdx,
                                            std::int16_t dtdy, unsigned bias_axes) {
    const auto x = [&](int v) { return int(std::lround((v - ((bias_axes & 1) ? 1024 : 0)) * t.scale + t.x * 4)); };
    const auto y = [&](int v) { return int(std::lround((v - ((bias_axes & 2) ? 512 : 0)) * t.y_scale() + t.y * 4)); };
    const auto derivative = [&](std::int16_t value, float scale) {
        return static_cast<std::int16_t>(std::clamp(std::lround(value / scale), -32768L, 32767L));
    };
    return {x(ulx), y(uly), x(lrx), y(lry), derivative(dsdx, t.scale), derivative(dtdy, t.y_scale())};
}
} // namespace dkr::runtime::hud::groups
