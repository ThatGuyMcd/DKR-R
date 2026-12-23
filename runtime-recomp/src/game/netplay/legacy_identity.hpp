#pragma once
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

// Opt-in only. Ordinary parties still use the existing DPR2 checkpoint
// exchange. A coordinator must negotiate this version before local admission.
namespace dkr::runtime::netplay {
inline constexpr std::uint32_t OfficialRollbackVersion = 1;
}
// Online identity: the owned rollback contracts peers compare before they
// admit each other. v1.0.15 shipped e5c8df41... (v77) and a9a0d18f... (v80);
// the 127-checkpoint pool moved guest allocations, so each value became
// sha256("<v1.0.15 value>|checkpoints-127-v1"), and v1.0.16 to v1.0.19 shipped
// that. Full detail and eight racers changed the simulation, so each value is now
// sha256("<that value>|full-detail-v2|eight-racers-v2").
// The eight-racers-finish-all-v1 contract waits for all eight human finishes.
// A peer with the previous rule would end the race at seven.
// Both revisions now append |eight-racers-winner-track-v1 before hashing
// the previous hex contract. The last winner owns only the track cursor.
// Eight human drivers finish regular Adventure races before the award and hub return.
// JOINTVENTURE for 2 to 8 racers (netplay/jointventure_policy.hpp) changes the
// Adventure's simulation, so each value is now
// sha256("<winner-track value>|jointventure-eight-finish-all-v2").
// docs/contracts/ONLINE_IDENTITY.md records them and where they came from. They change only by a deliberate
// edit here, never because a source file changed, and a change makes this
// build refuse older incompatible peers. cmake/OnlineIdentity.cmake reads them into
// the DKR_OWNED_BUILD_ID_V77/V80 compile definitions.
#define DKR_LEGACY_OWNED_BUILD_ID_V77 "826e882f2f2f7551673016269dc2e5a290e37db1845522c81564be4f23f41849"
#define DKR_LEGACY_OWNED_BUILD_ID_V80 "2a501f3d67aa0460c131c5b102f678d96cd8489d6f055c80b379b70aa939ef50"

// The owned engine identity (experimental_runtime.cpp runtime_engine_identity,
// the manifest's owned_engine_hash) is sha256 of the owned adapter identity
// followed by these four digests, in this order, as v1.0.15 shipped them.
#define DKR_LEGACY_ENGINE_SALT_1 "5b174d993b686bc965a25b30d2469716c129e701b0f46d5aadd1d771cb7e3056"
#define DKR_LEGACY_ENGINE_SALT_2 "213eec0456be89e847a29a8952914eb374976aacf95f18c90ab37479dd9245b3"
#define DKR_LEGACY_ENGINE_SALT_3 "e1f2ebf647cdbe03052096f099ed26c2f35a4656c3c749031c81390781a4fedc"
#define DKR_LEGACY_ENGINE_SALT_4 "731559cac6456c0b54894752e473a258bd0883d947b86003067c86be508ff055"

namespace dkr::runtime::netplay {
// Shared build metadata. Computing it must not require linking guest code.
template <typename Digest> std::string owned_engine_identity(std::string_view adapter, Digest digest) {
    if (adapter.empty())
        return {};
    std::string base(adapter);
    base += DKR_LEGACY_ENGINE_SALT_1;
    base += DKR_LEGACY_ENGINE_SALT_2;
    base += DKR_LEGACY_ENGINE_SALT_3;
    base += DKR_LEGACY_ENGINE_SALT_4;
    const auto bytes = digest(std::span(reinterpret_cast<const std::uint8_t*>(base.data()), base.size()));
    std::string hex;
    constexpr char digits[] = "0123456789abcdef";
    for (auto c : bytes) {
        hex += digits[c >> 4];
        hex += digits[c & 15];
    }
    return hex;
}
} // namespace dkr::runtime::netplay
