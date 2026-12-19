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
#define DKR_EIGHT_SIGNS 0x330U /* 16 x { u32 model, u32 player } held signs */
#define DKR_EIGHT_SIGN_ROWS 16U
#define DKR_EIGHT_SELECT_IDENTITY 0x3B0U /* u16[8] chosen character: 0x100 + custom index, or the table index */
#define DKR_EIGHT_SIGN_TEXTURES 0x3C0U   /* u32[4] TextureHeader of number signs 5..8, 0 until built */
#define DKR_EIGHT_SELECT_TEXT 0x3D0U     /* char[24] "5 OF 8 CONFIRMED" */
#define DKR_EIGHT_SIGN_SLOT 0x3F8U       /* u32 texture slot swapped by the mesh being drawn */
#define DKR_EIGHT_SIGN_DATA 0x400U       /* their headers, pixels and load commands */
/* Track setup. Players 1 to 4 stay in the retail arrays; 5 to 8 choose here. */
#define DKR_EIGHT_SETUP 0x7F00U         /* u32 1 while the choices below are for the next race */
#define DKR_EIGHT_SETUP_VEHICLE 0x7F04U /* s8[4] players 5..8 */
#define DKR_EIGHT_SETUP_CONFIRM 0x7F08U /* s8[4] players 5..8 */
#define DKR_EIGHT_SETUP_TEXT 0x7F10U    /* char[32] */

static inline uint32_t dkr_eight_word(const uint8_t* ram, uint32_t offset) {
    uint32_t value; /* Guest words are stored in host order. */
    memcpy(&value, ram + (DKR_EIGHT_BLOCK - 0x80000000U) + offset, 4);
    return value;
}
static inline void dkr_eight_set_word(uint8_t* ram, uint32_t offset, uint32_t value) {
    memcpy(ram + (DKR_EIGHT_BLOCK - 0x80000000U) + offset, &value, 4);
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
   player - 4, whose pointer is replaced only while that model is drawn. Returns
   the texture index to store in the sign's batch. */
static inline uint32_t dkr_eight_sign_record(uint8_t* ram, uint32_t model, uint32_t player) {
    uint32_t row, spare = DKR_EIGHT_SIGN_ROWS;
    if (!dkr_eight_select_players(ram))
        return player;
    for (row = 0; row < DKR_EIGHT_SIGN_ROWS; ++row) {
        const uint32_t key = dkr_eight_word(ram, DKR_EIGHT_SIGNS + row * 8);
        if (key == model)
            break;
        if (!key && spare == DKR_EIGHT_SIGN_ROWS)
            spare = row;
    }
    if (row == DKR_EIGHT_SIGN_ROWS)
        row = spare;
    if (row == DKR_EIGHT_SIGN_ROWS)
        return player & 3U; /* More signs than models: show the plain number. */
    dkr_eight_set_word(ram, DKR_EIGHT_SIGNS + row * 8, model);
    dkr_eight_set_word(ram, DKR_EIGHT_SIGNS + row * 8 + 4, player);
    return player & 3U;
}
#endif
