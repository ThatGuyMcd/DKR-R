#pragma once
#include "present_probe.hpp"
#include "hle/rt64_application.h"
#include "render/rt64_render_target.h"
#include <filesystem>
#include <fstream>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <stdexcept>
#include <vector>
#include <string>
#include <charconv>
#ifdef _WIN32
#include "plume_d3d12.h"
#endif
#if defined(_WIN32) || defined(__linux__)
#include "plume_vulkan.h"
#endif

namespace dkr::online_stability {
#ifdef _WIN32
// Read the actual final backbuffer in the same command list as the overlay.
// The normal RT64 colour target has no minimap portraits or ranking badges.
// The private probe drains the presentation queue before mapping the buffer.
struct OverlayReadback {
    inline static std::unique_ptr<plume::RenderBuffer> buffer;
    inline static unsigned width = 0, height = 0, pitch = 0;
    inline static bool bgra = false;
    static void copy(void* context) {
        auto& app = *static_cast<RT64::Application*>(context);
        auto& chain = *static_cast<plume::D3D12SwapChain*>(app.swapChain.get());
        const auto index = chain.d3d->GetCurrentBackBufferIndex();
        if (index >= chain.textures.size())
            return;
        auto* source = chain.textures[index].d3d;
        const auto desc = source->GetDesc();
        if (desc.Width == 0 || desc.Height == 0 || desc.Width > 4096 || desc.Height > 4096 ||
            (desc.Format != DXGI_FORMAT_R8G8B8A8_UNORM && desc.Format != DXGI_FORMAT_B8G8R8A8_UNORM))
            return;
        bgra = desc.Format == DXGI_FORMAT_B8G8R8A8_UNORM;
        width = unsigned(desc.Width);
        height = desc.Height;
        pitch = (width * 4U + 255U) & ~255U;
        buffer = app.device->createBuffer(plume::RenderBufferDesc::ReadbackBuffer(std::uint64_t(pitch) * height));
        if (!buffer)
            return;
        auto* list = static_cast<plume::D3D12CommandList*>(app.presentGraphicsWorker->commandList.get())->d3d;
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition = {source, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, D3D12_RESOURCE_STATE_RENDER_TARGET,
                              D3D12_RESOURCE_STATE_COPY_SOURCE};
        list->ResourceBarrier(1, &barrier);
        D3D12_TEXTURE_COPY_LOCATION to{}, from{};
        to.pResource = static_cast<plume::D3D12Buffer*>(buffer.get())->d3d;
        to.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        to.PlacedFootprint.Footprint = {desc.Format, width, height, 1, pitch};
        from.pResource = source;
        from.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        list->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
        std::swap(barrier.Transition.StateBefore, barrier.Transition.StateAfter);
        list->ResourceBarrier(1, &barrier);
    }
    static bool save(const std::filesystem::path& path) {
        PresentProbe::pending.store(nullptr);
        auto current = std::move(buffer);
        if (!current)
            return false;
        const plume::RenderRange range(0, std::uint64_t(pitch) * height);
        const auto* data = static_cast<const std::uint8_t*>(current->map(0, &range));
        if (!data)
            return false;
        std::ofstream image(path, std::ios::binary);
        image << "P6\n" << width << " " << height << "\n255\n";
        std::vector<char> row(width * 3);
        for (unsigned y = 0; y < height; ++y) {
            for (unsigned x = 0; x < width; ++x)
                for (unsigned c = 0; c < 3; ++c)
                    row[3 * x + c] = char(data[y * pitch + x * 4 + (bgra ? 2 - c : c)]);
            image.write(row.data(), row.size());
        }
        const plume::RenderRange none(0, 0);
        current->unmap(0, &none);
        if (image)
            std::fprintf(stderr, "[online][render-probe] final presentation %ux%u\n", width, height);
        return bool(image);
    }
};
#endif
// Intrusive opt-in developer readback. Not a timing measurement: the caller
// drains both queues before inspecting their target. No automatic capture.
inline std::filesystem::path render_probe_due(std::uint64_t epoch, unsigned frame) {
#if defined(_WIN32) || defined(__linux__)
    // Parse diagnostic options once. The ordinary render path must not take
    // environment or filesystem locks on every picture.
    static const auto path = [] {
        const char* value = std::getenv("DKR_ONLINE_RENDER_PROBE");
        return value && *value ? std::filesystem::u8path(value) : std::filesystem::path{};
    }();
    if (path.empty())
        return {};
    static const unsigned first = [] {
        const char* requested = std::getenv("DKR_ONLINE_RENDER_FRAME");
        return requested ? unsigned(std::strtoul(requested, nullptr, 10)) : 30U;
    }();
    // Opt-in image-only series for the isolated multi-process check. Keep
    // the file names numeric and never include gameplay memory in a series.
    static const std::string series = [] {
        const char* list = std::getenv("DKR_ONLINE_RENDER_SERIES");
        return list && std::getenv("DKR_OWNED_CHECK_LOCAL_SIGNAL") ? std::string(list) : std::string{};
    }();
    if (series.empty()) {
        if (epoch == 92 && frame >= first && !std::filesystem::exists(path))
            return path;
        return {};
    }
    static thread_local std::string_view remaining(series);
    while (!remaining.empty()) {
        unsigned scene, target;
        const char* end = remaining.data() + remaining.size();
        const auto a = std::from_chars(remaining.data(), end, scene);
        if (a.ec != std::errc{} || a.ptr == end || *a.ptr != ':')
            break;
        const auto b = std::from_chars(a.ptr + 1, end, target);
        if (b.ec != std::errc{} || (b.ptr != end && *b.ptr != ','))
            break;
        if (epoch < scene || (scene == epoch && frame < target))
            break;
        remaining.remove_prefix(b.ptr - remaining.data() + (b.ptr != end));
        if (scene == epoch) {
            auto output = path / (std::to_string(scene) + "-" + std::to_string(frame) + ".ppm");
            if (!std::filesystem::exists(output))
                return output;
        }
    }
#else
    (void)epoch;
    (void)frame;
#endif
    return {};
}
inline void render_probe(RT64::Application& app, unsigned address, std::span<const std::uint8_t> memory,
                         const std::filesystem::path& path) {
#if defined(_WIN32) || defined(__linux__)
    using namespace RT64;
    if (app.chosenGraphicsAPI != UserConfiguration::GraphicsAPI::Vulkan
#ifdef _WIN32
        && app.chosenGraphicsAPI != UserConfiguration::GraphicsAPI::D3D12
#endif
    )
        return;
    if (!path.is_absolute() || !std::filesystem::is_directory(path.parent_path()))
        return;
    auto& resources = *app.sharedQueueResources;
    std::scoped_lock lock(resources.managerMutex);
    const auto* fb = resources.framebufferManager.find(address & 0x7fffffU);
    if (!fb)
        return;
    auto& target = resources.renderTargetManager.get(
        RenderTargetKey(fb->addressStart, fb->width, fb->siz, Framebuffer::Type::Color), true);
    if (target.isEmpty() || target.width > 4096 || target.height > 4096)
        return;
    const unsigned pixel = target.usesHDR ? 8 : 4, pitch = (target.width * pixel + 255U) & ~255U;
    auto buffer = app.device->createBuffer(RenderBufferDesc::ReadbackBuffer(std::uint64_t(pitch) * target.height));
    if (!buffer)
        throw std::runtime_error("Online render probe readback allocation failed");
    auto& worker = *app.framebufferGraphicsWorker;
    worker.commandList->begin();
    target.resolveTarget(&worker, app.shaderLibrary.get());
    auto* source = target.getResolvedTexture();
    worker.commandList->barriers(RenderBarrierStage::COPY,
                                 RenderTextureBarrier(source, RenderTextureLayout::COPY_SOURCE));
    worker.commandList->barriers(RenderBarrierStage::COPY,
                                 RenderBufferBarrier(buffer.get(), RenderBufferAccess::WRITE));
#ifdef _WIN32
    if (app.chosenGraphicsAPI == UserConfiguration::GraphicsAPI::D3D12) {
        D3D12_TEXTURE_COPY_LOCATION destination{}, origin{};
        destination.pResource = static_cast<plume::D3D12Buffer*>(buffer.get())->d3d;
        destination.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        destination.PlacedFootprint.Footprint = {target.usesHDR ? DXGI_FORMAT_R16G16B16A16_UNORM
                                                                : DXGI_FORMAT_R8G8B8A8_UNORM,
                                                 target.width, target.height, 1, pitch};
        origin.pResource = static_cast<plume::D3D12Texture*>(source)->d3d;
        origin.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        static_cast<plume::D3D12CommandList*>(worker.commandList.get())
            ->d3d->CopyTextureRegion(&destination, 0, 0, 0, &origin, nullptr);
    } else
#endif
    {
        VkBufferImageCopy region{};
        region.bufferRowLength = pitch / pixel;
        region.bufferImageHeight = target.height;
        region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        region.imageSubresource.layerCount = 1;
        region.imageExtent = {target.width, target.height, 1};
        vkCmdCopyImageToBuffer(static_cast<plume::VulkanCommandList*>(worker.commandList.get())->vk,
                               static_cast<plume::VulkanTexture*>(source)->vk, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                               static_cast<plume::VulkanBuffer*>(buffer.get())->vk, 1, &region);
    }
    worker.commandList->barriers(RenderBarrierStage::GRAPHICS,
                                 RenderTextureBarrier(source, RenderTextureLayout::SHADER_READ));
    worker.commandList->end();
    worker.execute();
    worker.wait();
    const RenderRange range(0, std::uint64_t(pitch) * target.height);
    const auto* bytes = static_cast<const unsigned char*>(buffer->map(0, &range));
    if (!bytes)
        throw std::runtime_error("Online render probe readback mapping failed");
    std::ofstream image(path, std::ios::binary);
    image << "P6\n" << target.width << ' ' << target.height << "\n255\n";
    std::vector<char> row(target.width * 3);
    for (unsigned y = 0; y < target.height; ++y) {
        for (unsigned x = 0; x < target.width; ++x)
            for (unsigned c = 0; c < 3; ++c) {
                const auto* value = bytes + y * pitch + x * pixel;
                const auto v = target.usesHDR ? reinterpret_cast<const std::uint16_t*>(value)[c] >> 8 : value[c];
                row[x * 3 + c] = char(v);
            }
        image.write(row.data(), row.size());
    }
    const RenderRange none(0, 0);
    buffer->unmap(0, &none);
    if (std::getenv("DKR_ONLINE_RENDER_SERIES"))
        return;
    // Private ROM-derived evidence beside the requested developer image.
    // Never part of a report upload or a distributable.
    std::ofstream ram(path.string() + ".ram", std::ios::binary);
    ram.write(reinterpret_cast<const char*>(memory.data()), memory.size());
    std::fprintf(stderr, "[online][render-probe] captured %ux%u actual GPU colour target; intrusive diagnostic\n",
                 target.width, target.height);
#else
    (void)app;
    (void)address;
    (void)memory;
    (void)path;
#endif
}
} // namespace dkr::online_stability
