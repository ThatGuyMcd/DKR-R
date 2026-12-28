#include "experimental_checkpoint_hash.hpp"
#include <algorithm>
#include <cstring>
// Restoring a correction verifies the entire retained image. Read ahead
// on x86-64 so the next two 1 KiB blocks can arrive during that scan.
// The pinned implementation still hashes every byte in the same order.
#if (defined(__x86_64__) || defined(_M_X64)) && !defined(_M_ARM64EC) && !defined(XXH_PREFETCH_DIST)
#define XXH_PREFETCH_DIST 2048
#endif
#define XXH_INLINE_ALL
#include "xxHash/xxhash.h"

namespace dkr::runtime::netplay::experimental {
std::uint64_t checkpoint_hash(std::span<const std::uint8_t> bytes) {
    // Already-pinned read-only dependency. XXH3 has a portable scalar path and
    // platform-selected vector path; no AVX-only requirement or runtime worker.
    // Checkpoints remain compared byte-for-byte in replay qualification.
    return XXH3_64bits(bytes.data(), bytes.size());
}

// The accumulator for each full XXH3 block is additive in its eight lanes.
// Remember only those contributions. Always scramble in order, including on
// clean blocks, and let the pinned implementation handle the exact tail.
// Use the direct store's otherwise idle scratch space, never retained images.
std::uint64_t CaptureHash::compute(std::span<const std::uint8_t> bytes, const online_stability::CaptureStamp& stamp,
                                   std::span<std::uint8_t> workspace) {
    constexpr std::size_t stripes = (sizeof(XXH3_kSecret) - XXH_STRIPE_LEN) / XXH_SECRET_CONSUME_RATE;
    constexpr std::size_t block = stripes * XXH_STRIPE_LEN;
    XXH_ALIGN(XXH_ACC_ALIGN) xxh_u64 acc[XXH_ACC_NB] = XXH3_INIT_ACC;
    if (!stamp.source || !stamp.generation || stamp.page_bytes < block || stamp.offset > bytes.size() ||
        stamp.length > bytes.size() - stamp.offset || stamp.length < block * 2 ||
        (stamp.length - 1) / stamp.page_bytes >= stamp.versions.size() ||
        bytes.size() / block > workspace.size() / sizeof(acc)) {
        *this = {};
        return checkpoint_hash(bytes);
    }
    const bool reuse = stamp.source == last_.source && stamp.generation > last_.generation &&
                       stamp.length == last_.length && offset_ == stamp.offset && page_ == stamp.page_bytes &&
                       workspace.data() == workspace_;
    const auto end = std::min((stamp.offset + stamp.length) / block, (bytes.size() - XXH_STRIPE_LEN - 1) / block);
    // The normal 4 KiB mirror spans thousands of blocks on every replay.
    // Keep other page sizes supported without dividing twice per native block.
    const auto unchanged = [&](std::size_t offset, std::size_t size) {
        return stamp.versions[offset / size] <= last_.generation &&
               stamp.versions[(offset + block - 1) / size] <= last_.generation;
    };
    for (std::size_t i = 0; i < end; ++i) {
        const auto start = i * block;
        XXH_ALIGN(XXH_ACC_ALIGN) xxh_u64 delta[XXH_ACC_NB]{};
        auto* cached = workspace.data() + i * sizeof(delta);
        // The snapshot header shifts the block boundaries relative to RAM.
        // A block can straddle two tracked pages, even with 4 KiB pages.
        if (reuse && i < valid_blocks_ && start >= stamp.offset &&
            (stamp.page_bytes == 4096 ? unchanged(start - stamp.offset, 4096)
                                      : unchanged(start - stamp.offset, stamp.page_bytes))) {
            std::memcpy(delta, cached, sizeof(delta));
        } else {
            XXH3_accumulate(delta, bytes.data() + start, XXH3_kSecret, stripes);
            std::memcpy(cached, delta, sizeof(delta));
        }
        for (std::size_t lane = 0; lane < XXH_ACC_NB; ++lane)
            acc[lane] += delta[lane];
        XXH3_scrambleAcc(acc, XXH3_kSecret + sizeof(XXH3_kSecret) - XXH_STRIPE_LEN);
    }
    XXH3_hashLong_internal_loop(acc, bytes.data() + end * block, bytes.size() - end * block, XXH3_kSecret,
                                sizeof(XXH3_kSecret), XXH3_accumulate, XXH3_scrambleAcc);
    last_ = stamp;
    valid_blocks_ = end;
    offset_ = stamp.offset;
    page_ = stamp.page_bytes;
    workspace_ = workspace.data();
    return XXH3_mergeAccs(acc, XXH3_kSecret + XXH_SECRET_MERGEACCS_START, xxh_u64(bytes.size()) * XXH_PRIME64_1);
}
} // namespace dkr::runtime::netplay::experimental
