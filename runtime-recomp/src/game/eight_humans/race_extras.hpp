#pragma once
// What the retail game keeps per player in arrays of four, for racers 5 to 8 of
// an online race: controller rumble and fog. Pure state steps with the retail
// arithmetic; tests/replay_probe/probe_extras.cpp keeps the state in the
// checkpointed eight-racer block and calls them inside the guest tick.
#include <algorithm>
#include <array>
#include <cstdint>
#include <utility>

namespace dkr::runtime::eight_humans {

// RumbleData plus the player's bits of gRumbleIdle (its motor program runs) and
// gRumbleActive (the motor spins now). Retail names those two the wrong way round.
struct Rumble {
    std::int16_t type = -1, strength = 0, timer = -1, lingering = 0, spin = 0;
    bool running = false, spinning = false;
    bool operator==(const Rumble&) const = default;
};
enum class Motor : std::uint8_t { Keep, Start, Stop };

// rumble_set and rumble_set_fade (fade 1 = rumble_set). strength and duration
// are the type's row in the guest rumble table; allowed is gRumbleOn.
constexpr void rumble_request(Rumble& r, std::int16_t type, std::int16_t strength, std::int16_t duration, float fade,
                              bool allowed) {
    if (r.type == type) {
        if (r.spin < 0)
            r.spin = -300;
        r.timer = duration;
        return;
    }
    r.type = type;
    if (strength == 0 || !allowed)
        return;
    const float scale = !(fade > 0.0F) ? 0.0F : fade > 1.0F ? 1.0F : fade;
    const auto power = static_cast<std::int16_t>(static_cast<std::int32_t>(static_cast<float>(strength) * scale));
    r.running = true;
    r.spinning = false;
    r.strength = r.lingering = static_cast<std::int16_t>(static_cast<std::int32_t>((power * power) * 0.1));
    r.timer = duration;
}

// One player's part of rumble_update. kill is gRumbleKillTimer != 0.
constexpr Motor rumble_step(Rumble& r, std::int32_t update_rate, bool kill) {
    if (kill) {
        r.type = r.lingering = r.timer = -1;
        return Motor::Stop;
    }
    if (!r.running)
        return Motor::Keep;
    if (r.timer <= 0) {
        r.running = false;
        r.type = -1;
        r.spin = 0;
        return Motor::Stop;
    }
    r.timer = static_cast<std::int16_t>(r.timer - update_rate);
    r.spin = static_cast<std::int16_t>(r.spin + update_rate);
    if (r.spin < 0)
        return Motor::Keep;
    if (r.spin > 600) { // Ten seconds at most, then a pause.
        r.running = false;
        r.type = -1;
        r.spin = -300;
        return Motor::Stop;
    }
    const auto turn = [&r](bool on) {
        if (r.spinning == on)
            return Motor::Keep;
        r.spinning = on;
        return on ? Motor::Start : Motor::Stop;
    };
    if (r.strength > 490)
        return turn(true);
    if (r.strength <= 3) // Retail: < 3.6
        return turn(false);
    if (r.lingering >= 256) {
        r.lingering = static_cast<std::int16_t>(r.lingering - 256);
        return turn(true);
    }
    r.lingering = static_cast<std::int16_t>(r.lingering + r.strength + 4);
    return turn(false);
}

// FogData: colour r, g, b and the near and far planes, 16.16 fixed point.
struct Fog {
    std::array<std::int32_t, 5> now{}, step{}, target{};
    std::int32_t timer = 0;
    std::uint32_t changer = 0; // The fog zone object last entered.
    bool operator==(const Fog&) const = default;
};

// obj_loop_fogchanger for one player inside the zone. target is r, g, b, near,
// far as the level entry has them.
constexpr void fog_enter(Fog& fog, std::array<std::int32_t, 5> target, std::int32_t timer, std::uint32_t changer) {
    if (target[4] < target[3])
        std::swap(target[3], target[4]);
    target[4] = std::min(target[4], 1023);
    target[3] = std::min(target[3], target[4] - 5);
    fog.target = target;
    for (unsigned i = 0; i < 5; ++i) {
        const auto wanted = target[i] * 65536;
        if (timer)
            fog.step[i] = (wanted - fog.now[i]) / timer;
        else // Retail divides by zero; show the zone's fog at once instead.
            fog.now[i] = wanted, fog.step[i] = 0;
    }
    fog.timer = timer;
    fog.changer = changer;
}

// update_fog for one player.
constexpr void fog_step(Fog& fog, std::int32_t update_rate) {
    if (fog.timer <= 0)
        return;
    const bool arriving = update_rate >= fog.timer;
    for (unsigned i = 0; i < 5; ++i)
        fog.now[i] = arriving ? fog.target[i] * 65536 : fog.now[i] + fog.step[i] * update_rate;
    fog.timer = arriving ? 0 : fog.timer - update_rate;
}

// update_controller_sticks for one axis: a pulse on entering the direction and
// a repeat after 15 frames held. value and delay persist between frames.
constexpr int menu_stick_pulse(std::int8_t& value, std::int8_t& delay, int raw) {
    constexpr int zone = 35, deadzone = 8, range = 70, repeat = 15;
    int now = raw > -deadzone && raw < deadzone ? 0 : raw > 0 ? raw - deadzone : raw + deadzone;
    now = std::clamp(now, -range, range);
    int held = delay, pulse = 0;
    if (now < -zone && value >= -zone)
        pulse = -1, held = 0;
    if (now > zone && value <= zone)
        pulse = 1, held = 0;
    held = now < -zone || now > zone ? held + 1 : 0;
    if (held > repeat)
        now = held = 0;
    value = static_cast<std::int8_t>(now);
    delay = static_cast<std::int8_t>(held);
    return pulse;
}

} // namespace dkr::runtime::eight_humans
