#pragma once
#include "official_karts.hpp"
#include <json/json.hpp>
#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>

namespace dkr::online {
// The policy index, wire manifest and playable resource proof identify three
// different objects. Pin all three to the same room generation.
struct OfficialContent {
    std::string room, revision, pack, manifest, resources;
    std::uint64_t round = 0, bytes = 0;
    bool operator==(const OfficialContent&) const = default;

    static std::optional<OfficialContent> read(const nlohmann::json& row, std::string_view room) {
        if ((room != "official-2" && room != "official-3") || !row.is_object())
            return {};
        const auto string = [&](const char* key) -> std::string {
            const auto i = row.find(key);
            if (i == row.end() || !i->is_string())
                return {};
            const auto& value = i->get_ref<const std::string&>();
            return value.size() <= 64 ? value : std::string{};
        };
        const auto number = [&](const char* key) -> std::uint64_t {
            const auto i = row.find(key);
            return i != row.end() && i->is_number_unsigned() ? i->get<std::uint64_t>() : 0;
        };
        const auto digest = [](const std::string& s) {
            return s.size() == 64 && s.find_first_not_of("0123456789abcdef") == std::string::npos;
        };
        OfficialContent c{string("id"),        string("romRevision"), string("activePack"),   string("nativeManifest"),
                          string("resources"), number("round"),       number("downloadBytes")};
        if (c.room != room || number("official") != static_cast<unsigned>(room.back() - '0') ||
            number("maxRacers") != 8 || number("roomPolicy") != 1 || number("catalogueVersion") != 1 ||
            string("contentPolicy") != "curated" || !c.round || c.round > 9007199254740991ULL ||
            c.round != number("catalogueRound") || !c.bytes || c.bytes > 256U * 1024 * 1024 ||
            (c.revision != "us.v77" && c.revision != "us.v80") || !digest(c.pack) || !digest(c.manifest) ||
            !digest(c.resources) || c.pack == karts::archive || c.manifest == karts::manifest(room, c.revision))
            return {};
        return c;
    }
    void bind(nlohmann::json& request) const {
        request["roomPolicy"] = 1;
        request["catalogueVersion"] = 1;
        request["activePack"] = pack;
        request["nativeManifest"] = manifest;
        request["round"] = round;
        request["resources"] = resources;
        request["intent"] = "selected";
    }
};
} // namespace dkr::online
