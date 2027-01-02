#pragma once

#include <filesystem>

namespace dkr::cmc_lab {

// A missing installation leaves local project editing available. Toolchain
// selection and validation are separate from locating the packaged engine.
std::filesystem::path resource_directory(const std::filesystem::path& home);

} // namespace dkr::cmc_lab
