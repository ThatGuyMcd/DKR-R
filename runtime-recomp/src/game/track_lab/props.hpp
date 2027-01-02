#pragma once
#include "project.hpp"
#include "prop_materials.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>

namespace dkr::track_lab {
// This shelf follows successful placements (not selections) in the open document.
// Keep IDs rather than mesh pointers; undo and Make unique replace model storage.
struct RecentProps {
    std::vector<std::string> ids;
    void placed(const std::string& id) {
        std::erase(ids, id);
        ids.insert(ids.begin(), id);
        if (ids.size() > 8)
            ids.pop_back();
    }
};
// A library entry owns its material indices. Resolve them against the destination before recording undo.
inline void import_prop_tiles(Mesh& mesh, const std::vector<Tile>& library, std::vector<Tile>& target) {
    std::vector<int> slots(library.size(), -1);
    for (auto& face : mesh.faces) {
        if (face.renderFlags & (localPropTexture | untexturedProp))
            continue;
        if (face.material == 0 && !(face.renderFlags & explicitPropTile) &&
            (mesh.vertices.at(face.a).color != 0xffffffffu || mesh.vertices.at(face.b).color != 0xffffffffu ||
             mesh.vertices.at(face.c).color != 0xffffffffu))
            continue;
        auto& index = slots.at(face.material);
        if (index < 0) {
            const auto& tile = library.at(face.material);
            const auto match = std::find_if(target.begin(), target.end(), [&](const Tile& t) {
                return t.pixels == tile.pixels && t.sourceTexture == tile.sourceTexture && t.hdPath == tile.hdPath &&
                       t.textureSides == tile.textureSides;
            });
            index = int(match - target.begin());
            if (match == target.end()) {
                if (index >= 255)
                    throw std::runtime_error("Free a texture slot before loading this asset.");
                target.push_back(tile);
            }
        }
        face.material = index;
        face.renderFlags = (face.renderFlags & ~explicitPropTile) | (index == 0 ? explicitPropTile : 0u);
    }
}
inline const PropModel* find_prop(const Project& p, const std::string& id) {
    for (const auto& model : p.models)
        if (model.id == id)
            return &model;
    return nullptr;
}
inline std::string prop_id(const Project& p) {
    for (int n = 1;; ++n) {
        auto id = "model-" + std::to_string(n);
        if (!find_prop(p, id))
            return id;
    }
}
inline void make_unique(Project& p, size_t index) {
    auto& instance = p.instances.at(index);
    auto original = find_prop(p, instance.model);
    if (!original)
        throw std::runtime_error("Replace the missing model first.");
    auto copy = *original;
    copy.id = prop_id(p);
    if (copy.name.size() <= 155)
        copy.name += " copy";
    p.models.push_back(std::move(copy));
    instance.model = p.models.back().id;
}
// Flatten only into a transient render/export mesh. Course face indices remain a stable prefix.
// Editor uses its orbit heading. The race renderer supplies each viewport orientation.
inline Mesh scene_mesh(const Project& p, bool preview = false, float cameraHeading = 0) {
    Mesh result = p.mesh;
    for (const auto& item : p.instances) {
        auto model = find_prop(p, item.model);
        if (!preview && model &&
            (model->romIndex != -1 || model->spriteIndex != -1 || model->original || !model->pendingEdits.empty()))
            throw std::runtime_error("Replace local ROM scenery with a portable model before exporting or sharing.");
        if (!model || model->mesh.faces.empty()) {
            if (preview)
                continue;
            throw std::runtime_error("Replace missing scenery model " + item.model + " before export.");
        }
        if (result.faces.size() + model->mesh.faces.size() > 24576 ||
            result.vertices.size() + model->mesh.vertices.size() > 200000) {
            if (preview)
                break;
            throw std::runtime_error("Scenery exceeds the course budget. Reduce copies or simplify the model.");
        }
        int base = int(result.vertices.size());
        auto rotate = [](float& a, float& b, float degrees) {
            const float radians = degrees * .01745329252f;
            float x = a * std::cos(radians) - b * std::sin(radians);
            b = a * std::sin(radians) + b * std::cos(radians);
            a = x;
        };
        bool outside = false;
        for (auto vertex : model->mesh.vertices) {
            auto& v = vertex.pos;
            v.x = (v.x - model->pivot.x) * item.scale.x;
            v.y = (v.y - model->pivot.y) * item.scale.y;
            v.z = (v.z - model->pivot.z) * item.scale.z;
            rotate(v.y, v.z, item.rotation.x);
            rotate(v.z, v.x, model->billboard ? (preview ? cameraHeading : 0.f) : item.rotation.y);
            rotate(v.x, v.y, item.rotation.z);
            v.x += item.pos.x;
            v.y += item.pos.y;
            v.z += item.pos.z;
            if (!std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.z) ||
                std::max({std::abs(v.x), std::abs(v.y), std::abs(v.z)}) > 32760) {
                if (!preview)
                    throw std::runtime_error("Move or resize scenery copy " +
                                             std::to_string(&item - p.instances.data() + 1) +
                                             " to fit within +/-32760 course units.");
                outside = true;
                break;
            }
            result.vertices.push_back(vertex);
        }
        if (outside) {
            result.vertices.resize(base);
            // Keep the picked face offsets aligned with the outliner for subsequent copies.
            break;
        }
        for (auto face : model->mesh.faces) {
            face.a += base;
            face.b += base;
            face.c += base;
            if (item.scale.x * item.scale.y * item.scale.z < 0)
                std::swap(face.b, face.c);
            if (item.material >= 0) {
                face.material = item.material;
                face.renderFlags &= ~localPropTexture;
            } else if (face.renderFlags & localPropTexture) {
                if (!preview)
                    throw std::runtime_error("Replace local ROM materials before exporting or sharing.");
            } else if (face.renderFlags & untexturedProp)
                face.material = -1;
            else if (face.material == 0 && !(face.renderFlags & explicitPropTile) &&
                     (result.vertices[face.a].color != 0xffffffffu || result.vertices[face.b].color != 0xffffffffu ||
                      result.vertices[face.c].color != 0xffffffffu))
                // A coloured primitive needs a white texture. The viewport already samples white for unbound tiles.
                face.material = -1;
            if (item.surface >= 0)
                face.surface = item.surface;
            if (model->billboard)
                face.surface = 255;
            result.faces.push_back(face);
        }
    }
    return result;
}
// Export only stable logical sprite references. No decoded or source
// artwork, paths or project caches enter this transient course palette.
inline void prepare_race_sprites(Project& compiled, std::vector<int>* ids = nullptr) {
    std::array<int, 193> slots{};
    slots.fill(-1);
    for (auto& model : compiled.models) {
        if (model.spriteIndex < 0 || !model.billboard || model.romIndex != -1 || model.original ||
            !model.pendingEdits.empty())
            continue;
        if (model.spriteIndex >= int(slots.size()))
            throw std::runtime_error("Choose a supported local billboard.");
        if (std::none_of(compiled.instances.begin(), compiled.instances.end(),
                         [&](const auto& i) { return i.model == model.id; }))
            continue;
        auto& slot = slots[model.spriteIndex];
        for (auto& face : model.mesh.faces)
            if (face.renderFlags & localPropTexture) {
                if (face.material != 0)
                    throw std::runtime_error("Choose an available sprite frame.");
                if (slot < 0) {
                    if (compiled.tiles.size() >= 255)
                        throw std::runtime_error("Free a course tile for the billboard reference.");
                    slot = int(compiled.tiles.size());
                    auto& fallback = compiled.tiles.emplace_back();
                    fallback.pixels.fill(0xffffffffu);
                    if (ids) {
                        ids->resize(compiled.tiles.size(), -1);
                        ids->back() = model.spriteIndex;
                    }
                }
                face.material = slot;
                face.renderFlags = (face.renderFlags & ~localPropTexture) | explicitPropTile;
            }
        model.spriteIndex = -1;
    }
}
// Only the compiled course gets a neutral tile. Never change road materials or project-owned artwork.
inline void bind_prop_colours(Project& compiled, size_t roadFaces) {
    int slot = -1;
    for (size_t i = roadFaces; i < compiled.mesh.faces.size(); ++i) {
        auto& f = compiled.mesh.faces[i];
        if (f.material != -1)
            continue;
        if (slot == -1) {
            auto& tiles = compiled.tiles;
            auto found = std::find_if(tiles.begin(), tiles.end(), [](const Tile& t) {
                return t.hdPath.empty() && t.sourceTexture.empty() && t.textureSides == TextureSides::Inherit &&
                       std::all_of(t.pixels.begin(), t.pixels.end(), [](auto pixel) { return pixel == 0xffffffffu; });
            });
            slot = int(found - tiles.begin());
            if (found == tiles.end()) {
                if (tiles.size() >= 255)
                    throw std::runtime_error(
                        "Scenery needs one white tile. Reuse a tile or assign a finish to the copies.");
                tiles.emplace_back().pixels.fill(0xffffffffu);
            }
        }
        f.material = slot;
    }
}
} // namespace dkr::track_lab
