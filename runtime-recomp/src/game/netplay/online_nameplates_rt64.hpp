#pragma once
#include "../online_view_policy.hpp"
#include "common/rt64_hlslpp.h"
#include <memory>
namespace RT64 {
struct State;
struct RSP;
} // namespace RT64
namespace dkr::runtime::time_trial {
struct GhostNameplate;
}
namespace dkr::runtime::online_view {
inline constexpr std::uint32_t kLabelTextureBegin = 0x00D00000U, kLabelTextureEnd = 0x00E00000U;
class Nameplates final {
  public:
    using IdentitySelector = void (*)(RT64::RSP&, std::uint32_t);
    Nameplates();
    ~Nameplates();
    void prepare(const Session&, const Plan&, std::span<std::uint8_t>, std::uint32_t scene) noexcept;
    // A local presentation pass frame: up to seven other racers, one view.
    void prepare_own_view(const Session&, const Plan&, std::span<const dkr_owned_draw_event>, std::span<std::uint8_t>,
                          std::uint32_t scene) noexcept;
    void prepare_ghost(std::string_view, bool outline, std::span<std::uint8_t>, std::uint32_t scene) noexcept;
    void begin_view(unsigned view);
    void draw(RT64::State&, const dkr_owned_draw_event&, const hlslpp::float4x4& camera, IdentitySelector);
    void draw_ghost(RT64::State&, const time_trial::GhostNameplate&, const hlslpp::float4x4& camera, IdentitySelector);

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace dkr::runtime::online_view
