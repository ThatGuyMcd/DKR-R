#pragma once

#include "qrcodegen.h"

#include <array>
#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

namespace dkr::store {
struct SignInQr {
    int size = 0;
    std::vector<std::uint8_t> modules;

    bool dark(int column, int row) const {
        return modules[static_cast<std::size_t>(row * size + column)] != 0;
    }
};

struct LauncherSignIn {
    std::string url;
    std::string verification_code;
    std::chrono::steady_clock::time_point expires_at;
    SignInQr qr;
};

// Keep modules large enough to scan on a handheld. A longer link still works
// through Copy sign-in link even if it does not fit this symbol.
inline SignInQr encode_sign_in_qr(const std::string& url) {
    constexpr int max_version = 10;
    std::array<std::uint8_t, qrcodegen_BUFFER_LEN_FOR_VERSION(max_version)> buffer{}, code{};
    if (url.empty() || !qrcodegen_encodeText(url.c_str(), buffer.data(), code.data(), qrcodegen_Ecc_MEDIUM,
                                             qrcodegen_VERSION_MIN, max_version, qrcodegen_Mask_AUTO, true))
        return {};
    SignInQr result;
    result.size = qrcodegen_getSize(code.data());
    result.modules.reserve(static_cast<std::size_t>(result.size * result.size));
    for (int row = 0; row < result.size; ++row)
        for (int column = 0; column < result.size; ++column)
            result.modules.push_back(qrcodegen_getModule(code.data(), column, row));
    return result;
}
} // namespace dkr::store
