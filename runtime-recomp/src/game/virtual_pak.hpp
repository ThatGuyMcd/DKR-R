#pragma once

#include <filesystem>
#include <string>

namespace dkr::runtime::pak {

void configure(const std::filesystem::path& config_directory);
// Only with all guest threads stopped. Empty restores ordinary Paks; cached
// files from the previous save namespace are discarded, never copied across.
void begin_session_directory(const std::filesystem::path& directory);
// Create and retire only while guest threads are stopped. Official racers
// build the first checkpoint independently before the owned Pak takes over.
struct OfficialBootPak {
    OfficialBootPak();
    ~OfficialBootPak();
    OfficialBootPak(const OfficialBootPak&) = delete;
    OfficialBootPak& operator=(const OfficialBootPak&) = delete;
};
bool enabled();
void set_enabled(bool enabled);
bool self_test(const std::filesystem::path& directory, std::string& error);

} // namespace dkr::runtime::pak
