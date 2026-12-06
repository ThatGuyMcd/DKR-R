#pragma once

#include "library.hpp"

namespace dkr::runtime::soundtrack {

enum class SessionMode { Disabled, TrackSelect, Adventure, AdventureHubs, AdventureBosses };

constexpr bool hubs_enabled(SessionMode mode) {
    return mode == SessionMode::AdventureHubs || mode == SessionMode::AdventureBosses;
}

constexpr bool adventure_enabled(SessionMode mode) {
    return mode == SessionMode::Adventure || hubs_enabled(mode);
}

// Track Select requires a confirmation, while Adventure can load a course
// directly from a hub or the previous Trophy Race leg, and may also load hubs.
class LevelGate {
  public:
    void clear() {
        pending_ = -1;
        active_ = -1;
        adventure_ = false;
    }

    void select(int level) {
        pending_ = retail_course(level) ? level : -1;
        active_ = -1;
    }

    bool load(int level, bool eligible, SessionMode mode = SessionMode::TrackSelect) {
        const bool adventure = adventure_enabled(mode);
        const bool supported = retail_course(level) || (hubs_enabled(mode) && retail_hub(level)) ||
                               (mode == SessionMode::AdventureBosses && retail_boss(level));
        if (!eligible || mode == SessionMode::Disabled || !supported ||
            (!adventure && pending_ != level && (adventure_ || active_ != level))) {
            clear();
            return false;
        }
        pending_ = -1;
        active_ = level;
        adventure_ = adventure;
        return true;
    }

    bool active(int level) const {
        return active_ >= 0 && active_ == level;
    }

    bool adventure() const {
        return adventure_;
    }

  private:
    int pending_ = -1;
    int active_ = -1;
    bool adventure_ = false;
};

} // namespace dkr::runtime::soundtrack
