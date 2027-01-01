#include "player_stats/achievement_account.hpp"
using namespace dkr::runtime::achievements;

int main() {
    if (!valid_account("usr_0123456789_X") || valid_account("usr_../../../other") || valid_account("") ||
        valid_account("usr_short") || collection_file("usr_0123456789_X") == collection_file("usr_0123456789_x") ||
        collection_file("") != "progress-v1.json")
        return 1;
    constexpr Entry a{true, false, true, 123, 10}, b{true, true, false, 456, 10}, c{true, false, false, 123, 10};
    constexpr Entry partial{false, false, false, 0, 7}, full{false, false, false, 0, 10};
    if (combine(a, b, 10) != a || combine(a, c, 10) != c || combine(partial, full, 10) != full ||
        combine({}, partial, 10) != partial || combine(c, {true, false, false, 0, 10}, 10) != c)
        return 2;
    constexpr std::array<Entry, 6> records{a, b, c, partial, full, Entry{}};
    for (auto x : records)
        for (auto y : records)
            for (auto z : records)
                if (combine(x, x, 10) != x || combine(x, y, 10) != combine(y, x, 10) ||
                    combine(combine(x, y, 10), z, 10) != combine(x, combine(y, z, 10), 10))
                    return 3;
    return 0;
}
