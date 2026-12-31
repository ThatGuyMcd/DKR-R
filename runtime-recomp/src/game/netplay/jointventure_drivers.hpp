#pragma once

#include "jointventure_model_cache.h"
#include "jointventure_policy.hpp"

namespace dkr::runtime::netplay::jointventure {

// The host has already proved membership, the cutover cursor and the digest.
// Store the resulting generations with the simulation, so replaying a tick
// cannot return a car twice or attach it to the next occupant of a slot.
struct DriverHandoff {
    using Leases = std::array<std::uint64_t, kMaxHumans>;
    struct Driver {
        std::uint32_t object = 0, data = 0, slot = 0; // slot is one-based, zero means no substitution
        bool matches(std::uint32_t obj, std::uint32_t racer) const {
            return slot && object == obj && data == racer;
        }
    };
    static constexpr unsigned stride = 12;
    static_assert(DKR_EIGHT_JV_LEASES >= DKR_JV_MODEL_SLOT + 4);
    static_assert(DKR_EIGHT_JV_LEASES + 8 * kMaxHumans <= DKR_EIGHT_JV_DRIVERS);
    static_assert(DKR_EIGHT_JV_DRIVERS + stride * kMaxHumans <= DKR_JV_MODEL_PAIRS);

    static std::uint64_t generation(const std::uint8_t* ram, unsigned port) {
        const auto at = DKR_EIGHT_JV_LEASES + 8 * port;
        return dkr_eight_word(ram, at) | (std::uint64_t(dkr_eight_word(ram, at + 4)) << 32);
    }
    static Driver driver(const std::uint8_t* ram, unsigned port) {
        const auto at = DKR_EIGHT_JV_DRIVERS + stride * port;
        return {dkr_eight_word(ram, at), dkr_eight_word(ram, at + 4), dkr_eight_word(ram, at + 8)};
    }
    static void remember(std::uint8_t* ram, unsigned port, Driver d) {
        const auto at = DKR_EIGHT_JV_DRIVERS + stride * port;
        dkr_eight_set_word(ram, at, d.object);
        dkr_eight_set_word(ram, at + 4, d.data);
        dkr_eight_set_word(ram, at + 8, d.slot);
    }
    static void begin_scene(std::uint8_t* ram) {
        for (unsigned p = 0; p < kMaxHumans; ++p)
            remember(ram, p, {});
    }
    static void reset(std::uint8_t* ram) {
        begin_scene(ram);
        for (unsigned i = 0; i < 2 * kMaxHumans; ++i)
            dkr_eight_set_word(ram, DKR_EIGHT_JV_LEASES + 4 * i, 0);
        dkr_eight_set_word(ram, DKR_EIGHT_JV_DEPARTED, 0);
    }
    static bool valid(const std::uint8_t* ram, unsigned n, const Ports& ports) {
        if (!valid_ports(ports, n))
            return false;
        const auto mask = dkr_eight_word(ram, DKR_EIGHT_JV_DEPARTED);
        if (mask >= (1U << n) - 1U)
            return false;
        const bool initialized = generation(ram, 0) != 0;
        for (unsigned p = 0; p < kMaxHumans; ++p) {
            if (bool(generation(ram, p)) != (p < n && initialized))
                return false;
            const auto d = driver(ram, p);
            if (!d.slot && !d.object && !d.data)
                continue;
            if (!(mask & (1U << p)) || !d.slot || d.slot > n || unsigned(ports[d.slot - 1]) != p ||
                !retail_pointer(d.object, 0x80) || !retail_pointer(d.data, 0x210))
                return false;
            for (unsigned q = 0; q < p; ++q) {
                const auto other = driver(ram, q);
                if (d.object == other.object || d.data == other.data)
                    return false;
            }
        }
        return !mask || initialized;
    }
    static bool retail_pointer(std::uint32_t address, unsigned span) {
        return !(address & 3U) && address >= ModelCache::base && address - ModelCache::base < 0x800000U - span;
    }
    // Validate the entire change before updating any seat. A missing scope is
    // not an instruction to clear all retired seats. One confirmed lease can
    // return while another seat remains retired or drops on that same tick.
    static bool accepts(const std::uint8_t* ram, unsigned n, unsigned mask, const Leases& incoming) {
        if (!valid_humans(n) || mask >= (1U << n) - 1U)
            return false;
        const auto old = dkr_eight_word(ram, DKR_EIGHT_JV_DEPARTED);
        const auto returning = old & ~mask;
        if (returning & (returning - 1U))
            return false;
        for (unsigned p = 0; p < n; ++p) {
            const auto previous = generation(ram, p);
            if (!incoming[p])
                return false;
            if (returning & (1U << p)) {
                if (!previous || incoming[p] != previous + 1U)
                    return false;
            } else if (previous && incoming[p] != previous)
                return false;
        }
        return true;
    }
    static void commit(std::uint8_t* ram, unsigned n, unsigned mask, const Leases& incoming) {
        for (unsigned p = 0; p < n; ++p) {
            if (generation(ram, p) == incoming[p])
                continue;
            const auto at = DKR_EIGHT_JV_LEASES + 8 * p;
            dkr_eight_set_word(ram, at, std::uint32_t(incoming[p]));
            dkr_eight_set_word(ram, at + 4, std::uint32_t(incoming[p] >> 32));
        }
        dkr_eight_set_word(ram, DKR_EIGHT_JV_DEPARTED, mask);
    }

    // Read only objects present in the current racer's list. Never dereference
    // a remembered pointer from a previous race or a restored checkpoint.
    struct Racer {
        std::uint32_t object = 0, data = 0;
        int player = -1;
        bool finished = false;
    };
    using Field = std::array<Racer, kRaceRacers>;
    static int replacement(const std::uint8_t* ram, const Racer& r) {
        const auto mask = dkr_eight_word(ram, DKR_EIGHT_JV_DEPARTED);
        if (r.player != -1 || !mask)
            return -1;
        for (unsigned p = 0; p < kMaxHumans; ++p)
            if ((mask & (1U << p)) && driver(ram, p).matches(r.object, r.data))
                return int(p);
        return -1;
    }
    static bool waiting(const std::uint8_t* ram, const Field& field) {
        bool replacement_present = false, human_pending = false;
        for (const auto& r : field)
            if (r.object) {
                if (replacement(ram, r) >= 0) {
                    if (!r.finished)
                        return true;
                    replacement_present = true;
                } else if (r.player >= 0 && !r.finished)
                    human_pending = true;
            }
        return replacement_present && human_pending;
    }
    // The physical port can move to a different Settings slot at a scene
    // boundary. Rebuild bindings there, never from the race position table.
    static bool transfer(std::uint8_t* ram, unsigned n, const Ports& ports, Field& field, unsigned mask) {
        if (!valid(ram, n, ports) || mask >= (1U << n) - 1U)
            return false;
        const auto returning = dkr_eight_word(ram, DKR_EIGHT_JV_DEPARTED) & ~mask;
        for (unsigned p = 0; p < n; ++p) {
            if (!(returning & (1U << p)))
                continue;
            const auto binding = driver(ram, p);
            if (!binding.slot)
                continue; // A hub or a non-participating challenge player.
            Racer* target = nullptr;
            for (auto& r : field) {
                if (r.player == int(binding.slot - 1))
                    return false;
                if (binding.matches(r.object, r.data)) {
                    if (r.player != -1 || target)
                        return false;
                    target = &r;
                }
            }
            if (!target)
                return false;
            // A result already earned by a CPU stays a CPU result. The seat
            // controls the next grid rather than resurrecting a finished car.
            if (!target->finished)
                target->player = int(binding.slot - 1);
            remember(ram, p, {});
        }
        for (auto& r : field) {
            if (r.player < 0 || unsigned(r.player) >= n || r.finished)
                continue;
            const auto p = unsigned(ports[r.player]);
            if (!(mask & (1U << p)))
                continue;
            remember(ram, p, {r.object, r.data, unsigned(r.player) + 1U});
            r.player = -1;
        }
        return true;
    }
};
} // namespace dkr::runtime::netplay::jointventure
