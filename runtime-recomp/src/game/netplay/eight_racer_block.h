#ifndef DKR_EIGHT_RACER_BLOCK_H
#define DKR_EIGHT_RACER_BLOCK_H
/* Guest layout of the eight-racer state of the owned online engine. The block
   lies in the checkpointed 16 MiB image above retail RAM, so it rolls back with
   the world. Shared by the owned engine (tests/replay_probe/probe_eight.cpp,
   probe_select.cpp) and the custom-character menu (mods/), in C and C++.
   Only worlds with more than 4 racers construct it. */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define DKR_EIGHT_BLOCK 0x80F50000U
#define DKR_EIGHT_BYTES 0x8000U
#define DKR_EIGHT_MAGIC 0x38485531U /* "8HU1" */
#define DKR_EIGHT_HUMANS 0x004U
/* Character select. The retail menu keeps four players in fixed arrays; while
   it is open in a 5 to 8 racer world these eight-wide copies are the ones that
   count, and players 1 to 4 are mirrored back to the retail arrays. */
#define DKR_EIGHT_SELECT 0x060U         /* u32 1 while character select owns the block */
#define DKR_EIGHT_SELECT_CHARS 0x064U   /* s8[8] index into gCurrCharacterSelectData */
#define DKR_EIGHT_SELECT_STATUS 0x06CU  /* s8[8] 0 choosing, 1 just confirmed, 2 ready */
#define DKR_EIGHT_SELECT_ACTIVE 0x074U  /* s8[8] */
#define DKR_EIGHT_SELECT_BUTTONS 0x080U /* u32[8] newly pressed */
#define DKR_EIGHT_SELECT_STICK_X 0x0A0U /* s16[8] -1, 0, 1 */
#define DKR_EIGHT_SELECT_STICK_Y 0x0B0U /* s16[8] */
#define DKR_EIGHT_SELECT_REPEAT 0x0C0U  /* s8[4][4] players 5..8: x, y, x delay, y delay */
#define DKR_EIGHT_SELECT_SOUNDS 0x0D0U  /* u32[8] voice handles, as gMenuSoundMasks */
/* 0x100: banked cameras (probe_eight.h) */
#define DKR_EIGHT_SIGNS 0x330U /* 16 x { u32 model, u32 player } held signs, newest first */
#define DKR_EIGHT_SIGN_ROWS 16U
#define DKR_EIGHT_SELECT_IDENTITY 0x3B0U /* u16[8] chosen character: 0x100 + custom index, or the table index */
#define DKR_EIGHT_SIGN_TEXTURES 0x3C0U   /* u32[4] pixels of number signs 5..8, 0 until written */
#define DKR_EIGHT_SELECT_TEXT 0x3D0U     /* char[24] "5 OF 8 CONFIRMED" */
#define DKR_EIGHT_SIGN_SLOT 0x3F8U       /* u32 texture slot swapped by the mesh being drawn */
#define DKR_EIGHT_SIGN_DATA 0x400U       /* u16[4][32 * 32] those pixels, up to 0x2400 */
/* A TextureHeader and its load commands for each sign and each width and height
   a model's own sign texture can have (eight_humans/number_signs.hpp). */
#define DKR_EIGHT_SIGN_VIEWS 0x6000U /* [4][4][4] of 0x60 bytes, up to 0x7800 */
#define DKR_EIGHT_SIGN_VIEW_BYTES 0x60U
/* Results, from 0x2600 to 0x2FFF (tests/replay_probe/probe_rankings.cpp). */
#define DKR_EIGHT_RESULTS_RACED 0x2600U /* u32 players of the event that just finished, 0 once counted */
#define DKR_EIGHT_RESULTS_STICK 0x2604U /* s8[4][2] players 5..8: y, repeat delay */
/* Last complete eight-human race, port + 1. Zero keeps startup controls. */
#define DKR_EIGHT_TRACK_PICKER 0x260CU
#define DKR_EIGHT_RESULTS_PLACES 0x2610U /* u16[8][8] how often each player finished 1st to 8th */
/* Official eight-racer results. Freeze controller generations at the finish,
 * before a spectator can replace a racer during the results transition. */
#define DKR_EIGHT_TRACK_ORDER 0x2690U   /* u32 eight one-based ports, first in low nibble */
#define DKR_EIGHT_FINISH_LEASES 0x2698U /* u32[8][2] pending low/high words by port */
#define DKR_EIGHT_TRACK_LEASES 0x26D8U  /* u32[8][2] last valid race */
/* Minigames, where racers 5 to 8 watch (tests/replay_probe/probe_modes.cpp). */
#define DKR_EIGHT_GRID_KEPT 0x3000U   /* u32 1 while DKR_EIGHT_GRID waits for the next race */
#define DKR_EIGHT_GRID 0x3004U        /* s8[8] starting places from before the minigame */
#define DKR_EIGHT_CHECK_TICKS 0x300CU /* u32 self-test only: ticks of the running minigame */
/* Track setup. Players 1 to 4 stay in the retail arrays; 5 to 8 choose here. */
#define DKR_EIGHT_SETUP 0x7F00U         /* u32 1 while the choices below are for the next race */
#define DKR_EIGHT_SETUP_VEHICLE 0x7F04U /* s8[4] players 5..8 */
#define DKR_EIGHT_SETUP_CONFIRM 0x7F08U /* s8[4] players 5..8 */
#define DKR_EIGHT_SETUP_TEXT 0x7F10U    /* char[32] */
/* JOINTVENTURE for 2 to 8 online racers, 0x4000 to 0x4FFF
   (tests/replay_probe/probe_jointventure.cpp, netplay/jointventure_policy.hpp).
   A world whose launch has magic code 24 constructs the block for any number of
   racers and sets DKR_EIGHT_JV; every other world leaves this range zero. */
#define DKR_EIGHT_JV 0x4000U             /* u32 1 in a JOINTVENTURE world */
#define DKR_EIGHT_JV_PORTS 0x4004U       /* s8[8] the port of each Settings.racers slot; slot 0 leads */
#define DKR_EIGHT_JV_SCENE 0x400CU       /* u32 jointventure::Scene of the level set up last, 0 for none */
#define DKR_EIGHT_JV_SETUP 0x4010U       /* u32 1 while track_setup_racers runs for that level */
#define DKR_EIGHT_JV_SPAWNS 0x4014U      /* u32 racers spawned so far by that track_setup_racers */
#define DKR_EIGHT_JV_ENTRANCE 0x4018U    /* u32 its entrance */
#define DKR_EIGHT_JV_PENDING 0x401CU     /* u32 1 once a finished event's places must reorder the slots */
#define DKR_EIGHT_JV_MENU 0x4020U        /* u32 the real gNumberOfActivePlayers while menus pretend 2, else 0 */
#define DKR_EIGHT_JV_FINISH 0x4024U      /* u32 gRaceFinishTriggered at race_check_finish entry */
#define DKR_EIGHT_JV_MASKED 0x4028U      /* u32 bits of racers (gRacers index) a lead-only object hides */
#define DKR_EIGHT_JV_MASK 0x402CU        /* s16[8] their player indexes while it runs */
#define DKR_EIGHT_JV_FIRST 0x4040U       /* s32 x, y, z, angle: the setup's authored point of racer 0 */
#define DKR_EIGHT_JV_BOSS_AT 0x4050U     /* s32 x, y, z, angle: its point of racer 1 (the boss's), */
#define DKR_EIGHT_JV_BOSS_SET 0x4060U    /* u32 1 when that point exists */
#define DKR_EIGHT_JV_CHECK 0x4064U       /* u32 self-test only: ticks spent in the current hub */
#define DKR_EIGHT_JV_ROUTE 0x4068U       /* u32 self-test only: route steps taken */
#define DKR_EIGHT_JV_BOSS 0x406CU        /* s32 slot of a human driving the boss vehicle, else -1 */
#define DKR_EIGHT_JV_BOSS_PLAYER 0x4070U /* s32 its player index while its boss update runs, else -1 */
#define DKR_EIGHT_JV_SYNTH 0x4074U       /* u32 bits of spawns given a grid point (no authored one) */
#define DKR_EIGHT_JV_ENTRY 0x4078U       /* u32 the racer entry track_setup_racers is about to spawn, else 0 */
#define DKR_EIGHT_JV_FIRST_SET 0x407CU   /* u32 1 when the setup has an authored point for racer 0 */
#define DKR_EIGHT_JV_COINS 0x4080U       /* 16 x { u32 object, u32 collected mask }: silver coins of 3+ humans */
#define DKR_EIGHT_JV_COIN_ROWS 16U
#define DKR_EIGHT_JV_RESULTS 0x4100U  /* u32 1 while a post-race results function runs (retail 1P layout) */
#define DKR_EIGHT_JV_TEXTBOX 0x4104U  /* u32 1 while dialogue_challenge_loop runs (any human may close it) */
#define DKR_EIGHT_JV_DOOR 0x4108U     /* u32 self-test only: stage of the follower-door check */
#define DKR_EIGHT_JV_DOOR_OBJ 0x410CU /* u32 self-test only: the locked door it uses */
#define DKR_EIGHT_JV_DOOR_AT 0x4110U  /* u32 self-test only: hub tick its stage began */
#define DKR_EIGHT_JV_DOOR_DUE 0x4114U /* u32 self-test only: 1 when this tick's door check is still to run */
#define DKR_EIGHT_JV_SWITCH 0x4118U   /* u32 retained hub racer during a vehicle change */
#define DKR_EIGHT_JV_STARTS 0x411CU   /* mask of authored points for the chosen entrance */
#define DKR_EIGHT_JV_DEPARTED 0x4120U /* agreed inactive physical ports, independent of Settings order */
/* 0x4124 is the model-cache reference. These arrays are indexed by physical
   port, not the standings or the local viewport. Only the leases span scenes. */
#define DKR_EIGHT_JV_LEASES 0x4128U      /* eight u64 generations, low word first */
#define DKR_EIGHT_JV_DRIVERS 0x4168U     /* eight {racer object, racer data, original player + 1} */
#define DKR_EIGHT_JV_TAJ 0x41C8U         /* one visitor, slot + 1, port + 1 and active dialogue */
#define DKR_EIGHT_JV_TAJ_LEASE 0x41CCU   /* two u32 words, physical port generation */
#define DKR_EIGHT_JV_TAJ_CONTEXT 0x41D4U /* menu input owner + 1, only during the warden loop */
#define DKR_EIGHT_JV_TAJ_CAMERA 0x41D8U  /* private dialogue camera angle and pending flags */
#define DKR_EIGHT_JV_TAJ_SWAP 0x41DCU    /* slot + 1, original and requested vehicles, visitor flag */
/* 0x5000 to 0x5FFF: rumble, fog and the custom-vehicle picker of players 5 to 8
   (probe_extras.cpp; the picker also vehicle_world.cpp). */
#define DKR_EIGHT_RUMBLE 0x5000U       /* 4 x 16 bytes: s16 type, strength, timer, lingering, spin, u16 flags */
#define DKR_EIGHT_RUMBLE_READY 0x5040U /* u32 1 once the rows above are initialised */
#define DKR_EIGHT_FOG 0x5100U          /* 4 x 17 words: now, step, target (r, g, b, near, far), timer, zone */
#define DKR_EIGHT_FOG_BYTES 0x44U
#define DKR_EIGHT_PICKER 0x5300U         /* u32 1 while the custom-vehicle picker is open */
#define DKR_EIGHT_PICKER_BUTTONS 0x5304U /* u32[4] players 5..8, newly pressed */
#define DKR_EIGHT_PICKER_STICK_X 0x5314U /* s32[4] -1, 0, 1 */
#define DKR_EIGHT_PICKER_REPEAT 0x5324U  /* s8[4][2] stick value, repeat delay */
#define DKR_EIGHT_PICKER_PLAYERS 0x532CU /* u32 racers the picker would ask, 0 for the retail four */

static inline uint32_t dkr_eight_word(const uint8_t* ram, uint32_t offset) {
    uint32_t value; /* Guest words are stored in host order. */
    memcpy(&value, ram + (DKR_EIGHT_BLOCK - 0x80000000U) + offset, 4);
    return value;
}
static inline void dkr_eight_set_word(uint8_t* ram, uint32_t offset, uint32_t value) {
    memcpy(ram + (DKR_EIGHT_BLOCK - 0x80000000U) + offset, &value, 4);
}
/* Racers choosing vehicles on the track setup screen, or 0. */
static inline unsigned dkr_eight_setup_players(const uint8_t* ram) {
    const uint32_t humans = dkr_eight_word(ram, DKR_EIGHT_HUMANS);
    return dkr_eight_word(ram, 0) == DKR_EIGHT_MAGIC && dkr_eight_word(ram, DKR_EIGHT_SETUP) == 1 && humans > 4 &&
                   humans <= 8
               ? humans
               : 0U;
}
/* Racers choosing on the open character select screen, or 0. */
static inline unsigned dkr_eight_select_players(const uint8_t* ram) {
    const uint32_t humans = dkr_eight_word(ram, DKR_EIGHT_HUMANS);
    return dkr_eight_word(ram, 0) == DKR_EIGHT_MAGIC && dkr_eight_word(ram, DKR_EIGHT_SELECT) == 1 && humans > 4 &&
                   humans <= 8
               ? humans
               : 0U;
}
/* A character model holds one number sign, and its four sign textures are 1 to
   4. Remember which player a model shows; players 5 to 8 borrow texture
   player - 4, whose pointer is replaced only while that model is drawn. Browsing
   the modded characters keeps loading models at new addresses, so the model that
   went longest without a sign gives way: at most eight show one at a time.
   Returns the texture index to store in the sign's batch. */
static inline uint32_t dkr_eight_sign_record(uint8_t* ram, uint32_t model, uint32_t player) {
    uint32_t row = 0;
    if (!dkr_eight_select_players(ram))
        return player;
    while (row < DKR_EIGHT_SIGN_ROWS - 1 && dkr_eight_word(ram, DKR_EIGHT_SIGNS + row * 8) != model)
        ++row;
    for (; row > 0; --row) {
        dkr_eight_set_word(ram, DKR_EIGHT_SIGNS + row * 8, dkr_eight_word(ram, DKR_EIGHT_SIGNS + row * 8 - 8));
        dkr_eight_set_word(ram, DKR_EIGHT_SIGNS + row * 8 + 4, dkr_eight_word(ram, DKR_EIGHT_SIGNS + row * 8 - 4));
    }
    dkr_eight_set_word(ram, DKR_EIGHT_SIGNS, model);
    dkr_eight_set_word(ram, DKR_EIGHT_SIGNS + 4, player);
    return player & 3U;
}
#endif
