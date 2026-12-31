#pragma once

#include <cstdint>
#include <cstring>

namespace dkr::runtime::online_presentation {
// A single tick's observations. Retail draws windows 1..7 together after the
// camera pass. Suppress the pass only when Taj owns its entire output.
struct TajDialogue {
    static constexpr std::uint32_t base = 0x80000000U, limit = base + 0x800000U;
    static constexpr unsigned window_size = 0x28;
    std::uint32_t table = 0, head = 0, cursor = 0, first = 0, last = 0;
    int visitor = -1;

    static std::uint32_t read(const std::uint8_t* ram, std::uint32_t address) {
        std::uint32_t result = 0;
        if (address >= base && address <= limit - 4 && !(address & 3U))
            std::memcpy(&result, ram + (address - base), 4);
        return result;
    }

    // DialogueBoxBackground.flags is the low half of the guest word at 0x1c.
    static bool open(const std::uint8_t* ram, std::uint32_t windows, unsigned i) {
        return (read(ram, windows + i * window_size + 0x1c) & 0x8000U) != 0;
    }

    void remember(const std::uint8_t* ram, std::uint32_t windows, unsigned port) {
        *this = {};
        if (port >= 8 || windows < base || windows > limit - 8 * window_size || !open(ram, windows, 1))
            return;
        table = windows;
        head = read(ram, windows + window_size + 0x24);
        visitor = static_cast<int>(port);
    }

    void begin(const std::uint8_t* ram, std::uint32_t holder, int current) {
        if (visitor < 0 || visitor != current || !head || cursor || !open(ram, table, 1) ||
            read(ram, table + window_size + 0x24) != head)
            return;
        for (unsigned i = 2; i < 8; ++i)
            if (open(ram, table, i))
                return;
        cursor = holder;
        first = read(ram, holder);
    }

    void finish(const std::uint8_t* ram) {
        if (cursor && !last)
            last = read(ram, cursor);
    }

    bool hide(unsigned physical, bool observer, std::uint32_t start, std::uint32_t end) const {
        return visitor >= 0 && (observer || physical != static_cast<unsigned>(visitor)) && start >= base &&
               end <= limit && end > start && !((start | end | first | last) & 7U) && first >= start && last > first &&
               last - first < 0x40000U && last <= end - 16U;
    }
};
} // namespace dkr::runtime::online_presentation
