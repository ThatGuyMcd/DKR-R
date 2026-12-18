#pragma once
#include <charconv>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

namespace dkr::library_ui::invites {
inline constexpr std::string_view scheme = "dkrr://join/";
inline constexpr std::string_view landing = "https://positron-portal.com/dkr-r/join/#";
inline constexpr std::int64_t lifetime = 600;
inline std::int64_t now() {
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch())
        .count();
}
inline bool code_ok(std::string_view code) {
    return code.size() == 5 && code.find_first_not_of("ABCDEFGHJKLMNPQRSTUVWXYZ23456789") == code.npos;
}
inline std::string link(std::string_view code, std::int64_t seconds = now()) {
    if (!code_ok(code))
        return {};
    return std::string(landing) + std::string(code) + "." + std::to_string(seconds + lifetime);
}
// The fragment carries a short-lived Quick Join hint, never credentials.
// The existing lobby owns revocation, admission and all compatibility checks.
inline std::string parse(std::string_view uri, std::int64_t seconds = now()) {
    if (!uri.starts_with(scheme))
        return {};
    uri.remove_prefix(scheme.size());
    if (uri.size() != 16 || uri[5] != '.' || !code_ok(uri.substr(0, 5)))
        return {};
    std::int64_t expiry = 0;
    auto end = uri.data() + uri.size();
    const auto check = std::from_chars(uri.data() + 6, end, expiry);
    if (check.ec != std::errc{} || check.ptr != end || expiry <= seconds || expiry > seconds + lifetime)
        return {};
    return std::string(uri.substr(0, 5));
}
// The launcher updates this mailbox only while it is accepting requests.
// A receiver never loads a path, script or extra option supplied by the caller.
inline bool forward(const std::filesystem::path& config, std::string_view uri) {
    namespace fs = std::filesystem;
    if (parse(uri).empty())
        return false;
    const auto base = config / "online-launcher";
    std::error_code ec;
    if (fs::symlink_status(base, ec).type() != fs::file_type::directory)
        return false;
    const auto stamp = fs::last_write_time(base, ec);
    const auto age = fs::file_time_type::clock::now() - stamp;
    if (ec || age < std::chrono::seconds::zero() || age > std::chrono::seconds(2))
        return false;
    const auto temp = base / "writing";
    if (!fs::create_directory(temp, ec))
        return false;
    std::ofstream output(temp / "request", std::ios::binary);
    output << uri;
    output.close();
    if (output)
        fs::rename(temp / "request", base / "request", ec);
    const bool sent = output && !ec;
    fs::remove(temp / "request", ec);
    fs::remove(temp, ec);
    return sent;
}
class Inbox {
    std::filesystem::path base_;
    std::chrono::steady_clock::time_point poll_{};
    std::string last_;

  public:
    explicit Inbox(const std::filesystem::path& config) : base_(config / "online-launcher") {}
    std::string receive() {
        namespace fs = std::filesystem;
        const auto time = std::chrono::steady_clock::now();
        if (time < poll_)
            return {};
        poll_ = time + std::chrono::milliseconds(500);
        std::error_code ec;
        fs::create_directory(base_, ec);
        if (ec || fs::symlink_status(base_, ec).type() != fs::file_type::directory)
            return {};
        const auto path = base_ / "request";
        fs::last_write_time(base_, fs::file_time_type::clock::now(), ec);
        if (ec || fs::symlink_status(path, ec).type() != fs::file_type::regular)
            return {};
        std::string raw(64, '\0');
        std::ifstream in(path, std::ios::binary);
        in.read(raw.data(), static_cast<std::streamsize>(raw.size()));
        raw.resize(static_cast<std::size_t>(in.gcount()));
        in.close();
        if (!fs::remove(path, ec) || raw == last_)
            return {};
        auto code = parse(raw);
        if (!code.empty())
            last_ = raw;
        return code;
    }
    ~Inbox() {
        std::error_code ignored;
        std::filesystem::remove(base_, ignored);
    }
};
} // namespace dkr::library_ui::invites
