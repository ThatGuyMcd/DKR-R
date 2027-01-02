#include "online_presentation/local_pass.hpp"
#include "online_presentation/course_music.hpp"
#include "../runtime_audio_controls.hpp"
#include "netplay/session_links/menu_control.hpp"
#include "online_input_broker.hpp"
#include "online_stability/startup_transport.hpp"
#include "online_stability/flow_trace.hpp"
#include "online_stability/response_trace.hpp"
#include "vehicle_lighting/check.hpp"
#include "../rollback_policy.hpp"
#include "online_stability/live_delay.hpp"
#include "online_stability/host_settings_qualification.hpp"
#include "party_runtime.hpp"
#include "party_camera.hpp"
#include "vehicle_binding.hpp"
#include "../achievements.hpp"
#include "experimental_runtime.hpp"
#include "jointventure_policy.hpp"
#include "legacy_identity.hpp"
#include "../mods/sdk2_bridge.hpp"
#include "experimental_lobby_admission.hpp"
#include "experimental_checkpoint_hash.hpp"
#include "experimental_rollback.hpp"
#include "check_course.hpp"
#include "minigame_seats.hpp"
#include "../custom_tracks.hpp"
#include "state_cross_check.hpp"
#include "experimental_confirmed_output.hpp"
#include "owned_game.hpp"
#include "runtime_platform.hpp"
#include "runtime_ui.hpp"
#include "rt64_renderer.hpp"
#include "runtime_enhancements.hpp"
#include "save_manager.hpp"
#include "mods/online_mod_runtime.hpp"
#include "ultramodern/config.hpp"
#include "monocypher.h"
#if defined(__ANDROID__)
#include "graphics_health.hpp"
#include "../../android/android_platform.hpp"
#endif
#include <SDL.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <thread>
#include <tuple>

namespace dkr::runtime::netplay::experimental {
namespace {
std::mutex view_mutex;
RuntimeView view;
std::atomic<bool> requested_stop{false};
void report(RuntimeView v) {
    std::scoped_lock lock(view_mutex);
    view = std::move(v);
}
secure::Key digest(std::span<const std::uint8_t> bytes) {
    secure::Key r{};
    crypto_blake2b(r.data(), r.size(), bytes.data(), bytes.size());
    return r;
}
std::vector<std::uint8_t> read_rom(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file || file.tellg() != rom::kRetailRomSize)
        throw std::runtime_error("Cannot open the canonical ROM for owned play.");
    std::vector<std::uint8_t> b(rom::kRetailRomSize);
    file.seekg(0);
    if (!file.read(reinterpret_cast<char*>(b.data()), b.size()))
        throw std::runtime_error("Cannot read the canonical ROM for owned play.");
    return b;
}
class LobbyRoute final : public SessionTransport {
    DirectSession& lobby_;
    std::array<std::uint8_t, kMaximumPlayers> slots_{};
    unsigned count_ = 0;

  public:
    LobbyRoute(DirectSession& lobby, const LaunchDescriptor& d) : lobby_(lobby) {
        slots_.fill(255);
        for (std::uint8_t slot = 0; slot < kMaximumPlayers; ++slot)
            if (d.occupied(slot))
                slots_[count_++] = slot;
    }
    std::uint8_t owner(std::uint8_t slot) const {
        for (unsigned p = 0; p < count_; ++p)
            if (slots_[p] == slot)
                return std::uint8_t(p);
        return 255;
    }
    bool configuration(const secure::Key& incarnation, NetworkConfiguration& c, std::string& error) {
        NetworkConfiguration stable;
        if (!lobby_.owned_network_configuration(incarnation, stable, error))
            return false;
        c = stable;
        c.peers = {};
        for (unsigned p = 0; p < count_; ++p)
            if (stable.peers[slots_[p]].address) {
                c.peers[p] = stable.peers[slots_[p]];
                c.peers[p].address = LobbyAdmission::address(std::uint8_t(p));
            }
        return true;
    }
    bool open(std::uint16_t, std::string&) override {
        return false;
    }
    void close() override {}
    bool is_open() const override {
        return lobby_.owned_game_active();
    }
    std::uint16_t local_port() const override {
        return 0;
    }
    std::size_t maximum_plaintext_datagram_bytes() const override {
        return 12352;
    }
    DatagramSendStatus send_status(const PeerAddress& a, std::span<const std::uint8_t> b, TransportTrafficClass t,
                                   std::string& e) override {
        if (a.size != 4 || a.storage[0] != 'D' || a.storage[1] != 'K' || a.storage[2] != 'X' ||
            a.storage[3] >= count_) {
            e = "Invalid owned lobby destination.";
            return DatagramSendStatus::Error;
        }
        return lobby_.send_owned_packet(slots_[a.storage[3]], b, t, e);
    }
    bool receive(PeerAddress& a, std::vector<std::uint8_t>& b, std::string& e) override {
        DirectSession::OwnedPacket p;
        e.clear();
        if (!lobby_.owned_game_active()) {
            e = lobby_.runtime_view().status;
            return false;
        }
        if (!lobby_.take_owned_packet(p))
            return false;
        const auto index = owner(p.source);
        if (index == 255) {
            e = "Owned packet is outside the immutable lobby roster.";
            return false;
        }
        a = LobbyAdmission::address(index);
        b = std::move(p.bytes);
        return true;
    }
    DatagramSendStatus send_live_status(const PeerAddress& a, std::span<const std::uint8_t> b, std::uint8_t owner,
                                        std::string& e) override {
        if (a.size != 4 || a.storage[0] != 'D' || a.storage[1] != 'K' || a.storage[2] != 'X' ||
            a.storage[3] >= count_ || owner >= count_) {
            e = "Invalid owned live-input route.";
            return DatagramSendStatus::Error;
        }
        return lobby_.send_owned_packet(slots_[a.storage[3]], b, TransportTrafficClass::Realtime, e, owner);
    }
};
enum class OwnerStage : unsigned {
    Idle,
    Pump,
    Construct,
    Admit,
    PrepareTick,
    Capture,
    Restore,
    Tick,
    Commit,
    Boundary,
    PrepareScene,
    Publish,
    SaveSnapshot,
    SaveWrite
};
struct OwnerActivity {
    std::atomic<std::uint64_t> stamp{0};
    static std::uint64_t micros() {
        return std::uint64_t(
            std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch())
                .count());
    }
    struct Scope {
        OwnerActivity& activity;
        std::uint64_t previous;
        Scope(OwnerActivity& a, OwnerStage stage)
            : activity(a), previous(a.stamp.exchange((micros() << 8) | unsigned(stage))) {}
        ~Scope() {
            activity.stamp.store(previous);
        }
    };
    void report_stall(const char* owner) const {
        const auto sample = stamp.load();
        const auto stage = unsigned(sample & 255);
        if (!stage)
            return;
        const auto age = micros() - (sample >> 8);
        if (age < 500000)
            return;
        constexpr const char* names[] = {"idle",
                                         "network-pulse",
                                         "construct",
                                         "admit",
                                         "prepare-tick",
                                         "capture",
                                         "restore",
                                         "gameplay-audio-tick",
                                         "confirmed-effects",
                                         "boundary",
                                         "scene-loader",
                                         "publish",
                                         "confirmed-save-copy",
                                         "durable-save-write"};
        std::fprintf(stderr, "[rollback][owner-stall] owner=%s stage=%s elapsed-ms=%llu\n", owner, names[stage],
                     static_cast<unsigned long long>(age / 1000));
    }
};
// Observe the actual operation still in flight, not just the last completed
// frame. No watchdog values enter input, checkpoints, hashes or game state.
class ObservedOwnedGame final : public OwnedGame {
    std::unique_ptr<OwnedGame> game_;
    OwnerActivity& activity_;

  public:
    ObservedOwnedGame(std::unique_ptr<OwnedGame> game, OwnerActivity& activity)
        : game_(std::move(game)), activity_(activity) {}
    bool development_command(std::uint64_t epoch, std::uint32_t frame, const dkr::sdk2::Command& command,
                             std::string& error) override {
        return game_->development_command(epoch, frame, command, error);
    }
    SimulationContract contract() const override {
        return game_->contract();
    }
    bool requires_confirmed_tick() const override {
        return game_->requires_confirmed_tick();
    }
    std::uint8_t input_dependencies() const override {
        return game_->input_dependencies();
    }
    RestoreStep prepare_tick(std::uint64_t epoch, std::uint32_t frame, bool confirmed, std::string& error) override {
        OwnerActivity::Scope stage(activity_, OwnerStage::PrepareTick);
        return game_->prepare_tick(epoch, frame, confirmed, error);
    }
    bool capture(std::span<std::uint8_t> state, std::string& error) override {
        OwnerActivity::Scope stage(activity_, OwnerStage::Capture);
        return game_->capture(state, error);
    }
    bool capture_slot(std::span<std::uint8_t> state, online_stability::CaptureStamp& stamp,
                      std::string& error) override {
        OwnerActivity::Scope stage(activity_, OwnerStage::Capture);
        return game_->capture_slot(state, stamp, error);
    }
    bool before_restore(std::uint64_t epoch, std::uint32_t frame, std::string& error) override {
        OwnerActivity::Scope stage(activity_, OwnerStage::Restore);
        return game_->before_restore(epoch, frame, error);
    }
    RestoreStep prepare_restore(std::uint64_t epoch, std::uint32_t frame, std::string& error) override {
        OwnerActivity::Scope stage(activity_, OwnerStage::Restore);
        return game_->prepare_restore(epoch, frame, error);
    }
    bool restore_slot(std::span<const std::uint8_t> bytes, const dkr::online_stability::MirrorStamp& stamp,
                      std::string& error) override {
        OwnerActivity::Scope stage(activity_, OwnerStage::Restore);
        return game_->restore_slot(bytes, stamp, error);
    }
    bool restore(std::span<const std::uint8_t> state, std::string& error) override {
        OwnerActivity::Scope stage(activity_, OwnerStage::Restore);
        return game_->restore(state, error);
    }
    bool tick(std::uint32_t frame, const FrameInputs& inputs, TickOutput& output, std::string& error) override {
        OwnerActivity::Scope stage(activity_, OwnerStage::Tick);
        return game_->tick(frame, inputs, output, error);
    }
    bool commit(std::uint64_t epoch, std::uint32_t frame, std::span<const std::uint8_t> effects, bool boundary,
                std::string& error) override {
        OwnerActivity::Scope stage(activity_, OwnerStage::Commit);
        return game_->commit(epoch, frame, effects, boundary, error);
    }
    bool confirmed_boundary(BoundaryIntent& intent, std::string& error) override {
        OwnerActivity::Scope stage(activity_, OwnerStage::Boundary);
        return game_->confirmed_boundary(intent, error);
    }
    PreparationStep prepare_scene(std::uint64_t hash, std::uint64_t& baseline, std::string& error) override {
        OwnerActivity::Scope stage(activity_, OwnerStage::PrepareScene);
        return game_->prepare_scene(hash, baseline, error);
    }
    OwnedSceneView scene_view() const override {
        return game_->scene_view();
    }
    bool in_menu() const override {
        return game_->in_menu();
    }
    bool publish_current(std::uint64_t epoch, std::uint32_t frame, std::string& error) override {
        OwnerActivity::Scope stage(activity_, OwnerStage::Publish);
        return game_->publish_current(epoch, frame, error);
    }
    bool admit_initial(std::span<const std::uint8_t> state, std::string& error) override {
        OwnerActivity::Scope stage(activity_, OwnerStage::Admit);
        return game_->admit_initial(state, error);
    }
    std::uint32_t confirmed_count() const override {
        return game_->confirmed_count();
    }
    std::span<const std::uint8_t> confirmed_save() const override {
        return game_->confirmed_save();
    }
    std::span<const std::uint8_t> confirmed_records() const override {
        return game_->confirmed_records();
    }
    std::span<const std::uint8_t> confirmed_paks() const override {
        return game_->confirmed_paks();
    }
    bool install_initial_paks(std::uint64_t epoch, std::span<const std::uint8_t> images, std::string& error) override {
        return game_->install_initial_paks(epoch, images, error);
    }
    void set_confirmed_rumble_sink(ConfirmedRumbleSink sink) override {
        game_->set_confirmed_rumble_sink(std::move(sink));
    }
};
// A single event owner publishes, a single simulation owner consumes. Time
// the handoff separately from assignment and renderer submission. Never wait
// for a timestamp or put a host clock into the synchronized controller bits.
struct PhysicalInput {
    using Clock = Network::Clock;
    std::atomic<std::uint64_t> bits{0}, generation{0};
    std::atomic<Clock::duration::rep> changed_at{0};
    std::uint64_t consumed = 0, superseded = 0;
    dkr::online_stability::response::Counter age;
    Clock::time_point report_at{};

    void publish(std::uint64_t value) {
        if (bits.load(std::memory_order_relaxed) == value)
            return;
        ++generation;
        changed_at = Clock::now().time_since_epoch().count();
        bits = value;
        ++generation;
    }

    std::uint64_t load() {
        const auto sequence = generation.load();
        const auto value = bits.load();
        if (sequence != consumed && !(sequence & 1)) {
            const auto from = Clock::time_point(Clock::duration(changed_at.load()));
            if (generation.load() == sequence) {
                const auto now = Clock::now();
                age.add(from, now);
                superseded += (sequence - consumed) / 2 - 1;
                consumed = sequence;
                if (now >= report_at) {
                    report_at = now + std::chrono::seconds(5);
                    std::fprintf(
                        stderr,
                        "[online][poll-to-simulation] changes=%llu superseded=%llu p95-upper-ms=%u max-us=%llu\n",
                        static_cast<unsigned long long>(age.count), static_cast<unsigned long long>(superseded),
                        age.p95_ms(), static_cast<unsigned long long>(age.maximum_us));
                }
            }
        }
        return value;
    }
};
struct Shared {
    PresentationMailbox mailbox;
    ConfirmedAudioMailbox audio;
    OwnerActivity simulation_activity, save_activity;
    std::atomic<bool> stop{false}, renderer_ready{false}, simulation_done{false}, renderer_done{false};
    PhysicalInput input;
    std::atomic<int> confirmed_motor{-1};
    // The running minigame, from the simulation worker: whether one is running
    // with racers left over, and whether this machine's racer is one of them.
    std::atomic<bool> minigame{false}, watching_minigame{false};
    std::atomic<minigames::CameraPorts> camera_ports{minigames::kDefaultPorts};
    void observe(const OwnedSceneView& scene, unsigned port, unsigned racers) {
        const auto view = minigames::view(scene.menu, scene.race_type, port, racers, scene.seats);
        camera_ports.store(scene.ports, std::memory_order_relaxed);
        minigame.store(view.running, std::memory_order_relaxed);
        if (watching_minigame.exchange(view.watching, std::memory_order_relaxed) != view.watching)
            std::fprintf(stderr, "[minigame][seats] port=%u racers=%u level=%d type=%d %s\n", port, racers, scene.level,
                         scene.race_type, view.watching ? "watching" : "racing again");
    }
    std::mutex mutex;
    std::string failure;
    std::vector<std::uint8_t> confirmed_save;
    void fail(std::string error) {
        if (error.empty())
            error = "The experimental runtime failed without stage diagnostics.";
        std::scoped_lock lock(mutex);
        if (failure.empty()) {
            std::fprintf(stderr, "[rollback][failure] %s\n", error.c_str());
            failure = std::move(error);
        }
        stop = true;
    }
};
// Joining must happen even if a later worker fails to start or event pumping throws.
struct WorkerCompletion {
    std::atomic<bool>& done;
    ~WorkerCompletion() {
        done.store(true, std::memory_order_release);
    }
};
struct RuntimeWorkers {
    Shared& shared;
    ConfirmedSaveWriter& saves;
    std::thread render, simulation;
    void retire() {
        if (!simulation.joinable() && !render.joinable() && saves.done())
            return;
        shared.stop = true;
        shared.audio.close();
        const auto started = std::chrono::steady_clock::now();
        auto next_report = started;
        std::fprintf(stderr, "[rollback][retire] stopping owned workers; servicing native window messages\n");
        // GPU/swap-chain destruction can synchronously send native window
        // messages to DkrMain. A blind join stops that window's message pump
        // and can deadlock teardown. Do not invoke game/overlay callbacks here:
        // their owners are being retired. Completion is published only AFTER
        // each worker's owned objects (including the GPU) have been destroyed.
        for (;;) {
            const bool simulation_pending =
                simulation.joinable() && !shared.simulation_done.load(std::memory_order_acquire);
            const bool render_pending = render.joinable() && !shared.renderer_done.load(std::memory_order_acquire);
            if (!simulation_pending)
                saves.finish(); // The final confirmed copy has now been submitted.
            if (!simulation_pending && !render_pending && saves.done())
                break;
            SDL_PumpEvents();
            const auto now = std::chrono::steady_clock::now();
            if (now >= next_report) {
                std::fprintf(stderr,
                             "[rollback][retire] elapsed-ms=%lld simulation-done=%d renderer-done=%d save-done=%d\n",
                             static_cast<long long>(
                                 std::chrono::duration_cast<std::chrono::milliseconds>(now - started).count()),
                             int(shared.simulation_done.load()), int(shared.renderer_done.load()), int(saves.done()));
                shared.simulation_activity.report_stall("simulation");
                shared.save_activity.report_stall("save");
                next_report = now + std::chrono::seconds(2);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        if (simulation.joinable())
            simulation.join();
        if (render.joinable())
            render.join();
        saves.join();
        if (const auto error = saves.error(); !error.empty())
            shared.fail(error);
        std::fprintf(stderr, "[rollback][retire] both owned workers fully destroyed\n");
    }
    ~RuntimeWorkers() {
        retire();
        // While the immutable lobby routing is still installed, stop only
        // this participant's physical controller. Never replay a motor edge.
        for (int port = 0; port < int(kMaximumPlayers); ++port)
            platform::set_rumble(port, false);
        platform::set_online_input_routing(false);
        report({});
    }
};
std::uint64_t pack(PackedInput p) {
    return packed_input_bits(p);
}
PackedInput unpack(std::uint64_t p) {
    return input_from_bits(p);
}
} // namespace
bool runtime_available(rom::Revision revision) {
    return owned_adapter_available(revision);
}
std::string_view runtime_engine_identity(rom::Revision revision) {
    auto identify = [](rom::Revision r) { return owned_engine_identity(owned_adapter_identity(r), digest); };
    static const auto v77 = identify(rom::Revision::UsV77), v80 = identify(rom::Revision::UsV80);
    return revision == rom::Revision::UsV77 ? v77 : revision == rom::Revision::UsV80 ? v80 : std::string_view{};
}
RuntimeView runtime_view() {
    std::scoped_lock lock(view_mutex);
    return view;
}
void request_runtime_stop() {
    requested_stop = true;
}
namespace {
// C-up: next camera mode. D-pad left and right: follow another racer.
void choose_watch_camera(DirectSession& lobby, std::uint16_t pressed, unsigned cameras) {
    namespace party = dkr::runtime::spectators;
    const auto camera = party::party_link_view(&lobby);
    if (pressed & 0x0008)
        party::party_camera(&lobby, party::WatchCamera((unsigned(camera.camera) + 1) % 3), camera.target);
    if (pressed & 0x0300)
        party::party_camera(&lobby, party::WatchCamera::Follow,
                            (camera.target + ((pressed & 0x0100) ? 1U : cameras - 1U)) % cameras);
}
// The render worker's view in a lobby without spectator support, which has no
// watchers of its own: it only changes while a minigame runs.
class MinigameView final {
    using Camera = dkr::runtime::spectators::WatchCamera;
    online_view::Layout saved_ = online_view::Layout::SplitScreen;
    bool minigame_ = false, watching_ = false;
    unsigned target_ = 0;
    minigames::CameraPorts ports_ = minigames::kDefaultPorts;
    Camera camera_ = Camera::Follow;
    void finish() {
        if (watching_)
            online_view::requested_layout = saved_;
        dkr::runtime::spectators::spectator_director = false;
    }

  public:
    ~MinigameView() {
        finish();
    }
    void pulse(const Shared& shared, DirectSession& lobby, RT64Renderer& renderer, const online_view::Session& own) {
        const bool minigame = shared.minigame.load(std::memory_order_relaxed);
        const bool watching = shared.watching_minigame.load(std::memory_order_relaxed);
        const auto ports = shared.camera_ports.load(std::memory_order_relaxed);
        if (!minigame && !minigame_ && ports == ports_)
            return;
        if (watching && !watching_)
            saved_ = online_view::requested_layout.load();
        else if (!watching)
            finish();
        unsigned target = own.owner;
        Camera camera = Camera::Follow;
        if (watching) {
            const auto v = dkr::runtime::spectators::party_link_view(&lobby);
            camera = v.camera;
            const auto seconds =
                std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now().time_since_epoch())
                    .count();
            target = camera == Camera::Director ? unsigned(seconds / 8) % minigames::kSeats
                                                : std::min(v.target, minigames::kSeats - 1U);
            online_view::requested_layout =
                camera == Camera::AllSplits ? online_view::Layout::SplitScreen : online_view::Layout::MyRacer;
            const auto cars = dkr::mods::vehicles::render_resources();
            dkr::runtime::spectators::spectator_director =
                camera == Camera::Director && (!cars || cars->library.packages.empty());
        }
        if (minigame == minigame_ && watching == watching_ && target == target_ && camera == camera_ && ports == ports_)
            return;
        auto session = own;
        if (minigame)
            session.players = minigames::kSeats;
        session.owner = target;
        session.ports = ports;
        const auto port = minigames::arrange_camera(session, ports, watching);
        ports_ = ports;
        dkr::runtime::online_presentation::local_port.store(port, std::memory_order_relaxed);
        renderer.set_online_view_session(std::move(session));
        minigame_ = minigame;
        watching_ = watching;
        target_ = target;
        camera_ = camera;
    }
};
} // namespace
bool run_party_runtime(ultramodern::renderer::WindowHandle window, const std::filesystem::path& canonical_rom,
                       std::vector<std::uint8_t> bootstrap, DirectSession& lobby, const LaunchDescriptor& launch,
                       unsigned timeout_seconds, std::string& error, bool scripted_check,
                       std::shared_ptr<const dkr::mods::online::RuntimeResources> mods,
                       std::vector<std::uint8_t> mod_bootstrap, std::vector<std::uint8_t> code_bootstrap) {
    namespace party = dkr::runtime::spectators;
    auto hub = party::party_link(&lobby);
    const auto initial = party::party_link_view(&lobby);
    std::vector<std::uint8_t> seed, transferred_paks;
    bool save_owner = false;
    bool host_without_display = false;
    unsigned menu_owner_port = 0;
    {
        std::scoped_lock lock(hub->mutex);
        seed = hub->seed;
        save_owner = hub->links.save_owner == initial.local;
        host_without_display = initial.host && hub->host_routes_only && hub->local_watching();
        if (initial.host)
            transferred_paks = hub->links.save_paks;
        if (const auto* owner = hub->party.find(hub->party.snapshot().host); owner && owner->port)
            menu_owner_port = *owner->port;
        else
            for (const auto& member : hub->party.snapshot().members)
                if (member.port) {
                    menu_owner_port = *member.port;
                    break;
                }
    }
    if (!initial.enabled || !initial.admitted || seed.size() != 512 || bootstrap.empty()) {
        error = "The party launch is missing its verified local bootstrap/save.";
        return false;
    }
    if (initial.stopping) {
        party::party_returned(&lobby, {});
        ui::report_online_game_end(initial.status, lobby.active());
        error.clear();
        return true;
    }
    std::fprintf(stderr, "[party][boot] role=%s racers=%u seed=verified\n",
                 initial.host                                        ? "host"
                 : initial.party.controls[0].member == initial.local ? "racer-p1"
                                                                     : "member",
                 unsigned(launch.player_count));
    Shared shared;
    requested_stop = false;
    shared.confirmed_save = seed;
    online_presentation::CourseMusic course_music;
    const bool local_music = launch.player_count >= 3 && enhancements::multiplayer_race_music_requested() &&
                             !(scripted_check && std::getenv("DKR_OWNED_CHECK_MUSIC_OFF"));
    std::atomic<unsigned> local_port{4};
    std::atomic<bool> watching{true};
    ConfirmedSaveWriter save_writer([&, owner = save_owner](const ConfirmedSaveSnapshot& s, std::string& e) {
        // The original save owner retains the durable bank after host handover.
        // The current host retains only the verified in-memory transfer state.
        if (owner && !launch.development) {
            if (!saves::commit_online_adventure(true, launch.match_id, s.eeprom, e) ||
                !saves::commit_experimental_online_paks(true, launch.match_id, s.paks, e))
                return false;
            if (!s.records.empty()) {
                std::vector<std::uint8_t> ignored;
                std::filesystem::path owner;
                if (!saves::read_online_adventure(true, launch.match_id, ignored, owner, e) ||
                    !saves::records::persist(owner.parent_path() / "custom-records-v1.bin", s.records, e))
                    return false;
            }
        }
        if (initial.host) {
            std::scoped_lock lock(hub->mutex);
            hub->links.save_paks = s.paks;
            hub->links.save_records = s.records;
        }
        std::scoped_lock lock(shared.mutex);
        shared.confirmed_save = s.eeprom;
        e.clear();
        return true;
    });
    // Keep the camera disabled until both runtime workers have retired.
    const dkr::runtime::online_presentation::DedicatedHostView host_view(host_without_display);
    RuntimeWorkers workers{shared, save_writer};
    const auto saved_layout = online_view::requested_layout.load();
    if (host_without_display && !shared.mailbox.validate_without_display()) {
        error = "The dedicated host could not initialise its presentation mailbox.";
        return false;
    }
    platform::set_online_input_routing(true, launch.occupied_mask, 255);
    workers.render = std::thread([&] {
        WorkerCompletion completed{shared.renderer_done};
        try {
            if (host_without_display) {
                shared.renderer_ready = true;
                return;
            }
            std::vector<std::uint8_t> parked(PresentationMailbox::kImageBytes);
            RT64Renderer renderer(parked.data(), window, false, true);
            if (!renderer.valid())
                throw std::runtime_error("The party renderer could not start.");
            auto config = ultramodern::renderer::get_graphics_config();
            shared.renderer_ready = true;
            std::uint64_t generation = 0;
            unsigned previous_target = 99;
            unsigned previous_cameras = 0;
            minigames::CameraPorts previous_ports = minigames::kDefaultPorts;
            bool previous_watching = true, previous_by_slot = false;
            party::WatchCamera previous_camera = party::WatchCamera::AllSplits;
            while (!shared.stop) {
                renderer.reap_owned();
                auto next_config = ultramodern::renderer::get_graphics_config();
                if (config != next_config) {
                    renderer.update_config(config, next_config);
                    config = next_config;
                }
                const auto v = party::party_link_view(&lobby);
                const auto p = local_port.load();
                // A minigame shows its four players; racers without a seat use
                // the spectator cameras while it runs (minigame_seats.hpp).
                const bool minigame = shared.minigame.load(std::memory_order_relaxed);
                const unsigned cameras = minigame ? minigames::kSeats : launch.player_count;
                const bool viewing = watching.load() || shared.watching_minigame.load(std::memory_order_relaxed);
                const auto auto_target = unsigned(std::chrono::duration_cast<std::chrono::seconds>(
                                                      party::PartyRuntime::Clock::now().time_since_epoch())
                                                      .count() /
                                                  8) %
                                         cameras;
                const auto target = viewing ? (v.camera == party::WatchCamera::Director ? auto_target : v.target) : p;
                if (viewing)
                    online_view::requested_layout = v.camera == party::WatchCamera::AllSplits
                                                        ? online_view::Layout::SplitScreen
                                                        : online_view::Layout::MyRacer;
                else if (previous_watching)
                    online_view::requested_layout = saved_layout;
                previous_watching = viewing;
                const auto custom_cars = dkr::mods::vehicles::render_resources();
                // The legacy private camera closure predates GPU-only custom
                // car draws. Keep those cars/seat alignment intact by using
                // the automatic full-screen racing camera for their director.
                party::spectator_director = viewing && v.camera == party::WatchCamera::Director &&
                                            (!custom_cars || custom_cars->library.packages.empty());
                const auto ports = shared.camera_ports.load(std::memory_order_relaxed);
                const bool by_slot = viewing && minigame;
                if (generation != v.party.generation || target != previous_target || previous_camera != v.camera ||
                    previous_cameras != cameras || previous_ports != ports || previous_by_slot != by_slot) {
                    online_view::Session session;
                    session.players = cameras;
                    session.owner = by_slot ? std::min(target, cameras - 1U) : target;
                    for (const auto& m : v.party.members)
                        if (m.port)
                            session.names[*m.port] = m.name;
                    session.ports = ports;
                    const auto port = minigames::arrange_camera(session, ports, by_slot);
                    previous_ports = ports;
                    previous_by_slot = by_slot;
                    dkr::runtime::online_presentation::local_port.store(port, std::memory_order_relaxed);
                    renderer.set_online_view_session(std::move(session));
                    generation = v.party.generation;
                    previous_target = target;
                    previous_camera = v.camera;
                    previous_cameras = cameras;
                }
                if (renderer.owned_capacity_available()) {
                    if (auto lease = shared.mailbox.wait_for_display()) {
                        renderer.present_owned(lease, shared.mailbox);
                        continue;
                    }
                    renderer.repeat_owned();
                } else {
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
            }
        } catch (const std::exception& e) {
            shared.fail(e.what());
        } catch (...) {
            shared.fail("Party presentation worker failed.");
        }
    });
    workers.simulation = std::thread([&] {
        WorkerCompletion completed{shared.simulation_done};
        std::unique_ptr<OwnedGame> world;
        try {
            auto bytes = read_rom(canonical_rom);
            if (local_music &&
                !course_music.prepare(bytes, lobby.view().room.manifest.revision == Revision::UsV80, scripted_check))
                std::fprintf(stderr, "[course-music] stock bank unavailable, keeping game audio\n");
            std::string message;
            constexpr std::uint64_t epoch = 91;
            if (!shared.mailbox.begin_epoch(epoch))
                throw std::runtime_error("Party presentation epoch refused.");
            const auto revision =
                lobby.view().room.manifest.revision == Revision::UsV80 ? rom::Revision::UsV80 : rom::Revision::UsV77;
            dkr::runtime::netplay::links::menu_control::CreationPort menu_controls(menu_owner_port,
                                                                                   launch.game_select_owner);
            const bool boot_music = enhancements::party_boot_multiplayer_music(
                initial.host, enhancements::presentation_profile(), enhancements::multiplayer_race_music_requested());
            world = make_owned_game_for_revision(
                revision, bootstrap, bytes, epoch, shared.mailbox,
                [&](ConfirmedAudio a, std::string& e) { return shared.audio.push(a.rate, a.pcm, e); }, message, false,
                jointventure::session_magic_codes(std::uint32_t(lobby.view().room.manifest.magic_codes_hash),
                                                  launch.adventure),
                seed,
                OwnedBootOptions{true, launch.player_count, launch.host_control, boot_music, mods,
                                 std::move(mod_bootstrap), mods ? mods->code() : nullptr, std::move(code_bootstrap),
                                 launch.match_id, launch.development, launch.full_detail});
            if (!world)
                throw std::runtime_error(message);
            std::fprintf(stderr, "[party][boot] owned world ready; bytes=%zu\n", world->contract().state_bytes);
            if (initial.host) {
                auto paks = transferred_paks;
                if ((paks.empty() &&
                     !saves::read_experimental_online_paks(save_owner, launch.match_id, paks, message)) ||
                    !world->install_initial_paks(epoch, paks, message))
                    throw std::runtime_error(message);
            }
            dkr::sdk2::authority(initial.host, launch.development);
            world->set_confirmed_rumble_sink([&](unsigned p, bool enabled) {
                if (!watching.load() && p == local_port.load())
                    shared.confirmed_motor.store(enabled ? 1 : 0);
            });
            party::PartyRuntime runtime(&lobby, *world, shared.mailbox, launch, [](auto b) { return digest(b); });
            if (scripted_check)
                runtime.use_live_clock();
            else
                runtime.use_live_clock([&shared] { return unpack(shared.input.load()); });
            {
                // Only lobbies that span architectures (or a self-test that forces it)
                // exchange state hashes; everything else is wire-identical to before.
                const bool spans = lobby_spans_architectures(launch.compatibility_hash, lobby.view().room.manifest);
                const bool forced = experimental::check_verify_forced();
                runtime.enable_state_check(spans || forced);
                if (spans || forced)
                    std::fprintf(stderr, "[party][desync-check] enabled reason=%s\n",
                                 spans ? "lobby spans architectures" : "self-test VERIFY");
            }
            if (!runtime.begin(message))
                throw std::runtime_error(message);
            std::fprintf(stderr, "[party][boot] checkpoint admission started\n");
            const bool follows_order = launch.adventure || (lobby.view().room.manifest.magic_codes_hash &
                                                            (1U << jointventure::kMagicCodeBit)) != 0;
            bool prior_watching = true;
            unsigned prior_port = 4;
            auto next_save = Network::Clock::now() + std::chrono::seconds(5);
            auto observed = world->scene_view();
            auto observed_cursor = runtime.next();
            auto menu_since = observed_cursor.frame;
            bool car_selection_sent = false;
            bool course_logged = false;
            bool arena_played = false;
            constexpr int results_menu = 17; // MENU_RESULTS
            std::optional<decltype(observed_cursor)> scripted_frontier;
            PackedInput scripted_sample{};
            static const bool check_adventure = [] {
                const char* value = std::getenv("DKR_OWNED_CHECK_ADVENTURE");
                return value && std::string_view(value) == "1";
            }();
            const bool check_taj = scripted_check && check_adventure && launch.adventure && [] {
                const char* value = std::getenv("DKR_OWNED_CHECK_JV_TAJ");
                return value && std::string_view(value) == "1";
            }();
            // DKR_OWNED_CHECK_JV_DOOR=1 (probe_jointventure.cpp's door check):
            // the lead waits in the Dino Domain hub, then port 2 taps A.
            static const bool check_jv_door = [] {
                const char* value = std::getenv("DKR_OWNED_CHECK_JV_DOOR");
                return value && std::string_view(value) == "1";
            }();
            // DKR_OWNED_CHECK_JV_LOSE=1: every human waits the first 1800
            // frames of an Adventure race, so the computer racers finish first
            // and the race ends on the results screen instead of a balloon.
            static const bool check_jv_lose = [] {
                const char* value = std::getenv("DKR_OWNED_CHECK_JV_LOSE");
                return value && std::string_view(value) == "1";
            }();
            dkr::online_stability::HostSettingsQualification host_settings_check(scripted_check);
            while (!shared.stop) {
                OwnerActivity::Scope stage(shared.simulation_activity, OwnerStage::Pump);
                const auto now = Network::Clock::now();
                PackedInput sampled{};
                if (scripted_check) {
                    const auto scene = world->scene_view();
                    const auto at = runtime.next();
                    host_settings_check.pulse(&lobby, initial.host, at.epoch, Network::Clock::now());
                    if (scene.menu != observed.menu || (scene.menu && scene.menu_id != observed.menu_id) ||
                        observed_cursor.epoch != at.epoch) {
                        observed = scene;
                        observed_cursor = at;
                        menu_since = at.frame;
                        car_selection_sent = false;
                        course_logged = false;
                        std::fprintf(stderr, "[party][scene] epoch=%llu menu=%d id=%d level=%d type=%d viewports=%u\n",
                                     static_cast<unsigned long long>(at.epoch), scene.menu, scene.menu_id, scene.level,
                                     scene.race_type, unsigned(scene.viewports));
                    }
                    sampled = {};
                    const auto age = at.frame >= menu_since ? at.frame - menu_since : 0;
                    if (scene.menu) {
                        if (check_minigame_world() >= 0 && scene.menu_id == 15) {
                            // Steers alone: the default pulse below would confirm too early.
                            if (const auto pick = check_minigame_select_input(
                                    check_minigame_world(), local_port.load() == menu_owner_port, age, arena_played))
                                sampled = *pick;
                        } else if (check_minigame_world() >= 0 && arena_played && scene.menu_id == results_menu) {
                            if (local_port.load() == menu_owner_port && age >= 120 && age % 30 == 0)
                                sampled = {0x8000, 0, 0}; // Select Track is the first option.
                        } else if (arena_played && scene.menu_id == results_menu) {
                            sampled = check_arena_rematch_input(local_port.load() == menu_owner_port, age);
                            if ((sampled.buttons || sampled.stick_y) &&
                                (!scripted_frontier || scripted_frontier->epoch != at.epoch ||
                                 scripted_frontier->frame < at.frame)) {
                                std::fprintf(stderr, "[check][arena] results epoch=%llu age=%u try-again-input=%s\n",
                                             static_cast<unsigned long long>(at.epoch), unsigned(age),
                                             sampled.buttons ? "A" : "down");
                                scripted_frontier = at;
                            }
                        }
                        if (scene.menu_id == 0 && age >= 150 && age % 30 == 0)
                            sampled = {0x1000, 0, 0};
                        // DKR_OWNED_CHECK_ADVENTURE: Game Select's Adventure (its
                        // first row), a new save's initials, and past the new
                        // game cinematic, by the host's ordinary presses.
                        // ...and the race door's vehicle screen (MENU_TRACK_SELECT_ADVENTURE).
                        if (check_adventure && (scene.menu_id == 19 || scene.menu_id == 6 || scene.menu_id == 5) &&
                            local_port.load() == menu_owner_port && age >= 50 && age % 30 == 20)
                            sampled = {0x8000, 0, 0};
                        // The race door's vehicle screen answers to the lead,
                        // whose port changes with the places: every port confirms.
                        if (check_adventure && scene.menu_id == 5 && scene.level != 0 && age >= 50 && age % 30 == 20)
                            sampled = {0x8000, 0, 0};
                        if (check_adventure && (scene.menu_id == 20 || scene.menu_id == 21 || scene.menu_id == 17) &&
                            std::getenv("DKR_OWNED_CHECK_JV_CUP") && age >= 60 && age % 30 == 20) {
                            // Race Order and Rankings share menu 21. Leave time for each tally before advancing.
                            if (scene.menu_id != 21 || age == 80 || age == 320 || age >= 590)
                                sampled = {0x8000, 0, 0};
                        }
                        // A lobby whose codes hold JOINTVENTURE goes from
                        // character select to Game Select: the other checks
                        // go down to its last row, Tracks. Tracks lobbies
                        // (no Adventure rule) never see it.
                        if (!check_adventure && scene.menu_id == 19 && local_port.load() == menu_owner_port &&
                            age >= 40) {
                            if (age == 40 || age == 60 || age == 80)
                                sampled = {0, 0, -75};
                            else if (age >= 110 && age % 30 == 20)
                                sampled = {0x8000, 0, 0};
                        }
                        if (check_adventure && scene.menu_id == 23 && local_port.load() == menu_owner_port &&
                            age >= 90 && age % 60 == 30)
                            sampled = {0x1000, 0, 0};
                        if ((scene.menu_id == 3 || scene.menu_id == 15) && age >= 50 && age % 30 == 20 &&
                            !(scene.menu_id == 15 && (check_course_world() >= 0 || check_minigame_world() >= 0)))
                            sampled = {0x8000, 0, 0};
                        if (scene.menu_id == 3)
                            if (const auto pick = check_character_select_input(age, local_port.load()))
                                sampled = *pick;
                        if (scene.menu_id == 15 && check_course_world() < 0 && check_minigame_world() < 0)
                            if (const auto choice = check_track_setup_input(age))
                                sampled = *choice;
                        // DKR_OWNED_CHECK_TRACK: steer the real track cursor, then confirm.
                        if (scene.menu_id == 15 && check_course_world() >= 0)
                            if (const auto pick = check_track_select_input(check_course_world(),
                                                                           local_port.load() == menu_owner_port, age))
                                sampled = *pick;
                        // Opt-in disposable-profile lighting check: move the
                        // host's real cursor down/left to the first custom
                        // stage actor, then use ordinary A confirmation.
                        if (scene.menu_id == 3 && dkr::runtime::vehicles::lighting::owned_road_wheel_check &&
                            local_port.load() == 0) {
                            sampled = {};
                            if (age == 5)
                                sampled = {0, 0, -75};
                            if (age >= 20 && age < 220 && age % 30 == 5)
                                sampled = {0, -75, 0};
                            if (age >= 220 && age % 30 == 20)
                                sampled = {0x8000, 0, 0};
                        }
                        // The opt-in fresh-profile car check exercises the
                        // ordinary wooden picker with a real direction press.
                        // This branch is unreachable during normal play.
                        if (scene.menu_id == 15 && dkr::runtime::vehicles::lighting::owned_car_check &&
                            !car_selection_sent &&
                            dkr::runtime::vehicles::lighting::owned_car_picker.load(std::memory_order_relaxed) == 1 &&
                            age % 30 == 5) {
                            sampled = {0x0100, 0, 0};
                            car_selection_sent = true;
                            std::fprintf(
                                stderr,
                                "[custom-vehicles][isolated-check] local-port=%u picker-input=d-pad-right; ordinary confirmation follows\n",
                                local_port.load());
                        }
                    } else {
                        // A real controller does not move backwards when the game
                        // replays a correction. Keep the test driver on that same
                        // forward timeline, including its button press history.
                        if (!scripted_frontier || at.epoch != scripted_frontier->epoch ||
                            at.frame > scripted_frontier->frame) {
                            const auto port = local_port.load();
                            arena_played = arena_played || minigames::is_minigame(scene.race_type);
                            if (check_taj && check_taj_visit_due(port, scene.level, scene.race_type, age)) {
                                if (age == 7)
                                    std::fprintf(stderr, "[check][jointventure][taj] P2 called Taj on the island\n");
                                scripted_sample = check_taj_visit_input(age);
                            } else if (check_arena_enabled() &&
                                       scene.race_type == custom_tracks::kRaceTypeChallengeBattle &&
                                       port < scene.autopilot.size()) {
                                arena_played = true;
                                const auto& racer = scene.autopilot[port];
                                scripted_sample = check_arena_input(racer, port, age);
                                if (age % 120 == 0 ||
                                    (racer.balloon_quantity > 0 && (scripted_sample.buttons & 0x2000)))
                                    std::fprintf(
                                        stderr,
                                        "[check][arena] epoch=%llu age=%u level=%d port=%u racer=%d "
                                        "opponent=%d item=%d finished=%d finish-counter=%u buttons=%04x stick=%d\n",
                                        static_cast<unsigned long long>(at.epoch), unsigned(age), scene.level,
                                        unsigned(port), racer.arena_racer, racer.has_opponent,
                                        int(racer.balloon_quantity), racer.race_finished,
                                        unsigned(scene.finished_racers), unsigned(scripted_sample.buttons),
                                        int(scripted_sample.stick_x));
                            } else {
                                scripted_sample = check_autopilot_input(scene.autopilot, port, at.frame);
                            }
                            scripted_frontier = at;
                        }
                        sampled = scripted_sample;
                        // In the hub of the route's first exit (Dino Domain)
                        // the lead (port 1, before any race) waits 600 frames
                        // while the followers drive into its locked door. A hub
                        // message box closes on a fresh A press of any human:
                        // port 2 releases A for two frames in 24, so it presses
                        // A again and again while the lead only holds it.
                        if (check_jv_door && local_port.load() == 0 && scene.level == 12 && scene.race_type == 5 &&
                            age < 600)
                            sampled = {};
                        if (check_jv_lose && scene.race_type == 0 && age < 1800)
                            sampled = {};
                        static bool door_traced = false; // Diagnostics only.
                        if (check_jv_door && !door_traced) {
                            door_traced = true;
                            std::fprintf(stderr, "[check][jointventure][door] runtime port=%u level=%d frame=%u\n",
                                         unsigned(local_port.load()), scene.level, unsigned(at.frame));
                            std::fflush(stderr);
                        }
                        if (check_jv_door && local_port.load() == 1 && at.frame % 24 < 2)
                            sampled.buttons = static_cast<std::uint16_t>(sampled.buttons & ~0x8000U);
                        if (!course_logged && scene.autopilot[0].valid) {
                            course_logged = true;
                            std::fprintf(stderr,
                                         "[check][course] raced level=%d race-type=%d checkpoints=%d "
                                         "vehicles=%u,%u,%u,%u\n",
                                         scene.level, scene.race_type, int(scene.autopilot[0].checkpoints),
                                         unsigned(scene.autopilot[0].vehicle), unsigned(scene.autopilot[1].vehicle),
                                         unsigned(scene.autopilot[2].vehicle), unsigned(scene.autopilot[3].vehicle));
                        }
                    }
                }
                const auto previous_cursor = runtime.next();
                dkr::online_stability::ReplaySlice replay_slice(Network::Clock::now());
                do {
                    if (shared.stop || requested_stop)
                        break;
                    if (!scripted_check)
                        sampled = unpack(shared.input.load());
                    if (!runtime.pulse(Network::Clock::now(), sampled, message)) {
                        if (!message.empty())
                            throw std::runtime_error(message);
                        shared.stop = true;
                        break;
                    }
                } while (!shared.stop && replay_slice.again(runtime.replay_ready(), Network::Clock::now()));
                if (shared.stop)
                    break;
                watching = runtime.watching();
                local_port = runtime.local_port();
                const auto cursor = runtime.next();
                // Ahead-of-clock polling can run hundreds of times per second.
                // Only observe a new scene or a seat change once.
                if ((cursor != previous_cursor || prior_port != local_port.load() ||
                     prior_watching != watching.load()) &&
                    (follows_order || launch.player_count > minigames::kSeats || local_music)) {
                    const auto scene = world->scene_view();
                    const auto port = local_port.load();
                    if (follows_order || launch.player_count > minigames::kSeats)
                        shared.observe(scene, port, launch.player_count);
                    if (local_music)
                        course_music.cue(scene.local_music, scene.music_channels,
                                         port < scene.autopilot.size() && scene.autopilot[port].lap >= 2);
                }
                if (prior_watching != watching.load() || prior_port != local_port.load()) {
                    // A role transition starts fresh local achievement context;
                    // no observation from spectating can retroactively unlock.
                    dkr::runtime::achievements::begin(true, local_port.load(), bool(mods),
                                                      launch.development || watching.load());
                    prior_watching = watching.load();
                    prior_port = local_port.load();
                }
                const auto stats = runtime.statistics();
                const auto cause = runtime.pause_reason();
                using Pause = dkr::online_stability::Pause;
                const auto wait = cause == Pause::Network || cause == Pause::LocalInput ? PumpWait::OwnerInput
                                  : cause == Pause::Confirmation                        ? PumpWait::Confirmation
                                  : cause == Pause::Presentation                        ? PumpWait::PresentationDrain
                                  : cause == Pause::ScenePeers                          ? PumpWait::ScenePeers
                                  : cause == Pause::ScenePreparation                    ? PumpWait::ScenePreparation
                                  : cause == Pause::Pacing                              ? PumpWait::FramePacing
                                                                                        : PumpWait::None;
                const auto progress = runtime.start_progress();
                report({true, wait, cursor.epoch, cursor.frame, runtime.confirmed(), stats.rollbacks,
                        stats.replayed_frames, runtime.status(), progress.waiting, 0, progress,
                        shared.watching_minigame.load(std::memory_order_relaxed)});
                if (now >= next_save) {
                    if ((initial.host || save_owner) &&
                        !save_writer.submit(world->confirmed_save(), world->confirmed_paks(), message,
                                            world->confirmed_records()))
                        throw std::runtime_error(message);
                    next_save = now + std::chrono::seconds(5);
                }
                // A 1 ms park can cost a full scheduler quantum under load.
                // Only skip it when we advanced and the next live tick is
                // already due. Poll input and service transport again first.
                // Blocked and ahead-of-clock pulses retain the normal park.
                if (launch.player_count > 2 && cursor != previous_cursor && runtime.forward_due())
                    continue;
                if ((launch.player_count == 2 && cursor != previous_cursor) || runtime.replay_ready())
                    std::this_thread::yield();
                else
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        } catch (const std::exception& e) {
            std::fprintf(stderr, "[party][failure] %s\n", e.what());
            shared.fail(e.what());
            if (!initial.host && party::party_watching(&lobby))
                lobby.disconnect("Stopped watching: " + std::string(e.what()));
            else
                party::party_stop(&lobby, e.what());
        } catch (...) {
            shared.fail("Party simulation worker failed.");
            if (!initial.host && party::party_watching(&lobby))
                lobby.disconnect("Stopped watching.");
            else
                party::party_stop(&lobby, "Party simulation stopped.");
        }
        if (world && (initial.host || save_owner)) {
            std::string message;
            if (!save_writer.submit(world->confirmed_save(), world->confirmed_paks(), message,
                                    world->confirmed_records()))
                shared.fail(message);
        }
    });
    const auto start = Network::Clock::now();
    ConfirmedAudioMailbox::Block block;
    std::array<std::int16_t, ConfirmedAudioMailbox::kMaximumBytes / 2> pcm{};
    unsigned routed = 99;
    std::uint16_t prior_buttons = 0;
    auto qualified_approval_at = start;
    while (!shared.stop && !shared.simulation_done) {
        // Continue the isolated CLI host's existing admission automation after
        // launch, so late spectators exercise the ordinary approval API too.
        // Normal launcher/overlay sessions still require the host's decision.
        if (scripted_check && initial.host && Network::Clock::now() >= qualified_approval_at) {
            qualified_approval_at = Network::Clock::now() + std::chrono::milliseconds(100);
            for (const auto& pending : lobby.view().pending_joins) {
                std::string admission_error;
                if (lobby.approve_join(pending.request_id, admission_error))
                    std::fprintf(stderr, "[spectator][qualification] approved-late-member=%llu\n",
                                 static_cast<unsigned long long>(pending.request_id));
            }
        }
        const auto port = local_port.load();
        if (port != routed) {
            for (int p = 0; p < int(kMaximumPlayers); ++p)
                platform::set_rumble(p, false);
            platform::set_online_input_routing(true, launch.occupied_mask,
                                               port < kMaximumPlayers ? std::uint8_t(port) : 255);
            routed = port;
        }
        const auto motor = shared.confirmed_motor.exchange(-1);
        const bool viewing = watching.load() || shared.watching_minigame.load(std::memory_order_relaxed);
        const unsigned cameras =
            shared.minigame.load(std::memory_order_relaxed) ? minigames::kSeats : unsigned(launch.player_count);
        if (motor >= 0 && port < kMaximumPlayers && !watching.load())
            platform::set_rumble(int(port), motor != 0);
        platform::pump_window_events(nullptr);
        platform::poll_input();
        std::uint16_t buttons = 0;
        float x = 0, y = 0;
        bool blocked = false;
        platform::get_local_online_input(&buttons, &x, &y, &blocked);
        const auto pressed = std::uint16_t(buttons & ~prior_buttons);
        prior_buttons = buttons;
        if (viewing && !blocked)
            choose_watch_camera(lobby, pressed, cameras);
        shared.input.publish(pack(blocked || viewing ? PackedInput{} : online_input_broker().local_sample().input));
        for (unsigned i = 0; i < ConfirmedAudioMailbox::kCapacity && shared.audio.take(block); ++i) {
            for (std::size_t j = 0; j < block.bytes / 2; ++j)
                pcm[j ^ 1] = std::int16_t(std::uint16_t(block.pcm[2 * j]) | (std::uint16_t(block.pcm[2 * j + 1]) << 8));
            platform::set_audio_frequency(block.rate);
            if (local_music)
                course_music.mix({pcm.data(), block.bytes / 2}, block.rate, audio::music_volume());
            platform::queue_audio(pcm.data(), block.bytes / 2);
        }
        if (const auto failure = save_writer.error(); !failure.empty())
            shared.fail(failure);
        const auto state = party::party_link_view(&lobby);
        if (state.stopping || !state.enabled)
            shared.stop = true;
        const auto lifecycle = ui::lifecycle_request();
        if (requested_stop || lifecycle != ui::LifecycleRequest::None ||
            (timeout_seconds && Network::Clock::now() - start >= std::chrono::seconds(timeout_seconds))) {
            std::fprintf(stderr, "[party][exit] role=%s requested=%u lifecycle=%d\n", initial.host ? "host" : "client",
                         unsigned(requested_stop.load()), int(lifecycle));
            // Disconnect can block while the other racers close their windows. Stop
            // polling the party before their departures become new controller votes.
            shared.stop = true;
            if (lifecycle == ui::LifecycleRequest::Exit || lifecycle == ui::LifecycleRequest::Restart || requested_stop)
                lobby.disconnect(initial.host ? "The host closed the lobby." : "Left the lobby.");
            else if (watching.load() && !initial.host)
                lobby.disconnect("Stopped watching.");
            else
                party::party_stop(&lobby, "Returned to the lobby.");
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    workers.retire();
    party::spectator_director = false;
    online_view::requested_layout = saved_layout;
    {
        std::scoped_lock lock(shared.mutex);
        error = shared.failure;
        party::party_returned(&lobby, shared.confirmed_save);
    }
    if (ui::lifecycle_request() != ui::LifecycleRequest::Exit &&
        ui::lifecycle_request() != ui::LifecycleRequest::Restart)
        ui::report_online_game_end(error.empty() ? party::party_link_view(&lobby).status : error, lobby.active());
    return error.empty();
}

bool run_runtime(ultramodern::renderer::WindowHandle window, const std::filesystem::path& canonical_rom,
                 std::vector<std::uint8_t> bootstrap, DirectSession& lobby, const LaunchDescriptor& accepted_launch,
                 unsigned timeout_seconds, std::string& error, bool scripted_check,
                 std::shared_ptr<const dkr::mods::online::RuntimeResources> mods,
                 std::vector<std::uint8_t> mod_bootstrap, std::vector<std::uint8_t> code_bootstrap) {
    if (dkr::runtime::spectators::party_enabled(&lobby))
        return run_party_runtime(window, canonical_rom, std::move(bootstrap), lobby, accepted_launch, timeout_seconds,
                                 error, scripted_check, std::move(mods), std::move(mod_bootstrap),
                                 std::move(code_bootstrap));
    const std::optional<LaunchDescriptor> launch{accepted_launch};
    const auto initial = lobby.runtime_view();
    // A departure may retire the accepted descriptor during cold boot, or
    // between this caller and the worker startup. Validate against the caller's
    // immutable launch, then acknowledge retirement without constructing a GPU.
    if (initial.owned_match_ending || !initial.active) {
        if (!initial.active)
            lobby.disconnect(initial.status);
        else {
            std::vector<std::uint8_t> seed;
            std::filesystem::path path;
            if (!saves::read_online_adventure(initial.host, launch->match_id, seed, path, error) ||
                !lobby.complete_owned_match_end(launch_descriptor_hash(*launch), seed, error))
                return false;
        }
        if (ui::lifecycle_request() != ui::LifecycleRequest::Exit &&
            ui::lifecycle_request() != ui::LifecycleRequest::Restart)
            ui::report_online_game_end(initial.status.empty() ? "The online match ended." : initial.status,
                                       lobby.active());
        return true;
    }
    if (initial.launch_descriptor != launch || launch->synchronization != SynchronizationMode::ExperimentalRollback ||
        bootstrap.empty() || lobby.view().method != ConnectionMethod::QuickJoin) {
        error = "The normal experimental Quick Join launch is incomplete.";
        return false;
    }
    // All peers use the same compact N64 owner roster even if a departed lobby
    // slot leaves a hole. The authenticated network routes retain their slots.
    LobbyRoute route(lobby, *launch);
    const auto local = route.owner(initial.local_slot);
    dkr::runtime::achievements::begin(true, local, bool(mods), launch->development);
    if (local >= launch->player_count) {
        error = "The local racer is absent from the accepted roster.";
        return false;
    }
    std::vector<std::uint8_t> seed;
    std::filesystem::path save_path;
    if (!saves::read_online_adventure(initial.host, launch->match_id, seed, save_path, error) ||
        stable_hash(std::string_view(reinterpret_cast<const char*>(seed.data()), seed.size())) !=
            initial.online_save_hash) {
        if (error.empty())
            error = "The owned online save changed after lobby verification.";
        return false;
    }
    Shared shared;
    requested_stop = false;
    shared.confirmed_save = seed; // valid fallback when departure interrupts admission
    ConfirmedSaveWriter save_writer(
        [&, host = initial.host, match = launch->match_id, last_save = seed,
         last_paks = std::vector<std::uint8_t>{}](const ConfirmedSaveSnapshot& snapshot, std::string& message) mutable {
            OwnerActivity::Scope stage(shared.save_activity, OwnerStage::SaveWrite);
            if (launch->development) {
                message.clear();
                return true;
            }
            if (snapshot.eeprom != last_save) {
                if (!saves::commit_online_adventure(host, match, snapshot.eeprom, message))
                    return false;
                last_save = snapshot.eeprom;
            }
            if (snapshot.paks != last_paks) {
                if (!saves::commit_experimental_online_paks(host, match, snapshot.paks, message))
                    return false;
                last_paks = snapshot.paks;
            }
            if (!snapshot.records.empty()) {
                std::vector<std::uint8_t> ignored;
                std::filesystem::path owner;
                if (!saves::read_online_adventure(host, match, ignored, owner, message) ||
                    !saves::records::persist(owner.parent_path() / "custom-records-v1.bin", snapshot.records, message))
                    return false;
            }
            std::scoped_lock lock(shared.mutex);
            shared.confirmed_save = snapshot.eeprom;
            return true;
        });
    RuntimeWorkers workers{shared, save_writer};
    report({true, PumpWait::ScenePreparation, 0, 0, 0, 0, 0,
            "Preparing experimental rollback in the existing game window"});
    platform::set_online_input_routing(true, launch->occupied_mask, initial.local_slot);
    const auto admitted_players = lobby.view().room.players;
    workers.render = std::thread([&, admitted_players] {
        WorkerCompletion completed{shared.renderer_done};
        try {
            std::vector<std::uint8_t> parked(PresentationMailbox::kImageBytes);
            RT64Renderer renderer(parked.data(), window, false, true);
            online_view::Session online_view;
            online_view.owner = local;
            online_view.players = launch->player_count;
            for (unsigned slot = 0; slot < kMaximumPlayers; ++slot)
                if (launch->occupied(slot)) {
                    const auto owner = route.owner(std::uint8_t(slot));
                    if (owner < online_view.names.size())
                        online_view.names[owner] = admitted_players[slot].display_name;
                }
            dkr::runtime::online_presentation::local_port.store(online_view.owner, std::memory_order_relaxed);
            renderer.set_online_view_session(online_view);
            if (!renderer.valid())
                throw std::runtime_error("The normal renderer could not start for owned play.");
            auto config = ultramodern::renderer::get_graphics_config();
            shared.renderer_ready = true;
            MinigameView watch;
            while (!shared.stop) {
                renderer.reap_owned();
                auto next = ultramodern::renderer::get_graphics_config();
                if (config != next) {
                    renderer.update_config(config, next);
                    config = next;
                }
                watch.pulse(shared, lobby, renderer, online_view);
                if (renderer.owned_capacity_available()) {
                    if (auto lease = shared.mailbox.wait_for_display()) {
                        renderer.present_owned(lease, shared.mailbox);
                        continue;
                    }
                    renderer.repeat_owned();
                } else {
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
            }
        } catch (const std::exception& e) {
            shared.fail(e.what());
        } catch (...) {
            shared.fail("The owned presentation worker failed.");
        }
    });
    workers.simulation = std::thread([&] {
        WorkerCompletion completed{shared.simulation_done};
        std::unique_ptr<OwnedGame> world;
        bool simulation_started = false;
        try {
            std::string message;
            auto rom_bytes = read_rom(canonical_rom);
            constexpr std::uint64_t epoch = 91;
            if (!shared.mailbox.begin_epoch(epoch))
                throw std::runtime_error("Owned initial presentation epoch refused.");
            const auto revision =
                lobby.view().room.manifest.revision == Revision::UsV80 ? rom::Revision::UsV80 : rom::Revision::UsV77;
            {
                OwnerActivity::Scope stage(shared.simulation_activity, OwnerStage::Construct);
                dkr::runtime::netplay::links::menu_control::CreationPort controls(0, launch->game_select_owner);
                world = make_owned_game_for_revision(
                    revision, bootstrap, rom_bytes, epoch, shared.mailbox,
                    [&](ConfirmedAudio audio, std::string& e) { return shared.audio.push(audio.rate, audio.pcm, e); },
                    message, false,
                    jointventure::session_magic_codes(std::uint32_t(lobby.view().room.manifest.magic_codes_hash),
                                                      launch->adventure),
                    seed,
                    OwnedBootOptions{true, launch->player_count, launch->host_control,
                                     enhancements::multiplayer_race_music_enabled(), mods, std::move(mod_bootstrap),
                                     mods ? mods->code() : nullptr, std::move(code_bootstrap), launch->match_id,
                                     launch->development, launch->full_detail});
            }
            if (!world)
                throw std::runtime_error(message);
            dkr::sdk2::authority(initial.host, launch->development);
            world = std::make_unique<ObservedOwnedGame>(std::move(world), shared.simulation_activity);
            if (initial.host) {
                std::vector<std::uint8_t> pak_seed;
                if (!saves::read_experimental_online_paks(true, launch->match_id, pak_seed, message) ||
                    !world->install_initial_paks(epoch, pak_seed, message))
                    throw std::runtime_error(message);
            }
            world->set_confirmed_rumble_sink([&](unsigned port, bool enabled) {
                if (port == local)
                    shared.confirmed_motor.store(enabled ? 1 : 0, std::memory_order_release);
            });
            if (world->scene_view().owners != launch->player_count)
                throw std::runtime_error("Owned construction roster differs from the accepted lobby.");
            const auto contract = world->contract();
            AdmissionContract identity;
            const std::string_view build = owned_adapter_identity(revision);
            if (build.empty())
                throw std::runtime_error("The selected replay engine has no compatibility identity.");
            identity.engine = digest(std::span(reinterpret_cast<const std::uint8_t*>(build.data()), build.size()));
            identity.rom = digest(rom_bytes);
            if (mods) {
                const auto& fingerprint = mods->fingerprint();
                identity.resources =
                    digest(std::span(reinterpret_cast<const std::uint8_t*>(fingerprint.data()), fingerprint.size()));
            }
            identity.schema = contract.schema;
            identity.state_bytes = contract.state_bytes;
            identity.launch = launch_descriptor_hash(*launch);
            identity.save = initial.online_save_hash;
            identity.epoch = epoch;
            std::fprintf(stderr, "[rollback][compatibility] owner=%u %s\n", unsigned(local),
                         identity.diagnostics().c_str());
            std::vector<std::uint8_t> baseline;
            std::fprintf(stderr, "[rollback][admission] owner=%u host=%d build=%s checkpoint=%zu capture-begin\n",
                         unsigned(local), initial.host, build.data(), contract.state_bytes);
            if (initial.host) {
                baseline.resize(contract.state_bytes);
                if (!world->capture(baseline, message))
                    throw std::runtime_error(message.empty() ? "The initial owned checkpoint could not be captured."
                                                             : message);
            }
            LobbyAdmission admission(route, initial.host, launch->player_count, local, identity);
            if (!admission.begin(
                    std::move(baseline), [&](auto b, std::string& e) { return world->admit_initial(b, e); }, message))
                throw std::runtime_error(message);
            std::fprintf(stderr, "[rollback][admission] owner=%u checkpoint-captured decoded=%u wire=%u\n",
                         unsigned(local), admission.decoded_bytes(), admission.total_bytes());
            using StartupRoute = dkr::online_stability::StartupTransport<SessionTransport, TransportTrafficClass,
                                                                         LobbyAdmission, LobbyRoute>;
            StartupRoute startup_route(admission, route);
            std::unique_ptr<Session> prepared_session;
            std::unique_ptr<Network> prepared_network;
            const auto prepare_network = [&] {
                if (prepared_network)
                    return;
                prepared_session = std::make_unique<Session>(*world);
                // Match PartyRuntime. The image pool also needs slot metadata
                // after subtracting the driver's scratch image.
                const auto budget =
                    std::clamp<std::size_t>(contract.state_bytes * (std::size_t(launch->rollback_window) + 2) + 65536U,
                                            128U * 1024U * 1024U, 512U * 1024U * 1024U);
                if (!prepared_session->start({{epoch, launch->player_count, launch->rollback_window, budget},
                                              local,
                                              launch->input_delay_frames},
                                             message))
                    throw std::runtime_error(message);
                NetworkConfiguration config;
                if (!route.configuration(admission.incarnation(), config, message))
                    throw std::runtime_error(message);
                prepared_network = std::make_unique<Network>(*prepared_session, startup_route);
                if (!prepared_network->start(config, message))
                    throw std::runtime_error(message);
            };
            bool loaded = false;
            auto admission_report_at = Network::Clock::now();
            auto prepared_at = Network::Clock::time_point{};
            while (!shared.stop && !lobby.running()) {
                if (!lobby.owned_game_active()) {
                    shared.stop = true;
                    break;
                }
                if (prepared_network) {
                    if (!prepared_network->service())
                        throw std::runtime_error(prepared_network->error());
                } else if (!admission.service_admission())
                    throw std::runtime_error(admission.error());
                if (initial.host || admission.prepared())
                    prepare_network();
                const auto now = Network::Clock::now();
                const bool prepared = admission.prepared();
                if (admission.all_prepared() && !prepared_at.time_since_epoch().count())
                    prepared_at = now;
                if (!loaded && admission.prepared() && shared.renderer_ready) {
                    const auto active_save = world->confirmed_save();
                    const auto active_hash =
                        active_save.size() == 512
                            ? stable_hash(std::string_view(reinterpret_cast<const char*>(active_save.data()),
                                                           active_save.size()))
                            : 0;
                    if (active_hash != initial.online_save_hash)
                        throw std::runtime_error("The owned EEPROM seed does not match the verified launch save.");
                    std::fprintf(
                        stderr,
                        "[rollback][save] runtime-proof launch=%llu generation=%u expected=%llu actual=%llu bytes=%zu\n",
                        static_cast<unsigned long long>(launch_descriptor_hash(*launch)),
                        initial.online_save_generation, static_cast<unsigned long long>(initial.online_save_hash),
                        static_cast<unsigned long long>(active_hash), active_save.size());
                    lobby.mark_game_loaded(admission.baseline_identity(), initial.online_save_generation,
                                           initial.online_save_hash, launch_descriptor_hash(*launch));
                    loaded = true;
                    std::fprintf(stderr,
                                 "[rollback][admission] owner=%u checkpoint-verified; submitted normal Loaded proof\n",
                                 unsigned(local));
                }
                const auto status = prepared && !shared.renderer_ready
                                        ? std::string("INITIAL GAME STATE VERIFIED; WAITING FOR RENDERER")
                                        : admission.status();
                if (now >= admission_report_at) {
                    const auto lobby_view = lobby.runtime_view();
                    std::fprintf(
                        stderr,
                        "[rollback][admission] owner=%u received=%u wire=%u decoded=%u prepared=%d renderer=%d loaded=%d lobby-state=%d status=%s\n",
                        unsigned(local), admission.received_bytes(), admission.total_bytes(), admission.decoded_bytes(),
                        prepared, int(shared.renderer_ready.load()), loaded, int(lobby_view.state), status.c_str());
                    admission_report_at = now + std::chrono::seconds(2);
                    std::fprintf(stderr, "[rollback][transfer]%s\n", admission.diagnostics().c_str());
                }
                // The transfer has its own no-progress deadline. After it is
                // verified, waiting for Loaded/Start must also be bounded;
                // never release a peer by bypassing those integrity gates.
                if (prepared_at.time_since_epoch().count() && now - prepared_at >= std::chrono::seconds(120))
                    throw std::runtime_error(
                        "Initial game state was verified, but the synchronized start did not complete within 120 seconds. " +
                        lobby.runtime_view().status);
                report({true, PumpWait::ScenePeers, epoch, 0, 0, 0, 0, status, true});
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            if (!shared.stop) {
                admission.complete_start();
                std::fprintf(stderr,
                             "[rollback][admission] owner=%u normal Start released; starting owned simulation\n",
                             unsigned(local));
                prepare_network();
                auto& session = *prepared_session;
                dkr::online_stability::LiveDelay live_delay(dkr::online_stability::control(&lobby),
                                                            launch->input_delay_frames, launch->rollback_window);
                live_delay.local_owner(local);
                dkr::online_stability::DelayScope delay_scope(live_delay);
                dkr::online_stability::HostSettingsQualification host_settings_check(scripted_check);
                simulation_started = true;
                auto& network = *prepared_network;
                Pump pump(session, network);
                pump.command_source([local, development = launch->development] {
                    return local == 0 && development ? dkr::sdk2::take(true) : dkr::sdk2::Command{};
                });
                std::uint64_t published_epoch = 0;
                std::uint32_t published_frame = UINT32_MAX, published_replays = UINT32_MAX;
                auto last_save_at = seed;
                const auto initial_paks = world->confirmed_paks();
                std::vector<std::uint8_t> last_paks_at(initial_paks.begin(), initial_paks.end());
                auto next_save = Network::Clock::now() + std::chrono::seconds(5);
                auto observed = world->scene_view();
                auto observed_epoch = session.epoch();
                auto menu_since = session.frontier();
                auto progress_at = Network::Clock::now();
                auto progress_epoch = session.epoch();
                std::uint32_t confirmed_progress = 0;
                auto report_at = Network::Clock::now();
                auto transition_started = Network::Clock::time_point{};
                auto transition_epoch = session.epoch();
                std::optional<
                    std::tuple<PumpWait, std::uint64_t, std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t>>
                    reported_view;
                while (!shared.stop) {
                    OwnerActivity::Scope activity(shared.simulation_activity, OwnerStage::Pump);
                    if (!lobby.owned_game_active()) {
                        shared.stop = true;
                        break;
                    }
                    const auto now = Network::Clock::now();
                    const auto scene = world->scene_view();
                    if (scene.menu != observed.menu || (scene.menu && scene.menu_id != observed.menu_id) ||
                        observed_epoch != session.epoch()) {
                        observed = scene;
                        observed_epoch = session.epoch();
                        menu_since = session.frontier();
                        std::fprintf(
                            stderr,
                            "[rollback][scene] epoch=%llu menu=%d id=%d owners=%u level=%d type=%d viewports=%u\n",
                            static_cast<unsigned long long>(observed_epoch), scene.menu, scene.menu_id,
                            unsigned(scene.owners), scene.level, scene.race_type, unsigned(scene.viewports));
                    }
                    shared.observe(scene, local, launch->player_count);
                    host_settings_check.pulse(&lobby, initial.host, session.epoch(), now);
                    const bool delay_paused =
                        pump.view().wait == PumpWait::ScenePeers || pump.view().wait == PumpWait::ScenePreparation;
                    live_delay.pulse(session.epoch(), 1, session.frontier(), delay_paused,
                                     pump.view().wait == PumpWait::OwnerInput ||
                                         pump.view().wait == PumpWait::Confirmation,
                                     now, session.missing_input_mask());
                    if (!scripted_check) {
                        const auto physical = unpack(shared.input.load());
                        if (!live_delay.capture({physical.buttons, physical.stick_x, physical.stick_y,
                                                 physical.accelerator, physical.brake, physical.driving_flags},
                                                now))
                            throw std::runtime_error("Dynamic input transition queue exceeded its safe bound.");
                    }
                    for (unsigned fill = live_delay.take_fill(); fill && session.needs_local_input(true); --fill) {
                        const auto held = live_delay.held();
                        if (session.sample_local(
                                {held.buttons, held.x, held.y, held.accelerator, held.brake, held.driving_flags},
                                true) != OwnerInputResult::Accepted)
                            throw std::runtime_error("Dynamic input lead could not retain immutable owner input.");
                    }
                    if (!pump.pulse(now, [&] {
                            if (!scripted_check) {
                                const auto value = live_delay.take();
                                return PackedInput{value.buttons,     value.x,     value.y,
                                                   value.accelerator, value.brake, value.driving_flags};
                            }
                            if (scene.menu) {
                                const auto age = session.frontier() - menu_since;
                                if (scene.menu_id == 0 && age >= 150 && age % 30 == 0)
                                    return PackedInput{0x1000, 0, 0};
                                if ((scene.menu_id == 3 || scene.menu_id == 15) && age >= 50 && age % 30 == 20)
                                    return PackedInput{0x8000, 0, 0};
                                return PackedInput{};
                            }
                            return check_autopilot_input(scene.autopilot, session.local_owner(), session.frontier());
                        })) {
                        const auto lifecycle = lobby.runtime_view();
                        if (!lifecycle.active || lifecycle.owned_match_ending) {
                            shared.stop = true;
                            break;
                        }
                        throw std::runtime_error(pump.error());
                    }
                    // Once-per-scene diagnostics only. These wall-clock values
                    // never enter checkpoints, input assignment or peer hashes.
                    if (session.epoch() != transition_epoch) {
                        if (transition_started.time_since_epoch().count())
                            std::fprintf(
                                stderr,
                                "[rollback][scene-release] owner=%u old-epoch=%llu new-epoch=%llu total-us=%lld\n",
                                unsigned(local), static_cast<unsigned long long>(transition_epoch),
                                static_cast<unsigned long long>(session.epoch()),
                                static_cast<long long>(std::chrono::duration_cast<std::chrono::microseconds>(
                                                           Network::Clock::now() - transition_started)
                                                           .count()));
                        transition_started = {};
                        transition_epoch = session.epoch();
                    } else if (!transition_started.time_since_epoch().count() &&
                               (pump.view().wait == PumpWait::ScenePeers ||
                                pump.view().wait == PumpWait::ScenePreparation)) {
                        transition_started = now;
                    }
                    const auto& stats = session.statistics();
                    if (now >= report_at) {
                        const auto& packets = network.statistics();
                        std::fprintf(
                            stderr,
                            "[rollback][flow] frontier=%u lead=%u window=%u missing-frame=%u missing-mask=0x%X resource-fences=%u pending=%zu pending-age-ms=%llu max-pending-age-ms=%llu catchup=%llu replay-slices=%llu input-wait-ms=%llu confirmation-wait-ms=%llu checkpoint-bytes=%zu\n",
                            session.frontier(), stats.next_frame - stats.confirmed_frames,
                            unsigned(accepted_launch.rollback_window), stats.confirmed_frames,
                            unsigned(session.missing_input_mask()), stats.resource_fences, packets.pending_packets,
                            static_cast<unsigned long long>(packets.oldest_pending_age_ms),
                            static_cast<unsigned long long>(packets.maximum_pending_age_ms),
                            static_cast<unsigned long long>(pump.view().catchup_ticks),
                            static_cast<unsigned long long>(pump.view().replay_slices),
                            static_cast<unsigned long long>(
                                pump.view().wait_nanoseconds[unsigned(PumpWait::OwnerInput)] / 1000000),
                            static_cast<unsigned long long>(
                                pump.view().wait_nanoseconds[unsigned(PumpWait::Confirmation)] / 1000000),
                            stats.checkpoint_bytes);
                        std::fprintf(
                            stderr,
                            "[rollback][progress] epoch=%llu frame=%u confirmed=%u corrections=%u replayed=%u received=%llu rejected=%llu wait=%d\n",
                            static_cast<unsigned long long>(session.epoch()), stats.next_frame, stats.confirmed_frames,
                            stats.rollbacks, stats.replayed_frames, static_cast<unsigned long long>(packets.received),
                            static_cast<unsigned long long>(packets.rejected), int(pump.view().wait));
                        const auto current_scene = world->scene_view();
                        std::fprintf(
                            stderr,
                            "[rollback][scene-budget] level=%d type=%d menu=%u owners=%u viewports=%u finished=%u tt-camera=%u ticks-this-pulse=%u\n",
                            current_scene.level, current_scene.race_type, unsigned(current_scene.menu),
                            unsigned(current_scene.owners), unsigned(current_scene.viewports),
                            unsigned(current_scene.finished_racers), unsigned(current_scene.tt_camera),
                            pump.view().ticks_this_pulse);
                        report_at = now + std::chrono::seconds(5);
                    }
                    if (progress_epoch != session.epoch() || confirmed_progress != stats.confirmed_frames) {
                        progress_epoch = session.epoch();
                        confirmed_progress = stats.confirmed_frames;
                        progress_at = now;
                    } else if (now - progress_at >= std::chrono::seconds(90)) {
                        dkr::online_stability::flow::dump(&network);
                        throw std::runtime_error(
                            "Experimental peers made no confirmed progress for 90 seconds. The session ended safely; separate saves are retained.");
                    }
                    if (session.presentation_ready() &&
                        (published_epoch != session.epoch() || published_frame != stats.next_frame ||
                         published_replays != stats.replayed_frames)) {
                        if (!world->publish_current(session.epoch(), stats.next_frame - 1, message))
                            throw std::runtime_error(message);
                        dkr::online_stability::response::reached(session.epoch(), stats.next_frame - 1,
                                                                 dkr::online_stability::response::Stage::Publish);
                        published_epoch = session.epoch();
                        published_frame = stats.next_frame;
                        published_replays = stats.replayed_frames;
                    }
                    // The network pump runs about every millisecond, but this
                    // UI state changes at authored ticks/wait transitions.
                    // Avoid repeatedly allocating its status string and taking
                    // the UI mutex while all six displayed fields are identical.
                    const auto next_view = std::tuple{pump.view().wait,       session.epoch(), stats.next_frame,
                                                      stats.confirmed_frames, stats.rollbacks, stats.replayed_frames};
                    if (!reported_view || *reported_view != next_view) {
                        report({true,
                                pump.view().wait,
                                session.epoch(),
                                stats.next_frame,
                                stats.confirmed_frames,
                                stats.rollbacks,
                                stats.replayed_frames,
                                "Rollback",
                                false,
                                session.missing_input_mask(),
                                {},
                                shared.watching_minigame.load(std::memory_order_relaxed)});
                        reported_view = next_view;
                    }
                    if (now >= next_save) {
                        OwnerActivity::Scope stage(shared.simulation_activity, OwnerStage::SaveSnapshot);
                        const auto confirmed = world->confirmed_save();
                        const auto paks = world->confirmed_paks();
                        if (!std::equal(confirmed.begin(), confirmed.end(), last_save_at.begin(), last_save_at.end()) ||
                            !std::equal(paks.begin(), paks.end(), last_paks_at.begin(), last_paks_at.end()) ||
                            !world->confirmed_records().empty()) {
                            if (!save_writer.submit(confirmed, paks, message, world->confirmed_records()))
                                throw std::runtime_error(message);
                            // These are enqueued, not yet durable. The writer
                            // owns the persistence proof and final return fence.
                            last_save_at.assign(confirmed.begin(), confirmed.end());
                            last_paks_at.assign(paks.begin(), paks.end());
                        }
                        next_save = now + std::chrono::seconds(5);
                    }
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
                const auto& stats = session.statistics();
                std::fprintf(stderr, "[rollback][owned] epoch=%llu frame=%u confirmed=%u corrections=%u replayed=%u\n",
                             static_cast<unsigned long long>(session.epoch()), stats.next_frame, stats.confirmed_frames,
                             stats.rollbacks, stats.replayed_frames);
            }
        } catch (const std::exception& e) {
            // A match-end notification may race network.service() by one
            // packet. This is expected retirement, not a determinism failure.
            const auto lifecycle = lobby.runtime_view();
            if (lifecycle.active && !lifecycle.owned_match_ending && !simulation_started) {
                std::fprintf(stderr, "[rollback][startup-cancel] %s\n", e.what());
                lobby.request_owned_match_end(std::string("Startup stopped safely: ") + e.what());
                shared.stop = true;
            } else if (lifecycle.active && !lifecycle.owned_match_ending)
                shared.fail(e.what());
            else {
                std::fprintf(stderr, "[rollback][retired-operation] %s\n", e.what());
                shared.stop = true;
            }
        } catch (...) {
            shared.fail("The owned simulation worker failed.");
        }
        // Also run on a departure that races a network/publish operation. Only
        // confirmed EEPROM is retained; never persist speculative simulation.
        if (world)
            try {
                OwnerActivity::Scope stage(shared.simulation_activity, OwnerStage::SaveSnapshot);
                std::string message;
                if (!save_writer.submit(world->confirmed_save(), world->confirmed_paks(), message,
                                        world->confirmed_records()))
                    shared.fail(message);
            } catch (const std::exception& e) {
                shared.fail(e.what());
            } catch (...) {
                shared.fail("The confirmed online save could not be retained.");
            }
    });
    const auto started = Network::Clock::now();
    unsigned overlay_check = 0;
    std::uint16_t prior_buttons = 0;
    ConfirmedAudioMailbox::Block audio_block;
    std::array<std::int16_t, ConfirmedAudioMailbox::kMaximumBytes / 2> pcm{};
    std::uint64_t reported_audio_drops = 0;
    auto next_stall_report = started;
    std::fprintf(stderr, "[rollback][runtime] event loop started timeout=%u scripted=%d\n", timeout_seconds,
                 scripted_check);
    while (!shared.stop && !shared.simulation_done) {
        const auto motor = shared.confirmed_motor.exchange(-1, std::memory_order_acq_rel);
        if (motor >= 0)
            platform::set_rumble(initial.local_slot, motor != 0);
        // Exercise the ordinary SDL shortcut and overlay in the isolated
        // integration check. Never synthesize input in a user's live match.
        if (scripted_check && overlay_check < 2 &&
            Network::Clock::now() - started >= std::chrono::seconds(40 + 15 * overlay_check)) {
            SDL_Event shortcut{};
            shortcut.type = SDL_KEYDOWN;
            shortcut.key.windowID = SDL_GetWindowID(static_cast<SDL_Window*>(platform::sdl_window()));
            shortcut.key.state = SDL_PRESSED;
            shortcut.key.keysym.scancode = SDL_SCANCODE_F1;
            shortcut.key.keysym.sym = SDLK_F1;
            if (SDL_PushEvent(&shortcut) != 1)
                shared.fail("The isolated overlay shortcut could not be queued.");
            std::fprintf(stderr, "[rollback][check] queued ordinary overlay shortcut step=%u\n", ++overlay_check);
        }
        platform::pump_window_events(nullptr);
        platform::poll_input();
#if defined(__ANDROID__)
        // Owned play bypasses game_main's ordinary runtime loop. Preserve its
        // Android fault reporting here too; never leave peers awaiting input
        // from a failed Vulkan owner or pretend a failed GPU fence completed.
        if (graphics_health::failed()) {
            const auto failure = graphics_health::failure.load(std::memory_order_relaxed);
            char message[192];
            std::snprintf(
                message, sizeof(message),
                "Vulkan failure during online play: %s (result %d). Export logs, then close and reopen DKR-R.",
                graphics_health::stage_name(static_cast<graphics_health::Stage>(failure >> 32)),
                static_cast<std::int32_t>(failure));
            android::report_graphics_failure(message);
            if (lobby.owned_game_active())
                lobby.request_owned_match_end("A racer's graphics device failed. The match has ended.");
            shared.fail(message);
            break;
        }
#endif
        std::uint16_t buttons = 0;
        float x = 0, y = 0;
        bool blocked = false;
        platform::get_local_online_input(&buttons, &x, &y, &blocked);
        const auto pressed = std::uint16_t(buttons & ~prior_buttons);
        prior_buttons = buttons;
        const bool viewing = shared.watching_minigame.load(std::memory_order_relaxed);
        if (viewing && !blocked)
            choose_watch_camera(lobby, pressed, minigames::kSeats);
        shared.input.publish(pack(blocked || viewing ? PackedInput{} : online_input_broker().local_sample().input));
        // Device calls share SDL/input synchronization. Keep them on the event
        // owner, AFTER input sampling, never on the rollback packet consumer.
        for (unsigned i = 0; i < ConfirmedAudioMailbox::kCapacity && !shared.stop && shared.audio.take(audio_block);
             ++i) {
            for (std::size_t sample = 0; sample < audio_block.bytes / 2; ++sample) {
                const auto value =
                    std::uint16_t(audio_block.pcm[2 * sample]) | (std::uint16_t(audio_block.pcm[2 * sample + 1]) << 8);
                pcm[sample ^ 1] = std::int16_t(value); // canonical L,R -> guest-native R,L
            }
            platform::set_audio_frequency(audio_block.rate);
            platform::queue_audio(pcm.data(), audio_block.bytes / 2);
        }
        if (const auto message = save_writer.error(); !message.empty())
            shared.fail(message);
        if (Network::Clock::now() >= next_stall_report) {
            shared.simulation_activity.report_stall("simulation");
            shared.save_activity.report_stall("save");
            const auto dropped = shared.audio.dropped();
            if (dropped != reported_audio_drops) {
                std::fprintf(stderr, "[rollback][audio-output] confirmed-device-backlog dropped-blocks=%llu\n",
                             static_cast<unsigned long long>(dropped));
                reported_audio_drops = dropped;
            }
            next_stall_report = Network::Clock::now() + std::chrono::seconds(1);
        }
        const auto lifecycle = ui::lifecycle_request();
        if (!lobby.owned_game_active())
            shared.stop = true;
        const auto elapsed = Network::Clock::now() - started;
        const bool timed_out = timeout_seconds && elapsed >= std::chrono::seconds(timeout_seconds);
        if (requested_stop || lifecycle != ui::LifecycleRequest::None || timed_out) {
            std::fprintf(
                stderr, "[rollback][runtime] stop requested window=%d lifecycle=%d timeout=%d elapsed-ms=%lld\n",
                int(requested_stop.load()), int(lifecycle), timed_out,
                static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count()));
            if (requested_stop || lifecycle == ui::LifecycleRequest::Exit || lifecycle == ui::LifecycleRequest::Restart)
                lobby.disconnect(initial.host ? "The host closed the game. The lobby has closed."
                                              : "A racer closed the game.");
            else if (lobby.owned_game_active())
                lobby.request_owned_match_end(initial.host ? "The host stopped the game. The match has ended."
                                                           : "A racer stopped the game. The match has ended.");
            shared.stop = true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    workers.retire();
    platform::set_online_input_routing(false);
    {
        std::scoped_lock lock(shared.mutex);
        error = shared.failure;
    }
    report({});
    const auto ended = lobby.runtime_view();
    if (error.empty() && ended.active && ended.owned_match_ending) {
        if (!lobby.complete_owned_match_end(launch_descriptor_hash(*launch), shared.confirmed_save, error))
            lobby.fail_runtime_start(error);
    } else if (error.empty() && !ended.active) {
        const auto reason = ended.status.empty() ? "The host left. The lobby has closed." : ended.status;
        lobby.disconnect(reason);
    }
    if (error.empty() && ui::lifecycle_request() != ui::LifecycleRequest::Exit &&
        ui::lifecycle_request() != ui::LifecycleRequest::Restart)
        ui::report_online_game_end(ended.status.empty() ? "The online match ended." : ended.status, lobby.active());
    return error.empty();
}
} // namespace dkr::runtime::netplay::experimental
