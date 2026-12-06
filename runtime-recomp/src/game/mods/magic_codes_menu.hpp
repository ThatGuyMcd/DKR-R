#pragma once
#include "magic_code_library_jobs.hpp"

namespace dkr::runtime::magic_menu {
mods::code::LibraryJobs& library();
std::shared_ptr<const std::string> selection();
const char* status(const mods::code::LibraryItem& item);
void close();
} // namespace dkr::runtime::magic_menu
