#pragma once
#include <bit>
#include <cstdint>
#include <cstdlib>

namespace dkr::online_stability::tap {
// The sender always owns its input. Receivers may speculate only about
// digital throttle, never about analog controls or any confirmed sample.
inline constexpr std::uint16_t throttle = 0x8000;
inline constexpr unsigned history = 32;
inline constexpr unsigned horizon = 2;
inline thread_local unsigned excluded = 8;

class Scope {
    unsigned old_;

  public:
    explicit Scope(unsigned local) : old_(excluded) {
        static const bool enabled = [] {
            const auto* flag = std::getenv("DKR_TAP_PREDICTION");
            return !flag || *flag != '0';
        }();
        excluded = enabled ? local : 8;
    }
    ~Scope() {
        excluded = old_;
    }
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
};

// Bit zero is the most recent actual state. Validate a repeat against
// recent real samples, including the end of the pattern. No guessed
// input feeds the pattern, even during another pass over a rollback.
constexpr bool down(std::uint32_t bits, unsigned ahead) {
    const bool held = (bits & 1u) != 0;
    if (!ahead || ahead > horizon)
        return held;
    const auto edges = bits ^ (bits >> 1);
    if (!(edges & 7u) || std::popcount(edges & 0xffffffu) < 9)
        return held;
    for (unsigned period = 2; period <= 15; ++period) {
        const auto mask = UINT32_MAX >> period;
        const auto errors = (bits ^ (bits >> period)) & mask;
        if (!(errors & 7u) && std::popcount(errors) <= 2 &&
            std::popcount((bits ^ (bits >> ahead)) & mask) >= 5)
            return bool((bits >> (period - ahead)) & 1u);
    }
    // Uneven taps can repeat a short press or release without a fixed
    // period. Each set bit in matches marks an observed outcome the
    // requested distance after the same pair of actual button states.
    // Require at least three examples and a 60% vote to change state.
    const auto latest = held ? bits : ~bits;
    const auto previous = (bits & 2u) ? bits : ~bits;
    const auto matches = (latest >> ahead) & (previous >> (ahead + 1));
    const auto samples = std::popcount(matches);
    const auto changes = std::popcount(matches & ~latest);
    return samples >= 3 && changes * 5 >= samples * 3 ? !held : held;
}
} // namespace dkr::online_stability::tap
