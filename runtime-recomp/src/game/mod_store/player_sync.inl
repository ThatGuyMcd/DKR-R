// Only the established account transport owns a credential. No HTTP, JSON or file
// work runs on gameplay or presentation threads.
std::jthread stats_worker;
void sync_player_stats(std::stop_token stop) {
    using namespace std::chrono_literals;
    namespace ps = dkr::play_stats;
    using Change = ps::Change;
    using System = dkr::platform_badge::System;
    std::string device = "pc", os = "other";
    switch (dkr::platform_badge::native().system) {
    case System::Windows:
        os = "windows";
        break;
    case System::Mac:
        os = "macos";
        break;
    case System::Linux:
        os = "linux";
        break;
    case System::Android:
        device = "mobile";
        os = "android";
        break;
    case System::IOS:
        device = "mobile";
        os = "ios";
        break;
    case System::SteamDeck: {
        device = "deck";
#ifdef _WIN32
        os = "windows";
#else
        os = "linux";
        std::ifstream release("/etc/os-release");
        for (std::string line; std::getline(release, line);)
            if (line == "ID=steamos" || line == "ID=\"steamos\"")
                os = "steamos";
#endif
        break;
    }
    default:
        device = "other";
        break;
    }
    ps::Screen page;
    std::filesystem::path path;
    std::uint64_t seen = ~std::uint64_t{0};
    bool dirty = false, loaded = false, refresh = false;
    auto next = Clock::time_point{}, save_at = next;
    auto publish_stats = [&] {
        std::lock_guard lock(mutex);
        if (seen == collection_generation)
            ps::panel.show(page);
    };
    auto save = [&] {
        if (!dirty || !loaded)
            return;
        try {
            write_json(path, page.local);
            dirty = false;
            save_at = Clock::now() + 30s;
        } catch (...) {
            page.status = "Unable to save local activity";
            save_at = Clock::now() + 30s;
        }
    };
    auto drain = [&] {
        std::array<ps::Pulse, 256> pending{};
        unsigned count{};
        {
            std::lock_guard account_guard(mutex);
            if (seen != collection_generation)
                return;
            std::lock_guard lock(ps::queue_mutex);
            count = std::exchange(ps::used, 0U);
            std::copy_n(ps::buffer.begin(), count, pending.begin());
        }
        if (!count || !loaded || !page.local.value("track", true))
            return;
        const auto directory = dkr::online::view();
        const int kind = directory && !directory->official_room.empty() ? 2 : 1;
        for (unsigned i = 0; i < count; ++i) {
            const auto& p = pending[i];
            ps::credit(page.local, p.second, p.online ? kind : 0, p.credit, p.result);
        }
        dirty = true;
        if (Clock::now() >= save_at)
            save();
        publish_stats();
    };
    while (!stop.stop_requested()) {
        try {
            std::unique_lock lock(mutex);
            cv.wait_for(lock, stop, 350ms, [&] { return seen != collection_generation; });
            if (stop.stop_requested())
                break;
            const auto credential = token;
            if (seen != collection_generation) {
                seen = collection_generation;
                const auto profile = collection_owner;
                lock.unlock();
                save();
                page = ps::Screen{};
                page.device = device + "/" + os + "/native";
                page.account = profile;
                path = root / "activity" / dkr::runtime::achievements::collection_file(profile);
                loaded = dirty = false;
                save_at = next = Clock::time_point{};
                page.local = read_json(path);
                if (!std::filesystem::exists(path))
                    page.local = ps::new_profile();
                if (!page.local.is_object() || !page.local.contains("prefs") || !page.local.at("days").is_array() ||
                    !page.local.at("totals").is_object() || !page.local.at("queue").is_object()) {
                    page.local = ps::new_profile();
                    page.status = "Local activity file unreadable";
                    ps::enabled = false;
                } else {
                    loaded = true;
                    ps::enabled = page.local.value("track", true);
                }
                refresh = loaded && !profile.empty();
                publish_stats();
            } else
                lock.unlock();
            if (!loaded)
                continue;
            drain();
            if (dirty && Clock::now() >= save_at)
                save();
            auto action = ps::panel.take();
            if (action == Change::track) {
                page.local["track"] = !page.local.at("track").get<bool>();
                ps::enabled = page.local.at("track").get<bool>();
                ++ps::generation;
                dirty = true;
                save();
                publish_stats();
                continue;
            }
            if (page.account.empty() || credential.empty())
                continue;
            auto& prefs = page.local.at("prefs");
            auto& queue = page.local.at("queue");
            const auto utc =
                std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch())
                    .count();
            while (!queue.empty() && std::stoll(queue.begin().key()) < utc / 86400 - 30) {
                queue.erase(queue.begin());
                dirty = true;
            }
            if (action == Change::none && (Clock::now() < next || (!refresh && queue.empty())))
                continue;
            page.busy = true;
            publish_stats();
            auto post = [&](Json body) {
                body["accountId"] = page.account;
                Request req{std::string(Api) + "/v1/player-stats/me", "POST", body.dump(), credential};
                req.limit = MaxJson;
                const auto reply = document(req, stop);
                std::lock_guard identity(mutex);
                if (collection_generation != seen || reply.at("accountId") != page.account || reply.at("version") != 1)
                    throw Error("Account changed.");
                return reply;
            };
            auto apply = [&](const Json& p) {
                if (!p.at("sync").get<bool>() || prefs.at("since") != p.at("since"))
                    queue = Json::object();
                if (prefs != p) {
                    prefs = p;
                    dirty = true;
                    save();
                }
            };
            if (action == Change::sync || action == Change::share || action == Change::platform) {
                bool sync = prefs.at("sync"), share = prefs.at("share"), platform = prefs.at("platform");
                if (action == Change::sync)
                    sync = !sync;
                if (action == Change::share)
                    share = !share;
                if (action == Change::platform)
                    platform = !platform;
                apply(post({{"action", "preferences"},
                            {"rev", prefs.at("rev")},
                            {"sync", sync},
                            {"share", share && sync},
                            {"platform", platform},
                            {"confirm", true}})
                          .at("prefs"));
            }
            const bool read = refresh || action != Change::none;
            if (read) {
                page.remote = post({{"action", "read"}});
                apply(page.remote.at("activity").at("prefs"));
                refresh = false;
            }
            const bool upload = prefs.at("sync").get<bool>() && !queue.empty();
            if (upload || (read && prefs.at("platform").get<bool>())) {
                Json body = {{"action", upload ? "report" : "platform"}, {"rev", prefs.at("rev")}};
                if (prefs.at("platform").get<bool>()) {
                    body["device"] = device;
                    body["os"] = os;
                    body["client"] = "native";
                }
                if (upload) {
                    body["day"] = std::stoll(queue.begin().key());
                    for (const auto* name : {"spans", "results"}) {
                        const auto& src = queue.begin().value().at(name);
                        auto& dst = body[name] = Json::array();
                        for (const auto& entry : src) {
                            if (dst.size() == 64)
                                break;
                            dst.push_back(entry);
                        }
                    }
                }
                if (!post(body).at("accepted").get<bool>())
                    throw Error("Activity sync failed.");
                if (upload) {
                    auto& q = queue.begin().value();
                    for (const auto* name : {"spans", "results"}) {
                        auto& list = q.at(name);
                        list.erase(list.begin(),
                                   list.begin() + static_cast<Json::difference_type>(body.at(name).size()));
                    }
                    if (q.at("spans").empty() && q.at("results").empty())
                        queue.erase(queue.begin());
                    dirty = true;
                    save();
                    if (read)
                        page.remote = post({{"action", "read"}});
                }
            }
            next = Clock::now() + (queue.empty() ? 45s : 3s);
            page.status.clear();
            page.busy = false;
            publish_stats();
        } catch (...) {
            next = Clock::now() + 90s;
            refresh = true;
            page.busy = false;
            page.status = "Activity unavailable. Refresh to retry.";
            publish_stats();
        }
    }
    try {
        drain();
        save();
    } catch (...) {
    }
}
