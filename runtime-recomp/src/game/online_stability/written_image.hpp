#pragma once
#include "ram_mirror.hpp"
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <vector>

namespace dkr::online_stability {
// A private image that has one writer, and that writer reports every page it
// writes. Copies of it then follow incrementally, with the same stamps and page
// versions as copies of TrackedRam, but without an OS write watch: the owned
// presentation pass composes its picture into such an image, and both the
// published copy and the decoder's copy only move the pages that changed.
// A write that is not reported would leave stale bytes in later copies, so
// anything the writer cannot account for must be reported with wrote_all().
class WrittenImage final : public RamSource {
    inline static std::atomic<std::uint64_t> next_{1};
    // Never a TrackedRam or ComparedRam id (those count up from 1), and
    // distinct for two images alive at once even if this counter is not shared.
    const std::uint64_t id_ = 0x8000000000000000ULL |
                              ((next_.fetch_add(1, std::memory_order_relaxed) & 0x7FFFFFU) << 40) |
                              (static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(this)) & 0xFFFFFFFFFFULL);
    std::uint64_t generation_ = 0;
    std::size_t page_ = 0;
    std::span<std::uint8_t> bytes_{};
    // The generation of the first copy that sees the page's last write.
    std::vector<std::uint64_t> versions_;

  public:
    WrittenImage() = default;
    WrittenImage(const WrittenImage&) = delete;
    WrittenImage& operator=(const WrittenImage&) = delete;
    // Follow `bytes`, which the caller keeps alive and stable. True when it is
    // the buffer already followed; otherwise every page counts as written.
    bool attach(std::span<std::uint8_t> bytes, std::size_t page) {
        if (!page || bytes.empty()) {
            detach();
            return false;
        }
        const auto pages = (bytes.size() - 1) / page + 1;
        if (page == page_ && bytes.data() == bytes_.data() && bytes.size() == bytes_.size() &&
            versions_.size() == pages)
            return true;
        versions_.assign(pages, 0);
        bytes_ = bytes;
        page_ = page;
        wrote_all();
        return false;
    }
    void detach() noexcept {
        bytes_ = {};
        page_ = 0;
        versions_.clear();
    }
    bool tracked() const noexcept {
        return page_ != 0 && !versions_.empty();
    }
    void wrote(std::size_t page) noexcept {
        if (page < versions_.size())
            versions_[page] = generation_ + 1;
    }
    void wrote_all() noexcept {
        std::fill(versions_.begin(), versions_.end(), generation_ + 1);
    }
    std::span<std::uint8_t> memory() override {
        return bytes_;
    }
    std::size_t page_size() const noexcept override {
        return page_;
    }
    std::span<const std::uint64_t> versions() const noexcept override {
        return versions_;
    }
    void mirror(std::span<std::uint8_t> dst, MirrorStamp& stamp) override {
        if (!tracked() || dst.size() > bytes_.size() || generation_ >= UINT64_MAX - 1) {
            if (const auto count = (std::min)(dst.size(), bytes_.size()))
                std::memcpy(dst.data(), bytes_.data(), count);
            stamp = {};
            return;
        }
        ++generation_;
        if (!stamp.generation || stamp.source != id_ || stamp.length != dst.size() || stamp.generation >= generation_) {
            std::memcpy(dst.data(), bytes_.data(), dst.size());
        } else {
            const auto count = dst.empty() ? 0 : (dst.size() - 1) / page_ + 1;
            for (std::size_t i = 0; i < count;) {
                if (versions_[i] <= stamp.generation) {
                    ++i;
                    continue;
                }
                const auto start = i * page_;
                while (++i < count && versions_[i] > stamp.generation) {
                }
                std::memcpy(dst.data() + start, bytes_.data() + start, (std::min)(i * page_, dst.size()) - start);
            }
        }
        stamp = {id_, generation_, dst.size()};
    }
};
} // namespace dkr::online_stability
