#include "experimental_presentation.hpp"
#include "experimental_checkpoint_hash.hpp"
#include "experimental_performance.hpp"
#include "online_presentation/correction_lifetime.hpp"
#include <cstring>
#include <array>
#include <condition_variable>
#include <new>
#include "../online_stability/tracked_ram.hpp"
#if defined(__linux__) && !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
#endif

namespace dkr::runtime::netplay::experimental {
#if defined(__linux__) && !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)
RenderSnapshot::Storage::Image::Mapping::~Mapping() {
    if (!bytes.empty())
        munmap(bytes.data(), bytes.size());
    if (fd >= 0)
        close(fd);
}
void RenderSnapshot::Storage::Image::resize(std::size_t bytes) {
    if (mapped_ && mapped_->bytes.size() == bytes)
        return;
    mapped_.reset();
#ifdef MFD_CLOEXEC
    // Allocate once per pooled image. Preallocate all pages before touching
    // them. Restricted environments keep using the ordinary vector path.
    if (fallback_.empty()) {
        auto buffer = std::make_unique<Mapping>();
        buffer->fd = memfd_create("dkr-display", MFD_CLOEXEC);
        if (buffer->fd >= 0 && posix_fallocate(buffer->fd, 0, off_t(bytes)) == 0) {
            void* memory = mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, buffer->fd, 0);
            if (memory != MAP_FAILED) {
                buffer->bytes = {static_cast<std::uint8_t*>(memory), bytes};
                mapped_ = std::move(buffer);
                return;
            }
        }
    }
#endif
    fallback_.resize(bytes);
}
std::span<std::uint8_t> RenderSnapshot::Storage::Image::private_view() const {
    if (!mapped_)
        return {};
    const auto size = mapped_->bytes.size();
    void* view = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_PRIVATE, mapped_->fd, 0);
    if (view == MAP_FAILED)
        return {};
    return {static_cast<std::uint8_t*>(view), size};
}
#endif
struct SubmissionDomain {
    std::mutex mutex;
    std::condition_variable ready; // Predicate is protected by the mailbox mutex.
    std::uint64_t epoch = 0, generation = 0;
    std::size_t in_flight = 0, consumers = 0;
    bool alive = true;
    CorrectionLifetime<RenderSnapshot> corrections;
    std::optional<std::uint32_t> submitted;
    // Two queued immutable images + latest pending + publication candidate,
    // one decoder, INCLUDING cached capacity: 80 MiB vanilla / 120 MiB
    // with portable code storage. Slot count never grows into a FIFO.
    std::mutex buffers_mutex;
    std::array<RenderSnapshot::Storage, 4> images;
    std::vector<std::uint8_t> decoder;
#if defined(__linux__) && !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)
    std::span<std::uint8_t> private_decoder;
#endif
    bool decoder_busy = false;
#ifdef _WIN32
    std::unique_ptr<online_stability::TrackedRam> tracked;
    online_stability::MirrorStamp previous{};
#endif
    PresentationMailbox::BufferStatistics buffers;
    RenderSnapshot::Storage acquire_image(std::size_t bytes, std::span<const dkr_owned_draw_event> events) {
        std::scoped_lock lock(buffers_mutex);
        for (auto& image : images)
            if (!image.ram.empty()) {
                image.ram.resize(bytes);
                const bool allocate = events.size() > image.events.capacity();
                // Reserve once to the admission limit, never grow a per-tick
                // vector. A failure leaves this free slot's RAM available; no
                // allocation/lease count is claimed before all copying succeeds.
                if (allocate)
                    image.events.reserve(DKR_OWNED_MAX_DRAW_EVENTS);
                if (events.empty())
                    image.events.clear();
                else
                    image.events.assign(events.begin(), events.end());
                if (allocate)
                    ++buffers.metadata_allocations;
                else if (!events.empty())
                    ++buffers.metadata_reuses;
                ++buffers.image_reuses;
                return std::move(image);
            }
        if (buffers.image_allocations == images.size())
            throw std::bad_alloc();
        RenderSnapshot::Storage image;
        image.ram.resize(bytes);
        if (!events.empty())
            image.events.reserve(DKR_OWNED_MAX_DRAW_EVENTS);
        if (!events.empty())
            image.events.assign(events.begin(), events.end());
        ++buffers.image_allocations;
        if (!events.empty())
            ++buffers.metadata_allocations;
        return image;
    }
    void release_image(RenderSnapshot::Storage image) noexcept {
        std::scoped_lock lock(buffers_mutex);
        for (auto& destination : images)
            if (destination.ram.empty()) {
                destination = std::move(image);
                return;
            }
        std::terminate(); // A duplicated release is an ownership error, never spill memory.
    }
    std::span<std::uint8_t> acquire_decoder(const RenderSnapshot& snapshot) {
        const auto bytes = snapshot.bytes();
        {
            std::scoped_lock lock(buffers_mutex);
            if (decoder_busy)
                throw std::bad_alloc();
#ifdef _WIN32
            if (tracked && tracked->memory().size() != bytes.size()) {
                tracked.reset();
                previous = {};
            }
            if (!tracked && decoder.empty() && snapshot.storage_.mirror.source) {
                SYSTEM_INFO info{};
                GetSystemInfo(&info);
                if (info.dwPageSize) {
                    auto allocation = std::make_unique<online_stability::TrackedRam>(bytes.size(), info.dwPageSize);
                    if (allocation->valid())
                        tracked = std::move(allocation);
                }
            }
            if (!tracked)
#elif defined(__linux__) && !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)
            // Never coexist with a fallback allocation. A failed private
            // mapping falls back permanently for this submission domain.
            if (decoder.empty())
                private_decoder = snapshot.storage_.ram.private_view();
            if (private_decoder.empty())
#endif
                decoder.resize(bytes.size());
            decoder_busy = true;
            if (buffers.decode_allocations)
                ++buffers.decode_reuses;
            else
                ++buffers.decode_allocations;
        }
        // No fallible work after claiming. The domain stays alive through
        // the snapshot lease and no other consumer may acquire this buffer.
#ifdef _WIN32
        if (tracked) {
            tracked->decode(bytes, snapshot.storage_.mirror, snapshot.storage_.versions, previous);
            return tracked->memory();
        }
#elif defined(__linux__) && !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)
        if (!private_decoder.empty())
            return private_decoder;
#endif
        std::memcpy(decoder.data(), bytes.data(), bytes.size());
        return decoder;
    }
    void release_decoder() noexcept {
        std::scoped_lock lock(buffers_mutex);
#if defined(__linux__) && !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)
        // All private writes disappear before the lease can be reused.
        if (!private_decoder.empty()) {
            munmap(private_decoder.data(), private_decoder.size());
            private_decoder = {};
        }
#endif
        decoder_busy = false;
    }
};
namespace {
bool valid(RenderDescriptor d, std::span<const std::uint8_t> ram) {
    if ((ram.size() != PresentationMailbox::kImageBytes && ram.size() != PresentationMailbox::kCodeImageBytes) ||
        d.frame == UINT32_MAX || d.black > 1 || d.display_start < 0x80000000U || (d.display_start & 7) ||
        (d.display_end & 7) || d.display_end < d.display_start || d.display_end - d.display_start < 16 ||
        d.display_end > 0x80800000U || d.framebuffer < 0x80000000U || d.framebuffer > 0x80800000U - 320U * 240U * 2U ||
        (d.framebuffer & 7) || d.depthbuffer < 0x80000000U || d.depthbuffer > 0x80800000U - 320U * 240U * 2U ||
        (d.depthbuffer & 7))
        return false;
    std::uint32_t words[4];
    std::memcpy(words, ram.data() + d.display_end - 0x80000000U - 16, sizeof(words));
    return words[0] == 0xE9000000U && !words[1] && words[2] == 0xB8000000U && !words[3];
}
} // namespace
RenderSnapshot::RenderSnapshot(std::uint64_t epoch, std::uint64_t generation, RenderDescriptor descriptor,
                               std::span<const std::uint8_t> ram, std::span<const dkr_owned_draw_event> events,
                               std::shared_ptr<SubmissionDomain> domain,
                               std::shared_ptr<const LocalSceneryScene> scenery, online_stability::RamSource* source,
                               const online_stability::MirrorStamp& captured)
    : epoch_(epoch), generation_(generation), descriptor_(descriptor), local_scenery_(std::move(scenery)),
      domain_(std::move(domain)), storage_(domain_->acquire_image(ram.size(), events)) {
#if defined(__linux__) && !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)
    if (!captured.source || !source || source->memory().data() != ram.data() ||
        !source->copy_capture(storage_.ram, storage_.mirror, captured)) {
        storage_.mirror = {};
        std::memcpy(storage_.ram.data(), ram.data(), ram.size());
    }
#else
    (void)captured;
    online_stability::copy_ram(storage_.ram, ram.data(), source, &storage_.mirror);
#endif
#ifdef _WIN32
    // Capture producer metadata on the simulation thread only. A decoder
    // can lag behind, and never dereferences the live RAM or its write map.
    if (storage_.mirror.source && source) {
        auto history = source->versions();
        try {
            storage_.versions.assign(history.begin(), history.end());
        } catch (const std::bad_alloc&) {
            storage_.versions.clear();
            storage_.mirror = {};
        }
    } else
        storage_.versions.clear();
#endif
}
std::uint64_t RenderSnapshot::hash() const {
    std::call_once(hash_once_, [this] { hash_ = checkpoint_hash(storage_.ram); });
    return hash_;
}
RenderSnapshot::~RenderSnapshot() {
    if (consumed_) {
        std::scoped_lock lock(domain_->mutex);
        --domain_->consumers;
    }
    domain_->release_image(std::move(storage_));
}
std::unique_ptr<SubmissionPermit> SubmissionPermit::acquire(std::shared_ptr<const RenderSnapshot> snapshot) {
    if (!snapshot)
        return {};
    // Allocate BEFORE claiming. Allocation failure cannot strand a drain count.
    std::unique_ptr<SubmissionPermit> permit;
    try {
        permit.reset(new SubmissionPermit(snapshot));
    } catch (...) {
        return {};
    }
    auto& domain = *snapshot->domain_;
    std::scoped_lock lock(domain.mutex);
    if (!domain.alive || domain.epoch != snapshot->epoch() || !domain.corrections.can_submit(snapshot.get())) {
        // An unclaimed candidate must not run the counted-release destructor.
        permit->snapshot_.reset();
        return {};
    }
    domain.submitted = snapshot->descriptor().frame;
    domain.corrections.submitted(*domain.submitted);
    ++domain.in_flight;
    return permit;
}
void RenderSnapshot::note_browser_submission() const {
    std::scoped_lock lock(domain_->mutex);
    if (domain_->alive && domain_->epoch == epoch_ && domain_->corrections.eligible(this))
        domain_->submitted = descriptor_.frame;
}
bool PresentationMailbox::already_submitted(std::uint64_t epoch, std::uint32_t frame) const {
    std::scoped_lock lock(domain_->mutex);
    if (domain_->epoch != epoch)
        return false;
    return domain_->submitted == frame || domain_->corrections.displaying(frame);
}
bool PresentationMailbox::begin_display(const std::shared_ptr<const RenderSnapshot>& snapshot) {
    std::scoped_lock lock(mutex_);
    if (!snapshot || active_.lock() != snapshot || snapshot->epoch() != epoch_)
        return false;
    std::scoped_lock domain_lock(domain_->mutex);
    return domain_->corrections.begin_display(snapshot.get());
}
SubmissionPermit::~SubmissionPermit() {
    if (!snapshot_)
        return;
    auto& domain = *snapshot_->domain_;
    std::scoped_lock lock(domain.mutex);
    --domain.in_flight;
}
PresentationMailbox::PresentationMailbox() : domain_(std::make_shared<SubmissionDomain>()) {}
PresentationMailbox::~PresentationMailbox() {
    std::scoped_lock lock(domain_->mutex);
    domain_->alive = false;
}
DecodeWorkspace::DecodeWorkspace(std::shared_ptr<const RenderSnapshot> snapshot)
    : snapshot_(std::move(snapshot)), ram_(snapshot_->domain_->acquire_decoder(*snapshot_)) {}
std::unique_ptr<DecodeWorkspace> DecodeWorkspace::create(std::shared_ptr<const RenderSnapshot> snapshot) {
    performance::Scope timing(performance::Stage::Decode);
    if (!snapshot || snapshot->decoder_claimed_.exchange(true, std::memory_order_acq_rel))
        return {};
    try {
        return std::unique_ptr<DecodeWorkspace>(new DecodeWorkspace(snapshot));
    } catch (...) {
        snapshot->decoder_claimed_.store(false, std::memory_order_release);
        return {};
    }
}
DecodeWorkspace::~DecodeWorkspace() {
    // Release writable payload BEFORE another caller can claim this lease.
    snapshot_->domain_->release_decoder();
    snapshot_->decoder_claimed_.store(false, std::memory_order_release);
}
bool PresentationMailbox::begin_epoch(std::uint64_t epoch) {
    std::scoped_lock lock(mutex_);
    if (!epoch || epoch <= epoch_ || generation_ == UINT64_MAX || !active_.expired())
        return false;
    {
        std::scoped_lock domain_lock(domain_->mutex);
        if (domain_->consumers)
            return false;
    }
    pending_.reset();
    display_reserved_ = false;
    last_frame_.reset();
    epoch_ = epoch;
    ++generation_;
    {
        std::scoped_lock domain_lock(domain_->mutex);
        domain_->epoch = epoch_;
        domain_->generation = generation_;
        domain_->corrections.reset();
        domain_->submitted.reset();
    }
    return true;
}
bool PresentationMailbox::validate_without_display() {
    std::scoped_lock lock(mutex_);
    if (epoch_ || pending_ || !active_.expired())
        return false;
    validation_only_ = true;
    return true;
}
bool PresentationMailbox::publish(std::uint64_t epoch, RenderDescriptor descriptor, std::span<const std::uint8_t> ram,
                                  std::span<const dkr_owned_draw_event> events,
                                  std::shared_ptr<const LocalSceneryScene> scenery, online_stability::RamSource* source,
                                  const online_stability::MirrorStamp& captured) {
    performance::Scope timing(performance::Stage::Publish);
    std::scoped_lock producer_lock(producer_mutex_);
    if (events.size() > DKR_OWNED_MAX_DRAW_EVENTS)
        return false;
    for (const auto& e : events)
        if (!dkr_owned_draw_event_valid(&e))
            return false;
    std::uint64_t generation;
    {
        std::scoped_lock lock(mutex_);
        if (!epoch_ || epoch != epoch_ || (last_frame_ && descriptor.frame <= *last_frame_) || !valid(descriptor, ram))
            return false;
        if (validation_only_) {
            // No display consumer or immutable leases exist. Keep the same
            // epoch, monotonicity, descriptor and draw-event checks without
            // copying the entire render image just to discard it.
            last_frame_ = descriptor.frame;
            return true;
        }
        generation = generation_;
    }
    // Allocate/validate before replacing the previous pending frame. Failure
    // leaves that frame intact; at most four payload images can exist here.
    try {
        auto candidate = std::shared_ptr<const RenderSnapshot>(new RenderSnapshot(
            epoch, generation, descriptor, ram, events, domain_, std::move(scenery), source, captured));
        std::unique_lock lock(mutex_);
        // Never enqueue a stale candidate if correction/scene retirement won
        // the race while its immutable image was being copied.
        if (epoch != epoch_ || generation != generation_ || (last_frame_ && descriptor.frame <= *last_frame_))
            return false;
        {
            std::scoped_lock domain_lock(domain_->mutex);
            if (!domain_->corrections.publish(candidate))
                return false;
            // The display owner checked queue capacity before parking. Give
            // it this exact lease now, even if the scheduler wakes it after
            // the producer receives a correction. No extra buffered image.
            display_reserved_ = display_waiting_ && domain_->corrections.begin_display(candidate.get());
        }
        candidate->queued_ = std::chrono::steady_clock::now();
        pending_ = std::move(candidate);
        last_frame_ = descriptor.frame;
        lock.unlock();
        domain_->ready.notify_one();
        return true;
    } catch (...) {
        return false;
    }
}
std::shared_ptr<const RenderSnapshot> PresentationMailbox::take() {
    std::scoped_lock lock(mutex_);
    if (display_waiting_)
        return {};
    return take_locked(false);
}
std::shared_ptr<const RenderSnapshot> PresentationMailbox::wait_for_display() {
    std::unique_lock lock(mutex_);
    if (display_waiting_ || !active_.expired())
        return {};
    display_waiting_ = true;
    domain_->ready.wait_for(lock, std::chrono::milliseconds(3), [&] { return bool(pending_); });
    display_waiting_ = false;
    return take_locked(true);
}
std::shared_ptr<const RenderSnapshot> PresentationMailbox::take_locked(bool display) {
    if (!active_.expired() || !pending_)
        return {};
    // Reserve the exact lease before a rewind can invalidate an unclaimed
    // image. A replacement or a scene reset can still revoke this claim.
    std::unique_lock domain_lock(domain_->mutex);
    if (display_reserved_) {
        // Never renew a corrected lease on wake. Discard it if it expired.
        display_reserved_ = false;
        if (!domain_->corrections.can_submit(pending_.get())) {
            domain_lock.unlock();
            pending_.reset();
            return {};
        }
    } else if (display && !domain_->corrections.begin_display(pending_.get()))
        return {};
    auto result = std::move(pending_);
    result->taken_ = std::chrono::steady_clock::now();
    active_ = result;
    result->consumed_ = true;
    ++domain_->consumers;
    return result;
}
bool PresentationMailbox::finish_decode(const std::shared_ptr<const RenderSnapshot>& snapshot) {
    std::scoped_lock lock(mutex_);
    if (!snapshot)
        return false;
    const auto active = active_.lock();
    if (!active || active != snapshot || active->decoder_claimed_.load(std::memory_order_acquire))
        return false;
    active_.reset();
    return true;
}
bool PresentationMailbox::invalidate_from(std::uint64_t epoch, std::uint32_t first) {
    std::scoped_lock lock(mutex_);
    if (!epoch_ || epoch != epoch_ || generation_ == UINT64_MAX || first == UINT32_MAX || !last_frame_ ||
        first > *last_frame_)
        return false;
    retire_locked(first);
    return true;
}
bool PresentationMailbox::retire_for_restore(std::uint64_t epoch, std::uint32_t first) {
    std::scoped_lock lock(mutex_);
    if (!epoch_ || epoch != epoch_ || generation_ == UINT64_MAX || first == UINT32_MAX)
        return false;
    retire_locked(first);
    return true;
}
bool PresentationMailbox::retire_for_correction(std::uint64_t epoch, std::uint32_t first) {
    std::scoped_lock lock(mutex_);
    if (!epoch_ || epoch != epoch_ || generation_ == UINT64_MAX || first == UINT32_MAX)
        return false;
    retire_locked(first, true);
    return true;
}
void PresentationMailbox::retire_locked(std::uint32_t first, bool correction) {
    // An immutable picture survives only when it precedes every correction
    // affecting its lease. Scene/resource retirement remains unconditional.
    ++generation_;
    if (!correction || (!display_reserved_ && pending_ && pending_->descriptor().frame >= first)) {
        display_reserved_ = false;
        pending_.reset();
    }
    {
        std::scoped_lock domain_lock(domain_->mutex);
        domain_->generation = generation_;
        domain_->corrections.retire(first, correction);
        if (!correction)
            domain_->submitted.reset();
    }
    if (last_frame_ && first <= *last_frame_)
        last_frame_ = first ? std::optional<std::uint32_t>(first - 1) : std::nullopt;
}
bool PresentationMailbox::is_current(const std::shared_ptr<const RenderSnapshot>& snapshot) const {
    std::scoped_lock lock(mutex_);
    const auto active = active_.lock();
    std::scoped_lock domain_lock(domain_->mutex);
    return snapshot && active == snapshot && snapshot->epoch() == epoch_ &&
           domain_->corrections.can_submit(snapshot.get());
}
bool PresentationMailbox::quiescent() const {
    std::scoped_lock lock(mutex_);
    std::scoped_lock domain_lock(domain_->mutex);
    return active_.expired() && !pending_ && !domain_->consumers;
}
bool PresentationMailbox::submissions_drained() const {
    std::scoped_lock lock(domain_->mutex);
    return domain_->in_flight == 0;
}
PresentationMailbox::BufferStatistics PresentationMailbox::buffer_statistics() const {
    std::scoped_lock lock(domain_->buffers_mutex);
    return domain_->buffers;
}
} // namespace dkr::runtime::netplay::experimental
