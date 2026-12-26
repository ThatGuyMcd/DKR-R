#include "guest_call_context.hpp"
#include "party_link.hpp"
#include "replay_probe_capture.hpp"
#include "game_payload.hpp"
#include "capture_symbols.hpp"
#include "revision_addresses.hpp"
#include "runtime_netplay.hpp"
#include "runtime_save_routing.hpp"
#include "runtime_code_mods.hpp"
#include "netplay/runtime_state.hpp"
#include "ultramodern/ultramodern.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <atomic>
#include <stdexcept>
#include <utility>

namespace {
extern "C" void dkr_set_quiesced_bootstrap_callback(void (*)(std::uint8_t*, std::size_t));
recomp_context parked_cpu{};
std::uint32_t parked_revision = 0;
std::string parked_path;
std::filesystem::path requested_output;
bool requested_memory = false, consumed = false, completed = false;
unsigned capture_ticks = 0;
std::uint8_t requested_players = 2;
bool requested_host = false;
std::uint64_t requested_match = 0, requested_save_hash = 0;
DkrExperimentalBootstrap memory_fixture;
std::atomic<bool> bootstrap_complete{false};
std::atomic<const char*> bootstrap_stage{"idle"};
void after_quiescence(std::uint8_t* rdram, std::size_t memory_bytes) {
    using namespace dkr::runtime::netplay;
    // The constructor receives a locally booted CPU continuation; this image
    // is not itself a rollback checkpoint. Its other owners are now gone.
    if (!rdram || memory_bytes < kRollbackMemoryBytes || (!requested_memory && parked_path.empty()))
        return;
    if (requested_memory)
        bootstrap_stage.store("checkpoint-capture");
    try {
        // Both state participants read only while the retired native RAM is
        // still committed. Nothing exported by take_state borrows its address.
        auto code = requested_memory ? dkr::runtime::code_mods::retire_bootstrap_checkpoint({rdram, memory_bytes})
                                     : std::vector<std::uint8_t>{};
        RuntimeState diagnostic;
        dkr::runtime::repair_float_odd_pointer(parked_cpu);
        diagnostic.register_context(&parked_cpu);
        std::vector<std::uint8_t> fixture(diagnostic.snapshot_size());
        if (!diagnostic.capture(rdram, parked_revision, fixture)) {
            throw std::runtime_error("The quiesced retail continuation could not be captured.");
        }
        if (requested_memory) {
            memory_fixture.memory = std::move(fixture);
            memory_fixture.code = std::move(code);
            bootstrap_complete.store(true, std::memory_order_release);
            bootstrap_stage.store("runtime-return");
            std::fprintf(
                stderr,
                "[rollback][handoff] all native workers retired; revision=%u bytes=%zu code-bytes=%zu code-captured-before-ram-release=1\n",
                parked_revision, memory_fixture.memory.size(), memory_fixture.code.size());
            return;
        }
        FILE* file = nullptr;
#ifdef _WIN32
        _wfopen_s(&file, std::filesystem::u8path(parked_path).c_str(), L"wbx");
#else
        file = std::fopen(parked_path.c_str(), "wbx");
#endif
        if (!file) {
            std::fprintf(stderr, "[replay-probe][quiesced] exclusive creation failed\n");
            return;
        }
        const auto written = std::fwrite(fixture.data(), 1, fixture.size(), file);
        const auto closed = std::fclose(file);
        bootstrap_complete.store(written == fixture.size() && closed == 0);
        std::fprintf(stderr, "[replay-probe][quiesced] revision=%u bytes=%zu success=%d\n", parked_revision, written,
                     written == fixture.size() && closed == 0);
    } catch (const std::exception& e) {
        memory_fixture.memory.clear();
        memory_fixture.code.clear();
        memory_fixture.error = e.what();
        bootstrap_complete.store(false, std::memory_order_release);
        std::fprintf(stderr, "[rollback][handoff-failure] %s\n", e.what());
        std::fflush(stderr);
    }
}
gpr address(std::uint32_t value) {
    return static_cast<gpr>(static_cast<std::int32_t>(value));
}
int private_map() {
    // Production never selects a map. File-output fixtures remain private.
    if (requested_memory)
        return -1;
    if (!requested_output.empty())
        return 3;
#if defined(DKR_REPLAY_QUALIFICATION)
    static const int map = [] {
        const char* value = std::getenv("DKR_REPLAY_CAPTURE_MAP");
        if (!value)
            return -1;
        char* end = nullptr;
        const long parsed = std::strtol(value, &end, 10);
        if (*end)
            return -1;
        // Boulder Canyon exercises log meshes and fir billboards in one offline fixture.
        for (int allowed : {3, 4, 5, 7, 8, 10, 14, 19, 26, 30, 40, 53})
            if (parsed == allowed)
                return allowed;
        return -1;
    }();
    return map;
#else
    return -1;
#endif
}
int private_players() {
    if (requested_memory)
        return requested_players;
    if (!requested_output.empty())
        return 2;
#if defined(DKR_REPLAY_QUALIFICATION)
    const char* value = std::getenv("DKR_REPLAY_CAPTURE_PLAYERS");
    if (!value)
        return 1;
    if (value[0] >= '1' && value[0] <= '4' && value[1] == 0)
        return value[0] - '0';
    return 0;
#else
    return 0;
#endif
}
} // namespace

bool dkr_experimental_bootstrap_arm(const std::filesystem::path& output, std::string& error) {
    if (!requested_output.empty() || !output.is_absolute() || std::filesystem::exists(output)) {
        error = "Experimental bootstrap output must be a new absolute local file.";
        return false;
    }
    requested_output = output;
    return true;
}
bool dkr_experimental_bootstrap_completed() {
    return bootstrap_complete.load();
}
const char* dkr_experimental_bootstrap_stage() {
    return bootstrap_stage.load();
}
bool dkr_experimental_bootstrap_active() {
    return requested_memory;
}
bool dkr_experimental_bootstrap_arm_memory(std::uint8_t players, bool host, std::uint64_t match_id,
                                           std::uint64_t save_hash, std::string& error) {
    if (requested_memory || !requested_output.empty() || players < 2 ||
        players > dkr::runtime::netplay::kSupportedOnlinePlayers || !match_id || !save_hash) {
        error = "The local owned bootstrap cannot be armed in this state.";
        return false;
    }
    requested_players = players;
    requested_memory = true;
    bootstrap_stage.store("initialisation");
    consumed = completed = false;
    capture_ticks = 0;
    requested_host = host;
    requested_match = match_id;
    requested_save_hash = save_hash;
    memory_fixture = {};
    parked_path.clear();
    bootstrap_complete.store(false, std::memory_order_release);
    error.clear();
    return true;
}
bool dkr_experimental_bootstrap_activate_save(std::string& error) {
    if (requested_memory && dkr::runtime::spectators::party_bootstrap_active()) {
        std::vector<char> seed;
        if (!dkr::runtime::spectators::party_bootstrap_load({}, seed) ||
            dkr::runtime::netplay::stable_hash(std::string_view(seed.data(), seed.size())) != requested_save_hash) {
            error = "The private party EEPROM does not match the authenticated launch.";
            return false;
        }
        error.clear();
        return true;
    }
    return requested_memory && dkr::runtime::saves::activate_online_save_for_runtime(requested_host, requested_match,
                                                                                     requested_save_hash, error);
}
std::uint8_t dkr_experimental_bootstrap_players() {
    return requested_memory ? requested_players : 0;
}
DkrExperimentalBootstrap dkr_experimental_bootstrap_take_state() {
    // Caller must first join recomp::start, including the quiescence callback.
    dkr_set_quiesced_bootstrap_callback(nullptr);
    bootstrap_stage.store("idle");
    requested_memory = false;
    consumed = completed = false;
    capture_ticks = 0;
    requested_match = requested_save_hash = 0;
    requested_host = false;
    if (!bootstrap_complete.exchange(false, std::memory_order_acq_rel)) {
        auto error = std::move(memory_fixture.error);
        memory_fixture = {};
        return {{}, {}, std::move(error)};
    }
    return std::exchange(memory_fixture, {});
}

bool dkr_private_replay_boot(std::uint8_t* rdram, recomp_context* context) {
    const int map = private_map();
    const int players = private_players();
    if (consumed || map < 0 || !players || dkr::runtime::netplay::session().active())
        return false;
    const auto* payload = dkr::runtime::active_payload();
    if (!payload)
        return false;
    consumed = true;
    namespace a = dkr::runtime::revision_addresses;
    // Same retail single-player setup as the established custom-track auto
    // boot, but restricted to a private offline fixture and a retail map.
    const auto invoke = [&](dkr::runtime::RecompiledEntrypoint fn, gpr argument = 0) {
        dkr::runtime::GuestCallContext call(*context);
        call->r4 = argument;
        fn(rdram, call.get());
        return call->r2;
    };
    invoke(payload->titlescreen_controller_assign, 0);
    invoke(payload->input_assign_players);
    for (int p = 0; p < 4; ++p) {
        MEM_B(p, address(a::current().CharacterSelectStatus)) = p < players ? 2 : 0;
        MEM_B(p, address(a::current().ActivePlayersArray)) = p < players ? 1 : 0;
    }
    MEM_W(0, address(a::current().NumberOfReadyPlayers)) = players;
    MEM_W(0, address(a::current().NumberOfActivePlayers)) = players;
    MEM_W(0, address(a::current().TracksMode)) = 1;
    invoke(payload->set_time_trial_enabled, 0);
    const bool rev_a = a::gSelectedRevision == dkr::runtime::rom::Revision::UsV80;
    const unsigned table =
        unsigned(invoke(payload->unlock_drumstick) != 0) | (unsigned(invoke(payload->unlock_tt) != 0) << 1);
    const auto& capture = dkr::runtime::capture_symbols::for_revision(rev_a);
    MEM_W(0, address(capture.select_data)) = capture.tables[table];
    constexpr int characters[]{9, 0, 1, 2}; // Four distinct retail characters.
    for (int p = 0; p < players; ++p)
        MEM_B(p, address(a::current().CharacterIdSlots)) = characters[p];
    invoke(payload->charselect_assign_ai, players);
    invoke(payload->init_racer_headers);
#if defined(DKR_REPLAY_QUALIFICATION)
    // The shortcut bypasses Track Select. Use the retail vehicle on the
    // offline flight and hovercraft courses, preserving car replay fixtures.
    if (!requested_memory && requested_output.empty() && payload->set_level_default_vehicle &&
        (map == 7 || map == 4 || map == 8 || map == 19)) {
        const int vehicle = map == 7 ? 2 : 1;
        for (int p = 0; p < players; ++p)
            MEM_B(p, address(a::current().PlayerSelectVehicle)) = vehicle;
        invoke(payload->set_level_default_vehicle, vehicle);
    }
#endif
    MEM_W(0, address(capture.game_players)) = players - 1;
    context->r2 = (1U << 9U) | map;
    std::fprintf(stderr, "[replay-probe][private] booting retail map=%d players=%d\n", map, players);
    return true;
}

void dkr_private_replay_capture(std::uint8_t* rdram, recomp_context* context) {
    if (completed || !rdram || !context || dkr::runtime::netplay::session().active())
        return;
    namespace a = dkr::runtime::revision_addresses;
    // Production parks before the first authored main_game_loop, after retail
    // init_game and its initial input/save read. No race or scripted menu input.
    // Workers still join before after_quiescence copies this continuation.
    if (requested_memory) {
        if (MEM_W(0, address(a::current().GameMode)) != -1 || capture_ticks != 0)
            throw std::runtime_error("Owned cold boot missed the initial INTRO boundary.");
    } else if (MEM_W(0, address(a::current().GameMode)) != 0 || MEM_W(0, address(a::current().NumberOfRacers)) <= 0 ||
               MEM_W(0, address(a::current().LevelLoadTimer)) != 0) {
        capture_ticks = 0;
        return;
    }
    std::string requested_path;
    if (!requested_output.empty()) {
        const auto utf8 = requested_output.u8string();
        requested_path.assign(reinterpret_cast<const char*>(utf8.data()), utf8.size());
    }
    const char* path = requested_path.empty() ? nullptr : requested_path.c_str();
#if defined(DKR_REPLAY_QUALIFICATION)
    if (!path)
        path = std::getenv("DKR_REPLAY_CAPTURE_FILE");
#endif
    if (!requested_memory && ((!path || !*path) || ++capture_ticks < 120))
        return;
    completed = true;
    parked_cpu = *context;
    parked_revision = a::gSelectedRevision == dkr::runtime::rom::Revision::UsV80 ? 80U : 77U;
    parked_path = path ? path : "";
    dkr_set_quiesced_bootstrap_callback(after_quiescence);
    if (requested_memory)
        bootstrap_stage.store("native-worker-retirement");
    std::fprintf(stderr, requested_memory
                             ? "[rollback][boot] retail pre-INTRO boundary parked; waiting for native owners to join\n"
                             : "[replay-probe][private] parking CPU; waiting for native owners to join\n");
    ultramodern::quit();
    // The current guest tick MUST NOT run after the saved continuation. Native
    // thread retirement performs its existing scheduler/cleaner transaction.
    throw ultramodern::thread_terminated{};
}
