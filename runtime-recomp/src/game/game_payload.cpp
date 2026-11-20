#include "game_payload.hpp"

#include <atomic>

namespace dkr::runtime {

const GamePayload& payload_v77();
const GamePayload& payload_v80();

#if !defined(DKR_PAYLOAD_V77) || !defined(DKR_PAYLOAD_V80)
namespace {
// A single-revision build links one CPU payload (DKR_PRIMARY_REVISION). The
// other selector answers with a zeroed record so RegisterGame rejects that
// revision's ROM with "no linked CPU payload" instead of failing to link.
const GamePayload kAbsentPayload{};
} // namespace
#endif

#ifndef DKR_PAYLOAD_V77
const GamePayload& payload_v77() {
    return kAbsentPayload;
}
#endif

#ifndef DKR_PAYLOAD_V80
const GamePayload& payload_v80() {
    return kAbsentPayload;
}
#endif

namespace {

std::atomic<const GamePayload*> g_active_payload{nullptr};

} // namespace

const GamePayload* payload_for(rom::Revision revision) {
    switch (revision) {
    case rom::Revision::UsV77:
        return &payload_v77();
    case rom::Revision::UsV80:
        return &payload_v80();
    default:
        return nullptr;
    }
}

bool select_payload(rom::Revision revision) {
    const GamePayload* payload = payload_for(revision);
    g_active_payload.store(payload, std::memory_order_release);
    return payload != nullptr;
}

const GamePayload* active_payload() {
    return g_active_payload.load(std::memory_order_acquire);
}

bool invoke_music_volume_set(std::uint8_t* rdram, recomp_context* context) {
    const GamePayload* payload = active_payload();
    if (payload == nullptr || payload->music_volume_set == nullptr) {
        return false;
    }
    payload->music_volume_set(rdram, context);
    return true;
}

bool invoke_main_game_loop(std::uint8_t* rdram, recomp_context* context) {
    const GamePayload* payload = active_payload();
    if (payload == nullptr || payload->main_game_loop == nullptr) {
        return false;
    }
    payload->main_game_loop(rdram, context);
    return true;
}

} // namespace dkr::runtime
