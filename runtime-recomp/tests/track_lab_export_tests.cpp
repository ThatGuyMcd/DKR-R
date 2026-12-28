#include "track_lab/export.hpp"
#include "track_lab/import.hpp"
#include "track_lab/workshop.hpp"

#include <json/json.hpp>
#include <miniz/miniz.h>

#include <chrono>
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <utility>
#include <vector>

namespace {
using namespace dkr::track_lab;
using Bytes = std::vector<std::uint8_t>;
namespace fs = std::filesystem;

void check(bool condition, const std::string& reason) {
    if (!condition)
        throw std::runtime_error(reason);
}
Bytes read(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    check(file.good(), "Missing file " + path.string());
    return {std::istreambuf_iterator<char>(file), {}};
}
std::size_t be(const Bytes& data, std::size_t at, int count = 4) {
    std::size_t n = 0;
    for (int i = 0; i < count; ++i)
        n = n * 256 + data.at(at + i);
    return n;
}
Bytes inflate_blob(const Bytes& data) {
    check(data.size() > 5 && data.at(4) == 9, "container tag");
    const auto n = data[0] + 256 * data[1] + 65536 * data[2] + 16777216 * data[3];
    check(n > 0 && n <= 0x100000, "bounded blob");
    Bytes blob(n);
    check(tinfl_decompress_mem_to_mem(blob.data(), blob.size(), data.data() + 5, data.size() - 5, 0) == blob.size(),
          "DEFLATE");
    return blob;
}

Project ring() {
    Project p;
    p.name = "Track Lab Circuit";
    p.id = "track-lab-circuit";
    p.author = "Track Lab";
    p.tiles.resize(2);
    for (int i = 0; i < 1024; ++i) {
        p.tiles[0].pixels[i] = i % 32 < 2 || i % 32 > 29 ? 0xff2a88ff : 0xff624c3e;
        p.tiles[1].pixels[i] = i % 32 < 16 ? 0xff464de5 : 0xffffffff;
    }
    constexpr int sides = 48;
    for (int i = 0; i < sides; ++i) {
        const auto angle = i * 6.283185307179586 / sides;
        const auto x = static_cast<float>(std::cos(angle)), z = static_cast<float>(-std::sin(angle));
        p.samples.push_back({{3200 * x, 100, 3200 * z}, 800});
        for (auto [radius, y] : {std::pair{2800.f, 275.f}, {2800.f, 100.f}, {3600.f, 100.f}, {3600.f, 275.f}}) {
            p.mesh.vertices.push_back({{radius * x, y, radius * z}, radius == 2800 ? 0.f : 1.f, i * .5f});
        }
        for (int j = 0; j < 3; ++j) {
            int a = i * 4 + j, b = ((i + 1) % sides) * 4 + j;
            const int tex = j == 1 ? 0 : 1;
            p.mesh.faces.push_back({a, a + 1, b, tex});
            p.mesh.faces.push_back({b, a + 1, b + 1, tex});
        }
    }
    p.objects = {{"banana", {3200, 112, -100}}, {"balloon", {3200, 112, -250}, 0, 1}, {"zipper", {3200, 110, -450}}};
    return p;
}
void verify(const fs::path& folder, const Project& p) {
    const auto path = folder / (p.id + ".dkrmap");
    auto head = read(path / "header.bin");
    check(head.size() == 200 && head[0] == 6 && head[0x4b] == p.laps, "header and laps");
    check(head[0x4c] == (p.mode == "race" ? 0 : p.mode == "battle" ? 64 : 66), "mode");
    auto packed = read(path / "model.bin");
    check(packed[5] == 0 && be(packed, 10) == 0x50 && be(packed, 90) == 0x7001, "patchable texture table");
    auto model = inflate_blob(packed);
    check(be(model, 0x48) == model.size() && be(model, 0x20) == 0x7000, "model length and minimap");
    const auto segments = be(model, 0x1a, 2);
    check(segments > 1 && segments <= 127, "segment count");
    std::size_t total = 0;
    for (std::size_t s = 0; s < segments; ++s) {
        auto at = be(model, 4) + s * 0x44;
        auto faces = be(model, at + 0x1e, 2);
        total += faces;
        for (std::size_t j = 0; j < faces; ++j)
            for (std::size_t k = 0; k < 4; ++k) {
                const auto index = be(model, be(model, at + 0x14) + 8 * j + 2 * k, 2);
                check(k == 0 ? index == j : index < faces, "collision facets");
            }
    }
    check(total == p.mesh.faces.size(), "missing faces");
    auto map = inflate_blob(read(path / "objects_structure.bin"));
    std::array<int, 256> count{};
    std::size_t at = 16;
    while (at < 16 + be(map, 0)) {
        ++count[map.at(at)];
        check(map.at(at + 1) >= 8, "object length");
        at += map.at(at + 1);
    }
    check(at == 16 + be(map, 0), "object count");
    check(count[20] == (p.mode == "race" ? 8 : 4), "start grid");
    if (p.mode == "race")
        check(count[24] == 48, "checkpoint line");
    if (p.mode == "battle")
        check(count[27] == 48, "battle graph");
    if (p.mode == "eggs")
        check(count[95] == 1 && count[96] == 4 && count[228] == 8, "egg goals");
    auto file = read(folder / (p.id + ".zip"));
    mz_zip_archive zip{};
    check(mz_zip_reader_init_mem(&zip, file.data(), file.size(), 0), "ZIP structure");
    auto fileName = p.id + ".dkrmap/model.bin";
    Bytes payload(packed.size());
    const bool same = mz_zip_reader_extract_file_to_mem(&zip, fileName.c_str(), payload.data(), payload.size(), 0) &&
                      payload == packed;
    mz_zip_reader_end(&zip);
    check(same, "exported build differs from ZIP");
}

void texture_sides(const fs::path& root) {
    auto p = ring();
    std::string error;
    check(p.textureSides == TextureSides::Both, "road backs must be visible by default");
    // Tag two consecutive road sections in the low six bits. These tags
    // survive spatial partitioning, so expected draw bytes can be checked
    // independently of the segment and material sort order.
    for (std::size_t i = 0; i < p.mesh.faces.size(); ++i) {
        auto& face = p.mesh.faces[i];
        face.renderFlags = originalTriangle | (unsigned((i % 4) * 0x40 + i % 12) << 24);
    }
    p.mesh.faces.front().surface = 255;
    auto build = [&](const char* id, TextureSides sides) {
        p.id = id;
        p.textureSides = sides;
        check(export_track(p, root, error), error);
        return inflate_blob(read(root / (p.id + ".dkrmap") / "model.bin"));
    };
    auto both = build("draw-both", TextureSides::Both);
    auto front = build("draw-front", TextureSides::Front);
    auto original = build("draw-source", TextureSides::Original);
    check(both.size() == front.size() && front.size() == original.size(), "side switch changed model size");
    std::size_t total = 0, water = 0, visible = 0;
    for (std::size_t s = 0; s < be(original, 0x1a, 2); ++s) {
        auto seg = be(original, 4) + s * 0x44;
        for (std::size_t k = 0; k < be(original, seg + 0x1e, 2); ++k) {
            auto tri = be(original, seg + 4) + k * 16;
            auto flags = original.at(tri);
            check(both.at(tri) == (flags | 0x40) && front.at(tri) == (flags & ~0x40), "unexpected triangle draw byte");
            both[tri] = front[tri] = flags;
            ++total;
            water += bool(flags & 0x80);
            visible += bool(flags & 0x40);
        }
    }
    check(total == p.mesh.faces.size() && water == total / 2 && visible == total / 2, "mixed triangle flags lost");
    check(both == original && front == original, "visibility changed collision, UV, geometry or batch bytes");
    Project loaded;
    check(import_map(root / "draw-source.dkrmap", loaded, error), error);
    check(loaded.textureSides == TextureSides::Original, "import lost original side mode");
    check(save_project(loaded, root / "sides.tracklab", error), error);
    Project reopened;
    check(open_project(root / "sides.tracklab", reopened, error), error);
    check(reopened.textureSides == TextureSides::Original, "side mode did not persist");
    std::array<int, 4> counts{};
    for (auto& f : reopened.mesh.faces) {
        check(bool(f.renderFlags & originalTriangle), "missing authored triangle flags");
        ++counts.at(triangle_flags(f, reopened.textureSides) >> 6);
    }
    for (auto n : counts)
        check(n == int(total / 4), "import or save changed mixed culling and water");
    auto flags = reopened.mesh.faces.front().renderFlags;
    check(operate(reopened, 0, Operation::Divide, 10, {}), "divide failed");
    check(reopened.mesh.faces.back().renderFlags == flags, "division dropped triangle flags");

    // Tags 2/3 share a single road tile with 8/9. Only the first pair has
    // explicit settings on this tile. Tag 4 overrides a wall on another tile.
    check(p.tiles[0].textureSides == TextureSides::Inherit && p.tiles[1].textureSides == TextureSides::Inherit,
          "new tiles must inherit");
    p.textureSides = TextureSides::Front;
    p.tiles[0].textureSides = TextureSides::Both;
    for (std::size_t i = 0; i < p.mesh.faces.size(); ++i) {
        check(face_sides(p.mesh.faces[i]) == TextureSides::Inherit, "new faces must inherit");
        if (i % 12 == 2)
            set_face_sides(p.mesh.faces[i], TextureSides::Front);
        if (i % 12 == 3 || i % 12 == 4)
            set_face_sides(p.mesh.faces[i], TextureSides::Both);
    }
    check(save_project(p, root / "regions.tracklab", error), error);
    Project saved;
    check(open_project(root / "regions.tracklab", saved, error), error);
    check(saved.textureSides == TextureSides::Front && saved.tiles.at(0).textureSides == TextureSides::Both &&
              saved.tiles.at(1).textureSides == TextureSides::Inherit,
          "lost project or tile settings");
    check(saved.mesh.faces.size() == total, "face count changed on save");
    for (std::size_t i = 0; i < total; ++i) {
        const auto& f = saved.mesh.faces[i];
        check(f.renderFlags == p.mesh.faces[i].renderFlags, "lost per-face settings");
        check(triangle_flags(f, TextureSides::Original) == (i % 4) * 0x40 + i % 12,
              "side overrides changed the original triangle byte");
    }
    p = std::move(saved);
    auto check_regions = [&](const char* id, bool invert) {
        auto model = build(id, invert ? TextureSides::Both : TextureSides::Front);
        std::array<int, 256> expected{};
        for (std::size_t s = 0; s < be(original, 0x1a, 2); ++s) {
            const auto seg = be(original, 4) + s * 0x44;
            for (std::size_t k = 0; k < be(original, seg + 0x1e, 2); ++k) {
                const auto tri = be(original, seg + 4) + k * 16;
                const auto source = original.at(tri);
                const auto tag = source & 0x3f;
                const bool road = tag % 6 == 2 || tag % 6 == 3;
                const bool back = tag == 3 || tag == 4 || (tag != 2 && road != invert);
                const auto wanted = (source & ~0x40) | (back ? 0x40 : 0);
                check(model.at(tri) == wanted, "face, tile or project precedence wrong");
                ++expected.at(wanted);
                model.at(tri) = source;
            }
        }
        check(model == original, "section override changed bytes outside triangle draw flags");
        Project imported;
        check(import_map(root / (p.id + ".dkrmap"), imported, error), error);
        check(imported.textureSides == TextureSides::Original && imported.mesh.faces.size() == total,
              "mixed-side map import");
        for (const auto& face : imported.mesh.faces)
            check(--expected.at(triangle_flags(face, TextureSides::Original)) >= 0, "wrong reimported triangle byte");
    };
    check_regions("draw-regions", false);
    p.tiles[0].textureSides = TextureSides::Front;
    check_regions("draw-regions-inverted", true);
    for (auto& f : p.mesh.faces) {
        set_face_sides(f, TextureSides::Inherit);
        check(face_sides(f) == TextureSides::Inherit, "face reset failed");
    }
    p.tiles[0].textureSides = TextureSides::Inherit;
    check(build("draw-reset", TextureSides::Original) == original, "reset did not restore authored triangle bytes");
}
// These expectations are deliberately independent of the editor's lookup
// tables. Check the actual native headers and actors, then open each map.
void mode_exports(const fs::path& root) {
    std::string error;
    auto verify_setup = [&](const Project& p, int type, int slots) {
        check(export_track(p, root, error), error);
        const auto folder = root / (p.id + ".dkrmap");
        const auto h = read(folder / "header.bin");
        check(h.size() == 200 && h[0] == 6 && h[0x4c] == type && h[0x4d] == p.defaultVehicle && h[0x4e] == p.vehicles &&
                  h[0x4f] == 0 && h[0x50] == 0 && h[0x51] == 0,
              "wrong rules for " + p.id);
        if (type == 8)
            check(h[0xb8] == p.boss, "boss selection");
        std::array<int, 256> counts{};
        std::array<int, 4> banks{}, goals{};
        int starts = 0;
        for (auto file : {"objects_structure.bin", "objects_collectables.bin"}) {
            const auto map = inflate_blob(read(folder / file));
            for (std::size_t at = 16; at < 16 + be(map, 0); at += map.at(at + 1)) {
                const int id = map.at(at);
                check(map.at(at + 1) >= 8, "short actor");
                ++counts[id];
                if (id == 20) {
                    check(map.at(at + 8) < slots && map.at(at + 9) == 0 && map.at(at + 11) == 255,
                          "forced player vehicle or invalid entrance");
                    starts |= 1 << map.at(at + 8);
                } else if (id == 41)
                    ++banks.at(map.at(at + 8) - 1);
                else if (id == 27 && map.at(at + 8) >= 4)
                    ++goals.at(map.at(at + 8) - 4);
            }
        }
        check(counts[20] == slots && starts == (1 << slots) - 1, "unique starts");
        check((counts[24] > 0) == (type == 0 || type == 8), "race gates");
        check((counts[27] > 0) == (type == 64 || type == 65), "arena nodes");
        if (type == 65) {
            check(counts[40] > 0 && !counts[83] && counts[96] == 4 && counts[41] == 4, "banking objectives");
            for (int i = 0; i < 4; ++i)
                check(banks[i] == 1 && goals[i] == 1, "bank and AI owner must match");
        }
        if (type == 66)
            check(counts[95] && counts[96] == 4 && counts[228] == 8, "egg sources, nests and AI markers");
        if (type == 0)
            check(counts[204] == 1 && counts[208] == 1 && counts[111] == 1, "three zipper variants");
        Project q;
        check(import_map(folder, q, error), error);
        check(q.mode == p.mode && q.vehicles == p.vehicles && q.defaultVehicle == p.defaultVehicle &&
                  q.boss == p.boss && reuse_maps(q),
              "native settings round trip " + p.id);
        if (type == 0)
            for (int k = 0; k < 3; ++k)
                check(std::count_if(q.objects.begin(), q.objects.end(),
                                    [k](const auto& o) { return o.type == "zipper" && o.value == k; }) == 1,
                      "zipper variant round trip");
    };

    for (auto [preset, type] : {std::pair{0, 0}, {3, 64}, {4, 66}, {7, 65}}) {
        auto p = starter(preset, "rules");
        if (!type)
            for (int i = 0; i < 3; ++i)
                p.objects.push_back({"zipper", p.samples[2 + i].pos, 0, i});
        for (int mask = 1; mask <= 7; ++mask)
            for (int primary = 0; primary < 3; ++primary) {
                if (!(mask & (1 << primary)))
                    continue;
                p.id = p.mode + "-" + std::to_string(mask) + "-" + std::to_string(primary);
                p.vehicles = mask;
                p.defaultVehicle = primary;
                verify_setup(p, type, type ? 4 : 8);
            }
    }
    auto local = starter(0, "offline-drive");
    check(change_mode(local, "hub", error), error);
    for (int i = 0; i < 3; ++i) {
        local.id = "hub-" + std::to_string(i);
        local.defaultVehicle = i;
        local.vehicles = 1 << i;
        verify_setup(local, 5, 1);
    }
    constexpr int required[] = {0, 1, 2, 0, 1, 1, 1, 2, 0, 2};
    for (int i = 0; i < 10; ++i) {
        auto p = starter(0, "boss-" + std::to_string(i));
        p.boss = i;
        check(change_mode(p, "boss", error), error);
        check(p.defaultVehicle == required[i] && p.vehicles == (1 << required[i]), "fixed boss vehicle");
        verify_setup(p, 8, 2);
        p.vehicles = 7;
        p.id += "-invalid";
        check(!export_track(p, root, error), "invalid boss mask");
    }
    // Changing a baked flight arena must preserve unrelated map entries and
    // any original AI tuning, lowering just the eight nest targets.
    Project grounded;
    check(import_map(root / "eggs-4-2.dkrmap", grounded, error), error);
    auto expected = inflate_blob(grounded.sourceStructure);
    int changed = 0;
    for (std::size_t at = 16; at < 16 + be(expected, 0); at += expected.at(at + 1)) {
        if (expected.at(at) != 228)
            continue;
        check(be(expected, at + 4, 2) == (expected[at + 8] ? 400 : 108), "plane targets");
        expected[at + 4] = 0;
        expected[at + 5] = expected[at + 8] ? 80 : 30;
        ++changed;
    }
    grounded.id = "grounded";
    grounded.vehicles = 7;
    grounded.defaultVehicle = 0;
    check(changed == 8 && reuse_maps(grounded) && export_track(grounded, root, error), error);
    check(inflate_blob(read(root / "grounded.dkrmap/objects_structure.bin")) == expected &&
              read(root / "grounded.dkrmap/objects_collectables.bin") == grounded.sourceCollectables,
          "lower only egg targets");
    grounded.defaultVehicle = 2;
    grounded.vehicles = 4;
    check(export_track(grounded, root / "restored", error), error);
    check(read(root / "restored/grounded.dkrmap/objects_structure.bin") == grounded.sourceStructure,
          "switching back restores original flight data");
    auto p = starter(0, "invalid-setup");
    for (auto [mask, primary] : {std::pair{0, 0}, {8, 0}, {-1, 0}, {1, 1}, {3, 2}, {7, -1}, {7, 3}, {7, 32}}) {
        p.vehicles = mask;
        p.defaultVehicle = primary;
        check(!export_track(p, root, error), "invalid vehicle configuration");
    }
    p.vehicles = 1;
    p.defaultVehicle = 0;
    p.mode = "boss";
    p.boss = 10;
    check(!export_track(p, root, error), "unchecked boss index");
    p.mode = "race";
    p.objects.push_back({"zipper", {}, 0, 3});
    check(!export_track(p, root, error), "unsupported zipper variant");
    check(!fs::exists(root / "invalid-setup.zip"), "invalid draft should never publish");
}
void run(const fs::path& root) {
    mode_exports(root / "rule-combinations");
    std::string error;
    auto p = ring();
    check(export_track(p, root, error), error);
    verify(root, p);
    texture_sides(root);
    check(!export_track(p, root, error), "overwrote a release");
    Project loaded;
    check(import_map(root / (p.id + ".dkrmap"), loaded, error), error);
    check(reuse_maps(loaded), "reimported checkpoints not identical");
    loaded.id = "mesh-edits";
    loaded.mesh.vertices[0].color = 0xffd0d0d0;
    check(export_track(loaded, root, error), error);
    for (const auto& slot : {"objects_structure.bin", "objects_collectables.bin"})
        check(read(root / (loaded.id + ".dkrmap") / slot) == read(root / (p.id + ".dkrmap") / slot),
              "mesh edit changed AI or objects");
    loaded.objects.back().pos.x += 45;
    check(!reuse_maps(loaded), "edited object was discarded");
    auto music = p;
    music.id = "music";
    auto wav = root / "song.wav";
    {
        const Bytes pcm{'R', 'I', 'F', 'F', 40,  0,   0,   0,   'W', 'A', 'V', 'E', 'f', 'm', 't', ' ',
                        16,  0,   0,   0,   1,   0,   1,   0,   64,  31,  0,   0,   128, 62,  0,   0,
                        2,   0,   16,  0,   'd', 'a', 't', 'a', 4,   0,   0,   0,   0,   0,   0,   0};
        std::ofstream(wav, std::ios::binary).write(reinterpret_cast<const char*>(pcm.data()), pcm.size());
    }
    const auto utf8 = wav.u8string();
    music.music.assign(utf8.begin(), utf8.end());
    check(export_track(music, root, error), error);
    auto release = root / "music.dkrmap";
    auto manifest = nlohmann::json::parse(read(release / "manifest.json"));
    check(manifest.at("schemaVersion") == 2 && manifest.at("music").at("frames") == 2 &&
              manifest.at("music").at("carrierSequence") == read(release / "header.bin").at(0x52),
          "music metadata");
    check(read(release / "music/main.wav") == read(wav), "music changed on export");
    auto& original = manifest["music"];
    original["volume"] = 86;
    original["finalLap"] = "constant";
    original["loopStartFrame"] = 1;
    music.sourceMusic = original.dump();
    music.id = "tuned";
    check(export_track(music, root, error), error);
    check(nlohmann::json::parse(read(root / "tuned.dkrmap/manifest.json"))["music"] == original,
          "imported playback settings");
    music.id = "invalid-song";
    std::ofstream(wav, std::ios::binary) << "bad";
    check(!export_track(music, root, error) && !fs::exists(root / "invalid-song.zip"), "broken WAV published");
    auto hd = p;
    hd.id = "hd-sample";
    const auto image = root / "road.png";
    const auto imageName = image.u8string();
    hd.tiles[0].hdPath.assign(imageName.begin(), imageName.end());
    std::size_t size = 0;
    const Bytes rgb(64 * 64 * 3, 200);
    auto* png = tdefl_write_image_to_png_file_in_memory(rgb.data(), 64, 64, 3, &size);
    check(png && size, "PNG test setup");
    std::ofstream(image, std::ios::binary).write(static_cast<const char*>(png), size);
    mz_free(png);
    check(export_track(hd, root, error), error);
    auto nested = read(root / "hd-sample-hd.zip");
    const auto outer = read(root / "hd-sample.zip");
    mz_zip_archive wrapper{};
    check(mz_zip_reader_init_mem(&wrapper, outer.data(), outer.size(), 0), "HD wrapper ZIP");
    Bytes included(nested.size());
    check(mz_zip_reader_extract_file_to_mem(&wrapper, "hd-sample-hd.zip", included.data(), included.size(), 0) &&
              included == nested,
          "HD sidecar mismatch");
    mz_zip_reader_end(&wrapper);
    mz_zip_archive reader{};
    check(mz_zip_reader_init_mem(&reader, nested.data(), nested.size(), 0), "HD ZIP");
    // Known answer from Track Lab 0.2.1 rice_identity and rice_pack, ensuring
    // the renderer can associate this PNG with the same 32x32 game texture.
    check(mz_zip_reader_locate_file(&reader, "Diddy Kong Racing#5044d7ad#0#2_all.png", nullptr, 0) >= 0,
          "Rice identity");
    auto* raw = mz_zip_reader_extract_file_to_heap(&reader, "dkr-r-track.json", &size, 0);
    check(raw && size, "HD stamp");
    auto stamp = nlohmann::json::parse(std::string(static_cast<const char*>(raw), size));
    mz_free(raw);
    mz_zip_reader_end(&reader);
    const auto hdManifest = nlohmann::json::parse(read(root / "hd-sample.dkrmap/manifest.json"));
    check(stamp["textureDigest"] == "1764044e5db49b90" &&
              stamp["textureDigest"] == hdManifest.at("hdTexturePack").at("textureDigest"),
          "HD texture pairing");
    auto linked = hd;
    linked.id = "linked";
    linked.tiles[0].sourceTexture = read(root / "hd-sample.dkrmap/textures/0.bin");
    const auto sidecar = (root / "hd-sample-hd.zip").u8string();
    linked.tiles[0].hdPath.assign(sidecar.begin(), sidecar.end());
    check(export_track(linked, root, error), error);
    check(nlohmann::json::parse(read(root / "linked.dkrmap/manifest.json"))["hdTexturePack"]["textureDigest"] ==
              stamp["textureDigest"],
          "linked HD texture");
    linked.id = "stale";
    linked.tiles[0].pixels[0] ^= 0xff;
    check(!export_track(linked, root, error), "stale HD link");
    // A 64x32 source keeps pixels between editor samples, its alpha channel,
    // render mode, sky colour and rectangular replacement when exported.
    auto wide = hd;
    wide.id = "wide";
    wide.sourceHeader.assign(200, 41);
    wide.mesh.faces[0].renderFlags = 0x4000;
    wide.mesh.faces[0].surface = 17;
    wide.mesh.faces[1].surface = 17;
    wide.mesh.faces[1].renderFlags = 0x10000;
    auto& tile = wide.tiles[0];
    auto& source = tile.sourceTexture;
    source = read(root / "hd-sample.dkrmap/textures/0.bin");
    source.resize(4128);
    source[0] = 64;
    source[2] = 1;
    source[22] = 16;
    std::fill(source.begin() + 32, source.end(), 255);
    source[33] = 0;
    tile.pixels.fill(0xffffffff);
    const Bytes widePixels(128 * 64 * 3, 96);
    png = tdefl_write_image_to_png_file_in_memory(widePixels.data(), 128, 64, 3, &size);
    check(png && size, "wide PNG test setup");
    std::ofstream(image, std::ios::binary).write(static_cast<const char*>(png), size);
    mz_free(png);
    check(export_track(wide, root, error), error);
    check(read(root / "wide.dkrmap/textures/0.bin") == source, "lost source texels");
    auto wideHeader = read(root / "wide.dkrmap/header.bin");
    check(wideHeader[0x9d] == 41 && wideHeader[0xc2] == 41 && wideHeader[0xa8] == 0, "sky-only copy");
    auto wideModel = inflate_blob(read(root / "wide.dkrmap/model.bin"));
    check(wideModel.at(0x5c) == 64 && wideModel.at(0x5d) == 32, "texture dimensions");
    bool cutout = false, extra = false, visible = false, invisible = false;
    for (std::size_t s = 0; s < be(wideModel, 0x1a, 2); ++s) {
        const auto base = be(wideModel, 4) + s * 0x44;
        for (std::size_t b = 0; b < be(wideModel, base + 0x20, 2); ++b) {
            const auto flags = be(wideModel, be(wideModel, base + 12) + b * 12 + 8);
            check(bool(flags & 0x10) == (b >= wideModel[base + 0x40]), "cutout order");
            cutout |= bool(flags & 0x10);
            extra |= bool(flags & 0x4000);
            if (wideModel[be(wideModel, base + 12) + b * 12] == 0) {
                visible |= !(flags & 0x100);
                invisible |= bool(flags & 0x100);
            }
        }
    }
    check(cutout && extra && visible && invisible, "render flags");
    check(tile_identity({}).empty(), "missing texture identity");
    hd.id = "bad-hd";
    std::ofstream(image, std::ios::binary) << "not a PNG";
    check(!export_track(hd, root, error) && !fs::exists(root / "bad-hd.zip"), "invalid HD image");
    auto bad = p;
    bad.id = "../invalid";
    check(!export_track(bad, root, error), "unsafe folder");
    bad = p;
    bad.id = "bad-face";
    bad.mesh.faces[0].a = -1;
    check(!export_track(bad, root, error), "bad vertex index");
    bad = p;
    bad.id = "bad-geometry";
    bad.mesh.faces[1].a = bad.mesh.faces[1].c;
    check(!export_track(bad, root, error), "collapsed geometry");
    bad = p;
    bad.id = "too-many-checkpoints";
    bad.samples.resize(128);
    check(!export_track(bad, root, error), "128 checkpoints");
    p.mode = "battle";
    p.id = "track-lab-battle";
    check(export_track(p, root, error), error);
    verify(root, p);
    p.mode = "eggs";
    p.id = "track-lab-eggs";
    check(!export_track(p, root, error), "egg race without home targets");
    p.objects.push_back({"egg", p.samples[6].pos});
    for (int i = 0; i < 4; ++i) {
        p.objects.push_back({"nest", p.samples[i * 12].pos, 0, i});
        p.mesh.faces[i * 72 + 2].surface = 6 + i;
    }
    p.mesh.faces[38].surface = 5;
    check(export_track(p, root, error), error);
    verify(root, p);
}
} // namespace

int main(int argc, char** argv) {
    try {
        const auto token = std::chrono::steady_clock::now().time_since_epoch().count();
        const auto root =
            argc == 2 ? fs::path(argv[1]) : fs::temp_directory_path() / ("track-lab-export-" + std::to_string(token));
        run(root);
        if (argc != 2)
            fs::remove_all(root);
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << ex.what() << '\n';
        return 1;
    }
}
