#pragma once

#include <cstddef>

namespace dkr::online_stability {
// Look only at the work eligible for this pump. An idle viewer on the roster
// or repeated chunks for one destination must not raise the shared budget.
inline constexpr unsigned checkpoint_batch = 8;
template <class Queue, class Eligible> bool parallel_viewer_checkpoints(const Queue& queue, Eligible eligible) {
    if (queue.size() < 2 || !eligible(queue.front()))
        return false;
    for (unsigned i = 1; i < checkpoint_batch && i < queue.size(); ++i)
        if (queue[i].target != queue.front().target && eligible(queue[i]))
            return true;
    return false;
}

// Bytes/ms for the entire party. Two 4.1 MB baselines exceed the seven-second
// Trophy intermission at 1024. Use one bounded spare tier, independent of the
// number of additional viewers. The 16 KiB burst and live lane priority stay.
constexpr std::size_t viewer_checkpoint_rate(bool running, bool viewer, bool pressure, bool urgent,
                                             std::size_t checkpoint_bytes, bool parallel = false) {
    if (!running)
        return 4096;
    if (!viewer || pressure || urgent || checkpoint_bytes >= 32 * 1024)
        return 256;
    return parallel ? 1792 : 1024;
}
} // namespace dkr::online_stability
