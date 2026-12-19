#pragma once
#include "../cache_repair.hpp"
#include <map>
#include <set>
#include <stop_token>

namespace dkr::mods::online::library {
inline void check_cancelled(std::stop_token stop) {
    if (stop.stop_requested())
        throw Error("Mod Library sync cancelled.");
}

// The installed-mod scan can copy a file into the cache without crediting it.
// Verify those destinations before asking for a catalogue or downloading anything.
inline bool needs_download(const Manifest& manifest, const std::filesystem::path& root, std::set<std::string>& verified,
                           std::stop_token stop) {
    check_cancelled(stop);
    bool missing = false;
    for (const auto& payload : manifest.payloads) {
        if (verified.contains(payload.digest))
            continue;
        if (dkr::lobby_stability::verify_or_repair_download(root, "payloads", payload, stop))
            verified.insert(payload.digest);
        else
            missing = true;
    }
    check_cancelled(stop);
    return missing;
}

inline constexpr char FailureTitle[] =
    "Mod Library sync failed. Retry, install the listed mods locally or ask the host to disable them.";

// A disconnect is sent to the host. Keep the potentially long, local list
// of missing packages and disk errors in the launcher's failure notice.
inline std::string_view departure_reason(std::string_view error) {
    return error.starts_with(FailureTitle) ? "Mod Library sync failed." : error;
}

// Workers own separate payload slots. Report in the same order as the consent
// screen, including all selections that depend on the same failed download.
inline void check_results(const Manifest& manifest, const std::vector<std::string>& errors, std::stop_token stop) {
    check_cancelled(stop);
    std::map<std::string_view, std::string_view> failed;
    for (std::size_t i = 0; i < manifest.payloads.size(); ++i)
        if (!errors.at(i).empty())
            failed.emplace(manifest.payloads[i].digest, errors[i]);
    if (failed.empty())
        return;
    std::string message = FailureTitle;
    const auto append = [&](const auto& mod) {
        if (const auto it = failed.find(mod.payload); it != failed.end())
            message.append("\n- ").append(mod.name).append(" - ").append(it->second);
    };
    for (const auto& mod : manifest.content)
        append(mod);
    for (const auto& code : manifest.code)
        append(code);
    throw Error(message);
}
} // namespace dkr::mods::online::library
