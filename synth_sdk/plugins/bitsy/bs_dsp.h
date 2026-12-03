/* Bitsy: the delay and its bit-bent read head, in plain C (no OP-1 headers), tested on the host (test/dsp_test.c).
 * Copyright (C) 2026 the Bitsy authors. GPL-3.0-or-later with the OP-1 firmware permission. */
#ifndef BS_DSP_H
#define BS_DSP_H
#include <stdint.h>

enum { BS_OFF, BS_AND, BS_OR, BS_XOR, BS_MSK, BS_NOPS };   /* what a slot runs (0.2: four slots, any operator) */
typedef struct {
    uint16_t pat;                        /* the pattern P: nibble 11 in bits 12..15 .. nibble 00 in bits 0..3 */
    uint8_t op[4];                       /* the slots, blue .. orange, applied in that order */
    uint8_t rot[4];                      /* each slot's rotation: 0..15 (MSK: 0..7, in pairs) */
} bs_ops;

static inline uint16_t bs_rot16(uint16_t p, int r)      /* rotate right: turning right moves the dots right */
{ r &= 15; return (uint16_t)(r ? (p >> r) | (p << (16 - r)) : p); }
static inline uint8_t bs_fold(uint16_t p)               /* pairs OR-ed: mask bit j is pair j (bits 2j, 2j + 1) */
{ uint8_t m = 0; for (int j = 0; j < 8; j++) if ((p >> (2 * j)) & 3) m |= (uint8_t)(1 << j); return m; }
static inline uint8_t bs_rot8(uint8_t m, int r) { r &= 7; return (uint8_t)(r ? (m >> r) | (m << (8 - r)) : m); }
static inline uint16_t bs_expand(uint8_t m)             /* each mask bit covers its two bits */
{ uint16_t x = 0; for (int j = 0; j < 8; j++) if ((m >> j) & 1) x |= (uint16_t)(3 << (2 * j)); return x; }
static inline uint16_t bs_mask16(uint16_t pat, int r) { return bs_expand(bs_rot8(bs_fold(pat), r & 7)); }
/* the slot's row of dots: its rotated pattern, or MSK's mask */
static inline uint16_t bs_row(const bs_ops *o, int k)
{ return o->op[k] == BS_MSK ? bs_mask16(o->pat, o->rot[k]) : bs_rot16(o->pat, o->rot[k]); }

/* the read address from the counter c, the slots in order (blue first) */
uint16_t bs_addr(uint16_t c, const bs_ops *o);
/* every bit pinned (AND and OR at one rotation, or any mix that fixes them all): the read head would stand still.
 * Bitsy makes that a freeze: the buffer stops recording and the last TIME loops. Each bit of the address depends
 * only on the same bit of the counter, so: pinned when the counter's all-zeros and all-ones give the same address */
static inline int bs_pinned(const bs_ops *o) { return bs_addr(0, o) == bs_addr(0xFFFF, o); }

typedef struct {
    int16_t *buf;                        /* the ring, a power of two long */
    uint32_t mask, fill;                 /* size - 1; samples written since init (up to the size) */
    uint32_t w;                          /* write index */
    uint32_t ph;                         /* the counter: the phase through one TIME, a full turn of 32 bits */
    uint32_t tick;                       /* CLOCK's accumulator, Q16 */
    uint32_t fw, fpos;                   /* frozen: the write index at the freeze, the loop's place */
    int16_t wet;                         /* the delay's output, held between CLOCK's ticks */
    uint8_t frozen;
    uint16_t c, a;                       /* the last tick's counter and read address (the screen's OUT row) */
    uint32_t inc_L, inc;                 /* the counter's step, 2^32 / L, and the L it is for (divided only when L moves) */
} bs_state;
typedef struct {
    uint32_t len;                        /* TIME as a delay length, 44.1 kHz samples */
    int32_t fb, mix;                     /* Q15 */
    uint32_t clk;                        /* the delay's sample rate, Q16 of 44.1 kHz (65536: every sample) */
    bs_ops ops;
} bs_params;

void bs_init(bs_state *s, int16_t *buf, uint32_t size);   /* size: a power of two */
void bs_render(bs_state *s, const bs_params *p, int16_t *x, int n);
uint32_t bs_len_at(const bs_state *s, const bs_params *p); /* TIME in CLOCK's samples, as the render uses it */
#endif
