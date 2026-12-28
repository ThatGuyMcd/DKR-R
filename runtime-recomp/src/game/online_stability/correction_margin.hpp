#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>

namespace dkr::online_stability {
// Cost and lateness must coincide on the same recipient. A single
// underpowered machine cannot increase every driver's delay in a group.
struct CorrectionMargin {
    unsigned count = 0, late = 0, costly = 0, replay_busy = 0;
    std::array<unsigned, 7> paths{};

    constexpr void observe(unsigned samples, unsigned depth, unsigned replay, unsigned interval, unsigned blocked,
                           unsigned age, unsigned rtt) {
        if (count == paths.size() || samples < 4 || interval < 200000 || interval > 1500000 || age >= 1200 ||
            rtt > 300)
            return;
        paths[count++] = rtt;
        late += depth != 0;
        replay_busy += replay >= interval / 8;
        costly += depth != 0 && (replay >= interval / 8 || blocked >= 17);
    }

    constexpr std::optional<unsigned> adjust(std::optional<unsigned> proposal, unsigned current, unsigned rtt,
                                              unsigned racers, unsigned window, bool ready, bool playing_host,
                                              bool source_is_host) const {
        // A round trip longer than the entire prediction window can look
        // quiet while reports are in flight. In a full player-hosted race
        // hold existing lead during that spike. Do not raise it, prevent
        // recovery above the normal five-frame cap or affect manual timing.
        if (ready && playing_host && racers == 8 && window >= 12 && current <= 5 && proposal &&
            *proposal < current && std::uint64_t(rtt) * 30 > std::uint64_t(window) * 1000)
            return std::nullopt;
        if (!ready || racers < 2 || racers > 8 || window < 6 || count < racers / 2 || rtt > 260 ||
            proposal.value_or(current) > current)
            return proposal;
        auto sorted = paths;
        std::sort(sorted.begin(), sorted.end());
        const auto typical = sorted[sorted.size() - 1 - count / 2];
        // A playing host has a single outbound leg. Other drivers send
        // through the authority. Zero is also the local authority's RTT.
        const auto path_ms = source_is_host ? typical / 2 : (rtt + typical) / 2;
        if (path_ms < 45 || path_ms > 210 || (!source_is_host && !rtt))
            return proposal;
        const unsigned needed = racers > 2 ? 2U : 1U;
        const unsigned cap = playing_host ? 5U : 4U;
        const unsigned reserve = std::min(cap, 1U + (path_ms * 30U + 999U) / 1000U);
        if (current > reserve)
            return proposal;
        if (current < reserve && costly >= needed && late >= (count + 1) / 2)
            return current + 1;
        // A playing host relays every input while simulating. Dropping
        // lead as soon as a route recovers, while most receivers are
        // still correcting, starts another expensive round of rollbacks.
        // Inhibit reductions only. Raising lead still requires direct
        // evidence for this owner on multiple independent receivers.
        const bool group_busy = playing_host && racers >= 4 && replay_busy > count / 2;
        if (proposal && *proposal < current && (late >= needed || group_busy))
            return std::nullopt;
        return proposal;
    }
};
} // namespace dkr::online_stability
