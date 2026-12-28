#pragma once
#include "water_frame_alias.hpp"
#include <enhanced_water_rt64.hpp>
#include <polish_symbols.hpp>
#include <rice_texture_pack_policy.hpp>
#include "liquid_replacement_gate.hpp"
#include <performance_observation.hpp>
#include "online_presentation/frame_policy.hpp"
#include "render/rt64_texture_cache.h"
#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <set>
#include <vector>

namespace dkr::runtime::water {
template <class Clock = std::chrono::steady_clock> class LiquidResidencyT {
    RT64::TextureCache* cache_ = nullptr;
    std::uint64_t generation_ = 0, evictions_ = 0;
    std::uint32_t scene_ = ~0U, loaded_ = ~0U, model_ = 0;
    std::vector<std::uint32_t> headers_;
    std::uint32_t waves_ = 0;
    streaming::SelectionPtr selection_;
    std::shared_ptr<WaterFrames> frames_;
    typename Clock::time_point retry_after_{};
    unsigned retries_ = 0;
    bool pending_ = false;
    static std::uint32_t crc(const std::uint8_t* source, unsigned row, unsigned height) {
        std::uint32_t result = 0;
        for (int y = int(height) - 1; y >= 0; --y) {
            std::uint32_t value = 0;
            for (int x = int(row) - 4; x >= 0; x -= 4) {
                std::memcpy(&value, source + x, 4);
                value ^= std::uint32_t(x);
                result = (result << 4) + ((result >> 28) & 15);
                result += value;
            }
            value ^= std::uint32_t(y);
            result += value;
            source += row;
        }
        return result;
    }
    static void enqueue(RT64::TextureCache& cache, const std::vector<RT64::ReplacementResolvedPath>& batch) {
        if (batch.empty())
            return;
        // The map lock has been released. Preserve the upload worker lock order.
        {
            std::scoped_lock lock(cache.uploadQueueMutex);
            cache.resolvedPathQueue.insert(cache.resolvedPathQueue.end(), batch.begin(), batch.end());
        }
        cache.uploadQueueChanged.notify_all();
    }
    std::vector<RT64::ReplacementResolvedPath> missing(RT64::ReplacementMap& map) {
        std::vector<RT64::ReplacementResolvedPath> batch;
        std::set<std::pair<std::uint32_t, std::string>> requested;
        pending_ = false;
        if (!selection_)
            return batch;
        for (const auto& group : selection_->groups)
            if (group.complete)
                for (const auto& member : group.members) {
                    if (map.getFromRelativePath(member.layer, member.path))
                        continue;
                    pending_ = true;
                    if (member.layer >= map.fileSystemResolvedPaths.size())
                        continue;
                    const auto at = map.fileSystemResolvedPaths[member.layer].find(member.hash);
                    if (at == map.fileSystemResolvedPaths[member.layer].end())
                        continue;
                    const auto& path = at->second;
                    if (path.resolvedOperation == RT64::ReplacementOperation::Stream && batch.size() < 128 &&
                        requested.emplace(path.fileSystemIndex, path.relativePath).second)
                        batch.push_back(path);
                }
        return batch;
    }

  public:
    void publish(const void* workload, std::uint64_t frame) const {
        streaming::publish(workload, frame, selection_);
    }
    void prepare(RT64::State& state, const enhanced::Registry& materials, std::uint32_t scene, bool original) {
        active_frames.reset();
        auto* cache = state.ext.textureCache;
        if (!cache || !original) {
            selection_.reset();
            loaded_ = ~0U;
            model_ = 0;
            return;
        }
        const auto generation = cache->getReplacementGeneration();
        enhanced::Memory m(std::span<const std::uint8_t>(state.RDRAM, 0x800000));
        const auto loaded = m.u32(revision_addresses::current().NumberOfLoadedTextures),
                   model = m.u32(enhanced::level_model_symbol());
        const auto& symbols = presentation::polish_symbols
            [revision_addresses::current().CurrentMenuId == revision_addresses::kUsV80.CurrentMenuId ? 1 : 0];
        const auto waves = m.u32(symbols[7]);
        const bool reset = cache != cache_ || generation != generation_ || scene != scene_;
        if (reset) {
            cache_ = cache;
            generation_ = generation;
            scene_ = scene;
            loaded_ = ~0U;
            model_ = 0;
            selection_.reset();
            retries_ = 0;
        }
        std::unique_lock map_lock(cache->textureMapMutex);
        auto& map = cache->textureMap.replacementMap;
        if (map.fileSystems.empty()) {
            selection_.reset();
            return;
        }
        const auto cache_state = streaming::cache_state(&map);
        // A different cache can occupy the same address with the same pack
        // generation. An old immutable selection belongs to its old era.
        if (selection_ && selection_->era != cache_state.era) {
            selection_.reset();
            retries_ = 0;
        }
        const auto evictions = cache_state.evictions;
        const auto now = Clock::now();
        if (loaded == loaded_ && model == model_ && headers_ == materials.liquid_headers() && waves_ == waves &&
            selection_) {
            active_frames = frames_;
            if (evictions != evictions_) {
                evictions_ = evictions;
                pending_ = true;
                retries_ = 0;
            }
            if (!pending_ || now < retry_after_ || (retries_ >= 5 && now < retry_after_ + std::chrono::seconds(7)))
                return;
            auto batch = missing(map);
            // Back off instead of abandoning a slow pack for the entire race.
            if (retries_ < 5)
                ++retries_;
            retry_after_ = now + std::chrono::seconds(1);
            map_lock.unlock();
            enqueue(*cache, batch);
            if (!batch.empty() && retries_ < 5)
                std::fprintf(stderr,
                             "[water][reload] scene=%u queued=%zu attempt=%u; asynchronous residency recovery\n", scene,
                             batch.size(), retries_);
            return;
        }
        surgical::Scope timing(surgical::Region::LiquidWarmup);
        dkr::online_presentation::count(dkr::online_presentation::Event::ResourceRebuild);
        loaded_ = loaded;
        model_ = model;
        evictions_ = evictions;
        retries_ = 0;
        headers_ = materials.liquid_headers();
        waves_ = waves;
        struct Header {
            std::uint32_t address;
            bool square;
        };
        std::vector<Header> headers;
        for (const auto address : materials.liquid_headers())
            headers.push_back({address, false});
        if (waves && m.valid(waves, 32))
            headers.push_back({waves, true});
        std::vector<streaming::Family> families;
        unsigned inspected = 0, incomplete = 0, unsupported = 0;
        frames_ = std::make_shared<WaterFrames>();
        for (const auto source : headers) {
            const auto first = source.address;
            if (!first || (first & 3U) || !m.valid(first, 32))
                continue;
            const unsigned count = std::max(1U, unsigned(m.u16(first + 0x12) >> 8));
            const unsigned stride = m.u16(first + 0x16);
            // A flat surface can have one image and no stride to the next frame.
            if (count > 64 || (count > 1 && (stride < 32 || !m.valid(first, std::uint64_t(count) * stride))) ||
                inspected + count > 512) {
                ++unsupported;
                continue;
            }
            streaming::Family family;
            bool valid = true;
            unsigned matched = 0;
            char first_missing[40]{};
            for (unsigned frame = 0; frame < count; ++frame) {
                const auto header = first + frame * stride;
                const unsigned width = m.u8(header), height = source.square ? width : m.u8(header + 1),
                               format = m.u8(header + 2) & 15U;
                constexpr std::array<unsigned, 7> formats{0, 0, 4, 4, 3, 3, 3}, sizes{3, 2, 1, 0, 2, 1, 0};
                if (format >= formats.size() || !width || !height || (source.square && width != 16 && width != 32)) {
                    valid = false;
                    break;
                }
                const unsigned size = sizes[format], row = width << size >> 1;
                const auto bytes = std::uint64_t(row) * height;
                if (row < 4 || (row & 3U) || !bytes || (count > 1 && bytes > stride - 32) || bytes > 65536 ||
                    !m.valid(header + 32, bytes)) {
                    valid = false;
                    break;
                }
                ++inspected;
                char identity[40];
                std::snprintf(identity, sizeof(identity), "%08x#%u#%u",
                              crc(state.RDRAM + ((header + 32) & 0x7FFFFFU), row, height), formats[format], size);
                const auto alias = rice_texture::native_alias(identity);
                streaming::Member member{alias};
                bool found = false;
                for (auto layer = map.fileSystemResolvedPaths.rbegin(); layer != map.fileSystemResolvedPaths.rend();
                     ++layer) {
                    const auto at = layer->find(alias);
                    if (at == layer->end())
                        continue;
                    member.layer = at->second.fileSystemIndex;
                    member.path = at->second.relativePath;
                    found = true;
                    ++matched;
                    break;
                }
                if (!found && !first_missing[0])
                    std::snprintf(first_missing, sizeof(first_missing), "%s", identity);
                family.complete &= found;
                family.members.push_back(std::move(member));
            }
            if (!valid) {
                ++unsupported;
                continue;
            }
            if (!matched)
                continue;
            // Hold the last supplied frame across gaps, wrapping at frame zero.
            // Never borrow an image from a different sequence or pixel layout.
            for (unsigned i = 0; i < count; ++i) {
                const auto dst = first + i * stride;
                for (unsigned back = 0; back < count; ++back) {
                    const unsigned j = (i + count - back) % count;
                    const auto src = first + j * stride;
                    const auto& supplied = family.members[j];
                    if (supplied.path.empty() || m.u8(src) != m.u8(dst) ||
                        (!source.square && m.u8(src + 1) != m.u8(dst + 1)) ||
                        (m.u8(src + 2) & 15U) != (m.u8(dst + 2) & 15U))
                        continue;
                    frames_->try_emplace((dst + 32) & 0x7FFFFFU, WaterFrame{supplied.hash});
                    break;
                }
            }
            if (!family.complete) {
                ++incomplete;
                static unsigned reports = 0;
                if (reports++ < 64)
                    std::fprintf(
                        stderr,
                        "[water][coverage] scene=%u header=%08X frames=%u matched=%u missing=%u first-missing=%s; using supplied frames; holding matching pack frames across gaps\n",
                        scene, first, count, matched, count - matched, first_missing);
            }
            // Missing aliases cannot stream. Exclude them from the readiness
            // test so a partial pack does not suppress existing replacements.
            family.members.erase(std::remove_if(family.members.begin(), family.members.end(),
                                                [](const auto& member) { return member.path.empty(); }),
                                 family.members.end());
            family.complete = true;
            families.push_back(std::move(family));
        }
        const auto family_count = families.size();
        selection_ = streaming::select_families(&map, scene, std::move(families));
        active_frames = frames_;
        streaming::activate(selection_);
        auto batch = missing(map);
        retry_after_ = now + std::chrono::seconds(1);
        map_lock.unlock();
        enqueue(*cache, batch);
        std::fprintf(
            stderr,
            "[water][residency] scene=%u headers=%zu identities=%u families=%zu queued=%zu incomplete=%u unsupported=%u; per-frame replacement priority; bounded scene residency\n",
            scene, headers.size(), inspected, family_count, batch.size(), incomplete, unsupported);
    }
};
using LiquidResidency = LiquidResidencyT<>;
inline LiquidResidency& residency() {
    static thread_local LiquidResidency value;
    return value;
}
} // namespace dkr::runtime::water
