#pragma once
#include "included_archive.hpp"
#include "project.hpp"
#include "../mods/magic_code_library.hpp"

namespace dkr::track_lab::included {
// A saved project can request a package, but cannot approve it or supply a path.
struct ExportContext {
    std::filesystem::path library;
    std::string version;
    std::map<std::string, unsigned> modules;
};

inline bool eligible(const mods::code::LibraryItem& row) {
    return row.selected && row.approved && !row.presentation && !row.kept_online && row.data.empty() &&
           row.settings.is_object();
}

inline void embed(const Project& project, const ExportContext& context, Json& doc,
                  std::map<std::string, mods::Bytes>& files) {
    using detail::check;
    check(!project.includedCodes.empty() && project.includedCodes.size() <= MaxCodes, "Select one to eight codes.");
    mods::code::Library library(context.library, context.version);
    const auto catalog = library.scan();
    std::map<std::string, Json> declarations;
    std::size_t remaining = MaxStoredBytes;
    for (const auto& selection : project.includedCodes) {
        auto item = std::find_if(catalog.begin(), catalog.end(), [&](const auto& row) {
            return eligible(row) && row.digest == selection.digest && row.settings.dump() == selection.settings;
        });
        check(item != catalog.end(), "Missing approval or changed settings. Review and add the code again.");
        const auto payload = library.payload(item->digest);
        check(payload && !payload->empty() && payload->size() <= remaining, "Code size limit exceeded.");
        remaining -= payload->size();
        const auto package = mods::code::inspect(*payload, context.version);
        check(package->digest == item->digest && package->id == item->id && package->version == item->version,
              "Installed package changed.");
        const auto path = "codes/" + item->digest + ".nrm";
        check(files.emplace(path, *payload).second, "Duplicate code.");
        auto settings = mods::code::configuration(*package, item->settings);
        Json row = {{"id", package->id},      {"version", package->version}, {"api", package->api}, {"path", path},
                    {"sha256", item->digest}, {"bytes", payload->size()},    {"settings", settings}};
        check(declarations.emplace(package->id, std::move(row)).second, "Choose a single version of each code.");
    }
    doc["schemaVersion"] = 3;
    auto& codes = doc["includedMagicCodes"] = Json::array();
    for (auto& entry : declarations)
        codes.push_back(std::move(entry.second));
    std::vector<Member> members;
    for (const auto& row : codes) {
        const auto& path = row.at("path").get_ref<const std::string&>();
        members.push_back({path, files.at(path), true});
    }
    for (auto revision : {"us.v77", "us.v80"})
        validate(doc, members, context.version, revision, context.modules);
}
} // namespace dkr::track_lab::included
