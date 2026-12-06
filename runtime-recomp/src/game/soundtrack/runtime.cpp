#include "runtime.hpp"

#include "../atomic_snapshot.hpp"
#include "../custom_music.hpp"
#include "../quick_restart_policy.hpp"
#include "../revision_addresses.hpp"
#include "../runtime_legacy_mods.hpp"
#include "../time_trial/session.hpp"
#include "recomp.h"

#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <future>
#include <mutex>
#include <random>
#include <thread>

namespace dkr::runtime::soundtrack {
namespace {

constexpr std::int32_t kInGame = 0;
constexpr std::size_t kHeaderRaceType = 0x4C;
constexpr int kHubRaceType = 5;

struct Playback {
    Song song;
    std::shared_ptr<const custom_music::DecodedMusic> pcm;
};

const char* location_label(int level) {
    if (retail_hub(level))
        return "hub";
    if (retail_boss(level))
        return "boss race";
    return "course";
}

Playback prepare(const std::filesystem::path& directory, int level, const Mix& mix, std::size_t first,
                 const std::atomic<bool>* cancel) {
    const auto count = mix.shuffle ? mix.songs.size() : 1U;
    std::string error;
    for (std::size_t offset = 0; offset < count; ++offset) {
        if (cancel && cancel->load(std::memory_order_relaxed))
            return {};
        const auto& song = mix.songs[(first + offset) % count];
        if (auto pcm = decode(directory, song, error, cancel))
            return {song, std::move(pcm)};
    }
    if (!cancel || !cancel->load(std::memory_order_relaxed))
        std::fprintf(stderr, "[soundtrack] %s %d uses original music: %s\n", location_label(level), level,
                     error.c_str());
    return {};
}

// Playback state belongs to the guest thread while the game is running. The
// decoder owns a copy of its request and publishes only through that request's
// future, which is discarded when its level is left.
std::filesystem::path root;
Settings settings;
AtomicSnapshot<const Settings> saved_settings;
std::shared_ptr<const Settings> applied_settings;
LevelGate area;
SessionMode session_mode = SessionMode::Disabled;
Playback playback;
std::uint8_t pending_carrier = 0;
std::future<Playback> result;
std::shared_ptr<std::atomic<bool>> cancellation;

std::mutex decoder_mutex;
std::condition_variable_any decoder_ready;
std::packaged_task<Playback()> pending;
std::jthread decoder;

void decode_pending(std::stop_token stop) {
    for (;;) {
        std::packaged_task<Playback()> task;
        {
            std::unique_lock lock(decoder_mutex);
            if (!decoder_ready.wait(lock, stop, [] { return pending.valid(); }))
                return;
            task = std::move(pending);
        }
        task();
    }
}

gpr guest(std::uint32_t address) {
    return static_cast<gpr>(static_cast<std::int32_t>(address));
}

void clear_playback() {
    if (cancellation)
        cancellation->store(true, std::memory_order_relaxed);
    cancellation.reset();
    result = {};
    playback = {};
    pending_carrier = 0;
    custom_music::clear_personal();
}

void leave_level() {
    area.clear();
    clear_playback();
}

bool eligible() {
    return session_mode != SessionMode::Disabled && !time_trial::active() && !legacy::frozen_online_resources();
}

void refresh_saved_settings() {
    auto updated = saved_settings.load();
    if (updated && updated != applied_settings) {
        settings = *updated;
        applied_settings = std::move(updated);
    }
}

void prepare_level(int level) {
    const auto& mixes = settings.assignments(playlist_type(level));
    const auto found = mixes.find(level);
    if (found == mixes.end() || found->second.songs.empty())
        return;

    const auto& mix = found->second;
    std::size_t first = 0;
    if (mix.shuffle) {
        static std::mt19937 random(static_cast<unsigned>(std::chrono::steady_clock::now().time_since_epoch().count()));
        first = std::uniform_int_distribution<std::size_t>(0, mix.songs.size() - 1)(random);
    }
    if (!area.adventure()) {
        playback = prepare(root, level, mix, first, nullptr);
        return;
    }

    if (!decoder.joinable())
        decoder = std::jthread(decode_pending);
    cancellation = std::make_shared<std::atomic<bool>>(false);
    std::packaged_task<Playback()> task([directory = root, level, mix, first, cancel = cancellation] {
        return prepare(directory, level, mix, first, cancel.get());
    });
    result = task.get_future();
    {
        std::scoped_lock lock(decoder_mutex);
        pending = std::move(task);
    }
    decoder_ready.notify_one();
}

bool playback_ready() {
    if (result.valid() && result.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
        playback = result.get();
    return static_cast<bool>(playback.pcm);
}

void bind_playback(int level, std::uint8_t carrier) {
    const auto type = playlist_type(level);
    const auto& mix = settings.assignments(type).at(level);
    const auto frames = [&](unsigned milliseconds) {
        return std::uint64_t{milliseconds} * playback.pcm->sample_rate / 1000U;
    };
    custom_music::bind_personal(playback.pcm, carrier, playback.song.volume, mix.loop,
                                frames(playback.song.loop_start_ms), frames(playback.song.loop_end_ms),
                                type == LocationType::Course && mix.final_lap_speedup);
    std::fprintf(stderr, "[soundtrack] %s %d prepared for %s\n", location_label(level), level,
                 area.adventure() ? "Adventure" : "Track Select");
}

} // namespace

void begin_session(const std::filesystem::path& profile, SessionMode mode) {
    end_session();
    if (mode == SessionMode::Disabled)
        return;
    root = directory(profile);
    std::string error;
    settings = load(root, error);
    if (!error.empty())
        std::fprintf(stderr, "[soundtrack] %s\n", error.c_str());
    session_mode = mode;
}

void end_session() {
    session_mode = SessionMode::Disabled;
    leave_level();
    {
        std::scoped_lock lock(decoder_mutex);
        pending = {};
    }
    decoder = {};
    settings = {};
    saved_settings.store(nullptr);
    applied_settings.reset();
    root.clear();
}

void use_saved_settings(Settings value) {
    saved_settings.store(std::make_shared<const Settings>(std::move(value)));
}

bool bind_ready_music(std::uint8_t* rdram) {
    if (pending_carrier == 0 || !eligible())
        return false;
    const auto& addresses = revision_addresses::current();
    const int level = MEM_W(0, guest(addresses.CurrentMapId));
    const auto carrier = pending_carrier;
    const auto next = MEM_BU(0, guest(addresses.MusicNextSequence));
    if (!area.active(level) || MEM_BU(0, guest(addresses.CurrentSequence)) != carrier || (next != 0 && next != carrier))
        return false;

    // Keep the original music until the file is ready, then replace only
    // the background sequence for the level that requested it.
    const bool ready = playback_ready();
    if (!result.valid())
        pending_carrier = 0;
    if (ready)
        bind_playback(level, carrier);
    return ready;
}

} // namespace dkr::runtime::soundtrack

extern "C" void dkr_soundtrack_track_selected(std::uint8_t* rdram, recomp_context* ctx) {
    using namespace dkr::runtime;
    using namespace soundtrack;
    // The menu returns the number of local players for a course. Returning to
    // character select, cancelling and opening a Trophy Race all return 0.
    const auto players = static_cast<std::int32_t>(ctx->r2);
    if (eligible() && players >= 1 && players <= 4) {
        clear_playback();
        area.select(MEM_W(0, guest(revision_addresses::current().TrackIdToLoad)));
    }
}

extern "C" void dkr_soundtrack_menu() {
    using namespace dkr::runtime::soundtrack;
    if (session_mode != SessionMode::Disabled)
        leave_level();
}

extern "C" void dkr_soundtrack_load_game(std::uint8_t* rdram, recomp_context* ctx) {
    using namespace dkr::runtime;
    using namespace dkr::runtime::soundtrack;
    if (session_mode == SessionMode::Disabled)
        return;
    const auto level = static_cast<std::int32_t>(ctx->r4);
    const auto& addresses = revision_addresses::current();
    const bool in_game = MEM_W(0, guest(addresses.GameMode)) == kInGame;
    const bool adventure = adventure_enabled(session_mode) && MEM_W(0, guest(addresses.TracksMode)) == 0;
    const bool same_level = area.active(level) && adventure == area.adventure();
    const auto mode = adventure ? session_mode : SessionMode::TrackSelect;
    if (!area.load(level, eligible() && (!adventure || in_game), mode)) {
        leave_level();
    } else if (!same_level) {
        clear_playback();
        refresh_saved_settings();
        prepare_level(level);
    }
}

extern "C" void dkr_soundtrack_level_music(std::uint8_t* rdram) {
    using namespace dkr::runtime;
    using namespace soundtrack;
    if (!eligible())
        return;
    const auto& addresses = revision_addresses::current();
    const int level = MEM_W(0, guest(addresses.CurrentMapId));
    if (!legacy::current_course().empty() || custom_tracks::music_for_level(level))
        return;
    const auto header = static_cast<std::uint32_t>(MEM_W(0, guest(addresses.CurrentLevelHeader)));
    if (header == 0)
        return;
    const auto race_type = MEM_BU(kHeaderRaceType, guest(header));
    const bool boss =
        session_mode == SessionMode::AdventureBosses && retail_boss(level) && race_type == quick_restart::kBossRaceType;
    if (!area.active(level)) {
        // Adventure can resolve a requested scene to a boss introduction
        // before control reaches the race. Arm the actual race if the load
        // request did not already prepare it.
        if (!boss || MEM_W(0, guest(addresses.GameMode)) != kInGame || MEM_W(0, guest(addresses.TracksMode)) != 0)
            return;
        clear_playback();
        refresh_saved_settings();
        area.load(level, true, session_mode);
        prepare_level(level);
    }
    if (area.adventure()) {
        if (MEM_W(0, guest(addresses.GameMode)) != kInGame || MEM_W(0, guest(addresses.TracksMode)) != 0)
            return;
        switch (playlist_type(level)) {
        case LocationType::Course:
            if (!custom_tracks::track_select_race_type(race_type))
                return;
            break;
        case LocationType::Hub:
            if (race_type != kHubRaceType)
                return;
            break;
        case LocationType::BossRace:
            if (race_type != quick_restart::kBossRaceType)
                return;
            break;
        }
    }
    const auto carrier = MEM_BU(custom_tracks::kHeaderMusic, guest(header));
    if (carrier == 0)
        return;
    if (playback_ready()) {
        pending_carrier = 0;
        bind_playback(level, carrier);
    } else if ((boss || retail_hub(level)) && result.valid()) {
        pending_carrier = carrier;
    }
}
