#pragma once

#include "library.hpp"

namespace dkr::runtime::soundtrack {

enum class SessionMode { Disabled, TrackSelect, Adventure, AdventureHubs };

constexpr bool adventure_enabled(SessionMode mode) {
    return mode == SessionMode::Adventure || mode == SessionMode::AdventureHubs;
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

    bool load(int level, bool eligible, bool adventure = false, bool allow_hubs = false) {
        const bool hub = adventure && allow_hubs && retail_hub(level);
        if (!eligible || (!hub && !retail_course(level)) ||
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
