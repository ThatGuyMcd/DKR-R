#pragma once

#include "workshop.hpp"
#include "repair.hpp"
#include <algorithm>
#include <memory>

namespace dkr::track_lab {
// Build the preview from a disposable copy. The editor only commits that exact
// snapshot if the document revision still matches and the user accepts it.
struct FixPreview {
    std::unique_ptr<Project> candidate;
    std::vector<std::string> changes;
    int blockers{}, warnings{};
    std::uint64_t revision{};
};

namespace fix_detail {
inline bool same_position(Vec3 a, Vec3 b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

inline int repeated_gates(Project& p) {
    if (!uses_gates(p) || p.samples.size() <= 4 || std::any_of(p.objects.begin(), p.objects.end(), [](const Object& o) {
            return o.type == "checkpoint" || o.type == "loop_in" || o.type == "loop_out";
        }))
        return 0;
    auto equal = [](const Point& a, const Point& b) {
        return same_position(a.pos, b.pos) && a.width == b.width && a.bank == b.bank && a.surface == b.surface &&
               a.laneOffset == b.laneOffset;
    };
    auto line = p.samples;
    line.erase(std::unique(line.begin(), line.end(), equal), line.end());
    if (line.size() > 1 && equal(line.front(), line.back()))
        line.pop_back();
    if (line.size() < 4)
        return 0;
    int removed = int(p.samples.size() - line.size());
    if (removed)
        p.samples = std::move(line);
    return removed;
}

inline int assign_grid(Project& p) {
    int slots = start_slots(p);
    std::array<bool, 8> used{};
    std::vector<Object*> extra;
    int count = 0;
    for (auto& o : p.objects) {
        if (o.type != "start")
            continue;
        ++count;
        if (o.value < 0 || o.value >= slots || used[o.value])
            extra.push_back(&o);
        else
            used[o.value] = true;
    }
    if (count != slots)
        return 0;
    int n = 0;
    for (int i = 0; i < slots; ++i)
        if (!used[i])
            extra.at(n++)->value = i;
    return n;
}

// A known pickup location is only safe on the matching arena floor. A custom
// bridge, overhang or displaced nest must never inherit a guessed position.
inline bool restore_balloon(Project& p) {
    if (p.mode != "eggs" || p.objects.size() >= 512 ||
        std::any_of(p.objects.begin(), p.objects.end(), [](const Object& o) { return o.type == "balloon"; }))
        return false;
    const auto ref = starter(4, "nest-reference");
    if (!std::equal(p.mesh.vertices.begin(), p.mesh.vertices.end(), ref.mesh.vertices.begin(), ref.mesh.vertices.end(),
                    [](const Vertex& a, const Vertex& b) { return same_position(a.pos, b.pos); }) ||
        !std::equal(p.mesh.faces.begin(), p.mesh.faces.end(), ref.mesh.faces.begin(), ref.mesh.faces.end(),
                    [](const Face& a, const Face& b) {
                        return a.a == b.a && a.b == b.b && a.c == b.c && a.surface == b.surface &&
                               a.renderFlags == b.renderFlags;
                    }))
        return false;
    for (const auto& slot : ref.objects) {
        if (slot.type != "balloon")
            continue;
        auto close = [&](Vec3 pos) {
            auto d = sub(pos, slot.pos);
            return d.x * d.x + d.z * d.z < 300.f * 300.f;
        };
        if (std::any_of(p.objects.begin(), p.objects.end(), [&](const Object& o) { return close(o.pos); }))
            continue;
        bool clear = true;
        for (int i = 0; i < 4 && !p.samples.empty(); ++i)
            if (close(p.samples[i * p.samples.size() / 4].pos))
                clear = false;
        if (clear) {
            p.objects.push_back(slot);
            return true;
        }
    }
    return false;
}
} // namespace fix_detail

struct FixSelection {
    bool collision{true}, raceLine{true}, checkpoints{true}, starts{true}, course{true};
};

inline FixPreview preview_fixes(const Project& source, std::uint64_t revision = 0, FixSelection selected = {}) {
    FixPreview out;
    out.revision = revision;
    auto copy = std::make_unique<Project>(source);
    auto& p = *copy;
    auto count = [&](const std::string& what, int n) {
        if (n)
            out.changes.push_back(what + " (" + std::to_string(n) + ")");
    };
    if (selected.course && p.name.empty() && valid_slug(p.id)) {
        p.name = p.id;
        out.changes.push_back("Use the course ID as its name");
    }
    if (selected.course && (p.laps < 1 || p.laps > 5)) {
        p.laps = std::clamp(p.laps, 1, 5);
        out.changes.push_back("Set lap count to " + std::to_string(p.laps));
    }
    if (p.sourceStructure.empty() && p.sourceCollectables.empty()) {
        if (selected.raceLine && uses_gates(p) &&
            std::none_of(p.objects.begin(), p.objects.end(), [](const Object& o) {
                return o.type == "checkpoint" || o.type == "loop_in" || o.type == "loop_out";
            })) {
            // Match the exporter. Never move a gate or resample the route here.
            int adjusted = 0;
            for (auto& point : p.samples) {
                if (!std::isfinite(point.width) || point.width <= 0 || !std::isfinite(point.laneOffset))
                    continue;
                const auto limit = std::clamp(point.width, 120.f, 2200.f) * .25f;
                const auto lane = std::clamp(point.laneOffset, -limit, limit);
                if (lane != point.laneOffset) {
                    point.laneOffset = lane;
                    ++adjusted;
                }
            }
            count("Bring racing lines within lane limits", adjusted);
        }
        if (selected.checkpoints)
            count("Remove repeated gates", fix_detail::repeated_gates(p));
        if (selected.starts)
            count("Assign unused start slots", fix_detail::assign_grid(p));
        if (selected.course && fix_detail::restore_balloon(p))
            out.changes.push_back("Restore one Nest Gardens balloon");
    }
    if (selected.collision) {
        auto mesh = repair_geometry(p);
        count("Remove collapsed faces", mesh.collapsed);
        count("Remove duplicate faces", mesh.duplicates);
        count("Improve thin triangle pairs", mesh.flippedPairs);
        if (mesh.collapsed || mesh.duplicates || mesh.flippedPairs)
            p.customMesh = true;
    }
    if (!out.changes.empty()) {
        for (const auto& issue : inspect(p))
            ++(issue.blocking ? out.blockers : out.warnings);
        out.candidate = std::move(copy);
    }
    return out;
}
} // namespace dkr::track_lab
