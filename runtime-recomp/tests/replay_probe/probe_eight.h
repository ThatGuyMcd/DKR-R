#ifndef DKR_PROBE_EIGHT_H
#define DKR_PROBE_EIGHT_H
/* Eight-racer guest state of the owned engine (phase D of
   docs/notes/2026-12-18-online-8p-phases-d-e-plan.md). Offline, the phase B
   prototype keeps this state natively (src/game/eight_humans/runtime.cpp);
   online it must roll back with the world, so it lives in a reserved block of
   the owned guest RAM, inside the checkpointed 16 MiB image.

   Block layout (DKR_PROBE_EIGHT_BLOCK, big-endian guest words via MEM_*):
     +0x000 u32 magic      DKR_PROBE_EIGHT_MAGIC once constructed
     +0x004 u32 humans     racers in the launch (2..8), constant for the world
     +0x008 u32 active     1 while an admitted race runs, else 0
     +0x00C u32 menu       the menu's player count at the admitted setup
     +0x010 s32 swapped    player whose camera sits in slot 0, or -1
     +0x014 u32 races      admitted races so far (a new race resets local HUDs)
     +0x020 pads[8]        8 bytes each: u16 held, u16 previous, s8 x, s8 y
     +0x060 ...            character select (eight_racer_block.h)
     +0x100 cameras[4]     0x8C each: follow (0x44), cutscene (0x44), u32 zoom
     +0x330 ...            number signs of character select (eight_racer_block.h)
     +0x2600 ...           results (eight_racer_block.h, probe_rankings.cpp)
     +0x3000 ...           minigames (eight_racer_block.h, probe_modes.cpp)
     +0x5000 ...           rumble, fog, vehicle picker (eight_racer_block.h, probe_extras.cpp)
   Only worlds with more than 4 racers construct the block. In 2-4 racer worlds
   it stays zero and is never written, so their guest RAM and hashes are the
   same as in builds without eight-racer support, and every hook returns at
   once. */
#include <stddef.h>
#include <stdint.h>
#include "../../src/game/netplay/eight_racer_block.h"

#define DKR_PROBE_EIGHT_BLOCK DKR_EIGHT_BLOCK
#define DKR_PROBE_EIGHT_BYTES DKR_EIGHT_BYTES
#define DKR_PROBE_EIGHT_MAGIC DKR_EIGHT_MAGIC

/* Per-revision names: both linked owned engines keep their own copies. */
#if DKR_PROBE_REVISION == 77
#define dkr_probe_eight_construct dkr_experimental_v77_eight_construct
#define dkr_probe_eight_valid dkr_experimental_v77_eight_valid
#define dkr_probe_eight_pads dkr_experimental_v77_eight_pads
#define dkr_probe_eight_select_enter dkr_experimental_v77_eight_select_enter
#define dkr_probe_eight_select_frame dkr_experimental_v77_eight_select_frame
#define dkr_probe_eight_sign_texture dkr_experimental_v77_eight_sign_texture
#define dkr_probe_modes_level dkr_experimental_v77_modes_level
#define dkr_probe_modes_check_end dkr_experimental_v77_modes_check_end
#define dkr_probe_draw_sidecar_bytes dkr_experimental_v77_draw_sidecar_bytes
#define dkr_probe_draw_sidecar_save dkr_experimental_v77_draw_sidecar_save
#define dkr_probe_draw_sidecar_load dkr_experimental_v77_draw_sidecar_load
#define dkr_probe_sim_sidecar_bytes dkr_experimental_v77_sim_sidecar_bytes
#define dkr_probe_sim_sidecar_save dkr_experimental_v77_sim_sidecar_save
#define dkr_probe_sim_sidecar_load dkr_experimental_v77_sim_sidecar_load
#define dkr_probe_draw_raw dkr_experimental_v77_draw_raw
#define dkr_probe_draw_now dkr_experimental_v77_draw_now
#define dkr_probe_draw_append dkr_experimental_v77_draw_append
#define dkr_probe_parity_sidecar_bytes dkr_experimental_v77_parity_sidecar_bytes
#define dkr_probe_parity_sidecar_save dkr_experimental_v77_parity_sidecar_save
#define dkr_probe_parity_sidecar_load dkr_experimental_v77_parity_sidecar_load
#define dkr_probe_local_pass_reset dkr_experimental_v77_local_pass_reset
#define dkr_probe_local_pass_bind dkr_experimental_v77_local_pass_bind
#define dkr_probe_local_pass_ready dkr_experimental_v77_local_pass_ready
#define dkr_probe_local_pass_viewer dkr_experimental_v77_local_pass_viewer
#define dkr_probe_local_pass_compose_events dkr_experimental_v77_local_pass_compose_events
#define dkr_probe_local_pass_image dkr_experimental_v77_local_pass_image
#define dkr_probe_local_pass_source dkr_experimental_v77_local_pass_source
#define dkr_probe_hud_general_range dkr_experimental_v77_hud_general_range
#define dkr_probe_eight_show_fog dkr_experimental_v77_eight_show_fog
#else
#define dkr_probe_eight_construct dkr_experimental_v80_eight_construct
#define dkr_probe_eight_valid dkr_experimental_v80_eight_valid
#define dkr_probe_eight_pads dkr_experimental_v80_eight_pads
#define dkr_probe_eight_select_enter dkr_experimental_v80_eight_select_enter
#define dkr_probe_eight_select_frame dkr_experimental_v80_eight_select_frame
#define dkr_probe_eight_sign_texture dkr_experimental_v80_eight_sign_texture
#define dkr_probe_modes_level dkr_experimental_v80_modes_level
#define dkr_probe_modes_check_end dkr_experimental_v80_modes_check_end
#define dkr_probe_draw_sidecar_bytes dkr_experimental_v80_draw_sidecar_bytes
#define dkr_probe_draw_sidecar_save dkr_experimental_v80_draw_sidecar_save
#define dkr_probe_draw_sidecar_load dkr_experimental_v80_draw_sidecar_load
#define dkr_probe_sim_sidecar_bytes dkr_experimental_v80_sim_sidecar_bytes
#define dkr_probe_sim_sidecar_save dkr_experimental_v80_sim_sidecar_save
#define dkr_probe_sim_sidecar_load dkr_experimental_v80_sim_sidecar_load
#define dkr_probe_draw_raw dkr_experimental_v80_draw_raw
#define dkr_probe_draw_now dkr_experimental_v80_draw_now
#define dkr_probe_draw_append dkr_experimental_v80_draw_append
#define dkr_probe_parity_sidecar_bytes dkr_experimental_v80_parity_sidecar_bytes
#define dkr_probe_parity_sidecar_save dkr_experimental_v80_parity_sidecar_save
#define dkr_probe_parity_sidecar_load dkr_experimental_v80_parity_sidecar_load
#define dkr_probe_local_pass_reset dkr_experimental_v80_local_pass_reset
#define dkr_probe_local_pass_bind dkr_experimental_v80_local_pass_bind
#define dkr_probe_local_pass_ready dkr_experimental_v80_local_pass_ready
#define dkr_probe_local_pass_viewer dkr_experimental_v80_local_pass_viewer
#define dkr_probe_local_pass_compose_events dkr_experimental_v80_local_pass_compose_events
#define dkr_probe_local_pass_image dkr_experimental_v80_local_pass_image
#define dkr_probe_local_pass_source dkr_experimental_v80_local_pass_source
#define dkr_probe_hud_general_range dkr_experimental_v80_hud_general_range
#define dkr_probe_eight_show_fog dkr_experimental_v80_eight_show_fog
#endif

#ifdef __cplusplus
extern "C" {
#endif
struct recomp_context;
/* World construction: the block must still be zero (nothing else owns it). */
int dkr_probe_eight_construct(uint8_t* ram, unsigned humans);
/* Admission/restore check of a checkpoint's block. */
int dkr_probe_eight_valid(const uint8_t* ram, unsigned humans);
/* One logical frame of owner-final input for players 5..8 (index 4..7 of
   pads), before the tick. Edges come from the previous frame in the block, so
   they roll back with it. Only constructed worlds may call this. */
struct dkr_probe_eight_pad {
    uint16_t buttons;
    int8_t stick_x, stick_y;
};
void dkr_probe_eight_pads(uint8_t* ram, const struct dkr_probe_eight_pad pads[8]);

/* Character select for 5 to 8 racers (probe_select.cpp). Enter: after the
   retail roster was seeded. Frame: right after the retail menu input. */
void dkr_probe_eight_select_enter(uint8_t* ram);
void dkr_probe_eight_select_frame(uint8_t* ram);
/* Guest TextureHeader of number sign 5..8 (player 4..7) that fits the size of
   the model's own sign, whatever its format; 0 if it has none (probe_signs.cpp). */
uint32_t dkr_probe_eight_sign_texture(uint8_t* ram, uint32_t model, uint32_t player);
/* Own-view pass only: the fog of player 5 to 8 (index 4 to 7) becomes the first
   viewport's (probe_extras.cpp). */
void dkr_probe_eight_show_fog(uint8_t* ram, unsigned player);
/* A level is set up to be played, with its race type (probe_modes.cpp). */
void dkr_probe_modes_level(uint8_t* ram, int race_type);
/* Self-test only (DKR_OWNED_CHECK_MINIGAME_END): before a minigame tick. */
void dkr_probe_modes_check_end(uint8_t* ram);

/* Native sidecars for the local presentation pass (probe_native.c,
   probe_presentation.c). Draw: observation buffers and scopes. Sim: the
   checkpointed native state and the object-effect count. */
size_t dkr_probe_draw_sidecar_bytes(void);
void dkr_probe_draw_sidecar_save(uint8_t* out);
void dkr_probe_draw_sidecar_load(const uint8_t* in);
size_t dkr_probe_sim_sidecar_bytes(void);
void dkr_probe_sim_sidecar_save(uint8_t* out);
void dkr_probe_sim_sidecar_load(const uint8_t* in);
size_t dkr_probe_parity_sidecar_bytes(void);
void dkr_probe_parity_sidecar_save(uint8_t* out);
void dkr_probe_parity_sidecar_load(const uint8_t* in);
struct dkr_owned_draw_event;
unsigned dkr_probe_draw_raw(struct dkr_owned_draw_event* out, unsigned from, unsigned capacity);
unsigned dkr_probe_draw_now(void);
void dkr_probe_draw_append(const struct dkr_owned_draw_event* events, unsigned count);

/* Local presentation pass (probe_eight.cpp), driven by probe_driver.cpp:
   reset at the start of every tick; ready when this tick drew a full-screen
   view of the local racer; compose_events rewrites the native observations of
   the tick (call before the driver's draw capture); image returns the
   presented RAM image built against the tick's final RAM, or NULL. */
/* The world's RAM source (TrackedRam on Windows) for incremental snapshots;
   NULL or another allocation falls back to full copies. */
void dkr_probe_local_pass_bind(void* source);
void dkr_probe_local_pass_reset(void);
int dkr_probe_local_pass_ready(void);
/* Port whose own view is being rendered right now, -1 outside that render. */
int dkr_probe_local_pass_viewer(void);
int dkr_probe_local_pass_compose_events(void);
const uint8_t* dkr_probe_local_pass_image(const uint8_t* ram, size_t bytes);
/* That image as a dkr::online_stability::RamSource* whose copies follow it page
   by page, or null when it must be copied whole. */
void* dkr_probe_local_pass_source(void);
/* hud_render_general's display-list range this tick (begin, end), 0 when absent. */
void dkr_probe_hud_general_range(uint32_t out[2]);
#ifdef __cplusplus
}
#endif
#endif
