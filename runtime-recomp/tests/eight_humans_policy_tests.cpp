#include "eight_humans/policy.hpp"

#include <cassert>
#include <cstdio>

using namespace dkr::runtime::eight_humans;

static_assert(parse_mode("off") == Mode::Off);
static_assert(parse_mode("scripted") == Mode::Scripted);
static_assert(parse_mode("all") == Mode::All);
static_assert(!parse_mode("8"));
static_assert(!parse_mode(""));
static_assert(mode_name(Mode::All) == "all");

// The retail setup sees playerCount + 1 players.
static_assert(kSetupPlayerCount + 1 == static_cast<int>(kHumanRacers));

constexpr SetupFacts normal_race(std::int32_t players) {
    SetupFacts facts;
    facts.player_count = players - 1;
    facts.game_mode = kGameModeInGame;
    facts.race_type = kRaceTypeDefault;
    facts.tracks_mode = true;
    return facts;
}

static_assert(check_setup(Mode::Scripted, normal_race(1)) == Refusal::None);
static_assert(check_setup(Mode::All, normal_race(4)) == Refusal::None);
// Off is byte-for-byte retail: nothing is admitted.
static_assert(check_setup(Mode::Off, normal_race(1)) == Refusal::Disabled);

constexpr SetupFacts with_online() {
    auto facts = normal_race(2);
    facts.online = true;
    return facts;
}
static_assert(check_setup(Mode::All, with_online()) == Refusal::Online);

constexpr SetupFacts in_menu() {
    auto facts = normal_race(1);
    facts.game_mode = 1; // GAMEMODE_MENU: title demo races
    return facts;
}
static_assert(check_setup(Mode::All, in_menu()) == Refusal::NotInGame);

constexpr SetupFacts adventure() {
    auto facts = normal_race(1);
    facts.tracks_mode = false;
    return facts;
}
static_assert(check_setup(Mode::All, adventure()) == Refusal::NotTracksMode);

constexpr SetupFacts race_type(std::int32_t type) {
    auto facts = normal_race(1);
    facts.race_type = type;
    return facts;
}
static_assert(check_setup(Mode::All, race_type(1)) == Refusal::RaceType);    // boss
static_assert(check_setup(Mode::All, race_type(0x40)) == Refusal::RaceType); // challenge
static_assert(check_setup(Mode::All, race_type(-1)) == Refusal::RaceType);   // unreadable header

constexpr SetupFacts time_trial() {
    auto facts = normal_race(1);
    facts.time_trial = true;
    return facts;
}
static_assert(check_setup(Mode::All, time_trial()) == Refusal::TimeTrial);
static_assert(check_setup(Mode::All, normal_race(5)) == Refusal::PlayerCount);
static_assert(check_setup(Mode::All, normal_race(0)) == Refusal::PlayerCount);

// Player 1 keeps the local controller unless every player is scripted.
static_assert(!scripted(Mode::Scripted, 0) && scripted(Mode::Scripted, 1) && scripted(Mode::Scripted, 7));
static_assert(scripted(Mode::All, 0) && scripted(Mode::All, 7));
static_assert(!scripted(Mode::All, 8) && !scripted(Mode::Off, 3));

static_assert(!banked_camera(0) && !banked_camera(3) && banked_camera(4) && banked_camera(7) && !banked_camera(8));

static_assert(selected_vehicle_player(0, 1) == 0);
static_assert(selected_vehicle_player(1, 1) == 0);
static_assert(selected_vehicle_player(2, 4) == 2);
static_assert(selected_vehicle_player(5, 4) == 0);
static_assert(selected_vehicle_player(6, 8) == 0); // gPlayerSelectVehicle has 4 entries

constexpr Pad pad_after(std::uint16_t first, std::uint16_t second) {
    Pad pad;
    pad.advance(first, 0, 0);
    pad.advance(second, 0, 0);
    return pad;
}
static_assert(pad_after(0x8000, 0x8000).pressed() == 0);
static_assert(pad_after(0x0000, 0x8000).pressed() == 0x8000);
static_assert(pad_after(0x8000, 0x2000).pressed() == 0x2000);
static_assert(pad_after(0x8000, 0x2000).released() == 0x8000);
static_assert(pad_after(0x8000, 0x2000).held == 0x2000);

int main() {
    // A 1P menu choice: the AI's characters are kept when distinct.
    {
        const std::array<std::int8_t, 8> in{3, 0, 1, 2, 4, 5, 6, 7};
        assert(distinct_characters(in, 1) == in);
    }
    // 4P: racers 4..7 hold stale copies of the menu players' characters.
    {
        const std::array<std::int8_t, 8> in{3, 0, 1, 2, 3, 0, 1, 2};
        const std::array<std::int8_t, 8> want{3, 0, 1, 2, 4, 5, 6, 7};
        assert(distinct_characters(in, 4) == want);
    }
    // Invalid entries are replaced; the menu players are never changed, even
    // when two of them picked the same character.
    {
        const std::array<std::int8_t, 8> in{9, 9, -1, 12, 8, 8, 0, 0};
        const auto out = distinct_characters(in, 2);
        assert(out[0] == 9 && out[1] == 9);
        std::array<int, kCharacterCount> seen{};
        for (unsigned i = 2; i < out.size(); ++i) {
            assert(out[i] >= 0 && out[i] < static_cast<int>(kCharacterCount) && out[i] != 9);
            ++seen[static_cast<unsigned>(out[i])];
        }
        for (int count : seen)
            assert(count <= 1);
    }
    std::puts("eight humans policy: ok");
    return 0;
}
