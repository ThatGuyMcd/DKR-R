#pragma once
#include <cstdint>
#include <cstdlib>

namespace dkr::runtime::depth_load {
// A complete clear replaces the old samples. Check actual device coordinates
// after aspect, alignment and resolution adjustments, including target padding.
constexpr bool covers(int left, int top, int right, int bottom, std::uint32_t width, std::uint32_t height) {
    return left == 0 && top == 0 && right > 0 && bottom > 0 && static_cast<std::uint32_t>(right) == width &&
           static_cast<std::uint32_t>(bottom) == height;
}

inline bool enabled() {
    static const bool use = [] {
        const auto* flag = std::getenv("DKR_DEPTH_CLEAR_REUSE");
        return !flag || flag[0] != '0' || flag[1] != '\0';
    }();
    return use;
}

// Only the rasterizer's actual depth-only FillRect qualifies. The clear still
// executes through the original render pass, with its original depth value.
template <class Renderer, class Target>
bool overwritten(const Renderer& renderer, std::uint32_t index, const Target* target) {
    if (!target || index >= renderer.framebufferCount || index >= renderer.framebufferVector.size())
        return false;
    const auto& fb = renderer.framebufferVector[index];
    const auto& batch = fb.renderTargetDrawCall;
    if (!batch.fbStorage || batch.fbStorage->colorTarget || batch.fbStorage->depthTarget != target ||
        !fb.transitionRenderTargetSet.empty() || batch.sceneIndices.size() != 1)
        return false;
    const auto scene = batch.sceneIndices.front();
    if (scene.second || scene.first >= batch.rasterScenes.size())
        return false;
    const auto& indices = batch.rasterScenes[scene.first].instanceIndices;
    if (indices.size() != 1 || indices.front() >= renderer.instanceDrawCallVector.size())
        return false;
    const auto& draw = renderer.instanceDrawCallVector[indices.front()];
    if (draw.type != decltype(draw.type)::FillRect)
        return false;
    const auto& rect = draw.clearRect.rect;
    return covers(rect.left, rect.top, rect.right, rect.bottom, target->width, target->height);
}
} // namespace dkr::runtime::depth_load
