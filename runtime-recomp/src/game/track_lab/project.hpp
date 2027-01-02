#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <memory>
#include <vector>

namespace dkr::track_lab {
struct Vec3 {
    float x{}, y{}, z{};
};
struct BranchBend {
    Vec3 pos;
    float width{420}, bank{};
    int surface{};
    float laneOffset{};
    int tile{};
};
struct Point {
    Vec3 pos;
    float width{640}, bank{};
    int surface{};
    float laneOffset{};
    // Optional bypass on the outgoing section. Consecutive sections on one side join.
    int forkSide{};
    float forkWidth{420}, forkGap{190}, forkRise{};
    // Interior stations on the first bend of a contiguous bypass. The mouths stay fixed.
    unsigned forkPins{};
    std::array<Vec3, 5> forkDelta{};
    int forkRing(int slot, int rings) const {
        const int apron = rings / 5;
        return apron + ((slot + 1) * (rings - 2 * apron) + 3) / 6;
    }
    std::vector<BranchBend> bends{};
    bool branchAI{}, branchRails{true};
    int branchSteps{4};
    bool dynamicAI{};
    int preference{50}, difficulty{}, aiVehicles{7};
    int branchRings(int original) const {
        return bends.empty() ? original : 2 * (original / 5) + (int(bends.size()) + 1) * branchSteps;
    }
    Vec3 forkShift(int k, int rings) const;
};
struct Vertex {
    Vec3 pos;
    float u{}, v{};                  // texture repeats
    std::uint32_t color{0xffffffff}; // RGBA bytes, red in low byte
};
struct Face {
    int a{}, b{}, c{};
    int material{}, surface{};
    unsigned int renderFlags{};
};
// Batch flags occupy the low word. Keep the original per-triangle
// byte separate, including animated water, through model edits.
constexpr unsigned originalTriangle = 0x20000u;
constexpr unsigned drawBackface = 0x40u;
enum class TextureSides { Both, Front, Original, Inherit };
// Face overrides travel with the existing editor-only attributes on split,
// clone, import and save. These bits are never written to a game batch.
constexpr unsigned sideMask = 0xc0000u;
constexpr unsigned localPropTexture = 0x400000u; // Preview slot in a local ROM model or sprite, never a course tile.
inline TextureSides face_sides(const Face& f) {
    switch (f.renderFlags & sideMask) {
    case 0x40000u:
        return TextureSides::Both;
    case 0x80000u:
        return TextureSides::Front;
    default:
        return TextureSides::Inherit;
    }
}
inline void set_face_sides(Face& f, TextureSides value) {
    f.renderFlags = (f.renderFlags & ~sideMask) | (value == TextureSides::Both    ? 0x40000u
                                                   : value == TextureSides::Front ? 0x80000u
                                                                                  : 0u);
}
inline std::uint8_t triangle_flags(const Face& f, TextureSides sides) {
    unsigned flags = (f.renderFlags & originalTriangle) ? (f.renderFlags >> 24) : drawBackface;
    if (sides == TextureSides::Both)
        flags |= drawBackface;
    else if (sides == TextureSides::Front)
        flags &= ~drawBackface;
    return static_cast<std::uint8_t>(flags);
}
struct Mesh {
    std::vector<Vertex> vertices;
    std::vector<Face> faces;
};
struct Tile {
    std::array<std::uint32_t, 32 * 32> pixels{};
    std::string hdPath;
    std::string objMaterial;
    std::vector<std::uint8_t> sourceTexture;
    TextureSides textureSides{TextureSides::Inherit};
    void edit_pixels() {
        // Editing flattens the native tile. An HD replacement belongs to the previous pixels.
        sourceTexture.clear();
        hdPath.clear();
    }
};
inline TextureSides effective_sides(const Face& face, const std::vector<Tile>& tiles, TextureSides course) {
    auto local = face_sides(face);
    if (local != TextureSides::Inherit)
        return local;
    if (unsigned(face.material) < tiles.size() && tiles[face.material].textureSides != TextureSides::Inherit)
        return tiles[face.material].textureSides;
    return course;
}
struct Object {
    std::string type;
    Vec3 pos;
    float yaw{};
    int value{};
};
struct PropModel {
    std::string id, name;
    Mesh mesh;
    Vec3 pivot;
    int revision{1};
    bool favourite{};
    int romIndex{-1};
    std::shared_ptr<const Mesh> original;
    std::string pendingEdits; // Sparse numeric edits until the stock bank is available.
    bool billboard{};
    int spriteIndex{-1};
};
struct PropInstance {
    std::string model;
    Vec3 pos, rotation, scale{1, 1, 1};
    int group{};
    int material{-1}, surface{255}; // Decorative by default. -1 inherits the model collision.
};
struct IncludedSelection {
    std::string digest, settings;
};
struct Project {
    std::vector<IncludedSelection> includedCodes;
    std::vector<PropModel> models;
    std::vector<PropInstance> instances;
    std::string id, name, author, description;
    std::vector<Point> route;   // closed, y up, bank in degrees, width full road
    std::vector<Point> samples; // sampled center line at each mesh ring (no repeated end)
    Mesh mesh;
    std::vector<Tile> tiles;
    std::vector<std::uint32_t> palette;
    std::vector<Object> objects;
    int laps{3}, steps{4}, lanes{4};
    bool rails{true};
    bool adaptive{};
    std::string mode{"race"};
    // LevelHeader vehicle IDs are 0..2. The mask can enable any non-empty subset.
    int defaultVehicle{0}, vehicles{1};
    int boss{};
    std::string music;
    int lesson{};
    int roadMaterial{};
    int musicId{37};
    bool customMesh{};
    int theme{};
    bool scenery{};
    int across{3};
    std::string base;
    std::vector<std::uint8_t> sourceStructure, sourceCollectables, sourceHeader;
    std::string sourceMusic;
    TextureSides textureSides{TextureSides::Both};
};

inline constexpr int depositRadius = 225;
// The runtime selects both vehicles from the same setup in a boss rematch.
inline int boss_vehicle(int boss) {
    constexpr int vehicles[] = {0, 1, 2, 0, 1, 1, 1, 2, 0, 2};
    return boss >= 0 && boss < 10 ? vehicles[boss] : -1;
}
inline const char* boss_name(int boss) {
    constexpr const char* names[] = {"Tricky 1",  "Bluey 1",   "Smokey 1", "Tricky 2", "Bluey 2",
                                     "Bubbler 1", "Bubbler 2", "Smokey 2", "Wizpig 1", "Wizpig 2"};
    return boss >= 0 && boss < 10 ? names[boss] : "Unknown";
}
inline bool uses_gates(const Project& p) {
    return p.mode == "race" || p.mode == "boss";
}
inline int start_slots(const Project& p) {
    return p.mode == "race" ? 8 : p.mode == "boss" ? 2 : p.mode == "hub" ? 1 : 4;
}
inline bool offline_only(const Project& p) {
    return p.mode == "boss" || p.mode == "hub";
}
inline bool valid_vehicles(const Project& p) {
    return p.vehicles >= 1 && p.vehicles <= 7 && p.defaultVehicle >= 0 && p.defaultVehicle < 3 &&
           (p.vehicles & (1 << p.defaultVehicle)) != 0 &&
           (p.mode != "boss" || (p.defaultVehicle == boss_vehicle(p.boss) && p.vehicles == (1 << p.defaultVehicle)));
}
inline bool arena_nodes(const Project& p) {
    return p.mode == "battle" || p.mode == "bananas";
}
inline bool valid_mode(const std::string& mode) {
    return mode == "race" || mode == "battle" || mode == "bananas" || mode == "eggs" || mode == "boss" || mode == "hub";
}
inline const char* vehicle_name(int vehicle) {
    return vehicle == 0 ? "Car" : vehicle == 1 ? "Hovercraft" : vehicle == 2 ? "Plane" : "Unknown";
}
inline const char* mode_name(const std::string& mode) {
    return mode == "race"      ? "Race"
           : mode == "battle"  ? "Battle"
           : mode == "bananas" ? "Banana banking"
           : mode == "eggs"    ? "Egg collection"
           : mode == "boss"    ? "Boss rematch"
           : mode == "hub"     ? "Free drive"
                               : "Unknown";
}
} // namespace dkr::track_lab
