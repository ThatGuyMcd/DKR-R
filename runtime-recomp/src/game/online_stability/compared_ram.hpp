#pragma once

#include "ram_mirror.hpp"
#include "linux_write_watch.hpp"
#include <algorithm>
#include <atomic>
#include <vector>

namespace dkr::online_stability {
// Linux has no WriteWatch. Compare the actual bytes on the simulation
// thread before exposing a version to the incremental checkpoint hash.
// A renderer and a history slot may have observed different generations.
class ComparedRam final : public RamSource {
    static constexpr std::size_t page = 4096;
    inline static std::atomic<std::uint64_t> next_{1};
    const std::uint64_t id_ = next_++;
    std::uint64_t generation_ = 0;
    std::size_t observed_bytes_ = 0;
    std::vector<std::uint8_t> bytes_, previous_;
    std::vector<std::uint64_t> versions_;
    LinuxWriteWatch watch_{bytes_};

  public:
    explicit ComparedRam(std::size_t bytes) : bytes_(bytes), previous_(bytes), versions_((bytes + page - 1) / page) {}
    std::span<std::uint8_t> memory() override {
        return bytes_;
    }
    std::size_t page_size() const noexcept override {
        return page;
    }
    std::span<const std::uint64_t> versions() const noexcept override {
        return versions_;
    }
    void mirror(std::span<std::uint8_t> dst, MirrorStamp& stamp) override {
        const bool reuse = stamp.source == id_ && stamp.length == dst.size() && stamp.generation <= generation_;
        // A partial snapshot cannot acknowledge writes outside its prefix.
        // On any incomplete scan keep comparing the entire image as before.
        if (dst.size() != bytes_.size())
            watch_.reset();
        const bool tracked = watch_.scan();
        ++generation_;
        for (std::size_t start = 0; start < dst.size(); start += page) {
            // Observe the whole final page even when this image ends early.
            auto& version = versions_[start / page];
            const auto size = std::min(page, bytes_.size() - start);
            const auto* src = bytes_.data() + start;
            auto* last = previous_.data() + start;
            // Pages never written since allocation still compare against
            // zero. Keep one hot reference page instead of streaming a
            // second copy of all untouched RAM on every replay tick.
            alignas(64) static constexpr std::uint8_t zeros[page]{};
            if ((!tracked || watch_.written(src, size)) && std::memcmp(version ? last : zeros, src, size) != 0) {
                std::memcpy(last, src, size);
                version = generation_;
            }
            if (reuse && version > stamp.generation)
                std::memcpy(dst.data() + start, src, std::min(page, dst.size() - start));
        }
        if (!reuse && !dst.empty())
            std::memcpy(dst.data(), bytes_.data(), dst.size());
        stamp = {id_, generation_, dst.size()};
        observed_bytes_ = dst.size();
    }
    bool copy_capture(std::span<std::uint8_t> dst, MirrorStamp& stamp,
                      const MirrorStamp& captured) const noexcept override {
        if (observed_bytes_ != previous_.size() || captured.source != id_ || captured.generation != generation_ ||
            captured.length != previous_.size() || dst.size() != previous_.size())
            return false;
        // Only a retired, exclusively owned image can be reused. A storage
        // slot may be many corrections older than the current checkpoint.
        if (stamp.source != id_ || stamp.length != dst.size() || stamp.generation > generation_) {
            std::memcpy(dst.data(), previous_.data(), dst.size());
        } else {
            for (std::size_t i = 0; i < versions_.size();) {
                if (versions_[i] <= stamp.generation) {
                    ++i;
                    continue;
                }
                const auto start = i * page;
                while (++i < versions_.size() && versions_[i] > stamp.generation) {
                }
                std::memcpy(dst.data() + start, previous_.data() + start, std::min(i * page, dst.size()) - start);
            }
        }
        stamp = captured;
        return true;
    }
    void rewind(std::span<const std::uint8_t> image, const MirrorStamp& stamp) override {
        observed_bytes_ = 0;
        RamSource::rewind(image, stamp);
    }
    void rewind_capture(std::span<const std::uint8_t> image, const MirrorStamp& target,
                        const MirrorStamp& live) override {
        // An own-view render snapshots only the first 8 MiB. Its stamp covers
        // that prefix alone, even when the world also owns extended RAM.
        if (!observed_bytes_ || live.source != id_ || live.generation != generation_ ||
            live.length != observed_bytes_ || target.source != id_ || !target.generation ||
            target.generation > generation_ || target.length != observed_bytes_ || image.size() != observed_bytes_) {
            rewind(image, target);
            return;
        }
        // The guest is stopped at 'live'. A page unchanged since 'target'
        // is already correct. Preserve previous_ and versions_ so the next
        // observation detects the rewind as well as the new simulation.
        observed_bytes_ = 0;
        const auto count = (image.size() + page - 1) / page;
        for (std::size_t i = 0; i < count;) {
            if (versions_[i] <= target.generation) {
                ++i;
                continue;
            }
            const auto start = i * page;
            while (++i < count && versions_[i] > target.generation) {
            }
            std::memcpy(bytes_.data() + start, image.data() + start, std::min(i * page, image.size()) - start);
        }
    }
};
} // namespace dkr::online_stability
