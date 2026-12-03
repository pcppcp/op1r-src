/* HEAVEN'S GATES: the gate model (see hg_model.h).
 * Copyright (C) 2026 the Heaven's Gates authors. GPL-3.0-or-later with the OP-1 firmware permission (see LICENSE and NOTICE). */
#include "hg_model.h"
#include "hg_tables.h"

typedef char hg_npat_check[HG_NPAT == HG_NPAT_TAB ? 1 : -1];   /* the tables and the knob agree */
const char *const hg_shape_name[HG_SHAPE_N] = { "squ", "sin", "tri", "saw", "was" };
const char *const hg_rate_name[HG_NRATES] = { "1/2", "1/4", "1/8", "1/8t", "1/16", "1/16t", "1/32", "1/1", "2/1" };
static const uint8_t rate_mul[HG_NRATES] = { 1, 1, 2, 3, 4, 6, 8, 1, 1 };   /* steps per beat = mul / div */
/* the divisors 2, 1, 1, 1, 1, 1, 1, 4, 8, as shifts (powers of two; the values divided are never negative): a libgcc
 * division is a 32-step loop, about 190 cycles on the Blackfin, and these ran several times a block */
static const uint8_t rate_sh[HG_NRATES] = { 1, 0, 0, 0, 0, 0, 0, 2, 3 };

const char *hg_pat_name(int i) { return hg_pat_name_tab[(unsigned)i % HG_NPAT]; }
#ifdef OP1_HOST
uint32_t host_pat_bits;                                           /* the preview: a pattern of any steps (0: the named one) */
uint32_t hg_pat_bits(int i) { return host_pat_bits ? host_pat_bits : hg_pat_bits_tab[(unsigned)i % HG_NPAT]; }
#else
uint32_t hg_pat_bits(int i) { return hg_pat_bits_tab[(unsigned)i % HG_NPAT]; }
#endif
int hg_pat_len(int i) { return hg_pat_len_tab[(unsigned)i % HG_NPAT]; }

/* a stepped word (0..32767) -> its step, as the core reads OP1_FX_STEPS(n) and op1_fx_shift(n) words */
static int step_of(int32_t q, int n)
{
    if (q < 0) q = 0;
    int i = (int)((q * n) >> 15);
    return i >= n ? n - 1 : i;
}
static int32_t q15(int32_t v) { return v < 0 ? 0 : (v > 32767 ? 32767 : v); }

void hg_read(hg_set *s, const int32_t q[4], int32_t w5, int32_t w6, int32_t w7)
{
    s->pat = (uint8_t)step_of(q[0], HG_NPAT);
    int32_t w = q15(q[1]);
    if (w > 16384 - HG_WIDTH_SNAP && w < 16384 + HG_WIDTH_SNAP) w = 16384;   /* 50 % has a catch (0.12) */
    s->width = (int16_t)w;
    s->hold = 0;
    s->shape = (uint8_t)step_of(q[2], HG_SHAPE_N);
    s->mode = (uint8_t)step_of(q[3], HG_MODE_N);
    s->rate = (uint8_t)step_of(w5, HG_NRATES);
    s->depth = (int16_t)q15(w6);
    const uint32_t u = (uint32_t)w7 & 0xFFFFu;                /* white: bits 0..6 rotate; red: bits 8..14 swing */
    const int rot = (int)(u & 0x7F), sw = (int)((u >> 8) & 0x7F);
    s->rot = (int8_t)((rot > HG_ROT_N - 1 ? HG_ROT_N - 1 : rot) - HG_ROT_MAX);   /* field 0..30: -15..+15 (0.14) */
    s->swing = (uint8_t)(HG_SWING_MIN + (sw > HG_SWING_N - 1 ? HG_SWING_N - 1 : sw));
}

int hg_rotation(const hg_set *s, const hg_rolls *r, int pass)
{
    return (s->rnd & HG_R_ROT) ? r->rot[(unsigned)pass % HG_PASSES] & 15 : s->rot;
}

int32_t hg_step_at(int i, int swing)                          /* an odd step starts at 2 x swing of its pair (25..75 %) */
{
    return (i & 1) ? (int32_t)(i - 1) * HG_ONE + (int32_t)swing * 131072 / 100 : (int32_t)i * HG_ONE;
}
int hg_step_index(int32_t q, int swing, int len)
{
    for (int i = len - 1; i > 0; i--) if (hg_step_at(i, swing) <= q) return i;
    return 0;
}

void hg_cycles_build(hg_cycles *c, uint32_t bits, int len, int rot, int swing)
{
    int n = 0;
    if (len != HG_MAXSTEPS) len = HG_STEPS;
    if (!(bits & (len == HG_STEPS ? 0xFFFFu : 0xFFFFFFFFu))) bits = 1;
    for (int g = 0; g < len; g++) {                            /* grid steps in order: the cycles come out sorted */
        const int s = (g - rot) & (len - 1);
        if ((bits >> s) & 1) { c->src[n] = (uint8_t)s; c->at[n] = hg_step_at(g, swing); n++; }
    }
    c->len = (uint8_t)len;
    c->span = (int32_t)len * HG_ONE;
    for (int i = 0; i < n; i++) c->end[i] = i + 1 < n ? c->at[i + 1] : c->at[0] + c->span;
    c->n = (uint8_t)n;
}

/* (1 - cos(pi f)) / 2 for f 0..32768, Q15 */
static int32_t rc(int32_t f)
{
    if (f <= 0) return 0;
    if (f >= 32768) return 32767;
    const int i = (int)(f >> 9), fr = (int)(f & 511);
    return hg_rc_tab[i] + (((hg_rc_tab[i + 1] - hg_rc_tab[i]) * fr) >> 9);
}
/* SAW at t (0..32768 of the cycle, Q15), bent by the width W: below 50 % b t / ((1 - t) + b t) (slow, then steep:
 * exponential), above it the same curve turned round (steep, then flat: log), b = 2^-(6 octaves x |2W - 1|): at 0 %
 * or 100 % the curve is 1/64 of a straight line's slope at one end, 64 x at the other; 50 % is straight */
static int32_t bend(int32_t t, int32_t b)                    /* b Q15 (512..32768), t Q15: both products <= 2^30 */
{
    const int32_t den = ((32768 - t) << 15) + b * t;
    return (b * t) / (den >> 15);
}
static int32_t saw(int32_t t, int32_t W)
{
    const int32_t e = W - 16384;
    if (t < 0) t = 0;
    if (t > 32768) t = 32768;
    int32_t v;
    if (!e) v = t;
    else {
        const int32_t x = (e < 0 ? -e : e) * 3;                /* 1/128ths of the table's 1/64-octave steps */
        const int i = (int)(x >> 7), k = i & 63, fr = (int)(x & 127);
        const int32_t b = (hg_e2_tab[k] + (((hg_e2_tab[k + 1] - hg_e2_tab[k]) * fr) >> 7)) >> (i >> 6);
        v = e < 0 ? bend(t, b) : 32768 - bend(32768 - t, b);
    }
    return v < 0 ? 0 : (v > 32767 ? 32767 : v);
}
/* a shape at u (0..32767 of the cycle), width W (Q15) -> 0..32767. SAW and WAS hold the top for hq (Q15 of the cycle):
 * SAW reaches it hq before the cycle ends, WAS leaves it hq after it starts (0.12: a steep curve's top was over before
 * the declick got there, so the loudest part went missing) */
static int32_t shape(int sh, int32_t u, int32_t W, int32_t hq)
{
    int32_t v;
    if (sh == HG_SQU) return u < W ? 32767 : 0;
    if (sh == HG_SAW) {
        if (u >= 32768 - hq) return 32767;
        return saw(hq ? (u << 15) / (32768 - hq) : u, W);
    }
    if (sh == HG_WAS) {                                        /* SAW backwards */
        if (u < hq) return 32767;
        return saw(32767 - (hq ? ((u - hq) << 15) / (32768 - hq) : u), W);
    }
    if (W <= 0) v = sh == HG_TRI ? 32767 - u : 32767 - rc(u);               /* falls from the top */
    else if (W >= 32767) v = sh == HG_TRI ? u : rc(u);                      /* rises to it */
    else if (u < W) {
        const int32_t f = (u << 15) / W;
        v = sh == HG_TRI ? f : rc(f);
    } else {
        const int32_t f = ((u - W) << 15) / (32768 - W);
        v = sh == HG_TRI ? 32768 - f : 32767 - rc(f);
    }
    return v < 0 ? 0 : (v > 32767 ? 32767 : v);
}

int hg_cycle_of(const hg_cycles *c, int32_t q)
{
    int k = -1;
    for (int i = 0; i < c->n; i++) { if (c->at[i] <= q) k = i; else break; }
    return k < 0 ? c->n - 1 : k;                               /* before the first: the last one's (round the end) */
}
int32_t hg_gate(const hg_set *s, const hg_rolls *r, const hg_cycles *c, int32_t q, int32_t *gain)
{
    const int n = c->n;
    int k = -1;
    int32_t a, b;
    for (int i = 0; i < n; i++) { if (c->at[i] <= q) k = i; else break; }
    if (k < 0) { k = n - 1; a = c->at[k] - c->span; b = c->at[0]; }   /* before the first: the last one's cycle */
    else { a = c->at[k]; b = c->end[k]; }
    const int src = c->src[k];
    int32_t len = (b - a) >> 8;
    if (len < 1) len = 1;
    int32_t u = ((q - a) << 8) / len;                          /* Q16 of the cycle (q - a <= 32 steps = 2^21) */
    if (u < 0) u = 0;
    if (u > 65535) u = 65535;
    const int32_t W = (s->rnd & HG_R_WIDTH) ? r->width[src] : s->width;
    const int32_t D = (s->rnd & HG_R_DEPTH) ? r->depth[src] : s->depth;
    const int sh = (s->rnd & HG_R_SHAPE) ? r->shape[src] % HG_SHAPE_N : s->shape;
    int32_t hq = 0;
    if (s->hold > 0 && (sh == HG_SAW || sh == HG_WAS)) {
        const int32_t h = s->hold > 32767 ? 32767 : s->hold;  /* (h << 15) fits */
        hq = (h << 15) / (b - a > 0 ? b - a : 1);
        if (hq > 8192) hq = 8192;                              /* at most a quarter of the cycle */
    }
    int32_t w = shape(sh, u >> 1, W, hq);
    if (s->mode == HG_FLIP) w = 32767 - w;                    /* FLIP: open where it was shut */
    *gain = s->mode == HG_HOLD ? 32767 : 32767 - ((D * (32767 - w)) >> 15);   /* HOLD: open */
    return w;
}

int32_t hg_hold_steps(int rate, int32_t dbp)
{
    const unsigned k = (unsigned)rate % HG_NRATES;
    if (dbp <= 0) return 0;
    return ((HG_HOLD_SAMPLES * dbp) >> 6) * rate_mul[k] >> rate_sh[k];   /* 220 x 1000 / 64 x 8: fits (dbp > 0) */
}

void hg_where(int32_t beats, int rate, int len, int *pass, int32_t *q)
{
    const unsigned k = (unsigned)rate % HG_NRATES;
    const uint32_t steps = (uint32_t)beats * rate_mul[k] >> rate_sh[k];   /* < 6144 x 65536 x 8 = 2^31.6: unsigned */
    const int sh = len == HG_MAXSTEPS ? 21 : 20;
    *pass = (int)((steps >> sh) & (HG_PASSES - 1));
    *q = steps & ((1 << sh) - 1);
}

uint32_t hg_lcg(uint32_t *seed) { return *seed = *seed * 1664525u + 1013904223u; }

void hg_roll(hg_rolls *r, int what, uint32_t *seed)
{
    int i;
    switch (what) {
    case HG_R_SHAPE: for (i = 0; i < HG_MAXSTEPS; i++) r->shape[i] = (uint8_t)(((hg_lcg(seed) >> 16) * HG_SHAPE_N) >> 16); break;
    case HG_R_WIDTH: for (i = 0; i < HG_MAXSTEPS; i++) r->width[i] = (int16_t)(3277 + ((((hg_lcg(seed) >> 17) & 0x7FFF) * 26214) >> 15)); break;
    case HG_R_DEPTH: for (i = 0; i < HG_MAXSTEPS; i++) r->depth[i] = (int16_t)((hg_lcg(seed) >> 17) & 0x7FFF); break;
    case HG_R_ROT: for (i = 0; i < HG_PASSES; i++) r->rot[i] = (uint8_t)(hg_lcg(seed) >> 28); break;
    default: break;
    }
}
void hg_rolls_init(hg_rolls *r, uint32_t *seed)
{
    for (int w = HG_R_SHAPE; w <= HG_R_DEPTH; w <<= 1) hg_roll(r, w, seed);
}

/* KEY's listener, per 64-sample block (1.45 ms at 44.1 kHz), as the prototype's:
 *   f  the block peak, falling with tau 30 ms (slow enough for a 40 Hz bass)
 *   lo where the level just was: follows f down with tau 20 ms, up with tau 60 ms
 *   pk the recent peak, falling with tau 1 s
 * A new sound: f above -48 dBFS, 3 x lo (about 10 dB up), at least 0.4 x pk (hats between kicks don't count), and
 * 80 ms since the last one. */
#define EAR_FR 31221
#define EAR_DN 2294
#define EAR_UP 783
#define EAR_PK 32720
#define EAR_FLOOR (131 << 8)
#define EAR_GAP 56
void hg_ear_reset(hg_ear *e) { e->f = e->lo = e->pk = 0; e->since = EAR_GAP; }   /* ready to hear the first sound */
int hg_hear(hg_ear *e, int32_t peak)
{
    const int32_t p = (peak < 0 ? 0 : peak > 32767 ? 32767 : peak) << 8;
    const int32_t f = p > e->f ? p : (int32_t)(((int64_t)e->f * EAR_FR) >> 15);
    const int hit = f > EAR_FLOOR && f > 3 * e->lo && (int64_t)f * 5 > (int64_t)e->pk * 2 && e->since >= EAR_GAP;
    if (hit) e->since = 0; else if (e->since < 0xFFFF) e->since++;
    e->f = f;
    const int32_t d = f - e->lo;
    e->lo += (int32_t)(((int64_t)d * (d < 0 ? EAR_DN : EAR_UP)) >> 15);
    e->pk = f > e->pk ? f : (int32_t)(((int64_t)e->pk * EAR_PK) >> 15);
    return hit;
}
