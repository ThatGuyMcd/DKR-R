// The directory holds account contacts, never session capabilities or keys used to admit a racer.
void sync_directory(std::stop_token stop) {
    using namespace std::chrono_literals;
    unsigned previous_epoch = 0;
    std::string previous_list, previous_owner;
    auto due = Clock::now();
    std::condition_variable_any timer;
    std::mutex pause_mutex;
    auto wait = [&] {
        std::unique_lock pause(pause_mutex);
        timer.wait_for(pause, stop, 4s, [] { return false; });
    };
    while (!stop.stop_requested()) {
        wait();
        unsigned epoch;
        std::string credential, owner;
        {
            std::lock_guard lock(mutex);
            if (stop.stop_requested() || token.empty() || text(state.user, "status", 16) != "active")
                continue;
            epoch = account;
            credential = token;
            owner = text(state.user, "id", 80);
        }
        if (owner.empty())
            continue;
        const auto current = [&] {
            return !stop.stop_requested() && account == epoch && token == credential &&
                   text(state.user, "id", 80) == owner;
        };
        try {
            const auto local = dkr::profile::bridge::address_book();
            if (local.key.empty())
                continue;
            Json items = Json::array();
            for (const auto& entry : local.entries)
                items.push_back({{"key", entry.key},
                                 {"name", entry.name},
                                 {"nickname", entry.nickname},
                                 {"blocked", entry.blocked}});
            const std::string key = local.key + items.dump();
            if (previous_owner == owner && previous_epoch == epoch && previous_list == key && Clock::now() < due)
                continue;
            previous_epoch = epoch;
            previous_owner = owner;
            previous_list = key;
            due = Clock::now() + 30s;
            const auto request = [&](Json data) {
                {
                    std::lock_guard lock(mutex);
                    if (!current())
                        throw Error("Account changed.");
                }
                data["owner"] = owner;
                data["key"] = local.key;
                return document({FriendsApi, "POST", data.dump(), credential}, stop);
            };
            const auto challenge = request({{"action", "challenge"}});
            const auto server = text(challenge, "server", 64), id = text(challenge, "id", 32);
            if (server.size() != 64 || id.size() != 32)
                throw Error("Unexpected challenge.");
            const auto shared = dkr::profile::bridge::proof(server);
            if (shared.size() != 64)
                throw Error("Profile unavailable.");
            const auto message =
                "dkrr-friends-v1\n" + owner + "\n" + local.key + "\n" + id + "\n" + server + "\n" + shared;
            const auto proof =
                dkr::updates::hash(std::span(reinterpret_cast<const std::uint8_t*>(message.data()), message.size()));
            const auto result =
                request({{"action", "sync"}, {"proof", proof}, {"id", id}, {"items", std::move(items)}});
            if (text(result, "owner", 80) != owner || !result.at("contacts").is_array())
                throw Error("Incorrect Friends profile.");
            std::vector<SyncedFriend> next;
            for (const auto& entry : result.at("contacts")) {
                SyncedFriend row{text(entry, "tag", 24),   text(entry, "name", 320),     text(entry, "nickname", 64),
                                 text(entry, "state", 16), entry.value("online", false), {}};
                if (row.tag.size() != 24 || row.name.empty())
                    throw Error("Incorrect Friends data.");
                for (const auto& index : entry.at("local"))
                    row.identities.push_back(local.entries.at(index.get<std::size_t>()).identity);
                next.push_back(std::move(row));
            }
            std::lock_guard lock(mutex);
            if (current() && (state.friends_owner != owner || !state.friends_current || state.synced_friends != next)) {
                state.friends_owner = owner;
                state.synced_friends = std::move(next);
                state.friends_current = true;
                publish();
            }
        } catch (const std::exception&) {
            std::lock_guard lock(mutex);
            if (current() && (state.friends_owner != owner || state.friends_current)) {
                state.friends_owner = owner;
                state.friends_current = false;
                publish();
            }
        }
    }
}
