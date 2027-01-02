// Runs independently of gameplay, catalogue downloads and cloud saves.
// bind_collection is called under the store mutex when an identity changes.
std::string collection_owner;
std::uint64_t collection_generation = 0;
std::jthread collection_worker;

void bind_collection() {
    namespace badges = dkr::runtime::achievements;
    auto id = text(state.user, "id", 84);
    if (token.empty() || text(state.user, "status", 16) != "active" || !badges::valid_account(id))
        id.clear();
    if (collection_owner != id) {
        badges::select_profile(id, ++collection_generation);
        collection_owner = std::move(id);
        dkr::play_stats::enabled = false;
        dkr::play_stats::reset_profile();
        dkr::play_stats::panel.take();
        dkr::play_stats::panel.show({});
        cv.notify_all();
    }
}

void sync_collection(std::stop_token stop) {
    namespace badges = dkr::runtime::achievements;
    using namespace std::chrono_literals;
    std::uint64_t seen = 0, sent = 0, reset_id = 0;
    auto next = Clock::time_point{};
    auto earliest = next;
    unsigned failures = 0;
    while (!stop.stop_requested()) {
        std::unique_lock lock(mutex);
        cv.wait_for(lock, stop, 2s, [&] { return collection_generation != seen; });
        if (stop.stop_requested())
            return;
        if (collection_generation != seen) {
            seen = collection_generation;
            reset_id = 0;
            next = earliest = Clock::time_point{};
            failures = 0;
        }
        if (collection_owner.empty())
            continue;
        const auto view = badges::view();
        const bool reset = view->resetting && view->reset_id != reset_id;
        if (view->account != collection_owner || view->generation != seen ||
            (!reset && (Clock::now() < earliest || (view->revision == sent && Clock::now() < next))))
            continue;
        if (reset)
            reset_id = view->reset_id;
        const auto credential = token;
        lock.unlock();
        try {
            const auto& definitions = badges::catalogue();
            Json entries = Json::object();
            for (unsigned i = 0; i < view->entries.size(); ++i) {
                const auto& e = view->entries[i];
                if (!reset && (e.unlocked || e.progress))
                    entries[definitions.at(i).id] = {{"unlocked", e.unlocked},
                                                     {"when", e.when},
                                                     {"restored", e.restored},
                                                     {"modded", e.modded},
                                                     {"progress", e.progress}};
            }
            Json query = {{"schema", 1}, {"accountId", view->account}, {"entries", std::move(entries)}};
            query["epoch"] = view->epoch;
            if (reset)
                query["reset"] = true;
            Request request{std::string(Api) + "/v1/achievements", "POST", query.dump(), credential};
            request.limit = 64 * 1024;
            const auto reply = document(request, stop);
            const auto& records = reply.at("entries");
            if (reply.at("accountId") != view->account || reply.at("schema") != 1 || !records.is_object() ||
                records.size() > 256)
                throw Error("Unexpected achievement collection.");
            const auto& epoch = reply.at("epoch");
            if (!epoch.is_number_unsigned() || epoch < view->epoch || epoch > 9007199254740991ULL ||
                (reset && epoch == view->epoch))
                throw Error("Stale collection reply.");
            std::array<badges::Entry, 94> result{};
            for (unsigned i = 0; i < result.size(); ++i) {
                const auto& badge = definitions.at(i);
                auto item = records.find(badge.id);
                if (item == records.end())
                    continue;
                auto& e = result[i];
                if (!item->at("progress").is_number_integer() || !item->at("when").is_number_integer() ||
                    item->at("progress") < 0 || item->at("progress") > badge.target || item->at("when") < 0 ||
                    item->at("when") > 253402300799LL)
                    throw Error("Invalid achievement data.");
                e = {item->at("unlocked").get<bool>(), item->at("restored").get<bool>(), item->at("modded").get<bool>(),
                     item->at("when").get<std::int64_t>(), item->at("progress").get<int>()};
            }
            std::lock_guard fence(mutex);
            if (seen != collection_generation || credential != token || stop.stop_requested())
                continue;
            badges::synced(seen, view->revision, epoch.get<std::uint64_t>(), result);
            sent = view->revision;
            next = Clock::now() + 2min;
            earliest = Clock::now() + 5s;
            failures = 0;
        } catch (...) {
            if (stop.stop_requested())
                return;
            next = earliest = Clock::now() + 10s * (1U << std::min(failures++, 4U));
            badges::sync_failed(seen, reset ? reset_id : 0);
        }
    }
}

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
        if (!count || !loaded || ps::needs_review(page) || !page.local.value("track", true))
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
                    std::lock_guard account_guard(mutex);
                    if (seen == collection_generation)
                        ps::enabled = !ps::needs_review(page) && page.local.value("track", true);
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
            ps::Choices choices;
            Change action;
            {
                std::lock_guard account_guard(mutex);
                if (seen != collection_generation)
                    continue;
                action = ps::panel.take(&choices);
            }
            if (ps::needs_review(page) && action != Change::none && action != Change::refresh &&
                action != Change::review)
                continue;
            if (action == Change::track) {
                page.local["track"] = !page.local.at("track").get<bool>();
                page.local["trackChosen"] = true;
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
            if (ps::needs_review(page) && action == Change::none && !refresh)
                continue;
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
            if (action == Change::review) {
                if (!ps::needs_review(page) || choices.account != page.account || choices.revision != prefs.at("rev"))
                    throw Error("Refresh activity preferences before saving.");
                const bool share = choices.sync && choices.share;
                if (choices.sync != prefs.at("sync") || share != prefs.at("share") ||
                    choices.platform != prefs.at("platform"))
                    apply(post({{"action", "preferences"},
                                {"rev", choices.revision},
                                {"sync", choices.sync},
                                {"share", share},
                                {"platform", choices.platform},
                                {"confirm", true}})
                              .at("prefs"));
                if (choices.sync != prefs.at("sync") || share != prefs.at("share") ||
                    choices.platform != prefs.at("platform"))
                    throw Error("Activity preferences changed.");
                auto reviewed = page.local;
                reviewed["track"] = choices.track;
                reviewed["reviewedSharing"] = true;
                write_json(path, reviewed);
                page.local = std::move(reviewed);
                dirty = false;
                {
                    std::lock_guard account_guard(mutex);
                    if (seen != collection_generation)
                        continue;
                    ps::reset_profile();
                    ps::enabled = choices.track;
                }
                page.busy = false;
                page.status.clear();
                refresh = true;
                next = Clock::time_point{};
                publish_stats();
                continue;
            }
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
            // A signed-in profile must review the choices before any activity or platform report.
            if (ps::needs_review(page)) {
                page.busy = false;
                page.status.clear();
                next = Clock::now() + 45s;
                publish_stats();
                continue;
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
