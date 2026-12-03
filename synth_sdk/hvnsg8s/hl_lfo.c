/* HEAVEN'S GATES (0.15, the LFO): the patterned trance gate as an LFO type (kennel hook point "LFO types",
 * op1_feature_lfo.h), in R246's MIDI LFO class: HVNSG8S in the LFO list (Shift + T4) of a synth or drum sound. It was
 * HEAVENS LFO 0.1; the effect (0.1 .. 0.14) is retired, and this file takes its name (hvnsg8s.knl).
 *   target VOLUME   synth: each voice's envelope (0xFF801D50, 128 Q15 values a call, before pass 0), ramped over the
 *                   call (1.45 ms: the declick); drum: the drum bus (0xFF800BB4, 64 samples, pass 5)
 *   target PITCH    synth: each voice's phase steps (0xFF801950, pass 0) x 2^(semitones / 12); not on drums
 *   targets INST / DRUM 1-4, ENV A-R, FX 1-4: R246's own modulation calls, as quad's (pass 0 / 3 knobs, 1 / 4
 *                   envelope, 2 / 5 FX), the modulation in knob units (32767 = the knob's whole range: R246's calls
 *                   scale by each knob's own LFO scale, so it goes in rescaled to the range, 0.39: see full_total)
 * Time: the feature tick (every 64-sample block, before the metronome) runs the beat clock as the effect 0.14's
 * clock(): SYNC follows it and starts at step 1 when the tape starts (or on MIDI START). A free rate (hl_words.h) runs
 * in steps a second instead; SYNC then runs on its own, still from step 1 at a tape start. KEY gives every synth voice
 * its own pattern from its note; MONO one for all, from every note; SHOT a voice's own, once, then the target is left
 * at its setting (plus the offset). Drums and FX targets have no voices: there KEY and MONO are the same.
 * The page and its controls: hl_screen.c (drawing), hl_press / hl_turn here (KeyHandler thread).
 * The LFO list: at OP1_EV_REGISTER the feature makes sure op1_factory.db has a "hvnsg8s" row in lfo_types and marks
 * it in the core's kennel_owned table, as the core marks the rows it adds for outside LFO types: the core's boot pass
 * (kn_core_rows.h kn_cr_finish) then removes the row once this file is gone.
 * Copyright (C) 2026 the Heaven's Gates authors. GPL-3.0-or-later with the OP-1 firmware permission (see LICENSE and NOTICE). */
#pragma GCC optimize("no-tree-loop-distribute-patterns")          /* the core exports no memcpy / memset */
#include "op1_feature.h"
#include "op1_feature_lfo.h"
#include "hg_model.h"
#include "hl_words.h"
#include "hl_lfo.h"
#include "hl_steps.h"
#include "hl_store.h"

#ifndef OP1_HOST
#include "op1_synth.h"                                            /* op1_db_write, op1_db_has */
#include "kennel/kn_core_rows.h"
#define KNOB_RANGE_SYNTH ((void (*)(int, int16_t *, int, void *))0x01A1DFEC)
#define KNOB_RANGE_DRUM  ((void (*)(int, int16_t *, int, void *))0x01A1E57C)
#define FX_KNOB_MOD      ((void (*)(int16_t *, const int16_t *, int16_t *))0x01A1DE68)   /* (&mod, range, &param) */
#define ENV_MOD          ((void (*)(int, int16_t *, void *))0x019F69B0)
#define FX_RANGE(type, k) ((const int16_t *)(0x01DE5C50 + (type) * 0x30 + (k) * 6))
#define DRUM_ENV_RANGE(k) ((const int16_t *)(0x01DE56C8 + (k) * 6))
#define ENG_ROW(e, k)    ((const int16_t *)(0x01DE5890 + (e) * 0x40 + (k) * 8))   /* {min, max, scale, mode} (kn_midi.c) */
#define ENV_ROW(k)       ((const int16_t *)(0x01DE5710 + (k) * 6))                /* {min, max, scale} (randomiser's rn_fw.c) */
#define STAGE            ((int16_t *)0xFF801724)                  /* the pass's stage words (engine, envelope or FX) */
#define SYNTH_SLOT()     (*(volatile int *)0xFF8016D4 & 7)
#define DRUM_SLOT()      (*(volatile int *)0xFF8016D8 & 7)
#define SYNTH_ENGINE()   (((const int *)0xFF8016E4)[SYNTH_SLOT()])
#define DRUM_ENGINE()    (((const int *)0xFF801704)[DRUM_SLOT()])
#define SYNTH_FX_TYPE()  (((const int *)0xFF801734)[SYNTH_SLOT()])
#define DRUM_FX_TYPE()   (((const int *)0xFF801754)[DRUM_SLOT()])
#define SYNTH_LFO_OBJ    ((void *const *)0x01AAAD6C)              /* [6] per-voice synth LFO objects */
#define LFO_WORDS(pos)   ((const int16_t *)(((pos) ? 0xFF801644 : 0xFF8014C4) + ((pos) ? DRUM_SLOT() : SYNTH_SLOT()) * 16))
#define LFO_ON(pos)      (((volatile uint8_t *)((pos) ? 0x01AAAC38 : 0x01AAAC28))[(pos) ? (*(volatile int *)0x01AAAC10 & 7) \
                                                                                        : SYNTH_SLOT()])
#define ENV_BUF          ((int16_t *)0xFF801D50)                  /* the voice's envelope, 128 Q15 (before pass 0) */
#define PITCH_BUF        ((int32_t *)0xFF801950)                  /* the voice's phase steps, 128 (88.2 kHz) */
#define MIX_BUS          ((int16_t *)0xFF800BB4)                  /* the instrument bus, 64 samples (passes 2 / 5) */
#define TAPE_MODE        (*(const volatile int32_t *)0xFF802960)  /* R246 TapeController: 0 stop, 1 rec, 2 play, 3 wind */
#define DB_FACTORY()     (((void *(*)(void))0x0196DD38)())         /* content/op1_factory.db */
/* the other pages' view of the LFO (0.21, post_view): R246's snapshot, its words and the synth page */
#define SNAP_W           ((volatile int16_t *)0xFF8010B8)          /* 8 words as modulated */
#define SNAP_I           ((volatile int32_t *)0xFF8010C8)          /* slot, type (engine / FX), pass */
#define SNAP_FRESH       (*(volatile uint8_t *)0xFF8010D4)         /* 1: posted, the screen hasn't taken it */
#define SYNTH_PAGE()     (*(volatile int *)0x01B4EE88)             /* T1 .. T4: 0 engine, 1 envelope, 2 FX, 3 LFO */
#define SYNTH_WORDS()    ((const volatile int16_t *)(0xFF8013C4 + SYNTH_SLOT() * 16))
#define ENV_WORDS()      ((const volatile int16_t *)(0x01B60EF0 + SYNTH_SLOT() * 16))
#define FX_WORDS(pos)    ((const volatile int16_t *)((pos) ? 0xFF8015C4 + DRUM_SLOT() * 16 : 0xFF801444 + SYNTH_SLOT() * 16))
#define VIEW_POS()       (*(volatile int *)0x01DE4C40 == 1)        /* the mode on screen: 0 synth, 1 drum (as the page) */
#define VIEW_SLOT(pos)   ((pos) ? DRUM_SLOT() : SYNTH_SLOT())
#define CUR_SLOT(pos)    ((pos) ? DRUM_SLOT() : SYNTH_SLOT())
#define SLOT_WORDS(pos, s) ((const int16_t *)(((pos) ? 0xFF801644 : 0xFF8014C4) + ((s) & 7) * 16))   /* a sound key's (0.27) */
static inline uint32_t rnd_now(void) { uint32_t c; __asm__ volatile ("%0 = CYCLES;" : "=d"(c)); return c; }
#define PATCH_OBJ(pos, slot) ((void *)(((pos) ? 0x01DDD9A8 : 0x01DDD7E8) + ((slot) & 7) * 0x38))   /* a sound key's patch */
#define PATCH_SET_LFO ((void (*)(void *, const int16_t *))0x019FF734)                             /* (as the core's turn) */
#define SAVE_LFO(pos, w) PATCH_SET_LFO(PATCH_OBJ(pos, CUR_SLOT(pos)), w)  /* words a hold changed, into the sound */
#define CUR_SCREEN() (*(volatile int32_t *)0x018B65C8)
#else                                                             /* host tests: test/lfo_test.c */
void host_knob_range_synth(int, int16_t *, int, void *);
void host_knob_range_drum(int, int16_t *, int, void *);
void host_fx_knob_mod(int16_t *, const int16_t *, int16_t *);
void host_env_mod(int, int16_t *, void *);
extern int16_t host_stage[8], host_env[128], host_bus[64], host_range[3], host_eng_range[4], host_env_range[3];
extern int32_t host_pitch[128];
extern void *host_lfo_obj[6];
extern uint8_t host_lfo_on[2];
extern volatile int32_t host_tape_mode;
extern uint32_t host_rnd;
#define KNOB_RANGE_SYNTH host_knob_range_synth
#define KNOB_RANGE_DRUM  host_knob_range_drum
#define FX_KNOB_MOD      host_fx_knob_mod
#define ENV_MOD          host_env_mod
#define FX_RANGE(type, k) ((void)(type), (void)(k), (const int16_t *)host_range)
#define DRUM_ENV_RANGE(k) ((void)(k), (const int16_t *)host_range)
#define ENG_ROW(e, k)    ((void)(e), (void)(k), (const int16_t *)host_eng_range)
#define ENV_ROW(k)       ((void)(k), (const int16_t *)host_env_range)
#define STAGE            host_stage
#define SYNTH_ENGINE()   14
#define DRUM_ENGINE()    3
#define SYNTH_FX_TYPE()  5
#define DRUM_FX_TYPE()   5
#define SYNTH_LFO_OBJ    ((void *const *)host_lfo_obj)
#define LFO_WORDS(pos)   ((const int16_t *)host_lfo_words[(pos) & 1])
#define LFO_ON(pos)      (host_lfo_on[(pos) & 1])
#define ENV_BUF          host_env
#define PITCH_BUF        host_pitch
#define MIX_BUS          host_bus
#define TAPE_MODE        host_tape_mode
extern int16_t host_snap_w[8], host_words[3][8];                  /* the snapshot; synth knobs, envelope, FX words */
extern int32_t host_snap_i[3];
extern uint8_t host_snap_fresh;
extern int host_synth_page;
#define SNAP_W           host_snap_w
#define SNAP_I           host_snap_i
#define SNAP_FRESH       host_snap_fresh
#define SYNTH_PAGE()     host_synth_page
#define SYNTH_WORDS()    ((const int16_t *)host_words[0])
#define ENV_WORDS()      ((const int16_t *)host_words[1])
#define FX_WORDS(pos)    ((void)(pos), (const int16_t *)host_words[2])
#define VIEW_POS()       (host_pos)
#define VIEW_SLOT(pos)   ((pos) ? 5 : 3)
#define CUR_SLOT(pos)    ((pos) ? 5 : 3)
extern int host_saves, host_screen;
#define SAVE_LFO(pos, w) ((void)(pos), (void)(w), host_saves++)
#define CUR_SCREEN() host_screen
extern int16_t host_slot_words[2][8][8];
#define SLOT_WORDS(pos, s) ((s) == CUR_SLOT(pos) ? (const int16_t *)host_lfo_words[(pos) & 1] : (const int16_t *)host_slot_words[(pos) & 1][(s) & 7])
static inline uint32_t rnd_now(void) { return host_rnd++; }
#endif

hl_ui_t hl_ui[2];
volatile uint8_t hl_page[2];
volatile int32_t hl_page_screen;
volatile uint32_t hl_page_drawn;
volatile uint8_t hl_latch;
static volatile uint8_t tap_down, tap_used, tap_pos;          /* the Shift key, for the latch */
static volatile uint32_t tap_t0;

/* ---- the words, decoded once per change (audio thread), with the rolls and the cycles they give ---- */
typedef struct {
    int16_t w[8];
    uint8_t ok, rok;
    hl_cfg c;
    hg_rolls r;
    uint8_t rseed[4];
    hg_cycles cyc[2];                                             /* the cycles last built (destination 1, 2), for: */
    uint32_t cbits[2];
    uint8_t clen[2], cswing[2], cok2[2];
    int8_t crot[2];
    hg_rolls er;                                                  /* steps (0.27): the rolls with the periods' own */
    const hl_steps *ep;                                           /* shapes and widths, built for set ep at ever */
    uint8_t ernd, eok;
    uint16_t ever;
    uint32_t gen;                                                 /* + 1 at every read of the words (for gm) */
    struct {                                                      /* gate_at's last answer per destination, this block */
        uint8_t ok, grate, pass;
        uint16_t ver;
        uint32_t calls, gen;
        const hl_steps *st;
        int32_t bp, dbp, gn, full, q;
        int src;
    } gm[2];
} hl_cache;
static hl_cache cache[2];
static inline hl_cache *cache_of(int pos) { return (pos & 1) ? &cache[1] : &cache[0]; }   /* no 32-bit multiply */
static const hl_cfg *cfg_of(int pos, const int16_t *w)
{
    hl_cache *k = cache_of(pos);
    int same = k->ok;
    for (int i = 0; same && i < 8; i++) same = k->w[i] == w[i];
    if (!same) {
        for (int i = 0; i < 8; i++) k->w[i] = w[i];
        hl_read(&k->c, k->w);
        k->ok = 1;
        k->eok = 0;
        k->gen++;
        int sd = k->rok;
        for (int i = 0; sd && i < 4; i++) sd = k->rseed[i] == k->c.seed[i];
        if (!sd) { hl_rolls(&k->r, k->c.seed); for (int i = 0; i < 4; i++) k->rseed[i] = k->c.seed[i]; k->rok = 1; }
    }
    return &k->c;
}

/* the steps of the sound's PATTERN place (0.30: shared by every sound; 0: a named pattern as it is), and the rolls the
 * gate takes with them: the periods' own shapes and widths over the rolls and knobs */
static const hl_steps *steps_of(int pos)
{
    const hl_cache *k = cache_of(pos);
    return hl_store_get(hl_place_of(k->c.g.pat));
}
static const hg_rolls *rolls_of(int pos, const hl_steps *st, uint8_t *rnd)
{
    hl_cache *k = cache_of(pos);
    if (!st) { *rnd = k->c.g.rnd; return &k->r; }
    if (!k->eok || k->ep != st || k->ever != st->ver) {
        hl_steps_rolls(&k->er, &k->ernd, &k->c.g, &k->r, st);
        k->ep = st; k->ever = st->ver; k->eok = 1;
    }
    *rnd = k->ernd;
    return &k->er;
}

/* ---- time ---- */
/* the beat clock, as Heaven's Gates 0.14's clock() for the synth and drum positions (the tick runs before the
 * metronome's render): bp = Q16 beats (0..HG_BEATS_Q) at this block's start, dbp its advance a block */
static struct { int32_t nx, beat, bp, dbp; uint8_t mov, run, play; volatile uint8_t start; uint32_t calls; } clk = { -1, 0, 0, 0x5555, 0, 0xFF, 0, 0, 0 };
static void clock(const op1_beat_t *c)
{
    int32_t len = c->len, p, step;
    const int moving = len >= (256 << 14) && c->step > 0 && c->step <= 0x400000 && c->next >= 0 && c->next <= len;
    if (len < (256 << 14)) len = 22050 << 14;
    const int32_t m = TAPE_MODE;
    const uint8_t run = (uint8_t)(m == 1 || m == 2);
    const int play = (run && clk.run == 0) || clk.start;          /* the tape starts (0xFF: the first block), or MIDI START */
    clk.run = run; clk.start = 0; clk.play = (uint8_t)play;
    int jumped = 0;
    if (moving) {
        p = c->next; step = c->step;
        jumped = !clk.mov || p != clk.nx;
        if (p == 0) { p = len; clk.beat = (clk.beat + 1) % HG_BEATS; }
    } else { p = clk.nx < 0 || clk.nx > len ? len : clk.nx; step = 0x100000; }
    const int32_t ago = len - p;
    const int at_beat = moving && ago >= 0 && ago <= step;
    int restart = jumped && at_beat;
    if (play) { restart = 1; if (!at_beat) p = len; }
    clk.mov = (uint8_t)moving;
    if (restart) clk.beat = 0;
    int32_t ph = (len - p) / (len >> 16);
    if (ph < 0) ph = 0;
    if (ph > 65535) ph = 65535;
    clk.bp = clk.beat * 65536 + ph;
    clk.dbp = step / (len >> 16);
    int32_t np = p - step;
    if (np < 0) { np += len; clk.beat = (clk.beat + 1) % HG_BEATS; }
    clk.nx = np;
}

/* a running gate: a voice's (KEY, SHOT) or a position's shared one (MONO; drums and FX targets for KEY and SHOT too),
 * and, per consumer, the modulation it gave this block and the volume it last applied */
typedef struct {
    int32_t bp;                                                   /* Q16 beats since its note (free rates: steps) */
    uint32_t fr;                                                  /* the Q24 fraction under bp */
    uint8_t done;                                                 /* SHOT: the pass is over */
    uint32_t stamp;                                               /* the block its m is for */
    int32_t m;                                                    /* the modulation, Q15 */
    uint8_t t;                                                    /* and its target (CUSTOM: the segment's, 0.27) */
    int32_t g;                                                    /* volume: the gain at the end of the last block (Q15) */
} hl_run;
static hl_run rv[6], rs[2], fs[2], use_v[6], use_s[2];            /* the phases (fs: SYNC at a free rate); per consumer */
static hl_run use_v2[6], use_s2[2];                               /* destination 2's consumers (0.18) */
static hl_run rv2[6], rs2[2], fs2[2];                             /* destination 2's own phases, at its RATE 2 (0.20) */
static int32_t dbp_of[2][2];                                      /* [destination][position]: the advance a block, Q16 (beats, or steps if free) */
static volatile uint8_t last_v;                                   /* the voice the page shows (KEY / SHOT) */
static hl_run use_d[2][2];                                        /* [destination][position]: the other pages' view (0.21) */
static void post_view(void);

static void restart(hl_run *r) { r->bp = 0; r->fr = 0; r->done = 0; }
static void advance(hl_run *r, uint32_t d24)                      /* Q24 a block */
{
    r->fr += d24;
    r->bp += (int32_t)(r->fr >> 8); r->fr &= 255;
    while (r->bp >= HG_BEATS_Q) r->bp -= HG_BEATS_Q;
}

/* the gate where a run is: the gate value (Q15, at full amount: the rolls' amounts per cycle) and the pass it is in */
/* the gate for a destination d: its rate (RATE 2 for destination 2, 0.20) turns its run's beats into steps; each
 * destination's cycles are cached apart (they may be in other passes, so other random rotations) */
/* (CUSTOM, 0.27: also the start step of the segment it is in, and the gate at full depth: a segment's own depth) */
/* SYNC and MONO give every consumer of a destination the same run, so the tick, the page, the other pages and each
 * voice asked the same question up to 13 times a block: the last answer is kept, keyed on everything the gate reads
 * (the run's place, the rate, the words' read, the steps and their version, the hold's advance), for this block */
static int32_t gate_at(int pos, const hl_cfg *cf, int32_t bp, int *pass_out, int32_t *q_out, const hl_dest *d, int *src_out, int32_t *full_out)
{
    hl_cache *const k = cache_of(pos);
    const hl_steps *st = steps_of(pos);
    const int len = hl_pat_len(&cf->g, st), sl = d->idx & 1;
    const int32_t dbp = dbp_of[sl][pos & 1];
    const uint16_t ver = st ? st->ver : 0;
    __typeof__(k->gm[0]) *const m = sl ? &k->gm[1] : &k->gm[0];
    hg_cycles *const cy = sl ? &k->cyc[1] : &k->cyc[0];
    if (m->ok && cf == &k->c && m->calls == clk.calls && m->bp == bp && m->grate == d->grate && m->gen == k->gen
        && m->st == st && m->ver == ver && m->dbp == dbp) {
        if (src_out) *src_out = m->src;
        if (full_out) *full_out = m->full;
        if (pass_out) *pass_out = m->pass;
        if (q_out) *q_out = m->q;
        return m->gn;
    }
    int pass; int32_t q;
    hg_where(bp, d->grate, len, &pass, &q);
    const int rot = hg_rotation(&cf->g, &k->r, pass);
    const uint32_t bits = hl_pat_bits(&cf->g, st);
    if (!k->cok2[sl] || bits != k->cbits[sl] || len != k->clen[sl] || rot != k->crot[sl] || cf->g.swing != k->cswing[sl]) {
        hg_cycles_build(cy, bits, len, rot, cf->g.swing);
        k->cbits[sl] = bits; k->clen[sl] = (uint8_t)len; k->crot[sl] = (int8_t)rot; k->cswing[sl] = cf->g.swing; k->cok2[sl] = 1;
    }
    hg_set g = cf->g;
    g.rate = d->grate;
    g.hold = hg_hold_steps(g.rate, dbp);                          /* SAW / WAS: the top held 5 ms, as the effect */
    const hg_rolls *ro = rolls_of(pos, st, &g.rnd);
    int32_t gn;
    const int32_t w = hg_gate(&g, ro, cy, q, &gn);
    const int src = cy->src[hg_cycle_of(cy, q)];
    const int32_t full = g.mode == HG_HOLD ? 32767 : w;
    if (src_out) *src_out = src;
    if (full_out) *full_out = full;
    if (pass_out) *pass_out = pass;
    if (q_out) *q_out = q;
    if (cf == &k->c) {
        m->calls = clk.calls; m->bp = bp; m->grate = d->grate; m->gen = k->gen; m->st = st; m->ver = ver; m->dbp = dbp;
        m->gn = gn; m->full = full; m->q = q; m->pass = (uint8_t)pass; m->src = src;
        m->ok = 1;
    }
    return gn;
}

/* the run a consumer follows: SYNC the clock; MONO the position's; KEY / SHOT the voice's (v < 0: the position's);
 * destination 2 has its own (0.20: it may run at another rate) */
static const hl_run *run_of(int pos, const hl_cfg *cf, int v, int32_t *bp, const hl_dest *d)
{
    hl_run *const vr = d->idx ? rv2 : rv, *const sr = d->idx ? rs2 : rs, *const fr = d->idx ? fs2 : fs;
    if (cf->trig == HL_SYNC && !d->free) { *bp = clk.bp; return 0; }
    if (cf->trig == HL_SYNC) { *bp = fr[pos & 1].bp; return 0; }  /* free: its own run, from step 1 at a tape start */
    const hl_run *r = (cf->trig == HL_MONO || v < 0 || pos) ? &sr[pos & 1] : &vr[v];
    *bp = r->bp;
    return r;
}
/* the modulation (Q15 of the target's reach) for a consumer this block: once a block per consumer. No smoothing (0.15:
 * the shapes make the curves); VOLUME ramps over each block (gain), so a square gate doesn't click there */
static int32_t mod_now(int pos, const hl_cfg *cf, int v, hl_run *u, const hl_dest *d)
{
    if (u->stamp == clk.calls) return u->m;
    u->stamp = clk.calls;
    int32_t bp, full;
    const hl_run *r = run_of(pos, cf, v, &bp, d);
    int pass = 0, src = 0, own;
    int32_t s = gate_at(pos, cf, bp, &pass, 0, d, &src, &full);
    hl_dest sd;                                                   /* the destination in this segment (0.27) */
    hl_seg_dest(cf, steps_of(pos), d->idx, src, &sd, &own);
    if (own) s = full;                                            /* its own depth: not scaled by random depths */
    int32_t m;
    if (sd.target >= HL_OFF) m = 0;
    else if (cf->trig == HL_SHOT && r && (r->done || pass > 0)) {
        if (!r->done) ((hl_run *)r)->done = 1;                    /* one pass played: the gate stops, the offset stays */
        m = (32767 * sd.offset) / hl_range(sd.target);
    } else m = hl_mod_dest(&sd, s);
    u->m = m;
    u->t = sd.target;
    return m;
}

/* the feature tick: every 64-sample block, before the metronome (audio thread) */
static void hl_tick(const op1_beat_t *beat)
{
    clock(beat);
    clk.calls++;
    for (int pos = 0; pos < 2; pos++) {                           /* each position's speed: the tempo, or a free rate */
        const int16_t *w = LFO_WORDS(pos);
        const hl_cfg *cf = hl_match(w) ? cfg_of(pos, w) : 0;
        const uint32_t beat24 = (uint32_t)clk.dbp << 8;
        const uint32_t d24 = cf && cf->free ? hl_free_dq24[cf->rate] : beat24;
        const uint32_t d24b = cf && cf->d2.free ? hl_free_dq24[cf->d2.rate] : beat24;   /* destination 2 (0.20) */
        dbp_of[0][pos] = (int32_t)(d24 >> 8);
        dbp_of[1][pos] = (int32_t)(d24b >> 8);
        if (!pos) for (int v = 0; v < 6; v++) { advance(&rv[v], d24); advance(&rv2[v], d24b); }
        if (clk.play) { restart(&fs[pos]); restart(&fs2[pos]); }
        advance(&rs[pos], d24); advance(&fs[pos], d24);
        advance(&rs2[pos], d24b); advance(&fs2[pos], d24b);
    }
    for (int pos = 0; pos < 2; pos++) {                           /* the page's step */
        const int16_t *w = LFO_WORDS(pos);
        if (!hl_match(w)) continue;
        const hl_cfg *cf = cfg_of(pos, w);
        hl_dest d1, d2;
        hl_dest_get(cf, 0, &d1); hl_dest_get(cf, 1, &d2);
        int32_t bp, q;
        const hl_run *r = run_of(pos, cf, last_v, &bp, &d1);
        int pass;
        gate_at(pos, cf, bp, &pass, &q, &d1, 0, 0);
        hl_ui[pos].step = (uint8_t)hg_step_index(q, cf->g.swing, hl_pat_len(&cf->g, steps_of(pos)));
        hl_ui[pos].pass = (uint8_t)pass;
        hl_ui[pos].q = q;
        hl_ui[pos].still = (uint8_t)(cf->trig == HL_SHOT && r && (r->done || pass > 0));
        r = run_of(pos, cf, last_v, &bp, &d2);                    /* destination 2's playhead, at its own rate (0.20) */
        gate_at(pos, cf, bp, &pass, &q, &d2, 0, 0);
        hl_ui[pos].pass2 = (uint8_t)pass;
        hl_ui[pos].q2 = q;
        hl_ui[pos].still2 = (uint8_t)(cf->trig == HL_SHOT && r && (r->done || pass > 0));
        hl_ui[pos].blocks++;
    }
    post_view();
}
static void hl_midi_start(void) { clk.start = 1; }

/* ---- the targets ---- */
static const uint32_t exp2_tab[65] = {                            /* 2^(i / 64), Q15 (65536 = 2: not a uint16) */
    32768, 33125, 33486, 33850, 34219, 34591, 34968, 35349, 35734, 36123, 36516, 36914, 37316, 37722, 38133, 38548,
    38968, 39392, 39821, 40255, 40693, 41136, 41584, 42037, 42495, 42958, 43425, 43898, 44376, 44859, 45348, 45842,
    46341, 46846, 47356, 47871, 48393, 48920, 49452, 49991, 50535, 51085, 51642, 52204, 52773, 53347, 53928, 54515,
    55109, 55709, 56316, 56929, 57549, 58176, 58809, 59449, 60097, 60751, 61413, 62081, 62757, 63441, 64132, 64830,
    65536 };
static int32_t scale_inc(int32_t inc, uint32_t q)                 /* inc x q / 32768 (q <= 65536), sign kept, saturating */
{
    const int neg = inc < 0;
    const uint32_t u = neg ? (uint32_t)-inc : (uint32_t)inc;
    const uint32_t hi = (u >> 16) * q, lo = ((u & 0xFFFF) * q) >> 15;
    const uint32_t r = hi >= 0x40000000u ? 0x7FFFFFFFu : (hi << 1) + lo;
    const uint32_t s = r > 0x7FFFFFFFu ? 0x7FFFFFFFu : r;
    return neg ? -(int32_t)s : (int32_t)s;
}
/* PITCH: m (Q15 of 24 semitones) -> every phase step x 2^(m x 2 octaves / 32768) */
static void pitch(int32_t *x, int n, int32_t m)
{
    if (!m) return;
    const int32_t oct = m * 4;                                    /* Q16 octaves: 32767 -> 1.99994 (23.999 semitones) */
    const int k = oct >> 16;                                      /* -2 .. 1 */
    const uint32_t f = (uint32_t)oct & 0xFFFF, i = f >> 10, r = f & 1023;
    const uint32_t q = exp2_tab[i] + (((exp2_tab[i + 1] - exp2_tab[i]) * r) >> 10);
    int32_t last_in = 0, last_out = 0;
    for (int j = 0; j < n; j++) {
        if (j == 0 || x[j] != last_in) {
            last_in = x[j];
            int32_t y = scale_inc(x[j], q);
            if (k > 0) y = y > 0x3FFFFFFF ? 0x7FFFFFFF : (y < -0x3FFFFFFF ? -0x7FFFFFFF : y * 2);
            else if (k < 0) y >>= -k;
            last_out = y;
        }
        x[j] = last_out;
    }
}
/* VOLUME: n samples x the gain, ramped from the last block's to this one's (the declick) */
static void gain(int16_t *b, int n, int sh, int32_t m, hl_run *u)
{
    int32_t g1 = 32767 + m;
    g1 = g1 < 0 ? 0 : (g1 > 32767 ? 32767 : g1);
    const int32_t g0 = u->g;
    u->g = g1;
    if (g0 >= 32767 && g1 >= 32767) return;
    const int32_t dg = g1 - g0;                                   /* the ramp added up, not multiplied (exact) */
    int32_t acc = 0;                                              /* (g1 - g0) x i */
    for (int i = 0; i < n; i++) {
        const int16_t g = (int16_t)(g0 + (acc >> sh));           /* 0..32767: a 16 x 16 product, one cycle */
        b[i] = (int16_t)((b[i] * g) >> 15);
        acc += dg;
    }
}
/* the knobs at their whole range (0.39). R246's knob modulation (FX knobs and drum envelopes 0x01A1DE68, engine knobs
 * 0x01A1DFEC / 0x01A1E57C, the envelope 0x019F69B0) adds mod x the knob's scale / 32768 (the third value of its range
 * row {min, max, scale}) and clamps to min .. max: a full modulation moves a knob by its scale, not its range. Where the
 * two differ, 100 % depth missed the top (or got there early): a custom FX's knobs (the filter type's rows) reached
 * only ~37 % (Tim at 0.38, + square at 100 % on WOOF's MIX). So the modulation (knob units, 32767 = the knob's whole
 * range) goes in as m x range / scale, in pieces of at most 32767 (each added and clamped: all go one way, so the same
 * as the whole), at most PIECES of them, and always one (a modulation of 0 is a call too, as before); through R246's
 * own calls, so their special cases (linked knobs) still hold */
#define PIECES 16
static int32_t full_total(int32_t m, const int16_t *row)
{
    const int32_t span = (int32_t)row[1] - row[0], sc = row[2] < 0 ? -row[2] : row[2];
    if (span <= 0 || !sc) return 0;                               /* scale 0: no knob moves it */
    const int32_t t = m * span / sc, cap = 32767 * PIECES;         /* (|m| <= 32768, span < 65536: fits) */
    return t > cap ? cap : (t < -cap ? -cap : t);
}
#define IN_PIECES(total, mod, call) \
    { int32_t r_ = (total); do { const int32_t c_ = r_ > 32767 ? 32767 : (r_ < -32767 ? -32767 : r_); \
        int16_t mod = (int16_t)c_; call; r_ -= c_; } while (r_); }
static void row_full(int32_t m, const int16_t *row, int16_t *p) { IN_PIECES(full_total(m, row), mod, FX_KNOB_MOD(&mod, row, p)) }
static void env_full(int k, int32_t m, int16_t *b) { IN_PIECES(full_total(m, ENV_ROW(k)), mod, ENV_MOD(k, &mod, b)) }
static void eng_full(int drum, int k, int32_t m, int e, int16_t *b)
{
    if (drum) { IN_PIECES(full_total(m, ENG_ROW(e, k)), mod, KNOB_RANGE_DRUM(k, &mod, e, b)) }
    else { IN_PIECES(full_total(m, ENG_ROW(e, k)), mod, KNOB_RANGE_SYNTH(k, &mod, e, b)) }
}
static int voice_of(void *self)
{
    for (int k = 0; k < 6; k++) if (SYNTH_LFO_OBJ[k] == self) return k;
    return -1;
}

/* synth voices: pass 1 envelope, pass 0 engine knobs, volume, pitch; each destination in its own pass (0.18) */
/* CUSTOM (0.27): a segment may have its own target, so the modulation (and with it the target) comes first; a
 * segment that leaves VOLUME takes the gain back up to full over the block */
static int synth_dest(const hl_cfg *cf, int v, int pass, int which)
{
    hl_dest d; hl_dest_get(cf, which, &d);
    const int custom = steps_of(0) != 0;
    if (!custom && d.target >= HL_T_FX0) return 0;                /* the FX pass's (and HL_OFF) */
    hl_run *u = which ? &use_v2[v] : &use_v[v];
    const int32_t m = mod_now(0, cf, v, u, &d);
    const int t = u->t;
    if (custom && pass == 0 && t != HL_T_VOL && u->g < 32767) gain(ENV_BUF, 128, 7, 0, u);
    if (t >= HL_T_FX0) return 0;
    const int env = t >= HL_T_ENV0;
    if (env != (pass == 1)) return 0;
    if (t == HL_T_VOL) gain(ENV_BUF, 128, 7, m, u);
    else if (t == HL_T_PITCH) pitch(PITCH_BUF, 128, m);
    else if (env) env_full(t - HL_T_ENV0, m, STAGE);
    else eng_full(0, t - HL_T_ENG0, m, SYNTH_ENGINE(), STAGE);
    return 1;
}
static int hl_apply_synth(void *self, const int16_t *w, int pass)
{
    post_view();
    if ((pass != 0 && pass != 1) || !LFO_ON(0) || !hl_match(w)) return 0;
    const int v = voice_of(self);
    if (v < 0) return 0;
    const hl_cfg *cf = cfg_of(0, w);
    return synth_dest(cf, v, pass, 0) | synth_dest(cf, v, pass, 1);
}
/* drums: pass 3 engine knobs (each drum voice), pass 4 envelope; the position's shared run */
static int drum_dest(const hl_cfg *cf, int pass, int which)
{
    hl_dest d; hl_dest_get(cf, which, &d);
    if (!steps_of(1) && (d.target < HL_T_ENG0 || d.target >= HL_T_FX0)) return 0;   /* VOLUME: the bus, pass 5 */
    hl_run *u = which ? &use_s2[1] : &use_s[1];
    const int32_t m = mod_now(1, cf, -1, u, &d);
    const int t = u->t;
    if (t < HL_T_ENG0 || t >= HL_T_FX0) return 0;                 /* (no PITCH on drums) */
    const int env = t >= HL_T_ENV0;
    if (env != (pass == 4)) return 0;
    if (env) row_full(m, DRUM_ENV_RANGE(t - HL_T_ENV0), STAGE + (t - HL_T_ENV0));
    else eng_full(1, t - HL_T_ENG0, m, DRUM_ENGINE(), STAGE);
    return 1;
}
static int drum(const int16_t *w, int pass)
{
    if ((pass != 3 && pass != 4) || !LFO_ON(1) || !hl_match(w)) return 0;
    const hl_cfg *cf = cfg_of(1, w);
    return drum_dest(cf, pass, 0) | drum_dest(cf, pass, 1);
}
static int hl_apply_drum(void *self, const int16_t *w, int pass) { (void)self; post_view(); return drum(w, pass); }
/* the FX object: pass 2 synth FX, pass 5 drum FX and the drum bus (VOLUME); 3 / 4 drums (as quad) */
static int fx_dest(const hl_cfg *cf, int pos, int which)
{
    hl_dest d; hl_dest_get(cf, which, &d);
    hl_run *u = which ? &use_s2[pos] : &use_s[pos];
    const int custom = steps_of(pos) != 0;
    if (!custom && !(pos && d.target == HL_T_VOL) && (d.target < HL_T_FX0 || d.target >= HL_T_N)) return 0;
    const int32_t m = mod_now(pos, cf, -1, u, &d);
    const int t = u->t;
    if (pos && t == HL_T_VOL) { gain(MIX_BUS, 64, 6, m, u); return 1; }
    if (pos && u->g < 32767) gain(MIX_BUS, 64, 6, 0, u);         /* a segment left VOLUME: the bus back to full */
    if (t < HL_T_FX0 || t >= HL_T_N) return 0;
    row_full(m, FX_RANGE(pos ? DRUM_FX_TYPE() : SYNTH_FX_TYPE(), t - HL_T_FX0), STAGE + (t - HL_T_FX0));
    return 1;
}
static int hl_apply_fx(void *self, const int16_t *w, int pass)
{
    (void)self;
    post_view();
    if (pass == 3 || pass == 4) return drum(w, pass);
    if (pass != 2 && pass != 5) return 0;
    const int pos = pass == 5;
    if (!LFO_ON(pos) || !hl_match(w)) return 0;
    const hl_cfg *cf = cfg_of(pos, w);
    return fx_dest(cf, pos, 0) | fx_dest(cf, pos, 1);
}

/* ---- the other pages (0.21) ----
 * R246's screens show where an LFO takes the knobs from one snapshot (0xFF8010B8: the 8 words of a pass as modulated,
 * then the slot, the engine or FX type and the pass; the byte 0xFF8010D4 says it is fresh). After an LFO's apply that
 * returned nonzero the audio side copies the pass's stage there, but only once the screen has taken the last one; a
 * reader (synth knobs 0x01A28210, envelope 0x01A2843C, FX 0x01A28DA0, drums) takes it, and uses it only when it is
 * fresh and of its own pass (0 engine, 1 envelope, 2 synth FX, 3 / 4 drum knobs / envelope, 5 drum FX). With a key
 * held the pages showed ours as set (Tim, 0.20). So the LFO posts its own, for the page in view, at the tick and at the
 * top of each of its calls (before R246 posts after them): the words as set, with this block's modulation put in by
 * R246's own calls. Synth: the page R246 builds (0x01B4EE88: engine, envelope, FX), each destination on it. Drums:
 * the FX page's only (pass 5), and only when no destination is on a drum's knobs or envelope (their words are per
 * drum key), so R246 still shows those. */
static int view_pass(int t, int pos)                              /* the pass that shows a target, -1 none */
{
    if (t >= HL_T_FX0 && t < HL_T_N) return pos ? 5 : 2;
    if (t >= HL_T_ENV0 && t < HL_T_FX0) return pos ? 4 : 1;
    if (t >= HL_T_ENG0 && t < HL_T_ENV0) return pos ? 3 : 0;
    return -1;
}
static void post_view(void)
{
    if (SNAP_FRESH) return;                                       /* the screen hasn't taken the last one */
    const int pos = VIEW_POS();
    const int16_t *w = LFO_WORDS(pos);
    if (!LFO_ON(pos) || !hl_match(w)) return;
    const hl_cfg *cf = cfg_of(pos, w);
    hl_dest d[2];
    hl_dest_get(cf, 0, &d[0]); hl_dest_get(cf, 1, &d[1]);
    int32_t m[2]; int t[2];                                       /* CUSTOM: the targets of the segments under way */
    for (int k = 0; k < 2; k++) { m[k] = mod_now(pos, cf, pos ? -1 : last_v, &use_d[k][pos], &d[k]); t[k] = use_d[k][pos].t; }
    int pass;
    if (pos) {
        const int p0 = view_pass(t[0], 1), p1 = view_pass(t[1], 1);
        if (p0 == 3 || p0 == 4 || p1 == 3 || p1 == 4) return;
        pass = 5;
    } else {
        pass = SYNTH_PAGE();
        if (pass < 0 || pass > 2) return;                         /* the LFO page: no knobs to show */
    }
    int16_t b[8];
    const volatile int16_t *src = pass == 0 ? SYNTH_WORDS() : pass == 1 ? ENV_WORDS() : FX_WORDS(pos);
    for (int i = 0; i < 8; i++) b[i] = src[i];
    int any = 0;
    for (int k = 0; k < 2; k++) {
        if (view_pass(t[k], pos) != pass) continue;
        if (t[k] >= HL_T_FX0) row_full(m[k], FX_RANGE(pos ? DRUM_FX_TYPE() : SYNTH_FX_TYPE(), t[k] - HL_T_FX0), b + (t[k] - HL_T_FX0));
        else if (pass == 1) env_full(t[k] - HL_T_ENV0, m[k], b);
        else eng_full(0, t[k] - HL_T_ENG0, m[k], SYNTH_ENGINE(), b);
        any = 1;
    }
    if (!any) return;
    for (int i = 0; i < 8; i++) SNAP_W[i] = b[i];
    SNAP_I[0] = VIEW_SLOT(pos);
    SNAP_I[1] = pass == 2 ? SYNTH_FX_TYPE() : pass == 5 ? DRUM_FX_TYPE() : SYNTH_ENGINE();
    SNAP_I[2] = pass;
    SNAP_FRESH = 1;                                               /* last: the reader checks it first */
}

/* note-on: KEY / SHOT restart the voice's run, and the position's (drums, FX targets, MONO) */
static void hl_trig_synth(void *self, const int16_t *w)
{
    if (!hl_match(w)) return;
    const int v = voice_of(self);
    if (v >= 0) { restart(&rv[v]); restart(&rv2[v]); last_v = (uint8_t)v; }
    restart(&rs[0]); restart(&rs2[0]);
}
static void hl_trig_drum(void *self, const int16_t *w) { (void)self; if (hl_match(w)) { restart(&rs[1]); restart(&rs2[1]); } }
static void hl_trig_fx(void *self, const int16_t *w) { (void)self; (void)w; }

/* ---- the page's controls (KeyHandler thread): the core saves the words when a turn or press changed them ---- */
static int32_t acc[4];
static int steps(int knob, int delta)                             /* one step a detent (1024) */
{
    int32_t *a = &acc[knob & 3];
    if ((*a > 0 && delta < 0) || (*a < 0 && delta > 0)) *a = 0;
    *a += delta;
    const int st = *a / 1024;
    *a -= st * 1024;
    return st;
}
static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
static void nudge(int16_t *w, int bit, int n, int st, int lo, int hi)   /* a field + st, clamped */
{
    hl_put(w, bit, n, (unsigned)clampi((int)hl_get(w, bit, n) + st, lo, hi));
}
static void rnd_off(int16_t *w, int what) { hl_put(w, HL_F_RND, hl_get(w, HL_F_RND) & ~(unsigned)what); }
static uint32_t rng = 0x2545F491u;
/* a push: every cycle its own value of one control (the rolls), new ones on every push; saved with the sound */
static void roll(int16_t *w, int what)
{
    const int k = what == HG_R_SHAPE ? 0 : what == HG_R_ROT ? 1 : what == HG_R_WIDTH ? 2 : 3;
    rng = (rng ^ rnd_now()) * 1664525u + 1013904223u;
    const unsigned old = hl_get(w, HL_F_SEED(k));
    hl_put(w, HL_F_SEED(k), (old + 1u + (rng >> 24) % 255u) & 255u);   /* never the same rolls again */
    hl_put(w, HL_F_RND, hl_get(w, HL_F_RND) | (unsigned)what);
}
/* ---- STEP (0.27): the blue push; blue picks a segment, Shift + blue ties / unties, the other knobs its own values ---- */
volatile uint8_t hl_step[2], hl_sel[2];
/* the steps STEP shows: the place's, or the named pattern's (then the first change makes them the place's own) */
static const hl_steps *view_steps(const int16_t *w, const hl_cfg *cf, hl_steps *tmp)
{
    (void)w;
    const hl_steps *s = hl_store_get(hl_place_of(cf->g.pat));
    if (s) return s;
    hl_steps_init(tmp, hg_pat_bits(cf->g.pat), HG_STEPS);
    return tmp;
}
static void step_enter(int pos, const int16_t *w)                 /* the segment the playhead is in */
{
    hl_cfg cf; hl_read(&cf, w);
    hl_steps tmp; const hl_steps *s = view_steps(w, &cf, &tmp);
    hg_rolls r; hl_rolls(&r, cf.seed);
    const int rot = hg_rotation(&cf.g, &r, hl_ui[pos].pass), n = s->len;
    hl_sel[pos] = (uint8_t)hl_seg_start(s, (((int)hl_ui[pos].step - rot) % n + n) % n);
    hl_step[pos] = 1;
}
/* a segment's place in the window (0 = the first; the pattern's steps rotated) and the segment at a place */
static int seg_place(const hl_steps *s, int a, int rot)
{
    const int m = s->len - 1, pa = (a + rot) & m;
    int n = 0;
    for (int i = 0; i < s->len; i++) if (((s->starts >> i) & 1) && ((i + rot) & m) < pa) n++;
    return n;
}
static int seg_at_place(const hl_steps *s, int k, int rot)
{
    for (int i = 0; i < s->len; i++) if (((s->starts >> i) & 1) && seg_place(s, i, rot) == k) return i;
    return hl_seg_start(s, 0);
}
static void step_apply(int pos, int16_t *w)                       /* the blue push out of STEP on RESET or CLEAR */
{
    hl_cfg cf; hl_read(&cf, w);
    const int place = hl_place_of(cf.g.pat);
    if (hl_sel[pos] == HL_SEL_RESET) { hl_store_reset(place, clk.calls); return; }   /* the pattern as it came, its name
                                                                                     * again, for every sound (Tim) */
    hl_steps *s = hl_store_edit(place);                           /* CLEAR: every step a period of its own, none with */
    if (!s) return;                                               /* values of its own; this sound's depths 0 (Tim) */
    s->starts = hl_steps_mask(s->len);
    hl_steps_clear(s, HL_S_ALL);
    hl_store_touch(place, clk.calls);
    hl_put(w, HL_F_DEPTH, 0);
    hl_put(w, HL_F_DEPTH2, 0);
}
static void hl_press(int pos, int knob)
{
    pos &= 1;
    int16_t *w = HL_PAGE_WORDS(pos);
    if (!hl_match(w)) return;
    if (knob == 3) { hl_page[pos] ^= 1; return; }                 /* red: the settings page and back */
    if (knob == 0) {                                              /* blue: STEP (0.27); out of it on RESET / CLEAR does that */
        if (!hl_step[pos]) { step_enter(pos, w); return; }
        if (hl_sel[pos] >= HL_SEL_RESET) step_apply(pos, w);
        hl_step[pos] = 0;
        return;
    }
    /* green, white: nothing on a quick push; a hold randomizes (0.35, hold_input) */
}
/* the targets in turn order: drums have no PITCH */
/* the targets in turn order, skipping the other destination's (skip; HL_OFF: none) and PITCH on drums. lo = 0 for
 * destination 1, -1 for destination 2 (-1 = HL_OFF, before VOLUME) */
static int next_target(int t, int st, int pos, int skip, int lo)
{
    const int d = st > 0 ? 1 : -1;
    if (t >= HL_OFF) t = -1;
    for (int n = st < 0 ? -st : st; n--; ) {
        int u = t + d;
        while (u >= 0 && u < HL_T_N && ((pos && u == HL_T_PITCH) || u == skip)) u += d;
        if (u < lo || u >= HL_T_N) break;
        t = u;
    }
    return t < 0 ? HL_OFF : t;
}
static int target2_of(const int16_t *w)                           /* as hl_read reads it, a clash off */
{
    const unsigned raw = hl_get(w, HL_F_TGT2);
    return raw && raw - 1 < HL_T_N && raw - 1 != hl_get(w, HL_F_TGT) ? (int)raw - 1 : HL_OFF;
}
static int rescale_i(int v, int r0, int r1) { return (v * r1 + (v < 0 ? -r0 : r0) / 2) / r0; }
/* a segment's own value, st detents on from what it plays now (its own, else the roll's, else the knob's) */
static void seg_value(hl_steps *s, const hl_cfg *cf, int pos, int a, int what, int st)
{
    hg_rolls r; hl_rolls(&r, cf->seed);
    const int h = s->has[a];
    hl_dest d1, d2; int own1, own2;
    hl_seg_dest(cf, s, 0, a, &d1, &own1); hl_seg_dest(cf, s, 1, a, &d2, &own2);
    switch (what) {
    case HL_S_SHAPE: {
        const int v = (h & HL_S_SHAPE) ? s->shape[a] : (cf->g.rnd & HG_R_SHAPE) ? r.shape[a] % HG_SHAPE_N : cf->g.shape;
        s->shape[a] = (uint8_t)clampi(v + st, 0, HG_SHAPE_N - 1); break; }
    case HL_S_WIDTH: {
        const int v = (h & HL_S_WIDTH) ? s->width[a] : (((cf->g.rnd & HG_R_WIDTH) ? r.width[a] : cf->g.width) * 100 + 16383) >> 15;
        s->width[a] = (uint8_t)clampi(v + st, 0, 100); break; }
    case HL_S_DEPTH: {
        const int v = own1 ? d1.depth : (cf->g.rnd & HG_R_DEPTH) ? (d1.depth * r.depth[a] + 16383) / 32767 : d1.depth;
        s->depth[a] = (uint8_t)clampi(v + st, 0, hl_range(d1.target)); break; }
    case HL_S_POL: s->pol[a] = (uint8_t)clampi(d1.pol + st, 0, HL_POL_N - 1); break;
    case HL_S_TARGET: {
        const int t = next_target(d1.target, st, pos, d2.target, 0), r1 = hl_range(t);
        if (h & HL_S_DEPTH) s->depth[a] = (uint8_t)clampi(rescale_i(s->depth[a], hl_range(d1.target), r1), 0, r1);
        if (h & HL_S_OFS) s->ofs[a] = (uint8_t)(clampi(rescale_i(s->ofs[a] - 100, hl_range(d1.target), r1), -r1, r1) + 100);
        s->target[a] = (uint8_t)t; break; }
    case HL_S_OFS: {                                              /* the offset (0.29, Tim): in its target's units */
        const int r = hl_range(d1.target);
        s->ofs[a] = (uint8_t)(clampi(d1.offset + st, -r, r) + 100); break; }
    case HL_S_POL2:                                               /* polarity 2 (0.29): none while it is off */
        if (d2.target >= HL_OFF) return;
        s->pol2[a] = (uint8_t)clampi(d2.pol + st, 0, HL_POL_N - 1); break;
    case HL_S_TARGET2: {
        const int t = next_target(d2.target, st, pos, d1.target, -1);
        if ((h & HL_S_DEPTH2) && t != HL_OFF && d2.target != HL_OFF)
            s->depth2[a] = (uint8_t)clampi(rescale_i(s->depth2[a], hl_range(d2.target), hl_range(t)), 0, hl_range(t));
        s->target2[a] = (uint8_t)t; break; }
    default:                                                      /* HL_S_DEPTH2: none while it is off */
        if (d2.target >= HL_OFF) return;
        s->depth2[a] = (uint8_t)clampi(d2.depth + st, 0, hl_range(d2.target)); break;
    }
    s->has[a] = (uint16_t)(h | what);
    s->rnd = (uint16_t)(s->rnd & ~what);                          /* by hand: CUST, not ??? (0.35) */
    s->ver++;
}
static void step_turn(int16_t *w, int pos, int knob, int st, int shift, int set)
{
    hl_cfg cf; hl_read(&cf, w);
    hl_steps tmp; const hl_steps *vs = view_steps(w, &cf, &tmp);
    int a = hl_seg_start(vs, hl_sel[pos] % vs->len);
    if ((!set && !shift && knob == 0) || (set && knob == 2)) {    /* blue (white on the settings page, with or without
                                                                     * Shift: Tim): the periods as the window has them, right */
        hg_rolls r; hl_rolls(&r, cf.seed);                        /* from the last round to the first; left of the */
        const int rot = hg_rotation(&cf.g, &r, hl_ui[pos].pass), sv = hl_sel[pos];   /* first RESET, then CLEAR (Tim) */
        const int n = hl_seg_count(vs);
        int k = sv == HL_SEL_CLEAR ? -2 : sv == HL_SEL_RESET ? -1 : seg_place(vs, a, rot);
        k += st;
        if (k >= n) k %= n;
        if (k < -2) k = -2;
        hl_sel[pos] = (uint8_t)(k == -2 ? HL_SEL_CLEAR : k == -1 ? HL_SEL_RESET : seg_at_place(vs, k, rot));
        return;
    }
    if (hl_sel[pos] >= HL_SEL_RESET) return;                      /* RESET / CLEAR: no segment to change */
    /* what each knob changes in STEP; the rest are the whole pattern's (dimmed on the page) */
    const int what = !set ? (!shift ? (knob == 1 ? HL_S_DEPTH : knob == 2 ? HL_S_SHAPE : 0) : (knob == 0 ? -1 : knob == 1 ? HL_S_WIDTH : 0))
                          : (!shift ? (knob == 0 ? HL_S_TARGET : knob == 1 ? HL_S_OFS : knob == 3 ? HL_S_POL : 0)
                                    : (knob == 0 ? HL_S_TARGET2 : knob == 1 ? HL_S_DEPTH2 : knob == 3 ? HL_S_POL2 : 0));
    if (!what) return;
    const int place = hl_place_of(cf.g.pat);
    hl_steps *s = hl_store_edit(place);                           /* (the place's: every sound playing it hears it) */
    if (!s) return;
    a = hl_seg_start(s, a);
    if (what < 0) for (int n = st < 0 ? -st : st; n--; ) hl_seg_tie(s, a, st);   /* Shift + blue: tie / untie */
    else seg_value(s, &cf, pos, a, what, st);
    hl_store_touch(place, clk.calls);
    hl_sel[pos] = (uint8_t)a;
}
/* a knob turned outside STEP: every segment takes it (as a push's ??? goes when its knob turns). A target's own depths
 * keep their share of the new reach (t0: the knob's target before, which those without their own target had) */
static void even(int16_t *w, int pos, int what, int t0)
{
    const int place = hl_place_of(hl_pat_get(w));
    const hl_steps *cur = hl_store_get(place);
    const int dep = what == HL_S_TARGET ? HL_S_DEPTH : what == HL_S_TARGET2 ? HL_S_DEPTH2 : 0;
    const int dofs = what == HL_S_TARGET ? HL_S_OFS : 0;          /* own offsets keep their share too (0.29) */
    if (!cur || !(hl_steps_any(cur, what) || (dep && hl_steps_any(cur, dep)) || (dofs && hl_steps_any(cur, dofs)))) return;
    hl_steps *s = hl_store_edit(place);
    if (!s) return;
    if (dep) {
        const int t1 = what == HL_S_TARGET ? (int)hl_get(w, HL_F_TGT) : target2_of(w);
        for (int i = 0; i < s->len; i++) {
            const int ts = (s->has[i] & what) ? (what == HL_S_TARGET ? s->target[i] : s->target2[i]) : t0;
            const int off = ts >= HL_OFF || t1 >= HL_OFF;
            if (s->has[i] & dep) {
                uint8_t *v = what == HL_S_TARGET ? &s->depth[i] : &s->depth2[i];
                if (off) s->has[i] &= (uint16_t)~dep;
                else *v = (uint8_t)clampi(rescale_i(*v, hl_range(ts), hl_range(t1)), 0, hl_range(t1));
            }
            if (dofs && (s->has[i] & dofs)) {
                if (off) s->has[i] &= (uint16_t)~dofs;
                else s->ofs[i] = (uint8_t)(clampi(rescale_i(s->ofs[i] - 100, hl_range(ts), hl_range(t1)), -hl_range(t1), hl_range(t1)) + 100);
            }
        }
    }
    hl_steps_clear(s, what);
    hl_store_touch(place, clk.calls);
}
static void hl_turn(int16_t *w, int pos, int knob, int delta, int shift)
{
    pos &= 1;
    if (!hl_match(w) || knob < 0 || knob > 3) return;
    const int set = hl_page[pos];
    if (shift == 2 && !delta) return;                             /* Shift + push: a hold does it now (0.35, hold_input) */
    if (!shift && hl_latch) shift = 1;                            /* the Shift latch (0.38) */
    const int st = steps(knob, delta);
    if (!st) return;
    if (hl_step[pos]) { step_turn(w, pos, knob, st, shift, set); return; }
    const int r = hl_range((int)hl_get(w, HL_F_TGT)), t0 = (int)hl_get(w, HL_F_TGT);
    if (!set && !shift) switch (knob) {
        case 0: {                                                 /* PATTERN's 40 places: 01..30, then USER 01..10 */
            const int q = ((hl_place_of(hl_pat_get(w)) + st) % HL_NPLACE + HL_NPLACE) % HL_NPLACE;
            hl_put(w, HL_F_PAT, hl_code_of(q)); break; }
        case 1: nudge(w, HL_F_DEPTH, st, 0, r); rnd_off(w, HG_R_DEPTH); even(w, pos, HL_S_DEPTH, t0); break;
        case 2: nudge(w, HL_F_SHAPE, st, 0, HG_SHAPE_N - 1); rnd_off(w, HG_R_SHAPE); even(w, pos, HL_S_SHAPE, t0); break;
        default: nudge(w, HL_F_MODE, st, 0, HG_MODE_N - 1); break;
    } else if (!set) switch (knob) {
        case 0: hl_put(w, HL_F_RATE, (unsigned)hl_rate_step((int)hl_get(w, HL_F_RATE), st)); break;   /* 1/32 .. 2/1, then free (0.19) */
        case 1: nudge(w, HL_F_WIDTH, st, 0, 100); rnd_off(w, HG_R_WIDTH); even(w, pos, HL_S_WIDTH, t0); break;
        case 2: nudge(w, HL_F_ROT, st, 0, HG_ROT_N - 1); rnd_off(w, HG_R_ROT); break;
        default: nudge(w, HL_F_SWING, st, 0, HG_SWING_N - 1); break;
    } else if (!shift) switch (knob) {
        case 0: hl_set_target(w, next_target((int)hl_get(w, HL_F_TGT), st, pos, target2_of(w), 0)); even(w, pos, HL_S_TARGET, t0); break;   /* blue: the long list */
        case 1: nudge(w, HL_F_OFS, st, 100 - r, 100 + r); even(w, pos, HL_S_OFS, t0); break;   /* green: amounts */
        case 2: nudge(w, HL_F_TRIG, st, 0, HL_TRIG_N - 1); break;          /* white: the short list */
        default: nudge(w, HL_F_POL, st, 0, HL_POL_N - 1); even(w, pos, HL_S_POL, t0); break;
    } else {                                                      /* settings, Shift: destination 2 (0.18) */
        const int t2 = target2_of(w), r2 = hl_range(t2);
        switch (knob) {
        case 0: hl_set_target2(w, next_target(t2, st, pos, (int)hl_get(w, HL_F_TGT), -1)); even(w, pos, HL_S_TARGET2, t2); break;
        case 1: nudge(w, HL_F_DEPTH2, st, 0, r2); even(w, pos, HL_S_DEPTH2, t0); break;
        case 2: hl_set_rate2(w, hl_rate2_step(hl_rate2(w), st)); break;   /* white: rate 2 (0.20) */
        default: nudge(w, HL_F_POL2, st, 0, HL_POL_N - 1); even(w, pos, HL_S_POL2, t0); break;
        }
    }
}

/* ---- holds (0.35, Tim): an encoder push held 0.4 s or more randomizes that knob's value in every period of the
 * pattern (stored as the periods' own, flagged random: ???); a quicker one does the push's job when it lets go. The
 * feature's input takes the pushes (down and up, before the core) while the page is up ---- */
static uint32_t rng2 = 0x9E3779B9u;
static unsigned rnd_n(unsigned n) { rng2 = (rng2 ^ rnd_now()) * 1664525u + 1013904223u; return n ? (rng2 >> 8) % n : 0; }
static int rand_target(int pos, int not1, int not2)                /* any target but these (drums: no PITCH) */
{
    for (int k = 0; k < 16; k++) {
        const int t = (int)rnd_n(HL_T_N);
        if ((pos && t == HL_T_PITCH) || t == not1 || t == not2) continue;
        return t;
    }
    return not1 == HL_T_VOL ? HL_T_ENG0 : HL_T_VOL;
}
static int step_random(int16_t *w, int pos, int what)
{
    hl_cfg cf; hl_read(&cf, w);
    const int place = hl_place_of(cf.g.pat);
    hl_steps *s = hl_store_edit(place);
    if (!s) return 0;
    for (int a = 0; a < s->len; a++) {
        if (!((s->starts >> a) & 1u)) continue;
        hl_dest d1, d2; int o1, o2;
        hl_seg_dest(&cf, s, 0, a, &d1, &o1); hl_seg_dest(&cf, s, 1, a, &d2, &o2);
        const int r1 = hl_range(d1.target);
        switch (what) {
        case HL_S_SHAPE: s->shape[a] = (uint8_t)rnd_n(HG_SHAPE_N); break;
        case HL_S_DEPTH: {                                        /* 0 .. the set depth, in the period's target's units */
            const int base = d1.target == cf.target ? cf.depth : rescale_i(cf.depth, hl_range(cf.target), r1);
            s->depth[a] = (uint8_t)rnd_n((unsigned)base + 1); break; }
        case HL_S_WIDTH: s->width[a] = (uint8_t)(10 + rnd_n(81)); break;
        case HL_S_OFS: s->ofs[a] = (uint8_t)(100 - r1 / 2 + (int)rnd_n((unsigned)(r1 / 2) * 2 + 1)); break;   /* half the reach */
        case HL_S_POL: s->pol[a] = (uint8_t)rnd_n(HL_POL_N); break;
        case HL_S_TARGET: {
            const int t = rand_target(pos, d2.target, -1), rt = hl_range(t);
            if (s->has[a] & HL_S_DEPTH) s->depth[a] = (uint8_t)clampi(rescale_i(s->depth[a], r1, rt), 0, rt);
            if (s->has[a] & HL_S_OFS) s->ofs[a] = (uint8_t)(clampi(rescale_i(s->ofs[a] - 100, r1, rt), -rt, rt) + 100);
            s->target[a] = (uint8_t)t; break; }
        case HL_S_TARGET2: s->target2[a] = (uint8_t)rand_target(pos, d1.target, -1); break;
        case HL_S_DEPTH2: {                                       /* 0 .. the set depth 2 (half the reach while it is off) */
            int t2 = d2.target;
            if (t2 >= HL_OFF) t2 = (s->has[a] & HL_S_TARGET2) ? s->target2[a] : HL_OFF;
            if (t2 >= HL_OFF) continue;
            const int base = cf.d2.target < HL_OFF ? (cf.d2.target == t2 ? cf.d2.depth : rescale_i(cf.d2.depth, hl_range(cf.d2.target), hl_range(t2)))
                                                   : hl_range(t2) / 2;
            s->depth2[a] = (uint8_t)rnd_n((unsigned)base + 1); break; }
        default: s->pol2[a] = (uint8_t)rnd_n(HL_POL_N); break;    /* HL_S_POL2 */
        }
        s->has[a] = (uint16_t)(s->has[a] | what);
    }
    s->rnd = (uint16_t)(s->rnd | what);
    s->ver++;
    hl_store_touch(place, clk.calls);
    return 1;
}
/* what a hold does: main page green depths, white shapes; Shift: widths, a rotation per pass (the sound's words);
 * settings page blue targets, green offsets, orange polarities; Shift: targets 2, depths 2, polarities 2 */
static void hold_do(int pos, int knob, int shift)
{
    int16_t *w = HL_PAGE_WORDS(pos);
    if (!hl_match(w)) return;
    const int settings = hl_page[pos] ? 1 : 0;
    int done = 0;
    if (!settings) {
        if (knob == 1) done = step_random(w, pos, shift ? HL_S_WIDTH : HL_S_DEPTH);
        else if (knob == 2 && !shift) done = step_random(w, pos, HL_S_SHAPE);
        else if (knob == 2) { roll(w, HG_R_ROT); SAVE_LFO(pos, w); done = 1; }   /* (words: into the sound, as a turn's) */
    }
    else if (knob == 0) done = step_random(w, pos, shift ? HL_S_TARGET2 : HL_S_TARGET);
    else if (knob == 1) done = step_random(w, pos, shift ? HL_S_DEPTH2 : HL_S_OFS);
    else if (knob == 3) done = step_random(w, pos, shift ? HL_S_POL2 : HL_S_POL);
    if (!done) return;
    hl_rolled.live = 0;                                           /* the page blinks it (0.36) */
    hl_rolled.pos = (uint8_t)pos; hl_rolled.settings = (uint8_t)settings;
    hl_rolled.field = (uint8_t)hl_hold_field(settings, knob, shift); hl_rolled.t = hl_ui[pos].blocks;
    hl_rolled.live = 1;
}
hl_hold_t hl_hold;
hl_rolled_t hl_rolled;
static int page_up(int pos, int32_t screen)                       /* this page on screen (it drew in the last 0.4 s) */
{
    return screen == hl_page_screen && hl_ui[pos].blocks - hl_page_drawn < 300u && hl_match(HL_PAGE_WORDS(pos));
}
static int hl_input(const op1_input *in)                          /* KeyHandler thread */
{
    const int pos = HL_PAGE_POS() & 1, up = page_up(pos, in->screen);
    if (hl_latch && !up) hl_latch = 0;                            /* away from the page: the latch lets go (0.38) */
    if (in->type == OP1_IN_KEY && in->code == 0x26) {             /* Shift: a quick tap, nothing in between, latches */
        if (in->pressed) { tap_down = 1; tap_used = 0; tap_pos = (uint8_t)pos; tap_t0 = hl_ui[pos].blocks; }
        else if (tap_down) {
            tap_down = 0;
            if (!tap_used && up && tap_pos == pos && hl_ui[pos].blocks - tap_t0 < HL_TAP_BLOCKS) hl_latch ^= 1;
        }
        return 0;                                                 /* never taken */
    }
    if (tap_down) tap_used = 1;                                   /* Shift + anything is not a tap */
    if (in->type != OP1_IN_KEY || in->code < 0x3B || in->code > 0x3E) return 0;   /* the four encoder pushes */
    if (in->pressed) {
        if (!up) return 0;
        hl_hold.code = in->code; hl_hold.knob = (uint8_t)(in->code - 0x3B);
        hl_hold.held = (uint8_t)(in->shift != 0); hl_hold.shift = (uint8_t)(in->shift != 0 || hl_latch);   /* holds follow the latch */
        hl_hold.pos = (uint8_t)pos; hl_hold.t0 = hl_ui[pos].blocks; hl_hold.down = 1;
        return 1;
    }
    if (!hl_hold.down || in->code != hl_hold.code) return 0;
    hl_hold.down = 0;
    if (!page_up(hl_hold.pos, in->screen)) return 1;                 /* (the page went: nothing) */
    if (hl_ui[hl_hold.pos].blocks - hl_hold.t0 >= HL_HOLD_BLOCKS) hold_do(hl_hold.pos, hl_hold.knob, hl_hold.shift);
    else if (!hl_hold.held) hl_press(hl_hold.pos, hl_hold.knob);    /* quick: STEPS, SETTINGS, latched too (Shift held + quick: nothing) */
    return 1;
}

/* ---- the LFO list row (OP1_EV_REGISTER, main loop) ---- */
void hl_row(char *out)                                            /* the default words as lfo_types JSON: "[a, b, ...]" */
{
    int16_t w[8];
    hl_defaults(w);
    char *o = out;
    *o++ = '[';
    for (int i = 0; i < 8; i++) {
        int v = w[i];
        if (i) { *o++ = ','; *o++ = ' '; }
        if (v < 0) { *o++ = '-'; v = -v; }
        char t[8]; int n = 0;
        do t[n++] = (char)('0' + v % 10); while (v /= 10);
        while (n) *o++ = t[--n];
    }
    *o++ = ']'; *o = 0;
}
static const hl_store_io store_io = { op1_setting_get_str, op1_setting_set_str };
static void hl_event(int id, int32_t arg)
{
    if (id == OP1_EV_BOOT_DONE) { hl_store_init(&store_io); hl_store_boot(); return; }   /* the edited patterns (0.30) */
    if (id == OP1_EV_SERVICE) { hl_store_init(&store_io); hl_store_service(clk.calls); return; }
    if (id != OP1_EV_REGISTER) return;
#ifndef OP1_HOST
    char row[64];
    hl_row(row);
    void *db = DB_FACTORY();
    kn_cr_ensure(db, "lfo_types", HL_NAME, row, 0, op1_db_write, op1_db_has);     /* after the highest id */
    kn_cr_params(db, "lfo_types", HL_NAME, row, op1_db_write, op1_db_has);        /* (an older build's defaults) */
    if (!op1_db_has(db, "SELECT type FROM " KN_CR_MARKS " WHERE tbl='lfo_types' AND type='" HL_NAME "'"))
        kn_cr_mark(db, "lfo_types", HL_NAME, op1_db_write, op1_db_has);           /* the core's cleanup: gone with the file */
#endif
}

extern const op1_screen_t SCREEN_heavensgates;
static const op1_lfo_type hl_type = {
    .name = HL_NAME, .stock_class = OP1_LFO_CLASS_MIDI, .marker = HL_MARK, .match = hl_match,
    .apply_synth = hl_apply_synth, .apply_drum = hl_apply_drum, .apply_fx = hl_apply_fx,
    .trig_synth = hl_trig_synth, .trig_drum = hl_trig_drum, .trig_fx = hl_trig_fx,
    .svg = "usbout.svg", .screen = &SCREEN_heavensgates,             /* an empty SVG: the page is drawn in code */
    .press = hl_press, .turn = hl_turn, .midi_start = hl_midi_start,
};
static const char *const hl_claims[] = { "lfo:" HL_NAME, 0 };
const op1_feature_t FEATURE_heavensgates = {
    .api = OP1_FEATURE_API, .priority = 500, .name = "hvnsg8s", .tick = hl_tick, .lfo = &hl_type, .event = hl_event,
    .input = hl_input, .claims = hl_claims,
};
