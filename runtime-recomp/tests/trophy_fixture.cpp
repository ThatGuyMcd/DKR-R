// Private loopback qualification executable only. No production target links
// this file. The real self-test still admits every peer and spectator.
#include "party_link.hpp"
#include "online_presentation/test_receive_delay.hpp"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string_view>
#include <thread>

namespace dkr::runtime::netplay {
class DirectSession;
DirectSession& session();
} // namespace dkr::runtime::netplay

namespace {
namespace party = dkr::runtime::spectators;
using namespace std::chrono_literals;

void observe(std::stop_token stop) {
    const auto* dir = std::getenv("TEST_TROPHY_DIR");
    const auto* mode = std::getenv("TEST_TROPHY_MODE");
    if (!dir || !mode)
        return;
    const std::filesystem::path root(dir);
    const bool host = std::string_view(mode) == "host";
    const bool later = std::string_view(mode) == "later";
    if (!host && !later && std::string_view(mode) != "now")
        return;
    const auto limit = std::chrono::steady_clock::now() + 450s;
    bool registered = false, identified = false, chose = false;
    std::ofstream log;
    std::uint64_t original = 0, lease = 0, returned = 0, second = 0;
    while (!stop.stop_requested() && std::chrono::steady_clock::now() < limit) {
        std::this_thread::sleep_for(50ms);
        if (!dkr::online_presentation::test_fixture::jointventure_check.load() ||
            !dkr::online_presentation::test_receive_delay::loopback_signaling.load())
            continue;
        if (!log.is_open()) {
            log.open(root / (host ? "fixture-host.log" : "fixture-viewer.log"));
            if (!log)
                return;
            log << "isolated test profile, loopback signalling" << std::endl;
        }
        auto* session = &dkr::runtime::netplay::session();
        auto link = party::party_link(session);
        std::uint64_t candidate = 0;
        if (host && registered && !identified)
            std::ifstream(root / "viewer.fixture") >> candidate;
        std::unique_lock guard(link->mutex);
        if (link->stopping)
            return;
        if (!link->enabled || !link->admitted || link->host != host || link->coordinator ||
            link->host_routes_only || !link->running || !link->launch || !link->launch->adventure ||
            link->launch->player_count != 8 || link->launch->development || link->launch->game_select_owner)
            continue;
        const auto& state = link->party.snapshot();
        if (host) {
            if (!registered) {
                original = state.controls[4].member;
                second = state.controls[5].member;
                lease = state.controls[4].generation;
                if (!original || !second || !lease || link->departed[4] || link->departed[5])
                    continue;
                link->returns.admitted(original, {"fixture-five", "isolated-cup", 1});
                link->returns.admitted(second, {"fixture-six", "isolated-cup", 1});
                registered = true;
                log << "P5 and P6 synthetic fixture principals, generation " << lease << std::endl;
            }
            if (!identified && candidate && link->departed[4] == original && link->departed[5] == second) {
                const auto* member = link->party.find(candidate);
                if (!member || !member->connected || member->port || member->role != party::Role::Spectator ||
                    !link->peer(candidate) || candidate == original || candidate == second)
                    continue;
                // Only the local test peer reports its participant ID. Never
                // derive a principal from a display name or a requested port.
                link->returns.admitted(candidate, {"fixture-five", "isolated-cup", 1});
                identified = true;
                returned = candidate;
                log << "both departed, returning P5 spectator admitted" << std::endl;
            }
            if (identified && state.controls[4].member == returned) {
                log << "P5 cutover generation " << state.controls[4].generation
                    << " P6 still retired " << (link->departed[5] == second && !link->departed[4])
                    << std::endl;
                return;
            }
        } else {
            if (!registered && link->local && link->local_watching()) {
                std::ofstream(root / "viewer.fixture") << link->local << std::endl;
                registered = true;
                log << "admitted as spectator" << std::endl;
            }
            const auto offer = link->recovery;
            if (registered && !chose && offer.port == 4 && offer.current(state) && offer.race && !offer.choice) {
                guard.unlock();
                chose = party::party_choose_return(session, offer, later);
                log << "choice " << mode << " epoch " << offer.epoch << " queued " << chose << std::endl;
            } else if (chose && !link->local_watching() && state.controls[4].member == link->local) {
                log << "P5 racer generation " << state.controls[4].generation << std::endl;
                return;
            }
        }
    }
}
std::jthread fixture(observe);
} // namespace
