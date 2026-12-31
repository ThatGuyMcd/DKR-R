#pragma once
#include "jointventure_drivers.hpp"

namespace dkr::runtime::netplay::jointventure {
// A conversation belongs to one racer in this hub AND to its original
// controller lease. A change of lead or a rejoin must never inherit the menu.
struct TajVisit {
    static_assert(DKR_EIGHT_JV_DRIVERS + DriverHandoff::stride * kMaxHumans <= DKR_EIGHT_JV_TAJ);
    static_assert(DKR_EIGHT_JV_TAJ_SWAP + 4 <= DKR_JV_MODEL_PAIRS);
    static constexpr unsigned visible = 1U << 16;
    static constexpr bool speaking(unsigned mode) {
        return (mode >= 1 && mode <= 6) || mode == 10 || mode == 11;
    }
    static constexpr bool occupied(unsigned mode) {
        return speaking(mode) || mode == 7 || mode == 8 || mode == 15;
    }
    static void clear(std::uint8_t* ram) {
        for (unsigned a = DKR_EIGHT_JV_TAJ; a <= DKR_EIGHT_JV_TAJ_CAMERA; a += 4)
            dkr_eight_set_word(ram, a, 0);
    }
    static unsigned slot(const std::uint8_t* ram) {
        return (dkr_eight_word(ram, DKR_EIGHT_JV_TAJ) & 255U) - 1U;
    }
    static constexpr unsigned leased = 1U << 24;
    static constexpr unsigned swap_slot(unsigned swap) {
        return (swap & 255U) - 1U;
    }
    static constexpr unsigned original(unsigned swap) {
        return (swap >> 8) & 255U;
    }
    static constexpr unsigned requested(unsigned swap) {
        return (swap >> 16) & 255U;
    }
    static constexpr unsigned pending(unsigned s, unsigned before, unsigned after, bool visitor) {
        return (s + 1U) | (before << 8) | (after << 16) | (visitor ? leased : 0U);
    }
    static bool valid(const std::uint8_t* ram, unsigned n) {
        const auto id = dkr_eight_word(ram, DKR_EIGHT_JV_TAJ);
        const auto swap = dkr_eight_word(ram, DKR_EIGHT_JV_TAJ_SWAP);
        if (dkr_eight_word(ram, DKR_EIGHT_JV_TAJ_CONTEXT) ||
            bool(swap) != bool(dkr_eight_word(ram, DKR_EIGHT_JV_SWITCH)) ||
            (swap && (swap_slot(swap) >= n || requested(swap) > 2 || (swap >> 24) > 1 ||
                      ((swap & leased) ? swap_slot(swap) != slot(ram) : swap_slot(swap) != 0))))
            return false;
        if (!id)
            return !dkr_eight_word(ram, DKR_EIGHT_JV_TAJ_LEASE) && !dkr_eight_word(ram, DKR_EIGHT_JV_TAJ_LEASE + 4);
        return !(id & ~0x1ffffU) && slot(ram) < n && (((id >> 8) & 255U) - 1U) < n &&
               (dkr_eight_word(ram, DKR_EIGHT_JV_TAJ_LEASE) || dkr_eight_word(ram, DKR_EIGHT_JV_TAJ_LEASE + 4)) &&
               dkr_eight_word(ram, DKR_EIGHT_JV_SCENE) == unsigned(Scene::Hub);
    }
    static int owner(const std::uint8_t* ram, unsigned n, unsigned mapped) {
        if (!valid_humans(n) || mapped >= n || slot(ram) >= n ||
            dkr_eight_word(ram, DKR_EIGHT_JV_SCENE) != unsigned(Scene::Hub) ||
            (dkr_eight_word(ram, DKR_EIGHT_JV_DEPARTED) & (1U << mapped)))
            return -1;
        const auto id = dkr_eight_word(ram, DKR_EIGHT_JV_TAJ);
        const auto gen = dkr_eight_word(ram, DKR_EIGHT_JV_TAJ_LEASE) |
                         (std::uint64_t(dkr_eight_word(ram, DKR_EIGHT_JV_TAJ_LEASE + 4)) << 32);
        return ((id >> 8) & 255U) == mapped + 1 && gen && gen == DriverHandoff::generation(ram, mapped) ? int(mapped)
                                                                                                        : -1;
    }
    static bool may_replace(const std::uint8_t* ram, unsigned n, unsigned swap, unsigned mapped) {
        const auto s = swap_slot(swap);
        if (!valid_humans(n) || s >= n || requested(swap) > 2 || (swap >> 24) > 1)
            return false;
        if (!(swap & leased))
            return s == 0 && slot(ram) >= n;
        return slot(ram) == s && owner(ram, n, mapped) >= 0;
    }
    static int badge(const std::uint8_t* ram, unsigned n, unsigned mapped) {
        return dkr_eight_word(ram, DKR_EIGHT_JV_TAJ) & visible ? owner(ram, n, mapped) : -1;
    }
    static void observe(std::uint8_t* ram, unsigned n, unsigned s, unsigned p, unsigned mode) {
        if (!occupied(mode)) {
            clear(ram);
            return;
        }
        if (!valid_humans(n) || s >= n || p >= n || (dkr_eight_word(ram, DKR_EIGHT_JV_DEPARTED) & (1U << p)))
            return;
        auto id = dkr_eight_word(ram, DKR_EIGHT_JV_TAJ);
        if (!id) {
            const auto gen = DriverHandoff::generation(ram, p);
            if (!gen)
                return;
            id = (s + 1) | ((p + 1) << 8);
            dkr_eight_set_word(ram, DKR_EIGHT_JV_TAJ_LEASE, std::uint32_t(gen));
            dkr_eight_set_word(ram, DKR_EIGHT_JV_TAJ_LEASE + 4, std::uint32_t(gen >> 32));
        }
        if ((id & 255U) == s + 1 && ((id >> 8) & 255U) == p + 1)
            dkr_eight_set_word(ram, DKR_EIGHT_JV_TAJ, (id & ~visible) | (speaking(mode) ? visible : 0));
    }
    struct Choice {
        unsigned slot = kMaxHumans;
        bool pad = false;
        float best = 300.F * 300.F;
        void consider(unsigned candidate, bool horn, bool on_pad, bool pushing, float squared) {
            // Test in Settings order. Exact ties stay with the first contender.
            if (pad || (!horn && !pushing) || !(squared >= 0.F))
                return;
            const bool summon = horn && on_pad;
            if (summon || squared < best) {
                slot = candidate;
                best = squared;
                pad = summon;
            }
        }
    };
};
} // namespace dkr::runtime::netplay::jointventure
