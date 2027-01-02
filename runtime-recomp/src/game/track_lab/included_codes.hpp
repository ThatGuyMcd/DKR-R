#pragma once

#include "../mods/magic_code_package.hpp"
#include <miniz/miniz.h>

namespace dkr::track_lab::included {
using mods::code::Json;
using PackagePtr = std::shared_ptr<const mods::code::Package>;
inline constexpr std::size_t MaxCodes = 8;
inline constexpr std::size_t MaxStoredBytes = 64 * mods::MiB;
inline constexpr std::size_t MaxExpandedBytes = 128 * mods::MiB;

// Inventory the reserved codes/ subtree before extracting it. Preserve the raw
// relative names, including aliases and duplicates. Never follow links.
struct Member {
    std::string_view path;
    mods::View bytes;
    bool regular = false;
};

// This is a review of a self-contained dependency set, never an approval or
// permission to load. Bind identity to the course separately at session entry.
struct Review {
    std::vector<PackagePtr> ordered;
    std::map<std::string, Json> settings;
    std::string identity;
};

namespace detail {
inline void check(bool ok, const char* reason) {
    if (!ok)
        throw mods::Error(std::string("Included Magic Codes: ") + reason);
}

// Bound the entire set before code::inspect expands even the first package.
// inspect additionally enforces the SDK's per-file, path and checksum rules.
inline void charge_archive(mods::View bytes, std::size_t& remaining) {
    struct Reader {
        mz_zip_archive archive{};
        ~Reader() {
            mz_zip_reader_end(&archive);
        }
    } reader;
    auto* zip = &reader.archive;
    check(mz_zip_reader_init_mem(zip, bytes.data(), bytes.size(), 0) != 0, "Invalid package archive.");
    const auto count = mz_zip_reader_get_num_files(zip);
    check(count && count <= mods::code::MaxMembers, "Invalid package entry count.");
    std::size_t budget = mods::code::MaxExpanded;
    for (mz_uint i = 0; i < count; ++i) {
        mz_zip_archive_file_stat stat{};
        check(mz_zip_reader_file_stat(zip, i, &stat) != 0, "Invalid package directory.");
        const auto kind = (stat.m_external_attr >> 16) & 0170000U;
        const bool directory = mz_zip_reader_is_file_a_directory(zip, i) != 0;
        check((!kind || kind == (directory ? 0040000U : 0100000U)) && (!directory || !stat.m_uncomp_size),
              "Unsupported package member.");
        const auto size = stat.m_uncomp_size;
        check(size <= mods::code::MaxPackage && size <= budget && size <= remaining, "Expanded size limit exceeded.");
        budget -= static_cast<std::size_t>(size);
        remaining -= static_cast<std::size_t>(size);
    }
}
} // namespace detail

// Parse the bounded raw manifest with code::parse_document so duplicate JSON
// fields are rejected. Legacy readers must continue rejecting schema 3.
inline Review validate(const Json& manifest, std::span<const Member> entries, std::string_view host_version,
                       std::string_view revision, const std::map<std::string, unsigned>& modules) try {
    using detail::check;
    const auto& schema = manifest.at("schemaVersion");
    check(schema.is_number_integer(), "Invalid track schema.");
    if (schema == 1 || schema == 2) {
        check(!manifest.contains("includedMagicCodes") && entries.empty(), "Required codes need track schema 3.");
        return {};
    }
    check(schema == 3, "Unsupported track schema.");
    const auto& track = manifest.at("id").get_ref<const std::string&>();
    check(!track.empty() && track.size() <= 160, "Invalid course identity.");
    const auto& list = manifest.at("includedMagicCodes");
    check(list.is_array() && !list.empty() && list.size() <= MaxCodes && list.size() == entries.size(),
          "Expected one to eight packages matching the manifest.");
    std::map<std::string_view, mods::View> files;
    std::size_t stored = MaxStoredBytes;
    for (const auto& entry : entries) {
        check(entry.regular && entry.path.size() == 74 && entry.path.starts_with("codes/") &&
                  entry.path.ends_with(".nrm") &&
                  entry.path.substr(6, 64).find_first_not_of("0123456789abcdef") == std::string_view::npos,
              "Expected a regular digest-addressed package.");
        check(!entry.bytes.empty() && entry.bytes.size() <= mods::code::MaxPackage && entry.bytes.size() <= stored,
              "Package size limit exceeded.");
        stored -= entry.bytes.size();
        check(files.emplace(entry.path, entry.bytes).second, "Duplicate archive member.");
    }
    std::size_t expanded = MaxExpandedBytes;
    for (const auto& [path, bytes] : files)
        detail::charge_archive(bytes, expanded);

    Review result;
    std::set<std::string> enabled;
    std::vector<PackagePtr> packages;
    for (const auto& row : list) {
        check(row.is_object() && row.size() == 7, "Invalid declaration.");
        const auto& path = row.at("path").get_ref<const std::string&>();
        const auto file = files.find(path);
        check(file != files.end(), "Missing or repeated package.");
        const auto bytes = file->second;
        files.erase(file);
        check(row.at("bytes").is_number_integer() && row.at("bytes") == bytes.size(), "Package length mismatch.");
        const auto& hash = row.at("sha256").get_ref<const std::string&>();
        check(hash == path.substr(6, 64) && hash == mods::sha256(bytes), "Package digest mismatch.");
        const auto package = mods::code::inspect(bytes, host_version);
        check(!package->development, "Development packages cannot be included.");
        for (const auto& required : package->tracks)
            check(required == track, "A package requires another course.");
        check(row.at("id") == package->id && row.at("version") == package->version &&
                  row.at("api").is_number_integer() && row.at("api") == package->api,
              "The declaration does not match its package.");
        check(enabled.empty() || *enabled.rbegin() < package->id, "Use unique package IDs in ascending order.");
        const auto& settings = row.at("settings");
        auto normalized = mods::code::configuration(*package, settings);
        check(normalized == settings, "Supply the complete normalized settings.");
        enabled.insert(package->id);
        result.settings.emplace(package->id, std::move(normalized));
        packages.push_back(package);
    }
    result.ordered = mods::code::resolve(packages, enabled, revision, false, modules);
    result.identity = mods::code::session_identity(result.ordered, result.settings, revision);
    return result;
} catch (const Json::exception&) {
    throw mods::Error("Included Magic Codes: Missing or invalid metadata.");
}
} // namespace dkr::track_lab::included
