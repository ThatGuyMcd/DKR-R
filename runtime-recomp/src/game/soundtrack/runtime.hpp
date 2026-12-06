#pragma once

#include "level_gate.hpp"

#include <filesystem>

namespace dkr::runtime::soundtrack {
void begin_session(const std::filesystem::path& profile, SessionMode mode);
void end_session();
[[nodiscard]] bool bind_ready_hub(std::uint8_t* rdram);
} // namespace dkr::runtime::soundtrack
