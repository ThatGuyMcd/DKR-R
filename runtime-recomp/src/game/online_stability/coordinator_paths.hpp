#pragma once
#include <algorithm>
#include <array>
#include <cstdint>

namespace dkr::online_stability {
// Estimate the longest sender -> coordinator -> receiver path. A racer
// never sends to itself. For player hosts keep the conservative longest
// round trip. Both paths discount spikes only after five samples.
class CoordinatorPaths {
    unsigned longest_ = 0, second_ = 0;

  public:
    void include(std::array<std::uint16_t, 16> samples, unsigned count) {
        count = std::min(count, unsigned(samples.size()));
        if (!count)
            return;
        std::sort(samples.begin(), samples.begin() + count);
        const unsigned rtt = samples[count - 1 - count / 5];
        second_ = std::max(second_, std::min(longest_, rtt));
        longest_ = std::max(longest_, rtt);
    }
    unsigned longest_ms() const {
        return longest_;
    }
    unsigned estimate_ms() const {
        return second_ ? (longest_ + second_ + 1) / 2 : longest_;
    }
};
} // namespace dkr::online_stability
