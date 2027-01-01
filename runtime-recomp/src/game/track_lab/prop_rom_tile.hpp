#pragma once

#include "project.hpp"
#include "../mods/legacy_asset_bank.hpp"
#include "../textures/texture_decode.hpp"

namespace dkr::track_lab {
namespace rom_detail {
// Decode just the initial frame using the same interlacing and colour
// rules as the local texture viewer. Cache no paths, packed records or HD data.
inline Tile first_tile(const mods::AssetBank& bank, mods::View packed) {
    using namespace dkr::mods;
    const auto prefix = slice(packed, 0, 32);
    const auto decoded = prefix[0x1d] ? inflate_asset(packed.subspan(32), 4 * MiB) : Bytes{};
    const View frame = prefix[0x1d] ? View(decoded) : packed;
    const auto header = slice(frame, 0, 32);
    const unsigned width = header[0], height = header[1], format = header[2] & 15;
    if (!width || !height || !prefix[0x12] || format > 8)
        throw Error("The local preview has an unsupported texture frame.");
    View palette;
    if (format >= 7)
        palette = slice(bank.stock_section(14), be16(prefix, 8), format == 7 ? 32 : 128);
    const auto pic = runtime::texture_dump::decode_asset(frame.subspan(32), width, height, format,
                                                         (be16(header, 6) & 0x400) != 0, palette);
    Tile tile;
    for (unsigned y = 0; y < 32; ++y)
        for (unsigned x = 0; x < 32; ++x) {
            const unsigned sx = (2 * x + 1) * width / 64, sy = (2 * y + 1) * height / 64;
            auto p = pic.rgba.data() + 4 * (sy * width + sx);
            tile.pixels[32 * y + x] =
                unsigned(p[0]) | (unsigned(p[1]) << 8) | (unsigned(p[2]) << 16) | (unsigned(p[3]) << 24);
        }
    return tile;
}
} // namespace rom_detail

inline Tile rom_tile(const mods::AssetBank& bank, unsigned textureID) {
    return rom_detail::first_tile(bank, bank.record(2, textureID));
}
} // namespace dkr::track_lab
