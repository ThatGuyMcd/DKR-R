#pragma once

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <tuple>
#include <vector>

namespace dkr::library_ui {
struct LocalReplay {
    std::filesystem::path file;
    std::filesystem::file_time_type saved;
    std::string title, course, racer, vehicle, board, posted_owner, adventure_category, ruleset, track_id, track_hash;
    std::string race_key;
    std::vector<unsigned> lap_times;
    std::int64_t time = 0, best_lap = 0;
    bool practice = true;
    bool valid = false;
    bool can_ghost = false;
    bool personal_best = false;
    bool beat_ghost = false;
    bool has_attempt = false;
    bool local_capture = false;
};

// Compare against the fastest other recording in this profile. The group
// includes course content, racer, vehicle and ROM revision.
inline const LocalReplay* previous_best(const LocalReplay& run, std::span<const LocalReplay> library) {
    if (run.race_key.empty() || run.lap_times.empty())
        return nullptr;
    const LocalReplay* best = nullptr;
    for (const auto& candidate : library) {
        if (!candidate.can_ghost || candidate.race_key != run.race_key ||
            candidate.lap_times.size() != run.lap_times.size() || candidate.time <= 0 || candidate.file == run.file)
            continue;
        if (!best ||
            std::tie(candidate.time, candidate.saved, candidate.file) < std::tie(best->time, best->saved, best->file))
            best = &candidate;
    }
    return best;
}

struct LapLoss {
    unsigned lap = 0;
    unsigned ticks = 0;
};

inline LapLoss largest_lap_loss(std::span<const unsigned> laps, std::span<const unsigned> reference) {
    LapLoss loss;
    if (laps.size() == reference.size()) {
        for (unsigned i = 0; i < laps.size(); ++i) {
            if (laps[i] > reference[i] && laps[i] - reference[i] > loss.ticks)
                loss = {i + 1, laps[i] - reference[i]};
        }
    }
    return loss;
}
} // namespace dkr::library_ui
