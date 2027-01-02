#pragma once

#include "../runtime_portable.hpp"
#include "../updates/update_core.hpp"
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <json/json.hpp>
#include <set>
#include <stdexcept>
#include <vector>

namespace dkr::runtime::classic {
namespace resource {
namespace fs = std::filesystem;

inline void require(bool ok) {
    if (!ok)
        throw std::runtime_error("Invalid private Tracks resource or cache");
}

inline std::vector<std::uint8_t> block(std::istream& in, std::uint64_t limit) {
    std::array<unsigned char, 4> prefix{};
    require(bool(in.read(reinterpret_cast<char*>(prefix.data()), 4)));
    std::uint32_t length = 0;
    for (unsigned i = 0; i < 4; ++i)
        length |= std::uint32_t(prefix[i]) << (8 * i);
    require(length <= limit);
    std::vector<std::uint8_t> bytes(length);
    if (length)
        require(bool(in.read(reinterpret_cast<char*>(bytes.data()), length)));
    return bytes;
}

// The pinned manifest covers every path, link target and file digest. No
// archive-supplied path is interpreted until the complete index authenticates.
inline fs::path unpack(const fs::path& pack, const fs::path& config, const std::string& pin, bool creator = false) {
    namespace u = dkr::updates;
    require(config.is_absolute() && pack.is_absolute() && pin.size() == 64);
    u::require_private_tree(config);
    u::require_private_tree(pack.parent_path());
    require(fs::is_regular_file(fs::symlink_status(pack)) && fs::file_size(pack) <= u::kMaxExtractedBytes);
    std::ifstream in(pack, std::ios::binary);
    std::array<char, 8> magic{};
    require(in.read(magic.data(), 8) && std::string_view(magic.data(), 8) == "DKRPACK1");
    const auto index = block(in, u::kMaxMetadataBytes);
    require(u::hash(index) == pin);
    const auto rows = nlohmann::json::parse(index);
    require(rows.is_object() && !rows.empty());

    const auto cache = config / "engine-cache";
    fs::create_directory(cache);
    u::require_private_tree(cache);
    // Keep portable creator paths short. Every cache hit still checks the entire pinned tree.
    const auto root = cache / (creator ? "c-" + pin.substr(0, 12) : pin);
    const bool install = !fs::exists(fs::symlink_status(root));
    const auto stage = install ? cache / (root.filename().string() + ".partial") : root;
    if (install)
        require(fs::create_directory(stage));
    try {
        u::require_private_tree(stage);
        std::set<fs::path> expected;
        std::uint64_t remaining = u::kMaxExtractedBytes;
        for (const auto& [name, value] : rows.items()) {
            const auto path = fs::u8path(name);
            require(!path.empty() && !path.has_root_path() && path.lexically_normal() == path);
            auto dir = stage;
            for (const auto& part : path.parent_path()) {
                require(part != ".." && part != ".");
                dir /= part;
                if (install)
                    fs::create_directory(dir);
                u::require_private_tree(dir);
                expected.insert(dir);
            }
            const auto file = stage / path;
            require(expected.insert(file).second);
            const auto digest = value.get<std::string>();
            if (digest.starts_with("link:")) {
#ifdef _WIN32
                require(false);
#else
                const fs::path target = digest.substr(5);
                require(!target.is_absolute());
                if (install)
                    fs::create_symlink(target, file);
                require(fs::read_symlink(file).native() == target.native());
#endif
                continue;
            }
            const auto data = block(in, std::min<std::uint64_t>(remaining, u::kMaxPackageBytes));
            remaining -= data.size();
            require(u::hash(data) == digest);
            if (install) {
                std::ofstream out(file, std::ios::binary);
                if (!data.empty())
                    out.write(reinterpret_cast<const char*>(data.data()), data.size());
                out.close();
                require(out.good());
#ifndef _WIN32
                if (name == "AppRun" || name.starts_with("usr/bin/") || name.starts_with("usr/libexec/"))
                    fs::permissions(file, fs::perms::owner_exec, fs::perm_options::add);
#endif
            }
            require(u::hash_file(file) == digest);
        }
        require(in.peek() == std::char_traits<char>::eof() && !in.bad());
        for (const auto& entry : fs::recursive_directory_iterator(stage))
            require(expected.erase(entry.path()) == 1);
        require(expected.empty());
        if (install)
            fs::rename(stage, root);
        return root;
    } catch (...) {
        if (install) {
            std::error_code ignored;
            fs::remove_all(stage, ignored);
        }
        throw;
    }
}
} // namespace resource

inline std::filesystem::path verified_resource_root(const std::filesystem::path& config) {
#ifdef _WIN32
    const auto base = portable::application_directory() / "libexec/dkr-r";
    constexpr auto pin = "6e04abea29a270bbd281215e18546766a8f5ebc7d5a3279aa9c9421ae8d6676c";
#else
    const auto base = std::filesystem::read_symlink("/proc/self/exe").parent_path().parent_path() / "lib/dkr-r";
#if defined(__aarch64__)
    constexpr auto pin = "7a8614a93e5e7f241e677222c4916e7ab48b2d71f9043c7a19a461ffee8eeb8f";
#else
    constexpr auto pin = "706d2d3a763dd91ded57f9992f6d8cbee1f36381298d54456c8ce28ec4581e1a";
#endif
#endif
    return resource::unpack(base / "engines/tracks.dkrpack", config, pin);
}
} // namespace dkr::runtime::classic
