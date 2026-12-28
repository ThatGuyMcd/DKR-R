#pragma once
#include "ram_mirror.hpp"
#include <algorithm>
#include <atomic>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace dkr::online_stability {
// GetWriteWatch operates on this owned allocation only. The guest is stopped
// at both copy sites. Retain the last write generation per page because the
// render and rollback pools rotate independently and can skip generations.
class TrackedRam final : public RamSource {
    inline static std::atomic<std::uint64_t> next_id{1};
    const std::uint64_t id_ = next_id.fetch_add(1, std::memory_order_relaxed);
    std::uint64_t generation_ = 0;
    std::size_t size_, page_;
    std::vector<void*> pages_;
    std::vector<std::uint64_t> last_write_;
    std::uint8_t* bytes_;
    bool active_ = true;
    std::size_t observed_bytes_ = 0;
    bool update(DWORD flags = WRITE_WATCH_FLAG_RESET) {
        ULONG_PTR count = pages_.size();
        ULONG granularity = 0;
        if (GetWriteWatch(flags, bytes_, size_, pages_.data(), &count, &granularity) || granularity != page_ ||
            count > pages_.size() || generation_ == UINT64_MAX)
            return false;
        ++generation_;
        for (std::size_t i = 0; i < count; ++i) {
            const auto offset = reinterpret_cast<std::uintptr_t>(pages_[i]) - reinterpret_cast<std::uintptr_t>(bytes_);
            if (offset >= size_ || offset % page_)
                return false;
            last_write_[offset / page_] = generation_;
        }
        return true;
    }

    void copy_changed(std::span<std::uint8_t> dst, const std::uint8_t* src, const MirrorStamp& stamp,
                      bool observed = false) {
        observed_bytes_ = 0;
        if (!observed)
            active_ = active_ && update();
        if (!active_ || !stamp.generation || stamp.source != id_ || stamp.length != dst.size() ||
            stamp.generation >= generation_) {
            std::memcpy(dst.data(), src, dst.size());
        } else {
            const auto count = dst.empty() ? 0 : (dst.size() - 1) / page_ + 1;
            for (std::size_t i = 0; i < count;) {
                if (last_write_[i] <= stamp.generation) {
                    ++i;
                    continue;
                }
                const auto start = i * page_;
                while (++i < count && last_write_[i] > stamp.generation) {
                }
                std::memcpy(dst.data() + start, src + start, std::min(i * page_, dst.size()) - start);
            }
        }
    }

  public:
    TrackedRam(std::size_t bytes, std::size_t page)
        : size_(bytes), page_(page), pages_((bytes - 1) / page + 1), last_write_(pages_.size()),
          bytes_(static_cast<std::uint8_t*>(
              VirtualAlloc(nullptr, bytes, MEM_RESERVE | MEM_COMMIT | MEM_WRITE_WATCH, PAGE_READWRITE))) {}
    TrackedRam(const TrackedRam&) = delete;
    TrackedRam& operator=(const TrackedRam&) = delete;
    ~TrackedRam() override {
        if (bytes_)
            VirtualFree(bytes_, 0, MEM_RELEASE);
    }
    bool valid() const {
        return bytes_ != nullptr;
    }
    std::span<std::uint8_t> memory() override {
        return {bytes_, size_};
    }
    void mirror(std::span<std::uint8_t> dst, MirrorStamp& stamp) override {
        copy_changed(dst, bytes_, stamp);
        stamp = active_ ? MirrorStamp{id_, generation_, dst.size()} : MirrorStamp{};
        observed_bytes_ = active_ ? dst.size() : 0;
    }

    void rewind(std::span<const std::uint8_t> image, const MirrorStamp& stamp) override {
        // Gather writes since the last observation before comparing with
        // this particular retained generation. Rewind writes themselves are
        // tracked for the next capture, decode and older checkpoint.
        copy_changed(memory().first(image.size()), image.data(), stamp);
    }
    void rewind_capture(std::span<const std::uint8_t> image, const MirrorStamp& target,
                        const MirrorStamp& live) override {
        // There are no guest writes between a render snapshot and its paired
        // rewind. Consume this observation once. The following mirror still
        // gathers all pages written by the rewind and subsequent guest work.
        const bool observed = observed_bytes_ && live.source == id_ && live.generation == generation_ &&
                              live.length == observed_bytes_ && image.size() == observed_bytes_;
        copy_changed(memory().first(image.size()), image.data(), target, observed);
    }
    std::size_t page_size() const noexcept override {
        return page_;
    }
    std::span<const std::uint64_t> versions() const noexcept override {
        return active_ ? std::span<const std::uint64_t>(last_write_) : std::span<const std::uint64_t>();
    }

    // Dedicated decoder allocation. The renderer may have modified any of its
    // own pages. Repair both those pages and the producer's changes, even
    // when the last decoder lease was several publications ago.
    void decode(std::span<const std::uint8_t> src, const MirrorStamp& current, std::span<const std::uint64_t> versions,
                MirrorStamp& previous) noexcept {
        const bool same = current.source && previous.source == current.source && current.length == size_ &&
                          previous.length == size_ && current.generation >= previous.generation &&
                          versions.size() >= pages_.size();
        if (same && active_)
            active_ = update(0);
        if (!same || !active_) {
            std::memcpy(bytes_, src.data(), size_);
        } else {
            for (std::size_t i = 0; i < pages_.size(); ++i) {
                if (last_write_[i] != generation_ && versions[i] <= previous.generation)
                    continue;
                const auto start = i * page_;
                std::memcpy(bytes_ + start, src.data() + start, std::min(page_, size_ - start));
            }
        }
        // The copies above are ours. Start the next observation period
        // immediately before handing exclusive ownership to the renderer.
        active_ = active_ && ResetWriteWatch(bytes_, size_) == 0;
        previous = active_ ? current : MirrorStamp{};
    }
};
} // namespace dkr::online_stability
#endif
