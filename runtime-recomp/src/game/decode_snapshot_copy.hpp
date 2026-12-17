#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

namespace dkr::runtime {
// The decoder can write back into its own arena. Compare against that arena
// itself so a previous renderer write is restored even if the guest did not
// change the corresponding page.
inline std::size_t refresh_decode_snapshot(std::uint8_t* arena, std::span<const std::uint8_t> image) {
    constexpr std::size_t page_bytes = 4096;
    std::size_t copied = 0;
    for (std::size_t offset = 0; offset < image.size(); offset += page_bytes) {
        const auto count = std::min(page_bytes, image.size() - offset);
        if (std::memcmp(arena + offset, image.data() + offset, count) != 0) {
            std::memcpy(arena + offset, image.data() + offset, count);
            copied += count;
        }
    }
    return copied;
}
} // namespace dkr::runtime
