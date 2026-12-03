/* Bitsy: what the audio thread (bitsy.c) and the screen (bs_screen.c) share, and the parameter words.
 * 0.3 (Tim): the bits on the page-1 knobs, so an LFO can play them; TIME / FEEDBACK / CLOCK / MIX on Shift.
 *   words 0..3: the pattern's nibbles 11 10 01 00 (blue, green, white OP1_FX_STEPS(16); orange fine, read in 16
 *     zones, because orange's push opens the Operators Page (OP1_PRESS_LATCH, not saved) and a stepped knob can't take
 *     a push; the screen moves it a zone a detent)
 *   words 5..7: the Shift values and the four slots, 45 bits, all Bitsy's (no op1_fx_shift: the screen reads Shift +
 *     turn itself). Two numbers:
 *     S, 25 bits: the slots, 72 states each (OFF AND OR XOR with a rotation 0..15: op x 16 + rot; MSK: 64 + rot 0..7),
 *        S = s0 + 72 (s1 + 72 (s2 + 72 s3)), blue first
 *     T, 20 bits: TIME 0..58 (0.4: no dotted values), FEEDBACK 0..20 (5 % steps), CLOCK 0..31, MIX 0..20:
 *        T = time + 59 (fb + 21 (clk + 32 mix))
 *     word 5 = S bits 0..14; word 6 = S bits 15..24 | T bits 0..4 << 10; word 7 = T bits 5..19 (bits 0..14; bit 15
 *     stays 0: R246 asserts on a negative word 7)
 * Hold: while Shift is held or latched, or the Operators Page is open, the screen keeps the real words in fw, parks the
 * live page-1 words in the middle of their ranges (so a turn at the end of a range still counts) and reads every turn
 * as steps from there; render plays fw (plus whatever an LFO adds to the page-1 knobs). When the page is left (no
 * frame for BS_AWAY blocks) render puts fw back itself.
 * Copyright (C) 2026 the Bitsy authors. GPL-3.0-or-later with the OP-1 firmware permission. */
#ifndef BS_FX_H
#define BS_FX_H
#include "op1_plugin.h"
#include "bs_dsp.h"
#include "bs_tables.h"

#define BS_AWAY 300                      /* blocks (~0.4 s) without a frame of our page: it was left */
#define BS_TAP 172                       /* blocks (250 ms): Shift pressed and let go within this is a tap */
#define BS_OPS_KNOB 3                    /* orange's push opens the Operators Page */
#define BS_NPCT 21                       /* FEEDBACK and MIX: 0 .. 100 % in 5 % steps */

typedef struct {
    volatile uint32_t blocks[3];         /* blocks run per position: the screen's clock (stalled: the FX is off) */
    volatile uint32_t drawn[3];          /* blocks[pos] at the screen's last frame of that position */
    volatile uint8_t latch, latch_pos;   /* the Shift latch (screen) */
    volatile uint8_t hold[3];            /* the live words are parked, fw is the truth */
    volatile int16_t fw[3][8];
    volatile uint16_t c[3], a[3];        /* the counter and the read address at the last tick (the OUT row) */
    volatile uint16_t pat[3];            /* the pattern render played (an LFO's moves in it) */
    volatile uint8_t frozen[3];
} bs_fx;
extern bs_fx bs_st;
extern const op1_fx_t FX_bitsy;

static inline int bs_step(int32_t q, int n) { if (q < 0) q = 0; int i = (int)((q * n) >> 15); return i >= n ? n - 1 : i; }
static inline int16_t bs_step_word(int i, int n) { return (int16_t)((2 * i + 1) * 32768 / (2 * n)); }

/* the pattern from the page-1 knobs (0..32767 each, as op1_fx_param_q15 gives them) */
static inline uint16_t bs_pattern_q(const int32_t *q)
{ return (uint16_t)(bs_step(q[0], 16) << 12 | bs_step(q[1], 16) << 8 | bs_step(q[2], 16) << 4 | bs_step(q[3], 16)); }

typedef struct { uint8_t time, fb, clk, mix; } bs_shift;   /* the Shift values as steps */
static inline void bs_words_of(bs_ops *o, bs_shift *v, const int16_t *w)
{
    const uint32_t w5 = (uint16_t)w[5] & 0x7FFF, w6 = (uint16_t)w[6] & 0x7FFF, w7 = (uint16_t)w[7] & 0x7FFF;
    uint32_t S = w5 | (w6 & 0x3FF) << 15, T = w6 >> 10 | w7 << 5;
    for (int k = 0; k < 4; k++) {
        const uint32_t s = S % 72; S /= 72;
        if (s >= 64) { o->op[k] = BS_MSK; o->rot[k] = (uint8_t)(s - 64); }
        else { o->op[k] = (uint8_t)(s >> 4); o->rot[k] = (uint8_t)(s & 15); }
    }
    v->time = (uint8_t)(T % BS_NTIME); T /= BS_NTIME;
    v->fb = (uint8_t)(T % BS_NPCT); T /= BS_NPCT;
    v->clk = (uint8_t)(T % BS_NCLK); T /= BS_NCLK;
    v->mix = (uint8_t)(T < BS_NPCT ? T : BS_NPCT - 1);
}
static inline void bs_put(int16_t *w, const bs_ops *o, const bs_shift *v)
{
    uint32_t S = 0;
    for (int k = 3; k >= 0; k--) {
        const uint32_t s = o->op[k] == BS_MSK ? 64u + (o->rot[k] & 7u) : (uint32_t)(o->op[k] & 3) * 16u + (o->rot[k] & 15u);
        S = S * 72 + s;
    }
    const uint32_t T = v->time + BS_NTIME * (v->fb + BS_NPCT * (v->clk + BS_NCLK * (uint32_t)v->mix));
    w[5] = (int16_t)(S & 0x7FFF);
    w[6] = (int16_t)((S >> 15 & 0x3FF) | (T & 31) << 10);
    w[7] = (int16_t)((T >> 5) & 0x7FFF);
}
static inline int bs_rot_max(int op) { return op == BS_MSK ? 7 : 15; }
static const char *const bs_op_name[BS_NOPS] = { "off", "and", "or", "xor", "msk" };
#endif
