#include "track_lab/obj_scene.hpp"
#include "track_lab/workshop.hpp"
#include "track_lab/props.hpp"
#include "track_lab/prop_shapes.hpp"
#include "track_lab/prop_builder.hpp"
#include "track_lab/prop_materials.hpp"
#include "track_lab/prop_uv.hpp"
#include "track_lab/prop_billboard.hpp"
#include "track_lab/race_billboard.hpp"
#include "track_lab/race_sprite.hpp"
#include "track_lab/prop_edit.hpp"
#include "track_lab/prop_import.hpp"
#include "track_lab/prop_placement.hpp"
#include "track_lab/auto_fix.hpp"
#include "track_lab/export.hpp"
#include "track_lab/project_io.hpp"
#include "track_lab/arena.hpp"
#include <json/json.hpp>
#include <iostream>
#include <fstream>
#include <chrono>
#include <algorithm>
#include <cmath>

using namespace dkr::track_lab;
namespace fs = std::filesystem;
#define CHECK(x)                                                                                                       \
    do {                                                                                                               \
        if (!(x)) {                                                                                                    \
            std::cerr << "Failure at " << __LINE__ << ": " << #x << " " << err << "\n";                                \
            return 1;                                                                                                  \
        }                                                                                                              \
    } while (0)
int main() {
    std::string err;
    {
        // Each online frame and replay eye owns an independent decode copy.
        constexpr std::size_t imageBytes = 0x800000;
        const std::vector<std::uint8_t> submission(imageBytes, 0xff);
        auto player = submission;
        auto replay = submission;
        CHECK(private_sprite_pixels(player.data(), 32).empty());
        {
            SpriteWorkspace race_view(player);
            CHECK(private_sprite_pixels(submission.data(), 32).empty());
            CHECK(private_sprite_pixels(player.data(), 24).empty());
            CHECK(private_sprite_pixels(player.data(), 33).empty());
            CHECK(private_sprite_pixels(player.data(), imageBytes - 2040).empty());
            auto tile = private_sprite_pixels(player.data(), imageBytes - 2048);
            CHECK(tile.size() == 2048);
            tile.back() = 7;
            {
                SpriteWorkspace replay_view(replay);
                CHECK(private_sprite_pixels(player.data(), 32).empty());
                auto second = private_sprite_pixels(replay.data(), 32);
                CHECK(second.size() == 2048);
                second.front() = 21;
            }
            CHECK(private_sprite_pixels(player.data(), 32).size() == 2048);
            CHECK(player[32] == 255 && replay[32] == 21 && replay.back() == 255);
        }
        CHECK(private_sprite_pixels(player.data(), 32).empty());
        CHECK(player.back() == 7 && submission[32] == 255 && submission.back() == 255);
    }
    auto dir = fs::temp_directory_path() /
               ("tl-workshop-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    {
        const auto base = dir / "scene";
        fs::create_directories(base / "art");
        std::ofstream(base / "test.obj")
            << "mtllib course.mtl\n"
               "o Road\nv -10 0 -10\nv -10 0 10\nv 10 0 10\nv 10 0 -10\n"
               "vt 0 0\nvt 0 1\nvt 1 1\nvt 1 0\nvn 0 1 0\nusemtl Sand\n"
               "f 1/1/1 2/2/1 3/3/1 4/4/1\ng Wall\nv 10 2 -10\nusemtl Rock\nf -1/1 -2/2 -3/3\n";
        std::ofstream(base / "course.mtl") << "newmtl Sand\nmap_Kd art/sand tile.png\nnewmtl Rock\nKd 1 0.5 0\n";
        std::ofstream(base / "art/sand tile.png") << "fixture";
        auto paint = [](obj_scene::Source& src, const obj_scene::Material& mat, Tile& tile, obj_scene::Bytes&) {
            if (!mat.diffuse.empty())
                obj_scene::check(src.read(mat.diffuse, 32).size() == 7, "Unexpected texture reference.");
            tile.pixels.fill(mat.diffuse.empty() ? 0xff007fff : 0xffffffff);
        };
        auto scene = obj_scene::load(base / "test.obj", "obj-course", 0, false, paint);
        auto& track = scene.project;
        CHECK(scene.groups == 2 && track.customMesh && track.mesh.faces.size() == 3 && track.tiles.size() == 2);
        CHECK(track.mesh.vertices[0].v == 1 && track.mesh.vertices[1].v == 0 && track.mesh.faces[2].material == 1);
        CHECK(save_project(track, dir / "scene.tracklab", err));
        Project readBack;
        CHECK(open_project(dir / "scene.tracklab", readBack, err));
        CHECK(readBack.tiles.at(0).objMaterial == "Sand" && readBack.tiles.at(1).objMaterial == "Rock");
        CHECK(export_track(readBack, dir / "scene-export", err));
        for (auto invalid : {"missing.png", "../outside.png", "C:/external.png"}) {
            std::ofstream(base / "course.mtl") << "newmtl Rock\nnewmtl Sand\nmap_Kd " << invalid << "\n";
            bool refused = false;
            try {
                obj_scene::load(base / "test.obj", "blocked", 0, false, paint);
            } catch (const std::exception&) {
                refused = true;
            }
            CHECK(refused);
        }
    }
    {
        auto route = starter(0, "forked");
        const auto original = route.mesh.faces.size();
        const auto gates = route.samples.size();
        route.route[1].forkSide = route.route[2].forkSide = -1;
        route.route[2].forkRise = 64;
        route.route[1].forkPins = 4;
        route.route[1].forkDelta[2] = {20, 50, 0};
        CHECK(route.route[1].forkShift(4, 8).y == 50);
        CHECK(route.route[1].forkShift(1, 8).y == 0);
        route.route[5].forkSide = 1;
        regenerate(route);
        CHECK(route.samples.size() == gates && route.mesh.faces.size() > original);
        const auto wallFaces = [](const Project& project) {
            return std::count_if(project.mesh.faces.begin(), project.mesh.faces.end(),
                                 [](const Face& f) { return f.material == 1; });
        };
        // Twelve main wall segments replaced by two eight-segment bypasses.
        // Each has eight outside walls and six paired dividers, leaving both aprons open.
        CHECK(wallFaces(route) == 2 * (2 * int(gates) - 12 + 2 * (8 + 2 * 6)));
        route.rails = false;
        regenerate(route);
        CHECK(wallFaces(route) == 0);
        route.rails = true;
        regenerate(route);
        CHECK(save_project(route, dir / "forked.tracklab", err));
        Project copy;
        CHECK(open_project(dir / "forked.tracklab", copy, err));
        CHECK(copy.route[1].forkSide == -1 && copy.route[2].forkRise == 64 && copy.route[5].forkSide == 1);
        CHECK(wallFaces(copy) == wallFaces(route));
        CHECK(copy.route[1].forkPins == 4 && copy.route[1].forkDelta[2].y == 50);
        CHECK(export_track(copy, dir / "forked", err));
        auto& branch = copy.route[1];
        branch.forkPins = 0;
        branch.branchAI = true;
        for (int i = 1; i <= 7; ++i) {
            float t = i / 8.f;
            auto pos = add(scale(branch.pos, 1 - t), scale(copy.route[3].pos, t));
            branch.bends.push_back({pos, 350.f + i * 35.f, 3.f * i, 0, 10.f, 2});
        }
        regenerate(copy);
        auto walls = wallFaces(copy);
        branch.branchRails = false;
        regenerate(copy);
        CHECK(wallFaces(copy) < walls);
        CHECK(save_project(copy, dir / "shortcut.tracklab", err));
        Project restored;
        CHECK(open_project(dir / "shortcut.tracklab", restored, err));
        CHECK(restored.route[1].bends.size() == 7 && restored.route[1].branchAI && !restored.route[1].branchRails);
        CHECK(restored.route[1].bends[6].width == 595 && restored.route[1].bends[6].bank == 21);
        CHECK(export_track(restored, dir / "shortcut", err));
        restored.route[1].branchAI = false;
        restored.route[1].dynamicAI = true;
        restored.route[1].preference = 64;
        restored.route[1].aiVehicles = 5;
        CHECK(save_project(restored, dir / "dynamic.tracklab", err));
        Project dynamic;
        CHECK(open_project(dir / "dynamic.tracklab", dynamic, err));
        CHECK(dynamic.route[1].dynamicAI && dynamic.route[1].preference == 64 && dynamic.route[1].aiVehicles == 5);
        CHECK(export_track(dynamic, dir / "dynamic", err));
        std::ifstream manifest(dir / "dynamic" / (dynamic.id + ".dkrmap") / "manifest.json");
        auto routes = nlohmann::json::parse(manifest).at("aiRoutes");
        CHECK(routes.size() == 1 && routes[0][2] == 64 && routes[0][4] == 5);
        for (auto& point : copy.route)
            point.forkSide = 0;
        regenerate(copy);
        CHECK(copy.mesh.faces.size() == original);
    }
    {
        auto scene = starter(0, "beach");
        const auto file = dir / "beach.tracklab";
        CHECK(save_project(scene, file, err));
        for (int i = 0; i < int(starter_names.size()); ++i) {
            const auto mesh = starter_mesh(i);
            CHECK(prop_edit::valid_mesh(mesh));
            if (i >= 6) // The new shoreline set has a tighter draw budget than the original palm.
                CHECK(mesh.faces.size() <= 128);
        }
        RecentProps recent;
        for (int i = 0; i < 12; ++i)
            recent.placed(std::to_string(i));
        recent.placed("7");
        CHECK(recent.ids.size() == 8 && recent.ids.front() == "7" && recent.ids.back() == "4");
        CHECK(std::count(recent.ids.begin(), recent.ids.end(), "7") == 1);
        for (int type = 0; type < 5; ++type) {
            for (int parts : {3, 16, 63, 64}) {
                auto built = build_shape(type, 440, 340, 96, parts);
                CHECK(prop_edit::valid_mesh(built));
                CHECK(edit_faces(built, {0}, 3, 0));
                CHECK(mirror_mesh(built, 0, false));
            }
        }
        CHECK(build_shape(4, 0, 1, 4, 6).faces.empty());
        auto sign = billboard_mesh(100, 120);
        CHECK(sign.faces.size() == 2 && sign.vertices.size() == 4);
        sign.faces[0].renderFlags |= localPropTexture;
        CHECK(!assign_tile(sign, {0, 2}, 0));
        CHECK(sign.faces[0].renderFlags & localPropTexture);
        CHECK(assign_tile(sign, {0}, 0));
        CHECK(sign.faces[0].renderFlags & explicitPropTile);
        CHECK(!(sign.faces[0].renderFlags & localPropTexture));
        const auto untouched = sign.vertices.back().color;
        paint_vertices(sign, sign.vertices.front().pos, 20, 1, 0xff0080ffu);
        CHECK(sign.vertices.front().color == 0xff0080ffu && sign.vertices.back().color == untouched);
        for (int mode = 0; mode < 4; ++mode) {
            auto box = build_shape(0, 120, 90, 100, 8);
            CHECK(model_unwrap(box, {}, mode, 2.f));
            CHECK(prop_edit::valid_mesh(box));
        }
        std::vector<Tile> art(1), destination(1);
        art[0].pixels.fill(0xff812345);
        auto copied = sign;
        copied.faces[1].renderFlags |= localPropTexture;
        import_prop_tiles(copied, art, destination);
        CHECK(copied.faces[0].material == 1 && copied.faces[1].material == 0);
        CHECK(destination.size() == 2 && destination[1].pixels == art[0].pixels);
        copied = sign;
        import_prop_tiles(copied, art, destination);
        CHECK(destination.size() == 2);
        auto local = scene;
        local.models.push_back({"sign", "Sign", sign});
        local.models.back().billboard = true;
        local.models.back().spriteIndex = 7;
        local.instances.push_back({"sign", {0, 0, 0}});
        auto signFile = dir / "sign.tracklab";
        CHECK(save_project(local, signFile, err));
        Project reopened;
        CHECK(open_project(signFile, reopened, err));
        CHECK(reopened.models.at(0).spriteIndex == 7 && reopened.models.at(0).billboard);
        CHECK(scene_mesh(reopened, true, 90).vertices.size() == scene.mesh.vertices.size() + 4);
        // Two simultaneous views looking in perpendicular directions must
        // preserve the same anchor, apparent width and UV handedness.
        using namespace dkr::track_lab::race_sign;
        float north[4][4] = {{1, 0, 0, 0}, {0, 2, 0, 0}, {0, 0, 0, -1}, {0, 0, 0, 1}};
        float east[4][4] = {{0, 0, 0, -1}, {0, 3, 0, 0}, {-1, 0, 0, 0}, {0, 0, 0, 1}};
        Frame firstView, secondView;
        CHECK(firstView.from_view(north) && secondView.from_view(east));
        const Anchor pivot{30, 50, 80}, corner{80, 85, 80}, side{30, 85, 30};
        CHECK(firstView.turn(corner, pivot) == corner);
        CHECK(secondView.turn(corner, pivot) == side);
        CHECK(firstView.turn(corner, pivot) == corner && secondView.turn(pivot, pivot) == pivot);
        east[0][3] = 0;
        CHECK(!secondView.from_view(east));
        auto& tree = local.models.back().mesh.faces[0];
        tree.material = 0;
        tree.renderFlags |= localPropTexture;
        Project handoff = local;
        std::vector<int> ids;
        prepare_race_sprites(handoff, &ids);
        CHECK(ids.back() == 7 && local.models.back().spriteIndex == 7);
        CHECK(scene_mesh(handoff).faces.back().surface == 255);
        CHECK(export_track(local, dir / "sprite-drive", err));
        local.models.back().romIndex = 1;
        CHECK(!export_track(local, dir / "stock-model", err));
        std::array<std::uint8_t, race_sprite_size> marker{};
        CHECK(!race_sprite_id(marker));
        marker[0] = marker[1] = marker[23] = 32;
        marker[2] = marker[5] = marker[18] = 1;
        marker[22] = 8;
        std::fill(marker.begin() + 46, marker.end(), 255);
        constexpr std::string_view magic = "TL-SPRITE-01";
        std::copy(magic.begin(), magic.end(), marker.begin() + 32);
        CHECK(race_sprite_id(marker) == 0);
        marker[45] = 192;
        CHECK(race_sprite_id(marker) == 192);
        for (int index : {18, 32, 43, 44, 45, 46, 2079}) {
            auto damaged = marker;
            damaged[index] ^= 1;
            CHECK(!race_sprite_id(damaged));
        }
        CHECK(!race_sprite_id(std::span(marker).first(2079)));
        Mesh panel;
        panel.vertices = {{{0, 0, 0}}, {{64, 0, 0}}, {{64, 64, 0}}, {{0, 64, 0}}};
        panel.faces = {{0, 1, 2}, {0, 2, 3}};
        CHECK(sculpt_mesh(panel, 0, {0, 0, 0}, 20, 6));
        CHECK(panel.vertices.front().pos.z == 6 && panel.vertices.back().pos.z == 0);
        CHECK(!sculpt_mesh(panel, 0, {0, 0, 6}, 30, 50000));
        CHECK(panel.vertices.front().pos.z == 6);
        panel.vertices[0].pos.z = 0;
        CHECK(edit_faces(panel, {0, 1}, 0, 20));
        CHECK(panel.faces.size() == 10);
        CHECK(!edit_faces(panel, {-1}, 2, 0) && panel.faces.size() == 10);
        CHECK(!edit_faces(panel, {1, 1}, 0, 5) && panel.faces.size() == 10);
        CHECK(edit_faces(panel, {0}, 4, 0));
        CHECK(edit_faces(panel, {0}, 1, 0));
        CHECK(edit_faces(panel, {0}, 5, .25f));
        CHECK(edit_faces(panel, {0}, 2, 0));
        CHECK(mirror_mesh(panel, 2, true) && panel.faces.size() == 18);
        scene.models.push_back({"palm", "Palm", starter_mesh(0)});
        for (int i = 0; i < 20; ++i)
            scene.instances.push_back({"palm", {float(i * 100), 0, 1000}});
        const auto road = scene.mesh.faces.size();
        const auto cost = scene.models.front().mesh.faces.size();
        History history;
        history.record(scene, "Make unique");
        make_unique(scene, 7);
        CHECK(scene.instances[7].model != "palm");
        CHECK(history.step(scene, false) && scene.models.size() == 1 && scene.instances[7].model == "palm");
        CHECK(history.step(scene, true) && scene.models.size() == 2);
        scene.models[0].pivot = {1, 2, 3};
        scene.models[0].revision = 2;
        scene.instances[0].scale.x = -1;
        scene.instances[0].surface = 5;
        scene.instances[0].rotation.y = 90;
        regenerate(scene);
        CHECK(scene.mesh.faces.size() == road && scene.instances.size() == 20);
        auto flat = scene_mesh(scene);
        CHECK(flat.faces.size() == road + 20 * cost && flat.faces[road].surface == 5);
        CHECK(flat.faces[road].b == int(scene.mesh.vertices.size()) + scene.models[0].mesh.faces[0].c);
        CHECK(save_project(scene, file, err));
        CHECK(save_project(scene, file, err));
        Project legacy, loaded;
        CHECK(open_project(file.string() + ".before-scenery", legacy, err) && legacy.instances.empty());
        CHECK(open_project(file, loaded, err) && loaded.instances.size() == 20 && loaded.models.size() == 2);
        CHECK(loaded.models[0].revision == 2 && loaded.models[0].pivot.z == 3 && loaded.instances[0].rotation.y == 90);
        CHECK(scene_mesh(loaded).faces.size() == flat.faces.size());
        CHECK(loaded.objects.size() == legacy.objects.size() && loaded.samples.size() == legacy.samples.size());
        auto beach = legacy;
        beach.models.push_back(scene.models.front());
        beach.instances.push_back({"palm", {1800, 0, 750}});
        CHECK(export_track(beach, dir / "palm", err));
        CHECK(fs::is_regular_file(dir / "palm" / "beach.zip"));
        CHECK(beach.mesh.faces.size() == road && beach.objects.size() == legacy.objects.size());
        auto baked = beach;
        baked.mesh = scene_mesh(beach);
        CHECK(baked.mesh.faces.at(road).surface == 255);
        CHECK(baked.mesh.faces.at(road).material == -1);
        bind_prop_colours(baked, road);
        auto white = baked.mesh.faces.at(road).material;
        CHECK(white >= 0 && baked.tiles.at(white).pixels[0] == 0xffffffffu);
        CHECK(triangle_flags(baked.mesh.faces.at(road), TextureSides::Both) & drawBackface);
        CHECK(baked.mesh.faces[0].material == beach.mesh.faces[0].material);
        auto tiles = baked.tiles.size();
        bind_prop_colours(baked, road);
        CHECK(baked.tiles.size() == tiles);
        auto before = beach.instances.front().pos;
        beach.route.front().pos.x += 100;
        regenerate(beach);
        CHECK(beach.instances.front().pos.x == before.x && beach.instances.front().pos.z == before.z);
        auto row = prop_row(beach, beach.instances.front(), 500, 200, 30);
        auto again = prop_row(beach, beach.instances.front(), 500, 200, 30);
        // The centre of a sign can miss the road even when the sign clips it.
        Project vergeCheck;
        vergeCheck.route = {{{-500, 0, 0}, 200}, {{500, 0, 0}, 200}};
        PropModel board{"gate", "Gate", billboard_mesh(240, 300)};
        PropInstance atVerge{"gate", {0, 0, 210}};
        const auto radius = scenery_radius(board, atVerge);
        CHECK(radius == 120 && prop_clear(vergeCheck, atVerge.pos, 64));
        CHECK(!prop_clear(vergeCheck, atVerge.pos, radius));
        CHECK(prop_row(vergeCheck, atVerge, 300, 90, 0, 1, radius).empty());
        atVerge.scale.x = -2;
        CHECK(scenery_radius(board, atVerge) == 240);
        atVerge.rotation.x = 90;
        CHECK(scenery_radius(board, atVerge) > 300);
        Vec3 vergeSpot{0, 0, 310};
        CHECK(prop_clear(vergeCheck, vergeSpot, 120));
        for (auto type : {"start", "checkpoint", "node", "loop_in", "loop_out"}) {
            vergeCheck.objects = {{type, {0, 0, 500}}};
            CHECK(!prop_clear(vergeCheck, vergeSpot, 120));
        }
        vergeCheck.objects = {{"node", {-500, 0, 530}}, {"node", {-500, 0, 1130}}, {"node", {500, 0, 530}}};
        CHECK(!prop_clear(vergeCheck, vergeSpot, 120)); // Closing AI edge, not just its endpoints.
        CHECK(prop_clear(vergeCheck, vergeSpot, 64));
        CHECK(!row.empty() && row.size() == again.size() && row.front().pos.z == again.front().pos.z);
        CHECK(!prop_clear(beach, beach.samples.front().pos, 30));
        auto broken = loaded;
        broken.instances[0].scale.x = 0;
        CHECK(!save_project(broken, file, err));
        CHECK(open_project(file, broken, err) && broken.instances[0].scale.x == -1);
        auto far = beach;
        far.instances[0].pos.x = 32765;
        CHECK(!export_track(far, dir / "outside", err));
        CHECK(err.find("32760") != std::string::npos);
        auto huge = beach;
        huge.instances.resize(24576 / cost + 1, beach.instances.front());
        CHECK(!export_track(huge, dir / "over", err));
        loaded.models.clear();
        CHECK(!export_track(loaded, dir / "missing", err));
        CHECK(err.find("missing scenery") != std::string::npos);
        auto arch = extrude_profile({{-5, 0}, {-5, 6}, {5, 6}, {5, 0}, {3, 0}, {3, 4}, {-3, 4}, {-3, 0}}, 2);
        CHECK(!arch.faces.empty());
        CHECK(extrude_profile({{0, 0}, {1, 1}, {0, 1}, {1, 0}}, 1).faces.empty());
        // Interleaved GLB with independent uint16 indices, UVs and buffer padding.
        using Glb = nlohmann::json;
        const auto binaryPath = dir / "fixture.GLB";
        const Glb manifest = Glb::parse(R"({
          "asset":{"version":"2.0"},"buffers":[{"byteLength":66}],
          "bufferViews":[{"buffer":0,"byteLength":60,"byteStride":20},{"buffer":0,"byteOffset":60,"byteLength":6}],
          "accessors":[{"componentType":5126,"count":3,"type":"VEC3","bufferView":0},
          {"componentType":5126,"count":3,"type":"VEC2","bufferView":0,"byteOffset":12},
          {"componentType":5123,"count":3,"type":"SCALAR","bufferView":1}],
          "nodes":[{"mesh":0}],"meshes":[{"primitives":[{"attributes":{"POSITION":0,"TEXCOORD_0":1},"indices":2}]}]
        })");
        auto binaryModel = [&](Glb doc, unsigned index = 2) {
            auto json = doc.dump();
            while (json.size() % 4)
                json += ' ';
            std::string bytes;
            auto put = [&](uint32_t n) {
                for (unsigned i = 0; i < 4; ++i)
                    bytes.push_back(char(n >> (8 * i)));
            };
            put(0x46546c67);
            put(2);
            put(unsigned(json.size()) + 96);
            put(unsigned(json.size()));
            put(0x4e4f534a);
            bytes += json;
            put(68);
            put(0x004e4942);
            for (float x : {0.f, 0.f, 0.f, 0.f, .25f, 5.f, 0.f, 0.f, 1.f, 0.f, 0.f, 7.f, 0.f, 0.f, 1.f})
                put(std::bit_cast<uint32_t>(x));
            put(65536);
            put(index);
            return bytes;
        };
        auto binary = binaryModel(manifest);
        std::ofstream(binaryPath, std::ios::binary).write(binary.data(), binary.size());
        auto signMesh = import_prop(binaryPath);
        CHECK(signMesh.vertices.size() == 3 && signMesh.faces.size() == 1 && signMesh.vertices[1].pos.x == 5);
        CHECK(signMesh.vertices[0].v == .25f && signMesh.faces[0].c == 2);
        auto refuses = [](std::string_view input) {
            try {
                static_glb::decode(input);
            } catch (const std::exception&) {
                return true;
            }
            return false;
        };
        CHECK(refuses(binaryModel(manifest, 3)));
        CHECK(refuses(binary.substr(0, binary.size() - 1)));
        auto unsafe = manifest;
        unsafe["buffers"][0]["uri"] = "missing.bin";
        CHECK(refuses(binaryModel(unsafe)));
        unsafe = manifest;
        unsafe["bufferViews"][0]["byteLength"] = 59;
        CHECK(refuses(binaryModel(unsafe)));
        unsafe = manifest;
        unsafe["nodes"][0]["translation"] = {1, 2, 3};
        CHECK(refuses(binaryModel(unsafe)));
        auto obj = dir / "sample.obj";
        std::ofstream(obj) << "v -0.25 0 0\nv 0 1.5e1 0\nv 1 0 0\nf 1 2 3\n";
        const auto imported = import_prop(obj);
        CHECK(imported.faces.size() == 1);
        CHECK(imported.vertices[0].pos.x == -0.25f && imported.vertices[1].pos.y == 15.f);
        for (auto invalid : {"0,25", "1x", "nan", "inf", "1e999", "32768"}) {
            std::ofstream(obj) << "v " << invalid << " 0 0\nv 0 1 0\nv 1 0 0\nf 1 2 3\n";
            bool rejected = false;
            try {
                import_prop(obj);
            } catch (const std::exception&) {
                rejected = true;
            }
            CHECK(rejected);
        }
        std::ofstream(obj) << "v 0 0 0\nf 1 2 3\n";
        bool refused = false;
        try {
            import_prop(obj);
        } catch (const std::exception&) {
            refused = true;
        }
        CHECK(refused);
    }
    CHECK(!valid_slug("../folder") && !valid_slug("nul") && valid_slug("race-day"));

    {
        // A 128-unit diagonal with one very shallow triangle. The other
        // diagonal is inside the quad and clears the five-degree warning.
        Project patch;
        patch.id = "repair";
        patch.name = "Repair";
        patch.base = "untouched-source.dkrmap";
        patch.samples.resize(4);
        patch.tiles.resize(1);
        patch.mesh.vertices = {{{0, 0, 0}, 0, 0, 0xff444400},
                               {{128, 0, 0}, 1, 0, 0xff444480},
                               {{64, 0, -4}, .5f, -.03125f, 0xff444440},
                               {{64, 0, 64}, .5f, .5f, 0xff444440}};
        patch.mesh.faces = {{0, 1, 2, 0, 0, 0x10}, {1, 0, 3, 0, 0, 0x10}};
        auto flagged = [](const Project& q) {
            auto all = inspect(q);
            return std::any_of(all.begin(), all.end(),
                               [](const auto& issue) { return issue.text.find("thin triangle") != std::string::npos; });
        };
        auto safe = patch;
        CHECK(flagged(safe));
        auto r = repair_geometry(safe);
        CHECK(r.flippedPairs == 1 && r.collapsed == 0 && r.duplicates == 0);
        CHECK(!flagged(safe) && safe.mesh.faces.size() == 2 && safe.mesh.vertices.size() == 4);
        CHECK(safe.base == patch.base && safe.mesh.faces[0].renderFlags == 0x10);
        for (size_t i = 0; i < safe.mesh.vertices.size(); ++i) {
            auto a = patch.mesh.vertices[i], b = safe.mesh.vertices[i];
            CHECK(length(sub(a.pos, b.pos)) == 0 && a.u == b.u && a.v == b.v && a.color == b.color);
        }
        float covered = 0;
        for (auto tri : safe.mesh.faces) {
            auto& v = safe.mesh.vertices;
            float area = cross(sub(v[tri.b].pos, v[tri.a].pos), sub(v[tri.c].pos, v[tri.a].pos)).y;
            CHECK(area > 0);
            covered += area;
        }
        CHECK(covered == 128 * 68);
        CHECK(repair_geometry(safe).flippedPairs == 0);
        auto sloped = patch;
        for (auto& point : sloped.mesh.vertices)
            point.pos.y = point.pos.x / 8;
        CHECK(repair_geometry(sloped).flippedPairs == 1);
        auto elevated = patch;
        for (auto& point : elevated.mesh.vertices)
            point.pos.y = 12.25f;
        CHECK(repair_geometry(elevated).flippedPairs == 1);
        auto untouched = [&](auto change) {
            Project q = patch;
            change(q.mesh);
            auto result = repair_geometry(q);
            return result.flippedPairs == 0 && result.duplicates == 0 && result.collapsed == 0 &&
                   q.mesh.faces[0].a == 0 && q.mesh.faces[0].b == 1;
        };
        CHECK(untouched([](Mesh& m) { m.faces[1].material = 1; }));
        CHECK(untouched([](Mesh& m) { m.faces[1].surface = 3; }));
        CHECK(untouched([](Mesh& m) { m.faces[1].renderFlags = 0; }));
        CHECK(untouched([](Mesh& m) { m.vertices[3].pos.y = 4; }));
        CHECK(untouched([](Mesh& m) { m.vertices[3].pos.y = .01f; }));
        CHECK(untouched([](Mesh& m) { m.vertices[2].u = .25f; }));
        CHECK(untouched([](Mesh& m) { m.vertices[2].color ^= 1; }));
        CHECK(untouched([](Mesh& m) {
            for (auto& point : m.vertices)
                point.v = point.pos.z * (31.f / 32);
        }));
        CHECK(untouched([](Mesh& m) { m.vertices[2].pos.x = -32; }));
        CHECK(untouched([](Mesh& m) { std::swap(m.faces[1].a, m.faces[1].b); }));
        CHECK(untouched([](Mesh& m) { m.faces.push_back({0, 1, 3, 0, 4}); }));
        CHECK(untouched([](Mesh& m) { m.faces.push_back({2, 3, 0, 0, 255}); }));
        CHECK(untouched([](Mesh& m) {
            m.vertices.push_back(m.vertices[0]);
            m.faces[1].b = 4;
        }));
        CHECK(untouched([](Mesh& m) { m.vertices[3].pos.z = -64; }));
        CHECK(untouched([](Mesh& m) { m.faces[0].surface = m.faces[1].surface = 255; }));
        CHECK(untouched([](Mesh& m) { m.faces[1].c = 99999; }));
        auto cleanup = patch;
        cleanup.mesh.faces.resize(1);
        cleanup.mesh.vertices.push_back(cleanup.mesh.vertices[0]);
        cleanup.mesh.faces.push_back({1, 2, 4, 0, 0, 0x10});
        cleanup.mesh.faces.push_back({0, 1, 0});
        cleanup.mesh.faces.push_back({2, 1, 0, 0, 0, 0x10});
        cleanup.mesh.faces.push_back({0, 1, 2, 0, 3, 0x10});
        cleanup.mesh.faces.push_back({0, 1, 0, 0, 255});
        cleanup.mesh.vertices.push_back({{15, 0, .1f}});
        cleanup.mesh.faces.push_back({0, 1, 5});
        auto removed = repair_geometry(cleanup);
        CHECK(removed.duplicates == 1 && removed.collapsed == 1 && removed.flippedPairs == 0);
        CHECK(cleanup.mesh.faces.size() == 5 && cleanup.mesh.vertices.size() == 6);
        CHECK(cleanup.mesh.faces[1].a == 2 && cleanup.mesh.faces.back().c == 5);
        cleanup.mesh.faces = {{0, 1, 0}, {1, 2, 0, 0, 255}};
        CHECK(repair_geometry(cleanup).collapsed == 0 && cleanup.mesh.faces.size() == 2);
    }
    {
        auto clean = starter(0, "fix-pass");
        CHECK(!preview_fixes(clean).candidate);
        auto broken = clean;
        broken.laps = 9;
        broken.samples.push_back(broken.samples.front());
        broken.mesh.faces.push_back(broken.mesh.faces.front());
        broken.mesh.faces.push_back({0, 0, 2});
        for (int i = 0; i < 8; i++)
            broken.objects.push_back({"start", clean.samples[i].pos, float(i), i == 2 ? 6 : i});
        FixSelection selection{false, false, false, false, false};
        CHECK(!preview_fixes(broken, 73, selection).candidate);
        auto offset = broken;
        offset.samples.front().laneOffset = 1500.f;
        selection.raceLine = true;
        auto lanes = preview_fixes(offset, 73, selection);
        CHECK(lanes.candidate && lanes.candidate->samples.front().laneOffset <= 550.f);
        CHECK(lanes.candidate->samples.size() == broken.samples.size());
        CHECK(lanes.candidate->laps == broken.laps && lanes.candidate->mesh.faces.size() == broken.mesh.faces.size());
        selection = {false, false, true, false, false};
        auto gates = preview_fixes(broken, 73, selection);
        CHECK(gates.candidate && gates.candidate->samples.size() == clean.samples.size());
        CHECK(gates.candidate->objects.back().value == broken.objects.back().value);
        auto plan = preview_fixes(broken, 73);
        CHECK(plan.revision == 73 && plan.candidate && plan.changes.size() == 5);
        CHECK(plan.blockers == 0 && plan.warnings == 0);
        CHECK(broken.laps == 9 && broken.mesh.faces.size() == clean.mesh.faces.size() + 2);
        auto& fixed = *plan.candidate;
        CHECK(fixed.samples.size() == clean.samples.size() && fixed.laps == 5 && fixed.customMesh);
        CHECK(fixed.mesh.faces.size() == clean.mesh.faces.size());
        CHECK(fixed.objects.back().value == 7 && fixed.objects[fixed.objects.size() - 2].value == 2);
        CHECK(!preview_fixes(fixed).candidate);
        CHECK(export_track(fixed, dir / "repaired", err));
        History history;
        history.record(broken, "Fix safe issues");
        auto restored = fixed;
        CHECK(history.step(restored, false));
        CHECK(restored.laps == 9 && restored.samples.size() == broken.samples.size() &&
              restored.mesh.faces.size() == broken.mesh.faces.size());
        CHECK(history.step(restored, true));
        CHECK(restored.laps == 5 && inspect(restored).empty());

        auto protectedLine = clean;
        protectedLine.samples.push_back(protectedLine.samples.front());
        protectedLine.objects.push_back({"loop_in", clean.samples[1].pos});
        CHECK(!preview_fixes(protectedLine).candidate);
        protectedLine.objects.pop_back();
        protectedLine.samples.back().laneOffset += 1;
        CHECK(!preview_fixes(protectedLine).candidate);
        protectedLine.samples.back().laneOffset -= 1;
        protectedLine.sourceStructure = {1};
        CHECK(!preview_fixes(protectedLine).candidate);
        protectedLine.samples[1].pos.y += 5000;
        auto issues = inspect(protectedLine);
        CHECK(std::any_of(issues.begin(), issues.end(), [](auto& x) { return x.blocking; }));
        auto eggs = starter(4, "egg-check");
        std::erase_if(eggs.objects, [](auto& o) { return o.type == "balloon"; });
        auto refill = preview_fixes(eggs);
        CHECK(refill.candidate && refill.blockers == 0 && refill.candidate->objects.back().type == "balloon");
        CHECK(!preview_fixes(*refill.candidate).candidate);
        CHECK(export_track(*refill.candidate, dir / "restored-egg", err));
        eggs.mesh.vertices[0].pos.y += 50;
        CHECK(!preview_fixes(eggs).candidate);
        auto incomplete = starter(3, "partial-grid");
        incomplete.objects.push_back({"start", {0, 0, 0}});
        CHECK(!preview_fixes(incomplete).candidate);
        auto gridIssues = inspect(incomplete);
        CHECK(std::any_of(gridIssues.begin(), gridIssues.end(), [](const auto& x) { return x.blocking; }));
    }
    {
        auto blocked = [](const Project& p) {
            auto issues = inspect(p);
            return std::any_of(issues.begin(), issues.end(), [](const Issue& issue) { return issue.blocking; });
        };
        Project bank = starter(7, "bank-test");
        CHECK(bank.mode == "bananas" && bank.vehicles == 3 && bank.defaultVehicle == 0 && !blocked(bank));
        std::array<int, 4> destinations;
        CHECK(deposit_nodes(bank, destinations).empty());
        for (int i = 0; i < 4; ++i)
            CHECK(destinations[i] == i * 8);
        auto invalid = bank;
        auto bankFor = [](Project& p, int slot) -> Object& {
            return *std::find_if(p.objects.begin(), p.objects.end(),
                                 [&](const Object& o) { return o.type == "deposit" && o.value == slot; });
        };
        bankFor(invalid, 0).pos = bankFor(invalid, 1).pos;
        CHECK(blocked(invalid) && !export_track(invalid, dir, err));
        invalid = bank;
        bankFor(invalid, 0).pos.y += 225;
        CHECK(blocked(invalid) && !export_track(invalid, dir, err));
        bankFor(invalid, 0).pos.y -= 1;
        CHECK(!blocked(invalid));
        invalid = bank;
        bankFor(invalid, 0).value = 2;
        CHECK(blocked(invalid) && !export_track(invalid, dir, err));
        invalid = bank;
        std::erase_if(invalid.objects, [](const auto& o) { return o.type == "banana"; });
        CHECK(blocked(invalid) && !export_track(invalid, dir, err));
        invalid = bank;
        invalid.vehicles = 0;
        CHECK(blocked(invalid));
        invalid.vehicles = 2;
        CHECK(blocked(invalid));
        invalid.defaultVehicle = 1;
        CHECK(!blocked(invalid));
        History changes;
        auto draft = starter(0, "convert");
        draft.vehicles = 7;
        draft.defaultVehicle = 1;
        set_face_sides(draft.mesh.faces[1], TextureSides::Front);
        const auto faces = draft.mesh.faces.size();
        const auto vertex = draft.mesh.vertices.at(7);
        for (const std::string mode : {"bananas", "eggs", "battle", "boss", "hub", "race"}) {
            auto before = draft;
            changes.record(draft, "Change mode");
            CHECK(change_mode(draft, mode, err) && draft.mode == mode && !blocked(draft));
            CHECK(draft.customMesh && draft.mesh.faces.size() == faces);
            CHECK(face_sides(draft.mesh.faces[1]) == TextureSides::Front);
            const auto& v = draft.mesh.vertices.at(7);
            CHECK(v.color == vertex.color && v.u == vertex.u && v.v == vertex.v && length(sub(v.pos, vertex.pos)) == 0);
            CHECK(export_track(draft, dir / mode, err));
            CHECK(changes.step(draft, false) && draft.mode == before.mode && draft.vehicles == before.vehicles);
            CHECK(changes.step(draft, true) && draft.mode == mode);
        }
        CHECK(!change_mode(draft, "unsafe", err) && draft.mode == "race");
        auto full = starter(0, "full");
        full.objects.assign(512, {"banana", {}});
        CHECK(!change_mode(full, "bananas", err) && full.mode == "race" && full.objects.size() == 512);
        auto old = starter(4, "old");
        const auto path = dir / "migration.tracklab";
        CHECK(save_project(old, path, err));
        auto json = nlohmann::json::parse(std::ifstream(path));
        json.erase("defaultVehicle");
        json.erase("vehicles");
        json.erase("boss");
        std::ofstream(path) << json;
        CHECK(open_project(path, old, err) && old.defaultVehicle == 2 && old.vehicles == 4);
        old.sourceHeader.resize(200);
        old.sourceHeader[0x4d] = 1;
        old.sourceHeader[0x4e] = 7;
        json["header"] = old.sourceHeader;
        std::ofstream(path) << json;
        CHECK(open_project(path, old, err) && old.defaultVehicle == 1 && old.vehicles == 7);
        json["vehicles"] = 1;
        json["defaultVehicle"] = 2;
        std::ofstream(path) << json;
        CHECK(!open_project(path, old, err) && old.defaultVehicle == 1 && old.vehicles == 7);
    }
    for (int i = 0; i < 8; i++) {
        auto p = starter(i, "demo-" + std::to_string(i));
        CHECK(p.samples.size() == p.route.size() * p.steps);
        if (i == 5) {
            CHECK(p.mesh.faces.empty());
            continue;
        }
        CHECK(p.tiles.size() == (p.scenery ? 8 : 6));
        if (i == 1 || i == 6) {
            CHECK(p.scenery);
            auto count = p.mesh.faces.size();
            regenerate(p);
            CHECK(p.scenery && p.mesh.faces.size() == count && p.tiles.size() == 8);
        }
        if (i == 4) {
            auto broken = p;
            std::erase_if(broken.objects, [](auto& o) { return o.type == "balloon"; });
            auto issues = inspect(broken);
            CHECK(std::any_of(issues.begin(), issues.end(), [](auto& issue) { return issue.blocking; }));
        }
        for (auto issue : inspect(p)) {
            err = issue.text;
            CHECK(!issue.blocking);
        }
        auto path = dir / (p.id + ".json");
        CHECK(save_project(p, path, err));
        Project loaded;
        CHECK(open_project(path, loaded, err));
        CHECK(loaded.mesh.faces.size() == p.mesh.faces.size());
        CHECK(loaded.tiles[0].pixels == p.tiles[0].pixels);
        CHECK(loaded.samples.size() == p.samples.size());
        loaded.name = "A new stage";
        CHECK(save_project(loaded, path, err));
        CHECK(open_project(path.string() + ".previous", loaded, err));
        CHECK(loaded.name == p.name);
        std::ofstream(path) << "{";
        CHECK(!open_project(path, loaded, err));
        CHECK(loaded.id == p.id);
        CHECK(export_track(p, dir / p.id, err));
        CHECK(fs::is_regular_file(dir / p.id / (p.id + ".zip")));
        CHECK(!export_track(p, dir / p.id, err));
    }
    auto p = starter(0, "test");
    const auto first = dir / "a.tracklab", second = dir / "b.tracklab";
    {
        ProjectIo io;
        CHECK(!io.saving() && !io.building() && io.poll().empty());
        CHECK(!io.build(p, {}, 0));
        Project draft = p;
        draft.name = "At export";
        io.save(draft, first, 1);
        CHECK(io.build(draft, dir / "revision-2", 2));
        for (unsigned revision = 3; revision <= 16; ++revision) {
            draft.name = "Revision " + std::to_string(revision);
            io.save(draft, revision == 10 ? second : first, revision);
        }
        // A failed build and an unwritable target must not stop later writes.
        CHECK(io.build(draft, dir / "revision-2", 17));
        io.save(draft, first / "file.tracklab", 18);
        CHECK(io.build(draft, dir / "revision-19", 19));
        draft = {};
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
        while (io.saving() || io.building()) {
            CHECK(std::chrono::steady_clock::now() < deadline);
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        std::vector<std::uint64_t> completed;
        for (const auto& result : io.poll()) {
            err = result.message;
            CHECK(!err.empty());
            const auto n = result.revision;
            CHECK(completed.empty() || n > completed.back());
            completed.push_back(n);
            CHECK(result.success == (n != 17 && n != 18));
            CHECK(result.exporting == (n == 2 || n == 17 || n == 19));
            if (result.exporting && result.success) {
                CHECK(result.path == dir / ("revision-" + std::to_string(n)) / "test.zip");
                CHECK(fs::is_regular_file(result.path));
            } else if (!result.exporting && result.success) {
                CHECK(result.path == (n == 10 ? second : first));
            }
        }
        // A busy worker can merge intermediate writes. Every distinct file and
        // the last snapshot before each build must survive any thread schedule.
        for (unsigned n : {1, 2, 10, 16, 17, 18, 19})
            CHECK(std::find(completed.begin(), completed.end(), n) != completed.end());
        CHECK(io.poll().empty());
        Project saved;
        CHECK(open_project(first, saved, err) && saved.name == "Revision 16");
        CHECK(open_project(second, saved, err) && saved.name == "Revision 10");
    }
    {
        ProjectIo drain;
        CHECK(drain.build(p, dir / "on-close", 20));
        drain.save(p, first, 21);
    }
    Project on_close;
    CHECK(fs::is_regular_file(dir / "on-close" / "test.zip"));
    CHECK(open_project(first, on_close, err) && on_close.name == p.name);
    auto twist = p;
    auto total = twist.samples.size();
    twist.route[1].bank = 140;
    std::uint32_t rgba = 0;
    CHECK(parse_colour("#a94F10", rgba) && rgba == 0xff104fa9);
    CHECK(parse_colour("2f314D80", rgba) && rgba == 0x804d312f);
    CHECK(!parse_colour("#NOPE", rgba) && !parse_colour("12ffzzaa", rgba) && rgba == 0x804d312f);
    twist.palette = {rgba, 0xff44ff33};
    twist.adaptive = true;
    regenerate(twist);
    CHECK(twist.samples.size() == total);
    CHECK(length(sub(twist.samples[twist.steps].pos, twist.route[1].pos)) > 1);
    for (auto& bend : twist.route)
        CHECK(std::any_of(twist.samples.begin(), twist.samples.end(),
                          [&](auto v) { return length(sub(v.pos, bend.pos)) < .001f; }));
    CHECK(save_project(twist, dir / "adaptive.tracklab", err));
    Project reopened;
    CHECK(open_project(dir / "adaptive.tracklab", reopened, err) && reopened.adaptive &&
          reopened.palette == twist.palette);
    auto f = p.mesh.faces.at(1);
    auto spot = p.mesh.vertices.at(f.a).pos;
    History history;
    history.record(p, "paint");
    CHECK(brush(p, 1, spot, 180, 1, 0xff0000ff, true));
    CHECK(p.mesh.vertices.at(f.a).color == 0xff0000ff);
    CHECK(history.step(p, false) && !p.customMesh);
    CHECK(history.step(p, true) && p.customMesh);
    auto before = p.mesh.faces.size();
    CHECK(operate(p, 1, Operation::Divide, 5, {}));
    CHECK(p.mesh.faces.size() == before + 2);
    CHECK(operate(p, 1, Operation::Extrude, 100, {}));
    CHECK(p.mesh.faces.size() == before + 8);
    CHECK(!operate(p, -1, Operation::Delete, 0, {}));
    p.tiles[0].sourceTexture = {64, 32};
    p.tiles[0].hdPath = "wide.png";
    history.record(p, "stroke");
    paint_tile(p.tiles[0], 0, 0, 1, 123);
    CHECK(p.tiles[0].sourceTexture.empty() && p.tiles[0].hdPath.empty());
    CHECK(history.step(p, false) && p.tiles[0].hdPath == "wide.png" && p.tiles[0].sourceTexture[0] == 64);
    CHECK(history.step(p, true));
    CHECK(p.tiles[0].pixels[31] == 123);
    paint_tile(p.tiles[0], 0, 0, 0, 555, true);
    CHECK(p.tiles[0].pixels[31] == 555);
    tile_line(p.tiles[0], 31, 0, 0, 31, 0, 42);
    for (int i = 0; i < 32; i++)
        CHECK(p.tiles[0].pixels[i * 32 + 31 - i] == 42);
    tile_line(p.tiles[0], 2, 5, 2, 5, 0, 77);
    CHECK(p.tiles[0].pixels[5 * 32 + 2] == 77);
    p.mesh.faces[0].a = p.mesh.faces[0].b;
    auto issues = inspect(p);
    CHECK(std::any_of(issues.begin(), issues.end(), [](const Issue& i) { return i.blocking; }));
    fs::remove_all(dir);
    std::cout << "Track Lab projects, geometry, rules, seven starters, undo and recovery passed\n";
}
