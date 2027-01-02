#include "resources.hpp"
#include "../mods/online_mod_bundle.hpp"
#ifdef _WIN32
#include "../updates/update_process.hpp"
#endif

namespace dkr::cmc_lab {
std::filesystem::path resource_directory() {
    try {
        std::filesystem::path root;
#ifdef _WIN32
        root = updates::application_directory();
#elif defined(__linux__) && !defined(__ANDROID__)
        // In an AppImage the ELF runs from the mounted usr/bin. The outer
        // portable directory is user-writable and is never a tool source.
        root = std::filesystem::read_symlink("/proc/self/exe").parent_path();
#endif
        if (!root.is_absolute())
            return {};
        root /= "assets/cmc-lab";
        mods::online::check_storage(root / "registry/nodes.json", false);
        return root;
    } catch (const std::exception&) {
        return {};
    }
}
} // namespace dkr::cmc_lab
