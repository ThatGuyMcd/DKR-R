#pragma once
#include <string_view>

namespace dkr::online::karts {
// The directory identifies the ZIP. The admission protocol identifies its
// exact, revision-specific manifest. Neither proves the other on its own.
inline constexpr std::string_view archive = "aad7df7acde917536971ca62cf730e540fd13ed2f1843037a08430ccbff92202";
inline constexpr std::string_view v77 = "09f0ea58ef0aa65085d4590b5d98e7d9434626e3a00b1d9089e634e725dbf5f4";
inline constexpr std::string_view v80 = "caa6541746262b9f6895ca3dfb59dcc1ae537d562ab536e9cec35ed2ef79ec09";
constexpr std::string_view manifest(std::string_view room, std::string_view revision) {
    if (room != "official-2" && room != "official-3")
        return {};
    return revision == "us.v77" ? v77 : revision == "us.v80" ? v80 : std::string_view{};
}
} // namespace dkr::online::karts
