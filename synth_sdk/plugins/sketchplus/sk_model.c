/* SKETCH+ model (sk_model.h). Copyright (C) 2026 the Sketch+ authors. GPL-3.0-or-later with the OP-1 firmware
 * permission (see LICENSE and NOTICE). */
#include "sk_model.h"

const char *const sk_speed_name[SK_SPEEDS] = { "/4", "/2", "X1", "X2", "X4", "X8", "X16" };
const char *const sk_div_name[SK_DIVS] = { "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32" };
const char *const sk_scale_name[SK_SCALES] = { "CHROM", "MAJOR", "MINOR", "DORIAN", "MIXO", "HARM", "PENT+", "PENT-",
                                               "BLUES", "WHOLE", "INT" };
const char *const sk_dir_name[SK_DIRS] = { "FWD", "BWD", "PING" };
const char *const sk_edge_name[SK_EDGES] = { "BOING", "STOP", "ROLL" };
const char *const sk_note_name[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
static const uint8_t speed_16th[SK_SPEEDS] = { 4, 8, 16, 32, 64, 128, 0 };   /* loop = bars x bar x 16 / this; 0: 256 */
static const uint8_t div_per_bar[SK_DIVS] = { 4, 8, 12, 16, 24, 32 };
static const uint8_t bars_n[SK_BARS] = { 1, 2, 4 };
/* x / c for a constant c, truncated as C's x / c. GCC calls libgcc for a signed division even by a constant (a 32-step
 * loop, about 190 cycles on the Blackfin); an unsigned one by a constant is a multiply. So the magnitude goes unsigned
 * (hidden from GCC, which would turn it back into x / c) and the sign comes back */
static inline __attribute__((always_inline)) int divc(int x, unsigned c)
{
    unsigned a = x < 0 ? 0u - (unsigned)x : (unsigned)x;
#ifdef __bfin__
    __asm__ ("" : "+d"(a));
#endif
    const int q = (int)(a / c);
    return x < 0 ? -q : q;
}
static const uint16_t scale_mask[SK_SCALES] = {   /* bit n: n semitones above the root (INT: when nothing to follow) */
    0x0FFF, 0x0AB5, 0x05AD, 0x06AD, 0x06B5, 0x09AD, 0x0295, 0x04A9, 0x04E9, 0x0555, 0x0FFF };
/* INT (0.34): the OP-1's key, one aligned word (written by the player, read anywhere): bit 16 valid, 15..4 mask, 3..0 root */
static volatile uint32_t harmony;
void sk_set_harmony(int valid, int root, int mask)
{
    mask &= 0xFFF;
    const int r = root - 12 * divc(root, 12);                   /* root % 12 (every tick: no libgcc) */
    harmony = valid && mask ? 0x10000u | (uint32_t)mask << 4 | ((uint32_t)(r + 12) % 12u) : 0;
}
int sk_follows(const sk_draw *d) { return d->scale == SK_SCALE_INT && (harmony & 0x10000u); }
static uint16_t mask_of(const sk_draw *d)
{
    const uint32_t h = harmony;
    if (d->scale == SK_SCALE_INT && (h & 0x10000u)) return (uint16_t)(h >> 4 & 0xFFF);
    return scale_mask[d->scale % SK_SCALES];
}
static int root_of(const sk_draw *d)                 /* semitones from C, with its octave */
{
    const uint32_t h = harmony;
    return d->scale == SK_SCALE_INT && (h & 0x10000u) ? (int)(h & 15) : d->root;
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static int absi(int v) { return v < 0 ? -v : v; }
static int sgn(int v) { return (v > 0) - (v < 0); }
static void zero(void *p, unsigned n) { volatile uint8_t *b = p; while (n--) *b++ = 0; }   /* no memset in firmware */
static int wrap(int x) { return ((x % SK_COLS) + SK_COLS) % SK_COLS; }
static int rdiv(int num, int den) { if (den < 0) { num = -num; den = -den; } return num >= 0 ? (num + den / 2) / den : -((-num + den / 2) / den); }

/* the QUANTIZE page as new: 1/16, 1 bar, major, 3 octaves, root C, TIME / PITCH 0 %, no offset */
void sk_quant_defaults(sk_draw *d)
{
    d->div = 3; d->bars = 0; d->scale = 1; d->oct = 3; d->root = 0; d->amt_t = 0; d->amt_p = 0; d->off = 0;
}
void sk_init(sk_state *s)
{
    zero(s, sizeof *s);
    s->d.speed = 2; s->d.cx = 0; s->d.cy = SK_YMAX / 2; s->d.slick = SK_SLICK_DEFAULT; s->d.edge = SK_EDGE_STOP;
    sk_quant_defaults(&s->d);
    for (int i = 0; i < SK_VOICES; i++) { s->v[i].trk = -1; s->v[i].id = -1; s->v[i].note = -1; }
    sk_build(s); sk_swap(s);
}
void sk_clear(sk_state *s) { s->d.npt = 0; s->pen = 0; s->changed = 1; }
/* the drawing a new install opens on (0.27, Tim): SKETCH+ with a pencil for the !, drawn by hand on the OP-1 and
 * traced from his photo of it onto the knobs' grid (2 columns by 4 heights a detent), so it keeps its wobbles. Two
 * bytes a point: the column / 2, with bit 7 set where a line starts, then the height. The cursor rests on the !'s dot. */
static const uint8_t default_pts[] = {
    133,64, 15,64, 15,124, 5,124, 5,188, 6,188, 6,192, 15,192, 149,192, 21,124,
    22,124, 22,116, 21,116, 21,64, 150,124, 22,128, 23,128, 23,132, 24,132, 24,140,
    25,140, 25,136, 24,136, 150,116, 23,116, 23,112, 24,112, 24,104, 25,104, 25,96,
    26,96, 26,88, 27,88, 27,84, 28,84, 28,80, 29,80, 29,76, 30,76, 30,72,
    31,72, 31,68, 32,68, 32,64, 153,140, 25,144, 26,144, 26,148, 27,148, 27,152,
    29,152, 29,160, 31,160, 31,164, 32,164, 32,168, 33,168, 33,172, 166,124, 38,64,
    47,64, 174,124, 38,124, 38,188, 39,188, 39,192, 47,192, 182,192, 68,192, 190,192,
    62,68, 202,140, 73,140, 73,128, 74,128, 74,88, 75,88, 75,80, 76,80, 76,76,
    78,76, 78,72, 79,72, 79,68, 80,68, 80,64, 82,64, 82,72, 83,72, 83,76,
    84,76, 84,80, 85,80, 85,84, 203,144, 74,144, 74,140, 75,140, 75,168, 76,168,
    76,180, 79,180, 79,176, 80,176, 80,172, 82,172, 82,168, 83,168, 83,160, 84,160,
    84,152, 85,152, 85,148, 86,148, 86,144, 204,176, 77,176, 77,180, 221,204, 93,56,
    221,128, 101,128, 101,56, 229,200, 101,128, 234,124, 114,124, 239,152, 111,100, 245,52,
    117,48, 247,120, 119,100, 247,116, 120,116, 248,148, 120,124, 119,124, 119,120, 120,120,
    248,144, 121,144, 121,148, 120,148, 120,160, 123,160, 248,140, 121,140, 249,184, 124,184,
    124,168, 122,168, 122,148, 121,148, 249,180, 122,180, 122,176, 121,176, 121,172, 122,172,
    122,168, 250,180, 122,204, 123,204, 250,164, 123,164, 123,168, 251,184, 123,188, 124,188,
    124,184, 252,188, 124,196, 125,196, 125,200,
};
/* a drawing's bytes -> points from pt[n] on, where they show on screen at the offset now; whole lines only, while
 * they fit. Returns the new point count */
static int put_lines(sk_draw *d, const uint8_t *b, unsigned len, int n)
{
    unsigned i = 0;
    while (i + 1 < len) {
        unsigned j = i + 2;
        while (j + 1 < len && !(b[j] & 0x80)) j += 2;     /* the line: bytes i .. j-1 */
        if (n + (int)(j - i) / 2 > SK_MAX_PTS) break;
        for (; i < j; i += 2, n++) {
            d->pt[n].x = (int16_t)((b[i] & 0x7F) * 2 - d->off);
            d->pt[n].y = b[i + 1];
            d->pt[n].first = (uint8_t)(b[i] >> 7);
        }
    }
    return n;
}
void sk_default(sk_state *s)
{
    sk_draw *d = &s->d;
    d->off = 0; d->npt = (uint16_t)put_lines(d, default_pts, sizeof default_pts, 0);
    d->cx = 234; d->cy = 52; s->pen = 0;
}
/* the top-right corner's drawing (0.28, Tim): a riff hidden among decorations, traced from his photo of it on the
 * OP-1. Its 12 horizontal lines are the notes, F# F# D B, B, E, E, E G# G# A B, an eighth apart over the 256 columns,
 * each as long as he drew it and at a height that plays its note unquantized (36 semitones over the heights, key 1 =
 * F: F# 13 = 88, D 9 = 60, B 6 = 40, E 11 = 72, G# 15 = 100, A 16 = 108, B 18 = 120). The vertical lines take no time,
 * so they never sound; the = sign's lower bar is a row of short verticals, one a column, so it looks like a line but
 * stays quiet. Four bytes a line, each a straight stroke: column, height, column, height. */
static const uint8_t riff_segs[] = {
    0, 88, 6, 88,       18, 88, 28, 88,     22, 112, 22, 40,     32, 60, 40, 60,                 /* -  +  -  */
    48, 40, 60, 40,     54, 176, 54, 120,   64, 132, 64, 40,                                     /* _ | |    */
    80, 40, 94, 40,     92, 136, 92, 84,                                                         /* _ |      */
    112, 72, 120, 72,   114, 60, 114, 12,                                                        /* - |      */
    148, 140, 148, 72,  144, 72, 154, 72,   144, 72, 144, 12,    154, 72, 154, 12,               /* the stem and its legs */
    176, 72, 184, 72,                                                                            /* =: the E on top */
    177, 57, 177, 62,   178, 57, 178, 62,   179, 57, 179, 62,    180, 57, 180, 62,   181, 57, 181, 62,
    182, 57, 182, 62,   183, 57, 183, 62,   184, 57, 184, 62,    185, 57, 185, 62,               /* and the quiet bar */
    192, 100, 196, 100, 206, 100, 216, 100, 206, 100, 206, 28,   216, 100, 216, 12,              /* -  n     */
    226, 216, 226, 196, 226, 184, 226, 132, 224, 108, 228, 108,                                  /* i  -     */
    240, 120, 248, 120, 244, 160, 244, 84,                                                       /* +        */
};
/* the bottom-left corner's drawing (0.28, Tim): the guy, lying back on one elbow, a box for a head with a smile, two
 * sparkles, a knee up. From his freehand drawing, its strokes' centre lines walked onto the knobs' grid the way a hand
 * turns them: one knob at a time, uneven steps, a little drift. Not timed, no notes in particular. Bytes as default_pts. */
static const uint8_t guy_pts[] = {
    153,136, 25,132, 24,132, 24,124, 23,124, 23,112, 22,112, 22,100, 21,100, 21,92,
    20,92, 20,84, 19,84, 19,76, 18,76, 18,64, 17,64, 17,56, 16,56, 16,44,
    15,44, 15,24, 16,24, 16,16, 32,16, 32,20, 52,20, 52,24, 56,24, 56,20,
    71,20, 71,24, 91,24, 91,28, 110,28, 110,36, 111,36, 111,52, 112,52, 112,64,
    113,64, 113,80, 114,80, 114,88, 113,88, 113,92, 112,92, 112,96, 111,96, 111,100,
    109,100, 109,92, 108,92, 108,80, 107,80, 107,72, 106,72, 106,68, 91,68, 91,72,
    158,116, 30,112, 31,112, 31,48, 29,48, 29,44, 27,44, 27,48, 23,48, 23,64,
    24,64, 24,72, 25,72, 25,84, 26,84, 26,92, 27,92, 27,100, 28,100, 28,108,
    29,108, 29,112, 30,112, 30,116, 153,136, 25,184, 28,184, 28,188, 30,188, 153,136,
    30,136, 158,188, 30,220, 31,220, 31,228, 44,228, 44,148, 45,148, 158,188, 30,184,
    31,184, 31,140, 30,140, 30,136, 158,136, 30,132, 31,132, 31,124, 158,116, 30,120,
    31,120, 31,124, 159,124, 32,124, 32,120, 35,120, 35,124, 44,124, 44,144, 45,144,
    45,148, 162,184, 36,184, 164,144, 40,144, 40,152, 41,152, 168,184, 42,184, 172,112,
    45,112, 45,104, 46,104, 46,96, 45,96, 45,88, 44,88, 44,96, 43,96, 43,104,
    44,104, 44,112, 172,68, 45,68, 45,60, 46,60, 46,52, 45,52, 45,44, 44,44,
    44,52, 43,52, 43,60, 44,60, 44,68, 173,148, 45,152, 47,152, 47,156, 48,156,
    48,160, 49,160, 49,164, 50,164, 50,168, 51,168, 51,172, 53,172, 53,176, 54,176,
    54,180, 55,180, 55,184, 56,184, 56,188, 57,188, 57,192, 58,192, 58,196, 65,196,
    65,188, 66,188, 65,188, 65,140, 64,140, 64,124, 177,124, 51,124, 51,128, 52,128,
    180,128, 53,128, 53,136, 54,136, 54,140, 55,140, 55,144, 57,144, 57,148, 59,148,
    180,128, 53,128, 53,124, 58,124, 186,124, 58,104, 57,104, 57,84, 58,84, 58,80,
    60,80, 60,76, 61,76, 61,80, 62,80, 62,92, 63,92, 63,124, 186,124, 58,136,
    59,136, 59,148, 58,148, 59,148, 186,124, 63,124, 191,124, 64,124, 192,124, 71,124,
    71,132, 72,132, 72,140, 73,140, 73,148, 74,148, 74,160, 75,160, 75,168, 76,168,
    76,176, 77,176, 77,184, 78,184, 78,196, 79,196, 79,204, 80,204, 80,208, 84,208,
    84,200, 85,200, 85,184, 86,184, 86,168, 87,168, 87,136, 88,136, 88,120, 89,120,
    89,100, 90,100, 90,80, 91,80, 91,72, 199,72, 71,92, 70,92, 70,84, 69,84,
    69,68, 70,68, 70,72, 71,72, 199,72, 71,68, 75,68, 75,72, 76,72, 204,72,
    76,84, 77,84, 77,96, 78,96, 78,108, 79,108, 79,120, 80,120, 80,128, 81,128,
    81,132, 81,128, 82,128, 82,124, 83,124, 83,112, 84,112, 84,96, 85,96, 85,72,
    86,72, 204,72, 76,68, 86,68, 86,72, 214,72, 86,68, 91,68, 91,72,
};
/* the bottom-right corner's drawing (0.28, Tim): the snake, rattle on the left, head on the right with its mouth open.
 * Its two body edges carry Tim's intervals: the bottom edge's troughs are at C (height 0) and its crests at G (44 or
 * 48); the top edge's troughs at G (44 or 48) and its crests at E (104 or 108). So at PITCH 100 % (root C, 3 octaves,
 * the defaults; any scale with C, E and G) the narrow troughs play C + G and the wide crests G + E; at 0 % they wobble,
 * as drawn by hand. The stripes are verticals and never sound. Three wiggles: the screen is flatter than his sketch. */
static const uint8_t snake_pts[] = {
    134,108, 5,108, 5,48, 6,48, 6,32, 7,32, 7,16, 8,16, 8,12, 9,12,
    9,8, 10,8, 10,4, 12,4, 12,0, 13,0, 15,0, 15,4, 17,4, 17,8,
    18,8, 18,12, 19,12, 19,16, 20,16, 20,20, 21,20, 21,24, 22,24, 22,28,
    23,28, 23,32, 24,32, 24,36, 26,36, 26,40, 28,40, 28,44, 30,44, 32,44,
    32,40, 34,40, 34,36, 35,36, 35,32, 36,32, 36,28, 37,28, 37,24, 38,24,
    38,20, 39,20, 39,16, 40,16, 40,12, 41,12, 41,8, 42,8, 42,4, 44,4,
    44,0, 47,0, 49,0, 49,4, 51,4, 51,8, 52,8, 52,12, 54,12, 54,20,
    55,20, 55,24, 56,24, 56,28, 57,28, 57,32, 58,32, 58,36, 59,36, 59,40,
    60,40, 60,44, 63,44, 66,44, 66,40, 67,40, 67,36, 68,36, 68,32, 69,32,
    69,28, 70,28, 70,24, 71,24, 71,20, 72,20, 72,16, 73,16, 73,12, 74,12,
    74,8, 75,8, 75,4, 77,4, 77,0, 79,0, 81,0, 81,4, 83,4, 83,8,
    84,8, 84,12, 86,12, 86,16, 87,16, 87,20, 88,20, 88,24, 89,24, 89,28,
    90,28, 90,32, 91,32, 91,36, 92,36, 92,40, 93,40, 93,44, 95,44, 95,48,
    97,48, 98,48, 98,44, 100,44, 100,40, 101,40, 101,36, 103,36, 103,28, 104,28,
    104,24, 105,24, 105,20, 106,20, 106,16, 107,16, 107,12, 108,12, 108,8, 109,8,
    109,4, 111,4, 111,0, 112,0, 116,0, 116,4, 117,4, 117,8, 118,8, 118,12,
    119,12, 119,20, 120,20, 120,36, 121,36, 121,72, 120,72, 120,88, 119,88, 119,100,
    118,100, 118,104, 117,104, 117,108, 116,108, 116,112, 114,112, 114,108, 112,108, 112,104,
    110,104, 110,100, 109,100, 109,96, 111,96, 111,92, 112,92, 112,84, 110,84, 110,80,
    109,80, 109,76, 136,108, 8,88, 9,88, 9,64, 10,64, 10,56, 11,56, 11,52,
    12,52, 12,48, 13,48, 13,44, 15,44, 15,48, 16,48, 16,52, 17,52, 17,56,
    18,56, 18,60, 19,60, 19,64, 20,64, 20,72, 21,72, 21,76, 22,76, 22,80,
    23,80, 23,84, 24,84, 24,88, 25,88, 25,92, 26,92, 26,96, 27,96, 27,100,
    29,100, 29,104, 30,104, 33,104, 33,100, 34,100, 34,96, 35,96, 35,92, 36,92,
    36,88, 37,88, 37,80, 38,80, 38,76, 39,76, 39,72, 40,72, 40,68, 41,68,
    41,60, 42,60, 42,56, 43,56, 43,52, 44,52, 44,48, 47,48, 49,48, 49,52,
    51,52, 51,60, 52,60, 52,64, 53,64, 53,72, 54,72, 54,76, 55,76, 55,84,
    56,84, 56,88, 57,88, 57,96, 59,96, 59,104, 61,104, 61,108, 63,108, 65,108,
    65,104, 66,104, 66,100, 67,100, 67,96, 68,96, 68,88, 69,88, 69,84, 70,84,
    70,76, 71,76, 71,72, 72,72, 72,64, 73,64, 73,60, 74,60, 74,56, 75,56,
    75,52, 76,52, 76,48, 77,48, 77,44, 79,44, 81,44, 81,48, 83,48, 83,52,
    84,52, 84,56, 85,56, 85,64, 86,64, 86,68, 87,68, 87,72, 88,72, 88,76,
    89,76, 89,84, 91,84, 91,92, 93,92, 93,96, 94,96, 94,100, 96,100, 96,104,
    97,104, 99,104, 99,100, 101,100, 101,92, 102,92, 102,88, 103,88, 103,80, 104,80,
    104,76, 105,76, 105,68, 106,68, 106,64, 107,64, 107,56, 108,56, 108,52, 109,52,
    109,48, 110,48, 110,44, 112,44, 113,44, 113,48, 115,48, 115,56, 116,56, 116,72,
    115,72, 115,76, 109,76, 137,12, 9,76, 143,8, 15,40, 148,24, 20,64, 154,40,
    26,88, 159,48, 31,104, 164,32, 36,88, 170,8, 42,56, 175,0, 47,44, 180,12,
    52,56, 186,36, 58,96, 191,44, 63,104, 196,36, 68,88, 202,12, 74,52, 209,4,
    81,44, 215,20, 87,64, 220,40, 92,92, 226,48, 98,104, 232,28, 104,76, 246,24,
    118,88, 135,108, 8,108, 8,112, 9,112, 9,120, 8,120, 8,124, 6,124, 6,120,
    5,120, 5,112, 6,112, 6,108, 7,108, 135,124, 8,124, 8,140, 6,140, 6,136,
    5,136, 5,128, 6,128, 6,124, 7,124, 135,140, 7,144, 8,144, 8,152, 7,152,
    7,156, 6,156, 6,152, 5,152, 5,144, 6,144, 6,140, 7,140, 242,96, 115,96,
    115,100, 114,100, 114,96, 239,124, 111,120, 112,120, 112,116, 113,116, 113,112, 114,112,
    114,116, 115,116, 115,124, 116,124, 116,128,
};
static int put_segs(sk_draw *d, const uint8_t *b, unsigned len, int n)
{
    for (unsigned i = 0; i + 3 < len && n + 2 <= SK_MAX_PTS; i += 4) {
        d->pt[n++] = (sk_pt){ (int16_t)(b[i] - d->off), b[i + 1], 1 };
        d->pt[n++] = (sk_pt){ (int16_t)(b[i + 2] - d->off), b[i + 3], 0 };
    }
    return n;
}
/* the corner eggs (0.27, Tim): erasing into a corner replaces the drawing with that corner's, where it sits on screen
 * (0 top left: SKETCH+, the default drawing; 1 top right: the riff; 2 bottom left: the guy; 3 bottom right: the snake). The cursor and
 * erasing stay; sketchplus.c draws it in over half a second (egg_from .. egg_to). */
int sk_egg(sk_state *s, int corner)
{
    sk_draw *d = &s->d;
    int to;
    if (corner == 0) to = put_lines(d, default_pts, sizeof default_pts, 0);
    else if (corner == 1) to = put_segs(d, riff_segs, sizeof riff_segs, 0);
    else if (corner == 2) to = put_lines(d, guy_pts, sizeof guy_pts, 0);
    else if (corner == 3) to = put_lines(d, snake_pts, sizeof snake_pts, 0);
    else return 0;
    d->npt = (uint16_t)to;
    s->egg_from = 0; s->egg_to = (uint16_t)to; s->egg = 1; s->pen = 0; s->changed = 1;
    return 1;
}
/* the corner the cursor is in: 0 top left, 1 top right, 2 bottom left, 3 bottom right; -1 none (the right edge is
 * column 254 or 255: two-column detents reach 254, and one more clamps to 255) */
static int corner_at(const sk_draw *d)
{
    int l = d->cx == 0, r = d->cx >= SK_COLS - 2, t = d->cy == SK_YMAX, b = d->cy == 0;
    return t && l ? 0 : t && r ? 1 : b && l ? 2 : b && r ? 3 : -1;
}
void sk_shake(sk_state *s)   /* shake: the lines, the QUANTIZE page and the cursor, as a new sketch */
{
    sk_clear(s); sk_quant_defaults(&s->d);
    s->d.cx = 0; s->d.cy = SK_YMAX / 2;
}

int sk_steps(const sk_draw *d) { return div_per_bar[d->div % SK_DIVS] * bars_n[d->bars % SK_BARS]; }
int sk_len(const sk_draw *d)
{
    int base = bars_n[d->bars % SK_BARS] * SK_BAR * 16, k = speed_16th[d->speed % SK_SPEEDS];
    return k ? base / k : base / 256;
}
int sk_rows(const sk_draw *d, uint8_t *semis)
{
    int span = 12 * d->oct, n = 0;
    const uint16_t m = mask_of(d);                              /* once, not every row */
    for (int o = 0; o <= d->oct; o++)
        for (int k = 0; k < 12; k++)
            if ((m >> k) & 1) {
                int t = o * 12 + k;
                if (t <= span) semis[n++] = (uint8_t)t;
            }
    return n;
}
int sk_root_base(const sk_draw *d) { return root_of(d) + 7; }            /* key 1 is F: C is 7 above it */
int sk_root_key(const sk_draw *d) { const int r = root_of(d); return ((r % 12 + 12) % 12 + 7) % 12; }
char *sk_root_name(const sk_draw *d, char *out)
{
    const int root = root_of(d), pc = (root % 12 + 12) % 12, o = (root - pc) / 12;
    const char *n = sk_note_name[pc]; char *p = out;
    while (*n) *p++ = *n++;
    if (o) { *p++ = o > 0 ? '+' : '-'; *p++ = (char)('0' + (o > 0 ? o : -o)); }
    *p = 0;
    return p;
}
void sk_key_root(sk_state *s, int key, int octave)
{
    if ((unsigned)key > 23 || sk_follows(&s->d)) return;          /* INT following: the OP-1 sets the root */
    int r = key - 7 + 12 * octave;                                  /* key 8 (C) at octave 0 is C */
    s->d.root = (int8_t)(r < SK_ROOT_MIN ? SK_ROOT_MIN : r > SK_ROOT_MAX ? SK_ROOT_MAX : r);
    s->changed = 1;
}
int sk_lines(const sk_draw *d) { int n = 0; for (int i = 0; i < d->npt; i++) n += d->pt[i].first; return n; }

/* ---- tracks ----
 * Each line is sampled at the middle of every column it passes (non-vertical segments only, so a purely vertical move
 * takes no time). The k-th crossing of a line in a column feeds that line's k-th track.
 * Once all SK_MAX_TRACKS are taken, the rest still plays (0.29): each further stretch of a line (a run of columns) goes
 * into a track that is quiet there. First choice, a track quiet for its time steps and one step either side, so it is
 * quantized on its own, as if it had a track to itself; else one quiet for its columns and one column either side.
 * Only a stretch that fits nowhere is left out (before 0.29 everything past the 16th track was). */
static int fits(const sk_tracks *t, int k, const uint32_t *occ, int a, int len, int n, int by_step)
{
    if (by_step) {                                        /* its steps and one either side, around the loop */
        int s0 = a * n / SK_COLS, s1 = ((a + len - 1) % SK_COLS) * n / SK_COLS, m = ((s1 - s0) % n + n) % n + 3;
        if (m > n) m = n;
        for (int i = 0; i < m; i++) { int st = ((s0 - 1 + i) % n + n) % n; if ((occ[st >> 5] >> (st & 31)) & 1) return 0; }
        return 1;
    }
    int m = len + 2 > SK_COLS ? SK_COLS : len + 2;        /* its columns and one either side */
    for (int i = 0; i < m; i++) if (t->view[k][wrap(a - 1 + i)] != SK_EMPTY) return 0;
    return 1;
}
void sk_build(sk_state *s)
{
    const sk_draw *d = &s->d;
    sk_tracks *t = &s->tk[(s->front & 1) ^ 1];
    static uint8_t cnt[SK_COLS], ln[SK_MAX_RANK][SK_COLS];   /* this line's crossings, by rank */
    static uint32_t occ[SK_MAX_TRACKS][4];                   /* time steps each track has something in */
    int n = sk_steps(d); t->steps = (uint8_t)n;
    t->n = 0;
    for (int k = 0; k < SK_MAX_TRACKS; k++) occ[k][0] = occ[k][1] = occ[k][2] = occ[k][3] = 0;
    int li = 0;
    for (int i = 0; i < d->npt; li++) {
        int j = i + 1;                                    /* this line: points i .. j-1 */
        while (j < d->npt && !d->pt[j].first) j++;
        for (int c = 0; c < SK_COLS; c++) cnt[c] = 0;
        for (int r = 0; r < SK_MAX_RANK; r++) for (int c = 0; c < SK_COLS; c++) ln[r][c] = SK_EMPTY;
        int nr = 0;
        for (int k = i; k + 1 < j; k++) {
            int x0 = d->pt[k].x, y0 = d->pt[k].y, x1 = d->pt[k + 1].x, y1 = d->pt[k + 1].y;
            if (x0 == x1) continue;
            int lo = x0 < x1 ? x0 : x1, hi = x0 < x1 ? x1 : x0;
            for (int u = lo; u < hi; u++) {               /* sample at u + 0.5 */
                int c = wrap(u + d->off), r = cnt[c]++;
                if (r >= SK_MAX_RANK) continue;
                if (r >= nr) nr = r + 1;
                int y = y0 + rdiv((y1 - y0) * (2 * u + 1 - 2 * x0), 2 * (x1 - x0));
                ln[r][c] = (uint8_t)clampi(y, 0, SK_YMAX);
            }
        }
        for (int r = 0; r < nr; r++) {
            if (t->n < SK_MAX_TRACKS) {                   /* a track of its own */
                int k = t->n++;
                t->line[k] = (uint8_t)li; t->rank[k] = (uint8_t)r;
                for (int c = 0; c < SK_COLS; c++) {
                    t->view[k][c] = ln[r][c];
                    if (ln[r][c] != SK_EMPTY) { int st = c * n / SK_COLS; occ[k][st >> 5] |= 1u << (st & 31); }
                }
                continue;
            }
            int c0 = 0;                                   /* out of tracks: its runs go where they fit */
            while (c0 < SK_COLS && ln[r][c0] != SK_EMPTY) c0++;
            if (c0 == SK_COLS) continue;                  /* all the way round, and no track is empty */
            for (int c = c0 + 1; c < c0 + 1 + SK_COLS; ) {
                if (ln[r][c % SK_COLS] == SK_EMPTY) { c++; continue; }
                int a = c % SK_COLS, len = 0;
                while (ln[r][(c + len) % SK_COLS] != SK_EMPTY) len++;
                c += len;
                int to = -1;
                for (int k = 0; k < t->n && to < 0; k++) if (fits(t, k, occ[k], a, len, n, 1)) to = k;
                for (int k = 0; k < t->n && to < 0; k++) if (fits(t, k, occ[k], a, len, n, 0)) to = k;
                if (to < 0) continue;
                for (int q = 0; q < len; q++) {
                    int x = (a + q) % SK_COLS, st = x * n / SK_COLS;
                    t->view[to][x] = ln[r][x]; occ[to][st >> 5] |= 1u << (st & 31);
                }
            }
        }
        i = j;
    }
    for (int k = 0; k < t->n; k++)
        for (int st = 0; st < n; st++) {
            int a = st * SK_COLS / n, b = (st + 1) * SK_COLS / n, sum = 0, c = 0;
            if (b <= a) b = a + 1;
            for (int x = a; x < b; x++) if (t->view[k][x] != SK_EMPTY) { sum += t->view[k][x]; c++; }
            t->step[k][st] = 2 * c >= b - a ? (uint8_t)(sum / c) : SK_EMPTY;
        }
}
void sk_swap(sk_state *s) { s->front ^= 1; }

int sk_time(const sk_draw *d, const sk_tracks *t, int k, int x)
{
    int r = t->view[k][x] == SK_EMPTY ? -1 : t->view[k][x];
    if (!d->amt_t) return r;
    int sv = t->step[k][x * t->steps / SK_COLS], s = sv == SK_EMPTY ? -1 : sv;
    if (r < 0 && s < 0) return -1;
    if (r < 0) return d->amt_t > 50 ? s : -1;
    if (s < 0) return d->amt_t > 50 ? -1 : r;
    return r + divc((s - r) * d->amt_t, 100);
}
/* the QUANTIZE settings a pitch needs, worked out once (the player: once a tick, not for each line) */
typedef struct { uint8_t rows[64], deg[12]; int nrows, ndeg, span, base; } sk_qz;
static void qz_of(const sk_draw *d, sk_qz *z);
static int snap_in(const sk_qz *z, int y)                /* nearest scale row to height y, semitones above the root */
{
    int q = divc(y * z->span * 256, SK_YMAX), best = z->rows[0];
    for (int i = 1; i < z->nrows; i++) if (absi(q - z->rows[i] * 256) < absi(q - best * 256)) best = z->rows[i];
    return best;
}
static int snap_semi(const sk_draw *d, int y)            /* (the screen's: only the rows) */
{ sk_qz z; z.nrows = sk_rows(d, z.rows); z.span = 12 * d->oct; return snap_in(&z, y); }
static int show_in(const sk_draw *d, const sk_tracks *t, const sk_qz *z, int k, int x)   /* sk_show, the rows given */
{
    int y = sk_time(d, t, k, x);
    if (y < 0 || !d->amt_p) return y;
    const int sy = snap_in(z, y) * SK_YMAX;              /* >= 0: an unsigned division, by a constant for OCT 1..4 */
    int ys;
    switch (z->span) {
    case 12: ys = (int)((unsigned)sy / 12u); break;
    case 24: ys = (int)((unsigned)sy / 24u); break;
    case 36: ys = (int)((unsigned)sy / 36u); break;
    case 48: ys = (int)((unsigned)sy / 48u); break;
    default: ys = sy / z->span; break;
    }
    return y + divc((ys - y) * d->amt_p, 100);
}
int sk_show(const sk_draw *d, const sk_tracks *t, int k, int x)
{
    int y = sk_time(d, t, k, x);
    if (y < 0 || !d->amt_p) return y;
    int ys = snap_semi(d, y) * SK_YMAX / (12 * d->oct);
    return y + divc((ys - y) * d->amt_p, 100);
}
/* the scale's degrees (semitones above the root), and a pitch moved by n scale steps (stays in the scale) */
static int degrees(const sk_draw *d, uint8_t *deg)
{
    int n = 0;
    const uint16_t m = mask_of(d);
    for (int k = 0; k < 12; k++) if ((m >> k) & 1) deg[n++] = (uint8_t)k;
    return n;
}
static int floordiv(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
static int floordiv12(int a) { return a >= 0 ? divc(a, 12) : -divc(-a + 11, 12); }   /* floordiv(a, 12) */
static void qz_of(const sk_draw *d, sk_qz *z)
{
    z->nrows = sk_rows(d, z->rows); z->span = 12 * d->oct;
    z->ndeg = degrees(d, z->deg);
    z->base = sk_root_base(d);
}
static int transpose_in(const sk_qz *z, int semi, int steps)
{
    if (!steps) return semi;
    const int n = z->ndeg, o = floordiv12(semi), r = semi - 12 * o;
    int j = 0;
    for (int i = 0; i < n; i++) if (z->deg[i] <= r) j = i;
    int idx = o * n + j + steps, o2 = floordiv(idx, n);
    return 12 * o2 + z->deg[idx - o2 * n];
}
static int pitch_in(const sk_draw *d, const sk_tracks *t, const sk_qz *z, int k, int x)
{
    int y = sk_time(d, t, k, x);
    if (y < 0) return -1;
    int free_q = divc(y * SK_FREE_SPAN * 256, SK_YMAX) + d->tr_semi * 256;
    int quant_q = (z->base + transpose_in(z, snap_in(z, y), d->tr_deg)) * 256;
    return free_q + divc((quant_q - free_q) * d->amt_p, 100);
}
int sk_pitch_q8(const sk_draw *d, const sk_tracks *t, int k, int x) { sk_qz z; qz_of(d, &z); return pitch_in(d, t, &z, k, x); }
int sk_pitch(const sk_draw *d, const sk_tracks *t, int k, int x)
{
    int q = sk_pitch_q8(d, t, k, x);
    return q < 0 ? -1 : (q + 128) >> 8;
}
/* Glide (as the prototype): a one-pole slew whose time constant is (100 - PITCH) % of half a step, so 0 at 100 % and
 * up to half a step at 0 %. Step size a = 1 / (tc + 1/2), in 1/256; per tick or per screen column. */
int sk_glide_q8(const sk_draw *d, int per)
{
    int steps = sk_steps(d), n = 200 * steps, tc = (100 - d->amt_p) * (per ? SK_COLS : sk_len(d));
    if (d->amt_p >= 100) return 256;
    int a = 256 * n / (tc + n / 2);
    return a > 256 ? 256 : a < 1 ? 1 : a;
}
/* the track as drawn on screen: sk_show, then the same glide across the columns (twice round, so it wraps), shown
 * only once TIME is above 2 % and the glide is long enough to see - as the prototype */
int sk_shown(const sk_draw *d, const sk_tracks *t, int k, uint8_t *out)
{
    sk_qz z;                                             /* the rows once, not for each of up to 768 columns */
    z.nrows = sk_rows(d, z.rows); z.span = 12 * d->oct;
    for (int x = 0; x < SK_COLS; x++) { int y = show_in(d, t, &z, k, x); out[x] = y < 0 ? 255 : (uint8_t)y; }
    int a = sk_glide_q8(d, 1);
    if (d->amt_t < 2 || a > 200) return 0;
    int32_t v = -1;
    for (int pass = 0; pass < 2; pass++)
        for (int x = 0; x < SK_COLS; x++) {
            int y = show_in(d, t, &z, k, x);
            if (y < 0) { v = -1; if (pass) out[x] = 255; continue; }
            v = v < 0 ? y * 256 : v + ((y * 256 - v) * a >> 8);
            if (pass) out[x] = (uint8_t)((v + 128) >> 8);
        }
    return 1;
}

/* ---- drawing ---- */
int sk_draw_to(sk_state *s, int x, int y)
{
    sk_draw *d = &s->d;
    x = clampi(x, 0, SK_COLS - 1); y = clampi(y, 0, SK_YMAX);
    s->tl_np = 0xFFFF;                                   /* a knob's line: tilt starts a fresh segment after it */
    if (!s->pen) {                                       /* a new line from the cursor */
        if (d->npt + 2 > SK_MAX_PTS) return 0;
        d->pt[d->npt++] = (sk_pt){ (int16_t)(d->cx - d->off), d->cy, 1 };
        s->pen = 1;
    }
    sk_pt p = { (int16_t)(x - d->off), (uint8_t)y, 0 };
    int n = d->npt;
    sk_pt *a = n >= 2 && !d->pt[n - 1].first ? &d->pt[n - 2] : 0, *b = &d->pt[n - 1];
    if (b->x == p.x && b->y == p.y) return 1;
    if (a) {                                             /* keep straight runs as one segment: the same way only */
        int vert = a->x == b->x && b->x == p.x && sgn(b->y - a->y) == sgn(p.y - b->y);   /* 0.25: back down drew nothing */
        int horiz = a->y == b->y && b->y == p.y && sgn(b->x - a->x) == sgn(p.x - b->x);
        if (vert || horiz) { b->x = p.x; b->y = p.y; s->changed = 1; return 1; }
    }
    if (d->npt >= SK_MAX_PTS) return 0;
    d->pt[d->npt++] = p;
    s->changed = 1;
    return 1;
}

/* the part of p->q inside the box, as t0..t1 in 1/65536ths (Liang-Barsky); 0 when none */
static int clip(int px, int py, int qx, int qy, int x0, int x1, int y0, int y1, int32_t *t0, int32_t *t1)
{
    int dx = qx - px, dy = qy - py;
    int32_t a = 0, b = 65536;
    int P[4] = { -dx, dx, -dy, dy }, Q[4] = { px - x0, x1 - px, py - y0, y1 - py };
    for (int i = 0; i < 4; i++) {
        if (!P[i]) { if (Q[i] < 0) return 0; continue; }
        int32_t t = (int32_t)Q[i] * 65536 / P[i];
        if (P[i] < 0) { if (t > b) return 0; if (t > a) a = t; }
        else { if (t < a) return 0; if (t < b) b = t; }
    }
    if (a > b || (a == b && (dx || dy))) return 0;
    *t0 = a; *t1 = b;
    return 1;
}
static sk_pt lerp_pt(sk_pt p, sk_pt q, int32_t t)
{
    sk_pt r;
    int32_t ex = (int32_t)(q.x - p.x) * t, ey = (int32_t)(q.y - p.y) * t;
    r.x = (int16_t)(p.x + (ex >= 0 ? (ex + 32768) >> 16 : -((-ex + 32768) >> 16)));
    r.y = (uint8_t)(p.y + (ey >= 0 ? (ey + 32768) >> 16 : -((-ey + 32768) >> 16)));
    r.first = 0;
    return r;
}
/* rebuild every line without the parts inside the eraser box; a line cut through the middle becomes two */
static void erase_box(sk_draw *d, int x0, int x1, int y0, int y1)
{
    static sk_pt out[SK_MAX_PTS];
    int n = 0, i = 0;
    while (i < d->npt) {
        int j = i + 1;
        while (j < d->npt && !d->pt[j].first) j++;
        int start = n;                                    /* the current run in out[start..n) */
        if (j - i == 1) {                                 /* a single point */
            sk_pt p = d->pt[i];
            if (!(p.x >= x0 && p.x <= x1 && p.y >= y0 && p.y <= y1) && n < SK_MAX_PTS) out[n++] = p;
            i = j; continue;
        }
        for (int k = i; k + 1 < j; k++) {
            sk_pt p = d->pt[k], q = d->pt[k + 1]; int32_t t0, t1;
            if (n == start) { if (n >= SK_MAX_PTS) break; out[n] = p; out[n].first = 1; n++; }
            if (!clip(p.x, p.y, q.x, q.y, x0, x1, y0, y1, &t0, &t1)) {
                if (n < SK_MAX_PTS) { out[n] = q; out[n].first = 0; n++; }
                continue;
            }
            if (t0 > 0 && n < SK_MAX_PTS) out[n++] = lerp_pt(p, q, t0);
            if (n - start < 2) n = start;                 /* a run of one point is dropped */
            start = n;
            if (t1 < 65536 && n + 2 <= SK_MAX_PTS) {
                out[n] = lerp_pt(p, q, t1); out[n].first = 1; n++;
                out[n] = q; out[n].first = 0; n++;
            }
        }
        if (n - start < 2) n = start;
        i = j;
    }
    for (int k = 0; k < n; k++) d->pt[k] = out[k];
    d->npt = (uint16_t)n;
}
void sk_erase_at(sk_state *s, int x, int y)
{
    sk_draw *d = &s->d;
    int u = x - d->off;
    for (int sh = -SK_COLS; sh <= SK_COLS; sh += SK_COLS)
        erase_box(d, u + sh - SK_ER_X, u + sh + SK_ER_X, y - SK_ER_Y, y + SK_ER_Y);
    s->pen = 0; s->changed = 1;
}

/* ---- controls ---- */
int sk_turn(sk_state *s, int knob, int n, int shift)
{
    sk_draw *d = &s->d;
    if (!n) return 0;
    int sg = n > 0 ? 1 : -1, a = n < 0 ? -n : n, rebuild = 0;
    if (s->page == SK_PAGE_DRAW && !shift) {
        /* green / white: draw, or erase (the shared mode), along x / y; blue (QUANTIZE: sketchplus.c) and red (hold)
         * do nothing here */
        for (int i = 0; i < a && (knob == 1 || knob == 2); i++) {
            if (!s->erase) {
                if (knob == 1) { int nx = clampi(d->cx + SK_DX * sg, 0, SK_COLS - 1); if (nx != d->cx && sk_draw_to(s, nx, d->cy)) { d->cx = (uint8_t)nx; rebuild = 1; } }
                if (knob == 2) { int ny = clampi(d->cy + SK_DY * sg, 0, SK_YMAX); if (ny != d->cy && sk_draw_to(s, d->cx, ny)) { d->cy = (uint8_t)ny; rebuild = 1; } }
            } else {
                const int was = corner_at(d);
                sk_erase_at(s, d->cx, d->cy);
                if (knob == 1) d->cx = (uint8_t)clampi(d->cx + SK_DX * sg, 0, SK_COLS - 1);
                else d->cy = (uint8_t)clampi(d->cy + SK_DY * sg, 0, SK_YMAX);
                sk_erase_at(s, d->cx, d->cy);
                { int now = corner_at(d); if (now >= 0 && now != was) sk_egg(s, now); }   /* erased into a corner (0.27, Tim) */
                rebuild = 1;
            }
        }
    } else if (s->page == SK_PAGE_DRAW) {
        /* Shift: blue speed, green / white move the cursor (pen up, in draw or erase), red play direction */
        if (knob == 0) d->speed = (uint8_t)clampi(d->speed + n, 0, SK_SPEEDS - 1);
        if (knob == 1) { d->cx = (uint8_t)clampi(d->cx + SK_DX * n, 0, SK_COLS - 1); s->pen = 0; }
        if (knob == 2) { d->cy = (uint8_t)clampi(d->cy + SK_DY * n, 0, SK_YMAX); s->pen = 0; }
        if (knob == 3) {                                  /* clockwise BWD, PING, FWD: FWD, the default, at the right end (0.27, Tim) */
            static const uint8_t order[SK_DIRS] = { SK_BWD, SK_PING, SK_FWD };
            int k = 0; while (k < SK_DIRS - 1 && order[k] != d->dir) k++;
            d->dir = order[clampi(k + n, 0, SK_DIRS - 1)];
        }
    } else if (!shift) {
        if (knob == 0) { d->div = (uint8_t)clampi(d->div + n, 0, SK_DIVS - 1); rebuild = 1; }
        if (knob == 1) {                                  /* left of MAJOR: CHROM, then INT at the left end (0.34, Tim) */
            static const uint8_t order[SK_SCALES] = { SK_SCALE_INT, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9 };
            int k = 0; while (k < SK_SCALES - 1 && order[k] != d->scale) k++;
            d->scale = order[clampi(k + n, 0, SK_SCALES - 1)];
        }
        if (knob == 2) d->amt_t = (uint8_t)clampi(d->amt_t + 2 * n, 0, 100);
        if (knob == 3) d->amt_p = (uint8_t)clampi(d->amt_p + 2 * n, 0, 100);
    } else {
        /* Shift: blue octave span, green root, white x offset, red bars */
        if (knob == 0) d->oct = (uint8_t)clampi(d->oct + n, 1, 4);
        if (knob == 1 && !sk_follows(d)) d->root = (int8_t)clampi(d->root + n, SK_ROOT_MIN, SK_ROOT_MAX);   /* past B: C+1;
                                                         * below C: B-1; INT following: the OP-1 sets it */
        if (knob == 2) { d->off = (uint8_t)wrap(d->off + 2 * n); rebuild = 1; }
        if (knob == 3) { d->bars = (uint8_t)clampi(d->bars + n, 0, SK_BARS - 1); rebuild = 1; }
    }
    s->changed = 1;
    return rebuild;
}
void sk_toggle_erase(sk_state *s) { s->erase ^= 1; s->pen = 0; }
void sk_toggle_tilt(sk_state *s) { s->tilt ^= 1; s->pen = 0; }

/* ---- tilt (0.30, Tim) ---- */
static int isqrt(uint32_t v)
{
    uint32_t r = 0, b = 1u << 30;
    while (b > v) b >>= 2;
    while (b) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; }
    return (int)r;
}
/* is (sx, sy) within SK_TL_TOL of the line a -> p? All in 1/48 screen units: a column is 57, a height 16 */
static int near_line(int ax, int ay, int px, int py, int sx, int sy, int len)
{
    int vx = px - ax, vy = py - ay, wx = sx - ax, wy = sy - ay;
    int cr = vx * wy - vy * wx;
    return (cr < 0 ? -cr : cr) <= SK_TL_TOL * len;
}
int sk_tilt_to(sk_state *s, int32_t fx, int32_t fy, int move)
{
    sk_draw *d = &s->d;
    fx = clampi(fx, 0, (SK_COLS - 1) * 256 + 255); fy = clampi(fy, 0, SK_YMAX * 256 + 255);
    const int x = (int)(fx >> 8), y = (int)(fy >> 8);
    /* where the cursor really is, in 1/48 units, as the points are kept (x less the offset) */
    const int rx = (int)((fx - 128) * 57 / 256) - d->off * 57, ry = (int)((fy - 128) / 16);
    if (x == d->cx && y == d->cy) { s->tl_lx = (int16_t)rx; s->tl_ly = (int16_t)ry; return 1; }
    if (move) { d->cx = (uint8_t)x; d->cy = (uint8_t)y; s->pen = 0; return 1; }
    if (s->erase) {                                      /* erase along the way, at most half the eraser a step */
        const int was = corner_at(d), x0 = d->cx, y0 = d->cy, dx = x - x0, dy = y - y0;
        int n = (absi(dx) + SK_ER_X - 1) / SK_ER_X, ny = (absi(dy) + SK_ER_Y - 1) / SK_ER_Y;
        if (ny > n) n = ny;
        sk_erase_at(s, x0, y0);
        for (int i = 1; i <= n; i++) sk_erase_at(s, x0 + rdiv(dx * i, n), y0 + rdiv(dy * i, n));
        d->cx = (uint8_t)x; d->cy = (uint8_t)y;
        { int now = corner_at(d); if (now >= 0 && now != was) sk_egg(s, now); }
        return 1;
    }
    sk_pt p = { (int16_t)(x - d->off), (uint8_t)y, 0 };
    int n = d->npt;
    if (!s->pen || s->tl_np != n || n < 2 || d->pt[n - 1].first) {   /* a fresh segment from the cursor */
        if (!s->pen) {
            if (n + 2 > SK_MAX_PTS) return 0;
            d->pt[d->npt++] = (sk_pt){ (int16_t)(d->cx - d->off), d->cy, 1 };
            s->pen = 1;
        } else if (n + 1 > SK_MAX_PTS) return 0;
        d->pt[d->npt++] = p;
        s->tl_n = 0; s->tl_ax = (int16_t)((d->cx - d->off) * 57); s->tl_ay = (int16_t)(d->cy * 16);
    } else {
        /* the real path, not the points (they round to whole columns and heights): a straight tilt stays one segment */
        const int ax = s->tl_ax, ay = s->tl_ay, bx = s->tl_lx, by = s->tl_ly;
        const int vx = rx - ax, vy = ry - ay, len = isqrt((uint32_t)(vx * vx + vy * vy));
        int ok = (rx - bx) * (bx - ax) + (ry - by) * (by - ay) >= 0;   /* going on, not back */
        ok = ok && near_line(ax, ay, rx, ry, bx, by, len);
        for (int i = 0; ok && i < s->tl_n; i++) ok = near_line(ax, ay, rx, ry, s->tl_x[i], s->tl_y[i], len);
        if (ok) {                                         /* still straight: the segment stretches to p */
            if (s->tl_n == SK_TL) {                       /* full: keep every other sample */
                for (int i = 0; i < SK_TL / 2; i++) { s->tl_x[i] = s->tl_x[2 * i + 1]; s->tl_y[i] = s->tl_y[2 * i + 1]; }
                s->tl_n = SK_TL / 2;
            }
            s->tl_x[s->tl_n] = s->tl_lx; s->tl_y[s->tl_n] = s->tl_ly; s->tl_n++;
            d->pt[n - 1] = p;
        } else {                                          /* it bent: b stays, a new segment b -> p */
            if (n >= SK_MAX_PTS) return 0;
            d->pt[d->npt++] = p;
            s->tl_n = 0; s->tl_ax = (int16_t)bx; s->tl_ay = (int16_t)by;
        }
    }
    s->tl_np = d->npt; s->tl_lx = (int16_t)rx; s->tl_ly = (int16_t)ry;
    d->cx = (uint8_t)x; d->cy = (uint8_t)y; s->changed = 1;
    return 1;
}
/* a sine for the deform waves: phase 0..1023 a turn -> -1024..1024 (Bhaskara's, within 0.2 %) */
static int isin(int p)
{
    p &= 1023; const int neg = p >= 512; p &= 511;               /* half a turn: 0..511 */
    const int a = p * (512 - p);                                  /* 0..65536 */
    const int v = 4 * a * 1024 / (5 * 65536 - a);                 /* 16 x (pi - x) / (5 pi^2 - 4 x (pi - x)), scaled */
    return neg ? -v : v;
}
/* the Quantize Page's white and orange pushes (0.39, Tim: most of the time he wants to see the extremes): TIME or PITCH
 * to 100, or from 100 to 0 */
void sk_quant_snap(sk_state *s, int knob)
{
    sk_draw *d = &s->d;
    if (knob == 2) d->amt_t = d->amt_t >= 100 ? 0 : 100;
    if (knob == 3) d->amt_p = d->amt_p >= 100 ? 0 : 100;
    if (knob == 2 || knob == 3) s->changed = 1;
}
/* a smooth field over the canvas, -1024..1024: two slow waves, their phases and lengths from seed, drifting with t */
static int wave(uint32_t seed, int x, int y, int t)
{
    uint32_t r = seed * 2654435761u + 0x9E3779B9u;
    const int p1 = (int)(r >> 22) + t * 3; r = r * 1664525u + 1013904223u;
    const int p2 = (int)(r >> 22) - t * 2; r = r * 1664525u + 1013904223u;
    const int kx = 1 + (int)(r >> 31), ky = 1 + (int)((r >> 29) & 1), kx2 = 2 + (int)((r >> 26) & 1);
    const int a1 = p1 + x * 4 * kx + y * 4 * ky * 256 / SK_YMAX, a2 = p2 + x * 4 * kx2 - y * 3 * 256 / SK_YMAX;
    return (3 * isin(a1) + 2 * isin(a2)) / 5;
}
/* the liquid bends lines, not just their ends: long strokes get points along them (in line, so nothing changes until it
 * bends), every DENSE_LEN or longer if the drawing would pass DENSE_BUDGET points */
#define DENSE_LEN (8 * 48)                                 /* 1/48 screen units */
#define DENSE_BUDGET (SK_MAX_PTS * 3 / 4)                  /* leave room to draw more */
static int pieces(const sk_pt *a, const sk_pt *b, int len)
{
    const int dx = (b->x - a->x) * 57, dy = (b->y - a->y) * 16;
    const int l = isqrt((uint32_t)(dx * dx) + (uint32_t)(dy * dy));
    return l > len * 3 / 2 ? (l + len / 2) / len : 1;      /* nearest: pieces already split stay whole */
}
static void densify(sk_state *s)
{
    sk_draw *d = &s->d; static sk_pt out[SK_MAX_PTS];
    if (d->npt < 2 || d->npt >= DENSE_BUDGET) return;
    int len = DENSE_LEN, n;
    for (;;) {                                             /* the finest spacing that fits */
        n = d->npt;
        for (int i = 1; i < d->npt; i++) if (!d->pt[i].first) n += pieces(&d->pt[i - 1], &d->pt[i], len) - 1;
        if (n <= DENSE_BUDGET) break;
        len = len * 3 / 2;
    }
    if (n == d->npt) return;
    int k = 0;
    for (int i = 0; i < d->npt; i++) {
        if (i && !d->pt[i].first) {
            const sk_pt *a = &d->pt[i - 1], *b = &d->pt[i]; const int m = pieces(a, b, len);
            for (int j = 1; j < m; j++) {
                sk_pt q = { (int16_t)(a->x + rdiv((b->x - a->x) * j, m)), (uint8_t)(a->y + rdiv((b->y - a->y) * j, m)), 0 };
                out[k++] = q;
            }
        }
        out[k++] = d->pt[i];
    }
    for (int i = 0; i < k; i++) d->pt[i] = out[i];
    d->npt = (uint16_t)k; s->changed = 1; s->tl_np = 0xFFFF;
}
/* the liquid (0.35, Tim: drawing on a dish of thick liquid and shaking it). Its flow is kept on a grid of SK_FX x SK_FY
 * points, the canvas's edges its walls (still there: STOP). Each frame the push moves it, unevenly (a field drifting
 * over the dish, with a little sideways swirl), each grid point pulls toward its neighbours (thickness), drag slows it
 * (barely a coast), and the drawing rides it, staying where it's left. */
#define FL_PUSH 18                                         /* 1/16384 g of push: 1/(256 x FL_PUSH) units a frame faster (thick,
                                                            * Tim: gentle and firm shakes differ) */
#define FL_DRAG 4                                          /* a quarter of the flow lost a frame: thick, it barely coasts, and
                                                            * nothing pulls it back (0.36, Tim: 0.35 sprang back, undoing his
                                                            * shaping), so it stays where it's pushed */
#define FL_DRIFT 8                                         /* how fast the unevenness drifts, 1/1024 turn a frame */
#define FL_POUR 192                                        /* 1/16384 g downhill: 1/(256 x FL_POUR) units a frame (20 deg: ~8 units a s) */
#define FL_POUR_DEAD 860                                   /* under 3 degrees, as tilt mode: no pour */
#define FL_POUR_X 3                                        /* left and right pour 3 x as fast: the canvas is nearly 4 x as wide as
                                                            * it's tall, so it reads as much (0.38, Tim: more pronounced) */
#define FL_POUR_EASE 16                                    /* frames to ease the pour in and out */
#define FL_STILL 3                                         /* slower than this (1/256 units a frame) is still */
#define FL_TEAR (10 * 48)                                  /* a segment tears past 3.5 .. 5 x its length and this much longer */
static int fl_wall(int i, int n, int r)                    /* slower near a wall, over r grid points */
{
    const int e = i < n - 1 - i ? i : n - 1 - i;
    return e <= 0 ? 0 : e >= r ? 1024 : e * 1024 / r;
}
static int fl_len(const sk_fluid *f, int i)                /* from point i - 1 to i, 1/48 units */
{
    const int dx = (f->px[i] - f->px[i - 1]) * 57 / 256, dy = (f->py[i] - f->py[i - 1]) * 16 / 256;
    return isqrt((uint32_t)(dx * dx) + (uint32_t)(dy * dy));
}
static void fl_sync(sk_fluid *f, const sk_state *s)       /* the points where they are now */
{
    const sk_draw *d = &s->d; f->np = d->npt;
    for (int i = 0; i < d->npt; i++) { f->px[i] = wrap(d->pt[i].x + d->off) * 256; f->py[i] = d->pt[i].y * 256; }
    for (int i = 1; i < d->npt; i++) f->rest[i] = (uint16_t)fl_len(f, i);
}
static int fl_slow(int u) { return u > 0 ? u - (u + FL_DRAG - 1) / FL_DRAG : u + (-u + FL_DRAG - 1) / FL_DRAG; }
static int fl_at(const int32_t g[SK_FY][SK_FX], int px, int py)   /* the flow at a point (1/256 column, height), between grid points */
{
    int gx = px * (SK_FX - 1) / 255, gy = py * (SK_FY - 1) / SK_YMAX;
    int i = gx >> 8, j = gy >> 8, fx = gx & 255, fy = gy & 255;
    if (i >= SK_FX - 1) { i = SK_FX - 2; fx = 256; }
    if (j >= SK_FY - 1) { j = SK_FY - 2; fy = 256; }
    const int top = g[j][i] * (256 - fx) + g[j][i + 1] * fx, bot = g[j + 1][i] * (256 - fx) + g[j + 1][i + 1] * fx;
    return (top * (256 - fy) + bot * fy) / 65536;
}
void sk_fluid_reset(sk_fluid *f) { f->on = 0; f->np = 0; }
static int fl_dead(int g) { return g > FL_POUR_DEAD ? g - FL_POUR_DEAD : g < -FL_POUR_DEAD ? g + FL_POUR_DEAD : 0; }
int sk_fluid_step(sk_fluid *f, sk_state *s, int ax, int ay, int gx, int gy)
{
    sk_draw *d = &s->d;
    gx = fl_dead(clampi(gx, -16384, 16384)); gy = fl_dead(clampi(gy, -16384, 16384));
    if (!f->on) {
        if ((!ax && !ay && !gx && !gy) || !d->npt) return 0;
        densify(s); fl_sync(f, s); f->on = 1; f->seed++; f->gx = f->gy = 0;
        for (int j = 0; j < SK_FY; j++) for (int i = 0; i < SK_FX; i++) f->u[j][i] = f->v[j][i] = 0;
    } else if (f->np != d->npt) fl_sync(f, s);              /* drawn or erased since: carry what's there now */
    f->t++;
    ax = clampi(ax, -32768, 32768); ay = clampi(ay, -32768, 32768);
    static int32_t tu[SK_FY][SK_FX], tv[SK_FY][SK_FX];
    for (int j = 1; j < SK_FY - 1; j++) for (int i = 1; i < SK_FX - 1; i++) {
        if (ax || ay) {                                        /* the push, more here, less there, a little sideways */
            const int c = i * 255 / (SK_FX - 1), h = j * SK_YMAX / (SK_FY - 1), w = fl_wall(i, SK_FX, 3) * fl_wall(j, SK_FY, 2) / 1024;
            const int m = 1024 + wave(f->seed, c, h, f->t * FL_DRIFT / 3) * 3 / 4, sw = wave(f->seed ^ 0x5A5A5A5Au, c, h, f->t * FL_DRIFT / 3) / 3;
            f->u[j][i] += (ax * m - ay * sw) / 1024 * w / 1024 / FL_PUSH;
            f->v[j][i] += (ay * m + ax * sw) / 1024 * w / 1024 / FL_PUSH;
        }
    }
    for (int j = 0; j < SK_FY; j++) for (int i = 0; i < SK_FX; i++) { tu[j][i] = f->u[j][i]; tv[j][i] = f->v[j][i]; }
    int moving = 0;
    for (int j = 1; j < SK_FY - 1; j++) for (int i = 1; i < SK_FX - 1; i++) {   /* thickness, then drag; the walls stay 0 */
        int u = (4 * tu[j][i] + tu[j][i - 1] + tu[j][i + 1] + tu[j - 1][i] + tu[j + 1][i]) / 8;
        int v = (4 * tv[j][i] + tv[j][i - 1] + tv[j][i + 1] + tv[j - 1][i] + tv[j + 1][i]) / 8;
        u = fl_slow(u); v = fl_slow(v);
        if (u > -FL_STILL && u < FL_STILL) u = 0;
        if (v > -FL_STILL && v < FL_STILL) v = 0;
        f->u[j][i] = u; f->v[j][i] = v; moving |= u | v;
    }
    f->gx += (gx - f->gx) / FL_POUR_EASE; f->gy += (gy - f->gy) / FL_POUR_EASE;   /* the pour eases in and out */
    if (!gx && f->gx > -FL_POUR_EASE && f->gx < FL_POUR_EASE) f->gx = 0;
    if (!gy && f->gy > -FL_POUR_EASE && f->gy < FL_POUR_EASE) f->gy = 0;
    moving |= f->gx | f->gy;
    int moved = 0;
    for (int i = 0; i < f->np; i++) {                          /* the drawing rides it (a column is 19/16 units, a height 1/3) */
        int u = fl_at((const int32_t (*)[SK_FX])f->u, f->px[i], f->py[i]);
        int v = fl_at((const int32_t (*)[SK_FX])f->v, f->px[i], f->py[i]);
        if (f->gx || f->gy) {                                  /* pouring downhill, unevenly, slower by the walls; no slosh back */
            const int c = f->px[i] / 256, h = f->py[i] / 256;
            const int wx = c < 24 ? c * 1024 / 24 : c > 231 ? (255 - c) * 1024 / 24 : 1024;
            const int wy = h < 30 ? h * 1024 / 30 : h > 210 ? (SK_YMAX - h) * 1024 / 30 : 1024;
            const int w = wx * wy / 1024, m = 1024 + wave(f->seed ^ 0x3C3C3C3Cu, c, h, f->t * FL_DRIFT / 3) * 3 / 4;
            u += f->gx * m / 1024 * w / 1024 * FL_POUR_X / FL_POUR;
            v += f->gy * m / 1024 * w / 1024 / FL_POUR;
        }
        f->px[i] = clampi(f->px[i] + u * 16 / 19, 0, (SK_COLS - 1) * 256);
        f->py[i] = clampi(f->py[i] + v * 3, 0, SK_YMAX * 256);
        const int seam = d->pt[i].x + d->off - wrap(d->pt[i].x + d->off);   /* a line past the seam keeps its side */
        const int col = (f->px[i] + 128) / 256 + seam - d->off, h = (f->py[i] + 128) / 256;
        if (col == d->pt[i].x && h == d->pt[i].y) continue;
        d->pt[i].x = (int16_t)col; d->pt[i].y = (uint8_t)h; moved = 1;
    }
    for (int i = 1; i < f->np; i++) {                          /* stretched too far, a line tears (Tim) */
        if (d->pt[i].first) continue;
        const int l = fl_len(f, i), r = f->rest[i], k = 896 + (int)(((uint32_t)i * 2654435761u ^ f->seed) >> 24) * 3 / 2;   /* x 256 */
        if (l > r * k / 256 && l > r + FL_TEAR) { d->pt[i].first = 1; moved = 1; }
    }
    if (!moving && !ax && !ay) {                               /* settled: points torn off alone (nothing to draw) go */
        int k = 0;
        for (int i = 0; i < d->npt; i++) if (!(d->pt[i].first && (i + 1 == d->npt || d->pt[i + 1].first))) d->pt[k++] = d->pt[i];
        if (k != d->npt) { d->npt = (uint16_t)k; moved = 1; }
        f->on = 0;
    }
    if (moved) { s->changed = 1; s->tl_np = 0xFFFF; }
    return moved;
}
/* speed: 4.74 units a second a degree past the dead zone, plus 0.0987 a degree squared (at SLICK 5: across the screen
 * in about 8 s at 10 degrees, 2 s at 25), times 2^((slick - 5) / 2), at most 400 units a second. Tim picked SLICK 4 on
 * the OP-1 (0.32): about 11 s across at 10 degrees, 3 s at 25 */
int sk_tilt_v(int m, int slick)
{
    static const uint16_t mul[SK_SLICKS] = { 64, 91, 128, 181, 256, 362, 512, 724, 1024 };   /* x 1/256 */
    if (m <= SK_TILT_DEAD) return 0;
    int c = m - SK_TILT_DEAD; if (c > 16384) c = 16384;
    int v = c * 4242 / 1000 + c * c / 3236;
    v = v * mul[clampi(slick, 1, SK_SLICKS) - 1] / 256;
    return v > 400 * 256 ? 400 * 256 : v;
}
void sk_tilt_vel(int tx, int ty, int slick, int32_t *vx, int32_t *vy)
{
    tx = clampi(tx, -32767, 32767); ty = clampi(ty, -32767, 32767);
    int m = isqrt((uint32_t)(tx * tx) + (uint32_t)(ty * ty));
    int v = sk_tilt_v(m, slick);
    if (!v) { *vx = *vy = 0; return; }
    int rx = tx * 4096 / m, ry = ty * 4096 / m;               /* the way it tilts, Q12 */
    *vx = (v * rx / 4096) * 16 / 19;                          /* a column is 304 / 256 = 19 / 16 units */
    *vy = (v * ry / 4096) * 3;                                /* a height is 80 / 240 units */
}
void sk_tilt_step(int tx, int ty, int slick, int dt, int32_t *fx, int32_t *fy)
{
    int32_t vx, vy; sk_tilt_vel(tx, ty, slick, &vx, &vy);
    dt = clampi(dt, 0, 500);
    *fx += vx * dt / 10000; *fy += vy * dt / 10000;
}
void sk_ball_step(sk_ball *b, int tx, int ty, int slick, int edge, int dt)
{
    static const int32_t lim[2] = { SK_COLS * 256 - 1, SK_YMAX * 256 + 255 };
    static const int32_t vmin[2] = { 2156, 7680 };            /* 10 units a second, as columns and heights: slower, it rests */
    int32_t u[2]; sk_tilt_vel(tx, ty, slick, &u[0], &u[1]);
    dt = clampi(dt, 0, 500);
    for (int a = 0; a < 2; a++) {
        if (b->rest[a]) {                                     /* lying against an edge */
            if (!u[a] || (u[a] > 0) == (b->rest[a] > 0)) continue;   /* still pressed there (or level): it stays */
            b->rest[a] = 0;                                   /* tilted away: off it goes */
        }
        if (b->bnc[a]) {                                      /* in the air: the tilt pulls it like gravity */
            if (u[a]) {
                b->w[a] += u[a] * dt / SK_BOING_TAU;
                if ((u[a] > 0) == (b->w[a] > 0) && absi(b->w[a]) >= absi(u[a])) b->bnc[a] = 0;   /* the tilt's own speed again */
            } else {                                          /* level: it slows down */
                b->w[a] -= b->w[a] * dt / SK_BOING_TAU;
                if (absi(b->w[a]) < vmin[a]) b->bnc[a] = 0;
            }
        }
        const int32_t v = b->bnc[a] ? b->w[a] : u[a];
        b->f[a] += v * dt / 10000;
        if (edge == SK_EDGE_ROLL) continue;
        const int side = b->f[a] < 0 ? -1 : b->f[a] > lim[a] ? 1 : 0;
        if (!side) continue;
        const int32_t at = side < 0 ? 0 : lim[a];
        if (edge == SK_EDGE_BOING && absi(v) * SK_BOING_E / 10 >= vmin[a]) {   /* boing */
            b->f[a] = clampi(2 * at - b->f[a], 0, lim[a]);
            b->w[a] = -v * SK_BOING_E / 10; b->bnc[a] = 1;
        } else {                                              /* STOP, or too slow to bounce: it rests there */
            b->f[a] = at; b->w[a] = 0; b->bnc[a] = 0;
            if (edge == SK_EDGE_BOING) b->rest[a] = (int8_t)side;
        }
    }
}
int sk_tilt_path(sk_state *s, int32_t *fx, int32_t *fy, int32_t px, int32_t py, int move)
{
    const int32_t W = SK_COLS * 256, H = (SK_YMAX + 1) * 256;
    for (int guard = 0; guard < 4 && (*fx < 0 || *fx >= W || *fy < 0 || *fy >= H); guard++) {
        const int32_t dx = *fx - px, dy = *fy - py;
        int32_t tx = 4097, ty = 4097;                         /* where along the step it meets each edge, 1/4096 */
        if (*fx >= W && dx > 0) tx = (W - 1 - px) * 4096 / dx; else if (*fx < 0 && dx < 0) tx = px * 4096 / -dx;
        if (*fy >= H && dy > 0) ty = (H - 1 - py) * 4096 / dy; else if (*fy < 0 && dy < 0) ty = py * 4096 / -dy;
        const int xs = tx <= ty, t = clampi(xs ? tx : ty, 0, 4096);
        int32_t ex = px + dx * t / 4096, ey = py + dy * t / 4096;
        if (xs) ex = *fx >= W ? W - 1 : 0; else ey = *fy >= H ? H - 1 : 0;
        if (!sk_tilt_to(s, ex, ey, move)) return 0;          /* to the edge */
        if (xs) { int32_t k = *fx >= W ? -W : W; *fx += k; ex = k < 0 ? 0 : W - 1; }   /* round to the other side */
        else { int32_t k = *fy >= H ? -H : H; *fy += k; ey = k < 0 ? 0 : H - 1; }
        sk_tilt_to(s, ex, ey, 1);                             /* the pen lifts there */
        px = ex; py = ey;
    }
    *fx = clampi(*fx, 0, W - 1); *fy = clampi(*fy, 0, H - 1);
    return sk_tilt_to(s, *fx, *fy, move);
}
void sk_key_x(sk_state *s, int key)
{
    if ((unsigned)key > 23) return;
    s->d.cx = (uint8_t)(key < 16 ? key * (SK_COLS / 16) : (key - 16) * (SK_COLS / 8));
    s->pen = 0; s->changed = 1;
}
void sk_key_y(sk_state *s, int key)
{
    if ((unsigned)key > 23) return;
    s->d.cy = (uint8_t)(key * SK_YMAX / SK_FREE_SPAN);
    s->pen = 0; s->changed = 1;
}

/* ---- playing ---- */
static void voice_off(sk_voice *v) { if (v->id >= 0) sk_note_off(v->id); v->id = -1; v->note = -1; v->trk = -1; }
void sk_release(sk_state *s) { for (int i = 0; i < SK_VOICES; i++) voice_off(&s->v[i]); }
void sk_play(sk_state *s, int on)
{
    if (on && !s->playing) { s->pos = 0; s->muted = 0; }
    if (!on) sk_release(s);
    s->playing = (uint8_t)(on != 0);
}
/* forward, backward, or ping-pong (there and back, one loop each way) */
int sk_play_x(const sk_draw *d, uint32_t pos)
{
    uint32_t L = (uint32_t)sk_len(d), t;
    if (d->dir == SK_PING) { t = pos % (2 * L); if (t >= L) t = 2 * L - 1 - t; }
    else t = pos % L;
    int x = (int)(t * SK_COLS / L);
    return d->dir == SK_BWD ? SK_COLS - 1 - x : x;
}
void sk_key_play(sk_state *s, int key)
{
    if ((unsigned)key > 23) return;
    sk_draw *d = &s->d;
    uint8_t deg[12]; int n = degrees(d, deg), rel = key - sk_root_key(d), o = floordiv(rel, 12), r = rel - 12 * o, j = 0;
    for (int i = 0; i < n; i++) if (deg[i] <= r) j = i;        /* a key off the scale: the scale note below it */
    d->tr_deg = (int8_t)(o * n + j); d->tr_semi = (int8_t)(12 * o + deg[j]);
    if (!s->keys && !s->playing) { s->pos = 0; s->muted = 0; }   /* the first key starts from the top */
    s->keys |= 1u << key; s->last_key = (int8_t)key; s->keyplay = 1;
}
void sk_key_release(sk_state *s, int key)
{
    if ((unsigned)key > 23) return;
    s->keys &= ~(1u << key);
    if (s->keys) return;                                         /* other keys still down: keep their transposition */
    s->keyplay = 0;
    if (!s->playing) sk_release(s);
}
void sk_restart(sk_state *s) { sk_release(s); s->pos = 0; s->muted = 0; s->playing = 1; }

/* One tick. Every track that has a line here wants a note; up to 6 sound. When a 7th starts, the oldest note stops,
 * but never the highest or lowest; a cut track stays silent until its next gap. A new note only when the pitch
 * changes: at 100 % time and pitch the old note ends first (a fresh attack); below that the new one starts first
 * (legato, so a synth with glide slides). */
void sk_tick(sk_state *s, int mode)
{
    if (!s->playing && !s->keyplay) return;
    const sk_draw *d = &s->d;
    const sk_tracks *t = sk_front(s);
    int x = sk_play_x(d, s->pos), st = x * t->steps / SK_COLS;
    int want[SK_MAX_TRACKS], hi = -1, lo = -1;
    for (int k = 0; k < SK_MAX_TRACKS; k++) want[k] = -1;
    int q8[SK_MAX_TRACKS], ga = sk_glide_q8(d, 0);
    sk_qz z;
    qz_of(d, &z);                                        /* the scale's rows and degrees once a tick, not per line */
    for (int k = 0; k < t->n; k++) {
        q8[k] = pitch_in(d, t, &z, k, x);
        int p = q8[k] < 0 ? -1 : (q8[k] + 128) >> 8;
        if (p < 0) { s->muted &= (uint16_t)~(1u << k); continue; }
        if (s->muted & (1u << k)) continue;
        want[k] = p;
        if (hi < 0 || p > want[hi]) hi = k;
        if (lo < 0 || p < want[lo]) lo = k;
    }
    for (int i = 0; i < SK_VOICES; i++) {                 /* notes whose track went quiet end */
        sk_voice *v = &s->v[i];
        if (v->trk >= 0 && (v->trk >= t->n || want[v->trk] < 0)) voice_off(v);
    }
    for (int k = 0; k < t->n; k++) {
        if (want[k] < 0) continue;
        int p = want[k];
        sk_voice *v = 0;
        for (int i = 0; i < SK_VOICES; i++) if (s->v[i].trk == k) v = &s->v[i];
        if (!v) {
            for (int i = 0; i < SK_VOICES && !v; i++) if (s->v[i].trk < 0) v = &s->v[i];
            if (!v) {                                     /* steal the oldest that isn't the top or bottom line */
                for (int i = 0; i < SK_VOICES; i++) {
                    sk_voice *c = &s->v[i];
                    if (c->trk == hi || c->trk == lo) continue;
                    if (!v || c->born < v->born) v = c;
                }
                if (!v) { s->muted |= (uint16_t)(1u << k); continue; }
                s->muted |= (uint16_t)(1u << v->trk);
                voice_off(v);
            }
            v->trk = (int8_t)k; v->born = s->pos; v->step = (int16_t)st; v->glide = q8[k];
            v->id = sk_note_on(mode, p, SK_VEL); v->note = (int16_t)p;
            continue;
        }
        /* glide toward the target; the note played is the glide rounded, so a slow glide steps through the
         * semitones between (the SDK has no pitch bend for sequencers) */
        v->glide += (int32_t)(q8[k] - v->glide) * ga >> 8;
        if (ga >= 256) v->glide = q8[k];
        p = (int)((v->glide + 128) >> 8);
        if (p != v->note) {
            if (d->amt_t >= 100 && d->amt_p >= 100) { if (v->id >= 0) sk_note_off(v->id); v->id = sk_note_on(mode, p, SK_VEL); }
            else { int old = v->id; v->id = sk_note_on(mode, p, SK_VEL); if (old >= 0) sk_note_off(old); }
            v->note = (int16_t)p;
        }
        v->step = (int16_t)st;
    }
    s->pos++;
}

/* ---- saving: version 3 ---- */
/* saved as numbers of at most 4 digits (the firmware's text rows keep no more): a header of 16, then two per point,
 * first * 2000 + x + 512 and y */
int sk_serialize(const sk_draw *d, int *v, int cap)
{
    if (cap < 16 + 2 * d->npt) return 0;
    int k = 0;
    v[k++] = 4;
    v[k++] = d->speed; v[k++] = d->dir; v[k++] = d->div; v[k++] = d->bars; v[k++] = d->scale; v[k++] = d->oct;
    v[k++] = d->root - SK_ROOT_MIN; v[k++] = d->amt_t; v[k++] = d->amt_p; v[k++] = d->off; v[k++] = d->cx; v[k++] = d->cy;
    v[k++] = d->npt;
    v[k++] = d->slick;                                   /* 0.33; saved before then: 0, read as the default */
    v[k++] = d->edge + 1;                                /* 0.33, 1 .. 3; before: 0, read as STOP */
    while (k < 16) v[k++] = 0;
    for (int i = 0; i < d->npt; i++) { v[k++] = (d->pt[i].first ? 2000 : 0) + d->pt[i].x + 512; v[k++] = d->pt[i].y; }
    return k;
}
int sk_parse(sk_draw *d, const int *v, int n)
{
    if (n < 16 || (v[0] != 3 && v[0] != 4) || v[13] < 0 || v[13] > SK_MAX_PTS || n != 16 + 2 * v[13]) return 0;
    for (int i = 0; i < 16; i++) if (v[i] < 0) return 0;
    if (v[1] >= SK_SPEEDS || v[2] >= SK_DIRS || v[3] >= SK_DIVS || v[4] >= SK_BARS || v[5] >= SK_SCALES || v[6] < 1 || v[6] > 4 ||
        v[7] > (v[0] == 3 ? 11 : SK_ROOT_MAX - SK_ROOT_MIN) || v[8] > 100 || v[9] > 100 || v[10] >= SK_COLS || v[11] >= SK_COLS || v[12] > SK_YMAX)
        return 0;
    for (int i = 0; i < v[13]; i++) {
        int a = v[16 + 2 * i], y = v[17 + 2 * i], first = a >= 2000, x = a - (first ? 2000 : 0) - 512;
        if (a < 0 || a >= 4000 || y < 0 || y > SK_YMAX || x < -SK_COLS || x > 2 * SK_COLS) return 0;
        if (i == 0 && !first) return 0;
    }
    d->speed = (uint8_t)v[1]; d->dir = (uint8_t)v[2]; d->div = (uint8_t)v[3]; d->bars = (uint8_t)v[4]; d->scale = (uint8_t)v[5];
    d->oct = (uint8_t)v[6]; d->root = (int8_t)(v[0] == 3 ? v[7] : v[7] + SK_ROOT_MIN);   /* version 3: C .. B, no octave */ d->amt_t = (uint8_t)v[8]; d->amt_p = (uint8_t)v[9];
    d->off = (uint8_t)v[10]; d->cx = (uint8_t)v[11]; d->cy = (uint8_t)v[12]; d->npt = (uint16_t)v[13];
    d->slick = (uint8_t)(v[14] >= 1 && v[14] <= SK_SLICKS ? v[14] : SK_SLICK_DEFAULT);
    d->edge = (uint8_t)(v[15] >= 1 && v[15] <= SK_EDGES ? v[15] - 1 : SK_EDGE_STOP);
    for (int i = 0; i < d->npt; i++) {
        int a = v[16 + 2 * i], first = a >= 2000;
        d->pt[i].first = (uint8_t)first; d->pt[i].x = (int16_t)(a - (first ? 2000 : 0) - 512); d->pt[i].y = (uint8_t)v[17 + 2 * i];
    }
    return 1;
}
