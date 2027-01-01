#include "launcher/launcher_sign_in_qr.hpp"

#include <cstdio>
#include <fstream>
#include <string>

int main(int argc, char** argv) {
    const std::string url =
        "https://example.invalid/auth/launcher/authorize?flow=abcdefghijklmnopqrstuvwxyz0123456789ABCDEFG";
    const auto qr = dkr::store::encode_sign_in_qr(url);
    if (qr.size < 21 || qr.size > 57 || qr.modules.size() != static_cast<std::size_t>(qr.size * qr.size) ||
        !qr.dark(0, 0) || !qr.dark(qr.size - 1, 0) || !qr.dark(0, qr.size - 1) || qr.dark(1, 1) || !qr.dark(2, 2) ||
        dkr::store::encode_sign_in_qr("").size || dkr::store::encode_sign_in_qr(std::string(2048, 'x')).size) {
        std::fputs("Launcher sign-in QR generation failed.\n", stderr);
        return 1;
    }
    if (argc == 2) {
        // Produce a test-only portable bitmap with the same four-module
        // margin as the Launcher for verification with a separate decoder.
        constexpr int quiet_zone = 4;
        constexpr int scale = 5;
        const int extent = (qr.size + 2 * quiet_zone) * scale;
        std::ofstream image(argv[1]);
        image << "P1\n" << extent << ' ' << extent << '\n';
        for (int y = 0; y < extent; ++y) {
            const int row = y / scale - quiet_zone;
            for (int x = 0; x < extent; ++x) {
                const int column = x / scale - quiet_zone;
                const bool dark = row >= 0 && row < qr.size && column >= 0 && column < qr.size && qr.dark(column, row);
                image << (dark ? '1' : '0') << ' ';
            }
            image << '\n';
        }
        image.close();
        if (!image)
            return 1;
    }
    return 0;
}
