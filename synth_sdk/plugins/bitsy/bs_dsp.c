/* Bitsy: the delay (see bs_dsp.h). A ring is written at CLOCK's rate, 12 bits a sample. A counter runs through each
 * TIME as 16 bits (bit 15 flips every half TIME, bit 0 every 65536th): the operators bend it, and the read head sits
 * that far from the clean delay, scaled to TIME. A bent address below the counter reads further back (repeats), one
 * above it nearer (skips ahead); the read is always between one and two TIMEs back, so the ring holds 2 x TIME.
 *   read = write - L + (addr - counter) x L / 65536
 * No interpolation and no filter on the way in or out: CLOCK aliases, as a sampler run slow does.
 * Copyright (C) 2026 the Bitsy authors. GPL-3.0-or-later with the OP-1 firmware permission. */
#include "bs_dsp.h"

/* the slots as constants for a block: what each ANDs, ORs or XORs with, or MSK's mask */
typedef struct { uint8_t op[4]; uint16_t m[4]; } bs_plan;
static void plan_of(bs_plan *pl, const bs_ops *o)
{
    for (int k = 0; k < 4; k++) {
        pl->op[k] = o->op[k];
        pl->m[k] = o->op[k] == BS_MSK ? bs_mask16(o->pat, o->rot[k]) : bs_rot16(o->pat, o->rot[k]);
    }
}
static inline uint16_t addr_of(uint16_t c, const bs_plan *pl)
{
    uint16_t a = c;
    for (int k = 0; k < 4; k++) {
        const uint16_t m = pl->m[k];
        switch (pl->op[k]) {
        case BS_AND: a &= m; break;
        case BS_OR: a |= m; break;
        case BS_XOR: a ^= m; break;
        case BS_MSK: a = (uint16_t)((a & m) | (c & ~m)); break;
        default: break;
        }
    }
    return a;
}
uint16_t bs_addr(uint16_t c, const bs_ops *o) { bs_plan pl; plan_of(&pl, o); return addr_of(c, &pl); }

void bs_init(bs_state *s, int16_t *buf, uint32_t size)
{
    s->buf = buf; s->mask = size - 1; s->fill = 0; s->w = 0; s->ph = 0; s->tick = 0;
    s->fw = 0; s->fpos = 0; s->wet = 0; s->frozen = 0; s->c = 0; s->a = 0; s->inc_L = 0; s->inc = 0;
}

uint32_t bs_len_at(const bs_state *s, const bs_params *p)
{
    uint32_t L = p->clk >= 65536 ? p->len : (p->len * (p->clk >> 8)) >> 8;   /* len x clk / 65536 (len < 2^20) */
    const uint32_t mx = (s->mask + 1) / 2 - 1;
    return L < 2 ? 2 : L > mx ? mx : L;
}

/* The sample loop, squeezed and bit-exact (a checksum of every setting's output, old against new). The slots fold
 * into two constants (each address bit is its counter bit kept, flipped or pinned: a = (c & K) ^ X), every product is
 * 16 x 16 (one cycle; a 32-bit one takes several), the state sits in registers, and a loop copy per case (freeze, full
 * CLOCK, the ring filled) leaves no switch or test in the loop that the block decides */
static inline int32_t mn(int32_t a, int32_t b) { return a < b ? a : b; }
static inline int32_t mx(int32_t a, int32_t b) { return a > b ? a : b; }
static inline int32_t sat(int32_t v) { return mn(mx(v, -32768), 32767); }   /* MIN and MAX, no branch */
#ifdef __bfin__
#define H16(v) __asm__ ("" : "+d"(v))            /* GCC sees a 16-bit register: its 16 x 16 multiply, not the 32-bit */
#else
#define H16(v) ((void)0)
#endif
typedef struct {
    uint32_t L, clk, inc, mask, size;
    uint16_t K, X;                       /* the address: (c & K) ^ X */
    uint16_t Lm;                         /* L, or L / 8 when it's long (the product stays in 32 bits) */
    int32_t sh;                          /* 16, or 13 for L / 8 */
    int16_t fb;                          /* Q15, up to 95 % */
    uint16_t mx, dr;                     /* the mix's wet and dry, 0..32768 (in x dr + wet x mx: in + (wet - in) x mix) */
} bs_blk;
static inline __attribute__((always_inline)) void run(bs_state *s, const bs_blk *b, int16_t *x, int n, const int pin,
                                                      const int full, const int filled)
{
    int16_t *const buf = s->buf;
    const uint32_t L = b->L, mask = b->mask;
    uint32_t tick = s->tick, ph = s->ph, w = s->w, fill = s->fill, fw = s->fw, fpos = s->fpos;
    int16_t wet = s->wet;
    uint8_t frozen = s->frozen;
    uint16_t lc = s->c, la = s->a;
    for (int i = 0; i < n; i++) {
        const int32_t in = x[i];
        int t = 1;                                       /* full CLOCK: a tick every sample (tick stays put) */
        if (!full) { tick += b->clk; t = tick >= 65536; if (t) tick -= 65536; }
        if (t) {
            uint16_t c = (uint16_t)(ph >> 16);
            H16(c);
            if (pin) {                                   /* the freeze: loop the last TIME, record nothing */
                if (!frozen) { frozen = 1; fw = w; fpos = 0; }
                if (fpos >= L) fpos = 0;
                const uint32_t rd = fw - L + fpos++;
                wet = L <= fill ? buf[rd & mask] : 0;
                la = c;
            } else {
                frozen = 0;
                const uint16_t a = (uint16_t)((c & b->K) ^ b->X);
                /* (a - c) x Lm as two unsigned 16 x 16 products (each < 2^31) */
                const int32_t off = ((int32_t)((uint32_t)a * b->Lm) - (int32_t)((uint32_t)c * b->Lm)) >> b->sh;
                const uint32_t rd = w - L + (uint32_t)off, back = w - rd;
                const int16_t r = buf[rd & mask];
                wet = filled || back <= fill ? r : 0;            /* filled: back < 2 L < the ring, always */
                const int32_t v = sat(in + (((int32_t)wet * b->fb) >> 15));
                buf[w & mask] = (int16_t)(v & ~15);      /* 12 bits */
                w++;
                if (!filled) fill += fill < b->size;
                la = a;
            }
            lc = c;
            ph += b->inc;
        }
        /* in + (wet - in) x mix / 2^15, floored, lies between in and wet: no saturation needed */
        int16_t wo = wet;
        uint16_t m = b->mx;
        H16(wo); H16(m);
        x[i] = (int16_t)(((int32_t)(int16_t)in * b->dr + (int32_t)wo * m) >> 15);
    }
    s->tick = tick; s->ph = ph; s->w = w; s->fill = fill; s->fw = fw; s->fpos = fpos;
    s->wet = wet; s->frozen = frozen; s->c = lc; s->a = la;
}

void bs_render(bs_state *s, const bs_params *p, int16_t *x, int n)
{
    bs_blk b;
    b.L = bs_len_at(s, p);
    if (b.L != s->inc_L) { s->inc_L = b.L; s->inc = 0xFFFFFFFFu / b.L; }   /* the division only when TIME moves */
    b.inc = s->inc; b.mask = s->mask; b.size = s->mask + 1; b.clk = p->clk;
    const int big = b.L >= 32768;                        /* (addr - counter) x L in 32 bits: L / 8 when it's long */
    b.Lm = (uint16_t)(big ? b.L >> 3 : b.L);
    b.sh = big ? 13 : 16;
    bs_plan pl;
    plan_of(&pl, &p->ops);                               /* once a block: the slots' constants (0.3: was per sample) */
    const uint16_t a0 = addr_of(0, &pl), a1 = addr_of(0xFFFF, &pl);
    b.X = a0; b.K = (uint16_t)(a0 ^ a1);                 /* each bit: the counter's bit 0 gives X's, 1 gives a1's */
    const int pin = b.K == 0;
    b.fb = (int16_t)p->fb;
    const int32_t mix = p->mix >= 32767 ? 32768 : p->mix;   /* full: the wet alone */
    b.mx = (uint16_t)mix; b.dr = (uint16_t)(32768 - mix);
    const int full = p->clk >= 65536, filled = s->fill >= b.size;   /* the ring full (after 6 s): nothing to check */
    if (pin) { if (full) run(s, &b, x, n, 1, 1, 0); else run(s, &b, x, n, 1, 0, 0); }
    else if (filled) { if (full) run(s, &b, x, n, 0, 1, 1); else run(s, &b, x, n, 0, 0, 1); }
    else { if (full) run(s, &b, x, n, 0, 1, 0); else run(s, &b, x, n, 0, 0, 0); }
}
