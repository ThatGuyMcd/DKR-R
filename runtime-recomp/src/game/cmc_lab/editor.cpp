#include "editor.hpp"
#include "resources.hpp"
#include "test_session.hpp"
#include "job.hpp"
#include "transfer.hpp"
#include "launcher_style.hpp"
#include "imgui/imgui.h"
#include "../lab_agent/session.hpp"

#include <algorithm>
#include <chrono>
#include <string_view>
#include <stdexcept>
#include <cctype>
#include <cmath>
#include <cstring>
#include <deque>
#include <map>
#include <array>
#include <optional>
#include <string>
#include <utility>

namespace dkr::cmc_lab {
namespace {
namespace ui = ImGui;
const ImVec4 sea{.23f, .89f, .77f, 1.f}, gold{1.f, .77f, .31f, 1.f};
constexpr const char* pages[] = {"Projects", "Details", "Blocks", "Settings", "Checks", "Files"};

std::string field(const Json& item, const char* k) {
    auto it = item.find(k);
    return it != item.end() && it->is_string() ? it->get<std::string>() : std::string{};
}
struct Panel {
    Workspace lab;
    lab_agent::Session agent;
    int selectedOption = -1;
    char title[144]{"My first code"}, key[65]{"my_first_code"}, filter[80]{};
    std::string source, output;
    size_t sample{}, graph{}, node{};
    int page{};
    std::optional<int> body_page;
    bool close{}, ask{};
    std::string message;
    ImVec4 tone = sea;
    std::optional<TestRequest> request;

    // Keep the launcher summary readable even when the test returns long SDK log lines.
    std::string test_details;
    std::string digest;

    explicit Panel(const files::path& home) : lab(home, resource_directory(home)) {}
    void announce(std::string note, ImVec4 color = sea) {
        message = std::move(note);
        tone = color;
    }
    struct History {
        std::deque<std::string> back, forward;
        std::string current;
        std::size_t cost{};
        ImGuiID last{};
        double when{};
        void record(const Json& data) {
            auto encoded = data.dump();
            if (current == encoded)
                return;
            auto id = ui::GetItemID();
            auto now = ui::GetTime();
            for (const auto& step : forward)
                cost -= step.size();
            forward.clear();
            if (!current.empty() && (!id || id != last || !ui::GetIO().WantTextInput || now - when > .7)) {
                cost += current.size();
                back.push_back(std::move(current));
            }
            current = std::move(encoded);
            last = id;
            when = now;
            while (!back.empty() && (back.size() > 64 || cost > 24 * 1024 * 1024)) {
                cost -= back.front().size();
                back.pop_front();
            }
        }
        void step(Document& draft, bool redo) {
            auto& from = redo ? forward : back;
            auto& to = redo ? back : forward;
            require(!from.empty(), "No further changes.");
            auto restored = Json::parse(from.back());
            cost -= from.back().size();
            cost += current.size();
            to.push_back(std::move(current));
            current = std::move(from.back());
            from.pop_back();
            draft.data = std::move(restored);
            last = 0;
        }
    } history;
    void edited() {
        reviewed_source = false;
        history.record(lab.doc.data);
        lab.doc.changed = true;
        test_details.clear();
        digest.clear();
        issues = Json::array();
        message.clear();
    }
    void switch_project() {
        reviewed_source = false;
        visual_file.clear();
        visual_target.clear();
        visual_search[0] = 0;
        texture_slot = 0;
        mesh_scale = 1.f;
        visual_course = -1;
        exact_sprite = false;
        std::fill_n(sprite_anchor, 3, 0);
        file_filter[0] = 0;
        browsing_variables = false;
        variable_name[0] = 0;
        initial_number = 0;
        visual_profiles = nullptr;
        profile_query[0] = 0;
        preview_name.clear();
        preview_text.clear();
        fit_graph = true;
        cancel_wire();
        body_page.reset();
        test_details.clear();
        keyboard = std::make_shared<Keyboard>();
        history = {};
        history.current = lab.doc.data.dump();
        select_graph();
        page = 1;
        filter[0] = 0;
        digest.clear();
        issues = Json::array();
        announce("Project opened. Save to keep changes.");
    }
    void select_graph() {
        fit_graph = true;
        drag_changed = false;
        graph = node = 0;
        const auto& maps = lab.doc.data.at("graphs");
        for (size_t i = 0; i < maps.size(); ++i)
            if (maps[i].at("id") == lab.doc.data.at("editor").at("activeGraphId"))
                graph = i;
    }
    void leave() {
        if (!lab.active()) {
            close = true;
            return;
        }
        if (lab.doc.changed) {
            ask = true;
            return;
        }
        lab.doc = {};
        history = {};
        keyboard = std::make_shared<Keyboard>();
        page = 0;
        lab.refresh();
        announce("Project closed.");
    }
    void save() {
        lab.store();
        announce("Saved locally. Previous versions remain in the project folder.");
    }
    struct Keyboard {
        std::optional<std::pair<ImGuiID, std::string>> answer;
    };
    std::shared_ptr<Keyboard> keyboard = std::make_shared<Keyboard>();

    bool type_text(const char* label, char* dest, size_t capacity) {
        auto id = ui::GetID("##keyboard");
        auto& answer = keyboard->answer;
        if (answer && answer->first == id) {
            auto text = std::move(answer->second);
            answer.reset();
            if (text.size() < capacity && text != dest) {
                std::memcpy(dest, text.c_str(), text.size() + 1);
                return true;
            }
        }
        if (std::strlen(dest) <= 4096 && ui::Button("Type with controller")) {
            runtime::ui::request_text_keyboard(
                label, dest, std::min<size_t>(capacity, 4097),
                [weak = std::weak_ptr<Keyboard>(keyboard), id](const std::string& value) {
                    if (auto target = weak.lock())
                        target->answer = std::make_pair(id, value);
                });
        }
        return false;
    }
    bool line(const char* label, Json& object, const char* property, bool paragraph = false) {
        auto old = field(object, property);
        std::array<char, 8192> buffer{};
        if (old.size() >= buffer.size()) {
            ui::TextWrapped("%s is too long for this field. Original preserved.", label);
            return false;
        }
        std::copy(old.begin(), old.end(), buffer.data());
        ui::TextUnformatted(label);
        ui::SetNextItemWidth(-1);
        ui::PushID(property);
        auto updated = paragraph ? ui::InputTextMultiline("##value", buffer.data(), buffer.size(),
                                                          {-1, ui::GetTextLineHeight() * 4})
                                 : ui::InputText("##value", buffer.data(), buffer.size());
        updated = type_text(label, buffer.data(), buffer.size()) || updated;
        ui::PopID();
        if (updated) {
            object[property] = buffer.data();
            edited();
        }
        return updated;
    }

    bool importing{};
    std::vector<files::path> incoming;
    void scan_imports() {
        auto base = exchange_root(lab.home, "imports");
        incoming.clear();
        for (const auto& item : files::directory_iterator(base)) {
            const auto dir = item.path();
            if (!files::is_directory(item.symlink_status()) || !simple_name(path_string(dir.filename())))
                continue;
            auto file = dir / dir.filename();
            file.replace_extension(".cmclab");
            std::error_code ec;
            if (files::is_regular_file(files::symlink_status(file, ec)) && !ec)
                incoming.push_back(file);
            if (incoming.size() >= 256)
                break;
        }
        std::sort(incoming.begin(), incoming.end());
    }
    void intake() {
        auto root = exchange_root(lab.home, "imports");
        ui::TextColored(sea, "Import a local project");
        ui::TextWrapped(
            "Put a complete draft folder here. For a project called demo, use demo/demo.cmclab with its assets folder beside the file.");
        ui::TextWrapped("%s", path_string(root).c_str());
        if (ui::Button("Back to library")) {
            importing = false;
            return;
        }
        if (ui::Button("Refresh incoming projects"))
            scan_imports();
        if (incoming.empty())
            ui::TextDisabled("No drafts found yet.");
        for (const auto& path : incoming) {
            auto slot = path_string(path.stem());
            if (ui::Button(("Import   " + slot).c_str())) {
                auto doc = Document::open(path);
                auto target = workspace_file(lab.home, slot);
                exchange_root(lab.home, "projects");
                copy_project(doc, target);
                lab.open(target);
                lab.refresh();
                importing = false;
                switch_project();
                announce("Imported a local copy. The source is intact.");
                return;
            }
        }
    }

    bool show_examples = false;
    bool advanced = false;
    bool focus_problem = false;

    struct Guide {
        const char* id;
        const char* label;
        const char* help;
    };
    static const Guide* guide(const Json& spec) {
        static constexpr Guide guides[] = {
            {"boot", "Game starts", "Run once when the game starts."},
            {"frame", "Every frame", "Repeat these steps as the game runs."},
            {"frame_end", "End of frame", "Run after each frame's updates."},
            {"race_setup", "Racers ready", "Start here to give each racer a bonus before the race."},
            {"hud", "Screen element drawn", "Run after the game draws a display element."},
            {"tool", "Tool activated", "Start when a player uses a tool action."},
            {"boolean", "True or false", "Use a yes or no answer to choose a path."},
            {"branch", "If / else", "Choose one path for true and another for false."},
            {"racers", "For each racer", "Repeat the connected steps for every racer."},
            {"racer_bananas", "Count bananas", "Read this racer's current banana count."},
            {"set_bananas", "Set banana count", "Connect a racer and an amount. For seven bananas, use 7."},
            {"setting", "Read a setting", "Use a value from Settings, such as starting bananas."},
            {"variable", "Read stored value", "Read a value saved by another block."},
            {"set_variable", "Store a value", "Keep a value for another block to read."},
            {"repeat", "Repeat steps", "Run the connected steps a limited number of times."},
            {"sub", "Subtract", "Take the second number away from the first."},
            {"mul", "Multiply", "Multiply two numbers. For example, 3 times 2 gives 6."},
            {"div", "Divide", "Divide the first number by the second. Avoid dividing by zero."},
            {"and", "Both are true", "True only when both checks pass."},
            {"or", "Either is true", "True if one or both checks pass."},
            {"not", "Reverse true / false", "Turn true into false and false into true."},
        };
        const auto type = field(spec, "id");
        for (const auto& entry : guides)
            if (type == entry.id)
                return &entry;
        return nullptr;
    }

    static std::string plain_group(const std::string& group) {
        if (group == "Events")
            return "When to start";
        if (group == "Flow & Logic")
            return "Choices and loops";
        if (group == "Racers & AI")
            return "Players and computer racers";
        if (group == "Settings & Values")
            return "Settings and numbers";
        if (group == "Camera & HUD")
            return "Camera and screen";
        if (group == "Variables")
            return "Remember values";
        return group;
    }

    void projects() {
        if (importing) {
            intake();
            return;
        }
        if (ui::Button("Import a .cmclab draft")) {
            scan_imports();
            importing = true;
            return;
        }
        auto choice = LauncherStyle::library(*this);
        if (choice.refresh)
            lab.refresh();
        if (choice.open) {
            lab.open(lab.library.at(*choice.open));
            switch_project();
        } else if (choice.copy) {
            auto original = lab.library.at(*choice.copy);
            require(workspace_file(lab.home, key) != original,
                    "Change Mod ID before copying. Try adding _copy to the end.");
            fork_project(lab, title, key, original, false);
            switch_project();
            announce("Created a new project from the selected draft. Original preserved.");
        } else if (choice.create) {
            lab.create(title, key, sample ? lab.starters.at(sample - 1).first : files::path{});
            switch_project();
            announce(lab.doc.data.value("mode", "graph") == "source"
                         ? "Created SDK example. Open Code editor to edit main.c."
                         : "Created project. Open Blocks to start wiring.");
        }
    }
    void duplicate_draft(bool upgrade) {
        require(!lab.doc.changed, "Save the draft before making a copy.");
        const auto original = lab.doc.location;
        const auto base = path_string(original.stem()).substr(0, 48) + (upgrade ? "_sdk22" : "_copy");
        auto slot = base;
        for (int i = 2; files::exists(workspace_file(lab.home, slot)); ++i)
            slot = base + "_" + std::to_string(i);
        auto name = field(lab.doc.data.at("metadata"), "name");
        if (name.size() <= 110)
            name += upgrade ? " (SDK 2.2)" : " copy";
        fork_project(lab, name, slot, original, upgrade);
        switch_project();
        announce("Opened " + slot + ". Original preserved. Check this copy before building.");
    }

    void details() {
        auto& doc = lab.doc.data;
        auto& m = doc.at("metadata");
        ui::TextColored(sea, "About your mod");
        if (doc.value("mode", "graph") == "source")
            ui::TextWrapped("This name and ID identify your local draft. The installed example's manifest controls "
                            "the packaged mod. Read Files before exporting from Checks.");
        else
            ui::TextWrapped("Give your mod a name and description. Open Blocks to change what it does, "
                            "then use Checks to review it before testing.");
        line("Title", m, "name");
        if (ui::CollapsingHeader("Advanced: identity and compatibility")) {
            ui::TextWrapped("Other mods can depend on this ID. Keep it unchanged for updates.");
            line("Mod ID", m, "id");
            line("Version", m, "version");
            line("Minimum game version", m, "minimumVersion");
        }
        line("Description", m, "description", true);
        if (m.contains("authors") && m["authors"].is_array()) {
            auto& authors = m["authors"];
            ui::TextColored(sea, "Authors");
            for (size_t i = 0; i < authors.size(); ++i) {
                ui::PushID(int(i));
                Json author = {{"name", authors[i]}};
                if (line("Author", author, "name"))
                    authors[i] = author["name"];
                if (authors.size() > 1 && ui::Button("Remove author")) {
                    authors.erase(i);
                    edited();
                    ui::PopID();
                    break;
                }
                ui::PopID();
            }
            if (authors.size() < 12 && ui::Button("Add author")) {
                authors.push_back("");
                edited();
            }
        }
        ui::Separator();
        const bool legacy = field(doc, "sdk") == "2.1";
        ui::TextColored(sea, "Build target   /   SDK %s", field(doc, "sdk").c_str());
        if (legacy) {
            ui::TextWrapped("This draft stays on SDK 2.1. To try 2.2, save first and make a separate copy. "
                            "Review the copy in Checks before building.");
            if (ui::Button("Create SDK 2.2 copy")) {
                duplicate_draft(true);
                return;
            }
        }
        ui::TextWrapped("Simulation projects are offline only. A build does not grant access to online play.");
        project_options();
    }

    static std::string next_key(const Json& entries, std::string prefix) {
        auto key = prefix;
        for (size_t count = 2;
             std::any_of(entries.begin(), entries.end(), [&](const auto& item) { return field(item, "id") == key; });
             ++count)
            key = prefix + "_" + std::to_string(count);
        return key;
    }
    void project_options() {
        auto& doc = lab.doc.data;
        auto& destination = doc.at("target");
        for (auto k : {"dependencies", "resources"})
            if (!doc.contains(k))
                doc[k] = Json::array();
        if (doc.value("mode", "graph") == "source") {
            ui::TextWrapped(
                "Installed SDK example. The manifest determines its ID, behaviour and permissions. Edit main.c in Files to customise your copy.");
            return;
        }
        if (ui::CollapsingHeader("Build target")) {
            ui::TextDisabled("API 2   /   Simulation   /   Offline only");
            for (auto label : {"compact", "standard", "large"}) {
                if (ui::RadioButton(label, field(destination, "profile") == label)) {
                    destination["profile"] = label;
                    edited();
                }
            }
            for (auto revision : {"us.v77", "us.v80"}) {
                auto& list = destination.at("revisions");
                require(list.is_array(), "Missing revision list.");
                bool included = std::find(list.begin(), list.end(), revision) != list.end();
                if (ui::Checkbox(revision, &included)) {
                    if (included)
                        list.push_back(revision);
                    else {
                        require(list.size() > 1, "Keep at least one supported revision.");
                        std::erase(list.get_ref<Json::array_t&>(), Json(revision));
                    }
                    edited();
                }
            }
            auto development = destination.value("development", false);
            if (ui::Checkbox("Development tools", &development)) {
                destination["development"] = development;
                edited();
            }
        }
        if (ui::CollapsingHeader("Dependencies")) {
            auto& list = doc.at("dependencies");
            ui::TextWrapped("Use a mod ID or mod ID followed by a colon and version.");
            for (size_t i = 0; i < list.size(); ++i) {
                ui::PushID(int(i));
                Json entry = {{"id", list[i]}};
                if (line("Required mod", entry, "id"))
                    list[i] = entry["id"];
                const bool drop = ui::Button("Remove dependency");
                ui::PopID();
                if (drop) {
                    list.erase(i);
                    edited();
                    break;
                }
            }
            if (list.size() < 128 && ui::Button("Add dependency")) {
                list.push_back("");
                edited();
            }
        }
    }

    char file_filter[96]{};
    std::string preview_name, preview_text;
    bool reviewed_source = false;
    std::vector<char> source_buffer;
    bool file_matches(std::string name) const {
        auto lower = [](unsigned char c) { return char(std::tolower(c)); };
        std::string query(file_filter);
        std::transform(query.begin(), query.end(), query.begin(), lower);
        std::transform(name.begin(), name.end(), name.begin(), lower);
        return name.find(query) != std::string::npos;
    }

    Json visual_profiles;
    char profile_query[96]{};

    void billboard_profiles(const files::path& folder) {
        ui::TextColored(sea, "Billboard++   /   Offline Modern   /   US 77 and 80");
        ui::TextWrapped("The installed example uses billboard_plus_plus 0.2.0 by ThatGuyMcd. Your draft ID only names "
                        "your local copy. The editable ZIP contains main.c, mod.toml, dkr.json and profiles.json. "
                        "Get sculpt.py from the SDK example to generate artwork separately.");
        if (!ui::CollapsingHeader("Explore visual targets"))
            return;
        if (visual_profiles.is_null()) {
            const auto bytes = read_plain(folder / "profiles.json", 256 * 1024);
            auto data = Json::parse(bytes.begin(), bytes.end());
            require(data.at("profiles").is_array() && data.at("profiles").size() <= 512,
                    "Reinstall the SDK 2.2 example to read its profiles.");
            for (const auto& profile : data.at("profiles")) {
                require(!field(profile, "source").empty() && !field(profile, "shape").empty(),
                        "The installed target list is incomplete.");
                for (auto revision : {"77", "80"})
                    require(profile.at("bindings").at(revision).at(0).is_number_integer(),
                            "A visual target is missing its US asset number.");
            }
            visual_profiles = std::move(data.at("profiles"));
        }
        ui::SetNextItemWidth(-1);
        ui::InputTextWithHint("##profile-search", "Find a target or shape", profile_query, sizeof(profile_query));
        type_text("Find a visual target", profile_query, sizeof(profile_query));
        ui::TextWrapped("%d targets. Open one to compare the two US asset numbers.", int(visual_profiles.size()));
        int matches = 0;
        for (const auto& profile : visual_profiles) {
            const auto identifier = field(profile, "source");
            const auto shape = field(profile, "shape");
            auto text = identifier + " " + shape + " " + field(profile, "kind");
            if (*profile_query &&
                std::search(text.begin(), text.end(), profile_query, profile_query + std::strlen(profile_query),
                            [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); }) ==
                    text.end())
                continue;
            ui::PushID(matches++);
            if (ui::TreeNode("target", "%s", identifier.c_str())) {
                ui::TextWrapped("%s   /   %s", field(profile, "kind").c_str(), shape.c_str());
                for (auto revision : {"77", "80"}) {
                    const auto& binding = profile.at("bindings").at(revision);
                    ui::TextWrapped("US %s   /   Asset %s", revision, binding.at(0).dump().c_str());
                }
                ui::TreePop();
            }
            ui::PopID();
        }
        if (!matches)
            ui::TextWrapped("No targets found. Try tree or balloon.");
        if (*profile_query && ui::Button("Clear target search"))
            profile_query[0] = 0;
    }

    void source_browser() {
        const auto example = field(lab.doc.data, "example");
        if (field(lab.doc.data, "sdk") != "2.2") {
            ui::TextWrapped("This source browser uses SDK 2.2. Keep your original and choose Create SDK 2.2 copy "
                            "in Details to explore the newer example.");
            return;
        }
        const auto root = lab.assets / "sdk" / "DKR-R-Modding-SDK-2.2" / "examples";
        const auto installed = std::find_if(lab.starters.begin(), lab.starters.end(), [&](const auto& entry) {
            return entry.first.parent_path() == root && path_string(entry.first.filename()) == example;
        });
        require(installed != lab.starters.end() && files::is_directory(files::symlink_status(installed->first)),
                "This example needs the installed SDK 2.2. Reinstall the creator tools to read it.");
        ui::TextWrapped("%s   /   SDK 2.2", installed->second.c_str());
        if (example == "billboard-plus-plus")
            billboard_profiles(installed->first);
        ui::TextWrapped(
            "Read GUIDE.txt first if present. Look in main.c for game behaviour and mod.toml for permissions. "
            "Edit main.c in this project. Other files are read only. Save keeps the installed example intact.");
        type_text("Find a source file", file_filter, sizeof(file_filter));
        std::vector<files::path> entries;
        for (const auto& item : files::directory_iterator(installed->first)) {
            const auto ext = path_string(item.path().extension());
            if (files::is_regular_file(item.symlink_status()) &&
                (ext == ".c" || ext == ".h" || ext == ".inl" || ext == ".toml" || ext == ".json" || ext == ".txt" ||
                 ext == ".md") &&
                file_matches(path_string(item.path().filename())))
                entries.push_back(item.path());
        }
        std::sort(entries.begin(), entries.end());
        if (entries.empty())
            ui::TextWrapped("No matching text files. Clear the search to see all files.");
        for (const auto& path : entries) {
            const auto label = path_string(path.filename());
            if (ui::Selectable(label.c_str(), label == preview_name) || (preview_name.empty() && label == "main.c")) {
                const auto bytes = read_plain(path, 256 * 1024);
                std::string next(bytes.begin(), bytes.end());
                require(next.find(char(0)) == next.npos, "Open binary files in the exported copy.");
                preview_text = std::move(next);
                preview_name = label;
            }
        }
        if (!preview_name.empty()) {
            ui::TextColored(sea, "%s", preview_name.c_str());
            if (preview_name == "main.c") {
                auto& draft = lab.doc.data;
                const bool modified = draft.contains("mainSource");
                const auto& text = modified ? draft.at("mainSource").get_ref<const std::string&>() : preview_text;
                require(text.size() <= 256 * 1024 && text.find(char(0)) == text.npos, "Invalid main.c text.");
                agent.button(
                    "CMC Lab source", field(draft.at("metadata"), "name").c_str(), field(draft, "projectId"),
                    "Read and edit this draft's main.c only. No other files, build or execution. Review all source before compiling.",
                    field(draft, "sdk"));
                if (agent.active()) {
                    reviewed_source = false;
                    source_before.clear();
                    source_after.clear();
                    source_cursor = 0;
                    scroll_source = true;
                    return;
                }
                if (modified && ui::Button("Restore example (can undo)")) {
                    draft.erase("mainSource");
                    edited();
                    return;
                }
                auto& buffer = source_buffer;
                buffer.resize(256 * 1024 + 1);
                buffer[text.size()] = 0;
                std::copy(text.begin(), text.end(), buffer.begin());
                if (ui::InputTextMultiline("##main-source", buffer.data(), buffer.size(),
                                           {-1.f, std::max(10.f * ui::GetFontSize(), ui::GetContentRegionAvail().y)},
                                           ImGuiInputTextFlags_AllowTabInput)) {
                    set_source_text(buffer.data());
                }
                return;
            }
            ui::BeginChild("##source-preview", {0, std::max(9.f * ui::GetFontSize(), ui::GetContentRegionAvail().y)},
                           true, ImGuiWindowFlags_HorizontalScrollbar);
            ui::TextUnformatted(preview_text.c_str());
            ui::EndChild();
        }
    }

    static std::string asset_key(std::string path) {
        std::transform(path.begin(), path.end(), path.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        return path;
    }

    static bool asset_leaf(const std::string& name) {
        return !name.empty() && name.size() <= 100 && name.find("..") == name.npos && name.back() != '.' &&
               name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-") == name.npos;
    }

    static std::size_t check_assets(const files::path& base, const Json& list) {
        std::size_t remaining = 32 * mods::MiB;
        std::set<std::string> names;
        for (const auto& item : list) {
            const auto path = field(item, "path");
            require(path.starts_with("assets/"), "Choose a project asset.");
            const auto leaf = path.substr(7);
            require(asset_leaf(leaf), "Use a short filename with letters, numbers, dots, underscores or hyphens.");
            require(names.insert(asset_key(path)).second, "Remove the duplicate file reference.");
            const auto bytes = read_plain(base / leaf, remaining);
            remaining -= bytes.size();
            if (field(item, "sha256") != mods::sha256(bytes))
                throw std::runtime_error("File changed: " + leaf +
                                         ". Remove its reference and include it again to accept the change.");
        }
        return remaining;
    }

    std::string visual_file, visual_target;
    char visual_search[80]{};
    int texture_slot{};
    float mesh_scale{1.f};
    int visual_course{-1};
    bool exact_sprite{};
    int sprite_anchor[3]{};
    std::vector<std::string> model_targets;

    void visual_pack(const Json& resources) {
        if (!ui::CollapsingHeader("Make a visual pack   /   SDK 2.2"))
            return;
        ui::TextWrapped("Offline Modern only, US 77 and 80. Repaint a material with a PNG or replace a model with a "
                        "rigid GLB. Choose where to apply it below. The pack stays uninstalled.");
        ui::TextWrapped("Pack ID: %s", field(lab.doc.data.at("metadata"), "id").c_str());
        ui::TextColored(sea, "1. Choose included artwork");
        bool selected = false;
        for (const auto& item : resources) {
            const auto path = field(item, "path");
            const auto lower = asset_key(path);
            if (!lower.ends_with(".png") && !lower.ends_with(".glb"))
                continue;
            if (ui::RadioButton(path.c_str(), visual_file == path))
                visual_file = path;
            selected |= visual_file == path;
        }
        if (!selected) {
            ui::TextWrapped("Put a PNG or GLB in the assets folder below, choose Include and select it here.");
            return;
        }
        if (model_targets.empty()) {
            const auto file = lab.assets / "sdk" / "DKR-R-Modding-SDK-2.2" / "schema" / "visual-targets.json";
            const auto raw = read_plain(file, 2 * mods::MiB);
            const auto index = Json::parse(raw.begin(), raw.end());
            require(index.is_object(), "Install the SDK 2.2 visual target list.");
            for (const auto& [key, spec] : index.items())
                if ((key.starts_with("ASSET_OBJECTMODEL_") && field(spec, "kind") == "model") ||
                    (key.starts_with("ASSET_SPRITE_OBJECTS_") && field(spec, "kind") == "sprite"))
                    model_targets.push_back(key);
        }
        ui::TextColored(sea, "2. Find an object");
        ui::SetNextItemWidth(-1);
        bool changed_query =
            ui::InputTextWithHint("##objects", "Try LOG or BEACHTREE", visual_search, sizeof(visual_search));
        changed_query = type_text("Find an object or sprite", visual_search, sizeof(visual_search)) || changed_query;
        const auto needle = asset_key(visual_search);
        bool matched = false;
        ui::BeginChild("##targets", {0, 6 * ui::GetFrameHeight()}, true);
        if (changed_query)
            ui::SetScrollY(0);
        for (const auto& key : model_targets) {
            if (asset_key(key).find(needle) == std::string::npos)
                continue;
            matched = true;
            const auto label =
                key.starts_with("ASSET_SPRITE_OBJECTS_") ? "Sprite / " + key.substr(21) : "Model / " + key.substr(18);
            if (ui::Selectable(label.c_str(), key == visual_target) && key != visual_target) {
                visual_target = key;
                exact_sprite = false;
                visual_course = -1;
            }
        }
        ui::EndChild();
        if (!matched)
            ui::TextWrapped("No objects match. Try a shorter name.");
        if (visual_target.empty() || asset_key(visual_target).find(needle) == std::string::npos)
            return;
        ui::TextWrapped("Target: %s", visual_target.c_str());
        const bool sprite = visual_target.starts_with("ASSET_SPRITE_OBJECTS_");
        const bool mesh = asset_key(visual_file).ends_with(".glb");
        if (sprite && !mesh) {
            ui::TextWrapped("Use a rigid GLB to replace a sprite. Choose a model for a PNG repaint.");
            return;
        }
        if (visual_target == "ASSET_SPRITE_OBJECTS_BEACHTREE" && ui::Button("Use Ancient Lake example placement")) {
            visual_course = 5;
            exact_sprite = true;
            sprite_anchor[0] = -969;
            sprite_anchor[1] = 51;
            sprite_anchor[2] = -7253;
            mesh_scale = 120.f;
        }
        ui::InputInt("Course ID", &visual_course);
        if (visual_course < -1 || visual_course > 255) {
            ui::TextWrapped("Use -1 for all courses or a course number from 0 to 255.");
            return;
        }
        if (sprite)
            ui::Checkbox("Match one position", &exact_sprite);
        if (sprite && exact_sprite) {
            ui::InputInt3("World X, Y, Z", sprite_anchor);
            if (visual_course < 0 ||
                std::any_of(sprite_anchor, sprite_anchor + 3, [](int axis) { return axis < -32768 || axis > 32767; })) {
                ui::TextWrapped("Choose a course and enter whole coordinates from -32768 to 32767.");
                return;
            }
            ui::TextWrapped("Only matching sprites at this position on course %d are affected.", visual_course);
        } else if (visual_course == -1)
            ui::TextWrapped("Replaces every match across all courses.");
        else
            ui::TextWrapped("Replaces every match on course %d.", visual_course);
        if (!mesh) {
            ui::TextWrapped("Choose the original material to repaint. Slot 0 is the first material.");
            ui::SliderInt("Texture slot", &texture_slot, 0, 127, "%d", ImGuiSliderFlags_AlwaysClamp);
        } else {
            ui::TextWrapped("One rigid mesh. A scale of 1 keeps the exported size.");
            ui::InputFloat("Scale", &mesh_scale, .1f, 1.f, "%.3f");
            if (!std::isfinite(mesh_scale) || mesh_scale <= 0 || mesh_scale > 10000) {
                ui::TextWrapped("Choose a scale above zero and no more than 10000.");
                return;
            }
        }
        ui::TextColored(sea, "3. Export a separate pack");
        if (interpreter(lab.assets).empty()) {
            ui::TextWrapped("Install the creator tools to check and export this artwork.");
            return;
        }
        ui::TextWrapped(
            "This saves the draft. The SDK checks the artwork and inspects the pack before reporting success.");
        if (ui::Button("Save and export .dkrassets")) {
            Json rule{{"source", visual_target},
                      {"path", visual_file},
                      {"slot", texture_slot},
                      {"course", visual_course},
                      {"scale", mesh ? mesh_scale : 1.f}};
            if (sprite && exact_sprite)
                rule["position"] = {sprite_anchor[0], sprite_anchor[1], sprite_anchor[2]};
            start("visual", rule);
        }
    }

    void project_files() {
        auto& doc = lab.doc.data;
        if (doc.value("mode", "graph") == "source") {
            source_browser();
            return;
        }
        {
            ui::TextWrapped("This is a block project. To write C, create an SDK 2.2 source project from Projects. "
                            "To edit generated C externally, export the source ZIP from Checks.");
            auto& list = doc.at("resources");
            if (field(doc, "sdk") == "2.2")
                visual_pack(list);
            ui::TextWrapped(
                "Only declared files from this draft's assets folder are included. Assets can use up to 32 MiB. Leave space for tools and generated files in the final package.");
            type_text("Find by file name or asset ID", file_filter, sizeof(file_filter));
            ui::TextColored(sea, "In this mod   /   %d", int(list.size()));
            for (size_t i = 0; i < list.size(); ++i) {
                auto& item = list[i];
                if (!file_matches(field(item, "path") + " " + field(item, "id")))
                    continue;
                ui::PushID(int(i));
                ui::TextUnformatted(field(item, "path").c_str());
                line("Asset ID", item, "id");
                const bool drop = ui::Button("Remove reference");
                ui::PopID();
                if (drop) {
                    list.erase(i);
                    edited();
                    break;
                }
            }
            auto base = lab.doc.location.parent_path() / "assets";
            ui::Separator();
            ui::TextColored(sea, "Available files");
            ui::TextWrapped("Place files here, then select Include. Removing a reference keeps the original file.");
            ui::TextWrapped("%s", path_string(base).c_str());
            if (!files::exists(base)) {
                if (ui::Button("Create assets folder"))
                    files::create_directory(base);
                return;
            }
            require(files::is_directory(files::symlink_status(base)) && files::canonical(base) == base,
                    "Use a local assets folder.");
            if (!list.empty() && ui::Button("Verify included files")) {
                const auto remaining = check_assets(base, list);
                announce("Files match. " + std::to_string(remaining / 1024) +
                         " KiB left for assets. "
                         "Tools and generated files also count toward the final package limit.");
            }
            std::set<std::string> taken;
            for (const auto& item : list)
                taken.insert(asset_key(field(item, "path")));
            size_t count = 0;
            for (auto& entry : files::directory_iterator(base)) {
                if (++count > 256)
                    break;
                auto name = path_string(entry.path().filename());
                if (!files::is_regular_file(entry.symlink_status()) || !asset_leaf(name))
                    continue;
                auto relative = "assets/" + name;
                if (taken.contains(asset_key(relative)) || !file_matches(name))
                    continue;
                if (list.size() < 256 && ui::Button(("Include   " + name).c_str())) {
                    const auto remaining = check_assets(base, list);
                    require(files::file_size(entry.path()) <= remaining,
                            "This file exceeds the remaining asset budget. Remove a reference or use a smaller file.");
                    auto bytes = read_plain(entry.path(), remaining);
                    list.push_back(
                        {{"id", next_key(list, "resource")}, {"path", relative}, {"sha256", mods::sha256(bytes)}});
                    edited();
                    break;
                }
            }
        }
    }
    // Edit the same default that the project and SDK already use. No
    // narrowing or clamping of an imported value just because it was opened.
    static bool numeric_option(const Json& entry) {
        if (field(entry, "kind") != "number")
            return false;
        for (const auto* key : {"min", "max", "default"}) {
            if (!entry.contains(key) || !entry.at(key).is_number())
                return false;
            const auto v = entry.at(key).get<double>();
            if (!std::isfinite(v) || std::abs(v) > 1000000 || std::floor(v) != v)
                return false;
        }
        int low = entry.at("min").get<int>(), high = entry.at("max").get<int>();
        int value = entry.at("default").get<int>();
        if (low >= high || value < low || value > high)
            return false;
        return true;
    }
    void set_default(Json& entry, int value) {
        entry["default"] = value;
        edited();
    }
    bool quick_value(Json& entry) {
        if (advanced || !numeric_option(entry))
            return false;
        int low = entry.at("min"), high = entry.at("max"), value = entry.at("default");
        ui::TextColored(sea, "%s", field(entry, "name").c_str());
        ui::TextWrapped("Choose the starting value. Players can change it from %d to %d.", low, high);
        ui::SetNextItemWidth(-1);
        if (ui::SliderInt("##default", &value, low, high, "%d", ImGuiSliderFlags_AlwaysClamp)) {
            set_default(entry, value);
        }
        return true;
    }

    void settings() {
        auto& doc = lab.doc.data;
        const bool graph_mode = doc.value("mode", "graph") != "source";
        if (graph_mode) {
            if (ui::RadioButton("Player options", !browsing_variables))
                browsing_variables = false;
            ui::SameLine();
            if (ui::RadioButton("Variables", browsing_variables))
                browsing_variables = true;
        }
        if (!doc.contains("variables"))
            doc["variables"] = Json::array();
        if (!doc.contains("settings"))
            doc["settings"] = Json::array();
        if (graph_mode && browsing_variables) {
            studio_heading("My variables");
            variable_shelf();
            return;
        }
        auto& settings = doc.at("settings");
        ui::Checkbox("Advanced settings", &advanced);
        for (size_t i = 0; i < settings.size(); ++i) {
            auto& entry = settings[i];
            ui::PushID(int(i));
            if (entry.is_object() && quick_value(entry)) {
                ui::Separator();
                ui::PopID();
                continue;
            }
            if (entry.is_object() && ui::CollapsingHeader((field(entry, "name") + "###setting").c_str())) {
                line("Label", entry, "name");
                line("Setting ID", entry, "id");
                ui::Text("Type: %s", field(entry, "kind").c_str());
                for (const char* k : {"min", "max", "default"}) {
                    if (!entry.contains(k))
                        continue;
                    if (entry[k].is_boolean()) {
                        bool value = entry[k].get<bool>();
                        if (ui::Checkbox(k, &value)) {
                            entry[k] = value;
                            edited();
                        }
                    } else if (entry[k].is_number()) {
                        double v = entry[k].get<double>();
                        if (ui::InputDouble(k, &v, 1, 10, "%.6g") && std::isfinite(v)) {
                            entry[k] = v;
                            edited();
                        }
                    } else if (entry[k].is_string())
                        line(k, entry, k);
                }
                if (field(entry, "kind") == "enum" && entry.contains("options") && entry.at("options").is_array()) {
                    auto& options = entry.at("options");
                    for (size_t j = 0; j < options.size(); ++j) {
                        ui::PushID(int(j));
                        Json label = {{"value", options[j]}};
                        auto selected = entry.at("default") == options[j];
                        if (line("Option", label, "value")) {
                            options[j] = label.at("value");
                            if (selected)
                                entry["default"] = options[j];
                        }
                        if (ui::RadioButton("Use by default", selected)) {
                            entry["default"] = options[j];
                            edited();
                        }
                        ui::PopID();
                    }
                    if (options.size() < 128 && ui::Button("New choice")) {
                        options.push_back("Choice " + std::to_string(options.size() + 1));
                        edited();
                    }
                }
                if (entry.value("kind", "") == "number") {
                    bool live = entry.value("live", false);
                    if (ui::Checkbox("Live adjustment", &live)) {
                        entry["live"] = live;
                        edited();
                    }
                }
            }
            bool remove = ui::Button("Remove setting");
            ui::PopID();
            if (remove) {
                settings.erase(i);
                edited();
                break;
            }
        }
        if (settings.size() < 128) {
            for (auto kind : {"number", "enum", "string"}) {
                if (ui::Button(("New " + std::string(kind) + " setting").c_str())) {
                    Json entry = {
                        {"id", next_key(settings, "value")}, {"kind", kind}, {"name", "New value"}, {"live", false}};
                    if (entry["kind"] == "number") {
                        entry["min"] = 0;
                        entry["max"] = 10;
                        entry["default"] = 1;
                    } else if (entry["kind"] == "enum") {
                        entry["options"] = Json::array({"Choice A", "Choice B"});
                        entry["default"] = "Choice A";
                    } else
                        entry["default"] = "";
                    settings.push_back(std::move(entry));
                    edited();
                }
            }
        }
    }

#include "variable_ui.inl"

    void value_field(const std::string& name, Json& object, const Json& descriptor = {}) {
        auto& value = object.at(name);
        const auto kind = field(descriptor, "type");
        if (value.is_boolean()) {
            bool enabled = value.get<bool>();
            if (ui::Checkbox(name.c_str(), &enabled)) {
                value = enabled;
                edited();
            }
        } else if (value.is_number()) {
            ui::TextWrapped("%s", advanced ? name.c_str() : socket_label(name));
            ui::PushID(name.c_str());
            ui::SetNextItemWidth(-1.f);
            if (kind == "int") {
                auto current = value.get<std::int64_t>();
                if (ui::InputScalar("##number", ImGuiDataType_S64, &current)) {
                    value = current;
                    edited();
                }
            } else {
                auto number = value.get<double>();
                if (ui::InputDouble("##number", &number, 1, 10, "%.6g") && std::isfinite(number)) {
                    value = number;
                    edited();
                }
            }
            ui::PopID();
        } else if (value.is_string() && (kind == "enum" || kind == "setting" || kind == "variable")) {
            const auto& options = kind == "enum" ? descriptor.at("choices")
                                                 : lab.doc.data.at(kind == "setting" ? "settings" : "variables");
            const auto text = value.get<std::string>();
            const char* label = kind == "variable" ? "Variable" : name.c_str();
            ui::TextWrapped("%s", label);
            ui::PushID(name.c_str());
            ui::SetNextItemWidth(-1.f);
            if (ui::BeginCombo("##choice", text.c_str())) {
                for (size_t i = 0; i < options.size(); i++) {
                    const auto& option = options.at(i);
                    const auto id = kind == "enum" ? option.get<std::string>() : field(option, "id");
                    ui::PushID(int(i));
                    if (ui::Selectable(id.c_str(), text == id)) {
                        value = id;
                        edited();
                    }
                    ui::PopID();
                }
                ui::EndCombo();
            }
            ui::PopID();
        } else if (value.is_string())
            line(name.c_str(), object, name.c_str(), kind == "json");
    }
    void inputs(Json& current, const Json& spec, const Json& wires) {
        auto& params = current.at("params");
        const auto block_type = field(current, "type");
        if (block_type == "variable" || block_type == "set_variable") {
            ui::TextWrapped("%s", block_type == "variable" ? "Send this number to a value input."
                                                           : "Connect Start and supply the new number on Value.");
            if (ui::Button("Manage variables")) {
                browsing_variables = true;
                page = 3;
            }
        }
        for (auto& [key, v] : params.items()) {
            if (spec.at("params").contains(key))
                value_field(key, params, spec.at("params").at(key));
        }
        auto& literals = current.at("literals");
        for (auto& [socket, type] : spec.at("inputs").items()) {
            const auto connected = std::any_of(wires.begin(), wires.end(), [&](const auto& edge) {
                return edge.at("to") == current.at("id") && edge.at("in") == socket;
            });
            const auto kind = type.get<std::string>();
            if (connected || (kind != "number" && kind != "bool" && kind != "text")) {
                ui::TextWrapped("%s: %s", advanced ? socket.c_str() : socket_label(socket),
                                connected ? "Connected" : "Choose an output on another block first.");
                continue;
            }
            ui::PushID(socket.c_str());
            if (literals.contains(socket)) {
                value_field(socket, literals);
                if (ui::Button("Clear input value")) {
                    literals.erase(socket);
                    edited();
                }
            } else if (ui::Button(
                           (std::string("Set value for ") + socket_label(socket) + (advanced ? "  /  " + kind : ""))
                               .c_str())) {
                if (kind == "bool")
                    literals[socket] = false;
                else if (kind == "text")
                    literals[socket] = "";
                else
                    literals[socket] = 0;
                edited();
            }
            ui::PopID();
        }
    }
    void copy_block(Json& g, const Json& current, const Json& spec) {
        require(spec.at("kind") != "event", "Add an action or value instead of duplicating a callback.");
        auto duplicate = current;
        insert_block(g, spec);
        auto& destination = g.at("nodes").back();
        destination["params"] = duplicate.at("params");
        destination["literals"] = duplicate.at("literals");
        node = g.at("nodes").size() - 1;
        cancel_wire();
        edited();
    }
#include "studio_ui.inl"

    std::string wire_hint;
    bool reset_catalog_scroll{};

    void cancel_wire() {
        reset_catalog_scroll = !source.empty();
        source.clear();
        output.clear();
        wire_hint.clear();
    }

    void start_wire(const std::string& block_id, const std::string& pin) {
        reset_catalog_scroll = true;
        source = block_id;
        output = pin;
        wire_hint.clear();
    }

    void finish_wire(Json& g, const std::string& target, const std::string& pin) {
        if (target == source) {
            wire_hint = "Choose an input on a different block.";
            return;
        }
        const auto& start = definition(lab.catalog, field(block(g, source), "type"));
        const auto& end = definition(lab.catalog, field(block(g, target), "type"));
        const auto from = field(start.at("outputs"), output.c_str());
        const auto to = field(end.at("inputs"), pin.c_str());
        if (from != to) {
            if (from == "exec")
                wire_hint = std::string(socket_label(pin)) + " needs a value. Use Start for this step.";
            else if (to == "exec")
                wire_hint = "Start needs a step. This wire carries a value.";
            else
                wire_hint = std::string(socket_label(output)) + " cannot feed " + socket_label(pin) +
                            ". Choose a matching value type.";
            return;
        }
        try {
            connect(g, lab.catalog, source, output, target, pin);
        } catch (const std::runtime_error& error) {
            wire_hint = error.what();
            return;
        }
        cancel_wire();
        edited();
    }

    void blocks() {
        auto& doc = lab.doc.data;
        if (doc.value("mode", "graph") == "source") {
            ui::TextWrapped(
                "SDK example: %s. The example is read from the installed SDK. Export source to edit it externally.",
                field(doc, "example").c_str());
            return;
        }
        auto& maps = doc.at("graphs");
        for (size_t i = 0; i < maps.size(); ++i) {
            ui::PushID(int(i));
            if (ui::RadioButton(field(maps[i], "name").c_str(), graph == i)) {
                graph = i;
                fit_graph = true;
                node = 0;
                cancel_wire();
                doc["editor"]["activeGraphId"] = maps[i]["id"];
                edited();
            }
            ui::PopID();
        }
        auto& g = maps.at(graph);
        auto& blocks = g.at("nodes");
        auto& wires = g.at("edges");
        const float width = ui::GetContentRegionAvail().x;
        const float em = ui::GetFontSize();
        const float gap = ui::GetStyle().ItemSpacing.x;
        const bool narrow = width < em * 46;
        const float palette = narrow ? 0.f : std::clamp(width * .205f, 13.f * em, 18.f * em);
        const float inspector = std::clamp(width * .245f, 15.f * em, 23.f * em);
        const Json* add = nullptr;
        std::string receiving_pin;
        std::string wanted;
        const bool wiring = !source.empty();
        if (wiring) {
            const auto& origin = definition(lab.catalog, field(block(g, source), "type"));
            wanted = field(origin.at("outputs"), output.c_str());
        }
        const bool occupied = wanted == "exec" && std::any_of(wires.begin(), wires.end(), [&](const auto& edge) {
                                  return field(edge, "from") == source && field(edge, "out") == output;
                              });
        const bool full = blocks.size() >= 500 || (wiring && wires.size() >= 2000);
        ui::BeginChild("catalog", {palette, narrow ? em * 10 : 0}, true);
        if (reset_catalog_scroll) {
            ui::SetScrollY(0);
            reset_catalog_scroll = false;
        }
        studio_heading(wiring ? "Connect a new block" : "Block library");
        if (wiring) {
            ui::TextWrapped("From %s. These inputs fit the wire. Run Checks to catch blocks used at the wrong time.",
                            socket_label(output));
            if (ui::Button("Cancel wire"))
                cancel_wire();
        }
        if (occupied)
            ui::TextWrapped("This step already has a wire. Disconnect it before adding a new step.");
        else if (full)
            ui::TextWrapped("This graph is full. Remove an unused block or wire first.");
        ui::Checkbox("Advanced labels", &advanced);
        const bool development = doc.at("target").value("development", false);
        if (!development && advanced)
            ui::TextWrapped("Dev blocks need Details > Build target > Development tools before building.");
        ui::SetNextItemWidth(-1);
        ui::InputTextWithHint("##filter", "Find by name or category", filter, sizeof(filter));
        type_text("Filter block library", filter, sizeof(filter));
        std::string category;
        bool found = false;
        bool hidden_dev = false;
        if (!occupied && !full && (!wiring || !source.empty())) {
            for (auto& spec : lab.catalog) {
                auto type = field(spec, "id");
                auto section = field(spec, "category");
                auto label = field(spec, "name");
                auto text = label + " " + section + " " + type;
                const auto* hint = guide(spec);
                text += " " + plain_group(section);
                if (hint)
                    text += " " + std::string(hint->label);
                if (!advanced) {
                    section = plain_group(section);
                    if (hint)
                        label = hint->label;
                }
                if (hint)
                    text += " " + std::string(hint->help);
                if (*filter && std::search(text.begin(), text.end(), filter, filter + std::strlen(filter),
                                           [](unsigned char a, unsigned char b) {
                                               return std::tolower(a) == std::tolower(b);
                                           }) == text.end())
                    continue;
                const auto& inputs = spec.at("inputs");
                if (wiring &&
                    std::none_of(inputs.begin(), inputs.end(), [&](const auto& input) { return input == wanted; }))
                    continue;
                const bool needs_dev = !development && spec.value("development", false);
                if (needs_dev && !advanced) {
                    hidden_dev = true;
                    continue;
                }
                if (needs_dev)
                    label = "Dev: " + label;
                found = true;
                if (section != category) {
                    category = section;
                    ui::Spacing();
                    ui::TextWrapped("%s", category.c_str());
                }
                ui::PushID(type.c_str());
                const auto offer = [&](const std::string& pin) {
                    ui::PushID(pin.c_str());
                    auto action = "+ " + label;
                    if (wiring && inputs.size() > 1)
                        action = std::string(advanced ? pin.c_str() : socket_label(pin)) + " / " + label;
                    if (ui::Button(action.c_str(), {-1, ui::GetFrameHeight() * 1.12f})) {
                        add = &spec;
                        receiving_pin = pin;
                    }
                    if (ui::IsItemHovered() || ui::IsItemFocused())
                        ui::SetTooltip("%s: %s", action.c_str(),
                                       !advanced && hint ? hint->help : field(spec, "help").c_str());
                    ui::PopID();
                };
                if (wiring) {
                    for (const auto& [pin, kind] : inputs.items())
                        if (kind == wanted)
                            offer(pin);
                } else
                    offer("");
                ui::PopID();
            }
        }
        if (hidden_dev)
            ui::TextWrapped("Development blocks hidden. Turn on Advanced labels to see them.");
        if (!found && !hidden_dev && !occupied && !full)
            ui::TextWrapped("%s", *filter ? "No matches. Clear the search or try a shorter word."
                                          : "No new blocks accept this output.");
        if (*filter && ui::Button("Clear search"))
            filter[0] = 0;
        ui::EndChild();
        if (add) {
            if (wiring) {
                // Keep the draft and undo history intact if the graph rejects this connection.
                auto next = g;
                const auto id = insert_block(next, *add);
                connect(next, lab.catalog, source, output, id, receiving_pin);
                blocks = std::move(next.at("nodes"));
                wires = std::move(next.at("edges"));
                cancel_wire();
            } else
                insert_block(g, *add);
            node = blocks.size() - 1;
            focus_problem = true;
            edited();
        }
        if (!narrow)
            ui::SameLine();
        const float remaining = ui::GetContentRegionAvail().x;
        const float pane = narrow ? remaining : remaining - inspector - gap;
        const float board_height = narrow ? std::max(em * 14, ui::GetContentRegionAvail().y * .54f) : 0.f;
        ui::BeginChild("##board", {pane, board_height}, true, ImGuiWindowFlags_NavFlattened);
        ui::TextColored(sea, "%d blocks   /   %d wires", int(blocks.size()), int(wires.size()));
        ui::BeginDisabled(blocks.empty() || wiring);
        if (ui::Button("Arrange"))
            arrange_graph(blocks, wires);
        ui::EndDisabled();
        ui::SameLine();
        if (ui::Button("Fit"))
            fit_graph = true;
        ui::SameLine();
        if (ui::Button("-##zoom"))
            zoom = std::max(.36f, zoom / 1.2f);
        ui::SameLine();
        ui::Text("%.0f%%", 100.f * zoom);
        ui::SameLine();
        if (ui::Button("+##zoom"))
            zoom = std::min(2.2f, zoom * 1.2f);
        if (ui::GetContentRegionAvail().x > em * 23.f)
            ui::SameLine();
        if (ui::Button("Previous") && node > 0) {
            --node;
            focus_problem = true;
        }
        ui::SameLine();
        if (ui::Button("Next") && node + 1 < blocks.size()) {
            ++node;
            focus_problem = true;
        }
        if (source.empty())
            ui::TextWrapped("Select a block to edit. Drag to move. Right-drag to pan. Scroll to zoom.");
        else
            ui::TextColored(gold, "%s",
                            wire_hint.empty() ? "Choose the receiving input or cancel in the inspector."
                                              : wire_hint.c_str());
        ui::BeginChild("##plane", {}, false,
                       ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
                           ImGuiWindowFlags_NavFlattened);
        const auto destination = diagram(blocks, wires);
        ui::EndChild();
        ui::EndChild();
        if (destination)
            finish_wire(g, destination->block, destination->pin);
        if (!narrow)
            ui::SameLine(0, gap);
        ui::BeginChild("##inspector", {}, true, ImGuiWindowFlags_NavFlattened);
        struct InspectorScope {
            ~InspectorScope() {
                ui::EndChild();
            }
        } inspector_scope;
        studio_heading("Block inspector");
        ui::Separator();
        if (node < blocks.size()) {
            auto& current = blocks[node];
            ui::PushID(int(node));
            struct ItemScope {
                ~ItemScope() {
                    ui::PopID();
                }
            } item;
            const auto id = field(current, "id");
            const auto& spec = definition(lab.catalog, field(current, "type"));
            const auto* hint = guide(spec);
            ui::PushTextWrapPos(0.f);
            ui::TextColored(sea, "%s", !advanced && hint ? hint->label : field(spec, "name").c_str());
            ui::PopTextWrapPos();
            ui::TextWrapped("%s", !advanced && hint ? hint->help : field(spec, "help").c_str());
            if (!advanced && field(current, "type") == "setting" && ui::Button("Open settings"))
                page = 3;
            ui::Separator();
            inputs(current, spec, wires);
            if (spec.at("kind") != "event" && ui::Button("Duplicate block")) {
                copy_block(g, current, spec);
                return;
            }
            for (auto& [port, type] : spec.at("outputs").items()) {
                const auto suffix = advanced ? "  /  " + type.get<std::string>() : "";
                if (ui::Button((std::string("Connect from ") + socket_label(port) + suffix).c_str())) {
                    start_wire(id, port);
                }
            }
            if (!source.empty()) {
                for (const auto& block : blocks) {
                    if (field(block, "id") != source)
                        continue;
                    const auto& start = definition(lab.catalog, field(block, "type"));
                    const auto* guide_text = guide(start);
                    const auto title_text =
                        !advanced && guide_text ? std::string(guide_text->label) : field(start, "name");
                    ui::TextWrapped("From %s / %s", title_text.c_str(), socket_label(output));
                    break;
                }
                ui::TextWrapped("%s", wire_hint.empty() ? "Select a block, then pick the matching input."
                                                        : wire_hint.c_str());
                if (advanced)
                    ui::TextColored(gold, "From %s.%s", source.c_str(), output.c_str());
                if (ui::Button("Cancel connection"))
                    cancel_wire();
                else if (source != id)
                    for (auto& [port, type] : spec.at("inputs").items()) {
                        const auto suffix = advanced ? "  /  " + type.get<std::string>() : "";
                        if (ui::Button((std::string("Connect to ") + socket_label(port) + suffix).c_str())) {
                            finish_wire(g, id, port);
                            break;
                        }
                    }
            }
            if (ui::Button("Remove block and connections")) {
                remove_block(g, id);
                cancel_wire();
                node = 0;
                edited();
            }
        }
        if (!wires.empty())
            ui::Separator();
        const auto describe = [&](const std::string& block_id, const std::string& socket) {
            if (advanced)
                return block_id + "." + socket;
            for (const auto& block : blocks) {
                if (field(block, "id") == block_id) {
                    const auto& spec = definition(lab.catalog, field(block, "type"));
                    const auto* hint = guide(spec);
                    return (hint ? std::string(hint->label) : field(spec, "name")) + " / " + socket_label(socket);
                }
            }
            return std::string("Missing block");
        };
        for (size_t i = 0; i < wires.size(); ++i) {
            auto& edge = wires[i];
            if (!advanced && node < blocks.size() && field(blocks[node], "id") != field(edge, "from") &&
                field(blocks[node], "id") != field(edge, "to"))
                continue;
            const auto text = describe(field(edge, "from"), field(edge, "out")) + "  ->  " +
                              describe(field(edge, "to"), field(edge, "in"));
            ui::PushID(int(i));
            bool cut = ui::Button("Disconnect");
            ui::SameLine();
            ui::TextWrapped("%s", text.c_str());
            ui::PopID();
            if (cut) {
                wires.erase(i);
                edited();
                break;
            }
        }
    }

    void checks() {
        ui::TextColored(sea, "Project files");
        ui::TextWrapped(
            "For another creator, export an editable copy. For players, build the mod in the next section.");
        ui::TextWrapped("%s", path_string(lab.doc.location.filename()).c_str());
        ui::Text("SDK %s    %d graphs    %d settings", field(lab.doc.data, "sdk").c_str(),
                 int(lab.doc.data.at("graphs").size()), int(lab.doc.data.at("settings").size()));
        if (ui::Button("Export editable project")) {
            if (lab.doc.changed)
                save();
            auto stem = lab.doc.location.stem();
            auto base = exchange_root(lab.home, "exports") / new_identity();
            require(files::create_directory(base), "Could not reserve a new export.");
            auto path = base / stem / lab.doc.location.filename();
            copy_project(lab.doc, path);
            announce("Copy the whole project folder from " + path_string(path.parent_path()) +
                     " into the other editor's imports folder.");
        }
        if (ui::Button("Open previous save as a draft")) {
            require(!lab.doc.changed, "Save or discard your changes before recovering.");
            auto backup = lab.doc.location;
            backup += ".bak";
            auto value = decode(read_plain(backup, max_document));
            require(value.at("projectId") == lab.doc.data.at("projectId"), "This backup belongs to a different draft.");
            lab.doc.data = std::move(value);
            switch_project();
            edited();
            announce("Loaded the backup into memory. Review it before saving.");
        }
        if (ui::Button("Duplicate project")) {
            duplicate_draft(false);
            return;
        }
        if (ui::Button("Check project files")) {
            check_shape(lab.doc.data);
            announce("Draft structure valid. SDK validation is required before packaging.");
        }
    }

    Job job;
    files::path package;
    Json listing;
    Json issues = Json::array();
    bool trust{}, testing{};

    void start(const std::string& action, const Json& visual = nullptr) {
        if (lab.doc.changed)
            save();
        job.begin(lab, action, visual);
        test_details.clear();
        package.clear();
        digest.clear();

        issues = Json::array();
        announce("Working locally...");
    }

    void collect() {
        auto finished = job.pending.get();
        const auto& result = finished.report;
        auto status = field(result, "status");
        if (status == "failed") {
            announce(field(result, "error"), gold);
            return;
        }
        if (status == "visual") {
            announce("Inspected visual pack (" + std::to_string(result.at("bytes").get<size_t>()) +
                     " bytes). Offline Modern only. Saved to " + path_string(finished.folder / "visual.dkrassets"));
            return;
        }
        issues = result.at("issues");
        if (status == "invalid") {
            announce("Fix the errors below, then choose Check for errors again.", gold);
            return;
        }
        if (status == "checked")
            announce("Checks finished. Read any warnings before building.", sea);
        else if (status == "exported") {
            const auto source_zip = finished.folder / "source.zip";
            announce("Source exported to " + path_string(source_zip));
        } else if (status == "inspected") {
            package = finished.folder / lab.doc.location.stem();
            package.replace_extension(".nrm");
            listing = result.at("listing");
            digest = field(result, "sha256");
            announce("Build inspected. Check the listing and package before testing.");
        } else
            announce("Unexpected creator response.", gold);
    }

    void jobs() {
        ui::Separator();
        ui::TextColored(sea, "Check and build");
        auto python = interpreter(lab.assets);
        if (python.empty()) {
            ui::TextWrapped(
                "Install the signed creator tools to check SDK contracts, export source and build packages.");
        } else {
            ui::TextWrapped("Each step saves your mod first. Fix any errors before building.");
            ui::TextColored(sea, "1   /   Find problems");
            if (ui::Button("Check for errors"))
                start("check");

            ui::TextColored(sea, "2   /   Make the mod");
            if (files::is_regular_file(lab.assets / "tools" / "toolchain.json")) {
                const bool custom = lab.doc.data.contains("mainSource");
                if (custom)
                    ui::Checkbox("I reviewed main.c and trust it for compilation", &reviewed_source);
                ui::BeginDisabled(custom && !reviewed_source);
                const bool build = ui::Button("Build mod and review (.nrm)");
                ui::EndDisabled();
                if (build && (!custom || reviewed_source)) {
                    reviewed_source = false;
                    start("build");
                }
            } else
                ui::TextDisabled("Install the matching compiler tools to build this mod.");
        }
        if (!python.empty()) {
            ui::TextColored(sea, "3   /   Share editable files");
            ui::TextWrapped("Choose this if you want to keep working in another editor.");
            if (ui::Button("Export editable files (.zip)"))
                start("source");
        }
        if (!test_details.empty() && ui::CollapsingHeader("Offline test details"))
            ui::TextWrapped("%s", test_details.c_str());
        if (!issues.empty())
            ui::Checkbox("Advanced details", &advanced);
        for (const auto& item : issues) {
            const auto pin = field(item, "pin");
            const bool error = field(item, "severity") == "error";
            const char* severity = error ? "Needs a fix" : "Check this";
            const auto help = field(item, "remedy");
            ui::Separator();
            ui::TextColored(error ? gold : sea, "%s", severity);
            if (!advanced && !help.empty())
                ui::TextWrapped("%s", help.c_str());
            if (advanced || help.empty())
                ui::TextWrapped("%s", field(item, "message").c_str());
            if (advanced && !help.empty() && help != field(item, "message"))
                ui::TextWrapped("%s", help.c_str());
            if (advanced) {
                auto where = field(item, "graph");
                for (auto k : {"node", "pin"}) {
                    auto part = field(item, k);
                    if (!part.empty())
                        where += " / " + part;
                }
                ui::TextWrapped("%s", where.c_str());
            }
            if (!field(item, "node").empty()) {
                auto& maps = lab.doc.data.at("graphs");
                ui::PushID(&item);
                for (size_t i = 0; i < maps.size(); ++i) {
                    if (!field(item, "graph").empty() && field(maps[i], "id") != field(item, "graph"))
                        continue;
                    auto& blocks = maps[i].at("nodes");
                    auto it = std::find_if(blocks.begin(), blocks.end(),
                                           [&](const Json& block) { return block.at("id") == item.at("node"); });
                    if (it == blocks.end())
                        continue;
                    const auto type = field(*it, "type");
                    std::string name = type;
                    for (const auto& spec : lab.catalog) {
                        if (field(spec, "id") == type) {
                            const auto* hint = guide(spec);
                            name = !advanced && hint ? hint->label : field(spec, "name");
                            break;
                        }
                    }
                    ui::TextWrapped("%s", name.c_str());
                    if (!pin.empty())
                        ui::TextWrapped("Check the connection or value for %s.", pin.c_str());
                    if (!ui::Button("Go to block"))
                        break;
                    graph = i;
                    node = it - blocks.begin();
                    focus_problem = true;
                    cancel_wire();
                    page = 2;
                    break;
                }
                ui::PopID();
            }
        }
        if (digest.empty() || lab.doc.changed || listing.empty())
            return;
        ui::Separator();
        ui::TextColored(sea, "Draft listing preview");
        ui::TextWrapped("%s   /   %s", field(listing, "name").c_str(), field(listing, "version").c_str());
        if (lab.doc.data.value("mode", "graph") != "source")
            ui::TextWrapped("%s", field(lab.doc.data.at("metadata"), "description").c_str());
        for (const auto& author : listing.at("authors"))
            if (author.is_string())
                ui::TextWrapped("By %s", author.get_ref<const std::string&>().c_str());
        ui::TextWrapped("Mod ID: %s   /   SDK %s", field(listing, "id").c_str(), field(lab.doc.data, "sdk").c_str());
        ui::TextWrapped("Minimum version: %s   /   %s", field(listing, "minimumVersion").c_str(),
                        field(listing, "online").c_str());
        for (const auto& rev : listing.at("revisions"))
            if (rev.is_string())
                ui::TextWrapped("Revision   %s", rev.get_ref<const std::string&>().c_str());
        ui::TextWrapped("Local SDK inspection   /   %llu bytes   /   Private draft",
                        static_cast<unsigned long long>(listing.at("bytes").get<std::uint64_t>()));
        if (ui::Button("Prepare draft listing")) {
            require(mods::sha256(read_plain(package, mods::MaxArchive)) == digest, "Package changed. Build again.");
            const auto snapshot = listing.dump(2) + "\n";
            const Raw bytes(snapshot.begin(), snapshot.end()), empty;
            const auto file = package.parent_path() / "listing.json";
            std::string problem;
            auto validate = [](const files::path& candidate, Raw& value) {
                try {
                    value = read_plain(candidate, 1024 * 1024);
                    return Json::parse(value.begin(), value.end()).is_object();
                } catch (const std::exception&) {
                    return false;
                }
            };
            if (!storage::write_atomic(file, bytes, validate, problem, &empty))
                throw std::runtime_error(problem);
            announce("Local listing saved beside the package. No upload was made.");
        }
        ui::TextWrapped("%s", path_string(package).c_str());
        if (advanced)
            ui::TextWrapped("SHA-256  %s", digest.c_str());
        ui::TextColored(sea, "Test this build");
        if (!test_available())
            ui::TextWrapped("Offline testing is unavailable in this session. You can still review the package.");
        if (test_available() && !testing && ui::Button("Test offline"))
            trust = true;
    }

    void confirm() {
        ui::TextColored(gold, "Run this package offline?");
        ui::TextWrapped(
            "This package contains executable code. Test only code you trust. It will run in a temporary offline profile.");
        ui::TextWrapped("%s", path_string(package.filename()).c_str());
        ui::TextWrapped("SHA-256  %s", digest.c_str());
        if (ui::Button("Cancel") || ui::IsKeyPressed(ImGuiKey_Escape, false) ||
            ui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false)) {
            trust = false;
            return;
        }
        ui::SetItemDefaultFocus();
        if (test_available() && !testing && !lab.doc.changed && digest.size() == 64 &&
            ui::Button("Trust this exact build and test offline")) {
            require(read_plain(lab.doc.location, max_document) == lab.doc.saved,
                    "The draft changed. Reopen and build it again.");
            require(mods::sha256(read_plain(package, mods::MaxArchive)) == digest, "Package changed. Build again.");
            request = TestRequest{package, digest, digest};
            trust = false;
            testing = true;
            announce("Preparing an offline test.");
        }
    }
    void restore(bool forwards) {
        history.step(lab.doc, forwards);
        edited();
        select_graph();
        cancel_wire();
        keyboard = std::make_shared<Keyboard>();
    }
    Json options() const {
        Json result = Json::array();
        auto& doc = lab.doc.data;
        if (doc.value("mode", "graph") != "graph" || !doc.contains("settings") || !doc.at("settings").is_array())
            return result;
        const auto& entries = doc.at("settings");
        for (size_t i = 0; i < entries.size(); ++i) {
            const auto& entry = entries.at(i);
            if (entry.is_object() && numeric_option(entry)) {
                result.push_back({{"index", i},
                                  {"id", field(entry, "id").size() <= 40 ? field(entry, "id") : ""},
                                  {"value", entry.at("default")},
                                  {"min", entry.at("min")},
                                  {"max", entry.at("max")}});
                if (result.size() == 12)
                    break;
            }
        }
        return result;
    }
#include "agent_ui.inl"
    void paired() {
        using lab_agent::check;
        agent.bar(
            "cmc", field(lab.doc.data, "projectId"), [&](const Json& args) { return graph_snapshot(args); },
            [&](const std::string& action, const Json& args) -> std::string {
                if (action == "undo" || action == "redo") {
                    bool redo = action == "redo";
                    check(!(redo ? history.forward : history.back).empty(), "History unavailable");
                    restore(redo);
                    return page == 2 ? "Graph" : "Player options";
                }
                if (action != "cmc.setting") {
                    try {
                        return graph_edit(action, args);
                    } catch (const std::runtime_error& error) {
                        throw std::invalid_argument(error.what());
                    }
                }
                check(action == "cmc.setting" && args.size() == 2, "Expected setting index and value");
                int i = lab_agent::integer(args, "index", 0, 100000);
                auto values = options();
                check(std::any_of(values.begin(), values.end(), [&](auto& v) { return v.at("index") == i; }),
                      "Unavailable option");
                auto& entry = lab.doc.data.at("settings").at(i);
                int value = lab_agent::integer(args, "value", entry.at("min"), entry.at("max"));
                check(value != entry.at("default"), "Already set");
                history.last = 0;
                set_default(entry, value);
                page = 3;
                selectedOption = i;
                return "Option " + std::to_string(i + 1) + " = " + std::to_string(value);
            });
        if (auto kind = agent.take_review(); !kind.empty()) {
            page = 4;
            announce("Agent disconnected. Review the draft before you " + kind + ".");
            return;
        }
        ui::Separator();
        if (page == 2) {
            auto& g = lab.doc.data.at("graphs").at(graph);
            auto& nodes = g.at("nodes");
            auto& edges = g.at("edges");
            ui::TextColored(sea, "CMC LAB   /   %s   /   %zu blocks   /   %zu wires", field(g, "name").c_str(),
                            nodes.size(), edges.size());
            if (node < nodes.size())
                ui::TextColored(gold, "Selected: %s", field(nodes[node], "id").c_str());
            ui::BeginChild("Live graph", {}, false, ImGuiWindowFlags_NoInputs);
            diagram(nodes, edges);
            ui::EndChild();
            return;
        }
        ui::TextColored(sea, "CMC LAB   /   %s   /   Player options",
                        field(lab.doc.data.at("metadata"), "name").c_str());
        ui::TextWrapped("Review changes before saving. Take Over returns control to you.");
        ui::BeginChild("Live options");
        advanced = false;
        browsing_variables = false;
        for (const auto& v : options()) {
            int i = v.at("index");
            ui::PushID(i);
            if (i == selectedOption) {
                ui::TextColored(gold, "Selected option %d", i + 1);
                ui::SetScrollHereY(.4f);
            }
            ui::BeginDisabled();
            quick_value(lab.doc.data.at("settings").at(i));
            ui::EndDisabled();
            ui::Separator();
            ui::PopID();
        }
        ui::EndChild();
    }
    void draw() {
        if (agent.active()) {
            if (lab.doc.data.value("mode", "graph") == "source") {
                if (page == 5 && preview_name == "main.c")
                    paired_source();
                else
                    agent.stop();
                return;
            }
            paired();
            return;
        }
        if (job.pending.valid()) {
            if (job.pending.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready) {
                ui::TextColored(sea, "CMC LAB   /   Local creator job");
                if (ui::Button("Cancel job"))
                    job.cancelled->store(true);
                return;
            }
            collect();
        }
        if (trust) {
            confirm();
            return;
        }
        if (testing) {
            ui::TextWrapped("%s", message.c_str());
            return;
        }
        if (!ask) {
            auto h = LauncherStyle::heading(lab.active(),
                                            lab.active() ? "SDK " + field(lab.doc.data, "sdk") + "   /   " +
                                                               field(lab.doc.data.at("metadata"), "name")
                                                         : "",
                                            lab.active() && lab.doc.changed);
            if (h.save)
                save();
            if (h.back) {
                if (importing)
                    importing = false;
                else
                    leave();
            }
        }
        if (ask) {
            auto answer = LauncherStyle::unsaved();
            using Selection = LauncherStyle::Choice;
            if (answer == Selection::Keep)
                ask = false;
            if (answer == Selection::Save) {
                save();
                ask = false;
                leave();
            }
            if (answer == Selection::Discard) {
                ask = false;
                lab.doc.changed = false;
                leave();
            }
            if (!message.empty())
                ui::TextWrapped("%s", message.c_str());
            return;
        }
        if (lab.active()) {
            static constexpr const char* sourcePages[] = {"Projects", "Details", "Blocks",
                                                          "Settings", "Checks",  "Code editor"};
            page = lab.doc.data.value("mode", "graph") == "source" ? LauncherStyle::tabs(sourcePages, page)
                                                                   : LauncherStyle::tabs(pages, page);
            if ((page == 2 || page == 3) && lab.doc.data.value("mode", "graph") == "graph") {
                agent.button(
                    "CMC Lab", field(lab.doc.data.at("metadata"), "name").c_str(), field(lab.doc.data, "projectId"),
                    "Read and edit graphs, wires, numeric variables and options. Saving, building and testing stay with you.",
                    field(lab.doc.data, "sdk"));
                if (agent.active()) {
                    cancel_wire();
                    fit_graph = true;
                    focus_problem = false;
                    page = options().empty() ? 2 : page;
                    selectedOption = -1;
                    return;
                }
                if (!history.back.empty() || !history.forward.empty())
                    ui::SameLine();
            }
            bool backwards = !history.back.empty() && ui::Button("Undo");
            if (!history.back.empty() && !history.forward.empty())
                ui::SameLine();
            bool forwards = !history.forward.empty() && ui::Button("Redo");
            if (backwards || forwards) {
                restore(forwards);
                announce(forwards ? "Redid project edit." : "Undid project edit.");
            }
        }
        ui::Separator();
        if (body_page != page) {
            ui::SetNextWindowScroll({-1.f, 0.f});
            body_page = page;
        }
        ui::BeginChild("##LabBody");
        if (!message.empty()) {
            ui::PushStyleColor(ImGuiCol_Text, tone);
            ui::TextWrapped("%s", message.c_str());
            ui::PopStyleColor();
        }
        try {
            if (!lab.active())
                projects();
            else if (page == 1)
                details();
            else if (page == 2)
                blocks();
            else if (page == 3)
                settings();
            else if (page == 5)
                project_files();
            else {
                checks();
                jobs();
            }
        } catch (const std::exception& e) {
            announce(e.what(), gold);
        }
        ui::EndChild();
    }
};
std::optional<Panel> panel;
} // namespace

bool draw_editor(SDL_Renderer*, const files::path& home) {
    LauncherStyle style;
    try {
        if (!panel || panel->lab.home != home)
            panel.emplace(home);
        try {
            panel->draw();
        } catch (const std::exception& e) {
            panel->agent.stop();
            panel->trust = false;
            panel->announce(e.what(), gold);
            ui::TextWrapped("%s", e.what());
        }
        if (panel->close) {
            panel.reset();
            return true;
        }
    } catch (const std::exception& e) {
        ui::TextWrapped("%s", e.what());
        if (ui::Button("Back to launcher")) {
            panel.reset();
            return true;
        }
    }
    return false;
}
std::optional<TestRequest> take_test_request() {
    if (!panel)
        return {};
    return std::exchange(panel->request, std::nullopt);
}
void report_test(const TestReport& incoming) {
    if (panel) {
        panel->testing = incoming.state == TestState::Preparing || incoming.state == TestState::Running;

        panel->body_page.reset();
        const auto& text = incoming.diagnostic;
        const auto first = text.find_first_of("\r\n");
        panel->test_details.clear();
        if (first != std::string::npos) {
            const auto body = text.find_first_not_of("\r\n", first);
            if (body != std::string::npos)
                panel->test_details = text.substr(body);
        }
        panel->announce(text.substr(0, first), incoming.state == TestState::Failed ? gold : sea);
    }
}
} // namespace dkr::cmc_lab
