#ifndef DKR_OFFLINE_TOP_FOUR_H
#define DKR_OFFLINE_TOP_FOUR_H
#include "recomp.h"

/* First-party CPU/host call only. Addresses come from the hook registry's
 * named SDK symbols. No guest data selects the draw function. */
typedef struct dkr_top_four_symbols {
    uint32_t players, count, order, participants, trial, started, reveal, hud;
    uint32_t ids, id_count, colour, dl, mtx, vtx, silver_coins;
    uint32_t player_hud, assets, stale, task, matrices, revision;
} dkr_top_four_symbols;
typedef void (*dkr_race_hud_draw)(uint8_t*, recomp_context*);
#ifdef __cplusplus
extern "C" {
#endif
void dkr_offline_top_four(uint8_t*, recomp_context*, uint32_t, const dkr_top_four_symbols*, dkr_race_hud_draw);
#ifdef __cplusplus
}
#endif
#endif
