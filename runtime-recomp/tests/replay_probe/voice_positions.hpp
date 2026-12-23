#pragma once
#include "netplay/session_chat/voice.hpp"
#include "eight_humans_symbols.hpp"
#include <cstring>

namespace dkr::voice {
// Guest memory is read on the owner thread immediately after a completed
// simulation tick. Resimulation replaces the same entry. Only a committed
// sample can reach the voice mixer and nothing is written back to the guest.
template <bool Rev80, class RAM> Picture snapshot(const RAM& ram, Id epoch, unsigned frame, bool racing) {
    Picture out;
    out.epoch = epoch;
    out.frame = frame;
    if (!racing)
        return out;
    const auto valid = [&](std::uint32_t a, unsigned size) {
        return a >= 0x80000000U && !(a & 3U) && size <= ram.size() && a - 0x80000000U <= ram.size() - size;
    };
    const auto word = [&](std::uint32_t a) {
        std::uint32_t v = 0;
        if (valid(a, 4))
            std::memcpy(&v, ram.data() + (a - 0x80000000U), 4);
        return v;
    };
    const auto& symbols = dkr::runtime::eight_humans::symbols::for_revision(Rev80);
    const auto ports = word(symbols.racers_by_port);
    if (!valid(ports, Seats * 4))
        return out;
    for (unsigned i = 0; i < Seats; ++i) {
        const auto kart = word(ports + i * 4);
        if (!valid(kart, 0x68) || (word(kart + 0x48) >> 16) != 1)
            continue;
        const auto driver = word(kart + 0x64);
        if (!valid(driver, 0x1DC) || (word(driver) >> 16) != i || (word(driver + 0x1D8) >> 24) != 0)
            continue;
        auto& p = out.locations[i];
        std::memcpy(&p.x, ram.data() + (kart - 0x80000000U + 12), 4);
        std::memcpy(&p.y, ram.data() + (kart - 0x80000000U + 16), 4);
        std::memcpy(&p.z, ram.data() + (kart - 0x80000000U + 20), 4);
        p.valid = std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
    }
    return out;
}
} // namespace dkr::voice
