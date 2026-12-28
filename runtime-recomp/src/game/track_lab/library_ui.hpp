#pragma once
#include <filesystem>
#include <functional>
namespace dkr::track_lab {
struct Project;
void draw_library(const Project&, const std::filesystem::path& zip_path,
                  std::function<void(const std::filesystem::path&)> start_test);
void library_test_returned(const std::filesystem::path& zip, bool success);
void clear_library_state();
} // namespace dkr::track_lab
