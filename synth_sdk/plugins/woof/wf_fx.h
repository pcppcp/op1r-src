/* WOOF: what the audio thread (woof.c) and the screen (wf_screen.c) share. The audio thread writes the clock, the
 * scope and the meter; the screen writes the Shift latch. A torn read shows for one frame.
 * Copyright (C) 2026 the WOOF authors. GPL-3.0-or-later with the OP-1 firmware permission. */
#ifndef WF_FX_H
#define WF_FX_H
#include "op1_plugin.h"
#include "wf_dsp.h"

#define WF_SCOPE 512                     /* the scope's ring: every 2nd sample, 23 ms */
#define WF_AWAY 300                      /* blocks (~0.4 s) without a frame of our page: it was left, the latch lets go */
#define WF_TAP 172                       /* blocks (250 ms): Shift pressed and let go within this is a tap */
#define WF_COMP_N 101                    /* COMP 0..100 % (word 7 bits 0..6) */
#define WF_LEVEL_N WF_OUT_STEPS          /* LEVEL -24..+12 dB (word 7 bits 8..14), 24 = 0 dB */

typedef struct {
    volatile uint32_t blocks[3];         /* blocks run per position: the screen's clock (stalled: the FX is off) */
    /* the Shift latch: the screen sets it and keeps the page-1 words it froze; render plays those meanwhile */
    volatile uint8_t latch, latch_pos;
    volatile int16_t lw[4];
    volatile uint32_t drawn;             /* blocks[latch_pos] at the screen's last frame */
    /* the scope: the shown position's input and output (the master's left side), every 2nd sample */
    volatile int16_t sc_in[WF_SCOPE], sc_out[WF_SCOPE];
    volatile uint16_t sc_wi;
    /* the dog's mouth (0.7): the shown position's input level, undistorted (Tim), a peak that jumps up and falls in
     * 50 ms; and the screen's: the mouth position it shows (0 .. DOG_LEVELS - 1) */
    volatile int32_t in_env;
    volatile uint8_t dog, dog_id;        /* dog_id (0.10): 0 growl, 1 bark, 2 rage, by DRIVE */
    /* the time (0.12 the master, 0.14 every position): blocks in a row a render came near kennel's limit; on the master
     * the models that did run the drive once for both sides from then on (until a restart), and a model near it even so
     * (or, on a synth or drum track, at all) passes the sound through */
    volatile uint8_t near[3], one_drive[WF_MODELS];
    volatile uint8_t too_slow[3][WF_MODELS];   /* (0.14, every position) near it still: passed through as it came */
} wf_fx;
#define WF_NEAR 160000u                  /* cycles: 83 % of kennel's 193,000 a block for an FX (dispatcher.c BUDGET_FX) */
#define WF_NEAR_N 4                      /* blocks in a row (kennel mutes after 64 over its limit) */
#define WF_ENV_REL 31831                 /* in_env x this >> 15 a block: falls 1/e in 50 ms (0.7 .. 0.10: 100;
                                         * Tim at 0.11: some chatter is fine, less smoothing) */
extern wf_fx wf_st;
extern const op1_fx_stereo_t FX_woof;

/* the words, as render and the screen read them */
static inline int wf_step(int32_t w, int n) { if (w < 0) w = 0; int i = (int)((w * n) >> 15); return i >= n ? n - 1 : i; }
static inline int16_t wf_step_word(int i, int n) { return (int16_t)((2 * i + 1) * 32768 / (2 * n)); }   /* as op1_fx_shift writes */
static inline int wf_comp_of(int16_t w7) { int v = (uint16_t)w7 & 0x7F; return v > 100 ? 100 : v; }
static inline int wf_level_of(int16_t w7) { int v = ((uint16_t)w7 >> 8) & 0x7F; return v > WF_LEVEL_N - 1 ? WF_LEVEL_N - 1 : v; }
static inline int wf_fat_of(int16_t w7) { return ((uint16_t)w7 >> 7) & 1; }
#endif
