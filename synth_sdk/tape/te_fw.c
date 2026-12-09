/* Tape clip editor (docs/93), firmware side of tape/te.c: the tape file and clip rows, the undo file, the screen
 * object over the tape page, keys / encoders (dispatcher.c), the main-loop service (screens/overlay.c tool_service),
 * the audio (screens/fxroute.c fr_snap, after the tape mix). Copyright (C) 2026 pcppcp. GPL-3.0-or-later with the
 * OP-1 firmware permission. */
#include "../op1_synth.h"
#include "../screens/slotown.h"
#include "te.h"
static int16_t pv_b[2][TE_STEP]; static volatile int32_t pv_blk[2] = { -1, -1 }; static volatile int32_t pv_pos, pv_len;   /* library preview */
static void pv_start(void);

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

/* ---- sampler presets (te.c REC): user/audio/preset_synth/sampler/<name>.raw + a synth_user row (folder "sampler", what the
 * sampler entry of the synth list shows), then
 * R246 reloads its preset list (load_synth_presets 0x01A0567C, as the snapshot save does) ---- */
#define Y_MKDIR    ((int (*)(const char *, int))0x01A9A886)   /* (as devupd/du_fw.c) */
#define DB_USER    ((void *(*)(void))0x0196DD44)                  /* op1.db (synth_user) */
#define LOAD_SYNTH_PRESETS ((void (*)(void))0x01A0567C)
#define PRESET_DIR "/yaffs2/user/audio/preset_synth/sampler"   /* the folder the sampler entry lists (synth_type_list 0x01A02440: folder == "sampler") */
static int sfd = -1;
static char *cat(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
static void path_of(char *p, const char *name) { cat(cat(cat(p, PRESET_DIR "/"), name), ".raw"); }
int te_sample_exists(const char *name)
{
    char p[96]; path_of(p, name);
    const int fd = Y_OPEN(p, 0, 0x100);
    if (fd < 0) return 0;
    Y_CLOSE(fd); return 1;
}
int te_sample_begin(const char *name)
{
    char p[96]; path_of(p, name);
    Y_MKDIR(PRESET_DIR, 0x1FF);
    sfd = Y_OPEN(p, 0x241, 0x180);                                /* O_WRONLY | O_CREAT | O_TRUNC */
    return sfd < 0;
}
int te_sample_write(const int16_t *d, int n) { return sfd < 0 || tape_safe_write(sfd, d, (unsigned)n * 2) != n * 2; }
int te_sample_end(const char *name, int32_t n)
{
    if (sfd >= 0) { Y_CLOSE(sfd); sfd = -1; }
    if (!name) return 1;
    /* the sampler's patch for a fresh recording (patch_set_sampler 0x01A00850: end = n / 264600 of the buffer) */
    int32_t e = (int32_t)((int64_t)n * 32767 / 264600); if (e < 1) e = 1; if (e > 32767) e = 32767;
    char q[600], *p = q, num[12];
    p = cat(p, "INSERT INTO synth_user (patch,folder) VALUES('{\"adsr\":[64,10746,32767,14096,4000,64,4000,4000],"
               "\"base_freq\":261.6253662109375,\"fx_active\":false,\"fx_params\":[8000,8000,8000,8000,8000,8000,8000,8000],"
               "\"fx_type\":\"delay\",\"knobs\":[0,0,");
    for (int k = 0; k < 2; k++) {
        char *d = num + 11; *d = 0; int32_t v = e; do { *--d = (char)('0' + v % 10); v /= 10; } while (v);
        p = cat(p, d); p = cat(p, ",");
    }
    p = cat(p, "12000,0,0,11583],\"lfo_active\":false,\"lfo_params\":[16000,16000,16000,16000,0,0,0,0],"
               "\"lfo_type\":\"tremolo\",\"name\":\"");
    p = cat(p, name);
    p = cat(p, "\",\"octave\":0,\"synth_version\":1,\"type\":\"sampler\"}','sampler')");
    if (op1_db_write(DB_USER(), q)) return 1;
    LOAD_SYNTH_PRESETS();
    return 0;
}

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
void op1_toast(const char *text)                                 /* kennel's toast (chopunch/): the same note, lower case */
{
    static char tb[2][48]; static uint8_t k; char *t = tb[k ^= 1]; int i = 0;   /* (two buffers: the drawn text is cached by pointer) */
    for (; i < 47 && text[i]; i++) t[i] = text[i] >= 'A' && text[i] <= 'Z' ? (char)(text[i] + 32) : text[i];
    t[i] = 0; say(t);
}
/* ---- open / close: asked on the key thread, done on the main loop ---- */
static volatile uint8_t req;                                     /* 1 open, 2 close, 3 library shown, 4 library closed */
int te_is_open(void) { return te.t >= 0; }
static void do_close(void)
{
    te_close();
    if (te_id >= 0) so_restore(&own, SCREEN_TABLE);
    if (ufd >= 0) { Y_CLOSE(ufd); ufd = -1; }
}
volatile int32_t te_last, te_last_head;                         /* (sysmon / op1dev: the last open: 0x100 | err << 4 | track) */
static int scr_make(void)                                        /* our screen object for the current (tape) slot */
{
    const int id = CUR_SCREEN;
    if (id < 0 || id >= 0x44) return 0;
    if (te_id != id) {                                           /* the object, once (for this slot) */
        void *saved = SCREEN_TABLE[id];
        SCREEN_CTOR(te_scr, id, "usbout.svg");                   /* empty svg: drawn in code */
        SCREEN_TABLE[id] = saved;
        for (int i = 0; i < 10; i++) te_vt[i] = ITER_SCREEN_VT[i];
        te_vt[3 * 2 + 1] = (uint32_t)scr_update; te_vt[4 * 2 + 1] = (uint32_t)scr_init;
        te_scr[3] = (uint32_t)te_vt;
        te_scr[0] = (uint32_t)SVG_LOAD((void *)te_scr[2]);
        if (!te_scr[0]) return 0;
        te_id = id;
    }
    return 1;
}
static void do_open(void)
{
    if (!scr_make()) return;
    tape_flush_all();                                            /* the file up to date before we read it */
    const int t = (tm_on ? tm_sel : SEL_TRACK) & 3;
    const int32_t head = tm_on ? tm_head_pos(t) : T_POS >> 6;
    te_last = 0x100 | t; te_last_head = head;
    { const int e = te_open(t, head); if (e) { te_last |= e << 4; say(e == 1 ? "no clip here" : "no memory"); return; } }                                /* no clip under the head / no memory */
    so_install(&own, SCREEN_TABLE, te_id);
}
/* ---- clip library: user/cliplib/<n>.raw, names in op1rsettings "clip.<n>", the last loaded "cliplib.last" ---- */
#include "../screens/op1r_settings.h"
#define Y_UNLINK   ((int (*)(const char *))0x01A9A3FC)
#define LIB_DIR    "/yaffs2/user/cliplib"
#define CB_TAB     ((int16_t *volatile *)0x02040000)            /* the clipboard: a buffer per channel (lift sets the one of its
                                                                   * track to 0x02040010, 90 s: audio_clipboard 0x0191C9FC) */
#define CB_AUDIO   ((int16_t *)0x02040010)
#define CB_STATE   ((volatile int32_t *)0x01AA7100)               /* channel (-1 all), length, kind (1 tape audio); then the same
                                                                   * three as the key side sees them (drop 0x0191BEA8 needs +0x10 != 0) */
static char *put_n(char *p, int v) { char d[12]; int n = 0; do { d[n++] = (char)('0' + v % 10); v /= 10; } while (v); while (n) *p++ = d[--n]; *p = 0; return p; }
static void lib_path(char *p, int idx) { p = cat(p, LIB_DIR "/"); p = put_n(p, idx); cat(p, ".raw"); }
static void lib_key_name(char *k, int idx) { put_n(cat(k, "clip."), idx); }
static int32_t lib_size(int idx)                                  /* samples in the file, -1: none */
{
    char p[64]; lib_path(p, idx);
    const int fd = Y_OPEN(p, 0, 0x100);
    if (fd < 0) return -1;
    const int n = Y_LSEEK(fd, 0, 2); Y_CLOSE(fd);
    return n < 0 ? -1 : n / 2;
}
static void lib_refresh(void)                                     /* key thread (settings) */
{
    te_lib.n = 0;
    for (int i = 1; i <= TE_LIB_MAX; i++) {
        char k[16], nm[TE_NAME_MAX + 2]; lib_key_name(k, i);
        if (op1r_setting_get_str(k, nm, sizeof nm) <= 0) continue;
        const int32_t n = lib_size(i);
        if (n < 0) continue;
        int e = te_lib.n++;
        te_lib.e[e].idx = (uint8_t)i; te_lib.e[e].len = n;
        int c = 0; for (; nm[c] && c < TE_NAME_MAX; c++) te_lib.e[e].name[c] = nm[c];
        te_lib.e[e].name[c] = 0;
    }
    if (te_lib.sel >= te_lib.n) te_lib.sel = te_lib.n ? te_lib.n - 1 : 0;
}
static int lib_taken(const char *name, int except)
{
    for (int i = 0; i < te_lib.n; i++) {
        if (te_lib.e[i].idx == except) continue;
        const char *a = te_lib.e[i].name, *b = name; while (*a && *a == *b) a++, b++;
        if (!*a && !*b) return 1;
    }
    return 0;
}
static int lib_fd = -1, lib_idx;
static void lib_load_start(int e)                                 /* key thread: entry e into the clipboard (main loop job) */
{
    if (te_lib.job || CLIPQ_BUSY()) { te.msg = "busy"; return; }
    if (te_lib.e[e].len > TE_CLIPBOARD_MAX) { te.msg = "max 90 s"; return; }
    lib_idx = te_lib.e[e].idx; te_lib.pos = 0; te_lib.len = te_lib.e[e].len;
    op1r_setting_put("cliplib.last", lib_idx);
    te_lib.job = 2;
}
static void lib_combo(int code)                                   /* key thread: tape held + S1 / S2 / S3 */
{
    if (te_lib.on) return;
    lib_refresh();
    if (code == 0x2D) {                                          /* S1: the clip loaded last, again (none: the library) */
        const int last = op1r_setting_get("cliplib.last", 0);
        for (int i = 0; i < te_lib.n; i++) if (te_lib.e[i].idx == last) { te_lib.sel = i; lib_load_start(i); say(te.msg ? te.msg : "loading"); return; }
        code = 0x2F;
    }
    if (code == 0x2E) {                                          /* S2: the clip under the head, named first */
        const int t = (tm_on ? tm_sel : SEL_TRACK) & 3;
        const int32_t h = tm_on ? tm_head_pos(t) : T_POS >> 6;
        te_span all[64]; const int n = te_clips(t, all, 64);
        int k = -1; for (int i = 0; i < n; i++) if (h >= all[i].a && h < all[i].b) k = i;
        if (k < 0) { say("no clip here"); return; }
        if (all[k].b - all[k].a > TE_CLIPBOARD_MAX) { say("max 90 s"); return; }
        if (te_lib.n >= TE_LIB_MAX) { say("library full"); return; }
        te_lib.st = (int8_t)t; te_lib.sa = all[k].a; te_lib.sb = all[k].b;
        char nm[TE_NAME_MAX + 1], base[TE_NAME_MAX + 1];         /* the base of the last saved name (default "clip") + the first
                                                                  * free number */
        if (op1r_setting_get_str("cliplib.base", base, sizeof base) <= 0) cat(base, "clip");
        for (int i = 1; i < 1000; i++) {
            int b = 0; while (base[b] && b < TE_NAME_MAX - 4) { nm[b] = base[b]; b++; }
            nm[b++] = ' '; put_n(nm + b, i);
            if (!lib_taken(nm, -1)) break;
        }
        te_name_set(nm); te.nabc = 0;
        te_lib.page = TE_LIB_NAME; te_lib.purpose = TE_LIB_SAVE;
    } else te_lib.page = TE_LIB_LIST;
    te.msg = 0; te_lib.on = 1; req = 3;
}
static int lib_name_ok(void)                                      /* key thread: T1 on the name page */
{
    int k = te.nlen; while (k > 0 && te.name[k - 1] == ' ') te.name[--k] = 0;
    te.nlen = (uint8_t)k; if (te.ncur > k) te.ncur = (uint8_t)k;
    if (!k || te.name[0] == ' ') { te.msg = "name?"; return 0; }
    const int self = te_lib.purpose == TE_LIB_RENAME ? te_lib.e[te_lib.sel].idx : -1;
    if (lib_taken(te.name, self)) { te.msg = "name taken"; return 0; }
    char key[16];
    if (te_lib.purpose == TE_LIB_RENAME) {
        lib_key_name(key, self); op1r_setting_put_str(key, te.name);
        lib_refresh(); te_lib.page = TE_LIB_LIST; te.msg = "renamed";
        return 1;
    }
    int idx = 0;                                                 /* a free number: no name and no file */
    for (int i = 1; i <= TE_LIB_MAX && !idx; i++) {
        char nm[4]; lib_key_name(key, i);
        if (op1r_setting_get_str(key, nm, sizeof nm) <= 0 && lib_size(i) < 0) idx = i;
    }
    if (!idx) { te.msg = "library full"; return 0; }
    lib_key_name(key, idx); op1r_setting_put_str(key, te.name);
    {                                                            /* the next suggestion: this name's base (its trailing number off) */
        char base[TE_NAME_MAX + 1]; int b = te.nlen;
        while (b > 0 && te.name[b - 1] >= '0' && te.name[b - 1] <= '9') b--;
        while (b > 0 && te.name[b - 1] == ' ') b--;
        if (!b) b = te.nlen;                                     /* (all digits: kept whole) */
        for (int i = 0; i < b; i++) base[i] = te.name[i];
        base[b] = 0; op1r_setting_put_str("cliplib.base", base);
    }
    lib_idx = idx; te_lib.pos = 0; te_lib.len = te_lib.sb - te_lib.sa;
    te_lib.job = 1;                                              /* (the main loop writes it, then closes the library) */
    return 1;
}
static int lib_key(int code, int pressed)                         /* key thread, the library shown: 1 = consumed */
{
    if (code >= 0x02 && code <= 0x05) { if (pressed && !te_lib.job) { te_lib.pv = 0; req = 4; } return 0; }   /* mode keys (TAPE): close */
    const int ours = (code >= 0x06 && code <= 0x0C) || (code >= 0x21 && code <= 0x25) || (code >= 0x2D && code <= 0x2F) || (code >= 0x3B && code <= 0x3E);
    if (!ours) return 0;
    if (!pressed || te_lib.job) return 1;
    te.msg = 0;
    if (te_lib.page == TE_LIB_NAME) {
        if (code == 0x3B) te_name_insert();
        else if (code == 0x06) lib_name_ok();
        else if (code == 0x09) { if (te_lib.purpose == TE_LIB_SAVE) req = 4; else te_lib.page = TE_LIB_LIST; }
        return 1;
    }
    if (te_lib.page == TE_LIB_DELETE) {
        if (code == 0x06) {
            char p[64], key[16]; const int idx = te_lib.e[te_lib.sel].idx;
            lib_path(p, idx); Y_UNLINK(p);
            lib_key_name(key, idx); op1r_setting_put_str(key, "");
            lib_refresh(); te_lib.page = TE_LIB_LIST; te.msg = "deleted";
        } else if (code == 0x09) te_lib.page = TE_LIB_LIST;
        return 1;
    }
    if (!te_lib.n) return 1;
    if (code == 0x22) { if (!te_lib.pv) pv_start(); else te_lib.pv = te_lib.pv == 1 ? 2 : 1; return 1; }   /* PLAY: preview / pause */
    if (code == 0x23) { te_lib.pv = 0; return 1; }               /* STOP */
    if (code == 0x06) lib_load_start(te_lib.sel);
    else if (code == 0x07) { te_name_set(te_lib.e[te_lib.sel].name); te_lib.page = TE_LIB_NAME; te_lib.purpose = TE_LIB_RENAME; }
    else if (code == 0x09) te_lib.page = TE_LIB_DELETE;
    return 1;
}
static int lib_knob(int knob, int delta)
{
    static int32_t acc[4];
    if ((acc[knob] > 0 && delta < 0) || (acc[knob] < 0 && delta > 0)) acc[knob] = 0;
    acc[knob] += delta;
    const int st = acc[knob] / 1024; acc[knob] -= st * 1024;
    if (!st || te_lib.job) return 1;
    if (te_lib.page == TE_LIB_NAME) {
        if (knob == 0) te_name_letter(st);
        else if (knob == 1) { if (SHIFT) { for (int i = 0; i < (st < 0 ? -st : st); i++) te_name_delete(st < 0 ? -1 : 1); } else te_name_cursor(st); }
    } else if (te_lib.page == TE_LIB_LIST && knob == 0 && te_lib.n) {
        const int s = te_lib.sel + st; te_lib.sel = s < 0 ? 0 : s >= te_lib.n ? te_lib.n - 1 : s;
        te_lib.pv = 0;                                           /* another clip: the preview stops */
    }
    return 1;
}
/* preview (PLAY in the list): the chosen file streamed through two 16 k-sample buffers (main loop fills the one the
 * audio is not in), played at 1x into the tape output */
static int pv_fd = -1, pv_idx;
static void pv_start(void)
{
    if (te_lib.job) return;
    pv_idx = te_lib.e[te_lib.sel].idx; pv_len = te_lib.e[te_lib.sel].len; pv_pos = 0;
    pv_blk[0] = pv_blk[1] = -1;
    if (pv_fd >= 0) { Y_CLOSE(pv_fd); pv_fd = -1; }
    te_lib.pv = 1;
}
static void pv_service(void)                                      /* main loop */
{
    if (!te_lib.pv) { if (pv_fd >= 0) { Y_CLOSE(pv_fd); pv_fd = -1; } return; }
    if (pv_fd < 0) { char p[64]; lib_path(p, pv_idx); pv_fd = Y_OPEN(p, 0, 0x100); if (pv_fd < 0) { te_lib.pv = 0; return; } }
    const int32_t cur = pv_pos / TE_STEP;
    for (int w = 0; w < 2; w++) {                                /* the current block and the next */
        const int32_t blk = cur + w;
        if (blk * TE_STEP >= pv_len || pv_blk[0] == blk || pv_blk[1] == blk) continue;
        const int k = pv_blk[0] == cur ? 1 : 0;                  /* never the one being played */
        pv_blk[k] = -1;
        const int32_t n = pv_len - blk * TE_STEP < TE_STEP ? pv_len - blk * TE_STEP : TE_STEP;
        Y_LSEEK(pv_fd, blk * TE_STEP * 2, 0);
        if (Y_READ(pv_fd, pv_b[k], (unsigned)n * 2) != n * 2) { te_lib.pv = 0; return; }
        pv_blk[k] = blk;
        return;
    }
}
static void lib_service(void)                                     /* main loop: the save / load job, 32 KB a pass */
{
    pv_service();
    if (!te_lib.job) return;
    const int n = te_lib.len - te_lib.pos < TE_STEP ? te_lib.len - te_lib.pos : TE_STEP;
    char p[64];
    if (te_lib.job == 1) {                                       /* save: the clip from the tape file into a library file */
        if (te_lib.pos == 0 && lib_fd < 0) {
            tape_flush_all(); Y_MKDIR(LIB_DIR, 0x1FF); lib_path(p, lib_idx);
            lib_fd = Y_OPEN(p, 0x241, 0x180);
            if (lib_fd < 0) { te_lib.job = 0; say("no room"); req = 4; return; }
        }
        static int16_t b[TE_STEP];
        int ok = 1;
        if (n > 0) { te_io_read(te_lib.st, te_lib.sa + te_lib.pos, b, n); ok = tape_safe_write(lib_fd, b, (unsigned)n * 2) == n * 2; te_lib.pos += n; }
        if (!ok || n <= 0) {
            Y_CLOSE(lib_fd); lib_fd = -1;
            if (!ok) { lib_path(p, lib_idx); Y_UNLINK(p); }      /* (its name: dropped from the list, no file) */
            te_lib.job = 0; req = 4; say(ok ? "saved" : "no room");
        }
        return;
    }
    /* load: a library file into the clipboard (R246's tape audio kind, one track) */
    if (te_lib.pos == 0 && lib_fd < 0) {
        lib_path(p, lib_idx); lib_fd = Y_OPEN(p, 0, 0x100);
        if (lib_fd < 0) { te_lib.job = 0; say("not loaded"); return; }
        for (int i = 0; i < 6; i++) CB_STATE[i] = 0;             /* (no clipboard while it fills) */
        for (int i = 0; i < 4; i++) CB_TAB[i] = 0;
    }
    int ok = 1;
    if (n > 0) { ok = Y_READ(lib_fd, CB_AUDIO + te_lib.pos, (unsigned)n * 2) == n * 2; te_lib.pos += n; }
    if (!ok || n <= 0) {
        Y_CLOSE(lib_fd); lib_fd = -1; te_lib.job = 0;
        if (ok) {
            const int32_t ch = (tm_on ? tm_sel : SEL_TRACK) & 3;
            CB_TAB[ch] = CB_AUDIO;                               /* as R246's lift of track ch (clipboard job 2) */
            CB_STATE[0] = CB_STATE[3] = ch; CB_STATE[1] = CB_STATE[4] = te_lib.len; CB_STATE[2] = CB_STATE[5] = 1;
        }
        te.msg = ok ? "loaded" : "not loaded";
        if (!te_lib.on) say(te.msg);
    }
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
    if (req == 3) { req = 0; if (te.t < 0 && scr_make()) so_install(&own, SCREEN_TABLE, te_id); else if (te.t < 0) te_lib.on = 0; }
    if (req == 4) { req = 0; te_lib.on = 0; if (te.t < 0) so_restore(&own, SCREEN_TABLE); }
    lib_service();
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
        const int16_t *src = ((int16_t *const *)0x02040000)[*(volatile int32_t *)0x01AA7100 & 3];   /* the lifted track's buffer */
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
    if (te_lib.on && te_lib.pv == 1) {                           /* library preview */
        for (int i = 0; i < 64; i++) {
            if (pv_pos >= pv_len) { te_lib.pv = 0; for (; i < 64; i++) OUT_L[i] = OUT_R[i] = 0; return; }
            const int32_t blk = pv_pos / TE_STEP;
            const int k = pv_blk[0] == blk ? 0 : pv_blk[1] == blk ? 1 : -1;
            if (k < 0) { for (; i < 64; i++) OUT_L[i] = OUT_R[i] = 0; return; }   /* (not read yet: wait) */
            OUT_L[i] = OUT_R[i] = pv_b[k][pv_pos - blk * TE_STEP];
            pv_pos++;
        }
        return;
    }
    if (te.t >= 0 && (te.play == 1 || te.scrub)) te_block(OUT_L, OUT_R);
}

/* ---- keys (key thread): 1 = consumed ---- */
static uint8_t taken[0x40];
int te_fw_combo(int code, int pressed, int tape_held, int on_tape)   /* tape held + scissors: open / close */
{
    if (code >= 0x2D && code <= 0x2F) {                          /* tape + S1 load, S2 save, S3 the clip library */
        if (!pressed) { if (taken[code]) { taken[code] = 0; return 1; } return 0; }
        if (!tape_held || !on_tape || te.t >= 0) return 0;
        taken[code] = 1;
        lib_combo(code);
        return 1;
    }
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
    if (te_lib.on && code < 0x40) return lib_key(code, pressed);
    if (te.t < 0 || code >= 0x40) return 0;
    if (code >= 0x02 && code <= 0x05) { if (pressed) req = 2; return 0; }   /* mode keys (TAPE: the tape screen again): close, act as usual */
    const int ours = (code >= 0x06 && code <= 0x0C) || (code >= 0x21 && code <= 0x25) || (code >= 0x3B && code <= 0x3E);
    if (!ours) return 0;
    if (!pressed) return 1;
    const int sh = SHIFT;
    if (te.job != TE_J_NONE && code != 0x22 && code != 0x23) return 1;   /* working: transport only */
    te.msg = 0;
    switch (code) {
    case 0x3B: if (te.mode == TE_M_NAME) te_name_insert(); break;   /* blue push: the letter in (name) */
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
    case 0x21: te_name_open(); break;                            /* REC: save the selection as a sampler preset (name first) */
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
        if (te.mode == TE_M_NAME) { if (k == 0) te_name_save(); else if (k == 3) te.mode = TE_M_EDIT; break; }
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
    if (te_lib.on && knob >= 0 && knob < 4) return lib_knob(knob, delta);
    if (te.t < 0 || knob < 0 || knob > 3) return 0;
    static int32_t acc[4];
    if (knob == 3 && !SHIFT && te.mode != TE_M_GAIN && te.mode != TE_M_NAME) { te_scrub_turn(delta); return 1; }   /* scrub: the raw turn */
    if ((acc[knob] > 0 && delta < 0) || (acc[knob] < 0 && delta > 0)) acc[knob] = 0;
    acc[knob] += delta;
    const int st = acc[knob] / 1024;                             /* a step per hardware click */
    acc[knob] -= st * 1024;
    if (!st) return 1;
    const int sh = SHIFT;
    if (te.mode == TE_M_NAME) {                                  /* blue: letter; green: cursor (Shift: delete before / after) */
        if (knob == 0) te_name_letter(st);
        else if (knob == 1) { if (sh) { for (int i = 0; i < (st < 0 ? -st : st); i++) te_name_delete(st < 0 ? -1 : 1); } else te_name_cursor(st); }
        return 1;
    }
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
