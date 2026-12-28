#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace dkr::online_stability {
// Use the local draw except for bytes written after the shared render.
// The four buffers are disjoint. Most pages have no later HUD writes.
inline void compose_camera_page(std::uint8_t* output, const std::uint8_t* local, const std::uint8_t* live,
                                const std::uint8_t* shared, std::size_t length) {
    if (!length)
        return;
    std::memcpy(output, local, length);
    if (std::memcmp(live, shared, length) == 0)
        return;
    constexpr std::size_t block = 64;
    std::size_t b = 0;
    for (; length - b >= block; b += block) {
        if (std::memcmp(live + b, shared + b, block) == 0)
            continue;
        for (std::size_t c = b; c < b + block; ++c)
            if (live[c] != shared[c])
                output[c] = live[c];
    }
    for (; b < length; ++b)
        if (live[b] != shared[b])
            output[b] = live[b];
}
} // namespace dkr::online_stability
