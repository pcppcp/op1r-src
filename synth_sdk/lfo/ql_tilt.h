/* "tilt" LFO: Volker Junginger's TILT (One-To-Many 1.0, GPL-3.0-or-later, lfo/tilt/NOTICE) in the quad LFO's hooks and
 * code paths (marker 0xAA in word 7; the 35 parameters are not in the 8 words but in the patch JSON "op1r_lfo").
 * Five LFOs A..E: one speed (ms or a tempo division), TILT spreads their rates around C, ROT their phases, MOD (its own
 * rate or one of the five) moves tilt / rotate by the mod depths. Each LFO: wave, depth, an instrument or envelope knob
 * and an FX knob (blue .. red, or off). Engine: lfo/tilt/engine.c unchanged; this file is the port of its tilt.c
 * (OPUS) onto op1r: storage per synth / drum slot, the apply passes (as the quad LFO's), a tempo clock from the
 * metronome rate, the controls and the page (wave_view.h / parameter_icons.h drawn with our raster lines and stroke
 * font). Included at the end of lfo/quadlfo.c. */
#include "tilt/engine.h"
#include "twist/engine.h"                                       /* TWIST (the same lanes: random morph + fold), marker 0xAB */
#ifndef OP1_TEXT_SIZE                                           /* host: harness stand-ins (as the pond screen) */
#define OP1_TEXT_SIZE 0xA4
#endif

int ql_is_tilt(const int16_t *w) { return ((uint16_t)w[7] >> 8) == TILT_MARK; }
int ql_is_twist(const int16_t *w) { return ((uint16_t)w[7] >> 8) == TWIST_MARK; }
int ql_is_esc(const int16_t *w) { return ql_is_tilt(w) || ql_is_twist(w); }       /* either: this file's code */

/* ---- parameters per synth / drum slot ---- */
#define TLD 0,500,0,-1,-1
static const short tl_defaults[TL_PARAMS] = { 130, 0, 0, 0, 0, 130, 0, 0, 0, TL_DEFAULT_DIV, TLD, TLD, TLD, TLD, TLD };
#undef TLD
static short tlp[2][8][TL_PARAMS];
static uint8_t tl_have[2][8], tl_kindof[2][8];               /* kind of the stored values: 0 tilt, 1 twist */
#ifndef OP1_HOST
#define TL_DIM_ALL(r) ((void (*)(void *))0x01A2357A)(r)              /* Raster::dim_all: darkens what is drawn (opus_page_dim) */
#define TL_SLOT(pos)  (*(volatile int *)((pos) ? 0xFF8016D8 : 0xFF8016D4) & 7)
#define TL_TMODE()    (*(volatile int32_t *)0xFF802960)            /* tape: 0 stop, 1 rec, 2 play, 3 wind */
#else
extern int host_tl_slot, host_tl_tmode;
void host_dim_all(void *r);
#define TL_DIM_ALL(r) host_dim_all(r)
#define TL_SLOT(pos)  ((void)(pos), host_tl_slot)
#define TL_TMODE()    (host_tl_tmode)
#endif
static int tl_kind(int pos) { return ql_is_twist(PAGE_WORDS(pos & 1)); }   /* the current slot's LFO */
static short *tl_par(int pos, int slot)                          /* (TWIST's defaults are TILT's) */
{
    pos &= 1; slot &= 7;
    const int k = slot == TL_SLOT(pos) ? tl_kind(pos) : tl_kindof[pos][slot];
    if (!tl_have[pos][slot] || tl_kindof[pos][slot] != k) {     /* none yet, or the other kind's: defaults */
        for (int i = 0; i < TL_PARAMS; i++) tlp[pos][slot][i] = tl_defaults[i];
        tl_have[pos][slot] = 1; tl_kindof[pos][slot] = (uint8_t)k;
    }
    return tlp[pos][slot];
}
static short *tl_cur(int pos) { return tl_par(pos, TL_SLOT(pos)); }
static __attribute__((unused)) void tl_sanitize(short *p, int k)                                 /* ranges as tilt.c's edits keep them */
{
    p[TL_SPEED] = (short)tl_clamp(p[TL_SPEED], 0, 200); p[TL_MOD_RATE] = (short)tl_clamp(p[TL_MOD_RATE], 0, 200);
    const int lo = k ? 0 : -1000;                                /* twist: random / fold 0..1000 */
    p[TL_TILT] = (short)tl_clamp(p[TL_TILT], lo, 1000); p[TL_ROTATE] = (short)tl_clamp(p[TL_ROTATE], lo, 1000);
    p[TL_TDEPTH] = (short)tl_clamp(p[TL_TDEPTH], 0, 1000); p[TL_RDEPTH] = (short)tl_clamp(p[TL_RDEPTH], 0, 1000);
    p[TL_MOD_SOURCE] = (short)tl_clamp(p[TL_MOD_SOURCE], 0, 4); p[TL_MOD_MODE] = (short)(p[TL_MOD_MODE] == 1);
    p[TL_SYNC_PARAM] = (short)(p[TL_SYNC_PARAM] == 1); p[TL_DIV_PARAM] = (short)tl_clamp(p[TL_DIV_PARAM], 0, TL_DIV_COUNT - 1);
    for (int i = 0; i < TL_COUNT; i++) {
        short *q = p + tl_param(i, 0);
        q[TL_WAVE] = (short)tl_clamp(q[TL_WAVE], 0, 4); q[TL_DEPTH] = (short)tl_clamp(q[TL_DEPTH], 0, 1000);
        q[TL_ENV] = (short)(q[TL_ENV] != 0); q[TL_TARGET] = (short)tl_clamp(q[TL_TARGET], -1, 3); q[TL_FX] = (short)tl_clamp(q[TL_FX], -1, 3);
    }
}

#ifndef OP1_HOST
/* the patch JSON "op1r_lfo" = { "type": "tilt", "v": [35] } (as screens/fxshiftx.c's "op1r_fx") */
#define TJ_KEY      ((void *(*)(void *, const char *))0x019BFEB4)
#define TJ_CGET     ((const void *(*)(const void *, const char *))0x019BEB70)
#define TJ_IDX      ((void *(*)(void *, unsigned))0x019BFAF8)
#define TJ_SIZE     ((unsigned (*)(const void *))0x019BE8D8)
#define TJ_ASSIGN   ((void *(*)(void *, const void *))0x019BDDC0)
#define TJ_FROM_INT ((void *(*)(void *, int))0x019BD890)
#define TJ_FROM_STR ((void *(*)(void *, const char *))0x019BDC4C)
#define TJ_DTOR     ((void (*)(void *, int))0x019BDD18)
#define TJ_PATCH(drum, slot) ((void *)(((drum) ? 0x01DDD9A8 : 0x01DDD7E8) + ((slot) & 7) * 0x38))
static uint8_t tj_type(const void *v) { return ((const uint8_t *)v)[8]; }
int op1_patch_wait(void);                                        /* patchjob.c */
void tl_save(int pos, int slot)                                  /* KeyHandler: into the live patch (dispatcher.c then marks it changed) */
{
    op1_patch_wait();
    void *json = (uint8_t *)TJ_PATCH(pos & 1, slot) + 4, *o = TJ_KEY(json, "op1r_lfo");
    const short *p = tl_par(pos, slot);
    uint32_t tmp[4];
    TJ_FROM_STR(tmp, tl_kindof[pos & 1][slot & 7] ? "twist" : "tilt"); TJ_ASSIGN(TJ_KEY(o, "type"), tmp); TJ_DTOR(tmp, 2);
    void *a = TJ_KEY(o, "v");
    for (unsigned k = 0; k < TL_PARAMS; k++) { TJ_FROM_INT(tmp, p[k]); TJ_ASSIGN(TJ_IDX(a, k), tmp); TJ_DTOR(tmp, 2); }
}
void tl_slot_loaded(int drum, int slot, const void *op)          /* drumplus/dp_core.c dp_keep_op1r: a patch parsed into a slot */
{
    short *p = tlp[drum & 1][slot & 7];
    tl_have[drum & 1][slot & 7] = 0;                             /* none: defaults on first use */
    if (!op || tj_type(op) != 7) return;
    const void *t = TJ_CGET(op, "type"), *a = TJ_CGET(op, "v");
    if (!t || tj_type(t) != 4 || !a || tj_type(a) != 6 || TJ_SIZE(a) != TL_PARAMS) return;
    const char *s = *(const char *const *)t;
    int k;
    if (s && s[0] == 't' && s[1] == 'i' && s[2] == 'l' && s[3] == 't' && !s[4]) k = 0;
    else if (s && s[0] == 't' && s[1] == 'w' && s[2] == 'i' && s[3] == 's' && s[4] == 't' && !s[5]) k = 1;
    else return;
    for (unsigned k = 0; k < TL_PARAMS; k++) {
        const void *v = TJ_IDX((void *)a, k);
        if (tj_type(v) != 1 && tj_type(v) != 2) return;
        p[k] = (short)*(const int32_t *)v;
    }
    tl_sanitize(p, k);
    tl_have[drum & 1][slot & 7] = 1; tl_kindof[drum & 1][slot & 7] = (uint8_t)k;
}
#endif

/* ---- runtime per synth / drum (the current slot's sound) ---- */
typedef struct {
    struct tl_state osc;
    struct tw_state tw;                                         /* TWIST's (one of the two runs, by tl_kind) */
    uint32_t cyc; uint64_t tq; uint8_t playing, slot, init, kind;
    int32_t sum[3][4]; uint8_t mask[3];                           /* knob / env / fx sums per target, as tilt.c's routes */
} tl_rt;
static tl_rt tlr[2];
static const short *tl_out(const tl_rt *s) { return s->kind ? s->tw.out : s->osc.out; }
static int tl_ready(const tl_rt *s) { return s->kind ? (int)s->tw.ready : (int)s->osc.ready; }
static unsigned tl_ticks(const tl_rt *s) { return s->kind ? s->tw.ticks : s->osc.ticks; }
static void tl_routes(tl_rt *s, const short *p)
{
    for (int g = 0; g < 3; g++) { s->mask[g] = 0; for (int j = 0; j < 4; j++) s->sum[g][j] = 0; }
    for (int i = 0; i < TL_COUNT; i++) {
        const int b = tl_param(i, 0), g = p[b + TL_ENV] != 0, t = p[b + TL_TARGET], f = p[b + TL_FX];
        if ((unsigned)t >= 4 && (unsigned)f >= 4) continue;
        const int d = tl_scale_depth(tl_out(s)[i], p[b + TL_DEPTH]);
        if ((unsigned)t < 4) { s->mask[g] |= (uint8_t)(1 << t); s->sum[g][t] += d; }
        if ((unsigned)f < 4) { s->mask[2] |= (uint8_t)(1 << f); s->sum[2][f] += d; }
    }
}
/* once per audio block by elapsed time (any voice / pass / the page while audio is idle): the blocks since the last
 * tick as the engine's stride; the tempo clock (96 ticks a quarter) from the metronome rate, restarted at tape play */
static void tl_advance(int pos)
{
    tl_rt *s = &tlr[pos & 1];
    const short *p = tl_cur(pos);
    const uint32_t now = READ_CYCLES(), slot = (uint32_t)TL_SLOT(pos);
    const int kind = tl_kind(pos);
    if (!s->init || s->slot != slot || s->kind != kind) {        /* another sound / LFO: the engine starts again */
        for (unsigned k = 0; k < sizeof s->osc; k++) ((uint8_t *)&s->osc)[k] = 0;
        for (unsigned k = 0; k < sizeof s->tw; k++) ((uint8_t *)&s->tw)[k] = 0;
        s->tw.seed = 0x74776973u ^ ((uint32_t)(pos & 1) << 20) ^ (slot * 0x9e3779b9u);   /* (twist.c: per instrument / slot) */
        s->slot = (uint8_t)slot; s->init = 1; s->cyc = now; s->kind = (uint8_t)kind;
    } else {
        const uint32_t d = now - s->cyc;
        if (tl_ready(s) && d < cpb - cpb / 4) return;
    }
    unsigned n = 1;
    if (tl_ready(s)) { const uint32_t d = now - s->cyc; n = (d + cpb / 2) / cpb; if (n < 1) n = 1; if (n > 16) n = 16; }
    s->cyc = now;
    const uint64_t per = (uint64_t)TEMPO_RATE() * 6u;             /* ticks per block, Q32 (rate: 8 cycles a beat per 2 blocks) */
    const int32_t tm = TL_TMODE(), play = tm == 1 || tm == 2;
    if (play && !s->playing) s->tq = 0;                          /* play / record starts: the phases from the start */
    s->playing = (uint8_t)play;
    s->tq += per * n;
    if (p[TL_SYNC_PARAM] == 1) {
        const unsigned nd = tl_div_ticks(tl_division(p));
        struct tl_clock c;
        c.ticks = (unsigned)(s->tq >> 32); c.frac = (unsigned)(s->tq >> 16) & 65535u; c.playing = play;
        c.phase = (unsigned)((s->tq % ((uint64_t)nd << 32)) / nd);
        c.step = (unsigned)(per / nd);
        if (kind) { struct tw_clock cw = { c.phase, c.step, c.ticks, c.frac, c.playing }; tw_tick_clock_stride(&s->tw, p, &cw, n); }
        else tl_tick_clock_stride(&s->osc, p, &c, n);
    } else if (kind) tw_tick_clock_stride(&s->tw, p, 0, n);
    else tl_tick_clock_stride(&s->osc, p, 0, n);
    tl_routes(s, p);
}
/* the passes (as quadlfo.c): synth 0 knobs, 1 envelope, 2 FX; drums 3 knobs, 4 envelope, 5 FX */
static int tl_apply(int pos, int pass)
{
    tl_rt *s = &tlr[pos & 1];
    tl_advance(pos);
    const int g = pass >= 3 ? pass - 3 : pass;
    int applied = 0;
    for (int j = 0; j < 4; j++) if (s->mask[g] & (1 << j)) {
        int16_t mod = (int16_t)tl_clamp(s->sum[g][j], -32768, 32767);
        if (pass == 0) KNOB_RANGE_SYNTH(j, &mod, SYNTH_ENGINE(), STAGE_PARAMS);
        else if (pass == 1) ENV_MOD(j, &mod, STAGE_PARAMS);
        else if (pass == 2) { FX_KNOB_MOD(&mod, FX_RANGE(SYNTH_FX_TYPE(), j), FX_PARAM(j)); ql_p1_note(0, j); }
        else if (pass == 3) KNOB_RANGE_DRUM(j, &mod, DRUM_ENGINE(), STAGE_PARAMS);
        else if (pass == 4) FX_KNOB_MOD(&mod, DRUM_ENV_RANGE(j), FX_PARAM(j));
        else { FX_KNOB_MOD(&mod, FX_RANGE(DRUM_FX_TYPE(), j), FX_PARAM(j)); ql_p1_note(1, j); }
        applied = 1;
    }
    return applied;
}

/* ---- controls (KeyHandler, via dispatcher.c): 1 = a parameter changed (dispatcher saves it) ---- */
typedef struct { uint8_t page, tilt_depth, rotate_depth; } tl_focus;
static tl_focus tlf[2][8];                                      /* UI only, not saved (as tilt.c's) */
static struct { int tag, dir; unsigned burst; uint32_t at; } tl_gest;
static int tl_accel(int tag, int st)                             /* tilt.c's acceleration: x2 / x4 / x8 after 3 / 6 / 10 quick detents */
{
    const int dir = st < 0 ? -1 : 1, mag = st < 0 ? -st : st;
    const uint32_t now = READ_CYCLES();
    if (!tl_gest.burst || tl_gest.tag != tag || tl_gest.dir != dir || now - tl_gest.at > 48000000u) { tl_gest.tag = tag; tl_gest.dir = dir; tl_gest.burst = 0; }
    tl_gest.at = now;                                            /* (120 ms at 400 MHz) */
    tl_gest.burst = (unsigned)tl_clamp((int)tl_gest.burst + mag, 0, 16);
    return st * (tl_gest.burst >= 10 ? 8 : tl_gest.burst >= 6 ? 4 : tl_gest.burst >= 3 ? 2 : 1);
}
static void tl_page_step(tl_focus *f, int steps)
{
    int pg = ((int)f->page + steps) % 6;
    f->page = (uint8_t)(pg < 0 ? pg + 6 : pg);
    if (!f->page) { f->tilt_depth = 0; f->rotate_depth = 0; }
}
int tl_turn(int pos, int knob, int delta, int shift)
{
    const int st = ql_steps(knob, delta), slot = TL_SLOT(pos);
    if (!st || knob < 0 || knob > 3) return 0;
    tl_focus *f = &tlf[pos & 1][slot];
    short *p = tl_par(pos, slot);
    if (shift) { tl_gest.burst = 0; tl_page_step(f, st); return 0; }   /* Shift + turn: the page (TILT, A .. E) */
    int idx, lo = 0, hi = 1000, scale = 1, numeric = 1, d = st;
    if (!f->page) {
        if (knob == 0) {
            if (p[TL_SYNC_PARAM] == 1) { p[TL_DIV_PARAM] = (short)tl_clamp(tl_division(p) - st, 0, TL_DIV_COUNT - 1); return 1; }
            idx = TL_SPEED; hi = 200; scale = -1;
        } else if (knob == 1) { idx = f->tilt_depth ? TL_TDEPTH : TL_TILT; lo = f->tilt_depth || tl_kind(pos) ? 0 : -1000; scale = 10; }   /* twist: random */
        else if (knob == 2) { idx = f->rotate_depth ? TL_RDEPTH : TL_ROTATE; lo = f->rotate_depth || tl_kind(pos) ? 0 : -1000; scale = 10; }   /* twist: fold */
        else if (p[TL_MOD_MODE] == 1) { idx = TL_MOD_SOURCE; hi = 4; numeric = 0; }
        else { idx = TL_MOD_RATE; hi = 200; scale = -1; }
    } else {
        const int b = tl_param(f->page - 1, 0);
        if (knob == 0) { idx = b + TL_WAVE; hi = 4; numeric = 0; }
        else if (knob == 1) { idx = b + TL_DEPTH; scale = 10; }
        else { idx = b + (knob == 2 ? TL_TARGET : TL_FX); lo = -1; hi = 3; numeric = 0; }
    }
    if (numeric) d = tl_accel(((pos & 1) << 12) | (slot << 8) | idx, st); else tl_gest.burst = 0;
    const short v = (short)tl_clamp(p[idx] + d * scale, lo, hi);
    if (v == p[idx]) return 0;
    p[idx] = v;
    return 1;
}
int tl_press(int pos, int knob)                                  /* encoder press, blue .. red */
{
    const int slot = TL_SLOT(pos);
    tl_focus *f = &tlf[pos & 1][slot];
    short *p = tl_par(pos, slot);
    tl_gest.burst = 0;
    if (!f->page) {
        if (knob == 0) { p[TL_SYNC_PARAM] = (short)(p[TL_SYNC_PARAM] == 1 ? 0 : 1); return 1; }   /* ms / sync */
        if (knob == 1) f->tilt_depth ^= 1;                       /* tilt / its mod depth */
        if (knob == 2) f->rotate_depth ^= 1;                     /* rotate / its mod depth */
        if (knob == 3) { p[TL_MOD_MODE] = (short)(p[TL_MOD_MODE] == 1 ? 0 : 1); return 1; }   /* mod: own rate / an LFO */
        return 0;
    }
    if (knob != 2) return 0;
    const int i = tl_param(f->page - 1, TL_ENV);                 /* white: the first target inst / env */
    p[i] = (short)!p[i];
    if (p[i] && p[i + TL_TARGET - TL_ENV] > 3) p[i + TL_TARGET - TL_ENV] = -1;
    return 1;
}

/* ======================= screen (GUI thread): tilt.c's page with our lines and stroke font ======================= */
static const uint8_t tl_grey[4] = { 0x6F, 0x71, 0x73, 255 }, tl_off[4] = { 0x40, 0x42, 0x44, 255 }, tl_txt[4] = { 255, 255, 255, 255 };
static const uint8_t tl_grid[4] = { 0x26, 0x26, 0x26, 255 }, tl_grid0[4] = { 0x34, 0x34, 0x34, 255 };
static const uint8_t tl_wave_c[5][4] = { { 0xb8, 0xb8, 0xb8, 255 }, { 0x85, 0x85, 0x85, 255 }, { 0xf2, 0xf2, 0xf2, 255 },
                                         { 0x66, 0x66, 0x66, 255 }, { 0x9e, 0x9e, 0x9e, 255 } };
static short tl_plot[5][289];                                    /* the cached curves' y (Q8), for the dots */
static const char *const tl_waves[] = { "sine", "tri", "square", "up", "down" };
static const char *const tl_letters[] = { "a", "b", "c", "d", "e" };
/* wave_view.h, Q8 */
typedef struct { int left, width, rise, offset; } tl_view;
enum { TL_BACK_Y = 15, TL_FRONT_Y = 71 };
static tl_view tl_wview(int depth, int layers, int mid)
{
    if (depth < 0) { tl_view v = { 24, 288, 4, 0 }; return v; }
    const int base = TL_BACK_Y + depth * (TL_FRONT_Y - TL_BACK_Y) / (layers - 1);
    tl_view v = { 54 - 8 * depth, 255 + 2 * depth, 5, (4 * base - 5 * mid) * 64 }; return v;
}
static int tl_wx(tl_view v, int x) { return v.left * 256 + x * v.width * 8 / 9; }
static int tl_wy(tl_view v, int y) { return y * v.rise / 4 + v.offset; }
#define TQ8(v) ((int32_t)(v) << 2)                                /* Q8 -> Q10 */
static void tl_pline(void *r, int x0, int y0, int x1, int y1, const uint8_t *c)   /* a 1 px line, whole pixels */
{
    qline(r, OP1_Q10(x0) + 0x200, OP1_Q10(y0) + 0x200, OP1_Q10(x1) + 0x200, OP1_Q10(y1) + 0x200, 0x400, c);
}
static void tl_grid_draw(void *r, int layers)
{
    if (!layers) { for (int i = 0; i < 4; i++) tl_pline(r, 24 + i * 96, 7, 24 + i * 96, 70, tl_grid0); return; }
    const tl_view front = tl_wview(layers - 1, layers, 0);
    for (int l = 0; l < layers; l++) { const tl_view v = tl_wview(l, layers, 0); const int y = (v.offset + 128) / 256; tl_pline(r, v.left, y, v.left + v.width, y, tl_grid); }
    for (int i = 0; i <= 8; i++)
        tl_pline(r, 54 + (255 * i + 4) / 8, TL_BACK_Y, front.left + (front.width * i + 4) / 8, TL_FRONT_Y, tl_grid);
}
static void tl_icon(void *r, int x, int y, int icon)            /* parameter_icons.h: 11 x 11 line icons */
{
    static const signed char paths[][35] = {
        {5,0, 8,1, 10,4, 10,6, 8,9, 5,10, 2,9, 0,6, 0,4, 2,1, 5,0, -1, 5,2, 5,5, 8,5, -2},                 /* speed */
        {0,3, 2,1, 4,1, 7,4, 9,4, 10,3, -1, 0,9, 2,6, 4,9, 6,6, 8,9, 10,6, -2},                             /* tilt */
        {10,4, 8,1, 5,0, 2,1, 0,4, 0,6, 2,9, 5,10, 8,9, 10,7, -1, 10,1, 10,4, 7,4, -2},                     /* rotate */
        {0,7, 2,4, 4,7, 6,2, 8,8, 10,5, -2},                                                                 /* mod */
        {0,5, 2,2, 4,2, 6,8, 8,8, 10,5, -2},                                                                 /* wave */
        {5,0, 5,10, -1, 2,3, 5,0, 8,3, -1, 2,7, 5,10, 8,7, -2},                                              /* depth */
        {3,1, 7,1, 9,3, 9,7, 7,9, 3,9, 1,7, 1,3, 3,1, -1, 3,5, 7,5, -1, 5,3, 5,7, -2},                       /* target */
        {0,5, 2,5, 3,2, 5,9, 7,5, 10,5, -2},                                                                 /* fx */
        {0,0, 10,0, 10,10, 0,10, 0,0, -2},                                                                   /* random (+ dots) */
        {0,1, 10,1, -1, 0,9, 2,5, 4,4, 6,6, 8,9, 10,9, -2},                                                  /* fold */
    };
    const signed char *q = paths[icon];
    while (*q != -2) {
        int fx = q[0], fy = q[1]; q += 2;
        while (*q >= 0) { tl_pline(r, x + fx, y + fy, x + q[0], y + q[1], tl_grey); fx = q[0]; fy = q[1]; q += 2; }
        if (*q == -1) q++;
    }
    if (icon == 8) {                                             /* random: five dots */
        static const uint8_t d[5][2] = { { 2, 2 }, { 8, 2 }, { 5, 5 }, { 2, 8 }, { 8, 8 } };
        for (int k = 0; k < 5; k++) qline(r, OP1_Q10(x + d[k][0]), OP1_Q10(y + d[k][1]) + 0x200, OP1_Q10(x + d[k][0] + 1), OP1_Q10(y + d[k][1]) + 0x200, 0x400, tl_grey);
    }
}
/* stock font text objects (lower case; position, size and colour fixed per object, the string set when it changes):
 * labels 0..3, values 4..7, the press options 8..23 (col x 4 + option x 2 + dim), letters 24..28, Shift pages 30..41 */
enum { TT_LAB = 0, TT_VAL = 4, TT_OPT = 8, TT_LET = 24, TT_PG = 30, TT_N = 42 };
static uint32_t tl_tx[TT_N][OP1_TEXT_SIZE / 4];
static char tl_shown[TT_N][16];
static uint8_t tl_made[TT_N];
static void tl_t(void *r, int id, int x, int y, int size, const uint8_t *c, const char *t)
{
    static const int32_t ident[9] = { 1024, 0, 0, 0, 1024, 0, 0, 0, 1024 };
    if (!tl_made[id]) { op1_text_ctor(tl_tx[id], OP1_Q10(x), y, size, c); tl_made[id] = 1; tl_shown[id][0] = 1; }
    int same = 1;
    for (int j = 0; j < 16; j++) { if (tl_shown[id][j] != t[j]) { same = 0; break; } if (!t[j]) break; }
    if (!same) { op1_text_set(tl_tx[id], t); int j = 0; for (; j < 15 && t[j]; j++) tl_shown[id][j] = t[j]; tl_shown[id][j] = 0; }
    op1_text_draw(tl_tx[id], r, ident);
}
static void tl_label(void *r, int col, const char *t, int icon)   /* parameter_icons.h's esc_parameter_label */
{
    const int x = 9 + 80 * col;
    int n = 0; while (t[n]) n++;
    tl_t(r, TT_LAB + col, x, 91, 11, tl_grey, t);
    tl_icon(r, x + n * 8 + 5, 92, icon);
}
static void tl_value(void *r, int col, const char *t) { tl_t(r, TT_VAL + col, 9 + 80 * col, 110, 16, ql_col[col], t); }
static void tl_pair(void *r, int col, const char *a, const char *b, int second, int gap)   /* the press's two options */
{
    tl_t(r, TT_OPT + col * 4 + (second ? 1 : 0), 9 + 80 * col, 133, 10, second ? tl_off : tl_grey, a);
    tl_t(r, TT_OPT + col * 4 + 2 + (second ? 0 : 1), 9 + 80 * col + gap, 133, 10, second ? tl_grey : tl_off, b);
}
static char *tl_num(char *p, int v) { if (v < 0) { *p++ = '-'; v = -v; } if (v >= 10) p = tl_num(p, v / 10); *p++ = (char)('0' + v % 10); *p = 0; return p; }
static char *tl_cat(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
static void tl_period_text(char *t, int idx)
{
    const int ms = tl_period(idx);
    if (ms >= 10000) { char *p = tl_num(t, ms / 1000); *p++ = '.'; p = tl_num(p, (ms % 1000) / 100); tl_cat(p, " kms"); }
    else tl_num(t, ms);
}
static const char *tl_tname(int t) { static const char *const n[] = { "blue", "green", "white", "red" }; return t < 0 || t > 3 ? "off" : n[t]; }
static void tl_div_text(char *t, int i) { t[0] = 0; tl_cat(t, tl_div_name(i)); }   /* "1/16d" */
/* twist.c's bounded RDP: Q8 samples, at most 0.5 px off the curve (fewer strokes) */
static void tw_simplify(const short *y, int segments, unsigned *keep)
{
    unsigned char lo[145], hi[145]; unsigned top = 1;
    for (int i = 0; i < 5; i++) keep[i] = 0;
    keep[0] = 1u; keep[(unsigned)segments >> 5] |= 1u << ((unsigned)segments & 31u);
    lo[0] = 0; hi[0] = (unsigned char)segments;
    while (top) {
        unsigned a = lo[--top], b = hi[top], best = 0; int err = 0;
        for (unsigned i = a + 1; i < b; i++) { int e = ((int)y[i] - y[a]) * (int)(b - a) - ((int)y[b] - y[a]) * (int)(i - a); if (e < 0) e = -e; if (e > err) { err = e; best = i; } }
        if (best && err > 128 * (int)(b - a)) {
            keep[best >> 5] |= 1u << (best & 31u);
            lo[top] = (unsigned char)a; hi[top++] = (unsigned char)best;
            lo[top] = (unsigned char)best; hi[top++] = (unsigned char)b;
        }
    }
}
static void tw_lane(void *r, const short *p, const tl_focus *f, int j, int vrand, int vfold, int speed, unsigned seed)
{
    const int which = f->page ? f->page - 1 : j, mid = f->page ? 37 : 12 + j * 13, amp = f->page ? 29 : 5;
    const tl_view v = tl_wview(f->page ? -1 : j, 5, mid);
    const unsigned cycles = tw_plot_cycles(speed, vrand, which);
    const int sh = f->page || cycles > 6u * 65536u ? 1 : 2, pstep = 1 << sh, seg = 288 >> sh;
    const unsigned step = (unsigned)(((uint64_t)cycles << 16) / (unsigned)seg);
    const int wave = tl_clamp(p[tl_param(which, TL_WAVE)], 0, 4), morph = tw_morph(vrand, which), fold = tw_morph(vfold, which);
    unsigned ph = 0, cyc = 0, keep[5];
    short y[145];
    y[0] = (short)(mid * 256 - (int)tw_sample(ph, cyc, seed, which, wave, morph, fold) * amp * 256 / 32768);
    for (int i = 1; i <= seg; i++) {
        const unsigned old = ph; ph += step; cyc += ph < old;
        y[i] = (short)(mid * 256 - (int)tw_sample(ph, cyc, seed, which, wave, morph, fold) * amp * 256 / 32768);
    }
    if (!f->page) tl_t(r, TT_LET + which, v.left - 15, (tl_wy(v, mid * 256) + 128) / 256 - 5, 9, tl_txt, tl_letters[which]);
    tw_simplify(y, seg, keep);
    int last = 0; tl_plot[which][0] = y[0];
    for (int i = 1; i <= seg; i++) if (keep[(unsigned)i >> 5] & (1u << ((unsigned)i & 31u))) {
        const int x = last * pstep, wd = (i - last) * pstep;
        qline(r, TQ8(tl_wx(v, x)), TQ8(tl_wy(v, y[last])), TQ8(tl_wx(v, i * pstep)), TQ8(tl_wy(v, y[i])), which == 2 ? 0x800 : 0x600, tl_wave_c[which]);
        int fr = (int)y[last] * 65536; const int inc = ((int)y[i] - y[last]) * 65536 / wd;
        for (int px = 1; px < wd; px++) { fr += inc; tl_plot[which][x + px] = (short)(fr / 65536); }
        tl_plot[which][x + wd] = y[i];
        last = i;
    }
}
static void tl_base(void *r, const short *p, const tl_focus *f, int vt, int vr, int speed, int kind, unsigned seed)
{
    const int n = f->page ? 1 : 5;
    char t[24];
    tl_grid_draw(r, f->page ? 0 : 5);
    for (int j = 0; j < n; j++) {
        if (kind) { tw_lane(r, p, f, j, vt, vr, speed, seed); continue; }
        const int which = f->page ? f->page - 1 : j, mid = f->page ? 37 : 12 + j * 13, amp = f->page ? 29 : 5;
        const tl_view v = tl_wview(f->page ? -1 : j, 5, mid);
        unsigned ph = tl_plot_offset(vr, which);
        const unsigned cyc = tl_plot_cycles(speed, vt, which);
        const int sh = f->page || cyc > 6u * 65536u ? 1 : 2, pstep = 1 << sh, seg = 288 >> sh;
        const unsigned step = (unsigned)(((uint64_t)cyc << 16) / (unsigned)seg);
        const int wave = tl_clamp(p[tl_param(which, TL_WAVE)], 0, 4);
        int prev = mid * 256 - (int)tl_wave(ph, wave) * amp * 256 / 32768;
        if (!f->page) tl_t(r, TT_LET + which, v.left - 15, (tl_wy(v, mid * 256) + 128) / 256 - 5, 9, tl_txt, tl_letters[which]);
        tl_plot[which][0] = (short)prev;
        for (int i = 1; i <= seg; i++) {
            ph += step;
            const int y = mid * 256 - (int)tl_wave(ph, wave) * amp * 256 / 32768, x = (i - 1) * pstep;
            qline(r, TQ8(tl_wx(v, x)), TQ8(tl_wy(v, prev)), TQ8(tl_wx(v, x + pstep)), TQ8(tl_wy(v, y)), which == 2 ? 0x800 : 0x600, tl_wave_c[which]);
            for (int px = 1; px <= pstep; px++) tl_plot[which][x + px] = (short)(prev + ((y - prev) * px >> sh));
            prev = y;
        }
    }
    if (!f->page) {
        tl_pair(r, 0, "ms", "sync", p[TL_SYNC_PARAM] == 1, 27);
        tl_label(r, 0, "speed", 0);
        if (p[TL_SYNC_PARAM] == 1) tl_div_text(t, tl_division(p)); else tl_period_text(t, p[TL_SPEED]);
        tl_value(r, 0, t);
        tl_pair(r, 1, kind ? "rnd" : "tilt", "mod", f->tilt_depth, 33);
        tl_pair(r, 2, kind ? "fold" : "rot", "mod", f->rotate_depth, 34);
        tl_pair(r, 3, "ms", "lfo", p[TL_MOD_MODE] == 1, 34);
        tl_label(r, 1, kind ? "rand" : "tilt", kind ? 8 : 1);
        tl_cat(tl_num(t, p[f->tilt_depth ? TL_TDEPTH : TL_TILT] / 10), "%"); tl_value(r, 1, t);
        tl_label(r, 2, kind ? "fold" : "rot", kind ? 9 : 2);
        if (f->rotate_depth || kind) { tl_cat(tl_num(t, p[f->rotate_depth ? TL_RDEPTH : TL_ROTATE] / 10), "%"); tl_value(r, 2, t); }
        else { tl_cat(tl_num(t, p[TL_ROTATE] * 180 / 1000), " deg"); tl_value(r, 2, t); }
        tl_label(r, 3, "mod", 3);
        if (p[TL_MOD_MODE] == 1) tl_cat(tl_cat(t, "lfo "), tl_letters[tl_clamp(p[TL_MOD_SOURCE], 0, 4)]); else tl_period_text(t, p[TL_MOD_RATE]);
        tl_value(r, 3, t);
    } else {
        const int b = tl_param(f->page - 1, 0);
        tl_label(r, 0, "wave", 4); tl_value(r, 0, tl_waves[tl_clamp(p[b + TL_WAVE], 0, 4)]);
        tl_label(r, 1, "depth", 5); tl_cat(tl_num(t, tl_clamp(p[b + TL_DEPTH], 0, 1000) / 10), "%"); tl_value(r, 1, t);
        tl_pair(r, 2, "inst", "env", p[b + TL_ENV] != 0, 34);
        tl_label(r, 2, "target", 6); tl_label(r, 3, "fx", 7);
        tl_value(r, 2, tl_tname(p[b + TL_TARGET])); tl_value(r, 3, tl_tname(p[b + TL_FX]));
    }
}
static void tl_dot(void *r, int32_t x, int32_t y, const uint8_t *c)   /* a dot: two crossing strokes (no zero-length lines) */
{
    qline(r, x - 0x500, y, x + 0x500, y, 0x500, c);
    qline(r, x, y - 0x500, x, y + 0x500, 0x500, c);
}
static void tl_markers(void *r, const short *p, const tl_rt *s, const tl_focus *f)
{
    const int n = f->page ? 1 : 5;
    for (int j = 0; j < n; j++) {
        const int which = f->page ? f->page - 1 : j, b = tl_param(which, 0);
        if ((unsigned)p[b + TL_TARGET] > 3 && (unsigned)p[b + TL_FX] > 3) continue;   /* (no target: no dot, as tilt.c) */
        const int sx = (int)(s->kind ? s->tw.visual_dot[which] : s->osc.visual_dot[which]) * 288 / 256;
        const tl_view v = tl_wview(f->page ? -1 : j, 5, f->page ? 37 : 12 + j * 13);
        tl_dot(r, TQ8(tl_wx(v, sx)), TQ8(tl_wy(v, tl_plot[which][sx])), tl_txt);
    }
}
static uint32_t tl_phash[2], tl_shash[2], tl_plot_tick[2];
static int16_t tl_pt[2], tl_pr[2], tl_ps[2];
static void tl_screen_init(void *scr) { (void)scr; }
static void tl_screen_update(void *scr, int dt)
{
    const int pos = PAGE_POS(scr) & 1, slot = TL_SLOT(pos);
    const short *p = tl_par(pos, slot);
    tl_rt *s = &tlr[pos];
    const tl_focus *f = &tlf[pos][slot];
    if (!LFO_ON(pos) || READ_CYCLES() - s->cyc > 4 * cpb) tl_advance(pos);   /* audio idle (or the LFO off): the page moves on */
    uint32_t ph = 2166136261u;
    for (int i = 0; i < TL_PARAMS; i++) ph = (ph ^ (uint16_t)p[i]) * 16777619u;
    const int kind = tl_kind(pos), rdy = tl_ready(s) && s->kind == kind;
    if (ph != tl_phash[pos] || tl_ticks(s) - tl_plot_tick[pos] >= 64u) {   /* the curves: edits at once, else ~10.8 Hz */
        tl_phash[pos] = ph; tl_plot_tick[pos] = tl_ticks(s);
        tl_pt[pos] = (int16_t)(rdy ? (kind ? s->tw.visual_random : s->osc.visual_tilt) : tl_clamp(p[TL_TILT], kind ? 0 : -1000, 1000));
        tl_pr[pos] = (int16_t)(rdy ? (kind ? s->tw.visual_fold : s->osc.visual_rotate) : tl_clamp(p[TL_ROTATE], kind ? 0 : -1000, 1000));
        tl_ps[pos] = (int16_t)(p[TL_SYNC_PARAM] == 1 && rdy ? (kind ? tw_rate_index(s->tw.last_base) : tl_rate_index(s->osc.last_base))
                                                             : tl_clamp(p[TL_SPEED], 0, 200));
    }
    const int vt = tl_pt[pos], vr = tl_pr[pos], sp = tl_ps[pos];
    const uint32_t sh = (ph ^ (uint32_t)(vt + 1000) * 97u ^ (uint32_t)(vr + 1000) * 193u ^ (uint32_t)sp * 71u)
                        + f->page * 19u + f->tilt_depth * 11u + f->rotate_depth * 7u + (uint32_t)slot * 1021u + (SHIFT_HELD() ? 0x5A5Au : 0) + (uint32_t)kind * 0x3C3Cu;
    if (sh != tl_shash[pos]) { tl_shash[pos] = sh; op1_screen_static_dirty(scr); }   /* the picture changed: drawn again */
    static const op1_rect_t dyn[1] = { { 14, 2, 316, 82 } };     /* the dots move over the plot */
    op1_screen_regions(scr, dyn, 1);
    void *r = op1_raster();
    if (op1_screen_static(scr)) {
        op1_screen_draw(scr, dt);
        tl_base(r, p, f, vt, vr, sp, kind, s->tw.seed);
        if (SHIFT_HELD()) {                                      /* Shift: the page dimmed, its pages TILT A B C D E (selected: white) */
            TL_DIM_ALL(r);
            const char *const pg[6] = { kind ? "twist" : "tilt", "a", "b", "c", "d", "e" };
            static const int x[6] = { 12, 88, 130, 172, 214, 256 };
            for (int i = 0; i < 6; i++) tl_t(r, TT_PG + 2 * i + (i != f->page), x[i], 58, 18, i == f->page ? tl_txt : tl_grey, pg[i]);
        }
        op1_screen_static_done(scr);
    }
    if (!SHIFT_HELD()) tl_markers(r, p, s, f);
}
const op1_screen_t SCREEN_tiltlfo = { tl_screen_init, tl_screen_update };
