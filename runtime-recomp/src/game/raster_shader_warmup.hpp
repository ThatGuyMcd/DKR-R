#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <type_traits>
#include <utility>

namespace dkr::runtime::raster_shader_warmup {
// Packed combiner, other-mode and render-flag words for Vulkan shader keys
// observed in the title, Ancient Lake and Jungle Falls. Keep this seed set
// small so warming it can overlap loading and leave the normal cache available
// for the course's remaining shaders.
struct Seed {
    std::uint64_t key;
    std::array<std::uint32_t, 5> words;
};
inline constexpr std::array<Seed, 4> common{{
    {0x0ae97247422b2370ULL, {0xfc127eacU, 0xf00ff23fU, 0xc81049d8U, 0x00182c0fU, 0x2ccb540cU}},
    {0x12941e82d66e543eULL, {0xfc1196acU, 0xf0fffe38U, 0xc81045d8U, 0x00182c0fU, 0x2ccb5408U}},
    {0xa9ea1dcc60377be6ULL, {0xfc1196acU, 0xf0fffe38U, 0xc8113078U, 0x00182c0fU, 0x2ccb5408U}},
    {0xc5418a9731cf8b0eULL, {0xfc127eacU, 0xf00ff23fU, 0xc8112078U, 0x00182c0fU, 0x288a000cU}},
}};

// Normalized, mip-free raster keys observed from the stock title intro and
// attract scenes. Keep first-use order so the background worker prioritizes
// the first title scene while the game starts.
inline constexpr std::array<Seed, 41> titleKeys{{
    {0x3919bf522d24d6faULL, {0xfc127eacU, 0xf00ff23fU, 0xc8104a50U, 0x00182c0fU, 0x088a000cU}},
    {0xa687e7cc565907adULL, {0xfc119623U, 0xff2fffffU, 0x00504240U, 0x00000c0fU, 0x008a000bU}},
    {0x590ea944ad11acffULL, {0xfc119623U, 0xff2fffffU, 0x00504240U, 0x00000c0fU, 0x03ba440bU}},
    {0x99275a25f22854c1ULL, {0xfcffffffU, 0xfffdf6fbU, 0x00504340U, 0x00802c3fU, 0x0800000bU}},
    {0x9c2d80dddaa3a531ULL, {0xfcffffffU, 0xfffdf6fbU, 0x0f0a4000U, 0x00882c3fU, 0x0800000bU}},
    {0x78f79af774f24e5fULL, {0xfc127eacU, 0xf00ff23fU, 0xc8112078U, 0x00182c0fU, 0x0ccb540cU}},
    {0xc9ae7d9db31c36a5ULL, {0xfc1596a4U, 0x30fdfe38U, 0x00112078U, 0x00182c0fU, 0x088a000cU}},
    {0xd6ea2f83ca7c1008ULL, {0xfc1596a4U, 0x30fdfe38U, 0x00112078U, 0x00182c0fU, 0x0ccb540cU}},
    {0x132c1dc9e99e6d3cULL, {0xfc1596a4U, 0x30fdfe38U, 0x00112078U, 0x00182c0fU, 0x0ccb5408U}},
    {0xb2d22aa97f04e276ULL, {0xfcff97ffU, 0xff2cfe7fU, 0x00504dd8U, 0x00082c0fU, 0x0ccb540cU}},
    {0xbe23848bb69eecddULL, {0xfcff97ffU, 0xff2cfe7fU, 0x00504dd8U, 0x00082c0fU, 0x0ccb5408U}},
    {0x8a2f348409b48b37ULL, {0xfc1196acU, 0xf0fffe38U, 0xc8113078U, 0x00182c0fU, 0x0ccb5408U}},
    {0xf5763e14050f2e92ULL, {0xfc127eacU, 0xf00ff23fU, 0xc8112078U, 0x00182c0fU, 0x088a000cU}},
    {0x40728098da8f3246ULL, {0xfc1196acU, 0xf0fffe38U, 0xc81045d8U, 0x00182c0fU, 0x0ccb5408U}},
    {0x72cdf561369ed222ULL, {0xfc1218acU, 0xf00ffe3fU, 0x001049d8U, 0x00182c0fU, 0x088a0008U}},
    {0x48d33b3e1e7fa62dULL, {0xfc127eacU, 0xf00ff23fU, 0xc81049d8U, 0x00182c0fU, 0x0ccb540cU}},
    {0xe69b817506e1d4faULL, {0xfc127eacU, 0xf00ff23fU, 0xc8104dd8U, 0x00182c0fU, 0x0ccb540cU}},
    {0x8d61d0f0caff5ec0ULL, {0xfc5616acU, 0x112cfe7fU, 0x00504240U, 0x00000c0fU, 0x04cb540bU}},
    {0x39d70876e3c3bcb9ULL, {0xfc127eacU, 0xf00ff23fU, 0xcb024000U, 0x00182c0fU, 0x0ccb540cU}},
    {0x4d70b3fe0873f733ULL, {0xfc127eacU, 0xf00ff23fU, 0xc8104a50U, 0x00182c0fU, 0x0ccb540cU}},
    {0x8fffda5f9a770b79ULL, {0xfc127eacU, 0xf00ff23fU, 0xc8112078U, 0x00182c0fU, 0x0bba440cU}},
    {0xed3753506c77b42fULL, {0xfc127eacU, 0xf00ff23fU, 0xc8104e50U, 0x00182c0fU, 0x0ccb540cU}},
    {0xe97a7d35d64a97a1ULL, {0xfc127eacU, 0xf00ff23fU, 0xc8104a50U, 0x00182c0fU, 0x0ccb5408U}},
    {0x93cc52b6c900394dULL, {0xfc127eacU, 0xf00ff23fU, 0xc8112078U, 0x00182c0fU, 0x0ccb5408U}},
    {0x9a9c1f1af45c7d2cULL, {0xfc567e03U, 0x4f0e77ffU, 0xc8112078U, 0x00180c0fU, 0x0800000cU}},
    {0x96adc56b7be48f7cULL, {0xfc127eacU, 0xf00ff23fU, 0xc8104dd8U, 0x00182c0fU, 0x0ccb5408U}},
    {0xa2d79246612e3a98ULL, {0xfc127eacU, 0xf00ff23fU, 0xc8112078U, 0x00182c0fU, 0x088a0008U}},
    {0xfdfc5d5d6af1a056ULL, {0xfc127eacU, 0xf00ff23fU, 0xc81049d8U, 0x00182c0fU, 0x0ccb5408U}},
    {0x399583a3acf95da7ULL, {0xfcffffffU, 0xfffe793cU, 0x00504340U, 0x00080c0fU, 0x08000008U}},
    {0x553443fa2c781e43ULL, {0xfc127eacU, 0xf00ff23fU, 0xc8112078U, 0x00182c0fU, 0x099b100cU}},
    {0xb17691229e74608aULL, {0xfc127eacU, 0xf00ff23fU, 0xc8104e50U, 0x00182c0fU, 0x099b100cU}},
    {0xe71418adc0eccc9dULL, {0xfc127eacU, 0xf00ff23fU, 0xc81049d8U, 0x00182c0fU, 0x088a000cU}},
    {0x3b9c177acc676274ULL, {0xfc2266acU, 0x1010923fU, 0x001045d8U, 0x00182c0fU, 0x088e0008U}},
    {0x647afc2439a2b48cULL, {0xfc5616acU, 0x112cfe7fU, 0x00504240U, 0x00000c0fU, 0x019b100bU}},
    {0xbd8ee98d8f7b1c5cULL, {0xfc127eacU, 0xf00ff23fU, 0xc8112078U, 0x00182c0fU, 0x099b1008U}},
    // Additional title passes observed with high-precision colour.
    {0x25792bd31e7f76b9ULL, {0x00fffeacU, 0x80fe7638U, 0xc81045d8U, 0x00182c0fU, 0x28000008U}},
    {0x4c1a02b988951200ULL, {0x00fffeacU, 0x80fe7638U, 0x005049d8U, 0x00180000U, 0x28000028U}},
    {0xba8f8c45a8b13364ULL, {0x00fffeacU, 0x80fe7638U, 0xc8113078U, 0x00182c0fU, 0x28000008U}},
    {0x6ded46fb27e41bd6ULL, {0x000001ffU, 0x0ffc017dU, 0x00504240U, 0x00000c0fU, 0x2800000aU}},
    {0x323d063de887af9dULL, {0x001216acU, 0x80fffe38U, 0xc8113078U, 0x00182c0fU, 0x284a1408U}},
    {0x60919c5683417ce5ULL, {0x00127eacU, 0xf00ff23fU, 0xc8105858U, 0x00182c0fU, 0x284a1408U}},
}};

// Normalized keys observed on Ancient Lake, Ancient Lake DS and Clockwork
// Canopy. The first 18 occur on all three. Reuse the title entries where
// possible. The driver always builds its own pipelines from these parameters.
inline constexpr std::array<Seed, 43> raceKeys{{
    titleKeys[12],
    titleKeys[22],
    titleKeys[13],
    titleKeys[5],
    titleKeys[23],
    titleKeys[16],
    titleKeys[25],
    titleKeys[11],
    titleKeys[27],
    {0xff23d094e5aefa1cULL, {0x00127eacU, 0xf00ff23fU, 0xc8112048U, 0x00182c0fU, 0x084a140cU}},
    {0xf668d54b023e3485ULL, {0x00127eacU, 0xf00ff23fU, 0xc8112048U, 0x00182c0fU, 0x080a000cU}},
    {0x5d0d6bd26cdf1fb0ULL, {0x00000023U, 0x0f2c01ffU, 0x00504240U, 0x00082c0fU, 0x084a1408U}},
    {0x7e957348a6993b76ULL, {0x00000023U, 0x0f2c01ffU, 0x00504240U, 0x00000c0fU, 0x004a140bU}},
    titleKeys[1],
    {0x57160b04902402e2ULL, {0x00000023U, 0x0f2c01ffU, 0x00504240U, 0x00080c0fU, 0x084a1408U}},
    titleKeys[3],
    {0xaa7a00154c700e22ULL, {0x00567e03U, 0x4f0e79ffU, 0x001049d8U, 0x00180c0fU, 0x08000008U}},
    {0x86f45e1f362570aeULL, {0x00127eacU, 0xf00ff23fU, 0xc8112230U, 0x00182c0fU, 0x080a000cU}},
    titleKeys[18],
    {0x2e271ffc75170c80ULL, {0x00127eacU, 0xf00ff23fU, 0xc8104240U, 0x00182c0fU, 0x084a140cU}},
    titleKeys[31],
    {0x76037dfa09039ae4ULL, {0x00127eacU, 0xf00ff23fU, 0xc8113078U, 0x00182c0fU, 0x080a000cU}},
    {0x0004b40624c51ba0ULL, {0x00567e03U, 0x4f0e77ffU, 0xc8112078U, 0x00180c0fU, 0x08000008U}},
    titleKeys[26],
    titleKeys[34],
    titleKeys[30],
    titleKeys[21],
    {0xf6592e50fdaef8feULL, {0x00127eacU, 0xf00ff23fU, 0xc8113078U, 0x00182c0fU, 0x080a0008U}},
    titleKeys[15],
    {0xf76d88d6a8e9d544ULL, {0x00567e03U, 0x4f0e77ffU, 0xc81049d8U, 0x00180c0fU, 0x0800000cU}},
    {0x82fb32fc3edddfc5ULL, {0x00127eacU, 0xf00ff23fU, 0xc81049d8U, 0x00182c0fU, 0x081a1008U}},
    {0xada1315e8e9ec0baULL, {0x00567e03U, 0x4f0e77ffU, 0xc8112230U, 0x00180c0fU, 0x08000008U}},
    {0x8599ad12e9aaaf2bULL, {0x00127eacU, 0xf00ff23fU, 0xc8112230U, 0x00182c0fU, 0x080a0008U}},
    titleKeys[0],
    {0xcde4765a9a59c8f6ULL, {0x00127eacU, 0xf00ff23fU, 0xc8104a50U, 0x00182c0fU, 0x083a0408U}},
    {0x81abcc5de24ccd69ULL, {0x00127eacU, 0xf00ff23fU, 0xc8112230U, 0x00182c0fU, 0x084a1408U}},
    {0xccc4370ecbcb918dULL, {0x00127eacU, 0xf00ff23fU, 0xc8112230U, 0x00182c0fU, 0x081a1008U}},
    {0xc79c6721f6a6b6aaULL, {0x00127eacU, 0xf00ff23fU, 0xc8112230U, 0x00182c0fU, 0x084a140cU}},
    {0xce6d63583d3721b9ULL, {0x00127eacU, 0xf00ff23fU, 0xc8104a50U, 0x00182c0fU, 0x081a1008U}},
    {0x09a47fe9eca7af58ULL, {0x000001ffU, 0x0ffc017dU, 0x00504240U, 0x00000c0fU, 0x0800000bU}},
    titleKeys[17],
    {0x7c3726a92bdfec55ULL, {0x00000023U, 0x0f2c01ffU, 0x005041c8U, 0x00082c0fU, 0x084a1408U}},
    {0x1ad018c21840b029ULL, {0x00127eacU, 0xf00ff23fU, 0xc8104e50U, 0x00182c0fU, 0x083a040cU}},
}};
inline constexpr std::size_t sharedRaceKeys = 18;

// The cache is created synchronously during application setup. Limit automatic
// preparation to that call. In particular a mid-game MSAA reset must not wait.
enum class Plan { None, Casual, Trial, Online };
inline thread_local Plan activePlan = Plan::None;
struct Setup {
    Plan previous;
    explicit Setup(Plan plan) : previous(std::exchange(activePlan, plan)) {}
    ~Setup() {
        activePlan = previous;
    }
    Setup(const Setup&) = delete;
    Setup& operator=(const Setup&) = delete;
};
inline Plan choose(bool offline, bool trial, unsigned processors, const char* control) {
    if (!offline || processors < 4 || (control && std::strcmp(control, "0") == 0))
        return Plan::None;
    return trial ? Plan::Trial : Plan::Casual;
}

inline Plan graphics_plan(Plan base, bool online, bool hardware, unsigned processors, const char* control) {
    if (base != Plan::None || !hardware || !online || processors < 4 || (control && std::strcmp(control, "0") == 0))
        return base;
    return Plan::Online;
}
constexpr bool extra_title_key(const Seed& title) {
    for (const auto& race : raceKeys)
        if (title.key == race.key)
            return false;
    return true;
}
constexpr std::size_t warm_count(Plan plan) {
    return plan == Plan::None ? 0 : (plan == Plan::Online ? sharedRaceKeys : raceKeys.size());
}

// Some RT64 builds only support regular pipeline submission.
template <class Cache, class = void> struct has_native_warmup : std::false_type {};
template <class Cache>
struct has_native_warmup<Cache, std::void_t<decltype(std::declval<Cache&>().nativeWarmupEnabled(
                                    std::declval<Cache&>().device, std::declval<Cache&>().shaderFormat))>>
    : std::true_type {};

// Validate the recorded description first, then match the actual target.
// The HDR flag is part of the pipeline key, even for otherwise identical
// draws. Use the resolved format rather than guessing from the user preset.
template <class Cache, class Description> Description for_framebuffer(const Cache& cache, Description shader) {
    if constexpr (has_native_warmup<Cache>::value)
        shader.flags.usesHDR = cache.usesHDR;
    return shader;
}

template <class Description, class Submit> bool submit_key(const Seed& seed, Submit submit) {
    static_assert(std::is_trivially_copyable_v<Description>);
    if constexpr (sizeof(Description) == sizeof(seed.words)) {
        Description shader{};
        std::memcpy(&shader, seed.words.data(), sizeof(shader));
        shader.maskUnusedParameters();
        if (shader.hash() == seed.key) {
            submit(shader);
            return true;
        }
    }
    return false;
}

template <class Cache> bool finish_loading(Cache& cache, std::chrono::milliseconds budget) {
    // waitForAll() cancels queued work. Instead let the existing workers drain
    // while the game is still loading, with a hard limit on startup delay.
    std::unique_lock<std::mutex> lock(cache.descQueueMutex);
    return cache.descQueueChanged.wait_for(lock, budget,
                                           [&] { return cache.descQueue.empty() && cache.descQueueActiveCount == 0; });
}

template <class Description, class Cache> void queue(Cache& cache) {
    const char* control = std::getenv("DKR_RASTER_WARMUP");
    const bool trial = activePlan == Plan::Trial;
    unsigned submitted = 0;
    if constexpr (has_native_warmup<Cache>::value) {
        if (cache.nativeWarmupEnabled(cache.device, cache.shaderFormat)) {
            const auto prepare = [&](const auto& keys) {
                for (const auto& seed : keys)
                    submitted += submit_key<Description>(seed, [&](const auto& shader) {
                        cache.submitNativeWarmup(for_framebuffer(cache, shader));
                    });
            };
            if (trial) {
                prepare(raceKeys);
                const auto start = std::chrono::steady_clock::now();
                const bool ready = !submitted || finish_loading(cache, std::chrono::milliseconds(2500));
                const auto elapsed = std::chrono::steady_clock::now() - start;
                std::fprintf(stderr, "[race-shaders] native=%u ready=%d load-ms=%.1f\n", submitted, int(ready),
                             std::chrono::duration<double, std::milli>(elapsed).count());
            } else {
                prepare(titleKeys);
                // The late title camera also uses a race pipeline. The
                // hardware path already queues this entry with raceKeys.
                static_assert(raceKeys[16].key == 0xaa7a00154c700e22ULL);
                prepare(std::array<Seed, 1>{raceKeys[16]});
                std::fprintf(stderr, "[cpu-title-prep] requested=%u\n", submitted);
            }
            return;
        }
    }

    const auto submit = [&](const auto& shader) { cache.submit(for_framebuffer(cache, shader)); };
    if (activePlan != Plan::None) {
        // GPU workers run asynchronously. The normal ubershader is available
        // if the first frame arrives before a specialized pipeline is ready.
        for (std::size_t i = 0; i < warm_count(activePlan); ++i)
            submitted += submit_key<Description>(raceKeys[i], submit);
        // Fill only the missing intro pipelines in an offline casual boot.
        // Never displace the compact online set or delay timed-run startup.
        if (activePlan == Plan::Casual) {
            for (const auto& key : titleKeys)
                if (extra_title_key(key))
                    submitted += submit_key<Description>(key, submit);
        }
        std::fprintf(stderr, "[race-shaders] queued=%u\n", submitted);
    } else if (control && std::strcmp(control, "1") == 0) {
        // The original opt-in keys were recorded before normalization.
        if constexpr (sizeof(Description) == sizeof(common.front().words)) {
            for (const auto& seed : common) {
                Description shader{};
                std::memcpy(&shader, seed.words.data(), sizeof(shader));
                if (shader.hash() == seed.key) {
                    submit(shader);
                    ++submitted;
                }
            }
        }
        if (submitted)
            std::fprintf(stderr, "[perf][raster-warmup] queued=%u\n", submitted);
    }
}
} // namespace dkr::runtime::raster_shader_warmup
