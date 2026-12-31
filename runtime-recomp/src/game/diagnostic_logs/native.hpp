#pragma once
#include "session.hpp"

namespace dkr::store {
// Never expose a bearer, destination URL or private profile to the UI.
struct ManualLogs {
    static bool enabled();
    static std::string platform();
    static diagnostics::Account current();
    static diagnostics::Response post(const diagnostics::Report& report, unsigned generation, std::stop_token stop,
                                      std::atomic<unsigned>& progress);
};
} // namespace dkr::store
