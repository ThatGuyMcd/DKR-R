#pragma once
// Offline eight-human race prototype (docs/notes/2026-12-16-online-8-players-study.md,
// "Suggested phases" item 3). Pure decisions only; eight_humans/runtime.cpp applies
// them to guest RAM through the hooks in guest-hooks/hooks.toml.
//
// The retail game spawns 8 racer objects in a 1P race, but only racers with
// playerIndex 0..3 are human. With the developer switch on, a Tracks-mode
// normal race is set up as if 8 players had joined: track_setup_racers gets
// playerCount 7, every racer keeps playerIndex 0..7, players 4..7 read an
// 8-pad table instead of the 4 retail controller slots, and their follow
// cameras live in a native bank that is swapped into camera slot 0 while
// update_player_racer runs for them. The viewport layout, HUD and fog arrays
// stay as the menu chose them (players 4..7 are never drawn).
//
// Offline only, OFF by default. Nothing here is checkpointed: the online
// variant needs the pad table and camera bank in rollback state (phase D).
#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

namespace dkr::runtime::eight_humans {

enum class Mode : std::uint8_t {
    Off,
    // Player 1 keeps the local controller; players 2..8 are scripted.
    Scripted,
    // Every player is scripted (unattended tests).
    All,
};

constexpr std::optional<Mode> parse_mode(std::string_view text) {
    if (text == "off")
        return Mode::Off;
    if (text == "scripted")
        return Mode::Scripted;
    if (text == "all")
        return Mode::All;
    return std::nullopt;
}

constexpr std::string_view mode_name(Mode mode) {
    return mode == Mode::Scripted ? "scripted" : mode == Mode::All ? "all" : "off";
}

inline constexpr unsigned kHumanRacers = 8;
// Retail player slots: controllers, cameras, HUD and fog arrays.
inline constexpr unsigned kRetailPlayers = 4;
// track_setup_racers(vehicle, entrance, playerCount): numPlayers = playerCount + 1.
inline constexpr std::int32_t kSetupPlayerCount = static_cast<std::int32_t>(kHumanRacers) - 1;
inline constexpr unsigned kCharacterCount = 10; // NUM_CHARACTERS

// Guest enum values (decomp src/thread3_main.h, include/enums.h).
inline constexpr std::int32_t kGameModeInGame = 0;
inline constexpr std::int32_t kRaceTypeDefault = 0;

// What track_setup_racers is about to set up, read at its entry.
struct SetupFacts {
    std::int32_t player_count = 0; // the playerCount argument, 0..3
    std::int32_t game_mode = 0;    // gGameMode
    std::int32_t race_type = 0;    // gCurrentLevelHeader2->race_type
    bool tracks_mode = false;      // gIsInTracksMode
    bool time_trial = false;       // gTimeTrialEnabled
    bool online = false;           // any netplay view or session is active
};

enum class Refusal : std::uint8_t {
    None,
    Disabled,
    Online,
    NotInGame,
    NotTracksMode,
    RaceType,
    TimeTrial,
    PlayerCount,
};

constexpr std::string_view refusal_name(Refusal refusal) {
    switch (refusal) {
    case Refusal::None:
        return "none";
    case Refusal::Disabled:
        return "disabled";
    case Refusal::Online:
        return "online";
    case Refusal::NotInGame:
        return "not-in-game";
    case Refusal::NotTracksMode:
        return "not-tracks-mode";
    case Refusal::RaceType:
        return "race-type";
    case Refusal::TimeTrial:
        return "time-trial";
    case Refusal::PlayerCount:
        return "player-count";
    }
    return "unknown";
}

// Normal Tracks races only (Tracks mode also excludes two-player Adventure): no Adventure, menus, demos, time trials,
// battles, challenges, bosses or hubs (challenges force 4 racers, arena spawn layouts with 8 racers are unverified).
constexpr Refusal check_setup(Mode mode, const SetupFacts& facts) {
    if (mode == Mode::Off)
        return Refusal::Disabled;
    if (facts.online)
        return Refusal::Online;
    if (facts.game_mode != kGameModeInGame)
        return Refusal::NotInGame;
    if (!facts.tracks_mode)
        return Refusal::NotTracksMode;
    if (facts.race_type != kRaceTypeDefault)
        return Refusal::RaceType;
    if (facts.time_trial)
        return Refusal::TimeTrial;
    if (facts.player_count < 0 || facts.player_count >= static_cast<std::int32_t>(kRetailPlayers))
        return Refusal::PlayerCount;
    return Refusal::None;
}

// Players whose input comes from the scripted driver.
constexpr bool scripted(Mode mode, unsigned player) {
    if (player >= kHumanRacers)
        return false;
    return mode == Mode::All || (mode == Mode::Scripted && player != 0);
}

// Players whose follow camera lives in the native bank.
constexpr bool banked_camera(unsigned player) {
    return player >= kRetailPlayers && player < kHumanRacers;
}

// get_player_selected_vehicle(index) reads gPlayerSelectVehicle[4]. Players
// the menus never asked (index >= the menu's player count, and 4..7 always)
// drive player 1's vehicle, like retail CPU racers do.
constexpr unsigned selected_vehicle_player(unsigned requested, unsigned menu_players) {
    return requested < menu_players && requested < kRetailPlayers ? requested : 0U;
}

// One scripted pad. pressed/released follow input_update's retail edge rule.
struct Pad {
    std::uint16_t held = 0;
    std::uint16_t previous = 0;
    std::int8_t stick_x = 0;
    std::int8_t stick_y = 0;

    constexpr void advance(std::uint16_t buttons, std::int8_t x, std::int8_t y) {
        previous = held;
        held = buttons;
        stick_x = x;
        stick_y = y;
    }
    constexpr std::uint16_t pressed() const {
        return static_cast<std::uint16_t>((previous ^ held) & held);
    }
    constexpr std::uint16_t released() const {
        return static_cast<std::uint16_t>((previous ^ held) & previous);
    }
};

// Settings.racers[8].character for an eight-human race: the menu's players keep
// their characters; any later racer that repeats an earlier character (or holds
// an invalid one) takes the lowest character nobody uses yet.
constexpr std::array<std::int8_t, kHumanRacers> distinct_characters(std::array<std::int8_t, kHumanRacers> characters,
                                                                    unsigned menu_players) {
    std::array<bool, kCharacterCount> used{};
    for (unsigned i = 0; i < kHumanRacers; ++i) {
        const auto c = characters[i];
        const bool valid = c >= 0 && static_cast<unsigned>(c) < kCharacterCount;
        if (valid && (i < menu_players || !used[static_cast<unsigned>(c)])) {
            used[static_cast<unsigned>(c)] = true;
            continue;
        }
        for (unsigned candidate = 0; candidate < kCharacterCount; ++candidate) {
            if (!used[candidate]) {
                used[candidate] = true;
                characters[i] = static_cast<std::int8_t>(candidate);
                break;
            }
        }
    }
    return characters;
}

} // namespace dkr::runtime::eight_humans
