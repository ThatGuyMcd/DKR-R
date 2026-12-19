#include "eight_humans/number_signs.hpp"
#include "eight_humans/policy.hpp"
#include "eight_humans/race_extras.hpp"
#include "eight_humans/rankings_layout.hpp"
#include "netplay/eight_racer_block.h"

#include <cassert>
#include <cstdio>
#include <set>
#include <vector>

using namespace dkr::runtime::eight_humans;

static_assert(parse_mode("off") == Mode::Off);
static_assert(parse_mode("scripted") == Mode::Scripted);
static_assert(parse_mode("all") == Mode::All);
static_assert(!parse_mode("8"));
static_assert(!parse_mode(""));
static_assert(mode_name(Mode::All) == "all");

// The RANKINGS table of 5 to 8 players fits the 320x240 guest screen: nothing
// overlaps, and it ends above retail's options box. Glyphs of the small font
// cover 8 pixels above to 4 below the y they are drawn at, those of the title 16
// above to 12 below; names are drawn 2 below the row, with a shadow 2 further.
constexpr bool rankings_fit(unsigned players) {
    const auto r = rankings_layout(players);
    const int last_column = r.first + static_cast<int>(players - 1) * r.spacing;
    const int last_row = r.row + static_cast<int>(players - 1) * r.pitch;
    const int left = r.label - kRankingsLabelWidth / 2, right = last_column + r.portrait / 2;
    // Two digits next to each other: 12 pixels apart and 16 wide at full size.
    const float digits = 28.0F * r.digits;
    return left >= 12 && right <= 308 && left - (320 - right) <= 2 && (320 - right) - left <= 2 && r.title - 16 >= 8 &&
           r.title + 12 < r.portraits && r.portraits + r.portrait <= r.row + 2 - 8 &&
           last_row + 2 + 2 + 4 <= kRankingsOptionsTop && r.pitch >= kRankingsTextHeight && r.spacing > r.portrait &&
           static_cast<float>(r.spacing) > digits && 15.0F * r.digits <= static_cast<float>(r.pitch) &&
           static_cast<float>(r.label + kRankingsLabelWidth / 2 + 2) <= static_cast<float>(r.first) - digits / 2.0F;
}
static_assert(rankings_fit(5) && rankings_fit(6) && rankings_fit(7) && rankings_fit(8));
// Every other size keeps the retail screen.
static_assert(rankings_layout(4).title == 0 && rankings_layout(2).title == 0 && rankings_layout(9).title == 0);
static_assert(rankings_green(0, 8) == 255 && rankings_green(7, 8) == 63 && rankings_green(8, 8) == 255);
static_assert(rankings_green(1, 4) == 191 && rankings_green(3, 4) == 63); // Retail's four rows.
static_assert(rankings_digits(0, 1.0F).count == 1 && rankings_digits(9, 1.0F).digit[0] == 9);
static_assert(rankings_digits(10, 0.5F).count == 2 && rankings_digits(10, 0.5F).digit[0] == 1 &&
              rankings_digits(10, 0.5F).digit[1] == 0 && rankings_digits(10, 0.5F).offset[1] == 3.0F);
static_assert(rankings_digits(1000, 1.0F).digit[0] == 9 && rankings_digits(1000, 1.0F).digit[1] == 9);
// Their guest state keeps to its own range of the block.
static_assert(DKR_EIGHT_RESULTS_RACED >= 0x2600U && DKR_EIGHT_RESULTS_STICK + 4 * 2 <= DKR_EIGHT_RESULTS_PLACES &&
              DKR_EIGHT_RESULTS_PLACES + 8 * 8 * 2 <= DKR_EIGHT_GRID_KEPT);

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

// Rumble of racers 5 to 8: the retail motor program, one tick at a time.
static void rumble_checks() {
    Rumble r;
    assert(rumble_step(r, 2, false) == Motor::Keep); // Nothing asked for yet.
    rumble_request(r, 8, 100, 20, 1.0F, true);       // 100 * 100 * 0.1 = 1000: always on.
    assert(r.running && r.strength == 1000 && r.timer == 20);
    assert(rumble_step(r, 2, false) == Motor::Start);
    for (int i = 0; i < 9; ++i)
        assert(rumble_step(r, 2, false) == Motor::Keep);
    assert(rumble_step(r, 2, false) == Motor::Stop && !r.running && r.type == -1 && r.spin == 0);
    assert(rumble_step(r, 2, false) == Motor::Keep);
    // Asking again for the same type only renews its time.
    rumble_request(r, 5, 100, 4, 1.0F, true);
    assert(rumble_step(r, 2, false) == Motor::Start);
    rumble_request(r, 5, 100, 40, 1.0F, true);
    assert(r.timer == 40 && rumble_step(r, 2, false) == Motor::Keep);
    // rumble_kill stops it on every one of its ticks.
    assert(rumble_step(r, 2, true) == Motor::Stop && r.type == -1 && r.timer == -1);
    assert(rumble_step(r, 2, true) == Motor::Stop);
    assert(rumble_step(r, 2, false) == Motor::Stop && !r.running);
    // A medium strength pulses: 30 * 30 * 0.1 = 90, so 94 more per tick until 256.
    Rumble pulse;
    rumble_request(pulse, 1, 30, 100, 1.0F, true);
    assert(pulse.strength == 90 && rumble_step(pulse, 2, false) == Motor::Keep);
    assert(rumble_step(pulse, 2, false) == Motor::Keep && pulse.lingering == 278);
    assert(rumble_step(pulse, 2, false) == Motor::Start && pulse.lingering == 22);
    assert(rumble_step(pulse, 2, false) == Motor::Stop);
    // Weak ones never start the motor; switched-off rumble keeps only the type.
    Rumble weak, off;
    rumble_request(weak, 18, 100, 20, 0.05F, true);
    assert(weak.strength == 2 && rumble_step(weak, 2, false) == Motor::Keep);
    rumble_request(weak, 17, 100, 20, 7.0F, true);
    assert(weak.strength == 1000);
    rumble_request(off, 8, 100, 20, 1.0F, false);
    assert(off.type == 8 && !off.running);
    // After ten seconds it pauses for the next 300 units.
    Rumble lasting;
    rumble_request(lasting, 8, 100, 2000, 1.0F, true);
    assert(rumble_step(lasting, 2, false) == Motor::Start);
    for (int i = 1; i < 300; ++i)
        assert(rumble_step(lasting, 2, false) == Motor::Keep);
    assert(rumble_step(lasting, 2, false) == Motor::Stop && lasting.spin == -300);
}

// Fog zones for racers 5 to 8 (obj_loop_fogchanger, update_fog).
static void fog_checks() {
    Fog fog;
    fog.now = {10 * 65536, 20 * 65536, 30 * 65536, 900 * 65536, 1000 * 65536};
    const auto before = fog;
    fog_step(fog, 2);
    assert(fog == before); // No zone entered.
    // Planes given in the wrong order are swapped; far is at most 1023.
    fog_enter(fog, {110, 20, 10, 1100, 800}, 100, 0x80200000U);
    assert((fog.target == std::array<std::int32_t, 5>{110, 20, 10, 800, 1023}) && fog.changer == 0x80200000U);
    assert(fog.step[0] == 65536 && fog.step[1] == 0 && fog.step[2] == -13107 && fog.step[3] == -65536);
    fog_step(fog, 0); // Paused.
    assert(fog.timer == 100 && fog.now == before.now);
    for (int i = 0; i < 25; ++i)
        fog_step(fog, 2);
    assert(fog.timer == 50 && fog.now[0] == 60 * 65536 && fog.now[3] == 850 * 65536);
    for (int i = 0; i < 25; ++i)
        fog_step(fog, 2);
    assert(fog.timer == 0 && fog.now[2] == 10 * 65536 && fog.now[4] == 1023 * 65536);
    // Near stays at least 5 in front of far, and a zone without a time applies at once.
    fog_enter(fog, {1, 2, 3, 1000, 1001}, 0, 0x80200100U);
    assert(fog.target[3] == 996 && fog.now[3] == 996 * 65536 && fog.timer == 0);
}

static void stick_checks() {
    std::int8_t value = 0, delay = 0;
    assert(menu_stick_pulse(value, delay, 80) == 1);
    for (int i = 0; i < 14; ++i)
        assert(menu_stick_pulse(value, delay, 80) == 0);
    assert(menu_stick_pulse(value, delay, 80) == 0 && value == 0); // 16th frame held: re-arm,
    assert(menu_stick_pulse(value, delay, 80) == 1);               // then repeat.
    assert(menu_stick_pulse(value, delay, -80) == -1 && menu_stick_pulse(value, delay, 20) == 0);
}

// A sign 5 to 8 fits a model whose own sign has another size. Expected words:
// gDPLoadTextureBlock(RGBA, 16 bit, 32, 32, 0, CLAMP, CLAMP, 0, 0, shifts, shiftt).
static_assert(sign_scale(7) == -1 && sign_scale(8) == 0 && sign_scale(16) == 1 && sign_scale(31) == 1);
static_assert(sign_scale(32) == 2 && sign_scale(48) == 2 && sign_scale(64) == 3 && sign_scale(255) == 3);
constexpr std::array<std::uint32_t, 14> retail_loader{0xFD100000, 0x00F50400, 0xF5100000, 0x07080200, 0xE6000000,
                                                      0,          0xF3000000, 0x073FF100, 0xE7000000, 0,
                                                      0xF5101000, 0x00080200, 0xF2000000, 0x0007C07C};
static_assert(sign_loader(0x00F50400, 2, 2) == retail_loader);
// 64 wide and 16 high: coordinates halve across and double down.
static_assert(sign_loader(0x00F50400, 3, 1)[11] == (0x00080200U | 15U << 10 | 1U));

// What the sign's texture unit shows at a model's own texel (x, y).
unsigned shown(unsigned sign, unsigned x, unsigned y, unsigned width, unsigned height) {
    const auto loader = sign_loader(0, sign_scale(width), sign_scale(height));
    const auto scaled = [](unsigned at, unsigned shift) {
        const unsigned texel = shift < 11 ? at >> shift : at << (16 - shift);
        return texel < kSignSide ? texel : kSignSide - 1; // Clamped.
    };
    return sign_texel(sign, scaled(x, loader[11] & 15), scaled(y, loader[11] >> 10 & 15));
}
void signs_fit_every_size() {
    for (unsigned sign = 0; sign < kNumberSigns.size(); ++sign)
        for (const unsigned width : {16U, 32U, 48U, 64U, 128U})
            for (const unsigned height : {16U, 32U, 48U, 64U, 128U}) {
                // Every column and row of the number (two texels per step on a
                // small sign) is there, and the edge is the plain background.
                const auto edge = shown(sign, 0, 0, width, height);
                std::set<unsigned> colours;
                for (unsigned y = 0; y < height; ++y)
                    for (unsigned x = 0; x < width; ++x) {
                        colours.insert(shown(sign, x, y, width, height));
                        if (x == width - 1 || y == height - 1)
                            assert(shown(sign, x, y, width, height) == edge);
                    }
                assert(colours.size() > 8);
            }
    // On the retail size every texel is the drawn one.
    for (unsigned y = 0; y < 32; ++y)
        for (unsigned x = 0; x < 32; ++x)
            assert(shown(2, x, y, 32, 32) == sign_texel(2, x, y));
}

// The rows behind the signs: browsing many modded characters never leaves a
// shown player without one.
void sign_rows_keep_the_newest() {
    std::vector<std::uint8_t> ram(0x1000000);
    const auto player_of = [&](std::uint32_t model) {
        for (unsigned row = 0; row < DKR_EIGHT_SIGN_ROWS; ++row)
            if (dkr_eight_word(ram.data(), DKR_EIGHT_SIGNS + row * 8) == model)
                return int(dkr_eight_word(ram.data(), DKR_EIGHT_SIGNS + row * 8 + 4));
        return -1;
    };
    // Outside an eight-racer character select nothing is written.
    const auto untouched = ram;
    assert(dkr_eight_sign_record(ram.data(), 0x80300000, 3) == 3 && ram == untouched);
    dkr_eight_set_word(ram.data(), 0, DKR_EIGHT_MAGIC);
    dkr_eight_set_word(ram.data(), DKR_EIGHT_HUMANS, 8);
    dkr_eight_set_word(ram.data(), DKR_EIGHT_SELECT, 1);
    const auto after = dkr_eight_word(ram.data(), DKR_EIGHT_SIGNS + DKR_EIGHT_SIGN_ROWS * 8);
    for (unsigned step = 0; step < 100; ++step) {
        // Seven retail models hold players 1 to 7 while player 8 browses.
        for (unsigned p = 0; p < 7; ++p)
            assert(dkr_eight_sign_record(ram.data(), 0x80200000 + p * 0x1000, p) == (p & 3));
        assert(dkr_eight_sign_record(ram.data(), 0x80300000 + step * 0x1000, 7) == 3);
        for (unsigned p = 0; p < 7; ++p)
            assert(player_of(0x80200000 + p * 0x1000) == int(p));
        assert(player_of(0x80300000 + step * 0x1000) == 7);
    }
    // A model has one row, and the next player on it takes that row over.
    dkr_eight_sign_record(ram.data(), 0x80200000, 5);
    assert(player_of(0x80200000) == 5);
    std::set<std::uint32_t> keys;
    for (unsigned row = 0; row < DKR_EIGHT_SIGN_ROWS; ++row)
        keys.insert(dkr_eight_word(ram.data(), DKR_EIGHT_SIGNS + row * 8));
    assert(keys.size() == DKR_EIGHT_SIGN_ROWS);
    assert(dkr_eight_word(ram.data(), DKR_EIGHT_SIGNS + DKR_EIGHT_SIGN_ROWS * 8) == after);
}

int main() {
    signs_fit_every_size();
    sign_rows_keep_the_newest();
    rumble_checks();
    fog_checks();
    stick_checks();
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
