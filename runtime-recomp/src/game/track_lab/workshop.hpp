#pragma once
#include "project.hpp"
#include <filesystem>
#include <deque>
#include <string_view>
namespace dkr::track_lab {
Vec3 add(Vec3 a, Vec3 b);
Vec3 sub(Vec3 a, Vec3 b);
Vec3 scale(Vec3 a, float k);
float length(Vec3 a);
Vec3 unit(Vec3 a);
Vec3 cross(Vec3 a, Vec3 b);
Project starter(int preset, std::string id);
bool change_mode(Project&, const std::string& mode, std::string& message);
void regenerate(Project& p);
enum class Operation { Divide, Extrude, Inset, Flip, Delete, Box, Merge, Smooth, Duplicate, ProjectUV };
bool operate(Project&, int face, Operation, float amount, Vec3 center);
bool brush(Project&, int face, Vec3 center, float radius, float strength, std::uint32_t ink, bool visibleOnly);
bool parse_colour(std::string_view text, std::uint32_t& result);
void tile_line(Tile&, int x, int y, int endX, int endY, int size, std::uint32_t ink);
void paint_tile(Tile&, int x, int y, int size, std::uint32_t ink, bool flood = false);
struct Issue {
    bool blocking;
    std::string text;
    int face{-1};
};
std::vector<Issue> inspect(const Project&);
bool valid_slug(std::string_view slug);
bool save_project(const Project&, const std::filesystem::path&, std::string& message);
bool open_project(const std::filesystem::path&, Project&, std::string& message);
struct History {
    struct Step {
        std::string name;
        Project data;
    };
    std::deque<Step> past, future;
    void record(const Project&, std::string action);
    bool step(Project&, bool redo);
};
} // namespace dkr::track_lab
