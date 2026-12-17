#pragma once

#include "render/rt64_render_worker.h"
#include "software_renderer.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string_view>
#include <utility>

namespace dkr::runtime::software_framebuffer_upload {

inline bool batching_enabled() {
    static const bool enabled = [] {
        const auto* setting = std::getenv("DKR_SOFTWARE_FRAMEBUFFER_BATCH");
        return !setting || std::string_view(setting) != "0";
    }();
    return enabled && software_renderer::active.load(std::memory_order_relaxed) == software_renderer::Mode::CpuOnly;
}

struct UploadBatch;
inline thread_local UploadBatch* active_batch = nullptr;

// State::checkRDRAM records at most one upload for each NativeTarget. Its
// counters have separate readback buffers and can be resolved after one fence.
struct UploadBatch {
    RT64::RenderWorker& worker;
    plume::RenderBuffer* counter = nullptr;

    explicit UploadBatch(RT64::RenderWorker& worker)
        : worker(worker), previous_(std::exchange(active_batch, batching_enabled() ? this : nullptr)) {
        worker.commandList->begin();
    }
    UploadBatch(const UploadBatch&) = delete;
    UploadBatch& operator=(const UploadBatch&) = delete;
    ~UploadBatch() {
        if (!submitted_)
            submit();
        active_batch = previous_;
    }

    void submit() {
        worker.commandList->end();
        worker.execute();
        worker.wait();
        submitted_ = true;
    }

  private:
    UploadBatch* previous_;
    bool submitted_ = false;
};

inline std::uint32_t read_counter(plume::RenderBuffer& buffer, std::uint32_t fallback) {
    const plume::RenderRange range(0, sizeof(std::uint32_t));
    if (const auto* counter = static_cast<const std::uint32_t*>(buffer.map(0, &range))) {
        const auto value = *counter;
        buffer.unmap();
        return value;
    }
    std::fprintf(stderr, "Could not map the framebuffer change counter.\n");
    return fallback;
}

} // namespace dkr::runtime::software_framebuffer_upload
