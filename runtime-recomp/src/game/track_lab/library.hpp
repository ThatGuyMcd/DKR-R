#pragma once
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <json/json.hpp>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace dkr::store {
namespace laboratory {
using Json = nlohmann::json;
using Clock = std::chrono::steady_clock;
using Wall = std::chrono::system_clock;
constexpr auto access_window = std::chrono::seconds(120);
constexpr auto refresh_after = std::chrono::seconds(60);
constexpr auto retry_after = std::chrono::seconds(20);
constexpr std::uint64_t upload_limit = 32ULL * 1024 * 1024;
inline Wall::time_point session_limit(const Json& login) {
    auto it = login.find("absoluteExpiresAt");
    if (it == login.end())
        return Wall::time_point::max();
    if (!it->is_number_integer())
        return {};
    const auto epoch = it->get<std::int64_t>();
    if (epoch <= 0 || epoch > std::chrono::duration_cast<std::chrono::seconds>(Wall::duration::max()).count())
        return {};
    return Wall::time_point{std::chrono::seconds(epoch)};
}

inline bool identifier(std::string_view id) {
    return !id.empty() && id.size() <= 160 && std::all_of(id.begin(), id.end(), [](unsigned char c) {
        return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
    });
}
inline bool field(const Json& value, const char* key, std::string_view expected) {
    const auto entry = value.find(key);
    return entry != value.end() && entry->is_string() && entry->get_ref<const std::string&>() == expected;
}
inline bool contributor(const Json& user, const std::string& account) {
    return identifier(account) && field(user, "id", account) && field(user, "status", "active") &&
           user.contains("discordLinked") && user["discordLinked"] == true &&
           (field(user, "role", "player") || field(user, "role", "moderator") || field(user, "role", "admin"));
}
inline bool administrator(const Json& user, const std::string& account) {
    return contributor(user, account) && field(user, "role", "admin");
}
inline bool reviewer(const Json& user, const std::string& account) {
    return contributor(user, account) && (field(user, "role", "admin") || field(user, "role", "moderator"));
}
struct Artwork {
    static constexpr int side = 48;
    std::string identity;
    int width{}, height{};
    std::array<std::array<unsigned char, 4>, side * side> pixels{};
};
struct State {
    std::string account;
    std::string verified_role;
    std::uint64_t session{};
    Clock::time_point verified{};
    Wall::time_point verified_wall{};
    Wall::time_point session_limit{Wall::time_point::max()};
    bool busy{};
    std::string status, error;
    std::uint64_t transferred{}, total{};
    std::shared_ptr<const Json> requests;
    std::string receipt, download_request, download_digest;
    std::uint64_t download_revision{};
    std::shared_ptr<const std::vector<Artwork>> artwork;
    std::filesystem::path download_zip;

    bool allowed(const Json& user, Clock::time_point now = Clock::now(), Wall::time_point wall = Wall::now()) const {
        // The wall clock covers platforms whose monotonic clock pauses during sleep.
        return session && now >= verified && now - verified < access_window && wall >= verified_wall &&
               wall - verified_wall < access_window && wall < session_limit && contributor(user, account) &&
               field(user, "role", verified_role);
    }
    bool verify(const Json& current, const Json& fresh, std::string id, std::uint64_t generation,
                Clock::time_point now = Clock::now(), Wall::time_point wall = Wall::now()) {
        if (!generation || !contributor(current, id) || !contributor(fresh, id) || current["role"] != fresh["role"]) {
            *this = {};
            return false;
        }
        if (account != id || session != generation || !field(fresh, "role", verified_role))
            *this = {};
        verified_role = fresh["role"].get<std::string>();
        account = std::move(id);
        session = generation;
        verified = now;
        verified_wall = wall;
        return true;
    }
};
inline bool digest(std::string_view value) {
    return value.size() == 64 && std::all_of(value.begin(), value.end(),
                                             [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}
inline bool valid_listing(const Json& listing) {
    if (!listing.is_object() || !listing.contains("permission") || listing["permission"] != true)
        return false;
    const auto valid = [&](const char* key, size_t max) {
        auto it = listing.find(key);
        if (it == listing.end() || !it->is_string())
            return false;
        const auto& value = it->get_ref<const std::string&>();
        return value.size() <= max && value.find_first_not_of(" \n\t\r") != std::string::npos &&
               value.find('\0') == std::string::npos;
    };
    if (!valid("title", 100) || !valid("description", 1000) || !valid("version", 32) || !valid("credits", 100) ||
        !valid("trackId", 160) || !identifier(listing.at("trackId").get_ref<const std::string&>()))
        return false;
    for (const char* key : {"listingId", "requestId"}) {
        if (listing.contains(key) &&
            (!listing[key].is_string() || !identifier(listing[key].get_ref<const std::string&>())))
            return false;
    }
    return true;
}
inline bool may_act(const Json& item, const std::string& account, std::string_view action) {
    if (!identifier(account) || !item.is_object() || !item.contains("owner") || !item["owner"].is_string() ||
        !identifier(item["owner"].get_ref<const std::string&>()))
        return false;
    const bool own = field(item, "owner", account);
    const bool pending = field(item, "state", "pending"), reviewing = field(item, "state", "reviewing");
    if (own) {
        if (action == "revise")
            return field(item, "state", "changes");
        return action == "withdraw" &&
               (pending || reviewing || field(item, "state", "changes") || field(item, "state", "approved"));
    }
    if (!item.contains("reviewable") || item["reviewable"] != true)
        return false;
    if (action == "claim")
        return pending;
    if (action == "publish")
        return (field(item, "reviewer", account) || (item.contains("publishable") && item["publishable"] == true)) &&
               (field(item, "state", "approved") || field(item, "state", "publishing"));
    if (!field(item, "reviewer", account))
        return false;
    return reviewing && (action == "download" || action == "changes" || action == "reject" || action == "approve");
}
} // namespace laboratory
} // namespace dkr::store
