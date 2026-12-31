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
