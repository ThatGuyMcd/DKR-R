// Included in mod_store.cpp. All transport stays on the normal authenticated store worker.
void Service::refresh_track_lab_access(bool force) {
    auto& p = *impl_;
    unsigned generation;
    std::string id;
    {
        std::lock_guard lock(p.mutex);
        if (!p.configured || p.gameplay || p.token.empty() || p.state.signing_in || p.lab_refresh_pending ||
            (!force && Clock::now() < p.lab_next_refresh))
            return;
        id = text(p.state.user, "id", 160);
        if (!laboratory::administrator(p.state.user, id))
            return;
        generation = p.account;
        p.lab_refresh_pending = true;
        p.lab_next_refresh = Clock::now() + laboratory::retry_after;
        p.publish();
    }
    if (!p.queue([&p, generation, id](std::stop_token stop) {
            std::string credential;
            {
                std::lock_guard lock(p.mutex);
                if (generation != p.account)
                    return;
                credential = p.token;
            }
            Json fresh;
            try {
                // This lightweight authenticated endpoint reads the current Discord-linked
                // account and role. Neither a cached login nor a catalogue update suffices.
                fresh = document({std::string(Api) + "/auth/me", "GET", {}, credential}, stop).at("user");
            } catch (const Error& error) {
                if (error.status == 401)
                    p.expire(credential);
            } catch (const std::exception&) {
                // A malformed or missing account fails closed.
            }
            p.update([&](Snapshot& s) {
                if (generation != p.account)
                    return;
                p.lab_refresh_pending = false;
                if (s.signing_in || credential.empty() || p.token != credential || stop.stop_requested()) {
                    p.lab_next_refresh = {};
                    s.lab = {};
                    return;
                }
                const bool verified = s.lab.verify(s.user, fresh, id, std::uint64_t(generation) + 1);
                s.lab.session_limit = p.lab_session_limit;
                if (p.gameplay) {
                    // An in-flight refresh can finish just after Play. Keep an independently
                    // verified review bound to this session, but require a new check on return.
                    s.lab.verified = {};
                    s.lab.verified_wall = {};
                    p.lab_next_refresh = {};
                    return;
                }
                p.lab_next_refresh = Clock::now() + (verified ? laboratory::refresh_after : laboratory::retry_after);
            });
        })) {
        std::lock_guard lock(p.mutex);
        if (generation == p.account) {
            p.lab_refresh_pending = false;
            p.publish();
        }
    }
}
