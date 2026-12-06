#pragma once

#include "../custom_music_decode.hpp"
#include "../time_trial/courses.hpp"

#include <atomic>
#include <map>
#include <memory>
#include <optional>

namespace dkr::runtime::soundtrack {

inline constexpr std::string_view PackageId = "dkr_custom_soundtracks";
inline constexpr char Capability[] = "soundtrack";
inline constexpr char AdventureCapability[] = "soundtrack-adventure";
inline constexpr char HubsCapability[] = "soundtrack-hubs";
inline constexpr std::size_t SongsPerLocation = 8;

struct Course {
    int level;
    std::string_view name;
    std::size_t world;
};

inline constexpr std::array<std::string_view, 5> Worlds{"Dino Domain", "Snowflake Mountain", "Sherbet Island",
                                                        "Dragon Forest", "Future Fun Land"};

inline constexpr auto Courses = [] {
    std::array<Course, 24> result{};
    for (std::size_t index = 0; index < time_trial::kCourses.size(); ++index) {
        const auto& course = time_trial::kCourses[index];
        result[index] = {static_cast<int>(course.level), course.name, index / 4};
    }
    result[20] = {11, "Fire Mountain", 0};
    result[21] = {27, "Icicle Pyramid", 1};
    result[22] = {26, "Darkwater Beach", 2};
    result[23] = {25, "Smokey Castle", 3};
    return result;
}();

constexpr bool retail_course(int level) {
    for (const auto& course : Courses) {
        if (course.level == level)
            return true;
    }
    return false;
}

struct Hub {
    int level;
    std::string_view name;
};

// Retail level IDs from the Track Lab level catalogue. Boss introductions
// can also have the hub race type, so the type alone cannot identify a hub.
inline constexpr std::array Hubs{Hub{0, "Timber's Island"}, Hub{12, Worlds[0]}, Hub{24, Worlds[1]},
                                 Hub{14, Worlds[2]},        Hub{2, Worlds[3]},  Hub{35, Worlds[4]}};

constexpr bool retail_hub(int level) {
    for (const auto& hub : Hubs) {
        if (hub.level == level)
            return true;
    }
    return false;
}

struct Song {
    std::string digest;
    std::string name;
    custom_tracks::MusicCodec codec = custom_tracks::MusicCodec::Mp3;
    unsigned duration_ms = 0;
    unsigned volume = 100;
    unsigned loop_start_ms = 0;
    unsigned loop_end_ms = 0;

    bool operator==(const Song&) const = default;
};

struct Mix {
    std::vector<Song> songs;
    bool shuffle = false;
    bool loop = true;
    bool final_lap_speedup = true;
};

struct Settings {
    std::map<int, Mix> courses;
    std::map<int, Mix> hubs;
    std::filesystem::path converter;
};

std::filesystem::path directory(const std::filesystem::path& profile);
Settings load(const std::filesystem::path& directory, std::string& error);
bool save(const std::filesystem::path& directory, const Settings& settings, std::string& error);
std::optional<Song> import(const std::filesystem::path& directory, const std::filesystem::path& source,
                           const std::filesystem::path& converter, std::string& error);
std::shared_ptr<const custom_music::DecodedMusic> decode(const std::filesystem::path& directory, const Song& song,
                                                         std::string& error, const std::atomic<bool>* cancel = nullptr);

} // namespace dkr::runtime::soundtrack
