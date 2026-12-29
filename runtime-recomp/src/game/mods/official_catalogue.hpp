#pragma once
#include "online_mod_manifest.hpp"
#include <algorithm>
#include <set>
#include <span>

namespace dkr::mods::online {
// Private staging. The caller supplies a trusted, revision-specific catalogue,
// never a client manifest. Selection contains only content IDs. Materialize
// exactly the selected dependencies, leaving the offline profile untouched.
inline Manifest select_official_content(std::string_view room, std::string_view revision, const Manifest& qualified,
                                        std::span<const std::string> selection) {
    if ((room != "official-1" && room != "official-2" && room != "official-3") ||
        (room == "official-1" && !selection.empty()) || qualified.revision != revision ||
        (revision != "us.v77" && revision != "us.v80") || qualified.schema != ManifestSchema ||
        selection.size() > MaxTracks + MaxCharacters)
        throw Error("Invalid official room, revision or selection.");
    Manifest result;
    result.revision = revision;
    result.custom_ai = false;
    std::set<std::string_view> wanted(selection.begin(), selection.end()), dependencies;
    if (wanted.size() != selection.size() || !qualified.code.empty())
        throw Error("Duplicate selection or executable catalogue.");
    for (const auto& entry : qualified.content) {
        if (!wanted.contains(entry.id))
            continue;
        if (entry.kind != Kind::Track && entry.kind != Kind::TrackLab && entry.kind != Kind::Character)
            throw Error("Only tracks and characters can be selected.");
        result.content.push_back(entry);
        dependencies.insert(entry.payload);
    }
    for (const auto& entry : result.content)
        if (!wanted.erase(entry.id))
            throw Error("Ambiguous official content ID.");
    if (!wanted.empty())
        throw Error("The selection is not in the qualified catalogue.");
    for (const auto& payload : qualified.payloads) {
        if (!dependencies.contains(payload.digest))
            continue;
        if (payload.kind != PayloadKind::Xdelta && payload.kind != PayloadKind::TrackLab)
            throw Error("Unsupported official package type.");
        result.payloads.push_back(payload);
    }
    return canonical(std::move(result));
}
inline void validate_official_content(std::string_view room, std::string_view revision, std::string_view digest,
                                      const Manifest& offered) {
    if (offered.content.empty() || offered.custom_ai || !offered.code.empty() || identity(offered) != digest)
        throw Error("The selected Library content does not match the room.");
    std::vector<std::string> ids;
    for (const auto& item : offered.content)
        ids.push_back(item.id);
    if (select_official_content(room, revision, offered, ids) != offered)
        throw Error("Unexpected content in the official lobby.");
}
} // namespace dkr::mods::online
