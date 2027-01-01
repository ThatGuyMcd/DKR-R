#pragma once
#include "../mod_store/mod_store.hpp"
#include "../vehicles/vehicle_package.hpp"
#include "../mod_store/mod_store_install.hpp"
#include "online_library_sync.hpp"
#include "online_mod_cache.hpp"
#include "online_mod_sync.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <mutex>
#include <set>
#include <thread>

namespace dkr::mods::online {
namespace library {
using dkr::store::Json;
inline std::string key(std::string_view label) {
    std::string result;
    for (unsigned char c : label) {
        if (c >= 'A' && c <= 'Z')
            c += 'a' - 'A';
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c >= 128)
            result.push_back(char(c));
    }
    return result;
}
struct Release {
    std::string id, digest;
    std::uint64_t size;
};
inline std::vector<Release> candidates(const Json& catalogue, const Payload& wanted, std::string_view title,
                                       bool public_selection) {
    std::vector<Release> wrapped;
    const auto name = key(title);
    for (const auto& item : catalogue) {
        if (!item.contains("releases") || !item["releases"].is_array())
            continue;
        // Public discovery qualifies the current course or character edition.
        // Historical ZIPs must not consume the three archive conversion slots.
        std::string current;
        if (public_selection) {
            const auto category = item.value("category", "");
            if ((category != "tracks" && category != "characters") || item.value("archived", false))
                continue;
            current = item.value("currentReleaseId", "");
            if (current.empty())
                continue;
        }
        for (const auto& release : item["releases"]) {
            if (public_selection && release.value("id", "") != current)
                continue;
            if (!release.contains("size") || !release["size"].is_number_unsigned())
                continue;
            Release candidate{release.value("id", ""), release.value("sha256", ""),
                              release["size"].get<std::uint64_t>()};
            if (!valid_digest(candidate.digest) || candidate.size == 0 || candidate.size > MaxStaged)
                continue;
            if (candidate.digest == wanted.digest && candidate.size == wanted.size)
                return {candidate};
            // Names only narrow the search. They cannot authorize an install.
            const auto category = item.value("category", "");
            const auto format = release.value("format", "");
            const auto filename = release.value("fileName", "");
            const bool match = name == key(item.value("title", "")) ||
                               (name.size() >= 5 && key(filename.substr(0, filename.rfind('.'))).ends_with(name));
            if (wanted.kind != CarPayload && wrapped.size() < 3 && !name.empty() &&
                (format == ".zip" || format == ".dkrmap") &&
                (category == "tracks" ||
                 ((category == "characters" || category == "vehicles") && wanted.kind == PayloadKind::Xdelta)) &&
                wanted.kind != PayloadKind::Code && match &&
                std::none_of(wrapped.begin(), wrapped.end(),
                             [&](const Release& other) { return other.digest == candidate.digest; }))
                wrapped.push_back(candidate);
        }
    }
    return wrapped;
}
struct Scratch {
    std::filesystem::path dir;
    explicit Scratch(const std::filesystem::path& parent) {
        static std::atomic<unsigned> next{0};
        dir = parent / (".sync-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "-" +
                        std::to_string(next++));
        if (!std::filesystem::create_directory(dir))
            throw Error("Cannot reserve space for the Library download.");
    }
    ~Scratch() {
        std::error_code ignored;
        std::filesystem::remove_all(dir, ignored);
    }
};
struct OtherEdition final : Error {
    OtherEdition() : Error(NoMatch) {}
};
inline void materialize(const Release& release, const Payload& expected, Bytes bytes,
                        const std::filesystem::path& directory, std::stop_token stop) {
    check_cancelled(stop);
    Scratch temp(directory);
    if (release.digest != expected.digest) {
        if (bytes.size() != release.size || sha256(bytes) != release.digest)
            throw Error("Library archive failed its release integrity check.");
        const auto archive = temp.dir / "source.zip";
        write_new_file(archive, bytes);
        bytes.clear();
        if (expected.kind == PayloadKind::TrackLab) {
            const auto stage = temp.dir / "course";
            dkr::store::prepare_store_track(archive, stage, release.digest, stop);
            bytes = pack_track_lab(stage / "course.dkrmap", stop);
        } else if (expected.kind == PayloadKind::Xdelta) {
            for (auto& patch : read_patch_inputs(archive))
                if (patch.data.size() == expected.size && sha256(patch.data) == expected.digest) {
                    bytes = std::move(patch.data);
                    break;
                }
        }
    }
    check_cancelled(stop);
    if (bytes.size() != expected.size || sha256(bytes) != expected.digest) {
        if (release.digest != expected.digest)
            throw OtherEdition();
        throw Error("The Library release does not match this lobby.");
    }
    PayloadFile verified(temp.dir / "verified", expected);
    View remaining(bytes);
    while (!remaining.empty()) {
        check_cancelled(stop);
        const auto chunk = remaining.first(std::min<std::size_t>(8192, remaining.size()));
        verified.append(chunk);
        remaining = remaining.subspan(chunk.size());
    }
    check_cancelled(stop);
    verified.publish(directory / expected.digest);
}
// A vehicle ZIP is a release, but the host identifies the enabled karts
// inside it. Scan each candidate once for all missing karts, after direct
// downloads finish. Never install a pack or credit an unrequested member.
template <typename Receive>
void resolve_vehicle_packs(const Json& catalogue, const Manifest& manifest, const std::filesystem::path& directory,
                           std::vector<std::string>& errors, std::stop_token stop, Receive receive,
                           const std::function<void(std::uint64_t)>& credit) {
    std::map<std::string, std::size_t> wanted;
    for (std::size_t i = 0; i < manifest.payloads.size(); ++i)
        if (manifest.payloads[i].kind == CarPayload && !errors[i].empty())
            wanted.emplace(manifest.payloads[i].digest, i);
    if (wanted.empty())
        return;
    // Only the two approved wire manifests prefer this public release. Search
    // it before the bounded archive scan. All digest and size checks still apply.
    const auto offer = !manifest.revision.empty() && manifest.content.size() == 13 && manifest.code.empty()
                           ? identity(manifest)
                           : std::string{};
    const bool curated = offer == "09f0ea58ef0aa65085d4590b5d98e7d9434626e3a00b1d9089e634e725dbf5f4" ||
                         offer == "caa6541746262b9f6895ca3dfb59dcc1ae537d562ab536e9cec35ed2ef79ec09";
    std::vector<const Json*> archives;
    const Json* preferred = nullptr;
    for (const auto& item : catalogue) {
        const auto category = item.value("category", "");
        if ((category != "vehicles" && category != "legacy") || !item.contains("releases") ||
            !item["releases"].is_array())
            continue;
        for (const auto& entry : item["releases"]) {
            check_cancelled(stop);
            if (entry.value("format", "") != ".zip" || !entry.contains("size") || !entry["size"].is_number_unsigned())
                continue;
            if (curated && !preferred && entry.value("id", "") == "release_U6B0XcLF8XHAaMUzeyDQsYIK")
                preferred = &entry;
            else
                archives.push_back(&entry);
        }
    }
    if (preferred)
        archives.insert(archives.begin(), preferred);
    std::set<std::string> tried;
    std::uint64_t remaining = 64 * MiB;
    bool incomplete = false;
    for (const auto* source : archives) {
        check_cancelled(stop);
        if (wanted.empty() || tried.size() >= 12)
            break;
        const auto& entry = *source;
        Release release{entry.value("id", ""), entry.value("sha256", ""), entry["size"].get<std::uint64_t>()};
        if (release.id.empty() || !valid_digest(release.digest) || !release.size ||
            release.size > vehicles::MaxPackageBytes || release.size > remaining ||
            !tried.insert(release.digest).second)
            continue;
        remaining -= release.size;
        try {
            Scratch scratch(directory);
            const auto archive = scratch.dir / "vehicles.zip";
            {
                const auto data = receive(release);
                check_cancelled(stop);
                if (data.size() != release.size || sha256(data) != release.digest)
                    throw Error("Vehicle archive failed its release integrity check.");
                write_new_file(archive, data);
            }
            for (auto& member : vehicles::read_inputs(archive)) {
                check_cancelled(stop);
                if (member.type != vehicles::Type::Car)
                    continue;
                const auto found = wanted.find(sha256(member.bytes));
                if (found == wanted.end())
                    continue;
                const auto i = found->second;
                const auto& payload = manifest.payloads[i];
                if (member.bytes.size() != payload.size)
                    continue;
                materialize({release.id, payload.digest, payload.size}, payload, std::move(member.bytes), directory,
                            stop);
                wanted.erase(found);
                errors[i].clear();
                credit(payload.size);
            }
        } catch (const std::exception&) {
            check_cancelled(stop);
            incomplete = true;
            // A malformed or unavailable release cannot credit other members.
        }
    }
    for (const auto& [digest, i] : wanted)
        if (errors[i] == NoMatch)
            errors[i] = incomplete ? "Vehicle Library verification was incomplete. Retry the download." : NoCar;
}
inline std::string title_for(const Manifest& manifest, const Payload& p) {
    for (const auto& item : manifest.content)
        if (item.payload == p.digest)
            return item.name;
    for (const auto& code : manifest.code)
        if (code.payload == p.digest)
            return code.name;
    return p.digest.substr(0, 12);
}
} // namespace library
inline void fetch_library_impl(const Manifest& manifest, const std::filesystem::path& directory,
                               const std::set<std::string>& local, std::stop_token stop,
                               const LibraryProgress& progress, bool public_selection) {
    library::check_cancelled(stop);
    std::atomic<std::size_t> index{0};
    std::vector<std::string> errors(manifest.payloads.size());
    std::mutex progress_mutex, unpack_mutex;
    library::DownloadBudget budget;
    std::size_t missing = 0;
    std::uint64_t resolved = 0, transferred = 0;
    for (const auto& payload : manifest.payloads) {
        if (local.contains(payload.digest))
            resolved += payload.size;
        else
            ++missing;
    }
    progress(resolved, 0);
    library::check_cancelled(stop);
    const auto total = transfer_size(manifest);
    if (resolved == total)
        return;
    auto& store = dkr::store::service();
    using Clock = std::chrono::steady_clock;
    const auto started = Clock::now();
    const auto catalogue = store.sync_catalogue(stop);
    const auto listed = Clock::now();
    library::check_cancelled(stop);
    const auto fetch = [&] {
        while (!stop.stop_requested()) {
            const auto i = index++;
            if (i >= manifest.payloads.size())
                return;
            const auto& p = manifest.payloads[i];
            if (local.contains(p.digest))
                continue;
            try {
                const auto name = library::title_for(manifest, p);
                errors[i] = library::NoMatch;
                for (const auto& r : library::candidates(catalogue, p, name, public_selection)) {
                    if (stop.stop_requested())
                        return;
                    try {
                        library::DownloadBudget::Lease lease(budget, std::max<std::uint64_t>(p.size, r.size), stop);
                        auto data = store.sync_release(r.id, r.digest, r.size, stop, [&](std::size_t bytes) {
                            std::lock_guard lock(progress_mutex);
                            transferred += bytes;
                            progress(resolved, transferred);
                        });
                        {
                            // Archives can expand beyond their transfer size. Only
                            // one extractor runs at a time, even for tiny ZIPs.
                            std::unique_lock unpack(unpack_mutex, std::defer_lock);
                            if (r.digest != p.digest)
                                unpack.lock();
                            library::materialize(r, p, std::move(data), directory, stop);
                        }
                        {
                            std::lock_guard lock(progress_mutex);
                            resolved += p.size;
                            progress(resolved, transferred);
                        }
                        errors[i].clear();
                        break;
                    } catch (const library::OtherEdition&) {
                        // A verified wrapper for another edition is not a
                        // match. Never demote an earlier integrity failure.
                        continue;
                    } catch (const std::exception& e) {
                        if (stop.stop_requested())
                            return;
                        errors[i] = *e.what() ? e.what() : "Library download failed.";
                    }
                }
            } catch (const std::exception& e) {
                if (stop.stop_requested())
                    return;
                errors[i] = *e.what() ? e.what() : "Library lookup failed.";
            }
        }
    };
    const auto workers = std::min(missing, library::MaxDownloads);
    {
        std::vector<std::jthread> parallel;
        for (std::size_t i = 1; i < workers; ++i)
            parallel.emplace_back(fetch);
        fetch();
    }
    library::check_cancelled(stop);
    library::resolve_vehicle_packs(
        catalogue, manifest, directory, errors, stop,
        [&](const library::Release& release) {
            return store.sync_release(release.id, release.digest, release.size, stop, [&](std::size_t bytes) {
                transferred += bytes;
                progress(resolved, transferred);
            });
        },
        [&](std::uint64_t size) {
            resolved += size;
            progress(resolved, transferred);
        });
    const auto ms = [](Clock::duration d) {
        return static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(d).count());
    };
    std::fprintf(
        stderr, "[online-mods][library] missing=%zu workers=%zu bytes=%llu catalogue-ms=%lld download-verify-ms=%lld\n",
        missing, workers, static_cast<unsigned long long>(transferred), ms(listed - started),
        ms(Clock::now() - listed));
    library::check_results(manifest, errors, stop);
}
template <bool PublicSelection>
inline void fetch_library(const Manifest& manifest, const std::filesystem::path& directory,
                          const std::set<std::string>& local, std::stop_token stop, const LibraryProgress& progress) {
    fetch_library_impl(manifest, directory, local, stop, progress, PublicSelection);
}
} // namespace dkr::mods::online
