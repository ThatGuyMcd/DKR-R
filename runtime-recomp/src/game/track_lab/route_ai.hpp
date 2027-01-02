#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

namespace dkr::track_lab {
struct RouteRule {
    int first{}, rejoin{}, preference{}, difficulty{}, vehicles{}, advantage{};
    bool valid() const {
        return first > 0 && first < rejoin && rejoin < 127 && preference >= 0 && preference <= 100 && difficulty >= 0 &&
               difficulty <= 3 && vehicles >= 0 && vehicles <= 7 && advantage >= -20 && advantage <= 20;
    }
    bool choose(int slot, int lap, int vehicle, int skill, int rank, int traffic, int approach) const {
        if (!valid() || unsigned(vehicle) >= 3 || !(vehicles & (1 << vehicle)) || preference == 0)
            return false;
        if (preference == 100)
            return true;
        int bonus = advantage + (std::clamp(rank, 1, 8) - 4) * 2 + std::clamp(traffic, -3, 3) * 6 +
                    std::clamp(approach, -15, 10) - 10 * std::max(0, difficulty - std::clamp(4 - skill, 0, 3));
        // Stratify nearby cars and rotate the distribution every lap. No global RNG consumption.
        int roll = (slot * 37 + lap * 53 + first * 17) % 100;
        return roll < std::clamp(preference + bonus, 1, 99);
    }
};
struct RouteState {
    std::vector<RouteRule> rules;
    struct Pick {
        int lap{-1}, first{-1};
        bool shortcut{};
    };
    std::array<Pick, 8> picks{};
};
} // namespace dkr::track_lab
