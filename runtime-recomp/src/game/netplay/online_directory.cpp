#include "online_directory.hpp"
#include "official_karts.hpp"
#include "../atomic_snapshot.hpp"
#include "../lobby/directory_tls.hpp"
#include "monocypher.h"
#include "../online_profile/profile_bridge.hpp"
#include "../online_profile/display_name_save.hpp"
#include <algorithm>
#include <condition_variable>
#include <deque>
#include <fstream>
#include <map>
#include <mutex>
#include <thread>
#include <utility>

namespace dkr::online {
namespace {
std::string string(const Json& j, const char* name, std::size_t limit = 160) {
    if (!j.is_object() || !j.contains(name) || !j[name].is_string())
        return {};
    auto s = j[name].get<std::string>();
    return s.size() <= limit ? s : std::string{};
}
struct State {
    std::string catalogue_request;
    Clock::time_point catalogue_deadline{};
    std::string candidate_request;
    Clock::time_point candidate_deadline{};
    std::optional<OfficialContent> candidate_content;
    struct Review {
        View::Catalogue::Choice choice;
        std::string room, revision, token;
        std::uint64_t connection = 0;
        unsigned account = 0;
    };
    std::optional<Review> review;
    std::uint64_t review_serial = 0;
    std::mutex mutex, bridge_mutex;
    std::condition_variable_any cv;
    AccountView account;
    AccountRequest request;
    View ui;
    dkr::runtime::AtomicSnapshot<const View> published{std::make_shared<const View>()};
    std::map<const void*, std::shared_ptr<Bridge>> bridges;
    struct JoinKey {
        secure::KeyPair pair;
        secure::Key admission;
    };
    std::map<const void*, JoinKey> keys;
    std::deque<Json> inbox, outbox;
    std::map<std::string, std::string> pending;
    std::map<std::string, std::string> join_requests;
    std::map<std::string, std::string> social_requests;
    std::filesystem::path root;
    std::string instance = secure::encode_key(secure::generate_key()), compatible, joining_id;
    std::size_t jitter = std::hash<std::string>{}(instance);
    secure::KeyPair join_key{};
    bool group_ready = false;
    Clock::time_point grid_timeout{};
    std::atomic<const void*> pending_owner{nullptr};
    struct Approval {
        secure::Key client{};
        std::uint64_t channel = 0;
        unsigned account = 0;
    } approval;
    struct KartConsent {
        std::string_view digest;
        bool keep = false;
        const void* owner = nullptr;
        std::uint64_t channel = 0;
        unsigned account = 0;
    } karts;
    Json bootstrap;
    bool configured = false, watch = false, stopping = false, retry_now = false;
    std::shared_ptr<rtc::WebSocket> socket;
    std::atomic<std::uint64_t> channel{0};
    std::uint64_t serial = 0;
    bool profile_refresh = false;
    std::jthread worker;
    void update() {
        published.store(std::make_shared<const View>(ui));
    }
};
State& state() {
    static auto* p = new State;
    return *p;
}
std::string next_id(State& s) {
    return "r" + std::to_string(++s.serial);
}
void retire_join(State&);
using CandidateCheck = View::Catalogue::Check;
bool candidate_pending(CandidateCheck check) {
    return check == CandidateCheck::Pending || check == CandidateCheck::Reviewing ||
           check == CandidateCheck::Confirming;
}
void clear_candidate(State& s) {
    s.pending.erase(s.candidate_request);
    s.candidate_request.clear();
    s.candidate_content.reset();
    s.review.reset();
    s.ui.catalogue.review_generation = 0;
    s.ui.catalogue.review_deadline = {};
    s.ui.catalogue.check = CandidateCheck::None;
    s.ui.catalogue.checked_key.clear();
    std::erase_if(s.outbox, [](const auto& msg) {
        const auto type = string(msg, "type", 32);
        return type == "official_candidate" || type == "official_confirm";
    });
}
void close_socket(State& s) {
    std::shared_ptr<rtc::WebSocket> socket;
    {
        std::lock_guard lock(s.mutex);
        s.ui.connection_generation = ++s.channel;
        socket = std::move(s.socket);
        s.pending.clear();
        s.catalogue_request.clear();
        clear_candidate(s);
        s.ui.catalogue = {};
        std::erase_if(s.outbox, [](const auto& msg) { return string(msg, "type", 32) == "official_catalogue"; });
        s.join_requests.clear();
        s.social_requests.clear();
        s.ui.members.clear();
        s.inbox.clear();
        retire_join(s);
        s.ui.connected = false;
        s.ui.running_spectators = false;
        s.ui.count_available = false;
        s.ui.public_listed = false;
        s.ui.updating = false;
        s.ui.rooms.clear();
        s.update();
    }
    if (socket) {
        socket->resetCallbacks();
        socket->close();
    }
}
void enqueue(Json j) {
    auto& s = state();
    std::lock_guard lock(s.mutex);
    if (s.outbox.size() < 64)
        s.outbox.push_back(std::move(j));
    else {
        s.ui.error = "Too many online operations. Wait for the current request.";
        s.update();
    }
    s.cv.notify_all();
}
// Browsing cannot grant download consent, stage a pack or create a reservation.
bool read_catalogue(View::Catalogue& page, const Json& data) {
    if (!data.is_object() || string(data, "room") != page.room || string(data, "revision") != page.revision ||
        !data.contains("cursor") || !data["cursor"].is_string() || !data.contains("choices") ||
        !data["choices"].is_array() || data["choices"].size() > 16)
        return false;
    auto next = data["cursor"].get<std::string>();
    if (!next.empty() &&
        (next.size() != 64 || next == page.cursor || next.find_first_not_of("0123456789abcdef") != std::string::npos))
        return false;
    const auto valid = [](const std::string& id) {
        return !id.empty() &&
               id.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-") ==
                   std::string::npos;
    };
    std::vector<View::Catalogue::Choice> choices;
    for (const auto& row : data["choices"]) {
        if (!row.is_object() || !row.contains("items") || !row["items"].is_array() || row["items"].empty() ||
            row["items"].size() > 128 || !row.contains("downloadBytes") || !row["downloadBytes"].is_number_unsigned())
            return false;
        auto key = string(row, "choiceKey", 64);
        if (row.contains("choiceKey") &&
            (key.size() != 64 || key.find_first_not_of("0123456789abcdef") != std::string::npos ||
             std::any_of(choices.begin(), choices.end(), [&](const auto& c) { return c.choice_key == key; })))
            return false;
        auto& choice = choices.emplace_back();
        choice.choice_key = std::move(key);
        choice.bytes = row["downloadBytes"].get<std::uint64_t>();
        if (!choice.bytes || choice.bytes > 256ull * 1024 * 1024)
            return false;
        for (const auto& i : row["items"]) {
            View::Catalogue::Entry entry{string(i, "id", 64), string(i, "version", 64), string(i, "kind", 16),
                                         string(i, "title", 160)};
            if (entry.title.empty() ||
                std::any_of(entry.title.begin(), entry.title.end(), [](unsigned char c) { return c < 32 || c == 127; }))
                entry.title = entry.id;
            if (!valid(entry.id) || !valid(entry.version) || (entry.kind != "course" && entry.kind != "character") ||
                std::any_of(choice.items.begin(), choice.items.end(), [&](const auto& v) { return v.id == entry.id; }))
                return false;
            choice.items.push_back(std::move(entry));
        }
    }
    page.choices = std::move(choices);
    page.cursor = std::move(next);
    return true;
}
const View::Catalogue::Choice* candidate_choice(const View& ui, const std::string& key) {
    const auto& page = ui.catalogue;
    if (key.empty() || !ui.enabled || !ui.connected || !ui.signed_in || ui.joining || page.loading || page.failed ||
        (page.room != "official-2" && page.room != "official-3") ||
        (page.revision != "us.v77" && page.revision != "us.v80") ||
        std::none_of(ui.rooms.begin(), ui.rooms.end(), [&](const Room& r) {
            return r.id == page.room && r.official == static_cast<unsigned>(page.room.back() - '0') &&
                   r.max_racers == 8 && r.browse_catalogue && !r.locked && !r.classic_waiting && !r.classic_next &&
                   r.phase == "waiting" && !r.racers && !r.spectators && !r.queued &&
                   (r.revision.empty() || r.revision == page.revision);
        }))
        return nullptr;
    for (const auto& c : page.choices)
        if (c.choice_key == key)
            return &c;
    return nullptr;
}
bool candidate_room_current(const State& s) {
    if (s.review) {
        const auto& r = *s.review;
        const auto* choice = candidate_choice(s.ui, s.ui.catalogue.checked_key);
        if (!choice || *choice != r.choice || r.room != s.ui.catalogue.room || r.revision != s.ui.catalogue.revision ||
            r.connection != s.ui.connection_generation || r.account != s.ui.account_generation)
            return false;
    }
    return std::any_of(s.ui.rooms.begin(), s.ui.rooms.end(), [&](const Room& r) {
        return r.id == s.ui.catalogue.room && r.selection == s.candidate_content && r.compatibility == s.compatible;
    });
}
void expire_candidate(State& s, Clock::time_point now) {
    const auto& page = s.ui.catalogue;
    if (page.check == CandidateCheck::None || page.check == CandidateCheck::Failed)
        return;
    if (now < s.candidate_deadline && candidate_room_current(s) && candidate_choice(s.ui, page.checked_key))
        return;
    if (candidate_pending(page.check)) {
        s.pending.erase(s.candidate_request);
        s.candidate_request.clear();
        s.review.reset();
        s.ui.catalogue.check = CandidateCheck::Failed;
    } else {
        clear_candidate(s);
    }
    s.update();
}
void finish_candidate(State& s, const std::string& id, const Json& result, Clock::time_point now) {
    auto& page = s.ui.catalogue;
    if (id.empty() || id != s.candidate_request || !candidate_pending(page.check))
        return;
    s.candidate_request.clear();
    const auto* choice = candidate_choice(s.ui, page.checked_key);
    auto data = result.find("data");
    const bool valid = choice && now < s.candidate_deadline && candidate_room_current(s) && result.contains("ok") &&
                       result["ok"] == true && data != result.end() && data->is_object() &&
                       data->size() == (page.check == CandidateCheck::Pending ? 4U : 5U) &&
                       string(*data, "room") == page.room && string(*data, "revision") == page.revision &&
                       string(*data, "choiceKey", 64) == page.checked_key && data->contains("downloadBytes") &&
                       data->at("downloadBytes").is_number_unsigned() &&
                       data->at("downloadBytes").get<std::uint64_t>() == choice->bytes;
    auto next = CandidateCheck::Failed;
    if (valid && page.check == CandidateCheck::Pending) {
        next = CandidateCheck::Available;
    } else if (valid && s.review && page.check == CandidateCheck::Reviewing) {
        const auto token = string(*data, "reviewId", 36);
        if (token.size() == 36 && token[8] == '-' && token[13] == '-' && token[18] == '-' && token[23] == '-' &&
            std::count(token.begin(), token.end(), '-') == 4 &&
            token.find_first_not_of("0123456789abcdef-") == std::string::npos) {
            s.review->token = token;
            page.review_generation = ++s.review_serial;
            page.review_deadline = s.candidate_deadline;
            next = CandidateCheck::Reviewed;
        }
    } else if (valid && s.review && page.check == CandidateCheck::Confirming && data->contains("confirmed") &&
               data->at("confirmed") == true) {
        next = CandidateCheck::Confirmed;
    }
    if (next != CandidateCheck::Reviewed)
        s.review.reset();
    page.check = next;
    s.update();
}
void send(State& s, Json j) {
    std::shared_ptr<rtc::WebSocket> socket;
    {
        std::lock_guard lock(s.mutex);
        if (string(j, "type", 32) == "official_ready" &&
            (!s.ui.joining || !s.ui.official_grid || s.ui.official_grid->placing ||
             string(j, "id", 80) != s.joining_id || s.bootstrap.is_object()))
            return;
        const auto type = string(j, "type", 32);
        if ((type == "official_candidate" || type == "official_confirm") &&
            (!candidate_pending(s.ui.catalogue.check) || Clock::now() >= s.candidate_deadline ||
             !candidate_room_current(s) || string(j, "choiceKey", 64) != s.ui.catalogue.checked_key ||
             (type == "official_confirm") != (s.ui.catalogue.check == CandidateCheck::Confirming) ||
             (type == "official_confirm" && (!s.review || string(j, "reviewId", 36) != s.review->token))))
            return;
        socket = s.socket;
        const auto id = next_id(s);
        j["request"] = id;
        if (s.pending.size() >= 256)
            throw std::runtime_error("Too many unanswered directory requests.");
        s.pending[id] = string(j, "type", 32);
        if (s.pending[id] == "official_catalogue")
            s.catalogue_request = id;
        if (s.pending[id] == "official_candidate" || s.pending[id] == "official_confirm")
            s.candidate_request = id;
        if (s.pending[id] == "list" && !j.contains("cursor"))
            s.pending[id] = "official_list";
    }
    {
        std::lock_guard lock(s.mutex);
        if (string(j, "type", 32) == "social")
            s.social_requests[string(j, "request", 80)] = string(j, "code", 5) + ":" + string(j, "sender", 20);
    }
    {
        std::lock_guard lock(s.mutex);
        if (string(j, "type", 32) == "official_ready")
            s.join_requests[string(j, "request", 80)] = string(j, "id", 80);
        else if (string(j, "type", 32) == "join" || string(j, "type", 32) == "resolve")
            s.join_requests[string(j, "request", 80)] = string(j, "key", 80);
    }
    if (!socket || !socket->isOpen())
        throw std::runtime_error("The online directory disconnected.");
    auto body = j.dump();
    if (body.size() > 16384)
        throw std::runtime_error("The online message is too large.");
    if (socket->bufferedAmount() > 262144)
        throw std::runtime_error("The online connection is busy. Reconnecting.");
    if (!socket->send(body))
        throw std::runtime_error("The online connection is busy. Reconnecting.");
}
void append_rooms(State& s, const Json& data, bool replace, bool official_only = false) {
    if (!data.contains("rooms") || !data["rooms"].is_array() || data["rooms"].size() > 50)
        return;
    if (replace)
        s.ui.rooms.clear();
    else if (official_only)
        std::erase_if(s.ui.rooms, [](const Room& room) { return room.official != 0; });
    for (const auto& j : data["rooms"]) {
        Room r;
        r.id = string(j, "id", 80);
        r.title = string(j, "title", 80);
        r.host = string(j, "host", 100);
        r.compatibility = string(j, "compatibility", 160);
        r.phase = string(j, "phase", 24);
        r.racers = j.value("racers", 0U);
        r.max_racers = j.value("maxRacers", 0U);
        r.spectators = j.value("spectators", 0U);
        r.max_spectators = j.value("maxSpectators", 0U);
        r.locked = j.value("locked", false);
        r.can_join = j.value("canJoin", false);
        r.can_spectate = j.value("canSpectate", false);
        if (j.contains("official") && j.at("official").is_number_unsigned()) {
            const auto number = j.at("official").get<std::uint64_t>();
            if (number >= 1 && number <= 3 && r.id == "official-" + std::to_string(number)) {
                r.official = static_cast<unsigned>(number);
                r.classic_waiting = j.value("classicWaiting", false);
                r.classic_next = !r.classic_waiting && j.value("classicNext", false);
                r.classic_selectable = !r.classic_waiting && !r.classic_next && j.value("classicSelectable", false);
                r.classic_racers = j.value("classicRacers", 0U);
                r.classic_occupied = j.value("classicOccupied", 0U);
                r.classic_queued = j.value("classicQueued", 0U);
                r.classic_phase = string(j, "classicPhase", 24);
                r.classic_revision = string(j, "classicRevision", 16);
                if (r.classic_occupied <= 4 && r.classic_racers <= r.classic_occupied && !r.classic_phase.empty() &&
                    r.classic_phase != "offline") {
                    r.classic_can_join =
                        r.classic_phase == "waiting" && r.classic_occupied < 4 && j.value("classicCanJoin", false);
                    r.classic_can_queue = j.value("classicCanQueue", false);
                }
                const bool curated = number > 1 && r.max_racers == 8;
                r.browse_catalogue = curated && j.contains("browseCatalogue") && j["browseCatalogue"] == 1;
                if (curated && j.contains("catalogueVersion"))
                    r.selection = OfficialContent::read(j, r.id);
                r.kart_pack = curated && !j.contains("catalogueVersion") && j.contains("roomPolicy") &&
                              j["roomPolicy"] == 1 && string(j, "contentPolicy", 16) == "curated" &&
                              string(j, "activePack", 64) == karts::archive;
                if ((curated && !r.kart_pack && !r.selection) ||
                    (!curated &&
                     (j.contains("catalogueVersion") || (j.contains("activePack") && j["activePack"] != "")))) {
                    r.locked = true;
                    r.can_join = r.can_spectate = false;
                }
                r.region = string(j, "region", 40);
                r.revision = string(j, "romRevision", 16);
                r.track = string(j, "track", 64);
                if (j.contains("medianRttMs") && j.at("medianRttMs").is_number_unsigned()) {
                    const auto rtt = j.at("medianRttMs").get<std::uint64_t>();
                    if (rtt <= 60000)
                        r.median_rtt_ms = static_cast<unsigned>(rtt);
                }
                r.queued = std::min(64U, j.value("queued", 0U));
                r.can_queue = !r.locked && j.value("canQueue", false);
                if (r.classic_next)
                    r.can_join = r.can_queue = false; // Existing spectator slots still belong to the current race.
            }
        }
        if (!r.official && r.phase == "racing" && !s.ui.running_spectators)
            r.can_spectate = false;
        if ((official_only && !r.official) || r.id.empty() || r.racers > 8 || r.max_racers > 8 || r.spectators > 8 ||
            r.max_spectators > 8)
            continue;
        auto found = std::find_if(s.ui.rooms.begin(), s.ui.rooms.end(), [&](const auto& x) { return x.id == r.id; });
        if (found != s.ui.rooms.end())
            *found = std::move(r);
        else if (s.ui.rooms.size() < 1000)
            s.ui.rooms.push_back(std::move(r));
    }
    std::stable_sort(s.ui.rooms.begin(), s.ui.rooms.end(), [](const Room& a, const Room& b) {
        return (a.official ? a.official : 4U) < (b.official ? b.official : 4U);
    });
    if (official_only)
        return;
    s.ui.online = data.value("online", std::uint64_t(0));
    s.ui.revision = data.value("revision", std::uint64_t(0));
    s.ui.count_available = data.contains("online");
}
constexpr auto GridTimeout = std::chrono::seconds(45);
void clear_grid(State& s) {
    s.pending_owner.store(nullptr, std::memory_order_release);
    s.ui.official_grid.reset();
    s.group_ready = false;
    s.grid_timeout = {};
    s.approval = {};
}
bool receive_grid(State& s, const Json& item, Clock::time_point now) {
    if (!s.group_ready || !s.ui.joining || s.watch || s.ui.official_room.empty() || s.joining_id.empty() ||
        s.bootstrap.is_object() || string(item, "id", 80) != s.joining_id ||
        string(item, "room", 32) != s.ui.official_room || !item.contains("players") || !item["players"].is_array() ||
        item["players"].empty() || item["players"].size() > 8 || !item.contains("placing") ||
        !item["placing"].is_boolean() || !item.contains("remaining") || !item["remaining"].is_number_integer() ||
        item["remaining"] < 0 || item["remaining"] > 15000)
        return false;
    OfficialGrid grid;
    grid.id = s.joining_id;
    grid.placing = item["placing"].get<bool>();
    grid.classic_available = !grid.placing && item["remaining"] == 0 && item.value("classicAvailable", false);
    if (s.ui.official_grid && s.ui.official_grid->placing && !grid.placing)
        return false;
    const auto remaining = item["remaining"].get<unsigned>();
    if (remaining)
        grid.deadline = now + std::chrono::milliseconds(remaining);
    unsigned locals = 0;
    for (const auto& player : item["players"]) {
        auto name = string(player, "name", 100);
        if (name.empty() || !player.contains("ready") || !player["ready"].is_boolean() ||
            (player.contains("local") && !player["local"].is_boolean()))
            return false;
        const bool local = player.value("local", false);
        locals += local;
        // Optional display metadata only. An older or malformed badge must not block a seat.
        dkr::platform_badge::Badge badge{};
        if (const auto it = player.find("platform"); it != player.end() && it->is_array() && it->size() == 2) {
            using namespace dkr::platform_badge;
            const auto& app = it->at(0);
            const auto& os = it->at(1);
            if (app.is_number_unsigned() && app >= unsigned(Client::Desktop) && app <= unsigned(Client::Browser) &&
                os.is_number_unsigned() && os <= unsigned(System::SteamDeck))
                badge = {static_cast<System>(os.get<unsigned>()), static_cast<Client>(app.get<unsigned>())};
        }
        grid.players.push_back({std::move(name), player["ready"].get<bool>(), local, badge});
    }
    if (locals != 1)
        return false;
    s.ui.official_grid = std::move(grid);
    s.grid_timeout = now + GridTimeout;
    return true;
}
void retire_join(State& s) {
    clear_grid(s);
    s.karts = {};
    s.ui.official_room.clear();
    s.ui.joining_content.reset();
    s.ui.ready_sent_until = {};
    s.ui.launch_deadline = {};
    std::erase_if(s.outbox, [](const auto& message) {
        const auto type = string(message, "type", 32);
        return type == "join" || type == "resolve" || type == "official_ready";
    });
    if (!s.joining_id.empty() && s.outbox.size() < 64)
        s.outbox.push_back({{"type", "cancel"}, {"id", s.joining_id}});
    s.joining_id.clear();
    s.bootstrap = nullptr;
    s.ui.joining = false;
    crypto_wipe(s.join_key.secret.data(), s.join_key.secret.size());
    s.join_key = {};
    {
        std::lock_guard lock(s.bridge_mutex);
        for (auto& [owner, key] : s.keys)
            crypto_wipe(key.pair.secret.data(), 32);
        s.keys.clear();
    }
}
void run(std::stop_token stop) {
    auto& s = state();
    unsigned generation = ~0U, attempt = 0;
    auto retry = Clock::time_point{}, heartbeat = Clock::time_point{}, renew = Clock::time_point{};
    std::string host_epoch, host_id, last_state, connection_name;
    std::uint64_t host_revision = 0;
    auto changed_at = Clock::time_point{}, social_at = Clock::time_point{};
    std::string social_context;
    std::string retired_host_epoch;
    auto pending_host_until = Clock::time_point{};
    while (!stop.stop_requested()) {
        AccountView account;
        AccountRequest request;
        bool enabled;
        {
            std::lock_guard lock(s.mutex);
            account = s.account;
            request = s.request;
            enabled = s.ui.enabled;
            if (s.retry_now) {
                retry = {};
                s.retry_now = false;
            }
        }
        Account identity;
        if (account)
            identity = account();
        if (identity.generation != generation) {
            close_socket(s);
            generation = identity.generation;
            host_id.clear();
            host_epoch.clear();
            last_state.clear();
            host_revision = 0;
            retry = {};
            std::lock_guard lock(s.mutex);
            retire_join(s);
            s.inbox.clear();
            s.outbox.clear();
            s.ui.error.clear();
            s.update();
        }
        {
            std::lock_guard lock(s.mutex);
            s.ui.signed_in = identity.signed_in;
            s.ui.account_name = identity.name;
            s.ui.account_generation = identity.generation;
            s.update();
        }
        if (!identity.signed_in || !enabled || !request) {
            close_socket(s);
            {
                std::lock_guard lock(s.mutex);
                s.ui.status = identity.signed_in ? "Disconnected from DKR-R Online."
                                                 : "Sign in with Discord to find public lobbies.";
                s.update();
            }
        } else
            try {
                const auto now = Clock::now();
                bool opened;
                {
                    std::lock_guard lock(s.mutex);
                    opened = s.socket && s.socket->isOpen();
                }
                if (!opened && now >= retry) {
                    close_socket(s);
                    auto capabilities = request("GET", "/v1/online/capabilities", Json::object(), s.instance, stop);
                    if (!capabilities.value("enabled", false) || capabilities.value("protocol", 0U) != Protocol) {
                        std::lock_guard lock(s.mutex);
                        s.ui.feature_enabled = false;
                        s.ui.status = "Public lobbies are not enabled on the service yet.";
                        s.update();
                        retry = now + std::chrono::milliseconds(30000 + s.jitter % 1000);
                    } else {
                        auto ticket = request("POST", "/v1/online/ticket", Json::object(), s.instance, stop);
                        const auto credential = string(ticket, "ticket", 64);
                        if (credential.size() != 64)
                            throw std::runtime_error("The directory returned an invalid connection ticket.");
                        rtc::WebSocket::Configuration config;
                        config.protocols = {"dkrr-online-v1", "dkrr-ticket-" + credential};
#ifndef __EMSCRIPTEN__
                        // Only the expanded official-room client accepts a non-driving
                        // coordinator alongside sixteen players and viewers.
                        config.protocols.emplace_back("dkrr-official-grid-v2");
                        config.protocols.emplace_back("dkrr-official-catalogue-v1");
#endif
                        config.caCertificatePemFile = directory_ca_bundle();
                        config.connectionTimeout = std::chrono::seconds(12);
                        config.maxMessageSize = 65536;
                        auto socket = std::make_shared<rtc::WebSocket>(config);
                        const auto channel = ++s.channel;
                        socket->onMessage(
                            [channel, weak = std::weak_ptr<rtc::WebSocket>(socket)](rtc::message_variant message) {
                                if (auto* data = std::get_if<std::string>(&message); data && data->size() <= 65536) {
                                    try {
                                        auto value = Json::parse(*data);
                                        auto& s = state();
                                        bool overflow = false;
                                        {
                                            std::lock_guard lock(s.mutex);
                                            if (channel == s.channel) {
                                                if (s.inbox.size() < 128) {
                                                    s.inbox.push_back(std::move(value));
                                                    s.cv.notify_all();
                                                } else
                                                    overflow = true;
                                            }
                                        }
                                        if (overflow)
                                            if (auto socket = weak.lock())
                                                socket->close();
                                    } catch (...) {
                                    }
                                }
                            });
                        socket->onClosed([channel] {
                            auto& s = state();
                            std::lock_guard lock(s.mutex);
                            if (channel == s.channel) {
                                retire_join(s);
                                s.ui.connected = false;
                                s.ui.running_spectators = false;
                                s.ui.public_listed = false;
                                s.ui.rooms.clear();
                                s.update();
                                s.cv.notify_all();
                            }
                        });
                        socket->onError([channel](std::string) {
                            auto& s = state();
                            std::lock_guard lock(s.mutex);
                            if (channel == s.channel) {
                                s.ui.error = "The directory connection failed. Retrying...";
                                s.update();
                            }
                        });
                        {
                            std::lock_guard lock(s.mutex);
                            s.socket = socket;
                            connection_name = identity.name;
                            s.ui.connection_generation = channel;
                            s.ui.feature_enabled = true;
                            s.ui.running_spectators = false; // Only the authenticated snapshot can enable this.
                            s.ui.social_profiles = capabilities.value("socialProfiles", false);
                            s.ui.host_handover = capabilities.value("hostHandover", false);
                            s.ui.status = "Connecting to DKR-R Online...";
                            s.update();
                        }
                        socket->open("wss://dkr-mod-library-api.ross-macgregorbars.workers.dev/v1/online/connect");
                        retry = now + std::chrono::seconds(15);
                        heartbeat = now;
                        renew = now + std::chrono::seconds(60);
                        host_id.clear();
                        host_epoch.clear();
                        last_state.clear();
                        host_revision = 0;
                    }
                }
                {
                    std::lock_guard lock(s.mutex);
                    opened = s.socket && s.socket->isOpen();
                }
                if (opened) {
                    {
                        std::lock_guard lock(s.mutex);
                        if (std::exchange(s.profile_refresh, false)) {
                            renew = {};
                            social_at = {};
                        }
                        if (s.ui.catalogue.loading && now >= s.catalogue_deadline) {
                            s.pending.erase(s.catalogue_request);
                            s.catalogue_request.clear();
                            s.ui.catalogue.loading = false;
                            s.ui.catalogue.failed = true;
                            s.update();
                        }
                        expire_candidate(s, now);
                    }
                    {
                        std::lock_guard lock(s.mutex);
                        s.ui.connected = true;
                        s.ui.status = "Connected to DKR-R Online.";
                        s.update();
                    }
                    attempt = 0;
                    if (now >= renew) {
                        request("POST", "/v1/online/session", Json::object(), s.instance, stop);
                        renew = now + std::chrono::seconds(60);
                    }
                    if (now >= heartbeat) {
                        send(s, {{"type", "heartbeat"}});
                        heartbeat = now + std::chrono::milliseconds(19000 + (s.jitter + s.serial * 73) % 2000);
                    }
                    std::deque<Json> inbox, outbox;
                    {
                        std::lock_guard lock(s.mutex);
                        inbox.swap(s.inbox);
                        outbox.swap(s.outbox);
                    }
                    for (auto& item : inbox) {
                        const auto type = string(item, "type", 32);
                        if (type == "official_grid") {
                            std::lock_guard lock(s.mutex);
                            if (receive_grid(s, item, Clock::now()))
                                s.update();
                        } else if (type == "official_clock") {
                            std::lock_guard lock(s.mutex);
                            if (!s.ui.official_room.empty() && string(item, "room", 32) == s.ui.official_room) {
                                const unsigned ms = item.value("remaining", 0U);
                                s.ui.launch_deadline = ms && ms <= 15000U ? Clock::now() + std::chrono::milliseconds(ms)
                                                                          : Clock::time_point{};
                                s.update();
                            }
                        } else if (type == "snapshot") {
                            std::string cursor;
                            {
                                std::lock_guard lock(s.mutex);
                                const auto features = item.find("capabilities");
                                s.ui.running_spectators = s.ui.enabled && s.ui.connected && s.ui.signed_in &&
                                                          features != item.end() && features->is_object() &&
                                                          features->contains("runningSpectators") &&
                                                          features->at("runningSpectators").is_boolean() &&
                                                          features->at("runningSpectators").get<bool>();
                                append_rooms(s, item, true);
                                cursor = string(item, "nextCursor", 80);
                                s.update();
                            }
                            if (!cursor.empty())
                                send(s, {{"type", "list"}, {"cursor", cursor}});
                        } else if (type == "delta") {
                            std::lock_guard lock(s.mutex);
                            if (item.value("revision", std::uint64_t(0)) >= s.ui.revision) {
                                if (item.contains("upsert"))
                                    append_rooms(s,
                                                 {{"rooms", item["upsert"]},
                                                  {"online", item.value("online", std::uint64_t(0))},
                                                  {"revision", item.value("revision", std::uint64_t(0))}},
                                                 false);
                                if (item.contains("remove") && item["remove"].is_array() &&
                                    item["remove"].size() <= 50) {
                                    for (const auto& id : item["remove"])
                                        if (id.is_string())
                                            std::erase_if(s.ui.rooms, [&](const auto& room) {
                                                return room.id == id.get<std::string>();
                                            });
                                }
                                s.update();
                            }
                        } else if (type == "result") {
                            std::string operation, join_request, social_request;
                            {
                                std::lock_guard lock(s.mutex);
                                const auto id = string(item, "request", 80);
                                const auto found = s.pending.find(id);
                                if (found == s.pending.end())
                                    continue;
                                operation = found->second;
                                s.pending.erase(found);
                                if (operation == "official_candidate" || operation == "official_confirm") {
                                    finish_candidate(s, id, item, Clock::now());
                                    continue;
                                }
                                if (operation == "official_catalogue") {
                                    auto& page = s.ui.catalogue;
                                    if (s.catalogue_request == id && page.loading) {
                                        s.catalogue_request.clear();
                                        page.loading = false;
                                        page.failed = item.find("ok") == item.end() || item["ok"] != true ||
                                                      !item.contains("data") || !read_catalogue(page, item["data"]);
                                        s.update();
                                    }
                                    continue;
                                }
                                if (auto found = s.join_requests.find(id); found != s.join_requests.end()) {
                                    join_request = found->second;
                                    s.join_requests.erase(found);
                                }
                                if (auto found = s.social_requests.find(id); found != s.social_requests.end()) {
                                    social_request = found->second;
                                    s.social_requests.erase(found);
                                }
                            }
                            if (operation == "transfer_prepare" || operation == "transfer_accept" ||
                                operation == "transfer_commit") {
                                const auto data = item.value("data", Json::object());
                                std::lock_guard lock(s.bridge_mutex);
                                for (auto& [owner, bridge] : s.bridges) {
                                    std::lock_guard own(bridge->mutex);
                                    if (bridge->commands.size() < 32)
                                        bridge->commands.push_back({{"type", "host_transfer_result"},
                                                                    {"operation", operation},
                                                                    {"ok", item.value("ok", false)},
                                                                    {"data", data},
                                                                    {"error", item.value("error", Json::object())}});
                                }
                                if (operation == "transfer_commit" && item.value("ok", false)) {
                                    retired_host_epoch = string(data, "epoch", 80);
                                    host_id.clear();
                                    host_epoch.clear();
                                    last_state.clear();
                                    host_revision = 0;
                                }
                                continue;
                            }
                            if (operation == "social") {
                                std::vector<SocialMember> members;
                                const auto data = item.value("data", Json::object());
                                if (item.value("ok", false) && data.is_object() && data.contains("members") &&
                                    data["members"].is_array() && data["members"].size() <= 16) {
                                    for (const auto& row : data["members"]) {
                                        SocialMember member{string(row, "sender", 20), string(row, "publicKey", 64),
                                                            string(row, "identity", 13), string(row, "friendCode", 100),
                                                            string(row, "avatar", 180)};
                                        if (!member.sender.empty() &&
                                            dkr::profile::bridge::verify(member.public_key, member.identity,
                                                                         member.friend_code) &&
                                            dkr::profile::shared_avatar(member.avatar))
                                            members.push_back(std::move(member));
                                    }
                                }
                                std::lock_guard lock(s.mutex);
                                if (social_request == social_context) {
                                    s.ui.members = std::move(members);
                                    s.update();
                                }
                                continue; // Optional social metadata cannot fail or reconnect native play.
                            }
                            if (!item.value("ok", false)) {
                                const auto error = item.value("error", Json::object());
                                std::lock_guard lock(s.mutex);
                                if (operation == "official_ready" &&
                                    (!s.ui.official_grid || s.ui.official_grid->placing ||
                                     join_request != s.joining_id))
                                    continue;
                                s.ui.error = string(error, "message", 256);
                                if (s.ui.joining && (operation == "join" || operation == "resolve") &&
                                    join_request == secure::encode_key(s.join_key.public_key))
                                    retire_join(s);
                                s.ui.updating = false;
                                s.update();
                                if (string(error, "code") == "revision") {
                                    const auto current = error.value("current", Json::object());
                                    last_state.clear();
                                    host_revision = current.value("revision", std::uint64_t(0));
                                    host_id = string(current, "id", 80);
                                    host_epoch = string(current, "epoch", 80);
                                }
                            } else if (item.contains("data")) {
                                const auto& data = item["data"];
                                if (data.contains("rooms")) {
                                    std::string cursor;
                                    {
                                        std::lock_guard lock(s.mutex);
                                        append_rooms(s, data, false, operation == "official_list");
                                        if (operation != "official_list")
                                            cursor = string(data, "nextCursor", 80);
                                        s.update();
                                    }
                                    if (!cursor.empty())
                                        send(s, {{"type", "list"}, {"cursor", cursor}});
                                }
                                if (data.contains("online")) {
                                    std::lock_guard lock(s.mutex);
                                    s.ui.online = data.value("online", std::uint64_t(0));
                                    s.ui.count_available = true;
                                    s.update();
                                }
                                if (data.contains("visibility")) {
                                    host_id = string(data, "id", 80);
                                    host_epoch = string(data, "epoch", 80);
                                    host_revision = data.value("revision", std::uint64_t(0));
                                    std::lock_guard lock(s.mutex);
                                    s.ui.public_listed = string(data, "visibility") == "public";
                                    s.ui.updating = false;
                                    s.update();
                                }
                                if (string(data, "status") == "contacting_host") {
                                    std::lock_guard lock(s.mutex);
                                    if (s.ui.joining && join_request == secure::encode_key(s.join_key.public_key)) {
                                        s.joining_id = string(data, "id", 80);
                                        if (!s.joining_id.empty() && !s.ui.official_grid)
                                            s.grid_timeout = {}; // The coordinator now owns queue and placement timing.
                                    } else if (s.outbox.size() < 64)
                                        s.outbox.push_back({{"type", "cancel"}, {"id", string(data, "id", 80)}});
                                }
                            }
                        } else if (type == "host_transferred") {
                            host_id = string(item, "id", 80);
                            host_epoch = string(item, "epoch", 80);
                            host_revision = item.value("revision", std::uint64_t(0));
                            last_state.clear();
                            pending_host_until = now + std::chrono::seconds(120);
                            {
                                std::lock_guard lock(s.mutex);
                                s.ui.public_desired = string(item, "visibility") == "public" && !s.ui.hidden;
                                s.update();
                            }
                        } else if (type == "intent" || type == "revoke") {
                            std::lock_guard lock(s.bridge_mutex);
                            for (auto& [owner, bridge] : s.bridges) {
                                std::lock_guard own(bridge->mutex);
                                if (bridge->state.value("host", false) && bridge->commands.size() < 32)
                                    bridge->commands.push_back(item);
                            }
                        } else if (type == "bootstrap") {
                            std::lock_guard lock(s.mutex);
                            if (s.ui.joining && string(item, "key", 80) == secure::encode_key(s.join_key.public_key) &&
                                !s.joining_id.empty() && string(item, "id", 80) == s.joining_id) {
                                s.bootstrap = std::move(item);
                                s.grid_timeout = {};
                                if (s.ui.official_grid) {
                                    s.ui.official_grid->placing = true;
                                    s.update();
                                }
                            }
                        } else if (type == "join_cancelled") {
                            std::lock_guard lock(s.mutex);
                            if (string(item, "id", 80) == s.joining_id) {
                                s.ui.error = string(item, "message", 256);
                                retire_join(s);
                                s.update();
                            }
                        } else if (type == "join_consumed") {
                            std::lock_guard lock(s.mutex);
                            if (string(item, "id", 80) == s.joining_id)
                                s.joining_id.clear();
                        }
                    }
                    for (auto& item : outbox)
                        send(s, std::move(item));
                    Json host, member;
                    std::vector<Json> responses;
                    {
                        std::lock_guard lock(s.bridge_mutex);
                        for (auto& [owner, bridge] : s.bridges) {
                            std::lock_guard own(bridge->mutex);
                            if (bridge->state.value("host", false))
                                host = bridge->state;
                            if (bridge->state.value("socialMember", false))
                                member = bridge->state;
                            for (auto& response : bridge->responses)
                                responses.push_back(std::move(response));
                            bridge->responses.clear();
                        }
                    }
                    for (auto& response : responses)
                        send(s, std::move(response));
                    const auto social_code = string(host.is_object() ? host : member, "code", 5);
                    const auto social_sender =
                        string(host.is_object() ? host : member, host.is_object() ? "socialHost" : "sender", 20);
                    const auto context = social_code.size() == 5 && !social_sender.empty()
                                             ? social_code + ":" + social_sender
                                             : std::string{};
                    if (context != social_context) {
                        social_context = context;
                        social_at = {};
                        std::lock_guard lock(s.mutex);
                        s.ui.members.clear();
                        s.update();
                    }
                    bool social_enabled = false, social_pending = false;
                    {
                        std::lock_guard lock(s.mutex);
                        social_enabled = s.ui.social_profiles;
                        social_pending = std::any_of(s.pending.begin(), s.pending.end(),
                                                     [](const auto& p) { return p.second == "social"; });
                    }
                    if (social_enabled && !social_context.empty() && !social_pending && now >= social_at) {
                        send(s, {{"type", "social"}, {"code", social_code}, {"sender", social_sender}});
                        social_at = now + std::chrono::seconds(5);
                    }
                    if (!host.is_null()) {
                        pending_host_until = {};
                        host.erase("host");
                        const auto epoch = string(host, "epoch", 80), serialized = host.dump();
                        bool updating;
                        {
                            std::lock_guard lock(s.mutex);
                            updating = std::any_of(s.pending.begin(), s.pending.end(),
                                                   [](const auto& p) { return p.second == "room"; });
                        }
                        if (epoch != retired_host_epoch && !updating && serialized != last_state && now >= changed_at) {
                            send(s, {{"type", "room"},
                                     {"revision", epoch == host_epoch ? host_revision : 0},
                                     {"state", host}});
                            last_state = serialized;
                            changed_at = now + std::chrono::seconds(2);
                            std::lock_guard lock(s.mutex);
                            s.ui.updating = true;
                            s.update();
                        }
                    } else if (!host_id.empty() && now >= pending_host_until) {
                        send(s, {{"type", "close"}});
                        host_id.clear();
                        host_epoch.clear();
                        last_state.clear();
                        host_revision = 0;
                        std::lock_guard lock(s.mutex);
                        s.ui.public_listed = false;
                        s.ui.updating = false;
                        s.update();
                    }
                    bool joining;
                    {
                        std::lock_guard lock(s.mutex);
                        if (s.ui.joining && s.grid_timeout != Clock::time_point{} && now >= s.grid_timeout) {
                            retire_join(s);
                            s.ui.error = "The official lobby stopped responding. Please join again.";
                            s.update();
                        }
                        joining = s.ui.joining || !s.joining_id.empty();
                    }
                    if (dkr::profile::refresh_idle_name(connection_name, identity.name, host.is_object(),
                                                        member.is_object(), joining)) {
                        close_socket(s);
                        retry = {};
                    }
                }
            } catch (const std::exception&) {
                close_socket(s);
                retry = Clock::now() + std::chrono::seconds(std::min(30U, 1U << std::min(++attempt, 5U))) +
                        std::chrono::milliseconds((s.jitter + s.serial * 73) % 500);
                std::lock_guard lock(s.mutex);
                retire_join(s);
                s.ui.error = "The online directory is unavailable. Reconnecting...";
                s.ui.status = "Reconnecting to DKR-R Online...";
                s.update();
            }
        std::unique_lock lock(s.mutex);
        s.cv.wait_for(lock, stop, std::chrono::milliseconds(100), [] { return false; });
    }
    close_socket(s);
}
} // namespace
void bind_account(AccountView account, AccountRequest request) {
    auto& s = state();
    std::lock_guard lock(s.mutex);
    s.account = std::move(account);
    s.request = std::move(request);
}
void configure(const std::filesystem::path& root) {
    auto& s = state();
    std::lock_guard lock(s.mutex);
    if (s.configured)
        return;
    s.configured = true;
    s.root = root;
    try {
        std::ifstream file(root / "online-directory.json");
        Json prefs;
        file >> prefs;
        s.ui.enabled = prefs.value("enabled", true);
    } catch (...) {
    }
    s.update();
    s.worker = std::jthread(run);
}
void shutdown_account() {
    auto& s = state();
    s.worker.request_stop();
    s.cv.notify_all();
    if (s.worker.joinable())
        s.worker.join();
    std::lock_guard lock(s.mutex);
    s.account = {};
    s.request = {};
}
std::shared_ptr<const View> view() {
    return state().published.load();
}
void connect(bool enabled) {
    auto& s = state();
    std::lock_guard lock(s.mutex);
    s.ui.enabled = enabled;
    s.ui.error.clear();
    s.retry_now = enabled;
    if (!enabled) {
        s.ui.running_spectators = false;
        retire_join(s);
    }
    s.update();
    s.cv.notify_all();
    try {
        std::ofstream file(s.root / "online-directory.json", std::ios::trunc);
        file << Json{{"enabled", enabled}}.dump();
    } catch (...) {
    }
}
void refresh_profile() {
    auto& s = state();
    std::lock_guard lock(s.mutex);
    s.profile_refresh = true;
    s.cv.notify_all();
}
void visibility(bool value) {
    auto& s = state();
    std::lock_guard lock(s.mutex);
    s.ui.public_desired = value;
    s.ui.updating = s.ui.connected;
    s.update();
    s.cv.notify_all();
}
void hidden(bool value) {
    auto& s = state();
    std::lock_guard lock(s.mutex);
    if (s.ui.hidden != value) {
        s.ui.hidden = value;
        if (value)
            s.ui.public_desired = false;
        s.update();
        s.cv.notify_all();
    }
}
void compatibility(std::string value) {
    auto& s = state();
    std::lock_guard lock(s.mutex);
    s.compatible = std::move(value);
}
std::string compatibility() {
    auto& s = state();
    std::lock_guard lock(s.mutex);
    return s.compatible;
}
void request_join(std::string room, std::string code, bool watch, std::string friend_admission,
                  std::string official_revision, std::optional<bool> keep_reviewed_karts,
                  std::optional<OfficialContent> selection) {
    auto& s = state();
    std::lock_guard lock(s.mutex);
    if (!s.ui.connected || !s.ui.signed_in) {
        s.ui.error = "Sign in with Discord and connect to DKR-R Online first.";
        s.update();
        return;
    }
    if (s.ui.joining) {
        s.ui.error = "Cancel the current join before choosing another lobby.";
        s.update();
        return;
    }
    const bool curated = code.empty() && (room == "official-2" || room == "official-3");
    const auto digest = karts::manifest(room, official_revision);
    if (selection && (!curated || keep_reviewed_karts || selection->revision != official_revision ||
                      std::none_of(s.ui.rooms.begin(), s.ui.rooms.end(), [&](const Room& entry) {
                          return entry.id == room && entry.official && entry.selection == selection && !entry.locked &&
                                 !entry.classic_waiting && entry.compatibility == s.compatible &&
                                 (watch ? entry.can_spectate && entry.phase == "racing"
                                        : entry.can_join && entry.phase == "waiting");
                      }))) {
        s.ui.error = "The lobby selection changed. Refresh and review the new selection.";
        s.update();
        return;
    }
    if (curated && !selection &&
        (!keep_reviewed_karts.has_value() || digest.empty() ||
         std::none_of(s.ui.rooms.begin(), s.ui.rooms.end(), [&](const Room& entry) {
             return entry.id == room && entry.official && entry.kart_pack && !entry.locked && !entry.classic_waiting &&
                    entry.compatibility == s.compatible &&
                    (entry.revision.empty() || entry.revision == official_revision) &&
                    (watch ? entry.can_spectate && entry.phase == "racing" : entry.can_join || entry.can_queue);
         }))) {
        s.ui.error = "The lobby's kart pack changed. Refresh the lobby list before joining.";
        s.update();
        return;
    }
    if (!s.joining_id.empty())
        retire_join(s);
    clear_grid(s);
    s.karts = {};
    clear_candidate(s);
    s.ui.joining_content = selection;
    if (curated && !selection)
        s.karts = {digest, *keep_reviewed_karts, nullptr, s.ui.connection_generation, s.ui.account_generation};
    s.join_key = secure::generate_key_pair();
    s.ui.official_room = official_revision.empty() ? std::string{} : room;
    // Direct joins skip the old grid. Bound the initial acknowledgement wait
    // even when no grid message arrives. Never expire an acknowledged queue.
    if (!s.ui.official_room.empty())
        s.grid_timeout = Clock::now() + GridTimeout;
    s.ui.ready_sent_until = {};
    s.ui.launch_deadline = {};
    s.watch = watch;
    s.joining_id.clear();
    s.bootstrap = nullptr;
    s.ui.joining = true;
    s.ui.error.clear();
    Json message = {{"type", code.empty() ? "join" : "resolve"},
                    {"room", room},
                    {"code", code},
                    {"role", watch ? "spectator" : "racer"},
                    {"key", secure::encode_key(s.join_key.public_key)},
                    {"compatibility", s.compatible},
                    {"friendAdmission", friend_admission}};
    if (!official_revision.empty()) {
        message["romRevision"] = std::move(official_revision);
        if (selection) {
            selection->bind(message);
        } else if (code.empty() && (room == "official-2" || room == "official-3")) {
            for (const auto& entry : s.ui.rooms) {
                if (entry.id == room && entry.official && entry.kart_pack && !entry.locked) {
                    message["roomPolicy"] = 1;
                    message["activePack"] = std::string(karts::archive);
                    message["intent"] = "selected";
                    break;
                }
            }
        }
        if (watch && code.empty() && (room == "official-1" || room == "official-2" || room == "official-3"))
            message["viewerProtocol"] = 1;
        s.group_ready =
            !watch && code.empty() && (room == "official-1" || room == "official-2" || room == "official-3");
        if (s.group_ready) {
            message["groupReady"] = true;
            message["gridOS"] = unsigned(dkr::platform_badge::native().system);
        }
    }
    if (s.outbox.size() < 64)
        s.outbox.push_back(std::move(message));
    else {
        retire_join(s);
        s.ui.error = "The directory is busy. Try again in a moment.";
    }
    s.update();
    s.cv.notify_all();
}
void official_ready(const std::string& grid, bool ready) {
    auto& s = state();
    std::lock_guard lock(s.mutex);
    if (!s.ui.connected || !s.ui.signed_in || !s.ui.joining || !s.ui.official_grid || s.ui.official_grid->placing ||
        grid.empty() || s.joining_id != grid || s.bootstrap.is_object())
        return;
    if (s.outbox.size() >= 64) {
        s.ui.error = "The directory is busy. Try again in a moment.";
    } else {
        s.ui.error.clear();
        s.outbox.push_back({{"type", "official_ready"}, {"id", grid}, {"ready", ready}});
    }
    s.update();
    s.cv.notify_all();
}
bool request_catalogue(std::string room, std::string revision, bool more) {
    auto& s = state();
    std::lock_guard lock(s.mutex);
    auto& page = s.ui.catalogue;
    if (!s.ui.connected || !s.ui.enabled || !s.ui.signed_in || s.ui.joining || page.loading || s.outbox.size() >= 64 ||
        (room != "official-2" && room != "official-3") || (revision != "us.v77" && revision != "us.v80") ||
        (more && (room != page.room || revision != page.revision || page.cursor.empty())))
        return false;
    clear_candidate(s);
    if (!more)
        page = {};
    page.room = room;
    page.revision = revision;
    page.loading = true;
    page.failed = false;
    page.choices.clear();
    s.catalogue_deadline = Clock::now() + std::chrono::seconds(8);
    s.outbox.push_back({{"type", "official_catalogue"},
                        {"room", room},
                        {"revision", revision},
                        {"catalogueVersion", 1},
                        {"cursor", page.cursor}});
    s.update();
    s.cv.notify_all();
    return true;
}
static bool queue_candidate(const View& offer, const std::string& choice_key, CandidateCheck step) {
#ifdef __EMSCRIPTEN__
    return false;
#else
    auto& s = state();
    std::lock_guard lock(s.mutex);
    auto& page = s.ui.catalogue;
    const auto* choice = candidate_choice(s.ui, choice_key);
    const auto* displayed = candidate_choice(offer, choice_key);
    if (!choice || !displayed || *displayed != *choice || candidate_pending(page.check) || s.outbox.size() >= 64 ||
        offer.account_generation != s.ui.account_generation ||
        offer.connection_generation != s.ui.connection_generation || offer.catalogue.room != page.room ||
        offer.catalogue.revision != page.revision)
        return false;
    const bool confirm = step == CandidateCheck::Confirming;
    const auto now = Clock::now();
    if (step != CandidateCheck::Pending &&
        (page.check != (confirm ? CandidateCheck::Reviewed : CandidateCheck::Available) ||
         offer.catalogue.check != page.check || page.checked_key != choice_key ||
         offer.catalogue.checked_key != choice_key || !candidate_room_current(s) || now >= s.candidate_deadline))
        return false;
    if (confirm && (!s.review || s.review->token.empty() || !page.review_generation ||
                    offer.catalogue.review_generation != page.review_generation))
        return false;
    Json items = Json::array();
    for (const auto& item : choice->items)
        items.push_back({{"id", item.id}, {"version", item.version}, {"kind", item.kind}});
    Json message = {{"type", "official_candidate"}, {"room", page.room},       {"revision", page.revision},
                    {"catalogueVersion", 1},        {"choiceKey", choice_key}, {"items", std::move(items)}};
    // v1 confirmations were informational. A room change needs the explicit
    // Apply to lobby prompt on both the review and the confirmation request.
    if (step != CandidateCheck::Pending)
        message["confirmationVersion"] = 2;
    if (confirm) {
        message["type"] = "official_confirm";
        message["reviewId"] = s.review->token;
        message["downloadBytes"] = choice->bytes;
        message["confirm"] = true;
    }
    if (message.dump().size() > 16000)
        return false;
    const auto room =
        std::find_if(s.ui.rooms.begin(), s.ui.rooms.end(), [&](const Room& r) { return r.id == page.room; });
    if (room == s.ui.rooms.end() || room->compatibility != s.compatible ||
        std::none_of(offer.rooms.begin(), offer.rooms.end(), [&](const Room& r) {
            return r.id == room->id && r.selection == room->selection && r.compatibility == room->compatibility;
        }))
        return false;
    s.candidate_content = room->selection;
    if (!confirm) {
        s.review.reset();
        page.review_generation = 0;
        page.review_deadline = {};
        s.candidate_deadline = now + std::chrono::seconds(8);
        if (step == CandidateCheck::Reviewing)
            s.review = State::Review{
                *choice, page.room, page.revision, {}, s.ui.connection_generation, s.ui.account_generation};
    }
    page.check = step;
    page.checked_key = choice_key;
    s.outbox.push_back(std::move(message));
    s.update();
    s.cv.notify_all();
    return true;
#endif
}
bool request_candidate(const View& offer, const std::string& key) {
    return queue_candidate(offer, key, CandidateCheck::Pending);
}
bool review_candidate(const View& offer, const std::string& key) {
    return queue_candidate(offer, key, CandidateCheck::Reviewing);
}
bool confirm_candidate(const View& offer, const std::string& key) {
    return queue_candidate(offer, key, CandidateCheck::Confirming);
}
void refresh_official_rooms() {
    auto& s = state();
    std::lock_guard lock(s.mutex);
    if (!s.ui.connected || !s.ui.enabled || !s.ui.signed_in || s.ui.joining || s.outbox.size() >= 64 ||
        std::any_of(s.pending.begin(), s.pending.end(), [](const auto& p) { return p.second == "official_list"; }))
        return;
    s.outbox.push_back({{"type", "list"}});
    s.cv.notify_all();
}
bool take_classic_handoff(const View& offer, unsigned number) {
    auto& s = state();
    std::lock_guard lock(s.mutex);
    // A render snapshot may outlive a cancellation, account switch or the start of placement.
    if (!s.ui.connected || !s.ui.enabled || !s.ui.signed_in || !s.ui.joining || !s.group_ready || s.watch ||
        s.ui.connection_generation != offer.connection_generation ||
        s.ui.account_generation != offer.account_generation || !offer.official_grid || !s.ui.official_grid ||
        !s.ui.official_grid->classic_available || s.ui.official_grid->placing || s.bootstrap.is_object() ||
        s.joining_id != offer.official_grid->id || s.ui.official_room != offer.official_room || number < 1 ||
        number > 3 || s.ui.official_room != "official-" + std::to_string(number))
        return false;
    retire_join(s);
    s.update();
    s.cv.notify_all();
    return true;
}
void cancel_join() {
    auto& s = state();
    std::lock_guard lock(s.mutex);
    if (s.ui.official_grid && s.ui.official_grid->placing)
        return;
    retire_join(s);
    s.update();
    s.cv.notify_all();
}
std::shared_ptr<Bridge> bridge(const void* owner) {
    auto& s = state();
    std::lock_guard lock(s.bridge_mutex);
    auto& b = s.bridges[owner];
    if (!b)
        b = std::make_shared<Bridge>();
    return b;
}
void forget(const void* owner) {
    auto& s = state();
    {
        std::lock_guard lock(s.mutex);
        if (official_ready_pending(owner))
            clear_grid(s);
        if (s.karts.owner == owner)
            s.karts = {};
    }
    std::lock_guard lock(s.bridge_mutex);
    s.bridges.erase(owner);
    auto key = s.keys.find(owner);
    if (key != s.keys.end()) {
        crypto_wipe(key->second.pair.secret.data(), 32);
        s.keys.erase(key);
    }
}
void publish(const void* owner, Json value) {
    auto b = bridge(owner);
    std::lock_guard lock(b->mutex);
    b->state = std::move(value);
}
std::vector<Json> commands(const void* owner) {
    auto b = bridge(owner);
    std::lock_guard lock(b->mutex);
    std::vector<Json> result;
    result.swap(b->commands);
    return result;
}
int hosting_mode(const void* owner) {
    auto b = bridge(owner);
    std::lock_guard lock(b->mutex);
    return b->state.value("host", false) ? 2 : b->state.value("legacyHost", false) ? 1 : 0;
}
void respond(const void* owner, Json value) {
    auto b = bridge(owner);
    std::lock_guard lock(b->mutex);
    if (b->responses.size() < 64)
        b->responses.push_back(std::move(value));
}
bool take_bootstrap(const void* owner, Bootstrap& out) {
    auto& s = state();
    std::lock_guard lock(s.mutex);
    if (!s.bootstrap.is_object())
        return false;
    const auto code = string(s.bootstrap, "code", 5), admission = string(s.bootstrap, "admission", 80);
    if (code.size() != 5 || !secure::decode_key(admission, out.admission)) {
        retire_join(s);
        s.update();
        return false;
    }
    out.code = code;
    out.watch = s.watch;
    if (!s.karts.digest.empty())
        s.karts.owner = owner;
    const bool ready = s.group_ready && !s.watch && s.bootstrap.contains("preReady") &&
                       s.bootstrap["preReady"] == true && s.ui.connected && s.ui.signed_in;
    clear_grid(s);
    if (ready) {
        s.approval = {s.join_key.public_key, s.ui.connection_generation, s.ui.account_generation};
        s.pending_owner.store(owner, std::memory_order_release);
    }
    {
        std::lock_guard lock(s.bridge_mutex);
        s.keys[owner] = {s.join_key, out.admission};
    }
    crypto_wipe(s.join_key.secret.data(), 32);
    s.join_key = {};
    s.bootstrap = nullptr;
    s.ui.joining = false;
    s.update();
    return true;
}
std::optional<bool> take_kart_consent(const void* owner, const std::string& offer) {
    auto& s = state();
    std::lock_guard lock(s.mutex);
    if (!owner || s.karts.owner != owner)
        return {};
    const auto approval = s.karts;
    s.karts = {};
    if (!s.ui.connected || !s.ui.signed_in || approval.channel != s.channel ||
        approval.account != s.ui.account_generation || approval.digest.empty() || approval.digest != offer)
        return {};
    return approval.keep;
}
bool official_ready_pending(const void* owner) {
    // The network pump checks this frequently. Do not load a directory
    // snapshot or acquire its mutex until the specific client has a vote.
    return owner && state().pending_owner.load(std::memory_order_acquire) == owner;
}
bool take_official_ready(const void* owner, const secure::Key& client) {
    auto& s = state();
    std::lock_guard lock(s.mutex);
    if (!official_ready_pending(owner))
        return false;
    const bool ready = s.ui.connected && s.ui.signed_in && !s.ui.official_room.empty() && client == s.approval.client &&
                       s.approval.account == s.ui.account_generation &&
                       s.approval.channel == s.ui.connection_generation && s.approval.channel == s.channel;
    clear_grid(s);
    if (ready) {
        s.ui.ready_sent_until = Clock::now() + std::chrono::seconds(4);
        s.update();
    }
    return ready;
}
secure::KeyPair client_key(const void* owner) {
    auto& s = state();
    std::lock_guard lock(s.bridge_mutex);
    auto found = s.keys.find(owner);
    if (found == s.keys.end())
        return secure::generate_key_pair();
    auto result = found->second.pair;
    crypto_wipe(found->second.pair.secret.data(), 32);
    s.keys.erase(found);
    return result;
}
bool bypass_code_resolution(const void* owner, const secure::Key& admission) {
    auto& s = state();
    std::lock_guard lock(s.bridge_mutex);
    auto found = s.keys.find(owner);
    return found != s.keys.end() && found->second.admission == admission;
}
bool begin_code_join(const void* owner, std::string code, std::string, const secure::Key& admission, bool watch) {
    auto v = view();
    if (!v->feature_enabled || bypass_code_resolution(owner, admission))
        return false;
    request_join({}, std::move(code), watch,
                 admission == secure::Key{} ? std::string{} : secure::encode_key(admission));
    return true;
}
} // namespace dkr::online
