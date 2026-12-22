#pragma once
#include "party_link.hpp"
#include "owned_observer.hpp"
#include "owned_game.hpp"
#include "online_stability/party_pacing.hpp"
#include "online_stability/peer_clock.hpp"
#include "online_stability/start_progress.hpp"
#include <functional>

namespace dkr::runtime::spectators {
// All gameplay calls and all protocol decisions live on the simulation owner.
// Transport/UI threads exchange only bounded messages and copied lobby views.
class PartyRuntime final {
  public:
    using Clock = std::chrono::steady_clock;
    PartyRuntime(const void* link, net::experimental::OwnedGame& world,
                 net::experimental::PresentationMailbox& presentation, net::LaunchDescriptor launch, HashState hash);
    ~PartyRuntime();
    bool begin(std::string& error);
    // Cross-check confirmed-state hashes with the other racers (state_cross_check.hpp).
    void enable_state_check(bool enabled);
    // Wall-clock pacing is opt-in. Callers driving a supplied timeline
    // must be independent of worker load and the operating system clock.
    void use_live_clock(std::function<net::PackedInput()> sample = {});
    bool pulse(Clock::time_point now, net::PackedInput input, std::string& error);
    bool watching() const;
    unsigned local_port() const;
    Cursor next() const;
    std::uint32_t confirmed() const;
    net::experimental::Statistics statistics() const;
    std::string status() const;
    dkr::online_stability::StartProgress start_progress() const;
    bool replay_ready() const;
    bool forward_due() const;
    dkr::online_stability::Pause pause_reason() const;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace dkr::runtime::spectators
