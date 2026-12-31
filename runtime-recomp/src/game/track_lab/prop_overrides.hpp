#pragma once

#include "project.hpp"
#include <json/json.hpp>
#include <algorithm>
#include <cmath>
#include <map>
#include <stdexcept>

namespace dkr::track_lab {
namespace prop_overrides {
using Json = nlohmann::json;
inline void check(bool ok) {
    if (!ok)
        throw std::runtime_error(
            "The local model edits do not match this ROM. Relink the original model or remove the copy.");
}
inline int integer(const Json& n, int lo, int hi) {
    check(n.is_number_integer() && n.get<double>() >= lo && n.get<double>() <= hi);
    return n.get<int>();
}
inline uint32_t mask(const Json& n) {
    check(n.is_number_integer() && n.get<double>() >= 0 && n.get<double>() <= UINT32_MAX);
    return n.get<uint32_t>();
}
inline double change(const Json& n) {
    check(n.is_number() && std::abs(n.get<double>()) < 2000000);
    return n.get<double>();
}
// Verify the sparse layout even when the user's stock bank is offline.
// Only numeric operations are admitted, so unrecognised fields, paths and
// attachments cannot be carried through a round trip as pending data.
inline void validate(const Json& patch, size_t tiles) {
    check(patch.is_object() && patch.size() == 4);
    const auto nv = integer(patch.at("vertexCount"), 1, 200000);
    const auto nf = integer(patch.at("faceCount"), 1, 100000);
    auto rows = [&](const char* name, int count, bool face) {
        auto& values = patch.at(name);
        check(values.is_array() && values.size() <= size_t(count));
        int previous = -1;
        for (const auto& row : values) {
            check(row.is_array() && (row.size() == 7 || (face && row.size() == 2)));
            previous = integer(row.at(0), previous + 1, count - 1);
            if (row.size() == 2) {
                integer(row.at(1), 0, 99999);
                continue;
            }
            if (face) {
                for (int i = 1; i <= 3; ++i)
                    integer(row.at(i), -200000, 200000);
                // Store the stock-vs-course slot discriminator directly, even
                // when the original flags are unavailable for offline validation.
                integer(row.at(4), 0, (mask(row.at(6)) & localPropTexture) ? 255 : int(tiles) - 1);
                integer(row.at(5), 0, 255);
            } else {
                for (int i = 1; i <= 5; ++i)
                    change(row.at(i));
            }
            mask(row.at(6));
        }
    };
    rows("vertexChanges", nv, false);
    rows("faceChanges", nf, true);
}
// Model operations preserve the initial vertex slots. New slots use a
// deterministic stock anchor, so additions are always relative displacements.
inline Json encode(const PropModel& model) {
    if (!model.original) {
        check(model.mesh.vertices.empty() && model.mesh.faces.empty());
        return model.pendingEdits.empty() ? Json{} : Json::parse(model.pendingEdits);
    }
    const auto& src = *model.original;
    const auto& mesh = model.mesh;
    check(!src.vertices.empty() && !src.faces.empty() && mesh.vertices.size() <= 200000 && mesh.faces.size() <= 100000);
    Json vertices = Json::array(), faces = Json::array();
    for (size_t i = 0; i < mesh.vertices.size(); ++i) {
        auto& v = mesh.vertices[i];
        auto& old = src.vertices[i % src.vertices.size()];
        if (i < src.vertices.size() && v.pos.x == old.pos.x && v.pos.y == old.pos.y && v.pos.z == old.pos.z &&
            v.u == old.u && v.v == old.v && v.color == old.color)
            continue;
        vertices.push_back({i, double(v.pos.x) - old.pos.x, double(v.pos.y) - old.pos.y, double(v.pos.z) - old.pos.z,
                            double(v.u) - old.u, double(v.v) - old.v, v.color ^ old.color});
    }
    // A deletion can shift thousands of untouched triangles. Identify each
    // survivor by its source slot, preserving its original corner data locally.
    std::map<std::array<int, 6>, int> originals;
    auto key = [](const Face& f) { return std::array{f.a, f.b, f.c, f.material, f.surface, int(f.renderFlags)}; };
    for (int i = 0; i < int(src.faces.size()); ++i)
        originals.emplace(key(src.faces[i]), i);
    for (size_t i = 0; i < mesh.faces.size(); ++i) {
        auto& f = mesh.faces[i];
        auto& old = src.faces[i % src.faces.size()];
        if (i < src.faces.size() && key(f) == key(old))
            continue;
        if (auto it = originals.find(key(f)); it != originals.end()) {
            faces.push_back({i, it->second});
            continue;
        }
        check(std::min({f.a, f.b, f.c}) >= 0 && std::max({f.a, f.b, f.c}) < int(mesh.vertices.size()));
        // rom_preview supplies only positions and indices. Finish and
        // collision fields are authored locally, never stock textures.
        const auto flags = f.renderFlags ^ (old.renderFlags & ~localPropTexture);
        faces.push_back({i, f.a - old.a, f.b - old.b, f.c - old.c, f.material, f.surface, flags});
    }
    if (vertices.empty() && faces.empty() && mesh.vertices.size() == src.vertices.size() &&
        mesh.faces.size() == src.faces.size())
        return {};
    return {{"vertexCount", mesh.vertices.size()},
            {"faceCount", mesh.faces.size()},
            {"vertexChanges", std::move(vertices)},
            {"faceChanges", std::move(faces)}};
}
} // namespace prop_overrides

inline void resolve_override(PropModel& model, std::shared_ptr<const Mesh> source, size_t tiles) {
    using namespace prop_overrides;
    check(model.romIndex >= 0 && model.romIndex < 390 && model.spriteIndex == -1 && source &&
          !source->vertices.empty() && !source->faces.empty() && source->vertices.size() <= 200000 &&
          source->faces.size() <= 100000);
    Mesh edited = *source;
    if (!model.pendingEdits.empty()) {
        auto patch = Json::parse(model.pendingEdits);
        validate(patch, tiles);
        edited.vertices.resize(patch.at("vertexCount").get<size_t>());
        edited.faces.resize(patch.at("faceCount").get<size_t>());
        size_t vertexEnd = source->vertices.size(), faceEnd = source->faces.size();
        for (const auto& row : patch.at("vertexChanges")) {
            auto id = row.at(0).get<size_t>();
            check(id <= vertexEnd);
            if (id == vertexEnd)
                ++vertexEnd;
            auto& v = edited.vertices[id];
            v = source->vertices[id % source->vertices.size()];
            v.pos.x = float(v.pos.x + change(row.at(1)));
            v.pos.y = float(v.pos.y + change(row.at(2)));
            v.pos.z = float(v.pos.z + change(row.at(3)));
            v.u = float(v.u + change(row.at(4)));
            v.v = float(v.v + change(row.at(5)));
            v.color ^= mask(row.at(6));
        }
        for (const auto& row : patch.at("faceChanges")) {
            auto id = row.at(0).get<size_t>();
            check(id <= faceEnd);
            if (id == faceEnd)
                ++faceEnd;
            auto& f = edited.faces[id];
            if (row.size() == 2) {
                f = source->faces.at(row.at(1).get<size_t>());
                continue;
            }
            f = source->faces[id % source->faces.size()];
            f.a += row.at(1).get<int>();
            f.b += row.at(2).get<int>();
            f.c += row.at(3).get<int>();
            f.material = row.at(4).get<int>();
            f.surface = row.at(5).get<int>();
            f.renderFlags = (f.renderFlags & ~localPropTexture) ^ mask(row.at(6));
        }
        check(vertexEnd >= edited.vertices.size() && faceEnd >= edited.faces.size());
    }
    for (auto& v : edited.vertices)
        check(std::hypot(v.pos.x, v.pos.y, v.pos.z) < 150000 && std::abs(v.u) < 1e6f && std::abs(v.v) < 1e6f);
    for (auto& f : edited.faces)
        check(std::min({f.a, f.b, f.c, f.material, f.surface}) >= 0 &&
              size_t(std::max({f.a, f.b, f.c})) < edited.vertices.size() &&
              size_t(f.material) < ((f.renderFlags & localPropTexture) ? 256 : tiles) &&
              (f.surface <= 18 || f.surface == 255));
    model.mesh = std::move(edited);
    model.original = std::move(source);
    model.pendingEdits.clear();
}
} // namespace dkr::track_lab
