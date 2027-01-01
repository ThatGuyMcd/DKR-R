#include "launcher/launcher_recovery_policy.hpp"
#include <iostream>

int main() {
    for (unsigned mask = 0; mask < 16; ++mask) {
        const bool failed = mask & 1, owned = mask & 2, content = mask & 4, exit_rom = mask & 8;
#if defined(_WIN32)
        const bool expected = failed || owned || content || exit_rom;
#else
        const bool expected = failed;
#endif
        if (dkr::runtime::launcher_surface_recovery(failed, owned, content, exit_rom) != expected) {
            std::cerr << "Launcher surface recovery mismatch: " << mask << '\n';
            return 1;
        }
    }
    std::cout << "16 launcher surface recovery policy checks passed.\n";
}
