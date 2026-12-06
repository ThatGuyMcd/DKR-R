#pragma once

#include "level_gate.hpp"

#include <filesystem>

namespace dkr::runtime::soundtrack {
void begin_session(const std::filesystem::path& profile, SessionMode mode);
void end_session();
void use_saved_settings(Settings settings);
[[nodiscard]] bool bind_ready_music(std::uint8_t* rdram);
} // namespace dkr::runtime::soundtrack
