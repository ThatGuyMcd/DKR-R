#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace dkr::runtime::classic {

// Local intent, never a wire identity or a reconnect ticket. The only live
// legacy engine is still the verified companion after modern shutdown.
struct TracksRequest {
    unsigned lobby;
    std::string room;
    std::string revision;
    std::uint64_t connection;
    unsigned account;

    bool available(const auto& live, std::string_view selected, std::string_view compatibility) const {
        if (lobby < 1 || lobby > 3 || room.empty() || (revision != "us.v77" && revision != "us.v80") ||
            selected != revision || !live.connected || !live.signed_in || live.joining ||
            live.connection_generation != connection || live.account_generation != account ||
            !live.official_room.empty() || live.official_grid || live.joining_content)
            return false;
        for (const auto& row : live.rooms) {
            if (row.id != room || row.official != lobby)
                continue;
            if (row.compatibility != compatibility ||
                (!row.classic_revision.empty() && row.classic_revision != revision) || row.classic_occupied > 4 ||
                row.classic_racers > row.classic_occupied)
                return false;
            if (row.classic_waiting)
                return row.classic_can_join || row.classic_can_queue;
            return row.classic_selectable && row.classic_can_join && !row.classic_next && !row.locked && row.can_join &&
                   row.phase == "waiting" && !row.racers && !row.queued && !row.spectators;
        }
        return false;
    }
};
} // namespace dkr::runtime::classic
