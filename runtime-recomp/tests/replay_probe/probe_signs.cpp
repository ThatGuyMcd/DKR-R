// Guest textures of number signs 5 to 8 for the eight-player character select.
// The retail models carry sign textures 1 to 4 only, so the other four live in
// the checkpointed block: a TextureHeader, its pixels and its load commands,
// exactly as load_texture and material_init leave a retail sign in RAM.
#include "probe_eight.h"
#include "eight_humans/number_signs.hpp"
#include "recomp.h"
#include <cstdint>

namespace {
using dkr::runtime::eight_humans::kNumberSigns;
constexpr std::uint32_t kHeader = 0x20, kSide = 32, kPixels = kSide * kSide * 2, kCommands = 7;
constexpr std::uint32_t kStride = kHeader + kPixels + 0x40;
static_assert(kHeader + kPixels + kCommands * 8 <= kStride);
static_assert(DKR_EIGHT_SIGN_DATA % 16 == 0 && kStride % 16 == 0);
static_assert(DKR_EIGHT_SIGN_DATA + kNumberSigns.size() * kStride <= DKR_EIGHT_BYTES);

gpr guest(std::uint32_t address) {
    return static_cast<gpr>(static_cast<std::int32_t>(address));
}
bool guest_pointer(std::uint32_t value, std::uint32_t span) {
    return value >= 0x80000400U && value < 0x80800000U - span && value % 4 == 0;
}
constexpr unsigned digit(char c) {
    return c <= '9' ? unsigned(c - '0') : unsigned(c - 'a') + 10U;
}

// A retail sign: 32x32 RGBA16 with the seven-command single-block loader. Its
// first command points at the pixels; nothing else depends on the address.
bool retail_sign(std::uint8_t* rdram, std::uint32_t texture) {
    if (!guest_pointer(texture, kHeader + kPixels) || MEM_BU(0, guest(texture)) != kSide ||
        MEM_BU(1, guest(texture)) != kSide || (MEM_BU(2, guest(texture)) & 15) != 1 ||
        MEM_H(0x0A, guest(texture)) != static_cast<int>(kCommands))
        return false;
    const auto commands = static_cast<std::uint32_t>(MEM_W(0x0C, guest(texture)));
    return guest_pointer(commands, kCommands * 8) &&
           static_cast<std::uint32_t>(MEM_W(4, guest(commands))) == texture + kHeader - 0x80000000U;
}
// Guest addresses stay in sign-extended 64-bit registers here: MSVC folds the
// two 32-bit address sums of a copy loop into one that is off by 2^32.
void copy_words(std::uint8_t* rdram, gpr to, gpr from, gpr bytes) {
    for (gpr at = 0; at < bytes; at += 4)
        MEM_W(at, to) = MEM_W(at, from);
}
void build(std::uint8_t* rdram, std::uint32_t retail) {
    const gpr header = guest(retail), commands = static_cast<gpr>(MEM_W(0x0C, header));
    const gpr block = guest(DKR_EIGHT_BLOCK);
    for (gpr sign = 0; sign < kNumberSigns.size(); ++sign) {
        const gpr texture = block + DKR_EIGHT_SIGN_DATA + sign * kStride;
        const gpr pixels = texture + kHeader, loader = pixels + kPixels;
        copy_words(rdram, texture, header, kHeader);
        copy_words(rdram, loader, commands, kCommands * 8);
        MEM_W(0x0C, texture) = static_cast<std::int32_t>(loader);
        MEM_W(4, loader) = static_cast<std::int32_t>(pixels - guest(0x80000000U));
        const auto& source = kNumberSigns[sign];
        for (gpr y = 0; y < kSide; ++y) // Retail signs store the bottom row first.
            for (gpr x = 0; x < kSide; ++x)
                MEM_H((y * kSide + x) * 2, pixels) =
                    static_cast<std::int16_t>(source.palette[digit(source.rows[kSide - 1 - y][x])]);
        MEM_W(DKR_EIGHT_SIGN_TEXTURES + sign * 4, block) = static_cast<std::int32_t>(texture);
    }
}
} // namespace

extern "C" uint32_t dkr_probe_eight_sign_texture(uint8_t* rdram, uint32_t model, uint32_t player) {
    if (player < 4 || player >= 4 + kNumberSigns.size() || !guest_pointer(model, 0x80))
        return 0;
    // Every model shows the retail sign textures, the custom characters checked
    // so far included. One with another format keeps its own signs, undistorted:
    // players 5 to 8 then read 1 to 4 on it.
    const auto textures = static_cast<std::uint32_t>(MEM_W(0, guest(model)));
    const auto own = guest_pointer(textures, 32) ? static_cast<std::uint32_t>(MEM_W(0, guest(textures))) : 0U;
    if (!retail_sign(rdram, own))
        return 0;
    const auto at = DKR_EIGHT_SIGN_TEXTURES + (player - 4) * 4;
    if (!MEM_W(at, guest(DKR_EIGHT_BLOCK)))
        build(rdram, own);
    return static_cast<std::uint32_t>(MEM_W(at, guest(DKR_EIGHT_BLOCK)));
}
