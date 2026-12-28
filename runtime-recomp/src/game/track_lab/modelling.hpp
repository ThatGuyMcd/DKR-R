#pragma once
#include "workshop.hpp"
#include <cstdint>
#include <vector>

namespace dkr::track_lab {
struct ViewOptions;

enum class MaskTool { Toggle, Add, Material, Surface, Connected, Grow, Shrink, All, Invert, Clear };
enum class ShapeTool {
    Move,
    Rotate,
    Scale,
    Clone,
    Extrude,
    Flip,
    PlanarUV,
    SetMaterial,
    SetSurface,
    Raise,
    Lower,
    Smooth,
    Flatten,
    Roughen,
    Grid,
    Cylinder,
    Cone,
    Sphere,
    Arch,
    Ramp
};

// Editable settings are independent of the UI so undo, exports and headless
// geometry tests all exercise the same modelling operations.
struct ModelTools {
    std::vector<std::uint8_t> marked;
    Vec3 amount{};
    float size{600}, height{260}, strength{100};
    int divisions{12}, axis{1};
    bool isolate{};

    void select(const Mesh& mesh, int face, MaskTool how);
    bool apply(Project&, History&, int& face, int& vertex, Vec3 focus, ShapeTool how, std::string& message);
};

bool set_section_sides(Project&, History&, const ModelTools&, TextureSides, std::string& message);
void clear_modelling();
void show_selection(ViewOptions& options);
bool draw_modelling(Project&, History&, int& selectedFace, int& selectedVertex, Vec3 focus, std::string& message);
} // namespace dkr::track_lab
