#include "../src/game/mods/legacy_character_stage_wide_trial.hpp"
#include <cstdlib>
#include <iostream>
#include <limits>
#include <string_view>

namespace {
using namespace dkr::mods;
constexpr CharacterLabelWorld pivot{4.0f, 2.0f, 17.5f};
constexpr CharacterLabelWorld pivot_in_camera{-4.0f, 3.0f, -226.0f};
constexpr CharacterLabelMatrix projection{1.45f, 0, 0, 0, 0, 1.9333f, 0, 0, 0, 0, -1.01f, -1, 0, 0, -20.0f, 0};

void check(bool pass, std::string_view description) {
    if (!pass) {
        std::cerr << description << '\n';
        std::exit(EXIT_FAILURE);
    }
}

CharacterLabelMatrix reference_view(float yaw, float pitch) {
    constexpr float degrees = std::numbers::pi_v<float> / 180.0f;
    const float cy = std::cos(yaw * degrees), sy = std::sin(yaw * degrees);
    const float cp = std::cos(pitch * degrees), sp = std::sin(pitch * degrees);
    // Direct zero-roll form from mtxf_from_inverse_transform in the pinned
    // decomp. Set the pivot's camera space coordinates independently.
    CharacterLabelMatrix result{cy, sy * sp, -sy * cp, 0, 0, cp, sp, 0, sy, -cy * sp, cy * cp, 0, 0, 0, 0, 1};
    for (unsigned column = 0; column < 3; ++column) {
        result[12 + column] = pivot_in_camera[column];
        for (unsigned row = 0; row < 3; ++row)
            result[12 + column] -= pivot[row] * result[4 * row + column];
    }
    return result;
}

bool close(float a, float b, float tolerance = 0.001f) {
    return std::fabs(a - b) < tolerance;
}
} // namespace

int main() {
    const auto original = reference_view(7.0f, -10.0f);
    const auto absolute_orbit = reference_view(-1.0f, -6.0f);
    const CharacterStageWideTrialInput input{true, true, true, 1280, 720};
    const auto frame = make_character_stage_wide_trial(input, original, projection);
    check(frame.has_value(), "Review viewport did not activate.");
    check(frame->custom_x_delta == std::array<int, 4>{-18, 4, -1, 0}, "Visual slot offsets changed.");
    for (unsigned i = 0; i < original.size(); ++i)
        check(close(frame->view[i], absolute_orbit[i]), "Orbit disagrees with independent guest basis.");

    constexpr std::array<CharacterLabelWorld, 4> points{pivot, {{-70, -34, 35}}, {{69, -34, 35}}, {{-58, -10, 0}}};
    auto fixed = frame->projection;
    for (float& value : fixed)
        value = std::trunc(value * 65536.0f) / 65536.0f;
    for (const auto& point : points) {
        const auto base = project_character_label(point, absolute_orbit, projection);
        const auto label = project_character_label(point, frame->view, frame->projection);
        const auto native_label = project_character_label(point, frame->view, fixed);
        check(base && label && native_label, "A valid anchor was rejected by the exact label projector.");
        check(close(label->x - base->x, 12.0f) && close(label->y, base->y),
              "Shift alters Y or disagrees with the label.");
        check(close(native_label->x, label->x, 0.01f) && close(native_label->y, label->y, 0.01f),
              "Guest 16.16 projection disagrees with the label.");
        constexpr float wide_guest_width = 240.0f * 16.0f / 9.0f;
        check(close(2.0f * (label->x - base->x) / wide_guest_width, 0.05625f), "16:9 NDC shift is incorrect.");
    }
    const auto before = project_character_label(pivot, original, projection);
    const auto after = project_character_label(pivot, frame->view, frame->projection);
    check(before && after && close(before->x + 12.0f, after->x) && close(before->y, after->y),
          "Orbit changed the pivot in camera space.");
    const auto double_shift = make_character_stage_wide_trial(input, frame->view, frame->projection);
    check(!double_shift, "A previously shifted projection was admitted.");

    constexpr std::array<CharacterStageWideTrialInput, 7> bypasses{{
        {false, true, true, 1280, 720},
        {true, false, true, 1280, 720},
        {true, true, false, 1280, 720},
        {true, true, true, 1600, 1200},
        {true, true, true, 1280, 800},
        {true, true, true, 2560, 1080},
        {true, true, true, 0, 0},
    }};
    for (const auto& bypass : bypasses)
        check(!make_character_stage_wide_trial(bypass, original, projection),
              "A stock, online or unreviewed path changed.");
    auto invalid = original;
    invalid[1] = std::numeric_limits<float>::quiet_NaN();
    check(!make_character_stage_wide_trial(input, invalid, projection), "A non-finite view was admitted.");
    invalid = original;
    invalid[4] = 0.10f;
    check(!make_character_stage_wide_trial(input, invalid, projection), "A rolled camera was admitted.");

    const auto next = make_character_stage_wide_trial(input, original, projection);
    check(next && next->view == frame->view && next->projection == frame->projection,
          "Layout drifted between identical frames.");
    check(original == reference_view(7.0f, -10.0f), "Source camera changed.");
    std::cout << "PASS: calibrated orbit, shared native label projection and 16.16 agreement at four anchors; "
                 "7 bypasses, 3 invalid transform cases and stable frame replay.\n";
}
