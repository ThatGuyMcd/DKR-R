#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>

namespace dkr::runtime {
// A draw list often switches back and forth between the same few materials.
// Keep successful resolutions only for the lifetime of this pass, where the
// renderer already guarantees the lifetime of its pipeline pointers.
template <class Key, class Value> class RasterPassCache {
    static_assert(std::is_trivially_copyable_v<Key>);
    struct Entry {
        unsigned char bytes[sizeof(Key)];
        Value value;
    };
    std::array<Entry, 64> entries_;
    std::uint64_t valid_ = 0;

  public:
    template <class Resolve> Value resolve(const Key& key, Resolve resolve_miss) {
        const auto slot = key.hash() & 63U;
        const auto mask = std::uint64_t{1} << slot;
        auto& entry = entries_[slot];
        if ((valid_ & mask) && std::memcmp(entry.bytes, &key, sizeof(Key)) == 0)
            return entry.value;
        // A shader still compiling may be available on the very next draw.
        const Value value = resolve_miss(key);
        if (value) {
            std::memcpy(entry.bytes, &key, sizeof(Key));
            entry.value = value;
            valid_ |= mask;
        }
        return value;
    }
};
} // namespace dkr::runtime
