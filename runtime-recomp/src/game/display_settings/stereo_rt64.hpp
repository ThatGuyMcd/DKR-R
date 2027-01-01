#pragma once

// Included by the desktop renderer only. No hook is installed in the
// global RT64 presenter. Each resolved image is copied while both maps
// are pinned, and the composed target goes through the ordinary VI once.
#include "policy.hpp"
#include "../rendering/decode_snapshot_copy.hpp"
#include "hle/rt64_application.h"
#include "hle/rt64_present_queue.h"
#include "hle/rt64_rdp.h"
#include "hle/rt64_state.h"
#include "hle/rt64_workload_queue.h"
#include "render/rt64_buffer_uploader.h"
#include "render/rt64_framebuffer_renderer.h"
#include "render/rt64_render_target_manager.h"
#include "render/rt64_shader_library.h"
#include "shared/rt64_texture_copy.h"
#include "shaders/FullScreenVS.hlsl.spirv.h"
#include "shaders/TextureCopyPS.hlsl.spirv.h"
#if defined(_WIN32)
#include "shaders/FullScreenVS.hlsl.dxil.h"
#include "shaders/TextureCopyPS.hlsl.dxil.h"
#endif
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <vector>

namespace dkr::runtime {
class StereoPair final {
    using Mode = RT64::EnhancementConfiguration::Presentation::Mode;
    struct Resolved {
        std::unique_ptr<plume::RenderTexture> texture;
        std::unique_ptr<RT64::TextureCopyDescriptorSet> binding;
    };
    struct Images {
        unsigned width = 0, height = 0;
        plume::RenderFormat format = plume::RenderFormat::UNKNOWN;
        std::array<Resolved, 2> eyes;
        std::unique_ptr<plume::RenderPipeline> red;
    } images_;
    std::array<std::vector<std::uint8_t>, 2> scratch_;
    bool reported_ = false;

    // Producer-side overrides are only read by State::fullSync. Keep the
    // published user configuration and the ordinary VI scheduler intact.
    struct NoPresent {
        RT64::Application& app;
        const Mode previous;
        const RT64::State::Extended extended;
        explicit NoPresent(RT64::Application& a)
            : app(a), previous(a.enhancementConfig.presentation.mode), extended(a.state->extended) {
            app.enhancementConfig.presentation.mode = Mode::Console;
        }
        ~NoPresent() {
            app.enhancementConfig.presentation.mode = previous;
            app.state->extended = extended;
        }
    };

    static bool texture_ready(const plume::RenderTexture* t) {
        if (const auto* vk = dynamic_cast<const plume::VulkanTexture*>(t))
            return vk->vk != VK_NULL_HANDLE && vk->imageView != VK_NULL_HANDLE;
#if defined(_WIN32)
        if (const auto* dx = dynamic_cast<const plume::D3D12Texture*>(t))
            return dx->d3d != nullptr;
#endif
        return false;
    }
    static std::unique_ptr<plume::RenderPipeline> make_red(RT64::Application& app, plume::RenderFormat output) {
        using namespace plume;
        const auto format = app.renderInterface->getCapabilities().shaderFormat;
        std::unique_ptr<RenderShader> vertex, pixel;
        if (format == RenderShaderFormat::SPIRV) {
            vertex = app.device->createShader(FullScreenVSBlobSPIRV, sizeof(FullScreenVSBlobSPIRV), "VSMain", format);
            pixel = app.device->createShader(TextureCopyPSBlobSPIRV, sizeof(TextureCopyPSBlobSPIRV), "PSMain", format);
        }
#if defined(_WIN32)
        if (format == RenderShaderFormat::DXIL) {
            vertex = app.device->createShader(FullScreenVSBlobDXIL, sizeof(FullScreenVSBlobDXIL), "VSMain", format);
            pixel = app.device->createShader(TextureCopyPSBlobDXIL, sizeof(TextureCopyPSBlobDXIL), "PSMain", format);
        }
#endif
        if (!vertex || !pixel)
            return {};
        RenderGraphicsPipelineDesc desc;
        desc.pipelineLayout = app.shaderLibrary->textureCopy.pipelineLayout.get();
        desc.renderTargetBlend[0] = RenderBlendDesc::Copy();
        desc.renderTargetBlend[0].renderTargetWriteMask = std::uint8_t(RenderColorWriteEnable::RED);
        desc.renderTargetFormat[0] = output;
        desc.renderTargetCount = 1;
        desc.vertexShader = vertex.get();
        desc.pixelShader = pixel.get();
        return app.device->createGraphicsPipeline(desc);
    }
    bool reserve(RT64::Application& app, const RT64::RenderTarget& target, display::StereoMode mode) {
        using namespace plume;
        if (images_.width != target.width || images_.height != target.height || images_.format != target.format) {
            // All old bindings and their textures have passed the consuming fence.
            images_ = {};
            Images fresh;
            fresh.width = target.width;
            fresh.height = target.height;
            fresh.format = target.format;
            for (auto& eye : fresh.eyes) {
                eye.texture = app.device->createTexture(
                    RenderTextureDesc::ColorTarget(target.width, target.height, target.format));
                if (!texture_ready(eye.texture.get()))
                    return false;
                eye.binding = std::make_unique<RT64::TextureCopyDescriptorSet>(app.device.get());
                if (!eye.binding->get())
                    return false;
                eye.binding->setTexture(eye.binding->gInput, eye.texture.get(), RenderTextureLayout::SHADER_READ);
            }
            images_ = std::move(fresh);
        }
        if (mode == display::StereoMode::RedCyan && !images_.red) {
            images_.red = make_red(app, target.format);
            if (!images_.red)
                return false;
        }
        return true;
    }
    // Wait before borrowing the maps. Neither full sync nor a queue wait is
    // allowed inside their critical section. Idle also retires upload readers.
    static void retire(RT64::Application& a) {
        a.drawDataUploader->wait();
        a.transformsUploader->wait();
        a.tilesUploader->wait();
        a.state->framebufferRenderer->waitForUploaders();
        a.workloadQueue->waitForWorkloadId(a.state->workloadId);
        a.presentQueue->waitForPresentId(a.state->presentId);
        a.workloadQueue->waitForIdle();
        a.presentQueue->waitForIdle();
    }
    static RT64::RenderTarget* lookup(RT64::SharedQueueResources& maps, unsigned address,
                                      RT64::Framebuffer::Type type) {
        auto* fb = maps.framebufferManager.find(address);
        if (!fb || fb->addressStart != address || fb->width != 320)
            return nullptr;
        const auto key = RT64::RenderTargetKey(address, fb->width, fb->siz, type).hash();
        auto& targets = maps.renderTargetManager;
        const auto it = targets.targetMap.find(key);
        if (it == targets.targetMap.end() || targets.overrideMap.count(key) || !it->second || it->second->isEmpty() ||
            it->second->type != type)
            return nullptr;
        return it->second.get();
    }
    void compose(RT64::Application& a, RT64::RenderTarget& dst, display::StereoMode mode) {
        using namespace plume;
        auto* list = a.framebufferGraphicsWorker->commandList.get();
        auto& copy = a.shaderLibrary->textureCopy;
        RenderTextureBarrier barriers[] = {{images_.eyes[0].texture.get(), RenderTextureLayout::SHADER_READ},
                                           {images_.eyes[1].texture.get(), RenderTextureLayout::SHADER_READ},
                                           {dst.getResolvedTexture(), RenderTextureLayout::COLOR_WRITE}};
        list->barriers(RenderBarrierStage::GRAPHICS, barriers, 3);
        list->setFramebuffer(dst.usesResolve() ? dst.resolveFramebuffer.get() : dst.textureFramebuffer.get());
        list->setGraphicsPipelineLayout(copy.pipelineLayout.get());
        list->setVertexBuffers(0, nullptr, 0, nullptr);
        interop::TextureCopyCB cb{};
        cb.uvScroll.x = 0.F;
        cb.uvScroll.y = 0.F;
        cb.uvScale.x = float(dst.width);
        cb.uvScale.y = float(dst.height);
        auto draw = [&](unsigned eye, unsigned x, unsigned width, const RenderPipeline* pipeline) {
            list->setPipeline(pipeline);
            list->setViewports(RenderViewport(float(x), 0, float(width), float(dst.height)));
            list->setScissors(RenderRect(x, 0, x + width, dst.height));
            list->setGraphicsDescriptorSet(images_.eyes[eye].binding->get(), 0);
            list->setGraphicsPushConstants(0, &cb);
            list->drawInstanced(3, 1, 0, 0);
        };
        if (mode == display::StereoMode::SideBySide) {
            // Standard half-SBS. The display expands each half to the chosen
            // canvas. HUD and world use exactly the same packing.
            draw(0, 0, dst.width / 2, copy.pipeline.get());
            draw(1, dst.width / 2, dst.width / 2, copy.pipeline.get());
        } else {
            // Select channels before the VI transfer. No additive blending
            // or second gamma transform. The right eye supplies G, B and A.
            draw(1, 0, dst.width, copy.pipeline.get());
            draw(0, 0, dst.width, images_.red.get());
        }
        dst.resolvedTextureDirty = false;
    }
    bool capture(RT64::Application& app, display::StereoMode mode, unsigned eye, std::optional<RT64::VI>& vi) {
        using namespace plume;
        auto& maps = *app.sharedQueueResources;
        std::scoped_lock lock(maps.workloadMutex, maps.managerMutex);
        const auto& rdp = *app.state->rdp;
        const auto address = rdp.colorImage.address;
        const auto& changed = maps.colorImageAddressVector;
        if (std::find(changed.begin(), changed.end(), address) == changed.end())
            return false;
        auto* target = lookup(maps, address, RT64::Framebuffer::Type::Color);
        auto* depth = lookup(maps, rdp.depthImage.address, RT64::Framebuffer::Type::Depth);
        if (!target || !depth || !target->width || !target->height || (target->width & 1) ||
            target->width != depth->width || target->height != depth->height ||
            !texture_ready(target->getResolvedTexture()) || !texture_ready(depth->texture.get()))
            return false;
        if (!eye) {
            for (const auto& entry : app.state->viHistory.history) {
                if (entry.vi.visible() && entry.vi.fbAddress() == address && entry.vi.fbSize().x == 320 &&
                    entry.vi.fbSiz() == rdp.colorImage.siz) {
                    vi = entry.vi;
                    break;
                }
            }
            if (!vi || !reserve(app, *target, mode))
                return false;
        } else {
            if (!vi || vi->fbAddress() != address || vi->fbSiz() != rdp.colorImage.siz ||
                target->width != images_.width || target->height != images_.height || target->format != images_.format)
                return false;
        }

        auto* worker = app.framebufferGraphicsWorker.get();
        if (target->usesResolve())
            target->setupResolveFramebuffer(worker);
        else
            target->setupColorFramebuffer(worker);
        if (!(target->usesResolve() ? target->resolveFramebuffer : target->textureFramebuffer))
            return false;
        // Declared after the lock. Its destructor submits this command list
        // and waits on its private fence before the maps can be unlocked.
        RT64::RenderWorkerExecution execution(worker);
        target->resolveTarget(worker, app.shaderLibrary.get());
        auto* src = target->getResolvedTexture();
        auto* dst = images_.eyes[eye].texture.get();
        RenderTextureBarrier copy[] = {{src, RenderTextureLayout::COPY_SOURCE}, {dst, RenderTextureLayout::COPY_DEST}};
        worker->commandList->barriers(RenderBarrierStage::COPY, copy, 2);
        worker->commandList->copyTexture(dst, src);
        if (!eye) {
            // Sequentially reuse the normal working surfaces only after
            // preserving the left result. Both eyes run DKR's own clears too.
            target->clearColorTarget(worker);
            depth->clearDepthTarget(worker);
        } else {
            compose(app, *target, mode);
        }
        return true;
    }

  public:
    template <class Decode>
    bool render(RT64::Application& app, display::Stereo settings, std::span<const std::uint8_t> retained,
                Decode&& decode) {
        if (retained.size() != 0x800000 || app.enhancementConfig.presentation.mode != Mode::PresentEarly ||
            app.presentQueue->viewRDRAM || app.state->offlineCaptureVI || !app.swapChain)
            return false;
        retire(app);
        if (app.swapChain->isEmpty() || app.swapChain->needsResize())
            return false;
        // A pair exists for this call only. Never reuse an old eye after a
        // cut, rewind, partial draw, resize, mode change or failed allocation.
        std::optional<RT64::VI> vi;
        const auto width = app.swapChain->getWidth(), height = app.swapChain->getHeight();
        const auto first = app.state->workloadId, present = app.state->presentId;
        // RasterPS seeds screen-space noise with this display frame index.
        // Snapshot it only after the previous workload has completely retired.
        // The producer holds the renderer's presentation lock for this call.
        auto& queue = *app.workloadQueue;
        std::uint32_t phase = 0;
        {
            std::scoped_lock lock(queue.threadMutex);
            if (!queue.framebufferRenderer)
                return false;
            phase = queue.framebufferRenderer->frameParams.frameCount;
        }
        const auto repeat_phase = [&] {
            // Same exclusion used for the renderer's advanceFrame and upload.
            // No command submission or queue wait is made inside this lock.
            std::scoped_lock lock(queue.threadMutex);
            queue.framebufferRenderer->frameParams.frameCount = phase;
        };
        {
            NoPresent guard(app);
            for (unsigned eye = 0; eye < 2; ++eye) {
                auto& arena = scratch_[eye];
                arena.resize(DKR_CAMERA_KERNEL_BYTES);
                // Compare each eye against its own retired arena. This
                // also repairs renderer writebacks on unchanged guest pages.
                dkr::runtime::refresh_decode_snapshot(arena.data(), retained);
                std::fill(arena.begin() + retained.size(), arena.end(), 0);
                app.state->extended = guard.extended;
                app.state->setRefreshRate(0); // A held, complete pair only. No intermediate frames.
                app.state->extended.renderToRAM = 0;
                app.state->rdramCheckPending = true;
                // Two submissions per scene advance texture age twice. Expire
                // stale entries at the same counter as fullSync, but before
                // TMEM deduplication. Otherwise an animated sprite can be a
                // cache hit during decode, then evicted before GPU binding.
                // Both producer and consumer are retired at this boundary.
                auto& state = *app.state;
                if (app.textureCache->evict(state.workloadCounter, state.evictedTextureHashes))
                    state.textureManager.removeHashes(state.evictedTextureHashes);
                const bool complete = decode(std::span<std::uint8_t>(arena), eye != 0);
                retire(app);
                if (!complete || app.state->workloadId != first + eye + 1 || app.state->presentId != present ||
                    app.swapChain->needsResize() || app.swapChain->getWidth() != width ||
                    app.swapChain->getHeight() != height || display::published.load()->stereo != settings ||
                    !capture(app, settings.mode, eye, vi)) {
                    repeat_phase(); // The fallback centre pass owns this frame.
                    return false;
                }
                if (!eye)
                    repeat_phase(); // Both eyes sample the same noise sequence.
            }
        }
        // Same VI and queue as the normal early presentation. Neither eye
        // reached the swapchain. The ordinary overlay is rendered once.
        // Reuse the exact-image guard from replay presentation only while
        // enqueueing. Live CPU framebuffer bytes must not overwrite this
        // GPU result. No offline capture callback or replay work is armed.
        struct ExactImage {
            RT64::State& state;
            ~ExactImage() {
                state.offlineCaptureVI = nullptr;
            }
        } exact{*app.state};
        app.state->offlineCaptureVI = &*vi;
        app.state->updateScreen(*vi, true);
        if (!reported_) {
            std::fprintf(stderr, "[graphics][stereo] two resolved eye renders, single VI, mode=%d target=%ux%u\n",
                         int(settings.mode), images_.width, images_.height);
            reported_ = true;
        }
        return true;
    }
};
} // namespace dkr::runtime
