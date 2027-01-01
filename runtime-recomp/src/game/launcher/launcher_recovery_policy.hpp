#pragma once

namespace dkr::runtime {
// Exit ROM retires the same GPU owners as an owned return. On Windows
// avoid creating a D3D9 renderer on the retired gameplay window (RTSS).
constexpr bool launcher_surface_recovery(bool owned_failed, bool returned_owned, bool local_failure, bool exit_rom) {
#if defined(_WIN32)
    return owned_failed || returned_owned || local_failure || exit_rom;
#else
    return owned_failed;
#endif
}
} // namespace dkr::runtime
