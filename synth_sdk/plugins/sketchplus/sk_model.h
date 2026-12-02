/* SKETCH+ model: a free-form drawn sequencer (after the OP-1's stock Sketch) with any number of independent lines and
 * a non-destructive quantizer.
 * The drawing is a list of lines (each a run of points in the order drawn). What plays is worked out from it as
 * tracks: wherever a line crosses a column is a note, and a line that runs back over itself gives a second track
 * there. Time and pitch quantizing, their amounts and the x offset apply when tracks are read, so turning them back
 * restores the drawing exactly. Up to 6 notes sound at once.
 * Integers only. Threads: encoder / key handlers edit the drawing and settings, then sk_build fills the spare track
 * table and the caller swaps it in with interrupts off (sk_swap); sk_tick runs in the player tick (96 a beat).
 * Copyright (C) 2026 the Sketch+ authors. GPL-3.0-or-later with the OP-1 firmware permission (see LICENSE and NOTICE). */
#ifndef SK_MODEL_H
#define SK_MODEL_H
#include <stdint.h>

#define SK_COLS 256                   /* drawing width in columns (1 screen unit each) */
#define SK_YMAX 240                   /* heights 0 (bottom) .. SK_YMAX (top) */
#define SK_EMPTY 255
#define SK_TPB 96                     /* player ticks a beat */
#define SK_BAR (4 * SK_TPB)
#define SK_FREE_SPAN 36               /* unquantized: the drawing spans 3 octaves (ASSUMED: match stock Sketch) */
#define SK_VEL 100
#define SK_MAX_PTS 512                /* points in all lines together */
#define SK_MAX_TRACKS 16
#define SK_MAX_RANK 4                 /* crossings of one line in one column that play */
#define SK_VOICES 6                   /* the SDK's synth voice limit */
#define SK_ER_X 4                     /* eraser half-size: 8 columns ... */
#define SK_ER_Y 11                    /* ... by 8 screen units of the 90-unit-tall drawing (240 heights) */
#define SK_DX 2                       /* columns per detent */
#define SK_DY 4                       /* heights per detent */
#define SK_WORDS (16 + 2 * SK_MAX_PTS)    /* saved numbers at most (each 0..9999) */
#define SK_TL 32                      /* tilt drawing: path samples kept for the straightness test */
#define SK_TL_TOL 19                  /* ... a line stays one segment while the path keeps within 0.4 screen units
                                       * of the straight line from where it began (in 1/48 units: a column is 57, a
                                       * height 16) */
#define SK_TILT_DEAD 857              /* tilt: no movement below 3 degrees (16384 sin 3) */
#define SK_SLICKS 9                   /* SLICK (0.33, Tim): how fast tilting moves the cursor, 1 .. 9 ("the slicker a
                                       * surface, the quicker things slide"); each step about 1.4 x */
#define SK_SLICK_DEFAULT 4            /* Tim's pick on the OP-1 */
enum { SK_EDGE_BOING, SK_EDGE_STOP, SK_EDGE_ROLL, SK_EDGES };   /* EDGE (0.33, Tim): what tilt does at the canvas's edge */
#define SK_BOING_E 7                  /* BOING: a bounce leaves at 7 / 10 of the speed it hit with (Tim: bigger boing) */
#define SK_BOING_TAU 10000            /* ... and the tilt pulls it back like gravity, as to full speed in 1 s (1/10000 s) */

enum { SK_PAGE_DRAW, SK_PAGE_QUANT };
enum { SK_FWD, SK_BWD, SK_PING, SK_DIRS };
#define SK_SPEEDS 7                   /* /4 /2 x1 x2 x4 x8 x16 */
#define SK_DIVS 6                     /* 1/4 1/8 1/8T 1/16 1/16T 1/32 */
#define SK_BARS 3                     /* 1 2 4 */
#define SK_SCALES 11                  /* 0 CHROM .. 9 WHOLE (as saved), 10 INT: the OP-1's own key and scale (0.34) */
#define SK_SCALE_INT 10

typedef struct { int16_t x; uint8_t y; uint8_t first; } sk_pt;   /* x as drawn minus the offset then; first: a line starts */

typedef struct {
    sk_pt pt[SK_MAX_PTS];
    uint16_t npt;
    uint8_t speed, div, bars, scale, oct, amt_t, amt_p, off, cx, cy, dir;   /* dir: SK_FWD / SK_BWD / SK_PING */
    uint8_t slick;                    /* tilt's SLICK 1 .. SK_SLICKS (0.33): one value, kept the same in both modes */
    uint8_t edge;                     /* tilt's EDGE, SK_EDGE_BOING .. SK_EDGE_ROLL (0.33): the same in both modes */
    int8_t root;                     /* semitones from C, SK_ROOT_MIN .. SK_ROOT_MAX: C-4 .. B+4 */
    int8_t tr_deg, tr_semi;           /* live transposition from a held key (not saved): scale steps / semitones */
} sk_draw;                            /* everything that is saved */

typedef struct {
    uint8_t n, steps;
    uint8_t line[SK_MAX_TRACKS], rank[SK_MAX_TRACKS];   /* which line and which crossing */
    uint8_t view[SK_MAX_TRACKS][SK_COLS];               /* height per screen column (offset applied), SK_EMPTY none */
    uint8_t step[SK_MAX_TRACKS][128];                   /* the mean height per time step, SK_EMPTY none */
} sk_tracks;

typedef struct { int8_t trk; int id; int16_t note; int16_t step; uint32_t born; int32_t glide; } sk_voice;   /* glide: pitch in 1/256 semitone */

typedef struct {
    sk_draw d;
    sk_tracks tk[2];
    volatile uint8_t front;           /* the table the tick and screen read */
    uint8_t page, playing, changed, pen;   /* pen: the next drawing continues the last line */
    uint8_t erase;                    /* green / white erase instead of draw (a quick push of either flips it) */
    uint8_t keyplay;                  /* playing because keys are held (off the Sketch+ page) */
    uint32_t keys;                    /* keys held for that, bit per key 0..23 */
    int8_t last_key;
    uint32_t pos;                     /* ticks since this part started */
    sk_voice v[SK_VOICES];
    uint16_t muted;                   /* tracks cut by voice stealing, silent until their next gap */
    uint16_t egg_from, egg_to;        /* the corner egg's points, last time it drew (0.27) */
    uint8_t egg;                      /* it just drew: sketchplus.c draws it in, then clears this */
    uint8_t tilt;                     /* tilt mode (0.30, Tim): tilting the OP-1 moves the cursor (white's push flips it) */
    uint8_t tl_n;                     /* tilt drawing: path samples since the last fixed point (sk_tilt_to) */
    uint16_t tl_np;                   /* ... valid while the drawing still has this many points */
    int16_t tl_x[SK_TL], tl_y[SK_TL];  /* ... where the cursor really was (1/48 screen units, as the points: x - offset) */
    int16_t tl_lx, tl_ly, tl_ax, tl_ay;   /* ... where it is now, and where this segment really began */
} sk_state;

/* callbacks: the player (sketchplus.c) or a test */
int sk_note_on(int mode, int pitch, int vel);     /* pitch: semitones above key 1 -> id, -1 not played */
void sk_note_off(int id);

void sk_init(sk_state *s);
static inline const sk_tracks *sk_front(const sk_state *s) { return &s->tk[s->front & 1]; }
void sk_build(sk_state *s);                        /* fill the spare table from the drawing (editing thread) */
void sk_swap(sk_state *s);                         /* make it current (interrupts off) */

int sk_steps(const sk_draw *d);
int sk_rows(const sk_draw *d, uint8_t *semis);     /* scale rows over the octave span (semitones above the root) */
int sk_len(const sk_draw *d);                      /* the loop in ticks */
#define SK_ROOT_MIN (-48)
#define SK_ROOT_MAX 59
int sk_root_base(const sk_draw *d);                /* semitones above key 1 of the quantized bottom (the root, with its octave) */
int sk_root_key(const sk_draw *d);                 /* the lowest key with the root's note: plays the drawing untransposed */
char *sk_root_name(const sk_draw *d, char *out);   /* "C", "C+1", "A#-2" */
void sk_key_root(sk_state *s, int key, int octave); /* a key sets the root and its octave (the OP-1 octave counts) */
int sk_lines(const sk_draw *d);
/* INT (0.34, Tim): the OP-1's own key and scale, as hundekraft's Scale (or else Chord) sets them; the player keeps it up
 * to date (sketchplus.c, from op1_harmony_context). valid 0: neither is on, and INT plays every note from Sketch+'s
 * own root. sk_follows: INT is following a key now (ROOT shows it, dimmed, and can't change) */
void sk_set_harmony(int valid, int root, int mask);
int sk_follows(const sk_draw *d);
int sk_time(const sk_draw *d, const sk_tracks *t, int k, int x);    /* height after time quantizing, or -1 */
int sk_show(const sk_draw *d, const sk_tracks *t, int k, int x);    /* height as drawn on screen, or -1 */
int sk_pitch(const sk_draw *d, const sk_tracks *t, int k, int x);   /* note to play (semitones above key 1), or -1 */
int sk_pitch_q8(const sk_draw *d, const sk_tracks *t, int k, int x);/* the same in 1/256 semitone, unrounded, or -1 */
int sk_glide_q8(const sk_draw *d, int per);        /* one-pole slew step (1/256) for one tick (per 0) or one column (per 1) */
int sk_shown(const sk_draw *d, const sk_tracks *t, int k, uint8_t *out);  /* the track as drawn, glide applied; 255 none */

/* drawing (screen columns and heights; pen up after a move) */
int sk_draw_to(sk_state *s, int x, int y);         /* 0 when out of room */
void sk_erase_at(sk_state *s, int x, int y);
void sk_clear(sk_state *s);
void sk_quant_defaults(sk_draw *d);
void sk_shake(sk_state *s);                  /* clear the lines, reset the QUANTIZE page, cursor to far left, halfway up */
/* shake the liquid (0.35, Tim: like drawing on a dish of thick liquid and shaking it): the drawing rides a slow,
 * viscous flow that the OP-1's movement pushes, the middle more than by the walls (the canvas's edges, which stop it),
 * unevenly, so it warps smoothly rather than sliding as a whole; it's thick and stays where it's pushed (0.36: nothing
 * pulls it back, so shaking shapes it). When it starts, long strokes get points along them, so they curve. Stretched too far, a line
 * tears there (Tim: the drawing can break apart), and its pieces drift apart. */
#define SK_FX 33                                 /* the flow's grid: every 8 columns ... */
#define SK_FY 9                                  /* ... and every 30 heights, walls included */
typedef struct {
    int32_t u[SK_FY][SK_FX], v[SK_FY][SK_FX];    /* the flow, 1/256 screen units a frame (x right, y up) */
    int32_t px[SK_MAX_PTS], py[SK_MAX_PTS];      /* each point where it has been carried: 1/256 column, 1/256 height */
    uint16_t rest[SK_MAX_PTS];                   /* the segment ending at each point, as long as it was (1/48 units) */
    int32_t gx, gy;                              /* the pour: gravity along the dish, eased in and out (1/16384 g) */
    uint16_t np; uint8_t on;                     /* on: flowing (np points carried) */
    uint32_t seed, t;                            /* the unevenness, new each time it starts, and its drift */
} sk_fluid;
void sk_fluid_reset(sk_fluid *f);                /* still, at once (tilt mode, a clear, the other mode) */
/* one frame: (ax, ay) the push, screen axes (x right, y up), 1/16384 g; (gx, gy) gravity along the dish, downhill, while
 * it's shaken (Tim: a tilted shake pours the drawing that way, like gravity on the liquid; it doesn't slosh back);
 * all 0 to let it coast and settle. If the drawing changed since the last frame it carries what's there now. 1 when
 * anything moved */
int sk_fluid_step(sk_fluid *f, sk_state *s, int ax, int ay, int gx, int gy);
void sk_quant_snap(sk_state *s, int knob);   /* Quantize Page push, white TIME / orange PITCH: to 100, or from 100 to 0 (0.39) */
void sk_default(sk_state *s);                /* the drawing a new install opens on: Tim's SKETCH+ and a pencil (0.27) */
int sk_egg(sk_state *s, int corner);         /* erased into a corner (0 top left, 1 top right, 2 bottom left, 3 bottom right): its drawing replaces this one */
/* tilt (0.30, Tim). sk_tilt_to: the cursor goes to x, y (any column and height). Drawing, the line stays one straight
 * segment while the path keeps within SK_TL_TOL (0.4 units) of it, so tilted lines are smooth and cost few points; erasing, it
 * erases along the way (a corner still brings its egg); move (Shift): the pen lifts and nothing is drawn or erased.
 * 0 when out of points (the cursor stays). sk_tilt_step: tilt from level (accelerometer counts, 16384 = 1 g; x right,
 * y away from you) to cursor movement over dt (1/10000 s) at a SLICK 1 .. SK_SLICKS, added to *fx, *fy (1/256
 * column, 1/256 height): nothing within SK_TILT_DEAD, then faster the more it tilts (a marble rolls downhill). */
int sk_tilt_to(sk_state *s, int32_t fx, int32_t fy, int move);   /* fx, fy: 1/256 column / height, + 128 the middle */
void sk_tilt_step(int tx, int ty, int slick, int dt, int32_t *fx, int32_t *fy);
int sk_tilt_v(int m, int slick);                 /* the speed at tilt m (counts): 1/256 screen units a second */
void sk_tilt_vel(int tx, int ty, int slick, int32_t *vx, int32_t *vy);   /* the same as 1/256 columns, heights a second */
/* the cursor as a ball (0.33): f its place (1/256 column, height; + 128 the middle), w its speed while bouncing,
 * rest the edge it lies against (BOING: it stays while the tilt still presses it there) */
typedef struct { int32_t f[2], w[2]; uint8_t bnc[2]; int8_t rest[2]; } sk_ball;
/* one step of dt (1/10000 s): STOP holds it at the edge; BOING bounces it back, the tilt pulling like gravity, each
 * bounce smaller until it rests (never faster than the tilt itself goes); ROLL leaves it past the edge for
 * sk_tilt_path to bring round */
void sk_ball_step(sk_ball *b, int tx, int ty, int slick, int edge, int dt);
/* draw (erase, or with move only move) from where the cursor is to *fx, *fy; past an edge (ROLL) the line goes to the
 * edge, lifts and goes on from the other side, and *fx, *fy come back round. px, py: where the last step began. 0 when
 * out of points */
int sk_tilt_path(sk_state *s, int32_t *fx, int32_t *fy, int32_t px, int32_t py, int move);

/* controls: knob 0..3 blue green white orange, detents +-n. Return 1 when the tracks need rebuilding. */
int sk_turn(sk_state *s, int knob, int detents, int shift);
void sk_key_x(sk_state *s, int key);               /* key 0..15: sixteenths, 16..23: eighths */
void sk_key_y(sk_state *s, int key);               /* key 0..23: that note's height */
void sk_toggle_erase(sk_state *s);
void sk_toggle_tilt(sk_state *s);
int sk_play_x(const sk_draw *d, uint32_t pos);      /* the column playing at tick pos (direction applied) */
void sk_play(sk_state *s, int on);
/* off the Sketch+ page, as stock Sketch: a key plays the sequence from the start while held, transposed in the
 * Sketch+ scale by the key's distance from the root key; releasing the last key stops it (unless hold is on) */
void sk_key_play(sk_state *s, int key);
void sk_key_release(sk_state *s, int key);
void sk_restart(sk_state *s);
void sk_release(sk_state *s);                      /* every sounding note off, play state kept */
void sk_tick(sk_state *s, int mode);

int sk_serialize(const sk_draw *d, int *v, int cap);
int sk_parse(sk_draw *d, const int *v, int n);     /* 1 ok, 0 refused (drawing left as it was) */

extern const char *const sk_speed_name[SK_SPEEDS];
extern const char *const sk_div_name[SK_DIVS];
extern const char *const sk_scale_name[SK_SCALES];
extern const char *const sk_note_name[12];
extern const char *const sk_dir_name[SK_DIRS];
extern const char *const sk_edge_name[SK_EDGES];
#endif
