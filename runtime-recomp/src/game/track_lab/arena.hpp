#pragma once

#include "project.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace dkr::track_lab {
// LevelHeader::race_type is sparse. Preserve these IDs in both directions.
inline constexpr std::pair<int, const char*> mode_ids[] = {{0, "race"},    {5, "hub"},      {8, "boss"},
                                                           {64, "battle"}, {65, "bananas"}, {66, "eggs"}};

// A bot must reach the approach within 200 units and the drop within 100.
inline int egg_target_lift(int vehicles, int kind) {
    return vehicles == 4 ? (kind ? 380 : 88) : (kind ? 60 : 10);
}

inline std::vector<Object> arena_route(const Project& project) {
    std::vector<Object> nodes;
    for (const auto& o : project.objects)
        if (o.type == "node")
            nodes.push_back(o);
    if (nodes.empty())
        for (auto p : project.samples) {
            p.pos.y += 12;
            nodes.push_back({"node", p.pos});
        }
    return nodes;
}

// The game tests the treasure's 3D distance on the rounded object grid.
// Each node has a single destination class. Two chests cannot share a node.
inline std::string deposit_nodes(const Project& p, std::array<int, 4>& indices) {
    indices.fill(-1);
    if (p.mode != "bananas")
        return {};
    const auto nodes = arena_route(p);
    bool bananas = false;
    for (const auto& o : p.objects) {
        bananas |= o.type == "banana";
        if (o.type != "deposit")
            continue;
        if (o.value < 0 || o.value > 3 || indices[o.value] >= 0)
            return "Give each treasure chest a different player number.";
        int nearest = -1;
        double best = depositRadius * depositRadius;
        for (std::size_t i = 0; i < nodes.size(); ++i) {
            auto squared = [](float a, float b) {
                const double d = std::round(a) - std::round(b);
                return d * d;
            };
            const auto pos = nodes[i].pos;
            const double d = squared(o.pos.x, pos.x) + squared(o.pos.y, pos.y) + squared(o.pos.z, pos.z);
            if (d < best) {
                best = d;
                nearest = static_cast<int>(i);
            }
        }
        if (nearest < 0)
            return "Move player " + std::to_string(o.value + 1) + "'s chest within 225 units of an AI node.";
        if (std::find(indices.begin(), indices.end(), nearest) != indices.end())
            return "Move each treasure chest next to a different AI node.";
        indices[o.value] = nearest;
    }
    if (std::find(indices.begin(), indices.end(), -1) != indices.end())
        return "Place four treasure chests, one for each player.";
    if (!bananas)
        return "Place at least one respawning banana on the AI route.";
    return {};
}
} // namespace dkr::track_lab
