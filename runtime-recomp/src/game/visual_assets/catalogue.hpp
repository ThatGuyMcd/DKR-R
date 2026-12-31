#pragma once
#include "small_models.hpp"
#include "../mods/legacy_asset_bank.hpp"
#include "../mods/magic_code_library.hpp"
#include "../atomic_snapshot.hpp"
#include <functional>
#include <optional>

namespace dkr::visual {
struct Rule {
    std::string owner, source;
    unsigned index = 0, phase = 0;
    bool sprite = false;
    int course = -1, slot = -1;
    std::optional<std::array<int, 3>> position;
    Shape shape = Shape::Model;
    bool vegetation = false;
    Options settings;
    std::uint64_t paint = 0;
    // A generated mesh has one part per original texture tile. An authored
    // mesh has one part per named material, across the entire source draw.
    std::vector<std::vector<Mesh>> lods;
    unsigned priority = 0;
    unsigned specificity() const {
        return position ? 2 : course >= 0 ? 1 : 0;
    }
    bool matches(int level, const std::array<int, 3>& xyz) const {
        return (course < 0 || course == level) && (!position || *position == xyz);
    }
};
// Sculpted plants have authored detail levels. Density controls how far
// the high-detail version stays visible without moving the anchor.
inline float detail_distance(const Rule& rule) {
    return rule.settings.distance * (rule.vegetation ? rule.settings.density : 1.F);
}
struct Catalogue {
    using Key = std::pair<bool, unsigned>;
    std::map<Key, std::vector<Rule>> rules;
    std::vector<std::filesystem::path> directories;
    bool diagnostics = false;
    bool v80 = false;
    std::size_t bytes = 0;
    // Launch-local aliases only. Share the original meshes, options and phase.
    std::map<unsigned, unsigned> character_parts;
    void add(Rule rule);
    void sort();
    void bind_character_parts(const mods::AssetBank::Overrides& additions,
                              const std::function<mods::View(unsigned, unsigned)>& record);
    const Rule* find(bool sprite, unsigned index, int level, const std::array<int, 3>& xyz, int slot = -1) const;
};
inline runtime::AtomicSnapshot<const Catalogue> active;
std::shared_ptr<const Catalogue> prepare(const std::filesystem::path& directory, const mods::AssetBank& bank,
                                         const mods::code::FrozenSet* packages,
                                         const mods::AssetBank::Overrides* character_assets = nullptr);
Catalogue read_pack(mods::View data, const mods::AssetBank& bank, const std::filesystem::path& cache);
} // namespace dkr::visual
