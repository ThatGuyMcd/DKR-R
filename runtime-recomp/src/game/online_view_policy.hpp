#pragma once

#include "netplay/experimental_draw_events.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <span>
#include <string>

namespace dkr::runtime::online_view {
enum class Layout : unsigned { SplitScreen, MyRacer };
enum class Labels : unsigned { NameAndPosition, Position, Off };

// Collision resolution used to move the badge a whole line up or down
// whenever two racers straddled the edge of a label. Raise immediately,
// but allow two clear pictures before lowering. Never retain a position,
// name or portrait when the racer disappears.
struct BadgeLift {
    unsigned rows = 0;
    unsigned clear_frames = 0;
    bool visible = false;
    void next_picture() {
        if (!visible)
            *this = {};
        visible = false;
    }
    unsigned resolve(unsigned required) {
        visible = true;
        if (required >= rows || ++clear_frames >= 3) {
            rows = required;
            clear_frames = 0;
        }
        return rows;
    }
};
// Device preferences only. Never read by a guest adapter, input broker,
// checkpoint, mod identity or lobby rules serializer.
inline std::atomic<Layout> requested_layout{Layout::SplitScreen};
inline std::atomic<Labels> requested_labels{Labels::NameAndPosition};
inline std::atomic<unsigned> requested_label_size{100};
struct Session {
    std::array<std::string, 8> names;
    unsigned owner = 8, players = 0;
    // Names and cameras follow Settings slots. Account art and own-view
    // observations use the physical controller, even after a lead change.
    std::array<std::uint8_t, 8> ports{0, 1, 2, 3, 4, 5, 6, 7};
    unsigned slot_for_port(unsigned port) const {
        for (unsigned slot = 0; slot < players && slot < ports.size(); ++slot)
            if (ports[slot] == port)
                return slot;
        return unsigned(ports.size());
    }
    bool valid() const {
        return players >= 2 && players <= 8 && owner < players;
    }
    // The guest has four viewports. With 5 to 8 racers every peer draws its own
    // racer full screen (the local presentation pass); there is no split screen.
    bool own_view_only() const {
        return players > 4;
    }
};
struct Plan {
    bool eligible = false, focus = false;
    unsigned owner = 4, layout = 0;
    Labels labels = Labels::Off;
    unsigned label_size = 100;
    // The frame is already one full-screen view of `owner` (the local
    // presentation pass): racer labels only, no split-screen cropping.
    bool own_view = false;
    bool hub = false;
};
// The hub leader's portrait occupies the top right of the 320 x 240 HUD.
// Use the projected label's right edge, including its icon and visitor text.
// Do not pull a racer outside the top of the view back onto the screen.
constexpr float HubPortraitBottom = 56.F;
constexpr bool hits_hub_portrait(const Plan& plan, float right, float top, float original_bottom) {
    return plan.own_view && plan.hub && original_bottom > 0.F && right > 256.F && top < HubPortraitBottom;
}
// HudElement_LapText animates in absolute screen coordinates. Match the
// single-camera endpoints while retaining each word's distance to its stop.
// The 5th-8th cameras already own a single-player HUD.
inline constexpr int lap_stop(unsigned layout, unsigned owner, unsigned element, int stop) {
    if (!layout || layout > 3 || owner > layout)
        return stop;
    const bool right = owner & 1U;
    const bool pair = layout == 1;
    if (element == 29 && stop == (pair ? -31 : right ? 50 : -100))
        return -41; // FINAL
    if (element == 30) {
        if (stop == (pair ? -16 : right ? 60 : -90))
            return -21; // LAP 2
        if (stop == (pair ? 41 : right ? 100 : -50))
            return 51; // FINAL LAP
    }
    if (element == 31 && stop == (pair ? 27 : right ? 91 : -59))
        return 32; // 2
    return stop;
}
// The two Wrong Way sprites share a slide authored around the split column.
// After the ordinary widget transform their resting midpoint in the 320-wide
// HUD is 103 on the left and 208 on the right. Translate both parts together,
// without pinning a moving sprite or shifting the original split-screen view.
inline constexpr float wrong_way_offset(unsigned layout, unsigned owner) {
    if (layout < 2 || layout > 3 || owner > layout)
        return 0.F;
    const float midpoint = (owner & 1U) ? 208.F : 103.F;
    return 160.F - midpoint;
}
inline constexpr float wrong_way_offset(const Plan& p) {
    return p.eligible && p.focus && !p.own_view ? wrong_way_offset(p.layout, p.owner) : 0.F;
}
inline Plan plan(const Session& session, std::span<const dkr_owned_draw_event> events) {
    Plan p;
    if (!session.valid())
        return p;
    unsigned mask = 0, seen = 0, layout = 0;
    bool shared = false;
    for (const auto& e : events) {
        if (e.kind == DKR_OWNED_ONLINE_SHARED)
            shared = true;
        if (e.kind != DKR_OWNED_ONLINE_VIEW)
            continue;
        if (!dkr_owned_draw_event_valid(&e) || e.parameters[0] < 1 || e.parameters[0] > 3 || e.parameters[1] != 0 ||
            (e.parameters[2] != 0 && e.parameters[2] != 3) || e.parameters[3] != 0 ||
            e.parameters[4] != session.players)
            return p;
        if (layout && layout != e.parameters[0])
            return p;
        layout = e.parameters[0];
        if (e.token < session.players) {
            if (mask & (1U << e.token))
                return p;
            mask |= 1U << e.token;
            ++seen;
        } else if (session.players != 3 || e.token != 3)
            return p; // Original T.T. camera.
    }
    if (!shared || seen != session.players || mask != ((1U << session.players) - 1) || layout != (session.players - 1))
        return p;
    p.eligible = true;
    p.owner = session.owner;
    p.layout = layout;
    p.focus = requested_layout.load(std::memory_order_relaxed) == Layout::MyRacer;
    p.labels = requested_labels.load(std::memory_order_relaxed);
    p.label_size = std::clamp(requested_label_size.load(std::memory_order_relaxed), 75U, 150U);
    return p;
}
// Racer labels of a local presentation pass frame. The viewer comes from the
// frame itself, not from the session: a spectator can change target while an
// older picture is still being shown.
inline Plan own_view_plan(const Session& session, std::span<const dkr_owned_draw_event> events) {
    if (!session.valid())
        return {};
    unsigned views = 0, viewer = 0, seen = 0;
    bool hub = false;
    for (const auto& e : events) {
        if (e.kind == DKR_OWNED_ONLINE_VIEW) {
            // One in-race viewport, no menu, cutscene or framed results.
            if (!dkr_owned_draw_event_valid(&e) || e.token || e.parameters[0] || e.parameters[1] || e.parameters[3] ||
                views++)
                return {};
            hub = e.parameters[2] == 5;
        } else if (e.kind == DKR_OWNED_ONLINE_RACER) {
            if (!dkr_owned_draw_event_valid(&e) || !e.parameters[6] || (viewer && viewer != e.parameters[6]) ||
                (seen & (1U << e.parameters[0])))
                return {};
            viewer = e.parameters[6];
            seen |= 1U << e.parameters[0];
        }
    }
    if (views != 1 || !viewer)
        return {};
    const auto slot = session.slot_for_port(viewer - 1);
    if (slot >= session.players)
        return {};
    Plan p;
    p.eligible = p.own_view = true;
    p.owner = slot;
    p.hub = hub;
    p.labels = requested_labels.load(std::memory_order_relaxed);
    if (hub && p.labels == Labels::Position)
        p.labels = Labels::Off; // Hubs have no race position.
    p.label_size = std::clamp(requested_label_size.load(std::memory_order_relaxed), 75U, 150U);
    return p;
}
} // namespace dkr::runtime::online_view
