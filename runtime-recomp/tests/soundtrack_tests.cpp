#include "soundtrack/level_gate.hpp"

#include <cassert>
#include <chrono>
#include <cstdio>
#include <fstream>

namespace {
namespace fs = std::filesystem;
using namespace dkr::runtime::soundtrack;

void write_wav(const fs::path& path) {
    // The same 16-bit mono header for every synthetic one-second fixture.
    constexpr unsigned rate = 8000;
    std::ofstream out(path, std::ios::binary);
    const auto integer = [&](unsigned value, unsigned count) {
        for (unsigned byte = 0; byte < count; ++byte)
            out.put(static_cast<char>((value >> (byte * 8)) & 255U));
    };
    out << "RIFF";
    integer(36 + rate * 2, 4);
    out << "WAVEfmt ";
    integer(16, 4);
    integer(1, 2);
    integer(1, 2);
    integer(rate, 4);
    integer(rate * 2, 4);
    integer(2, 2);
    integer(16, 2);
    out << "data";
    integer(rate * 2, 4);
    for (unsigned frame = 0; frame < rate; ++frame)
        integer(frame, 2);
}
} // namespace

int main(int argc, char** argv) {
    LevelGate gate;
    assert(!gate.load(5, true)); // Course used in Adventure or a menu preview.
    gate.select(5);
    assert(!gate.active(5));
    assert(gate.load(5, true) && gate.active(5));
    assert(gate.load(5, true)); // Retry keeps the selected song.
    assert(!gate.load(3, true) && !gate.active(5));
    gate.select(27);
    assert(gate.load(27, true)); // Retail battle arena.
    gate.clear();
    assert(!gate.load(27, true)); // Returning to a menu retires the race.
    gate.select(5);
    assert(!gate.load(5, false)); // Online or replay context.
    gate.select(200);
    assert(!gate.load(200, true)); // Custom course.

    assert(gate.load(5, true, SessionMode::Adventure) && gate.adventure());   // Enter a race from the hub.
    assert(gate.load(5, true, SessionMode::Adventure));                       // Retry the same course.
    assert(gate.load(3, true, SessionMode::Adventure) && !gate.active(5));    // Next Trophy Race leg.
    assert(!gate.load(0, true, SessionMode::Adventure) && !gate.adventure()); // Hub.
    assert(gate.load(27, true, SessionMode::Adventure));                      // Retail Adventure challenge.
    assert(!gate.load(27, true));                                             // Adventure cannot arm Track Select.
    assert(!gate.load(200, true, SessionMode::Adventure));                    // Custom track owns its music.
    assert(!gate.load(5, false, SessionMode::Adventure));                     // Ranked and Online stay ineligible.

    for (const auto& hub : Hubs) {
        assert(retail_hub(hub.level) && !retail_course(hub.level));
        gate.select(hub.level);
        assert(!gate.load(hub.level, true, SessionMode::TrackSelect));    // No hub music in Track Select.
        assert(!gate.load(hub.level, true, SessionMode::Adventure));      // Older soundtrack mod.
        assert(!gate.load(hub.level, false, SessionMode::AdventureHubs)); // Ineligible session.
        assert(gate.load(hub.level, true, SessionMode::AdventureHubs) && gate.active(hub.level));
        assert(gate.load(5, true, SessionMode::AdventureHubs) && !gate.active(hub.level));
        assert(gate.load(hub.level, true, SessionMode::AdventureHubs) && !gate.active(5));
    }
    assert(!gate.load(60, true, SessionMode::AdventureBosses)); // Wizpig's introduction.
    assert(!gate.load(16, true, SessionMode::AdventureBosses)); // Taj has separate challenge music.
    for (const auto& boss : BossRaces) {
        assert(playlist_type(boss.level) == LocationType::BossRace);
        assert(!retail_hub(boss.level) && !retail_course(boss.level));
        gate.select(boss.level);
        assert(!gate.load(boss.level, true));
        assert(!gate.load(boss.level, true, SessionMode::AdventureHubs));
        assert(!gate.load(boss.level, false, SessionMode::AdventureBosses));
        assert(gate.load(boss.level, true, SessionMode::AdventureBosses) && gate.active(boss.level));
        assert(gate.load(boss.level, true, SessionMode::AdventureBosses));
        assert(gate.load(0, true, SessionMode::AdventureBosses) && !gate.active(boss.level));
    }
    assert(!gate.load(200, true, SessionMode::AdventureHubs)); // Custom hubs own their music.

    const auto unique = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto profile = fs::temp_directory_path() / ("dkr-soundtrack-test-" + std::to_string(unique));
    fs::create_directory(profile);
    struct Cleanup {
        fs::path path;
        ~Cleanup() {
            std::error_code error;
            fs::remove_all(path, error);
        }
    } cleanup{profile};
    const auto root = directory(profile);
    const auto source = profile / "song.WAV";
    write_wav(source);
    std::string error;
    auto song = import(root, source, {}, error);
    assert(song && song->duration_ms == 1000 && error.empty());
    assert(import(root, source, {}, error) == song); // Same song shares one managed file.
    fs::remove(source);
    auto decoded = decode(root, *song, error);
    assert(decoded && decoded->frames == 8000); // Independent of the user's original file.
    const auto corrupt = profile / "corrupt.mp3";
    std::ofstream(corrupt) << "invalid";
    assert(!import(root, corrupt, {}, error));
    Settings settings;
    song->loop_start_ms = 120;
    song->loop_end_ms = 750;
    song->volume = 72;
    settings.courses[5] = Mix{{*song}, true, true, false};
    assert(save(root, settings, error));
    const auto read = load(root, error);
    assert(read.courses.size() == 1 && read.courses.at(5).songs.at(0) == *song);
    assert(!read.courses.at(5).final_lap_speedup && read.hubs.empty());
    settings.hubs[0] = Mix{{*song}, true, true, true};
    assert(save(root, settings, error));
    const auto with_hub = load(root, error);
    assert(with_hub.hubs.size() == 1 && with_hub.hubs.at(0).songs.at(0) == *song);
    assert(with_hub.hubs.at(0).shuffle && !with_hub.hubs.at(0).final_lap_speedup);
    assert(with_hub.courses.at(5).songs.at(0) == *song);
    settings.hubs[5] = settings.hubs.at(0);
    assert(!save(root, settings, error)); // A course ID cannot be stored as a hub.
    settings.hubs.erase(5);
    settings.bosses[38] = Mix{{*song}, false, true, false};
    auto rematch_song = *song;
    rematch_song.volume = 55;
    settings.bosses[46] = Mix{{rematch_song}, true, false, false};
    assert(save(root, settings, error));
    const auto with_bosses = load(root, error);
    assert(with_bosses.bosses.size() == 2);
    assert(with_bosses.bosses.at(38).songs.at(0) == *song);
    assert(with_bosses.bosses.at(46).songs.at(0) == rematch_song);
    assert(with_bosses.hubs.at(0).songs.at(0) == *song);
    assert(with_bosses.courses.at(5).songs.at(0) == *song);
    settings.bosses[60] = settings.bosses.at(38);
    assert(!save(root, settings, error)); // The intro cannot get a boss playlist.
    settings.bosses.erase(60);
    settings.courses.at(5).songs.at(0).loop_end_ms = 12;
    assert(!save(root, settings, error));
    assert(load(root, error).courses.at(5).songs.at(0) == *song); // A rejected save preserves the last mix.
    fs::remove(root / "audio" / (song->digest + ".wav"));
    assert(!decode(root, *song, error));
    assert(save(root, {}, error));
    const auto cleared = load(root, error);
    assert(cleared.courses.empty() && cleared.hubs.empty() && cleared.bosses.empty());

    // Optional desktop converter smoke run uses user-supplied synthetic fixtures.
    if (argc > 2) {
        for (int index = 2; index < argc; ++index) {
            auto imported = import(root, fs::u8path(argv[index]), fs::u8path(argv[1]), error);
            if (!imported)
                std::fprintf(stderr, "%s: %s\n", argv[index], error.c_str());
            assert(imported && decode(root, *imported, error));
        }
    }
}
