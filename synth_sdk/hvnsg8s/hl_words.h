/* HEAVEN'S GATES (the LFO, 0.15): the 8 parameter words (saved with the sound under the MIDI LFO class) and what they
 * mean. One 128-bit little-endian bit stream, as quad's (bit 0 = w[0] bit 0):
 *   main page                                   settings page (red push)
 *   bits  0..5   pattern 0..34      blue        bits 44..47  target 0..13 (HL_T_*)            blue
 *   bits  6..12  width 0..100 %     Shift green bits 51..58  offset 0..200 = -100..+100 %      green
 *   bits 13..15  shape 0..4         white       bits 42..43  trigger 0..3 SYNC KEY MONO SHOT   white
 *   bits 16..17  mode FLIP NORM HOLD red        bits 48..50  unused (0; HEAVENS LFO 0.1's smoothing)
 *   bits 18..23  rate 0..54         Shift blue  bits 59..60  polarity 0..2 = - +- +            red
 *   bits 24..30  depth 0..100 %     green
 *   bits 31..35  rotate 0..30 = -15..+15        Shift white
 *   bits 36..41  swing 0..50 = 25..75 %         Shift red
 *   destination 2 (0.18; settings page, Shift): bits 104..107 target 2 (0 off, else HL_T_* + 1) Shift blue,
 *   bits 65..71 depth 2 Shift green, bits 108..113 rate 2 Shift white (0.20: SAME, or a rate code as RATE's; stored
 *   as (value - 36) & 63 with 0 = SAME, so 0.18's offset 2 of 0 (100 in 108..115) reads SAME; 0.19's rotate 2 field
 *   was in 108..112), bits 116..117 polarity 2 Shift red.
 *   Target 2 is never target 1 (each list skips the other; hl_read reads a clash as off).
 *   bits 61..64  the rolls in use (HG_R_*: a push gives every cycle its own value)
 *   bits 72..103 the rolls' seeds, 8 bits each: shape, rotate, width, depth (so a sound keeps its rolls)
 *   bits 120..127 the marker HL_MARK (word 7's high byte: never a stock MIDI LFO word)
 * Rate: 0..47 free, 80 Hz down to 0.05 Hz (steps a second); 48..56 synced, Heaven's Gates' rates 0..8 (1/2, 1/4, 1/8,
 * 1/8T, 1/16, 1/16T, 1/32, then 1/1 and 2/1 from 0.19). The knob turns in hl_rate_order (0.19, Tim, as the stock
 * LFOs): clockwise 1/32 .. 2/1 getting slower, then on past 2/1 the free rates from 0.05 Hz getting faster to 80 Hz.
 * (0.15 .. 0.18 turned the other way; the stored numbers are the same, so saved sounds keep their rates.)
 * Depth and offset are semitones (depth 0..24, offset -24..+24) while the target is PITCH, percent otherwise; changing
 * the target to or from PITCH rescales them (hl_set_target).
 * HEAVENS LFO 0.1 had another layout (amount -100..+100, rate 3 bits) under the list name "heavens lfo".
 * Copyright (C) 2026 the Heaven's Gates authors. GPL-3.0-or-later with the OP-1 firmware permission (see LICENSE and NOTICE). */
#ifndef HL_WORDS_H
#define HL_WORDS_H
#include <stdint.h>
#include "hg_model.h"

#define HL_MARK 0x96                         /* not quad's family ((b & 0xB2) == 0xA0), pond 0xA7, matrix 0xB3, foreign 0xC5 */
#define HL_NAME "hvnsg8s"                    /* the lfo_types row (the LFO list): 15 characters at most, a-z 0-9 space _ + - */

enum { HL_SYNC, HL_KEY, HL_MONO, HL_SHOT };  /* trigger */
#define HL_TRIG_N 4
enum { HL_T_VOL, HL_T_PITCH, HL_T_ENG0, HL_T_ENV0 = HL_T_ENG0 + 4, HL_T_FX0 = HL_T_ENV0 + 4, HL_T_N = HL_T_FX0 + 4 };
enum { HL_NEG, HL_BI, HL_POS };              /* polarity: only below the set value, both ways, only above */
#define HL_POL_N 3
#define HL_PCT 100                           /* depth / offset: percent ... */
#define HL_SEMI 24                           /* ... or semitones (PITCH) */
#define HL_FREE_N 48                         /* free rates (rate 0..47) */
#define HL_RATE_N (HL_FREE_N + HG_NRATES)    /* 57 */
int hl_rate_step(int rate, int st);          /* the rate st detents clockwise (negative: anticlockwise), clamped */
#define HL_RATE_SYNC(i) (HL_FREE_N + (i))    /* Heaven's Gates' rate i (0 = 1/2 .. 6 = 1/32) */
extern const uint16_t hl_free_centi[HL_FREE_N];   /* a free rate in 1/100 Hz (steps a second) */
extern const uint32_t hl_free_dq24[HL_FREE_N];    /* ... as Q24 steps a 64-sample block */

/* fields: { first bit, bits } */
#define HL_F_PAT    0, 6
#define HL_PAT_CODES 31                      /* the one-bar patterns' codes, 0..30; the model's last four (31..34, two bars)
                                              * are gone (0.28, Tim): hl_pat_get plays their first bar */
#define HL_PAT_REVGAL 8                      /* REV GAL, gone (0.29, Tim): CLASSIC plays its steps */
#define HL_NPAT     30                       /* the named patterns, 01..30 */
#define HL_NUSER    10                       /* USER 01..10 (0.30, Tim): codes 36..45 */
#define HL_PAT_USER0 36
#define HL_NPLACE   (HL_NPAT + HL_NUSER)     /* PATTERN's places: 01..30, then USER 01..10 */
#define HL_F_WIDTH  6, 7
#define HL_F_SHAPE 13, 3
#define HL_F_MODE  16, 2
#define HL_F_RATE  18, 6
#define HL_F_DEPTH 24, 7
#define HL_F_ROT   31, 5
#define HL_F_SWING 36, 6
#define HL_F_TRIG  42, 2
#define HL_F_TGT   44, 4
#define HL_F_OFS   51, 8
#define HL_F_POL   59, 2
#define HL_F_RND   61, 4
#define HL_F_SEED(k) (72 + 8 * (k)), 8       /* k: 0 shape, 1 rotate, 2 width, 3 depth */
#define HL_F_TGT2  104, 4                    /* destination 2 (0.18) */
#define HL_F_DEPTH2 65, 7
#define HL_F_RATE2 108, 6                    /* rate 2: (value - 36) & 63; 0 SAME, 1..57 rate code + 1 */
#define HL_RATE2_BIAS 36
#define HL_SAME 0xFF                         /* rate 2: follows RATE */
#define HL_F_POL2  116, 2
#define HL_OFF HL_T_N                        /* target 2: off */
#define HL_F_MARK 120, 8

unsigned hl_get(const int16_t *w, int bit, int n);
void hl_put(int16_t *w, int bit, int n, unsigned v);

typedef struct {                             /* where the gate goes, how far, and how fast */
    uint8_t target, depth, pol;
    int8_t offset;
    uint8_t rate, free, grate;               /* the rate code (0..56), free, and Heaven's Gates' rate for it (free: 1/4) */
    uint8_t idx;                             /* 0: destination 1, 1: destination 2 (its own runs, 0.20) */
} hl_dest;
typedef struct {                             /* everything the words say */
    hg_set g;                                /* the gate, as the effect reads it (depth: 100 %, the rolls scale it;
                                                rate: the synced one, or 1/4 for a free rate: a step a beat) */
    uint8_t rate;                            /* 0..54, as the word */
    uint8_t free;                            /* 1: a free rate (rate < HL_FREE_N) */
    uint8_t trig, target, pol;
    uint8_t depth;                           /* percent, or semitones for PITCH */
    int8_t offset;                           /* percent, or semitones for PITCH */
    hl_dest d2;                              /* destination 2 (target HL_OFF: off) */
    uint8_t rate2;                           /* rate 2 as set: HL_SAME, or a rate code (d2.rate is the one it runs at) */
    uint8_t seed[4];
} hl_cfg;

int hl_match(const int16_t *w);              /* 1: these words are ours (the marker) */
void hl_read(hl_cfg *c, const int16_t *w);
unsigned hl_pat_get(const int16_t *w);           /* PATTERN as it plays: a code 0..30 but 8, or 36..45 (USER) */
int hl_place_of(unsigned code);                   /* a code's place in PATTERN's list, 0..39 */
unsigned hl_code_of(int place);
const char *hl_place_name(int place);             /* a named place's short name (0.30): "class" .. "drop" */
void hl_defaults(int16_t *w);                /* classic, 50 %, SQU, NORM, 1/16, depth 100 %, SYNC, VOLUME, - */
int hl_range(int target);                    /* depth / offset reach: 24 for PITCH, else 100 */
void hl_set_target(int16_t *w, int target);  /* the target, depth and offset rescaled across PITCH */
void hl_set_target2(int16_t *w, int target); /* destination 2's (HL_OFF: off), the same way */
void hl_dest_get(const hl_cfg *c, int d, hl_dest *o);   /* destination 1 (d 0) or 2 */
int hl_rate2(const int16_t *w);              /* rate 2: HL_SAME, or a rate code */
void hl_set_rate2(int16_t *w, int rate);
int hl_rate2_step(int rate2, int st);        /* SAME, then RATE's order (1/32 .. 2/1, free slow .. fast) */
char *hl_rate_text(char *p, int rate);       /* "1/16", "0.05 hz", "8.9 hz", "80 hz" */
/* the modulation for a gate value s (Q15, 0..32767): -32767..32767 = -/+ the full reach of the target */
int32_t hl_mod(const hl_cfg *c, int32_t s);
int32_t hl_mod_dest(const hl_dest *d, int32_t s);   /* the same for one destination */
/* the rolls a sound's seeds give (bits 72..103): the same every time, so a saved sound keeps them */
void hl_rolls(hg_rolls *r, const uint8_t seed[4]);
#endif
