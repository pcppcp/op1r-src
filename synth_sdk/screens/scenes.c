/* Scenes (docs/95): 16 global scenes of mixer + master FX locks, Octatrack-style.
 * Values (SCN_V): 0..3 track volume, 4..7 pan, 8..11 aux send, 12..18 master FX words 0..3, 5..7 (word 4 is the FX's
 * selector), 19..21 master EQ bands 0xFF8017CC. A lock is 1..255 over the value's current range (0 = not locked); master FX knobs therefore use the range
 * of whatever master FX is on (its range table for words 0..3, 0..32767 for a plugin's page-2 words 5..7).
 * Locking (mixer mode, KeyHandler thread): hold M1 (scene A) or M2 (scene B) and turn knobs as usual; on release every
 * value that moved is locked into that scene and the mixer goes back to what it was at the press.
 * Morph (the popup, Shift + M1 on the tape screen; blue = the fader): a value locked in both scenes goes A -> B, locked
 * in one between its value at the popup's opening and the lock; unlocked values are left alone. The fader writes the
 * live words, as turning the knobs would, so the mix stays where it is left (and is saved as the mixer saves).
 * Stored per scene as 44 hex digits (older 38-digit entries: no EQ locks) in op1rsettings ("scn00" .. "scn15"); "scnab" = A | B << 4, "scnf" the fader. */
#include "../op1_synth.h"
#include "scenes.h"

uint8_t scn[SCN_N][SCN_V];
uint8_t scn_a = 0, scn_b = 1, scn_open, scn_held = 0xFF;   /* held: 0 / 1 = M1 / M2 down in mixer mode, 0xFF none */
int16_t scn_f;                                          /* fader 0..1000 */
static int32_t base[SCN_V];
static uint8_t dirty_scene[SCN_N], dirty_sel;

static int norm(int32_t v, int32_t mn, int32_t mx)
{
    if (mx <= mn) return 1;
    int32_t u = 1 + (int32_t)(((int64_t)(v - mn) * 254 + (mx - mn) / 2) / (mx - mn));
    return u < 1 ? 1 : u > 255 ? 255 : u;
}
static int32_t denorm(int u, int32_t mn, int32_t mx) { return mn + (int32_t)((int64_t)(u - 1) * (mx - mn) / 254); }

/* ---- locking (KeyHandler thread): while M1 / M2 is held the knobs edit the scene's values, the sound stays ---- */
void scn_hold(int which, int pressed)
{
    if (pressed) { scn_held = (uint8_t)(which & 1); return; }
    if (scn_held == (which & 1)) scn_held = 0xFF;
}
static int32_t eacc[4];
int scn_edit(int i, int knob, int delta)                  /* value i, from encoder `knob`: 8 steps of 1..255 a detent */
{
    int32_t mn, mx;
    if (scn_held > 1 || i < 0 || i >= SCN_V || !scn_range(i, &mn, &mx)) return 0;
    int32_t *a = &eacc[knob & 3];
    if ((*a > 0 && delta < 0) || (*a < 0 && delta > 0)) *a = 0;
    *a += delta;
    int st = *a / 128; if (!st) return 1;
    *a -= st * 128;
    const int s = scn_held ? scn_b : scn_a;
    int u = scn[s][i] ? scn[s][i] : norm(scn_read(i), mn, mx);
    u += st; scn[s][i] = (uint8_t)(u < 1 ? 1 : u > 255 ? 255 : u);
    dirty_scene[s] = 1;
    return 1;
}
int scn_norm_live(int i)                                  /* the live value as 1..255 (0: no range) */
{
    int32_t mn, mx;
    return scn_range(i, &mn, &mx) ? norm(scn_read(i), mn, mx) : 0;
}

/* ---- morph ---- */
void scn_apply(void)
{
    int32_t mn, mx;
    for (int i = 0; i < SCN_V; i++) {
        const int a = scn[scn_a][i], b = scn[scn_b][i];
        if ((!a && !b) || !scn_range(i, &mn, &mx)) continue;
        const int32_t va = a ? denorm(a, mn, mx) : base[i], vb = b ? denorm(b, mn, mx) : base[i];
        int32_t v = va + (int32_t)((int64_t)(vb - va) * scn_f / 1000);
        scn_write(i, v < mn ? mn : v > mx ? mx : v);
    }
    scn_wrote();
}
static uint8_t base_ok;                                   /* base[] holds the values the fader starts from */
void scn_popup(int open)
{
    scn_open = (uint8_t)(open != 0);
    if (scn_open) for (int i = 0; i < SCN_V; i++) base[i] = scn_read(i);   /* nothing changes until the fader moves */
    base_ok = scn_open;
}
void scn_cc(int v)                                        /* without the popup: the base is taken at the first CC */
{
    if (!base_ok) { for (int i = 0; i < SCN_V; i++) base[i] = scn_read(i); base_ok = 1; }
    scn_f = (int16_t)((v & 127) * 1000 / 127);
    dirty_sel = 1;
    scn_apply();
}
static uint8_t clip[SCN_V], clip_ok;
void scn_clip(int s, int op)
{
    s &= 15;
    if (op == 1) { if (!clip_ok) return; for (int i = 0; i < SCN_V; i++) scn[s][i] = clip[i]; }
    else {
        for (int i = 0; i < SCN_V; i++) clip[i] = scn[s][i];
        clip_ok = 1;
        if (op == 2) for (int i = 0; i < SCN_V; i++) scn[s][i] = 0;
    }
    if (op) dirty_scene[s] = 1;
}
static int32_t facc;
void scn_fader(int delta, int fine)                       /* blue: 2 % a step (50 over the range), Shift: 0.5 % */
{
    facc += delta;
    int st = facc / 512; if (!st) return;
    facc -= st * 512;
    int f = scn_f + st * (fine ? 5 : 20);
    scn_f = (int16_t)(f < 0 ? 0 : f > 1000 ? 1000 : f);
    dirty_sel = 1;
    scn_apply();
}
static int32_t sacc[2];
void scn_pick(int which, int delta)                       /* green / white: scene A / B 1..16 */
{
    int32_t *a = &sacc[which & 1];
    if ((*a > 0 && delta < 0) || (*a < 0 && delta > 0)) *a = 0;
    *a += delta;
    int st = *a / 1024; if (!st) return;
    *a -= st * 1024;
    uint8_t *s = which ? &scn_b : &scn_a;
    int v = *s + st; *s = (uint8_t)(v < 0 ? 0 : v > SCN_N - 1 ? SCN_N - 1 : v);
    dirty_sel = 1;
    scn_apply();
}
void scn_clear(int which)                                 /* Shift + green / white press: the scene's locks */
{
    const int s = which ? scn_b : scn_a;
    for (int i = 0; i < SCN_V; i++) scn[s][i] = 0;
    dirty_scene[s] = 1;
}
int scn_locks(int s) { int n = 0; for (int i = 0; i < SCN_V; i++) n += scn[s & 15][i] != 0; return n; }

/* ---- storage (KeyHandler / main loop) ---- */
#include "op1r_settings.h"
static const char HEX[] = "0123456789abcdef";
static const char *const KEYS[SCN_N] = { "scn00", "scn01", "scn02", "scn03", "scn04", "scn05", "scn06", "scn07",
                                         "scn08", "scn09", "scn10", "scn11", "scn12", "scn13", "scn14", "scn15" };
static int hexv(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; }
void scn_load(void)
{
    char t[2 * SCN_V + 2];
    for (int s = 0; s < SCN_N; s++) {
        int n = op1r_setting_get_str(KEYS[s], t, sizeof t);
        for (int i = 0; i < SCN_V; i++) {
            int h = n >= 2 * i + 2 ? hexv(t[2 * i]) : -1, l = n >= 2 * i + 2 ? hexv(t[2 * i + 1]) : -1;
            scn[s][i] = (uint8_t)(h >= 0 && l >= 0 ? h << 4 | l : 0);
        }
    }
    int ab = op1r_setting_get("scnab", 1 << 4);
    scn_a = (uint8_t)(ab & 15); scn_b = (uint8_t)(ab >> 4 & 15);
    int f = op1r_setting_get("scnf", 0); scn_f = (int16_t)(f < 0 ? 0 : f > 1000 ? 1000 : f);
}
void scn_flush(void)
{
    char t[2 * SCN_V + 1];
    for (int s = 0; s < SCN_N; s++) if (dirty_scene[s]) {
        dirty_scene[s] = 0;
        for (int i = 0; i < SCN_V; i++) { t[2 * i] = HEX[scn[s][i] >> 4]; t[2 * i + 1] = HEX[scn[s][i] & 15]; }
        t[2 * SCN_V] = 0;
        op1r_setting_put_str(KEYS[s], t);
    }
    if (dirty_sel) { dirty_sel = 0; op1r_setting_put("scnab", scn_a | scn_b << 4); op1r_setting_put("scnf", scn_f); }
}

/* ---- the values on the OP-1 ---- */
#ifndef OP1_HOST
extern uint8_t fr_send[4], fr_src;
extern void fr_save_sends(void);
extern int mx_fx_plugin(int n);
#define MIX_RANGE(i)  ((const volatile int16_t *)0xFF8018CC + (i) * 3)   /* vol 0..3, pan 4..7: {min, max, step} */
#define VOL(t)        ((volatile int16_t *)0xFF801928 + (t))
#define PAN(t)        ((volatile int16_t *)0xFF801930 + (t))
#define MFX           ((volatile int16_t *)0xFF8016C4)
#define EQ(k)         ((volatile int16_t *)0xFF8017CC + (k))    /* master EQ bands, range MIX_RANGE(8 + k) (0xFF8018FC) */
#define MFX_ON        (*(volatile uint8_t *)0x01AAAC40)
#define MFX_TYPE      (*(volatile int *)0xFF801090)
static const uint8_t fxw[7] = { 0, 1, 2, 3, 5, 6, 7 };
int scn_range(int i, int32_t *mn, int32_t *mx)
{
    if (i < 8) { const volatile int16_t *r = MIX_RANGE(i); *mn = r[0]; *mx = r[1]; return r[1] > r[0]; }
    if (i < 12) { *mn = 0; *mx = 100; return 1; }
    if (i >= 19) { const volatile int16_t *r = MIX_RANGE(i - 11); *mn = r[0]; *mx = r[1]; return r[1] > r[0]; }
    if (!MFX_ON) return 0;
    const int k = i - 12;
    if (k >= 4) { *mn = 0; *mx = 32767; return mx_fx_plugin(MFX[4] - OP1_ENGINE_MAGIC) != 0; }   /* page 2: plugin FX */
    const int typ = MFX_TYPE;
    if (typ < 0 || typ > 15) return 0;
    const int16_t *r = (const int16_t *)(0x01DE5C50 + typ * 0x30 + k * 6);
    *mn = r[0]; *mx = r[1]; return r[1] > r[0];
}
int32_t scn_read(int i)
{
    if (i < 4) return *VOL(i);
    if (i < 8) return *PAN(i - 4);
    if (i < 12) return fr_send[i - 8];
    if (i >= 19) return *EQ(i - 19);
    return MFX[fxw[i - 12]];
}
void scn_write(int i, int32_t v)
{
    if (i < 4) *VOL(i) = (int16_t)v;
    else if (i < 8) *PAN(i - 4) = (int16_t)v;
    else if (i < 12) fr_send[i - 8] = (uint8_t)v;
    else if (i >= 19) *EQ(i - 19) = (int16_t)v;
    else MFX[fxw[i - 12]] = (int16_t)v;
}
void scn_wrote(void)
{
    ((void (*)(void *))0x0193EF3C)((void *)0x01AAD610);    /* the master controller saves volumes, pans, master FX */
    fr_save_sends();
}
#endif

/* ---- the popup (firmware: an overlay over the tape screen; drawn on the GUI thread) and the keys ---- */
#ifndef OP1_HOST
#include "stxt.h"
#define CUR_MODE_ID (*(volatile int *)0xFF907D58)
#define SHIFT_HELD  (*(volatile uint8_t *)0x01DD7F78)
static const uint8_t c_blue[4] = { 0x4D, 0x9E, 0xFF, 255 }, c_green[4] = { 0x00, 0xED, 0x95, 255 }, c_white[4] = { 255, 255, 255, 255 },
                     c_grey[4] = { 0x6F, 0x71, 0x73, 255 }, c_dim[4] = { 0x40, 0x42, 0x44, 255 }, c_frame[4] = { 0xB0, 0xB0, 0xBC, 255 },
                     c_lilac[4] = { 0xAE, 0xB1, 0xDC, 255 };
static void ln(void *r, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t w, const uint8_t *c)
{
    op1_pt a = { x0, y0 }, b = { x1, y1 };
    op1_raster_line(r, &a, &b, w, c);
}
#define Q(v) OP1_Q10(v)
enum { X0 = 8, X1 = 312, FX0 = 70, FX1 = 250, FY = 20, GY0 = 38, GY1 = 108 };   /* the whole screen, no frame */
static char num2[2][3];
volatile uint32_t scn_cyc[4];                              /* measure: fill, text, fader + bars, total (cycles) */
static inline uint32_t cyc(void) { uint32_t c; __asm__ volatile ("%0 = CYCLES;" : "=d"(c)); return c; }
static int msg_draw(void *r);
static int scn_draw(void *r)
{
    const uint32_t c0 = cyc();
    if (scn_open && CUR_MODE_ID != 2) scn_popup(0);                              /* left the tape: closed */
    if (!scn_open) { extern volatile uint8_t ov_cover; ov_cover = 0; return 0; }
    /* no fill: the tape page is not drawn under it (ov_cover), the raster starts black each frame */
    const uint32_t c1 = cyc();
    num2[0][0] = (char)('0' + (scn_a + 1) / 10); num2[0][1] = (char)('0' + (scn_a + 1) % 10);
    num2[1][0] = (char)('0' + (scn_b + 1) / 10); num2[1][1] = (char)('0' + (scn_b + 1) % 10);
    st_text(r, ST_SCENES + 2, Q(X0 + 14), FY - 8, c_green, num2[0]);
    st_text(r, ST_SCENES + 3, Q(X1 - 36), FY - 8, c_white, num2[1]);
    const uint32_t c2 = cyc();
    ln(r, Q(FX0), Q(FY), Q(FX1), Q(FY), Q(1.5), c_grey);                                     /* the fader */
    for (int k = 0; k <= 8; k++) ln(r, Q(FX0) + Q(FX1 - FX0) * k / 8, Q(FY - 2), Q(FX0) + Q(FX1 - FX0) * k / 8, Q(FY + 2), Q(1), c_dim);
    const int32_t x = Q(FX0) + (int32_t)((int64_t)Q(FX1 - FX0) * scn_f / 1000);
    if (x > Q(FX0)) ln(r, Q(FX0), Q(FY), x, Q(FY), Q(3), c_blue);
    ln(r, x, Q(FY - 8), x, Q(FY + 8), Q(3), c_blue);
    int32_t gx = Q(X0 + 14), mn, mx;                                                          /* what moves */
    static const uint8_t grp[5][2] = { { 0, 4 }, { 4, 4 }, { 8, 4 }, { 19, 3 }, { 12, 7 } };
    static const char *const gname[5] = { "vol", "pan", "send", "eq", "fx" };
    static const uint8_t slot[5] = { 5, 6, 7, 0, 8 };
    static const uint8_t glen[5] = { 3, 3, 4, 2, 2 };
    for (int g = 0; g < 5; g++) {
        if (g == 2 && fr_src != 2) continue;                                      /* aux off: no sends */
        st_text(r, ST_SCENES + slot[g], gx, GY1 + 10, c_grey, gname[g]);
        for (int j = 0; j < grp[g][1]; j++) {
            const int i = grp[g][0] + j, a = scn[scn_a][i], b = scn[scn_b][i];
            const int32_t xx = gx + Q(3 + 8 * j);
            ln(r, xx, Q(GY0), xx, Q(GY1), Q(1), c_dim);
            if ((!a && !b) || !scn_range(i, &mn, &mx)) continue;
            int32_t lv = scn_read(i); lv = lv < mn ? mn : lv > mx ? mx : lv;
            const int32_t cur = Q(GY1) - (int32_t)((int64_t)Q(GY1 - GY0) * (lv - mn) / (mx - mn));
            const int32_t ya = a ? Q(GY1) - Q(GY1 - GY0) * (a - 1) / 254 : cur, yb = b ? Q(GY1) - Q(GY1 - GY0) * (b - 1) / 254 : cur;
            if (ya != yb) ln(r, xx, ya, xx, yb, Q(2.5), c_grey);                   /* the range the fader covers */
            if (a) ln(r, xx - Q(3.5), ya, xx + Q(3.5), ya, Q(1.5), c_green);       /* scene A's value */
            if (b) ln(r, xx - Q(3.5), yb, xx + Q(3.5), yb, Q(1.5), c_white);       /* scene B's value */
            ln(r, xx - Q(2), cur, xx + Q(2), cur, Q(2.5), c_blue);                /* now */
        }
        const int bw = 3 + 8 * grp[g][1], tw = 12 * glen[g];   /* label ~12 px a letter */
        gx += Q((bw > tw ? bw : tw) + 16);
    }
    const uint32_t c3 = cyc();
    msg_draw(r);
    scn_cyc[0] = c1 - c0; scn_cyc[1] = c2 - c1; scn_cyc[2] = c3 - c2; scn_cyc[3] = c3 - c0;
    return 1;
}
/* while M1 / M2 is held in the mixer the pages show the held scene's values (display only: the audio and the controllers
 * read the live words): MixerScreen::draw's volume / pan read (mx_read_hook), the FX screens' read_fx_param (dispatcher.c,
 * GUI thread only), plugin FX screens through op1_page1_live / op1_page2_live (quadlfo.c), the aux send knobs (mixaux.c) */
#define MIXER_SCREEN 0x1F
#define FX_SCREEN    0x0A
#define EQ_SCREEN    0x20                                  /* mixer T2 */
#define CUR_SCREEN   (*(volatile int *)0x018B65C8)
extern uint8_t mx_pan[4];
extern volatile uint8_t op1_fx_page[3][4];
static int hold_page(void) { return CUR_SCREEN == MIXER_SCREEN ? 0 : CUR_SCREEN == FX_SCREEN || CUR_SCREEN == 0x0B ? 1 : CUR_SCREEN == EQ_SCREEN ? 2 : -1; }   /* 0 mixer T1,
                                                                 * 1 the master FX (mixer T3, mode 3: stock FX screen 0x0A, plugin FX screens 0x0B) */
static int fx_index(int k) { return op1_fx_page[2][k] && k < 3 ? 16 + k : 12 + k; }
int scn_show(int i, int32_t *v)                           /* 1: value i is locked in the held scene: *v its value */
{
    int32_t mn, mx;
    if (scn_held > 1 || CUR_MODE_ID != 3 || i < 0 || i >= SCN_V) return 0;
    const int u = scn[scn_held ? scn_b : scn_a][i];
    if (!u || !scn_range(i, &mn, &mx)) return 0;
    *v = denorm(u, mn, mx);
    return 1;
}
int scn_show_norm(int i, uint32_t *fbits)                 /* the same as an IEEE float 0..1 (read_fx_param's scale) */
{
    if (scn_held > 1 || CUR_MODE_ID != 3 || i < 0 || i >= SCN_V) return 0;
    const int u = scn[scn_held ? scn_b : scn_a][i];
    if (!u) return 0;
    uint32_t n = (uint32_t)(u - 1), d = 254;
    if (!n) { *fbits = 0; return 1; }
    int e = 0;
    while (n < d) { n <<= 1; e++; }                       /* n / d in [1, 2) */
    *fbits = (uint32_t)(127 - e) << 23 | (uint32_t)(((uint64_t)(n - d) << 23) / d);
    return 1;
}
/* plugin FX screens read the master FX words themselves: while one draws (dispatcher.c fx_scr_update) the words hold
 * the held scene's locked values and the master FX audio renders from a copy taken just before (scn_mfx_audio) */
int16_t scn_mfx_shadow[8];
volatile uint8_t scn_mfx_swap;
static int16_t mfx_keep[8];
int scn_mfx_swap_begin(void)
{
    int32_t v; int any = 0;
    static const uint8_t w[7] = { 0, 1, 2, 3, 5, 6, 7 };
    if (scn_held > 1 || CUR_MODE_ID != 3) return 0;
    for (int j = 0; j < 7; j++) if (scn_show(12 + j, &v)) any = 1;
    if (!any) return 0;
    for (int i = 0; i < 8; i++) scn_mfx_shadow[i] = mfx_keep[i] = MFX[i];
    __asm__ volatile ("" ::: "memory");
    scn_mfx_swap = 1;                                     /* audio: the shadow from here */
    __asm__ volatile ("" ::: "memory");
    for (int j = 0; j < 7; j++) if (scn_show(12 + j, &v)) MFX[w[j]] = (int16_t)v;
    return 1;
}
void scn_mfx_swap_end(void)
{
    for (int i = 0; i < 8; i++) MFX[i] = mfx_keep[i];
    __asm__ volatile ("" ::: "memory");
    scn_mfx_swap = 0;
}
const int16_t *scn_mfx_audio(const int16_t *params) { return scn_mfx_swap && params == (const int16_t *)MFX ? scn_mfx_shadow : params; }

/* tape: holding M1 / M2 jumps to that scene (its locked values), the release goes back */
static int32_t jump_keep[SCN_V]; static uint32_t jump_mask; static uint8_t jump_on = 0xFF;
static void jump(int which, int on)
{
    int32_t mn, mx;
    if (on) {
        const int s = which ? scn_b : scn_a; jump_mask = 0;
        for (int i = 0; i < SCN_V; i++) if (scn[s][i] && scn_range(i, &mn, &mx)) {
            jump_keep[i] = scn_read(i); jump_mask |= 1u << i; scn_write(i, denorm(scn[s][i], mn, mx));
        }
        jump_on = (uint8_t)which;
    } else if (jump_on == which) {
        for (int i = 0; i < SCN_V; i++) if (jump_mask >> i & 1) scn_write(i, jump_keep[i]);
        jump_mask = 0; jump_on = 0xFF;
    }
    scn_wrote();
}

void *mx_read_hook(void)                                  /* CALL @0x019E5C0E in MixerScreen::draw: ReadInterface 0x01A29AD8 */
{
    void *r = ((void *(*)(void))0x01A29AD8)();             /* {?, float *begin, float *end}: volume 1..4, pan 1..4 */
    int32_t v;
    if (scn_held <= 1) {
        uint32_t *f = *(uint32_t **)((uint8_t *)r + 4);
        for (int i = 0; i < 8; i++) if (scn_show(i, &v)) f[i] = ((uint32_t (*)(int))0x01AA7050)(v);   /* int -> float */
    }
    return r;
}
void *eq_read_hook(void)                                  /* CALL @0x0198A0F2 in the EQ screen's draw: ReadInterface 0x01A29C80 */
{
    void *r = ((void *(*)(void))0x01A29C80)();             /* {?, float *begin, float *end}: the 3 bands as raw ints */
    int32_t v;
    if (scn_held <= 1) {
        uint32_t *f = *(uint32_t **)((uint8_t *)r + 4), *e = *(uint32_t **)((uint8_t *)r + 8);
        for (int k = 0; k < 3; k++) if (f + k < e && scn_show(19 + k, &v)) f[k] = ((uint32_t (*)(int))0x01AA7050)(v);
    }
    return r;
}
void scn_fx_vec(void *vec)                                /* read_fx_param's vector of the master FX (8 floats, word k at k) */
{
    if (scn_held > 1) return;
    uint32_t *f = *(uint32_t **)((uint8_t *)vec + 4), *e = *(uint32_t **)((uint8_t *)vec + 8);
    static const uint8_t w[7] = { 0, 1, 2, 3, 5, 6, 7 };
    for (int j = 0; j < 7; j++) { uint32_t b; if (f + w[j] < e && scn_show_norm(12 + j, &b)) f[w[j]] = b; }
}

/* copy / paste / cut note: a box in the middle for 0.5 s (inside the popup when it is open, else its own overlay) */
static const char *volatile msg; static uint32_t msg_t;
static int msg_draw(void *r)
{
    if (!msg || cyc() - msg_t > 200000000u) { msg = 0; return 0; }   /* 0.5 s at 400 MHz */
    static uint32_t o[OP1_TEXT_SIZE / 4]; static const char *shown;
    static const int32_t id9[9] = { 1024, 0, 0, 0, 1024, 0, 0, 0, 1024 };
    ln(r, Q(96), Q(76), Q(224), Q(76), Q(32), (const uint8_t[4]){ 0, 0, 0, 255 });   /* fill */
    ln(r, Q(96), Q(60), Q(224), Q(60), Q(1), c_frame); ln(r, Q(96), Q(92), Q(224), Q(92), Q(1), c_frame);
    ln(r, Q(96), Q(60), Q(96), Q(92), Q(1), c_frame); ln(r, Q(224), Q(60), Q(224), Q(92), Q(1), c_frame);
    if (!shown) { op1_text_ctor(o, Q(160), 70, 12, c_white); *(int32_t *)((uint8_t *)o + 0x60) = 1; }   /* centred */
    if (shown != msg) { op1_text_set(o, msg); shown = msg; }
    op1_text_draw(o, r, id9);
    return 1;
}
static const op1_tool_t msg_tool = { 0, 0, msg_draw };
static const op1_tool_t scn_tool = { 0, 0, scn_draw };
static void say(const char *m)
{
    msg = m; msg_t = cyc();
    if (!scn_open) op1_overlay(&msg_tool);
}

/* key_event_hook (dispatcher.c), KeyHandler thread: 1 = swallowed (its release too) */
static uint8_t swallow[0x40];
int scn_key(int code, int pressed)
{
    if (code < 0 || code >= 0x40) return 0;
    if ((code == 0x13 || code == 0x14) && (CUR_MODE_ID == 3 || scn_held == code - 0x13)) {   /* mixer: hold M1 / M2 +
                                                                 * turn = lock (its release ends it, wherever it happens) */
        scn_hold(code - 0x13, pressed);
        return 1;
    }
    if (!pressed && swallow[code]) { swallow[code] = 0; return 1; }
    if (code >= 0x0A && code <= 0x0C && pressed) {                            /* M1 / M2 held + lift / drop / scissors */
        const int h = scn_held <= 1 ? scn_held : jump_on <= 1 ? jump_on : -1;
        if (h >= 0) {
            static const char *const txt[3] = { "scene copied", "scene pasted", "scene cut" };
            scn_clip(h ? scn_b : scn_a, code - 0x0A);
            say(txt[code - 0x0A]);
            swallow[code] = 1; return 1;
        }
    }
    if (scn_open && ((code >= 0x0A && code <= 0x0C) || code == 0x2D)) {        /* popup: plain lift / drop / scissors, S6 do nothing */
        if (pressed) swallow[code] = 1;
        return 1;
    }
    if ((code == 0x13 || code == 0x14) && (jump_on == code - 0x13 || (CUR_MODE_ID == 2 && !SHIFT_HELD && pressed))) {
        jump(code - 0x13, pressed);                                           /* tape: hold M1 / M2 = that scene */
        return 1;
    }
    if (CUR_MODE_ID == 2 && code == 0x13 && pressed && SHIFT_HELD) {          /* tape: Shift + M1 = the popup */
        scn_popup(!scn_open);
        { extern volatile uint8_t ov_cover; ov_cover = scn_open; }
        if (scn_open) op1_overlay(&scn_tool);
        swallow[code] = 1; return 1;
    }
    if (scn_open && pressed && code >= 0x02 && code <= 0x05) {                /* SYNTH / DRUM / TAPE / MIXER: closed, the key acts */
        scn_popup(0);
        { extern volatile uint8_t ov_cover; ov_cover = 0; }
        return 0;
    }
    if (scn_open && code >= 0x3B && code <= 0x3E) {                           /* encoder presses */
        if (pressed && SHIFT_HELD && (code == 0x3C || code == 0x3D)) scn_clear(code - 0x3C);   /* Shift + green / white */
        if (pressed) swallow[code] = 1;
        return 1;
    }
    return 0;
}
int scn_knob(int knob, int delta)                                            /* knob_event_hook: 1 = consumed */
{
    if (scn_held <= 1 && CUR_MODE_ID == 3 && knob >= 0 && knob < 4) {          /* M1 / M2 held: edit the scene */
        const int pg = hold_page();
        if (pg == 0) scn_edit(!SHIFT_HELD ? knob : fr_src == 2 && !mx_pan[knob] ? 8 + knob : 4 + knob, knob, delta);
        else if (pg == 1) scn_edit(fx_index(knob), knob, delta);
        else if (pg == 2 && knob < 3) scn_edit(19 + knob, knob, delta);
        return 1;
    }
    if (!scn_open || CUR_MODE_ID != 2) return 0;
    if (knob == 0) scn_fader(delta, SHIFT_HELD);
    else if (knob == 1 || knob == 2) scn_pick(knob - 1, delta);
    return 1;
}
/* before the tape screens' own keys (STEFAN / ELSE-MARIE take lift / drop / scissors): M1 / M2, and the scene keys
 * first while the popup is open or M1 / M2 is held */
int scn_key_early(int code, int pressed)
{
    if (code == 0x13 || code == 0x14) return scn_key(code, pressed);         /* M1 / M2 (ELSE-MARIE's screen took them) */
    if (!((code >= 0x0A && code <= 0x0C) || code == 0x2D)) return 0;
    if (!(scn_open || scn_held <= 1 || jump_on <= 1 || (!pressed && swallow[code]))) return 0;
    return scn_key(code, pressed);
}
#endif
