#pragma once

#include "included_codes.hpp"

namespace dkr::runtime::custom_tracks {
// A catalogue snapshot, not a Track or an execution plan. Recheck both digests
// against the selected bytes and settings before requesting session approval.
struct IncludedCodeReview {
    std::string id, version, digest;
    unsigned api;
    mods::code::Json settings;
    bool operator==(const IncludedCodeReview&) const = default;
};
struct CourseReview {
    std::string id, archive_digest, code_identity;
    std::vector<IncludedCodeReview> codes;
    bool operator==(const CourseReview&) const = default;
    bool requires_review() const {
        return !codes.empty();
    }
};

// Inspect the canonical Track Lab ZIP in memory. Legacy folders and wrapped
// imports keep using inspect_package. This does not validate level geometry.
namespace included_detail {
inline CourseReview inspect_archive(mods::View bytes, std::string_view host_version, std::string_view revision,
                                    const std::map<std::string, unsigned>& modules,
                                    std::vector<mods::Bytes>* payloads) try {
    using namespace dkr::track_lab::included;
    using detail::check;
    check(!bytes.empty() && bytes.size() <= mods::MaxArchive, "Course archive size limit exceeded.");
    struct Reader {
        mz_zip_archive zip{};
        ~Reader() {
            mz_zip_reader_end(&zip);
        }
    } reader;
    auto* zip = &reader.zip;
    check(mz_zip_reader_init_mem(zip, bytes.data(), bytes.size(), 0) != 0, "Invalid course ZIP.");
    const auto count = mz_zip_reader_get_num_files(zip);
    check(count && count <= mods::MaxEntries, "Invalid course member count.");
    struct Item {
        mz_uint index;
        std::size_t size;
    };
    std::map<std::string, Item> files;
    std::size_t remaining = mods::MaxStaged;
    std::string manifest;
    for (mz_uint i = 0; i < count; ++i) {
        mz_zip_archive_file_stat stat{};
        check(mz_zip_reader_file_stat(zip, i, &stat) && !stat.m_is_directory && !stat.m_is_encrypted &&
                  stat.m_is_supported && stat.m_uncomp_size && stat.m_uncomp_size <= remaining,
              "Unsupported or oversized course entry.");
        const auto type = (stat.m_external_attr >> 16) & 0170000U;
        const std::string name(stat.m_filename);
        check((!type || type == 0100000U) && !(stat.m_external_attr & 0x400U) &&
                  mz_zip_reader_get_filename(zip, i, nullptr, 0) == name.size() + 1 &&
                  files.emplace(name, Item{i, static_cast<std::size_t>(stat.m_uncomp_size)}).second,
              "Invalid or duplicate course member.");
        remaining -= static_cast<std::size_t>(stat.m_uncomp_size);
        if (name.ends_with(".dkrmap/manifest.json")) {
            check(manifest.empty(), "Multiple course manifests.");
            manifest = name;
        }
    }
    auto read = [&](const std::string& name, std::size_t limit) {
        const auto it = files.find(name);
        check(it != files.end() && it->second.size <= limit, "Missing or oversized course member.");
        mods::Bytes data(it->second.size);
        check(mz_zip_reader_extract_to_mem(zip, it->second.index, data.data(), data.size(), 0) != 0,
              "Unreadable course member.");
        return data;
    };
    const auto doc = mods::code::parse_document(read(manifest, mods::MiB));
    const auto id = doc.at("id").get<std::string>();
    const auto prefix = id + ".dkrmap/";
    check(!id.empty() && id.size() <= 160 &&
              id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") == std::string::npos &&
              manifest == prefix + "manifest.json" && doc.at("schemaVersion").is_number_integer() &&
              doc.at("schemaVersion") == 3,
          "Expected a canonical schema-3 course.");
    std::set<std::string> expected{manifest};
    const auto& adds = doc.at("adds");
    check(adds.is_array() && adds.size() <= count, "Invalid course asset list.");
    for (const auto& asset : adds) {
        const auto file = asset.at("file").get<std::string>();
        const bool texture = file.starts_with("textures/") && file.ends_with(".bin") && file.size() > 13 &&
                             file.find_first_not_of("0123456789", 9) == file.size() - 4;
        check((texture || file == "model.bin" || file == "header.bin" || file == "objects_structure.bin" ||
               file == "objects_collectables.bin" || file == "minimap/texture.bin" || file == "minimap/sprite.bin") &&
                  expected.insert(prefix + file).second,
              "Unexpected course asset.");
    }
    check(expected.contains(prefix + "header.bin") && expected.contains(prefix + "model.bin"),
          "Missing course header or model.");
    if (doc.contains("music")) {
        check(doc.at("music").at("file") == "music/main.wav", "Invalid music path.");
        expected.insert(prefix + "music/main.wav");
    }
    if (doc.contains("hdTexturePack")) {
        check(doc.at("hdTexturePack").at("file") == id + "-hd.zip", "Invalid texture pack path.");
        expected.insert(id + "-hd.zip");
    }
    const auto& rows = doc.at("includedMagicCodes");
    check(rows.is_array() && !rows.empty() && rows.size() <= MaxCodes, "Invalid code list.");
    std::size_t stored = MaxStoredBytes;
    for (const auto& row : rows) {
        const auto digest = row.at("sha256").get<std::string>();
        const auto path = "codes/" + digest + ".nrm";
        const auto it = files.find(prefix + path);
        check(digest.size() == 64 && digest.find_first_not_of("0123456789abcdef") == std::string::npos &&
                  row.at("path") == path && expected.insert(prefix + path).second && it != files.end() &&
                  it->second.size <= mods::code::MaxPackage && it->second.size <= stored &&
                  row.at("bytes").is_number_unsigned() && row.at("bytes") == it->second.size,
              "Invalid included code inventory.");
        stored -= it->second.size;
    }
    check(expected.size() == files.size(), "Unexpected course ZIP inventory.");
    for (const auto& name : expected)
        check(files.contains(name), "Missing declared course member.");

    std::vector<mods::Bytes> buffers;
    std::vector<Member> entries;
    buffers.reserve(rows.size());
    for (const auto& row : rows) {
        const auto& path = row.at("path").get_ref<const std::string&>();
        buffers.push_back(read(prefix + path, mods::code::MaxPackage));
        entries.push_back({path, buffers.back(), true});
    }
    const auto reviewed = validate(doc, entries, host_version, revision, modules);
    CourseReview result{id, mods::sha256(bytes), reviewed.identity, {}};
    for (const auto& pkg : reviewed.ordered)
        result.codes.push_back({pkg->id, pkg->version, pkg->digest, pkg->api, reviewed.settings.at(pkg->id)});
    if (payloads)
        *payloads = std::move(buffers);
    return result;
} catch (const mods::code::Json::exception&) {
    throw mods::Error("Included Magic Codes: Invalid course manifest.");
}
} // namespace included_detail
inline CourseReview inspect_included_archive(mods::View bytes, std::string_view host_version, std::string_view revision,
                                             const std::map<std::string, unsigned>& modules) {
    return included_detail::inspect_archive(bytes, host_version, revision, modules, nullptr);
}
} // namespace dkr::runtime::custom_tracks
