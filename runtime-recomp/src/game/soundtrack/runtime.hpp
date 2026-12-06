#pragma once

#include "race_gate.hpp"

#include <filesystem>

namespace dkr::runtime::soundtrack {
void begin_session(const std::filesystem::path& profile, SessionMode mode);
void end_session();
} // namespace dkr::runtime::soundtrack
