#include "graphics_health.hpp"
#include "presentation_pacer.hpp"
#include "raster_pass_cache.hpp"
#include "renderer_upload_policy.hpp"
#include "time_trial/adventure_splits.hpp"

#include <limits>

int main() {
    using namespace dkr::runtime;
    using namespace upload_policy;
    struct ShaderKey {
        unsigned id;
        unsigned hash() const {
            return 63U;
        }
    };
    RasterPassCache<ShaderKey, int*> shaders;
    int pipeline[2]{};
    unsigned probes = 0;
    auto lookup = [&](ShaderKey key) { return ++probes == 1 ? nullptr : &pipeline[key.id]; };
    if (shaders.resolve({0}, lookup) || shaders.resolve({0}, lookup) != pipeline ||
        shaders.resolve({0}, lookup) != pipeline || probes != 2 || shaders.resolve({1}, lookup) != pipeline + 1 ||
        shaders.resolve({0}, lookup) != pipeline || probes != 4)
        return 11;
    RasterPassCache<ShaderKey, bool> submitted;
    auto submit = [&](ShaderKey) {
        ++probes;
        return true;
    };
    submitted.resolve({0}, submit);
    submitted.resolve({0}, submit);
    submitted.resolve({1}, submit);
    if (probes != 6)
        return 12;
    using namespace std::chrono_literals;
    const auto origin = std::chrono::steady_clock::time_point{} + 10s;
    if (surgical::next_present(origin, origin + 11ms, 100) != origin + 10375us ||
        surgical::next_present(origin, origin + 30ms, 100) != origin + 30ms ||
        surgical::next_present(origin, origin + 9ms, 100) != origin + 9ms ||
        surgical::next_present(origin, origin + 15ms, 0) != origin + 15ms)
        return 8;
    std::vector<time_trial::AdventureSplit> rows;
    std::array<time_trial::AdventureSplit, 2> stages{{{"Start", 0}, {"Finish", 90}}};
    if (!time_trial::refresh_split_rows(rows, stages) || time_trial::refresh_split_rows(rows, stages))
        return 9;
    stages[1].clock = 95;
    if (!time_trial::refresh_split_rows(rows, stages) || rows[1].clock != 95 ||
        !time_trial::refresh_split_rows(rows, std::span(stages).first(1)) || rows.size() != 1 ||
        !time_trial::refresh_split_rows(rows, {}) || !rows.empty())
        return 10;
    std::size_t bytes = 0;
    if (range(0, 9076535, 128, bytes) || range(1, 0, 1, bytes) || range(0, 1, 0, bytes) ||
        range(0, std::numeric_limits<std::size_t>::max(), 2, bytes) || capacity(max_buffer + 1) != 0 ||
        fits(9076535, 27727273, 27220755, 1009868))
        return 1;
    if (!range(0, 2, 64, bytes) || bytes != 128 || capacity(bytes) != 256 || capacity(0) != 256 ||
        !range(1, max_buffer / 128, 128, bytes) || capacity(bytes) != max_buffer || !fits(4096, 16384, 65536, 1024))
        return 2;
    for (std::size_t n = 0; n < max_buffer; n += 997) {
        if (capacity(n) < n || capacity(n) > max_buffer || capacity(n) % 256)
            return 3;
    }
    if (texture_pool(0) != 512 * mib || texture_pool(6 * 1024 * mib) != 2048 * mib ||
        texture_pool(24 * 1024 * mib) != 3072 * mib)
        return 4;
    namespace health = graphics_health;
    health::reset();
    if (!health::record(health::Stage::Swapchain, -1) || health::record(health::Stage::BufferMap, -2) ||
        !health::stop_failed_task())
        return 5;
    try {
        health::TaskBoundary scope;
        health::stop_failed_task();
        return 6;
    } catch (const health::TaskAborted&) {
        health::reset();
    }
    return health::stop_failed_task() || health::can_abort_task ? 7 : 0;
}
