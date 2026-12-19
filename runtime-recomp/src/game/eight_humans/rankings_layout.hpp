#pragma once
// The results menu ("RANKINGS") for 5 to 8 online racers: one column for each
// player and one row for each finishing place, on the guest's 320x240 screen.
// Retail's own layout (a title at y 34, 40x40 portraits from y 54, rows of 17
// pixels from y 104, and the menu's options from y 170) has room for four of
// each. Pure decisions only; tests/replay_probe/probe_rankings.cpp draws it.
#include <array>
#include <cstdint>

namespace dkr::runtime::eight_humans {

inline constexpr int kRankingsOptionsTop = 170; // Retail's options box, frame included.
inline constexpr int kRankingsPortrait = 40;    // Width and height of a portrait texture.
inline constexpr int kRankingsTextHeight = 12;  // Glyphs of the small menu font.
inline constexpr int kRankingsLabelWidth = 26;  // "8TH" in that font.

struct RankingsLayout {
    int title = 0;                   // Centre of the title.
    int portrait = 0, portraits = 0; // Size and top of the portraits.
    int first = 0, spacing = 0;      // Centre of player 1's column, and the next one's distance.
    int label = 0;                   // Centre of the place names.
    int row = 0, pitch = 0;          // Centre of 1st place's row, and the next one's distance.
    float digits = 1.0F;             // Scale of the 16x15 menu digits.
};

constexpr RankingsLayout rankings_layout(unsigned players) {
    switch (players) {
    case 5:
        return {34, 40, 54, 69, 52, 35, 101, 15, 0.9F};
    case 6:
        return {30, 40, 48, 63, 44, 29, 96, 13, 0.8F};
    case 7:
        return {26, 34, 41, 60, 38, 28, 83, 13, 0.8F};
    case 8:
        return {24, 30, 39, 55, 34, 25, 77, 12, 0.75F};
    default:
        return {};
    }
}

// Retail fades the digits from white to pink down its four rows; so do these.
constexpr unsigned rankings_green(unsigned row, unsigned places) {
    return places < 2 || row >= places ? 255U : 255U - 192U * row / (places - 1U);
}

// The digits of a count and where each one's centre goes around the column's.
// The columns have room for two.
struct RankingsDigits {
    unsigned count = 0;
    std::array<unsigned, 2> digit{};
    std::array<float, 2> offset{};
};
constexpr RankingsDigits rankings_digits(unsigned value, float scale) {
    const unsigned shown = value > 99U ? 99U : value;
    if (shown < 10U)
        return {1U, {shown, 0U}, {0.0F, 0.0F}};
    return {2U, {shown / 10U, shown % 10U}, {-6.0F * scale, 6.0F * scale}};
}

} // namespace dkr::runtime::eight_humans
