#pragma once
#include "official_content_offer.hpp"
#include <json/json.hpp>
#include <rtc/rtc.hpp>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <string>
#include <vector>
#include "../netplay/secure_channel.hpp"
#include "../netplay/session_chat/platform.hpp"

namespace dkr::online {
using Json = nlohmann::json;
using Clock = std::chrono::steady_clock;
namespace secure = dkr::runtime::netplay::secure;
inline constexpr unsigned Protocol = 1;
inline constexpr const char* Api = "https://dkr-mod-library-api.ross-macgregorbars.workers.dev";
struct Account {
    bool signed_in = false;
    unsigned generation = 0;
    std::string name;
};
using AccountView = std::function<Account()>;
using AccountRequest = std::function<Json(std::string, std::string, Json, std::string, std::stop_token)>;
void bind_account(AccountView, AccountRequest);
void shutdown_account();
void configure(const std::filesystem::path&);
struct Room {
    std::string id, title, host, compatibility, phase;
    unsigned racers = 0, max_racers = 0, spectators = 0, max_spectators = 0;
    bool locked = false, can_join = false, can_spectate = false;
    unsigned official = 0, queued = 0;
    bool can_queue = false;
    std::string region, revision, track;
    unsigned median_rtt_ms = 0;
    bool classic_waiting = false, classic_selectable = false, classic_can_join = false, classic_can_queue = false;
    bool classic_next = false;
    unsigned classic_racers = 0, classic_occupied = 0, classic_queued = 0;
    std::string classic_phase, classic_revision;
    bool kart_pack = false;
    bool browse_catalogue = false;
    std::optional<OfficialContent> selection;
};
struct SocialMember {
    std::string sender, public_key, identity, friend_code, avatar;
};
struct OfficialGrid {
    struct Player {
        std::string name;
        bool ready = false, local = false;
        dkr::platform_badge::Badge platform{};
    };
    std::string id;
    std::vector<Player> players;
    Clock::time_point deadline{};
    bool placing = false;
    bool classic_available = false;
};
struct View {
    bool signed_in = false, connected = false, feature_enabled = false, enabled = true, joining = false;
    bool public_desired = false, public_listed = false, updating = false, hidden = false;
    bool running_spectators = false;
    bool count_available = false;
    std::string official_room;
    std::optional<OfficialContent> joining_content;
    std::optional<OfficialGrid> official_grid;
    struct Catalogue {
        struct Entry {
            std::string id, version, kind, title;
            bool operator==(const Entry&) const = default;
        };
        struct Choice {
            std::vector<Entry> items;
            std::uint64_t bytes = 0;
            std::string choice_key;
            bool operator==(const Choice&) const = default;
        };
        // A successful check is informational. Only a listed OfficialContent can be joined.
        enum class Check { None, Pending, Available, Failed, Reviewing, Reviewed, Confirming, Confirmed };
        std::uint64_t review_generation = 0;
        Clock::time_point review_deadline{};
        Check check = Check::None;
        std::string checked_key;
        std::string room, revision, cursor;
        std::vector<Choice> choices;
        bool loading = false, failed = false;
    } catalogue;
    Clock::time_point launch_deadline{};
    Clock::time_point ready_sent_until{};
    std::uint64_t online = 0, revision = 0;
    std::uint64_t connection_generation = 0;
    unsigned account_generation = 0;
    std::string account_name, status = "Sign in with Discord to find public lobbies.", error;
    std::vector<Room> rooms;
    std::vector<SocialMember> members;
    bool social_profiles = false;
    bool host_handover = false;
};
std::shared_ptr<const View> view();
void connect(bool enabled);
void refresh_profile();
void visibility(bool make_public);
void hidden(bool value);
void request_join(std::string room, std::string code, bool watch, std::string friend_admission = {},
                  std::string official_revision = {}, std::optional<bool> keep_reviewed_karts = {},
                  std::optional<OfficialContent> selection = {});
void cancel_join();
void refresh_official_rooms();
bool request_catalogue(std::string room, std::string revision, bool more = false);
bool request_candidate(const View& offer, const std::string& choice_key);
bool review_candidate(const View& offer, const std::string& choice_key);
bool confirm_candidate(const View& offer, const std::string& choice_key);
bool take_classic_handoff(const View& offer, unsigned number);
void official_ready(const std::string& grid, bool ready);
bool official_ready_pending(const void* owner);
bool take_official_ready(const void* owner, const secure::Key& client);
std::optional<bool> take_kart_consent(const void* owner, const std::string& offer);
struct Bootstrap {
    std::string code;
    secure::Key admission{};
    bool watch = false;
};
bool take_bootstrap(const void* owner, Bootstrap&);

// Native owner bridge: no socket callbacks acquire DirectSession or PartyLink.
struct Bridge {
    std::mutex mutex;
    Json state = Json::object();
    std::vector<Json> commands, responses;
};
std::shared_ptr<Bridge> bridge(const void*);
void forget(const void*);
void publish(const void*, Json state);
std::vector<Json> commands(const void*);
int hosting_mode(const void*); // 0 preparing/inactive, 1 retained legacy room, 2 directory-backed.
void respond(const void*, Json response);
secure::KeyPair client_key(const void*);
bool bypass_code_resolution(const void*, const secure::Key&);
bool begin_code_join(const void*, std::string code, std::string name, const secure::Key& admission, bool watch);
std::string compatibility();
void compatibility(std::string value);
} // namespace dkr::online
