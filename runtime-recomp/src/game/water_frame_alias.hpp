#pragma once
#include <cstdint>
#include <memory>
#include <unordered_map>

namespace dkr::runtime::water {
// Selection depends on the source frame, even when two draws have identical TMEM.
// Only the display-list thread reads this table. Never retain guest pointers.
struct WaterFrame {
    std::uint64_t alias;
    std::uint64_t native = 0, selected = 0;
};
using WaterFrames = std::unordered_map<std::uint32_t, WaterFrame>;
inline thread_local std::shared_ptr<WaterFrames> active_frames;
inline WaterFrame* frame_at(std::uint32_t address) {
    if (!active_frames || active_frames->empty())
        return nullptr;
    const auto it = active_frames->find(address & 0x1FFFFFFFU);
    return it == active_frames->end() ? nullptr : &it->second;
}
} // namespace dkr::runtime::water
