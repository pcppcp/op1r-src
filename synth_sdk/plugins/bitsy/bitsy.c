/* BITSY: a lo-fi digital delay whose read head is bent by bitwise operators (an FX for synth, drum and master; the
 * master gets the mono sum). The delay is bs_dsp.c; this is the FX around it.
 * 0.3 (Tim): the pattern on page 1, where an LFO can play it; the delay's settings on Shift.
 *   blue   nibble 11 (bits 15..12)   Shift: TIME      1/64 .. 1/2 synced (with triplets), then free 0.5 Hz .. 1 kHz
 *   green  nibble 10                 Shift: FEEDBACK  0..100 % in 5 % steps
 *   white  nibble 01                 Shift: CLOCK     the delay's sample rate, 500 Hz .. 44.1 kHz, 32 steps
 *   orange nibble 00 (bits 3..0)     Shift: MIX       0..100 % in 5 % steps
 *   orange push: the Operators Page (bs_screen.c): four slots, one a knob; a turn picks the slot's operator (OFF,
 *   AND, OR, XOR, MSK, the same order on every knob), Shift + turn its rotation. A stepped knob can't take a push, so
 *   orange is fine, read in 16 zones. Shift + turn is Bitsy's own (no op1_fx_shift): the screen parks the words.
 * Words: bs_fx.h. The ring: 2^18 samples (5.9 s) of the position's big buffer (op1_fx_big), half of which TIME may
 * use (the bent read reaches two TIMEs back); without it 2^16 of the FX scratch.
 * Copyright (C) 2026 the Bitsy authors. GPL-3.0-or-later with the OP-1 firmware permission. */
#include "op1_plugin.h"
#include "bs_dsp.h"
#include "bs_fx.h"

bs_fx bs_st;
static bs_state dl[3];
/* the slots and Shift values of words 5..7, decoded only when they change: the decode is 14 libgcc divisions (about
 * 190 cycles each on the Blackfin, a 32-step loop), most of render's own time (exact: the same function, kept) */
typedef struct { int16_t w5, w6, w7; uint8_t ok, time; uint8_t op[4], rot[4]; int32_t fb, mix; uint32_t clk; } bs_dec;
static bs_dec dec[3];

static void fx_init(int pos)
{
    pos %= 3;
    uint32_t size = 0;
    int16_t *buf = (int16_t *)op1_fx_big(pos, &size);
    uint32_t n = 1u << 18;
    if (buf && size >= 2 * n) bs_init(&dl[pos], buf, n);
    else bs_init(&dl[pos], (int16_t *)op1_fx_scratch(pos), 1u << 16);   /* 128 KB of 172 KB */
    dec[pos].ok = 0;
}


static void decode(bs_params *pp, const int32_t *q, const int16_t *w, int32_t beat, bs_dec *d)
{
    if (!d->ok || w[5] != d->w5 || w[6] != d->w6 || w[7] != d->w7) {
        bs_shift v;
        bs_ops o;
        bs_words_of(&o, &v, w);
        for (int k = 0; k < 4; k++) { d->op[k] = o.op[k]; d->rot[k] = o.rot[k]; }
        d->time = v.time;
        d->fb = (int32_t)v.fb * 31130 / (BS_NPCT - 1);  /* up to 95 % (100 % on the screen): it rings, never runs away */
        d->clk = bs_clk_tab[v.clk];
        d->mix = (int32_t)v.mix * 32767 / (BS_NPCT - 1);
        d->w5 = w[5]; d->w6 = w[6]; d->w7 = w[7]; d->ok = 1;
    }
    for (int k = 0; k < 4; k++) { pp->ops.op[k] = d->op[k]; pp->ops.rot[k] = d->rot[k]; }
    pp->ops.pat = bs_pattern_q(q);
    const int t = d->time;
    pp->len = t < BS_NSYNC ? (uint32_t)((beat * (int32_t)bs_time_val[t]) >> 12) : bs_time_val[t];
    pp->fb = d->fb; pp->clk = d->clk; pp->mix = d->mix;
}

static void render(int pos, int16_t *buf, const int16_t *p)
{
    if (pos >= 3) pos -= 3;                              /* pos %= 3 without a libgcc call (kennel passes 0..2) */
    const uint32_t b = bs_st.blocks[pos];
    const int16_t *k = p;
    int16_t fw[8];
    int32_t q[4];
    for (int i = 0; i < 4; i++) q[i] = op1_fx_param_q15(p, i);
    const int away = b - bs_st.drawn[pos] > BS_AWAY;
    if (bs_st.hold[pos]) {
        int16_t *live = (int16_t *)op1_fx_knobs(pos);
        if (away) {                                      /* the page was left while the words were parked: */
            for (int i = 0; i < 8; i++) if (i != 4) live[i] = bs_st.fw[pos][i];   /* put the real ones back */
            bs_st.hold[pos] = 0;
        } else {                                         /* held: the real words, plus what an LFO adds to page 1 */
            for (int i = 0; i < 8; i++) fw[i] = bs_st.fw[pos][i];
            for (int i = 0; i < 4; i++) q[i] = op1_fx_param_q15(fw, i) + q[i] - op1_fx_param_q15(live, i);
            k = fw;
        }
    }
    if (away) {
        op1_fx_page[pos][BS_OPS_KNOB] = 0;               /* leaving the page closes the Operators Page */
        if (bs_st.latch_pos == pos) bs_st.latch = 0;     /* and lets go of the latch */
    }
    op1_beat_t bt;
    op1_beat_clock(&bt);
    const int32_t beat = bt.len > 0 ? bt.len >> 14 : 22050;   /* 44.1 kHz samples a beat (120 BPM without a clock) */
    bs_params pp;
    decode(&pp, q, k, beat, &dec[pos]);
    bs_render(&dl[pos], &pp, buf, OP1_FX_BLOCK);
    bs_st.c[pos] = dl[pos].c; bs_st.a[pos] = dl[pos].a; bs_st.frozen[pos] = dl[pos].frozen;
    bs_st.pat[pos] = pp.ops.pat;
    int32_t pk = 0;
    for (int i = 0; i < OP1_FX_BLOCK; i++) { const int32_t a = buf[i] < 0 ? -buf[i] : buf[i]; if (a > pk) pk = a; }
    volatile int16_t *m = op1_fx_meter(pos);           /* the level meter, as STUTTER feeds it */
    const int32_t mv = (*m * 0xfe00) >> 16;
    *m = (int16_t)(pk > mv ? pk : mv);
    bs_st.blocks[pos] = b + 1;
}

const op1_fx_t FX_bitsy = { fx_init, render, { OP1_FX_STEPS(16), OP1_FX_STEPS(16), OP1_FX_STEPS(16), OP1_PRESS_LATCH } };
