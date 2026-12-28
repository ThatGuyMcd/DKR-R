#pragma once

#include <cstddef>
#include <cstdint>
#include <utility>

namespace dkr::runtime::upload_policy {
// A formatted view uses its parent buffer to find the Vulkan device during
// destruction. Memberwise move assignment replaces the buffer first. Retire
// its views while the old buffer is alive, after the replacement is complete.
template <class Pair> void replace_buffers(Pair& current, Pair&& replacement) {
    current.defaultViews.clear();
    current = std::move(replacement);
}

// Validate both bounds before adding the descriptor offsets. Failed allocations
// use UINT32_MAX, which would otherwise wrap into an unrelated descriptor.
constexpr bool descriptor_fits(std::uint32_t capacity, std::uint32_t offset, std::uint32_t count, std::uint32_t first,
                               std::uint32_t relative) {
    return offset < capacity && count <= capacity - offset && first < count && relative < count - first;
}

constexpr std::uint64_t mib = 1024ULL * 1024;
constexpr std::size_t max_buffer = 128 * mib;
constexpr std::size_t max_batch = 256 * mib;
constexpr std::size_t inline_bytes = 32 * 1024;

// These limits are for transient draw lists, never texture packs or framebuffer sizes.
constexpr bool range(std::size_t first, std::size_t end, std::size_t stride, std::size_t& bytes) {
    if (first > end || (end && (!stride || end > max_buffer / stride)))
        return false;
    bytes = end * stride;
    return true;
}

constexpr std::size_t capacity(std::size_t bytes) {
    if (bytes > max_buffer)
        return 0;
    const auto extra = bytes / 2 < 4 * mib ? bytes / 2 : 4 * mib;
    const auto padded = (bytes + extra + 255) & ~std::size_t(255);
    return padded == 0 ? 256 : (padded > max_buffer ? max_buffer : padded);
}

constexpr bool fits(std::size_t params, std::size_t vertices, std::size_t indices, std::size_t tiles) {
    return params <= 262144 && vertices <= 1048576 && indices <= 4194304 && tiles <= 262144;
}

constexpr std::uint64_t texture_pool(std::uint64_t dedicated) {
    // UMA drivers can report zero. Leave room for the OS and both upload heaps.
    if (!dedicated)
        return 512 * mib;
    const auto budget = dedicated / 3;
    return budget < 128 * mib ? 128 * mib : (budget > 3072 * mib ? 3072 * mib : budget);
}
} // namespace dkr::runtime::upload_policy
