/* Tape clip editor (docs/93): tape + scissors on the tape page opens the clip under the selected track's head; the
 * tape stops. The clip is streamed from the tape file, never loaded whole: one pass builds the peak table (max |x| per
 * 256 samples, also the detected peaks for < / >), playback and scrub read 16 k-sample blocks around the head
 * (main loop), tools run as main-loop jobs in 16 k-sample steps over the file. Trim and cut change only the clip
 * rows (cut leaves silence: the clip is split around the selection); the audio tools rewrite the file. One undo step:
 * the clip rows, or the audio range (saved to an undo file before the tool runs).
 * Keys while open: PLAY play / pause (ends at the selection end), STOP stop (head back), < / > the head to the
 * previous / next detected peak (Shift: the last moved marker), blue / green selection start / end (Shift: fine),
 * white zoom (Shift: move the selection), red scrub (heard; Shift: scroll), red push play / pause; T1 trim, T2 cut,
 * T3 norm, T4 fade mode (T1 ok, T2 in / out / both, T3 lin / pow, T4 cancel, blue = length); Shift + T1 zero,
 * Shift + T2 rev, Shift + T3 gain mode (red = dB, T1 ok, T4 cancel), Shift + T4 dc; scissors undo; tape + scissors or
 * a mode key closes. Copyright (C) 2026 pcppcp. GPL-3.0-or-later with the OP-1 firmware permission. */
#ifndef OP1_HOST
#pragma GCC optimize ("no-tree-loop-distribute-patterns")   /* no memcpy / memset calls (none linked) */
#endif
#include "../op1_synth.h"
#include "te.h"

te_state te = { .t = -1 };
static te_span cl[64]; static int ncl;                           /* the track's clips inside the window */
static int16_t *pk_mem, pk_bss[TE_NPK], rb_bss[TE_RB * TE_STEP];   /* 124 KB + 128 KB */
static int16_t buf[TE_STEP], ubuf[TE_STEP];                      /* main-loop work buffers */

/* ---- helpers ---- */
static int32_t clampi(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }
static int16_t sat(int32_t v) { return (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); }
static void rows_refresh(void)
{
    te_span all[64]; int n = te_clips(te.t, all, 64);
    ncl = 0;
    for (int i = 0; i < n && ncl < 64; i++) if (all[i].b > te.a0 && all[i].a < te.a1) cl[ncl++] = all[i];
}
int te_covered(int32_t s) { for (int i = 0; i < ncl; i++) if (s >= cl[i].a && s < cl[i].b) return 1; return 0; }
static void sel_range(int32_t *a, int32_t *b)                    /* the selection, or the whole window */
{
    if (te.s1 > te.s0) { *a = te.s0; *b = te.s1; } else { *a = te.a0; *b = te.a1; }
}
int te_busy(void) { return te.job != TE_J_NONE; }

/* ---- open / close ---- */
int te_open(int t, int32_t head)
{
    te_span all[64]; int n = te_clips(t, all, 64), k = -1;
    for (int i = 0; i < n; i++) if (head >= all[i].a && head < all[i].b) { k = i; break; }
    if (k < 0) {                                                 /* in a gap: the nearest clip within 2 s */
        int32_t best = 2 * 44100 + 1;
        for (int i = 0; i < n; i++) {
            const int32_t d = head < all[i].a ? all[i].a - head : head - all[i].b + 1;
            if (d < best) { best = d; k = i; }
        }
        if (k < 0) return 1;                                     /* no clip near the head */
    }
    pk_mem = pk_bss; te.rb = rb_bss;                             /* static: the heap had no 124 KB block on the device */
    te.t = (int8_t)t; te.a0 = all[k].a; te.a1 = all[k].b;
    te.s0 = te.s1 = 0; te.head = te.play_from = clampi(head, te.a0, te.a1 - 1); te.last = 0;
    te.v0 = te.a0; te.vlen = te.a1 - te.a0;
    te.play = 0; te.scrub = 0; te.hfrac = 0;
    te.pk = pk_mem; te.npk = (te.a1 - te.a0 + TE_PK - 1) / TE_PK; te.pk_done = 0; te.non = 0;
    for (int i = 0; i < te.npk; i++) te.pk[i] = 0;
    for (int i = 0; i < TE_RB; i++) te.rb_at[i] = -1;
    te.undo = TE_U_NONE; te.mode = TE_M_EDIT; te.msg = 0;
    if (!te.fd_pct) te.fd_pct = 100;
    rows_refresh();
    te.job = TE_J_SCAN; te.jpos = te.a0;
    return 0;
}
void te_close(void) { te.play = 0; te.scrub = 0; te.t = -1; te.job = TE_J_NONE; }

/* ---- detected peaks (from the peak table): onsets as the sample editor's tr, at 256-sample resolution ---- */
static void onsets(void)
{
    te.non = 0;
    int32_t last = -100;
    for (int i = 2; i < te.npk && te.non < TE_MAXON; i++) {
        int32_t p = te.pk[i], b = te.pk[i - 1] > te.pk[i - 2] ? te.pk[i - 1] : te.pk[i - 2];
        if (p >= 1036 && p >= 4 * b && i - last >= 8) { te.on[te.non++] = te.a0 + i * TE_PK; last = i; }
    }
}
int te_next_peak(int32_t from, int dir)
{
    if (dir > 0) { for (int i = 0; i < te.non; i++) if (te.on[i] > from) return te.on[i]; }
    else for (int i = te.non - 1; i >= 0; i--) if (te.on[i] < from) return te.on[i];
    return -1;
}

/* ---- peaks of a block just read / written (whole 256-sample buckets: blocks start on a bucket) ---- */
static void peaks_of(int32_t pos, const int16_t *d, int n)
{
    for (int i = 0; i < n; i += TE_PK) {
        int m = 0, e = i + TE_PK < n ? i + TE_PK : n;
        for (int k = i; k < e; k++) { int a = d[k] < 0 ? -d[k] : d[k]; if (a > m) m = a; }
        const int32_t j = (pos + i - te.a0) / TE_PK;
        if (j >= 0 && j < te.npk) te.pk[j] = (int16_t)(m > 32767 ? 32767 : m);
    }
}

/* ---- row tools: trim, cut (silence), undo ---- */
static void rows_save(void)
{
    te.nsaved = 0;
    for (int i = 0; i < ncl && te.nsaved < TE_SAVED; i++) te.saved[te.nsaved++] = cl[i];
    te.undo = TE_U_ROWS;
}
int te_trim(void)
{
    if (te_busy() || te.s1 <= te.s0) return 0;
    rows_save();
    te_span old[64]; int n = ncl; for (int i = 0; i < n; i++) old[i] = cl[i];
    for (int i = 0; i < n; i++) {
        te_clip_del(te.t, old[i].a, old[i].b);
        int32_t a = old[i].a > te.s0 ? old[i].a : te.s0, b = old[i].b < te.s1 ? old[i].b : te.s1;
        if (b > a) te_clip_add(te.t, a, b);
    }
    rows_refresh();
    te.msg = "trim";
    return 1;
}
int te_cut(void)
{
    if (te_busy() || te.s1 <= te.s0) return 0;
    rows_save();
    te_span old[64]; int n = ncl; for (int i = 0; i < n; i++) old[i] = cl[i];
    for (int i = 0; i < n; i++) {
        if (old[i].b <= te.s0 || old[i].a >= te.s1) continue;
        te_clip_del(te.t, old[i].a, old[i].b);
        if (te.s0 > old[i].a) te_clip_add(te.t, old[i].a, te.s0);
        if (te.s1 < old[i].b) te_clip_add(te.t, te.s1, old[i].b);
    }
    rows_refresh();
    te.msg = "cut";
    return 1;
}

/* ---- save the selection as a sampler preset (REC): name it, then a job writes user/audio/preset_synth/sampler/<name>.raw ---- */
int te_name_open(void)
{
    if (te_busy()) return 0;
    int32_t a, b; sel_range(&a, &b);
    if (b - a > TE_SAMPLE_MAX) { te.msg = "max 6 s"; return 0; }
    for (int k = 1; k < 100; k++) {                              /* a free default name: tape 1, tape 2 ... */
        char *p = te.name; const char *s = "tape "; while (*s) *p++ = *s++;
        if (k >= 10) *p++ = (char)('0' + k / 10);
        *p++ = (char)('0' + k % 10); *p = 0;
        if (!te_sample_exists(te.name)) break;
    }
    te.nlen = 0; while (te.name[te.nlen]) te.nlen++;
    te.ncur = te.nlen; te.mode = TE_M_NAME; te.play = 0;
    return 1;
}
void te_name_set(const char *name)
{
    int n = 0; for (; name[n] && n < TE_NAME_MAX; n++) te.name[n] = name[n];
    te.name[n] = 0; te.nlen = (uint8_t)n; te.ncur = (uint8_t)n;
}
void te_name_letter(int steps) { int i = (te.nabc + steps) % TE_NABC; te.nabc = (uint8_t)(i < 0 ? i + TE_NABC : i); }
void te_name_insert(void)
{
    if (te.nlen >= TE_NAME_MAX) return;
    for (int i = te.nlen; i > te.ncur; i--) te.name[i] = te.name[i - 1];
    te.name[te.ncur++] = TE_ABC[te.nabc]; te.name[++te.nlen] = 0;
}
void te_name_cursor(int steps) { int c = te.ncur + steps; te.ncur = (uint8_t)(c < 0 ? 0 : c > te.nlen ? te.nlen : c); }
void te_name_delete(int dir)
{
    const int at = dir < 0 ? te.ncur - 1 : te.ncur;
    if (at < 0 || at >= te.nlen) return;
    for (int i = at; i < te.nlen; i++) te.name[i] = te.name[i + 1];
    te.nlen--; if (dir < 0) te.ncur--;
}
int te_name_save(void)
{
    int k = te.nlen; while (k > 0 && te.name[k - 1] == ' ') te.name[--k] = 0;   /* (trailing spaces off) */
    te.nlen = (uint8_t)k; if (te.ncur > k) te.ncur = (uint8_t)k;
    if (!te.nlen || te.name[0] == ' ') { te.msg = "name?"; return 0; }
    if (te_sample_exists(te.name)) { te.msg = "name taken"; return 0; }
    int32_t a, b; sel_range(&a, &b);
    if (te_sample_begin(te.name)) { te.msg = "no room"; return 0; }
    te.ja = a; te.jb = b; te.jpos = a; te.pass = 2; te.job = TE_J_SAVE; te.mode = TE_M_EDIT;
    return 1;
}
static int save_step(void)                                         /* 1 = more */
{
    const int n = te.jb - te.jpos < TE_STEP ? te.jb - te.jpos : TE_STEP;
    if (n > 0) {
        te_io_read(te.t, te.jpos, buf, n);
        for (int i = 0; i < n; i++) if (!te_covered(te.jpos + i)) buf[i] = 0;   /* cut gaps: silence */
        if (te_sample_write(buf, n)) { te.msg = "no room"; te_sample_end(0, 0); return 0; }
        te.jpos += n;
        return 1;
    }
    te.msg = te_sample_end(te.name, te.jb - te.ja) ? "not saved" : "saved";
    return 0;
}

/* ---- audio tools: jobs ---- */
int te_tool(int job)
{
    if (te_busy() || te.pk_done < te.a1 - te.a0) return 0;
    int32_t a, b; sel_range(&a, &b);
    a = clampi(a, te.a0, te.a1); b = clampi(b, te.a0, te.a1);
    if (b <= a) return 0;
    te.ja = a; te.jb = b; te.pass = 0; te.jacc = 0; te.jpeak = 0;
    te.jpos = a; te.job = (uint8_t)job; te.undo = TE_U_NONE;
    te.jfade = te.fd_shape; te.jcurve = te.fd_curve; te.jparam = te.fd_pct;
    return 1;
}
int te_undo_do(void)
{
    if (te_busy()) return 0;
    if (te.undo == TE_U_ROWS) {
        for (int i = 0; i < ncl; i++) te_clip_del(te.t, cl[i].a, cl[i].b);
        for (int i = 0; i < te.nsaved; i++) te_clip_add(te.t, te.saved[i].a, te.saved[i].b);
        rows_refresh(); te.undo = TE_U_NONE; te.msg = "undo";
        return 1;
    }
    if (te.undo == TE_U_AUDIO) {
        te.ja = te.ua; te.jb = te.ub; te.jpos = te.ua; te.pass = 2; te.job = TE_J_UNDO; te.undo = TE_U_NONE;
        return 1;
    }
    return 0;
}
static int32_t gain_q16(int db2)                                  /* 10^(db2 / 40), Q16 */
{
    int64_t g = 65536;
    const int64_t up = 69419, dn = 61870;                          /* +-0.5 dB */
    for (int i = 0; i < (db2 < 0 ? -db2 : db2); i++) g = g * (db2 < 0 ? dn : up) >> 16;
    return (int32_t)g;
}
/* Q15 gain at sample s of a fade over [a, b): shape 0 in, 1 out, 2 both; curve 0 linear, 1 power (slow start),
 * 2 log (fast start); pct: the fade's length in % of the range (both: of each half) */
static int32_t fade_gain(int32_t s, int32_t a, int32_t b, int shape, int curve, int pct)
{
    int32_t L = (int32_t)((int64_t)(b - a) * pct / 100), g = 32767;
    if (shape == 2) L /= 2;
    if (L < 1) L = 1;
    if (shape != 1) { int32_t d = s - a; if (d < L) g = (int32_t)((int64_t)d * 32767 / L); }    /* in, both */
    if (shape != 0) { int32_t d = b - 1 - s; if (d < L) { int32_t h = (int32_t)((int64_t)d * 32767 / L); if (h < g) g = h; } }
    if (g < 0) g = 0;
    if (curve == 1) g = g * g >> 15;                               /* power */
    else if (curve == 2 && g) { const int32_t h = 32767 - g; g = 32767 - (h * h >> 15); }   /* log (0 stays 0) */
    return g;
}
static int32_t fade_g(int32_t s) { return fade_gain(s, te.ja, te.jb, te.jfade, te.jcurve, te.jparam); }
static int job_step(void)                                          /* one step of the job: 1 = more to do */
{
    const int32_t a = te.ja, b = te.jb;
    if (te.pass == 0) {                                            /* the undo copy (not for the undo itself) */
        const int n = b - te.jpos < TE_STEP ? b - te.jpos : TE_STEP;
        if (n <= 0) { te.ua = a; te.ub = b; te.undo = TE_U_AUDIO; te.pass = 1; te.jpos = a; return 1; }
        if (!te_io_read(te.t, te.jpos, buf, n) || !te_undo_io(1, te.jpos - a, buf, n)) { te.msg = "no room"; return 0; }
        te.jpos += n;
        return 1;
    }
    if (te.pass == 1) {                                            /* measuring pass: norm (peak), dc (sum) */
        if (te.job != TE_J_NORM && te.job != TE_J_DC) { te.pass = 2; te.jpos = a; return 1; }
        const int n = b - te.jpos < TE_STEP ? b - te.jpos : TE_STEP;
        if (n <= 0) { te.pass = 2; te.jpos = a; return 1; }
        te_io_read(te.t, te.jpos, buf, n);
        for (int i = 0; i < n; i++) { int v = buf[i]; te.jacc += v; if (v < 0) v = -v; if (v > te.jpeak) te.jpeak = v; }
        te.jpos += n;
        return 1;
    }
    /* writing pass: whole peak buckets read, the range inside transformed and written */
    const int32_t base = te.a0 + (te.jpos - te.a0) / TE_PK * TE_PK;
    if (base >= b) return 0;
    int32_t end = base + TE_STEP; if (end > te.a1) end = te.a1;
    const int n = end - base;
    te_io_read(te.t, base, buf, n);
    const int32_t lo = a > base ? a : base, hi = b < end ? b : end;
    const int32_t norm = te.jpeak ? (int32_t)(((int64_t)32767 << 16) / te.jpeak) : 65536;
    const int32_t gq = gain_q16(te.gain_db2), mean = (int32_t)(te.jacc / (b - a));
    if (te.job == TE_J_REV || te.job == TE_J_UNDO) {              /* from the undo file: reversed / as saved */
        for (int32_t s = lo; s < hi; ) {
            int32_t m = hi - s; if (m > TE_STEP) m = TE_STEP;
            if (te.job == TE_J_UNDO) { te_undo_io(0, s - a, ubuf, m); for (int32_t i = 0; i < m; i++) buf[s - base + i] = ubuf[i]; }
            else {                                                 /* s .. s + m <- original (b - 1 - s) .. down */
                const int32_t o = b - s - m;                    /* undo file offset of orig[a + b - s - m] */
                te_undo_io(0, o, ubuf, m);
                for (int32_t i = 0; i < m; i++) buf[s - base + i] = ubuf[m - 1 - i];
            }
            s += m;
        }
    } else for (int32_t s = lo; s < hi; s++) {
        int16_t *p = &buf[s - base]; int32_t v = *p;
        switch (te.job) {
        case TE_J_ZERO: v = 0; break;
        case TE_J_GAIN: v = (int32_t)((int64_t)v * gq >> 16); break;
        case TE_J_NORM: v = (int32_t)((int64_t)v * norm >> 16); break;
        case TE_J_FADE: v = v * fade_g(s) >> 15; break;
        case TE_J_DC:   v -= mean; break;
        }
        *p = sat(v);
    }
    if (hi > lo) te_io_write(te.t, lo, buf + (lo - base), hi - lo);
    peaks_of(base, buf, n);
    for (int i = 0; i < TE_RB; i++) if (te.rb_at[i] >= base - TE_STEP && te.rb_at[i] < end) te.rb_at[i] = -1;   /* reread */
    te.jpos = end;
    if (end >= b) { te_invalidate(a, b); return 0; }
    return 1;
}

/* ---- playback blocks (main loop fills, audio reads) ---- */
static int16_t *rb_find(int32_t blk) { for (int i = 0; i < TE_RB; i++) if (te.rb_at[i] == blk) return te.rb + i * TE_STEP; return 0; }
static void rb_fill(void)
{
    if (te.t < 0) return;
    const int32_t h = te.head & ~(TE_STEP - 1);
    const int32_t want[3] = { h, h + TE_STEP, h - TE_STEP };
    static uint32_t tick; tick++;
    for (int w = 0; w < 3; w++) {
        const int32_t blk = want[w];
        if (blk < (te.a0 & ~(TE_STEP - 1)) || blk >= te.a1) continue;
        int k = -1;
        for (int i = 0; i < TE_RB; i++) if (te.rb_at[i] == blk) { k = i; break; }
        if (k >= 0) { te.rb_used[k] = tick; continue; }
        uint32_t age = 0; k = 0;                                   /* the least recently wanted buffer */
        for (int i = 0; i < TE_RB; i++) {
            int keep = 0; for (int x = 0; x < 3; x++) if (te.rb_at[i] == want[x]) keep = 1;
            if (!keep && tick - te.rb_used[i] >= age) { age = tick - te.rb_used[i]; k = i; }
        }
        te.rb_at[k] = -1;
        te_io_read(te.t, blk, te.rb + k * TE_STEP, TE_STEP);
        for (int i = 0; i < TE_STEP; i++) if (!te_covered(blk + i)) te.rb[k * TE_STEP + i] = 0;   /* cut gaps play silent */
        te.rb_used[k] = tick; te.rb_at[k] = blk;
        return;                                                    /* one block per pass */
    }
}
static int16_t rd(int32_t s)
{
    if (s < te.a0 || s >= te.a1) return 0;
    const int16_t *p = rb_find(s & ~(TE_STEP - 1));
    return p ? p[s & (TE_STEP - 1)] : 0;
}
void te_block(int16_t *l, int16_t *r)                              /* audio ISR */
{
    if (te.t < 0) return;
    int32_t a, b; sel_range(&a, &b);
    if (te.play == 1) {
        /* fade mode: heard through the fade (gain at the block's two ends, linear between: no division per sample) */
        const int fade = te.mode == TE_M_FADE;
        int32_t g0 = 32767, g1 = 32767;
        if (fade) {
            const int32_t h0 = te.head, h1 = te.head + 64;
            g0 = h0 >= a && h0 < b ? fade_gain(h0, a, b, te.fd_shape, te.fd_curve, te.fd_pct) : 32767;
            g1 = h1 >= a && h1 < b ? fade_gain(h1, a, b, te.fd_shape, te.fd_curve, te.fd_pct) : g0;
        }
        for (int i = 0; i < 64; i++) {
            if (te.head >= b || te.head >= te.a1) { te.play = 0; te.head = te.play_from; for (; i < 64; i++) l[i] = r[i] = 0; return; }
            int32_t v = rd(te.head++);
            if (fade) v = v * (g0 + ((g1 - g0) * i >> 6)) >> 15;
            l[i] = r[i] = (int16_t)v;
        }
        return;
    }
    if (te.scrub) {                                                /* tape-like: the head moves at the scrub speed, slowing down */
        for (int i = 0; i < 64; i++) {
            const int32_t s0 = rd(te.head), s1 = rd(te.head + 1);
            l[i] = r[i] = (int16_t)(s0 + ((s1 - s0) * (int32_t)(te.hfrac >> 1) >> 15));
            int64_t p = ((int64_t)te.head << 16) + te.hfrac + te.scrub;
            if (p < (int64_t)te.a0 << 16) p = (int64_t)te.a0 << 16;
            if (p > (int64_t)(te.a1 - 2) << 16) p = (int64_t)(te.a1 - 2) << 16;
            te.head = (int32_t)(p >> 16); te.hfrac = (uint32_t)p & 0xFFFF;
        }
        te.scrub = te.scrub * 15 / 16;
        if (te.scrub > -2048 && te.scrub < 2048) te.scrub = 0;
    }
}

/* ---- controls (key thread) ---- */
void te_play_key(void)
{
    if (te.play == 1) { te.play = 2; return; }
    if (te.play == 0) { int32_t a, b; sel_range(&a, &b); if (te.head < a || te.head >= b) te.head = a; te.play_from = te.head; }
    te.scrub = 0; te.play = 1;
}
void te_stop_key(void)                                           /* stop: the head to the blue marker, else the clip start */
{ te.play = 0; te.scrub = 0; te.head = te.play_from = te.s1 > te.s0 ? te.s0 : te.a0; }
void te_rescan(void)                                             /* the tape changed under us (a drop): rows, peaks, blocks again */
{ rows_refresh(); te.pk_done = 0; te.non = 0; for (int i = 0; i < te.npk; i++) te.pk[i] = 0; for (int i = 0; i < TE_RB; i++) te.rb_at[i] = -1; te.job = TE_J_SCAN; }
void te_marker(int which, int32_t delta)                          /* delta in samples */
{
    if (te.s1 <= te.s0) { te.s0 = te.a0; te.s1 = te.a1; }          /* first move: the selection starts as the whole clip */
    if (which == 0) te.s0 = clampi(te.s0 + delta, te.a0, te.s1 - 1);
    else te.s1 = clampi(te.s1 + delta, te.s0 + 1, te.a1);
    te.last = (uint8_t)which;
}
void te_zoom(int steps)                                            /* around the last moved marker (or the head) */
{
    const int32_t len = te.a1 - te.a0;
    const int32_t c = te.s1 > te.s0 ? (te.last ? te.s1 : te.s0) : te.head;
    int64_t v = te.vlen;
    for (int i = 0; i < (steps < 0 ? -steps : steps); i++) v = steps > 0 ? v * 3 / 4 : v * 4 / 3;
    te.vlen = (int32_t)(v < 300 ? 300 : v > len ? len : v);
    te.v0 = clampi(c - te.vlen / 2, te.a0, te.a1 - te.vlen);
}
void te_scrub_turn(int32_t delta)                                  /* red: scrub speed from the turn */
{
    if (te.play == 1) te.play = 2;
    int64_t v = te.scrub + (int64_t)delta * 48;                    /* a click: about 0.75x */
    te.scrub = (int32_t)(v > 0x80000 ? 0x80000 : v < -0x80000 ? -0x80000 : v);
}

/* ---- main loop ---- */
int te_service(void)
{
    if (te.t < 0) return 0;
    if (te.job == TE_J_SCAN) {
        const int32_t pos = te.a0 + te.pk_done, n = te.a1 - pos < TE_STEP ? te.a1 - pos : TE_STEP;
        if (n <= 0) { onsets(); te.job = TE_J_NONE; return 1; }
        te_io_read(te.t, pos, buf, n);
        for (int i = 0; i < n; i++) if (!te_covered(pos + i)) buf[i] = 0;
        peaks_of(pos, buf, n);
        te.pk_done += n;
        return 1;
    }
    if (te.job == TE_J_SAVE) { if (!save_step()) te.job = TE_J_NONE; return 1; }
    if (te.job != TE_J_NONE) {
        const int j = te.job;
        if (!job_step()) {
            te.job = TE_J_NONE;
            if (!te.msg || j != TE_J_NONE) {
                static const char *const nm[] = { "", "", "zero", "gain", "norm", "fade", "rev", "dc", "undo" };
                if (te.undo == TE_U_AUDIO || j == TE_J_UNDO) te.msg = nm[j];
            }
            onsets();
        }
        return 1;
    }
    rb_fill();
    return 0;
}

/* ---- screen ---- */
#ifdef OP1_HOST
extern void host_text(int x, int y, int align, const char *s, const uint8_t *c);
#else
static uint32_t tx[64][OP1_TEXT_SIZE / 4]; static uint64_t tx_made_m;
static const int32_t ident[9] = { 1024, 0, 0, 0, 1024, 0, 0, 0, 1024 };
#endif
static const uint8_t c_blue[4] = { 0x4D, 0x9E, 0xFF, 0xFF }, c_green[4] = { 0x00, 0xED, 0x95, 0xFF },
    c_white[4] = { 0xFF, 0xFF, 0xFF, 0xFF }, c_grey[4] = { 0x6F, 0x71, 0x73, 0xFF }, c_red[4] = { 0xFF, 0x3A, 0x5D, 0xFF },
    c_lilac[4] = { 0xAE, 0xB1, 0xDC, 0xFF };
#define X0 10
#define X1 310
#define COLS (X1 - X0)
#define YT 26
#define YB 104
#define YM 65
static void ln(void *r, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t w, const uint8_t *c)
{ op1_pt p = { x0, y0 }, q = { x1, y1 }; op1_raster_line(r, &p, &q, w, c); }
static char *put_u(char *p, uint32_t v, int digits) { char d[12]; int n = 0; do { d[n++] = (char)('0' + v % 10); v /= 10; } while (v || n < digits); while (n) *p++ = d[--n]; *p = 0; return p; }
static char *put_s(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
static char *put_time(char *p, int32_t s)                         /* m:ss.cc */
{
    uint32_t cs = (uint32_t)((int64_t)s * 100 / 44100);
    p = put_u(p, cs / 6000, 1); *p++ = ':'; p = put_u(p, cs / 100 % 60, 2); *p++ = '.'; return put_u(p, cs % 100, 2);
}
static void text_sz(void *r, int slot, int x, int y, int align, const char *s, const uint8_t *c, int size)
{
#ifdef OP1_HOST
    (void)r; (void)slot; (void)size; host_text(x, y, align, s, c);
#else
    static char shown[64][24];
    void *o = tx[slot];
    if (!(tx_made_m >> slot & 1)) {                             /* once per slot: its place and colour are fixed */
        op1_text_ctor(o, OP1_Q10(x), y, size, c);
        *(int32_t *)((uint8_t *)o + 0x60) = align;
        tx_made_m |= 1ull << slot; shown[slot][0] = 1;
    }
    int same = 1; for (int i = 0; i < 24; i++) { if (shown[slot][i] != s[i]) { same = 0; break; } if (!s[i]) break; }
    if (!same) { op1_text_set(o, s); for (int i = 0; i < 24; i++) { shown[slot][i] = s[i]; if (!s[i]) break; } }
    op1_text_draw(o, r, ident);
#endif
}
static void text(void *r, int slot, int x, int y, int align, const char *s, const uint8_t *c) { text_sz(r, slot, x, y, align, s, c, 12); }
void te_texts_init(void) {}
static int32_t xq(int32_t s) { return OP1_Q10(X0) + (int32_t)(((int64_t)(s - te.v0) * COLS << 10) / te.vlen); }
static void draw_name(void *r)                                     /* the name: one text per character (monospaced), the cursor
                                                                    * a line between them; the letters below, the chosen one white */
{
        const int cw = 14, nx = 160 - (TE_NAME_MAX * cw) / 2;
    for (int i = 0; i < TE_NAME_MAX; i++) {
        char ch[2] = { i < te.nlen ? (te.name[i] == ' ' ? 0 : te.name[i]) : 0, 0 };
        text_sz(r, 10 + i, nx + i * cw + cw / 2, 34, 1, ch, c_white, 20);
    }
    for (int i = 0; i < TE_NAME_MAX; i++) ln(r, OP1_Q10(nx + i * cw + 2), OP1_Q10(62), OP1_Q10(nx + i * cw + cw - 2), OP1_Q10(62), 0x300, c_grey);
    const int32_t cx = OP1_Q10(nx + te.ncur * cw);
    ln(r, cx, OP1_Q10(32), cx, OP1_Q10(64), 0x500, c_green);
    for (int k = -4; k <= 4; k++) {                            /* the letters: the chosen one in the middle */
        const int i = ((te.nabc + k) % TE_NABC + TE_NABC) % TE_NABC;
        char ch[3] = { TE_ABC[i], 0, 0 };
        if (ch[0] == ' ') { ch[0] = '_'; }
        text_sz(r, k ? 30 + k + 4 : 29, 160 + k * 20, 82, 1, ch, k ? c_grey : c_white, k ? 16 : 20);
    }
    ln(r, OP1_Q10(151), OP1_Q10(108), OP1_Q10(169), OP1_Q10(108), 0x500, c_blue);
    text(r, 4, 40, 128, 1, "ok", c_white);
    text(r, 7, 280, 128, 1, "cancel", c_white);
}
void te_draw(void *r)
{
    if (te_lib.on) { te_lib_draw(r); return; }
    if (te.t < 0) return;
    {                                                              /* a message stays 1 s (from its first frame) */
        static const char *shown; static uint32_t t0;
        if (te.msg != shown) { shown = te.msg; t0 = op1_cycles(); }
        else if (te.msg && op1_cycles() - t0 > 400000000u) te.msg = shown = 0;
    }
    char s[40], *p;
    int32_t a, b; sel_range(&a, &b);
    const int sel = te.s1 > te.s0;
    p = put_s(s, "t"); put_u(p, (uint32_t)te.t + 1, 1); text(r, 0, X0, 4, 0, s, c_white);
    p = put_time(s, a); p = put_s(p, " - "); put_time(p, b); text(r, 1, X0 + 22, 4, 0, s, c_lilac);
    { uint32_t cs = (uint32_t)((int64_t)(b - a) * 100 / 44100); p = put_u(s, cs / 100, 1); *p++ = '.'; p = put_u(p, cs % 100, 2); put_s(p, " s"); }
    text(r, 2, X1, 4, 2, s, c_white);
    if (te.job != TE_J_NONE) {                                     /* progress */
        int32_t pc = te.job == TE_J_SCAN ? (int32_t)((int64_t)te.pk_done * 100 / (te.a1 - te.a0))
                   : (int32_t)((int64_t)(te.jpos - te.ja) * 100 / (te.jb - te.ja + 1));
        p = put_s(s, te.job == TE_J_SCAN ? "reading " : te.pass == 0 ? "saving " : "working "); p = put_u(p, (uint32_t)clampi(pc, 0, 100), 1); put_s(p, "%");
        text(r, 3, 232, 4, 1, s, c_red);
    } else if (te.msg) text(r, 3, 232, 4, 1, te.msg, c_red);
    if (te.mode == TE_M_NAME) { draw_name(r); return; }
    /* waveform */
    for (int c = 0; c < COLS; c++) {
        const int32_t s0 = te.v0 + (int32_t)((int64_t)te.vlen * c / COLS), s1 = te.v0 + (int32_t)((int64_t)te.vlen * (c + 1) / COLS);
        if (!te_covered((s0 + s1) / 2) || s0 - te.a0 >= te.pk_done) continue;
        int32_t i0 = (s0 - te.a0) / TE_PK, i1 = (s1 - te.a0 + TE_PK - 1) / TE_PK, m = 0;
        if (i1 <= i0) i1 = i0 + 1;
        for (int32_t i = i0; i < i1 && i < te.npk; i++) if (te.pk[i] > m) m = te.pk[i];
        int32_t amp = m;
        if (te.mode == TE_M_FADE && s0 >= a && s0 < b) { te.ja = a; te.jb = b; te.jfade = te.fd_shape; te.jcurve = te.fd_curve; te.jparam = te.fd_pct; amp = amp * fade_g(s0) >> 15; }
        int32_t h = amp * (YB - YT) * 512 / 32768;                 /* Q10 half height */
        if (h < 0x200) h = 0x200;
        const int32_t x = OP1_Q10(X0 + c) + 0x200;
        ln(r, x, OP1_Q10(YM) - h, x, OP1_Q10(YM) + h, 0x400, !sel || (s0 >= a && s0 < b) ? c_white : c_grey);
    }
    ln(r, OP1_Q10(X0), OP1_Q10(YM), OP1_Q10(X1), OP1_Q10(YM), 0x300, c_grey);
    if (te.mode == TE_M_FADE) {                                    /* the gain curve */
        int32_t px = -1, py = 0;
        for (int i = 0; i <= 40; i++) {
            const int32_t s1 = a + (int32_t)((int64_t)(b - a - 1) * i / 40), x = xq(s1), y = OP1_Q10(YB) - (int32_t)((int64_t)fade_g(s1) * (YB - YT) * 1024 / 32767);
            if (px >= 0 && x >= OP1_Q10(X0) && x <= OP1_Q10(X1) && (x != px || y != py)) ln(r, px, py, x, y, 0x400, c_red);
            px = x; py = y;
        }
    }
    if (sel) {                                                     /* markers: start blue, end green */
        const int32_t xa = xq(te.s0), xb = xq(te.s1);
        if (xa >= OP1_Q10(X0) && xa <= OP1_Q10(X1)) { ln(r, xa, OP1_Q10(YT - 6), xa, OP1_Q10(YB + 2), 0x500, c_blue); ln(r, xa, OP1_Q10(YT - 6), xa + OP1_Q10(4), OP1_Q10(YT - 6), 0x500, c_blue); }
        if (xb >= OP1_Q10(X0) && xb <= OP1_Q10(X1)) { ln(r, xb, OP1_Q10(YT - 6), xb, OP1_Q10(YB + 2), 0x500, c_green); ln(r, xb, OP1_Q10(YT - 6), xb - OP1_Q10(4), OP1_Q10(YT - 6), 0x500, c_green); }
    }
    for (int i = 0; i < te.non; i++) {                             /* detected peaks: grey ticks above */
        const int32_t x = xq(te.on[i]);
        if (x >= OP1_Q10(X0) && x <= OP1_Q10(X1)) ln(r, x, OP1_Q10(YT - 4), x, OP1_Q10(YT - 1), 0x400, c_grey);
    }
    {                                                              /* head */
        const int32_t x = xq(te.head);
        if (x >= OP1_Q10(X0) && x <= OP1_Q10(X1)) {
            ln(r, x, OP1_Q10(YT - 2), x, OP1_Q10(YB + 2), 0x500, c_red);
            ln(r, x - OP1_Q10(2.5), OP1_Q10(YB + 4.5), x + OP1_Q10(2.5), OP1_Q10(YB + 4.5), 0x500, c_red);
        }
    }
    {                                                              /* overview: the clip, the view, the head */
        const int32_t len = te.a1 - te.a0, y = OP1_Q10(116);
        ln(r, OP1_Q10(X0), y, OP1_Q10(X1), y, 0x400, c_grey);
        const int32_t va = OP1_Q10(X0) + (int32_t)((int64_t)(te.v0 - te.a0) * COLS * 1024 / len);
        const int32_t vb = OP1_Q10(X0) + (int32_t)((int64_t)(te.v0 + te.vlen - te.a0) * COLS * 1024 / len);
        ln(r, va, y, vb > va + 0x400 ? vb : va + 0x400, y, 0x600, c_white);
        const int32_t hx = OP1_Q10(X0) + (int32_t)((int64_t)(te.head - te.a0) * COLS * 1024 / len);
        ln(r, hx, y - OP1_Q10(3), hx, y + OP1_Q10(3), 0x400, c_red);
    }
    /* key labels */
#ifdef OP1_HOST
    extern int host_te_shift;
    const int shift = host_te_shift;
#else
    const int shift = *(volatile uint8_t *)0x01DD7F78;
#endif
    static const char *const L[4][4] = { { "trim", "cut", "norm", "fade" }, { "zero", "rev", "gain", "dc" },
                                         { "ok", 0, 0, "cancel" }, { "ok", "", "", "cancel" } };
    static const char *const shp[3] = { "in", "out", "both" }, *const crv[3] = { "linear", "power", "log" };
    for (int k = 0; k < 4; k++) {
        const char *l = te.mode == TE_M_FADE ? (k == 1 ? shp[te.fd_shape % 3] : k == 2 ? crv[te.fd_curve % 3] : L[2][k])
                      : te.mode == TE_M_GAIN ? L[3][k] : L[shift ? 1 : 0][k];
        if (te.mode == TE_M_GAIN && k == 1) {                      /* gain value */
            p = s; int g = te.gain_db2; if (g < 0) { *p++ = '-'; g = -g; } else *p++ = '+';
            p = put_u(p, (uint32_t)g / 2, 1); *p++ = '.'; p = put_u(p, (uint32_t)(g & 1) * 5, 1); put_s(p, " db"); l = s;
        }
        if (te.mode == TE_M_FADE && k == 1) {                      /* fade label + length */
            p = put_s(s, shp[te.fd_shape % 3]); *p++ = ' '; p = put_u(p, te.fd_pct, 1); put_s(p, "%"); l = s;
        }
        text(r, 4 + k, 40 + 80 * k, 128, 1, l, c_white);
    }
}

/* ---- clip library screen ---- */
te_lib_t te_lib;
void te_lib_draw(void *r)
{
    {
        static const char *shown; static uint32_t t0;
        if (te.msg != shown) { shown = te.msg; t0 = op1_cycles(); }
        else if (te.msg && op1_cycles() - t0 > 400000000u) te.msg = shown = 0;
    }
    char s[40], *p;
    const int pg = te_lib.page;
    text(r, 0, X0, 4, 0, "", c_white);
    text(r, 1, X0 + 22, 4, 0, pg == TE_LIB_NAME ? (te_lib.purpose == TE_LIB_SAVE ? "save clip" : "rename") : "clip library", c_lilac);
    int32_t len = pg == TE_LIB_NAME && te_lib.purpose == TE_LIB_SAVE ? te_lib.sb - te_lib.sa : te_lib.n ? te_lib.e[te_lib.sel].len : 0;
    { uint32_t cs = (uint32_t)((int64_t)len * 100 / 44100); p = put_u(s, cs / 100, 1); *p++ = '.'; p = put_u(p, cs % 100, 2); put_s(p, " s"); }
    text(r, 2, X1, 4, 2, len ? s : "", c_white);
    if (te_lib.job) {
        p = put_s(s, te_lib.job == 1 ? "saving " : "loading ");
        p = put_u(p, (uint32_t)(te_lib.len ? (int64_t)te_lib.pos * 100 / te_lib.len : 0), 1); put_s(p, "%");
        text(r, 3, 232, 4, 1, s, c_red);
    } else if (te.msg) text(r, 3, 232, 4, 1, te.msg, c_red);
    if (pg == TE_LIB_NAME) { draw_name(r); return; }
    if (pg == TE_LIB_DELETE) {
        p = put_s(s, "delete "); p = put_s(p, te_lib.e[te_lib.sel].name); put_s(p, "?");
        text_sz(r, 40, 160, 62, 1, s, c_white, 16);
        text(r, 4, 40, 128, 1, "yes", c_white); text(r, 5, 120, 128, 1, "", c_white); text(r, 6, 200, 128, 1, "", c_white);
        text(r, 7, 280, 128, 1, "no", c_white);
        return;
    }
    /* the list: the chosen clip in the middle row (white), two above and below (grey) */
    if (!te_lib.n) text_sz(r, 40, 160, 62, 1, "no clips yet", c_white, 16);
    else for (int k = -1; k <= 1; k++) {                           /* (three rows: the big middle one needs the room) */
        const int i = te_lib.sel + k, y = 60 + k * 30, slot = k ? 42 + (k + 1) * 2 : 40;
        const int ok = i >= 0 && i < te_lib.n;
        text_sz(r, slot, 40, y, 0, ok ? te_lib.e[i].name : "", k ? c_grey : c_white, k ? 16 : 20);
        if (ok) { uint32_t cs = (uint32_t)((int64_t)te_lib.e[i].len * 100 / 44100); p = put_u(s, cs / 6000, 1); *p++ = ':'; put_u(p, cs / 100 % 60, 2); }
        text_sz(r, slot + 1, 290, y + 2, 2, ok ? s : "", k ? c_grey : c_white, 16);
    }
    if (te_lib.n) ln(r, OP1_Q10(28), OP1_Q10(62), OP1_Q10(28), OP1_Q10(78), 0x500, te_lib.pv ? c_green : c_blue);   /* green: previewing */
    text(r, 4, 40, 128, 1, "load", c_white); text(r, 5, 120, 128, 1, "rename", c_white);
    text(r, 6, 200, 128, 1, "", c_white); text(r, 7, 280, 128, 1, "delete", c_white);
}
