#pragma once
#include "legacy_mod_format.hpp"
#include <map>
#include <utility>

namespace dkr::mods {
// A portable ZIP uses identical relative names below two revision roots.
// Older multitrack archives stay independent. Never retry a declared edition
// against a different source, or ignore a failed patch in a matched bundle.
inline std::string_view edition_revision(std::string_view name) {
    if (name.starts_with("us.v77/") || name.starts_with("us.v80/"))
        return name.substr(0, 6);
    return {};
}
inline std::vector<PatchInput> select_editions(std::vector<PatchInput> patches,
                                               const std::map<std::string, Bytes>& bases) {
    std::map<std::string, std::string> selected;
    for (const auto& patch : patches) {
        auto revision = edition_revision(patch.name);
        if (revision.empty() || !bases.contains(std::string(revision)))
            continue;
        auto& pick = selected[patch.name.substr(7)];
        if (pick.empty() || revision < pick)
            pick = revision;
    }
    std::vector<PatchInput> result;
    for (auto& patch : patches) {
        const auto revision = edition_revision(patch.name);
        if (!revision.empty()) {
            const auto item = selected.find(patch.name.substr(7));
            if (item == selected.end())
                throw Error("This package has no edition for your imported US ROM. Check the release requirements.");
            if (revision != item->second)
                continue;
        }
        result.push_back(std::move(patch));
    }
    return result;
}
} // namespace dkr::mods
