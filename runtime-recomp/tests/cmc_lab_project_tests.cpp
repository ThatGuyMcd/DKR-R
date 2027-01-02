#include "cmc_lab/transfer.hpp"

#include <chrono>
#include <iostream>

using namespace dkr::cmc_lab;

namespace {
void expect_error(auto operation) {
    try {
        operation();
    } catch (const std::exception&) {
        return;
    }
    throw std::runtime_error("Expected a rejected operation.");
}
struct Scratch {
    files::path root = files::canonical(files::temp_directory_path()) /
                       ("cmc-lab-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Scratch() {
        require(files::create_directory(root), "Could not reserve an isolated workspace.");
    }
    ~Scratch() {
        std::error_code ec;
        files::remove_all(root, ec);
    }
};
} // namespace

int main(int argc, char** argv) {
    try {
        require(argc == 2, "Pass the absolute path of the first-party cmc-lab directory.");
        const files::path kit = argv[1];
        Scratch scope;
        int copies = 0;
        for (const auto& folder : {"templates", "examples"}) {
            for (const auto& source : files::directory_iterator(kit / folder)) {
                if (source.path().extension() != ".cmclab")
                    continue;
                auto original = Document::open(source.path());
                const auto input = original.saved;
                const auto job = scope.root / std::to_string(++copies);
                files::create_directory(job);
                auto project = job / "copy.cmclab";
                original.save(project);
                auto stale = Document::open(project);
                require(stale.data == original.data && stale.data.at("sdk") == "2.1",
                        "Legacy kit changed during import.");
                original.data["metadata"]["description"] = "Edited inside launcher";
                original.save(project);
                expect_error([&] { stale.save(project); });
                auto backup = read_plain(job / "copy.cmclab.bak", max_document);
                require(decode(backup) == stale.data && Document::open(project).data == original.data,
                        "Recovery lost edits.");
                require(read_plain(source.path(), max_document) == input, "Source was modified.");
                auto sdk22 = original.data;
                sdk22["sdk"] = "2.2";
                sdk22["editor"]["futureField"] = "Keep me";
                const auto sdk22Data = sdk22.dump();
                require(decode(Raw(sdk22Data.begin(), sdk22Data.end())) == sdk22, "2.2 data loss.");
                sdk22["sdk"] = "unknown";
                expect_error([&] { check_shape(sdk22); });
            }
        }
        require(copies >= 7, "Missing expected templates or example.");
        Workspace lab(scope.root, kit);
        lab.create("Demo", "demo");
        auto saved = lab.doc.data;
        lab.refresh();
        require(lab.library.size() == 1 && lab.starters.size() == 15, "Unexpected library contents.");
        lab.open(lab.library.front());
        require(lab.doc.data == saved, "A fresh project did not round-trip.");
        expect_error([&] { lab.create("Collision", "demo"); });
        auto draft_id = lab.doc.data.at("projectId");
        auto original_file = lab.doc.location;
        lab.create("Derived", "second", original_file);
        require(lab.doc.data.at("projectId") != draft_id &&
                    Document::open(original_file).data.at("projectId") == draft_id,
                "Cloning changed the original project identity.");
        auto sdk = std::find_if(lab.starters.begin(), lab.starters.end(),
                                [](const auto& starter) { return starter.first.filename() == "core-boot"; });
        require(sdk != lab.starters.end(), "Example unavailable.");
        lab.create("Boot", "sdk_test", sdk->first);
        require(lab.doc.data.at("mode") == "source" &&
                    Document::open(lab.doc.location).data.at("example") == "core-boot",
                "Example link was lost.");
        unsigned graphs = 0;
        for (const auto& [file, label] : lab.starters) {
            if (file.extension() != ".cmclab")
                continue;
            const auto source = Document::open(file);
            lab.create("Starter", "starter_" + std::to_string(++graphs), file);
            require(lab.doc.data.at("sdk") == "2.2" && label.find("2.2") != std::string::npos &&
                        lab.doc.data.at("graphs") == source.data.at("graphs") &&
                        Document::open(file).saved == source.saved,
                    "An installed graph failed to create an independent SDK 2.2 draft.");
        }
        require(graphs == 6, "Missing graph fixtures.");
        auto legacy = Document::open(kit / "templates" / "starting-bananas.cmclab");
        const auto original = workspace_file(scope.root, "legacy");
        legacy.save(original);
        const auto folder = original.parent_path() / "assets";
        files::create_directory(folder);
        const Raw icon{'a', 'b', 'c'};
        std::ofstream(folder / "icon.txt", std::ios::binary) << "abc";
        legacy.data["resources"] =
            Json::array({Json{{"id", "icon"}, {"path", "assets/icon.txt"}, {"sha256", dkr::mods::sha256(icon)}}});
        legacy.save(original);
        lab.refresh();
        fork_project(lab, "Preserved", "preserved", original, false);
        require(lab.doc.data.at("sdk") == "2.1", "An ordinary copy changed the SDK.");
        fork_project(lab, "Upgrade", "upgrade", original, true);
        require(lab.doc.data.at("sdk") == "2.2" && lab.doc.data.at("projectId") != legacy.data.at("projectId") &&
                    lab.doc.data.at("graphs") == legacy.data.at("graphs") &&
                    read_plain(lab.doc.location.parent_path() / "assets" / "icon.txt", 3) == icon &&
                    Document::open(original).saved == legacy.saved,
                "An upgrade changed the source or lost a resource.");
        expect_error([&] { fork_project(lab, "Collision", "upgrade", original, true); });
        std::ofstream(folder / "icon.txt", std::ios::binary) << "xyz";
        expect_error([&] { fork_project(lab, "Changed", "changed", original, true); });
        require(!files::exists(workspace_file(scope.root, "changed")), "Failed migration published a draft.");
        Workspace offline(scope.root, {});
        offline.open(lab.library.front());
        require(offline.doc.data == saved, "Offline draft not available.");
        auto doc = Document::open(kit / "templates" / "blank.cmclab");
        auto value = doc.data.dump();
        auto definitions = read_plain(kit / "registry" / "nodes.json", max_document);
        auto catalogue = Json::parse(definitions.begin(), definitions.end());
        auto& diagram = doc.data["graphs"][0];
        auto entry = diagram["nodes"][0]["id"].get<std::string>();
        auto branch = insert_block(diagram, definition(catalogue, "branch"));
        auto condition = insert_block(diagram, definition(catalogue, "race_scene"));
        connect(diagram, catalogue, entry, "next", branch, "in");
        connect(diagram, catalogue, condition, "value", branch, "condition");
        expect_error([&] { connect(diagram, catalogue, entry, "next", branch, "condition"); });
        expect_error([&] { connect(diagram, catalogue, entry, "next", branch, "in"); });
        require(diagram["edges"].size() == 2, "Failed link changed graph.");
        remove_block(diagram, branch);
        require(diagram["nodes"].size() == 2 && diagram["edges"].empty(), "Orphaned wire.");
        value.insert(1, R"("format":"cmclab",)");
        expect_error([&] { decode(Raw(value.begin(), value.end())); });
        doc.data["graphs"][0]["nodes"].push_back(doc.data["graphs"][0]["nodes"][0]);
        expect_error([&] { doc.save(scope.root / "invalid.cmclab"); });
        require(!files::exists(scope.root / "invalid.cmclab"), "Invalid draft escaped to disk.");
        std::cout << copies
                  << " CMC projects retained their SDK and data, recovered backups and rejected stale writes.\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
