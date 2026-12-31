#pragma once

#include <array>
#include <cstdint>

namespace dkr::runtime::online_presentation {
// Per-world local observations. Replay overwrites a candidate. Only commit
// can promote one. Missing or overwritten entries fail closed.
class TajLabel {
    struct Entry {
        std::uint64_t epoch = 0;
        std::uint32_t frame = 0;
        int port = -1;
        std::uint64_t lease = 0;
    };
    std::array<Entry, 32> pending_{};
    Entry shown_{};

  public:
    void record(std::uint64_t epoch, std::uint32_t frame, int port, std::uint64_t lease) noexcept {
        pending_[frame % pending_.size()] = port >= 0 && port < 8 && lease ? Entry{epoch, frame, port, lease} : Entry{};
    }
    void rewind(std::uint64_t epoch, std::uint32_t from) noexcept {
        for (auto& entry : pending_)
            if (entry.epoch != epoch || entry.frame >= from)
                entry = {};
        if (shown_.epoch != epoch || shown_.frame >= from)
            shown_ = {};
    }
    void commit(std::uint64_t epoch, std::uint32_t frame, bool boundary) noexcept {
        if (boundary) {
            *this = {};
            return;
        }
        auto& e = pending_[frame % pending_.size()];
        if (e.epoch == epoch && e.frame == frame) {
            shown_ = e;
            e = {};
        } else {
            shown_ = {};
        }
    }
    int port(std::uint64_t epoch, int current, std::uint64_t lease) const noexcept {
        return shown_.epoch == epoch && current == shown_.port && lease && shown_.lease == lease ? shown_.port : -1;
    }
};
} // namespace dkr::runtime::online_presentation
