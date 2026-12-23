#pragma once
#include "achievements.hpp"
#include <algorithm>
#include <string_view>
#include <tuple>

namespace dkr::runtime::achievements {
inline bool valid_account(std::string_view id) {
    return id.starts_with("usr_") && id.size() >= 16 && id.size() <= 84 &&
           id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") == id.npos;
}

// A reversible encoding avoids collisions on case-insensitive file systems.
inline std::string collection_file(std::string_view account) {
    if (!valid_account(account))
        return "progress-v1.json";
    constexpr char hex[] = "0123456789abcdef";
    std::string file = "profile-";
    for (unsigned char ch : account) {
        file += hex[ch >> 4];
        file += hex[ch & 15];
    }
    return file + ".json";
}

inline Entry combine(Entry left, Entry right, int target) {
    const auto rank = [](Entry e) {
        return std::tuple{!e.unlocked, e.when <= 0, e.when, e.restored, e.modded};
    };
    Entry result = rank(right) < rank(left) ? right : left;
    if (!result.unlocked)
        return {false, false, false, 0, std::clamp(std::max(left.progress, right.progress), 0, target)};
    result.progress = target;
    return result;
}
} // namespace dkr::runtime::achievements
