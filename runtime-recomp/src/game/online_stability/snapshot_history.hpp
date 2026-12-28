#pragma once
#include "ram_mirror.hpp"
#include <algorithm>
#include <array>
#include <cstring>
#include <cstdint>
#include <memory>
#include <new>
#include <optional>
#include <span>
#include <vector>

namespace dkr::online_stability {
// Private rollback history, never network state. Capture directly into a
// bounded pool of full images when it fits the owner's budget.
// This avoids the second full-image copy, page comparison and delta assembly on
// every replay tick. Larger mod worlds retain the existing bounded paged store.
template <class PagedStore> class SnapshotHistory final {
    static constexpr unsigned MaximumWindow = 20;
    // Owner-local outage reserve. Even with 9 frames of input lead, this
    // stays below the 48-frame receive horizon. Never a launch setting.
    static constexpr unsigned RecoveryWindow = 29;
    static constexpr unsigned DirectSlots = 24, ExtendedWindow = 37;
    // During a long outage the last six preallocated images become a reference,
    // a reconstruction buffer and four blocks holding four independent deltas
    // each. The number of full-image allocations and 512 MiB ceiling stay fixed.
    struct Delta {
        std::uint32_t frame = 0;
        std::uint64_t hash = 0;
        std::size_t used = 0;
        bool valid = false;
    };
    std::array<Delta, 16> deltas_{};
    bool compact_ = false;
    static constexpr std::size_t Chunk = 4096;
    bool recovery_attempted_ = false;
    struct Slot {
        std::unique_ptr<std::uint8_t[]> image;
        std::uint32_t frame = 0;
        std::uint64_t hash = 0;
        bool valid = false;
        MirrorStamp mirror{};
    };
    std::size_t bytes_ = 0, count_ = 0;
    std::array<Slot, RecoveryWindow + 1> slots_;
    std::unique_ptr<PagedStore> paged_;
    std::optional<std::uint32_t> staged_;
    std::uint32_t protected_until_ = 0, retired_frontier_ = 0;
    Slot* find(std::uint32_t frame) {
        const auto it =
            std::find_if(slots_.begin(), slots_.end(), [&](const auto& s) { return s.valid && s.frame == frame; });
        return it == slots_.end() ? nullptr : &*it;
    }
    const Slot* find(std::uint32_t frame) const {
        return const_cast<SnapshotHistory*>(this)->find(frame);
    }
    std::uint8_t* delta_data(std::size_t index) const {
        return slots_[DirectSlots + 2 + index / 4].image.get() + (index % 4) * (bytes_ / 4);
    }
    const Delta* delta(std::uint32_t frame) const {
        if (compact_)
            for (const auto& d : deltas_)
                if (d.valid && d.frame == frame)
                    return &d;
        return nullptr;
    }
    std::span<const std::uint8_t> expand(const Delta& d) const {
        const auto* src = delta_data(std::size_t(&d - deltas_.data()));
        auto* dst = slots_[DirectSlots + 1].image.get();
        std::memcpy(dst, slots_[DirectSlots].image.get(), bytes_);
        for (std::size_t cursor = 0; cursor < d.used;) {
            std::uint32_t offset;
            if (d.used - cursor < sizeof(offset))
                return {};
            std::memcpy(&offset, src + cursor, sizeof(offset));
            cursor += sizeof(offset);
            if (offset >= bytes_)
                return {};
            const auto n = std::min(Chunk, bytes_ - offset);
            if (n > d.used - cursor)
                return {};
            std::memcpy(dst + offset, src + cursor, n);
            cursor += n;
        }
        return {dst, bytes_};
    }
    Slot* spare() {
        const auto end = compact_ ? slots_.begin() + DirectSlots : slots_.end();
        const auto it = std::find_if(slots_.begin(), end, [](const auto& s) { return s.image && !s.valid; });
        return it == end ? nullptr : &*it;
    }
    std::size_t images() const {
        return std::count_if(slots_.begin(), slots_.end(), [](const auto& s) { return bool(s.image); });
    }
    void trim_direct() {
        if (compact_) {
            if (count_ == RecoveryWindow + 1 ||
                std::any_of(deltas_.begin(), deltas_.end(), [](const auto& d) { return d.valid; }))
                return;
            compact_ = false;
        }
        auto retained = images();
        const auto correction =
            protected_until_ >= retired_frontier_ ? std::size_t(protected_until_ - retired_frontier_) + 1 : 0;
        const auto required = std::max(count_, correction);
        for (auto it = slots_.rbegin(); it != slots_.rend() && retained > required; ++it)
            if (it->image && !it->valid) {
                it->image.reset();
                it->mirror = {};
                --retained;
            }
    }

  public:
    SnapshotHistory(std::size_t bytes, unsigned window, std::size_t budget) : bytes_(bytes), count_(window + 1U) {
        constexpr auto overhead = sizeof(slots_) + sizeof(deltas_);
        if (bytes && window <= MaximumWindow && budget >= overhead && count_ <= (budget - overhead) / bytes) {
            for (unsigned i = 0; i < count_; ++i)
                slots_[i].image.reset(new std::uint8_t[bytes]);
        } else
            paged_ = std::make_unique<PagedStore>(bytes, MaximumWindow + 8U, 4U, 2U, true);
    }
    bool direct() const {
        return !paged_;
    }
    // Growth allocates only additional images. Existing images, hashes and
    // outstanding speculative history keep their identity. Failed growth
    // releases its staged allocations and leaves the active pool unchanged.
    bool reserve_window(unsigned window, std::size_t budget, std::uint32_t preserve_until = 0) {
        if (window < 2 || window > MaximumWindow)
            return false;
        return resize_direct(window, budget, preserve_until);
    }
    bool reserve_recovery(std::size_t budget) {
        if (paged_ || count_ != MaximumWindow + 1 || recovery_attempted_ || staged_)
            return false;
        recovery_attempted_ = true;
        if (!resize_direct(RecoveryWindow, budget, 0))
            return false;
        compact_ = bytes_ >= Chunk * 8 && bytes_ <= UINT32_MAX;
        return true;
    }
    unsigned prediction_limit(unsigned negotiated) const {
        return negotiated == MaximumWindow && count_ == RecoveryWindow + 1
                   ? (compact_ ? ExtendedWindow : RecoveryWindow)
                   : negotiated;
    }
    // Called before starting a tick. If even one page won't fit, keep the
    // complete original and wait for real input instead of dropping a proof.
    bool make_room() {
        if (!compact_ || spare())
            return true;
        if (staged_)
            return false;
        const auto free = std::find_if(deltas_.begin(), deltas_.end(), [](const auto& d) { return !d.valid; });
        if (free == deltas_.end())
            return false;
        auto& s = *std::min_element(slots_.begin(), slots_.begin() + DirectSlots,
                                    [](const auto& a, const auto& b) { return a.frame < b.frame; });
        auto* reference = slots_[DirectSlots].image.get();
        auto* dst = delta_data(std::size_t(free - deltas_.begin()));
        std::size_t used = 0;
        if (std::none_of(deltas_.begin(), deltas_.end(), [](const auto& d) { return d.valid; })) {
            std::memcpy(reference, s.image.get(), bytes_);
        } else {
            for (std::size_t at = 0; at < bytes_; at += Chunk) {
                const auto n = std::min(Chunk, bytes_ - at);
                if (!std::memcmp(reference + at, s.image.get() + at, n))
                    continue;
                const auto offset = std::uint32_t(at);
                if (used + sizeof(offset) + n > bytes_ / 4)
                    return false;
                std::memcpy(dst + used, &offset, sizeof(offset));
                used += sizeof(offset);
                std::memcpy(dst + used, s.image.get() + at, n);
                used += n;
            }
        }
        *free = {s.frame, s.hash, used, true};
        s.valid = false;
        return true;
    }

  private:
    bool resize_direct(unsigned window, std::size_t budget, std::uint32_t preserve_until) {
        if (staged_)
            return false;
        if (paged_)
            return paged_->allocated_bytes() <= budget;
        const auto required = std::size_t(window) + 1, have = images();
        const auto extra = required > have ? required - have : 0;
        if (budget < allocated_bytes() || extra > (budget - allocated_bytes()) / bytes_)
            return false;
        std::array<std::unique_ptr<std::uint8_t[]>, RecoveryWindow + 1> pending;
        for (std::size_t i = 0; i < extra; ++i) {
            pending[i].reset(new (std::nothrow) std::uint8_t[bytes_]);
            if (!pending[i])
                return false;
        }
        std::size_t next = 0;
        for (auto& slot : slots_)
            if (!slot.image && next < extra)
                slot.image = std::move(pending[next++]);
        if (required < count_) {
            protected_until_ = std::max(protected_until_, preserve_until);
            for (const auto& slot : slots_)
                if (slot.valid)
                    protected_until_ = std::max(protected_until_, slot.frame);
        }
        count_ = required;
        trim_direct();
        return true;
    }

  public:
    std::span<std::uint8_t> staging(std::uint32_t frame, MirrorStamp* previous = nullptr) {
        staged_.reset();
        if (paged_ || find(frame) || delta(frame))
            return {};
        auto* slot = spare();
        if (!slot)
            return {};
        staged_ = frame;
        if (previous)
            *previous = slot->mirror;
        slot->mirror = {};
        return {slot->image.get(), bytes_};
    }
    bool save(std::uint32_t frame, std::span<const std::uint8_t> state, std::uint64_t hash, MirrorStamp mirror = {}) {
        if (paged_)
            return paged_->save(frame, state, hash);
        if (state.size() != bytes_)
            return false;
        if (find(frame) || delta(frame))
            return false;
        auto* slot = spare();
        if (!slot)
            return false;
        auto* target = slot->image.get();
        if (state.data() == target) {
            if (staged_ != frame)
                return false;
            slot->mirror = mirror;
        } else {
            slot->mirror = {};
            std::memcpy(target, state.data(), bytes_);
        }
        slot->frame = frame;
        slot->hash = hash;
        slot->valid = true;
        staged_.reset();
        return true;
    }
    // A returned view lasts only until the next read or mutation. Compact
    // images share one reconstruction buffer, always checked before restore.
    // Paged history always reconstructs into the caller's private buffer.
    std::span<const std::uint8_t> retained(std::uint32_t frame, std::uint64_t& hash,
                                           MirrorStamp* mirror = nullptr) const {
        if (const auto* d = delta(frame)) {
            if (mirror)
                *mirror = {};
            hash = d->hash;
            return expand(*d);
        }
        const auto* slot = paged_ ? nullptr : find(frame);
        if (!slot)
            return {};
        if (mirror)
            *mirror = slot->mirror;
        hash = slot->hash;
        return {slot->image.get(), bytes_};
    }
    bool load(std::uint32_t frame, std::span<std::uint8_t> state, std::uint64_t* hash = nullptr) const {
        if (paged_)
            return paged_->load(frame, state, hash);
        std::uint64_t saved = 0;
        const auto view = retained(frame, saved);
        if (view.empty() || state.size() != bytes_)
            return false;
        std::memcpy(state.data(), view.data(), bytes_);
        if (hash)
            *hash = saved;
        return true;
    }
    void discard_after(std::uint32_t frame) {
        staged_.reset();
        if (paged_) {
            paged_->discard_after(frame);
            return;
        }
        if (compact_)
            for (auto& d : deltas_)
                if (d.valid && d.frame > frame)
                    d.valid = false;
        for (auto& slot : slots_)
            if (slot.valid && slot.frame > frame)
                slot.valid = false;
        trim_direct();
    }
    void retire_before(std::uint32_t frame) {
        if (paged_) {
            paged_->retire_before(frame);
            return;
        }
        if (compact_)
            for (auto& d : deltas_)
                if (d.valid && d.frame < frame)
                    d.valid = false;
        retired_frontier_ = std::max(retired_frontier_, frame);
        for (auto& slot : slots_)
            if (slot.valid && slot.frame < frame)
                slot.valid = false;
        if (!staged_)
            trim_direct();
    }
    void trim_spares(std::size_t budget) {
        if (paged_)
            paged_->trim_spares(budget);
    }
    std::size_t allocated_bytes() const {
        return paged_ ? paged_->allocated_bytes() : bytes_ * images() + sizeof(slots_) + sizeof(deltas_);
    }
};
} // namespace dkr::online_stability
