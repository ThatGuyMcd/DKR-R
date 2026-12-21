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
// that. Full detail and eight racers changed the simulation, so each value then
// became sha256("<that value>|full-detail-v2|eight-racers-v2"). JOINTVENTURE for
// 2 to 8 racers (netplay/jointventure_policy.hpp) changes the Adventure's
// simulation, so each value is now sha256("<that value>|jointventure-eight-v1").
// PENDING: needs the approval of both owners before it is merged.
// docs/contracts/ONLINE_IDENTITY.md records them and where they came from. They change only by a deliberate
// edit here, never because a source file changed, and a change makes this
// build refuse older incompatible peers. cmake/OnlineIdentity.cmake reads them into
// the DKR_OWNED_BUILD_ID_V77/V80 compile definitions.
#define DKR_LEGACY_OWNED_BUILD_ID_V77 "eb5eb19449921ce1eb7d352d3eb8f2d2943fcdaa8e6aedf12e1c06afed1ec38b"
#define DKR_LEGACY_OWNED_BUILD_ID_V80 "877a50ae943d7c53ba995a25fe9cc9737dcf768e0e433cb498195b5ff8e178d2"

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
