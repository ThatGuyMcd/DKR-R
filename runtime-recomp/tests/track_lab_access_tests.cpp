#include "mod_store/mod_store.hpp"
#include <deque>
#include <mutex>
#include <iostream>
#include <stdexcept>
namespace {
int checks;
void check(bool result, const char* message) {
    ++checks;
    if (!result)
        throw std::runtime_error(message);
}
} // namespace
// Transport and scheduling are in-memory. This includes the exact login refresh
// path that the native launcher runs, with no bypass flag in the game binary.
namespace dkr::store {
namespace {
using Clock = laboratory::Clock;
constexpr const char* Api = "https://offline.invalid";
struct Error : std::runtime_error {
    int status;
    explicit Error(int value) : std::runtime_error("synthetic account reply"), status(value) {}
};
struct Request {
    std::string url, method, body, credential;
};
std::deque<std::function<void(std::stop_token)>> jobs;
Json server_profile;
int http_status = 200, requests{};
std::function<void()> account_changed;
Json document(const Request& req, std::stop_token) {
    check(req.url == std::string(Api) + "/auth/me" && req.method == "GET" && req.credential == "test-session",
          "read authenticated account");
    ++requests;
    if (account_changed)
        account_changed();
    if (http_status != 200)
        throw Error(http_status);
    return server_profile;
}
Snapshot session;
} // namespace
std::string text(const Json& obj, const char* key, std::size_t max) {
    if (!obj.contains(key) || !obj.at(key).is_string())
        return {};
    return obj.at(key).get<std::string>().substr(0, max);
}
struct Service::Impl {
    std::mutex mutex;
    bool configured{true}, gameplay{}, lab_refresh_pending{};
    unsigned account{5};
    std::string token{"test-session"};
    Snapshot& state = session;
    Clock::time_point lab_next_refresh{};
    laboratory::Wall::time_point lab_session_limit{laboratory::Wall::time_point::max()};
    bool queue(std::function<void(std::stop_token)> action) {
        jobs.emplace_back(std::move(action));
        return true;
    }
    void expire(const std::string& current) {
        if (token != current)
            return;
        token.clear();
        ++account;
        lab_refresh_pending = false;
        state = {};
    }
    void publish() {
        state.lab_checking = lab_refresh_pending;
    }
    void update(std::function<void(Snapshot&)> action) {
        action(state);
        publish();
    }
};
Service::Service() : impl_(std::make_unique<Impl>()) {}
Service::~Service() = default;
void Service::logout() {
    impl_->expire(impl_->token);
}
void Service::gameplay(bool active) {
    impl_->gameplay = active;
}
#include "track_lab/library_access.inl"
void run_login_checks(const Json& user) {
    auto dispatch = [](bool cancelled = false) {
        check(jobs.size() == 1, "only one verification is queued");
        auto job = std::move(jobs.front());
        jobs.pop_front();
        std::stop_source stop;
        if (cancelled)
            stop.request_stop();
        job(stop.get_token());
    };
    Service store;
    session = {};
    store.refresh_track_lab_access();
    check(jobs.empty(), "no signed out request");
    for (const auto* role : {"player", "moderator"}) {
        Service contributor;
        session = {};
        session.user = user;
        session.user["role"] = role;
        server_profile = {{"user", session.user}};
        contributor.refresh_track_lab_access();
        check(session.lab_checking && !track_lab_access(session), "linked contributors need a fresh check");
        dispatch();
        check(track_lab_access(session), "verified contributors can submit");
        check(laboratory::reviewer(session.user, "a_1") == (std::string_view(role) == "moderator"),
              "only moderators and administrators can review");
        check(!laboratory::administrator(session.user, "a_1"), "contributors cannot publish");
    }
    session = {};
    session.user = user;
    server_profile = {{"user", user}};
    store.refresh_track_lab_access();
    store.refresh_track_lab_access();
    check(!track_lab_access(session) && session.lab_checking, "cannot display a cached identity");
    dispatch();
    check(track_lab_access(session) && !session.lab_checking, "active session verified");
    check(laboratory::reviewer(session.user, "a_1") && laboratory::administrator(session.user, "a_1"),
          "verified admin has review and publication roles");
    store.refresh_track_lab_access();
    check(jobs.empty(), "no verification spam");
    session.lab.download_request = "review";
    auto original_session = session.lab.session;
    store.refresh_track_lab_access(true);
    account_changed = [&] { store.gameplay(true); };
    dispatch();
    account_changed = {};
    check(!track_lab_access(session), "in-flight refresh cannot unlock the editor during gameplay");
    store.gameplay(false);
    store.refresh_track_lab_access();
    dispatch();
    check(track_lab_access(session) && session.lab.session == original_session &&
              session.lab.download_request == "review",
          "same account keeps the exact reviewed request across gameplay");
    server_profile["user"]["role"] = "player";
    store.refresh_track_lab_access(true);
    dispatch();
    check(!track_lab_access(session) && session.lab.download_request.empty(), "demotion clears review data");
    server_profile["user"] = user;
    store.refresh_track_lab_access(true);
    dispatch();
    check(track_lab_access(session), "reverified");
    http_status = 503;
    store.refresh_track_lab_access(true);
    dispatch();
    check(!track_lab_access(session), "unavailable service");
    http_status = 200;
    server_profile = {};
    store.refresh_track_lab_access(true);
    dispatch();
    check(!track_lab_access(session), "malformed reply");
    server_profile = {{"user", user}};
    store.refresh_track_lab_access(true);
    dispatch(true);
    check(!track_lab_access(session), "cancelled verification");
    store.refresh_track_lab_access(true);
    account_changed = [&] { store.logout(); };
    dispatch();
    account_changed = {};
    check(!track_lab_access(session), "stale response after logout");
    session.user = user;
    Service relogin;
    relogin.refresh_track_lab_access();
    dispatch();
    check(track_lab_access(session), "new session");
    http_status = 401;
    relogin.refresh_track_lab_access(true);
    dispatch();
    check(!track_lab_access(session) && session.user.is_null(), "expired session");
}
} // namespace dkr::store
int main() {
    using namespace dkr::store;
    using namespace std::chrono_literals;
    const Json user{{"id", "a_1"}, {"role", "admin"}, {"status", "active"}, {"discordLinked", true}};
    Snapshot s;
    check(!track_lab_access(s), "logged out");
    s.user = user;
    check(!track_lab_access(s), "unverified remembered account");
    auto clock = laboratory::Clock::now();
    auto wall = laboratory::Wall::now();
    check(s.lab.verify(s.user, user, "a_1", 1, clock, wall) && track_lab_access(s), "active verified admin");
    s.signing_in = true;
    check(!track_lab_access(s), "pending account change");
    s.signing_in = false;
    check(s.lab.allowed(user, clock + 119s, wall + 119s), "fresh");
    check(!s.lab.allowed(user, clock + 120s, wall), "expired");
    check(!s.lab.allowed(user, clock, wall + 120s), "suspend/resume");
    check(!s.lab.allowed(user, clock, wall - 1s), "clock moved backwards");
    auto fixed = s.lab;
    fixed.session_limit = laboratory::session_limit(Json{{"absoluteExpiresAt", 1}});
    check(!fixed.allowed(user), "earlier server expiry");
    fixed.session_limit = laboratory::session_limit(Json{{"absoluteExpiresAt", "never"}});
    check(!fixed.allowed(user), "invalid server limit");
    run_login_checks(user);
    for (const auto& [key, value] : std::initializer_list<std::pair<const char*, Json>>{{"id", "a_2"},
                                                                                        {"id", nullptr},
                                                                                        {"status", "disabled"},
                                                                                        {"status", "pending"},
                                                                                        {"role", "moderator"},
                                                                                        {"role", "player"},
                                                                                        {"role", "ADMIN"},
                                                                                        {"role", "admin "},
                                                                                        {"role", 1},
                                                                                        {"discordLinked", "true"},
                                                                                        {"discordLinked", false},
                                                                                        {"discordLinked", nullptr}}) {
        auto invalid = user;
        invalid[key] = value;
        auto lab = s.lab;
        lab.receipt = "private";
        check(!lab.allowed(invalid), "current profile mismatch");
        check(!lab.verify(user, invalid, "a_1", 1), "fresh profile mismatch");
        check(lab.receipt.empty() && !lab.allowed(user), "private state cleared on revocation");
    }
    s.lab.receipt = "private";
    check(s.lab.verify(user, user, "a_1", 2) && s.lab.receipt.empty(), "re-login to same identity resets state");
    check(!s.lab.verify(user, Json{}, "a_1", 2), "missing role response");
    Json row{{"id", "req_1"}, {"owner", "a_1"}, {"reviewer", "a_2"}, {"reviewable", true}, {"state", "pending"}};
    check(!laboratory::may_act(row, "a_1", "claim"), "no self-review");
    check(laboratory::may_act(row, "a_2", "claim"), "claim");
    check(!laboratory::may_act(row, "a_2", "download"), "no access before claim");
    row["state"] = "reviewing";
    for (const auto* cmd : {"approve", "download", "changes", "reject"}) {
        check(laboratory::may_act(row, "a_2", cmd), "eligible reviewer");
        check(!laboratory::may_act(row, "a_1", cmd), "request owner");
        check(!laboratory::may_act(row, "a_3", cmd), "different reviewer");
    }
    check(!laboratory::may_act(row, "a_2", "publish"), "approval required");
    row["state"] = "approved";
    check(laboratory::may_act(row, "a_2", "publish"), "approved request passes the row check for its reviewer");
    check(!laboratory::may_act(row, "a_3", "publish"), "other staff require an explicit publication grant");
    row["publishable"] = true;
    check(laboratory::may_act(row, "a_3", "publish"), "approved request with independent publication grant");
    check(!laboratory::may_act(row, "a_1", "publish"), "request owner cannot publish");
    row["reviewable"] = false;
    check(!laboratory::may_act(row, "a_2", "publish"), "conflict");
    row["state"] = "changes";
    check(laboratory::may_act(row, "a_1", "revise") && !laboratory::may_act(row, "a_2", "revise"), "revision");
    row["state"] = "published";
    check(!laboratory::may_act(row, "a_1", "withdraw"), "no withdrawal of a live listing");
    Json listing{{"trackId", "test-1"},
                 {"title", "Sample"},
                 {"description", "First lap"},
                 {"version", "1.0.0"},
                 {"credits", "Us"}};
    check(!laboratory::valid_listing(listing), "permission required");
    listing["permission"] = true;
    check(laboratory::valid_listing(listing), "valid listing");
    listing["listingId"] = "../other";
    check(!laboratory::valid_listing(listing), "invalid target");
    listing["listingId"] = "mod_11";
    listing["credits"] = " \t";
    check(!laboratory::valid_listing(listing), "empty credit");
    std::cout << checks << " Track Lab access checks passed.\n";
}
