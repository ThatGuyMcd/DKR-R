#pragma once
#include "workspace.hpp"
#include <cctype>
#include "../mods/legacy_mod_format.hpp"

namespace dkr::cmc_lab {
inline files::path exchange_root(const files::path& home, const char* name) {
    auto base = files::canonical(home);
    for (const char* child : {"cmc-lab", name}) {
        base /= child;
        files::create_directory(base);
        require(files::is_directory(files::symlink_status(base)) && files::canonical(base) == base,
                "Use ordinary local creator folders.");
    }
    return base;
}

// Move only the declared portable resources and a passive project document.
// The destination folder must be new. Publish the project file last, so an
// interrupted transfer cannot appear as a working project in the library.
inline void copy_project(const Document& doc, const files::path& target, const Raw* replacement = nullptr) {
    require(!doc.changed && doc.saved == read_plain(doc.location, max_document), "Save or reopen before transferring.");
    require(target.is_absolute() && target.extension() == ".cmclab" && simple_name(path_string(target.stem())),
            "Choose a portable draft name.");
    auto folder = target.parent_path();
    require(!files::exists(folder), "Project already exists. Choose a fresh slot.");
    auto& ref = doc.data;
    const auto table = ref.find("resources");
    std::vector<std::pair<files::path, Raw>> assets;
    if (table != ref.end() && !table->empty()) {
        require(table->is_array() && table->size() <= 256, "At most 256 project assets.");
        auto root = doc.location.parent_path() / "assets";
        require(files::is_directory(files::symlink_status(root)) && files::canonical(root) == root,
                "Missing local assets folder.");
        std::set<std::string> unique;
        size_t remaining = 32 * mods::MiB;
        for (const auto& resource : *table) {
            auto path = resource.at("path").get<std::string>();
            require(path.starts_with("assets/"), "Choose a project asset.");
            auto leaf = path.substr(7);
            require(!leaf.empty() && leaf.size() <= 100 && leaf.find("..") == leaf.npos && leaf.back() != '.' &&
                        leaf.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-") ==
                            leaf.npos,
                    "Asset names must be portable.");
            auto id = leaf;
            std::transform(id.begin(), id.end(), id.begin(), [](unsigned char c) { return char(std::tolower(c)); });
            require(unique.insert(id).second, "A project resource is repeated.");
            auto payload = read_plain(root / leaf, remaining);
            remaining -= payload.size();
            require(!resource.contains("sha256") || resource.at("sha256").get<std::string>() == mods::sha256(payload),
                    "Resource changed. Recheck its digest.");
            assets.emplace_back(folder / "assets" / leaf, std::move(payload));
        }
    }
    require(files::is_directory(files::symlink_status(folder.parent_path())) && files::create_directory(folder),
            "Cannot reserve that new project folder.");
    const Raw empty;
    std::string reason;
    if (!assets.empty())
        require(files::create_directory(folder / "assets"), "Cannot create the asset folder.");
    for (const auto& [path, bytes] : assets) {
        auto valid_asset = [](const files::path& candidate, Raw& raw) {
            try {
                raw = read_plain(candidate, 32 * mods::MiB);
                return true;
            } catch (const std::exception&) {
                return false;
            }
        };
        if (!storage::write_atomic(path, bytes, valid_asset, reason, &empty))
            throw std::runtime_error(reason);
        require(read_plain(path, bytes.size()) == bytes, "Asset copy failed verification.");
    }
    if (!storage::write_atomic(target, replacement ? *replacement : doc.saved, valid_file, reason, &empty))
        throw std::runtime_error(reason);
}

inline void fork_project(Workspace& lab, const std::string& title, const std::string& key, const files::path& original,
                         bool upgrade) {
    require(!lab.active() || !lab.doc.changed, "Save or discard the current draft first.");
    validate_new_project(title, key);
    require(std::find(lab.library.begin(), lab.library.end(), original) != lab.library.end(),
            "Choose a saved project from this library.");
    const auto source = Document::open(original);
    auto copy = source.data;
    copy["projectId"] = new_identity();
    copy["metadata"]["id"] = key;
    copy["metadata"]["name"] = title;
    if (upgrade)
        copy["sdk"] = "2.2";
    check_shape(copy);
    const auto encoded = copy.dump(2) + "\n";
    require(encoded.size() <= max_document, "Project exceeds 8 MiB.");
    const Raw payload(encoded.begin(), encoded.end());
    const auto target = workspace_file(lab.home, key);
    copy_project(source, target, &payload);
    lab.open(target);
    lab.refresh();
}
} // namespace dkr::cmc_lab
