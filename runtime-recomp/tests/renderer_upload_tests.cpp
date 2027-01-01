#include "graphics_health.hpp"
#include "presentation_pacer.hpp"
#include "display_delivery.hpp"
#include "rendering/vulkan_snapshot.hpp"
#include "depth_load.hpp"
#include "rendering/software_pacing.hpp"
#include "raster_pass_cache.hpp"
#include "raster_shader_warmup.hpp"
#include "renderer_upload_policy.hpp"
#include "textures/texture_warm_cache.hpp"
#include "time_trial/adventure_splits.hpp"

#include <limits>
#include <condition_variable>
#include <queue>
#include <memory>
#include <vector>

int main() {
    using namespace dkr::runtime;
    using namespace upload_policy;
    {
        struct MockCache {
            std::mutex uploadQueueMutex, streamDescStackMutex;
            std::queue<int> uploadQueue, resolvedPathQueue, streamResultQueue, streamDescStack;
            int streamDescStackActiveCount = 0;
        } cache, unrelated;
        texture_warm::Opening gate;
        if (!gate.ready(cache, 0))
            return 101;
        gate.reset(&cache);
        if (!gate.ready(unrelated, 0) || gate.ready(cache, 0) || gate.ready(cache, .1))
            return 102;
        ++gate.submitted;
        for (auto* queue :
             {&cache.uploadQueue, &cache.resolvedPathQueue, &cache.streamResultQueue, &cache.streamDescStack}) {
            if (gate.ready(cache, .2))
                return 103;
            queue->push(1);
            if (gate.ready(cache, .3))
                return 104;
            queue->pop();
        }
        cache.streamDescStackActiveCount = 1;
        if (gate.ready(cache, .4) || gate.ready(cache, .5))
            return 105;
        cache.streamDescStackActiveCount = 0;
        {
            texture_warm::OpeningBatch batch;
            batch.begin(&cache); // queues empty but the replacement is still being uploaded
            if (gate.ready(cache, .6) || gate.ready(cache, .7))
                return 106;
        }
        if (gate.ready(cache, .8) || gate.ready(cache, .807) || gate.ready(cache, .814))
            return 107;
        ++gate.submitted;
        if (!gate.ready(cache, .833) || texture_warm::opening_cache.load())
            return 109;
        gate.reset(&cache);
        ++gate.submitted;
        if (gate.ready(cache, 1))
            return 110;
        cache.uploadQueue.push(1);
        if (gate.ready(cache, 1.03))
            return 111;
        cache.uploadQueue.pop();
        if (gate.ready(cache, 1.04) || gate.ready(cache, 1.08) || !gate.ready(cache, 1.11))
            return 112;
        gate.reset(&cache);
        if (gate.ready(cache, 10) || !gate.ready(cache, 13))
            return 108;
        std::atomic<bool> request{true};
        gate.arm_if_requested(request, &cache, true);
        if (request || gate.ready(cache, 14))
            return 113;
        ++gate.submitted;
        gate.arm_if_requested(request, &cache, true);
        if (gate.submitted != 1 || gate.ready(cache, 14.01))
            return 114;
        request = true;
        gate.arm_if_requested(request, &cache, false);
        if (request || !gate.ready(cache, 14.02))
            return 115;
    }
    namespace pacing = dkr::runtime::software_pacing;
    static_assert(pacing::local_title(false, false) && !pacing::local_title(true, false) &&
                  !pacing::local_title(false, true) && !pacing::local_title(true, true));
    static_assert(pacing::keep_camera_frame(0, 0) && !pacing::keep_camera_frame(0, 1) &&
                  !pacing::keep_camera_frame(0, 2) && !pacing::keep_camera_frame(1, 0) &&
                  !pacing::keep_camera_frame(15, 0));
    static_assert(pacing::can_defer_title_load(0, 0, 0) && pacing::can_defer_title_load(1, 0, 0) &&
                  !pacing::can_defer_title_load(15, 0, 0) && !pacing::can_defer_title_load(0, -1, 0) &&
                  !pacing::can_defer_title_load(1, 0, 2));
    static_assert(descriptor_fits(65536, 65530, 6, 1, 4));
    static_assert(!descriptor_fits(65536, UINT32_MAX, 0, 0, 0));
    static_assert(!descriptor_fits(65536, UINT32_MAX, 1, 1, 0));
    static_assert(!descriptor_fits(65536, 65530, 7, 0, 0));
    static_assert(!descriptor_fits(65536, 65530, 6, 1, 5));
    static_assert(!descriptor_fits(2048, 0, 1, UINT32_MAX, 1));
    static_assert(!descriptor_fits(2048, 0, 1, 1, UINT32_MAX));
    {
        // Mirror the uploader's member order. Validate the old parent's
        // lifetime without dereferencing it after a failed assertion.
        struct View {
            std::weak_ptr<int> parent;
            bool* failed;
            ~View() {
                if (parent.expired())
                    *failed = true;
            }
        };
        struct Pair {
            std::shared_ptr<int> defaultBuffer;
            std::vector<std::unique_ptr<View>> defaultViews;
        };
        bool failed = false;
        {
            Pair current;
            for (int size = 1; size <= 32; size *= 2) {
                Pair next{std::make_shared<int>(size), {}};
                for (int i = 0; i < 3; ++i)
                    next.defaultViews.emplace_back(new View{next.defaultBuffer, &failed});
                std::weak_ptr<int> retired = current.defaultBuffer;
                replace_buffers(current, std::move(next));
                if (failed || !retired.expired() || current.defaultViews.size() != 3 ||
                    current.defaultViews.front()->parent.lock() != current.defaultBuffer)
                    return 90;
            }
        }
        if (failed)
            return 91;
    }
    {
        texture_warm::Cache images(10);
        unsigned decodes = 0;
        auto decode = [&] { return texture_warm::Image{std::make_shared<unsigned char>(++decodes), 1, 1}; };
        const auto first = images.get(1, {1}, decode);
        if (images.get(1, {1}, decode).pixels != first.pixels || decodes != 1)
            return 30;
        if (images.get(1, {2}, decode).pixels == first.pixels || decodes != 2)
            return 31;
        images.get(2, {2}, decode);
        images.get(3, {3}, decode);
        if (images.get(1, {1}, decode).pixels == first.pixels || decodes != 5 || *first.pixels != 1)
            return 32;
        // An evicted image can release a caller-owned resource that touches
        // the cache again. No deleter may run under the cache mutex.
        texture_warm::Cache tiny(5);
        bool retired = false;
        tiny.get(1, {1}, [&] {
            return texture_warm::Image{std::shared_ptr<unsigned char>(new unsigned char{1},
                                                                      [&](unsigned char* pixels) {
                                                                          delete pixels;
                                                                          retired =
                                                                              bool(tiny.get(2, {2}, decode).pixels);
                                                                      }),
                                       1, 1};
        });
        tiny.get(2, {2}, decode);
        if (!retired)
            return 63;
        if (texture_warm::show_feedback(true, false) || texture_warm::show_feedback(false, true) ||
            !texture_warm::show_feedback(true, true))
            return 33;
    }
    namespace warm = raster_shader_warmup;
    using Plan = warm::Plan;
    if (warm::choose(false, true, 8, nullptr) != Plan::None || warm::choose(true, true, 3, nullptr) != Plan::None ||
        warm::choose(true, true, 4, "0") != Plan::None || warm::choose(true, true, 4, nullptr) != Plan::Trial ||
        warm::choose(true, false, 8, nullptr) != Plan::Casual)
        return 20;
    if (warm::graphics_plan(Plan::None, true, true, 4, nullptr) != Plan::Online ||
        warm::graphics_plan(Plan::None, true, true, 8, "0") != Plan::None ||
        warm::graphics_plan(Plan::None, true, false, 8, nullptr) != Plan::None ||
        warm::graphics_plan(Plan::None, true, true, 3, nullptr) != Plan::None ||
        warm::warm_count(Plan::Casual) != warm::raceKeys.size() ||
        warm::warm_count(Plan::Online) != warm::sharedRaceKeys)
        return 34;
    struct Packed {
        std::array<std::uint32_t, 5> words;
        void maskUnusedParameters() {
            words[0] = 0;
        }
        std::uint64_t hash() const {
            return words[0] + words[1];
        }
    };
    struct Queue {
        std::mutex descQueueMutex;
        std::condition_variable descQueueChanged;
        std::queue<int> descQueue;
        int descQueueActiveCount = 0;
        unsigned submissions = 0;
        void submit(const Packed&) {
            ++submissions;
        }
    } queue;
    {
        const warm::Setup scope(Plan::Trial);
        warm::queue<Packed>(queue);
        if (warm::activePlan != Plan::Trial || queue.submissions != 0)
            return 21;
        const warm::Seed seed{7, {8, 7, 0, 0, 0}};
        if (!warm::submit_key<Packed>(seed, [&](const Packed& key) { queue.submit(key); }) || queue.submissions != 1)
            return 22;
    }
    struct ColourCache {
        int device = 0;
        int shaderFormat = 0;
        bool usesHDR = false;
        bool nativeWarmupEnabled(int, int) const {
            return false;
        }
    } target;
    struct Sample {
        struct {
            unsigned usesHDR : 1;
            unsigned mode : 7;
        } flags;
    };
    const Sample hdr{{1, 37}};
    const auto sdr = warm::for_framebuffer(target, hdr);
    target.usesHDR = true;
    const auto restored = warm::for_framebuffer(target, sdr);
    if (sdr.flags.usesHDR || !restored.flags.usesHDR || restored.flags.mode != 37 || hdr.flags.usesHDR != 1)
        return 66;
    const auto immediate = std::chrono::milliseconds(0);
    if (warm::activePlan != Plan::None || !warm::finish_loading(queue, immediate))
        return 23;
    queue.descQueue.push(1);
    if (warm::finish_loading(queue, immediate) || queue.descQueue.empty())
        return 24;
    queue.descQueue.pop();
    queue.descQueueActiveCount = 1;
    if (warm::finish_loading(queue, immediate))
        return 25;
    std::size_t shared = 0;
    for (const auto& title : warm::titleKeys) {
        std::size_t count = 0;
        for (const auto& race : warm::raceKeys)
            count += race.key == title.key;
        if (count > 1 || (count == 0) != warm::extra_title_key(title))
            return 64;
        shared += count;
    }
    if (shared == 0 || shared == warm::titleKeys.size())
        return 65;
    for (const auto& key : warm::raceKeys) {
        unsigned matches = 0;
        for (const auto& other : warm::raceKeys)
            matches += key.key == other.key;
        if (matches != 1)
            return 26;
    }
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
    using dkr::runtime::depth_load::covers;
    static_assert(covers(0, 0, 1280, 800, 1280, 800));
    static_assert(!covers(1, 0, 1280, 800, 1280, 800));
    static_assert(!covers(0, 1, 1280, 800, 1280, 800));
    static_assert(!covers(0, 0, 1280, 799, 1280, 800));
    static_assert(!covers(0, 0, 1280, 800, 1284, 800));
    static_assert(!covers(0, 0, 0, 0, 0, 0));
    using dkr::runtime::vulkan_snapshot::required_workload;
    static_assert(required_workload(0, true) == 0 && required_workload(1, true) == 0);
    static_assert(required_workload(45, true) == 44 && required_workload(45, false) == 45);
    using dkr::runtime::vulkan_snapshot::opt_in;
    static_assert(!opt_in(nullptr) && !opt_in("") && !opt_in("0") && !opt_in("10") && opt_in("1"));
    using dkr::runtime::vulkan_snapshot::single_raster;
    static_assert(single_raster(true, false, false, false, false));
    static_assert(!single_raster(false, false, false, false, false));
    static_assert(!single_raster(true, true, false, false, false));
    static_assert(!single_raster(true, false, true, false, false));
    static_assert(!single_raster(true, false, false, true, false));
    static_assert(!single_raster(true, false, false, false, true));
    using namespace dkr::delivery;
    static_assert(!synced(Sync::Off, false) && synced(Sync::Off, true) && synced(Sync::On, false) &&
                  synced(Sync::Auto, false));
    static_assert(window_choice(true, true) == 1 && window_choice(false, true) == 2 &&
                  window_choice(false, false) == 0);
    static_assert(window_choice(true, false, true) == 3 && window_choice(true, true, true) == 3);
    static_assert(window_choice(false, false, true) == 0 && window_choice(false, true, true) == 2);
    static_assert(!fullscreen_choice(0) && fullscreen_choice(1) && !fullscreen_choice(2) && fullscreen_choice(3));
    static_assert(hit(640, 15, 1280, 800) == Hit::Move && hit(640, 51, 1280, 800) == Hit::Client);
    static_assert(hit(1279, 799, 1280, 800) == Hit::SE && hit(0, 0, 1280, 800) == Hit::NW);
    static_assert(clear_slots(60, 30, true, false, false) == 2 && clear_slots(90, 30, true, false, false) == 3);
    static_assert(clear_slots(144, 30, true, false, false) == 4 && clear_slots(60, 0, true, false, false) == 1);
    static_assert(clear_slots(60, 30, false, false, false) == 1 && clear_slots(60, 30, true, true, false) == 1 &&
                  clear_slots(60, 30, true, false, true) == 1);
    static_assert(!overran(0, 33000, 4000, 33333) && !overran(60, 17000, 2200, 33333));
    static_assert(overran(4000, 29000, 4500, 33333) && overran(1, 30000, 0, 30000));
    static_assert(!miss(17000, 16666, 1500, 33333, 16666) && miss(17000, 16666, 17000, 33333, 16666));
    static_assert(miss(20000, 16666, 1500, 33333, 16666) && miss(100, 0, 0, -1, -1));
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
