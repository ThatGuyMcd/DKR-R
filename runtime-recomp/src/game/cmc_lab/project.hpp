#pragma once

#include "../save_storage.hpp"
#include <json/json.hpp>
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace dkr::cmc_lab {
using Json = nlohmann::json;
namespace files = std::filesystem;
namespace storage = runtime::saves::storage;
using Raw = storage::Bytes;

// The launcher edits the existing v1 document, not a parallel launcher schema.
// Preserve unknown keys, graph identity, tool settings and SDK choice. Only the
// shared compiler can decide whether a draft is buildable.
inline void require(bool ok, const char* reason) {
    if (!ok)
        throw std::runtime_error(reason);
}
inline bool simple_name(std::string_view s) {
    return !s.empty() && s.size() <= 64 &&
           s.find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_-") ==
               std::string_view::npos;
}
inline void check_shape(const Json& doc) {
    require(doc.is_object() && doc.value("format", "") == "cmclab" && doc.at("formatVersion").is_number_integer() &&
                doc.at("formatVersion") == 1,
            "Open a version 1 .cmclab project. The original file was left intact.");
    require(doc.at("sdk") == "2.1" || doc.at("sdk") == "2.2", "This SDK is unavailable in the launcher.");
    require(simple_name(doc.at("projectId").get_ref<const std::string&>()), "The project needs an identity.");
    require(doc.at("metadata").is_object() && doc.at("target").is_object(), "Missing metadata or SDK target.");
    const auto mode = doc.value("mode", "graph");
    require(mode == "graph" || mode == "source", "Unsupported authoring mode.");
    for (auto key : {"settings", "variables", "dependencies", "resources"})
        require(!doc.contains(key) || doc.at(key).is_array(),
                "Expected lists for settings, variables, resources and dependencies.");
    const auto& graphs = doc.at("graphs");
    require(graphs.is_array() && !graphs.empty() && graphs.size() <= 32, "Provide 1 to 32 graphs.");
    std::set<std::string> pages;
    for (const auto& g : graphs) {
        auto key = g.at("id").get<std::string>();
        require(simple_name(key) && pages.insert(key).second && !g.at("name").get_ref<const std::string&>().empty(),
                "Each graph needs a unique ID and a name.");
        const auto& nodes = g.at("nodes");
        const auto& wires = g.at("edges");
        require(nodes.is_array() && wires.is_array() && nodes.size() <= 500 && wires.size() <= 2000,
                "Check the number of nodes and wires in this graph.");
        std::set<std::string> names;
        for (const auto& n : nodes) {
            auto id = n.at("id").get<std::string>();
            require(simple_name(id) && names.insert(id).second, "Duplicate or invalid block ID.");
            require(n.at("type").is_string() && n.at("version").is_number_integer() && n.at("version") == 1 &&
                        n.at("params").is_object() && n.at("literals").is_object(),
                    "Unsupported block or missing block fields.");
        }
        for (const auto& e : wires) {
            require(names.contains(e.at("from").get<std::string>()) && names.contains(e.at("to").get<std::string>()) &&
                        e.at("out").is_string() && e.at("in").is_string(),
                    "A wire points to a missing block or socket.");
        }
    }
    require(pages.contains(doc.at("editor").at("activeGraphId").get<std::string>()), "Select an existing graph.");
}

inline constexpr std::size_t max_document = 8 * 1024 * 1024;
inline Raw read_plain(const files::path& path, std::size_t limit) {
    std::error_code ec;
    require(files::is_regular_file(files::symlink_status(path, ec)) && !ec, "Choose an ordinary local project file.");
    auto size = files::file_size(path, ec);
    require(!ec && size <= limit, "File missing or over the project budget.");
    std::ifstream in(path, std::ios::binary);
    Raw raw(static_cast<size_t>(size));
    require(in && (raw.empty() || in.read(reinterpret_cast<char*>(raw.data()), std::streamsize(raw.size()))) &&
                in.peek() == std::char_traits<char>::eof() && !in.bad(),
            "The project changed while opening it.");
    return raw;
}
inline Json decode(const Raw& bytes) {
    require(!bytes.empty() && bytes.size() <= max_document, "Project must be between 1 byte and 8 MiB.");
    std::vector<std::set<std::string>> scope;
    try {
        auto root = Json::parse(bytes.begin(), bytes.end(), [&](int depth, Json::parse_event_t type, Json& value) {
            require(depth < 96, "Project nesting exceeds the supported limit.");
            using E = Json::parse_event_t;
            if (type == E::object_start)
                scope.emplace_back();
            if (type == E::key)
                require(scope.back().insert(value.get<std::string>()).second, "Duplicate field in project.");
            if (type == E::object_end)
                scope.pop_back();
            return true;
        });
        check_shape(root);
        return root;
    } catch (const Json::exception&) {
        throw std::runtime_error("Unreadable .cmclab project. Check the JSON, graph and SDK fields.");
    }
}
inline bool valid_file(const files::path& file, Raw& result) {
    try {
        auto raw = read_plain(file, max_document);
        decode(raw);
        result = std::move(raw);
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

struct Document {
    files::path location;
    Json data;
    Raw saved;
    bool changed{};

    static Document open(const files::path& file) {
        require(file.is_absolute() && file.extension() == ".cmclab", "Choose an absolute .cmclab file.");
        auto bytes = read_plain(file, max_document);
        auto root = decode(bytes);
        return {file, std::move(root), std::move(bytes)};
    }

    // Saving an existing draft is compare-before-replace. A save to a new path
    // must never silently adopt a different project's identity or companion files.
    void save(const files::path& file) {
        require(file.is_absolute() && file.extension() == ".cmclab", "Choose an absolute .cmclab file.");
        const bool different = file != location;
        require(!different || !data.contains("resources") || data.at("resources").empty() ||
                    file.parent_path() == location.parent_path(),
                "Duplicate the asset folder with the project first.");
        check_shape(data);
        auto encoded = data.dump(2) + "\n";
        Raw content(encoded.begin(), encoded.end());
        require(content.size() <= max_document, "Project exceeds 8 MiB.");
        std::string err;
        const Raw empty;
        require(!different || !files::exists(file), "That project already exists. Choose a different name.");
        if (!storage::write_atomic(file, content, valid_file, err, different ? &empty : &saved)) {
            if (err.find("during sync") != std::string::npos)
                throw std::runtime_error("Another copy exists or the file changed. Reopen it or choose another name.");
            throw std::runtime_error(err);
        }
        saved = std::move(content);
        location = file;
        changed = false;
    }
};
} // namespace dkr::cmc_lab
