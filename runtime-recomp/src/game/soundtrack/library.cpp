#include "library.hpp"

#include "../mods/legacy_mod_process.hpp"
#include "../save_storage.hpp"

#include <nlohmann/json.hpp>
#include <algorithm>
#include <cctype>
#include <fstream>
#include <stdexcept>

namespace dkr::runtime::soundtrack {
namespace {

namespace fs = std::filesystem;
namespace storage = saves::storage;
using Json = nlohmann::json;
using Bytes = std::vector<std::uint8_t>;
using custom_tracks::MusicCodec;

constexpr std::uint64_t MaxLibraryBytes = 1024ULL * 1024ULL * 1024ULL;
constexpr std::uint64_t MaxSettingsBytes = 128 * 1024;
constexpr std::size_t MaxDecodedBytes = 128 * 1024 * 1024;
constexpr unsigned MaxDurationMs = 15 * 60 * 1000;

std::string utf8(const fs::path& path) {
    const auto text = path.u8string();
    return {text.begin(), text.end()};
}

bool digest_valid(std::string_view digest) {
    return digest.size() == 64 && digest.find_first_not_of("0123456789abcdef") == std::string_view::npos;
}

bool valid_song(const Song& song) {
    return digest_valid(song.digest) && !song.name.empty() && song.name.size() <= 1024 && song.duration_ms > 0 &&
           song.duration_ms <= MaxDurationMs && song.volume <= 200 && song.loop_start_ms < song.duration_ms &&
           (song.loop_end_ms == 0 || (song.loop_start_ms < song.loop_end_ms && song.loop_end_ms <= song.duration_ms));
}

const char* extension(MusicCodec codec) {
    return codec == MusicCodec::Mp3 ? ".mp3" : ".wav";
}

fs::path song_file(const fs::path& root, const Song& song) {
    return root / "audio" / (song.digest + extension(song.codec));
}

Bytes read_file(const fs::path& file, std::uint64_t limit) {
    std::error_code ec;
    if (!fs::is_regular_file(fs::symlink_status(file, ec)) || ec)
        throw std::runtime_error("Choose an ordinary local audio file.");
    const auto size = fs::file_size(file, ec);
    if (ec || size == 0 || size > limit)
        throw std::runtime_error("The file is empty or exceeds the import size limit.");
    std::ifstream input(file, std::ios::binary);
    Bytes result(static_cast<std::size_t>(size));
    if (!input.read(reinterpret_cast<char*>(result.data()), static_cast<std::streamsize>(result.size())) ||
        input.peek() != std::char_traits<char>::eof())
        throw std::runtime_error("The file changed or could not be read.");
    return result;
}

Json song_json(const Song& song) {
    return {{"id", song.digest},
            {"name", song.name},
            {"format", extension(song.codec)},
            {"duration", song.duration_ms},
            {"volume", song.volume},
            {"loopStart", song.loop_start_ms},
            {"loopEnd", song.loop_end_ms}};
}

Song parse_song(const Json& value) {
    const auto format = value.at("format").get<std::string>();
    if (format != ".mp3" && format != ".wav")
        throw std::runtime_error("Unknown soundtrack audio format.");
    Song song{value.at("id").get<std::string>(),
              value.at("name").get<std::string>(),
              format == ".mp3" ? MusicCodec::Mp3 : MusicCodec::Wav,
              value.at("duration").get<unsigned>(),
              value.at("volume").get<unsigned>(),
              value.at("loopStart").get<unsigned>(),
              value.at("loopEnd").get<unsigned>()};
    if (!valid_song(song))
        throw std::runtime_error("A soundtrack entry has invalid settings.");
    return song;
}

std::string demuxer(std::string_view ext) {
    if (ext == ".ogg" || ext == ".oga")
        return "ogg";
    if (ext == ".flac")
        return "flac";
    if (ext == ".aac")
        return "aac";
    if (ext == ".m4a")
        return "mov";
    if (ext == ".wma")
        return "asf";
    return {};
}

Bytes convert(const fs::path& root, const fs::path& source, const fs::path& converter, const std::string& format) {
    auto tool = utf8(converter.filename());
    std::ranges::transform(tool, tool.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if ((tool != "ffmpeg" && tool != "ffmpeg.exe") || !converter.is_absolute() || !fs::is_regular_file(converter))
        throw std::runtime_error("Choose an FFmpeg executable in Soundtrack Settings to import this format.");
    // The caller has already bounded the input and checked that it is a regular file.
    fs::create_directories(root);
    static std::atomic<unsigned> serial = 0;
    fs::path scratch;
    do {
        scratch = root / ("conversion-" + std::to_string(++serial));
    } while (!fs::create_directory(scratch));
    const auto output = fs::absolute(scratch / "audio.mp3");
    struct Cleanup {
        fs::path directory, output;
        ~Cleanup() {
            std::error_code ec;
            fs::remove(output, ec);
            fs::remove(directory, ec);
        }
    } cleanup{scratch, output};
    const fs::path arguments[]{"-nostdin",      "-v",    "error", "-xerror", "-protocol_whitelist",
                               "file",          "-f",    format,  "-i",      fs::absolute(source),
                               "-map",          "0:a:0", "-vn",   "-sn",     "-dn",
                               "-map_metadata", "-1",    "-t",    "901",     "-ar",
                               "44100",         "-ac",   "2",     "-c:a",    "libmp3lame",
                               "-b:a",          "192k",  "-f",    "mp3",     output};
    const auto result = mods::run_bounded_process(converter, arguments, {}, std::chrono::minutes(2));
    if (result.outcome != mods::WorkerOutcome::Completed)
        throw std::runtime_error(
            "FFmpeg could not import the audio. Check that it supports the source codec and MP3 encoding.");
    return read_file(output, custom_tracks::kMaxMusicBytes);
}

} // namespace

fs::path directory(const fs::path& profile) {
    return profile / "soundtracks";
}

Settings load(const fs::path& root, std::string& error) {
    error.clear();
    try {
        const auto path = root / "settings.json";
        if (!fs::exists(path))
            return {};
        const auto bytes = read_file(path, MaxSettingsBytes);
        const auto doc = Json::parse(bytes);
        if (doc.at("schema") != 1)
            throw std::runtime_error("Unsupported soundtrack settings.");
        const auto read_mixes = [](const Json& entries, const auto& locations) {
            if (!entries.is_object() || entries.size() > locations.size())
                throw std::runtime_error("Unsupported soundtrack settings.");
            std::map<int, Mix> mixes;
            for (const auto& location : locations) {
                const Json::const_iterator entry = entries.find(std::to_string(location.level));
                if (entry == entries.end())
                    continue;
                const auto& songs = entry->at("songs");
                if (!songs.is_array() || songs.size() > SongsPerLocation)
                    throw std::runtime_error("Invalid soundtrack song list.");
                Mix mix;
                mix.shuffle = entry->at("shuffle").get<bool>();
                mix.loop = entry->at("loop").get<bool>();
                mix.final_lap_speedup = entry->value("finalLapSpeedup", false);
                for (const auto& song : songs)
                    mix.songs.push_back(parse_song(song));
                mixes.emplace(location.level, std::move(mix));
            }
            return mixes;
        };
        Settings settings;
        settings.converter = fs::u8path(doc.value("ffmpeg", std::string{}));
        settings.courses = read_mixes(doc.at("courses"), Courses);
        if (doc.contains("hubs"))
            settings.hubs = read_mixes(doc.at("hubs"), Hubs);
        if (doc.contains("bosses"))
            settings.bosses = read_mixes(doc.at("bosses"), BossRaces);
        return settings;
    } catch (const std::exception&) {
        error = "Soundtrack settings could not be read. The saved file was kept.";
        return {};
    }
}

bool save(const fs::path& root, const Settings& settings, std::string& error) {
    const auto write_mixes = [](Json& output, const std::map<int, Mix>& mixes, const auto& locations,
                                bool allow_lap_speedup = false) {
        for (const auto& [level, mix] : mixes) {
            if (!contains_level(locations, level) || mix.songs.size() > SongsPerLocation ||
                !std::ranges::all_of(mix.songs, valid_song))
                return false;
            Json songs = Json::array();
            for (const auto& song : mix.songs)
                songs.push_back(song_json(song));
            auto& entry = output[std::to_string(level)];
            entry = {{"songs", std::move(songs)}, {"shuffle", mix.shuffle}, {"loop", mix.loop}};
            if (allow_lap_speedup)
                entry["finalLapSpeedup"] = mix.final_lap_speedup;
        }
        return true;
    };
    Json doc{{"schema", 1},
             {"ffmpeg", utf8(settings.converter)},
             {"courses", Json::object()},
             {"hubs", Json::object()},
             {"bosses", Json::object()}};
    if (!write_mixes(doc["courses"], settings.courses, Courses, true) ||
        !write_mixes(doc["hubs"], settings.hubs, Hubs) || !write_mixes(doc["bosses"], settings.bosses, BossRaces)) {
        error = "Check the song volumes and loop points before saving.";
        return false;
    }
    const auto data = doc.dump();
    if (data.size() > MaxSettingsBytes) {
        error = "Soundtrack settings exceed the storage limit.";
        return false;
    }
    return storage::write_atomic(root / "settings.json", Bytes(data.begin(), data.end()), nullptr, error);
}

std::optional<Song> import(const fs::path& root, const fs::path& source, const fs::path& converter,
                           std::string& error) {
    error.clear();
    try {
        auto ext = utf8(source.extension());
        std::ranges::transform(ext, ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        auto bytes = read_file(source, custom_tracks::kMaxMusicBytes);
        const auto codec = ext == ".wav" ? MusicCodec::Wav : MusicCodec::Mp3;
        if (ext != ".mp3" && ext != ".wav") {
            const auto format = demuxer(ext);
            if (format.empty())
                throw std::runtime_error("This audio format is unsupported.");
            bytes = convert(root, source, converter, format);
        }

        custom_music::DecodedMusic audio;
        if (!custom_music::decode_bytes(bytes.data(), bytes.size(), codec, audio, error, nullptr, MaxDecodedBytes))
            return std::nullopt;
        const auto duration = static_cast<unsigned>((audio.frames * 1000) / audio.sample_rate);
        Song song{custom_music::sha256_hex(bytes.data(), bytes.size()), utf8(source.filename()), codec, duration};
        if (!valid_song(song))
            throw std::runtime_error("The song name or duration is outside the import limits.");

        const auto target = song_file(root, song);
        if (fs::is_regular_file(fs::symlink_status(target))) {
            auto existing = read_file(target, custom_tracks::kMaxMusicBytes);
            if (existing == bytes)
                return song;
        }
        fs::create_directories(target.parent_path());
        std::uint64_t used = 0;
        for (const auto& file : fs::directory_iterator(target.parent_path())) {
            if (fs::is_regular_file(file.symlink_status()) && file.path() != target)
                used += file.file_size();
            if (used > MaxLibraryBytes - bytes.size())
                throw std::runtime_error("The soundtrack library has reached its 1 GB storage limit.");
        }
        if (storage::write_atomic(target, bytes, nullptr, error))
            return song;
    } catch (const std::exception& failure) {
        error = failure.what();
    }
    return std::nullopt;
}

std::shared_ptr<const custom_music::DecodedMusic> decode(const fs::path& root, const Song& song, std::string& error,
                                                         const std::atomic<bool>* cancel) {
    try {
        if (!valid_song(song))
            throw std::runtime_error("The soundtrack entry is invalid.");
        const auto bytes = read_file(song_file(root, song), custom_tracks::kMaxMusicBytes);
        if (custom_music::sha256_hex(bytes.data(), bytes.size()) != song.digest)
            throw std::runtime_error("The imported song has changed.");
        auto decoded = std::make_shared<custom_music::DecodedMusic>();
        if (custom_music::decode_bytes(bytes.data(), bytes.size(), song.codec, *decoded, error, cancel,
                                       MaxDecodedBytes))
            return decoded;
    } catch (const std::exception& failure) {
        error = failure.what();
    }
    return {};
}

} // namespace dkr::runtime::soundtrack
