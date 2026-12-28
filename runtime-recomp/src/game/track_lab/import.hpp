#pragma once

#include "project.hpp"

#include <filesystem>
#include <string>

namespace dkr::track_lab {
// Read-only. The caller assigns a fresh project ID after a successful import.
// On success message lists conversion notes. On failure result is unchanged.
bool import_map(const std::filesystem::path& folder, Project& result, std::string& message);

// Original map bytes can be retained for mesh-only edits. Recheck the complete
// object payloads and compare with the editor state on every export.
bool reuse_maps(const Project& project);

// An inflated map only when ground vehicles need lower flight targets.
std::vector<std::uint8_t> ground_egg_targets(const Project&, const std::vector<std::uint8_t>& payload);

// Exact guides for unedited input. A regenerated map instead uses the
// editable lane parameters or a newly linked arena circuit.
struct SourceGuides {
    std::vector<std::array<Vec3, 4>> lanes;
    std::vector<std::array<Vec3, 2>> links;
};
SourceGuides source_guides(const Project& project);
} // namespace dkr::track_lab
