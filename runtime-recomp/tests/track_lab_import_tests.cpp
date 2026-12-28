#include "track_lab/import.hpp"
#include "track_lab/export.hpp"
#include "track_lab/workshop.hpp"

#include <chrono>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <system_error>
using namespace dkr::track_lab;
namespace fs = std::filesystem;
namespace {
unsigned count;
void check(bool condition, const std::string& message) {
    ++count;
    if (!condition)
        throw std::runtime_error(message);
}
struct Scratch {
    fs::path root;
    Scratch() {
        const auto salt = std::chrono::steady_clock::now().time_since_epoch().count();
        root = fs::temp_directory_path() / ("dkrr-import-test-" + std::to_string(salt));
        check(fs::create_directory(root), "cannot create scratch folder");
    }
    ~Scratch() {
        std::error_code ec;
        fs::remove_all(root, ec);
    }
};
void write(const fs::path& path, const std::string& bytes) {
    std::ofstream out(path, std::ios::binary);
    check(bool(out.write(bytes.data(), std::streamsize(bytes.size()))), "test fixture write");
}
void roundtrip(const fs::path& root, int preset) {
    auto example = starter(preset, "import-" + std::to_string(preset));
    if (preset == 0 || preset == 7) {
        example.vehicles = preset == 0 ? 7 : 3;
        example.defaultVehicle = 1;
    }
    example.author = "Example author";
    example.laps = 2;
    std::string message;
    if (!export_track(example, root, message))
        throw std::runtime_error(message);
    const auto source = root / (example.id + ".dkrmap");
    Project p;
    if (!import_map(source, p, message))
        throw std::runtime_error(message);
    check(p.customMesh && p.mode == example.mode && p.id == example.id && p.name == example.name, "imported identity");
    check(p.vehicles == example.vehicles && p.defaultVehicle == example.defaultVehicle, "preserve vehicle selection");
    check(!message.empty() && p.author == example.author && p.laps == 2, "conversion notes and metadata");
    check(p.mesh.faces.size() == example.mesh.faces.size() && !p.mesh.vertices.empty(), "complete mesh");
    check(p.tiles.size() == example.tiles.size() && !p.tiles.empty(), "complete tiles");
    check(p.sourceHeader.size() == 200 && !tile_identity(p.tiles[0].sourceTexture).empty(),
          "preserve sky, colour and texture data");
    check(p.samples.size() >= 4 && p.route.size() == p.samples.size(), "editable route");
    check(reuse_maps(p), "reuse verified maps");
    const auto guides = source_guides(p);
    if (p.mode == "race") {
        check(guides.lanes.size() == p.samples.size(), "show all original checkpoint lanes");
        auto lanes = guides.lanes.front();
        check(length(sub(lanes.front(), lanes.back())) > 30, "separate original inner and outer lanes");
    }
    if (p.mode == "battle" || p.mode == "bananas")
        check(guides.links.size() == p.samples.size(), "show arena graph connections");
    p.id += "-copy";
    p.mesh.vertices.front().color = 0xff663399;
    p.tiles[0].pixels[1] = 0xffffffff;
    check(reuse_maps(p), "mesh edits keep AI, object locations and unexposed tuning");
    auto saved = root / (p.id + ".json");
    check(save_project(p, saved, message), "save editable fork");
    Project copy;
    check(open_project(saved, copy, message) && reuse_maps(copy), "reopen with original map data");
    check(copy.vehicles == example.vehicles && copy.defaultVehicle == example.defaultVehicle, "reopened vehicle rules");
    check(copy.sourceHeader == p.sourceHeader && copy.tiles[0].sourceTexture == p.tiles[0].sourceTexture,
          "reopened project keeps original texture and header");
    check(export_track(copy, root, message), "re-export from the editor");
    Project again;
    check(import_map(root / (p.id + ".dkrmap"), again, message) && again.sourceStructure == p.sourceStructure &&
              again.sourceCollectables == p.sourceCollectables,
          "preserved exact map bytes");
    check(again.vehicles == example.vehicles && again.defaultVehicle == example.defaultVehicle, "vehicle re-export");
    if (preset == 0) {
        auto raw = std::string(p.sourceHeader.begin(), p.sourceHeader.end());
        for (auto [offset, value] : {std::pair{0x4c, 3}, {0x4d, 4}, {0x4e, 0}, {0x4e, 1}, {0x4e, 15}}) {
            auto bad = raw;
            bad[offset] = char(value);
            write(source / "header.bin", bad);
            check(!import_map(source, copy, message) && copy.id == p.id, "reject invalid header without losing draft");
        }
        raw[0x4c] = 8;
        raw[0x4e] = 2;
        raw[0xb8] = 10;
        write(source / "header.bin", raw);
        check(!import_map(source, copy, message) && copy.id == p.id, "reject invalid boss setup");
        write(source / "header.bin", std::string(p.sourceHeader.begin(), p.sourceHeader.end()));
    }
    copy.objects[0].pos.x += 24;
    check(!reuse_maps(copy), "object edits require a fresh map");
    copy = p;
    copy.samples[1].laneOffset += 11;
    check(!reuse_maps(copy), "AI edits require a fresh map");
    check(source_guides(copy).lanes.empty() && source_guides(copy).links.empty(), "edited AI clears cached guides");
    p.sourceStructure[4] = 8;
    check(!reuse_maps(p), "reject invalid retained data");
    write(source / "model.bin", "short");
    check(!import_map(source, copy, message) && copy.id == p.id && !message.empty(),
          "invalid model preserves open project");
    write(
        source / "manifest.json",
        R"({"schemaVersion":1,"id":"relative","name":"Test","adds":[{"section":"LEVEL_HEADERS","file":"../header.bin"}]})");
    check(!import_map(source, copy, message) && copy.id == p.id, "assets must be inside package");
    write(source / "manifest.json", "{");
    check(!import_map(source, copy, message) && copy.id == p.id, "invalid manifest preserves open project");
}
} // namespace
int main(int argc, char** argv) {
    Project p;
    p.id = "sentinel";
    std::string message;
    if (argc == 2) {
        if (!import_map(argv[1], p, message)) {
            std::fprintf(stderr, "%s\n", message.c_str());
            return 2;
        }
        std::printf(
            "%s (%s), %zu vertices, %zu triangles, %zu tiles, %zu samples, %zu objects; preserved maps %d. %s\n",
            p.id.c_str(), p.mode.c_str(), p.mesh.vertices.size(), p.mesh.faces.size(), p.tiles.size(), p.samples.size(),
            p.objects.size(), int(reuse_maps(p)), message.c_str());
        return 0;
    }
    Scratch dir;
    check(!import_map(dir.root / "missing.dkrmap", p, message) && p.id == "sentinel" && !message.empty(),
          "failed import preserves draft");
    check(!reuse_maps(p), "new draft needs regenerated maps");
    for (int i : {0, 3, 4, 6, 7})
        roundtrip(dir.root, i);
    std::printf("Track Lab import %u checks passed\n", count);
}
