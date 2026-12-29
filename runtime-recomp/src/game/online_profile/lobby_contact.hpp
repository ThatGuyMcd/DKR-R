#pragma once

#include <algorithm>
#include <string_view>

namespace dkr::profile {
// The directory can repeat a peer's old profile until its next poll. Respect
// local and account blocks immediately, including alternate device identities.
inline bool lobby_contact_visible(std::string_view identity, const auto& local, const auto& account) {
    if (identity.empty() || std::any_of(local.begin(), local.end(),
                                        [&](const auto& row) { return row.blocked && row.identity == identity; }))
        return false;
    if (!account || account->friends_owner.empty())
        return true;
    return std::none_of(account->synced_friends.begin(), account->synced_friends.end(), [&](const auto& row) {
        return row.state == "blocked" &&
               std::find(row.identities.begin(), row.identities.end(), identity) != row.identities.end();
    });
}
} // namespace dkr::profile
