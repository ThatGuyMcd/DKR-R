// JOINTVENTURE (magic code 24) for 2 to 8 online racers in the owned engine
// (guest-hooks/hooks.toml "owned-jv-*"). The rules are in
// src/game/netplay/jointventure_policy.hpp; this file applies them to the guest.
//
// The retail two-player Adventure stays the carrier: file select still latches
// gIsInTwoPlayerAdventure and Settings.racers slot 0 is still the lead who
// drives the hub's doors and T.T. What changes:
// - one visitor at a time can ask Taj to change their own vehicle;
// - every level of the Adventure is set up with all humans (track_setup_racers
//   counts, the racer entries and the spawn points of hubs and boss arenas);
// - a human in Settings slot s reads the controller of port ports[s], so the lead
//   can change without retail's two-player swap of controller IDs;
// - after an event the humans are reordered by place (the best placed leads);
// - objects that start events answer to the lead only.
//
// All state is in the checkpointed eight-racer block (netplay/eight_racer_block.h,
// DKR_EIGHT_JV_*). Worlds without magic code 24 never set DKR_EIGHT_JV, and then
// every hook here returns at once and the retail body runs unchanged.
#include <cstdint>

#include "probe_eight.h"
#include "achievement_symbols.hpp"
#include "online_presentation/local_pass.hpp"
#include "eight_humans_symbols.hpp"
#include "jointventure_symbols.hpp"
#include "revision_symbols.hpp"
#include "netplay/eight_racer_block.h"
#include "netplay/jointventure_drivers.hpp"
#include "netplay/jointventure_policy.hpp"
#include "netplay/jointventure_taj.hpp"
#include "taj_visit_symbols.hpp"
#include "netplay/session_links/menu_control.hpp"
#include "online_presentation/test_receive_delay.hpp"
#include "recomp.h"
#include "guest_call_context.hpp"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#if DKR_PROBE_REVISION == 77
extern "C" void dkr_experimental_v77_begin_trophy_race_teleport(uint8_t*, recomp_context*);
#else
extern "C" void dkr_experimental_v80_begin_trophy_race_teleport(uint8_t*, recomp_context*);
#endif

#define DKR_JV_JOIN2(a, b) a##b
#define DKR_JV_JOIN(a, b) DKR_JV_JOIN2(a, b)
#if DKR_PROBE_REVISION == 77
#define DKR_JV_NAME(name) DKR_JV_JOIN(dkr_experimental_v77_jv_, name)
#else
#define DKR_JV_NAME(name) DKR_JV_JOIN(dkr_experimental_v80_jv_, name)
#endif

namespace {
namespace jv = dkr::runtime::netplay::jointventure;
using Handoff = jv::DriverHandoff;
using Visit = jv::TajVisit;
constexpr const auto& taj = dkr::runtime::taj_visit::for_revision(DKR_PROBE_REVISION == 80);
using GuestFunction = void (*)(uint8_t*, recomp_context*);

// Object, Object_Racer and Settings fields (decomp include/structs.h).
constexpr std::uint32_t kObjFlags = 0x06, kObjX = 0x0C, kObjY = 0x10, kObjZ = 0x14, kObjAnimFrame = 0x18;
constexpr std::uint32_t kObjEntry = 0x3C, kObjBehaviour = 0x48, kObjInteract = 0x4C, kObjData = 0x64;
constexpr std::uint32_t kObjEmitters = 0x74, kObjProperties = 0x78;
constexpr std::uint16_t kBehaviourRacer = 1, kBehaviourExit = 7, kBehaviourSetupPoint = 11;
constexpr std::uint16_t kObjParticle = 0x8000;
constexpr std::uint32_t kRacerPlayer = 0x000, kRacerExit = 0x108, kRacerFinish = 0x1AC, kRacerVehicle = 0x1D6;
constexpr std::uint32_t kRacerFinished = 0x1D8, kRacerTransition = 0x200, kRacerCoins = 0x202;
constexpr std::uint32_t kSettingsRacers = 0x54, kRacerBytes = 0x18, kPlace = 0x06, kCharacter = 0x05;
constexpr std::uint32_t kEntryX = 2, kEntryY = 4, kEntryZ = 6, kEntryAngle = 0x0C, kEntryPlayer = 0x0E;
constexpr std::uint32_t kExitDestination = 8; // LevelObjectEntry_Exit.destinationMapId
constexpr std::uint32_t kInteractObject = 0x00, kInteractDistance = 0x13;
constexpr std::int32_t kGameModeInGame = 0;
constexpr int kVehicleBosses = 5;
constexpr std::int32_t kSilverCoinInactive = 3;
constexpr std::uint32_t kSequenceSilverCoin1 = 43; // SEQUENCE_SILVER_COIN_1
constexpr std::uint16_t kInvisiblePlayer1 = 1U << 9;
constexpr std::uint32_t kPads = 0x020, kPadBytes = 8, kActive = 0x008, kMenu = 0x00C, kRaces = 0x014;
constexpr std::uint32_t kCameras = 0x100, kCameraBytes = 0x8C;
constexpr std::uint32_t kNumPlayersStack = 0x144; // track_setup_racers' numPlayers (same in US 1.0 and 1.1)

const dkr::runtime::jointventure::symbols::Symbols& sym() {
    return dkr::runtime::jointventure::symbols::for_revision(DKR_PROBE_REVISION == 80);
}
gpr guest(std::uint32_t address) {
    return static_cast<gpr>(static_cast<std::int32_t>(address));
}
gpr block(std::uint32_t offset) {
    return guest(DKR_EIGHT_BLOCK + offset);
}
bool guest_pointer(std::uint32_t value, std::uint32_t span) {
    return value >= 0x80000000U && value < 0x80800000U - span;
}
std::uint32_t word(std::uint8_t* rdram, std::uint32_t address) {
    return static_cast<std::uint32_t>(MEM_W(0, guest(address)));
}

// A JOINTVENTURE world: block constructed by a launch with magic code 24.
bool world(std::uint8_t* rdram) {
    return MEM_W(0, block(0)) == static_cast<std::int32_t>(DKR_EIGHT_MAGIC) && MEM_W(DKR_EIGHT_JV, block(0)) == 1;
}
unsigned humans(std::uint8_t* rdram) {
    const auto n = static_cast<std::uint32_t>(MEM_W(DKR_EIGHT_HUMANS, block(0)));
    return jv::valid_humans(n) ? n : 0U;
}
// The Adventure of that world: retail's two-player Adventure latch, out of Tracks.
bool adventure(std::uint8_t* rdram) {
    return world(rdram) && humans(rdram) && MEM_W(0, guest(sym().two_player_adventure)) != 0 &&
           MEM_W(0, guest(sym().tracks_mode)) == 0;
}
jv::Scene current_scene(std::uint8_t* rdram) {
    return static_cast<jv::Scene>(MEM_W(DKR_EIGHT_JV_SCENE, block(0)) & 0xFF);
}
int header_race_type(std::uint8_t* rdram) {
    const auto header = word(rdram, sym().level_header);
    return guest_pointer(header, 0x4D) ? static_cast<int>(MEM_BU(0x4C, guest(header))) : -1;
}
jv::Ports ports(std::uint8_t* rdram) {
    jv::Ports out{};
    for (unsigned s = 0; s < jv::kMaxHumans; ++s)
        out[s] = static_cast<std::int8_t>(MEM_B(DKR_EIGHT_JV_PORTS + s, block(0)));
    return out;
}
void store_ports(std::uint8_t* rdram, const jv::Ports& p) {
    for (unsigned s = 0; s < jv::kMaxHumans; ++s)
        MEM_B(DKR_EIGHT_JV_PORTS + s, block(0)) = p[s];
}
std::uint32_t settings(std::uint8_t* rdram) {
    const auto value = word(rdram, sym().settings);
    return guest_pointer(value, kSettingsRacers + jv::kMaxHumans * kRacerBytes) ? value : 0U;
}
std::uint32_t racer_object(std::uint8_t* rdram, unsigned index) {
    const auto list = word(rdram, sym().racers);
    if (!guest_pointer(list, 10 * 4) || index >= 10)
        return 0;
    const auto object = word(rdram, list + index * 4);
    return guest_pointer(object, 0x80) &&
                   static_cast<std::uint16_t>(MEM_HU(kObjBehaviour, guest(object))) == kBehaviourRacer
               ? object
               : 0U;
}
std::uint32_t racer_data(std::uint8_t* rdram, std::uint32_t object) {
    if (!object)
        return 0;
    const auto data = word(rdram, object + kObjData);
    return guest_pointer(data, 0x210) ? data : 0U;
}
unsigned racer_count(std::uint8_t* rdram) {
    const auto n = static_cast<std::int32_t>(word(rdram, sym().racer_count));
    return n > 0 && n <= 10 ? static_cast<unsigned>(n) : 0U;
}
float guest_float(std::uint8_t* rdram, std::uint32_t address) {
    const auto bits = word(rdram, address);
    float value;
    std::memcpy(&value, &bits, 4);
    return value;
}
void store_point(std::uint8_t* rdram, std::uint32_t at, const jv::Point& p) {
    MEM_W(at + 0, block(0)) = p.x;
    MEM_W(at + 4, block(0)) = p.y;
    MEM_W(at + 8, block(0)) = p.z;
    MEM_W(at + 12, block(0)) = p.angle;
}
jv::Point load_point(std::uint8_t* rdram, std::uint32_t at) {
    jv::Point p;
    p.x = MEM_W(at + 0, block(0));
    p.y = MEM_W(at + 4, block(0));
    p.z = MEM_W(at + 8, block(0));
    p.angle = static_cast<std::int16_t>(MEM_W(at + 12, block(0)));
    return p;
}

// Reorder the humans by their places once an event finished (policy
// order_by_place): whole Settings.racers rows and their ports move together.
void apply_pending_order(std::uint8_t* rdram) {
    const bool finished = MEM_W(DKR_EIGHT_JV_PENDING, block(0)) == 1;
    const auto vacant = dkr_eight_word(rdram, DKR_EIGHT_JV_DEPARTED);
    if (!finished && !vacant)
        return;
    MEM_W(DKR_EIGHT_JV_PENDING, block(0)) = 0;
    const unsigned n = humans(rdram);
    const auto base = settings(rdram);
    if (!n || !base)
        return;
    std::array<std::int8_t, jv::kMaxHumans> places{};
    for (unsigned s = 0; s < jv::kMaxHumans; ++s)
        places[s] = static_cast<std::int8_t>(MEM_B(kSettingsRacers + s * kRacerBytes + kPlace, guest(base)));
    if (!finished)
        places.fill(-1);
    const auto order = jv::active_first(jv::order_by_place(places, n), ports(rdram), n, vacant);
    if (jv::is_identity(order, n))
        return;
    std::array<std::array<std::uint8_t, kRacerBytes>, jv::kMaxHumans> rows{};
    for (unsigned s = 0; s < n; ++s)
        for (unsigned b = 0; b < kRacerBytes; ++b)
            rows[s][b] = MEM_BU(kSettingsRacers + s * kRacerBytes + b, guest(base));
    for (unsigned s = 0; s < n; ++s)
        for (unsigned b = 0; b < kRacerBytes; ++b)
            MEM_B(kSettingsRacers + s * kRacerBytes + b, guest(base)) = static_cast<std::int8_t>(rows[order[s]][b]);
    const auto moved = jv::reorder_ports(ports(rdram), order, n);
    store_ports(rdram, moved);
    char line[128];
    int used = 0;
    for (unsigned s = 0; s < n && used >= 0 && used < int(sizeof(line)); ++s)
        used += std::snprintf(line + used, sizeof(line) - used, " slot%u=port%d", s + 1, int(moved[s]));
    std::fprintf(stderr, "[jointventure][lead] reordered by place:%s\n", line);
}

// The setup's authored start points (BHV_SETUP_POINT of its entrance), as
// track_setup_racers reads them: racer 0 and racer 1 (a boss's own point).
void read_authored_points(std::uint8_t* rdram, std::uint32_t entrance) {
    const auto list = word(rdram, sym().objects);
    const auto count = static_cast<std::int32_t>(word(rdram, sym().object_count));
    std::uint32_t found = 0;
    if (count > 0 && count <= 2048 && guest_pointer(list, 4U * unsigned(count))) {
        for (std::int32_t j = 0; j < count; ++j) {
            const auto object = word(rdram, list + static_cast<std::uint32_t>(j) * 4);
            if (!guest_pointer(object, 0x80) || (MEM_HU(kObjFlags, guest(object)) & kObjParticle) ||
                MEM_HU(kObjBehaviour, guest(object)) != kBehaviourSetupPoint ||
                word(rdram, object + kObjProperties + 4) != entrance)
                continue;
            const auto index = word(rdram, object + kObjProperties);
            if (index < jv::kMaxHumans)
                found |= 1U << index;
            if (index > 1)
                continue;
            jv::Point p;
            p.x = static_cast<std::int32_t>(guest_float(rdram, object + kObjX));
            p.y = static_cast<std::int32_t>(guest_float(rdram, object + kObjY));
            p.z = static_cast<std::int32_t>(guest_float(rdram, object + kObjZ));
            p.angle = static_cast<std::int16_t>(MEM_H(0, guest(object)));
            store_point(rdram, index ? DKR_EIGHT_JV_BOSS_AT : DKR_EIGHT_JV_FIRST, p);
        }
    }
    dkr_eight_set_word(rdram, DKR_EIGHT_JV_STARTS, found);
    MEM_W(DKR_EIGHT_JV_BOSS_SET, block(0)) = (found & 2U) ? 1 : 0;
    MEM_W(DKR_EIGHT_JV_FIRST_SET, block(0)) = (found & 1U) ? 1 : 0;
}

// Self-test only (DKR_OWNED_CHECK_JV_ROUTE): exits the lead takes on its own,
// as comma separated destination map IDs; "a/b" accepts either. Every peer
// reads the same variable, and the step taken is checkpointed.
struct Route {
    std::vector<std::vector<int>> steps;
    std::uint32_t after = 240;
    bool cup = false;
};
const Route& route() {
    static const Route value = [] {
        Route r;
        if (!dkr::online_presentation::test_fixture::jointventure_check.load())
            return r;
        const char* text = std::getenv("DKR_OWNED_CHECK_JV_ROUTE");
        if (const char* after = std::getenv("DKR_OWNED_CHECK_JV_AFTER"))
            r.after = std::uint32_t(std::strtoul(after, nullptr, 10));
        if (!text)
            return r;
        // The local fixture starts at the cabinet's accepted event. It
        // exercises the real round transition without changing any save,
        // unlock, race position, controller lease or result.
        const char* local = std::getenv("DKR_OWNED_CHECK_LOCAL_SIGNAL");
        const char* cup = std::getenv("DKR_OWNED_CHECK_JV_CUP");
        r.cup =
            local && std::strcmp(local, "1") == 0 && cup && std::strcmp(cup, "1") == 0 && std::strcmp(text, "12") == 0;
        std::vector<int> step;
        std::string number;
        for (const char* c = text;; ++c) {
            if (*c >= '0' && *c <= '9') {
                number += *c;
                continue;
            }
            if (!number.empty())
                step.push_back(std::atoi(number.c_str()));
            number.clear();
            if (*c == ',' || !*c) {
                if (!step.empty())
                    r.steps.push_back(step);
                step.clear();
            }
            if (!*c)
                break;
        }
        return r;
    }();
    return value;
}

// Hides the humans other than the lead from an object that starts an event, for
// the length of its loop (DKR_EIGHT_JV_MASK*). Retail tests playerIndex against
// PLAYER_COMPUTER there; hidden racers count as computer racers.
void hide_followers(std::uint8_t* rdram) {
    MEM_W(DKR_EIGHT_JV_MASKED, block(0)) = 0;
    if (!adventure(rdram) || current_scene(rdram) != jv::Scene::Hub)
        return;
    std::uint32_t masked = 0;
    const unsigned count = racer_count(rdram);
    for (unsigned i = 1; i < count && i < jv::kMaxHumans; ++i) {
        const auto data = racer_data(rdram, racer_object(rdram, i));
        if (!data)
            continue;
        const auto player = static_cast<std::int16_t>(MEM_H(kRacerPlayer, guest(data)));
        if (player <= 0)
            continue;
        MEM_H(DKR_EIGHT_JV_MASK + i * 2, block(0)) = player;
        MEM_H(kRacerPlayer, guest(data)) = -1;
        masked |= 1U << i;
    }
    MEM_W(DKR_EIGHT_JV_MASKED, block(0)) = static_cast<std::int32_t>(masked);
}
void show_followers(std::uint8_t* rdram) {
    if (!world(rdram))
        return;
    const auto masked = static_cast<std::uint32_t>(MEM_W(DKR_EIGHT_JV_MASKED, block(0)));
    if (!masked)
        return;
    MEM_W(DKR_EIGHT_JV_MASKED, block(0)) = 0;
    for (unsigned i = 1; i < jv::kMaxHumans; ++i) {
        if (!(masked & (1U << i)))
            continue;
        const auto data = racer_data(rdram, racer_object(rdram, i));
        if (data)
            MEM_H(kRacerPlayer, guest(data)) = MEM_H(DKR_EIGHT_JV_MASK + i * 2, block(0));
    }
}
} // namespace

// ---------------------------------------------------------------------------
// Native, outside a guest tick (probe_driver.cpp). Host-order words.

extern "C" int dkr_probe_jv_construct(uint8_t* ram, unsigned humans_in_launch) {
    if (!jv::valid_humans(humans_in_launch) || dkr_eight_word(ram, 0) != DKR_EIGHT_MAGIC ||
        dkr_eight_word(ram, DKR_EIGHT_JV) != 0)
        return 0;
    dkr_eight_set_word(ram, DKR_EIGHT_JV, 1);
    Handoff::reset(ram);
    Visit::clear(ram);
    dkr_eight_set_word(ram, DKR_EIGHT_JV_TAJ_SWAP, 0);
    std::uint8_t* const at = ram + (DKR_EIGHT_BLOCK - 0x80000000U);
    for (unsigned s = 0; s < jv::kMaxHumans; ++s)
        at[(DKR_EIGHT_JV_PORTS + s) ^ 3U] = static_cast<std::uint8_t>(s);
    dkr_eight_set_word(ram, DKR_EIGHT_JV_BOSS, ~0U);
    dkr_eight_set_word(ram, DKR_EIGHT_JV_BOSS_PLAYER, ~0U);
    return 1;
}

extern "C" int dkr_probe_jv_valid(const uint8_t* ram, unsigned humans_in_launch) {
    if (dkr_eight_word(ram, DKR_EIGHT_JV) != 1)
        return dkr_eight_word(ram, DKR_EIGHT_JV) == 0;
    const std::uint8_t* const at = ram + (DKR_EIGHT_BLOCK - 0x80000000U);
    jv::Ports p{};
    for (unsigned s = 0; s < jv::kMaxHumans; ++s)
        p[s] = static_cast<std::int8_t>(at[(DKR_EIGHT_JV_PORTS + s) ^ 3U]);
    // Hooks only run inside a guest tick: a checkpoint never holds hidden
    // followers or a boss driver's borrowed player index.
    return Handoff::valid(ram, humans_in_launch, p) && Visit::valid(ram, humans_in_launch) &&
           dkr_eight_word(ram, DKR_EIGHT_JV_MASKED) == 0 && dkr_eight_word(ram, DKR_EIGHT_JV_RESULTS) == 0 &&
           dkr_eight_word(ram, DKR_EIGHT_JV_TEXTBOX) == 0 && dkr_eight_word(ram, DKR_EIGHT_JV_BOSS_PLAYER) == ~0U &&
           dkr_eight_word(ram, DKR_EIGHT_JV_SCENE) <= 4;
}

extern "C" int dkr_probe_jv_active(const uint8_t* ram) {
    return dkr_eight_word(ram, 0) == DKR_EIGHT_MAGIC && dkr_eight_word(ram, DKR_EIGHT_JV) == 1;
}

// The port shown by a Settings slot, and the slot of a port; identity outside
// JOINTVENTURE worlds.
extern "C" unsigned dkr_probe_jv_slot_port(const uint8_t* ram, unsigned slot) {
    if (!dkr_probe_jv_active(ram) || slot >= jv::kMaxHumans)
        return slot;
    const auto vacant = dkr_eight_word(ram, DKR_EIGHT_JV_DEPARTED);
    if (vacant && dkr_eight_word(ram, DKR_EIGHT_JV_SCENE) == unsigned(jv::Scene::Hub)) {
        jv::Ports mapping{};
        for (unsigned i = 0; i < jv::kMaxHumans; ++i)
            mapping[i] = static_cast<std::int8_t>(ram[((DKR_EIGHT_BLOCK - 0x80000000U) + DKR_EIGHT_JV_PORTS + i) ^ 3U]);
        slot = jv::hub_slot(slot, mapping, dkr_eight_word(ram, DKR_EIGHT_HUMANS), vacant);
    }
    const auto port = static_cast<std::int8_t>(ram[((DKR_EIGHT_BLOCK - 0x80000000U) + DKR_EIGHT_JV_PORTS + slot) ^ 3U]);
    return port >= 0 && port < static_cast<std::int8_t>(jv::kMaxHumans) ? unsigned(port) : slot;
}
extern "C" unsigned dkr_probe_jv_port_slot(const uint8_t* ram, unsigned port) {
    if (!dkr_probe_jv_active(ram) || port >= jv::kMaxHumans)
        return port;
    for (unsigned slot = 0; slot < jv::kMaxHumans; ++slot)
        if (dkr_probe_jv_slot_port(ram, slot) == port)
            return slot;
    return port;
}

extern "C" int dkr_probe_jv_taj_port(const uint8_t* ram) {
    if (!ram || !dkr_probe_jv_active(ram) || Visit::slot(ram) >= jv::kMaxHumans)
        return -1;
    return Visit::badge(ram, dkr_eight_word(ram, DKR_EIGHT_HUMANS), dkr_probe_jv_slot_port(ram, Visit::slot(ram)));
}

// Ports seated in a running JOINTVENTURE challenge, or 0 (not one).
extern "C" unsigned dkr_probe_jv_seats(const uint8_t* ram) {
    if (!dkr_probe_jv_active(ram) || dkr_eight_word(ram, DKR_EIGHT_JV_SCENE) != unsigned(jv::Scene::Challenge))
        return 0;
    const auto n = dkr_eight_word(ram, DKR_EIGHT_HUMANS);
    if (!jv::valid_humans(n))
        return 0;
    jv::Ports p{};
    for (unsigned s = 0; s < jv::kMaxHumans; ++s)
        p[s] = static_cast<std::int8_t>(dkr_probe_jv_slot_port(ram, s));
    return jv::seat_ports(p, n);
}

// Self-test only (DKR_OWNED_CHECK_JV_DOOR=1): the follower-door check, in the
// hub the route's first exit leads to (Dino Domain: its first door is locked on
// a new save). Every peer reads the same variable and runs it before the same
// ticks from checkpointed state, so the world stays the same on all of them.
// Nothing is moved: a hub's followers start ahead of the lead, facing its doors.
//  1. The lead waits (experimental_runtime: the lead's port gives no input for
//     its first 600 frames there); the followers' autopilots drive into the locked door.
//     No message box may open, and a follower must reach the door.
//  2. Then the lead drives into it. Its box opens ("NO ENTRY").
//  3. The lead's autopilot only holds A; port 2 taps it. The box must close
//     (dkr_probe_jv_input logs who pressed A).
namespace {
bool door_check() {
    static const bool value = [] {
        if (!dkr::online_presentation::test_fixture::jointventure_check.load())
            return false;
        const char* text = std::getenv("DKR_OWNED_CHECK_JV_DOOR");
        return text && text[0] == '1' && !text[1];
    }();
    return value;
}
enum DoorStage : std::int32_t { DoorIdle = 0, DoorFollowers = 1, DoorLead = 2, DoorOpen = 3, DoorDone = 4 };
constexpr std::uint32_t kDoorCooldown = 0x0C, kDoorID = 0x0E, kDoorRadius = 0x12, kDoorText = 0x13; // Object_Door
constexpr std::uint32_t kObjCollision = 0x5C, kCollidedObj = 0x100; // Object, ObjectCollision
constexpr std::uint8_t kDinoDomain = 12; // Same level as the lead wait in experimental_runtime.cpp.
constexpr std::uint32_t kCourseFlags = 0x04, kCourseId = 0x49; // Settings
constexpr std::uint16_t kBehaviourDoor = 14;
constexpr std::uint32_t kLeadWaits = 600; // experimental_runtime.cpp's check_jv_door
// Check the retail message conditions before obj_loop_door clears the contact.
// A nearby racer alone doesn't qualify. Door type controls forced opening,
// whereas the message requires a locked flag and the same colliding racer.
int follower_at_locked_door(std::uint8_t* rdram, unsigned& distance) {
    const auto base = settings(rdram);
    const auto list = word(rdram, sym().objects);
    const auto count = static_cast<std::int32_t>(word(rdram, sym().object_count));
    if (!base || count <= 0 || count > 1024 || !guest_pointer(list, static_cast<std::uint32_t>(count) * 4))
        return -1;
    const auto flags_table = word(rdram, base + kCourseFlags);
    if (!guest_pointer(flags_table, (kDinoDomain + 1U) * 4))
        return -1;
    const auto course_flags = word(rdram, flags_table + kDinoDomain * 4);
    for (std::int32_t j = 0; j < count; ++j) {
        const auto object = word(rdram, list + static_cast<std::uint32_t>(j) * 4);
        if (!guest_pointer(object, 0x80) || (MEM_HU(kObjFlags, guest(object)) & kObjParticle) ||
            MEM_HU(kObjBehaviour, guest(object)) != kBehaviourDoor)
            continue;
        const auto door = word(rdram, object + kObjData);
        const auto interact = word(rdram, object + kObjInteract);
        if (!guest_pointer(door, 0x18) || !guest_pointer(interact, 0x18))
            continue;
        const int id = MEM_B(kDoorID, guest(door));
        if (id < 0 || id > 15 || MEM_B(kDoorText, guest(door)) == -1 || MEM_H(kDoorCooldown, guest(door)) != 0 ||
            (course_flags & (0x10000U << id)))
            continue;
        const auto gap = MEM_BU(kInteractDistance, guest(interact));
        if (gap >= MEM_BU(kDoorRadius, guest(door)))
            continue;
        const auto contact = word(rdram, interact + kInteractObject);
        const auto collision = word(rdram, object + kObjCollision);
        if (!guest_pointer(contact, 0x80) || MEM_HU(kObjBehaviour, guest(contact)) != kBehaviourRacer ||
            !guest_pointer(collision, kCollidedObj + 4) || word(rdram, collision + kCollidedObj) != contact)
            continue;
        const auto data = racer_data(rdram, contact);
        if (!data)
            continue;
        const int player = static_cast<std::int16_t>(MEM_H(kRacerPlayer, guest(data)));
        if (player > 0) {
            distance = gap;
            return player;
        }
    }
    return -1;
}
void run_door_check(std::uint8_t* rdram, std::uint32_t tick) {
    static bool traced = false; // Diagnostics only.
    if (!traced) {
        traced = true;
        std::fprintf(stderr, "[check][jointventure][door] check runs (tick %u)\n", unsigned(tick));
        std::fflush(stderr);
    }
    const auto stage = MEM_W(DKR_EIGHT_JV_DOOR, block(0));
    if (stage == DoorDone || !adventure(rdram) || current_scene(rdram) != jv::Scene::Hub)
        return;
    const auto begin = [&](DoorStage next) {
        MEM_W(DKR_EIGHT_JV_DOOR, block(0)) = next;
        MEM_W(DKR_EIGHT_JV_DOOR_AT, block(0)) = static_cast<std::int32_t>(tick);
    };
    // Exit selection advances the route before the old hub has finished.
    // The hub clock starts over at each load. Never subtract across two hubs.
    const auto base = settings(rdram);
    const auto start = static_cast<std::uint32_t>(MEM_W(DKR_EIGHT_JV_DOOR_AT, block(0)));
    if (MEM_W(DKR_EIGHT_JV_ROUTE, block(0)) != 1 || !base || MEM_BU(kCourseId, guest(base)) != kDinoDomain ||
        (stage != DoorIdle && tick < start)) {
        if (stage != DoorIdle) {
            std::fprintf(stderr, "[check][jointventure][door] INCONCLUSIVE: door check interrupted by a transition\n");
            begin(DoorDone);
        }
        return;
    }
    const bool box = MEM_BU(0, guest(sym().textbox_shown)) != 0;
    const auto since = stage == DoorIdle ? 0U : tick - start;
    switch (stage) {
    case DoorIdle:
        std::fprintf(stderr, "[check][jointventure][door] the lead waits, %u followers drive into the hub\n",
                     humans(rdram) - 1U);
        MEM_W(DKR_EIGHT_JV_DOOR_OBJ, block(0)) = 0; // Follower seen at a locked door: 1 + its player index.
        begin(DoorFollowers);
        return;
    case DoorFollowers: {
        unsigned distance = 0;
        if (MEM_W(DKR_EIGHT_JV_DOOR_OBJ, block(0)) == 0) {
            if (const int player = follower_at_locked_door(rdram, distance); player > 0) {
                MEM_W(DKR_EIGHT_JV_DOOR_OBJ, block(0)) = player + 1;
                std::fprintf(stderr,
                             "[check][jointventure][door] follower player %d is at a locked door (distance %u, "
                             "tick %u); message box shown=%d\n",
                             player + 1, distance, unsigned(since), int(box));
            }
        }
        if (box) {
            std::fprintf(stderr,
                         "[check][jointventure][door] FAIL: a message box opened while only followers "
                         "drove (tick %u)\n",
                         unsigned(since));
            begin(DoorDone);
        } else if (since + 30 >= kLeadWaits) {
            std::fprintf(stderr,
                         "[check][jointventure][door] %s: no box opened in %u ticks of followers only (a follower "
                         "%s a locked door); the lead drives now\n",
                         MEM_W(DKR_EIGHT_JV_DOOR_OBJ, block(0)) ? "PASS" : "INCONCLUSIVE", unsigned(since),
                         MEM_W(DKR_EIGHT_JV_DOOR_OBJ, block(0)) ? "reached" : "never reached");
            begin(DoorLead);
        }
        return;
    }
    case DoorLead:
        if (box) {
            std::fprintf(stderr, "[check][jointventure][door] the lead's message box opened after %u ticks\n",
                         unsigned(since));
            begin(DoorOpen);
        } else if (since >= 900) {
            std::fprintf(stderr, "[check][jointventure][door] the lead's box did not open in %u ticks\n",
                         unsigned(since));
            begin(DoorDone);
        }
        return;
    case DoorOpen:
        if (!box) {
            std::fprintf(stderr,
                         "[check][jointventure][door] PASS: the box closed after %u ticks; racers drive "
                         "again\n",
                         unsigned(since));
            begin(DoorDone);
        } else if (since >= 600) {
            std::fprintf(stderr, "[check][jointventure][door] FAIL: the box is still open after %u ticks\n",
                         unsigned(since));
            begin(DoorDone);
        }
        return;
    default:
        return;
    }
}
} // namespace

namespace {
// Also called before guest entry. Use host-order reads, not the guest thread's
// MEM_* macros. Object identities come from the live, revision-specific list.
Handoff::Field race_field(const std::uint8_t* ram) {
    Handoff::Field field{};
    const auto scene = static_cast<jv::Scene>(dkr_eight_word(ram, DKR_EIGHT_JV_SCENE));
    if (scene != jv::Scene::Race && scene != jv::Scene::Boss && scene != jv::Scene::Challenge)
        return field;
    const auto base = jv::ModelCache::base;
    const auto read = [ram](std::uint32_t addr) { return jv::ModelCache::word(ram, addr); };
    const auto half = [ram, base](std::uint32_t addr) {
        std::int16_t value;
        std::memcpy(&value, ram + ((addr - base) ^ 2U), sizeof(value));
        return value;
    };
    const auto list = read(sym().racers);
    const auto count = read(sym().racer_count);
    if (count > field.size() || !Handoff::retail_pointer(list, count * 4U))
        return field;
    for (unsigned i = 0; i < count; ++i) {
        const auto object = read(list + 4 * i);
        if (!Handoff::retail_pointer(object, 0x80) || half(object + kObjBehaviour) != kBehaviourRacer)
            continue;
        const auto data = read(object + kObjData);
        if (Handoff::retail_pointer(data, 0x210))
            field[i] = {object, data, half(data + kRacerPlayer), ram[((data - base) + kRacerFinished) ^ 3U] != 0};
    }
    return field;
}

bool transfer_drivers(std::uint8_t* ram, unsigned n, unsigned mask) {
    jv::Ports mapping{};
    for (unsigned s = 0; s < jv::kMaxHumans; ++s)
        mapping[s] =
            static_cast<std::int8_t>(ram[((DKR_EIGHT_BLOCK - jv::ModelCache::base) + DKR_EIGHT_JV_PORTS + s) ^ 3U]);
    const auto before = race_field(ram);
    auto after = before;
    if (!Handoff::transfer(ram, n, mapping, after, mask))
        return false;
    for (unsigned i = 0; i < after.size(); ++i) {
        if (after[i].player == before[i].player)
            continue;
        const auto player = static_cast<std::int16_t>(after[i].player);
        const auto offset = after[i].data - jv::ModelCache::base;
        std::memcpy(ram + ((offset + kRacerPlayer) ^ 2U), &player, sizeof(player));
        if (player < 0) {
            // Same pathing defaults used by retail when a human goes under AI
            // control. Keep their vehicle, position, power-ups and lap history.
            ram[(offset + 0x1C9U) ^ 3U] = 0;
            ram[(offset + 0x1CAU) ^ 3U] = 1;
        }
        if (dkr_eight_word(ram, DKR_EIGHT_JV_SCENE) == unsigned(jv::Scene::Boss) && jv::boss_driven_by_human(n) &&
            i == jv::boss_racer(n))
            dkr_eight_set_word(ram, DKR_EIGHT_JV_BOSS, player < 0 ? ~0U : i);
        const auto slot = player < 0 ? before[i].player : player;
        std::fprintf(stderr, "[jointventure][driver] port=%d slot=%d control=%s\n", int(mapping[slot]), slot,
                     player < 0 ? "cpu" : "player");
    }
    return true;
}
} // namespace

extern "C" int dkr_probe_replaced_port(const uint8_t* ram, uint32_t racer_object) {
    if (!ram || !racer_object || !dkr_probe_jv_active(ram) || !dkr_eight_word(ram, DKR_EIGHT_JV_DEPARTED))
        return -1;
    for (const auto& racer : race_field(ram))
        if (racer.object == racer_object)
            return Handoff::replacement(ram, racer);
    return -1;
}

// The CPU branch skips the player's lap clock. Advance the existing guest
// counter before AI movement can cross a lap boundary. Checkpoint restore
// includes this counter, so resimulation needs no separate elapsed-time state.
extern "C" uint32_t DKR_JV_NAME(replacement_clock)(uint8_t* rdram, uint32_t object, uint32_t data, int32_t rate) {
    if (rate <= 0 || !world(rdram) || current_scene(rdram) != jv::Scene::Race ||
        !MEM_W(DKR_EIGHT_JV_DEPARTED, block(0)) || !guest_pointer(object, kObjData + 4) ||
        !guest_pointer(data, 0x210) || ((object | data) & 3U) || word(rdram, object + kObjData) != data)
        return 0;
    const auto player = static_cast<int16_t>(MEM_H(kRacerPlayer, guest(data)));
    if (player != -1 || MEM_B(kRacerFinished, guest(data)) ||
        Handoff::replacement(rdram, {object, data, player, false}) < 0)
        return 0;
    namespace addresses = dkr::runtime::revision_addresses;
    constexpr auto timer =
        DKR_PROBE_REVISION == 77 ? addresses::kUsV77.RaceStartTimer : addresses::kUsV80.RaceStartTimer;
    const auto header = word(rdram, sym().level_header);
    if (word(rdram, timer) || !guest_pointer(header, 0x4D))
        return 0;
    constexpr int lap_count = 0x194, lap_times = 0x128, course_laps = 0x4B;
    const int lap = MEM_B(lap_count, guest(data));
    const int limit = MEM_B(course_laps, guest(header));
    if (lap < 0 || limit <= 0 || limit > 5 || lap >= limit)
        return 0;
    const auto at = guest(data + lap_times + 4U * static_cast<unsigned>(lap));
    const int elapsed = MEM_W(0, at);
    // Same ten-minute NTSC ceiling as the human branch on both US revisions.
    if (elapsed >= 0 && elapsed < 36000)
        MEM_W(0, at) = rate < 36000 - elapsed ? elapsed + rate : 36000;
    return static_cast<uint32_t>(limit);
}

// The crossing tick belongs to the old lap. Both AI movement routes return
// here before the player can reclaim the seat or the results can read splits.
extern "C" void DKR_JV_NAME(replacement_split)(uint8_t* rdram, uint32_t object, uint32_t data, uint32_t limit) {
    if (!limit || limit > 5 || !guest_pointer(object, kObjData + 4) || !guest_pointer(data, 0x210) ||
        ((object | data) & 3U) || word(rdram, object + kObjData) != data ||
        static_cast<int16_t>(MEM_H(kRacerPlayer, guest(data))) != -1 ||
        Handoff::replacement(rdram, {object, data, -1, false}) < 0)
        return;
    constexpr int racer_lap = 0x193, counted_lap = 0x194;
    const int current = MEM_B(racer_lap, guest(data));
    const int counted = MEM_B(counted_lap, guest(data));
    // Reversing never reopens a split. Ignore the AI's laps + 1 sentinel.
    if (counted >= 0 && current > counted && current <= static_cast<int>(limit))
        MEM_B(counted_lap, guest(data)) = static_cast<int8_t>(current);
}

// Before each tick: no hub message box in a race; self-test only: ticks spent
// in the current hub, and the follower-door check.
extern "C" void dkr_probe_jv_check_tick(uint8_t* ram) {
    if (dkr_probe_jv_active(ram)) {
        namespace seats = dkr::runtime::netplay::links::menu_control;
        const unsigned vacant = seats::departed_drivers;
        const auto n = dkr_eight_word(ram, DKR_EIGHT_HUMANS);
        const auto old = dkr_eight_word(ram, DKR_EIGHT_JV_DEPARTED);
        if ((old != vacant || !Handoff::generation(ram, 0)) &&
            Handoff::accepts(ram, n, vacant, seats::adventure_leases) &&
            (old == vacant || transfer_drivers(ram, n, vacant))) {
            Handoff::commit(ram, n, vacant, seats::adventure_leases);
            if (old != vacant)
                std::fprintf(stderr, "[jointventure][departure] inactive ports=0x%02X\n", vacant);
        }
    }
    // A hub's message box ("NO ENTRY") must never show in a race: it can open
    // while the lead is already leaving the hub (the race door's vehicle
    // screen still updates the hub's objects), after the level-load close.
    // Races have no message boxes of their own. Host-order guest bytes here.
    if (dkr_probe_jv_active(ram) && dkr_eight_word(ram, DKR_EIGHT_JV_SCENE) == unsigned(jv::Scene::Race)) {
        auto& shown = ram[(sym().textbox_shown - 0x80000000U) ^ 3U];
        if (shown) {
            shown = 0;
            ram[(sym().textbox_close - 0x80000000U) ^ 3U] = 0;
            ram[(sym().dialogue_close - 0x80000000U) ^ 3U] = 1;
            std::fprintf(stderr, "[jointventure][textbox] a hub message box was hidden in a race\n");
        }
    }
    if ((route().steps.empty() && !door_check()) || !dkr_probe_jv_active(ram) ||
        dkr_eight_word(ram, DKR_EIGHT_JV_SCENE) != unsigned(jv::Scene::Hub))
        return;
    const auto tick = dkr_eight_word(ram, DKR_EIGHT_JV_CHECK) + 1U;
    dkr_eight_set_word(ram, DKR_EIGHT_JV_CHECK, tick);
    // The door check reads the guest through MEM_*, which only holds inside a
    // guest tick: the first lead-only loop of this tick runs it.
    if (door_check())
        dkr_eight_set_word(ram, DKR_EIGHT_JV_DOOR_DUE, 1U);
}

// ---------------------------------------------------------------------------
// Guest hooks (inside a guest tick).

// init_track entry (a2 = numberOfPlayers). Decides whether the level being
// set up is a JOINTVENTURE level and gives init_track its canonical viewports.
extern "C" void DKR_JV_NAME(init_track)(uint8_t* rdram, recomp_context* ctx) {
    if (!world(rdram))
        return;
    MEM_W(DKR_EIGHT_JV_SCENE, block(0)) = 0;
    Handoff::begin_scene(rdram);
    Visit::clear(rdram);
    dkr_eight_set_word(rdram, DKR_EIGHT_JV_TAJ_SWAP, 0);
    dkr_eight_set_word(rdram, DKR_EIGHT_JV_SWITCH, 0);
    MEM_W(DKR_EIGHT_JV_CHECK, block(0)) = 0;
    if (!adventure(rdram) || static_cast<std::int32_t>(word(rdram, sym().game_mode)) != kGameModeInGame)
        return;
    // A hub message box (a locked door's "NO ENTRY") must not follow anyone
    // into the next level: while one shows, retail freezes every racer
    // (process_onscreen_textbox -> disable_racer_input). Close it through
    // retail's own path on the next textbox update.
    // Retail's close path only runs where the box is processed, which a race
    // may never reach (the self-test saw a hub's "NO ENTRY" box over a whole
    // race), so the box is also hidden at once.
    // Hiding it also needs its dialogue box closed (dialogue_try_close in
    // obj_update), or that box keeps drawing the last text.
    if (MEM_BU(0, guest(sym().textbox_shown)) != 0) {
        MEM_B(0, guest(sym().textbox_close)) = 0;
        MEM_B(0, guest(sym().textbox_shown)) = 0;
        MEM_B(0, guest(sym().dialogue_close)) = 1;
    }
    // The box can also be closed already while its dialogue box (window 1)
    // stays open: the race door's vehicle screen closes the message but never
    // reaches dialogue_try_close, and that window then drew "NO ENTRY" over a
    // whole race. Nothing may be open in window 1 when a level loads
    // (font.c dialogue_close: flags &= DIALOGUE_BOX_CLOSED).
    {
        constexpr std::uint32_t kWindowBytes = 0x28, kWindowFlags = 0x1E, kWindowOpen = 0x8000;
        const auto windows = word(rdram, sym().dialogue_boxes);
        if (guest_pointer(windows, 2 * kWindowBytes)) {
            const auto at = windows + kWindowBytes + kWindowFlags;
            const auto flags = static_cast<std::uint16_t>(MEM_HU(0, guest(at)));
            if (flags & kWindowOpen) {
                MEM_H(0, guest(at)) = static_cast<std::int16_t>(flags & ~kWindowOpen);
                std::fprintf(stderr, "[jointventure][textbox] closed a dialogue window left open by the last level\n");
            }
        }
    }
    apply_pending_order(rdram);
    const auto scene = jv::scene(header_race_type(rdram));
    if (scene == jv::Scene::None)
        return;
    MEM_W(DKR_EIGHT_JV_SCENE, block(0)) = static_cast<std::int32_t>(scene);
    ctx->r6 = static_cast<gpr>(static_cast<std::int32_t>(jv::init_players(humans(rdram))));
}

// track_setup_racers entry (a1 = entranceID), called from the eight-racer
// setup hook. Returns 1 when this is a JOINTVENTURE level (the Tracks rules of
// that hook must then stay out).
extern "C" int dkr_probe_jv_setup_begin(uint8_t* rdram, recomp_context* ctx) {
    if (!world(rdram))
        return 0;
    MEM_W(DKR_EIGHT_JV_SETUP, block(0)) = 0;
    if (!adventure(rdram))
        return 0;
    MEM_W(kActive, block(0)) = 0;
    const auto scene = current_scene(rdram);
    if (scene == jv::Scene::None || jv::scene(header_race_type(rdram)) != scene)
        return 1; // An Adventure level that keeps retail rules (cutscenes).
    const unsigned n = humans(rdram);
    MEM_W(DKR_EIGHT_JV_SETUP, block(0)) = 1;
    MEM_W(DKR_EIGHT_JV_SPAWNS, block(0)) = 0;
    MEM_W(DKR_EIGHT_JV_SYNTH, block(0)) = 0;
    MEM_W(DKR_EIGHT_JV_ENTRY, block(0)) = 0;
    MEM_W(DKR_EIGHT_JV_BOSS, block(0)) = -1;
    MEM_W(DKR_EIGHT_JV_SWITCH, block(0)) = 0;
    Visit::clear(rdram);
    dkr_eight_set_word(rdram, DKR_EIGHT_JV_TAJ_SWAP, 0);
    MEM_W(DKR_EIGHT_JV_ENTRANCE, block(0)) = static_cast<std::int32_t>(ctx->r5);
    read_authored_points(rdram, static_cast<std::uint32_t>(ctx->r5));
    // Players 5 to 8 read the block's pads and use banked cameras while a
    // JOINTVENTURE level runs (probe_eight.cpp kActive).
    const bool wide = n > jv::kRetailPlayers;
    MEM_W(kActive, block(0)) = wide ? 1 : 0;
    if (wide) {
        MEM_W(kMenu, block(0)) = static_cast<std::int32_t>(jv::kRetailPlayers);
        MEM_W(kRaces, block(0)) = MEM_W(kRaces, block(0)) + 1;
        for (unsigned i = 0; i < jv::kMaxHumans - jv::kRetailPlayers; ++i)
            for (std::uint32_t b = 0; b < kCameraBytes; b += 4)
                MEM_W(kCameras + i * kCameraBytes + b, block(0)) = 0;
    }
    static const char* const kNames[] = {"none", "hub", "race", "challenge", "boss"};
    std::fprintf(stderr, "[jointventure][setup] %s humans=%u entrance=%d\n", kNames[unsigned(scene) % 5], n,
                 static_cast<int>(ctx->r5));
    return 1;
}

// track_setup_racers, right after it decided how many racers and players there
// are (before the legacy character AI event 1): give a JOINTVENTURE level its
// own counts. numPlayers is the function's stack word at 0x144.
extern "C" void DKR_JV_NAME(setup_counts)(uint8_t* rdram, recomp_context* ctx) {
    if (!world(rdram) || MEM_W(DKR_EIGHT_JV_SETUP, block(0)) != 1)
        return;
    const auto c = jv::counts(current_scene(rdram), humans(rdram));
    if (!c.racers)
        return;
    MEM_W(kNumPlayersStack, ctx->r29) = static_cast<std::int32_t>(c.humans);
    MEM_W(0, guest(sym().racer_count)) = static_cast<std::int32_t>(c.racers);
    MEM_W(0, guest(sym().scene_viewports)) = static_cast<std::int32_t>(c.viewports);
    if (current_scene(rdram) == jv::Scene::Boss && jv::boss_driven_by_human(humans(rdram)) &&
        !dkr_eight_word(rdram, DKR_EIGHT_JV_DEPARTED))
        MEM_W(DKR_EIGHT_JV_BOSS, block(0)) = static_cast<std::int32_t>(jv::boss_racer(humans(rdram)));
}

// track_setup_racers, after it stored racerEntry->playerIndex for spawn i
// (s0 = i, s4 = Settings slot, s6 = racerEntry). Slot 4 must not read as a
// computer racer; in a boss arena humans 2 and up take the player vehicle path.
extern "C" void DKR_JV_NAME(entry_player)(uint8_t* rdram, recomp_context* ctx) {
    if (!world(rdram) || MEM_W(DKR_EIGHT_JV_SETUP, block(0)) != 1)
        return;
    const unsigned n = humans(rdram);
    const auto entry = static_cast<std::uint32_t>(ctx->r22);
    const auto slot = static_cast<std::uint32_t>(ctx->r20);
    const auto spawn = static_cast<std::uint32_t>(ctx->r16);
    if (!guest_pointer(entry, 0x10))
        return;
    MEM_W(DKR_EIGHT_JV_SPAWNS, block(0)) = static_cast<std::int32_t>(spawn);
    MEM_W(DKR_EIGHT_JV_ENTRY, block(0)) = static_cast<std::int32_t>(entry);
    const auto stored = static_cast<std::int16_t>(MEM_H(kEntryPlayer, guest(entry)));
    MEM_H(kEntryPlayer, guest(entry)) = jv::encode_entry_player(stored, slot, n);
    // D_8011AD3C = 1 gives spawn 0 the player vehicle and the rest the boss's;
    // 0 lets the ordinary path ask get_player_selected_vehicle (owned hook:
    // the boss arena's player vehicle). The spawn_object hook sets it back to 1.
    if (current_scene(rdram) == jv::Scene::Boss)
        MEM_B(0, guest(sym().boss_setup)) = jv::boss_player_vehicle(spawn, n) ? 0 : 1;
}

// spawn_object entry (a0 = entry). Racer spawns of a JOINTVENTURE setup: hubs and
// boss arenas author fewer start points than racers.
extern "C" void DKR_JV_NAME(spawn)(uint8_t* rdram, recomp_context* ctx) {
    if (!world(rdram) || MEM_W(DKR_EIGHT_JV_SETUP, block(0)) != 1)
        return;
    const auto entry = static_cast<std::uint32_t>(ctx->r4);
    if (!entry || entry != static_cast<std::uint32_t>(MEM_W(DKR_EIGHT_JV_ENTRY, block(0))))
        return;
    MEM_W(DKR_EIGHT_JV_ENTRY, block(0)) = 0;
    const auto scene = current_scene(rdram);
    const unsigned n = humans(rdram);
    const auto spawn = static_cast<std::uint32_t>(MEM_W(DKR_EIGHT_JV_SPAWNS, block(0)));
    if (scene == jv::Scene::Boss)
        MEM_B(0, guest(sym().boss_setup)) = 1;
    if ((scene != jv::Scene::Hub && scene != jv::Scene::Boss) || spawn == 0 || spawn >= jv::kMaxHumans)
        return;
    if (MEM_W(DKR_EIGHT_JV_FIRST_SET, block(0)) != 1)
        return; // No authored point to start a grid from: keep what retail chose.
    const auto first = load_point(rdram, DKR_EIGHT_JV_FIRST);
    jv::Point at;
    if (scene == jv::Scene::Hub) {
        const jv::Point authored{int(MEM_H(kEntryX, guest(entry))), int(MEM_H(kEntryY, guest(entry))),
                                 int(MEM_H(kEntryZ, guest(entry)))};
        if (jv::nearby_hub_start(first, authored, dkr_eight_word(rdram, DKR_EIGHT_JV_STARTS), spawn))
            return;
    }
    if (scene == jv::Scene::Boss && spawn == jv::boss_racer(n)) {
        if (MEM_W(DKR_EIGHT_JV_BOSS_SET, block(0)) != 1)
            return; // No authored boss point: keep what retail chose.
        at = load_point(rdram, DKR_EIGHT_JV_BOSS_AT);
    } else {
        at = jv::grid_point(first, spawn, scene == jv::Scene::Hub);
    }
    MEM_H(kEntryX, guest(entry)) = static_cast<std::int16_t>(at.x);
    MEM_H(kEntryY, guest(entry)) = static_cast<std::int16_t>(at.y);
    MEM_H(kEntryZ, guest(entry)) = static_cast<std::int16_t>(at.z);
    MEM_H(kEntryAngle, guest(entry)) = at.angle;
    MEM_W(DKR_EIGHT_JV_SYNTH, block(0)) = MEM_W(DKR_EIGHT_JV_SYNTH, block(0)) | static_cast<std::int32_t>(1U << spawn);
}

// track_setup_racers returns: retail turned every racer to spawnAngle[i], which
// holds nothing for a point it did not read.
extern "C" void DKR_JV_NAME(setup_end)(uint8_t* rdram) {
    if (!world(rdram) || MEM_W(DKR_EIGHT_JV_SETUP, block(0)) != 1)
        return;
    MEM_W(DKR_EIGHT_JV_SETUP, block(0)) = 0;
    const auto synth = static_cast<std::uint32_t>(MEM_W(DKR_EIGHT_JV_SYNTH, block(0)));
    const unsigned n = humans(rdram);
    const auto first = load_point(rdram, DKR_EIGHT_JV_FIRST);
    const auto boss = load_point(rdram, DKR_EIGHT_JV_BOSS_AT);
    Handoff::begin_scene(rdram);
    if (const auto mask = dkr_eight_word(rdram, DKR_EIGHT_JV_DEPARTED))
        transfer_drivers(rdram, n, mask);
    if (current_scene(rdram) == jv::Scene::Boss && jv::boss_driven_by_human(n) &&
        !dkr_eight_word(rdram, DKR_EIGHT_JV_DEPARTED)) {
        const auto slot = jv::boss_racer(n);
        const auto data = racer_data(rdram, racer_object(rdram, slot));
        const auto mapping = ports(rdram);
        if (data && jv::valid_ports(mapping, n) && MEM_B(kRacerVehicle, guest(data)) >= kVehicleBosses) {
            // The input hook resolves this Settings slot to the last-placed port.
            MEM_H(kRacerPlayer, guest(data)) = static_cast<std::int16_t>(slot);
            std::fprintf(stderr, "[jointventure][boss] slot=%u controller=%d vehicle=%d\n", slot + 1,
                         int(mapping[slot]) + 1, int(MEM_B(kRacerVehicle, guest(data))));
        }
    }
    for (unsigned i = 1; i < jv::kMaxHumans; ++i) {
        if (!(synth & (1U << i)))
            continue;
        const auto object = racer_object(rdram, i);
        if (!object)
            continue;
        const bool boss_point = current_scene(rdram) == jv::Scene::Boss && i == jv::boss_racer(n);
        MEM_H(0, guest(object)) = boss_point ? boss.angle : first.angle;
    }
    std::fprintf(stderr, "[jointventure][setup] racers=%u viewports=%d grid-points=0x%02X boss-driver=%d\n",
                 racer_count(rdram), static_cast<int>(word(rdram, sym().scene_viewports)), unsigned(synth),
                 static_cast<int>(MEM_W(DKR_EIGHT_JV_BOSS, block(0))));
}

// obj_init_racer returns (from the eight-racer hook): the racer's player index
// from its entry (slot 4 is carried as 8). Returns 1 when it decided.
extern "C" int dkr_probe_jv_racer_init(uint8_t* rdram, uint32_t object, uint32_t entry) {
    if (!world(rdram) || MEM_W(DKR_EIGHT_JV_SETUP, block(0)) != 1)
        return 0;
    if (!guest_pointer(entry, 0x10) || !guest_pointer(object, 0x68) ||
        static_cast<std::uint16_t>(MEM_HU(kObjBehaviour, guest(object))) != kBehaviourRacer)
        return 1;
    const auto data = racer_data(rdram, object);
    if (!data)
        return 1;
    const int player =
        jv::decode_entry_player(static_cast<std::int16_t>(MEM_H(kEntryPlayer, guest(entry))), humans(rdram));
    MEM_H(kRacerPlayer, guest(data)) = static_cast<std::int16_t>(player);
    return 1;
}

// get_player_selected_vehicle entry (from the eight-racer hook): in a hub
// everyone drives the vehicle of the entrance, in a boss arena the boss race's
// player vehicle. Returns 1 with v0 set.
extern "C" int dkr_probe_jv_vehicle(uint8_t* rdram, recomp_context* ctx) {
    if (!world(rdram) || MEM_W(DKR_EIGHT_JV_SETUP, block(0)) != 1)
        return 0;
    const auto scene = current_scene(rdram);
    if (scene == jv::Scene::Hub) {
        ctx->r2 = static_cast<gpr>(MEM_B(0, guest(sym().setup_vehicle)));
        return 1;
    }
    if (scene == jv::Scene::Boss) {
        const auto id = static_cast<std::uint32_t>(MEM_BU(1, guest(sym().boss_ids)));
        ctx->r2 = static_cast<gpr>(MEM_B(id * 2, guest(sym().boss_vehicles)));
        return 1;
    }
    return 0;
}

// input_* entry (from the eight-racer hook): slot -> port. Returns 1 with v0
// set, 2 with a0 set to the raw stick, 0 for the retail body (a0 may now name
// another retail controller slot), -1 when this world is not in its Adventure.
extern "C" int dkr_probe_jv_input(uint8_t* rdram, recomp_context* ctx, unsigned kind) {
    if (!adventure(rdram))
        return -1;
    auto player = static_cast<std::int32_t>(ctx->r4);
    if (player < 0 || player >= static_cast<std::int32_t>(jv::kMaxHumans))
        return -1;
    const auto visitor = dkr_eight_word(rdram, DKR_EIGHT_JV_TAJ_CONTEXT);
    if (visitor && !player) {
        if (visitor > humans(rdram)) {
            ctx->r2 = 0; // Retired owner. No other seat may press a dialogue key.
            return 1;
        }
        player = static_cast<std::int32_t>(visitor - 1);
    }
    if (!visitor && player == 0 && kind == 1 && current_scene(rdram) == jv::Scene::Hub && route().cup &&
        dkr_eight_word(rdram, DKR_EIGHT_JV_ROUTE) == 1 && dkr_eight_word(rdram, DKR_EIGHT_JV_CHECK) >= 120) {
        const auto& symbols =
            DKR_PROBE_REVISION == 77 ? dkr::runtime::achievements::symbols77 : dkr::runtime::achievements::symbols80;
        if (word(rdram, symbols.map) == 12 && !word(rdram, symbols.trophy_world)) {
            dkr_eight_set_word(rdram, DKR_EIGHT_JV_ROUTE, 2);
            dkr::runtime::GuestCallContext call(*ctx);
            call->r29 = ctx->r29 - 0x40;
#if DKR_PROBE_REVISION == 77
            dkr_experimental_v77_begin_trophy_race_teleport(rdram, &call.context);
#else
            dkr_experimental_v80_begin_trophy_race_teleport(rdram, &call.context);
#endif
            std::fprintf(stderr, "[check][cup] cabinet event in Dino Domain\n");
        }
    }
    // A hub message box answers to player 1 only (dialogue_challenge_loop); a
    // follower may have opened it. Every human's A closes it.
    if (!visitor && kind == 1 && player == 0 && MEM_W(DKR_EIGHT_JV_TEXTBOX, block(0)) == 1) {
        std::uint32_t pressed = 0;
        const unsigned n = humans(rdram);
        for (unsigned slot = 0; slot < n; ++slot) {
            const auto p = static_cast<std::int8_t>(MEM_B(DKR_EIGHT_JV_PORTS + slot, block(0)));
            if (p >= 0 && p < static_cast<std::int8_t>(jv::kRetailPlayers)) {
                pressed |= static_cast<std::uint16_t>(MEM_HU(p * 2, guest(sym().buttons_pressed)));
            } else if (p >= 0 && p < static_cast<std::int8_t>(jv::kMaxHumans)) {
                const auto pad = kPads + static_cast<std::uint32_t>(p) * kPadBytes;
                const auto held = static_cast<std::uint16_t>(MEM_HU(pad, block(0)));
                const auto previous = static_cast<std::uint16_t>(MEM_HU(pad + 2, block(0)));
                pressed |= static_cast<std::uint16_t>((previous ^ held) & held);
            }
        }
        ctx->r2 = pressed;
        if (pressed & 0x8000U) { // Diagnostics only: who closed a hub message box.
            char who[64];
            int used = 0;
            for (unsigned slot = 0; slot < n && used >= 0 && used < int(sizeof(who)); ++slot) {
                const auto p = static_cast<std::int8_t>(MEM_B(DKR_EIGHT_JV_PORTS + slot, block(0)));
                std::uint16_t own = 0;
                if (p >= 0 && p < static_cast<std::int8_t>(jv::kRetailPlayers))
                    own = static_cast<std::uint16_t>(MEM_HU(p * 2, guest(sym().buttons_pressed)));
                else if (p >= 0 && p < static_cast<std::int8_t>(jv::kMaxHumans)) {
                    const auto pad = kPads + static_cast<std::uint32_t>(p) * kPadBytes;
                    const auto held = static_cast<std::uint16_t>(MEM_HU(pad, block(0)));
                    own = static_cast<std::uint16_t>((MEM_HU(pad + 2, block(0)) ^ held) & held);
                }
                if (own & 0x8000U)
                    used += std::snprintf(who + used, sizeof(who) - used, " slot%u(port%d)", slot + 1, int(p) + 1);
            }
            std::fprintf(stderr, "[jointventure][textbox] A pressed by%s\n", used ? who : " nobody");
        }
        return 1;
    }
    const auto slot =
        dkr_eight_word(rdram, DKR_EIGHT_JV_DEPARTED) && current_scene(rdram) == jv::Scene::Hub
            ? jv::hub_slot(unsigned(player), ports(rdram), humans(rdram), dkr_eight_word(rdram, DKR_EIGHT_JV_DEPARTED))
            : unsigned(player);
    const auto port = static_cast<std::int8_t>(MEM_B(DKR_EIGHT_JV_PORTS + slot, block(0)));
    if (port < 0 || port >= static_cast<std::int8_t>(jv::kMaxHumans))
        return -1;
    if (port < static_cast<std::int8_t>(jv::kRetailPlayers)) {
        ctx->r4 = static_cast<gpr>(port);
        return 0;
    }
    const auto pad = kPads + static_cast<std::uint32_t>(port) * kPadBytes;
    const auto held = static_cast<std::uint16_t>(MEM_HU(pad, block(0)));
    const auto previous = static_cast<std::uint16_t>(MEM_HU(pad + 2, block(0)));
    switch (kind) {
    case 0:
        ctx->r2 = held;
        return 1;
    case 1:
        ctx->r2 = static_cast<std::uint16_t>((previous ^ held) & held);
        return 1;
    case 2:
        ctx->r2 = static_cast<std::uint16_t>((previous ^ held) & previous);
        return 1;
    case 3:
        ctx->r4 = static_cast<gpr>(static_cast<std::int8_t>(MEM_B(pad + 4, block(0))));
        return 2;
    case 4:
        ctx->r4 = static_cast<gpr>(static_cast<std::int8_t>(MEM_B(pad + 5, block(0))));
        return 2;
    default:
        return -1;
    }
}

// swap_lead_player entry: the lead changes by place (apply_pending_order), not
// by retail's swap of slots 0 and 1. Returns 1 to skip the retail body.
extern "C" int DKR_JV_NAME(swap_lead)(uint8_t* rdram) {
    return adventure(rdram) ? 1 : 0;
}

// is_race_started_by_player_two / is_player_two_in_control entry: retail's
// two-player renumbering stays off; slot 0 is always the lead's own racer.
extern "C" int DKR_JV_NAME(player_two_lead)(uint8_t* rdram, recomp_context* ctx) {
    if (!adventure(rdram))
        return 0;
    ctx->r2 = 0;
    return 1;
}

// get_active_player_count entry (only the pause buttons read it).
extern "C" int DKR_JV_NAME(active_players)(uint8_t* rdram, recomp_context* ctx) {
    if (!adventure(rdram))
        return 0;
    const auto count = jv::active_player_count(jv::scene(header_race_type(rdram)), humans(rdram));
    if (!count)
        return 0;
    ctx->r2 = static_cast<gpr>(count);
    return 1;
}

// get_multiplayer_racer_count entry: retail's 6 racers of two-player
// Adventure are 8 here (track setup and the results tables).
extern "C" int DKR_JV_NAME(multiplayer_racers)(uint8_t* rdram, recomp_context* ctx) {
    if (!adventure(rdram))
        return 0;
    ctx->r2 = static_cast<gpr>(jv::kRaceRacers);
    return 1;
}

// init_racer_headers returns: a new Adventure starts the humans at the back
// of the grid, and the menus' pretend player count is done.
extern "C" void DKR_JV_NAME(racer_headers)(uint8_t* rdram) {
    if (!adventure(rdram))
        return;
    MEM_W(DKR_EIGHT_JV_MENU, block(0)) = 0;
    const auto base = settings(rdram);
    if (!base)
        return;
    for (unsigned s = 0; s < jv::kRaceRacers; ++s)
        MEM_B(kSettingsRacers + s * kRacerBytes + kPlace, guest(base)) = jv::initial_place(s);
}

// charselect_free entry (from the eight-racer hook, after it): leaving forwards
// with three or more players, retail would skip Game Select and its Adventure.
extern "C" void dkr_probe_jv_select_leave(uint8_t* rdram) {
    if (!world(rdram))
        return;
    const auto& s = sym();
    const auto players = static_cast<std::uint32_t>(word(rdram, s.active_players));
    if (!jv::pretend_two_players(players, static_cast<std::int32_t>(word(rdram, s.menu_delay)),
                                 static_cast<std::int32_t>(word(rdram, s.entered_select_from))))
        return;
    MEM_W(DKR_EIGHT_JV_MENU, block(0)) = static_cast<std::int32_t>(players);
    MEM_W(0, guest(s.active_players)) = 2;
    std::fprintf(stderr, "[jointventure][menus] %u players go to Game Select\n", unsigned(players));
}

// gameselect_free entry: Tracks or Back give the real player count back.
extern "C" void DKR_JV_NAME(game_select_leave)(uint8_t* rdram) {
    if (!world(rdram))
        return;
    const auto real = static_cast<std::uint32_t>(MEM_W(DKR_EIGHT_JV_MENU, block(0)));
    if (!real)
        return;
    const auto& s = sym();
    const auto exit = jv::game_select_exit(static_cast<std::int32_t>(word(rdram, s.menu_delay)),
                                           static_cast<std::int32_t>(word(rdram, s.menu_cursor)),
                                           static_cast<std::int32_t>(word(rdram, s.menu_stage)));
    if (exit == jv::GameSelectExit::Tracks || exit == jv::GameSelectExit::Back) {
        MEM_W(0, guest(s.active_players)) = static_cast<std::int32_t>(real);
        MEM_W(DKR_EIGHT_JV_MENU, block(0)) = 0;
    }
    if (exit == jv::GameSelectExit::Adventure)
        std::fprintf(stderr, "[jointventure][menus] Adventure for %u players\n", unsigned(real));
}

// Retail can finish a Trophy when every human is done or only one car
// remains. A replacement still owes its own finish, unlike a stock CPU.
extern "C" int DKR_JV_NAME(wait_for_driver)(uint8_t* rdram) {
    return dkr_probe_jv_active(rdram) && dkr_eight_word(rdram, DKR_EIGHT_JV_DEPARTED) &&
           current_scene(rdram) == jv::Scene::Race && adventure(rdram) && Handoff::waiting(rdram, race_field(rdram));
}

// race_check_finish entry and returns: when an event finishes, its places
// decide the next lead (applied at the next level), and race_transition_adventure
// hands the balloon scene to the winning human, as retail does for player 2.
extern "C" void DKR_JV_NAME(finish_begin)(uint8_t* rdram) {
    if (adventure(rdram)) {
        MEM_W(DKR_EIGHT_JV_FINISH, block(0)) = MEM_W(0, guest(sym().race_finish_triggered));
    }
}
extern "C" void DKR_JV_NAME(finish_end)(uint8_t* rdram) {
    if (route().cup && adventure(rdram) && current_scene(rdram) == jv::Scene::Race) {
        const auto& symbols =
            DKR_PROBE_REVISION == 77 ? dkr::runtime::achievements::symbols77 : dkr::runtime::achievements::symbols80;
        const auto field = race_field(rdram);
        const auto round = word(rdram, symbols.trophy_round);
        const auto level = word(rdram, symbols.map);
        const auto mask = dkr_eight_word(rdram, DKR_EIGHT_JV_DEPARTED);
        unsigned crossed = 0;
        for (unsigned i = 0; i < field.size(); ++i)
            crossed |= unsigned(field[i].finished) << i;
        static thread_local std::array<unsigned, 4> last{};
        const std::array<unsigned, 4> state{round, level, mask, crossed};
        if (last != state) {
            last = state;
            std::fprintf(stderr, "[check][cup] world=%u round=%u level=%u mask=%02x crossed=%02x wait=%d\n",
                         word(rdram, symbols.trophy_world), round, level, mask, crossed,
                         int(Handoff::waiting(rdram, field)));
            for (const auto& r : field) {
                if (const auto port = Handoff::replacement(rdram, r); port >= 0)
                    std::fprintf(stderr, "[check][cup] cpu=%d lap=%d finished=%d place=%d\n", port,
                                 int(MEM_B(0x193, guest(r.data))), int(r.finished),
                                 int(MEM_H(kRacerFinish, guest(r.data))));
            }
        }
    }
    if (!adventure(rdram) || current_scene(rdram) == jv::Scene::None || MEM_W(DKR_EIGHT_JV_FINISH, block(0)) != 0 ||
        MEM_W(0, guest(sym().race_finish_triggered)) == 0)
        return;
    MEM_W(DKR_EIGHT_JV_FINISH, block(0)) = 1;
    MEM_W(DKR_EIGHT_JV_PENDING, block(0)) = 1;
    const auto base = settings(rdram);
    const unsigned n = humans(rdram);
    if (!base)
        return;
    std::array<std::int8_t, jv::kMaxHumans> places{};
    for (unsigned s = 0; s < jv::kMaxHumans; ++s)
        places[s] = static_cast<std::int8_t>(MEM_B(kSettingsRacers + s * kRacerBytes + kPlace, guest(base)));
    const auto order =
        jv::active_first(jv::order_by_place(places, n), ports(rdram), n, dkr_eight_word(rdram, DKR_EIGHT_JV_DEPARTED));
    MEM_B(0, guest(sym().swap_lead)) = order[0] != 0 ? 1 : 0;
    std::fprintf(stderr, "[jointventure][finish] best placed human slot %u\n", unsigned(order[0]) + 1U);
}

// race_check_finish, the challenge award test of racer[1] (t8 = its place):
// any human racer who finished first wins the challenge (racer[] at sp+0x6C).
extern "C" int DKR_JV_NAME(challenge_winner)(uint8_t* rdram, recomp_context* ctx) {
    if (!adventure(rdram))
        return 0;
    std::array<jv::ChallengeRacer, jv::kChallengeRacers> racers{};
    const unsigned count = racer_count(rdram);
    for (unsigned i = 0; i < count && i < jv::kChallengeRacers; ++i) {
        const auto data = static_cast<std::uint32_t>(MEM_W(0x6C + i * 4, ctx->r29));
        if (!guest_pointer(data, 0x1B0))
            continue;
        racers[i].player = static_cast<std::int16_t>(MEM_H(kRacerPlayer, guest(data)));
        racers[i].place = static_cast<std::int16_t>(MEM_H(kRacerFinish, guest(data)));
    }
    return jv::human_won(racers, count) ? 1 : 0;
}

// racer_boss_finish entry (a0 = player 1's racer): decide by the best placed
// human who is not driving the boss.
extern "C" void DKR_JV_NAME(boss_finish)(uint8_t* rdram, recomp_context* ctx) {
    if (!adventure(rdram) || current_scene(rdram) != jv::Scene::Boss)
        return;
    std::array<jv::BossRacer, jv::kRaceRacers> racers{};
    std::array<std::uint32_t, jv::kRaceRacers> data{};
    const unsigned count = racer_count(rdram);
    const int driver = MEM_W(DKR_EIGHT_JV_BOSS, block(0));
    for (unsigned i = 0; i < count && i < jv::kRaceRacers; ++i) {
        data[i] = racer_data(rdram, racer_object(rdram, i));
        if (!data[i])
            continue;
        racers[i].player = static_cast<std::int16_t>(MEM_H(kRacerPlayer, guest(data[i])));
        racers[i].boss = MEM_B(kRacerVehicle, guest(data[i])) >= kVehicleBosses || static_cast<int>(i) == driver;
        racers[i].finished = MEM_B(kRacerFinished, guest(data[i])) != 0;
        racers[i].place = static_cast<std::int16_t>(MEM_H(kRacerFinish, guest(data[i])));
    }
    const int best = jv::best_challenger(racers, count);
    if (best >= 0)
        ctx->r4 = guest(data[static_cast<unsigned>(best)]);
}

// set_course_finish_flags entry: a human driving the boss in first place is not a
// human finishing first for Adventure's awards. Returns 1 with v0 = FALSE.
extern "C" int DKR_JV_NAME(course_finish)(uint8_t* rdram, recomp_context* ctx) {
    if (!adventure(rdram))
        return 0;
    if (DKR_JV_NAME(wait_for_driver)(rdram)) {
        ctx->r2 = 0;
        return 1;
    }
    // The Adventure award shortcut in race_check_finish can retire the whole
    // field as soon as the first human wins. Defer the award itself until all
    // eight have crossed. Never fabricate a finish, lap, place or save flag.
    if (current_scene(rdram) == jv::Scene::Race && header_race_type(rdram) == jv::kRaceDefault &&
        humans(rdram) == jv::kRaceRacers && racer_count(rdram) == jv::kRaceRacers) {
        for (unsigned i = 0; i < jv::kRaceRacers; ++i) {
            const auto data = racer_data(rdram, racer_object(rdram, i));
            if (!data || MEM_B(kRacerFinished, guest(data)) == 0) {
                ctx->r2 = 0;
                return 1;
            }
        }
    }
    if (current_scene(rdram) != jv::Scene::Boss)
        return 0;
    const auto list = word(rdram, sym().racers_by_position);
    const auto first = guest_pointer(list, 4) ? word(rdram, list) : 0U;
    const auto data = racer_data(rdram, first);
    if (!data || MEM_B(kRacerVehicle, guest(data)) < kVehicleBosses)
        return 0;
    ctx->r2 = 0;
    return 1;
}

// update_bubbler / update_smokey / update_wizpig entry (a3 = racer) and returns:
// a human driving the boss vehicle drops the boss's hazards at the arena's
// hazard triggers like the computer boss (retail gates them on PLAYER_COMPUTER),
// so it runs that update as one and gets its player index back after it.
extern "C" void DKR_JV_NAME(boss_update_begin)(uint8_t* rdram, uint32_t racer) {
    if (!adventure(rdram) || current_scene(rdram) != jv::Scene::Boss || MEM_W(DKR_EIGHT_JV_BOSS, block(0)) < 0 ||
        !guest_pointer(racer, 0x210))
        return;
    const auto player = static_cast<std::int16_t>(MEM_H(kRacerPlayer, guest(racer)));
    if (player < 0 || MEM_B(kRacerVehicle, guest(racer)) < kVehicleBosses)
        return;
    MEM_W(DKR_EIGHT_JV_BOSS_PLAYER, block(0)) = player;
    MEM_H(kRacerPlayer, guest(racer)) = -1;
}
extern "C" void DKR_JV_NAME(boss_update_end)(uint8_t* rdram, uint32_t racer) {
    if (!world(rdram) || MEM_W(DKR_EIGHT_JV_BOSS_PLAYER, block(0)) < 0 || !guest_pointer(racer, 0x210))
        return;
    MEM_H(kRacerPlayer, guest(racer)) = static_cast<std::int16_t>(MEM_W(DKR_EIGHT_JV_BOSS_PLAYER, block(0)));
    MEM_W(DKR_EIGHT_JV_BOSS_PLAYER, block(0)) = -1;
}

// Retail tracks one nearest object. A computer racer can hide a second
// human who is also inside the key radius. Keep the retail award, jingle
// and object retirement, changing only the eligible contact on that tick.
extern "C" void DKR_JV_NAME(worldkey)(uint8_t* rdram, std::uint32_t key) {
    if (!adventure(rdram) || !guest_pointer(key, 0x80) ||
        (current_scene(rdram) != jv::Scene::Race && current_scene(rdram) != jv::Scene::Hub))
        return;
    const auto interaction = word(rdram, key + kObjInteract);
    if (!guest_pointer(interaction, 0x18))
        return;
    const auto contact = word(rdram, interaction + kInteractObject);
    if (MEM_BU(kInteractDistance, guest(interaction)) < 50 && guest_pointer(contact, 0x80) &&
        MEM_HU(kObjBehaviour, guest(contact)) == kBehaviourRacer) {
        const auto data = racer_data(rdram, contact);
        if (data && MEM_H(kRacerPlayer, guest(data)) >= 0)
            return;
    }
    float best = 2500.F;
    std::uint32_t selected = 0;
    for (unsigned i = 0; i < racer_count(rdram); ++i) {
        const auto object = racer_object(rdram, i);
        const auto data = racer_data(rdram, object);
        if (!data || MEM_B(kRacerFinished, guest(data)))
            continue;
        float d2 = 0;
        for (auto axis : {kObjX, kObjY, kObjZ}) {
            const float d = guest_float(rdram, object + axis) - guest_float(rdram, key + axis);
            d2 += d * d;
        }
        if (d2 < best && jv::key_candidate(MEM_H(kRacerPlayer, guest(data)), humans(rdram), d2)) {
            best = d2;
            selected = object;
        }
    }
    if (selected) {
        MEM_W(kInteractObject, guest(interaction)) = static_cast<std::int32_t>(selected);
        MEM_B(kInteractDistance, guest(interaction)) = static_cast<std::int8_t>(std::sqrt(best));
    }
}

namespace {
bool can_visit(std::uint8_t* ram) {
    return adventure(ram) && current_scene(ram) == jv::Scene::Hub && Handoff::generation(ram, 0);
}
bool horn_edge(std::uint8_t* rdram, unsigned p) {
    if (p < jv::kRetailPlayers)
        return MEM_HU(2 * p, guest(sym().buttons_pressed)) & 0x2000;
    const auto pad = kPads + p * kPadBytes;
    return (MEM_HU(pad, block(0)) & ~MEM_HU(pad + 2, block(0)) & 0x2000) != 0;
}
Visit::Choice find_visitor(std::uint8_t* rdram, std::uint32_t npc) {
    const auto interaction = word(rdram, npc + kObjInteract);
    const auto push = guest_pointer(interaction, 0x18) && (MEM_HU(0x14, guest(interaction)) & 8)
                          ? word(rdram, interaction + kInteractObject)
                          : 0U;
    Visit::Choice choice;
    for (unsigned s = 0; s < humans(rdram); ++s) {
        const auto p = dkr_probe_jv_slot_port(rdram, s);
        if (p >= humans(rdram) || (dkr_eight_word(rdram, DKR_EIGHT_JV_DEPARTED) & (1U << p)))
            continue;
        const auto obj = racer_object(rdram, s), data = racer_data(rdram, obj);
        const bool horn = horn_edge(rdram, p);
        if (!data || (!horn && obj != push))
            continue;
        // Retail range is measured from the kart's nose. The guest still
        // performs its facing and contact tests before a conversation begins.
        const auto dx = (guest_float(rdram, obj + kObjX) - guest_float(rdram, data + 0x38) * 50.F) -
                        guest_float(rdram, npc + kObjX);
        const auto dz = (guest_float(rdram, obj + kObjZ) - guest_float(rdram, data + 0x40) * 50.F) -
                        guest_float(rdram, npc + kObjZ);
        bool pad = false;
        for (unsigned wheel = 0; wheel < 4; ++wheel)
            pad |= MEM_BU(0x1DC + wheel, guest(data)) == 12; // SURFACE_TAJ_PAD
        choice.consider(s, horn, pad && (MEM_BU(0x1E2, guest(data)) || MEM_BU(kRacerVehicle, guest(data)) == 1),
                        obj == push, dx * dx + dz * dz);
    }
    return choice;
}
} // namespace

// Changes to argument zero and the dialogue controller are scoped to this
// one NPC call. Doors, T.T., challenges and global menu ownership stay put.
extern "C" unsigned DKR_JV_NAME(taj_enter)(uint8_t* rdram, std::uint32_t npc, std::uint32_t* saved) {
    if (!can_visit(rdram) || !guest_pointer(npc, 0x80) || racer_count(rdram) != humans(rdram))
        return 0;
    const unsigned action = word(rdram, npc + kObjProperties);
    if (!Visit::occupied(action))
        Visit::clear(rdram);
    unsigned slot = Visit::slot(rdram);
    if (slot >= humans(rdram)) {
        if (action != 0 && action != 31)
            return 0;
        const auto choice = find_visitor(rdram, npc);
        slot = choice.slot < humans(rdram) ? choice.slot : 0U;
        if (choice.pad)
            MEM_B(0, guest(taj.status)) = 2; // TAJ_TELEPORT, consumed by should_taj_teleport
    }
    const auto p = dkr_probe_jv_slot_port(rdram, slot);
    const bool stale = Visit::occupied(action) && Visit::owner(rdram, humans(rdram), p) < 0;
    if (stale) {
        // Finish through Taj's own dialogue exit. If ownership moved while
        // he was approaching, never chase the successor across the island.
        if (action >= 1 && action <= 3)
            MEM_W(kObjProperties, guest(npc)) = 4;
        MEM_B(0, guest(taj.choice)) = 0;
    }
    saved[0] = npc;
    saved[1] = slot;
    saved[2] = MEM_BU(0, guest(taj.blocked));
    saved[3] = MEM_BU(0, guest(taj.camera));
    MEM_B(0, guest(taj.blocked)) = 0;
    MEM_B(0, guest(taj.camera)) = 0;
    dkr_eight_set_word(rdram, DKR_EIGHT_JV_TAJ_CONTEXT, stale ? 9U : slot + 1);
    // No queued summons while the current visitor is talking.
    if (Visit::occupied(action) && MEM_BU(0, guest(taj.status)) == 2)
        MEM_B(0, guest(taj.status)) = 1;
    return slot;
}
extern "C" void DKR_JV_NAME(taj_choice)(uint8_t* rdram, recomp_context* ctx) {
    const auto input = dkr_eight_word(rdram, DKR_EIGHT_JV_TAJ_CONTEXT);
    if (!input || !can_visit(rdram))
        return;
    // npc_dialogue_loop can defer to a scripted message in the same window.
    // Observe only a real Taj menu, without adding guest memory operations.
    if (input <= humans(rdram) && !rdram[(sym().textbox_shown - 0x80000000U) ^ 3U] &&
        !rdram[(sym().dialogue_close - 0x80000000U) ^ 3U])
        dkr_probe_local_taj_choice(rdram, sym().dialogue_boxes, dkr_probe_jv_slot_port(rdram, input - 1));
    // Honour the original lead-only rule for launching a group challenge.
    if (input > humans(rdram) || (input != 1 && (ctx->r2 & 0x40)))
        ctx->r2 = 3; // normal goodbye, including sound and camera cleanup
}
extern "C" void DKR_JV_NAME(taj_leave)(uint8_t* rdram, const std::uint32_t* saved) {
    if (!saved[0])
        return;
    const unsigned mode = word(rdram, saved[0] + kObjProperties);
    const auto flags = (unsigned(MEM_BU(0, guest(taj.blocked))) << 16) | (unsigned(MEM_BU(0, guest(taj.camera))) << 24);
    MEM_B(0, guest(taj.blocked)) = static_cast<std::int8_t>(saved[2]);
    MEM_B(0, guest(taj.camera)) = static_cast<std::int8_t>(saved[3]);
    dkr_eight_set_word(rdram, DKR_EIGHT_JV_TAJ_CONTEXT, 0);
    const auto slot = saved[1];
    Visit::observe(rdram, humans(rdram), slot, dkr_probe_jv_slot_port(rdram, slot), mode);
    if (Visit::occupied(mode))
        dkr_eight_set_word(rdram, DKR_EIGHT_JV_TAJ_CAMERA,
                           (dkr_eight_word(rdram, DKR_EIGHT_JV_TAJ_CAMERA) & 0xffffU) | flags);
}

// Lend the NPC's camera angle and immobilisation to one update only. The
// regular racer's flags (including unrelated cutscenes) survive intact.
extern "C" void DKR_JV_NAME(taj_racer_enter)(uint8_t* rdram, std::uint32_t obj, std::uint32_t* saved) {
    if (!can_visit(rdram) || !obj)
        return;
    const auto slot = Visit::slot(rdram);
    if (slot >= humans(rdram) || obj != racer_object(rdram, slot) ||
        Visit::owner(rdram, humans(rdram), dkr_probe_jv_slot_port(rdram, slot)) < 0)
        return;
    const auto flags = dkr_eight_word(rdram, DKR_EIGHT_JV_TAJ_CAMERA);
    saved[0] = 1;
    saved[1] = MEM_BU(0, guest(taj.blocked));
    saved[2] = MEM_BU(0, guest(taj.camera));
    saved[3] = MEM_HU(0, guest(taj.angle));
    MEM_B(0, guest(taj.blocked)) = saved[1] || (flags & 0xff0000);
    MEM_B(0, guest(taj.camera)) = saved[2] || (flags >> 24);
    MEM_H(0, guest(taj.angle)) = static_cast<std::int16_t>(flags);
}
extern "C" void DKR_JV_NAME(taj_racer_leave)(uint8_t* rdram, const std::uint32_t* saved) {
    if (!saved[0])
        return;
    const auto flags = dkr_eight_word(rdram, DKR_EIGHT_JV_TAJ_CAMERA);
    dkr_eight_set_word(rdram, DKR_EIGHT_JV_TAJ_CAMERA, (flags & 0xffff0000U) | MEM_HU(0, guest(taj.angle)));
    MEM_B(0, guest(taj.blocked)) = static_cast<std::int8_t>(saved[1]);
    MEM_B(0, guest(taj.camera)) = static_cast<std::int8_t>(saved[2]);
    MEM_H(0, guest(taj.angle)) = static_cast<std::int16_t>(saved[3]);
}

extern "C" int DKR_JV_NAME(hold_lead)(uint8_t* rdram, std::uint32_t object, std::uint32_t vehicle) {
    if (!adventure(rdram) || current_scene(rdram) != jv::Scene::Hub)
        return 0;
    const auto n = racer_count(rdram);
    const bool visitor = Visit::slot(rdram) < humans(rdram);
    const auto s = visitor ? Visit::slot(rdram) : 0U;
    const auto p = dkr_probe_jv_slot_port(rdram, s);
    const auto swap = Visit::pending(s, MEM_BU(0, guest(taj.vehicle)), vehicle, visitor);
    const bool busy = dkr_eight_word(rdram, DKR_EIGHT_JV_SWITCH) || MEM_BU(0, guest(taj.timer));
    if (dkr::online_presentation::test_fixture::jointventure_check.load())
        std::fprintf(stderr, "[check][jointventure][switch] requested=%u humans=%u racers=%u slot=%u port=%u busy=%d\n",
                     vehicle, humans(rdram), n, s + 1, p + 1, int(busy));
    if (!jv::can_switch(humans(rdram), n, vehicle, object && object == racer_object(rdram, s), busy) ||
        !Visit::may_replace(rdram, n, swap, p)) {
        if (!busy && visitor)
            MEM_B(0, guest(taj.choice)) = 0;
        return -1;
    }
    dkr_eight_set_word(rdram, DKR_EIGHT_JV_SWITCH, object);
    dkr_eight_set_word(rdram, DKR_EIGHT_JV_TAJ_SWAP, swap);
    return int(n);
}
extern "C" void DKR_JV_NAME(restore_count)(uint8_t* rdram, int count) {
    MEM_W(0, guest(sym().racer_count)) = count;
    // Keep the current overworld vehicle visible to the rest of the hub
    // for the entire four-tick wait, even when a follower is transforming.
    const auto swap = dkr_eight_word(rdram, DKR_EIGHT_JV_TAJ_SWAP);
    MEM_B(0, guest(taj.vehicle)) = static_cast<std::int8_t>(Visit::original(swap));
}
// The timer and retained pointer live in checkpointed memory. Scratch below
// belongs to one synchronous spawn only, including a failed allocation.
extern "C" int DKR_JV_NAME(begin_switch)(uint8_t* rdram, std::uint32_t* saved) {
    if (!world(rdram) || !dkr_eight_word(rdram, DKR_EIGHT_JV_SWITCH))
        return 1;
    const auto old = dkr_eight_word(rdram, DKR_EIGHT_JV_SWITCH);
    const auto swap = dkr_eight_word(rdram, DKR_EIGHT_JV_TAJ_SWAP);
    const auto s = Visit::swap_slot(swap);
    dkr_eight_set_word(rdram, DKR_EIGHT_JV_SWITCH, 0);
    dkr_eight_set_word(rdram, DKR_EIGHT_JV_TAJ_SWAP, 0);
    const auto n = racer_count(rdram);
    if (current_scene(rdram) != jv::Scene::Hub || !n || n != humans(rdram) || s >= n || old != racer_object(rdram, s)) {
        if (dkr::online_presentation::test_fixture::jointventure_check.load())
            std::fprintf(stderr, "[check][jointventure][switch] stale visitor or changed scene, count=%u\n", n);
        return 0;
    }
    // Even a cancelled spawn must unhide this exact object. No stale
    // pointers from a previous hub, slot or lease are used for a new spawn.
    saved[28] = old;
    saved[29] = s;
    saved[30] = s * kRacerBytes;
    saved[31] = swap;
    saved[32] = MEM_BU(0, guest(taj.camera));
    saved[33] = MEM_BU(0, guest(taj.blocked));
    saved[34] = MEM_HU(0, guest(taj.angle));
    if (!settings(rdram) || !Visit::may_replace(rdram, n, swap, dkr_probe_jv_slot_port(rdram, s)))
        return 0;
    unsigned row = 0;
    for (const auto address : {sym().racers, sym().racers_by_port, sym().racers_by_position}) {
        const auto table = word(rdram, address);
        if (!guest_pointer(table, 4 * n)) {
            if (dkr::online_presentation::test_fixture::jointventure_check.load())
                std::fprintf(stderr, "[check][jointventure][switch] unavailable table=%u\n", row);
            return 0;
        }
        saved[1 + row] = table;
        for (unsigned i = 0; i < n; ++i)
            saved[4 + row * 8 + i] = word(rdram, table + 4 * i);
        ++row;
    }
    saved[0] = n;
    MEM_B(0, guest(taj.vehicle)) = static_cast<std::int8_t>(Visit::requested(swap));
    return 1;
}
extern "C" int DKR_JV_NAME(accept_switch)(uint8_t* rdram, std::uint32_t* saved, std::uint32_t replacement) {
    bool reused = false;
    for (unsigned i = 0; i < saved[0]; ++i)
        reused |= replacement == saved[4 + i];
    if (guest_pointer(replacement, 0x80) && !reused && MEM_HU(kObjBehaviour, guest(replacement)) == kBehaviourRacer &&
        racer_data(rdram, replacement))
        return 1;
    if (dkr::online_presentation::test_fixture::jointventure_check.load()) {
        const bool valid = guest_pointer(replacement, 0x80);
        std::fprintf(
            stderr, "[check][jointventure][switch] rejected spawn empty=%d valid=%d reused=%d type=%d data=%d\n",
            int(!replacement), int(valid), int(reused), valid ? int(MEM_HU(kObjBehaviour, guest(replacement))) : -1,
            int(valid && racer_data(rdram, replacement)));
    }
    saved[0] = 0;
    return 0;
}
extern "C" void DKR_JV_NAME(finish_switch)(uint8_t* rdram, recomp_context* ctx, std::uint32_t* saved,
                                           GuestFunction retire) {
    const auto old = saved[28], s = saved[29], swap = saved[31];
    // Racer initialisation resets global camera flags even during dialogue.
    MEM_B(0, guest(taj.camera)) = static_cast<std::int8_t>(saved[32]);
    MEM_B(0, guest(taj.blocked)) = static_cast<std::int8_t>(saved[33]);
    MEM_H(0, guest(taj.angle)) = static_cast<std::int16_t>(saved[34]);
    const auto replacement = saved[0] ? racer_object(rdram, 0) : 0U;
    if (s || !replacement)
        MEM_B(0, guest(taj.vehicle)) = static_cast<std::int8_t>(Visit::original(swap));
    if (!replacement || old == replacement) {
        if (const auto data = racer_data(rdram, old))
            MEM_B(0x1F7, guest(data)) = -1; // restore fully opaque
        MEM_B(0, guest(taj.choice)) = 0;
        if (dkr::online_presentation::test_fixture::jointventure_check.load())
            std::fprintf(stderr, "[check][jointventure][switch] retained prior vehicle\n");
        return;
    }
    MEM_W(0, guest(sym().racer_count)) = static_cast<std::int32_t>(saved[0]);
    const auto new_data = racer_data(rdram, replacement);
    MEM_H(kRacerPlayer, guest(new_data)) = static_cast<std::int16_t>(s);
    MEM_B(2, guest(new_data)) = static_cast<std::int8_t>(s); // racerIndex
    for (unsigned row = 0; row < 3; ++row)
        for (unsigned i = 0; i < saved[0]; ++i) {
            const auto value = jv::replace_lead(saved[4 + row * 8 + i], old, replacement);
            MEM_W(i * 4, guest(saved[1 + row])) = static_cast<std::int32_t>(value);
        }
    if (dkr::online_presentation::test_fixture::jointventure_check.load()) {
        const auto data = racer_data(rdram, replacement);
        std::fprintf(stderr, "[check][jointventure][switch] installed=%d racers=%u\n",
                     data ? int(MEM_B(kRacerVehicle, guest(data))) : -1, racer_count(rdram));
    }
    dkr::runtime::GuestCallContext call(*ctx);
    call->r29 = ctx->r29 - 0x40;
    call->r4 = guest(old);
    retire(rdram, &call.context);
}

// obj_loop_exit / door / ttdoor / trigger / infopoint entry and
// returns: only the lead starts events in a hub. The exit hook also runs the
// self-test route (DKR_OWNED_CHECK_JV_ROUTE).
static void begin_lead_loop(std::uint8_t* rdram) {
    if (MEM_W(DKR_EIGHT_JV_DOOR_DUE, block(0)) == 1) {
        MEM_W(DKR_EIGHT_JV_DOOR_DUE, block(0)) = 0;
        run_door_check(rdram, static_cast<std::uint32_t>(MEM_W(DKR_EIGHT_JV_CHECK, block(0))));
    }
    hide_followers(rdram);
}
extern "C" void DKR_JV_NAME(lead_only_begin)(uint8_t* rdram) {
    if (world(rdram))
        begin_lead_loop(rdram);
}
extern "C" void DKR_JV_NAME(lead_only_end)(uint8_t* rdram) {
    show_followers(rdram);
}
extern "C" void DKR_JV_NAME(exit_begin)(uint8_t* rdram, uint32_t exit) {
    if (!world(rdram))
        return;
    begin_lead_loop(rdram);
    const auto& r = route();
    const auto step = static_cast<std::uint32_t>(MEM_W(DKR_EIGHT_JV_ROUTE, block(0)));
    if (r.steps.empty() || step >= r.steps.size() || current_scene(rdram) != jv::Scene::Hub ||
        MEM_BU(0, guest(sym().textbox_shown)) != 0 ||
        static_cast<std::uint32_t>(MEM_W(DKR_EIGHT_JV_CHECK, block(0))) < r.after || !guest_pointer(exit, 0x80))
        return;
    const auto entry = word(rdram, exit + kObjEntry);
    if (!guest_pointer(entry, 0x10))
        return;
    const int destination = MEM_BU(kExitDestination, guest(entry));
    bool wanted = false;
    for (const int d : r.steps[step])
        wanted = wanted || d == destination;
    const auto lead = racer_data(rdram, racer_object(rdram, 0));
    if (!wanted || !lead || word(rdram, lead + kRacerExit) != 0)
        return;
    MEM_W(kRacerExit, guest(lead)) = static_cast<std::int32_t>(exit);
    MEM_B(kRacerTransition, guest(lead)) = -120;
    MEM_W(DKR_EIGHT_JV_ROUTE, block(0)) = static_cast<std::int32_t>(step + 1);
    MEM_W(DKR_EIGHT_JV_CHECK, block(0)) = 0;
    std::fprintf(stderr, "[check][jointventure] route step %u: the lead takes the exit to level %d\n", step + 1,
                 destination);
}

// obj_loop_silvercoin entry (a0 = coin, a1 = updateRate). Retail keeps one
// collected bit per player in the coin's action and hides it per viewport with
// OBJ_FLAGS_INVIS_PLAYER1 << player, which only has room for two players (bit 3
// is SILVER_COIN_INACTIVE, the flags past player 2 mean other things). From three
// humans on the collected players live in the block (DKR_EIGHT_JV_COINS) and the
// own view hides a coin from whoever took it (dkr_probe_jv_presentation).
// Returns 1 to skip the retail body.
extern "C" int DKR_JV_NAME(silver_coin)(uint8_t* rdram, recomp_context* ctx, GuestFunction jingle,
                                        GuestFunction particles) {
    if (!adventure(rdram) || humans(rdram) < 3 || current_scene(rdram) != jv::Scene::Race)
        return 0;
    const auto coin = static_cast<std::uint32_t>(ctx->r4);
    const auto rate = static_cast<std::int32_t>(ctx->r5);
    if (!guest_pointer(coin, 0x80))
        return 0;
    const auto action = static_cast<std::int32_t>(MEM_W(kObjProperties, guest(coin)));
    if (action != kSilverCoinInactive) {
        // The coin's row: found, or the first free one.
        std::uint32_t row = DKR_EIGHT_JV_COIN_ROWS;
        for (std::uint32_t r = 0; r < DKR_EIGHT_JV_COIN_ROWS; ++r) {
            const auto object = static_cast<std::uint32_t>(MEM_W(DKR_EIGHT_JV_COINS + r * 8, block(0)));
            if (object == coin) {
                row = r;
                break;
            }
            if (!object && row == DKR_EIGHT_JV_COIN_ROWS)
                row = r;
        }
        const auto interact = word(rdram, coin + kObjInteract);
        if (row < DKR_EIGHT_JV_COIN_ROWS && guest_pointer(interact, 0x18) &&
            MEM_BU(kInteractDistance, guest(interact)) < 80) {
            const auto object = word(rdram, interact + kInteractObject);
            const auto data = guest_pointer(object, 0x80) && MEM_HU(kObjBehaviour, guest(object)) == kBehaviourRacer
                                  ? racer_data(rdram, object)
                                  : 0U;
            const int player = data ? static_cast<std::int16_t>(MEM_H(kRacerPlayer, guest(data))) : -1;
            const auto mask = static_cast<std::uint32_t>(MEM_W(DKR_EIGHT_JV_COINS + row * 8 + 4, block(0)));
            if (player >= 0 && player < static_cast<int>(jv::kMaxHumans) && MEM_B(kRacerFinished, guest(data)) == 0 &&
                !(mask & (1U << player))) {
                MEM_W(DKR_EIGHT_JV_COINS + row * 8, block(0)) = static_cast<std::int32_t>(coin);
                MEM_W(DKR_EIGHT_JV_COINS + row * 8 + 4, block(0)) = static_cast<std::int32_t>(mask | (1U << player));
                MEM_W(kObjProperties + 4, guest(coin)) = 16;
                const auto count = static_cast<std::int8_t>(MEM_B(kRacerCoins, guest(data)));
                dkr::runtime::GuestCallContext call(*ctx);
                call->r29 = ctx->r29 - 0x40; // Below the caller's frame, as a call from it would be.
                call->r4 = static_cast<gpr>(kSequenceSilverCoin1 + static_cast<std::uint32_t>(count));
                jingle(rdram, call.get());
                MEM_B(kRacerCoins, guest(data)) = static_cast<std::int8_t>(count + 1);
            }
        }
        MEM_H(kObjAnimFrame, guest(coin)) = static_cast<std::int16_t>(MEM_H(kObjAnimFrame, guest(coin)) + 8 * rate);
    }
    const auto timer = static_cast<std::int32_t>(MEM_W(kObjProperties + 4, guest(coin)));
    if (timer > 0) {
        MEM_W(kObjProperties + 4, guest(coin)) = timer - rate;
        MEM_W(kObjEmitters, guest(coin)) = 1; // OBJ_EMIT_1
        dkr::runtime::GuestCallContext call(*ctx);
        call->r29 = ctx->r29 - 0x40;
        call->r4 = static_cast<gpr>(static_cast<std::int32_t>(coin));
        call->r5 = static_cast<gpr>(rate);
        particles(rdram, call.get());
    }
    return 1;
}

// Own view of a slot (probe_eight.cpp face_local_racer): silver coins that slot
// took are hidden from it, the others shown. Presentation only: the local pass
// restores every byte afterwards.
extern "C" void dkr_probe_jv_presentation(uint8_t* rdram, unsigned slot) {
    if (!adventure(rdram) || humans(rdram) < 3 || slot >= jv::kMaxHumans)
        return;
    for (std::uint32_t r = 0; r < DKR_EIGHT_JV_COIN_ROWS; ++r) {
        const auto coin = static_cast<std::uint32_t>(MEM_W(DKR_EIGHT_JV_COINS + r * 8, block(0)));
        if (!guest_pointer(coin, 0x80))
            continue;
        const auto mask = static_cast<std::uint32_t>(MEM_W(DKR_EIGHT_JV_COINS + r * 8 + 4, block(0)));
        auto flags = static_cast<std::uint16_t>(MEM_HU(kObjFlags, guest(coin)));
        flags = (mask & (1U << slot)) ? static_cast<std::uint16_t>(flags | kInvisiblePlayer1)
                                      : static_cast<std::uint16_t>(flags & ~kInvisiblePlayer1);
        MEM_H(kObjFlags, guest(coin)) = static_cast<std::int16_t>(flags);
    }
}

// Owned policy hook "dkr_keep_local_multiplayer_scenery" (probe_native.c):
// track_setup_racers' NO_MULTIPLAYER pruning (r16 header flags). Hubs and boss
// arenas keep their one-player objects with every human in them, as with one:
// Taj, T.T., balloons, keys and the decorative scenery with its collision. The
// canonical render leaves that scenery out (dkr_probe_jv_canonical_hide), the
// own view draws it. Returns 1 when it decided.
extern "C" int dkr_probe_jv_policy_hook(const char* name, uint8_t* rdram, recomp_context* context) {
    if (std::strcmp(name, "dkr_keep_local_multiplayer_scenery") != 0 || !adventure(rdram))
        return 0;
    if (!jv::keep_multiplayer_object(current_scene(rdram)))
        return 0;
    context->r16 &= ~static_cast<gpr>(0x40U);
    return 1;
}

// render_scene entry and return of the canonical render (probe_eight.cpp
// render_begin / render_end; never the local pass). Retail's display list for
// three or four viewports has 11000 commands, and four viewports of eight
// racers with a hub's one-player scenery need more (Timber's Island: 11168).
// Nobody sees the canonical picture of a JOINTVENTURE level (every peer shows
// its own view, drawn from the render entry state into the other frame's
// heaps), so it leaves out the decorative objects retail itself prunes in
// multiplayer: OBJ_FLAGS_UNK_0080 makes render_scene skip an object. The same
// objects on every peer, and every flag is back before the tick goes on.
namespace {
constexpr std::uint32_t kObjHeader = 0x40, kHeaderFlags = 0x30;
constexpr std::uint16_t kObjSkipRender = 0x0080;
struct CanonicalHidden {
    std::array<std::uint32_t, 1024> objects{};
    unsigned count = 0;
} canonical_hidden; // Within one render_scene only; never across a checkpoint.
} // namespace
extern "C" void dkr_probe_jv_canonical_hide(uint8_t* rdram) {
    canonical_hidden.count = 0;
    if (!adventure(rdram))
        return;
    const auto scene = current_scene(rdram);
    if (!jv::keep_multiplayer_object(scene))
        return;
    // Four canonical hub views of eight racers can overflow the 11000
    // command heap after a race. The banked racers have no canonical
    // viewport. Omit their models only in this hidden pass, on every peer.
    // Local views start from the snapshot taken before any flags change.
    const auto hub_humans = scene == jv::Scene::Hub ? humans(rdram) : 0U;
    const auto list = word(rdram, sym().objects);
    const auto count = static_cast<std::int32_t>(word(rdram, sym().object_count));
    if (!guest_pointer(list, 4) || count <= 0 || count > 1024)
        return;
    for (std::int32_t j = 0; j < count; ++j) {
        const auto object = word(rdram, list + static_cast<std::uint32_t>(j) * 4);
        if (!guest_pointer(object, 0x80))
            continue;
        const auto flags = static_cast<std::uint16_t>(MEM_HU(kObjFlags, guest(object)));
        const auto header = word(rdram, object + kObjHeader);
        if ((flags & (kObjParticle | kObjSkipRender)) || !guest_pointer(header, 0x40))
            continue;
        const auto behaviour = static_cast<std::uint16_t>(MEM_HU(kObjBehaviour, guest(object)));
        bool hide = jv::hide_in_canonical_render(scene, behaviour, MEM_HU(kHeaderFlags, guest(header)));
        if (behaviour == kBehaviourRacer && hub_humans > jv::kRetailPlayers) {
            const auto data = racer_data(rdram, object);
            if (data) {
                const auto slot = static_cast<std::int16_t>(MEM_H(kRacerPlayer, guest(data)));
                hide = slot >= static_cast<int>(jv::kRetailPlayers) && slot < static_cast<int>(hub_humans);
            }
        }
        if (!hide)
            continue;
        MEM_H(kObjFlags, guest(object)) = static_cast<std::int16_t>(flags | kObjSkipRender);
        canonical_hidden.objects[canonical_hidden.count++] = object;
    }
}
extern "C" void dkr_probe_jv_canonical_show(uint8_t* rdram) {
    for (unsigned i = 0; i < canonical_hidden.count; ++i) {
        const auto object = canonical_hidden.objects[i];
        MEM_H(kObjFlags, guest(object)) =
            static_cast<std::int16_t>(static_cast<std::uint16_t>(MEM_HU(kObjFlags, guest(object))) & ~kObjSkipRender);
    }
    canonical_hidden.count = 0;
}

// The scene running now, for the driver's spectator rules and the local pass.
extern "C" unsigned dkr_probe_jv_scene(const uint8_t* ram) {
    return dkr_probe_jv_active(ram) ? dkr_eight_word(ram, DKR_EIGHT_JV_SCENE) : 0U;
}
extern "C" unsigned dkr_probe_jv_humans(const uint8_t* ram) {
    if (!dkr_probe_jv_active(ram))
        return 0;
    const auto n = dkr_eight_word(ram, DKR_EIGHT_HUMANS);
    return jv::valid_humans(n) ? n : 0U;
}

// render_scene, at retail's "numViewports < 2" test before the sky (guest-hooks
// "owned-full-detail-sky"): with the host "Full detail" rule every canonical
// split viewport draws the level's skydome, as one player does, instead of the
// multiplayer gradient. The same on every peer (a host rule). skydome_render
// moves the skydome object to the camera of the viewport it draws (hashed
// guest state, the same on every peer). Weather keeps its own test and stays off.
extern "C" int DKR_JV_NAME(full_detail_sky)(uint8_t* rdram) {
    if (!dkr_probe_full_detail_active() && !dkr::runtime::online_presentation::drawing_split_sky)
        return 0;
    const auto layout = static_cast<std::int32_t>(word(rdram, sym().scene_viewports));
    const auto header = word(rdram, sym().level_header);
    return layout >= 1 && layout <= 3 && guest_pointer(header, 0x4A) && MEM_B(0x49, guest(header)) != -1 ? 1 : 0;
}

// Post-race results of an Adventure race (postrace_load, postrace_viewport,
// menu_trophy_race_rankings_init entry and returns): retail lays out two-player
// Adventure as six rows with players 1 and 2 highlighted. A JOINTVENTURE race
// has eight racers, so those functions take the one-player layout (all eight
// rows: is_in_two_player_adventure answers FALSE inside them), and every human
// is highlighted or marked as a player.
extern "C" void DKR_JV_NAME(results_begin)(uint8_t* rdram) {
    if (adventure(rdram))
        MEM_W(DKR_EIGHT_JV_RESULTS, block(0)) = 1;
}
extern "C" void DKR_JV_NAME(results_end)(uint8_t* rdram, unsigned which) {
    if (!world(rdram) || MEM_W(DKR_EIGHT_JV_RESULTS, block(0)) != 1)
        return;
    MEM_W(DKR_EIGHT_JV_RESULTS, block(0)) = 0;
    const unsigned n = humans(rdram);
    const auto base = settings(rdram);
    if (!n || !base)
        return;
    const auto& s = sym();
    if (which == 1) { // postrace_viewport: copy player 1's highlight to every human row.
        constexpr std::uint32_t kElement = 0x20, kFilter = 0x0C;
        const auto place0 = static_cast<std::int8_t>(MEM_B(kSettingsRacers + kPlace, guest(base)));
        if (place0 < 0 || place0 > 7)
            return;
        const auto lead_row = s.race_order_elements + static_cast<std::uint32_t>(7 - place0) * kElement;
        for (unsigned slot = 1; slot < n; ++slot) {
            const auto place =
                static_cast<std::int8_t>(MEM_B(kSettingsRacers + slot * kRacerBytes + kPlace, guest(base)));
            if (place < 0 || place > 7)
                continue;
            const auto row = s.race_order_elements + static_cast<std::uint32_t>(7 - place) * kElement;
            for (std::uint32_t c = 0; c < 3; ++c)
                MEM_B(kFilter + c, guest(row)) = MEM_B(kFilter + c, guest(lead_row));
        }
    } else if (which == 2) { // rankings: every human is a player.
        const auto count = static_cast<std::int32_t>(word(rdram, s.rankings_count));
        for (std::int32_t i = 0; i < count && i < 8; ++i)
            MEM_B(i, guest(s.rankings_players)) =
                MEM_BU(i, guest(s.rankings_ids)) < n ? 1 : MEM_B(i, guest(s.rankings_players));
    }
}
// is_in_two_player_adventure entry: FALSE inside those results functions.
extern "C" int DKR_JV_NAME(results_adventure)(uint8_t* rdram, recomp_context* ctx) {
    if (!world(rdram) || MEM_W(DKR_EIGHT_JV_RESULTS, block(0)) != 1)
        return 0;
    ctx->r2 = 0;
    return 1;
}

// transition_render entry (a0 = Gfx**): a full-screen scissor first, so the
// fade covers the screen and not the canonical viewport drawn last
// (gDPSetScissor(G_SC_NON_INTERLACE, 0, 0, 1023, 1023); the RDP clamps it to
// the framebuffer). Only in JOINTVENTURE worlds while split viewports are up.
extern "C" void DKR_JV_NAME(fade)(uint8_t* rdram, recomp_context* ctx) {
    if (!world(rdram) || static_cast<std::int32_t>(word(rdram, sym().scene_viewports)) < 1)
        return;
    const auto holder = static_cast<std::uint32_t>(ctx->r4);
    if (!guest_pointer(holder, 4))
        return;
    const auto at = word(rdram, holder);
    if (!guest_pointer(at, 8) || (at & 7U))
        return;
    constexpr std::uint32_t kCoord = 1023U << 2;
    MEM_W(0, guest(at)) = static_cast<std::int32_t>(0xED000000U);
    MEM_W(4, guest(at)) = static_cast<std::int32_t>((kCoord << 12) | kCoord);
    MEM_W(0, guest(holder)) = static_cast<std::int32_t>(at + 8U);
}

// dialogue_challenge_loop entry and returns (the hub message box): its
// input_pressed(PLAYER_ONE) answers with every human's buttons (dkr_probe_jv_input).
extern "C" void DKR_JV_NAME(textbox_begin)(uint8_t* rdram) {
    if (adventure(rdram))
        MEM_W(DKR_EIGHT_JV_TEXTBOX, block(0)) = 1;
}
extern "C" void DKR_JV_NAME(textbox_end)(uint8_t* rdram) {
    if (world(rdram))
        MEM_W(DKR_EIGHT_JV_TEXTBOX, block(0)) = 0;
}
