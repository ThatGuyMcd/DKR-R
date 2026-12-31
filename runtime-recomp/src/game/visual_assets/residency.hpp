#pragma once
#include "catalogue.hpp"
#include "resident_assets_symbols.hpp"
#include <cstring>
#include <unordered_map>

namespace dkr::visual {
// These addresses live for one decoded task. Never reuse a pointer after a
// scene change, cache eviction, or the next player task.
struct Batch {
    bool sprite;
    unsigned index, part, total, slot, count, frame;
    unsigned frames = 0;
};
class Residency {
    static constexpr unsigned end = 8U << 20;
    const std::uint8_t* ram = nullptr;
    static unsigned physical(unsigned p) {
        return p & 0xffffffU;
    }
    unsigned word(unsigned p) const {
        p = physical(p);
        std::uint32_t v = 0;
        if (!(p & 3) && p <= end - 4)
            std::memcpy(&v, ram + p, 4);
        return v;
    }
    unsigned half(unsigned p) const {
        std::uint16_t v = 0;
        if (!(p & 1) && p <= end - 2)
            std::memcpy(&v, ram + (p ^ 2), 2);
        return v;
    }
    void sprite(unsigned id, unsigned p) {
        const unsigned frames = half(p), tiles = half(p + 2);
        if (!frames || frames > 256 || !tiles || tiles > 255 || p > end - 12 - frames * 4)
            return;
        // One contiguous pair of triangles per tile, in frame order. Only
        // admit complete frame lists from the game's sprite allocator.
        unsigned base = p + 16 + ((frames * 4 + 15) & ~15U);
        unsigned part = 0;
        if (base > end - tiles * 32)
            return;
        std::vector<std::pair<unsigned, Batch>> pending;
        for (unsigned f = 0; f < frames; ++f) {
            unsigned dl = physical(word(p + 12 + 4 * f));
            if (dl < base + tiles * 32 || dl >= end || dl % 8)
                return;
            const auto start = part;
            while (part < tiles && (word(dl) >> 24) == 7) {
                dl += 8;
                if ((part - start) % 5 == 0) {
                    if ((word(dl) >> 24) != 4)
                        return;
                    dl += 8;
                }
                if (dl > end - 8 || word(dl) >> 24 != 5 || ((word(dl) >> 20) & 15) != 1 ||
                    physical(word(dl + 4)) != base + part * 32)
                    return;
                ++part;
                dl += 8;
            }
            if (start == part || dl > end - 16 || word(dl) >> 24 != 0xe7 || word(dl + 8) >> 24 != 0xb8)
                return;
            for (unsigned i = start; i < part; ++i)
                pending.emplace_back(base + 32 * i, Batch{true, id, i - start, part - start, i, 2, f, frames});
        }
        if (part == tiles)
            batches.insert(pending.begin(), pending.end());
    }
    void model(unsigned id, unsigned p, const Catalogue& assets) {
        if (p > end - 0x80 || half(p + 0x48) || half(p + 0x50))
            return;
        // The projectile's single attachment emits the native trail.
        // Only its rigid draw is replaced. Keep the host vertex and all
        // emitters intact, and reject vehicles and animated attachments.
        if (const auto sockets = half(p + 0x18)) {
            const auto* r = assets.find(false, id, -1, {});
            if (sockets != 1 || !r || r->shape != Shape::Model || r->owner != "billboard-sculpted" ||
                (r->source != "ASSET_OBJECTMODEL_MISSILE" && r->source != "ASSET_OBJECTMODEL_LASERBOLT"))
                return;
        }
        unsigned base = physical(word(p + 8)), list = physical(word(p + 0x38)), n = half(p + 0x28),
                 count = half(p + 0x26);
        if (!base || !list || !n || n > 2048 || list > end - (n + 1) * 12 || base > end - count * 16 ||
            half(list + 4) || half(list + n * 12 + 4) != count)
            return;
        for (unsigned i = 0; i < n; ++i) {
            unsigned first = half(list + i * 12 + 4), last = half(list + i * 12 + 16);
            if (last <= first || last > count || last - first > 16)
                return;
        }
        for (unsigned i = 0; i < n; ++i) {
            unsigned first = half(list + 4), last = half(list + 16);
            batches.emplace(base + first * 16, Batch{false, id, i, n, ram[list ^ 3], last - first, 0});
            list += 12;
        }
    }

  public:
    std::unordered_map<unsigned, Batch> batches;
    void scan(const std::uint8_t* memory, const Catalogue& assets) {
        ram = memory;
        batches.clear();
        const auto& syms = runtime::resident_assets_symbols::for_revision(assets.v80);
        for (bool isSprite : {true, false}) {
            const auto cache = isSprite ? syms.sprites : syms.models;
            unsigned n = word(cache.count), base = physical(word(cache.table));
            if (n > 128 || !base || base > end - n * 8)
                continue;
            for (unsigned i = 0; i < n; ++i) {
                auto id = word(base + i * 8), p = physical(word(base + i * 8 + 4));
                if (p && p < end &&
                    (assets.rules.contains({isSprite, id}) || (isSprite && assets.character_parts.contains(id)) ||
                     (!isSprite && assets.diagnostics && id < 1024))) {
                    if (isSprite)
                        sprite(id, p);
                    else
                        model(id, p, assets);
                }
            }
        }
        ram = nullptr;
    }
};
} // namespace dkr::visual
