#pragma once

#include "rom_revision.hpp"

#include <filesystem>
#include <string_view>

namespace dkr::runtime::saves {
inline constexpr std::string_view kModdedAdventureFolder = "modded";
inline constexpr std::string_view kModdedAdventureDirectory = "saves/modded/";

inline std::filesystem::path personal_adventure_subfolder(bool modded,
                                                          rom::Revision revision = rom::Revision::Unsupported) {
    std::filesystem::path folder;
    if (rom::is_regional(revision)) {
        folder = std::filesystem::path("regions") / (revision == rom::Revision::JpnV79 ? "dkr.jpn.v79" : "dkr.pal.v80");
    }
    if (modded) {
        folder /= kModdedAdventureFolder;
    }
    return folder;
}

inline std::filesystem::path personal_controller_pak_directory(const std::filesystem::path& root,
                                                               rom::Revision revision) {
    if (rom::is_regional(revision)) {
        return root / "saves" / personal_adventure_subfolder(false, revision) / "paks";
    }
    return root;
}

inline std::filesystem::path personal_adventure_path(const std::filesystem::path& root, bool modded,
                                                     rom::Revision revision = rom::Revision::Unsupported) {
    return root / "saves" / personal_adventure_subfolder(modded, revision) / "dkr.us.v77.bin";
}
} // namespace dkr::runtime::saves
