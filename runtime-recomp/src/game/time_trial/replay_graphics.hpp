#pragma once

#include "../display_settings/policy.hpp"
#include "../runtime_enhancements.hpp"

#include <array>
#include <cmath>
#include <optional>

namespace dkr::runtime::time_trial::graphics {
namespace enh = dkr::runtime::enhancements;

// Never apply a file's GPU options to the host. Only the guest-visible scene
// calculations are frozen for the lifetime of a recorded or replayed run.
struct Snapshot {
    int version;
    int width;
    int height;
    int aspect;
    int renderHeight;
    int downsample;
    int modern;
    int fov;
    int distance;
    int guard;
    int retention;
    int keepHub;
    int keepTrack;
    int keepMinigame;
    int animated;
    int billboard;
    int water;
    int extendedCull;
    int maxDetail;
    int anisotropy;
    int textureLod;
    int mipmaps;

    float view_aspect() const {
        dkr::display::Settings settings;
        settings.aspect = static_cast<dkr::display::Aspect>(aspect);
        return static_cast<float>(dkr::display::ratio(settings, width, height));
    }
};

struct Field {
    const char* name;
    int Snapshot::*member;
    int low, high;
};

inline constexpr Field fields[] = {
    {"version", &Snapshot::version, 1, 1},
    {"width", &Snapshot::width, 1, 65535},
    {"height", &Snapshot::height, 1, 65535},
    {"aspect", &Snapshot::aspect, 0, 8},
    {"renderHeight", &Snapshot::renderHeight, -1, 4320},
    {"downsample", &Snapshot::downsample, 1, 8},
    {"modern", &Snapshot::modern, 0, 1},
    {"fov", &Snapshot::fov, -20, 20},
    {"distance", &Snapshot::distance, 1, 8},
    {"guard", &Snapshot::guard, 0, 20},
    {"retention", &Snapshot::retention, 0, 3},
    {"keepHub", &Snapshot::keepHub, 0, 1},
    {"keepTrack", &Snapshot::keepTrack, 0, 1},
    {"keepMinigame", &Snapshot::keepMinigame, 0, 1},
    {"animated", &Snapshot::animated, 1, 4},
    {"billboard", &Snapshot::billboard, 1, 4},
    {"water", &Snapshot::water, 1, 5},
    {"extendedCull", &Snapshot::extendedCull, 0, 1},
    {"maxDetail", &Snapshot::maxDetail, 0, 1},
    {"anisotropy", &Snapshot::anisotropy, 1, 16},
    {"textureLod", &Snapshot::textureLod, -200, 200},
    {"mipmaps", &Snapshot::mipmaps, 0, 1},
};

template <typename Json> std::optional<Snapshot> decode(const Json& object) {
    if (!object.is_object() || object.size() != std::size(fields))
        return {};
    Snapshot s{};
    for (const auto& field : fields) {
        const auto it = object.find(field.name);
        if (it == object.end() || !it->is_number_integer())
            return {};
        const auto number = it->template get<double>();
        if (number < field.low || number > field.high)
            return {};
        s.*field.member = static_cast<int>(number);
    }
    if ((s.renderHeight > 0 && s.renderHeight < 240) || (s.anisotropy & (s.anisotropy - 1)))
        return {};
    return s;
}

template <typename Json> Json encode(const Snapshot& s) {
    Json object;
    for (const auto& field : fields)
        object[field.name] = s.*field.member;
    return object;
}

inline Snapshot capture(int width, int height) {
    const auto display = dkr::display::published.load();
    return {
        1,
        width,
        height,
        int(display->aspect),
        display->height,
        display->legacy_downsample,
        int(enh::presentation_profile()),
        enh::fov_offset(),
        enh::view_distance_multiplier(),
        enh::frustum_guard_percent(),
        int(enh::scenery_retention_mode()),
        enh::keep_hub_scenery_requested(),
        enh::keep_track_scenery_requested(),
        enh::keep_minigame_scenery_requested(),
        enh::animated_scenery_distance_multiplier(),
        enh::billboard_effect_distance_multiplier(),
        enh::water_lava_detail_multiplier(),
        enh::extended_culling_requested(),
        enh::maximum_detail_requested(),
        enh::anisotropy_level(),
        enh::texture_lod_bias_hundredths(),
        enh::generated_mipmaps_requested(),
    };
}

// Set before guest startup and cleared after guest shutdown. The renderer,
// menus and settings writer always use the host's unmodified preferences.
inline std::optional<Snapshot> bound;

inline enh::PresentationProfile presentation_profile() {
    return bound ? static_cast<enh::PresentationProfile>(bound->modern) : enh::presentation_profile();
}
inline int fov_offset() {
    return bound ? static_cast<int>(bound->fov) : enh::fov_offset();
}
inline int view_distance_multiplier() {
    return bound ? static_cast<int>(bound->distance) : enh::view_distance_multiplier();
}
inline int frustum_guard_percent() {
    return bound ? static_cast<int>(bound->guard) : enh::frustum_guard_percent();
}
inline enh::SceneryRetentionMode scenery_retention_mode() {
    return bound ? static_cast<enh::SceneryRetentionMode>(bound->retention) : enh::scenery_retention_mode();
}
inline bool keep_hub_scenery_requested() {
    return bound ? static_cast<bool>(bound->keepHub) : enh::keep_hub_scenery_requested();
}
inline bool keep_track_scenery_requested() {
    return bound ? static_cast<bool>(bound->keepTrack) : enh::keep_track_scenery_requested();
}
inline bool keep_minigame_scenery_requested() {
    return bound ? static_cast<bool>(bound->keepMinigame) : enh::keep_minigame_scenery_requested();
}
inline int animated_scenery_distance_multiplier() {
    return bound ? static_cast<int>(bound->animated) : enh::animated_scenery_distance_multiplier();
}
inline int billboard_effect_distance_multiplier() {
    return bound ? static_cast<int>(bound->billboard) : enh::billboard_effect_distance_multiplier();
}
inline int water_lava_detail_multiplier() {
    return bound ? static_cast<int>(bound->water) : enh::water_lava_detail_multiplier();
}
inline bool maximum_detail_enabled() {
    return bound ? bound->modern && bound->maxDetail : enh::maximum_detail_enabled();
}
inline bool extended_culling_enabled() {
    return bound ? bound->modern && bound->extendedCull : enh::extended_culling_enabled();
}
inline bool fit_to_window_enabled() {
    return bound ? std::abs(bound->view_aspect() - 4.0F / 3.0F) > 0.000001F : enh::fit_to_window_enabled();
}
} // namespace dkr::runtime::time_trial::graphics
