// Guest textures of number signs 5 to 8 for the eight-player character select.
// The models carry sign textures 1 to 4 only, so the other four live in the
// checkpointed block: their pixels once, and a TextureHeader with its load
// commands for every sign size, as load_texture and material_init leave a
// retail sign in RAM. Nothing depends on the format of the model's own signs.
// Entries never change once written: display lists of two models, or of the
// previous frame, may still point at them.
#include "probe_eight.h"
#include "eight_humans/number_signs.hpp"
#include "recomp.h"
#include <cstdint>

namespace {
using namespace dkr::runtime::eight_humans;
constexpr std::uint32_t kFirst = 4; // Player 5, the first without a retail sign.
constexpr std::uint32_t kHeader = 0x20, kPixels = kSignSide * kSignSide * 2;
static_assert(kHeader + kSignCommands * 8 <= DKR_EIGHT_SIGN_VIEW_BYTES);
static_assert(DKR_EIGHT_SIGN_DATA % 16 == 0 && DKR_EIGHT_SIGN_VIEWS % 16 == 0 && DKR_EIGHT_SIGN_VIEW_BYTES % 16 == 0);
static_assert(DKR_EIGHT_SIGN_DATA + kNumberSigns.size() * kPixels <= 0x2600);
static_assert(DKR_EIGHT_SIGN_VIEWS + kNumberSigns.size() * kSignScales * kSignScales * DKR_EIGHT_SIGN_VIEW_BYTES <=
              DKR_EIGHT_SETUP);

// Guest addresses stay in sign-extended 64-bit registers here: MSVC folds the
// two 32-bit address sums of a copy loop into one that is off by 2^32.
gpr guest(std::uint32_t address) {
    return static_cast<gpr>(static_cast<std::int32_t>(address));
}
bool guest_pointer(std::uint32_t value, std::uint32_t span) {
    return value >= 0x80000400U && value < 0x80800000U - span && value % 4 == 0;
}

std::uint32_t sign_pixels(std::uint8_t* rdram, std::uint32_t sign) {
    const gpr block = guest(DKR_EIGHT_BLOCK), at = block + DKR_EIGHT_SIGN_DATA + gpr(sign) * kPixels;
    if (!MEM_W(DKR_EIGHT_SIGN_TEXTURES + sign * 4, block)) {
        for (gpr y = 0; y < kSignSide; ++y)
            for (gpr x = 0; x < kSignSide; ++x)
                MEM_H((y * kSignSide + x) * 2, at) = static_cast<std::int16_t>(sign_texel(sign, x, y));
        MEM_W(DKR_EIGHT_SIGN_TEXTURES + sign * 4, block) = static_cast<std::int32_t>(at);
    }
    return static_cast<std::uint32_t>(at);
}
} // namespace

// The model's texture player - 4 is the one to replace. The importer admits
// only characters with the retail sign textures today, but a model is untrusted
// guest data here: without that texture there is nothing to replace.
extern "C" uint32_t dkr_probe_eight_sign_texture(uint8_t* rdram, uint32_t model, uint32_t player) {
    if (player < kFirst || player >= kFirst + kNumberSigns.size() || !guest_pointer(model, 0x80))
        return 0;
    const auto sign = player - kFirst;
    const auto textures = static_cast<std::uint32_t>(MEM_W(0, guest(model)));
    if (MEM_H(0x22, guest(model)) <= static_cast<int>(sign) || !guest_pointer(textures, (sign + 1) * 8))
        return 0;
    const auto own = static_cast<std::uint32_t>(MEM_W(sign * 8, guest(textures)));
    if (!guest_pointer(own, kHeader))
        return 0;
    const int across = sign_scale(MEM_BU(0, guest(own))), down = sign_scale(MEM_BU(1, guest(own)));
    if (across < 0 || down < 0)
        return 0;
    const auto view =
        DKR_EIGHT_BLOCK + DKR_EIGHT_SIGN_VIEWS +
        ((sign * kSignScales + unsigned(across)) * kSignScales + unsigned(down)) * DKR_EIGHT_SIGN_VIEW_BYTES;
    const gpr header = guest(view);
    const auto pixels = sign_pixels(rdram, sign);
    if (MEM_H(0x0A, header) != static_cast<int>(kSignCommands)) {
        // Width, height, opaque RGBA16; one instance, clamped both ways; one frame.
        MEM_W(0x00, header) = 0x20201100;
        MEM_W(0x04, header) = 0x000100C0;
        MEM_W(0x08, header) = static_cast<std::int32_t>(kSignCommands);
        MEM_W(0x0C, header) = static_cast<std::int32_t>(view + kHeader);
        MEM_W(0x10, header) = 0x00000100;
        MEM_W(0x14, header) = static_cast<std::int32_t>(kHeader + kPixels);
        const auto loader = sign_loader(pixels - 0x80000000U, across, down);
        for (gpr i = 0; i < loader.size(); ++i)
            MEM_W(kHeader + i * 4, header) = static_cast<std::int32_t>(loader[i]);
    }
    return view;
}
