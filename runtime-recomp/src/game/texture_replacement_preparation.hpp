#pragma once
#include "textures/texture_warm_cache.hpp"

#include <atomic>
#include <cstddef>
#include <memory>
#include <optional>
#include <vector>

namespace RT64 {

struct ReplacementDirectory;
struct TextureCache;
struct PreparedTextureReplacements;
struct TextureReplacementPreparationCache;
std::shared_ptr<TextureReplacementPreparationCache> createTextureReplacementPreparationCache();

// Preparation owns filesystem and CPU data only. Installation belongs to RT64's
// existing replacement owner and retains the existing queue and fence order.
std::shared_ptr<PreparedTextureReplacements> prepareTextureReplacements(
    const std::vector<ReplacementDirectory>& directories, const std::atomic<bool>* cancel = nullptr,
    TextureReplacementPreparationCache* cache = nullptr, std::optional<std::size_t> menu_index = {});
bool installTextureReplacements(TextureCache& cache, PreparedTextureReplacements& prepared,
                                dkr::runtime::texture_warm::Menu* menu = nullptr);

} // namespace RT64
