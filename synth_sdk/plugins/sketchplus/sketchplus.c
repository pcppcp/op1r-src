/* SKETCH+: the stock Sketch idea (draw lines with the encoders; they play as pitch over time) with any number of
 * independent lines, an eraser, and a non-destructive quantizer with separate TIME and PITCH amounts (a sequencer type,
 * op1_feature_seq.h; modelled on QUANT).
 * DRAW page (0.24: the knobs moved, the screen in HEAVEN'S GATES' layout, Tim): green / white draw along x / y, or
 * erase (an 8 x 8 eraser) - a quick push of green flips between draw and erase (0.30: green only). A quick push of
 * white turns tilt on and off (0.30, Tim): tilting the OP-1 moves the cursor, drawing or erasing as the knobs do (with
 * Shift it only moves), and a shake doesn't clear. While tilt is on, white's turn sets SLICK (0.33, Tim's name: the
 * slicker a surface, the quicker things slide): how fast tilting moves it, 1 .. 9; green's sets EDGE: at the canvas's
 * edge it STOPs (the default), ROLLs round to the other side (right) or goes BOING (left). Both saved, one value
 * each for synth and drums. Shift: blue speed, green / white
 * move the cursor (lifting the pen, in draw or erase: the next drawing is a new line), red play direction (forward
 * at the right end; left: ping-pong, then backward). Blue, turned or quick-pushed: QUANTIZE (a quick push comes back);
 * quick push red, or turn it (right on, left off): hold. Erase into a corner of the drawing: it's replaced by that
 * corner's drawing, drawn in over half a second (Tim's corner eggs: top left SKETCH+, 0.27; 0.28: top right a hidden
 * riff, bottom left the guy, bottom right the snake).
 * QUANTIZE page: blue division, green scale, white TIME amount, red PITCH amount; Shift + blue octave span, Shift +
 * green root, Shift + white x offset, Shift + red bars.
 * Hold and the tape (0.30, Tim): STOP lets go of hold; while holding, PLAY (the tape starting, or PLAY again while it
 * plays, 0.32) starts the drawing again from its top, so it runs with the tape.
 * Shift (0.26, Tim): held, as always; a quick tap latches Sketch+'s Shift layer on and another tap lets it go. The
 * pushes ignore the latch, leaving the page lets it go, and the OP-1's own Shift shortcuts still need Shift held.
 * Hold green and press a key: the cursor jumps along x (keys 1-16 sixteenths, 17-24 eighths). Hold white and press a
 * key, or press a key alone: the cursor jumps to that note's height (3 octaves on screen).
 * Shake the OP-1 to clear the lines, reset the QUANTIZE page and put the cursor back at far left, halfway up. Up to 6 notes at once. Synth and drums each keep their own drawing and settings, saved in the table sketchplus.
 * Copyright (C) 2026 the Sketch+ authors. GPL-3.0-or-later with the OP-1 firmware permission (see LICENSE and NOTICE). */
#include "sk_kennel.h"                                  /* op1r: the kennel names it uses (sk_op1r.c) */
#include "../../op1_synth.h"
#include "../../compat/kn_screen.h"                    /* op1r: kennel's seq/seq_text.h + helpers */
#include "sk_model.h"

#ifdef OP1_HOST
sk_state bank[2];                                       /* the preview sets it up */
#else
static sk_state bank[2];
#endif
static uint8_t loaded;
static int accum[2][8];
static volatile uint8_t pushed[4], used[4], push_shift[4];   /* encoder held on our screen (KeyHandler thread) */
static uint32_t push_at[4];                              /* the cycle counter at the push */
/* a quick push: released within QUICK_CYCLES of the push, with no turn or key in between. About 250 ms at the
 * Blackfin's core clock (~400 MHz, so ~100 M cycles); a first guess to tune on the device */
#define QUICK_CYCLES 100000000u
#ifdef OP1_HOST
uint32_t host_cycles;                                    /* the tests move the clock */
static uint32_t cycles_now(void) { return host_cycles; }
#else
static uint32_t cycles_now(void) { return op1_cycles(); }
#endif

#ifdef OP1_HOST /* test/preview: R246's bank, Shift and octave as host data */
extern int32_t host_bank, host_drum_oct; extern uint8_t host_shift;
#define MODE() (host_bank == 1)
#define SHIFT() (host_shift)
#define OCTAVE(m) (host_drum_oct)
static uint32_t irq_off(void) { return 0; }
static void irq_on(uint32_t m) { (void)m; }
#else
#define MODE() (*(volatile int *)0x01DE4C40 == 1)
#define SHIFT() (*(volatile uint8_t *)0x01DD7F78)
#define OCTAVE(m) (((const int *)((m) ? 0x01DFE500 : 0x01DFE4E0))[*(volatile int *)((m) ? 0xFF8016D8 : 0xFF8016D4) & 7])
static uint32_t irq_off(void) { uint32_t m; __asm__ volatile ("cli %0;" : "=d"(m)); return m; }
static void irq_on(uint32_t m) { __asm__ volatile ("sti %0;" : : "d"(m)); }
#endif
#ifdef OP1_HOST
extern int16_t host_xyz[3];
#define XYZ host_xyz
#else
#define XYZ ((volatile int16_t *)0x01DFF338)   /* R246's accelerometer copy X, Y, Z (1 g = 16384, ~69 Hz; see keyvel) */
#endif
#define KEY_ENC0 0x3B                                    /* encoder pushes: blue green white red */
/* INT (0.34): the OP-1's own key and scale, from hundekraft's Scale or Chord (op1_feature.h; exported from 3.3.1) */
#ifdef OP1_HOST
extern int32_t host_harmony[4]; extern int host_harmony_on;
static int harmony_get(int32_t out[4]) { for (int i = 0; i < 4; i++) out[i] = host_harmony[i]; return host_harmony_on; }
#else
int op1_harmony_context(int32_t out[4]);
#define harmony_get op1_harmony_context
#endif
static void harmony(void) { int32_t h[4] = { 0, 0, 0, 0 }; const int on = harmony_get(h); sk_set_harmony(on, (int)h[0], (int)h[1]); }
#ifdef OP1_HOST
extern int host_tape;                                    /* the tests' tape: 0 stopped, 1 playing, 2 recording */
#define TAPE() (host_tape)
#else
int op1_tape_transport(void);                            /* op1_feature_tape.h: 0 stopped, 1 playing, 2 recording */
#define TAPE() (op1_tape_transport())
#endif
#define KEY_STOP 0x23
#define KEY_PLAY 0x22                                    /* as kn_seq.c's op1_seq_press_play */
#define KEY_SHIFT 0x26                                   /* as undo / naming */

/* ---- the Shift latch (0.26): a quick tap of Shift (released within QUICK_CYCLES, no other key or turn in between)
 * on the Sketch+ page turns Sketch+'s Shift layer on or off; held, Shift works as always. Our page is showing when an
 * event's screen is the one screen_update last drew on (it runs every frame while visible), within SEEN_CYCLES of a
 * frame (the screen id alone guards the cycle counter's 10.7 s wrap). An event anywhere else, or a gap in the
 * frames, lets the latch go. ---- */
#define SEEN_CYCLES 100000000u                           /* 250 ms */
#ifdef OP1_HOST
extern int32_t host_screen;
#define CUR_SCREEN() (host_screen)
#else
#define CUR_SCREEN() (*(volatile int32_t *)0x018B65C8)   /* the current screen id (op1_input.screen; as HEAVEN'S GATES) */
#endif
static volatile uint8_t latch, shift_down, shift_used, seen, away;
static volatile uint32_t shift_at, seen_at;
static volatile int32_t our_screen;
static int visible(const op1_input *in) { return seen && in->screen == our_screen && cycles_now() - seen_at < SEEN_CYCLES; }

/* ---- model callbacks: pitch = semitones above key 1 ---- */
int sk_note_on(int mode, int pitch, int vel)
{
    if (!mode) {                                          /* our own scale: Scale mode skipped */
        int note = 0x35 + pitch, top = 127 - 12 * OCTAVE(0);   /* a root octave can push past the MIDI range: fold back */
        while (note > top) note -= 12;
        while (note < 0) note += 12;
        return op1_seq_note_on_quantized(0, note, 0, vel);
    }
    if (pitch > 23) pitch = 23;
    return op1_seq_note_on(1, pitch + 0x35 + 12 * OCTAVE(1), pitch, vel);
}
void sk_note_off(int id) { op1_seq_note_off(id); }

/* ---- saved rows (table sketchplus) ---- */
#ifdef OP1_HOST                                          /* no saver in host builds */
typedef struct { const char *name; int (*ser)(int, char *, int); int (*parse)(int, const char *, int); char *sql;
                 int cap, maxlen; } sq_store_t;
extern const char *host_row[2];                          /* the tests' saved rows (0: none) */
static void sq_store_load(sq_store_t *st)
{
    for (int m = 0; m < 2; m++) if (host_row[m]) { int n = 0; while (host_row[m][n]) n++; st->parse(m, host_row[m], n); }
}
static void sq_store_dirty(sq_store_t *st) { (void)st; }
#endif
static int words[SK_WORDS];
static uint8_t saved[2];                                 /* a row loaded: not a new install (0.27) */
static int serialize(int m, char *out, int n) { return sq_join(out, n, words, sk_serialize(&bank[m].d, words, SK_WORDS)); }
static int parse(int m, const char *text, int len)
{
    int ok = sk_parse(&bank[m].d, words, sq_split(text, len, words, SK_WORDS));
    if (ok && (unsigned)m < 2) saved[m] = 1;
    return ok;
}
#define SK_TEXT_MAX (SK_WORDS * 5 + 8)                  /* up to 4 digits and a comma each */
static char sql[SK_TEXT_MAX + 64];
static sq_store_t store = { .name = "sketchplus", .ser = serialize, .parse = parse, .sql = sql, .cap = sizeof sql,
                            .maxlen = SK_TEXT_MAX + 1 };
static void initialize(void)
{
    if (loaded) return;
    sk_init(&bank[0]); sk_init(&bank[1]); loaded = 1; sq_store_load(&store);
    { const sk_draw *f = saved[0] ? &bank[0].d : &bank[1].d;   /* SLICK and EDGE: one value each for both modes (0.33) */
      uint8_t k = f->slick, e = f->edge;
      bank[0].d.slick = bank[1].d.slick = k; bank[0].d.edge = bank[1].d.edge = e; }
    for (int m = 0; m < 2; m++) {
        if (!saved[m]) sk_default(&bank[m]);             /* nothing saved yet: open on Tim's drawing (a shake clears it, and that saves) */
        sk_build(&bank[m]); sk_swap(&bank[m]);
    }
}

/* ---- controls ---- */
/* turning blue on the draw page opens QUANTIZE, like turning HOLD on; the rest of that turn is swallowed
 * (until blue rests for BLUE_REST_CYCLES), so it doesn't also move DIVISION */
#define BLUE_REST_CYCLES 60000000u                      /* about 150 ms */
static uint32_t blue_at; static uint8_t blue_swallow;
/* the corner egg (0.27, Tim): what sk_egg added draws in over EGG_CYCLES, along its lines at an even speed, as by hand;
 * it ends early if the drawing changes under it (an erase, a shake) */
#define EGG_CYCLES 200000000u                           /* half a second at 400 MHz */
static uint32_t egg_at; static uint16_t egg_from, egg_to; static volatile uint8_t egg_on; static uint8_t egg_m;
/* drawing edits come from two threads (0.30): turns (KeyHandler) and tilt or a shake (Gfx, each frame). One at a
 * time: each takes the lock first. A turn that finds it taken (it came in over a tilt edit) is queued and applied by
 * the lock's holder before it lets go, or by the next edit; tilt and a shake simply try again next frame. */
static volatile uint8_t edit_lock;
static int lock_try(void) { uint32_t im = irq_off(); int ok = !edit_lock; if (ok) edit_lock = 1; irq_on(im); return ok; }
typedef struct { int8_t m, knob, shift; int16_t d; } pend_t;
#define NPEND 16
static pend_t pend[NPEND]; static volatile uint8_t pend_w, pend_r;
static void egg_pick(int m, sk_state *s)                 /* an egg just drew: draw it in on screen */
{
    if (s->egg) { s->egg = 0; egg_m = (uint8_t)m; egg_from = s->egg_from; egg_to = s->egg_to; egg_at = cycles_now(); egg_on = 1; }
}
static void rebuild_swap(sk_state *s) { sk_build(s); uint32_t im = irq_off(); sk_swap(s); irq_on(im); }
static void apply(int m, int knob, int d, int shift)     /* holding the lock */
{
    sk_state *s = &bank[m];
    if (sk_turn(s, knob, d, shift)) rebuild_swap(s);
    egg_pick(m, s);
}
static void drain(void)                                  /* holding the lock: the queued turns, in order */
{
    while (pend_r != pend_w) { pend_t p = pend[pend_r % NPEND]; pend_r++; apply(p.m, p.knob, p.d, p.shift); }
}
static void unlock(void) { drain(); edit_lock = 0; }
static void turn(int m, int knob, int delta, int shift)
{
    harmony();                                           /* INT: ROOT may be the OP-1's */
    if ((unsigned)m > 1 || (unsigned)knob > 3) return;
    initialize();
    shift = shift || latch;                              /* turns see the latch (pushes don't) */
    if (pushed[knob]) used[knob] = 1;                    /* push + turn is not a tap */
    if (knob == 0 && blue_swallow) {
        uint32_t now = cycles_now();
        if (now - blue_at < BLUE_REST_CYCLES) { blue_at = now; accum[m][0] = accum[m][4] = 0; return; }
        blue_swallow = 0;
    }
    int *a = &accum[m][knob + (shift ? 4 : 0)]; *a += delta; int d = *a / 1024; *a -= d * 1024;
    if (!d) return;
    sk_state *s = &bank[m];
    if (knob == 0 && !shift && s->page == SK_PAGE_DRAW) {          /* blue: open QUANTIZE */
        s->page = SK_PAGE_QUANT; s->pen = 0; blue_swallow = 1; blue_at = cycles_now(); accum[m][0] = 0; return;
    }
    if (knob == 3 && !shift && s->page == SK_PAGE_DRAW) {          /* red, as the stock sequencers: right holds, left lets go */
        if ((d > 0) != (s->playing != 0)) { uint32_t im = irq_off(); sk_play(s, d > 0); irq_on(im); s->changed = 1; }
        return;
    }
    if (knob == 1 && !shift && s->page == SK_PAGE_DRAW && s->tilt) {   /* tilt on: green sets EDGE, for both modes */
        int v = s->d.edge + d; v = v < 0 ? 0 : v > SK_EDGES - 1 ? SK_EDGES - 1 : v;   /* left BOING, STOP, right ROLL */
        for (int k = 0; k < 2; k++) if (bank[k].d.edge != v) { bank[k].d.edge = (uint8_t)v; bank[k].changed = 1; }
        return;
    }
    if (knob == 2 && !shift && s->page == SK_PAGE_DRAW && s->tilt) {   /* tilt on: white sets SLICK, for both modes */
        int v = s->d.slick + d; v = v < 1 ? 1 : v > SK_SLICKS ? SK_SLICKS : v;
        for (int k = 0; k < 2; k++) if (bank[k].d.slick != v) { bank[k].d.slick = (uint8_t)v; bank[k].changed = 1; }
        return;
    }
    /* the tick reads only the track table, voices and single-byte settings, so drawing, erasing and the settings
     * change with interrupts on; the table is swapped in with them off */
    if (!lock_try()) {                                   /* a tilt edit is under way: queue it */
        if ((uint8_t)(pend_w - pend_r) < NPEND) { pend[pend_w % NPEND] = (pend_t){ (int8_t)m, (int8_t)knob, (int8_t)(shift != 0), (int16_t)d }; pend_w++; }
        return;
    }
    drain(); apply(m, knob, d, shift); unlock();
}
/* the push itself does nothing yet: a tap is a push and release with no key or turn in between (input below) */
static void press(int m, int knob, int shift)
{
    (void)m;
    if ((unsigned)knob > 3) return;
    initialize();
    pushed[knob] = 1; used[knob] = 0; push_shift[knob] = (uint8_t)(shift != 0); push_at[knob] = cycles_now();
}
/* a quick push: red holds (start / stop) on the draw page only; blue goes in and out of QUANTIZE; green flips between
 * draw and erase, white turns tilt on and off (draw page; 0.30) */
static void tap(int knob, int shift)
{
    sk_state *s = &bank[MODE()];
    (void)shift;                                         /* a push does the same with Shift held (0.35, Tim: hold Shift,
                                                          * push white for tilt, tilt to place the cursor, nothing drawn) */
    if (knob == 0) { s->page = s->page == SK_PAGE_DRAW ? SK_PAGE_QUANT : SK_PAGE_DRAW; return; }
    if (s->page != SK_PAGE_DRAW) { sk_quant_snap(s, knob); return; }   /* white TIME, orange PITCH: 0 or 100 (0.39, Tim) */
    if (knob == 3) { uint32_t im = irq_off(); sk_play(s, !s->playing); irq_on(im); s->changed = 1; return; }
    if (knob == 1) sk_toggle_erase(s);
    else sk_toggle_tilt(s);
}
/* Is the Sketch+ page showing? The core hands every key on our page to the type's key callback just before the
 * stock code calls the player's key_down; so a key_down within a few ms of that call came from our page. */
static volatile uint32_t page_key_at; static volatile uint8_t page_key_seen;
#define PAGE_KEY_CYCLES 4000000u                         /* ~10 ms */
static int page_key(int mode, int code, int pressed, int shift)
{
    (void)mode; (void)code; (void)shift;
    if (pressed) { page_key_at = cycles_now(); page_key_seen = 1; }
    return 0;                                            /* never consumed: the stock code goes on to key_down */
}
static int on_page(void)
{
    int on = page_key_seen && cycles_now() - page_key_at < PAGE_KEY_CYCLES;
    page_key_seen = 0;
    return on;
}
/* keys while the sequencer is on.
 * On the Sketch+ page: with green held, jump along x; with white held, jump to the key's height (both consumed: no
 * note). A key alone moves the cursor to its height and still plays, as stock Sketch.
 * Elsewhere, as stock Sketch: a key plays the sequence while held, transposed in the Sketch+ scale (consumed, so its
 * own note doesn't sound; up() then ends it). */
static int down(void *self, int key)
{
    (void)self;
    if ((unsigned)key > 23) return 0;
    int m = MODE(); initialize(); harmony();
    sk_state *s = &bank[m];
    const int here = on_page(), held = SHIFT() != 0;
    if (held || (latch && here)) {                       /* ROOT showing (QUANTIZE + Shift, held or latched): a key sets root and octave */
        if (s->page == SK_PAGE_QUANT && here) { sk_key_root(s, key, OCTAVE(m)); return 1; }
        if (held) return 0;                              /* Shift held elsewhere: the OP-1's own Shift + key */
    }
    if (!here) { uint32_t im = irq_off(); sk_key_play(s, key); irq_on(im); return 1; }
    int took = 0;
    if (pushed[1]) { sk_key_x(s, key); used[1] = 1; took = 1; }      /* green: the X knob */
    if (pushed[2]) { sk_key_y(s, key); used[2] = 1; took = 1; }      /* white: the Y knob */
    if (!took) sk_key_y(s, key);
    return took;
}
static int up(void *self, int key)                       /* consumed keys only */
{
    (void)self;
    if ((unsigned)key > 23) return 1;
    for (int m = 0; m < 2; m++)
        if (bank[m].keys & (1u << key)) { uint32_t im = irq_off(); sk_key_release(&bank[m], key); irq_on(im); }
    return 1;
}
static int nop(void *self) { (void)self; return 0; }
static void stop(void *self) { (void)self; for (int m = 0; m < 2; m++) { sk_release(&bank[m]); bank[m].keyplay = 0; bank[m].keys = 0; } }
static void reset(void *self) { (void)self; sk_release(&bank[MODE()]); }
static void tick(void *self, int counter)
{
    (void)self;
    harmony();                                           /* INT follows the OP-1's key as it changes */
    const int m = MODE();
    sk_state *s = &bank[m];
    sk_tick(s, m);
    int bar = sk_len(&s->d) > 0 ? (int)((s->pos ? s->pos - 1 : 0) % (uint32_t)(SK_BAR * 4)) : 0;
    op1_seq_position(m, counter, s->playing || s->keyplay ? bar : -1);
}
static const uintptr_t vt[16] = { 0, 0, 0, (uintptr_t)nop, 0, (uintptr_t)down, 0, (uintptr_t)up, 0, (uintptr_t)reset, 0,
                                  (uintptr_t)tick, 0, (uintptr_t)nop, 0, (uintptr_t)stop };
static struct { const uintptr_t *vt; uint32_t pad[7]; } player = { vt, { 0 } };
static void *get_player(void) { initialize(); return &player; }
static void midi_start(void)
{
    for (int m = 0; m < 2; m++) if (bank[m].playing) { uint32_t im = irq_off(); sk_restart(&bank[m]); irq_on(im); }
}

static int input(const op1_input *in)
{
    if (!loaded) return 0;
    const int here = visible(in);
    if (seen && !here) { latch = 0; away = 1; }          /* away from the page: the latch lets go */
    if (in->type == OP1_IN_KEY && in->code == KEY_SHIFT) {
        if (in->pressed) { shift_down = 1; shift_used = 0; shift_at = cycles_now(); }
        else if (shift_down) {
            shift_down = 0;
            if (!shift_used && cycles_now() - shift_at < QUICK_CYCLES && here) latch ^= 1;
        }
        return 0;                                        /* never consumed */
    }
    if (shift_down) shift_used = 1;                      /* Shift + anything is not a tap */
    if (in->type != OP1_IN_KEY) return 0;
    if (in->pressed && in->code == KEY_PLAY && !in->shift && TAPE())   /* PLAY again while the tape rolls: its head goes
                                                          * back, so a held part starts again from its top too (0.32,
                                                          * Tim; the tape starting is OP1_EV_TRANSPORT's, in event) */
        for (int m = 0; m < 2; m++) if (bank[m].playing) { uint32_t im = irq_off(); sk_restart(&bank[m]); irq_on(im); }
    if (in->pressed && in->code == KEY_STOP)            /* STOP: SKETCH+ stops too */
        for (int m = 0; m < 2; m++) { uint32_t im = irq_off(); sk_play(&bank[m], 0); irq_on(im); }
    if (!in->pressed && in->code >= KEY_ENC0 && in->code < KEY_ENC0 + 4) {   /* an encoder released */
        int k = in->code - KEY_ENC0;
        if (pushed[k]) { pushed[k] = 0; if (!used[k] && cycles_now() - push_at[k] < QUICK_CYCLES) tap(k, push_shift[k]); }
    }
    return 0;                                            /* never consumed: the push still reaches press() */
}
static void event(int id, int32_t arg)
{
    (void)arg;
    if (!loaded) return;
    if (id == OP1_EV_NOTES_RESET)                       /* the core dropped every note: forget ours, send nothing */
        for (int m = 0; m < 2; m++) for (int i = 0; i < SK_VOICES; i++) { bank[m].v[i].id = -1; bank[m].v[i].note = -1; bank[m].v[i].trk = -1; }
    if (id == OP1_EV_SLOT) { uint32_t im = irq_off(); sk_release(&bank[0]); irq_on(im); }
    if (id == OP1_EV_DISK) for (int m = 0; m < 2; m++) { uint32_t im = irq_off(); sk_play(&bank[m], 0); irq_on(im); }
    if (id == OP1_EV_TRANSPORT) {                        /* the tape starts (PLAY, or REC + PLAY): a held part starts
                                                          * again from its top, in step with the tape (0.30, Tim) */
        static uint8_t rolling;
        const int t = TAPE();
        if (t && !rolling)
            for (int m = 0; m < 2; m++) if (bank[m].playing) { uint32_t im = irq_off(); sk_restart(&bank[m]); irq_on(im); }
        rolling = t != 0;
    }
    if (id == OP1_EV_SERVICE) {                          /* only the main loop tells the saver */
        int changed = 0;
        for (int m = 0; m < 2; m++) if (bank[m].changed) { bank[m].changed = 0; changed = 1; }
        if (changed) sq_store_dirty(&store);
    }
}

/* ---- screen: drawn in code on an empty SVG (as QUANT). Every line is cut into pieces of at most 12 units (R246's
 * rasterizer keeps a buffer as wide as the widest line drawn). Ink x 2..318, y 3..138. ---- */
static const uint8_t white[4] = { 0xFF, 0xFF, 0xFF, 0xFF }, blue[4] = { 0x69, 0x8E, 0xFF, 0xFF },
    green[4] = { 0x00, 0xED, 0x95, 0xFF }, grey[4] = { 0x65, 0x65, 0x79, 0xFF },
    lgrey[4] = { 0xB0, 0xB0, 0xBC, 0xFF }, orange[4] = { 0xFF, 0x5B, 0x37, 0xFF },
    /* dim: 65 % of the bright colour (0.41; Tim on Heaven's Gates 0.43: the old ~40 % ones were too dark to read) */
    d_blue[4] = { 0x44, 0x5C, 0xA6, 0xFF }, d_green[4] = { 0x00, 0x9A, 0x61, 0xFF }, d_lgrey[4] = { 0x72, 0x72, 0x7A, 0xFF },
    d_orange[4] = { 0xA6, 0x3B, 0x24, 0xFF },
    /* ERASE while erasing (0.25, Tim's GIF): the letters at rest in the dim, the lit one full (0.41, Tim: the dim
     * stays consistent; 0.40's 58 % rest was darker than the new dim) */
    er_g[4] = { 0x00, 0x9A, 0x61, 0xFF }, er_g_lit[4] = { 0x00, 0xED, 0x95, 0xFF },   /* (0.30: green letters only) */
    /* the quiet layer (the panel shows dark colours brighter than they read here) */
    ghost[4] = { 0x24, 0x24, 0x2A, 0xFF }, muted_c[4] = { 0x50, 0x50, 0x58, 0xFF };
/* the grid is grey and fades with its amount: from GRID_MIN at 0 % (shown only on the quantize page) to GRID_MAX at
 * 100 %, smoothly over the whole range (as the prototype) */
#define GRID_MIN 0x0C
#define GRID_MAX 0x50
static void grid_grey(uint8_t *c, int amt)
{
    int v = GRID_MIN + (GRID_MAX - GRID_MIN) * amt / 100;
    c[0] = c[1] = (uint8_t)v; c[2] = (uint8_t)(v + v / 8); c[3] = 0xFF;   /* a touch cool, like the panel's greys */
}
#define W_LINE (OP1_Q10(3) / 2)                         /* the playing line: 1.5 units, as the prototype */
#define W_THIN OP1_Q10(1)
#define X0 8                                             /* the drawing: 256 columns over 304 px, from the text's left edge */
#define XW 304                                           /* ... to the same margin on the right (320 - 8) */
#define Y0 22
#define Y1 102                                          /* 5 units over the labels' box */
#define T_TITLE 1536
#define T_LABEL 1331
#define T_SMALL 1024
#define PIECE OP1_Q10(12)
#define XC(c) (OP1_Q10(X0) + OP1_Q10(XW) * (c) / SK_COLS)
#define YH(h) (OP1_Q10(Y1) - OP1_Q10(Y1 - Y0) * (h) / SK_YMAX)
static void seg(void *r, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t w, const uint8_t *c)
{
    int32_t dx = x1 - x0, dy = y1 - y0, ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy, len = ax > ay ? ax : ay;
    int n = (int)(len / PIECE) + 1;
    int32_t px = x0, py = y0;
    for (int k = 1; k <= n; k++) {
        int32_t qx = x0 + dx * k / n, qy = y0 + dy * k / n;
        sq_line(r, px, py, qx, qy, w, c);
        px = qx; py = qy;
    }
}
/* text in the OP-1's own font (firmware text objects, op1_synth.h): each slot keeps its place, size and colour
 * from its first use; its string is set only when it changes. The font draws lowercase codes as capitals (its
 * capitals are icons), so strings are folded to lowercase. Host builds (the preview) draw the stroke font instead. */
#define NSLOTS 41
enum { S_TITLE, S_QUANTIZE, S_QUANTIZE_D, S_LT, S_PUSH, S_ERASE, S_ERASE_LIT = S_ERASE + 5, S_ERASE_D = S_ERASE_LIT + 5,
       S_NAME0 = S_ERASE_D + 5, S_VALUE0 = S_NAME0 + 4, S_QUANT_ON = S_VALUE0 + 4, S_QUANT_OFF, S_HOLD_ON, S_HOLD_OFF,
       S_TILT, S_TILT_D, S_ROOT_DN, S_ROOT_DV, S_ERASE_SHK };
/* ERASE: a slot a letter for each of its colours (at rest, lit, dim, and red as a hard shake fills it: 0.35) */
#ifndef OP1_HOST
static uint32_t tobj[NSLOTS][OP1_TEXT_SIZE / 4];
static uint8_t tmade[NSLOTS];
static char tcache[NSLOTS][16];
static const int32_t ident[9] = { 1024, 0, 0, 0, 1024, 0, 0, 0, 1024 };
#endif
static void ntext(void *r, int slot, int32_t xq, int y, int size, int align, const char *s, const uint8_t *c)
{
    char b[16]; int n = 0;
    for (; s[n] && n < 15; n++) b[n] = (char)(s[n] >= 'A' && s[n] <= 'Z' ? s[n] + 32 : s[n]);
    b[n] = 0;
    if (!n || slot >= NSLOTS) return;
#ifdef OP1_HOST
    (void)slot;
    (void)r; host_text(xq, y, size, align, b, c);                              /* the preview logs it */
#else
    if (!tmade[slot]) { op1_text_ctor_a(tobj[slot], xq, y, size, c, align); tmade[slot] = 1; }
    int same = 1;
    for (int i = 0; i <= n; i++) if (tcache[slot][i] != b[i]) { same = 0; break; }
    if (!same) { op1_text_set(tobj[slot], b); for (int i = 0; i <= n; i++) tcache[slot][i] = b[i]; }
    op1_text_draw(tobj[slot], r, ident);
#endif
}
/* the encoders' labels in HEAVEN'S GATES' columns, on its Shift row's lines (names 113, values 128), in its box */
#define LEFT_X 8                                      /* the title starts here (HEAVEN'S GATES' window too) */
static const int16_t COL_X[4] = { 14, 99, 183, 268 };
#define ROW_Y0 113
#define ROW_Y1 128
static void label(void *r, int i, const char *name, const char *value, const uint8_t *c)
{
    ntext(r, S_NAME0 + i, OP1_Q10(COL_X[i]), ROW_Y0, 11, 0, name, c);
    if (value) ntext(r, S_VALUE0 + i, OP1_Q10(COL_X[i]), ROW_Y1, 11, 0, value, c);   /* 0: a one-line label */
}
/* the box, as HEAVEN'S GATES': 1 px lines, the corners cut 2.5 units, x 7.5 .. 312.5; 107 .. 143 round names and
 * values, 107 .. 128 round a row of names alone (the same 6 units over the capitals, 4.8 under) */
#define BOX_TOP OP1_Q10(107)
#define BOX_BOT1 OP1_Q10(128)
#define BOX_BOT2 OP1_Q10(143)
static void label_box(void *r, int32_t x0, int32_t y0, int32_t x1, int32_t y1, const uint8_t *c)
{
    const int32_t k = OP1_Q10(2.5);
    sq_linemin(r, x0 + k, y0, x1 - k, y0, 1024, c, 1); sq_linemin(r, x0 + k, y1, x1 - k, y1, 1024, c, 1);
    sq_linemin(r, x0, y0 + k, x0, y1 - k, 1024, c, 1); sq_linemin(r, x1, y0 + k, x1, y1 - k, 1024, c, 1);
    sq_rline(r, x0, y0 + k, x0 + k, y0, 1024, c); sq_rline(r, x1 - k, y0, x1, y0 + k, 1024, c);
    sq_rline(r, x1, y1 - k, x1 - k, y1, 1024, c); sq_rline(r, x0 + k, y1, x0, y1 - k, 1024, c);
}
/* QUANT and HOLD: full colour when on, dim when off. A text object keeps the colour it was made with, so each
 * state has its own slot (slot_on, then slot_on + 1 for off) */
static void lit(void *r, int i, int slot_on, int on, const char *name, const uint8_t *bright, const uint8_t *dim)
{
    ntext(r, on ? slot_on : slot_on + 1, OP1_Q10(COL_X[i]), ROW_Y0, 11, 0, name, on ? bright : dim);
}
/* while erasing, a light sweeps ERASE back and forth, E R A S E S A R, a letter every 100 ms (Tim's GIF); it starts
 * on the first E each time erasing goes on. Returns the lit letter, or -1 when not erasing. */
#define SWEEP_CYCLES 40000000u                           /* 100 ms at 400 MHz */
#ifdef OP1_HOST
extern uint8_t host_sweep;                               /* the preview picks the step */
static int sweep(int on) { return on ? (host_sweep & 7) < 5 ? (host_sweep & 7) : 8 - (host_sweep & 7) : -1; }
#else
static uint32_t sweep_at; static uint8_t sweep_n, sweep_on;
static int sweep(int on)
{
    if (!on) { sweep_on = 0; return -1; }
    uint32_t now = cycles_now();
    if (!sweep_on) { sweep_on = 1; sweep_at = now; sweep_n = 0; }
    uint32_t k = (now - sweep_at) / SWEEP_CYCLES;
    if (k) { sweep_at += k * SWEEP_CYCLES; sweep_n = (uint8_t)((sweep_n + k) & 7); }
    return sweep_n < 5 ? sweep_n : 8 - sweep_n;           /* 0 1 2 3 4 3 2 1 */
}
#endif
static char *pct(char *p, int v) { p = sq_num(p, (uint32_t)v, 1); return sq_cat(p, "%"); }
/* one piece of a line in drawing coordinates (column, height), clipped to the drawing's columns */
static void dline(void *r, int x0, int y0, int x1, int y1, int32_t w, const uint8_t *c)
{
    if ((x0 <= 0 && x1 <= 0 && x0 != x1) || (x0 >= SK_COLS && x1 >= SK_COLS)) return;   /* 0.28: no dot at the far edge */
    if (x0 != x1) {
        if (x0 > x1) { int t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; }
        if (x0 < 0) { y0 += (y1 - y0) * (0 - x0) / (x1 - x0); x0 = 0; }
        if (x1 > SK_COLS) { y1 = y0 + (y1 - y0) * (SK_COLS - x0) / (x1 - x0); x1 = SK_COLS; }
    } else if (x0 < 0 || x0 >= SK_COLS) return;
    seg(r, XC(x0), YH(y0), XC(x1), YH(y1), w, c);
}
/* a piece's length for the egg's pen, in 1/16 screen units (a column 19, a height 16/3) */
static int32_t piece(const sk_pt *a, const sk_pt *b)
{
    int32_t x = (b->x - a->x) * 19, y = (b->y - a->y) * 16 / 3;
    if (x < 0) x = -x;
    if (y < 0) y = -y;
    return x > y ? x + y * 3 / 8 : y + x * 3 / 8;
}
/* every line exactly as drawn; while the egg draws in (egg < 256), its points only as far as its pen has got */
static void lines(void *r, const sk_draw *d, int32_t w, const uint8_t *c, int egg)
{
    int32_t left = 0;
    if (egg < 256) {
        for (int i = egg_from; i + 1 < d->npt; i++) if (!d->pt[i + 1].first) left += piece(&d->pt[i], &d->pt[i + 1]);
        left = left * egg / 256;
    }
    for (int i = 0; i + 1 < d->npt; i++) {
        if (d->pt[i + 1].first) continue;
        int x0 = d->pt[i].x, y0 = d->pt[i].y, x1 = d->pt[i + 1].x, y1 = d->pt[i + 1].y;
        if (egg < 256 && i >= egg_from) {
            if (left <= 0) break;
            int32_t L = piece(&d->pt[i], &d->pt[i + 1]);
            if (L > left) { x1 = x0 + (int)((x1 - x0) * left / L); y1 = y0 + (int)((y1 - y0) * left / L); }
            left -= L;
        }
        for (int sh = -SK_COLS; sh <= SK_COLS; sh += SK_COLS) dline(r, x0 + d->off + sh, y0, x1 + d->off + sh, y1, w, c);
    }
}
static uint8_t shown[SK_COLS];
static void track(void *r, const sk_draw *d, const sk_tracks *t, int k, const uint8_t *c)   /* what one track plays */
{
    sk_shown(d, t, k, shown);
    int px = -1, py = -1;
    for (int x = 0; x < SK_COLS; x++) {
        int y = shown[x] == 255 ? -1 : shown[x];
        if (y < 0) { px = -1; continue; }
        if (px < 0) { sq_line(r, XC(x), YH(y), XC(x) + OP1_Q10(1), YH(y), W_LINE, c); px = x; py = y; continue; }
        int nx = x + 1 < SK_COLS && shown[x + 1] != 255 ? shown[x + 1] : -1;
        int flat = y == py && nx == y;
        if (flat && x - px < 12) continue;                          /* flat runs: one piece */
        if (!flat && nx >= 0 && x - px < 2) continue;               /* curves: a piece every 2 columns */
        seg(r, XC(px), YH(py), XC(x), YH(y), W_LINE, c);
        px = x; py = y;
    }
}
static void box(void *r, int32_t cx, int32_t cy, int32_t hx, int32_t hy, const uint8_t *c)
{
    seg(r, cx - hx, cy - hy, cx + hx, cy - hy, OP1_Q10(1), c); seg(r, cx + hx, cy - hy, cx + hx, cy + hy, OP1_Q10(1), c);
    seg(r, cx + hx, cy + hy, cx - hx, cy + hy, OP1_Q10(1), c); seg(r, cx - hx, cy + hy, cx - hx, cy - hy, OP1_Q10(1), c);
}
/* the chip's axes as the screen's (0.30 / 0.31, Tim: downhill): the right side down reads +X, the far edge down +Y */
#define TILT_X(g) ((int)(g)[0])
#define TILT_Y(g) ((int)(g)[1])
/* Shaking (0.35, Tim). A hard shake clears this mode's drawing, as stock Sketch, but on purpose (Tim: it should be
 * clear when a shake is an erase shake, so it's expected and never an accident): every frame with a jolt (the X + Y + Z
 * change between two frames) above SHAKE_JOLT fills the erase meter by one, ERASE in the header filling letter by letter
 * in red and the drawing fading as it goes; ERASE_FULL of them (about a second of hard shaking) clears it, and the five
 * letters stay lit while it's still shaken and a moment after. Let up and it drains, ERASE_HOLD frames on, nothing lost. A gentler shake sloshes the
 * liquid (Tim: drawing on a dish of thick liquid and shaking it): the model's sk_fluid, pushed by the OP-1's movement,
 * only while it's clearly shaken (0.37: SH_SWINGS swings back of SH_ENGAGE, close together, start it; a tilt is never
 * a shake; it stays one while it's shaken back and forth past SH_STAY, so gentler shaking then shapes it gently), and tipped up or down toward upright while shaking (TIP_OUT), the drawing pours out: erased at once;
 * the reading less its slow average (FL_SLOW frames), so holding the OP-1 tilted pushes nothing, less FL_DEAD of it; and
 * thick (the model's FL_PUSH: gentle and firm shakes differ); tilted, gravity pours it downhill while it's shaken
 * (Tim: shake it tilted toward a corner to pour and stretch it that way), the reading's slower average (FL_GRAV frames)
 * along the screen, the harder it's shaken the freer (POUR_FULL). A second without a swing (SH_HOLD) and the shake is
 * over: it coasts a moment, settles and stays. Tilt mode: none of it. First guesses, to tune on the device. */
#define SHAKE_JOLT 8000                                  /* ~0.5 g between frames (a 1 g shake: 10 on Tim's scale): just past
                                                          * a firm shake (0.36, Tim: past the useful range, shaking erases) */
#define ERASE_FULL 24                                    /* hard frames to clear, about a second's shaking: 5 letters */
#define ERASE_HOLD 8                                     /* frames before the meter drains, a frame a frame */
#define ERASE_FLASH 24                                   /* frames ERASE stays red after a clear */
/* Tim's scale (0.37): 1 to 10, 10 erasing (SHAKE_JOLT), 3 not shaking; about 0.11 g a step. A clear shake at 5 starts
 * it, and it stays a shake, shaping it, down to 3, so between 3 and 5 is how to shape it gently; under 3 for a second
 * and it's over. */
#define SH_ENGAGE 16000                                  /* a swing back of ~1 g, peak to peak (5: ~0.5 g each way): one that
                                                          * starts a shake */
#define SH_STAY 10000                                    /* ~0.6 g peak to peak (3: ~0.3 g each way): one that keeps it going.
                                                          * Peak to peak on the raw reading, each axis, so gravity and a slow
                                                          * average don't skew it (a shake's first swing would) */
#define SH_GAP 18                                        /* frames: the swing back within this (a shake of 1.7 Hz or more) */
#define SH_SWINGS 4                                      /* swings, each the other way, before it's a shake: a tilt only
                                                          * ever goes one way, so it never is (0.37, Tim: small tilts
                                                          * deformed it; only clear shakes should) */
#define SH_HOLD 60                                       /* frames (a second) without a swing past SH_STAY and the shake is
                                                          * over (0.37, Tim: 0.36 stayed shaking and kept mushing it); then
                                                          * nothing moves it, it stays as it is, till the next clear shake */
#define TIP_OUT 13100                                    /* tipped up or down toward upright while shaking or just after (the
                                                          * chip's Y past ~0.8 g, ~53 degrees) the drawing pours out, erased at
                                                          * once (0.37, Tim) ... */
#define TIP_FLAT 9000                                    /* ... with gravity through the screen under ~0.55 g, so it really is
                                                          * near upright: a hard up-down shake held flat never is. A 2-frame
                                                          * average, so a quick flick to 90 degrees and back counts (0.38) */
#define TIP_AFTER 45                                     /* frames after a shake that tipping it still pours it out */
#define FL_SLOW 16                                       /* frames: the slow average (gravity, a held tilt) */
#define FL_GRAV 32                                       /* frames: the slower one, for the pour (steady through a shake) */
#define FL_DEAD 2000                                     /* ~0.12 g: below it the thick liquid doesn't flow, so a flick moves
                                                          * it and the gentler stop after doesn't move it back (0.36; 0.37: up
                                                          * from 0.09 g, Tim: too easily moved) */
#define FL_CAP 14700                                     /* ~0.9 g: a firm shake; harder warps it no more (it erases) */
#define FL_REF 11000                                     /* past the yield, the push goes as the 1.5 power, the same as before
                                                          * at a firm ~0.8 g, so gentler shaking in a shake (3 to 5) shapes it
                                                          * more subtly (0.37, Tim) */
#define POUR_FULL 6000                                   /* shaking loosens it: the pour is full from this much shake (an
                                                          * average of the push), less below, as gently shaken thick liquid */
static int16_t last_xyz[3]; static uint8_t have_xyz; static int emeter, equiet, eflash;
static int swings, swing_gap = 999, since_shake = 999;   /* the swings so far, frames since the last one, since a shake */
static int shaking, sh_quiet = 999;                      /* in a shake, and frames since a swing past SH_STAY */
static int32_t slow_xy[2], grav_xy[2], tip_y, tip_z;     /* tip: the chip's Y and Z, 2-frame averages x 16 */
typedef struct { int8_t dir; int32_t ext; } swing_det;   /* which way an axis is going, and how far it has got */
static swing_det det_go[2], det_stay[2];                 /* X, Y: for SH_ENGAGE and for SH_STAY */
static int swung(swing_det *d, int v, int p2p)           /* 1 when v comes back from its last extreme by p2p */
{
    if (d->dir > 0) { if (v > d->ext) d->ext = v; else if (v < d->ext - p2p) { d->dir = -1; d->ext = v; return 1; } }
    else if (d->dir < 0) { if (v < d->ext) d->ext = v; else if (v > d->ext + p2p) { d->dir = 1; d->ext = v; return 1; } }
    else { d->dir = 1; d->ext = v; }
    return 0;
}
static sk_fluid fluid; static int fluid_m = -1;          /* the liquid, and the mode it's carrying */
static uint32_t sh_at;
#define SHAKE_GAP_CYCLES 100000000u                      /* 250 ms without a frame: the screen was away, start afresh */
static int root(int v) { int r = 0; for (int b = 1 << 14; b; b >>= 1) if ((r + b) * (r + b) <= v) r += b; return r; }
static int dead(int a)
{
    a = a > FL_CAP ? FL_CAP : a < -FL_CAP ? -FL_CAP : a;
    a = a > FL_DEAD ? a - FL_DEAD : a < -FL_DEAD ? a + FL_DEAD : 0;
    const int m = a < 0 ? -a : a, q = m * root(m * 1024 / FL_REF) / 32;   /* m x sqrt(m / FL_REF) */
    return a < 0 ? -q : q;
}
static int32_t shook;                                    /* how hard it's being shaken, eased (for the pour) */
static void shake(int m)
{
    int16_t c[3] = { XYZ[0], XYZ[1], XYZ[2] };
    const uint32_t now = cycles_now();
    if (have_xyz && now - sh_at > SHAKE_GAP_CYCLES) { have_xyz = 0; swings = shaking = emeter = 0; since_shake = 999; sk_fluid_reset(&fluid); }
    sh_at = now;
    if (eflash) eflash--;
    if (!have_xyz) {
        for (int i = 0; i < 3; i++) last_xyz[i] = c[i];
        slow_xy[0] = TILT_X(c) * FL_SLOW; slow_xy[1] = TILT_Y(c) * FL_SLOW;
        grav_xy[0] = TILT_X(c) * FL_GRAV; grav_xy[1] = TILT_Y(c) * FL_GRAV; tip_y = TILT_Y(c) * 16; tip_z = c[2] * 16; have_xyz = 1; return;
    }
    int j = 0;
    for (int i = 0; i < 3; i++) { const int dd = c[i] - last_xyz[i]; j += dd < 0 ? -dd : dd; last_xyz[i] = c[i]; }
    slow_xy[0] += TILT_X(c) - slow_xy[0] / FL_SLOW; slow_xy[1] += TILT_Y(c) - slow_xy[1] / FL_SLOW;
    grav_xy[0] += TILT_X(c) - grav_xy[0] / FL_GRAV; grav_xy[1] += TILT_Y(c) - grav_xy[1] / FL_GRAV;
    tip_y += (TILT_Y(c) * 16 - tip_y) / 2; tip_z += (c[2] * 16 - tip_z) / 2;
    const int hx = TILT_X(c) - slow_xy[0] / FL_SLOW, hy = TILT_Y(c) - slow_xy[1] / FL_SLOW;   /* movement, not a held tilt */
    const int ax = dead(hx), ay = dead(hy);
    shook += ((ax < 0 ? -ax : ax) + (ay < 0 ? -ay : ay) - shook) / 8;
    {   /* is it a clear shake? swings back of SH_ENGAGE, close together; then it stays one while there are swings back of
         * SH_STAY. A tilt goes one way: no swing back */
        const int gx = TILT_X(c), gy = TILT_Y(c);
        if (swing_gap < 999) swing_gap++;
        if (swung(&det_go[0], gx, SH_ENGAGE) | swung(&det_go[1], gy, SH_ENGAGE)) { swings = swing_gap <= SH_GAP ? swings + 1 : 1; swing_gap = 0; }
        if (swings && swing_gap > SH_GAP) swings = 0;
        if (swung(&det_stay[0], gx, SH_STAY) | swung(&det_stay[1], gy, SH_STAY)) sh_quiet = 0; else if (sh_quiet < 999) sh_quiet++;
        if (swings >= SH_SWINGS) shaking = 1;
        if (shaking && sh_quiet > SH_HOLD) shaking = swings = 0;   /* under 3 for a second: over (Tim) */
    }
    const int push = shaking;                            /* only a clear shake moves the liquid, or pours it (0.37, Tim) */
    if (push) since_shake = 0; else if (since_shake < 999) since_shake++;
    if (bank[m].tilt) { swings = shaking = emeter = 0; since_shake = 999; sk_fluid_reset(&fluid); return; }   /* tilt mode: no shaking (0.30, 0.35) */
    if (fluid_m != m) { sk_fluid_reset(&fluid); fluid_m = m; emeter = 0; }
    if (j > SHAKE_JOLT) {                                /* the erase meter; just cleared, ERASE stays red while it's shaken */
        equiet = 0;
        if (eflash) eflash = ERASE_FLASH; else if (emeter < ERASE_FULL) emeter++;
    } else if (emeter && ++equiet > ERASE_HOLD) emeter--;
    sk_state *s = &bank[m];
    const int tipped = since_shake <= TIP_AFTER && (tip_y > TIP_OUT * 16 || tip_y < -TIP_OUT * 16)
                       && tip_z < TIP_FLAT * 16 && tip_z > -TIP_FLAT * 16;                     /* poured out (Tim) */
    if (emeter >= ERASE_FULL || tipped) {
        if (lock_try()) {                                /* else next frame */
            emeter = swings = shaking = 0; since_shake = 999; eflash = ERASE_FLASH; sk_fluid_reset(&fluid);
            drain(); sk_shake(s); rebuild_swap(s); unlock();
        }
    } else if ((push && (ax || ay)) || fluid.on) {
        const int loose = shook < POUR_FULL ? shook : POUR_FULL;                 /* shaking loosens it */
        const int gx = push ? grav_xy[0] / FL_GRAV * loose / POUR_FULL : 0, gy = push ? grav_xy[1] / FL_GRAV * loose / POUR_FULL : 0;
        if (lock_try()) { drain(); if (sk_fluid_step(&fluid, s, push ? ax : 0, push ? ay : 0, gx, gy)) rebuild_swap(s); unlock(); }
    }
}
#ifdef OP1_HOST
int host_shaking(void) { return shaking; }               /* for the tests: in a shake now */

#endif
/* ---- tilt (0.30, Tim): with tilt on, on the draw page, tilting the OP-1 moves the cursor like a marble rolling
 * downhill; it draws or erases as the knobs do, and with Shift it only moves. Level is however the OP-1 was held when
 * tilt came on, or when the draw page or the screen came back (after TILT_GAP_CYCLES without a frame). ---- */
#define TILT_GAP_CYCLES 100000000u                       /* 250 ms */
#define CYC_DT 40000u                                    /* cycles in 1/10000 s at 400 MHz */
/* Which way: downhill (Tim, on the OP-1, 0.30 test build: the first guess ran uphill both ways). Tilting the right side
 * down reads +X on the chip and the far edge down +Y, so the cursor follows X and Y (TILT_X / TILT_Y, with shake above) */

static int32_t tz_x, tz_y, t_px, t_py; static sk_ball ball; static uint32_t t_at; static uint8_t t_level = 1, t_m, t_cx, t_cy;
static void ball_at(const sk_draw *d)                    /* the ball where the cursor is, still */
{
    sk_ball b0 = { { d->cx * 256 + 128, d->cy * 256 + 128 }, { 0, 0 }, { 0, 0 }, { 0, 0 } };
    ball = b0; t_px = ball.f[0]; t_py = ball.f[1];
}
static void tilt(int m, int sh)
{
    sk_state *s = &bank[m]; sk_draw *d = &s->d;
    const uint32_t now = cycles_now();
    const int16_t g[3] = { XYZ[0], XYZ[1], XYZ[2] };
    if (!s->tilt || s->page != SK_PAGE_DRAW) { t_level = 1; return; }
    if (t_level || m != t_m || now - t_at > TILT_GAP_CYCLES) {        /* level: here */
        tz_x = TILT_X(g); tz_y = TILT_Y(g); t_level = 0; t_m = (uint8_t)m; t_at = now;
        ball_at(d); t_cx = d->cx; t_cy = d->cy;
        return;
    }
    const int dt = (int)((now - t_at) / CYC_DT);
    if (!dt) return;
    t_at += (uint32_t)dt * CYC_DT;
    if (d->cx != t_cx || d->cy != t_cy) ball_at(d);      /* a knob or key moved it */
    sk_ball_step(&ball, TILT_X(g) - tz_x, TILT_Y(g) - tz_y, d->slick, d->edge, dt);   /* EDGE: BOING / STOP / ROLL */
    if (lock_try()) {                                    /* the lock taken: next frame */
        drain();
        int32_t fx = ball.f[0], fy = ball.f[1];
        if ((fx >> 8) == d->cx && (fy >> 8) == d->cy) sk_tilt_to(s, fx, fy, sh);   /* the same cell: where it really is */
        else if (sk_tilt_path(s, &fx, &fy, t_px, t_py, sh)) { rebuild_swap(s); ball.f[0] = fx; ball.f[1] = fy; }
        else ball_at(d);                                 /* out of points: it stays */
        t_px = ball.f[0]; t_py = ball.f[1];
        egg_pick(m, s);
        unlock();
    }
    t_cx = d->cx; t_cy = d->cy;
}
static void screen_init(void *scr) { (void)scr; }
static void screen_update(void *scr, int dt)
{
    op1_screen_draw_cached(scr, dt, 0);
    void *r = op1_raster(); int m = MODE(); initialize(); harmony();
    {   /* the Shift latch: this is our screen; back after a gap or an event elsewhere, the latch is off */
        uint32_t now = cycles_now();
        if (away || (seen && now - seen_at >= SEEN_CYCLES)) latch = 0;
        away = 0; our_screen = CUR_SCREEN(); seen_at = now; seen = 1;
    }
    shake(m); tilt(m, SHIFT() != 0 || latch);
    const sk_state *s = &bank[m]; const sk_draw *d = &s->d; const sk_tracks *t = sk_front(s);
    int sh = SHIFT() != 0 || latch, q = s->page == SK_PAGE_QUANT, steps = sk_steps(d), bars = 1 << (d->bars % SK_BARS);
    int quant = d->amt_t || d->amt_p;
    char val[24];
    /* the quantize grid, faint, brighter as the amounts go up (as the prototype): beat lines full height, other
     * steps as short ticks, scale rows as ticks at both sides (octaves longer) */
    if (q || d->amt_t) {
        static uint8_t c[4]; grid_grey(c, d->amt_t);
        int per_beat = steps / (bars * 4); if (per_beat < 1) per_beat = 1;
        for (int k = 0; k <= steps; k++) {
            int32_t x = XC(k * SK_COLS / steps);
            if (k % per_beat == 0) seg(r, x, OP1_Q10(Y0), x, OP1_Q10(Y1), W_THIN, c);
            else { sq_line(r, x, OP1_Q10(Y0), x, OP1_Q10(Y0 + 3), W_THIN, c); sq_line(r, x, OP1_Q10(Y1 - 3), x, OP1_Q10(Y1), W_THIN, c); }
        }
    }
    if (q || d->amt_p) {
        static uint8_t c[4]; grid_grey(c, d->amt_p);
        uint8_t rows[64]; int n = sk_rows(d, rows);
        for (int i = 0; i < n; i++) {
            int32_t y = YH(rows[i] * SK_YMAX / (12 * d->oct)), len = OP1_Q10(rows[i] % 12 ? 3 : 6);   /* octaves longer */
            sq_line(r, XC(0) - len, y, XC(0), y, W_THIN, c);
            sq_line(r, XC(SK_COLS), y, XC(SK_COLS) + len, y, W_THIN, c);
        }
    }
    /* the drawing: exact lines; once quantizing changes what plays, they go grey under what plays (white, or grey
     * for a line cut by the 6-note limit) */
    int egg = 256;                                       /* the egg's progress in 1/256ths: 256 drawn */
    if (egg_on) {
        uint32_t el = cycles_now() - egg_at;
        if (egg_m != m || d->npt != egg_to || el >= EGG_CYCLES) egg_on = 0;
        else egg = (int)(el / (EGG_CYCLES / 256));
    }
    uint8_t fade[4] = { 0xFF, 0xFF, 0xFF, 0xFF };        /* a hard shake fades the drawing as the meter fills (0.35) */
    for (int i = 0; i < 3; i++) fade[i] = (uint8_t)(0xFF - 0xB0 * emeter / ERASE_FULL);
    lines(r, d, quant ? W_THIN : W_LINE, quant ? ghost : fade, egg);
    if (quant) for (int k = 0; k < t->n; k++) track(r, d, t, k, (s->muted >> k) & 1 ? muted_c : fade);
    /* cursor, or the eraser on the draw page (Shift held: the cursor, as it moves without erasing) */
    int32_t cx = XC(d->cx), cy = YH(d->cy);
    if (s->erase && !sh && !q) {
        int32_t hy = YH(0) - YH(SK_ER_Y);
        box(r, cx, cy, XC(SK_ER_X) - XC(0), hy, orange);
    } else box(r, cx, cy, OP1_Q10(3), OP1_Q10(3), orange);
    /* playhead, with a dot on each sounding line */
    if (s->playing || s->keyplay) {
        int x = sk_play_x(d, s->pos ? s->pos - 1 : 0);
        seg(r, XC(x), OP1_Q10(Y0), XC(x), OP1_Q10(Y1), W_THIN, grey);
        for (int i = 0; i < SK_VOICES; i++) {
            int k = s->v[i].trk; if (k < 0 || k >= t->n) continue;
            int y = sk_show(d, t, k, x); if (y < 0) continue;
            sq_line(r, XC(x) - OP1_Q10(1), YH(y), XC(x) + OP1_Q10(1), YH(y), OP1_Q10(3), orange);
        }
    }
    /* the header, as HEAVEN'S GATES': the title in white, then what the pushes do, bright while on: QUANTIZE in blue,
     * ERASE in green (green's push, 0.30; while erasing, a light sweeps it: sweep()), TILT in white's grey (Tim's
     * mockup, 0.30: centred between ERASE and <PUSH), <PUSH in dark grey. QUANTIZE and ERASE start in the green and
     * white columns, <PUSH ends at the window's right edge (widths from the font model: quantize 60.4, erase 37.8,
     * tilt 27.0; the letters' places too) */
    ntext(r, S_TITLE, OP1_Q10(LEFT_X), 5, 12, 0, "sketch+", white);
    ntext(r, q ? S_QUANTIZE : S_QUANTIZE_D, OP1_Q10(COL_X[1]), 6, 11, 0, "quantize", q ? blue : d_blue);
    {
        static const char *const er[5] = { "e", "r", "a", "s", "e" };
        static const int32_t erx[5] = { 0, 7980, 15959, 25506, 34009 };        /* Q10 units from E */
        const int on = s->erase && !q, at = sweep(on);
        for (int i = 0; i < 5; i++) {
            const int lit = i == at, red = eflash || emeter > i * ERASE_FULL / 5;   /* a hard shake fills it (0.35) */
            if (red) { ntext(r, S_ERASE_SHK + i, OP1_Q10(COL_X[2]) + erx[i], 6, 11, 0, er[i], orange); continue; }
            ntext(r, (!on ? S_ERASE_D : lit ? S_ERASE_LIT : S_ERASE) + i, OP1_Q10(COL_X[2]) + erx[i], 6, 11, 0, er[i],
                  !on ? d_green : lit ? er_g_lit : er_g);
        }
    }
    { const int on = s->tilt && !q;
      ntext(r, on ? S_TILT : S_TILT_D, OP1_Q10(234.4), 6, 11, 0, "tilt", on ? lgrey : d_lgrey); }
    ntext(r, S_LT, OP1_Q10(275), 7, 11, 0, "<", d_lgrey);               /* a unit low: the font's sits a hair high */
    ntext(r, S_PUSH, OP1_Q10(281), 6, 11, 0, "push", d_lgrey);
    /* the four encoders */
    if (!q && !sh) {
        lit(r, 0, S_QUANT_ON, quant, "QUANT", blue, d_blue);                   /* lit while quantizing at all */
        if (s->tilt) {                                   /* tilt on: green EDGE, white SLICK */
            label(r, 1, "EDGE", sk_edge_name[d->edge % SK_EDGES], green);
            sq_num(val, d->slick, 1); label(r, 2, "SLICK", val, lgrey);
        } else { label(r, 1, s->erase ? "ERASE X" : "DRAW X", 0, green); label(r, 2, s->erase ? "ERASE Y" : "DRAW Y", 0, lgrey); }
        lit(r, 3, S_HOLD_ON, s->playing, "HOLD", orange, d_orange);
    } else if (!q) {
        label(r, 0, "SPEED", sk_speed_name[d->speed % SK_SPEEDS], blue);
        label(r, 1, "MOVE X", 0, green); label(r, 2, "MOVE Y", 0, lgrey);
        label(r, 3, "PLAY", sk_dir_name[d->dir % SK_DIRS], orange);
    } else if (!sh) {
        label(r, 0, "DIVISION", sk_div_name[d->div % SK_DIVS], blue);
        label(r, 1, "SCALE", sk_scale_name[d->scale % SK_SCALES], green);
        pct(val, d->amt_t); label(r, 2, "TIME", val, lgrey);
        pct(val, d->amt_p); label(r, 3, "PITCH", val, orange);
    } else {
        sq_num(val, d->oct, 1); label(r, 0, "OCTAVES", val, blue);
        sk_root_name(d, val);
        if (sk_follows(d)) {                             /* INT following: the OP-1's root, dimmed: it can't change here */
            ntext(r, S_ROOT_DN, OP1_Q10(COL_X[1]), ROW_Y0, 11, 0, "ROOT", d_green);
            ntext(r, S_ROOT_DV, OP1_Q10(COL_X[1]), ROW_Y1, 11, 0, val, d_green);
        } else label(r, 1, "ROOT", val, green);
        { int o = d->off * steps * 10 / SK_COLS; char *p = sq_num(val, (uint32_t)(o / 10), 1); p = sq_cat(p, ".");
          sq_num(p, (uint32_t)(o % 10), 1); }
        label(r, 2, "OFFSET", val, lgrey);
        sq_num(val, (uint32_t)bars, 1); label(r, 3, "BARS", val, orange);
    }
    label_box(r, OP1_Q10(X0) - OP1_Q10(0.5), BOX_TOP, OP1_Q10(X0 + XW) + OP1_Q10(0.5), !q && !sh && !s->tilt ? BOX_BOT1 : BOX_BOT2, lgrey);
}
const op1_screen_t SCREEN_sketchplus = { screen_init, screen_update };
static const op1_seq_type_t type = { .name = "sketchplus", .player = get_player, .svg = "sketchplus.svg",
                                     .screen = &SCREEN_sketchplus, .key = page_key, .press = press, .turn = turn,
                                     .midi_start = midi_start };
const op1_feature_t FEATURE_sketchplus = { .api = OP1_FEATURE_API, .priority = 250, .name = "sketchplus", .seq = &type,
                                           .input = input, .event = event };
