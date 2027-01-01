#pragma once
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <iterator>
#include <list>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace dkr::runtime::texture_warm {
// A stream result leaves its queue before the worker submits its GPU barrier
// and publishes the replacement map. Count that interval under the same queue
// lock used to take the batch, through publication on the worker thread.
inline std::atomic<const void*> opening_cache{nullptr};
inline std::atomic<unsigned> publishing{0};
struct OpeningBatch {
    bool tracked = false;
    void begin(const void* cache) {
        tracked = opening_cache.load(std::memory_order_acquire) == cache;
        if (tracked)
            publishing.fetch_add(1, std::memory_order_relaxed);
    }
    ~OpeningBatch() {
        if (tracked)
            publishing.fetch_sub(1, std::memory_order_release);
    }
};

// Presentation thread only. Let the actual opening display lists choose
// what to warm, using the existing priority and eviction rules. Never block
// the streaming workers or delay gameplay waiting for an unrelated level.
struct Opening {
    double started = -1, quiet_since = -1;
    std::uint64_t submitted = 0, quiet_submission = 0;
    void reset(const void* cache = nullptr) {
        started = quiet_since = -1;
        submitted = quiet_submission = 0;
        opening_cache.store(cache, std::memory_order_release);
    }
    void arm_if_requested(std::atomic<bool>& request, const void* cache, bool user_packs) {
        if (cache && request.exchange(false))
            reset(user_packs ? cache : nullptr);
    }
    template <class CacheType> bool ready(CacheType& cache, double now) {
        if (opening_cache.load(std::memory_order_acquire) != &cache)
            return true;
        if (started < 0)
            started = now;
        if (now - started >= 3.0) {
            reset();
            return true;
        }
        std::unique_lock uploads(cache.uploadQueueMutex, std::defer_lock);
        std::unique_lock streams(cache.streamDescStackMutex, std::defer_lock);
        const bool idle = submitted && std::try_lock(uploads, streams) == -1 && !publishing.load() &&
                          cache.uploadQueue.empty() && cache.resolvedPathQueue.empty() &&
                          cache.streamResultQueue.empty() && cache.streamDescStack.empty() &&
                          cache.streamDescStackActiveCount == 0;
        // Interpolated UI polls can outnumber game display lists. Let a new
        // list sample the published map before uncovering the first scene.
        // A static menu may have no next list, so cap the quiet wait at two
        // 30 Hz intervals. Any observed upload restarts that wait.
        if (!idle) {
            quiet_since = -1;
        } else if (quiet_since < 0) {
            quiet_since = now;
            quiet_submission = submitted;
        } else if (submitted != quiet_submission || now - quiet_since >= 2.0 / 30.0) {
            reset();
            return true;
        }
        return false;
    }
};
inline Opening opening;

constexpr std::size_t MiB = 1024u * 1024u;
struct Image {
    std::shared_ptr<unsigned char> pixels;
    int width = 0, height = 0;
    std::uint64_t size() const {
        return width > 0 && height > 0 ? std::uint64_t(width) * height * 4 : 0;
    }
};

// Keep exact encoded bytes with each immutable decode. Reordering packs, a
// changed archive, and two layers sharing a filename need no path invalidation.
class Cache {
    struct Entry {
        std::uint64_t hash;
        std::vector<std::uint8_t> encoded;
        Image image;
        std::size_t cost() const {
            return encoded.size() + image.size();
        }
    };
    using List = std::list<Entry>;
    List entries_;
    std::unordered_map<std::uint64_t, List::iterator> by_hash_;
    std::mutex mutex_;
    std::size_t limit_, used_ = 0;

  public:
    explicit Cache(std::size_t limit) : limit_(limit) {}

    template <class Decode> Image get(std::uint64_t hash, const std::vector<std::uint8_t>& bytes, Decode decode) {
        if (bytes.empty() || bytes.size() >= limit_)
            return decode();
        {
            std::lock_guard lock(mutex_);
            auto it = by_hash_.find(hash);
            if (it != by_hash_.end() && it->second->encoded == bytes) {
                entries_.splice(entries_.begin(), entries_, it->second);
                return it->second->image;
            }
        }
        // Never keep the cache lock while decoding a PNG or doing file I/O.
        auto image = decode();
        if (!image.pixels || !image.size() || image.size() > limit_ - bytes.size())
            return image;
        try {
            // Retire old PNG buffers after unlocking. Large image frees can
            // otherwise block every loader, including hits on unrelated packs.
            List retired;
            Entry fresh{hash, bytes, image};
            std::lock_guard lock(mutex_);
            if (auto it = by_hash_.find(hash); it != by_hash_.end())
                return it->second->encoded == bytes ? it->second->image : image;
            while (!entries_.empty() && (entries_.size() >= 512 || used_ + fresh.cost() > limit_)) {
                used_ -= entries_.back().cost();
                by_hash_.erase(entries_.back().hash);
                retired.splice(retired.begin(), entries_, std::prev(entries_.end()));
            }
            entries_.push_front(std::move(fresh));
            try {
                by_hash_.emplace(hash, entries_.begin());
            } catch (...) {
                retired.splice(retired.begin(), entries_, entries_.begin());
                throw;
            }
            used_ += entries_.front().cost();
        } catch (const std::bad_alloc&) {
            // Caching is optional. The successful decode can still be uploaded.
        }
        return image;
    }
};

// These are weak CPU identities, never GPU handles. Only retain permanent
// built-in preloads whose exact bytes were checked on this reload. Streamed
// images keep their existing reference counts and eviction path.
struct Menu {
    std::optional<std::uint32_t> layer;
    std::unordered_map<std::string, std::weak_ptr<unsigned char>> uploaded;

    template <class Map, class Images, class Retire>
    std::size_t retire(Map& map, Images& images, std::uint32_t next, Retire clear) {
        decltype(map.loadedTextureMap) keep;
        std::uint64_t total = 0;
        if (layer && !images.empty()) {
            keep.reserve(images.size());
            for (auto& image : images) {
                auto prior = uploaded.find(image.path);
                if (prior == uploaded.end() || !image.rgba || prior->second.lock() != image.rgba)
                    continue;
                const auto old = map.hashFromRelativePath(*layer, image.path);
                const auto key = map.hashFromRelativePath(next, image.path);
                auto it = map.loadedTextureMap.find(old);
                if (it == map.loadedTextureMap.end() || keep.count(key))
                    continue;
                auto& entry = it->second;
                if (entry.fileSystemIndex != *layer || entry.relativePath != image.path || !entry.texture ||
                    entry.references || map.loadedTextureReverseMap.count(entry.texture))
                    continue;
                total += entry.texture->memorySize;
                auto node = map.loadedTextureMap.extract(it);
                node.key() = key;
                node.mapped().fileSystemIndex = next;
                keep.insert(std::move(node));
                image.uploaded = true;
            }
        }
        clear();
        map.loadedTextureMap.swap(keep);
        map.usedTexturePoolSize += total;
        map.cachedTexturePoolSize += total;
        return map.loadedTextureMap.size();
    }
};

inline bool show_feedback(bool active, bool blocked) {
    return active && blocked;
}
} // namespace dkr::runtime::texture_warm
