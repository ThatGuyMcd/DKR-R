#pragma once

#include <filesystem>
#include <optional>

struct SDL_Renderer;

namespace dkr::cmc_lab {
struct TestRequest;
struct TestReport;

// Called in the launcher content region. Return true to restore launcher focus.
bool draw_editor(SDL_Renderer* renderer, const std::filesystem::path& home);

// Launcher thread only. Include test_session.hpp for the native session types.
// Consume once after explicit confirmation of the displayed package digest.
std::optional<TestRequest> take_test_request();
void report_test(const TestReport& report);
} // namespace dkr::cmc_lab
