// Number signs 5 to 8 of the eight-player character select, in the style of the
// retail signs 1 to 4 (32x32, RGBA5551, stored bottom row first). Original
// pixels, not game data. Baked so every peer's guest RAM holds the same bytes.
// One row of text is one row of the sign, top first; digits index the palette.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
namespace dkr::runtime::eight_humans {
struct SignPixels {
    std::array<std::uint16_t, 16> palette;
    std::array<const char*, 32> rows;
};
inline constexpr std::array<SignPixels, 4> kNumberSigns{{
    // 5
    {{0xFFF3, 0xFFF1, 0xFFF1, 0xFFED, 0xFFE7, 0xFFDF, 0xFFAD, 0xFF9D, 0xF767, 0xF69F, 0x067F, 0xFD99, 0xCD9D, 0xBC55,
      0x35F5, 0x5B59},
     {"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
      "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", "aaaaaaaaacbbbbbbbbbbbbbbceaaaaaa", "aaaaaaaac8622222222222226deaaaaa",
      "aaaaaaae920000000000000008faaaaa", "aaaaaaac800000000000000006faaaaa", "aaaaaaac811111111111111118faaaaa",
      "aaaaaaac81111666666666669deaaaaa", "aaaaaaab63336c99cddffffffeaaaaaa", "aaaaaaab633333333689deaaaaaaaaaa",
      "aaaaaaeb3333333333338beaaaaaaaaa", "aaaaaaeb33333333333338deaaaaaaaa", "aaaaaae9333333333333339feaaaaaaa",
      "aaaaaae9444449cc9444444cfaaaaaaa", "aaaaaaeb8449dffffb844448faaaaaaa", "aaaaaaaeddddfaaaaeb44444deaaaaaa",
      "aaaaaaaaeffeaaaaaac94444dfaaaaaa", "aaaaaaaaaeeaaaaaaac94444dfaaaaaa", "aaaaaaaebbbcaaaaaac75555dfaaaaaa",
      "aaaaaaeb7559ceaaec955555deaaaaaa", "aaaaaac955559bbbb9555559faaaaaaa", "aaaaaac7555555775555557dfaaaaaaa",
      "aaaaaac955555555555557cfaaaaaaaa", "aaaaaaeb9777777777777cfeaaaaaaaa", "aaaaaaaecb9777777779dfeaaaaaaaaa",
      "aaaaaaaaaffdc9999cdffaaaaaaaaaaa", "aaaaaaaaaaaffffffffaaaaaaaaaaaaa", "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
      "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"}},
    // 6
    {{0xFFF3, 0xFFED, 0xFFE9, 0xFFE9, 0xFFE3, 0xFFDF, 0xFFDF, 0xFF25, 0xEE9D, 0xED9B, 0xCC97, 0xB319, 0x919B, 0x80E3,
      0x8033, 0x8037},
     {"ffffffffffffffffffffffffffffffff", "ffffffffffffffffffffffffffffffff", "ffffffffffffffffffffdbdfffffffff",
      "ffffffffffffffffffda878aefffffff", "ffffffffffffffffeb930009cfffffff", "ffffffffffffffeb97000001cfffffff",
      "fffffffffffffd9810000001cfffffff", "ffffffffffffd9300000000acfffffff", "fffffffffffe9300000007acefffffff",
      "ffffffffffe971111113acdfffffffff", "ffffffffffa71111118bceffffffffff", "fffffffffb8111117abcffffffffffff",
      "ffffffffc93111117779adffffffffff", "fffffffe93222222222379bfffffffff", "fffffffb822222222222238cffffffff",
      "fffffffa722222222222223adfffffff", "ffffffe97222223443222227beffffff", "ffffffc8344448abba734444adffffff",
      "ffffffb744448cdeed9744448cffffff", "ffffffa74444adffffd944448cffffff", "ffffffa64444bdffffd944448cffffff",
      "ffffffb644448aceec9844448cffffff", "ffffffc86666669999666666adffffff", "ffffffe96666666666666668beffffff",
      "fffffffb955555555555555adfffffff", "ffffffffb9555555555555acffffffff", "fffffffffb98555555558bcfffffffff",
      "ffffffffffdcaa8888aacdffffffffff", "ffffffffffffdccccccdffffffffffff", "ffffffffffffffffffffffffffffffff",
      "ffffffffffffffffffffffffffffffff", "ffffffffffffffffffffffffffffffff"}},
    // 7
    {{0xFFF3, 0xFFF1, 0xFFEF, 0xFFEF, 0xFFEB, 0xFFE7, 0xFFDF, 0xFFA9, 0xFF67, 0xEE5D, 0xE517, 0xEC4B, 0xFBC1, 0xA3CF,
      0xD301, 0x9A89},
     {"cccccccccccccccccccccccccccccccc", "cccccccccccccccccccccccccccccccc", "cccccccccccccccccccccccccccccccc",
      "cccccccccccccccccccccccccccccccc", "cccccccbaaaaaaaaaaaaaaaabccccccc", "cccccb9733333333333333337aeccccc",
      "ccccca70000000000000000008fccccc", "ccccc930000000000000000003decccc", "ccccca31111111111111111113dccccc",
      "cccccb82222222222222222229fccccc", "ccccccadaaaaaaaaaa8222228deccccc", "ccccccceeeeeeeeeea744444afcccccc",
      "ccccccccccccccccb9444449fccccccc", "cccccccccccccccc9744447deccccccc", "ccccccccccccccca844444afcccccccc",
      "ccccccccccccccc9555558fecccccccc", "ccccccccccccccb955555dfccccccccc", "cccccccccccccca855559fcccccccccc",
      "cccccccccccccb955555aecccccccccc", "ccccccccccccca655556fccccccccccc", "ccccccccccccc966666afccccccccccc",
      "ccccccccccccb966666deccccccccccc", "cccccccccccca666669fcccccccccccc", "cccccccccccb966666decccccccccccc",
      "ccccccccccca666666fccccccccccccc", "ccccccccccca66666afccccccccccccc", "ccccccccccca66666deccccccccccccc",
      "ccccccccccca9666afcccccccccccccc", "ccccccccccccaaaafecccccccccccccc", "cccccccccccccfffcccccccccccccccc",
      "cccccccccccccccccccccccccccccccc", "cccccccccccccccccccccccccccccccc"}},
    // 8
    {{0xFFF1, 0xFFEF, 0xFFEB, 0xFFE9, 0xFFE5, 0xFFE1, 0xFFDD, 0xFFA5, 0xF723, 0xEDDB, 0xCC53, 0xA351, 0x6A4F, 0x39D1,
      0x39D3, 0x498F},
     {"eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee", "eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee", "eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee",
      "eeeeeeeeeeeeecbbbbceeeeeeeeeeeee", "eeeeeeeeeeeba988889abeeeeeeeeeee", "eeeeeeeeeda9100000019adeeeeeeeee",
      "eeeeeeeeea800000000009ceeeeeeeee", "eeeeeeeeb9100000000001bfeeeeeeee", "eeeeeeeea30000111100008ceeeeeeee",
      "eeeeeeed911112abb911111bdeeeeeee", "eeeeeeec91111acdda81111bdeeeeeee", "eeeeeeed9211189aa931112bdeeeeeee",
      "eeeeeeeea72222233222228ceeeeeeee", "eeeeeeeeb9222222222222afeeeeeeee", "eeeeeeeeda832222222239cdeeeeeeee",
      "eeeeeeeeca97333333337aafeeeeeeee", "eeeeeeeda84333333333349cdeeeeeee", "eeeeeeeb944444444444444aceeeeeee",
      "eeeeeef97444478998744448bdeeeeee", "eeeeeeb944448bcccca84444afeeeeee", "eeeeeeb85558bfeeeeb955559ceeeeee",
      "eeeeeea85558bdeeeed955559ceeeeee", "eeeeeeb955559abccba95555afeeeeee", "eeeeeec96555669999665556bfeeeeee",
      "eeeeeeea6666666666666669ceeeeeee", "eeeeeeec966666666666669bfeeeeeee", "eeeeeeeeb9666666666669bfeeeeeeee",
      "eeeeeeeeecaa96666669acfeeeeeeeee", "eeeeeeeeeedfcbbaabbcfdeeeeeeeeee", "eeeeeeeeeeeeedffffdeeeeeeeeeeeee",
      "eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee", "eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee"}},
}};

constexpr unsigned sign_digit(char c) {
    return c <= '9' ? unsigned(c - '0') : unsigned(c - 'a') + 10U;
}
inline constexpr unsigned kSignSide = 32;
// Texel (x, y) of sign 5 + `sign` as the guest stores it, bottom row first.
constexpr std::uint16_t sign_texel(std::size_t sign, std::size_t x, std::size_t y) {
    const auto& source = kNumberSigns[sign];
    return source.palette[sign_digit(source.rows[kSignSide - 1 - y][x])];
}

// Models address a sign in texels of their own texture, so a sign of another
// size needs other coordinates, and its format is irrelevant: the header and
// load commands that replace it bring their own. The tile's shift scales the
// coordinates to these 32x32 pixels, which then serve every model.
// Returns 0 to 3 for a side of 8, 16, 32 or 64 texels, the largest that fits:
// on an odd size the number is smaller, never cut off. -1: no room for one.
inline constexpr int kSignScales = 4;
constexpr int sign_scale(unsigned side) {
    return side < 8 ? -1 : side < 16 ? 0 : side < 32 ? 1 : side < 64 ? 2 : 3;
}
inline constexpr std::array<std::uint32_t, kSignScales> kSignTileShift{14, 15, 0, 1}; // x4, x2, x1, x1/2

// gDPLoadTextureBlock(RGBA, 16 bit, 32x32, clamped), as material_init writes it
// for a retail sign when both scales are 2. `pixels` is a physical address.
inline constexpr std::size_t kSignCommands = 7;
constexpr std::array<std::uint32_t, kSignCommands * 2> sign_loader(std::uint32_t pixels, int across, int down) {
    const std::uint32_t tile = 2U << 18 | 2U << 8 | kSignTileShift[std::size_t(down)] << 10 | // G_TX_CLAMP
                               kSignTileShift[std::size_t(across)];
    constexpr std::uint32_t last = (kSignSide - 1) << 2;
    return {0xFD100000U,
            pixels, // SetTextureImage
            0xF5100000U,
            7U << 24 | tile, // SetTile, load
            0xE6000000U,
            0U, // LoadSync
            0xF3000000U,
            7U << 24 | (kSignSide * kSignSide - 1) << 12 | 0x100U, // LoadBlock
            0xE7000000U,
            0U, // PipeSync
            0xF5100000U | (kSignSide * 2 / 8) << 9,
            tile, // SetTile, render
            0xF2000000U,
            last << 12 | last}; // SetTileSize
}
} // namespace dkr::runtime::eight_humans
