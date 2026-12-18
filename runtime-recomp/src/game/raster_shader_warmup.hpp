#pragma once

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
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
inline constexpr std::array<Seed, 35> titleKeys{{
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
}};

// The native title warm-up needs RasterShaderCache::nativeWarmupEnabled and
// submitNativeWarmup. No patch in patches/rt64 adds them at the pinned RT64
// revision, so keep the build working without them (C++17: RT64 includes this).
template <class Cache, class = void> struct has_native_warmup : std::false_type {};
template <class Cache>
struct has_native_warmup<Cache, std::void_t<decltype(std::declval<Cache&>().nativeWarmupEnabled(
                                    std::declval<Cache&>().device, std::declval<Cache&>().shaderFormat))>>
    : std::true_type {};

template <class Description, class Cache> void queue(Cache& cache) {
    // When the renderer's packed format changes, prefer learning descriptors
    // on demand. Even layouts with the same size must agree with the key.
    static_assert(std::is_trivially_copyable_v<Description>);
    if constexpr (sizeof(Description) == sizeof(common.front().words)) {
        if constexpr (has_native_warmup<Cache>::value) {
            if (cache.nativeWarmupEnabled(cache.device, cache.shaderFormat)) {
                unsigned submitted = 0;
                for (const auto& seed : titleKeys) {
                    Description shader{};
                    std::memcpy(&shader, seed.words.data(), sizeof(shader));
                    shader.maskUnusedParameters();
                    if (shader.hash() == seed.key) {
                        cache.submitNativeWarmup(shader);
                        ++submitted;
                    }
                }
                std::fprintf(stderr, "[cpu-title-prep] requested=%u\n", submitted);
                return;
            }
        }
        const char* control = std::getenv("DKR_RASTER_WARMUP");
        if (!(control && control[0] == '1' && control[1] == '\0'))
            return;
        unsigned submitted = 0;
        for (const auto& seed : common) {
            Description shader{};
            std::memcpy(&shader, seed.words.data(), sizeof(shader));
            if (shader.hash() == seed.key) {
                cache.submit(shader);
                ++submitted;
            }
        }
        if (submitted)
            std::fprintf(stderr, "[perf][raster-warmup] queued=%u\n", submitted);
    }
}
} // namespace dkr::runtime::raster_shader_warmup
