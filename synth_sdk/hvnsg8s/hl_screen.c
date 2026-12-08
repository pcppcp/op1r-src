/* HEAVEN'S GATES (the LFO): its LFO page (GUI thread), drawn in code over an empty SVG, in the effect's layout:
 *   HEAVENS GATES at the top left, size 12 at (8, 5) (the stock font has no apostrophe); after it CLICK FOR SETTINGS in
 *   dim red, the red encoder's colour (its push opens the settings page), or on the settings page SETTINGS in orange
 *   the pattern window, x 8..312 (19 units a step, 9.5 for the two-bar patterns), the same on both pages: dark blue the
 *   full waveform, light blue the current range (window(), below), a white dot riding the light edge where the gate is
 *   now; under it the 16 (32) steps, the playing one white
 *   the main page's two rows of the four encoders: the page row boxed and bright, the Shift row dim; with Shift held the
 *   box and the colours move to the Shift row. A control a push made random reads ???, one STEP's segments have of
 *   their own CUST (0.27). The settings page: target,
 *   offset, trigger, polarity (as the main page, blue the long list, green amounts, white the short list); its Shift
 *   row is destination 2 (target 2, depth 2, rate 2, polarity 2; off until a target is picked), and with Shift held
 *   the window shows destination 2's range. Destination 2's dot rides at its own position: RATE 2 may differ
 * R246 draws LFO OFF over it while the slot's LFO is off. The page opens on the main page (the settings page closes
 * when the page has been away for 0.6 s: 400 ticks).
 * Copyright (C) 2026 the Heaven's Gates authors. GPL-3.0-or-later with the OP-1 firmware permission (see LICENSE and NOTICE). */
#include "op1_plugin.h"
#include "op1_synth.h"                                   /* the firmware text objects */
#include "seq/seq_text.h"
#include "hg_model.h"
#include "hl_words.h"
#include "hl_lfo.h"
#include "hl_steps.h"
#include "hl_store.h"
#pragma GCC push_options
#pragma GCC optimize("Os", "no-tree-loop-distribute-patterns")   /* GUI code: size, not speed; no memset / memcpy calls */

static const uint8_t C_WHITE[4] = { 0xFF, 0xFF, 0xFF, 0xFF }, C_BLUE[4] = { 0x69, 0x8E, 0xFF, 0xFF },
    C_GREEN[4] = { 0x00, 0xED, 0x95, 0xFF }, C_LGREY[4] = { 0xB0, 0xB0, 0xBC, 0xFF }, C_ORANGE[4] = { 0xFF, 0x5B, 0x37, 0xFF },
    C_GREY[4] = { 0x73, 0x74, 0x7F, 0xFF }, C_LEAK[4] = { 0x36, 0x4B, 0x92, 0xFF },
    C_NOW[4] = { 0x8C, 0x8C, 0x96, 0xFF },   /* the playing step's line, 55 % white (0.44, Tim: the dot is the main feedback) */
    D_BLUE[4] = { 0x44, 0x5C, 0xA6, 0xFF }, D_GREEN[4] = { 0x00, 0x9A, 0x61, 0xFF }, D_LGREY[4] = { 0x72, 0x72, 0x7A, 0xFF },
    D_ORANGE[4] = { 0xA6, 0x3B, 0x24, 0xFF },   /* the dims: 65 % of the brights (0.43, Tim's pick from 0.42's trial) */
    W_DIM[4] = { 0x2A, 0x37, 0x60, 0xFF }, D_LEAK[4] = { 0x15, 0x1C, 0x38, 0xFF };   /* STEP's other segments */
static const uint8_t *const BRIGHT[4] = { C_BLUE, C_GREEN, C_LGREY, C_ORANGE };
/* destination 2's playhead (0.18): quad's lilac, a pale blue-grey, where it is over black; black over the blues (0.19) */
static const uint8_t C_LILAC[4] = { 0xAE, 0xB1, 0xDC, 0xFF };
#ifdef OP1_HOST
const uint8_t *host_dot2 = C_LILAC;                     /* the preview tries other shades */
#define C_DOT2 host_dot2
#else
#define C_DOT2 C_LILAC
#endif
static const uint8_t *const DIM[4] = { D_BLUE, D_GREEN, D_LGREY, D_ORANGE };

/* geometry (screen units), as HEAVEN'S GATES */
#define WX0 8
#define WX1 312
#define WTOP OP1_Q10(35.5)                              /* the top of the window */
#define WFL OP1_Q10(60)                                 /* the floor line's top (1 unit thick) */
#define UL_Y OP1_Q10(63.5)                              /* the step lines */
static const int16_t COL_X[4] = { 14, 99, 183, 268 };
#define T_HEAD 12
#define T_LABEL 11
static const int16_t ROW_Y[2][2] = { { 77, 92 }, { 113, 128 } };
static const int32_t BOX_Y[2][2] = { { OP1_Q10(71), OP1_Q10(107) }, { OP1_Q10(107), OP1_Q10(143) } };
/* the target's knob dot after INST / DRUM / FX: the word's width at size 11 (the OP-1 font), units */
#define KNOB_D OP1_Q10(5.5)                             /* the knob's circle: its diameter, 3.5 units after the word, */
#define KNOB_CY(y) (OP1_Q10(y) + OP1_Q10(5.3))          /* centred on the capitals (0.2 + 10.2 / 2 below the text's y) */

/* text slots: each keeps its place, size and colour from its first use (both pages share the rows' slots) */
#define S_TITLE 0
#define S_SET 1                                         /* the header (0.34, Tim): SETTINGS lit, */
#define S_HINT 34                                       /* SETTINGS dim, */
#define S_STEPS 35                                      /* STEPS lit, STEPS dim, */
#define S_STEPS_D 36
#define S_LT 37                                         /* the "<" (a unit low: the font's sits a hair high) and PUSH */
#define S_PUSH 38
#define S_LABEL(row, col, part, dim) (2 + ((((row) * 4 + (col)) * 2 + (part)) * 2) + (dim))
#define NSLOTS 39
#ifdef OP1_HOST
void host_text(int x, int y, int size, int align, const char *s, const uint8_t *c);
#else
static uint32_t tobj[NSLOTS][OP1_TEXT_SIZE / 4];
static uint8_t tmade[NSLOTS];
static char tcache[NSLOTS][20];
static const int32_t ident[9] = { 1024, 0, 0, 0, 1024, 0, 0, 0, 1024 };
#endif
static void ntext(void *r, int slot, int x, int y, int size, int align, const char *s, const uint8_t *c)
{
    char b[20]; int n = 0;                              /* up to 19 characters ("click for settings": 18) */
    for (; s[n] && n < 19; n++) b[n] = (char)(s[n] >= 'A' && s[n] <= 'Z' ? s[n] + 32 : s[n]);
    b[n] = 0;
    if (slot >= NSLOTS) return;
#ifdef OP1_HOST
    (void)r; if (n) host_text(x, y, size, align, b, c);
#else
    if (!tmade[slot]) { if (!n) return; op1_text_ctor_a(tobj[slot], OP1_Q10(x), y, size, c, align); tmade[slot] = 1; }
    int same = 1;
    for (int i = 0; i <= n; i++) if (tcache[slot][i] != b[i]) { tcache[slot][i] = b[i]; same = 0; }
    if (!same) op1_text_set(tobj[slot], tcache[slot]);
    if (n) op1_text_draw(tobj[slot], r, ident);
#endif
}
/* WAS is SAW played backwards, so the page writes it as SAW in a mirror: WA, then a backward S (0.23, Tim). R246's
 * text draw only moves its glyphs (0.23 drew "saw" through a mirroring matrix and the OP-1 moved the word, unmirrored:
 * Tim's photo), so the S is drawn here with lines, built as the OP-1's S is: two half circles of half its width, top and
 * bottom, joined by a spine; here mirrored, with square ends as the font's strokes. WA and the S are SAW in a
 * mirror, so the S is fitted to Tim's close-ups of 0.25's WAS and of the stock SAW (0.26): the A-to-S centres as the
 * stock S-to-A (8.64 units), the stock S's ink box against the A, its 1.6 px strokes (0.25's 2 px read 26 % heavier
 * than the text; 0.24's 1.2 px grey). 0.24 and 0.25 stood at 21.96 and 20.55. */
#define BS_DX OP1_Q10(19.92)
#define BS_W  OP1_Q10(5.7)
#define BS_H  OP1_Q10(11.58)
#define BS_DY (-OP1_Q10(0.68))
#ifdef OP1_HOST
#define BS_LW OP1_Q10(1.65)                             /* line widths are device px: the preview's text weight (1.4 units) */
#else
#define BS_LW OP1_Q10(1.6)                              /* device px: the OLED's text strokes (Tim's close-ups) */
#endif
#define BS_CAP (BS_LW * 1024 / 2408)                    /* half a stroke in units (1.175 device px a unit): the square ends */
static const int16_t ARC_C[13] = { 1024, 989, 887, 724, 512, 265, 0, -265, -512, -724, -887, -989, -1024 };   /* 15 deg */
static const int16_t ARC_S[13] = { 0, 265, 512, 724, 887, 989, 1024, 989, 887, 724, 512, 265, 0 };
static void back_s(void *r, int x, int y, const uint8_t *c)
{
    const int32_t x0 = OP1_Q10(x) + BS_DX, y0 = OP1_Q10(y) + BS_DY, rr = BS_W / 2;
    op1_pt p[1 + 13 + 8 + 12 + 1];
    int n = 0;
    p[n++] = (op1_pt){ x0 + BS_W, y0 + BS_H - rr - BS_CAP };   /* the lower end's square cap */
    for (int i = 0; i < 13; i++)                        /* the bottom bowl: right, down round, to the left */
        p[n++] = (op1_pt){ x0 + rr + rr * ARC_C[i] / 1024, y0 + BS_H - rr + rr * ARC_S[i] / 1024 };
    const int32_t ax = x0, ay = y0 + BS_H - rr, bx = x0 + BS_W, by = y0 + rr, k = (BS_H - 2 * rr) / 2;
    for (int i = 1; i <= 8; i++) {                      /* the spine: up to the right, upright at both ends (cubic) */
        const int32_t t = i * 128, u = 1024 - t;        /* Q10 */
        const int32_t b0 = u * u / 1024 * u / 1024, b1 = 3 * u * u / 1024 * t / 1024, b2 = 3 * u * t / 1024 * t / 1024, b3 = t * t / 1024 * t / 1024;
        p[n++] = (op1_pt){ (b0 * ax + b1 * ax + b2 * bx + b3 * bx) / 1024,
                           (b0 * ay + b1 * (ay - k) + b2 * (by + k) + b3 * by) / 1024 };
    }
    for (int i = 1; i < 13; i++)                        /* the top bowl: up round, to the left */
        p[n++] = (op1_pt){ x0 + rr + rr * ARC_C[i] / 1024, y0 + rr - rr * ARC_S[i] / 1024 };
    p[n++] = (op1_pt){ x0, y0 + rr + BS_CAP };          /* the upper end's square cap */
    for (int i = 1; i < n; i++) op1_raster_line(r, &p[i - 1], &p[i], BS_LW, c);
}

static int32_t s_scale, s_xoff;
static int px_of(int32_t xq10) { return (int)((xq10 * s_scale / 1024 + s_xoff) >> 10); }
static int row_of(int32_t yq10) { return (int)((yq10 * s_scale / 1024 + 512) >> 10); }
static int32_t ux(int px) { return sq_unit((int32_t)px << 10, 1); }
static int32_t uy(int row) { return sq_unit((int32_t)row << 10, 0); }

static uint8_t gap[420];
#ifdef OP1_HOST
int host_screen;
#define CUR_SCREEN() host_screen
#else
#define CUR_SCREEN() (*(volatile int32_t *)0x018B65C8)          /* the current screen id (op1_input.screen) */
#endif
#ifdef OP1_HOST
int host_heavy;                                         /* the preview: the frame governor's 2-column drawing */
#define GFX_HEAVY() host_heavy
#else
#define GFX_HEAVY() op1_gfx_heavy()
#endif
static int win_wide = 1;                                /* how window() drew this frame: a column, or pairs when heavy */
/* a 1 px gap at each cycle start between two SQU cycles, which would otherwise run together into one block. Not at the
 * other shapes' (0.22, Tim's photos): FLIP turns TRI and SIN over, so their cycles meet at the top and the gap cut a
 * black line down through every peak; NORM's meet at the floor, where it showed nothing */
static void gaps(const hg_set *st, const hg_rolls *ro, const hg_cycles *c, int p0, int p1)
{
    for (int i = 0; i < p1 - p0 && i < (int)sizeof gap; i++) gap[i] = 0;
    for (int i = 0; i < c->n; i++) {
        const int k = i ? i - 1 : c->n - 1;                             /* the cycle that ends here */
        const int rs = st->rnd & HG_R_SHAPE;
        const int a = rs ? ro->shape[c->src[k]] % HG_SHAPE_N : st->shape, b = rs ? ro->shape[c->src[i]] % HG_SHAPE_N : st->shape;
        if (a != HG_SQU || b != HG_SQU) continue;
        const int g = px_of(OP1_Q10(WX0) + (c->at[i] % c->span) * (WX1 - WX0) / (64 * c->len)) - p0;
        if (g >= 0 && g < (int)sizeof gap) gap[g] = 1;
    }
}
static int32_t q_at(int px, int wide, const hg_cycles *c)   /* the pattern position (Q16 steps) under a column */
{
    int32_t q = (sq_unit(((int32_t)px << 10) + 512 * wide, 1) - OP1_Q10(WX0)) * 64 * c->len / (WX1 - WX0);
    return q < 0 ? 0 : (q > c->span - 1 ? c->span - 1 : q);
}
/* the window, both pages (0.15, Tim's sketch): the gate as a waveform filled from a line, dark blue the full waveform
 * (depth 100 %, no offset), light blue the current range (the set depth and offset). The window's height is the
 * target's whole reach (a knob's range, full level, 24 semitones). Filled from the target's own setting as an audio
 * waveform: the floor for +, the middle for +-, the top for - (0.29, Tim: the full waveform turned over, the light
 * coming down from the top; before, - drew the level up from the floor). Light from the offset's line to the current
 * waveform, dark the rest of the full one and the offset's strip. */
static int rowq(int32_t q15) { return row_of(WFL - ((q15 * (WFL - WTOP)) >> 15)); }   /* 0 = floor, 32767 = top */
static int32_t clamp15(int32_t v) { return v < 0 ? 0 : (v > 32767 ? 32767 : v); }
static void bar(void *r, int pa, int pb, int a, int b, const uint8_t *c) { if (pb > pa && a < b) sq_vbar(r, ux(pa), uy(a), ux(pb), uy(b), c); }
static void fill(void *r, int pa, int pb, int32_t a, int32_t b, const uint8_t *c)   /* between two levels (Q15) */
{
    a = clamp15(a); b = clamp15(b);
    if (a == b) return;
    bar(r, pa, pb, rowq(a > b ? a : b), rowq(a > b ? b : a), c);
}
static int32_t full_mod(const hl_dest *d, int32_t s)              /* hl_mod at depth 100 %, no offset (no struct copy: */
{                                                                 /* it would call memcpy, which the core doesn't export) */
    return d->pol == HL_NEG ? s - 32767 : d->pol == HL_POS ? s : s - 16384;
}
/* CUSTOM (0.27): each segment drawn with its own polarity, target and depth (hl_seg_dest), one run of columns at a
 * time; in STEP the segments but the selected one (sel: its start step) dimmed */
typedef struct { hl_dest d; int own, neg, off, dim; int32_t z, o; } segv;
static void seg_view(segv *v, const hl_cfg *cf, int which, const hl_steps *st, int src, int sel)
{
    hl_seg_dest(cf, st, which, src, &v->d, &v->own);
    v->off = v->d.target >= HL_OFF;
    v->neg = v->d.pol == HL_NEG;
    v->z = v->neg ? 32767 : v->d.pol == HL_POS ? 0 : 16384;          /* the own setting: levels are z + modulation */
    v->o = v->off ? 0 : (32767 * v->d.offset) / hl_range(v->d.target);
    v->dim = sel >= 0 && src != sel;
}
/* the full and the current level at q: f, l (Q15 of the window) */
static void levels(const segv *v, const hg_set *g, const hg_rolls *ro, const hg_cycles *c, int32_t q, int32_t *f, int32_t *l)
{
    int32_t gn;
    const int32_t w = hg_gate(g, ro, c, q, &gn);
    if (v->off) { *f = *l = v->z; return; }
    *f = clamp15(v->z + full_mod(&v->d, w));
    *l = clamp15(v->z + hl_mod_dest(&v->d, v->own ? (g->mode == HG_HOLD ? 32767 : w) : gn));
}
static void window(void *r, const hl_cfg *cf, int which, const hl_steps *st, const hg_rolls *ro, const hg_cycles *c, int sel)
{
    const int p0 = px_of(OP1_Q10(WX0)), p1 = px_of(OP1_Q10(WX1));
    const int wide = GFX_HEAVY() ? 2 : 1;
    win_wide = wide;                                    /* (the dots' invert reads the columns as drawn here) */
    gaps(&cf->g, ro, c, p0, p1);                        /* (SQU next to SQU only: 0.19 / 0.22, Tim, slits through the lobes) */
    segv sv[2];                                         /* the run's segment and the next one (no struct copies: memcpy) */
    int pa = p0, src0 = -1, cs = 0, rs = 0, srcc = -1;
    int32_t f0 = -1, l0 = -1;
    for (int px = p0; px <= p1; px += wide) {                           /* runs of equal columns, drawn at their end */
        const int i = px - p0, end = px >= p1;
        int32_t f = -2, l = -2;
        int src = -2;
        if (!end) {
            const int32_t q = q_at(px, wide, c);
            src = c->src[hg_cycle_of(c, q)];
            if (src != srcc) { cs = srcc < 0 ? 0 : cs ^ 1; seg_view(&sv[cs], cf, which, st, src, sel); srcc = src; }
            levels(&sv[cs], &cf->g, ro, c, q, &f, &l);
        }
        const int cut = !end && ((i < (int)sizeof gap && gap[i]) || (wide == 2 && i + 1 < (int)sizeof gap && gap[i + 1]));
        if (end || cut || src != src0 || rowq(f) != rowq(f0) || rowq(l) != rowq(l0)) {
            const segv *v0 = &sv[rs];
            if (f0 != -1 && !v0->off) {
                const uint8_t *lit = v0->dim ? W_DIM : C_BLUE, *dark = v0->dim ? D_LEAK : C_LEAK;
                fill(r, pa, px, v0->z, v0->z + v0->o, dark); fill(r, pa, px, v0->z, f0, dark); fill(r, pa, px, v0->z + v0->o, l0, lit);
            }
            pa = cut ? px + wide : px; f0 = f; l0 = l; src0 = src; rs = cs;
            if (cut) f0 = l0 = -1;
        }
    }
}

/* the playheads (0.15, Tim's idea): a small dot riding the light edge, where the pattern is and what the target gets
 * right now, 3 px on the default panel (2.4 units); not while a SHOT has stopped. 0.31 (Tim): a tail as Snake draws one,
 * TAIL_PX device columns of the path just behind it, as thick as the dot and joined where the path jumps, no fade.
 * Destination 2's (ww >= 0, Tim 0.19 / 0.31) is drawn a device pixel at a time as an invert: lilac over black, black
 * over anything the window drew there; destination 1's is all white. */
#define DOT_HEAD OP1_Q10(2.4)
#define TAIL_W OP1_Q10(1.7)                             /* the tail: 2 device px across its path (1.175 px a unit) */
#ifdef OP1_HOST
int host_tail = 10;                                     /* the preview tries other lengths */
#define TAIL_PX host_tail
#else
#define TAIL_PX 10
#endif
typedef struct { int off; int32_t z, o, f, l; } wcol;   /* what window() drew in a column */
static void win_col(wcol *wc, const hl_cfg *cf, int which, const hl_steps *st, const hg_rolls *ro, const hg_cycles *c, int32_t q)
{
    segv v;
    seg_view(&v, cf, which, st, c->src[hg_cycle_of(c, q)], -1);
    wc->off = v.off;
    if (v.off) return;
    levels(&v, &cf->g, ro, c, q, &wc->f, &wc->l);
    wc->z = v.z; wc->o = clamp15(v.z + v.o);
}
static int in_fill(int32_t a, int32_t b, int rr)          /* row rr inside what fill(a, b) drew: rows rowq(hi)..rowq(lo) */
{
    a = clamp15(a); b = clamp15(b);
    if (a == b) return 0;
    return rr >= rowq(a > b ? a : b) && rr < rowq(a > b ? b : a);
}
static int win_in(const wcol *w, int rr)                /* device row rr: drawn there by window() (0.32: its own rows) */
{
    if (w->off) return 0;
    return in_fill(w->z, w->o, rr) || in_fill(w->z, w->f, rr) || in_fill(w->o, w->l, rr);
}
static const uint8_t C_BLACK[4] = { 0x00, 0x00, 0x00, 0xFF };
static int32_t edge_y(const hl_cfg *cf, int which, const hl_steps *st, const hg_rolls *ro, const hg_cycles *c, int32_t q, int *off)
{                                                       /* the light edge at q (Q10 units), or *off */
    segv v; int32_t f, l;
    seg_view(&v, cf, which, st, c->src[hg_cycle_of(c, q)], -1);
    *off = v.off;
    if (v.off) return 0;
    levels(&v, &cf->g, ro, c, q, &f, &l);
    const int32_t y = WFL - ((l * (WFL - WTOP)) >> 15);
    return y > WFL + OP1_Q10(0.2) ? WFL + OP1_Q10(0.2) : y;
}
/* one device column of the dot or its tail: rows a..b, each its colour (ww: the window's destination, -1: all col) */
static void dot_col(void *r, int pc, int a, int b, const uint8_t *col, int ww, const hl_cfg *cf, const hl_steps *st,
                    const hg_rolls *ro, const hg_cycles *cw)
{
    wcol wc; wc.off = 1;
    if (ww >= 0) {                                      /* the window's column as window() drew it (0.32, Tim's photos: */
        const int p0 = px_of(OP1_Q10(WX0));             /* when heavy it draws pairs, sampled at the pair's middle, and a */
        const int i0 = (pc - p0) / win_wide * win_wide; /* cut leaves both blank; at a SQU or WAS jump a column apart */
        const int cut = (i0 >= 0 && i0 < (int)sizeof gap && gap[i0]) || (win_wide == 2 && i0 + 1 < (int)sizeof gap && gap[i0 + 1]);
        if (!cut) win_col(&wc, cf, ww, st, ro, cw, q_at(p0 + i0, win_wide, cw));   /* showed lilac over blue) */
    }
    for (int rr = a; rr < b; rr++) {
        const uint8_t *k = col;
        if (ww >= 0 && win_in(&wc, rr)) k = C_BLACK;
        sq_vbar(r, ux(pc), uy(rr), ux(pc + 1), uy(rr + 1), k);
    }
}
static void playhead(void *r, const hl_cfg *cf, int which, const hl_steps *st, const hg_rolls *ro, const hg_cycles *c, int32_t q,
                     const uint8_t *col, int ww, const hg_cycles *cw)
{
    if (q < 0) q = 0;
    if (q > c->span - 1) q = c->span - 1;
    int off;
    const int32_t y = edge_y(cf, which, st, ro, c, q, &off);
    if (off) return;
    if (ww < 0) cw = c;
    const int32_t su = OP1_Q10(WX1 - WX0) / c->len;                   /* Q10 units a step (32-bit only: no 64-bit */
    const int32_t x = OP1_Q10(WX0) + (q >> 16) * su + (((q & 0xFFFF) * su) >> 16);   /* division in the core) */
    const int p0 = px_of(OP1_Q10(WX0)), p1 = px_of(OP1_Q10(WX1)), n = p1 - p0;
    int hp = (int)(((DOT_HEAD * s_scale / 1024) + 512) >> 10);       /* the dot's width in device columns */
    if (hp < 1) hp = 1;
    const int h0 = px_of(x - DOT_HEAD / 2);
    /* the snake (0.33, Tim's photos: 0.32's slope-corrected columns stretched a jump's vertical past the top and the
     * floor): a brush TAIL_W square stamped every half device pixel along the path behind, oldest first, so a slope,
     * a flat and a SQU / WAS jump are all TAIL_W wide and end where the path does; each device column then drawn once
     * over the rows its stamps cover; then the dot over its head */
    const int tl = TAIL_PX < 0 ? 0 : (TAIL_PX > 40 ? 40 : TAIL_PX);
    int32_t ys[42]; uint8_t ok[42];
    const int cc = h0 + hp / 2;                                       /* the dot's middle column */
    for (int k = 0; k <= tl; k++) {                                   /* k columns behind it */
        if (!k) { ys[0] = y; ok[0] = 1; continue; }
        int pc = cc - k, o2;
        if (pc < p0) pc += n;                                         /* round the window's start to its end, as Snake */
        ys[k] = edge_y(cf, which, st, ro, c, q_at(pc, 1, c), &o2);   /* through a wall */
        ok[k] = (uint8_t)!o2;
    }
    const int nc = tl + 3;                                            /* columns cc - tl - 1 .. cc + 1 */
    int32_t lo[44], hi[44];
    for (int j = 0; j < nc; j++) { ((volatile int32_t *)lo)[j] = 0x7FFFFFFF; ((volatile int32_t *)hi)[j] = -0x7FFFFFFF; }   /* (no memset) */
    const int32_t hr = TAIL_W / 2, du = (ux(1) - ux(0)) / 2;         /* the brush's half height; half a device row */
    for (int k = tl; k >= 1; k--) {                                   /* the segment from k to k - 1 behind the dot */
        if (!ok[k] || !ok[k - 1]) continue;
        const int32_t ya = ys[k], dy = ys[k - 1] - ya;
        const int steps = 2 + (int)((dy < 0 ? -dy : dy) / (du > 0 ? du : 1));
        for (int i = 0; i <= steps; i++) {
            const int32_t xq = (int32_t)(cc - k) * 256 + 128 + 256 * i / steps;   /* Q8 columns, unwrapped */
            const int32_t yc = ya + dy * i / steps;
            const int c0 = (int)((xq >> 8) - (cc - tl - 1)) - ((xq & 255) < 128 ? 1 : 0);   /* the brush: 2 columns */
            for (int j = c0; j <= c0 + 1; j++) {
                if (j < 0 || j >= nc) continue;
                if (yc - hr < lo[j]) lo[j] = yc - hr;
                if (yc + hr > hi[j]) hi[j] = yc + hr;
            }
        }
    }
    for (int j = 0; j < nc; j++) {
        if (lo[j] > hi[j]) continue;
        int pc = cc - tl - 1 + j;
        if (pc < p0) pc += n;
        if (pc >= p1) continue;
        int a0 = row_of(lo[j]), b0 = row_of(hi[j]);
        if (b0 <= a0) b0 = a0 + 1;
        dot_col(r, pc, a0, b0, col, ww, cf, st, ro, cw);
    }
    for (int i = 0; i < hp; i++) dot_col(r, h0 + i, row_of(y - DOT_HEAD / 2), row_of(y + DOT_HEAD / 2), col, ww, cf, st, ro, cw);
}

/* the target knob's marker (Tim, 0.17): a filled circle in its encoder's colour, one bar a device column, each as tall
 * as the circle is there (Q4 device px: the square root takes a few dozen steps) */
static void knob_dot(void *r, int32_t cx, int32_t cy, const uint8_t *col)    /* the centre, Q10 units */
{
    const int32_t rq = ((KNOB_D / 2) * s_scale / 1024) >> 6, pcx = (cx * s_scale / 1024 + s_xoff) >> 6;
    for (int c = (pcx - rq) >> 4; c <= (pcx + rq) >> 4; c++) {
        const int32_t dx = (c << 4) + 8 - pcx, h2 = rq * rq - dx * dx;  /* from the column's middle */
        if (h2 <= 0) continue;
        int32_t h = 0;
        while ((h + 1) * (h + 1) <= h2) h++;
        const int32_t hu = (h << 6) * 1024 / s_scale;                  /* back to Q10 units */
        const int a = row_of(cy - hu), b = row_of(cy + hu);
        if (b > a) sq_vbar(r, ux(c), uy(a), ux(c + 1), uy(b), col);
    }
}

static void box(void *r, int32_t x0, int32_t y0, int32_t x1, int32_t y1, const uint8_t *c)
{
    const int32_t k = OP1_Q10(2.5);
    sq_linemin(r, x0 + k, y0, x1 - k, y0, 1024, c, 1); sq_linemin(r, x0 + k, y1, x1 - k, y1, 1024, c, 1);
    sq_linemin(r, x0, y0 + k, x0, y1 - k, 1024, c, 1); sq_linemin(r, x1, y0 + k, x1, y1 - k, 1024, c, 1);
    sq_rline(r, x0, y0 + k, x0 + k, y0, 1024, c); sq_rline(r, x1 - k, y0, x1, y0 + k, 1024, c);
    sq_rline(r, x1, y1 - k, x1 - k, y1, 1024, c); sq_rline(r, x0 + k, y1, x0, y1 - k, 1024, c);
}

/* amount / offset: "+100%", "-40%", "0%"; PITCH "+12 st" */
static void signed_val(char *p, int v, int semis)
{
    if (v) p = sq_cat(p, v < 0 ? "-" : "+");
    p = sq_num(p, (uint32_t)(v < 0 ? -v : v), 1);
    sq_cat(p, semis ? " st" : "%");
}
/* the target as a value: VOLUME, PITCH, INST / DRUM / FX + the knob's dot (returns its colour index, else -1), ENV A.. */
static int target_val(char *p, int t, int pos, int *dx)
{
    static const char *const env[4] = { "env a", "env d", "env s", "env r" };
    *dx = 0;
    if (t == HL_T_VOL) { sq_cat(p, "volume"); return -1; }
    if (t == HL_T_PITCH) { sq_cat(p, "pitch"); return -1; }
    if (t < HL_T_ENV0) { sq_cat(p, pos ? "drum" : "inst"); *dx = pos ? 31 : 26; return t - HL_T_ENG0; }
    if (t < HL_T_FX0) { sq_cat(p, env[t - HL_T_ENV0]); return -1; }
    sq_cat(p, "fx"); *dx = 13; return t - HL_T_FX0;
}

static hg_rolls rolls, erolls;
static uint8_t rolls_seed[4], rolls_ok;
static void screen_init(void *scr) { (void)scr; }
static const uint8_t ON_MAIN[8] = { 1, 1, 1, 0, 1, 1, 0, 0 }, ON_SET[8] = { 1, 1, 1, 1, 1, 1, 1, 1 };   /* STEP's own (0.27; 0.29
                                                                                                        * offset, pol 2) */
static const uint8_t ON_SPEC[8] = { 1, 0, 0, 0, 0, 0, 0, 0 }, ON_SPEC_SET[8] = { 0, 0, 1, 0, 0, 0, 1, 0 };   /* on RESET / CLEAR */
/* a value periods have of their own reads CUST, ??? while every period's came from a hold (0.35, Tim) or an older
 * version's push made it random (the rolls); 0: the knob's */
#define BLINK_BLOCKS 83u                                /* 120 ms */
static uint32_t mix32(uint32_t x) { x ^= x >> 16; x *= 0x7FEB352Du; x ^= x >> 15; x *= 0x846CA68Bu; x ^= x >> 16; return x; }
static const char *mixed(const hl_steps *st, int rn, int rbit, int what)
{
    if (st && hl_steps_any(st, what)) return (st->rnd & what) ? "???" : "cust";
    return (rn & rbit) ? "???" : 0;
}
static void depth_val(char *p, int v, int semis) { p = sq_num(p, (uint32_t)v, 1); sq_cat(p, semis ? " st" : "%"); }
static void screen_update(void *scr, int dt)
{
    op1_screen_draw(scr, dt);
    void *r = op1_raster();
    s_scale = op1_dev_scale(); s_xoff = op1_dev_xoff();
    const int pos = HL_PAGE_POS() & 1;
    const int16_t *w = HL_PAGE_WORDS(pos);
    if (!hl_match(w)) return;                           /* (the core shows this page only for our words) */
    hl_cfg cf;
    hl_read(&cf, w);
    if (!rolls_ok || rolls_seed[0] != cf.seed[0] || rolls_seed[1] != cf.seed[1] || rolls_seed[2] != cf.seed[2] || rolls_seed[3] != cf.seed[3]) {
        hl_rolls(&rolls, cf.seed);
        for (int k = 0; k < 4; k++) rolls_seed[k] = cf.seed[k];
        rolls_ok = 1;
    }
    const hl_ui_t *u = &hl_ui[pos];
    static uint32_t seen[2];                            /* the page opens on the main page: away for over 0.6 s */
    if (u->blocks - seen[pos] > 400u) { hl_page[pos] = 0; hl_step[pos] = 0; }
    seen[pos] = u->blocks;
    const int settings = hl_page[pos], step = hl_step[pos];
    /* CUSTOM (0.27): the sound's step set; the steps STEP shows (a named pattern's when it isn't CUSTOM) */
    const int place = hl_place_of(cf.g.pat);              /* (0.30: the steps are the place's, shared by every sound) */
    const hl_steps *st = hl_store_get(place);
    if (hl_ui[pos].blocks - hl_page_drawn >= 300u || hl_page_screen != CUR_SCREEN()) hl_latch = 0;   /* back: no latch */
    hl_page_screen = CUR_SCREEN(); hl_page_drawn = hl_ui[pos].blocks;   /* (the hold's input: this page is up) */
    static hl_steps named, cleared;
    const int spec = step && hl_sel[pos] >= HL_SEL_RESET ? hl_sel[pos] : 0;   /* STEP on RESET / CLEAR: the window */
    if (spec == HL_SEL_RESET) st = place < HL_NPAT ? 0 : hl_store_blank();   /* shows what the push gives */
    if (spec == HL_SEL_CLEAR) {                         /* (every step a period of its own) */
        const int n = st ? st->len : hl_pat_len(&cf.g, 0);
        hl_steps_init(&cleared, hl_steps_mask(n), n); st = &cleared;
        cf.depth = 0; cf.d2.depth = 0;                  /* (both depths 0) */
    }
    const hl_steps *vs = st;
    if (!vs) { hl_steps_init(&named, hl_pat_bits(&cf.g, 0), hl_pat_len(&cf.g, 0)); vs = &named; }
    const int rn = cf.g.rnd;                            /* the pushes' (???) */
    const hg_rolls *ro = &rolls;
    if (st) { hl_steps_rolls(&erolls, &cf.g.rnd, &cf.g, &rolls, st); ro = &erolls; }   /* the segments' own shapes, widths */
    const int sel = step && !spec ? hl_seg_start(vs, hl_sel[pos] % vs->len) : -1;
    static hg_cycles c, c2;                             /* the pattern, for destination 1's pass and for destination 2's */
    const uint32_t bits = hl_pat_bits(&cf.g, st);
    const int len = hl_pat_len(&cf.g, st);
    const int rot = hg_rotation(&cf.g, &rolls, u->pass);
    const int on2 = cf.d2.target != HL_OFF || (st && hl_steps_any(st, HL_S_TARGET2));
    hg_cycles_build(&c, bits, len, rot, cf.g.swing);
    if (on2) hg_cycles_build(&c2, bits, len, hg_rotation(&cf.g, &rolls, u->pass2), cf.g.swing);

    ntext(r, S_TITLE, 8, 5, T_HEAD, 0, "heavens gates", C_WHITE);              /* ends at x 120 */
    /* the header (0.34, Tim): what the pushes toggle, bright while on: STEPS (blue), SETTINGS (red), then <PUSH in dark
     * grey; the size and height of 0.33's CLICK FOR SETTINGS. STEPS at 129, <PUSH ending at the window's right edge,
     * SETTINGS in the middle (widths from the font model: steps 38.6, settings 60.2, <push 36.0) */
    ntext(r, S_STEPS, 129, 6, T_LABEL, 0, step ? "steps" : "", C_BLUE);
    ntext(r, S_STEPS_D, 129, 6, T_LABEL, 0, step ? "" : "steps", D_BLUE);
    ntext(r, S_SET, 191, 6, T_LABEL, 0, settings ? "settings" : "", C_ORANGE);
    ntext(r, S_HINT, 191, 6, T_LABEL, 0, settings ? "" : "settings", D_ORANGE);
    ntext(r, S_LT, 275, 7, T_LABEL, 0, "<", D_LGREY);
    ntext(r, S_PUSH, 281, 6, T_LABEL, 0, "push", D_LGREY);
    const int sh = op1_shift_held() || hl_latch ? 1 : 0;   /* held, or latched (0.38) */
    const int show2 = settings && sh && on2;            /* settings + Shift: destination 2's range */
    const hg_cycles *cw = show2 ? &c2 : &c;
    window(r, &cf, show2, st, ro, cw, sel);
    {                                                   /* the playheads: destination 2's first, destination 1's (white) over it */
        if (on2 && !u->still2) playhead(r, &cf, 1, st, ro, &c2, u->q2, C_DOT2, show2, cw);   /* at its own position (RATE 2) */
        if (!u->still) playhead(r, &cf, 0, st, ro, &c, u->q, C_WHITE, -1, 0);
    }
    {   /* the step lines (0.27, Tim): one line a segment, the steps it ties joined, a gap where the next one starts (the
         * pattern's starts on the grid as the window has them: step g starts one when bit (g - rotate) is set); the
         * playing step's line over it (C_NOW, 0.44); in STEP the selected segment's line blue instead */
        const int32_t su = OP1_Q10(WX1 - WX0) / len;
        const int m = len - 1;
#define STARTS(g) ((bits >> (((g) - rot) & m)) & 1)
        for (int a = 0; a < len; ) {
            int b = a + 1;
            while (b < len && !STARTS(b)) b++;
            const int mine = step && (((a - rot) & m) == sel || (!STARTS(a) && hl_seg_start(vs, (a - rot) & m) == sel));
            if (mine) sq_linemin(r, OP1_Q10(WX0) + a * su, UL_Y, OP1_Q10(WX0) + b * su - OP1_Q10(1), UL_Y, 2048, C_BLUE, 2);
            else sq_linemin(r, OP1_Q10(WX0) + a * su, UL_Y, OP1_Q10(WX0) + b * su - OP1_Q10(1), UL_Y, 1024, C_GREY, 1);
            a = b;
        }
        if (!step && u->step < len) {
            const int i = u->step, gap = i + 1 >= len || STARTS(i + 1);
            sq_linemin(r, OP1_Q10(WX0) + i * su, UL_Y, OP1_Q10(WX0) + (i + 1) * su - (gap ? OP1_Q10(1) : 0), UL_Y, 2048, C_NOW, 2);
        }
#undef STARTS
    }

    char v[8][12];
    for (int i = 0; i < 8; i++) v[i][0] = 0;
    const char *const *names;
    const uint8_t *on = 0;                              /* STEP: what turns here (the rest dimmed) */
    int dot = -1, dot_dx = 0, dot2 = -1, dot2_dx = 0, shape_shown = -1;
    static const char *const pol[HL_POL_N] = { "-", "+-", "+" };
    hl_dest s1, s2; int own1 = 0, own2 = 0;              /* STEP: the selected segment's destinations */
    if (sel >= 0) { hl_seg_dest(&cf, st, 0, sel, &s1, &own1); hl_seg_dest(&cf, st, 1, sel, &s2, &own2); }
    const int ha = sel >= 0 && st ? st->has[sel] : 0;
    const int rd = st ? st->rnd & ha : 0;               /* STEP: the period's values from a hold read ??? too (0.36, Tim) */
    const char *x;
    char sv[12]; sv[0] = 0;                             /* STEP: the period picked, "2 of 5" (Tim), counted as the window */
    if (spec) sq_cat(sv, spec == HL_SEL_RESET ? "reset" : "clear");   /* has them, or RESET / CLEAR */
    else if (step) {
        int n = 1;
        for (int a = 0; a < vs->len; a++) if (((vs->starts >> a) & 1) && ((a + rot) & (len - 1)) < ((sel + rot) & (len - 1))) n++;
        char *p = sq_num(sv, (uint32_t)n, 1); p = sq_cat(p, " of "); sq_num(p, (uint32_t)hl_seg_count(vs), 1);
    }
    if (!settings) {
        static const char *const main_names[8] = { "pattern", "depth", "shape", "mode", "rate", "width", "rotate", "swing" };
        static const char *const step_names[8] = { "step", "depth", "shape", "mode", "tie", "width", "rotate", "swing" };   /* (Tim: steps on the page, periods in the manual) */
        static const char *const modes[HG_MODE_N] = { "flip", "norm", "hold" };
        names = step ? step_names : main_names;
        sq_cat(v[3], modes[cf.g.mode % HG_MODE_N]);
        if (rn & HG_R_ROT) sq_cat(v[6], "???");
        else { char *p = cf.g.rot ? sq_cat(v[6], cf.g.rot < 0 ? "-" : "+") : v[6]; sq_num(p, (uint32_t)(cf.g.rot < 0 ? -cf.g.rot : cf.g.rot), 1); }
        { char *p = sq_num(v[7], cf.g.swing, 1); sq_cat(p, "%"); }
        if (spec) { on = ON_SPEC; sq_cat(v[0], sv); }   /* (the periods' values blank) */
        else if (step) {                                /* the selected period: its own values or what it plays */
            on = ON_MAIN;
            const int L = hl_seg_len(vs, sel);
            char *p = sq_cat(v[0], sv);
            if ((rd & HL_S_DEPTH) || (!own1 && (rn & HG_R_DEPTH))) sq_cat(v[1], "???");   /* (an older sound's roll too) */
            else depth_val(v[1], s1.depth, s1.target == HL_T_PITCH);
            if ((rd & HL_S_SHAPE) || (!(ha & HL_S_SHAPE) && (rn & HG_R_SHAPE))) sq_cat(v[2], "???");
            else { shape_shown = (ha & HL_S_SHAPE) ? st->shape[sel] : cf.g.shape; sq_cat(v[2], hg_shape_name[shape_shown]); }
            p = sq_num(v[4], (uint32_t)L, 1); sq_cat(p, L == 1 ? " step" : " steps");
            if ((rd & HL_S_WIDTH) || (!(ha & HL_S_WIDTH) && (rn & HG_R_WIDTH))) sq_cat(v[5], "???");
            else { p = sq_num(v[5], (uint32_t)((ha & HL_S_WIDTH) ? st->width[sel] : (cf.g.width * 100 + 16383) >> 15), 1); sq_cat(p, "%"); }
        } else {                                        /* a value some segments have of their own reads CUST (0.27, Tim) */
            {                                           /* "01 class", "08 cust" edited, "user 03" (Tim, 0.30) */
                char *p = v[0];
                if (place >= HL_NPAT) { p = sq_cat(p, "user "); sq_num(p, (uint32_t)(place - HL_NPAT + 1), 2); }
                else { p = sq_num(p, (uint32_t)(place + 1), 2); p = sq_cat(p, " "); sq_cat(p, hl_store_custom(place) ? "cust" : hl_place_name(place)); }
            }
            if ((x = mixed(st, rn, HG_R_DEPTH, HL_S_DEPTH))) sq_cat(v[1], x);
            else depth_val(v[1], cf.depth, cf.target == HL_T_PITCH);
            if ((x = mixed(st, rn, HG_R_SHAPE, HL_S_SHAPE))) sq_cat(v[2], x);
            else { shape_shown = cf.g.shape; sq_cat(v[2], hg_shape_name[cf.g.shape]); }
            hl_rate_text(v[4], cf.rate);
            if ((x = mixed(st, rn, HG_R_WIDTH, HL_S_WIDTH))) sq_cat(v[5], x);
            else { char *p = sq_num(v[5], (uint32_t)((cf.g.width * 100 + 16383) >> 15), 1); sq_cat(p, "%"); }
        }
    } else {
        static const char *const set_names[8] = { "target", "offset", "trigger", "pol 1",   /* as the main page (0.17): blue */
                                                  "target 2", "depth 2", "rate 2", "pol 2" };   /* the long list, green amounts, white the short list; Shift: destination 2 (0.18) */
        static const char *const trig[HL_TRIG_N] = { "sync", "key", "mono", "shot" };
        static const char *const set_step_names[8] = { "target", "offset", "step", "pol 1", "target 2", "depth 2", "step", "pol 2" };
        names = step ? set_step_names : set_names;      /* STEP: white picks the period, on both rows (Tim, 0.31) */
        sq_cat(v[2], cf.trig == HL_SYNC && cf.free ? "free" : trig[cf.trig]);   /* SYNC at a free rate runs on its own */
        signed_val(v[1], cf.offset, cf.target == HL_T_PITCH);
        if (cf.rate2 == HL_SAME) sq_cat(v[6], "same"); else hl_rate_text(v[6], cf.rate2);   /* rate 2 (0.20) */
        sq_cat(v[7], pol[cf.d2.pol]);
        if (step) { sq_cat(v[2], sv); sq_cat(v[6], sv); }   /* (TRIGGER and RATE 2 are the pattern's: not here) */
        if (spec) { on = ON_SPEC_SET; v[1][0] = v[7][0] = 0; }   /* RESET / CLEAR: the periods' values blank */
        else if (step) {                                /* the selected period's target, offset, polarity, target 2, depth 2,
                                                         * polarity 2 */
            on = ON_SET;
            if (rd & HL_S_TARGET) sq_cat(v[0], "???"); else dot = target_val(v[0], s1.target, pos, &dot_dx);
            if (rd & HL_S_OFS) sq_cat(v[1], "???"); else signed_val(v[1], s1.offset, s1.target == HL_T_PITCH);
            sq_cat(v[3], (rd & HL_S_POL) ? "???" : pol[s1.pol]);
            sq_cat(v[7], (rd & HL_S_POL2) ? "???" : pol[s2.pol]);
            if (rd & HL_S_TARGET2) sq_cat(v[4], "???");
            else if (s2.target >= HL_OFF) sq_cat(v[4], "off");
            else dot2 = target_val(v[4], s2.target, pos, &dot2_dx);
            if (s2.target < HL_OFF) { if (rd & HL_S_DEPTH2) sq_cat(v[5], "???"); else depth_val(v[5], s2.depth, s2.target == HL_T_PITCH); }
        } else {
            if ((x = mixed(st, 0, 0, HL_S_TARGET))) sq_cat(v[0], x);
            else dot = target_val(v[0], cf.target, pos, &dot_dx);
            if ((x = mixed(st, 0, 0, HL_S_OFS))) sq_cat(v[1], x);
            if ((x = mixed(st, 0, 0, HL_S_POL2))) sq_cat(v[7], x);
            sq_cat(v[3], (x = mixed(st, 0, 0, HL_S_POL)) ? x : pol[cf.pol]);
            if ((x = mixed(st, 0, 0, HL_S_TARGET2))) sq_cat(v[4], x);
            else if (cf.d2.target == HL_OFF) sq_cat(v[4], "off");   /* destination 2: off until a target is picked */
            else dot2 = target_val(v[4], cf.d2.target, pos, &dot2_dx);
            if ((x = mixed(st, 0, 0, HL_S_DEPTH2))) sq_cat(v[5], x);
            else if (cf.d2.target != HL_OFF) depth_val(v[5], cf.d2.depth, cf.d2.target == HL_T_PITCH);
        }
        if (!on2) { if (!step) v[6][0] = 0; v[7][0] = 0; }                /* destination 2 off everywhere: its rate and polarity blank */
    }
    {   /* the holds (0.36, Tim): past 0.4 s the held value spins, three random characters about 17 times a second (a
         * slot machine); its release blinks it off twice, 120 ms off, on, off (the first time too) */
        const uint32_t now = u->blocks;
        int f = -1;
        if (hl_hold.down && hl_hold.pos == pos && now - hl_hold.t0 >= HL_HOLD_BLOCKS) {
            f = hl_hold_field(settings, hl_hold.knob, hl_hold.shift);
            if (f >= 0) {
                static const char spin[] = "!#%*+-/0123456789:<=>?abcdefghijklmnopqrstuvwxyz";   /* the font's (no , .) */
                const uint32_t tick = now / 40u;          /* 58 ms */
                for (int k = 0; k < 3; k++) v[f][k] = spin[mix32(tick * 3u + (uint32_t)k + 1u) % (sizeof spin - 1)];
                v[f][3] = 0;
            }
        } else if (hl_rolled.live && hl_rolled.pos == pos && hl_rolled.settings == settings && hl_rolled.field < 8) {
            const uint32_t d = now - hl_rolled.t;
            if (d < BLINK_BLOCKS || (d >= 2 * BLINK_BLOCKS && d < 3 * BLINK_BLOCKS)) { f = hl_rolled.field; v[f][0] = 0; }
        }
        if (f >= 0) {                                   /* (its own drawing goes with the text: WAS's S, a target's circle) */
            if (!settings && f == 2) shape_shown = -1;
            if (settings && f == 0) dot = -1;
            if (settings && f == 4) dot2 = -1;
        }
    }
    for (int row = 0; row < 2; row++) {
        for (int i = 0; i < 4; i++) {
            const int lit = row == sh && (!on || on[row * 4 + i]);
            const uint8_t *col = lit ? BRIGHT[i] : DIM[i];
            ntext(r, S_LABEL(row, i, 0, !lit), COL_X[i], ROW_Y[row][0], T_LABEL, 0, names[row * 4 + i], col);
            const int mir = !settings && row == 0 && i == 2 && shape_shown == HG_WAS;
            ntext(r, S_LABEL(row, i, 1, !lit), COL_X[i], ROW_Y[row][1], T_LABEL, 0, mir ? "wa" : v[row * 4 + i], col);
            if (mir) back_s(r, COL_X[i], ROW_Y[row][1], col);   /* WA, then the backward S */
        }
    }
    if (dot >= 0)                                       /* the target knob's circle, in its encoder's colour */
        knob_dot(r, OP1_Q10(COL_X[0] + dot_dx + 3.5) + KNOB_D / 2, KNOB_CY(ROW_Y[0][1]), sh ? DIM[dot] : BRIGHT[dot]);
    if (dot2 >= 0)
        knob_dot(r, OP1_Q10(COL_X[0] + dot2_dx + 3.5) + KNOB_D / 2, KNOB_CY(ROW_Y[1][1]), sh ? BRIGHT[dot2] : DIM[dot2]);
    box(r, OP1_Q10(WX0) - OP1_Q10(0.5), BOX_Y[sh][0], OP1_Q10(WX1) + OP1_Q10(0.5), BOX_Y[sh][1], C_LGREY);
}
#pragma GCC pop_options

const op1_screen_t SCREEN_heavensgates = { screen_init, screen_update };
