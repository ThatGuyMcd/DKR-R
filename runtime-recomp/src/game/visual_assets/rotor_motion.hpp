#pragma once
#include "../revision_addresses.hpp"
#include "../vehicle_context_policy.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <numbers>

namespace dkr::visual {
// Integrate once per retained task, even if a racer is culled, viewed twice
// or changes its directional sprite, camera or detail level.
struct RotorPose {
    static constexpr float idle = 2.F;
    // Bound the exposure to one half of a 30 Hz tick. Render samples
    // behind the current pose without integrating motion during drawing.
    float trail_step() const {
        return turns_per_second * (2.F * std::numbers::pi_v<float> / 120.F);
    }
    float angle = 0, turns_per_second = idle;

    void advance(float dt, float throttle, float speed) {
        if (!std::isfinite(throttle))
            throttle = 0;
        if (!std::isfinite(speed))
            speed = 0;
        // Leave headroom under the three-bladed aliasing limit at 30 Hz.
        const float target =
            idle + 1.1F * std::clamp(throttle, 0.F, 1.F) + 1.4F * std::clamp(std::abs(speed) / 12.F, 0.F, 1.F);
        const float decay = target > turns_per_second ? 7.F : 3.F;
        const float change = (target - turns_per_second) * -std::expm1(-decay * dt);
        // Exact integral of the eased rate. Releasing the throttle lets
        // the rotor coast without changing the accumulated blade angle.
        constexpr float turn = 2 * std::numbers::pi_v<float>;
        angle = std::fmod(angle + turn * (target * dt - change / decay), turn);
        turns_per_second += change;
    }
};

class RotorMotion {
    struct Entry {
        unsigned object = 0, racer = 0;
        RotorPose pose;
    };
    std::array<Entry, 8> entries{};
    RotorPose unowned;
    unsigned scene = 0;
    double last = -1;

  public:
    void sample(const std::uint8_t* ram, const runtime::revision_addresses::AddressTable& table, unsigned generation,
                double time) {
        using namespace runtime::vehicle_context;
        if (!ram || !std::isfinite(time) || time < 0)
            return;
        if (generation != scene || time < last) {
            *this = {};
            scene = generation;
        }
        if (last == time)
            return;
        const float dt = last < 0 ? 0 : float(std::min(.1, time - last));
        last = time;
        if (read_u8(ram, kRdramBytes, table.IsPaused).value_or(1))
            return;
        unowned.advance(dt, 0, 0);
        auto word = [&](unsigned p) { return read_u32(ram, kRdramBytes, p).value_or(0); };
        auto valid = [](unsigned p, unsigned bytes) {
            return !(p & 3U) && p >= 0x80000000U && p <= 0x80000000U + kRdramBytes - bytes;
        };
        const auto count = word(table.NumberOfRacers), list = word(table.RacersByPort);
        if (!count || count > entries.size() || !valid(list, count * 4))
            return;
        const auto prior = entries;
        entries = {};
        for (unsigned i = 0; i < count; ++i) {
            const auto object = word(list + 4 * i);
            if (!valid(object, kObjectRacerOffset + 4))
                continue;
            const auto racer = word(object + kObjectRacerOffset);
            if (!valid(racer, 0x224))
                continue;
            auto& slot = entries[i];
            slot = {object, racer, unowned};
            for (const auto& old : prior) {
                if (old.object == object && old.racer == racer) {
                    slot.pose = old.pose;
                    slot.pose.advance(dt, std::bit_cast<float>(word(racer + 0xb4)),
                                      std::bit_cast<float>(word(racer + 0x2c)));
                    break;
                }
            }
        }
    }
    const RotorPose& pose(unsigned object) const {
        for (const auto& entry : entries)
            if (object && entry.object == object)
                return entry.pose;
        return unowned;
    }
};
} // namespace dkr::visual
