#pragma once
#include "legacy_character_label_layout.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <numbers>

namespace dkr::mods {
// These are effective world viewport dimensions. Leave them zero if the
// renderer cannot attest an expanded viewport for this frame.
struct CharacterStageWideTrialInput {
    bool enabled = false;
    bool offline = false;
    bool reviewed_three_racer_roster = false;
    std::uint32_t expanded_width = 0, expanded_height = 0;
};

struct CharacterStageWideTrial {
    std::array<int, 4> custom_x_delta;
    CharacterLabelMatrix view;
    CharacterLabelMatrix projection;
    std::array<CharacterLabelWorld, 3> label_anchors{};
};

struct CharacterStageBounds {
    float bottom = 0, top = 0, radius = 0;
};
// The two left actors overlap in depth. The reviewed arrangement puts
// the taller model on the lawn (slot 0), the shorter on the shelf (slot 2).
// Classify admitted bind poses at their actual stage scales, never by name.
inline bool mixed_stage_bounds(const std::array<CharacterStageBounds, 3>& actors) {
    for (const auto& a : actors)
        if (!(a.top > a.bottom && a.radius > 0 && std::isfinite(a.radius) && std::isfinite(a.top - a.bottom)))
            return false;
    return actors[0].top - actors[0].bottom > actors[2].top - actors[2].bottom;
}

// A reference for the reviewed 16:9 layout. Consume both matrices and the
// visual offsets together. The logical slot table stays with the menu adapter.
inline std::optional<CharacterStageWideTrial>
make_character_stage_wide_trial(const CharacterStageWideTrialInput& input, const CharacterLabelMatrix& native_view,
                                const CharacterLabelMatrix& native_projection) {
    if (!input.enabled || !input.offline || !input.reviewed_three_racer_roster || !input.expanded_height ||
        9ULL * input.expanded_width != 16ULL * input.expanded_height)
        return std::nullopt;

    const auto finite = [](float value) { return std::isfinite(value); };
    if (!std::ranges::all_of(native_view, finite) || !std::ranges::all_of(native_projection, finite))
        return std::nullopt;
    // Restrict this calibration to the native, unrolled affine stage camera
    // and a centered perspective matrix. A previously shifted matrix fails.
    if (native_view[3] != 0 || native_view[7] != 0 || native_view[11] != 0 || native_view[15] != 1 ||
        std::fabs(native_view[4]) > 0.001f || native_view[5] <= 0 || native_projection[0] <= 0 ||
        native_projection[5] <= 0 || native_projection[8] != 0 || native_projection[9] != 0 ||
        native_projection[12] != 0 || native_projection[13] != 0 || native_projection[11] != -1 ||
        native_projection[15] != 0)
        return std::nullopt;

    CharacterStageWideTrial trial{{-18, 4, -1, 0}, native_view, native_projection};
    constexpr float degrees = std::numbers::pi_v<float> / 180.0f;
    const float cy = std::cos(-8.0f * degrees), sy = std::sin(-8.0f * degrees);
    // Guest camera coordinates look down -Z. The fitted projector's -4°
    // pitch is +4° in the guest view convention.
    const float cp = std::cos(4.0f * degrees), sp = std::sin(4.0f * degrees);
    // Row-vector view. Prepend world yaw, then append camera-space pitch.
    for (unsigned column = 0; column < 3; ++column) {
        trial.view[column] = cy * native_view[column] - sy * native_view[8 + column];
        trial.view[8 + column] = sy * native_view[column] + cy * native_view[8 + column];
    }
    for (unsigned row = 0; row < 3; ++row) {
        const auto offset = 4 * row;
        const float y = trial.view[offset + 1], z = trial.view[offset + 2];
        trial.view[offset + 1] = cp * y - sp * z;
        trial.view[offset + 2] = sp * y + cp * z;
    }
    // Keep the stage reference point at the same position relative to the
    // camera. An orbit neither dollies nor changes the model's scale.
    constexpr CharacterLabelWorld pivot{4.0f, 2.0f, 17.5f};
    for (unsigned column = 0; column < 3; ++column)
        for (unsigned row = 0; row < 3; ++row)
            trial.view[12 + column] += pivot[row] * (native_view[4 * row + column] - trial.view[4 * row + column]);

    // Move the world +12 pixels on the 320x240 guest canvas. Alter clip X
    // by k*W so depth, vertical framing and focal scale are unchanged.
    constexpr float shift = 12.0f / 160.0f;
    for (unsigned row = 0; row < 4; ++row)
        trial.projection[4 * row] += shift * trial.projection[4 * row + 3];
    if (!std::ranges::all_of(trial.view, finite) || !std::ranges::all_of(trial.projection, finite))
        return std::nullopt;
    return trial;
}
} // namespace dkr::mods
