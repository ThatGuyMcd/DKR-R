#pragma once

#include "session.hpp"
#include "performance_trace.hpp"
#include "producer_snapshot.hpp"
#include "theatre_file.hpp"
#include "ultramodern/renderer_context.hpp"
#include <miniz/miniz.h>

#include <algorithm>
#include <array>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <exception>
#include <mutex>
#include <span>
#include <thread>
#include <utility>
#include <vector>

namespace dkr::runtime::time_trial {

// One renderer owns this temporary archive. Only frames actually submitted by
// the local verifier can enter it. Decoding never writes to live guest memory.
class TheatreFrames final {
  public:
    static constexpr std::size_t ImageBytes = 8U * 1024U * 1024U;

    struct Frame {
        OSTask task{};
        FrameStamp stamp;
    };

    explicit TheatreFrames(bool sequential = false) : sequential_(sequential) {
        if (sequential_)
            stream_buffers_.reserve(StreamSpareCapacity);
    }

    ~TheatreFrames() {
        {
            std::lock_guard lock(archive_mutex_);
            stopping_ = true;
        }
        archive_changed_.notify_all();
        if (writer_.joinable())
            writer_.join();
    }

    bool append(const OSTask& task, FrameStamp stamp, std::span<const std::uint8_t, ImageBytes> image,
                graphics_handoff::Snapshot retained = {}) {
        try {
            if (sequential_) {
                if (stamp.progress.updates <= last())
                    return true;
                // The guest waits for the consumer before producing more.
                // Refuse unexpected growth instead of falling back to disk.
                if (streamed_.size() >= StreamCapacity)
                    return false;
                auto& slot = streamed_.emplace_back();
                slot.frame = {task, stamp};
                if (retained && retained.get() == image.data()) {
                    slot.retained = std::move(retained);
                    return true;
                }
                performance_trace::Scope copy(performance_trace::Region::ReplayStreamCopy, ImageBytes);
                if (!stream_buffers_.empty()) {
                    slot.image = std::move(stream_buffers_.back());
                    stream_buffers_.pop_back();
                }
                try {
                    slot.image.assign(image.begin(), image.end());
                } catch (...) {
                    streamed_.pop_back();
                    throw;
                }
                return true;
            }
            return enqueue({task, std::move(stamp)}, image, std::move(retained));
        } catch (const std::exception&) {
            return false;
        }
    }

    unsigned last() const {
        if (sequential_)
            return streamed_.empty() ? 0 : streamed_.back().frame.stamp.progress.updates;
        std::lock_guard lock(archive_mutex_);
        return entries_.empty() ? 0 : entries_.back().frame.stamp.progress.updates;
    }

    bool failed() const {
        std::lock_guard lock(archive_mutex_);
        return archive_failed_;
    }

    const Frame* load(unsigned requested) {
        if (sequential_) {
            if (streamed_.empty())
                return nullptr;
            while (streamed_.size() > 1 && streamed_[1].frame.stamp.progress.updates <= requested) {
                // All later reads are from the buffer still owned by streamed_.
                if (!streamed_.front().image.empty() && stream_buffers_.size() < StreamSpareCapacity)
                    stream_buffers_.push_back(std::move(streamed_.front().image));
                streamed_.pop_front();
            }
            return &streamed_.front().frame;
        }
        std::array<Location, Group> packets;
        std::size_t index, start;
        {
            std::lock_guard lock(archive_mutex_);
            if (archive_failed_ || entries_.empty())
                return nullptr;
            const auto after =
                std::upper_bound(entries_.begin(), entries_.end(), requested, [](unsigned frame, const Entry& entry) {
                    return frame < entry.frame.stamp.progress.updates;
                });
            index = static_cast<std::size_t>(std::max(entries_.begin() + 1, after) - entries_.begin() - 1);
            const auto& selected = entries_[index];
            loaded_frame_ = selected.frame;
            loaded_pending_ = selected.pending;
            // Pending frames are already exact images. Pin this one until the
            // next load, even if the writer commits and retires it meanwhile.
            if (loaded_pending_ || decoded_index_ == index)
                return &loaded_frame_;

            const auto key = index - index % Group;
            start = decoded_index_ && *decoded_index_ >= key && *decoded_index_ < index ? *decoded_index_ + 1 : key;
            for (auto i = start; i <= index; ++i)
                packets[i - start] = entries_[i].location;
        }
        performance_trace::Scope archive_cost(performance_trace::Region::ReplayArchiveRead);
        decoded_.resize(ImageBytes);
        for (auto i = start; i <= index; ++i) {
            if (!decode(packets[i - start], i % Group == 0)) {
                decoded_index_.reset();
                return nullptr;
            }
        }
        decoded_index_ = index;
        return &loaded_frame_;
    }

    std::uint8_t* image() {
        if (!sequential_)
            return loaded_pending_ ? loaded_pending_->get() : decoded_.data();
        auto& slot = streamed_.front();
        return slot.retained ? slot.retained.get() : slot.image.data();
    }

  private:
    static constexpr std::size_t PageBytes = 4096, Pages = ImageBytes / PageBytes;
    static constexpr std::size_t MapBytes = Pages / 8, Group = 45;

    struct Location {
        std::streamoff offset = 0;
        mz_ulong bytes = 0, raw_bytes = 0;
        bool relative_to_start = false;
    };
    using Snapshot = graphics_handoff::Snapshot;
    using PendingImage = std::shared_ptr<Snapshot>;
    struct Entry {
        Frame frame;
        PendingImage pending;
        Location location;
    };

    struct StreamFrame {
        Frame frame;
        std::vector<std::uint8_t> image;
        graphics_handoff::Snapshot retained;
    };
    static constexpr std::size_t StreamCapacity = 12, StreamSpareCapacity = 2;
    bool sequential_;
    std::deque<StreamFrame> streamed_;
    std::vector<std::vector<std::uint8_t>> stream_buffers_;

    bool enqueue(Frame frame, std::span<const std::uint8_t, ImageBytes> image, Snapshot retained) {
        std::unique_lock lock(archive_mutex_);
        if (archive_failed_)
            return false;
        if (!entries_.empty() && frame.stamp.progress.updates <= entries_.back().frame.stamp.progress.updates)
            return true;
        // Bound outstanding raw RDRAM to 32 MiB. A slow disk or encoder
        // backpressures the producer without skipping any seekable frame.
        constexpr std::size_t queue_capacity = 4;
        if (entries_.size() - committed_ >= queue_capacity) {
            performance_trace::Scope wait(performance_trace::Region::ReplayArchiveQueueWait);
            archive_changed_.wait(lock,
                                  [&] { return archive_failed_ || entries_.size() - committed_ < queue_capacity; });
            if (archive_failed_)
                return false;
        }
        if (!retained || retained.get() != image.data()) {
            performance_trace::Scope copy(performance_trace::Region::ReplayStreamCopy, ImageBytes);
            if (!fallback_pool_)
                fallback_pool_.emplace();
            retained = fallback_pool_->acquire();
            std::memcpy(retained.get(), image.data(), ImageBytes);
        }
        if (!writer_.joinable())
            writer_ = std::thread(&TheatreFrames::write_archive, this);
        entries_.push_back({std::move(frame), std::make_shared<Snapshot>(std::move(retained)), {}});
        // Keep one immutable source image for seek checkpoints. Later groups
        // can omit the static pages that would otherwise be recompressed.
        if (entries_.size() == 1)
            initial_image_ = entries_.front().pending;
        lock.unlock();
        archive_changed_.notify_one();
        return true;
    }

    void write_archive() {
        try {
            PendingImage previous;
            std::vector<std::uint8_t> delta, packed;
            std::streamoff offset = 0;
            std::size_t index = 0;
            for (;;) {
                PendingImage pending;
                {
                    std::unique_lock lock(archive_mutex_);
                    archive_changed_.wait(lock, [&] { return stopping_ || index < entries_.size(); });
                    if (stopping_)
                        return;
                    pending = entries_[index].pending;
                }
                performance_trace::Scope archive_cost(performance_trace::Region::ReplayArchiveWrite);
                const auto* image = pending->get();
                std::span<const std::uint8_t> payload(image, ImageBytes);
                const bool key = index % Group == 0;
                bool relative_to_start = false;
                if (index != 0) {
                    // Keep the scratch high-water mark. Clearing and extending a vector
                    // for every dirty page zero-filled bytes immediately overwritten by XOR.
                    if (delta.size() < MapBytes)
                        delta.resize(MapBytes);
                    std::fill_n(delta.begin(), MapBytes, std::uint8_t{0});
                    std::size_t used = MapBytes;
                    const auto* old = key ? initial_image_->get() : previous->get();
                    for (std::size_t page = 0; page < Pages; ++page) {
                        const auto offset = page * PageBytes;
                        if (std::memcmp(old + offset, image + offset, PageBytes) == 0)
                            continue;
                        delta[page / 8] |= 1U << (page % 8);
                        if (delta.size() < used + PageBytes)
                            delta.resize(used + PageBytes);
                        for (std::size_t i = 0; i < PageBytes; ++i)
                            delta[used + i] = old[offset + i] ^ image[offset + i];
                        used += PageBytes;
                    }
                    if (!key || used < payload.size()) {
                        payload = {delta.data(), used};
                        relative_to_start = key;
                    }
                }

                const auto raw_bytes = static_cast<mz_ulong>(payload.size());
                auto bytes = static_cast<mz_ulong>(mz_compressBound(raw_bytes));
                if (packed.size() < bytes)
                    packed.resize(bytes);
                if (mz_compress2(packed.data(), &bytes, payload.data(), raw_bytes, 1) != MZ_OK)
                    break;
                if (index == 0 && !file_.open(true))
                    break;
                file_.stream.write(reinterpret_cast<const char*>(packed.data()), bytes);
                file_.stream.flush();
                if (!file_.stream)
                    break;
                previous = std::move(pending);
                {
                    std::lock_guard lock(archive_mutex_);
                    auto& entry = entries_[index];
                    entry.location = {offset, bytes, raw_bytes, relative_to_start};
                    entry.pending.reset();
                    offset += bytes;
                    committed_ = ++index;
                }
                archive_changed_.notify_one();
            }
        } catch (const std::exception&) {
        }
        {
            std::lock_guard lock(archive_mutex_);
            archive_failed_ = true;
        }
        archive_changed_.notify_all();
    }

    bool decode(const Location& entry, bool key) {
        if (compressed_.size() < entry.bytes)
            compressed_.resize(entry.bytes);
        file_.reader.clear();
        file_.reader.seekg(entry.offset);
        file_.reader.read(reinterpret_cast<char*>(compressed_.data()), entry.bytes);
        if (!file_.reader)
            return false;
        auto size = entry.raw_bytes;
        if (key && !entry.relative_to_start)
            return mz_uncompress(decoded_.data(), &size, compressed_.data(), entry.bytes) == MZ_OK &&
                   size == ImageBytes;
        if (raw_.size() < size)
            raw_.resize(size);
        if (mz_uncompress(raw_.data(), &size, compressed_.data(), entry.bytes) != MZ_OK || size != entry.raw_bytes ||
            size < MapBytes)
            return false;
        if (entry.relative_to_start)
            std::memcpy(decoded_.data(), initial_image_->get(), ImageBytes);
        std::size_t cursor = MapBytes;
        for (std::size_t page = 0; page < Pages; ++page) {
            if (!(raw_[page / 8] & (1U << (page % 8))))
                continue;
            if (size - cursor < PageBytes)
                return false;
            const auto offset = page * PageBytes;
            for (std::size_t i = 0; i < PageBytes; ++i)
                decoded_[offset + i] ^= raw_[cursor + i];
            cursor += PageBytes;
        }
        return cursor == size;
    }

    TheatreFile file_;
    mutable std::mutex archive_mutex_;
    std::condition_variable archive_changed_;
    std::vector<Entry> entries_;
    std::size_t committed_ = 0;
    bool archive_failed_ = false, stopping_ = false;
    std::optional<GraphicsSnapshotPool<ImageBytes>> fallback_pool_;
    Frame loaded_frame_;
    PendingImage initial_image_, loaded_pending_;
    std::vector<std::uint8_t> decoded_, raw_, compressed_;
    std::optional<std::size_t> decoded_index_;
    std::thread writer_;
};

} // namespace dkr::runtime::time_trial
