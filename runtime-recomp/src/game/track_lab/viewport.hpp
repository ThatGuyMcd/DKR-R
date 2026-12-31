#pragma once

#include "project.hpp"

#include <cstdint>
#include <memory>

struct SDL_Renderer;

namespace dkr::track_lab {

struct ViewOptions {
    const Mesh* scene{};
    const std::vector<Tile>* sceneTiles{};
    bool wire{}, route{}, ai{}, objects{true}, grid{}, collision{};
    int selectedPoint{-1}, selectedFace{-1}, selectedVertex{-1}, selectedObject{-1}, selectedGate{-1};
    float brushRadius{};                       // world units, drawn at the cursor if positive
    bool reticle{};                            // aim at the centre instead of the mouse
    bool gameSides{};                          // Test matches game culling. Editing always shows both sides.
    const std::vector<std::uint8_t>* marked{}; // optional face mask, read only during draw
};

struct ScreenPoint {
    float x{}, y{}; // absolute ImGui coordinates
    bool visible{}; // projects inside the viewport
    bool occluded{};
};

struct Pick {
    int face{-1}, vertex{-1}, point{-1}, object{-1}, gate{-1};
    Vec3 pos{}; // closest face or, if empty, the y=0 plane
    bool valid{};
};

// The owner must release the SDL texture before the launcher destroys its renderer.
class Viewport {
  public:
    Viewport();
    ~Viewport();
    Viewport(const Viewport&) = delete;
    Viewport& operator=(const Viewport&) = delete;

    // One ImGui item. The editor owns mouse, keyboard and controller input.
    void draw(SDL_Renderer* renderer, const Project& project, const ViewOptions& options, float width, float height);
    void release();
    void orbit(float dx, float dy); // drag in screen pixels
    void pan(float dx, float dy);   // drag in screen pixels
    void zoom(float wheel);         // positive zooms in
    void frame(const Project& project, bool fitDrivable = false);
    void frame(Vec3 position, float distance = 1800.0f);
    void top();
    ScreenPoint project(Vec3 position) const;
    Pick pick(float x, float y) const;
    Vec3 focus() const;
    float distance() const;
    float heading() const;

    // Same software path used by the launcher and headless tests. Returns true
    // if pixels changed. Projects may be edited in place between calls.
    bool render(const Project& project, const ViewOptions& options, int width, int height);
    const std::uint32_t* pixels() const;

  private:
    struct State;
    std::unique_ptr<State> state_;
};
} // namespace dkr::track_lab
