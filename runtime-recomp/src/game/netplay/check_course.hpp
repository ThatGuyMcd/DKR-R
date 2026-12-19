#pragma once
// Self-test only (DKR_OWNED_CHECK_TRACK): choose the world to race by steering
// the real track-select cursor with scripted inputs, then confirm with A.
//
// A fresh session save only unlocks the first track of each of the four worlds,
// each with its default vehicle (a vehicle choice needs a cleared race), so the
// value is a world index 0..3 and nothing else in the stock grid can be
// selected. With Future Fun Land locked the grid has those four rows, and the
// lobby's Track Lab courses start on the row under them: kCheckCourseCustomRow
// is the first one (DKR_OWNED_CHECK_TRACKS_DIR supplies it).
#include "analog_driving/packed_input.hpp"
#include <atomic>
#include <cstdint>
#include <optional>

namespace dkr::runtime::netplay::experimental {

inline constexpr int kCheckCourseWorlds = 4;
inline constexpr int kCheckCourseCustomRow = kCheckCourseWorlds;
inline std::atomic<int> g_check_course_world{-1};

inline void set_check_course_world(int world) {
    g_check_course_world.store(world, std::memory_order_relaxed);
}
// -1 when the switch is off.
inline int check_course_world() {
    return g_check_course_world.load(std::memory_order_relaxed);
}

// Input for the track-select menu `age` frames after it appeared. Only the host
// moves the cursor (the menu takes the combined input), one row down per pulse;
// every peer holds A until the cursor is in place and then presses it every 30
// frames, which also carries the later option screens.
inline std::optional<PackedInput> check_track_select_input(int world, bool host, std::uint32_t age) {
    constexpr std::uint32_t first = 50, step = 20, settle = 40, repeat = 30;
    const std::uint32_t moves = world > 0 ? std::uint32_t(world) : 0U;
    if (host && age >= first && (age - first) % step == 0 && (age - first) / step < moves)
        return PackedInput{0, 0, -75};
    const std::uint32_t confirm = first + step * moves + settle;
    if (age >= confirm && (age - confirm) % repeat == 0)
        return PackedInput{0x8000, 0, 0};
    return std::nullopt;
}

// DKR_OWNED_CHECK_MINIGAME=<0..3>: the stock minigame of that world, in the
// sixth column of Track Select (the host's disposable save has its keys). After
// it the results screen goes back to Track Select for a normal race, so one run
// shows racers 5 to 8 watching and then racing again.
inline constexpr unsigned kCheckMinigameColumn = 5;
inline std::atomic<int> g_check_minigame_world{-1};
inline int check_minigame_world() {
    return g_check_minigame_world.load(std::memory_order_relaxed);
}
// `back`: from the minigame's column to the first race of its row.
inline std::optional<PackedInput> check_minigame_select_input(int world, bool host, std::uint32_t age, bool back) {
    constexpr std::uint32_t first = 50, step = 20, settle = 40, repeat = 30;
    const std::uint32_t down = back || world < 0 ? 0U : std::uint32_t(world), moves = down + kCheckMinigameColumn;
    if (host && age >= first && (age - first) % step == 0 && (age - first) / step < moves)
        return (age - first) / step < down ? PackedInput{0, 0, -75}
                                           : PackedInput{0, static_cast<std::int8_t>(back ? -75 : 75), 0};
    const std::uint32_t confirm = first + step * moves + settle;
    if (age >= confirm && (age - confirm) % repeat == 0)
        return PackedInput{0x8000, 0, 0};
    return std::nullopt;
}

} // namespace dkr::runtime::netplay::experimental
