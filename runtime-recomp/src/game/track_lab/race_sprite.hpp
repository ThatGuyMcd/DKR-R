#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>

namespace dkr::track_lab {
inline constexpr std::size_t race_sprite_size = 32 + 32 * 32 * 2;

// Require the complete authored fallback, not just a prefix match in somebody's
// picture. Only the big-endian logical slot at [44,46) is variable.
inline std::optional<unsigned> race_sprite_id(std::span<const std::uint8_t> data) {
    constexpr std::array<std::uint8_t, 32> header{32, 32, 1, 0, 0, 1, 0, 0,  0, 0, 0, 0, 0, 0, 0, 0,
                                                  0,  0,  1, 0, 0, 0, 8, 32, 0, 0, 0, 0, 0, 0, 0, 0};
    constexpr char tag[] = "TL-SPRITE-01";
    if (data.size() != race_sprite_size || !std::equal(header.begin(), header.end(), data.begin()) ||
        !std::equal(tag, tag + sizeof(tag) - 1, data.begin() + 32) || data[44] || data[45] >= 193 ||
        !std::all_of(data.begin() + 46, data.end(), [](std::uint8_t v) { return v == 255; }))
        return {};
    return data[45];
}

// Session setup follows verified ROM selection. Only decoder-private
// memory may receive artwork, never the guest or the immutable frame.
void begin_race_sprites(const std::filesystem::path& selected);
inline thread_local std::span<std::uint8_t> sprite_workspace;
struct SpriteWorkspace {
    std::span<std::uint8_t> previous = sprite_workspace;
    explicit SpriteWorkspace(std::span<std::uint8_t> workspace) {
        sprite_workspace = workspace.size() >= 0x800000 ? workspace.first(0x800000) : std::span<std::uint8_t>{};
    }
    SpriteWorkspace(const SpriteWorkspace&) = delete;
    SpriteWorkspace& operator=(const SpriteWorkspace&) = delete;
    ~SpriteWorkspace() {
        sprite_workspace = previous;
    }
};
// A display list can point to a different image, even under a valid
// decoder lease. Restrict both header reads and texels to that lease.
inline std::span<std::uint8_t> private_sprite_pixels(const std::uint8_t* image, std::uint32_t address) {
    constexpr std::size_t bytes = race_sprite_size - 32;
    if (sprite_workspace.empty() || sprite_workspace.data() != image || address < 32 || (address & 7u) ||
        address > sprite_workspace.size() - bytes)
        return {};
    return sprite_workspace.subspan(address, bytes);
}
} // namespace dkr::track_lab
