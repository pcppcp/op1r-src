/* PITCH DELAY: ESC_CODE's "Pitch Delay" (Delay Trio 1.0.0, github.com/VolkerJunginger/OP-1), a port of Tom Erbe /
 * SoundHack's +pitchdelay~, as an op1r FX: a delay up to 1 s whose repeats are pitch-shifted (two crossfaded heads).
 * The DSP is pitch_dsp.c (ESC_CODE's, GPL-3.0-or-later; SoundHack's BSD terms in SoundHack-LICENSE.txt); this file is
 * the op1r glue and screen.
 *   blue   TIME      1 ms .. 1 s
 *   green  FEEDBACK  0 .. 200 %
 *   white  PITCH     0 .. +12 semitones and just intervals (35 steps)   white press -> OCTAVE (word 7, -3 .. +3, steps)
 *   red    MIX       dry .. wet                                         Shift + red -> LOOP DEPTH (Shift word 3, 10 .. 100 %)
 * The Opus version edits octave and loop depth with white / red press modes; here octave is white's page 2 and loop
 * depth red's Shift value (op1r FX pages have no red page 2). Delay line: the
 * position's FX scratch (176,416 of 176,460 bytes), state per position (synth, drum, master: the mono sum).
 * Copyright (C) 2026 pcppcp (op1r glue and screen). GPL-3.0-or-later with the OP-1 firmware permission. */
#include "op1_plugin.h"
#include "pitch_dsp.h"

static struct pd_state st[3];
typedef char pd_fits[PD_SAMPLES * 2 <= OP1_FX_SCRATCH_BYTES ? 1 : -1];

static void pd_fx_init(int pos);
static int pitch_index(const int16_t *p) { int i = (op1_fx_param_q15(p, 2) * 35) >> 15; return i > 34 ? 34 : i; }
static int octave(const int16_t *p) { int w = p[7] > 0 ? p[7] : 0, o = (w * 7) >> 15; return (o > 6 ? 6 : o) - 3; }
static int depth(int pos) { int w = op1_fx_shift_words(pos)[3]; return 10 + ((w * 90 + 16383) >> 15); }
static void params(const int16_t *p, int16_t par[8])
{
    for (int i = 0; i < 4; i++) par[i] = (int16_t)op1_fx_param_q15(p, i);
    par[2] = (int16_t)(pitch_index(p) * PD_PITCH_STEP);
    for (int i = 4; i < 8; i++) par[i] = 0;
}
static void pd_fx_render(int pos, int16_t *buf, const int16_t *p)
{
    pos %= 3;
    short *ring = (short *)op1_fx_scratch(pos);
    if (!ring) return;
    int16_t par[8];
    params(p, par);
    pd_render(&st[pos], ring, buf, 0, par, octave(p), depth(pos));
}
const op1_fx_t FX_pitchdelay = { pd_fx_init, pd_fx_render, { OP1_PRESS_NONE, OP1_PRESS_NONE, OP1_FX_PAGE_STEPS(7), OP1_PRESS_NONE } };
static void reg(void) { op1_fx_shift_ext(&FX_pitchdelay, 3, 1, 5461); }   /* loop depth 25 % (the original's default) */
static void pd_fx_init(int pos) { reg(); pd_init(&st[pos % 3]); }      /* the ring is not cleared: "filled" gates every read */

/* ======================= screen (GUI thread) =======================
 * ESC_CODE's original Pitch Delay page (his permission): the two children (esc_pitch_art.c, esc_native_screen.c and
 * pitchdelay.svg unchanged but for the includes; ../delayed/esc_native.h maps their calls). The right column as his:
 * the pitch shift with the octave under it ("> oct" while white's page 2 edits it), mix with the loop depth under it
 * ("> loop" while Shift + red edits it). */
#include "esc_native_screen.h"
#include "esc_pitch_art.h"
#pragma GCC push_options
#pragma GCC optimize("Os")
static void pd_screen_init(void *scr) { reg(); if (native_screen_start(0)) native_screen_init(scr); }
static int pd_c(int v) { return v < 0 ? 0 : v > 32767 ? 32767 : v; }
static void pd_screen_update(void *scr, int dt)
{
    int pos = op1_fx_screen_pos() % 3;
    int16_t wsh[8]; const int16_t *wd = op1_knobs_shown(1, pos, op1_fx_knobs(pos), wsh);
    int16_t par[8]; params(wd, par);
    const int oct = octave(wd), cents = pd_cents(pitch_index(wd)) + oct * 1200;
    op1_screen_draw(scr, dt);
    const short ap[4] = { par[0], par[1], par[2], par[3] };
    pd_art_draw(ap, cents);
    char tt[24], ft[24], pt[24], mt[24], ot[24], lt[24];
    fw_snprintf(tt, 24, "%i ms", (pd_time(par[0]) * 10 + 220) / 441);
    fw_snprintf(ft, 24, "%i%%", pd_c(par[1]) * 200 / 32767);
    fw_snprintf(pt, 24, "%s", pd_pitch_label(pitch_index(wd)));
    fw_snprintf(mt, 24, "%i%%", pd_c(par[3]) * 100 / 32767);
    fw_snprintf(ot, 24, op1_fx_page[pos][2] ? "> oct %+i" : "oct %+i", oct);
    fw_snprintf(lt, 24, op1_shift_held() ? "> loop %i%%" : "loop %i%%", depth(pos));
    native_page_text_right(0, 3, 311, 29, 16, OPUS_COLOR_TEXT, pt);
    native_page_text_right(0, 4, 311, 48, 10, OPUS_COLOR_E3, ot);
    native_page_text_right(0, 5, 311, 98, 10, OPUS_COLOR_E4, "mix");
    native_page_text_right(0, 2, 311, 118, 16, OPUS_COLOR_TEXT, mt);
    native_page_text_right(0, 1, 311, 136, 8, OPUS_COLOR_E4, lt);
    static const char *const labels[4] = { "time", "feedback", "pitchshift", "" };
    const char *values[4] = { tt, ft, "", "" };
    for (int j = 0; j < 4; j++) { native_page_text(0, 16 + j * 2, 0, 0, 0, 0, labels[j]); native_page_text(0, 17 + j * 2, 0, 0, 0, 0, values[j]); }
}
#pragma GCC pop_options
const op1_screen_t SCREEN_pitchdelay = { pd_screen_init, pd_screen_update };
