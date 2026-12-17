#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif
#if DKR_PROBE_REVISION == 77
#define dkr_probe_dsp_begin dkr_experimental_v77_dsp_begin
#define dkr_probe_dsp_finish dkr_experimental_v77_dsp_finish
#else
#define dkr_probe_dsp_begin dkr_experimental_v80_dsp_begin
#define dkr_probe_dsp_finish dkr_experimental_v80_dsp_finish
#endif
// Only for the reviewed audio microcode. It has fresh registers per call,
// immutable tables, private DMEM and exclusively checked DMA for RDRAM.
int dkr_probe_dsp_begin(uint8_t* ram, uint8_t* scratch);
void dkr_probe_dsp_finish(uint8_t* scratch);
#ifdef __cplusplus
}
#endif
