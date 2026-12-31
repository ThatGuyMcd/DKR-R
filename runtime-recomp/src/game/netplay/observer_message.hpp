#pragma once

#include <cstdint>
#include <span>

namespace dkr::runtime::spectators {
// Transport routing only. PartyRuntime still checks the sender, match, seat
// lease, epoch, offer generation and choice against the admitted viewer.
constexpr bool observer_runtime_message(std::span<const std::uint8_t> bytes) {
    constexpr auto header = 21u;
    if (bytes.size() < header || bytes.size() > 128)
        return false;
    switch (bytes[4]) {
    case 1:  // Hello
    case 4:  // Ready
    case 13: // Swap
    case 15: // Need
    case 16: // OfferAck
    case 17: // FrameAck
        return true;
    case 32: // ReturnChoice: physical port, lease, epoch, generation, choice.
        return bytes.size() == header + 1 + 3 * 8 + 1 && bytes[0] == 'D' && bytes[1] == 'P' && bytes[2] == 'R' &&
               bytes[3] == 2 && bytes[header] < 8 && (bytes.back() == 1 || bytes.back() == 2);
    default:
        return false;
    }
}
} // namespace dkr::runtime::spectators
