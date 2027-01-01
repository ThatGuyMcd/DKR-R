#pragma once

#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace dkr::runtime::graphics_launch {
inline std::vector<std::string> linux_software_install_arguments(std::istream& os_release) {
    std::string id;
    std::string family;
    for (std::string line; std::getline(os_release, line);) {
        const auto separator = line.find('=');
        if (separator == std::string::npos)
            continue;
        const std::string_view key(line.data(), separator);
        auto value = std::string_view(line).substr(separator + 1);
        if (value.size() >= 2 && (value.front() == '"' || value.front() == '\'') && value.back() == value.front()) {
            value.remove_prefix(1);
            value.remove_suffix(1);
        }
        if (key == "ID")
            id = value;
        else if (key == "ID_LIKE")
            family = value;
    }
    if (id == "steamos")
        return {};
    std::istringstream distributions(id + " " + family);
    for (std::string distribution; distributions >> distribution;) {
        if (distribution == "debian" || distribution == "ubuntu" || distribution == "linuxmint")
            return {"/usr/bin/apt-get",    "--yes",     "--no-remove", "--no-install-recommends", "install",
                    "mesa-vulkan-drivers", "libvulkan1"};
        if (distribution == "fedora")
            return {"/usr/bin/dnf", "--assumeyes", "install", "mesa-vulkan-drivers", "vulkan-loader"};
        if (distribution == "arch")
            return {"/usr/bin/pacman", "-S", "--needed", "--noconfirm", "vulkan-swrast", "vulkan-icd-loader"};
    }
    return {};
}
} // namespace dkr::runtime::graphics_launch
