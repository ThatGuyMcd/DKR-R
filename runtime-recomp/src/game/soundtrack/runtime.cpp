#include "runtime.hpp"

#include "../custom_music.hpp"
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

struct Playback {
    Song song;
    std::shared_ptr<const custom_music::DecodedMusic> pcm;
};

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
        std::fprintf(stderr, "[soundtrack] course %d uses original music: %s\n", level, error.c_str());
    return {};
}

// Playback state belongs to the guest thread while the game is running. The
// decoder owns a copy of its request and publishes only through that request's
// future, which is discarded when its race is left.
std::filesystem::path root;
Settings settings;
RaceGate race;
SessionMode session_mode = SessionMode::Disabled;
Playback playback;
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
    custom_music::clear_personal();
}

void leave_race() {
    race.clear();
    clear_playback();
}

bool eligible() {
    return session_mode != SessionMode::Disabled && !time_trial::active() && !legacy::frozen_online_resources();
}

void prepare_course(int level) {
    const auto found = settings.courses.find(level);
    if (found == settings.courses.end() || found->second.songs.empty())
        return;

    const auto& mix = found->second;
    std::size_t first = 0;
    if (mix.shuffle) {
        static std::mt19937 random(static_cast<unsigned>(std::chrono::steady_clock::now().time_since_epoch().count()));
        first = std::uniform_int_distribution<std::size_t>(0, mix.songs.size() - 1)(random);
    }
    if (!race.adventure()) {
        playback = prepare(root, level, mix, first, nullptr);
        return;
    }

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
    if (error.empty() && !settings.courses.empty()) {
        session_mode = mode;
        if (mode == SessionMode::Adventure)
            decoder = std::jthread(decode_pending);
    }
}

void end_session() {
    session_mode = SessionMode::Disabled;
    leave_race();
    {
        std::scoped_lock lock(decoder_mutex);
        pending = {};
    }
    decoder = {};
    settings = {};
    root.clear();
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
        race.select(MEM_W(0, guest(revision_addresses::current().TrackIdToLoad)));
    }
}

extern "C" void dkr_soundtrack_menu() {
    using namespace dkr::runtime::soundtrack;
    if (session_mode != SessionMode::Disabled)
        leave_race();
}

extern "C" void dkr_soundtrack_load_game(std::uint8_t* rdram, recomp_context* ctx) {
    using namespace dkr::runtime;
    using namespace dkr::runtime::soundtrack;
    if (session_mode == SessionMode::Disabled)
        return;
    const auto level = static_cast<std::int32_t>(ctx->r4);
    const auto& addresses = revision_addresses::current();
    const bool in_game = MEM_W(0, guest(addresses.GameMode)) == kInGame;
    const bool adventure = session_mode == SessionMode::Adventure && MEM_W(0, guest(addresses.TracksMode)) == 0;
    const bool retry = race.active(level) && adventure == race.adventure();
    if (!race.load(level, eligible() && (!adventure || in_game), adventure)) {
        leave_race();
    } else if (!retry) {
        clear_playback();
        prepare_course(level);
    }
}

extern "C" void dkr_soundtrack_level_music(std::uint8_t* rdram) {
    using namespace dkr::runtime;
    using namespace soundtrack;
    if (!eligible())
        return;
    const auto& addresses = revision_addresses::current();
    const int level = MEM_W(0, guest(addresses.CurrentMapId));
    if (!race.active(level) || !legacy::current_course().empty() || custom_tracks::music_for_level(level))
        return;
    const auto header = static_cast<std::uint32_t>(MEM_W(0, guest(addresses.CurrentLevelHeader)));
    if (header == 0)
        return;
    if (race.adventure() &&
        (MEM_W(0, guest(addresses.GameMode)) != kInGame || MEM_W(0, guest(addresses.TracksMode)) != 0 ||
         !custom_tracks::track_select_race_type(MEM_BU(kHeaderRaceType, guest(header)))))
        return;
    const auto carrier = MEM_BU(custom_tracks::kHeaderMusic, guest(header));
    if (carrier == 0)
        return;
    // Preload during level loading. If the file still needs work when music
    // starts, keep the original for this attempt and use the result on retry.
    if (result.valid() && result.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
        playback = result.get();
    if (!playback.pcm)
        return;
    const auto& mix = settings.courses.at(level);
    const auto frames = [&](unsigned milliseconds) {
        return std::uint64_t{milliseconds} * playback.pcm->sample_rate / 1000U;
    };
    custom_music::bind_personal(playback.pcm, carrier, playback.song.volume, mix.loop,
                                frames(playback.song.loop_start_ms), frames(playback.song.loop_end_ms),
                                mix.final_lap_speedup);
    std::fprintf(stderr, "[soundtrack] course %d prepared for %s\n", level,
                 race.adventure() ? "Adventure" : "Track Select");
}
