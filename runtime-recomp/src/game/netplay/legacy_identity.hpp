#pragma once
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

// Opt-in only. Ordinary parties still use the existing DPR2 checkpoint
// exchange. A coordinator must negotiate this version before local admission.
namespace dkr::runtime::netplay {
inline constexpr std::uint32_t OfficialRollbackVersion = 4;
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
// Both owners approved the .29 Adventure changes. Append |adventure-party-v29
// to each .28 hexadecimal contract before hashing, as recorded in the contract.
// The final .29 Adventure cache layout adds |taj-model-cache-v1 to that
// digest before hashing again. Never mix with the earlier private candidate.
// The confirmed driver handoff adds |adventure-driver-lease-v1 to the
// cache identity before hashing. Checkpoints include physical seat leases.
// After the visitor and portrait changes, hash each portrait contract with
// |adventure-replacement-clock-v1. CPU replacements now keep the racer clock.
// Hash each replacement-clock contract with |adventure-replacement-splits-v1.
// CPU drivers now advance counted laps after crossing the line.
#define DKR_LEGACY_OWNED_BUILD_ID_V77 "b2c466f3e39d1caa4946e5b93736574db11845737638a3869ca6f51efcc10a9a"
#define DKR_LEGACY_OWNED_BUILD_ID_V80 "e908efa0bbb39d905c39e454e11de3b78c43f07a48616e334a881e0378d779c8"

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
