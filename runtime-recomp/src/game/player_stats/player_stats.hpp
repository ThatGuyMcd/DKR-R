#pragma once
#include <json/json.hpp>
#include <memory>
#include <utility>
#include <cstdint>
#include <mutex>
#include <string>

namespace dkr::play_stats {
using Data = nlohmann::json;
struct Screen {
    std::string account, status, device;
    Data local = Data::object(), remote = Data::object();
    bool busy = false;
};
enum class Change { none, refresh, track, sync, share, platform, review };
struct Choices {
    bool track = false, sync = false, share = false, platform = false;
    std::string account;
    std::int64_t revision = 0;
};
inline bool needs_review(const Screen& page) {
    return !page.account.empty() && page.local.contains("prefs") && !page.local.value("reviewedSharing", false);
}
struct Panel {
    std::mutex mutex;
    std::shared_ptr<const Screen> screen = std::make_shared<Screen>();
    Change requested = Change::none;
    Choices choices;
    bool review(const Screen& from, const Choices& value) {
        std::lock_guard lock(mutex);
        if (screen->busy || &from != screen.get() || value.account != from.account || !needs_review(from) ||
            value.revision != from.local.at("prefs").value("rev", std::int64_t{}) ||
            !from.remote.contains("activity") || requested != Change::none)
            return false;
        choices = value;
        requested = Change::review;
        return true;
    }
    std::shared_ptr<const Screen> view() {
        std::lock_guard lock(mutex);
        return screen;
    }
    void show(const Screen& value) {
        auto next = std::make_shared<Screen>(value);
        std::lock_guard lock(mutex);
        screen = std::move(next);
    }
    void request(const Screen& from, Change action) {
        std::lock_guard lock(mutex);
        if (!screen->busy && &from == screen.get() && requested != Change::review)
            requested = action;
    }
    Change take(Choices* out = nullptr) {
        std::lock_guard lock(mutex);
        if (out)
            *out = choices;
        choices = {};
        return std::exchange(requested, Change::none);
    }
};
// Lifetime spans the store worker shutdown registered at process exit.
inline Panel panel;
inline Data empty_totals() {
    return {{"offline", 0}, {"hosted", 0}, {"public", 0}, {"finishes", 0}, {"wins", 0}};
}
inline Data new_profile() {
    return {{"track", true},
            {"days", Data::array()},
            {"totals", empty_totals()},
            {"queue", Data::object()},
            {"prefs", {{"rev", 0}, {"sync", false}, {"share", false}, {"platform", false}, {"since", 0}}}};
}
inline std::string device_name(const std::string& value) {
    std::string result;
    for (std::size_t from = 0; from < value.size();) {
        const auto end = value.find('/', from);
        auto label = value.substr(from, end - from);
        if (label == "deck")
            label = "Steam Deck";
        else if (label == "pc")
            label = "PC";
        else if (label == "steamos")
            label = "SteamOS";
        else if (label == "macos")
            label = "macOS";
        else if (label == "ios")
            label = "iOS";
        else if (!label.empty() && label[0] >= 'a' && label[0] <= 'z')
            label[0] -= 32;
        if (!result.empty())
            result += " / ";
        result += label;
        if (end == std::string::npos)
            break;
        from = end + 1;
    }
    return result;
}
inline void credit(Data& profile, std::int64_t second, int mode, bool time, int result) {
    const auto day = second / 86400, a = second % 86400;
    auto& rows = profile["days"];
    if (rows.empty() || rows.front().at("day") != day) {
        if (!rows.empty() && rows.front().at("day") > day)
            return;
        auto totals = empty_totals();
        totals["day"] = day;
        rows.insert(rows.begin(), totals);
        if (rows.size() > 366)
            rows.erase(rows.end() - 1);
    }
    auto& row = rows.front();
    if (second <= row.value("last", std::int64_t{-1}))
        time = false;
    if (second <= row.value("finish", std::int64_t{-1}))
        result = 0;
    const auto add = [&](const char* key) {
        for (auto* dst : {&row, &profile["totals"]})
            (*dst)[key] = dst->value(key, std::int64_t{}) + 1;
    };
    if (time) {
        row["last"] = second;
        add(mode == 2 ? "public" : mode ? "hosted" : "offline");
    }
    if (result) {
        row["finish"] = second;
        add("finishes");
        if (result == 2)
            add("wins");
    }
    const auto& prefs = profile.at("prefs");
    if ((!time && !result) || !prefs.value("sync", false) || second < prefs.value("since", std::int64_t{}))
        return;
    auto& queue = profile["queue"];
    while (!queue.empty() && std::stoll(queue.begin().key()) < day - 30)
        queue.erase(queue.begin());
    auto& q = queue[std::to_string(day)];
    if (q.is_null())
        q = {{"spans", Data::array()}, {"results", Data::array()}};
    auto& spans = q["spans"];
    if (time) {
        if (!spans.empty() && spans.back()[1] == a && spans.back()[2] == mode)
            spans.back()[1] = a + 1;
        else
            spans.push_back(Data::array({a, a + 1, mode}));
    }
    if (result)
        q["results"].push_back(Data::array({a, int(result == 2)}));
}
} // namespace dkr::play_stats
