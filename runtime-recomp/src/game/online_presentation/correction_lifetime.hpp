#pragma once
#include <array>
#include <chrono>
#include <cstdint>
#include <memory>

namespace dkr::runtime::netplay::experimental {
// Accessed under SubmissionDomain::mutex. Weak records do not retain image RAM
// or acquire a final strong reference whose destructor takes that same mutex.
template <class Image> class CorrectionLifetime final {
    struct Entry {
        std::weak_ptr<const Image> image;
        const Image* address = nullptr;
        std::uint32_t frame = 0;
        bool allowed = false;
        std::chrono::steady_clock::time_point deadline{};
        bool pending() const {
            return deadline != std::chrono::steady_clock::time_point{} && !image.expired() &&
                   std::chrono::steady_clock::now() < deadline;
        }
    };
    std::array<Entry, 4> entries_{};

  public:
    void reset() {
        entries_ = {};
    }
    bool publish(const std::shared_ptr<const Image>& image) {
        for (auto& entry : entries_)
            if (entry.image.expired()) {
                // A corrected replacement supersedes its old image immediately.
                // A later tick may still be waiting behind a live decode.
                const auto frame = image->descriptor().frame;
                for (auto& prior : entries_)
                    if (prior.frame >= frame)
                        prior.deadline = {};
                entry = {image, image.get(), frame, true, {}};
                return true;
            }
        return false;
    }
    bool eligible(const Image* image) const {
        for (const auto& entry : entries_)
            if (entry.address == image && !entry.image.expired())
                return entry.allowed;
        return false;
    }
    // Keep admission on the exact lease. RT64 may be decoding one
    // immutable picture while its predecessor is on the present queue.
    bool begin_display(const Image* image) {
        for (auto& entry : entries_)
            if (entry.address == image && !entry.image.expired() && entry.allowed) {
                if (entry.deadline == std::chrono::steady_clock::time_point{})
                    entry.deadline = std::chrono::steady_clock::now() + std::chrono::nanoseconds(33333333);
                return true;
            }
        return false;
    }
    bool displaying(std::uint32_t frame) const {
        for (const auto& entry : entries_)
            if (entry.frame == frame && entry.pending())
                return true;
        return false;
    }
    bool can_submit(const Image* image) const {
        for (const auto& entry : entries_)
            if (entry.address == image && !entry.image.expired())
                return entry.allowed || entry.pending();
        return false;
    }
    void submitted(std::uint32_t frame) {
        // No old prediction can claim a second turn or overtake a newer one.
        for (auto& entry : entries_)
            if (entry.frame <= frame)
                entry.deadline = {};
    }
    void retire(std::uint32_t first, bool correction) {
        for (auto& entry : entries_)
            if (!entry.image.expired() && (!correction || entry.frame >= first)) {
                entry.allowed = false;
                if (!correction)
                    entry.deadline = {};
            }
    }
};
} // namespace dkr::runtime::netplay::experimental
