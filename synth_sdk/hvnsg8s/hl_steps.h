/* HEAVEN'S GATES (the LFO, 0.27): STEP mode's data. A pattern's steps (which steps start a period, 16 steps) and, per
 * period, the values it doesn't take from the knobs (shape, depth, width, target, offset, polarity, target 2, depth 2,
 * polarity 2). 0.30 (Tim): the steps belong to PATTERN's places, shared by every sound (hl_store_*): an edited named
 * pattern reads NN CUST, USER 01..10 are the user's own.
 * Plain C: the pure parts are tested on the host (test/lfo_test.c).
 * Copyright (C) 2026 the Heaven's Gates authors. GPL-3.0-or-later with the OP-1 firmware permission (see LICENSE and NOTICE). */
#ifndef HL_STEPS_H
#define HL_STEPS_H
#include <stdint.h>
#include "hg_model.h"
#include "hl_words.h"

enum { HL_S_SHAPE = 1, HL_S_DEPTH = 2, HL_S_WIDTH = 4, HL_S_TARGET = 8, HL_S_POL = 16, HL_S_TARGET2 = 32, HL_S_DEPTH2 = 64,
       HL_S_OFS = 128, HL_S_POL2 = 256 };                    /* (offset and polarity 2: 0.29, Tim) */
#define HL_S_ALL 511
#define HL_ORIG_NONE 255                     /* a set's named pattern not known (a set this OP-1 doesn't have) */

typedef struct hl_steps_s {
    uint32_t starts;                         /* bit s: step s starts a segment (never 0) */
    uint8_t len;                             /* 16 (0.29: every pattern is a bar; a 0.27 set of 32 keeps its first) */
    uint16_t has[HG_MAXSTEPS];               /* by start step: the HL_S_* values the segment has of its own */
    uint8_t shape[HG_MAXSTEPS], depth[HG_MAXSTEPS], width[HG_MAXSTEPS];   /* depth in its target's units, width % */
    uint8_t target[HG_MAXSTEPS], pol[HG_MAXSTEPS], target2[HG_MAXSTEPS], depth2[HG_MAXSTEPS];   /* target2 HL_OFF: off */
    uint8_t ofs[HG_MAXSTEPS], pol2[HG_MAXSTEPS];   /* offset + 100 (in its target's units), polarity 2 */
    uint8_t orig;                            /* the named pattern it was made from (STEP's RESET goes back to it) */
    uint16_t rnd;                            /* the HL_S_* values every period got from a hold (0.35, Tim): ??? (a hand
                                              * edit of one makes it CUST) */
    volatile uint16_t ver;                   /* + 1 at every change (the audio side rebuilds what it keeps from it) */
} hl_steps;

/* the pattern a sound plays: its place's steps (hl_store_get), else the named one's */
static inline uint32_t hl_pat_bits(const hg_set *g, const hl_steps *s) { return s ? s->starts : hg_pat_bits(g->pat); }
static inline int hl_pat_len(const hg_set *g, const hl_steps *s) { return s ? s->len : hg_pat_len(g->pat); }
void hl_steps_init(hl_steps *s, uint32_t bits, int len);   /* a named pattern's steps, nothing of their own (orig none);
                                                              * 16 steps whatever len (0.29) */
void hl_steps_copy(hl_steps *d, const hl_steps *s);        /* field by field (no memcpy in the core) */
uint32_t hl_steps_mask(int len);
int hl_seg_start(const hl_steps *s, int step);           /* the start of the segment step is in */
int hl_seg_next(const hl_steps *s, int start);           /* the next start (round the end) */
int hl_seg_prev(const hl_steps *s, int start);
int hl_seg_len(const hl_steps *s, int start);            /* its steps */
int hl_seg_count(const hl_steps *s);
/* Shift + blue in STEP: dir > 0 ties the next step into the segment at start (the next segment gives up its first step,
 * or goes if it had one), dir < 0 unties its last step (a new 1-step segment with its values). 1 if it changed */
int hl_seg_tie(hl_steps *s, int start, int dir);
int hl_steps_any(const hl_steps *s, int what);           /* a segment has this value of its own */
void hl_steps_clear(hl_steps *s, int what);              /* none has: every segment as the knob (??? turned) */

/* the gate's per-cycle tables with the segments' own shapes and widths (over the rolls, else the knobs); *rnd the
 * hg_set rolls mask to give hg_gate with them */
void hl_steps_rolls(hg_rolls *e, uint8_t *rnd, const hg_set *g, const hg_rolls *r, const hl_steps *s);
/* a destination (0, 1) in the segment at start: its own target / depth / polarity over the knobs'; the offset (and a
 * knob depth under an own target) keep their share of the reach. *own = 1 when it has its own depth (it is then
 * applied to the gate at full depth, so random depths don't scale it) */
void hl_seg_dest(const hl_cfg *c, const hl_steps *s, int which, int start, hl_dest *o, int *own);

/* text in op1rsettings' letters ([0-9A-Za-z._], 6 bits a letter): -> letters written (max n - 1) / 1 read */
int hl_steps_encode(const hl_steps *s, char *out, int n);
int hl_steps_decode(hl_steps *s, const char *in);
#endif
