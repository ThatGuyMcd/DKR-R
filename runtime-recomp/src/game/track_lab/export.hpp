#pragma once

#include "project.hpp"

#include <filesystem>
#include <string>

namespace dkr::track_lab {
// Renderer replacement key for a supported, complete RGBA16 game texture.
// Unsupported layouts have no key.
std::string tile_identity(const std::vector<std::uint8_t>& bytes);

// Both outputs belong to this draft, never to the installed library. Pass a fresh
// directory for each immutable release. No project files or absolute paths ship.
namespace included {
struct ExportContext;
}
bool export_track(const Project& project, const std::filesystem::path& folder, std::string& error,
                  const included::ExportContext* codes = nullptr);
} // namespace dkr::track_lab
