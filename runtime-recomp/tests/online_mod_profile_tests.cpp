#include "online_mod_profile.hpp"
#include "online_mod_prepare.hpp"
#include "online_mod_runtime.hpp"
#include "online_mod_cache.hpp"
#include "online_game_pak.hpp"
#include "legacy_track_catalog.hpp"
#include "legacy_track_prepare_job.hpp"
#include <json/json.hpp>
#include <chrono>
#include <iostream>
#include <set>
#include <source_location>
using namespace dkr::mods;
using namespace dkr::mods::online;
namespace {
unsigned checks = 0;
void check(bool value, std::source_location location = std::source_location::current()) {
    if (!value)
        throw Error("Profile check " + std::to_string(checks) + " failed at line " + std::to_string(location.line()));
    ++checks;
}
void write(const std::filesystem::path& path, const nlohmann::json& doc) {
    const auto text = doc.dump();
    write_new_file(path, View(reinterpret_cast<const std::uint8_t*>(text.data()), text.size()));
}
template <class F> void rejects(F fn) {
    bool rejected = false;
    try {
        fn();
    } catch (const std::exception&) {
        rejected = true;
    }
    check(rejected);
}
} // namespace
int main(int argc, char** argv) {
    std::filesystem::path root;
    try {
        if (argc == 6 && std::string_view(argv[1]) == "--runtime-qualification") {
            root = private_storage_path(
                std::filesystem::current_path() /
                ("online-runtime-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())));
            check(std::filesystem::create_directory(root));
            const auto rom = utf8_path(argv[2]), library = utf8_path(argv[4]), worker = utf8_path(argv[5]);
            const auto revision = std::string(asset_revision(dkr::runtime::rom::inspect(rom).revision));
            const auto bundle = export_host(library, {}, revision, true);
            check(!bundle.manifest.content.empty());
            std::filesystem::create_directory(root / "payloads");
            std::filesystem::create_directory(root / "online");
            for (const auto& [id, data] : bundle.payloads)
                write_new_file(root / "payloads" / id, *data);
            unsigned workers = 0;
            const auto profile = prepare_profile(
                bundle.manifest, root / "payloads", {rom, utf8_path(argv[3])}, root / "online", worker, {},
                [&](auto stage) {
                    if (stage.find("Reconstructing locally owned assets") != stage.npos ||
                        stage.find("missing mods with shared verified ROM") != stage.npos)
                        ++workers;
                },
                library);
            check(workers == 0);
            const auto resources = RuntimeResources::prepare(profile, rom, {}, "1.0.12");
            auto a = resources->new_session(), b = resources->new_session();
            check(a != b && a->checkpoint() == b->checkpoint());
            const auto warm = std::chrono::steady_clock::now();
            const auto again = RuntimeResources::prepare(profile, rom, {}, "1.0.12");
            check(again == resources);
            std::cout << "Installed runtime roots=" << bundle.manifest.content.size()
                      << " worker=0 immutable-repeat-ms="
                      << std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - warm)
                             .count()
                      << " fingerprint=" << resources->fingerprint() << '\n';
            std::filesystem::remove_all(root);
            std::cout << checks << " installed runtime checks passed.\n";
            return 0;
        }
        if (argc == 6 && std::string_view(argv[1]) == "--rejoin-qualification") {
            // Read an owned source library; every output and deliberate fault
            // belongs to this newly reserved private fixture, never that library.
            root = private_storage_path(
                std::filesystem::current_path() /
                ("online-rejoin-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())));
            check(std::filesystem::create_directory(root));
            const auto rom = utf8_path(argv[2]), library = utf8_path(argv[4]), worker = utf8_path(argv[5]);
            const std::vector<std::filesystem::path> roms{rom, utf8_path(argv[3])};
            const auto revision = std::string(asset_revision(dkr::runtime::rom::inspect(rom).revision));
            const auto before_tracks = sha256(read_file(library / "track-catalog.json", MiB));
            const auto before_characters = sha256(read_file(library / "character-catalog.json", MiB));
            auto bundle = export_host(library, {}, revision, true);
            check(bundle.manifest.payloads.size() >= 2);
            std::filesystem::create_directory(root / "payloads");
            std::filesystem::create_directory(root / "online");
            for (const auto& [id, data] : bundle.payloads)
                write_new_file(root / "payloads" / id, *data);
            auto subset = bundle.manifest;
            const auto last = std::find_if(subset.payloads.rbegin(), subset.payloads.rend(),
                                           [](const auto& p) { return p.kind == PayloadKind::Xdelta; });
            check(last != subset.payloads.rend());
            const auto held = last->digest;
            std::erase_if(subset.payloads, [&](const auto& p) { return p.digest == held; });
            std::erase_if(subset.content, [&](const auto& item) { return item.payload == held; });
            subset = canonical(subset);
            auto run = [&](const Manifest& manifest, const char* label, const std::filesystem::path& installed = {},
                           const char* cache_name = "online") {
                unsigned work = 0;
                const auto started = std::chrono::steady_clock::now();
                const auto cache = root / cache_name;
                if (!std::filesystem::exists(cache))
                    std::filesystem::create_directory(cache);
                auto profile = prepare_profile(
                    manifest, root / "payloads", roms, cache, worker, {},
                    [&](auto stage) {
                        if (stage.find("Reconstructing locally owned assets") != stage.npos ||
                            stage.find("missing mods with shared verified ROM") != stage.npos)
                            ++work;
                    },
                    installed);
                const auto duration =
                    std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started)
                        .count();
                validate_profile(*profile);
                std::cout << "Rejoin phase=" << label << " roots=" << manifest.content.size()
                          << " reconstruction-stages=" << work << " elapsed-ms=" << duration << '\n';
                return std::pair{profile, work};
            };
            const auto [cold, cold_work] = run(subset, "cold-preparation");
            check(cold_work > 0);
            const auto count = [&] {
                return std::distance(std::filesystem::directory_iterator(root / "online" / "prepared-payloads"),
                                     std::filesystem::directory_iterator{});
            };
            const auto first_count = count();
            check(first_count == std::count_if(subset.payloads.begin(), subset.payloads.end(), [](const auto& p) {
                      return p.kind == PayloadKind::Xdelta || p.kind == PayloadKind::TrackLab;
                  }));
            const auto [warm, warm_work] = run(subset, "fully-prepared-repeat");
            check(warm_work == 0 && count() == first_count);
            const auto [added, added_work] = run(bundle.manifest, "one-new-dependency");
            check(added_work == 1 && count() == first_count + 1);
            const auto [installed, installed_work] = run(bundle.manifest, "installed-repeat", library);
            check(installed_work == 0);
            const auto [fresh_installed, fresh_installed_work] =
                run(bundle.manifest, "fresh-installed-index", library, "installed-online");
            check(fresh_installed_work == 0);
            const auto resources = RuntimeResources::prepare(added, rom);
            auto a = resources->new_session(), b = resources->new_session();
            check(a != b && a->checkpoint() == b->checkpoint());
            const auto repeat_start = std::chrono::steady_clock::now();
            const auto repeated = RuntimeResources::prepare(added, rom);
            check(resources == repeated);
            std::cout << "Rejoin phase=immutable-runtime-repeat elapsed-ms="
                      << std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() -
                                                                               repeat_start)
                             .count()
                      << '\n';
            auto forged = std::make_shared<Profile>(*added);
            forged->digest = std::string(64, 'a');
            rejects([&] { RuntimeResources::prepare(forged, rom); });
            std::stop_source cancelled_runtime;
            cancelled_runtime.request_stop();
            rejects([&] { RuntimeResources::prepare(added, rom, cancelled_runtime.get_token()); });
            // Damage one private cache receipt, discard only the tiny aggregate
            // index and prove exactly one dependency is reconstructed.
            Manifest single;
            single.revision = revision;
            single.payloads.push_back(*std::find_if(bundle.manifest.payloads.begin(), bundle.manifest.payloads.end(),
                                                    [](const auto& p) { return p.kind == PayloadKind::Xdelta; }));
            for (const auto& item : bundle.manifest.content)
                if (item.payload == single.payloads.front().digest)
                    single.content.push_back(item);
            single = canonical(single);
            const auto damaged = root / "online" / "prepared-payloads" / identity(single) / "verified.json";
            check(std::filesystem::exists(damaged));
            std::filesystem::remove(damaged);
            write(damaged, {{"schema", 0}, {"manifest", "invalid"}});
            const auto indices = root / "online" / "source-profiles";
            check(indices.parent_path() == root / "online");
            std::filesystem::remove_all(indices);
            std::filesystem::create_directory(indices);
            const auto [repaired, repaired_work] = run(bundle.manifest, "one-damaged-cache");
            check(repaired_work == 1 && count() == first_count + 1);
            check(std::filesystem::directory_iterator(root / "online" / "quarantined-payloads") !=
                  std::filesystem::directory_iterator{});
            std::stop_source stop;
            stop.request_stop();
            rejects([&] {
                prepare_profile(bundle.manifest, root / "payloads", roms, root / "online", worker, stop.get_token());
            });
            const auto [after, after_work] = run(bundle.manifest, "after-cancellation");
            check(after_work == 0 && count() == first_count + 1);
            check(before_tracks == sha256(read_file(library / "track-catalog.json", MiB)) &&
                  before_characters == sha256(read_file(library / "character-catalog.json", MiB)));
            std::filesystem::remove_all(root);
            std::cout << checks << " real-ROM rejoin checks passed; original library unchanged.\n";
            return 0;
        }
        if (argc == 6 && std::string_view(argv[1]) == "--behaviour-corpus") {
            root = private_storage_path(
                std::filesystem::current_path() /
                ("online-behaviour-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())));
            check(std::filesystem::create_directory(root));
            const auto library = root / "host", original_library = utf8_path(argv[4]), worker = utf8_path(argv[5]);
            const std::vector<std::filesystem::path> roms{utf8_path(argv[2]), utf8_path(argv[3])};
            for (const auto* dir : {"host", "payloads", "online"})
                std::filesystem::create_directory(root / dir);
            for (const auto* dir : {"reviews", "prepared", "prepared-characters"})
                std::filesystem::create_directory(library / dir);
            const auto tracks_before = sha256(read_file(original_library / "track-catalog.json", MiB));
            const auto chars_before = sha256(read_file(original_library / "character-catalog.json", MiB));
            std::set<std::string> tracks, chars, patches;
            for (const auto& review : std::filesystem::directory_iterator(original_library / "reviews")) {
                const auto bytes = read_file(review.path() / "review.json", MiB);
                const auto doc = nlohmann::json::parse(bytes.begin(), bytes.end());
                for (const auto& package : doc.at("packages")) {
                    const auto patch = package.at("patch_sha256").get<std::string>();
                    // Reviewed course loads, rebuilt-equivalent Yooka, and
                    // Bottles' actual shared random-texture behaviour.
                    if (patch != "7cbd144de1a17fd942559bea6af5d2221e3142005e014525136ff02e3a21ffb3" &&
                        patch != "7a74449593616a29d0f3a625df6e720a892830dab2db3f2c130cbf9bf747f598" &&
                        package.value("profile", std::string{}) != "yooka-relocated-assets")
                        continue;
                    if (!patches.insert(patch).second)
                        continue;
                    const auto job = root / ("review-" + patch);
                    stage_import(review.path() / "patches" / (patch + ".xdelta"), roms, job);
                    const auto receipt = read_file(job / "review.json", MiB);
                    const auto verified_review = library / "reviews" / sha256(receipt);
                    std::filesystem::rename(job, verified_review);
                    for (const bool characters : {false, true}) {
                        const auto prepared = root / ((characters ? "chars-" : "tracks-") + patch);
                        if (characters)
                            prepare_imported_characters(verified_review, roms, prepared);
                        else
                            prepare_imported_tracks(verified_review, roms, prepared);
                        const auto receipt = read_file(prepared / "prepared.json", MiB);
                        const auto doc = nlohmann::json::parse(receipt.begin(), receipt.end());
                        for (const auto& entry : doc.at(characters ? "characters" : "tracks")) {
                            check(entry.at("behaviour_abi") == BehaviourAbi);
                            (characters ? chars : tracks).insert(entry.at("id").get<std::string>());
                        }
                        std::filesystem::rename(prepared, library / (characters ? "prepared-characters" : "prepared") /
                                                              sha256(receipt));
                    }
                }
            }
            check(patches.size() == 3 && !tracks.empty() && !chars.empty());
            write(library / "track-catalog.json", {{"schema", 1}, {"enabled", tracks}});
            write(library / "character-catalog.json", {{"schema", 1}, {"enabled", chars}});
            for (const auto* revision : {"us.v77", "us.v80"}) {
                const auto bundle = export_host(library, {}, revision, true);
                for (const auto& [id, data] : bundle.payloads)
                    if (!std::filesystem::exists(root / "payloads" / id))
                        write_new_file(root / "payloads" / id, *data);
                unsigned workers = 0;
                const auto profile = prepare_profile(
                    bundle.manifest, root / "payloads", roms, root / "online", worker, {}, [&](auto stage) {
                        if (stage.find("Reconstructing locally owned assets") != stage.npos ||
                            stage.find("Preparing two missing mods") != stage.npos)
                            ++workers;
                    });
                check(workers > 0);
                validate_profile(*profile);
                const auto resources =
                    RuntimeResources::prepare(profile, roms[std::string_view(revision) == "us.v77" ? 0 : 1]);
                check(resources->new_session()->checkpoint() == resources->new_session()->checkpoint());
                check(std::ranges::any_of(resources->new_session()->characters()->characters,
                                          [](const auto& c) { return c.behaviour.native_profile == 2; }));
                const auto offline = root / (std::string("kept-") + revision),
                           labs = root / (std::string("labs-") + revision);
                retain_profile(*profile, offline, labs);
                const auto cache = root / (std::string("reused-") + revision);
                std::filesystem::create_directory(cache);
                workers = 0;
                const auto reused = prepare_profile(
                    bundle.manifest, root / "payloads", roms, cache, worker, {},
                    [&](auto stage) {
                        if (stage.find("Reconstructing locally owned assets") != stage.npos ||
                            stage.find("Preparing two missing mods") != stage.npos)
                            ++workers;
                    },
                    offline);
                check(workers == 0);
                validate_profile(*reused);
                check(TrackCatalog::selected_items(offline, revision, TrackCatalog::Kind::Character).empty());
                std::cout
                    << revision
                    << ": behaviour-aware host/client reconstruction, retained inactive library and zero-worker reuse PASS\n";
            }
            check(tracks_before == sha256(read_file(original_library / "track-catalog.json", MiB)) &&
                  chars_before == sha256(read_file(original_library / "character-catalog.json", MiB)));
            std::filesystem::remove_all(root);
            std::cout << checks << " online behaviour contract checks passed. No game window opened.\n";
            return 0;
        }
        if (argc == 6 && std::string_view(argv[1]) == "--installed-benchmark") {
            root = private_storage_path(std::filesystem::current_path() /
                                        ("online-source-benchmark-" +
                                         std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())));
            check(std::filesystem::create_directory(root));
            std::filesystem::create_directory(root / "payloads");
            std::filesystem::create_directory(root / "online");
            const auto library = utf8_path(argv[4]), worker = utf8_path(argv[5]);
            const std::vector<std::filesystem::path> roms{utf8_path(argv[2]), utf8_path(argv[3])};
            const auto track_state = sha256(read_file(library / "track-catalog.json", MiB));
            const auto char_state = sha256(read_file(library / "character-catalog.json", MiB));
            const auto elapsed = [](auto start) {
                return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start)
                    .count();
            };
            for (const auto* revision : {"us.v77", "us.v80"}) {
                auto start = std::chrono::steady_clock::now();
                auto bundle = export_host(library, {}, "us.v77", true);
                if (std::string_view(revision) == "us.v80") {
                    bundle.manifest.revision = revision;
                    std::erase_if(bundle.manifest.content, [](const auto& c) { return c.kind != Kind::Character; });
                    std::erase_if(bundle.manifest.payloads, [&](const auto& p) {
                        return std::none_of(bundle.manifest.content.begin(), bundle.manifest.content.end(),
                                            [&](const auto& c) { return c.payload == p.digest; });
                    });
                    bundle.manifest = canonical(std::move(bundle.manifest));
                }
                const auto export_ms = elapsed(start);
                for (const auto& [id, data] : bundle.payloads)
                    if (!std::filesystem::exists(root / "payloads" / id))
                        write_new_file(root / "payloads" / id, *data);
                start = std::chrono::steady_clock::now();
                unsigned workers = 0;
                const auto profile = prepare_profile(
                    bundle.manifest, root / "payloads", roms, root / "online", worker, {},
                    [&](auto stage) {
                        if (stage.find("Reconstructing locally owned assets") != stage.npos)
                            ++workers;
                    },
                    library);
                const auto profile_ms = elapsed(start);
                check(workers == 0);
                check(std::distance(std::filesystem::directory_iterator(profile->directory),
                                    std::filesystem::directory_iterator{}) == 2);
                check(!std::filesystem::exists(profile->directory / "legacy"));
                const auto frozen = profile_sources(*profile);
                check(frozen.tracks.size() + frozen.characters.size() == bundle.manifest.content.size());
                start = std::chrono::steady_clock::now();
                const auto resources =
                    RuntimeResources::prepare(profile, roms[std::string_view(revision) == "us.v80" ? 1 : 0]);
                const auto runtime_ms = elapsed(start);
                // Same verified identity reuses immutable bytes, not a mutable
                // world or the checkpoint of an earlier match.
                const auto repeated =
                    RuntimeResources::prepare(profile, roms[std::string_view(revision) == "us.v80" ? 1 : 0]);
                check(repeated == resources);
                start = std::chrono::steady_clock::now();
                auto a = resources->new_session(), b = resources->new_session();
                const auto worlds_ms = elapsed(start);
                check(a != b && &a->bus() != &b->bus() && a->checkpoint() == b->checkpoint());
                check(a->tracks().size() == frozen.tracks.size());
                check(a->characters()->characters.size() == frozen.characters.size());
                for (unsigned i = 0; i < a->characters()->characters.size(); ++i) {
                    check(a->character_sample_address(i) == b->character_sample_address(i));
                    check(a->character_race_sample_address(i) == b->character_race_sample_address(i));
                }
                if (!a->tracks().empty()) {
                    a->request(a->tracks().front().content_id, a->tracks().front().carrier);
                    check(a->checkpoint() != b->checkpoint());
                }
                start = std::chrono::steady_clock::now();
                auto again = RuntimeResources::prepare(profile, roms[std::string_view(revision) == "us.v80" ? 1 : 0]);
                check(again->fingerprint() == resources->fingerprint());
                const auto warm_ms = elapsed(start);
                // Machine-independent release evidence. Paths/timings are not
                // identities; compare these exact values across platform builds.
                std::cout << revision << " manifest=" << profile->digest << " resources=" << resources->fingerprint()
                          << " boot-bank=" << b->boot_bank()->fingerprint() << "\n";
                std::cout << revision << " roots=" << bundle.manifest.content.size()
                          << " payloads=" << bundle.manifest.payloads.size() << " export-ms=" << export_ms
                          << " profile-ms=" << profile_ms << " runtime-ms=" << runtime_ms
                          << " two-worlds-ms=" << worlds_ms << " warm-runtime-ms=" << warm_ms
                          << " aggregate-files=2 worker=0\n";
            }
            check(track_state == sha256(read_file(library / "track-catalog.json", MiB)));
            check(char_state == sha256(read_file(library / "character-catalog.json", MiB)));
            std::filesystem::remove_all(root);
            std::cout << checks << " installed-library isolation checks passed.\n";
            return 0;
        }
        if (argc == 7 && std::string_view(argv[1]) == "--benchmark-prepare") {
            root = private_storage_path(std::filesystem::current_path() /
                                        ("online-prepare-benchmark-" +
                                         std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())));
            check(std::filesystem::create_directory(root));
            std::filesystem::create_directory(root / "payloads");
            const auto bundle = export_host(utf8_path(argv[4]), {}, "us.v77", true);
            check(!bundle.manifest.payloads.empty());
            const auto largest = std::max_element(bundle.manifest.payloads.begin(), bundle.manifest.payloads.end(),
                                                  [](const auto& a, const auto& b) { return a.size < b.size; });
            Manifest sample;
            sample.revision = "us.v77";
            sample.payloads.push_back(*largest);
            for (const auto& c : bundle.manifest.content)
                if (c.payload == largest->digest)
                    sample.content.push_back(c);
            write_new_file(root / "payloads" / largest->digest, *bundle.payloads.at(largest->digest));
            const std::vector<std::filesystem::path> roms{utf8_path(argv[2]), utf8_path(argv[3])};
            std::string fingerprint;
            for (unsigned attempt = 0; attempt < 2; ++attempt) {
                const auto cache = root / (attempt ? "optimized" : "baseline");
                std::filesystem::create_directory(cache);
                const auto start = std::chrono::steady_clock::now();
                const auto profile =
                    prepare_profile(sample, root / "payloads", roms, cache, utf8_path(argv[5 + attempt]));
                const auto duration =
                    std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start)
                        .count();
                const auto ready = RuntimeResources::prepare(profile, roms.front());
                if (attempt)
                    check(ready->fingerprint() == fingerprint);
                else
                    fingerprint = ready->fingerprint();
                std::cout << (attempt ? "optimized" : "baseline") << " preparation-ms=" << duration
                          << " payload-bytes=" << largest->size << " roots=" << sample.content.size() << '\n';
            }
            std::filesystem::remove_all(root);
            return 0; // Exclusively created fixture.
        }
        if (argc == 6 && std::string_view(argv[1]) == "--v80-from-prepared") {
            // Reuse only the private source library's retained reviews. Still
            // reconstruct every selected course/character in a fresh profile.
            root = std::filesystem::absolute(
                std::filesystem::current_path() /
                ("online-profile-check-" +
                 std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())));
            check(std::filesystem::create_directory(root));
            std::filesystem::create_directory(root / "payloads");
            std::filesystem::create_directory(root / "online");
            const auto bundle = export_host(utf8_path(argv[2]), {}, "us.v80", true);
            check(!bundle.manifest.content.empty());
            for (const auto& [id, data] : bundle.payloads)
                write_new_file(root / "payloads" / id, *data);
            const std::vector<std::filesystem::path> roms{utf8_path(argv[3]), utf8_path(argv[4])};
            const auto profile =
                prepare_profile(bundle.manifest, root / "payloads", roms, root / "online", utf8_path(argv[5]), {},
                                [](auto stage) { std::cout << stage << '\n'; });
            validate_profile(*profile);
            ++checks;
            const auto ready = with_matching_game_pak(
                roms, profile->manifest.revision, {}, [](const auto& path) { return dkr::runtime::rom::inspect(path); },
                [&](const auto& path) { return RuntimeResources::prepare(profile, path); });
            auto a = ready->new_session(), b = ready->new_session();
            check(a != b && a->checkpoint() == b->checkpoint());
            check(a->characters()->characters.size() ==
                  std::count_if(bundle.manifest.content.begin(), bundle.manifest.content.end(),
                                [](const auto& item) { return item.kind == Kind::Character; }));
            check(a->tracks().size() == std::count_if(bundle.manifest.content.begin(), bundle.manifest.content.end(),
                                                      [](const auto& item) { return item.kind == Kind::Track; }));
            std::filesystem::remove_all(private_storage_path(root));
            std::cout << "us.v80: " << bundle.manifest.content.size()
                      << " complete selected roots reconstructed and runtime-prepared.\n";
            return 0;
        }
        if ((argc == 5 || argc == 6) &&
            (std::string_view(argv[1]) == "--cached-runtime" || std::string_view(argv[1]) == "--retain-cached" ||
             std::string_view(argv[1]) == "--validate-kept")) {
            auto profile = std::make_shared<Profile>();
            const auto rom = utf8_path(argv[3]);
            const auto pak = dkr::runtime::rom::inspect(rom);
            profile->manifest =
                export_host(utf8_path(argv[4]), {}, std::string(asset_revision(pak.revision)), true).manifest;
            profile->digest = identity(profile->manifest);
            profile->directory = utf8_path(argv[2]);
            validate_profile(*profile);
            std::cerr << "Cached profile verified; preparing actual runtime resources.\n";
            if (std::string_view(argv[1]) != "--cached-runtime") {
                const bool validate_only = std::string_view(argv[1]) == "--validate-kept";
                if (validate_only && argc != 6)
                    throw Error("Supply the private kept fixture to validate.");
                root = validate_only
                           ? utf8_path(argv[5])
                           : std::filesystem::absolute(
                                 std::filesystem::current_path() /
                                 ("offline-keep-check-" +
                                  std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())));
                if (!validate_only) {
                    std::filesystem::create_directory(root);
                    retain_profile(*profile, root / "legacy", root / "tracks");
                }
                check(
                    TrackCatalog::selected_items(root / "legacy", profile->manifest.revision, TrackCatalog::Kind::Track)
                        .empty());
                check(TrackCatalog::selected_items(root / "legacy", profile->manifest.revision,
                                                   TrackCatalog::Kind::Character)
                          .empty());
                const auto reviews = std::distance(std::filesystem::directory_iterator(root / "legacy" / "reviews"),
                                                   std::filesystem::directory_iterator{});
                check(reviews == profile->manifest.payloads.size());
                if (!validate_only)
                    retain_profile(*profile, root / "legacy", root / "tracks");
                check(reviews == std::distance(std::filesystem::directory_iterator(root / "legacy" / "reviews"),
                                               std::filesystem::directory_iterator{}));
                TrackCatalog characters(TrackCatalog::Kind::Character), tracks;
                characters.configure(root / "legacy", {});
                tracks.configure(root / "legacy", {});
                const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
                while ((characters.snapshot()->busy || tracks.snapshot()->busy) &&
                       std::chrono::steady_clock::now() < deadline)
                    std::this_thread::sleep_for(std::chrono::milliseconds(10));
                check(!characters.snapshot()->busy && !tracks.snapshot()->busy);
                check(characters.snapshot()->succeeded && tracks.snapshot()->succeeded);
                // A reviewed xdelta can contain additional, host-disabled
                // roots and both revision variants. The whole reviewed patch
                // is retained, but every new root must stay inactive.
                for (const auto* catalog : {characters.snapshot().get(), tracks.snapshot().get()})
                    for (const auto& item : catalog->tracks)
                        check(!item.enabled && !item.hidden);
                for (const auto& content : profile->manifest.content) {
                    const auto catalog = content.kind == Kind::Character ? characters.snapshot() : tracks.snapshot();
                    check(std::any_of(catalog->tracks.begin(), catalog->tracks.end(), [&](const auto& item) {
                        return item.id == content.id && item.bank == content.bank && item.artifact == content.artifact;
                    }));
                }
                std::cout << profile->manifest.content.size() << " required production roots visible and inactive; "
                          << reviews << " reviewed patches retained and deduplicated.\n";
                if (!validate_only)
                    std::filesystem::remove_all(private_storage_path(root));
                return 0;
            }
            const auto resources = RuntimeResources::prepare(profile, rom);
            std::cerr << "Resources ready; creating independent worlds.\n";
            auto a = resources->new_session(), b = resources->new_session();
            check(a != b && a->checkpoint() == b->checkpoint());
            std::cout << "Cached production mod runtime verified.\n";
            return 0;
        }
        // Match the launcher: it passes a normal config path, not \\?\.
        // Production boundaries must handle their own deep staging paths.
        root = std::filesystem::absolute(
            std::filesystem::current_path() /
            ("online-profile-check-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())));
        check(std::filesystem::create_directory(root));
        std::filesystem::create_directory(root / "payloads");
        const auto lab = root / utf8_path("course-\xE2\x98\x83.dkrmap");
        std::filesystem::create_directory(lab);
        std::filesystem::create_directory(lab / "headers");
        write(lab / "manifest.json",
              {{"schemaVersion", 1},
               {"id", "online-test"},
               {"name", "Online Test"},
               {"adds", nlohmann::json::array({{{"section", "LEVEL_HEADERS"}, {"file", "headers/header.bin"}}})}});
        Bytes header(200, 0);
        header[0] = 6;
        header[0x4E] = 1;
        header[0x37] = 73;
        header[0xBB] = 5;
        write_new_file(lab / "headers" / "header.bin", header);
        const auto lab_before = sha256(pack_track_lab(lab));
        const auto fixture_revision =
            argc >= 3 ? std::string(asset_revision(dkr::runtime::rom::inspect(utf8_path(argv[1])).revision))
                      : std::string("us.v77");
        auto bundle = export_host(root / "missing-legacy", {lab}, fixture_revision, true);
        check(bundle.manifest.content.size() == 1 && bundle.manifest.payloads.size() == 1);
        for (const auto& [id, data] : bundle.payloads)
            write_new_file(root / "payloads" / id, *data);
        check(lab_before == sha256(pack_track_lab(lab)));
        {
            // A native-only lobby has no reason to spawn a legacy executable
            // or require any ROM for file-only preparation.
            const auto native = root / "native-only";
            std::filesystem::create_directory(native);
            const auto prepared = prepare_profile(bundle.manifest, root / "payloads", {}, native, {});
            validate_profile(*prepared);
            check(profile_sources(*prepared).courses.size() == 1);
            std::stop_source stopped;
            stopped.request_stop();
            rejects([&] {
                prepare_track_lab_library(bundle.manifest, root / "payloads", root / "cancelled-native",
                                          stopped.get_token());
            });
            check(!std::filesystem::exists(root / "cancelled-native" / "verified.json"));
            auto bad = bundle.manifest;
            bad.payloads.front().digest = std::string(64, 'f');
            rejects([&] { prepare_track_lab_library(bad, root / "payloads", root / "bad-native"); });
        }
        if (argc >= 3) {
            const auto rom = utf8_path(argv[1]), worker = utf8_path(argv[2]);
            std::vector<std::filesystem::path> roms{rom};
            if (argc >= 4)
                roms.push_back(utf8_path(argv[3]));
            const auto online = root / "online";
            std::filesystem::create_directory(online);
            auto profile = prepare_profile(bundle.manifest, root / "payloads", roms, online, worker);
            check(profile->digest == identity(bundle.manifest));
            validate_profile(*profile);
            ++checks;
            {
                const auto raw = read_file(profile->directory / "sources.json", MaxManifestBytes);
                const auto original = nlohmann::json::parse(raw.begin(), raw.end());
                unsigned trial = 0;
                const auto bad_index = [&](nlohmann::json index) {
                    const auto bad = root / ("bad-source-" + std::to_string(trial++));
                    std::filesystem::create_directory(bad);
                    write(bad / "sources.json", index);
                    write(bad / "verified.json", {{"schema", ManifestSchema}, {"manifest", profile->digest}});
                    rejects([&] { validate_profile({profile->manifest, profile->digest, bad}); });
                };
                auto index = original;
                index["courses"] = nlohmann::json::array();
                bad_index(index);
                index = original;
                index["courses"].push_back(index["courses"][0]);
                bad_index(index);
                index = original;
                index["courses"][0] = "relative/path.dkrmap";
                bad_index(index);
                index = original;
                index["manifest"] = std::string(64, 'a');
                bad_index(index);
                index = original;
                index["legacy"].push_back({{"kind", 9}, {"library", "relative"}, {"id", "bad"}, {"group", "bad"}});
                bad_index(index);
            }
#ifdef _WIN32
            check(!root.native().starts_with(L"\\\\?\\"));
            check(profile->directory.native().starts_with(L"\\\\?\\"));
#endif
            auto again = prepare_profile(bundle.manifest, root / "payloads", roms, online, worker);
            check(again->directory == profile->directory);
            // A cancelled aggregate must not discard completed per-mod work.
            const auto expected_directory = private_storage_path(online / "source-profiles" / profile->digest);
            check(profile->directory == expected_directory);
            std::filesystem::remove_all(expected_directory); // private test fixture only
            bool payload_cache_hit = false;
            profile = prepare_profile(bundle.manifest, root / "payloads", roms, online, worker, {}, [&](auto stage) {
                if (stage.find("previously prepared assets") != stage.npos)
                    payload_cache_hit = true;
            });
            check(payload_cache_hit);
            validate_profile(*profile);
            ++checks;
            const auto resources = with_matching_game_pak(
                roms, profile->manifest.revision, {}, [](const auto& path) { return dkr::runtime::rom::inspect(path); },
                [&](const auto& path) { return RuntimeResources::prepare(profile, path); });
            auto first = resources->new_session(), second = resources->new_session();
            check(first != second && first->checkpoint() == second->checkpoint());
            check(resources->authored()->courses.size() == 1 && resources->authored()->courses[0].level_id < 128);
            const auto level = static_cast<unsigned>(resources->authored()->courses[0].level_id);
            check(first->boot_bank()->record(23, level)[0] == 1);
            check(first->boot_bank()->appended_courses() && first->boot_bank()->record_count(23) == level + 1);
            check(dkr::runtime::custom_tracks::tracks()
                      .empty()); // pure preparation never scans/publishes the offline list
            const auto offline = root / "offline", offline_labs = root / "offline-labs";
            std::filesystem::create_directory(offline);
            write(offline / "track-catalog.json", {{"schema", 1}, {"enabled", nlohmann::json::array()}});
            write(offline / "character-catalog.json", {{"schema", 1}, {"enabled", nlohmann::json::array()}});
            write_new_file(offline / "offline-save-sentinel", Bytes{1, 2, 3, 4});
            const auto state_before = read_file(offline / "track-catalog.json", MiB);
            retain_profile(*profile, offline, offline_labs);
            check(read_file(offline / "track-catalog.json", MiB) == state_before);
            check(read_file(offline / "offline-save-sentinel", 16) == Bytes({1, 2, 3, 4}));
            dkr::runtime::custom_tracks::scan(offline_labs);
            auto kept = dkr::runtime::custom_tracks::tracks();
            check(kept.size() == 1 && kept[0].kept_online && !kept[0].enabled);
            check(lab_before == sha256(pack_track_lab(kept[0].source)));
            {
                const auto direct_online = root / "direct-course-online";
                std::filesystem::create_directory(direct_online);
                unsigned worker_stages = 0;
                const auto direct = prepare_profile(
                    bundle.manifest, root / "payloads", roms, direct_online, worker, {},
                    [&](auto stage) {
                        if (stage.find("Reconstructing locally owned assets") != stage.npos)
                            ++worker_stages;
                    },
                    {}, offline_labs);
                check(worker_stages == 0);
                const auto sources = profile_sources(*direct);
                check(sources.courses.size() == 1);
                check(sources.courses[0] == private_storage_path(kept[0].source));
                const auto ready = RuntimeResources::prepare(direct, rom);
                check(ready->fingerprint() == resources->fingerprint());
                const auto index_time = std::filesystem::last_write_time(direct->directory / "sources.json");
                const auto rejoin = prepare_profile(bundle.manifest, root / "payloads", roms, direct_online, worker, {},
                                                    {}, {}, offline_labs);
                check(rejoin->digest == direct->digest && rejoin->directory == direct->directory);
                check(std::filesystem::last_write_time(rejoin->directory / "sources.json") == index_time);
                check(profile_sources(*rejoin).courses[0] == private_storage_path(kept[0].source));
            }
            const auto reused_labs = root / "reuse-lab-payloads";
            std::filesystem::create_directory(reused_labs);
            cache_installed_payloads(bundle.manifest, reused_labs, {}, {}, offline_labs);
            const auto warm = cache_installed_payloads(bundle.manifest, reused_labs, {}, {}, offline_labs);
            check(!warm.empty() && warm.size() == bundle.manifest.payloads.size());
            for (const auto& p : bundle.manifest.payloads) {
                check(warm.contains(p.digest));
                check(cached_payload(reused_labs, p));
            }
            const auto& damaged = bundle.manifest.payloads.front();
            std::filesystem::resize_file(reused_labs / damaged.digest, 0);
            const auto repaired = cache_installed_payloads(bundle.manifest, reused_labs, {}, {}, offline_labs);
            check(!repaired.contains(damaged.digest) && cached_payload(reused_labs, damaged));
            check(lab_before == sha256(pack_track_lab(kept[0].source)));
            std::string activation_error;
            check(dkr::runtime::custom_tracks::set_enabled(kept[0].id, true, activation_error));
            dkr::runtime::custom_tracks::scan(offline_labs);
            check(dkr::runtime::custom_tracks::tracks()[0].enabled);
            retain_profile(*profile, offline, offline_labs); // Reuse without resetting an existing user's activation.
            dkr::runtime::custom_tracks::scan(offline_labs);
            check(dkr::runtime::custom_tracks::tracks().size() == 1 &&
                  dkr::runtime::custom_tracks::tracks()[0].enabled);
            check(dkr::runtime::custom_tracks::set_kept_enabled(kept[0].id, false, activation_error));
            dkr::runtime::custom_tracks::scan(offline_labs);
            check(!dkr::runtime::custom_tracks::tracks()[0].enabled);
            auto unverified = *profile;
            unverified.digest = std::string(64, 'a');
            rejects([&] { retain_profile(unverified, root / "must-not-publish", root / "must-not-publish-tracks"); });
            check(!std::filesystem::exists(root / "must-not-publish"));
            std::stop_source cancelled;
            cancelled.request_stop();
            rejects([&] {
                retain_profile(*profile, root / "cancelled", root / "cancelled-tracks", cancelled.get_token());
            });
            check(!std::filesystem::exists(root / "cancelled"));
            dkr::runtime::custom_tracks::scan(root / "empty-library");
            check(!std::filesystem::exists(root / "missing-legacy") && lab_before == sha256(pack_track_lab(lab)));
            auto altered = *profile;
            altered.manifest.custom_ai = false;
            rejects([&] { validate_profile(altered); });
            if (argc >= 5) {
                const auto library = utf8_path(argv[4]);
                const auto track_state = sha256(read_file(library / "track-catalog.json", MiB));
                const auto char_state = sha256(read_file(library / "character-catalog.json", MiB));
                std::filesystem::path character_host;
                for (const auto* revision : {"us.v77", "us.v80"}) {
                    // The existing offline library need not contain prepared
                    // v80 course variants. Never silently use v77 banks there.
                    // Qualify the revision-independent characters separately.
                    auto host = export_host(character_host.empty() ? library : character_host, {}, revision, true);
                    check(!host.manifest.content.empty());
                    std::uint64_t bytes = 0;
                    for (const auto& [id, data] : host.payloads) {
                        bytes += data->size();
                        check(sha256(*data) == id);
                        if (!std::filesystem::exists(root / "payloads" / id))
                            write_new_file(root / "payloads" / id, *data);
                    }
                    check(bytes == transfer_size(host.manifest));
                    auto prepared = prepare_profile(host.manifest, root / "payloads", roms, online, worker, {},
                                                    [](auto stage) { std::cout << stage << '\n'; });
                    validate_profile(*prepared);
                    ++checks;
                    const auto kept_root = root / (std::string("kept-") + revision);
                    retain_profile(*prepared, kept_root, root / (std::string("kept-labs-") + revision));
                    // Reuse inactive installed mods without changing activation.
                    const auto reused_online = root / (std::string("reuse-online-") + revision);
                    std::filesystem::create_directory(reused_online);
                    const auto reused_payloads = root / (std::string("reuse-payloads-") + revision);
                    std::filesystem::create_directory(reused_payloads);
                    cache_installed_payloads(host.manifest, reused_payloads, kept_root);
                    for (const auto& p : host.manifest.payloads)
                        check(cached_payload(reused_payloads, p));
                    unsigned worker_stages = 0, installed_stages = 0;
                    const auto reused = prepare_profile(
                        host.manifest, reused_payloads, roms, reused_online, worker, {},
                        [&](auto stage) {
                            if (stage.find("Reconstructing locally owned assets") != stage.npos)
                                ++worker_stages;
                            if (stage.find("Reusing matching installed assets") != stage.npos)
                                ++installed_stages;
                        },
                        kept_root);
                    check(worker_stages == 0 && installed_stages == host.manifest.payloads.size());
                    validate_profile(*reused);
                    ++checks;
                    check(TrackCatalog::selected_items(kept_root, revision, TrackCatalog::Kind::Character).empty());
                    check(TrackCatalog::selected_items(kept_root, revision, TrackCatalog::Kind::Track).empty());
                    check(TrackCatalog::selected_items(kept_root, revision, TrackCatalog::Kind::Character).empty());
                    check(std::filesystem::directory_iterator(kept_root / "reviews") !=
                          std::filesystem::directory_iterator{});
                    retain_profile(*prepared, kept_root, root / (std::string("kept-labs-") + revision));
                    ++checks;
                    retain_profile(*reused, kept_root, root / (std::string("kept-labs-") + revision));
                    ++checks;
                    const auto match_rom = std::find_if(roms.begin(), roms.end(), [&](const auto& r) {
                        auto bytes = read_file(r, MaxImage);
                        canonicalize_rom(bytes);
                        return verified_revision(bytes) == revision;
                    });
                    check(match_rom != roms.end());
                    const auto ready = with_matching_game_pak(
                        roms, prepared->manifest.revision, {},
                        [](const auto& path) { return dkr::runtime::rom::inspect(path); },
                        [&](const auto& path) { return RuntimeResources::prepare(prepared, path); });
                    auto host_world = ready->new_session(), client_world = ready->new_session();
                    check(host_world != client_world && host_world->checkpoint() == client_world->checkpoint());
                    check(host_world->characters() &&
                          host_world->characters()->characters.size() ==
                              std::count_if(host.manifest.content.begin(), host.manifest.content.end(),
                                            [](const auto& item) { return item.kind == Kind::Character; }));
                    check(host_world->tracks().size() ==
                          std::count_if(host.manifest.content.begin(), host.manifest.content.end(),
                                        [](const auto& c) { return c.kind == Kind::Track; }));
                    std::cout << revision << ": " << host.manifest.content.size()
                              << " selected roots reconstructed/verified, " << bytes << " patch bytes.\n";
                    if (character_host.empty()) {
                        // This copy is test-fixture setup, not a production
                        // entry point. Keep its own deep files long-path-safe;
                        // public prepare_profile inputs above remain ordinary.
                        character_host = private_storage_path(root / "character-host");
                        std::filesystem::create_directory(character_host);
                        retain_profile(*prepared, character_host, root / "character-host-labs");
                        std::set<std::string> enabled;
                        for (const auto& content : prepared->manifest.content)
                            if (content.kind == Kind::Character)
                                enabled.insert(content.id);
                        write(character_host / "character-catalog.json", {{"schema", 1}, {"enabled", enabled}});
                    }
                }
                check(track_state == sha256(read_file(library / "track-catalog.json", MiB)));
                check(char_state == sha256(read_file(library / "character-catalog.json", MiB)));
            }
        }
        std::filesystem::remove_all(private_storage_path(root));
        std::cout << checks << " isolated profile checks passed. No game window opened.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        if (!root.empty())
            std::cerr << "Private fixture retained for diagnostics.\n";
        return 1;
    }
}
