/* HEAVEN'S GATES (the LFO): the words (see hl_words.h). Plain C, no OP-1 calls.
 * Copyright (C) 2026 the Heaven's Gates authors. GPL-3.0-or-later with the OP-1 firmware permission (see LICENSE and NOTICE). */
#include "hl_words.h"

/* the free rates, 80 Hz down to 0.05 Hz in 47 equal ratios (x 0.855: 0.226 octaves a step) */
const uint16_t hl_free_centi[HL_FREE_N] = {
    8000, 6838, 5844, 4995, 4270, 3649, 3119, 2666, 2279, 1948, 1665, 1423, 1216, 1040, 889, 759, 649, 555, 474, 405,
    346, 296, 253, 216, 185, 158, 135, 115, 99, 84, 72, 62, 53, 45, 38, 33, 28, 24, 21, 18, 15, 13, 11, 9, 8, 7, 6, 5 };
const uint32_t hl_free_dq24[HL_FREE_N] = {                    /* Hz x 64 / 44100 x 2^24 */
    1947831, 1664863, 1423003, 1216278, 1039585, 888561, 759477, 649145, 554842, 474238, 405344, 346458, 296127,
    253108, 216338, 184910, 158047, 135087, 115463, 98689, 84352, 72098, 61624, 52672, 45020, 38480, 32890, 28112,
    24028, 20537, 17554, 15004, 12824, 10961, 9369, 8008, 6844, 5850, 5000, 4274, 3653, 3122, 2669, 2281, 1950, 1666,
    1424, 1217 };

/* the rate knob's order, clockwise: 1/32 1/16T 1/16 1/8T 1/8 1/4 1/2 1/1 2/1, then the free rates slow to fast */
static const uint8_t rate_order[HL_RATE_N] = {
    54, 53, 52, 51, 50, 49, 48, 55, 56,
    47, 46, 45, 44, 43, 42, 41, 40, 39, 38, 37, 36, 35, 34, 33, 32, 31, 30, 29, 28, 27, 26, 25, 24, 23, 22, 21, 20,
    19, 18, 17, 16, 15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0 };
int hl_rate2_step(int rate2, int st)                          /* position 0 = SAME, then rate_order */
{
    int i = 0;
    if (rate2 != HL_SAME) { i = 1; while (i < HL_RATE_N && rate_order[i - 1] != rate2) i++; }
    i += st;
    if (i <= 0) return HL_SAME;
    return rate_order[(i > HL_RATE_N ? HL_RATE_N : i) - 1];
}
int hl_rate_step(int rate, int st)
{
    int i = 0;
    while (i < HL_RATE_N - 1 && rate_order[i] != rate) i++;
    i += st;
    return rate_order[i < 0 ? 0 : (i > HL_RATE_N - 1 ? HL_RATE_N - 1 : i)];
}

unsigned hl_get(const int16_t *w, int bit, int n)
{
    unsigned v = 0;
    for (int i = n - 1; i >= 0; i--) {
        const int b = bit + i;
        v = (v << 1) | (((uint16_t)w[b >> 4] >> (b & 15)) & 1u);
    }
    return v;
}
void hl_put(int16_t *w, int bit, int n, unsigned v)
{
    for (int i = 0; i < n; i++) {
        const int b = bit + i;
        const uint16_t m = (uint16_t)(1u << (b & 15));
        const uint16_t x = (uint16_t)w[b >> 4];
        w[b >> 4] = (int16_t)(((v >> i) & 1u) ? (x | m) : (x & (uint16_t)~m));
    }
}

static unsigned lim(unsigned v, unsigned n) { return v < n ? v : n - 1; }
/* 0.28: a sound saved with a two-bar pattern plays its first bar (ROLL CLASSIC, GALROLL GALLOP, RISER HALF, DRIFT
 * THREES), so step editing has 16 steps; 0.29: one saved with REV GAL plays CLASSIC (now REV GAL's steps); 0.30: one
 * saved with 0.27..0.29's CUSTOM (35) plays 01 CLASS. USER 01..10 are 36..45 */
unsigned hl_pat_get(const int16_t *w)
{
    static const uint8_t first_bar[HG_NPAT - HL_PAT_CODES] = { 0, 7, 4, 9 };
    const unsigned p = hl_get(w, HL_F_PAT);
    if (p == HL_PAT_REVGAL) return 0;
    if (p >= HL_PAT_CODES && p < HG_NPAT) return first_bar[p - HL_PAT_CODES];
    if (p >= HL_PAT_USER0 && p < HL_PAT_USER0 + HL_NUSER) return p;
    return p < HL_PAT_CODES ? p : 0;
}
int hl_place_of(unsigned c)
{
    if (c >= HL_PAT_USER0) return c < HL_PAT_USER0 + HL_NUSER ? HL_NPAT + (int)(c - HL_PAT_USER0) : 0;
    return c < HL_PAT_REVGAL ? (int)c : c < HL_PAT_CODES ? (int)c - 1 : 0;
}
unsigned hl_code_of(int p)
{
    if (p < 0 || p >= HL_NPLACE) return 0;
    return p >= HL_NPAT ? (unsigned)(HL_PAT_USER0 + p - HL_NPAT) : p < HL_PAT_REVGAL ? (unsigned)p : (unsigned)p + 1;
}
/* the names with their numbers in front (Tim, 0.30): never wider than PATTERN ("01 class" .. "30 drop") */
static const char *const place_names[HL_NPAT] = {
    "class", "16th", "8th", "4th", "half", "bar", "upbt", "galp", "tree", "dotd", "3-3-2", "fives", "sixes", "son", "rumba",
    "bossa", "pairs", "burst", "skip", "pump", "l-sht", "stut", "stab", "fill", "build", "accl", "decl", "hart", "mors", "drop" };
const char *hl_place_name(int p) { return place_names[(unsigned)p % HL_NPAT]; }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

int hl_match(const int16_t *w) { return ((uint16_t)w[7] >> 8) == HL_MARK; }
int hl_range(int target) { return target == HL_T_PITCH ? HL_SEMI : HL_PCT; }

void hl_read(hl_cfg *c, const int16_t *w)
{
    hg_set *g = &c->g;
    g->pat = (uint8_t)hl_pat_get(w);                  /* (a code: USER 36..45 has no model pattern; hl_pat_bits) */
    const unsigned wd = lim(hl_get(w, HL_F_WIDTH), 101);
    g->width = (int16_t)((wd * 32767u + 50u) / 100u);         /* 50 % = 16384: SAW / WAS straight */
    g->shape = (uint8_t)lim(hl_get(w, HL_F_SHAPE), HG_SHAPE_N);
    g->mode = (uint8_t)lim(hl_get(w, HL_F_MODE), HG_MODE_N);
    c->rate = (uint8_t)lim(hl_get(w, HL_F_RATE), HL_RATE_N);
    c->free = c->rate < HL_FREE_N;
    g->rate = (uint8_t)(c->free ? 1 : c->rate - HL_FREE_N);  /* free: 1/4, a step a beat (the runs count steps then) */
    g->depth = 32767;                                         /* the depth is applied after the gate (hl_mod) */
    g->rot = (int8_t)((int)lim(hl_get(w, HL_F_ROT), HG_ROT_N) - HG_ROT_MAX);
    g->swing = (uint8_t)(HG_SWING_MIN + lim(hl_get(w, HL_F_SWING), HG_SWING_N));
    g->rnd = (uint8_t)(hl_get(w, HL_F_RND) & HG_R_PUSHES);
    g->hold = 0;
    c->trig = (uint8_t)lim(hl_get(w, HL_F_TRIG), HL_TRIG_N);
    c->target = (uint8_t)lim(hl_get(w, HL_F_TGT), HL_T_N);
    c->pol = (uint8_t)lim(hl_get(w, HL_F_POL), HL_POL_N);
    const int r = hl_range(c->target);
    c->depth = (uint8_t)clampi((int)hl_get(w, HL_F_DEPTH), 0, r);
    c->offset = (int8_t)clampi((int)hl_get(w, HL_F_OFS) - 100, -r, r);
    for (int k = 0; k < 4; k++) c->seed[k] = (uint8_t)hl_get(w, HL_F_SEED(k));
    const unsigned t2 = hl_get(w, HL_F_TGT2);
    c->d2.target = (uint8_t)(t2 && t2 - 1 < HL_T_N && t2 - 1 != c->target ? t2 - 1 : HL_OFF);   /* a clash: off */
    const int r2 = hl_range(c->d2.target);
    c->d2.depth = (uint8_t)clampi((int)hl_get(w, HL_F_DEPTH2), 0, r2);
    c->d2.offset = 0;                                         /* destination 2 has its own rotation instead (0.19) */
    c->rate2 = (uint8_t)hl_rate2(w);
    c->d2.rate = c->rate2 == HL_SAME ? c->rate : c->rate2;
    c->d2.free = c->d2.rate < HL_FREE_N;
    c->d2.grate = (uint8_t)(c->d2.free ? 1 : c->d2.rate - HL_FREE_N);
    c->d2.idx = 1;
    c->d2.pol = (uint8_t)lim(hl_get(w, HL_F_POL2), HL_POL_N);
}

void hl_defaults(int16_t *w)
{
    for (int i = 0; i < 8; i++) w[i] = 0;
    hl_put(w, HL_F_PAT, 0);                                   /* classic, as the effect's default */
    hl_put(w, HL_F_WIDTH, 50);
    hl_put(w, HL_F_SHAPE, HG_SQU);
    hl_put(w, HL_F_MODE, HG_NORM);
    hl_put(w, HL_F_RATE, HL_RATE_SYNC(4));                    /* 1/16 */
    hl_put(w, HL_F_DEPTH, 100);
    hl_put(w, HL_F_ROT, HG_ROT_MAX);                          /* 0 */
    hl_put(w, HL_F_SWING, 50 - HG_SWING_MIN);
    hl_put(w, HL_F_TRIG, HL_SYNC);
    hl_put(w, HL_F_TGT, HL_T_VOL);
    hl_put(w, HL_F_OFS, 100);
    hl_put(w, HL_F_POL, HL_NEG);
    hl_put(w, HL_F_TGT2, 0);                                  /* destination 2: off; when picked, + at 50 % */
    hl_put(w, HL_F_DEPTH2, 50);
    hl_set_rate2(w, HL_SAME);
    hl_put(w, HL_F_POL2, HL_POS);
    hl_put(w, HL_F_MARK, HL_MARK);
}

static int rescale(int v, int r0, int r1) { return (v * r1 + (v < 0 ? -r0 : r0) / 2) / r0; }
void hl_set_target(int16_t *w, int target)
{
    const int old = (int)lim(hl_get(w, HL_F_TGT), HL_T_N), r0 = hl_range(old), r1 = hl_range(target);
    if (r0 != r1) {                                           /* percent <-> semitones: the same share of the reach */
        const int d = clampi((int)hl_get(w, HL_F_DEPTH), 0, r0), o = clampi((int)hl_get(w, HL_F_OFS) - 100, -r0, r0);
        hl_put(w, HL_F_DEPTH, (unsigned)rescale(d, r0, r1));
        hl_put(w, HL_F_OFS, (unsigned)(rescale(o, r0, r1) + 100));
    }
    hl_put(w, HL_F_TGT, (unsigned)target);
}

void hl_set_target2(int16_t *w, int target)
{
    const unsigned raw = hl_get(w, HL_F_TGT2);
    const int old = raw && raw - 1 < HL_T_N ? (int)raw - 1 : HL_OFF, r0 = hl_range(old), r1 = hl_range(target);
    if (r0 != r1) {
        const int d = clampi((int)hl_get(w, HL_F_DEPTH2), 0, r0);
        hl_put(w, HL_F_DEPTH2, (unsigned)rescale(d, r0, r1));
    }
    hl_put(w, HL_F_TGT2, target >= HL_OFF ? 0u : (unsigned)target + 1u);
}
/* rate 2 is stored as (value - 36) & 63 (0 SAME, else the rate code + 1), so the field 0.18 used for offset 2 (100:
 * low 6 bits 36) reads SAME */
int hl_rate2(const int16_t *w)
{
    const int s = ((int)hl_get(w, HL_F_RATE2) - HL_RATE2_BIAS) & 63;
    return s == 0 || s - 1 >= HL_RATE_N ? HL_SAME : s - 1;
}
void hl_set_rate2(int16_t *w, int rate)
{
    const int s = rate == HL_SAME || rate < 0 || rate >= HL_RATE_N ? 0 : rate + 1;
    hl_put(w, HL_F_RATE2, (unsigned)((s + HL_RATE2_BIAS) & 63));
}
void hl_dest_get(const hl_cfg *c, int d, hl_dest *o)          /* field by field: a struct copy would call memcpy, */
{                                                             /* which the core doesn't export */
    o->target = d ? c->d2.target : c->target;
    o->depth = d ? c->d2.depth : c->depth;
    o->pol = d ? c->d2.pol : c->pol;
    o->offset = d ? c->d2.offset : c->offset;
    o->rate = d ? c->d2.rate : c->rate;
    o->free = d ? c->d2.free : c->free;
    o->grate = d ? c->d2.grate : c->g.rate;
    o->idx = (uint8_t)(d != 0);
}

static char *cat(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
static char *num(char *p, unsigned v)
{
    char t[8]; int n = 0;
    do t[n++] = (char)('0' + v % 10); while (v /= 10);
    while (n) *p++ = t[--n];
    *p = 0;
    return p;
}
char *hl_rate_text(char *p, int rate)
{
    if (rate >= HL_FREE_N) return cat(p, hg_rate_name[(rate - HL_FREE_N) % HG_NRATES]);
    const unsigned c = hl_free_centi[rate < 0 ? 0 : rate];
    if (c >= 1000) p = num(p, (c + 50) / 100);                /* 10 Hz and up: whole hertz */
    else if (c >= 100) { p = num(p, c / 100); *p++ = '.'; p = num(p, (c % 100 + 5) / 10 % 10); }
    else { p = cat(p, "0."); if (c < 10) *p++ = '0'; p = num(p, c); }
    return cat(p, " hz");
}

/* DEPTH is how far the gate moves the target from shut to open, whatever the polarity (as quad's and the master
 * LFO's): - pulls it down from its setting when shut, + pushes it up when open, +- swings half each way */
/* x / r as C divides (towards zero), r = hl_range's 24 or 100: GCC calls libgcc for a signed division even by a
 * constant (about 190 cycles on the Blackfin), but an unsigned one by a constant is a multiply, so the magnitude goes
 * unsigned and the sign comes back */
static inline int32_t div_range(int32_t x, int r)
{
    uint32_t a = x < 0 ? 0u - (uint32_t)x : (uint32_t)x;
#ifdef __bfin__
    __asm__ ("" : "+d"(a));                                      /* else GCC sees x / r again, and calls libgcc */
#endif
    const uint32_t q = r == HL_SEMI ? a / HL_SEMI : a / HL_PCT;
    return x < 0 ? -(int32_t)q : (int32_t)q;
}
static int32_t mod_of(int pol, int target, int depth, int offset, int32_t s)
{
    if (s < 0) s = 0;
    if (s > 32767) s = 32767;
    const int32_t u = pol == HL_NEG ? s - 32767 : pol == HL_POS ? s : s - 16384;
    const int r = hl_range(target);
    int32_t m = div_range(u * depth, r) + div_range(32767 * offset, r);
    return m < -32767 ? -32767 : (m > 32767 ? 32767 : m);
}
int32_t hl_mod(const hl_cfg *c, int32_t s) { return mod_of(c->pol, c->target, c->depth, c->offset, s); }
int32_t hl_mod_dest(const hl_dest *d, int32_t s) { return mod_of(d->pol, d->target, d->depth, d->offset, s); }

void hl_rolls(hg_rolls *r, const uint8_t seed[4])
{
    for (int k = 0; k < 4; k++) {                             /* HG_R_SHAPE, _ROT, _WIDTH, _DEPTH = 1 << k */
        uint32_t s = ((uint32_t)seed[k] + 1u) * 0x9E3779B9u ^ (uint32_t)k * 0x85EBCA6Bu;
        hg_roll(r, 1 << k, &s);
    }
}
