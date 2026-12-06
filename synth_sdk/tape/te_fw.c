/* Tape clip editor (docs/93), firmware side of tape/te.c: the tape file and clip rows, the undo file, the screen
 * object over the tape page, keys / encoders (dispatcher.c), the main-loop service (screens/overlay.c tool_service),
 * the audio (screens/fxroute.c fr_snap, after the tape mix). Copyright (C) 2026 pcppcp. GPL-3.0-or-later with the
 * OP-1 firmware permission. */
#include "../op1_synth.h"
#include "../screens/slotown.h"
#include "te.h"

#define Y_OPEN     ((int (*)(const char *, int, int))0x01A997F4)
#define Y_CLOSE    ((int (*)(int))0x01A99908)
#define Y_LSEEK    ((int (*)(int, int, int))0x01A9A0E4)
#define Y_READ     ((int (*)(int, void *, unsigned))0x01A99C90)
#define TAPE_FD    (*(volatile int *)0x01B4EF44)
#define TRACK_BASE ((volatile int *)0x018C1810)
#define MALLOC     ((void *(*)(unsigned))0x01A9F348)
#define CLIPS_OBJ  ((void *)0x01AA8D70)                           /* db2::Clips: 512 x { track, start, stop }, used at +0x1800 */
#define CLIPS      ((const volatile int32_t *)0x01AA8D70)
#define CLIP_USED  ((const volatile uint8_t *)0x01AAA570)
#define CLIP_MIN   (*(volatile int32_t *)0x01AA7360)              /* add_clip's shortest clip */
#define CLIP_ADD   ((int (*)(void *, const int32_t *))0x0195CCEC)   /* (this, {track, start, stop}) -> id or -1; INSERT */
#define CLIP_DEL   ((void (*)(void *, int))0x0195D5F8)            /* (this, id); DELETE */
#define CLIP_COPY  ((int (*)(int, int32_t, int32_t, int))0x0191BBD0)   /* audio_clipboard::copy(track, start, stop, clip id) */
#define CLIP_DROP  ((void (*)(int, int32_t, int))0x0191BEA8)          /* audio_clipboard drop(track, pos, 0), as the tape key */
#define CLIPQ_BUSY() (*(volatile int32_t *)0x01AA7330 != *(volatile int32_t *)0x01AA7334)   /* clipboard queue: head != tail */
#define INVALIDATE ((void (*)(int32_t, int32_t))0x01A540C0)       /* tape_c: clean cached clips over (from, to) reload */
#define SHIFT      (*(volatile uint8_t *)0x01DD7F78)
#define T_MODE     (*(volatile int32_t *)0xFF802960)              /* 0 stop, 1 rec, 2 play, 3 wind */
#define T_POS      (*(volatile int32_t *)0xFF802974)              /* samples << 6 */
#define SEL_TRACK  (*(volatile int32_t *)0xFF802964)
#define KEY_DISPATCH ((void (*)(int, int))0x019B6C74)
#define SCREEN_TABLE ((void **)0x01DF4E54)
#define CUR_SCREEN   (*(volatile int *)0x018B65C8)
#define SCREEN_CTOR  ((void *(*)(void *, int, const char *))0x01A3BAB0)
#define ITER_SCREEN_VT ((const uint32_t *)0x019103FC)
#define SVG_LOAD     ((void *(*)(void *))0x01A503D8)
#define OUT_L      ((int16_t *)0xFF800D34)
#define OUT_R      ((int16_t *)0xFF800DB4)
extern volatile uint8_t tm_on, tm_sel;
extern int32_t tm_head_pos(int t);
extern void tm_reload(void), tape_flush_all(void);
int tape_safe_write(int fd, const void *src, unsigned n);

/* ---- platform ---- */
int te_io_read(int t, int32_t pos, int16_t *d, int n)
{
    if (Y_LSEEK(TAPE_FD, TRACK_BASE[t & 3] + pos * 2, 0) < 0) return 0;
    return Y_READ(TAPE_FD, d, (unsigned)n * 2) == n * 2;
}
int te_io_write(int t, int32_t pos, const int16_t *d, int n)
{
    if (Y_LSEEK(TAPE_FD, TRACK_BASE[t & 3] + pos * 2, 0) < 0) return 0;
    return tape_safe_write(TAPE_FD, d, (unsigned)n * 2) == n * 2;
}
static int ufd = -1;
int te_undo_io(int write, int32_t off, int16_t *d, int n)
{
    if (ufd < 0) ufd = Y_OPEN("/yaffs2/user/te_undo.raw", 0x42, 0x180);   /* O_RDWR | O_CREAT */
    if (ufd < 0 || Y_LSEEK(ufd, off * 2, 0) < 0) return 0;
    return write ? tape_safe_write(ufd, d, (unsigned)n * 2) == n * 2 : Y_READ(ufd, d, (unsigned)n * 2) == n * 2;
}
int te_clips(int t, te_span *out, int max)
{
    int n = 0;
    for (int i = 0; i < 512 && n < max; i++) if (CLIP_USED[i] && CLIPS[i * 3] == t) { out[n].a = CLIPS[i * 3 + 1]; out[n].b = CLIPS[i * 3 + 2]; n++; }
    for (int i = 1; i < n; i++) for (int k = i; k > 0 && out[k].a < out[k - 1].a; k--) { te_span x = out[k]; out[k] = out[k - 1]; out[k - 1] = x; }
    return n;
}
int te_clip_add(int t, int32_t a, int32_t b)
{
    if (b - a < CLIP_MIN) return 1;                              /* (add_clip refuses it too) */
    const int32_t rec[3] = { t, a, b };
    return CLIP_ADD(CLIPS_OBJ, rec) < 0;
}
int te_clip_del(int t, int32_t a, int32_t b)
{
    for (int i = 0; i < 512; i++) if (CLIP_USED[i] && CLIPS[i * 3] == t && CLIPS[i * 3 + 1] == a && CLIPS[i * 3 + 2] == b) { CLIP_DEL(CLIPS_OBJ, i); return 0; }
    return 1;
}
void te_invalidate(int32_t a, int32_t b) { INVALIDATE(a, b); tm_reload(); }
void *te_alloc(unsigned n) { return MALLOC(n); }

/* ---- screen object over the tape page ---- */
static uint32_t te_scr[32], te_vt[10];
static int te_id = -1;
static so_owner own = { te_scr, 0, 0, 0, 0 };          /* (obj: what so_install puts in) */
static void scr_init(void *scr) { (void)scr; }
static void scr_update(void *scr, int dt) { op1_screen_draw(scr, dt); te_draw(op1_raster()); }

/* a short note over the tape page when the editor cannot open (op1_overlay, screens/overlay.c) */
static const char *note; static uint32_t note_t;
static uint32_t now(void) { uint32_t c; __asm__ volatile ("%0 = CYCLES;" : "=d"(c)); return c; }
static int note_draw(void *r)
{
    if (!note || now() - note_t > 600000000u) { note = 0; return 0; }   /* 1.5 s */
    static uint32_t o[OP1_TEXT_SIZE / 4]; static const char *shown; static const uint8_t red[4] = { 0xFF, 0x3A, 0x5D, 0xFF };
    static const int32_t id9[9] = { 1024, 0, 0, 0, 1024, 0, 0, 0, 1024 };
    if (!shown) { op1_text_ctor(o, OP1_Q10(160), 4, 12, red); *(int32_t *)((uint8_t *)o + 0x60) = 1; }
    if (shown != note) { op1_text_set(o, note); shown = note; }
    op1_text_draw(o, r, id9);
    return 1;
}
static const op1_tool_t note_tool = { 0, 0, note_draw };
static void say(const char *s) { note = s; note_t = now(); op1_overlay(&note_tool); }
/* ---- open / close: asked on the key thread, done on the main loop ---- */
static volatile uint8_t req;                                     /* 1 open, 2 close */
int te_is_open(void) { return te.t >= 0; }
static void do_close(void)
{
    te_close();
    if (te_id >= 0) so_restore(&own, SCREEN_TABLE);
    if (ufd >= 0) { Y_CLOSE(ufd); ufd = -1; }
}
volatile int32_t te_last, te_last_head;                         /* (sysmon / op1dev: the last open: 0x100 | err << 4 | track) */
static void do_open(void)
{
    const int id = CUR_SCREEN;
    if (id < 0 || id >= 0x44) return;
    if (te_id != id) {                                           /* the object, once (for this slot) */
        void *saved = SCREEN_TABLE[id];
        SCREEN_CTOR(te_scr, id, "usbout.svg");                   /* empty svg: drawn in code */
        SCREEN_TABLE[id] = saved;
        for (int i = 0; i < 10; i++) te_vt[i] = ITER_SCREEN_VT[i];
        te_vt[3 * 2 + 1] = (uint32_t)scr_update; te_vt[4 * 2 + 1] = (uint32_t)scr_init;
        te_scr[3] = (uint32_t)te_vt;
        te_scr[0] = (uint32_t)SVG_LOAD((void *)te_scr[2]);
        if (!te_scr[0]) return;
        te_id = id;
    }
    tape_flush_all();                                            /* the file up to date before we read it */
    const int t = (tm_on ? tm_sel : SEL_TRACK) & 3;
    const int32_t head = tm_on ? tm_head_pos(t) : T_POS >> 6;
    te_last = 0x100 | t; te_last_head = head;
    { const int e = te_open(t, head); if (e) { te_last |= e << 4; say(e == 1 ? "no clip here" : "no memory"); return; } }                                /* no clip under the head / no memory */
    so_install(&own, SCREEN_TABLE, te_id);
}
static uint32_t flushed;
static volatile uint8_t drop_wait;
static int32_t lift_a, lift_n, lift_done;                       /* lift: the audio written back (lift_n >= 0: in progress) */
static te_span drop_keep[64]; static int drop_nk; static int32_t drop_p, drop_n;                                /* a drop queued: rescan once the clipboard is done */
volatile int32_t te_dev_add[4];                                   /* op1dev: { go = 1, track, start, stop } -> go = 2 ok / 3 refused */
void te_fw_service(void)                                         /* main loop */
{
    if (req == 1) { req = 0; if (te.t < 0) do_open(); }
    if (req == 2) { req = 0; if (te.t >= 0) do_close(); }
    if (te_dev_add[0] == 1) te_dev_add[0] = te_clip_add(te_dev_add[1], te_dev_add[2], te_dev_add[3]) ? 3 : 2;
    if (te.t < 0) return;
    if (drop_wait) {                                             /* the queue empty for 0.5 s (the worker ran the job it popped) */
        static uint32_t t0;
        if (drop_wait == 1 || CLIPQ_BUSY()) { t0 = now(); drop_wait = 2; }
        else if (now() - t0 > 200000000u) {
            drop_wait = 0;
            te_span cur[64]; const int nc = te_clips(te.t, cur, 64);
            for (int i = 0; i < drop_nk; i++) {                  /* each kept part not covered now: added back */
                const te_span part[2] = { { drop_keep[i].a, drop_keep[i].b < drop_p ? drop_keep[i].b : drop_p },
                                          { drop_keep[i].a > drop_p + drop_n ? drop_keep[i].a : drop_p + drop_n, drop_keep[i].b } };
                for (int k = 0; k < 2; k++) {
                    if (part[k].b <= part[k].a) continue;
                    int hit = 0; for (int j = 0; j < nc; j++) if (cur[j].a < part[k].b && cur[j].b > part[k].a) hit = 1;
                    if (!hit) te_clip_add(te.t, part[k].a, part[k].b);
                }
            }
            if (lift_n < 0) { lift_n = *(volatile int32_t *)0x01AA7104; lift_done = 0; }   /* a lift: its audio back next */
            else te_rescan();
        }
    }
    if (!drop_wait && lift_n > 0) {                              /* the lifted audio back, 64 KB a pass, from the clipboard */
        const int16_t *src = *(int16_t *const *)0x02040000;      /* the clipboard's buffer (one track) */
        const int n = lift_n - lift_done < 0x8000 ? lift_n - lift_done : 0x8000;
        if (src && n > 0) te_io_write(te.t, lift_a + lift_done, src + lift_done, n);
        lift_done += n;
        if (n <= 0 || lift_done >= lift_n) { lift_n = 0; te_invalidate(lift_a, lift_a + lift_done); te_rescan(); }
        return;
    }
    if (te.job != TE_J_NONE && te.job != TE_J_SCAN && flushed != 1) { tape_flush_all(); flushed = 1; }   /* (cache saved) */
    if (te.job == TE_J_NONE) flushed = 0;
    for (int k = 0; k < 4 && te_service(); k++) {}               /* a few steps per pass (64 KB) */
}
void te_fw_audio(void)                                           /* audio ISR, after the tape mix (fr_snap) */
{
    if (te.t >= 0 && (te.play == 1 || te.scrub)) te_block(OUT_L, OUT_R);
}

/* ---- keys (key thread): 1 = consumed ---- */
static uint8_t taken[0x40];
int te_fw_combo(int code, int pressed, int tape_held, int on_tape)   /* tape held + scissors: open / close */
{
    if (code != 0x0C) return 0;
    if (!pressed) { if (taken[code]) { taken[code] = 0; return 1; } return 0; }
    if (!tape_held || (!on_tape && te.t < 0)) return 0;
    if (te.t >= 0) req = 2;
    else {
        if (T_MODE == 1) { say("recording"); taken[code] = 1; return 1; }   /* recording: not now */
        if (T_MODE != 0) { KEY_DISPATCH(0x23, 1); KEY_DISPATCH(0x23, 0); }   /* the tape stops (STOP) */
        req = 1;
    }
    taken[code] = 1;
    return 1;
}
static int32_t col(void) { int32_t c = te.vlen / 300; return c < 1 ? 1 : c; }
static void follow(int32_t s)                                    /* keep s in view */
{
    if (s < te.v0) te.v0 = s; else if (s >= te.v0 + te.vlen) te.v0 = s - te.vlen + 1;
    if (te.v0 < te.a0) te.v0 = te.a0;
    if (te.v0 + te.vlen > te.a1) te.v0 = te.a1 - te.vlen;
}
int te_fw_key(int code, int pressed)
{
    if (te.t < 0 || code >= 0x40) return 0;
    if (code >= 0x02 && code <= 0x05) { if (pressed) req = 2; return 0; }   /* mode keys (TAPE: the tape screen again): close, act as usual */
    const int ours = (code >= 0x06 && code <= 0x0C) || (code >= 0x21 && code <= 0x25) || (code >= 0x3B && code <= 0x3E);
    if (!ours) return 0;
    if (!pressed) return 1;
    const int sh = SHIFT;
    if (te.job != TE_J_NONE && code != 0x22 && code != 0x23) return 1;   /* working: transport only */
    te.msg = 0;
    switch (code) {
    case 0x22: case 0x3E: te_play_key(); break;                  /* PLAY / red push */
    case 0x23: te_stop_key(); break;
    case 0x24: case 0x25: {                                      /* < / >: the head (Shift: the last marker) to a detected peak */
        const int dir = code == 0x25 ? 1 : -1;
        if (!sh) { const int32_t p = te_next_peak(te.head, dir); if (p >= 0) { te.head = p; te.play_from = p; follow(p); } }
        else {
            if (te.s1 <= te.s0) { te.s0 = te.a0; te.s1 = te.a1; }
            const int32_t cur = te.last ? te.s1 : te.s0, p = te_next_peak(cur, dir);
            if (p >= 0) { te_marker(te.last, p - cur); follow(p); }
        }
        break;
    }
    case 0x0C: te_undo_do(); break;                              /* scissors: undo */
    case 0x0A: {                                                 /* lift: the selection (or the clip) to the clipboard */
        int32_t a = te.s1 > te.s0 ? te.s0 : te.a0, b = te.s1 > te.s0 ? te.s1 : te.a1, id = -1;
        for (int i = 0; i < 512; i++) if (CLIP_USED[i] && CLIPS[i * 3] == te.t && CLIPS[i * 3 + 1] <= a && a < CLIPS[i * 3 + 2]) { id = i; break; }
        if (b - a > 3969000) te.msg = "too long";                /* (the stock lift's 90 s) */
        else {
            drop_nk = te_clips(te.t, drop_keep, 64); drop_p = drop_n = 0;   /* R246's lift takes the clip off the tape: back after it */
            lift_a = a; lift_n = -1;                             /* and zeroes its audio: written back from the clipboard */
            if (id < 0 || !CLIP_COPY(te.t, a, b, id)) te.msg = "no lift"; else { te.msg = "lifted"; drop_wait = 1; }
        }
        break;
    }
    case 0x0B:                                                   /* drop: the clipboard onto the track at the blue marker / head */
        if (*(volatile int32_t *)0x01AA7108 != 1 || *(volatile int32_t *)0x01AA7104 <= 0) { te.msg = "nothing to drop"; break; }
        drop_p = te.s1 > te.s0 ? te.s0 : te.head; drop_n = *(volatile int32_t *)0x01AA7104;
        drop_nk = te_clips(te.t, drop_keep, 64);                 /* R246's drop removes the clips it lands on whole: the
                                                                  * parts outside the dropped range come back after it */
        CLIP_DROP(te.t, drop_p, 0);
        te.undo = TE_U_NONE; te.msg = "drop"; drop_wait = 1;
        break;
    case 0x06: case 0x07: case 0x08: case 0x09: {
        const int k = code - 0x06;
        if (te.mode == TE_M_FADE) {
            if (k == 0) { te_tool(TE_J_FADE); te.mode = TE_M_EDIT; }
            else if (k == 1) te.fd_shape = (uint8_t)((te.fd_shape + 1) % 3);
            else if (k == 2) te.fd_curve = (uint8_t)((te.fd_curve + 1) % 3);   /* linear, power, log */
            else te.mode = TE_M_EDIT;
        } else if (te.mode == TE_M_GAIN) {
            if (k == 0) { te_tool(TE_J_GAIN); te.mode = TE_M_EDIT; }
            else if (k == 3) te.mode = TE_M_EDIT;
        } else if (!sh) {
            if (k == 0) te_trim(); else if (k == 1) te_cut(); else if (k == 2) te_tool(TE_J_NORM); else te.mode = TE_M_FADE;
        } else {
            if (k == 0) te_tool(TE_J_ZERO); else if (k == 1) te_tool(TE_J_REV); else if (k == 2) { te.mode = TE_M_GAIN; te.gain_db2 = 0; } else te_tool(TE_J_DC);
        }
        break;
    }
    default: break;                                              /* REC, lift, drop, the other pushes: swallowed */
    }
    return 1;
}
int te_fw_knob(int knob, int delta)
{
    if (te.t < 0 || knob < 0 || knob > 3) return 0;
    static int32_t acc[4];
    if (knob == 3 && !SHIFT && te.mode != TE_M_GAIN) { te_scrub_turn(delta); return 1; }   /* scrub: the raw turn */
    if ((acc[knob] > 0 && delta < 0) || (acc[knob] < 0 && delta > 0)) acc[knob] = 0;
    acc[knob] += delta;
    const int st = acc[knob] / 1024;                             /* a step per hardware click */
    acc[knob] -= st * 1024;
    if (!st) return 1;
    const int sh = SHIFT;
    switch (knob) {
    case 0:
        if (te.mode == TE_M_FADE) { int p = te.fd_pct + st * 5; te.fd_pct = (uint8_t)(p < 5 ? 5 : p > 100 ? 100 : p); break; }
        te_marker(0, st * (sh ? (col() / 8 > 0 ? col() / 8 : 1) : col())); follow(te.s0); break;
    case 1: te_marker(1, st * (sh ? (col() / 8 > 0 ? col() / 8 : 1) : col())); follow(te.s1); break;
    case 2:
        if (sh && te.s1 > te.s0) {                               /* move the selection, length kept */
            int32_t d = st * col();
            if (te.s0 + d < te.a0) d = te.a0 - te.s0;
            if (te.s1 + d > te.a1) d = te.a1 - te.s1;
            te.s0 += d; te.s1 += d; follow(te.last ? te.s1 : te.s0);
        } else te_zoom(st);
        break;
    case 3:
        if (te.mode == TE_M_GAIN) { int g = te.gain_db2 + st; te.gain_db2 = (int16_t)(g < -48 ? -48 : g > 48 ? 48 : g); }
        else { te.v0 += st * (te.vlen / 10 > 0 ? te.vlen / 10 : 1); follow(te.v0); if (te.v0 + te.vlen > te.a1) te.v0 = te.a1 - te.vlen; if (te.v0 < te.a0) te.v0 = te.a0; }
        break;
    }
    return 1;
}
