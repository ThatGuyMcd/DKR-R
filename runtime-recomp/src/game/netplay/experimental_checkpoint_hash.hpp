#pragma once
#include "../online_stability/ram_mirror.hpp"
#include <cstdint>
#include <span>

namespace dkr::runtime::netplay::experimental {
// Local checkpoint integrity only, NOT authentication or permission to restore
// a network-supplied image. The stable mode's checksum/wire format is untouched.
std::uint64_t checkpoint_hash(std::span<const std::uint8_t> bytes);

class CaptureHash {
    online_stability::MirrorStamp last_{};
    std::size_t offset_ = 0, page_ = 0, valid_blocks_ = 0;
    const std::uint8_t* workspace_ = nullptr;

  public:
    // Caller owns exclusive access to this scratch until invalidation.
    std::uint64_t compute(std::span<const std::uint8_t> bytes, const online_stability::CaptureStamp& stamp,
                          std::span<std::uint8_t> workspace);
};
} // namespace dkr::runtime::netplay::experimental
