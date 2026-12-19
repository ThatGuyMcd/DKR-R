#pragma once
// Offline eight-human race prototype: runtime state and configuration
// (policy.hpp explains the design). The guest hooks it serves are declared in
// runtime.cpp and wired through guest-hooks/hooks.toml (ids "eight-humans-*").
#include "eight_humans/policy.hpp"

namespace dkr::runtime::eight_humans {

// Developer switch, from --experimental-eight-humans. Off by default; with Off
// every hook returns at once and the retail code runs unchanged.
void configure(Mode mode);
Mode configured_mode();

// True between an admitted track_setup_racers and the next one.
bool race_active();

} // namespace dkr::runtime::eight_humans
