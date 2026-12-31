#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <algorithm>

namespace dkr::track_lab::race_sign {
// Course batches end in two unindexed, coincident vertices. Their colours
// identify this version and their position is the object's world pivot.
// The ordinary triangle indices and UVs remain usable on older clients.
inline constexpr std::uint32_t tagA = 0x544c42ffu, tagB = 0x014341ffu;
using Anchor = std::array<int, 3>;
struct Frame {
    using Axis = std::array<float, 3>;
    Axis right, up, front;
    static bool unit(Axis& v) {
        float n = std::hypot(v[0], v[1], v[2]);
        if (!std::isfinite(n) || n < 1e-6f)
            return false;
        for (auto& x : v)
            x /= n;
        return true;
    }
    static Axis cross(const Axis& a, const Axis& b) {
        return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
    }
    // DKR uses row vectors. Clip W grows along camera forward. The
    // vertical projection column also carries lens offsets parallel to W.
    template <class M> bool from_view(const M& m) {
        for (int i = 0; i < 3; ++i) {
            front[i] = -float(m[i][3]);
            up[i] = float(m[i][1]);
        }
        if (!unit(front))
            return false;
        right = cross(up, front);
        if (!unit(right))
            return false;
        up = cross(front, right);
        return unit(up);
    }
    Anchor turn(Anchor p, Anchor pivot) const {
        Anchor out{};
        for (int i = 0; i < 3; ++i) {
            float value =
                pivot[i] + (p[0] - pivot[0]) * right[i] + (p[1] - pivot[1]) * up[i] + (p[2] - pivot[2]) * front[i];
            out[i] = int(std::lround(std::clamp(value, -32768.f, 32767.f)));
        }
        return out;
    }
};
} // namespace dkr::track_lab::race_sign
