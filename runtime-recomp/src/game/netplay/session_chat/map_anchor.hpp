#pragma once

#include <mutex>

namespace dkr::faces {
// Renderer-owned translation, in the same 320 x 240 units as the native
// marker. The UI can read a different frame, but never half an (x, y) pair.
struct MapAnchor {
    float x = 0, y = 0;
};
inline std::mutex map_anchor_lock;
inline MapAnchor shared_map_anchor;
inline void set_map_anchor(MapAnchor value) {
    std::scoped_lock lock(map_anchor_lock);
    shared_map_anchor = value;
}
inline MapAnchor map_anchor() {
    std::scoped_lock lock(map_anchor_lock);
    return shared_map_anchor;
}
} // namespace dkr::faces
