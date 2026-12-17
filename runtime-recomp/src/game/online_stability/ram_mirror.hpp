#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

namespace dkr::online_stability {
// Attached to one private destination allocation. A stamp is never part of a
// checkpoint, spectator packet or render payload. Reset on reuse by a different
// writer. Only the simulation owner accesses the stamp, after lease retirement.
struct MirrorStamp {
    std::uint64_t source = 0, generation = 0;
    std::size_t length = 0;
};

// Borrowed for this capture only. History slots retain just MirrorStamp.
struct CaptureStamp : MirrorStamp {
    std::span<const std::uint64_t> versions{};
    std::size_t page_bytes = 0, offset = 0;
};

class RamSource {
  public:
    virtual ~RamSource() = default;
    virtual void mirror(std::span<std::uint8_t> destination, MirrorStamp& stamp) = 0;
    virtual std::span<std::uint8_t> memory() = 0;
    // Borrow the completed capture only on the producer thread. Sources that
    // cannot prove that exact generation leave the destination untouched.
    virtual bool copy_capture(std::span<std::uint8_t>, MirrorStamp&, const MirrorStamp&) const noexcept {
        return false;
    }
    // Only local images whose full checkpoint hash has already been verified.
    virtual void rewind(std::span<const std::uint8_t> image, const MirrorStamp&) {
        std::memcpy(memory().data(), image.data(), image.size());
    }
    // The simulation owner can attest that no guest write has occurred
    // since this exact capture. Other callers pass an empty live stamp.
    virtual void rewind_capture(std::span<const std::uint8_t> image, const MirrorStamp& target,
                                const MirrorStamp&) {
        rewind(image, target);
    }
    virtual std::size_t page_size() const noexcept {
        return 0;
    }
    virtual std::span<const std::uint64_t> versions() const noexcept {
        return {};
    }
};

inline void copy_ram(std::span<std::uint8_t> destination, const std::uint8_t* original, RamSource* source,
                     MirrorStamp* stamp) {
    if (source && stamp && source->memory().data() == original && destination.size() <= source->memory().size()) {
        source->mirror(destination, *stamp);
    } else {
        if (stamp)
            *stamp = {};
        std::memcpy(destination.data(), original, destination.size());
    }
}
} // namespace dkr::online_stability
