#pragma once
#include "graph.hpp"
#include <algorithm>
#include <array>
#include <random>

namespace dkr::cmc_lab {
inline std::string new_identity() {
    std::random_device source;
    std::string id;
    for (int i = 0; i < 4; ++i) {
        const auto word = static_cast<std::uint32_t>(source());
        for (unsigned bit = 0; bit < 32; bit += 4)
            id.push_back("0123456789abcdef"[(word >> bit) & 15]);
    }
    return id;
}

inline Json blank_project(const std::string& name, const std::string& key) {
    // Create a graph entirely offline when no optional compiler is present.
    Json root{{"format", "cmclab"}, {"formatVersion", 1}, {"projectId", new_identity()}, {"sdk", "2.2"}};
    root["metadata"] = {{"id", key},         {"name", name},       {"authors", Json::array({"Your name"})},
                        {"description", ""}, {"version", "1.0.0"}, {"minimumVersion", "1.0.14"}};
    root["target"] = {{"api", 2},
                      {"domain", "simulation"},
                      {"revisions", Json::array({"us.v77", "us.v80"})},
                      {"online", "offline-only"},
                      {"development", false},
                      {"profile", "standard"}};
    for (auto key : {"variables", "dependencies", "resources", "settings"})
        root[key] = Json::array();
    root["tools"] = {{"title", "Custom Tools"}, {"schema", 2}, {"pages", Json::array()}};
    root["editor"] = {{"activeGraphId", "main"}, {"pan", Json::array({0, 0})}, {"zoom", 1}};
    root["graphs"] = Json::array({Json{{"id", "main"},
                                       {"name", "Main Graph"},
                                       {"edges", Json::array()},
                                       {"nodes", Json::array({Json{{"id", "event"},
                                                                   {"type", "boot"},
                                                                   {"version", 1},
                                                                   {"x", 40},
                                                                   {"y", 80},
                                                                   {"params", Json::object()},
                                                                   {"literals", Json::object()}}})}}});
    return root;
}
inline std::string path_string(const files::path& path) {
    auto u = path.u8string();
    return {reinterpret_cast<const char*>(u.data()), u.size()};
}
inline files::path directory_of(const files::path& home) {
    require(home.is_absolute(), "Open CMC Lab from the launcher.");
    return home / "cmc-lab" / "projects";
}
inline files::path workspace_file(const files::path& home, std::string_view slot) {
    require(simple_name(slot), "Give your draft a short folder name with letters, numbers, dashes or underscores.");
    auto safe = "project-" + std::string(slot);
    return directory_of(home) / safe / (std::string(slot) + ".cmclab");
}

inline void validate_new_project(const std::string& title, const std::string& key) {
    require(title.find_first_not_of(" \n\t\r") != std::string::npos && title.size() <= 120, "Enter a project title.");
    require(simple_name(key) && key.find_first_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ") == std::string::npos,
            "Use lowercase letters, numbers, dashes and underscores for your mod ID.");
}

struct Workspace {
    files::path home, assets;
    Document doc;
    Json catalog;
    std::vector<files::path> library;
    std::vector<std::pair<files::path, std::string>> starters;
    std::string notice;
    bool active() const {
        return doc.data.is_object();
    }
    void refresh() {
        library.clear();
        auto base = directory_of(home);
        std::error_code ec;
        if (!files::exists(base, ec))
            return;
        require(!ec && files::is_directory(files::symlink_status(base)), "Cannot list local CMC projects.");
        for (const auto& item : files::directory_iterator(base)) {
            const auto name = path_string(item.path().filename());
            if (!name.starts_with("project-") || !simple_name(name.substr(8)) ||
                !files::is_directory(item.symlink_status(ec)) || ec)
                continue;
            auto f = workspace_file(home, name.substr(8));
            if (files::is_regular_file(files::symlink_status(f, ec)) && !ec)
                library.push_back(f);
        }
        std::sort(library.begin(), library.end());
    }
    explicit Workspace(files::path profile, files::path installed)
        : home(std::move(profile)), assets(std::move(installed)) {
        refresh();
        if (!assets.is_absolute())
            return;
        auto registry = assets / "registry" / "nodes.json";
        if (!files::is_regular_file(files::symlink_status(registry)))
            return;
        auto raw = read_plain(registry, max_document);
        auto nodes = Json::parse(raw.begin(), raw.end());
        require(nodes.is_array() && nodes.size() <= 1024, "Check the installed SDK catalogue.");
        catalog = std::move(nodes);
        for (const auto& entry : files::directory_iterator(assets / "templates")) {
            auto p = entry.path();
            if (p.extension() != ".cmclab" || !files::is_regular_file(entry.symlink_status()))
                continue;
            auto reference = Document::open(p);
            auto label = reference.data.at("metadata").at("name").get<std::string>();
            starters.emplace_back(p, label + "   /   SDK 2.2");
        }
        std::sort(starters.begin(), starters.end());
        // Enumerate only installed 2.2 source examples, just as engine.model does.
        // The SDK files are immutable. A draft stores the example ID, never a path.
        const auto examples = assets / "sdk" / "DKR-R-Modding-SDK-2.2" / "examples";
        if (!files::is_directory(examples))
            return;
        std::vector<std::pair<files::path, std::string>> native;
        for (const auto& entry : files::directory_iterator(examples)) {
            auto key = path_string(entry.path().filename());
            if (!simple_name(key) || !files::is_directory(entry.symlink_status()) ||
                !files::is_regular_file(files::symlink_status(entry.path() / "mod.toml")))
                continue;
            auto label = key;
            std::replace(label.begin(), label.end(), '-', ' ');
            native.emplace_back(entry.path(), "SDK source  /  " + label);
        }
        std::sort(native.begin(), native.end());
        starters.insert(starters.end(), native.begin(), native.end());
    }
    void create(std::string title, std::string key, const files::path& sample = {}) {
        require(!active() || !doc.changed, "Save or discard the current draft first.");
        validate_new_project(title, key);
        auto path = workspace_file(home, key);
        Document created;
        if (sample.empty() || sample.extension() != ".cmclab") {
            created.data = blank_project(title, key);
            if (!sample.empty()) {
                require(std::any_of(starters.begin(), starters.end(),
                                    [&](const auto& entry) { return entry.first == sample; }),
                        "Choose an installed SDK example.");
                created.data["mode"] = "source";
                created.data["example"] = path_string(sample.filename());
                created.data["graphs"][0]["nodes"] = Json::array();
                created.data["metadata"]["description"] = "SDK source example. Export source to customise its files.";
            }
        } else {
            created = Document::open(sample);
            // Templates are immutable legacy examples. Upgrade only the newly created graph.
            if (std::any_of(starters.begin(), starters.end(), [&](const auto& entry) { return entry.first == sample; }))
                created.data["sdk"] = "2.2";
            created.data["projectId"] = new_identity();
            created.data["metadata"]["name"] = title;
            created.data["metadata"]["id"] = key;
        }
        created.save(path);
        doc = std::move(created);
        refresh();
    }
    void open(const files::path& file) {
        require(!active() || !doc.changed, "Save or discard your current changes first.");
        auto read = Document::open(file);
        doc = std::move(read);
    }
    void store() {
        require(active(), "Open a project first.");
        doc.save(doc.location);
    }
};
} // namespace dkr::cmc_lab
