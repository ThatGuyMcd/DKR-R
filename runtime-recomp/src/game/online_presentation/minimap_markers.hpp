#pragma once

#include "netplay/experimental_presentation.hpp"
#include "online_view_policy.hpp"
#include <cstdint>
#include <memory>
#include <optional>
#include <span>

namespace dkr::runtime::online_presentation {

// Local observations of the general HUD pass. Offsets are bytes in the retained
// picture, [begin, end). The HUD producer must identify individual unbatched
// draws, including the canonical racing port after any camera swap. Neither
// draw order, the HUD owner nor a world label identifies a minimap marker.
struct MinimapMarker {
    std::uint32_t begin, end;
    unsigned port;
    std::optional<unsigned> stock_character; // Empty for custom or unresolved racers.
};

struct MinimapPass {
    std::weak_ptr<const netplay::experimental::RenderSnapshot> picture;
    std::uint64_t roster_generation;
    unsigned viewer; // Camera target only. A spectator has no local racing port.
    std::uint32_t begin, end;
    std::span<const MinimapMarker> markers; // Owned by the caller for the duration of the visit.
};

// Borrow observations for one synchronous decode. Validate the complete pass
// before exposing any marker. A rejected pass leaves all native draws alone.
// This check does not replace the renderer's final submission gate.
template <class Visit>
void visit_stock_markers(const netplay::experimental::PresentationMailbox& mailbox,
                         const std::shared_ptr<const netplay::experimental::RenderSnapshot>& picture,
                         const online_view::Session& session, std::uint64_t roster_generation, const MinimapPass& pass,
                         Visit&& visit) {
    // A nested local list may sit outside the root list. Only guest command RAM is eligible.
    constexpr unsigned command_bytes = 8U * 1024 * 1024;
    if (!picture || pass.picture.lock() != picture || picture->descriptor().black || !session.valid() ||
        session.players < 4 || pass.markers.size() != session.players || pass.viewer != session.owner ||
        !roster_generation || pass.roster_generation != roster_generation || ((pass.begin | pass.end) & 7U) ||
        pass.begin >= pass.end || pass.end > command_bytes)
        return;

    const auto events = picture->draw_events();
    for (const auto& event : events)
        if (event.kind == DKR_OWNED_ONLINE_VIEW && event.parameters[2] != 0)
            return; // Ordinary races only.
    // A local presentation pass can still have a shared HUD suffix.
    auto view = online_view::plan(session, events);
    if (!view.eligible)
        view = online_view::own_view_plan(session, events);
    if (!view.eligible || view.owner != pass.viewer)
        return;

    unsigned seen = 0;
    auto next = pass.begin;
    for (const auto& marker : pass.markers) {
        if (marker.port >= session.players || (seen & (1U << marker.port)) ||
            (marker.stock_character && *marker.stock_character >= 10) || ((marker.begin | marker.end) & 7U) ||
            marker.begin < next || marker.begin >= marker.end || marker.end > pass.end)
            return;
        seen |= 1U << marker.port;
        next = marker.end;
    }
    if (!mailbox.is_current(picture))
        return;
    for (const auto& marker : pass.markers)
        if (marker.stock_character)
            visit(marker);
}
} // namespace dkr::runtime::online_presentation
