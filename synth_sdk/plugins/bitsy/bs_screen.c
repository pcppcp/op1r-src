/* BITSY: the screen (GUI thread), in Sketch+'s layout (one row of the four encoders in its box, Shift swaps it):
 *   BITSY at the top left, size 12 at (8, 5); OPERATORS in orange where Heaven's Gates has SETTINGS (dim, bright while
 *     the Operators Page is open), <PUSH in dark grey
 *   the canvas (0.2): a row of 16 dots for each slot, in its knob's colour (blue, green, white, orange), bit 15 at the
 *     left, a small gap every 4 bits, bright 1, dim 0; MSK's row is its mask, lit in pairs; a slot that's OFF dimmer
 *     still. A size-9 label at each row's end names its operator. Under them the OUT row: the read address now, in
 *     pure white (Tim: it pops), its 0 bits dim, labelled OUT
 *   the row (0.3, Tim): the pattern's nibbles 11 10 01 00, each as 4 bits; Shift (held or latched): TIME FEEDBACK
 *     CLOCK MIX; the
 *     Operators Page: each slot's operator (bright, dim when OFF) and rotation (dim; bright with Shift, which edits it)
 *   "fx off" over a veil while the effect doesn't run (as PLATE's)
 * The Shift latch (every plugin; an FX gets no keys, so it's watched from here, as WOOF): Shift pressed and let go
 * within 250 ms, nothing turned meanwhile, latches the Shift layer; another tap lets go, and so does leaving the page.
 * Hold (bs_fx.h): while Shift is held or latched, or the Operators Page is open, the live words are parked mid-range
 * and each turn is read as steps from there. Shift: a turn steps that knob's delay setting. The Operators Page: a turn picks
 * that slot's operator (OFF AND OR XOR MSK, no wrap); with Shift it rotates it.
 * On the master it keeps R246's M1 / M2 memory records in step with the words (mem_sync, as WOOF and the trance gate FX).
 * Copyright (C) 2026 the Bitsy authors. GPL-3.0-or-later with the OP-1 firmware permission. */
#include "op1_plugin.h"
#include "op1_synth.h"
#include "compat/kn_screen.h"                          /* op1r: kennel's seq/seq_text.h + helpers */
#include "bs_dsp.h"
#include "bs_fx.h"
#pragma GCC push_options
#pragma GCC optimize("Os", "no-tree-loop-distribute-patterns")   /* GUI code: size, not speed; no memset / memcpy calls */

static const uint8_t C_WHITE[4] = { 0xFF, 0xFF, 0xFF, 0xFF }, C_BLUE[4] = { 0x69, 0x8E, 0xFF, 0xFF },
    C_GREEN[4] = { 0x00, 0xED, 0x95, 0xFF }, C_LGREY[4] = { 0xB0, 0xB0, 0xBC, 0xFF }, C_ORANGE[4] = { 0xFF, 0x5B, 0x37, 0xFF },
    C_VEIL[4] = { 0x00, 0x00, 0x00, 0x5A },
    /* dim text and labels: 65 % of bright (style guide, Tim 2026-12-02) */
    D_BLUE[4] = { 0x44, 0x5C, 0xA6, 0xFF }, D_GREEN[4] = { 0x00, 0x9A, 0x61, 0xFF }, D_LGREY[4] = { 0x72, 0x72, 0x7A, 0xFF },
    D_ORANGE[4] = { 0xA6, 0x3B, 0x24, 0xFF },
    /* the dots keep the old ~40 % dim: a clear bit must still read as off next to a set one */
    K_BLUE[4] = { 0x2A, 0x37, 0x60, 0xFF }, K_GREEN[4] = { 0x0B, 0x5A, 0x3D, 0xFF }, K_LGREY[4] = { 0x48, 0x48, 0x4F, 0xFF },
    K_ORANGE[4] = { 0x6A, 0x2A, 0x1E, 0xFF }, K_WHITE[4] = { 0x48, 0x48, 0x4F, 0xFF },
    F_BLUE[4] = { 0x11, 0x17, 0x29, 0xFF }, F_GREEN[4] = { 0x00, 0x26, 0x18, 0xFF }, F_LGREY[4] = { 0x1C, 0x1C, 0x1E, 0xFF },
    F_ORANGE[4] = { 0x29, 0x0F, 0x09, 0xFF };
static const uint8_t *const BRIGHT[4] = { C_BLUE, C_GREEN, C_LGREY, C_ORANGE };
static const uint8_t *const DIM[4] = { D_BLUE, D_GREEN, D_LGREY, D_ORANGE };
static const uint8_t *const KDIM[4] = { K_BLUE, K_GREEN, K_LGREY, K_ORANGE };   /* a dot: clear bit, or set bit of a row that's off */
static const uint8_t *const FAINT[4] = { F_BLUE, F_GREEN, F_LGREY, F_ORANGE };   /* a clear dot of a row that's off */

/* geometry (screen units) */
static const int16_t COL_X[4] = { 14, 99, 183, 268 };   /* the encoder columns, as Sketch+ and Heaven's Gates */
#define ROW_Y0 113                                      /* names */
#define ROW_Y1 128                                      /* values */
#define BOX_Y0 OP1_Q10(107)
#define BOX_Y1 OP1_Q10(143)
#define DOT_X0 16                                       /* bit 15's dot; 13 units apart, 6 more between nibbles (0.2: */
#define DOT_DX 13                                       /* moved left and tightened for the labels) */
#define DOT_GAP 6
static const int16_t DOT_Y[5] = { 31, 45, 59, 73, 91 }; /* the slots blue .. orange, OUT */
#define LABEL_X 254                                     /* the rows' labels, size 9, their caps centred on the dots */
#define LABEL_SIZE 9
#define LABEL_DY 4
#define DOT_R OP1_Q10(2)                                /* a dot: 4 units across, its corners rounded off */
#define DOT_C OP1_Q10(1.2)
#define T_TITLE 16                                      /* FX OFF */
#define PARK_STEP 8                                     /* where the nibbles are parked while held */

/* text in the OP-1's own font (firmware text objects, as Sketch+): each slot keeps its place, size and colour from its
 * first use, its string is set only when it changes; the font draws lowercase codes as capitals, so strings are folded
 * to lowercase. Host builds (the preview) log them instead. */
enum { S_TITLE, S_OPS, S_OPS_D, S_LT, S_PUSH, S_NAME0, S_VAL0 = S_NAME0 + 4, S_NAMED0 = S_VAL0 + 4, S_VALD0 = S_NAMED0 + 4,
       S_LAB0 = S_VALD0 + 4, S_LABD0 = S_LAB0 + 4, S_OUTL = S_LABD0 + 4, S_OFF, NSLOTS };
#ifdef OP1_HOST
void host_text(int x, int y, int size, int align, const char *s, const uint8_t *c);
#else
static uint32_t tobj[NSLOTS][OP1_TEXT_SIZE / 4];
static uint8_t tmade[NSLOTS];
static char tcache[NSLOTS][16];
static const int32_t ident[9] = { 1024, 0, 0, 0, 1024, 0, 0, 0, 1024 };
#endif
static void ntext(void *r, int slot, int x, int y, int size, int align, const char *s, const uint8_t *c)
{
    char b[16]; int n = 0;
    for (; s[n] && n < 15; n++) b[n] = (char)(s[n] >= 'A' && s[n] <= 'Z' ? s[n] + 32 : s[n]);
    b[n] = 0;
    if (!n || slot >= NSLOTS) return;
#ifdef OP1_HOST
    (void)r; (void)slot; host_text(x, y, size, align, b, c);
#else
    if (!tmade[slot]) { op1_text_ctor_a(tobj[slot], OP1_Q10(x), y, size, c, align); tmade[slot] = 1; }
    int same = 1;                                       /* compare and keep in one loop (a plain copy loop becomes a */
    for (int i = 0; i <= n; i++) if (tcache[slot][i] != b[i]) { tcache[slot][i] = b[i]; same = 0; }   /* memcpy call) */
    if (!same) op1_text_set(tobj[slot], tcache[slot]);
    op1_text_draw(tobj[slot], r, ident);
#endif
}

/* a thin box with cut corners (1 px lines), as Sketch+'s label box */
static void box(void *r, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t k, const uint8_t *c)
{
    sq_linemin(r, x0 + k, y0, x1 - k, y0, 1024, c, 1); sq_linemin(r, x0 + k, y1, x1 - k, y1, 1024, c, 1);
    sq_linemin(r, x0, y0 + k, x0, y1 - k, 1024, c, 1); sq_linemin(r, x1, y0 + k, x1, y1 - k, 1024, c, 1);
    sq_rline(r, x0, y0 + k, x0 + k, y0, 1024, c); sq_rline(r, x1 - k, y0, x1, y0 + k, 1024, c);
    sq_rline(r, x1, y1 - k, x1 - k, y1, 1024, c); sq_rline(r, x0 + k, y1, x0, y1 - k, 1024, c);
}

static void dot(void *r, int bit, int row, const uint8_t *c)
{
    const int i = 15 - bit;
    const int32_t x = OP1_Q10(DOT_X0 + i * DOT_DX + (i >> 2) * DOT_GAP), y = OP1_Q10(DOT_Y[row]);
    sq_vbar(r, x - DOT_R, y - DOT_C, x + DOT_R, y + DOT_C, c);
    sq_vbar(r, x - DOT_C, y - DOT_R, x + DOT_C, y + DOT_R, c);
}

static void canvas(void *r, const bs_ops *o, uint16_t counter)
{
    for (int k = 0; k < 4; k++) {
        const int on = o->op[k] != BS_OFF;
        const uint16_t v = bs_row(o, k);
        for (int b = 0; b < 16; b++) dot(r, b, k, (v >> b) & 1 ? (on ? BRIGHT[k] : KDIM[k]) : (on ? KDIM[k] : FAINT[k]));
        const char *n = bs_op_name[o->op[k]];
        ntext(r, S_LAB0 + k, LABEL_X, DOT_Y[k] - LABEL_DY, LABEL_SIZE, 0, on ? n : "", BRIGHT[k]);
        ntext(r, S_LABD0 + k, LABEL_X, DOT_Y[k] - LABEL_DY, LABEL_SIZE, 0, on ? "" : n, DIM[k]);
    }
    const uint16_t a = bs_addr(counter, o);             /* OUT in pure white, as the title (Tim, 0.1): it pops */
    for (int b = 0; b < 16; b++) dot(r, b, 4, (a >> b) & 1 ? C_WHITE : K_WHITE);
    ntext(r, S_OUTL, LABEL_X, DOT_Y[4] - LABEL_DY, LABEL_SIZE, 0, "out", C_WHITE);
}

static char *pct_step(char *p, int i) { p = sq_num(p, (uint32_t)(i * 100 / (BS_NPCT - 1)), 1); return sq_cat(p, "%"); }
static void clock_text(char *v, int i)
{
    const uint32_t c = bs_clk_tab[i];
    const uint32_t hz = (c * 11025) >> 14;
    if (hz >= 10000) { sq_cat(sq_num(v, (hz + 500) / 1000, 1), "k"); return; }
    if (hz >= 1000) { char *p = sq_num(v, hz / 1000, 1); p = sq_cat(p, "."); sq_cat(sq_num(p, (hz % 1000) / 100, 1), "k"); return; }
    sq_cat(sq_num(v, hz, 1), " hz");
}
static void bin4(char *v, int n) { for (int i = 0; i < 4; i++) v[i] = (char)('0' + ((n >> (3 - i)) & 1)); v[4] = 0; }

static void screen_init(void *scr)
{
    (void)scr;                                          /* no op1_fx_shift (0.2): Shift + turn is read in input() */
}

/* Memorize (master): R246's M1 / M2 records kept in step with the live words, as WOOF (copied from its wf_screen.c,
 * which has it from the trance gate FX's hg_screen.c: kennel's turns, and ours here, write the live words directly,
 * so they never reach a record, and R246's next own turn would put them back). Word 7's bit 7 is kept the same in
 * every record of this effect, so an M press never reads as a push. Interrupts are off meanwhile. */
#ifdef OP1_HOST
extern uint8_t host_r246_mem[0x100];
#define R246_MEM ((volatile uint8_t *)host_r246_mem)
static uint32_t irq_off(void) { return 0; }
static void irq_on(uint32_t m) { (void)m; }
#else
#define R246_MEM ((volatile uint8_t *)0x01AAD5D8)
static uint32_t irq_off(void) { uint32_t m; __asm__ volatile ("cli %0;" : "=d"(m)); return m; }
static void irq_on(uint32_t m) { __asm__ volatile ("sti %0;" : : "d"(m)); }
#endif
#define MEM_SLOT 0x00
#define MEM_LIT  0x04
#define MEM_REC  0x6C
#define MEM_NOW  0x9C
#define MEM_BASE 0xB4
#define MEM_MFX  2
static volatile int16_t *rec_w(volatile uint8_t *r) { return (volatile int16_t *)(r + 6); }
static int rec_ours(volatile uint8_t *r, const int16_t *w)
{
    return *(volatile int32_t *)r == MEM_MFX && r[4] && rec_w(r)[4] == w[4];
}
static int16_t m_live[8], m_rec[8];
static uint8_t m_ok, m_slot;
static void mem_sync(int16_t *w)
{
    volatile uint8_t *m = R246_MEM;
    const uint32_t irq = irq_off();
    const int s = *(volatile int32_t *)(m + MEM_SLOT) & 1;
    if ((!m[MEM_LIT] && !m[MEM_LIT + 1]) || (uint16_t)(w[4] - OP1_ENGINE_MAGIC) > 255) {
        m_ok = 0; irq_on(irq); return;
    }
    volatile uint8_t *now = m + MEM_NOW, *rec = m + MEM_REC + 24 * s;
    volatile int16_t *nw = rec_w(now);
    const int mine = rec_ours(now, w);
    int same = mine, live_moved = 0, rec_moved = !m_ok || s != m_slot;
    for (int i = 0; i < 8; i++) {
        if (i == 4) continue;
        if (mine && nw[i] != w[i]) same = 0;
        if (w[i] != m_live[i]) live_moved = 1;
        if (mine && nw[i] != m_rec[i]) rec_moved = 1;
    }
    if (!m_ok) live_moved = mine;
    if (!same) {
        if (mine && rec_moved && m_ok) {
            for (int i = 0; i < 8; i++) if (i != 4) w[i] = i == 7 ? (int16_t)(nw[i] & 0x7FFF) : nw[i];
        } else if (live_moved) {
            if (!mine) { *(volatile int32_t *)now = MEM_MFX; now[4] = 1; nw[4] = w[4]; }
            for (int i = 0; i < 8; i++) if (i != 4) nw[i] = w[i];
            now[5] = 1;
            for (int b = 0; b < 22; b++) rec[b] = now[b];
        }
    }
    volatile uint8_t *const all[5] = { now, m + MEM_REC, m + MEM_REC + 24, m + MEM_BASE, m + MEM_BASE + 24 };
    for (int k = 0; k < 5; k++)
        if (rec_ours(all[k], w)) rec_w(all[k])[7] = (int16_t)((rec_w(all[k])[7] & 0x7F7F) | (w[7] & 0x0080));
    for (int i = 0; i < 8; i++) { m_live[i] = w[i]; m_rec[i] = nw[i]; }
    m_ok = 1; m_slot = (uint8_t)s;
    irq_on(irq);
}

/* a page-1 knob's raw word for a 0..32767 value: the inverse of op1_fx_param_q15 (the filter type's range row) */
static int16_t raw_of(int k, int32_t q)
{
#ifdef OP1_HOST
    (void)k; return (int16_t)q;
#else
    const int16_t *rg = (const int16_t *)(0x01DE5C50 + 5 * 0x30 + k * 6);
    const int32_t lo = rg[0], hi = rg[1];
    if (hi <= lo) return (int16_t)q;
    return (int16_t)(lo + (hi - lo) * q / 32767);
#endif
}
static int16_t park_word(int k) { return raw_of(k, bs_step_word(PARK_STEP, 16)); }   /* a nibble's middle: step 8 */
static void park(int16_t *w)                            /* the live page-1 words mid-range */
{
    for (int k = 0; k < 4; k++) w[k] = park_word(k);
}
/* steps a parked page-1 knob was turned: blue, green, white their own steps; orange (fine) one a detent (R246 moves a
 * fine FX knob about 2 % a detent: 656 of 32768), at least one */
static int page1_steps(const int16_t *w, int k)
{
    int16_t pw[4] = { 0, 0, 0, 0 };
    pw[k] = park_word(k);
    if (k < 3) return bs_step(op1_fx_param_q15(w, k), 16) - bs_step(op1_fx_param_q15(pw, k), 16);
    const int32_t d = op1_fx_param_q15(w, k) - op1_fx_param_q15(pw, k);
    if (!d) return 0;
    const int32_t n = ((d < 0 ? -d : d) + 328) / 656;
    return d < 0 ? -(n ? n : 1) : (n ? n : 1);
}

static uint8_t sh_prev, tap_used, s_pos = 0xFF, o_ok;
static uint32_t tap_t0, last_frame;
static int16_t o_prev;

/* orange is fine (it takes the push), its nibble a zone of 1/16: a turn moves it to the next zone's middle, so one
 * detent is one value, as on the stepped knobs. A jump of more than a few detents (a memory recalled) only centres */
static int orange_zone(int16_t *w)
{
    int moved = 0;
    if (o_ok && w[3] != o_prev) {
        int16_t a[4] = { 0, 0, 0, 0 }, b[4] = { 0, 0, 0, 0 };
        a[3] = o_prev; b[3] = w[3];
        const int32_t qa = op1_fx_param_q15(a, 3), qb = op1_fx_param_q15(b, 3);
        int z = bs_step(qb, 16);
        const int32_t d = qb - qa;
        if (z == bs_step(qa, 16) && d && (d < 0 ? -d : d) < 4 * 656) z += d > 0 ? 1 : -1;
        z = z < 0 ? 0 : z > 15 ? 15 : z;
        const int16_t c = raw_of(3, bs_step_word(z, 16));
        if (c != w[3]) { w[3] = c; moved = 1; }
    }
    o_prev = w[3]; o_ok = 1;
    return moved;
}

/* one frame's input: the latch, hold, and the turns while held. -> 1 when it moved a live word */
static int input(int pos, int16_t *w)
{
    const uint32_t now = bs_st.blocks[pos];
    if (now - last_frame > BS_AWAY || pos != s_pos) o_ok = 0;
    if (now - last_frame > BS_AWAY || pos != s_pos || bs_st.latch_pos != pos) bs_st.latch = 0;   /* the page was left */
    last_frame = now; s_pos = (uint8_t)pos; bs_st.drawn[pos] = now;
    const int sh = op1_shift_held(), was = sh_prev;
    sh_prev = (uint8_t)sh;
    if (sh && !was) { tap_t0 = now; tap_used = 0; }
    int moved = 0;
    if (bs_st.hold[pos]) {                              /* the turns since the last frame, as steps */
        int d[4], any = 0;
        for (int k = 0; k < 4; k++) { d[k] = page1_steps(w, k); if (d[k]) any = 1; }
        if (any) {
            if (sh) tap_used = 1;
            int16_t t[8];
            for (int i = 0; i < 8; i++) t[i] = bs_st.fw[pos][i];
            bs_ops o;
            bs_shift v;
            bs_words_of(&o, &v, t);
            const int ops = op1_fx_page[pos][BS_OPS_KNOB] != 0, shifted = sh || (bs_st.latch && bs_st.latch_pos == pos);
            for (int k = 0; k < 4; k++) {
                if (!d[k]) continue;
                if (ops && shifted) {                   /* rotate the slot, round */
                    const int m = bs_rot_max(o.op[k]) + 1;
                    o.rot[k] = (uint8_t)((((o.rot[k] + d[k]) % m) + m) % m);
                } else if (ops) {                       /* pick the slot's operator: OFF AND OR XOR MSK, no wrap */
                    int n = o.op[k] + d[k];
                    o.op[k] = (uint8_t)(n < 0 ? 0 : n > BS_NOPS - 1 ? BS_NOPS - 1 : n);
                    if (o.op[k] == BS_MSK) o.rot[k] &= 7;
                } else if (shifted) {                   /* step the Shift value: TIME FEEDBACK CLOCK MIX */
                    uint8_t *x = k == 0 ? &v.time : k == 1 ? &v.fb : k == 2 ? &v.clk : &v.mix;
                    const int top = k == 0 ? BS_NTIME - 1 : k == 2 ? BS_NCLK - 1 : BS_NPCT - 1;
                    int n = *x + d[k];
                    *x = (uint8_t)(n < 0 ? 0 : n > top ? top : n);
                }
            }
            bs_put(t, &o, &v);
            for (int i = 5; i < 8; i++) { bs_st.fw[pos][i] = t[i]; w[i] = t[i]; }   /* saved as they go */
            park(w);
            moved = 1;
        }
    }
    else if (orange_zone(w)) moved = 1;                 /* page 1 as it is: orange a value a detent */
    if (!sh && was && !tap_used && now - tap_t0 < BS_TAP) {   /* a tap: the latch on or off */
        if (bs_st.latch) bs_st.latch = 0;
        else { bs_st.latch_pos = (uint8_t)pos; bs_st.latch = 1; }
    }
    const int want = sh || op1_fx_page[pos][BS_OPS_KNOB] != 0 || (bs_st.latch && bs_st.latch_pos == pos);
    if (want && !bs_st.hold[pos]) {                     /* into hold: keep the real words, park the live ones */
        for (int i = 0; i < 8; i++) bs_st.fw[pos][i] = w[i];
        park(w); bs_st.hold[pos] = 1;
        return 1;
    }
    if (!want && bs_st.hold[pos]) {                     /* out of hold: the real words back */
        for (int i = 0; i < 4; i++) w[i] = bs_st.fw[pos][i];
        bs_st.hold[pos] = 0;
        return 1;
    }
    return moved;
}

static uint32_t last_blocks;
static unsigned idle;
static void screen_update(void *scr, int dt)
{
    op1_screen_draw(scr, dt);
    void *r = op1_raster();
    const int pos = op1_fx_screen_pos() % 3;
    int16_t *w = (int16_t *)op1_fx_knobs(pos);
    if (pos == OP1_FX_MASTER) mem_sync(w);
    else m_ok = 0;
    if (input(pos, w) && pos == OP1_FX_MASTER) mem_sync(w);

    const int hold = bs_st.hold[pos], ops = op1_fx_page[pos][BS_OPS_KNOB] != 0;
    const int sh = op1_shift_held() || (bs_st.latch && bs_st.latch_pos == pos);
    int16_t t[8];
    for (int i = 0; i < 8; i++) t[i] = hold ? bs_st.fw[pos][i] : w[i];
    int32_t q[4];
    for (int i = 0; i < 4; i++) q[i] = op1_fx_param_q15(t, i);
    bs_ops o;
    bs_shift sv;
    bs_words_of(&o, &sv, t);
    o.pat = bs_st.blocks[pos] ? bs_st.pat[pos] : bs_pattern_q(q);   /* the dots: the pattern playing (an LFO's in it) */

    ntext(r, S_TITLE, 8, 5, 12, 0, "bitsy", C_WHITE);
    ntext(r, S_OPS, 191, 6, 11, 0, ops ? "operators" : "", C_ORANGE);
    ntext(r, S_OPS_D, 191, 6, 11, 0, ops ? "" : "operators", D_ORANGE);
    ntext(r, S_LT, 275, 7, 11, 0, "<", D_LGREY);        /* a unit low: the font's sits a hair high */
    ntext(r, S_PUSH, 281, 6, 11, 0, "push", D_LGREY);

    canvas(r, &o, bs_st.c[pos]);

    char v[4][12];
    static const char *const names[2][4] = { { "11", "10", "01", "00" }, { "time", "feedback", "clock", "mix" } };
    const int page = ops ? 2 : sh ? 1 : 0;              /* 0.3 (Tim): the bits on page 1, the delay on Shift */
    if (page == 0) {
        for (int i = 0; i < 4; i++) bin4(v[i], (o.pat >> (12 - 4 * i)) & 15);   /* what plays, as the dots (0.4, Tim: */
                                                        /* an LFO's moves show in the text too) */
    } else if (page == 1) {
        sq_cat(v[0], bs_time_name[sv.time]); pct_step(v[1], sv.fb); clock_text(v[2], sv.clk); pct_step(v[3], sv.mix);
    } else {
        for (int i = 0; i < 4; i++) sq_num(sq_cat(v[i], "rot "), (uint32_t)(o.rot[i] & bs_rot_max(o.op[i])), 1);
    }
    for (int i = 0; i < 4; i++) {                       /* the Operators Page: a slot's operator bright unless OFF; */
        const int lit = page < 2 || o.op[i] != BS_OFF;  /* the rotations dim until Shift makes them the turn's (Tim) */
        const int vlit = page < 2 || sh;
        const char *n = page < 2 ? names[page][i] : bs_op_name[o.op[i]];
        ntext(r, S_NAME0 + i, COL_X[i], ROW_Y0, 11, 0, lit ? n : "", BRIGHT[i]);
        ntext(r, S_VAL0 + i, COL_X[i], ROW_Y1, 11, 0, vlit ? v[i] : "", BRIGHT[i]);
        ntext(r, S_NAMED0 + i, COL_X[i], ROW_Y0, 11, 0, lit ? "" : n, DIM[i]);
        ntext(r, S_VALD0 + i, COL_X[i], ROW_Y1, 11, 0, vlit ? "" : v[i], DIM[i]);
    }
    box(r, OP1_Q10(7.5), BOX_Y0, OP1_Q10(312.5), BOX_Y1, OP1_Q10(2.5), C_LGREY);

    /* the effect isn't running (switched off): a veil and "fx off", as PLATE's */
    if (bs_st.blocks[pos] == last_blocks) idle++; else idle = 0;
    last_blocks = bs_st.blocks[pos];
    if (idle > 3) {
        sq_veil(r, 0, OP1_Q10(320), 0, OP1_Q10(160), C_VEIL);
        ntext(r, S_OFF, 160, 52, T_TITLE, 1, "fx off", C_WHITE);
    }
}
#pragma GCC pop_options

const op1_screen_t SCREEN_bitsy = { screen_init, screen_update };
