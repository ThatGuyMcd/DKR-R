#pragma once
#include <array>
#include <cstdint>
#include <span>

namespace dkr::runtime::custom_music {
// Cursor over a session-local copy of a verified stock compact sequence.
// Only the loop counters in this copy are ever changed.
struct CourseSequence {
    struct Track {
        unsigned at = 0, backup = 0, left = 0;
        std::uint64_t next = 0;
        std::uint8_t status = 0;
    };
    struct Message {
        std::uint8_t status = 0, key = 0, value = 0;
        std::uint32_t duration = 0, tempo = 0;
    };
    std::array<Track, 16> tracks{};
    std::span<std::uint8_t> bytes;
    unsigned division = 0;
    bool start(std::span<std::uint8_t> data);
    bool next(std::uint64_t tick, Message& out);
};
} // namespace dkr::runtime::custom_music
