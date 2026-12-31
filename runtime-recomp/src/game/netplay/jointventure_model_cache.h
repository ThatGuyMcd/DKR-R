#pragma once
#include "eight_racer_block.h"

/* The loader stores a pair before checking count < capacity. Taj's temporary
   replacement can be model 70. The free-index stack already holds 100 entries.
   The pairs live inside the checkpointed JOINTVENTURE block, below rumble. */
#define DKR_JV_MODEL_SLOT 0x4124U
#define DKR_JV_MODEL_PAIRS 0x4400U
#define DKR_JV_MODEL_TABLE (DKR_EIGHT_BLOCK + DKR_JV_MODEL_PAIRS)
#define DKR_JV_MODEL_CELLS 100U
#define DKR_JV_STOCK_CELLS 70U

#ifdef __cplusplus
#include <span>
namespace dkr::runtime::netplay::jointventure {
static_assert(DKR_JV_MODEL_SLOT >= DKR_EIGHT_JV_DEPARTED + 4U && DKR_JV_MODEL_SLOT + 4U <= DKR_JV_MODEL_PAIRS);
static_assert(DKR_JV_MODEL_PAIRS + DKR_JV_MODEL_CELLS * 8U <= DKR_EIGHT_RUMBLE);
struct ModelCache {
    uint32_t count, table; // Revision-specific guest symbols.
    static constexpr auto base = DKR_EIGHT_BLOCK & 0xE0000000U;
    static constexpr auto extent = DKR_EIGHT_BLOCK - base + DKR_EIGHT_BYTES;
    static bool readable(uint32_t p, unsigned bytes) {
        return p > base && (p & 3U) == 0 && p - base <= DKR_EIGHT_BLOCK - base - bytes;
    }
    static uint32_t word(const uint8_t* ram, uint32_t p) {
        uint32_t value;
        memcpy(&value, ram + (p - base), sizeof(value));
        return value;
    }
    bool valid(std::span<const uint8_t> ram, bool expanded) const {
        if (ram.size() < extent)
            return false;
        const auto slot = dkr_eight_word(ram.data(), DKR_JV_MODEL_SLOT);
        if (!expanded)
            return slot == 0;
        return slot == table && readable(table, 4) && readable(count, 4) &&
               word(ram.data(), table) == DKR_JV_MODEL_TABLE && word(ram.data(), count) < DKR_JV_MODEL_CELLS;
    }
    // Cold admission only. Keep the original allocation owned by the guest.
    // Preserve pair order, vacant indices and model references.
    bool install(std::span<uint8_t> ram) const {
        if (!valid(ram, false) || !readable(table, 4) || !readable(count, 4) ||
            dkr_eight_word(ram.data(), DKR_EIGHT_JV) != 1)
            return false;
        const auto from = word(ram.data(), table);
        const auto used = word(ram.data(), count);
        if (used >= DKR_JV_STOCK_CELLS || !readable(from, DKR_JV_STOCK_CELLS * 8U))
            return false;
        auto* pairs = ram.data() + (DKR_JV_MODEL_TABLE - base);
        memset(pairs, 0, DKR_JV_MODEL_CELLS * 8U);
        memcpy(pairs, ram.data() + (from - base), used * 8U);
        const uint32_t address = DKR_JV_MODEL_TABLE;
        memcpy(ram.data() + (table - base), &address, sizeof(address));
        dkr_eight_set_word(ram.data(), DKR_JV_MODEL_SLOT, table);
        return true;
    }
};
} // namespace dkr::runtime::netplay::jointventure
#endif
