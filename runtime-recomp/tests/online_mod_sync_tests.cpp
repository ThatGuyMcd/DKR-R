#include "online_mod_sync.hpp"
#include "online_library_sync.hpp"
#include "online_mod_runtime.hpp"
#include "online_game_pak.hpp"
#include "legacy_character_artifact.hpp"
#include <json/json.hpp>
#include <deque>
#include <iostream>
#include <chrono>
#include <fstream>
#include <source_location>
#include <cstdlib>
using namespace dkr::mods;
using namespace dkr::mods::online;
namespace {
unsigned checks = 0;
void check(bool value, const std::source_location& site = std::source_location::current()) {
    if (!value)
        throw Error("Online sync assertion " + std::to_string(checks) + " at line " + std::to_string(site.line()));
    ++checks;
}
struct Hub {
    std::mutex mutex;
    Bytes manifest_reply;
    unsigned payload_requests = 0;
    bool hosting = false, game_active = false;
    unsigned host_slot = 0;
    std::optional<SyncOffer> offer;
    std::array<std::deque<SyncPacket>, 4> packets;
    std::array<bool, 4> admitted{}, verified{}, left{}, consent_dropped{}, prepare_dropped{}, chunk_dropped{};
    std::array<std::uint64_t, 4> payload_bytes{};
    std::array<std::string, 4> failure_reason;
    std::array<unsigned, 4> leave_calls{};
    std::array<unsigned, 4> progress_reports{};
};
class Link : public SyncLink {
  public:
    Link(Hub& hub, unsigned slot) : hub_(hub), slot_(slot) {}
    SyncNetworkView view() const override {
        std::lock_guard lock(hub_.mutex);
        SyncNetworkView result;
        result.host = slot_ == hub_.host_slot;
        result.hosting = result.host && hub_.hosting;
        result.joining = !result.host && !hub_.admitted[slot_] && !hub_.left[slot_];
        result.game_active = hub_.game_active;
        result.session_active = hub_.hosting || hub_.game_active;
        result.lobby = !result.host && hub_.admitted[slot_];
        result.failed = hub_.left[slot_];
        result.failure_reason = hub_.failure_reason[slot_];
        if (!result.host && hub_.hosting)
            result.offer = hub_.offer;
        for (unsigned i = 0; i < 4; ++i)
            if (i != hub_.host_slot && !hub_.admitted[i] && !hub_.left[i])
                result.preparing_requests.push_back(i);
        return result;
    }
    bool receive(SyncPacket& out) override {
        std::lock_guard lock(hub_.mutex);
        auto& queue = hub_.packets[slot_];
        if (queue.empty())
            return false;
        out = std::move(queue.front());
        queue.pop_front();
        return true;
    }
    std::size_t chunk_budget() const override {
        return 826;
    }
    bool send(std::uint64_t target, View data, bool, std::string& error) override {
        std::lock_guard lock(hub_.mutex);
        error.clear();
        const auto op = decode_message(data);
        const bool host = slot_ == hub_.host_slot;
        const auto to = host ? static_cast<unsigned>(target) : hub_.host_slot;
        if (to >= 4 || hub_.packets[to].size() >= 32)
            return false;
        if (!host && op.operation == Operation::PayloadRequest)
            ++hub_.payload_requests;
        if (!host && op.operation == Operation::ManifestRequest && !hub_.manifest_reply.empty()) {
            const auto& bytes = hub_.manifest_reply;
            if (op.total != bytes.size() || op.offset >= bytes.size() || bytes.size() > chunk_budget())
                return false;
            Message response{Operation::ManifestChunk,
                             op.manifest,
                             op.payload,
                             op.offset,
                             op.total,
                             Bytes(bytes.begin() + op.offset, bytes.end())};
            hub_.packets[slot_].push_back({hub_.host_slot, 0, encode_message(response)});
            return true;
        }
        if (!host && op.operation == Operation::Progress)
            ++hub_.progress_reports[slot_];
        if (!host && op.operation == Operation::Consent && !hub_.consent_dropped[slot_]) {
            hub_.consent_dropped[slot_] = true;
            return true;
        }
        if (!host && op.operation == Operation::Preparing && !hub_.prepare_dropped[slot_]) {
            hub_.prepare_dropped[slot_] = true;
            return true;
        }
        if (host && op.operation == Operation::PayloadChunk) {
            hub_.payload_bytes[to] += op.bytes.size();
            if (op.offset == 826 && !hub_.chunk_dropped[to]) {
                hub_.chunk_dropped[to] = true;
                return true;
            }
        }
        hub_.packets[to].push_back({slot_, host ? 0 : slot_, Bytes(data.begin(), data.end())});
        return true;
    }
    bool verify_local(std::string_view digest, std::string_view resources, std::string&) override {
        std::lock_guard lock(hub_.mutex);
        if (!valid_digest(resources) || slot_ == hub_.host_slot || !hub_.offer || digest != hub_.offer->digest)
            return false;
        hub_.verified[slot_] = true;
        return true;
    }
    bool admit(std::uint64_t slot, std::string_view digest, std::string_view resources, std::string&) override {
        std::lock_guard lock(hub_.mutex);
        if (!valid_digest(resources) || slot >= 4 || !hub_.verified[slot] || !hub_.offer ||
            digest != hub_.offer->digest)
            return false;
        hub_.admitted[slot] = true;
        return true;
    }
    void reject(std::uint64_t slot, std::string_view) override {
        std::lock_guard lock(hub_.mutex);
        if (slot < 4)
            hub_.left[slot] = true;
    }
    void leave(std::string_view) override {
        std::lock_guard lock(hub_.mutex);
        ++hub_.leave_calls[slot_];
        hub_.left[slot_] = true;
    }

  private:
    Hub& hub_;
    unsigned slot_;
};
void write(const std::filesystem::path& path, const nlohmann::json& doc) {
    const auto text = doc.dump();
    write_new_file(path, View(reinterpret_cast<const std::uint8_t*>(text.data()), text.size()));
}
SyncView wait(ModSync& sync, SyncPhase wanted, std::chrono::seconds timeout = std::chrono::seconds(30)) {
    const auto until = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < until) {
        const auto view = sync.snapshot();
        if (view.phase == wanted)
            return view;
        if (view.phase == SyncPhase::Failed)
            throw Error(view.error);
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    throw Error("Timed out waiting for the online mod sync phase.");
}
SyncView wait_kept(ModSync& sync) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (std::chrono::steady_clock::now() < deadline) {
        auto view = sync.snapshot();
        if (view.phase == SyncPhase::Failed)
            throw Error(view.error);
        // Admission finishes before the deliberately asynchronous offline copy.
        if (view.phase == SyncPhase::Verified && (view.kept_offline || !view.keep_error.empty()))
            return view;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    throw Error("The admitted client's offline copy did not finish.");
}
void promote(ModSync& sync, const SyncSettings& settings) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (std::chrono::steady_clock::now() < deadline) {
        std::string error;
        if (sync.promote_cached_host(settings, error))
            return;
        if (!error.empty())
            throw Error(error);
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    throw Error("The verified mod worker did not retire before promotion.");
}
} // namespace
int main(int argc, char** argv) {
    if (argc != 3 && argc != 4) {
        std::cerr
            << "Supply a private original ROM, packaged worker, and optionally a worker without online preparation. No game is started.\n";
        return 2;
    }
    std::filesystem::path root;
    try {
        // Use ordinary paths just like host/client launcher settings. Tests
        // must not hide missing long-path normalization in production.
        root = std::filesystem::absolute(
            std::filesystem::current_path() /
            ("online-sync-check-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())));
        check(std::filesystem::create_directory(root));
        const auto lab = root / "test.dkrmap";
        std::filesystem::create_directory(lab);
        write(lab / "manifest.json",
              {{"schemaVersion", 1},
               {"id", "sync-test"},
               {"name", "Sync Test"},
               {"description", std::string(80000, 'x')},
               {"adds", nlohmann::json::array({{{"section", "LEVEL_HEADERS"}, {"file", "header.bin"}}})}});
        Bytes header(200);
        header[0] = 6;
        header[0x4E] = 1;
        header[0x37] = 73;
        header[0xBB] = 5;
        write_new_file(lab / "header.bin", header);
        const auto before = sha256(pack_track_lab(lab));
        Hub hub;
        {
            // A live viewer need never be observed in Lobby. Exercise the
            // production worker thread and all normal verification gates.
            struct LiveViewer : Link {
                using Link::Link;
                SyncNetworkView view() const override {
                    auto network = Link::view();
                    network.lobby = false;
                    return network;
                }
            };
            for (int scenario = 0; scenario < 3; ++scenario) {
                Hub live;
                live.admitted[1] = true;
                live.game_active = true;
                live.hosting = true;
                LiveViewer link(live, 1);
                ModSync client(link);
                SyncSettings opts{root / ("viewer-" + std::to_string(scenario)), utf8_path(argv[2]),
                                  {utf8_path(argv[1])}};
                if (scenario == 1)
                    opts.official_manifest = std::string(64, 'a');
                if (scenario == 2)
                    live.offer = SyncOffer{std::string(64, 'b'), 512};
                check(client.watch_client(opts, [](auto, std::stop_token) -> std::shared_ptr<const RuntimeResources> {
                    throw Error("No viewer content has been requested.");
                }));
                auto status = wait(client, scenario ? SyncPhase::Failed : SyncPhase::Verified, std::chrono::seconds(3));
                if (scenario == 0)
                    check(!status.manifest && !status.runtime && status.error.empty());
                else if (scenario == 1)
                    check(status.error == "The official room did not supply its selected content.");
                else
                    check(status.error == "Lobby admission preceded complete local mod preparation.");
            }
        }
        {
            // Real sessions can reject settings before offering any mods.
            // Keep that rejection (and its one-click sync offer) intact rather
            // than disconnecting again with a generic mod-transfer message.
            Hub rejected;
            rejected.left[1] = true;
            rejected.failure_reason[1] = "Magic Codes do not match.|magic:2:0";
            Link rejected_link(rejected, 1);
            ModSync client(rejected_link);
            RuntimePreparation never = [](auto, std::stop_token) -> std::shared_ptr<const RuntimeResources> {
                throw Error("Rejected admission must not reconstruct content.");
            };
            check(client.watch_client({root / "rejected-cache", utf8_path(argv[2]), {utf8_path(argv[1])}}, never));
            const auto failure = wait(client, SyncPhase::Failed);
            check(failure.error == rejected.failure_reason[1]);
            {
                std::lock_guard lock(rejected.mutex);
                check(rejected.leave_calls[1] == 0);
            }
        }
        {
            Link host_link(hub, 0), a_link(hub, 1), b_link(hub, 2), c_link(hub, 3);
            ModSync host(host_link), a(a_link), b(b_link), c(c_link);
            const auto settings = [&](unsigned slot) {
                return SyncSettings{root / ("cache-" + std::to_string(slot)),
                                    utf8_path(argv[2]),
                                    {utf8_path(argv[1])},
                                    root / ("offline-" + std::to_string(slot)),
                                    root / ("offline-tracks-" + std::to_string(slot))};
            };
            write_new_file(root / "offline-3", Bytes{7}); // Failure to keep a copy must not block admission.
            // Use the exact launcher selection boundary and real immutable
            // runtime reconstruction, not receipt/profile metadata as proof.
            const auto imported = utf8_path(argv[1]);
            const auto revision = std::string(asset_revision(dkr::runtime::rom::inspect(imported).revision));
            check(!revision.empty());
            RuntimePreparation proof = [&](auto profile,
                                           std::stop_token stop) -> std::shared_ptr<const RuntimeResources> {
                return with_matching_game_pak(
                    {imported}, profile->manifest.revision, stop,
                    [](const auto& path) { return dkr::runtime::rom::inspect(path); },
                    [&](const auto& path) { return RuntimeResources::prepare(profile, path, stop); });
            };
            if (const char* folder = std::getenv("DKR_TEST_LARGE_LOBBY")) {
                std::vector<std::filesystem::path> tracks;
                for (const auto& file : std::filesystem::directory_iterator(utf8_path(folder)))
                    if (file.is_directory() && file.path().extension() == ".dkrmap")
                        tracks.push_back(file.path());
                Hub large;
                Link source(large, 0);
                ModSync session(source);
                check(session.prepare_host(settings(4), root / "missing-legacy", tracks, revision, true, proof));
                const auto ready = wait(session, SyncPhase::HostReady, std::chrono::seconds(90));
                check(ready.profile && ready.runtime && ready.total > 256ULL * MiB &&
                      ready.manifest->payloads.size() == tracks.size());
                std::cout << "Host ready with " << tracks.size() << " courses, " << ready.total << " bytes.\n";
                session.cancel();
            }
            check(!host.prepare_host(settings(0), root / "missing-legacy", {lab}, revision, true, {}));
            check(host.prepare_host(settings(0), root / "missing-legacy", {lab}, revision, true, proof));
            const auto ready = wait(host, SyncPhase::HostReady);
            {
                std::lock_guard lock(hub.mutex);
                hub.offer =
                    SyncOffer{identity(*ready.manifest), static_cast<std::uint32_t>(encode(*ready.manifest).size())};
                hub.hosting = true;
            }
            check(a.watch_client(settings(1), proof));
            const auto missing = [&](unsigned slot) {
                auto cfg = settings(slot);
                cfg.player_hosted = true;
                cfg.library = [](const Manifest& offer, const auto&, const auto&, std::stop_token stop, const auto&) {
                    library::check_results(offer, {library::NoMatch}, stop);
                };
                return cfg;
            };
            check(b.watch_client(missing(2), proof));
            check(c.watch_client(missing(3), proof));
            wait(a, SyncPhase::Review);
            wait(b, SyncPhase::Review);
            wait(c, SyncPhase::Review);
            {
                std::lock_guard lock(hub.mutex);
                check(hub.payload_bytes[1] == 0 && hub.payload_bytes[2] == 0 && hub.payload_bytes[3] == 0);
            }
            b.consent(true);
            c.consent(true);
            for (auto* peer : {&b, &c}) {
                const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(10);
                while (!peer->snapshot().host_files && std::chrono::steady_clock::now() < until)
                    std::this_thread::sleep_for(std::chrono::milliseconds(5));
                const auto pending = peer->snapshot();
                check(pending.host_files && pending.host_files->size() == 1 && pending.host_files->contains(before));
                peer->consent(true);
                peer->consent_host_files("stale", true);
                check(peer->snapshot().phase == SyncPhase::Review);
            }
            {
                std::lock_guard lock(hub.mutex);
                check(hub.payload_bytes[2] == 0 && hub.payload_bytes[3] == 0);
            }
            b.consent_host_files(ready.offer, false);
            c.consent_host_files(ready.offer, true);
            a.consent(true);
            const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(20);
            bool observed_progress = false;
            while (std::chrono::steady_clock::now() < until && !observed_progress) {
                for (const auto& peer : host.snapshot().peers)
                    if (peer.request == 1 && peer.phase == ProgressPhase::Downloading) {
                        check(peer.total == ready.total && peer.received <= peer.total && !peer.stage.empty());
                        observed_progress = true;
                        break;
                    }
                if (a.snapshot().phase == SyncPhase::Failed)
                    throw Error(a.snapshot().error);
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
            check(observed_progress);
            const auto first = wait_kept(a), third = wait(c, SyncPhase::Verified);
            check(first.profile && first.runtime && third.profile && third.runtime);
            check(first.profile->digest == ready.profile->digest && third.profile->digest == ready.profile->digest);
            check(first.kept_offline && first.keep_error.empty());
            check(!third.kept_offline && third.keep_error.empty() && read_file(root / "offline-3", 16) == Bytes{7});
            check(std::filesystem::exists(root / "offline-tracks-1"));
            {
                std::lock_guard lock(hub.mutex);
                check(hub.admitted[1] && hub.admitted[3] && !hub.admitted[2]);
                check(hub.left[2] && hub.payload_bytes[2] == 0);
                check(hub.consent_dropped[1] && hub.prepare_dropped[1] && hub.chunk_dropped[1]);
            }
            {
                std::lock_guard lock(hub.mutex);
                check(hub.progress_reports[1] > 1 && hub.progress_reports[3] > 1);
            }
            check(!std::filesystem::exists(root / "missing-legacy"));
            check(before == sha256(pack_track_lab(lab)));
            validate_profile(*first.profile);
            validate_profile(*third.profile);
            checks += 2;
            // A completed match must not destroy the host uploader. Keep its
            // bundle pinned, send nothing during play, then admit a new racer
            // on return to the SAME lobby without preparing it again.
            std::uint64_t sent = 0;
            {
                std::lock_guard lock(hub.mutex);
                hub.hosting = false;
                hub.game_active = true;
                sent = hub.payload_bytes[1] + hub.payload_bytes[2] + hub.payload_bytes[3];
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(250));
            {
                std::lock_guard lock(hub.mutex);
                check(sent == hub.payload_bytes[1] + hub.payload_bytes[2] + hub.payload_bytes[3]);
                hub.game_active = false;
                hub.hosting = true;
                hub.left[2] = false;
                hub.verified[2] = false;
                hub.packets[2].clear();
            }
            check(b.watch_client(settings(2), proof));
            wait(b, SyncPhase::Review);
            b.consent(true, false);
            const auto rematch = wait(b, SyncPhase::Verified);
            check(rematch.profile && rematch.profile->digest == ready.profile->digest && rematch.runtime);
            check(!rematch.kept_offline && rematch.keep_error.empty() && !std::filesystem::exists(root / "offline-2"));
            {
                std::lock_guard lock(hub.mutex);
                check(hub.admitted[2]);
            }
            // Promote the exact verified client cache, then use it to serve a
            // fresh download after the lobby's authority changes.
            promote(a, settings(1));
            const auto promoted = wait(a, SyncPhase::HostReady);
            check(a.cached_host_active() && promoted.runtime == first.runtime &&
                  promoted.profile->digest == ready.profile->digest);
            {
                std::lock_guard lock(hub.mutex);
                hub.host_slot = 1;
                hub.admitted[0] = true;
                hub.admitted[2] = false;
                hub.verified[2] = false;
                hub.payload_bytes[2] = 0;
                hub.packets[2].clear();
            }
            auto transferred_settings = settings(2);
            transferred_settings.online_root = root / "after-transfer-cache";
            check(b.watch_client(transferred_settings, proof));
            wait(b, SyncPhase::Review);
            b.consent(true, false);
            const auto after_transfer = wait(b, SyncPhase::Verified);
            check(after_transfer.runtime && after_transfer.profile->digest == promoted.profile->digest);
            {
                std::lock_guard lock(hub.mutex);
                check(hub.admitted[2] && hub.payload_bytes[2] > 0);
            }
            // Retained profile metadata is not sufficient if a cached payload
            // changed after verification. The candidate must fail closed.
            check(!third.manifest->payloads.empty());
            const auto corrupt =
                private_storage_path(settings(3).online_root) / "payloads" / third.manifest->payloads.front().digest;
            {
                std::ofstream out(corrupt, std::ios::binary | std::ios::trunc);
                out << "changed";
            }
            promote(c, settings(3));
            const auto rejected = wait(c, SyncPhase::Verified);
            check(!rejected.error.empty() && !c.cached_host_active());
        }
        if (argc == 4) {
            Hub stale;
            Link client_link(stale, 1);
            ModSync client(client_link);
            const auto imported = utf8_path(argv[1]);
            const auto revision = std::string(asset_revision(dkr::runtime::rom::inspect(imported).revision));
            RuntimePreparation proof = [&](auto profile,
                                           std::stop_token stop) -> std::shared_ptr<const RuntimeResources> {
                return RuntimeResources::prepare(profile, imported, stop);
            };
            // TrackLab is prepared in process. Only a delta offer requires the
            // worker capability check. A rejected worker must precede any payload request.
            Manifest offer;
            offer.revision = revision;
            const auto hash = sha256(header);
            const auto id = sha256(Bytes{1});
            offer.payloads.push_back({PayloadKind::Xdelta, hash, revision, header.size(), "Example"});
            const auto artifact = sha256(Bytes{2});
            offer.content.push_back({Kind::Character, id, "Example", hash, artifact, id, CharacterAdapterVersion});
            stale.manifest_reply = encode(offer);
            check(stale.manifest_reply.size() <= client_link.chunk_budget());
            stale.offer = SyncOffer{identity(offer), static_cast<std::uint32_t>(stale.manifest_reply.size())};
            stale.hosting = true;
            check(client.watch_client({root / "stale-client", utf8_path(argv[3]), {imported}}, proof));
            wait(client, SyncPhase::Review);
            client.consent(true);
            const auto failure = wait(client, SyncPhase::Failed);
            check(failure.error.find("ModWorker") != std::string::npos &&
                  failure.error.find("entire new release") != std::string::npos);
            {
                std::lock_guard lock(stale.mutex);
                check(stale.payload_requests == 0 && stale.payload_bytes[1] == 0 && !stale.admitted[1] &&
                      stale.leave_calls[1] == 1);
            }
        }
        std::filesystem::remove_all(private_storage_path(root));
        std::cout
            << checks
            << " host/three-client consent/loss/retry/cancellation/profile checks passed. No game window opened.\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << "\nPrivate fixture retained for diagnosis.\n";
        return 1;
    }
}
