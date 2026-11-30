/* DELAYED: ESC_CODE's "Delayed" (Delay Trio 1.0.0, github.com/VolkerJunginger/OP-1), a port of Tom Erbe / SoundHack's
 * +delay~, as an op1r FX: a delay up to 1 s with a resonant feedback filter, an LFO on the delay time and freeze.
 * The DSP is delay_dsp.c (ESC_CODE's, GPL-3.0-or-later; SoundHack's BSD terms in SoundHack-LICENSE.txt); this file is
 * the op1r glue and screen. The Opus layout:
 *   blue   TIME      1 ms .. 1 s                  Shift + blue   LFO RATE   (Shift word 0; screen "lfo rate")
 *   green  FEEDBACK  0 .. 200 %                   Shift + green  LFO DEPTH  (Shift word 1)
 *   white  FILTER    the feedback low-pass        Shift + white  LFO SHAPE  sine tri square up down rand (word 2)
 *          white press -> RESO (word 7, 0 .. 63)
 *   red    MIX       dry .. wet                   Shift + red    LFO PHASE  -180 .. +180 deg (word 3)
 *          red press -> FREEZE (latch, not saved, as in the original)
 * Second Shift layer (Shift + an encoder press): blue SMOOTH (the Opus setting "smooth LFO", here per sound: softens
 * the LFO's jumps for square, up, down and rand). Delay line: the position's FX scratch (176,416 of 176,460 bytes), state per
 * position (synth, drum, master: on the master the core feeds the mono sum).
 * Copyright (C) 2026 pcppcp (op1r glue and screen). GPL-3.0-or-later with the OP-1 firmware permission. */
#include "op1_plugin.h"
#include "delay_dsp.h"

static struct dl_state st[3];
typedef char dl_fits[DL_SAMPLES * 2 <= OP1_FX_SCRATCH_BYTES ? 1 : -1];

static void dl_fx_init(int pos);
static void params(int pos, const int16_t *p, int16_t par[8])
{
    const int16_t *x = op1_fx_shift_words(pos);
    for (int i = 0; i < 4; i++) par[i] = (int16_t)op1_fx_param_q15(p, i);
    par[4] = x[0];                                           /* LFO rate */
    par[5] = x[1];                                           /* LFO depth */
    par[6] = (int16_t)((x[2] * 6) >> 15);                    /* shape 0..5 */
    par[7] = x[3];                                           /* phase: 16384 = 0 */
}
static int esc_c(int v) { return v < 0 ? 0 : v > 32767 ? 32767 : v; }
static int reso(const int16_t *p) { return ((p[7] > 0 ? p[7] : 0) * 63 + 16383) >> 15; }
static void dl_fx_render(int pos, int16_t *buf, const int16_t *p)
{
    pos %= 3;
    short *ring = (short *)op1_fx_scratch(pos);
    if (!ring) return;
    int16_t par[8];
    params(pos, p, par);
    dl_set_smooth(op1_fx_shift_words(pos)[4] >= 16384);        /* (a global in delay_dsp.c: set before each position) */
    dl_render(&st[pos], ring, buf, 0, 64, par, reso(p), op1_fx_page[pos][3] != 0);
}
const op1_fx_t FX_delayed = { dl_fx_init, dl_fx_render, { OP1_PRESS_NONE, OP1_PRESS_NONE, OP1_PRESS_PAGE, OP1_PRESS_LATCH } };
static void reg(void)                                        /* the Shift layer (from init and the screen's init) */
{
    op1_fx_shift_ext(&FX_delayed, 0, 1, 14208);              /* LFO rate (the original's default) */
    op1_fx_shift_ext(&FX_delayed, 1, 1, 0);                  /* depth */
    op1_fx_shift_ext(&FX_delayed, 2, 6, 2730);               /* shape: sine */
    op1_fx_shift_ext(&FX_delayed, 3, 1, 16384);              /* phase 0 */
    op1_fx_shift_ext(&FX_delayed, 4, 2, 8192);               /* layer 2: smooth LFO off */
}
static void dl_fx_init(int pos) { reg(); dl_init(&st[pos % 3]); }   /* the ring is not cleared: "filled" gates every read */

/* The screen: ESC_CODE's original Delayed page (his permission): the running girl and the clock (esc_delay_art.c,
 * esc_native_screen.c and delayed.svg unchanged but for the includes, esc_native.h maps their OPUS / firmware calls).
 * The clock grows with TIME, the motion lines with FEEDBACK, the sparkles with FILTER, the figure brightens with MIX;
 * FREEZE turns the scene to ice, Shift (the LFO) reads 2/2. Values in the corners (stock font). op1r's second Shift
 * layer (smooth) shows in the first corner. */
#include "esc_native_screen.h"
#include "esc_delay_art.h"
#pragma GCC push_options
#pragma GCC optimize("Os")
static void dl_screen_init(void *scr) { reg(); if (native_screen_start(0)) native_screen_init(scr); }
static void dl_screen_update(void *scr, int dt)
{
    int pos = op1_fx_screen_pos() % 3;
    int16_t wsh[8]; const int16_t *wd = op1_knobs_shown(1, pos, op1_fx_knobs(pos), wsh);
    int16_t par[8]; params(pos, wd, par);
    const int frozen = op1_fx_page[pos][3] != 0, shift = op1_shift_held(), layer2 = shift && op1_fx_shift_layer(pos);
    op1_screen_draw(scr, dt);
    const short ap[4] = { par[0], par[1], par[2], par[3] };
    dl_art_draw(0, ap, (unsigned)(shift ? 1 : 0) | (frozen ? 2u : 0u));
    static const char *const labels[3][4] = { { "time", "feedback", "filter freq", "mix" },
                                              { "lfo freq", "lfo depth", "lfo shape", "lfo phase" }, { "smooth", "", "", "" } };
    static const char *const shapes[6] = { "sine", "tri", "square", "up", "down", "rand" };
    char t[4][24];
    for (int i = 0; i < 4; i++) t[i][0] = 0;
    if (layer2) fw_snprintf(t[0], 24, "%s", op1_fx_shift_words(pos)[4] >= 16384 ? "on" : "off");
    else if (shift) {
        const int rate = (dl_rate_milli(par[4]) + 5) / 10;
        fw_snprintf(t[0], 24, "%i.%02i hz", rate / 100, rate % 100);
        fw_snprintf(t[1], 24, "%i%%", esc_c(par[5]) * 100 / 32767);
        fw_snprintf(t[2], 24, "%s", shapes[par[6] < 0 ? 0 : par[6] > 5 ? 5 : par[6]]);
        fw_snprintf(t[3], 24, "%i deg", esc_c(par[7]) * 360 / 32767 - 180);
    } else {
        const int hz = dl_freq(par[2]);
        char ft[24], rt[24];
        fw_snprintf(t[0], 24, "%i ms", (dl_time(par[0]) * 10 + 220) / 441);
        fw_snprintf(t[1], 24, "%i%%", esc_c(par[1]) * 200 / 32767);
        fw_snprintf(t[3], 24, "%i%%", esc_c(par[3]) * 100 / 32767);
        if (hz >= 1000) fw_snprintf(ft, 24, "%i.%i khz", hz / 1000, hz % 1000 / 100); else fw_snprintf(ft, 24, "%i hz", hz);
        fw_snprintf(rt, 24, op1_fx_page[pos][2] ? "> reso %i%%" : "reso %i%%", reso(wd) * 100 / 63);
        native_page_text_right(0, 3, 311, 29, 16, OPUS_COLOR_TEXT, ft);   /* the filter: smaller, with its reso under it */
        native_page_text_right(0, 1, 311, 48, 10, OPUS_COLOR_E3, rt);
        native_page_text_right(0, 2, 311, 78, 10, OPUS_COLOR_TEXT, frozen ? "freeze" : "");
    }
    const int L = layer2 ? 2 : shift ? 1 : 0;
    for (int j = 0; j < 4; j++) {
        native_page_text(0, 16 + j * 2, 0, 0, 0, 0, labels[L][j]);
        native_page_text(0, 17 + j * 2, 0, 0, 0, 0, t[j]);
    }
}
#pragma GCC pop_options
const op1_screen_t SCREEN_delayed = { dl_screen_init, dl_screen_update };
