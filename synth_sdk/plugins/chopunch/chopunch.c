/* chopunch 0.25 (Chop And Punch; tapechop until 0.21): our own s6 for the OP-1's tape (NOTES.md, "s6 rev 3"). Tim's chop juggler
 * on s6, FX mode on Shift.
 *
 * s6 on the tape screen or the mixer (Tim, 0.6, the Shift latch rule): a tap (down and up within ~250 ms, nothing in
 * between) latches it on, a hold is momentary, and s6 again lets a latch go at once. Leaving the tape and mixer pages
 * lets it go too (OP1_EV_MODE). While it's on: the chop juggler. Keys 1..16 (low F .. second G#) are chops of the bar
 * under the head: bars of 4 beats counted from the beat the juggler first came on (the s6 press), so the chops
 * refresh every bar and keep their place in it (Tim, 0.4, as the OP-Z and OP-XY do). One chop key repeats its chop; several play one chop a step in the order pressed, on the
 * length's grid. The top 8: A 1/8, A# back, B 1/4, C 8T, C# up, D 4T, D# down, E latch (0.24; 16T before). The lengths latch
 * (Tim, 0.5): a tap sets one, another replaces it, the same again goes back to 1/16; letting go of s6 clears it.
 * Chop key k plays chop k mod n (n chops of the length in a bar; at 16T, 24: the keys reach the first 16). No chop
 * key: the tape plays on.
 * Shift, with s6 on, flips to FX mode (Shift latch: a tap flips and stays, a hold flips back on release). Keys F..C
 * are 20 effects, one at a time (the last pressed wins); the top 4 keys (C# D D# E) are tracks 1..4. No track key:
 * the effect is on the whole master (tape + live synth). Track keys held: the level effects (gate, trem, fade; pump)
 * work on those tracks only, through R246's own track volumes, and sway (0.14) through their pans; sway and fade run
 * per track from when its key went down (0.14). The others stay on the master.
 * The orange knob, in FX mode only (Tim, 0.9): it sets the held effect's own setting, or the last one held (0.22: the
 * newest of two). A detent is
 * a step (ring and comb: a semitone), the label shows the value, each effect keeps its setting until power off, and a
 * push of orange puts it back to its default. In the juggler (unless chops are held: 0.15, their width) or with s6
 * off, orange is the tape's or the mixer's.
 * 0.10 (Tim): No lo and No hi are one DJ filter (orange: low pass, flat in the middle, high pass); Lift and Drop are one
 * Pitch key (-12 .. +12); Crunch is a warm fuzz (orange: how hard); new 6/8 (each 16th on a triplet) in No hi's key and
 * Bounce (a dropped ball, a Throw variation) in Drop's.
 * 0.11 (Tim, on the OP-1: Crunch "too slow", and its top-end cut good at full but too much lower down): Crunch's cut
 * follows the drive; less CPU everywhere (no 64-bit multiplies a sample, Throw / 6/8 / Bounce's stores hit the cache);
 * short of CPU, an earlier effect's tail fades before the held effect is called too slow, and the label gives the cycles.
 * 0.12 (Tim: "Yes, build it", after the demos): Back (A#, held). With chops held, each step plays its chop backwards;
 * a length and no chops, each step backwards in place; alone, the bar backwards. The head reads a step ahead into a
 * ring in Throw's memory, so the step you're in plays on, the next plays it backwards, then each step its own, in phase.
 * Let go: forward when the head is back (2 blocks). Back stops Throw while it has the memory. Held on (Tim), Bounce
 * bounces back (the drop run backwards, then again) and Fade fades back up (out, out as long, back up, up as long).
 * 0.13 (Tim: "it should just rise if you let go while rising"): Bounce let go while rising rises to the top and stops.
 * 0.14 (Tim: "for sway with tracks held I'd like them to run independently"): Sway with track keys swings each track's
 * own pan, starting when its key goes down, so tracks pressed a beat apart stay a beat apart; lift one and press it
 * again and it starts over. Fade on tracks the same (Tim: "I'd do the same with fade"): each track its own fade.
 * 0.15 (Tim: "width it is"): in the juggler with chops held, orange sets the chops' width: counter-clockwise each
 * plays only its first part, clockwise only its last part (it opens late); the middle, whole. 0.16 (Tim: "width
 * shouldn't be quantized to anything"): not stepped, 1/64 of the chop a tick, the label in %.
 * 0.17 (Tim: "I'd like to try this order"; "Formant is great! Orange picks the vowel"): the FX keys in Tim's groups,
 * from low F: gate trem fade sway (on tracks too), filter close thin wah formant phase comb (filters), wobble ring
 * pitch crunch grit (weird), 6/8 bounce ghost throw (time). Pump has no key (Tim: "I might get rid of pump"; its code
 * stays). New Formant: a vowel filter, three band-passes at a vowel's first three formants; orange picks the vowel
 * (ah eh ee oh oo) and it glides there.
 * 0.18 (Tim's design, from his mockups): the pop-up is a little window with his icons (the knife for chop, in the UI
 * blue; the fist for punch, i.e. FX) and the main window beside it (tc_draw). Close, Throw and Formant are named
 * Thick, Echo and Mouth on screen.
 * 0.19 (Tim: "comb through all the code, make sure everything is thoroughly optimized"; the feature is Chop And Punch): the
 * same sound, less CPU. Each effect has its own sample loop, and 16 x 16 multiplies (1 cycle) replace 32-bit ones (3)
 * where the values fit. Mouth (Tim) jumps to another vowel at random every chop step (the latched length, or 1/16);
 * orange's first step, its default. The others pin a vowel as before.
 * 0.20 (Tim, from two demos: "B"): Mouth the other way round. Orange sweeps the vowel, oo oh ah eh ee, 8 steps from
 * one to the next (ah the default); every chop step the whole mouth shifts at random, up to an octave either way.
 * 0.21 (Tim's barcpu photos): the same sound, less CPU. The effects' block-rate phases divide in 32 bits when the
 * numbers fit (q64, r64: exactly C's / and %); Ghost's wipe is spread over 16 blocks (it was 211k in one); a tape
 * stopped under s6 no longer shows the locate report. Renamed Chop And Punch (Tim: Bar Fight was "over clever").
 * 0.22 (Tim: "Only doing some of them and not others is something I'd pass on", so every pair; his rules: "orange knob
 * controls whichever was pressed last; if a third key gets pushed, the first effect gets dropped"): two effects at
 * once, the last two FX keys held, in series in the order pressed. Orange and the track keys go with the newest; the
 * older keeps the tracks it had. Let go of the newest and the other is the newest again. Each effect has its own state
 * and memory (6/8 and Bounce 48 KB each: the pool was 432 KB), and the guard counts both. The pop-up is Tim's B: the
 * newest as before, a little higher, the older's name small and grey under it. The file is chopunch.knl (Tim).
 * 0.23 (Tim: "lighter Ghost"): the same sound, less CPU. Ghost's 26 KB is its own (heap 0, not the pool's slow bank
 * beside the display) and its block runs as straight runs of 16 samples; the pool request is 408 KB.
 * 0.24 (Tim, after testing 0.23): Latch (high E, in 16T's place) keeps the chops you let go playing; the next press
 * with no chop down starts a new set, and Latch again lets them go (it stays on until then). Gate's orange has
 * manual left of 1/32: a mute while held. Record (low F; Gate and the rest one key right, 6/8 gone) loops what you
 * play in FX mode: held, it writes the FX keys and track keys you hold, and orange's turns, into a loop of 1 to 4
 * bars (orange with Record pressed last; off clears it, shorter drops the bars cut; 2 at first). The loop runs from
 * the beat s6 came on, plays in both modes, and adds to itself when Record is held again; letting go of s6 clears
 * it. Its keys play as if held, with yours (rec_block, merge). On screen: the fist turns over while Record is held;
 * the main window's bottom edge, cut into the loop's bars, fills as it plays, red while it writes.
 * 0.25 (Tim, on the OP-1: "latch needs to reverse as well, it should be like the whole pallet thing flips"): with Back,
 * "latch" flips with the rest of the main window, in our own glyphs (LAT_MIR) as the length is.
 * A key belongs to the mode it was pressed in. Let go in its own mode: it lets go. Let go in the other mode: it stays
 * latched. Entering a mode lets go of that mode's latched keys that are up. Let go of s6: everything stops, the tape
 * lands where it would be (the tape keeps time), and keys still down stay silent until they come up. A key already
 * sounding when s6 went down keeps its release (R246 halts if a sounding key's release is lost: plugins/latch).
 *
 * The chop engine (audio thread, tape block hook): `x` is the head as if s6 had never been pressed. The juggler is a
 * function material(x), the tape position to play at x; where it jumps, the plugin locates the head, aimed lat blocks
 * early and bias samples back (ttprobe 0.3 on the OP-1: lat 2, bias 64, re-measured on every jump; tapechop 0.1 on
 * the OP-1, 2026-12-05: "it sounds great"). The effects run on R246's output buffers (tape + live, before the
 * metronome and the master FX), in the same hook.
 * Copyright: GPL-3.0-or-later with the OP-1 firmware permission (see the SDK's LICENSE and NOTICE). */
#include "op1_feature.h"
#include "op1_feature_tape.h"
#ifndef OP1_HOST
#include "op1_synth.h"
#endif
#include "tc_tables.h"

#ifdef OP1_HOST
extern int32_t host_pos_q6, host_speed;
extern int16_t host_out_l[64], host_out_r[64], host_vol[4], host_pan[4];
extern uint32_t host_cycles;                          /* the test's stand-in for the effects' cycle count */
#ifdef TC_CPU
extern uint32_t host_chop_cycles;                     /* and for the juggler's (the CPU build) */
#endif
#define TAPE_POS_Q6   host_pos_q6
#define TAPE_SPEED    host_speed
#define OUT_L         host_out_l
#define OUT_R         host_out_r
#define T_VOL         host_vol
#define T_PAN         host_pan
#else
#define TAPE_POS_Q6   (*(volatile int32_t *)0xFF802974)   /* playhead, 1/64 samples */
#define TAPE_SPEED    (*(volatile uint32_t *)0xFF802970)  /* samples per block = speed >> 21 (64 at normal speed) */
#define OUT_L         ((int16_t *)0xFF800D34)             /* out_l16 / out_r16: tape + live, before the metronome */
#define OUT_R         ((int16_t *)0xFF800DB4)
#define T_VOL         ((volatile int16_t *)0xFF801928)    /* the mixer's track volumes (kennel/kn_mx.c writes them too) */
#define T_PAN         ((volatile int16_t *)0xFF801930)    /* and pans, -0x4000 .. 0x4000, centre 0 (kn_mx.c too) */
#endif

/* Throw's echo: a declared pool buffer (plugin.json "bigbuf"), stereo int16 pairs; without it Throw is silent */
OP1_BIGBUF(tc_echo, 0, 408 * 1024);                   /* throw (its 1/2 down to 66 bpm), Record's 48 KB (0.24; 6/8's before), bounce's 48 KB (0.23: ghost's
                                                      * 26 KB is its own now, 432 KB before) */

#define K_S6    0x12
#define K_SHIFT 0x26
#define TAP_BLOCKS 172                                /* a Shift tap: down and up within ~250 ms, nothing between */

/* KeyHandler key code -> keyboard index 0..23, low F = 0 (plugins/latch, R246's note_key_index 0x019C3322) */
static int key_index(int code)
{
    static const int8_t idx[0x36] = {
        -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,  1,  3,  5,
        -1, -1, -1, -1, -1, -1, 10, 13, 15, 17, 20, 22,  7,  9, 11, 12,
         8, -1, -1, -1, -1, -1, -1,  0,  2,  4,  6, -1, -1, -1, -1, -1,
        14, 16, 18, 19, 21, 23 };
    return code >= 0 && code < 0x36 ? idx[code] : -1;
}

/* ---- the key map ---- */
enum { J_L8 = 16, J_BACK = 17, J_L4 = 18, J_L8T = 19, J_UP = 20, J_L4T = 21, J_DOWN = 22, J_LATCH = 23 };   /* 0.24: latch, 16T before */
enum { LEN_16, LEN_8, LEN_4, LEN_8T, LEN_4T, LEN_16T };
static const uint8_t LEN_NUM[6] = { 1, 1, 1, 1, 2, 1 }, LEN_DEN[6] = { 4, 2, 1, 3, 3, 6 };   /* beats = num / den */
static const char *const LEN_NAME[6] = { "1/16", "1/8", "1/4", "8t", "4t", "16t" };
enum { FX_CLOSE, FX_THIN, FX_WAH, FX_PHASE, FX_FILTER, FX_REC, FX_GATE, FX_PUMP, FX_TREM, FX_WOBBLE, FX_FADE,
       FX_CRUNCH, FX_GRIT, FX_RING, FX_COMB, FX_SWAY, FX_GHOST, FX_PITCH, FX_BOUNCE, FX_THROW, FX_FORMANT, FX_N };
static const char *const FX_NAME[FX_N] = { "thick", "thin", "wah", "phase", "filter", "record", "gate", "pump", "trem",
    "wobble", "fade", "crunch", "grit", "ring", "comb", "sway", "ghost", "pitch", "bounce", "echo", "mouth" };   /* 0.18: Close,
    Throw and Formant renamed (Tim: "formant = mouth close = thick throw = echo"); the code keeps the old names */
static const int8_t KEY_FX[20] = {                    /* FX mode: the effect on each key, low F up (0.17, Tim's order) */
    FX_REC,                                                                       /* 0.24 (Tim): Record, not an effect */
    FX_GATE, FX_TREM, FX_FADE, FX_SWAY,                                           /* on tracks too */
    FX_FILTER, FX_CLOSE, FX_THIN, FX_WAH, FX_FORMANT, FX_PHASE, FX_COMB,          /* filters */
    FX_WOBBLE, FX_RING, FX_PITCH, FX_CRUNCH, FX_GRIT,                             /* weird */
    FX_BOUNCE, FX_GHOST, FX_THROW };                                              /* time (6/8 gone); pump has no key */
#define K_REC 0                                       /* Record's key: low F */
static int fx_level(int f) { return f == FX_GATE || f == FX_PUMP || f == FX_TREM || f == FX_FADE; }   /* gain only: per track */

/* ---- key thread state ---- */
typedef struct {
    uint8_t on, mode;                                 /* s6 held; 0 juggler, 1 fx */
    uint8_t nchop, chop[16];                          /* chop keys 0..15 in press order */
    uint8_t len, order, back;                         /* order 0 press, 1 up, 2 down */
    int8_t fx, fx2;                                   /* the newest FX key held, the one held before it (0.22); -1 none */
    uint8_t tracks, tracks2;                          /* bit t: track t + 1; the newest's (the keys held), the older's */
    uint8_t rec, nfk, fk[24];                         /* 0.24: Record held; the FX-mode keys held, in press order */
} snap_t;
static snap_t snaps[2];
static volatile uint8_t snap_i, snap_seq;             /* the audio and screen read snaps[snap_i] */
static volatile uint8_t s6_ours, shift_ours, start_req;
static volatile uint32_t taken;                       /* keys whose key-down we took: their key-up too */
static uint32_t owner_fx;                             /* of the taken keys: pressed in FX mode */
static uint8_t mode, shift_other;                    /* mode 0: the juggler (s6 alone), 1: FX */
static uint8_t s6_latched, s6_other, s6_down, s6_eat_up;   /* s6: latched by a tap; a key since its down; held; an up to swallow */
static uint32_t s6_t0;
static volatile uint8_t page_left;                   /* OP1_EV_MODE: not on tape or mixer (main loop sets, key thread clears) */
static uint8_t len_sel;                              /* the latched length (LEN_16: none) */
static uint8_t lat_on;                               /* 0.24: Latch, kept until it's tapped again */
static uint8_t dir_sel;                              /* 0.24 (Tim): Up / Down latched as the lengths are: 0 press order, 1 Up,
                                                      * 2 Down; tapped again, off; the other replaces it */
static uint32_t shift_t0;
static uint8_t ord[2][24], nord[2];                   /* each mode's latched / held keys, in press order */
static volatile uint32_t blk_count;                   /* audio blocks (the tap timer) */
static volatile int32_t lp_on, lp_in, lp_out;         /* the tape loop at the press */

/* the orange knob (FX mode, Tim 2026-12-05): each effect's own setting, a step a detent. kv[f] is the step (the key
 * thread writes, the audio and screen read; a byte, so no tearing); KN_D is the default, the sound before 0.9. */
static const uint8_t KN_N[FX_N] = { 5, 5, 6, 5, 31, 5, 5, 16, 5, 9, 5, 10, 7, 73, 49, 5, 10, 24, 4, 6, 33 };   /* mouth: oo .. ee, 8 steps a vowel */
static const uint8_t KN_D[FX_N] = { 2, 2, 2, 2, 9, 2, 2, 8, 2, 4, 1, 4, 3, 36, 24, 2, 3, 0, 1, 2, 16 };
static volatile uint8_t kv[FX_N] = { 2, 2, 2, 2, 9, 2, 2, 8, 2, 4, 1, 4, 3, 36, 24, 2, 3, 0, 1, 2, 16 };
static volatile uint8_t kv_own[FX_N];                 /* 0.24: orange as you set it, for the effects the loop turned (lp_kvd):
                                                       * the loop cleared, they go back to it */
static volatile int8_t kn_fx = -1;                    /* the effect orange sets: the newest held; nothing held, the loop's
                                                       * length (FX_REC); Record alone, -1 (Tim: Record has no orange) */
static int32_t kn_acc;                                /* a turn's part of a detent */
static uint8_t kn_push;                               /* the orange push's down was ours: its up too */
static volatile uint16_t kq[32]; static volatile uint8_t kq_w, kq_r;   /* 0.24: orange's steps (effect << 8 | step) for Record */
static void kq_put(int f, int v)                     /* the key thread's end; rec_block takes them */
{
    const uint8_t w = kq_w;
    if (f != FX_REC && (uint8_t)(w - kq_r) < 32) { kq[w & 31] = (uint16_t)(f << 8 | v); kq_w = (uint8_t)(w + 1); }
}
static volatile uint8_t lp_sess;                     /* 0.24: s6 presses: a new one clears the loop */
#define K_ORANGE_PUSH 0x3E                            /* the encoder pushes are 0x3B..0x3E, blue..orange */
/* chop width (0.15, Tim: "a square envelope that can be shorter than the chop length"): orange while chops are held in
 * the juggler. Counter-clockwise, each chop plays only its first part; clockwise, only its last part (it opens late);
 * the middle, whole. Not stepped (0.16, Tim: "width shouldn't be quantized to anything"): the knob's delta goes straight
 * in, a tick (1024) 1/64 of the chop, 63 ticks each way at most; a push puts it back to whole, it's kept until power off. */
#define CW_FULL 65536                                 /* the whole chop, in knob delta */
#define CW_MAX (CW_FULL - 1024)                       /* at least 1/64 of it plays */
static volatile int32_t cw;                           /* -CW_MAX .. CW_MAX: < 0 first part, > 0 last part */
static volatile uint32_t cw_t = 0x80000000u;          /* blk_count at the last turn or push: the label shows it */
static int chops_held(void) { for (int k = 0; k < nord[0]; k++) if (ord[0][k] < 16) return 1; return 0; }

static int in_set(int m, int i) { for (int k = 0; k < nord[m]; k++) if (ord[m][k] == i) return 1; return 0; }
static void set_add(int m, int i) { if (!in_set(m, i) && nord[m] < 24) ord[m][nord[m]++] = (uint8_t)i; }
static void set_del(int m, int i)
{
    int k = 0;
    for (int j = 0; j < nord[m]; j++) if (ord[m][j] != i) ord[m][k++] = ord[m][j];
    nord[m] = (uint8_t)k;
}
static void enter_mode(int m)                         /* the mode's latched keys that are up let go (a key pressed */
{                                                     /* again in the other mode belongs to that one now) */
    int k = 0;
    for (int j = 0; j < nord[m]; j++) {
        const int i = ord[m][j];
        if (((taken >> i & 1u) && (int)(owner_fx >> i & 1u) == m) || (m == 0 && lat_on && i < 16)) ord[m][k++] = (uint8_t)i;   /* latched chops stay */
    }
    nord[m] = (uint8_t)k;
}
static uint8_t trk_of[FX_N];                          /* each effect's tracks when it was last the newest (0.22) */
static int8_t pv_fx = -1, pv_fx2 = -1; static uint8_t pv_keys, keep_own;   /* the last publish's; the newest keeps its own */
static void publish(void)
{
    snap_t *s = &snaps[snap_i ^ 1];
    s->on = s6_ours; s->mode = mode; s->nchop = 0; s->len = len_sel; s->order = 0; s->back = 0;
    s->fx = s->fx2 = -1; s->tracks = s->tracks2 = 0; s->rec = 0; s->nfk = nord[1];
    int nw = -1;                                      /* the last pressed of the effects held: orange's */
    for (int k = 0; k < nord[0]; k++) {
        const int i = ord[0][k];
        if (i < 16) s->chop[s->nchop++] = (uint8_t)i;
        else if (i == J_BACK) s->back = 1;
    }
    s->order = dir_sel;
    for (int k = 0; k < nord[1]; k++) {
        const int i = ord[1][k]; s->fk[k] = (uint8_t)i;
        if (i == K_REC) s->rec = 1;
        else if (i < 20) { s->fx2 = s->fx; s->fx = KEY_FX[i]; nw = s->fx; } else s->tracks |= (uint8_t)(1u << (i - 20));
    }                                                 /* the last two in press order: a third drops the first (Tim) */
    const uint8_t keys = s->tracks;                   /* the track keys go with the newest; the older keeps its own. The
                                                       * newest let go: the other keeps its own too, till a track key moves */
    if (s->fx >= 0) {
        if (s->fx != pv_fx) keep_own = s->fx == pv_fx2;
        if (keys != pv_keys) keep_own = 0;
        if (keep_own) s->tracks = trk_of[s->fx];
        trk_of[s->fx] = s->tracks;
    }
    if (s->fx2 >= 0) s->tracks2 = trk_of[s->fx2];
    pv_fx = s->fx; pv_fx2 = s->fx2; pv_keys = keys;
    if (nw < 0 && !s->rec) nw = FX_REC;               /* nothing held (Tim): orange sets the loop's length. Record
                                                       * alone: nothing (it has no orange) */
    if (nw != kn_fx) { kn_fx = (int8_t)nw; kn_acc = 0; }
    snap_i ^= 1; snap_seq++;
}
static void flip(void)                                /* 0.24 (Tim): Record never works in the juggler: going there, it */
{                                                     /* stops, held or not (pressed again in FX, it records again) */
    mode ^= 1; enter_mode(mode);
    if (!mode) set_del(1, K_REC);
}
static int len_of(int i)                              /* a length key's length, or -1 */
{
    return i == J_L8 ? LEN_8 : i == J_L4 ? LEN_4 : i == J_L8T ? LEN_8T : i == J_L4T ? LEN_4T : -1;   /* 0.24: no 16T key */
}

static void all_off(void)                             /* s6 lets go: everything stops (keys still down stay taken) */
{
    s6_ours = 0; s6_latched = 0; mode = 0; len_sel = LEN_16; dir_sel = 0; nord[0] = nord[1] = 0; kv[FX_REC] = KN_D[FX_REC]; publish();
}
static int chop_down(uint32_t but)                    /* a chop key down in the juggler, other than but */
{
    return (taken & ~owner_fx & 0xFFFFu & ~but) != 0;
}
static void chops_let_go(int all)                     /* Latch: the chops let go (all, or those not down) */
{
    int k = 0;
    for (int j = 0; j < nord[0]; j++) {
        const int i = ord[0][j];
        if (i >= 16 || (!all && (taken >> i & 1u) && !(owner_fx >> i & 1u))) ord[0][k++] = (uint8_t)i;
    }
    nord[0] = (uint8_t)k;
}
static int tc_input(const op1_input *in)              /* KeyHandler thread, before R246 and the tape hooks */
{
    if (page_left || (s6_ours && in->mode != 2 && in->mode != 3)) {   /* left the page: a latch lets go */
        page_left = 0;
        if (s6_ours) { all_off(); if (s6_down) s6_eat_up = 1; }
    }
    if (in->type == OP1_IN_KNOB) {                    /* FX mode: orange sets the effect's own setting */
        const int jw = s6_ours && mode == 0 && chops_held();   /* the juggler with chops held: the chops' width */
        if (!s6_ours || (mode != 1 && !jw) || in->code != 3) return 0;
        if (jw) {                                     /* not in detents: every bit of the turn */
            int32_t v = cw + in->delta;
            if (v < -CW_MAX) v = -CW_MAX;
            if (v > CW_MAX) v = CW_MAX;
            cw = v; cw_t = blk_count; kn_acc = 0; return 1;
        }
        if ((kn_acc ^ in->delta) < 0) kn_acc = 0;     /* turned the other way: a fresh detent */
        kn_acc += in->delta;
        const int d = kn_acc / 1024; kn_acc -= d * 1024;
        const int f = kn_fx;
        if (d && f >= 0) {
            int v = kv[f] + d;
            if (v < 0) { v = 0; kn_acc = 0; }
            if (v > KN_N[f] - 1) { v = KN_N[f] - 1; kn_acc = 0; }
            kv[f] = (uint8_t)v; kv_own[f] = (uint8_t)v; kq_put(f, v);
        }
        return 1;
    }
    if (in->type != OP1_IN_KEY) return 0;
    if (in->code == K_ORANGE_PUSH) {                  /* push orange: back to the default */
        if (in->pressed) {
            if (!s6_ours || (mode != 1 && !(mode == 0 && chops_held()))) return 0;
            if (mode == 0) { cw = 0; cw_t = blk_count; kn_acc = 0; kn_push = 1; return 1; }   /* whole chops again */
            const int f = kn_fx;
            if (f >= 0) { kv[f] = KN_D[f]; kv_own[f] = KN_D[f]; kq_put(f, KN_D[f]); }
            kn_acc = 0; kn_push = 1; return 1;
        }
        if (!kn_push) return 0;
        kn_push = 0; return 1;
    }
    if (in->code == K_S6) {
        if (in->pressed) {
            if (s6_ours) { if (s6_latched) { all_off(); s6_down = 1; s6_eat_up = 1; } return 1; }   /* s6 again: off */
            if ((in->mode != 2 && in->mode != 3) || op1_tape_stefan()) return 0;   /* stock elsewhere */
            int on = 0; int32_t a = 0, b = 0; op1_tape_loop_get(&on, &a, &b);
            const int32_t h = TAPE_POS_Q6 >> 6;
            lp_on = on && a <= h && h < b && b > a; lp_in = a; lp_out = b;
            s6_ours = 1; s6_down = 1; s6_latched = 0; s6_other = 0; s6_t0 = blk_count;
            mode = 0; len_sel = LEN_16; dir_sel = 0; nord[0] = nord[1] = 0; start_req = 1; kv[FX_REC] = KN_D[FX_REC]; lp_sess++; publish();
            return 1;
        }
        if (s6_eat_up) { s6_eat_up = 0; s6_down = 0; return 1; }
        if (!s6_down) return 0;
        s6_down = 0;
        if (!s6_ours || s6_latched) return 1;
        if (!s6_other && blk_count - s6_t0 <= TAP_BLOCKS) { s6_latched = 1; return 1; }   /* a tap: it stays on */
        all_off();                                    /* a hold: momentary */
        return 1;
    }
    if (in->code == K_SHIFT) {
        if (in->pressed) {
            if (!s6_ours) return 0;
            s6_other = 1;
            shift_ours = 1; shift_t0 = blk_count; shift_other = 0; flip(); publish();
            return 1;
        }
        if (!shift_ours) return 0;
        shift_ours = 0;
        if (s6_ours && (blk_count - shift_t0 > TAP_BLOCKS || shift_other)) { flip(); publish(); }   /* a hold: back */
        return 1;
    }
    const int i = key_index(in->code);
    if (i < 0) return 0;
    const uint32_t bit = 1u << i;
    if (in->pressed) {
        if (!s6_ours) return 0;
        taken |= bit; shift_other = 1; s6_other = 1;
        if (mode) owner_fx |= bit; else owner_fx &= ~bit;
        const int l = mode ? -1 : len_of(i);
        if (l >= 0) len_sel = (uint8_t)(len_sel == l ? LEN_16 : l);   /* a length latches: again lets it go */
        else if (!mode && (i == J_UP || i == J_DOWN)) { const uint8_t d = i == J_UP ? 1 : 2; dir_sel = dir_sel == d ? 0 : d; }
        else if (!mode && i == J_LATCH) { lat_on ^= 1; if (!lat_on) chops_let_go(0); }   /* 0.24: Latch, again: off */
        else {
            if (!mode && lat_on && i < 16 && !chop_down(bit)) chops_let_go(1);   /* latched, no chop down: a new set */
            set_add(mode, i);
        }
        publish();
        return 1;
    }
    if (!(taken & bit)) return 0;                     /* down before s6: R246 gets its release */
    taken &= ~bit;
    if (s6_ours) {
        const int m = (owner_fx & bit) ? 1 : 0;
        if (m == mode && !(m == 0 && lat_on && i < 16)) { set_del(m, i); publish(); }   /* in its own mode it lets go (unless
                                                       * Latch keeps it); in the other it stays latched */
    }
    return 1;
}

/* ---- audio thread: the chop juggler ---- */
static uint8_t active, seen_seq, anchored;          /* anchored: bar_a set (the juggler came on) */
static snap_t cur;                                    /* the snapshot this thread works from */
static int32_t x;                                     /* the head had s6 never been pressed, this block's start */
static int32_t x_blk;                                 /* 0.24: the last block's start (Record's loop anchors there, as the
                                                       * juggler did: rec_block runs a block after chop_block starts) */
static int32_t g0;                                    /* a beat's start (samples, same frame as x) */
static int64_t lenq;                                  /* beat length, 1/16384 samples */
static int32_t bar_a;                                 /* the beat the juggler first came on: the bars and steps count from it */
static uint8_t seq[16], nseq;                         /* the chops to play, in play order (after the length's wrap) */
static int32_t cur_off;                               /* x - head, as planned by the locates issued so far */
static int32_t watch, prev, target;                   /* blocks since the last locate (0: none pending) */
int32_t tc_lat = 2, tc_bias = 64;                     /* the OP-1's locate: shows 2 blocks on, 64 past (re-measured) */
static volatile int32_t err_lo, err_hi, n_jumps, fail;
static volatile uint8_t report;
/* the screen: n chops in the bar; the held ones (bits), the one playing, the head 0..1024 across the bar */
static volatile int8_t d_n, d_play = -1;
static volatile uint32_t d_held;
static volatile int16_t d_head;
/* Back (A#, 0.12): each step backwards, from a ring the head fills a step ahead (NOTES "tapechop 0.12") */
#define BK_NONE 0x7FFFFFFF
static int32_t play_off, pend_off, pend_x;            /* x - head as it plays this block; the pending locate's, and its block */
static uint8_t small_jump, pend_ahead;                /* a locate too small to see (it shows on time); one aimed a step ahead */
static uint8_t bk_on, bk_rel, bk_aimed, bk_jump, bk_go, bk_ring, bk_was, bk_fresh = 1, wd_go;
static int32_t bk_from = BK_NONE;                     /* the first step played backwards (its start, x frame) */
static int32_t bk_rec0 = BK_NONE, bk_x;               /* the ring has recorded since; this block's x */
static uint8_t bk_can;                                /* the ring fits (Throw's memory, the step + 4) and the tape is at 1x */
static volatile uint8_t bk_nomem;                     /* Back held, the step too long for the memory: the label says so */
static int32_t bk_bcur, bk_bnext, bk_base, bk_idx, bk_mute; static int8_t bk_dir = 1; static uint8_t bk_glen;   /* the ring */
static int32_t echo_cap(void);
static int throw_busy(void);

static int32_t wrap_loop(int32_t v)
{
    if (lp_on) while (v >= lp_out) v -= lp_out - lp_in;
    return v;
}
/* 0.21: a 64-bit / or % is a libgcc call, costly on the OP-1 (barcpu: Gate 19k a block against Comb's 4k, with two
 * pos % P a block). q64 and r64 give exactly C's results, from a 32-bit division when both fit (a block-rate phase:
 * positions, beats and their products nearly always do), else from the 64-bit one */
static __attribute__((noinline)) int64_t q64(int64_t a, int64_t b)
{
    if (b > 0 && b <= 0x7FFFFFFF) {
        if (a >= 0 && a <= 0xFFFFFFFFll) return (int64_t)((uint32_t)a / (uint32_t)b);
        if (a < 0 && a >= -0x7FFFFFFFll) return (int64_t)((int32_t)a / (int32_t)b);
    }
    return a / b;
}
static __attribute__((noinline)) int64_t r64(int64_t a, int64_t b)
{
    if (b > 0 && b <= 0x7FFFFFFF) {
        if (a >= 0 && a <= 0xFFFFFFFFll) return (int64_t)((uint32_t)a % (uint32_t)b);
        if (a < 0 && a >= -0x7FFFFFFFll) return (int64_t)((int32_t)a % (int32_t)b);
    }
    return a % b;
}
static int64_t fdiv(int64_t a, int64_t b) { int64_t q = q64(a, b); return (r64(a, b) && (a < 0) != (b < 0)) ? q - 1 : q; }

static int nchops(void) { return 4 * LEN_DEN[cur.len] / LEN_NUM[cur.len]; }
static int64_t chop_len(void) { return lenq * LEN_NUM[cur.len] / LEN_DEN[cur.len]; }

static void make_seq(void)                            /* press order, or sorted by the chop's place in the bar */
{
    const int n = nchops();
    nseq = cur.nchop;
    for (int k = 0; k < nseq; k++) seq[k] = (uint8_t)(cur.chop[k] % n);
    if (cur.order)                                    /* stable insertion sort: a chop held twice plays twice in a row */
        for (int k = 1; k < nseq; k++) {
            const uint8_t v = seq[k]; int j = k - 1;
            while (j >= 0 && (cur.order == 1 ? seq[j] > v : seq[j] < v)) { seq[j + 1] = seq[j]; j--; }
            seq[j + 1] = v;
        }
}

/* the tape position to play at xv; *chop: the chop playing (-1: the tape as it is) */
static int32_t material(int32_t xv, int *chop)
{
    if (chop) *chop = -1;
    if (!nseq) return xv;
    const int64_t u = (int64_t)(xv - bar_a) << 14;    /* a whole number of samples: exact in Q14 */
    if (u < 0) return xv;
    const int64_t bq = 4 * lenq, L = chop_len();
    const int n = nchops();
    const int64_t k = u / bq, v = u - k * bq;         /* the bar under xv, and the place in it */
    int64_t j = v / L; if (j >= n) j = n - 1;         /* the step in the bar (a triplet bar's last is a hair long) */
    const int c = seq[(k * n + j) % nseq];
    if (chop) *chop = c;
    return bar_a + (int32_t)((k * bq + c * L + (v - j * L)) >> 14);   /* chop c of that bar: c == j is xv exactly */
}

static int32_t beat_floor(int32_t v) { return g0 + (int32_t)((fdiv((int64_t)(v - g0) << 14, lenq) * lenq) >> 14); }

/* Back's grid: the step holding xv (xv >= bar_a), its start and end; the bar holding it. Exactly material()'s steps */
static void step_at(int32_t xv, int32_t *b0, int32_t *b1)
{
    const int64_t u = (int64_t)(xv - bar_a) << 14, bq = 4 * lenq, L = chop_len();
    const int n = nchops();
    const int64_t k = u / bq, v = u - k * bq;
    int64_t j = v / L; if (j >= n) j = n - 1;
    const int64_t a = k * bq + j * L, e = j + 1 < n ? a + L : (k + 1) * bq;
    *b0 = bar_a + (int32_t)((a + 16383) >> 14); *b1 = bar_a + (int32_t)((e + 16383) >> 14);
}
static void bar_at(int32_t xv, int32_t *s0, int32_t *s1)
{
    const int64_t bq = 4 * lenq, k = ((int64_t)(xv - bar_a) << 14) / bq;
    *s0 = bar_a + (int32_t)((k * bq + 16383) >> 14); *s1 = bar_a + (int32_t)(((k + 1) * bq + 16383) >> 14);
}
static int32_t bk_region(int32_t b0, int32_t b1)     /* the tape step [b0, b1) plays backwards: its start */
{
    if (nseq || cur.len != LEN_16) return material(b0, 0);   /* its own chop; or, a length and no chops, itself */
    int32_t s0, s1; bar_at(b0, &s0, &s1);
    return s0 + s1 - b1;                              /* alone: its mirror in the bar (the bar backwards) */
}
static int32_t ah_b0 = 1, ah_b1, ah_end; static uint8_t ah_seq;   /* ahead()'s step, the next step's tape end */
static int32_t ahead(int32_t xv)                      /* Back held: the tape the head reads at xv, the next step's. Its end
                                                      * lands on the step's end: the ring plays it back exactly, even when
                                                      * the steps are a sample apart (1/16 at 120 bpm: 5512, 5513) */
{                                                     /* (64-bit divisions: once a step, not a block) */
    if (!(xv >= ah_b0 && xv < ah_b1 && ah_seq == seen_seq)) {
        int32_t c0, c1; step_at(xv, &ah_b0, &ah_b1); step_at(ah_b1, &c0, &c1);
        ah_end = bk_region(c0, c1) + (c1 - c0); ah_seq = seen_seq;
    }
    return ah_end - (ah_b1 - xv);
}
static int32_t bk_tail;                               /* the first step's last samples: before the ring began, muted */
static int32_t bk_start(int32_t x0)                   /* Back pressed at x0: the step it plays backwards from. The next,
                                                      * if its block is still in the locates' reach and the step before
                                                      * it is in the ring (it plays that step backwards; s6 pressed just
                                                      * now: all but a block of it); else later */
{
    const int32_t rec = bk_rec0 == BK_NONE ? x0 : bk_rec0, soon = x0 + (2 * tc_lat + 1) * 64;
    int32_t b0, b1; step_at(x0, &b0, &b1);
    for (int t = 0; t < 3; t++) {
        if (b1 - ((b1 - x0) & 63) >= soon && rec <= b0 + 64) break;
        int32_t c0; b0 = b1; step_at(b1, &c0, &b1);
    }
    bk_tail = rec > b0 ? rec - b0 : 0;
    return b1;
}

static void stop(void)
{
    active = 0; cur_off = 0; watch = 0; d_play = -1; play_off = 0; small_jump = 0;
    if (n_jumps || fail) report = 1;
}

static void chop_block(int32_t p, int32_t adv)
{
    if (start_req) { start_req = 0; anchored = 0; }   /* a new press: the juggler anchors again */
    if (!active && cur.on) {                          /* s6 on: start, and again when the tape plays after a stop */
        op1_beat_t b; op1_beat_clock(&b);
        if (b.len > 0 && adv > 0 && op1_tape_transport() == OP1_TAPE_PLAYING && !op1_tape_stefan()) {
            lenq = b.len;
            const int32_t to_next = (int32_t)(((int64_t)b.next * adv) >> 20);   /* tape samples to the next beat */
            x = p; g0 = p + to_next - (int32_t)(lenq >> 14);
            anchored = 0;
            cur_off = 0; watch = 0; active = 1; nseq = 0; ah_b1 = ah_b0;
            err_lo = 0x7FFFFFFF; err_hi = -0x7FFFFFFF; n_jumps = 0; fail = 0;
        }
    }
    if (!active) return;
    bk_go = 1; wd_go = 1; bk_x = x;                   /* back_run and width_run run this block (Back's sound ends if we stop) */
    if (op1_tape_transport() != OP1_TAPE_PLAYING || adv <= 0 || op1_tape_stefan()) { fail |= 1; stop(); return; }
    const int32_t po = play_off;
    if (watch) {                                      /* the last locate: find the block where it shows */
        if (small_jump) {                             /* a few samples: p can't show it; it shows on time */
            if (watch >= tc_lat) { watch = 0; small_jump = 0; play_off = pend_off; } else watch++;
        } else {
            const int32_t d = p - prev;
            if (d < adv - 8 || d > adv + 8) {
                const int32_t raw = p - target;
                const int32_t err = raw - (tc_bias + (watch - tc_lat) * adv);
                if (err < err_lo) err_lo = err;
                if (err > err_hi) err_hi = err;
                tc_lat = watch; tc_bias = raw; watch = 0; play_off = pend_off;
            } else if (++watch > 8) { fail |= 4; watch = 0; play_off = pend_off; }
        }
    }
    prev = p;
    bk_jump = play_off - po > 2 || po - play_off > 2; /* the head jumped at this block */
    if (!anchored && cur.on && cur.mode == 0) { bar_a = beat_floor(x); anchored = 1; }
    make_seq();
    /* Back: held, the head reads a step ahead from bk_from on; let go, it plays backwards till the head is back */
    bk_can = anchored && adv == 64 && tc_echo.ptr && (int32_t)(chop_len() >> 14) + 4 <= echo_cap();
    bk_nomem = cur.back && anchored && !bk_can && adv == 64;
    if (bk_on && !(cur.on && cur.back && bk_can)) {   /* let go */
        bk_on = 0;
        if (bk_aimed && bk_can) bk_rel = 1; else bk_from = BK_NONE;   /* not aimed yet: nothing to undo */
    }
    if (bk_rel && !bk_can) { bk_rel = 0; bk_from = BK_NONE; }
    if (!bk_on && cur.on && cur.back && bk_can) {
        if (bk_rel) bk_rel = 0;                       /* again before the head came back: on as it was */
        else { bk_from = bk_start(x); bk_aimed = 0; }
        bk_on = 1;
    }
    if (!watch) {
        const int32_t xl = x + tc_lat * adv;          /* where a locate issued now shows: that block, its last sample */
        const int32_t xe = xl + adv - 1;
        int32_t off = 0; uint8_t ah = 0;
        if (cur.on) {
            if (bk_on && xe >= bk_from) {             /* Back: a step ahead; a sample or two off is no jump */
                off = xe - ahead(xe); ah = 1; bk_aimed = 1;
                if (off - cur_off <= 2 && cur_off - off <= 2) off = cur_off;
            } else off = xe - material(xe, 0);
        }
        if (off != cur_off) {
            const int32_t t = wrap_loop(xl - off) - tc_bias;
            if (t >= 0 && op1_tape_pos_set(t) == 0) {
                small_jump = off - cur_off <= 8 && cur_off - off <= 8;
                target = t; watch = 1; cur_off = off; n_jumps++; pend_off = off; pend_x = xl; pend_ahead = ah;
            }
        } else if (!cur.on) { stop(); return; }
    }
    if (cur.on && anchored) {                         /* the screen (the juggler's bar) */
        int c; int32_t m = material(x, &c);
        if ((bk_on || bk_rel) && x >= bk_from && !bk_fresh && x < bk_bnext)   /* backwards: the head runs back */
            m = bk_region(bk_bcur, bk_bnext) + (bk_bnext - 1 - x);                 /* through the step's tape */
        const int n = nchops(); uint32_t h = 0;
        for (int k = 0; k < cur.nchop; k++) h |= 1u << (cur.chop[k] % n);
        d_n = (int8_t)n; d_held = h; d_play = (int8_t)c;
        const int64_t bar = 4 * lenq, v = ((int64_t)(m - bar_a) << 14) % bar;
        d_head = (int16_t)(((v < 0 ? v + bar : v) * 1024) / bar);
    }
    x_blk = x; x += adv;                              /* unwrapped: a tape loop wraps only the locates (wrap_loop) */
}

/* ---- audio thread: the effects ---- */
static int16_t sat16(int32_t v) { return (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); }
static int32_t sinq(uint32_t ph)                      /* ph: a full turn = 2^16; Q15 */
{
    const uint32_t q = (ph >> 14) & 3, f = ph & 0x3FFF;     /* quadrant, 0..16383 in it */
    const uint32_t a = q & 1 ? 0x4000 - f : f;             /* 0..16384 -> 0..256 */
    const uint32_t i = a >> 6, fr = a & 63;
    const int32_t v = SINQ[i] + (i < 256 ? ((SINQ[i + 1] - SINQ[i]) * (int32_t)fr >> 6) : 0);
    return q & 2 ? -v : v;
}
static int32_t exp2_q14(int32_t e16)                 /* 2^(e16 / 65536) in Q14, e16 in -14..1 octaves */
{
    const int32_t ip = e16 >> 16; const uint32_t fr = (uint32_t)e16 & 0xFFFF;
    const uint32_t i = fr >> 10, t = fr & 1023;
    const int32_t m = EXP2T[i] + (int32_t)(((int32_t)EXP2T[i + 1] - EXP2T[i]) * (int32_t)t >> 10);
    return ip >= 0 ? m << ip : m >> -ip;
}
static int32_t log2_q16(uint32_t v)                   /* log2 v in Q16, v >= 1; linear between octaves (< 0.09 off) */
{
    int n = 0; while (n < 31 && (v >> (n + 1))) n++;
    const uint32_t m = n >= 16 ? v >> (n - 16) : v << (16 - n);   /* 1.x in Q16 */
    return (n << 16) + (int32_t)(m - 65536);
}
/* grit's levels: a sign and 16 levels half an octave apart, -46 .. -1 dBFS (5 companded bits); quieter is 0 */
static const int16_t GRIT_LV[16] = { 160, 226, 320, 453, 640, 905, 1280, 1810, 2560, 3620, 5120, 7241, 10240, 14482, 20480, 28963 };
static const int16_t GRIT_TH[16] = { 190, 269, 381, 538, 761, 1076, 1522, 2153, 3044, 4305, 6089, 8611, 12177, 17222, 24355, 32767 };
static int32_t grit_q(int32_t v)
{
    const int32_t a = v < 0 ? -v : v;
    if (a < 113) return 0;
    int k = 0; while (k < 15 && a >= GRIT_TH[k]) k++;
    return v < 0 ? -GRIT_LV[k] : GRIT_LV[k];
}
static int32_t svf_f(int32_t fc)                      /* Chamberlin f = 2 sin(pi fc / fs), Q14, capped for stability */
{
    int32_t f = sinq((uint32_t)q64((int64_t)fc * 32768, 44100)) ;   /* sin(pi fc/fs) Q15 = 2 sin Q14 */
    return f > 15000 ? 15000 : f < 1 ? 1 : f;
}
typedef struct { int32_t lo, bd; } svf_t;
static int32_t clampst(int32_t v) { return v > (1 << 26) ? (1 << 26) : v < -(1 << 26) ? -(1 << 26) : v; }
#define AI static inline __attribute__((always_inline))
#define POW2(v) (__builtin_constant_p(v) && (v) > 0 && !((v) & ((v) - 1)))
AI int32_t mul16(int32_t a, int32_t b)               /* a b, both known to fit 16 bits: one 16 x 16 multiply (0.19). On the
                                                      * Blackfin it's written out: GCC, seeing the values fit, drops the
                                                      * casts and goes back to its 32-bit multiply (3 cycles; this, 1). A
                                                      * power of 2 is left to GCC: it shifts */
{
#if defined(__bfin__) && !defined(OP1_HOST)
    if (!POW2(a) && !POW2(b)) { int32_t r; __asm__("%0 = %1.L * %2.L (IS);" : "=d"(r) : "d"(a), "d"(b)); return r; }
#endif
    return (int32_t)(int16_t)a * (int16_t)b;
}
AI int32_t mq14(int32_t a, int32_t b)                 /* a b / 2^14 exactly (floor), 0 <= b < 2^15, |a| < 2^29: two 16 x 16
                                                      * (0.19; 0.11 .. 0.18 32-bit ones, the same sum: a >> 14 and a's low
                                                      * 14 bits fit 16) */
{
    return mul16(a >> 14, b) + (mul16(a & 0x3fff, b) >> 14);
}
AI int32_t mix16(int32_t d, int32_t y, int32_t w)     /* d + (y - d) w / 2^15: d, y 16 bits, 0 <= w < 2^15. Two 16 x 16 (0.19):
                                                      * y w - d w is (y - d) w exactly, and each fits */
{
    return d + ((mul16(y, w) - mul16(d, w)) >> 15);
}
AI int32_t lerp8(int32_t a, int32_t b, int32_t fr)   /* a + (b - a) fr / 256: a, b 16 bits, 0 <= fr < 256 (two 16 x 16) */
{
    return a + ((mul16(b, fr) - mul16(a, fr)) >> 8);
}
AI int32_t svf(svf_t *s, int32_t x4, int32_t f, int32_t q, int32_t *hp)   /* Q4 in, low out (Q4); hp too */
{
    s->lo = clampst(s->lo + mq14(s->bd, f));
    const int32_t h = x4 - s->lo - mq14(s->bd, q);
    s->bd = clampst(s->bd + mq14(h, f));
    if (hp) *hp = h;
    return s->lo;
}

#define GRIT_DRIVE 8192                               /* grit's drive into its clip, Q12 (x 2) */
#define GRIT_OUT 26214                                /* and its level after (-2 dB): about the dry loop's loudness */
#define RING_G 28500                                  /* ring's level (-1.2 dB), as loud as 0.7 on the demo loop */
#define GHOST_WET 27000                               /* ghost's level (Q14: x 1.65) */
static const int16_t PUMP_FLOOR[16] = { 32767, 26028, 20675, 16422, 13045, 10362, 8231, 6538, 4915, 4125, 3277, 2603,
                                        2067, 1642, 1304, 1036 };   /* 0 .. -30 dB, 2 dB a step (-16: 0.8's 4915) */
static const uint8_t GRIT_H[7] = { 16, 12, 8, 6, 4, 3, 2 };   /* grit's hold: 2.8 .. 22 kHz */
static const int16_t CR_G[10] = { 362, 511, 722, 1019, 1440, 2033, 2872, 4057, 5731, 8095 };   /* crunch's drive, Q8: +3 .. +30 dB */
static const int16_t CR_OUT[10] = { 10726, 8718, 7251, 6243, 5565, 5134, 4847, 4628, 4523, 4471 };   /* its level after, Q15: each step 2 dB under the dry loop */
static const int16_t PITCH_INC[24] = { 128, 120, 112, 104, 95, 85, 75, 64, 53, 41, 28, 14,
                                       -15, -31, -48, -67, -86, -106, -128, -150, -175, -200, -227, -256 };   /* -12 .. -1, +1 .. +12 semitones */
static const uint8_t THROW_Q[6] = { 1, 2, 3, 4, 6, 8 };   /* throw's time in quarter beats: 1/16 .. 1/2 */
static int32_t kn_mul(int32_t v, int k) { return k <= 2 ? v >> (2 - k) : v << (k - 2); }   /* x 1/4, 1/2, 1, 2, 4 */
#define FL_FLAT 15                                    /* filter: 0..14 low pass 44 Hz .. 5.7 kHz, 15 flat, 16..30 high pass */
static int32_t fl_hz(int k)                           /* the filter's cutoff (Hz), half an octave a step */
{
    return (1000 * exp2_q14((k < FL_FLAT ? k - 9 : k - 25) * 32768)) >> 14;
}
static volatile int32_t lb_now = 22050;               /* the beat (samples), for the label's Hz */
static uint32_t sw_ph[2];                             /* close, thin: a there-and-back is 2^32 */
/* the effects running (0.22: two at once): each slot an effect (it may be fading out), its share 0..32767 (ramps 4
 * blocks), samples since it started, its tracks this block */
typedef struct { int8_t f; uint8_t tr; int32_t wet, t; } slot_t;
static slot_t sl[2] = { { -1, 0, 0, 0 }, { -1, 0, 0, 0 } };
static uint8_t sl_first;                              /* the slot that runs first: the older (press order) */
static int fx_running(int f) { return sl[0].f == f || sl[1].f == f; }
#define FX_MAX_CYCLES 120000u                         /* an FX gets 193k a block; we stay well under */
#ifdef TC_CPU
/* the CPU build (barcpu, Tim: "the more you know about how the CPU performs the better"): the pop-up shows the mode's
 * own cycles a block in thousands, FX mode the effects' (both, and the tails), the juggler the chops' (with Back and the
 * width): the peak of the last 256 blocks (~0.4 s), then the peak since the effects, the newest's orange setting or the
 * length changed. A block is ~580k; too slow is FX_MAX_CYCLES. 0.22: every block counts, the switch too (0.21 skipped
 * 8 there, for the buffer clear 0.22 spreads out) */
static volatile uint32_t cpu_now, cpu_win, cpu_max; static int32_t cpu_who = -1; static uint16_t cpu_n;
static void cpu_note(int32_t who, uint32_t c)
{
    if (who != cpu_who) { cpu_who = who; cpu_now = cpu_win = cpu_max = 0; cpu_n = 0; }
    if (c > cpu_win) cpu_win = c;
    if (c > cpu_max) cpu_max = c;
    if (++cpu_n >= 256) { cpu_now = cpu_win; cpu_win = 0; cpu_n = 0; }
}
#endif
static volatile uint32_t fx_slow;                     /* the effects found too slow (bits): off until s6 is let go (0.22: a
                                                      * mask, so two too slow both stay off) */
static uint8_t fx_over;
static uint8_t tail_cut;                              /* 1 throw, 2 bounce, 4 ghost: an earlier effect's tail, fading for the CPU */
static volatile uint16_t slow_kc;                     /* the block's cycles when an effect was found too slow, in thousands */
#define SVI(f) ((f) == FX_CLOSE ? 0 : (f) == FX_THIN ? 1 : (f) == FX_FILTER ? 2 : 3)   /* each filter effect's own */
static svf_t sv[4][2];                                /* close, thin, filter (its first stage), wah */
static int32_t ap[2][4][2];                           /* phase: 4 allpasses a channel, x1 / y1 */
static int16_t hold[2]; static int hold_n;            /* grit's hold */
static const int16_t CR_PRE[10] = { 32767, 31962, 30825, 29377, 27590, 25390, 22639, 19459, 15488, 11397 };   /* the one-pole before the clip: open .. 3 kHz */
static const int16_t CR_POST[10] = { 32751, 30604, 28641, 26560, 24299, 21788, 18916, 15845, 12273, 8817 };   /* the two after it: open .. 2.2 kHz */
static int32_t cr[2][7];                              /* crunch: its one-poles (Q8) */
AI int32_t mq15(int32_t a, int32_t b)                 /* a b / 2^15 exactly (floor), 0 <= b < 2^15, |a| < 2^30: the same sum
                                                      * as 0.11 .. 0.18, its multiplies 16 x 16 (0.19): a >> 15 and a's low
                                                      * 15 bits fit 16. Crunch's and grit's values stay under 2^27 */
{
    return mul16(a >> 15, b) + (mul16(a & 0x7fff, b) >> 15);
}
AI int32_t lp1(int32_t *st, int32_t x, int32_t k) { *st += mq15(x * 256 - *st, k); return *st >> 8; }   /* |x| < 2^21 (crunch's
                                                      * stay under 2^17); st stays between its inputs */
AI int32_t clip3(int32_t c)                           /* a cubic soft clip: 1.5 c - c^3 / 2, |c| <= 32767 */
{
    if (c > 32767) c = 32767;
    if (c < -32767) c = -32767;
    return (3 * c - (mul16(mul16(c, c) >> 15, c) >> 15)) >> 1;   /* c c >> 15 <= 32766: 16 x 16 both */
}
#define CR_TILT 10290                                 /* crunch's bias: 0.31 of its level, so a fifth of the swing at any drive.
                                                      * The wave sits off centre, even harmonics stay (warm, like a fuzz box's) */
static uint32_t ring_ph; static int32_t ring_env;      /* ring: its phase; the input's envelope (a Q15 peak) */
static svf_t sv2[2];                                  /* filter: the second stage */
/* formant (0.17): a vowel's first three formants (Peterson and Barney's men), three band-passes a channel, the second
 * 6 dB and the third 12 dB under the first. FM_O: each one's frequency, octaves under 4 kHz (Q16); FM_C: its level on
 * the band-pass's peak (Q12, x 1/Q and the makeup in), each vowel as loud as the dry loop; FM_Q: its damping (1/Q, Q14:
 * Q 8, 10, 12). In orange's order (0.20): oo oh ah eh ee, each next to its neighbours in the mouth */
static const int32_t FM_O[5][3] = {                   /* oo 300 870 2240, oh 570 840 2410, ah 730 1090 2440, */
    { -244906, -144239, -54821 }, { -184219, -147557, -47905 }, { -160827, -122924, -46735 },   /* eh 530 1840 2480, */
    { -191099, -73420, -45198 }, { -254867, -52734, -26885 } };                                /* ee 270 2290 3010 Hz */
static const int16_t FM_C[5][3] = { { 4132, 1653, 689 }, { 6254, 2502, 1043 }, { 6779, 2712, 1130 },
                                    { 5973, 2389, 996 }, { 3641, 1456, 607 } };   /* -1 dB on the demo loop (K-weighted) */
static const int16_t FM_Q[3] = { 2048, 1638, 1365 };
static svf_t fm[2][3]; static int32_t fm_o[3], fm_c[3], fm_f[3]; static uint8_t fm_snap;
#define BX_N 12288                                    /* 6/8 and bounce: 12288 stereo frames (48 KB) each, at the pool's end */
static int32_t bo_t, bo_next, bo_sn, bo_rec, bo_pp = -1, bo_pl, bo_pg, bo_live, bo_gain = 32767;   /* bounce */
static uint8_t bo_go;
static int32_t gr_hp[2], gr_lp[2][2];                 /* grit: its band (one-poles) */
#define COMB_N 1024                                   /* comb two octaves down, wobble at twice its depth */
static int16_t comb[2][COMB_N]; static int comb_w;
static int16_t wob[2][COMB_N]; static int wob_w;      /* wobble's own (0.22: it shared comb's) */
#define PS_N 4096                                     /* pitch: a 4096-sample window a channel (Q8 delays) */
static int16_t psb[2][PS_N]; static int ps_w; static int32_t ps_q;
static int32_t echo_w, echo_fill, echo_live, echo_gain = 32767;   /* throw */
/* per track: the volume before us, what we wrote last, ours */
static int16_t vol_base[4], vol_last[4]; static uint8_t vol_ours;
/* sway per track (0.14): each track's pan before us, what we wrote last, ours; held keys, each one's phase and depth */
static int16_t pan_base[4], pan_last[4]; static uint8_t pan_ours, sw_on; static uint32_t sw_tph[4]; static int32_t sw_dep[4];
static uint8_t fd_on, fd_live; static int32_t fd_t[4], fd_dep[4];   /* fade per track (0.14): held keys, each one's clock, depth */

/* an effect starts in a slot: its own state from zero (0.22: only its own, the other slot runs on). Comb's, wobble's and
 * pitch's buffers are already clear: wiped after their last use, a little a block (wipe_run). 0.21 cleared all 20 KB at
 * every switch: ~10,000 stores to SDRAM in one block, which barcpu skipped */
static void fx_start(int f)
{
    switch (f) {
    case FX_CLOSE: case FX_THIN: case FX_FILTER: case FX_WAH:
        for (int c = 0; c < 2; c++) { sv[SVI(f)][c].lo = sv[SVI(f)][c].bd = 0; if (f == FX_FILTER) sv2[c].lo = sv2[c].bd = 0; }
        if (f == FX_CLOSE || f == FX_THIN) sw_ph[f == FX_THIN] = 0;
        break;
    case FX_PHASE: for (int c = 0; c < 2; c++) for (int k = 0; k < 4; k++) ap[c][k][0] = ap[c][k][1] = 0; break;
    case FX_CRUNCH: for (int c = 0; c < 2; c++) for (int j = 0; j < 7; j++) cr[c][j] = 0; break;
    case FX_GRIT: hold_n = 0; for (int c = 0; c < 2; c++) { hold[c] = 0; gr_hp[c] = gr_lp[c][0] = gr_lp[c][1] = 0; } break;
    case FX_RING: ring_ph = 0; ring_env = 0; break;
    case FX_COMB: comb_w = 0; break;
    case FX_WOBBLE: wob_w = 0; break;
    case FX_PITCH: ps_w = 0; ps_q = 0; break;
    case FX_BOUNCE: bo_go = 1; break;
    case FX_FORMANT: for (int c = 0; c < 2; c++) for (int k = 0; k < 3; k++) fm[c][k].lo = fm[c][k].bd = 0; fm_snap = 1; break;   /* at its vowel, no glide in */
    case FX_SWAY: sw_on = 0; for (int t = 0; t < 4; t++) sw_dep[t] = 0; break;
    case FX_FADE: fd_on = fd_live = 0; for (int t = 0; t < 4; t++) fd_dep[t] = 0; break;
    }
}
/* comb's, wobble's and pitch's buffers after use: WP_BLOCK words a block from the end (pitch's 16 KB in 16 blocks); a
 * press meanwhile waits for it (wp_busy), ~23 ms at most. Boot leaves them clear (.bss) */
static uint32_t wp_left[3];                           /* words still to clear: comb, wobble, pitch */
#define WP_BLOCK 256u
static int wp_of(int f) { return f == FX_COMB ? 0 : f == FX_WOBBLE ? 1 : f == FX_PITCH ? 2 : -1; }
static uint32_t *wp_buf(int k) { return k == 0 ? (uint32_t *)comb : k == 1 ? (uint32_t *)wob : (uint32_t *)psb; }
static int wp_busy(int f) { const int k = wp_of(f); return k >= 0 && wp_left[k]; }
static void wp_mark(int f) { const int k = wp_of(f); if (k >= 0) wp_left[k] = k == 2 ? sizeof psb / 4 : sizeof comb / 4; }
#ifndef __clang__
__attribute__((optimize("no-tree-loop-distribute-patterns")))   /* plain stores, not a memset kennel doesn't export */
#endif
static void wipe_run(void)
{
    uint32_t budget = WP_BLOCK;
    for (int k = 0; k < 3 && budget; k++) {
        if (!wp_left[k]) continue;
        const uint32_t n = wp_left[k] < budget ? wp_left[k] : budget;
        uint32_t *w = wp_buf(k) + (wp_left[k] - n);
        for (uint32_t i = 0; i < n; i++) w[i] = 0;
        wp_left[k] -= n; budget -= n;
    }
}
#ifdef OP1_HOST
static void fx_reset(void)                            /* everything from zero (the tests; not the audio thread) */
{
    for (int f = 0; f < FX_N; f++) fx_start(f);
    bo_go = 0; wp_left[0] = wp_left[1] = wp_left[2] = 0;
    for (int c = 0; c < 2; c++) for (int i = 0; i < COMB_N; i++) comb[c][i] = wob[c][i] = 0;
    for (int c = 0; c < 2; c++) for (int i = 0; i < PS_N; i++) psb[c][i] = 0;
}
#endif

static void vols_release(uint8_t keep)               /* give back the tracks not in keep */
{
    for (int t = 0; t < 4; t++) {
        const uint8_t b = (uint8_t)(1u << t);
        if ((vol_ours & b) && !(keep & b)) {
            if (T_VOL[t] == vol_last[t]) T_VOL[t] = vol_base[t];   /* the knob moved meanwhile: theirs stays */
            vol_ours &= (uint8_t)~b;
        }
    }
}
static int32_t vg[4]; static uint8_t vg_on;           /* this block's track gains (0.22: both effects', multiplied) */
static void vols_set(uint8_t tracks, int32_t g)       /* g Q15: track volumes = their own x g (vols_apply writes them) */
{
    for (int t = 0; t < 4; t++) {
        const uint8_t b = (uint8_t)(1u << t);
        if (!(tracks & b)) continue;
        vg[t] = (vg_on & b) ? (int32_t)(((int64_t)vg[t] * g) >> 15) : g; vg_on |= b;
    }
}
static void vols_apply(void)                          /* once a block, after the effects: the gains, the rest given back */
{
    for (int t = 0; t < 4; t++) {
        const uint8_t b = (uint8_t)(1u << t);
        if (!(vg_on & b)) continue;
        if (!(vol_ours & b)) { vol_base[t] = T_VOL[t]; vol_ours |= b; }
        else if (T_VOL[t] != vol_last[t]) vol_base[t] = T_VOL[t];  /* the knob moved: from theirs */
        vol_last[t] = (int16_t)((vol_base[t] * vg[t]) >> 15);
        T_VOL[t] = vol_last[t];
    }
    vols_release(vg_on); vg_on = 0;
}
static void pan_give(int t)                           /* give a track's pan back (the knob moved meanwhile: theirs stays) */
{
    const uint8_t b = (uint8_t)(1u << t);
    if (!(pan_ours & b)) return;
    if (T_PAN[t] == pan_last[t]) T_PAN[t] = pan_base[t];
    pan_ours &= (uint8_t)~b;
}
static void pans_release(void) { for (int t = 0; t < 4; t++) pan_give(t); sw_on = 0; for (int t = 0; t < 4; t++) sw_dep[t] = 0; }
/* sway on tracks (0.14, Tim: "run independently"): each held track's own pan swings once a P, from where it's set, starting
 * when its key goes down (keys held when Sway starts start together); lift a key and it glides back over 4 blocks, press
 * it again and it starts over. wet fades them all, as the effect comes and goes. */
static void sway_tracks(uint8_t tracks, int32_t P, int32_t wet)
{
    const uint32_t inc = (0xFFFFFFFFu / (uint32_t)P + 1u) * 64u;   /* a turn is 2^32 */
    for (int t = 0; t < 4; t++) {
        const uint8_t b = (uint8_t)(1u << t);
        if (tracks & b) { if (!(sw_on & b)) { sw_on |= b; sw_tph[t] = 0; } sw_dep[t] = 32767; }
        else { sw_on &= (uint8_t)~b; if (sw_dep[t] > 0 && (sw_dep[t] -= 8192) <= 0) { sw_dep[t] = 0; pan_give(t); } }
        if (!sw_dep[t]) continue;
        if (!(pan_ours & b)) { pan_base[t] = T_PAN[t]; pan_ours |= b; }
        else if (T_PAN[t] != pan_last[t]) pan_base[t] = T_PAN[t];   /* the knob moved: from theirs */
        const int32_t d = (int32_t)(((int64_t)sw_dep[t] * wet) >> 15);
        int32_t v = pan_base[t] + ((((sinq(sw_tph[t] >> 16) * d) >> 15) * 0x4000) >> 15);
        if (v > 0x4000) v = 0x4000; else if (v < -0x4000) v = -0x4000;
        pan_last[t] = (int16_t)v; T_PAN[t] = pan_last[t];
        sw_tph[t] += inc;
    }
}

/* a level effect's gain (Q15) at sample i of the block; Lb: beat (samples), bp: place in the beat at sample 0 */
static int32_t level_gain(int f, int32_t Lb, int64_t pos, int32_t t)
{
    switch (f) {
    case FX_GATE: {
        if (!kv[FX_GATE]) return 0;                   /* 0.24 (Tim): manual, a mute while held (the slot's fade is the edge) */
        int32_t P = (Lb << (kv[FX_GATE] - 1)) >> 3;   /* 1/16 on-off (orange: manual, 1/32 .. 1/4) */
        if (P < 128) P = 128;
        int64_t r = r64(pos, P); if (r < 0) r += P;
        const int32_t half = P / 2, e = 44;           /* 1 ms edges */
        if (r < e) return (int32_t)q64(r * 32767, e);
        if (r < half) return 32767;
        if (r < half + e) return (int32_t)(32767 - q64((r - half) * 32767, e));
        return 0;
    }
    case FX_PUMP: {                                   /* ducks on every beat, back up over 60 % of it (orange: how deep) */
        const int32_t fl = PUMP_FLOOR[kv[FX_PUMP]];
        int64_t r = r64(pos, Lb); if (r < 0) r += Lb;
        if (r < 88) return (int32_t)(32767 - q64(r * (32767 - fl), 88));
        const int64_t u = q64(r * 32768, Lb * 6 / 10);
        if (u >= 32768) return 32767;
        return fl + (int32_t)(((u * u) >> 15) * (32767 - fl) >> 15);
    }
    case FX_TREM: {                                   /* 1/8 sine, full depth */
        const int64_t P = (Lb << kv[FX_TREM]) >> 3; int64_t r = r64(pos, P); if (r < 0) r += P;   /* orange: 1/32 .. 1/2 */
        return 16383 + (sinq((uint32_t)q64(r * 65536, P) + 0xC000) >> 1);
    }
    case FX_FADE: {                                   /* out over a bar (orange: 1/2 .. 8 bars); held on (0.12, Tim: "fade
                                                      * back up after being faded out for a bit"), out as long, then
                                                      * back up the same curve backwards, up as long, and again */
        const int64_t D = (int64_t)Lb << (kv[FX_FADE] + 1), r = r64(t, 4 * D);
        if (r >= 3 * D) return 32767;
        if (r >= D && r < 2 * D) return 0;
        const int64_t u = q64((r < D ? r : 3 * D - r) * 32767, D);
        const int32_t v = u > 32767 ? 0 : 32767 - (int32_t)u;
        return (int32_t)(((int64_t)v * v) >> 15);
    }
    }
    return 32767;
}

/* fade on tracks (0.14, Tim: "I'd do the same with fade"): each held track fades on its own clock, from when its key went
 * down; lift it and its volume glides back over 4 blocks, press it again and it starts over. Leaves fd_live: still ours. */
static void fade_tracks(uint8_t tracks, int32_t Lb, int32_t wet)
{
    fd_live = 0;
    for (int t = 0; t < 4; t++) {
        const uint8_t b = (uint8_t)(1u << t);
        if (tracks & b) { if (!(fd_on & b)) { fd_on |= b; fd_t[t] = 0; } fd_dep[t] = 32767; }
        else { fd_on &= (uint8_t)~b; if (fd_dep[t] > 0 && (fd_dep[t] -= 8192) < 0) fd_dep[t] = 0; }
        if (!fd_dep[t]) continue;
        const int32_t g = level_gain(FX_FADE, Lb, 0, fd_t[t]), d = fd_dep[t] == 32767 ? wet : (int32_t)(((int64_t)fd_dep[t] * wet) >> 15);
        vols_set(b, 32767 - (int32_t)(((int64_t)(32767 - g) * d) >> 15));
        fd_t[t] += 64; fd_live |= b;
    }
}

static void sway_gains(int32_t Lb, int64_t pos, int32_t *gl, int32_t *gr)   /* autopan once a beat, equal power */
{
    int64_t r = r64(pos, Lb); if (r < 0) r += Lb;
    const int32_t pan = sinq((uint32_t)q64(r * 65536, Lb));                 /* -1..1 Q15 */
    const uint32_t a = (uint32_t)(((int64_t)(pan + 32768) * 16384) >> 16); /* 0..quarter turn */
    *gl = (int32_t)(((int64_t)sinq(a + 0x4000) * 46341) >> 15); *gr = (int32_t)(((int64_t)sinq(a) * 46341) >> 15);
}
/* wobble's delay (Q8 samples) at pos: wow, a sine over 2 beats, +-4 ms (about 40 cents at 120 bpm); flutter, a sine
 * a 1/16, +-0.15 ms; around 5.8 ms, inside comb's 512 */
static int32_t wobble_delay(int32_t Lb, int64_t pos)
{
    const int64_t W = 2 * (int64_t)Lb, F = Lb / 4 > 0 ? Lb / 4 : 1;
    int64_t rw = r64(pos, W); if (rw < 0) rw += W;
    int64_t rf = r64(pos, F); if (rf < 0) rf += F;
    const int32_t k = kv[FX_WOBBLE], c = k <= 4 ? 256 : 40 + 46 * k;   /* orange: depth x k/4; deeper sits further in */
    return (c << 8) + (((((sinq((uint32_t)q64(rw * 65536, W)) * 176) >> 7) + ((sinq((uint32_t)q64(rf * 65536, F)) * 7) >> 7)) * k) >> 2);
}
AI void fx_sample(const int f, int32_t *l, int32_t *r, int32_t fq, int32_t aux)   /* inlined in each effect's own loop */
{
    int32_t in[2] = { *l, *r }, out[2];
    switch (f) {
    case FX_CLOSE:
        for (int c = 0; c < 2; c++) out[c] = svf(&sv[0][c], in[c] * 16, fq, 16384, 0) >> 4;
        break;
    case FX_THIN:
        for (int c = 0; c < 2; c++) { int32_t h; svf(&sv[1][c], in[c] * 16, fq, 16384, &h); out[c] = h >> 4; }
        break;
    case FX_FILTER:                                   /* 4 poles: two stages, Q 0.54 and 1.31 (Butterworth); aux: 1 low, 2 high pass */
        if (aux == 1) for (int c = 0; c < 2; c++) out[c] = svf(&sv2[c], svf(&sv[2][c], in[c] * 16, fq, 30274, 0), fq, 12540, 0) >> 4;
        else if (aux == 2) for (int c = 0; c < 2; c++) { int32_t h, h2; svf(&sv[2][c], in[c] * 16, fq, 30274, &h); svf(&sv2[c], h, fq, 12540, &h2); out[c] = h2 >> 4; }
        else { out[0] = in[0]; out[1] = in[1]; }      /* flat */
        break;
    case FX_WAH:
        for (int c = 0; c < 2; c++) { svf(&sv[3][c], in[c] * 16, fq, 4096, 0); out[c] = ((sv[3][c].bd / 16) * 3 / 4) + in[c] / 8; }
        break;
    case FX_PHASE:                                    /* 4 first-order allpasses, aux = the coefficient (Q15) */
        for (int c = 0; c < 2; c++) {
            int32_t v = in[c];
            for (int k = 0; k < 4; k++) {                /* y = x1 + a (y1 - x): a Q14 <= 14746, |y1 - x| <= 2^17 */
                const int32_t y = ap[c][k][0] + (((aux >> 1) * (ap[c][k][1] - v)) >> 14);
                ap[c][k][0] = v; ap[c][k][1] = y > 65535 ? 65535 : y < -65535 ? -65535 : y; v = ap[c][k][1];
            }
            out[c] = (in[c] + v) >> 1;
        }
        break;
    case FX_GATE: case FX_PUMP: case FX_TREM: case FX_FADE:   /* aux: the gain (Q15) */
        for (int c = 0; c < 2; c++) out[c] = mul16(in[c], aux) >> 15;   /* 16 x 15 bits: one 16 x 16 */
        break;
    case FX_GRIT: {                                   /* lo-fi: a narrow band, driven, 1/6 of the sample rate, 5 companded */
        int32_t v[2];                                 /* bits; 32-bit only (0.2's Grit divided in 64 bits: too slow) */
        for (int c = 0; c < 2; c++) {
            gr_hp[c] += (mul16(in[c], 1147) - mul16(gr_hp[c], 1147)) >> 15;  /* below 250 Hz: taken off (it stays between
                                                                              * its inputs: 16 bits) */
            const int32_t b = in[c] - gr_hp[c];
            gr_lp[c][0] += ((b - gr_lp[c][0]) * 12291) >> 15;                /* above 3.3 kHz, twice */
            gr_lp[c][1] += ((gr_lp[c][0] - gr_lp[c][1]) * 12291) >> 15;
            int32_t n = (gr_lp[c][1] * GRIT_DRIVE) >> 12;                    /* drive into a cubic soft clip */
            if (n > 32767) n = 32767;
            if (n < -32767) n = -32767;
            v[c] = (n - (mul16(mul16(mul16(n, n) >> 15, n) >> 15, 10923) >> 15)) * 3 >> 1;   /* n - n^3/3, x 1.5 */
        }
        if (hold_n-- <= 0) { hold_n = aux - 1; for (int c = 0; c < 2; c++) hold[c] = (int16_t)((grit_q(v[c]) * GRIT_OUT) >> 15); }   /* aux: the hold */
        out[0] = hold[0]; out[1] = hold[1];
        break;
    }
    case FX_RING: {                                   /* aux: the sine's step (a turn = 2^32) */
        const int32_t s = mul16(sinq(ring_ph >> 16), RING_G) >> 15; ring_ph += (uint32_t)aux;   /* |sinq| <= 32767 */
        for (int c = 0; c < 2; c++) out[c] = mul16(in[c], s) >> 15;
        break;
    }
    case FX_COMB: {                                   /* aux: the delay (Q8 samples), read between two */
        const int32_t di = aux >> 8, fr = aux & 255;
        const int a = (comb_w - di) & (COMB_N - 1), b = (a - 1) & (COMB_N - 1);
        for (int c = 0; c < 2; c++) {
            const int32_t d = lerp8(comb[c][a], comb[c][b], fr);
            const int32_t y = in[c] + (d * 3 >> 2);
            comb[c][comb_w] = sat16(y); out[c] = y >> 1;
        }
        comb_w = (comb_w + 1) & (COMB_N - 1);
        break;
    }
    case FX_SWAY: {                                   /* aux: the left gain, fq: the right (Q15, x sqrt 2 in) */
        const int32_t m = (in[0] + in[1]) >> 1;
        out[0] = (m * aux) >> 15; out[1] = (m * fq) >> 15;   /* 16 bits x 46341 at most: fits */
        break;
    }
    case FX_WOBBLE: {                                 /* aux: the delay (Q8 samples), in its own buffer */
        for (int c = 0; c < 2; c++) wob[c][wob_w] = sat16(in[c]);
        const int32_t di = aux >> 8, fr = aux & 255;
        const int a = (wob_w - di) & (COMB_N - 1), b = (a - 1) & (COMB_N - 1);
        for (int c = 0; c < 2; c++) out[c] = lerp8(wob[c][a], wob[c][b], fr);
        wob_w = (wob_w + 1) & (COMB_N - 1);
        break;
    }
    case FX_PITCH: {                                  /* two taps half a window apart, triangle crossfade */
        for (int c = 0; c < 2; c++) psb[c][ps_w] = sat16(in[c]);
        const int32_t W8 = PS_N << 8;
        for (int c = 0; c < 2; c++) {
            int32_t acc = 0;
            for (int k = 0; k < 2; k++) {
                const int32_t d = (ps_q + k * (W8 / 2)) & (W8 - 1);               /* delay, Q8 */
                const int32_t g = (((d < W8 / 2 ? d : W8 - d) >> 4) * 32767) >> 15;   /* W8 / 2 = 2^19 */
                const int32_t di = d >> 8, fr = d & 255;
                const int a = (ps_w - di) & (PS_N - 1), b = (a - 1) & (PS_N - 1);
                const int32_t v = lerp8(psb[c][a], psb[c][b], fr);
                acc += mul16(v, g) >> 15;                 /* v between two int16s, g <= 32767 */
            }
            out[c] = acc;
        }
        ps_w = (ps_w + 1) & (PS_N - 1);
        ps_q += aux;                                  /* aux: up, the delay shrinks (-256: an octave); down, it grows (128) */
        if (ps_q < 0) ps_q += W8;
        if (ps_q >= W8) ps_q -= W8;
        break;
    }
    default: out[0] = in[0]; out[1] = in[1];
    }
    *l = out[0]; *r = out[1];
}

/* ghost (Tim: "some kind of ghosty reverb"): a dark, slow, wide reverb. A narrow band in, three diffusers, then four
 * delay lines mixed by a Hadamard matrix, darker each time round, two of them wandering a little. Like throw, it sends
 * while held and rings on after; s6 up fades it. 0.23 (Tim: "lighter Ghost"): its 26 KB is its own (.bss, in the code
 * arena: heap 0, SDRAM bank 0) instead of the pool's last 26 KB (bank 2, beside the display: a cold line ~1.8x as slow,
 * kennel's K1b), and a block runs as 4 runs of 16 samples, each stage on its own over a run, the rings read and
 * written as straight runs. The sums and their order are 0.22's: bit for bit the same sound */
#define GH_MOD 20
static const int16_t GH_AP[3] = { 211, 337, 563 };              /* diffusers */
static const int16_t GH_N[4] = { 2203, 2687, 3163, 3709 };      /* 50 .. 84 ms, primes */
static const int16_t GH_G[10][4] = {                 /* 1 .. 10 s to -60 dB, before the darkening (orange) */
    { 23205, 21511, 19965, 18329 }, { 27575, 26549, 25578, 24507 }, { 29208, 28479, 27780, 26999 },
    { 30060, 29495, 28951, 28338 }, { 30583, 30123, 29677, 29173 }, { 30937, 30548, 30171, 29744 },
    { 31192, 30856, 30529, 30158 }, { 31385, 31089, 30800, 30473 }, { 31535, 31271, 31013, 30720 },
    { 31657, 31417, 31184, 30919 } };
#define GH_LEN (211 + 337 + 563 + 2203 + 2687 + 3163 + 3709 + 4 * GH_MOD)
#define GH_BYTES ((uint32_t)(GH_LEN * 2 + 3) & ~3u)
#define GH_WORDS (GH_BYTES / 4)
static int16_t gh_buf[GH_WORDS * 2] __attribute__((aligned(32)));   /* 0.23: Ghost's own (was the pool's end) */
#define GH_RUN 16                                     /* a run: 16 samples, one cache line of each row below */
static struct {                                       /* 0.23: together, one address for all (it was 17 apart) */
    int16_t ws[5][GH_RUN];                            /* a run's rows: the four lines' outputs, the input */
    int32_t apw[3], w[4], lp[4], hp, lo;              /* the diffusers' and lines' places, the lines' lowpasses, the band */
    uint32_t ph[2];                                   /* the wanderings' phases */
} gh __attribute__((aligned(32)));
static const int16_t GH_APO[3] = { 0, 211, 548 }, GH_LNO[4] = { 1111, 3334, 6041, 9224 };   /* where each ring starts */
#define GH_APB(k) (gh_buf + GH_APO[k])
#define GH_LNB(j) (gh_buf + GH_LNO[j])
static int32_t gh_live, gh_gain = 32767; static uint8_t gh_init;
/* SDRAM behind a data cache that doesn't allocate on a write miss (kennel docs/father-redesign.md): a store to a line
 * that isn't in the cache goes out on its own, ~100 cycles. Throw, 6/8 and bounce write far from where they read, so
 * every store missed (128 a block each). Reading one word of each 32-byte line a block will write brings the lines in
 * first, and the stores hit (Father's fix; 0.11). Ghost reads each place 2 .. 20 samples before writing it, so only its
 * first run's writes need it (0.23) */
static volatile int32_t touch_sink;
static void touch(const int16_t *p, int32_t n)        /* n int16s from p: a read a line */
{
    if (n <= 0) return;
    int32_t a = 0;
    for (int32_t k = 0; k < n; k += 16) a += p[k];
    touch_sink = a + p[n - 1];
}
static void touch_frames(const int16_t *buf, int32_t w, int32_t n, int32_t size)   /* stereo frames [w, w + n) of a ring */
{
    const int32_t a = size - w < n ? size - w : n;
    touch(buf + 2 * w, 2 * a); touch(buf, 2 * (n - a));
}
static int16_t *bo_mem(void)                         /* bounce's 48 KB at the pool's end (0.23: Ghost's slice left it) */
{
    if (!tc_echo.ptr || tc_echo.size < 128 * 1024) return 0;
    return (int16_t *)((uint8_t *)tc_echo.ptr + ((tc_echo.size - BX_N * 4) & ~3u));
}
static uint32_t *lp_mem(void)                        /* 0.24: Record's loop, a word a tick, in 6/8's 48 KB before bounce's */
{
    int16_t *b = bo_mem();
    if (!b || tc_echo.size < 192 * 1024) return 0;
    return (uint32_t *)((uint8_t *)b - BX_N * 4);
}
static int32_t echo_cap(void)                         /* throw: the rest, in stereo frames */
{
    if (lp_mem()) return (int32_t)(((uint8_t *)lp_mem() - (uint8_t *)tc_echo.ptr) / 4);
    if (bo_mem()) return (int32_t)(((uint8_t *)bo_mem() - (uint8_t *)tc_echo.ptr) / 4);
    return (int32_t)(tc_echo.size / 4);
}
/* 0.21: the wipe is spread over 16 blocks. All at once it was 12,953 stores to SDRAM in one block: barcpu read 211k
 * there (Echo held as Ghost's tail ended), a third of the OP-1's block. Ghost waits for it, ~23 ms at most; nothing
 * else uses its memory. The first use wipes nothing: .bss starts clear and only Ghost writes there */
#define GH_WIPE ((GH_WORDS + 15) / 16)                /* a block's share */
static uint32_t gh_wipe;                              /* words still to clear, from the end */
static void gh_reset(void)
{
    for (int k = 0; k < 3; k++) gh.apw[k] = 0;
    for (int j = 0; j < 4; j++) { gh.w[j] = 0; gh.lp[j] = 0; }
    gh.hp = gh.lo = 0;
}
static void gh_clear(void) { gh_wipe = GH_WORDS; gh_reset(); }
typedef uint32_t gh_word __attribute__((may_alias));
#ifndef __clang__
__attribute__((optimize("no-tree-loop-distribute-patterns")))   /* plain stores, not a memset kennel doesn't export */
#endif
static int gh_wiping(int16_t *m)                      /* 1 while this block went to the wipe */
{
    if (!gh_wipe) return 0;
    const uint32_t n = gh_wipe < GH_WIPE ? gh_wipe : GH_WIPE;
    gh_word *w = (gh_word *)m + (gh_wipe - n);
    for (uint32_t i = 0; i < n; i++) w[i] = 0;
    gh_wipe -= n;
    return 1;
}
AI int32_t gh_sat(int32_t v)                          /* sat16 without branches (GCC's has two jumps): a saturating
                                                      * shift up and back down, exactly the same */
{
#if defined(__bfin__) && !defined(OP1_HOST)
    int32_t r; __asm__("%0 = %1 << 16 (S); %0 >>>= 16;" : "=d"(r) : "d"(v)); return r;
#else
    return sat16(v);
#endif
}
AI int32_t gh_x5(int32_t v)                           /* 5 v in the data registers (GCC takes a pointer register for it:
                                                      * a move there and back, and a stall) */
{
#if defined(__bfin__) && !defined(OP1_HOST)
    int32_t r; __asm__("%0 = %1 << 2; %0 = %0 + %1;" : "=&d"(r) : "d"(v)); return r;
#else
    return v * 5;
#endif
}
__attribute__((noinline)) static void gh_touch(const int16_t *b, int32_t p, int32_t n, int32_t S)   /* n samples from p of a ring of S */
{
    const int32_t a = S - p < n ? S - p : n;
    touch(b + p, a); touch(b, n - a);
}
/* The order a block's reads and writes can take (0.23): a line's reads lead its writes by 2 .. 20 samples (lines 0
 * and 2: di = N + 1 .. N + 18 behind, of N + 20; the sample they mix with is one more), so no read meets a write of
 * its own block, and each place read holds what 0.22 read there. So a run's stages go one after another: the band in,
 * each diffuser, each line's output, the writes back, the wet out. A run is up to 16 samples and stops where any ring
 * wraps, so inside it every ring is a straight run. Lines 0 and 2 read one new sample a sample: the other they mix
 * with (rb = ra - 1) is the one read before it */
static void ghost_run(int32_t send, int32_t duck)    /* send 0..32767; duck: the dry's gain while held (Q15) */
{
    int16_t *const m = gh_buf;
    if (!gh_init) { gh_reset(); gh_wipe = 0; gh_init = 1; }
    if (gh_wiping(m)) return;
    const int gk = kv[FX_GHOST];
    if (send) gh_live = (gk + 1) * 66150;              /* 1.5 times its decay after the last send: under -80 dB */
    if (gh_live <= 0) return;
    const int32_t d0 = ((GH_N[0] + GH_MOD / 2) << 8) + ((sinq(gh.ph[0] >> 16) * 9) >> 7);   /* +-9 samples, Q8 */
    const int32_t d2 = ((GH_N[2] + GH_MOD / 2) << 8) + ((sinq(gh.ph[1] >> 16) * 9) >> 7);
    gh.ph[0] += 3116530u; gh.ph[1] += 2306232u;        /* 0.5 Hz, 0.37 Hz */
    int32_t rd[4], pv[4], fr[4];                       /* each line's read place; lines 0 and 2: the sample before, Q8 */
    for (int j = 0; j < 4; j++) {
        const int32_t S = GH_N[j] + GH_MOD, d = j == 0 ? d0 : j == 2 ? d2 : GH_N[j] << 8;
        int32_t ra = gh.w[j] - (d >> 8); if (ra < 0) ra += S;
        rd[j] = ra; fr[j] = d & 255; pv[j] = GH_LNB(j)[ra ? ra - 1 : S - 1];
        gh_touch(GH_LNB(j), gh.w[j], GH_RUN, S);        /* the first run's writes: lines no read brings in */
    }
    touch(gh.ws[0], 5 * GH_RUN);                       /* the rows: written before they're read */
    const int16_t *const G = GH_G[gk]; const int32_t gain = gh_gain;
    int32_t hp = gh.hp, lo = gh.lo;
    if (!send) hp = lo = 0;                            /* nothing sent: nothing in (no rounding's DC either) */
    int16_t *const X = gh.ws[4];
    for (int i = 0; i < 64; ) {
        int32_t n = 64 - i; if (n > GH_RUN) n = GH_RUN;
        for (int k = 0; k < 3; k++) { const int32_t u = GH_AP[k] - gh.apw[k]; if (n > u) n = u; }
        for (int j = 0; j < 4; j++) {
            const int32_t S = GH_N[j] + GH_MOD; int32_t u = S - gh.w[j]; if (n > u) n = u;
            u = S - rd[j]; if (n > u) n = u;
        }
        int16_t *const L = OUT_L + i, *const R = OUT_R + i;
        if (send) for (int t = 0; t < n; t++) {        /* the band in */
            int32_t s = mul16((L[t] + R[t]) >> 1, send) >> 15;
            hp += ((s * 128 - hp) * 171) >> 12; s -= hp >> 7;    /* 300 Hz .. (Q7: no DC left) */
            lo += ((s - lo) * 11397) >> 15; X[t] = (int16_t)gh_sat(lo);   /* .. 3 kHz */
        } else for (int t = 0; t < n; t++) X[t] = 0;
        for (int k = 0; k < 3; k++) {                  /* allpasses, g 0.625, one after another */
            int16_t *const p = GH_APB(k) + gh.apw[k];
            for (int t = 0; t < n; t++) {
                const int32_t z = p[t], v = X[t] - (mul16(z, 20480) >> 15);
                p[t] = (int16_t)gh_sat(v); X[t] = (int16_t)gh_sat(z + (gh_x5(v) >> 3));   /* v 20480 >> 15, exactly */
            }
        }
        for (int j = 0; j < 4; j += 2) {               /* lines 0 and 2 wander: read between two samples */
            const int16_t *const p = GH_LNB(j) + rd[j]; int16_t *const o = gh.ws[j];
            int32_t y = pv[j], lp = gh.lp[j]; const int32_t f = fr[j];
            for (int t = 0; t < n; t++) {
                const int32_t a = p[t], v = lerp8(a, y, f); y = a;
                lp += (mul16(v, 9830) - mul16(lp, 9830) + 16384) >> 15; o[t] = (int16_t)lp;   /* 2.5 kHz: darker each
                                                      * time round (it stays between its inputs: 16 bits) */
            }
            pv[j] = y; gh.lp[j] = lp;
        }
        for (int j = 1; j < 4; j += 2) {
            const int16_t *const p = GH_LNB(j) + rd[j]; int16_t *const o = gh.ws[j]; int32_t lp = gh.lp[j];
            for (int t = 0; t < n; t++) { lp += (mul16(p[t], 9830) - mul16(lp, 9830) + 16384) >> 15; o[t] = (int16_t)lp; }
            gh.lp[j] = lp;
        }
        {                                              /* Hadamard / 2 back into the lines, rounded (no creeping DC) */
            int16_t *const q0 = GH_LNB(0) + gh.w[0], *const q2 = GH_LNB(2) + gh.w[2];
            const int32_t g0 = G[0], g2 = G[2];
            for (int t = 0; t < n; t++) {              /* lines 0 and 2: o0 + o1 and o2 + o3 */
                const int32_t a = gh.ws[0][t] + gh.ws[1][t], c = gh.ws[2][t] + gh.ws[3][t], in4 = X[t] >> 1;
                q0[t] = (int16_t)gh_sat(in4 + ((((a + c) >> 1) * g0 + 16384) >> 15));
                q2[t] = (int16_t)gh_sat(in4 + ((((a - c) >> 1) * g2 + 16384) >> 15));
            }
            int16_t *const q1 = GH_LNB(1) + gh.w[1], *const q3 = GH_LNB(3) + gh.w[3];
            const int32_t g1 = G[1], g3 = G[3];
            for (int t = 0; t < n; t++) {              /* lines 1 and 3: o0 - o1 and o2 - o3 */
                const int32_t b = gh.ws[0][t] - gh.ws[1][t], e = gh.ws[2][t] - gh.ws[3][t], in4 = X[t] >> 1;
                q1[t] = (int16_t)gh_sat(in4 + ((((b + e) >> 1) * g1 + 16384) >> 15));
                q3[t] = (int16_t)gh_sat(in4 + ((((b - e) >> 1) * g3 + 16384) >> 15));
            }
        }
        for (int t = 0; t < n; t++) {                  /* the wet out */
            const int32_t wl = ((gh.ws[0][t] + gh.ws[2][t]) * gain) >> 15, wr = ((gh.ws[1][t] + gh.ws[3][t]) * gain) >> 15;
            L[t] = (int16_t)gh_sat((mul16(L[t], duck) >> 15) + ((wl * GHOST_WET) >> 14));   /* |wl| < 2^16: fits */
            R[t] = (int16_t)gh_sat((mul16(R[t], duck) >> 15) + ((wr * GHOST_WET) >> 14));
        }
        i += n;
        for (int k = 0; k < 3; k++) { gh.apw[k] += n; if (gh.apw[k] >= GH_AP[k]) gh.apw[k] = 0; }
        for (int j = 0; j < 4; j++) {
            const int32_t S = GH_N[j] + GH_MOD;
            gh.w[j] += n; if (gh.w[j] >= S) gh.w[j] = 0;
            rd[j] += n; if (rd[j] >= S) rd[j] = 0;
        }
    }
    gh.hp = hp; gh.lo = lo;
    gh_live -= 64;
    if (gh_live <= 0) gh_clear();
}

static int32_t echo_d;                                /* throw's delay last block: a change crossfades over a block */
static int32_t echo_tap(const int16_t *buf, int32_t cap, int32_t D, int ch)
{
    if (echo_fill < D) return 0;
    int32_t rd = echo_w - D; if (rd < 0) rd += cap;
    return buf[2 * rd + ch];
}
static void echo_run(int32_t Lb, int32_t send)       /* throw: 1/8 dotted (orange: 1/16 .. 1/2), rings on after the key */
{
    int16_t *buf = (int16_t *)tc_echo.ptr;
    const int32_t cap = echo_cap();
    if (bk_ring) { echo_live = 0; echo_fill = 0; echo_d = 0; return; }   /* Back's ring has the memory: Throw stops */
    if (!buf || cap < 256) return;
    int32_t D = (Lb * THROW_Q[kv[FX_THROW]]) >> 2;
    while (D > cap - 64) D >>= 1;                      /* too long for the buffer: half, still in time */
    if (D < 64) D = 64;
    if (send) echo_live = 12 * D;                      /* ~12 repeats after the last send: -40 dB */
    if (echo_live <= 0) { echo_fill = 0; echo_d = 0; return; }
    const int32_t D0 = echo_d > 0 ? echo_d : D; echo_d = D;
    touch_frames(buf, echo_w, 64, cap);
    for (int i = 0; i < 64; i++) {
        int32_t yl = echo_tap(buf, cap, D, 0), yr = echo_tap(buf, cap, D, 1);
        if (D0 != D) {
            const int32_t zl = echo_tap(buf, cap, D0, 0), zr = echo_tap(buf, cap, D0, 1);
            yl = zl + (((yl - zl) * i) >> 6); yr = zr + (((yr - zr) * i) >> 6);
        }
        buf[2 * echo_w] = sat16((mul16(OUT_L[i], send) >> 15) + (mul16(yl, 115) >> 8));   /* send <= 32767; yl a buffer's */
        buf[2 * echo_w + 1] = sat16((mul16(OUT_R[i], send) >> 15) + (mul16(yr, 115) >> 8));   /* int16, or between two */
        if (++echo_w >= cap) echo_w = 0;
        if (echo_fill < cap) echo_fill++;
        OUT_L[i] = sat16(OUT_L[i] + (mul16(yl, echo_gain) >> 15) * 3 / 4);
        OUT_R[i] = sat16(OUT_R[i] + (mul16(yr, echo_gain) >> 15) * 3 / 4);
    }
    echo_live -= 64;
}

/* Back's ring (0.12): Throw's memory, C stereo frames. Each sample reads one index, then writes the head's sound there;
 * the index walks one way through a step and back the other way through the next, so each step reads the last one's
 * recording backwards. The head reads a step ahead (ahead()), so from the second step each plays its own tape
 * backwards, in phase. A step's first samples are muted when the head jumped in its first block (the head jumps a block
 * at a time: those were the next tape's), then it fades in over 32 and out over its last 16; at full level it's exact */
static int throw_busy(void) { return cur.fx == FX_THROW || cur.fx2 == FX_THROW || fx_running(FX_THROW) || echo_live > 0; }
static void bk_flip(int32_t at, int32_t nxt, int32_t k, int32_t C)   /* a step starts at at: the ring turns round */
{
    int32_t b = (bk_base + bk_dir * (at - bk_bcur - 1)) % C; if (b < 0) b += C;
    bk_base = b; bk_idx = b; bk_dir = (int8_t)-bk_dir; bk_bcur = at; bk_bnext = nxt; bk_mute = k;
}
static void back_run(void)                            /* after chop_block, before the effects (they take its sound) */
{
    if (!bk_go) { bk_ring = 0; bk_was = 0; bk_fresh = 1; bk_rec0 = BK_NONE; return; }
    bk_go = 0;
    const int32_t from = bk_from;
    int mode = 0;                                     /* 0 live; 1 backwards; 2 backwards into live (32 samples);
                                                      * 3 live fading out over 16 (the head jumps next block) */
    if (!active) { if (bk_was) mode = 2; bk_on = bk_rel = bk_aimed = 0; bk_from = BK_NONE; }   /* stopped */
    else {
        if (bk_rel) {                                 /* let go: backwards till the head plays forward again */
            const int32_t xe = bk_x + 63, fwd = cur.on ? xe - material(xe, 0) : 0;
            if (!(watch && pend_ahead) && play_off - fwd <= 2 && fwd - play_off <= 2) {
                bk_rel = 0; bk_aimed = 0; bk_from = BK_NONE; if (bk_was) mode = 2;
            }
        }
        if (!mode && (bk_on || bk_rel)) {
            if (bk_x + 63 >= bk_from) mode = 1;
            else if (bk_from < bk_x + 128 && watch && pend_x == bk_x + 64) mode = 3;
        }
    }
    bk_ring = bk_can && (mode || bk_on || bk_rel || !throw_busy());
    if (!bk_ring) { bk_was = 0; bk_fresh = 1; bk_rec0 = BK_NONE; return; }
    int16_t *const m = (int16_t *)tc_echo.ptr; const int32_t C = echo_cap();
    if (bk_fresh || bk_glen != cur.len) {             /* the grid: once a step (the loop finds the next), or anew */
        int32_t s0, s1; step_at(bk_x, &s0, &s1);
        if (bk_fresh) {                               /* the ring starts, in the step it's in, going up */
            bk_fresh = 0; bk_rec0 = bk_x; bk_bcur = s0; bk_bnext = s1; bk_dir = 1; bk_base = 0; bk_idx = (bk_x - s0) % C; bk_mute = 0;
        } else if (s0 > bk_bcur) bk_flip(bk_x, s1, 0, C);   /* a new length: a step starts here */
        else bk_bnext = s1;
        bk_glen = cur.len;
    }
    const int jump = bk_jump;
    int32_t idx = bk_idx, bnext = bk_bnext, bcur = bk_bcur, mute = bk_mute, dir = bk_dir;   /* in registers */
    for (int i = 0; i < 64; i++) {
        const int32_t xv = bk_x + i;
        if (xv == bnext) {
            int32_t c0, c1; step_at(xv, &c0, &c1); bk_idx = idx; bk_flip(xv, c1, jump ? i : 0, C);
            idx = bk_idx; bnext = bk_bnext; bcur = bk_bcur; mute = bk_mute; dir = bk_dir;
        }
        int16_t *const q = m + 2 * idx;
        int32_t l = q[0], r = q[1];                   /* the read allocates the line: the writes hit the cache */
        q[0] = OUT_L[i]; q[1] = OUT_R[i];
        if (dir > 0) { if (++idx >= C) idx = 0; } else if (--idx < 0) idx = C - 1;
        if (!mode) continue;
        if (mode == 3) {
            if (i >= 48) { OUT_L[i] = (int16_t)(mul16(OUT_L[i], 63 - i) >> 4); OUT_R[i] = (int16_t)(mul16(OUT_R[i], 63 - i) >> 4); }
            continue;
        }
        if (xv < from) { if (!jump) continue; l = r = 0; }   /* the first step's block, before it: the head's ahead */
        else {
            const int32_t u = xv - bcur - mute, left = bnext - 1 - xv - (bcur == from ? bk_tail : 0);
            if (u < 0 || left < 0) l = r = 0;
            else if (u < 32 || left < 16) { const int32_t g = mul16(u < 32 ? u : 32, left < 16 ? left : 16); l = mul16(l, g) >> 9; r = mul16(r, g) >> 9; }
        }
        if (mode == 2) {
            if (i >= 32) continue;
            l = (mul16(l, 32 - i) + mul16(OUT_L[i], i)) >> 5; r = (mul16(r, 32 - i) + mul16(OUT_R[i], i)) >> 5;
        }
        OUT_L[i] = (int16_t)l; OUT_R[i] = (int16_t)r;
    }
    bk_idx = idx;
    bk_was = mode == 1;
}

/* bounce (Tim, after 0.9: a Throw variation): the hit you press on comes back like a dropped ball. The first bounce a
 * quarter of the length on (orange 1/2 .. 4 bars: 1 bar, a beat), each gap 3/4 of the last and each 1.7 dB quieter,
 * each replaying the hit's start for its gap (at most 279 ms), till the gaps are under 14 ms. Held on (0.12), it bounces
 * back: the drop run backwards, gaps growing and louder, back to the hit at twice the length, then it drops again. Let
 * go while it drops, it rests at the bottom; let go while it rises (0.13, Tim), it rises to the hit and stops there.
 * s6 up fades it. The hit is kept in its own 48 KB, before ghost's slice (0.22: 6/8 has its own). */
#define BO_L0 29491                                   /* the first bounce: -0.9 dB */
#define BO_RL 26870                                   /* each next: x 0.82 */
static int32_t bo_tk[32], bo_gk[32], bo_lk[32], bo_K, bo_k, bo_T0, bo_P; static uint8_t bo_ph;   /* the drop's bounces */
static int bo_held(void) { return cur.on && (cur.fx == FX_BOUNCE || cur.fx2 == FX_BOUNCE); }
static void bounce_run(int32_t Lb)
{
    int16_t *m = bo_mem(); if (!m) { bo_go = 0; bo_live = 0; return; }
    if (bo_go) {
        bo_go = 0;
        const int32_t g0 = (Lb << kv[FX_BOUNCE]) >> 1;   /* a quarter of 1/2, 1, 2, 4 bars */
        bo_t = 0; bo_rec = 0; bo_sn = g0 < BX_N ? g0 : BX_N; bo_pp = -1; bo_live = 1;
        int32_t gap = g0, t = g0, lev = BO_L0; bo_K = 0;   /* the drop: when each bounce comes, its gap, its level */
        for (;;) {
            bo_tk[bo_K] = t; bo_gk[bo_K] = gap; bo_lk[bo_K] = lev; bo_K++;
            lev = (lev * BO_RL) >> 15; gap -= gap >> 2;
            if (gap < 600 || bo_K == 32) break;
            t += gap;
        }
        bo_P = 4 * g0; bo_T0 = 0; bo_ph = 0; bo_k = 0; bo_next = bo_tk[0];
    }
    if (!bo_live) return;
    if (bo_rec < bo_sn) touch_frames(m, bo_rec, bo_sn - bo_rec < 64 ? bo_sn - bo_rec : 64, BX_N);
    for (int i = 0; i < 64; i++) {
        if (bo_rec < bo_sn) { m[2 * bo_rec] = OUT_L[i]; m[2 * bo_rec + 1] = OUT_R[i]; bo_rec++; }
        if (bo_t == bo_next) {                         /* a bounce: the hit again, for its gap */
            int32_t len, lev;
            if (bo_ph == 0) {                          /* falling: each gap 3/4 of the last, quieter */
                len = bo_gk[bo_k]; lev = bo_lk[bo_k];
                if (++bo_k < bo_K) bo_next = bo_T0 + bo_tk[bo_k];
                else { bo_ph = 1; bo_k = bo_K - 1; bo_next = bo_T0 + 2 * bo_P - bo_tk[bo_k]; }   /* the drop run backwards */
            } else if (bo_ph == 1 && bo_k == bo_K - 1 && !bo_held()) { len = 0; lev = 0; bo_next = -1; }   /* let go: it rests */
            else if (bo_ph == 1) {                     /* rising (0.12, Tim: "bounce back if it stays held") */
                len = bo_gk[bo_k]; lev = bo_lk[bo_k];
                if (--bo_k >= 0) bo_next = bo_T0 + 2 * bo_P - bo_tk[bo_k];
                else { bo_ph = 2; bo_next = bo_T0 + 2 * bo_P; }
            } else {                                   /* back at the top: the hit; held, it drops again */
                len = bo_gk[0]; lev = 32767;
                if (!bo_held()) bo_next = -1;          /* let go while rising (0.13, Tim: "it should just rise") */
                else { bo_T0 += 2 * bo_P; bo_ph = 0; bo_k = 0; bo_next = bo_T0 + bo_tk[0]; }
            }
            if (len) { bo_pp = 0; bo_pl = len < bo_sn ? len : bo_sn; bo_pg = lev; }
        }
        if (bo_pp >= 0) {
            int32_t g = bo_pg; const int32_t left = bo_pl - bo_pp;
            if (bo_pp < 32) g = mul16(g, bo_pp) >> 5;  /* 0.7 ms in, 3 ms out: no clicks (g <= 32767 throughout) */
            if (left < 128) g = mul16(g, left) >> 7;
            g = mul16(g, bo_gain) >> 15;
            OUT_L[i] = sat16(OUT_L[i] + (mul16(m[2 * bo_pp], g) >> 15));
            OUT_R[i] = sat16(OUT_R[i] + (mul16(m[2 * bo_pp + 1], g) >> 15));
            if (++bo_pp >= bo_pl) bo_pp = -1;
        }
        bo_t++;
    }
    if (bo_next < 0 && bo_pp < 0) bo_live = 0;
}

static uint32_t ring_step(int32_t Lb, int32_t env, int k)   /* ring's sine: a beat / 2^n in 700..1400 Hz, moved k - 36
                                                      * semitones (orange); loud: up to half an octave higher */
{
    int32_t P = Lb; while (P > 63) P >>= 1;
    int32_t o = log2_q16((uint32_t)env + 1) - (8 << 16);   /* -42 dBFS and under: the base */
    if (o < 0) o = 0;
    o = o / 14 + (k - 36) * 65536 / 12;                     /* 0 dBFS: half an octave (0.7: 1.5, Tim: too high) */
    return ((0xFFFFFFFFu / (uint32_t)P) >> 14) * (uint32_t)exp2_q14(o);
}
static int32_t comb_dq8(int32_t Lb, int k)            /* comb's delay (Q8 samples): a beat / 2^n in 100..200 (220..440 Hz),
                                                      * moved k - 24 semitones (orange) */
{
    int32_t D = Lb; while (D > 200) D >>= 1;
    return (D * exp2_q14(-(k - 24) * 65536 / 12)) >> 6;
}

/* crunch, a warm fuzz (Tim, after 0.9: "woofy", not "rippy"). Its own block loop (0.11), the per-step numbers read once.
 * 0.11 (Tim: the top end it cuts "is good at full distortion but should happen less as you lower" it): the 3 kHz before
 * the clip and the two 2.2 kHz poles after it open up as the drive comes down, till at +3 dB they're open. Above 4 kHz
 * the loop is then 3.7 dB under dry at +3 dB, down in even steps to 0.10's 12.5 dB at +30 (default +15: 7.6). */
static void crunch_run(int k, int32_t w0)
{
    const int32_t g = CR_G[k], go = CR_OUT[k], kp = CR_PRE[k], ko = CR_POST[k];
    for (int i = 0; i < 64; i++)
        for (int c = 0; c < 2; c++) {
            int16_t *io = c ? OUT_R : OUT_L; int32_t *q = cr[c];
            const int32_t x = io[i];
            const int32_t h = x - lp1(&q[0], x, 186);                       /* 40 Hz off: mud */
            const int32_t b = h + mq15(lp1(&q[1], h, 1147), 26214);          /* the lows under 250 Hz +5 dB: they drive it */
            const int32_t p = lp1(&q[2], b, kp);                            /* the highs don't (no fizz) */
            const int32_t e = lp1(&q[6], p < 0 ? -p : p, 140);              /* its level (30 Hz) */
            const int32_t y = clip3(((p + mq15(e, CR_TILT)) * g) >> 8);
            const int32_t z = y - lp1(&q[3], y, 93);                        /* its DC off (20 Hz) */
            const int32_t o = lp1(&q[5], lp1(&q[4], z, ko), ko);            /* two poles: dark when it's hard */
            io[i] = (int16_t)mix16(x, sat16((o * go) >> 15), w0);
        }
}

/* formant (0.17): its own block loop, as crunch's. Each band-pass runs over the whole block with its state in
 * registers, summed into acc: the same sums as a sample at a time, without a call to svf() for each (6 a sample) */
/* Mouth's sample and hold (0.19, Tim: "formant frequency should randomly change at a sample and hold that is the
 * equivalent or same as the chop length"): each step of the chop length (the one latched, or 1/16), another of FM_SH
 * places at random. In the juggler's bars when it has them (material()'s steps exactly), else on the beat clock. 0.19
 * picked a vowel; 0.20 (Tim: "B") the shift, 9 places a quarter octave apart, -1 .. +1 octave */
#define FM_SH 9
static int64_t fm_step; static uint32_t fm_rs = 0x2545F491u; static uint8_t fm_rv;
static int mouth_step(int32_t Lb, int64_t pos)
{
    int64_t st;
    if (active && anchored) { int32_t b0, b1; step_at(x, &b0, &b1); st = b0; }
    else st = fdiv(pos * LEN_DEN[cur.len], (int64_t)Lb * LEN_NUM[cur.len]);
    if (fm_snap || st != fm_step) {                   /* a new step (or Mouth just started): a new place, never the same */
        fm_step = st; fm_rs = fm_rs * 1664525u + 1013904223u;
        fm_rv = (uint8_t)((fm_rv + 1 + (((fm_rs >> 16) * (FM_SH - 1)) >> 16)) % FM_SH);
    }
    return fm_rv;
}
static void formant_run(const int32_t *to, const int32_t *tc, int32_t w0)   /* to, tc: where the 3 go, how loud */
{
    for (int k = 0; k < 3; k++) {                     /* 1/4 of the way a block (90 % in ~13 ms): steps, without a click */
        if (fm_snap) { fm_o[k] = to[k]; fm_c[k] = tc[k]; }
        else { fm_o[k] += (to[k] - fm_o[k]) >> 2; fm_c[k] += (tc[k] - fm_c[k]) >> 2; }
        fm_f[k] = svf_f((4000 * exp2_q14(fm_o[k])) >> 14);
    }
    fm_snap = 0;
    for (int c = 0; c < 2; c++) {
        int16_t *io = c ? OUT_R : OUT_L; int32_t acc[64];
        for (int i = 0; i < 64; i++) acc[i] = 0;
        for (int k = 0; k < 3; k++) {                 /* svf()'s steps: |bd| <= 2^26, x a Q12 level under 8: fits */
            int32_t lo = fm[c][k].lo, bd = fm[c][k].bd; const int32_t f = fm_f[k], q = FM_Q[k], g = fm_c[k];
            for (int i = 0; i < 64; i++) {
                lo = clampst(lo + mq14(bd, f));
                const int32_t h = io[i] * 16 - lo - mq14(bd, q);
                bd = clampst(bd + mq14(h, f));
                acc[i] += mq14(bd, g);
            }
            fm[c][k].lo = lo; fm[c][k].bd = bd;
        }
        for (int i = 0; i < 64; i++) {                /* Q4 x Q12 / 2^14: Q2 */
            const int32_t x = io[i];
            io[i] = (int16_t)mix16(x, sat16(acc[i] >> 2), w0);
        }
    }
}

/* one effect's 64 samples (0.19): each effect gets its own copy of this loop, so fx_sample's switch is decided once a
 * block, not each sample */
AI void fx_loop(const int f, int32_t fq, int32_t aux, int32_t a0, int32_t a1, int32_t b0, int32_t b1, int32_t w0)
{
    for (int i = 0; i < 64; i++) {
        int32_t l = OUT_L[i], r = OUT_R[i];
        if (fx_level(f) || f == FX_WOBBLE) aux = a0 + (((a1 - a0) * i) >> 6);   /* GCC keeps (a1 - a0) i as a running sum */
        else if (f == FX_SWAY) { aux = a0 + (((a1 - a0) * i) >> 6); fq = b0 + (((b1 - b0) * i) >> 6); }
        fx_sample(f, &l, &r, fq, aux);
        const int32_t dl = OUT_L[i], dr = OUT_R[i];
        OUT_L[i] = (int16_t)mix16(dl, sat16(l), w0);
        OUT_R[i] = (int16_t)mix16(dr, sat16(r), w0);
    }
}

/* one slot's effect, its 64 samples or the tracks' volumes / pans (the time effects run in fx_block's chain) */
static void slot_run(slot_t *s, int32_t Lb, int64_t pos)
{
    const int f = s->f; const int32_t wet = s->wet; const uint8_t tracks = s->tr;
    if (f < 0 || f == FX_THROW || f == FX_GHOST || f == FX_BOUNCE) return;
    if (wp_busy(f)) return;                            /* its buffer still being wiped: it waits, the sound passes */
    if (f == FX_SWAY) {                                /* per track: their own pans (0.14); the master sways only with none */
        sway_tracks(tracks, kn_mul(Lb, kv[FX_SWAY]), wet);
        if (tracks) { s->t += 64; return; }
    }
    if (f == FX_FADE) {                                /* per track: each its own fade (0.14); the master fades only with none */
        fade_tracks(tracks, Lb, wet);
        if (tracks) { s->t += 64; return; }
    }
    if (fx_level(f) && tracks) {                       /* per track: R246's track volumes, once a block */
        const int32_t g = level_gain(f, Lb, pos, s->t);
        vols_set(tracks, 32767 - (int32_t)(((int64_t)(32767 - g) * wet) >> 15));
        s->t += 64;
        return;
    }
    if (f == FX_CRUNCH) { crunch_run(kv[FX_CRUNCH], wet); s->t += 64; return; }
    if (f == FX_FORMANT) {                            /* orange: the vowel, between two; the step: the shift (0.20) */
        const int k = kv[FX_FORMANT], a = k >> 3, b = a < 4 ? a + 1 : 4, fr = k & 7;
        const int32_t sh = (mouth_step(Lb, pos) - FM_SH / 2) * 16384;   /* in quarter octaves, Q16 */
        /* the level: shifted up it's quieter, ~3.9 dB an octave (the demo loop, K-weighted), made up; shifted down
         * 5.5 dB an octave the other way, a little more than its loudness, so oo an octave down peaks under full scale */
        const int32_t g = exp2_q14((int32_t)(((int64_t)sh * (sh < 0 ? 60000 : 42467)) >> 16));
        int32_t to[3], tc[3];
        for (int j = 0; j < 3; j++) {
            to[j] = FM_O[a][j] + (FM_O[b][j] - FM_O[a][j]) * fr / 8 + sh;
            tc[j] = ((FM_C[a][j] + (FM_C[b][j] - FM_C[a][j]) * fr / 8) * g) >> 14;
        }
        formant_run(to, tc, wet); s->t += 64; return;
    }
    int32_t fq = 0, aux = 0;                           /* once a block: the filter's f, the effect's extra */
    const int32_t bar = 4 * Lb;
    switch (f) {
    case FX_CLOSE: case FX_THIN: {                    /* there over a leg (orange: 1/4 .. 4 bars), back over the next */
        const int32_t leg = kn_mul(bar, kv[f]); uint32_t *ph = &sw_ph[f == FX_THIN];
        const int32_t xp = (int32_t)(*ph >> 16), t = xp < 32768 ? xp * 2 : (65535 - xp) * 2;   /* 0..65534 */
        *ph += (0xFFFFFFFFu / (uint32_t)leg) * 32u;   /* 64 samples of a 2-leg turn */
        if (f == FX_CLOSE) fq = svf_f(exp2_q14(-t * 6) * 8000 >> 14);   /* 8 kHz -> 125 Hz */
        else fq = svf_f(30 * exp2_q14(t * 7 - 65536) >> 13);                /* 30 Hz -> 3.8 kHz */
        break;
    }
    case FX_FILTER: {                                 /* orange: low pass 44 Hz .. 5.7 kHz, flat, high pass 44 Hz .. 5.7 kHz */
        const int k = kv[FX_FILTER];
        if (k == FL_FLAT) { aux = 0; for (int c = 0; c < 2; c++) sv[2][c].lo = sv[2][c].bd = sv2[c].lo = sv2[c].bd = 0; }
        else { aux = k < FL_FLAT ? 1 : 2; fq = svf_f(fl_hz(k)); }
        break;
    }
    case FX_WAH: {                                    /* 400 Hz .. 2.4 kHz, a triangle at 1/8 (orange: 1/32 .. 1 bar) */
        const int32_t P = (Lb << kv[FX_WAH]) >> 3; int64_t r = r64(pos, P); if (r < 0) r += P;
        const int32_t tri = (int32_t)q64(r * 2 * 65536, P); const int32_t e = tri > 65536 ? 131072 - tri : tri;
        fq = svf_f(400 * exp2_q14((int32_t)((int64_t)e * 166 / 64 - (1 << 16))) >> 13);  /* 2^(2.6 tri) */
        break;
    }
    case FX_PHASE: {                                  /* the coefficient sweeps 0.2 .. 0.9, a sine a bar (orange: 1/4 .. 4) */
        const int32_t P = kn_mul(bar, kv[FX_PHASE]); int64_t r = r64(pos, P); if (r < 0) r += P;
        aux = 18022 + (int32_t)(((int64_t)sinq((uint32_t)q64(r * 65536, P)) * 11469) >> 15);
        break;
    }
    case FX_RING: {                                   /* the envelope: this block's peak, falling back over ~120 ms */
        int32_t pk = 0;
        for (int i = 0; i < 64; i++) {
            const int32_t a = OUT_L[i] < 0 ? -OUT_L[i] : OUT_L[i], b = OUT_R[i] < 0 ? -OUT_R[i] : OUT_R[i];
            if (a > pk) pk = a;
            if (b > pk) pk = b;
        }
        if (pk >= ring_env) ring_env = pk; else ring_env -= (ring_env * 395) >> 15;
        aux = (int32_t)ring_step(Lb, ring_env, kv[FX_RING]);
        break;
    }
    case FX_COMB: aux = comb_dq8(Lb, kv[FX_COMB]); break;
    case FX_GRIT: aux = GRIT_H[kv[FX_GRIT]]; break;
    case FX_PITCH: aux = PITCH_INC[kv[FX_PITCH]]; break;
    }
    int32_t a0 = 0, a1 = 0, b0 = 0, b1 = 0;            /* level and sway: block-rate values, ramped across the block */
    const int lv = fx_level(f), sw = f == FX_SWAY, wb = f == FX_WOBBLE;
    if (lv) { a0 = level_gain(f, Lb, pos, s->t); a1 = level_gain(f, Lb, pos + 64, s->t + 64); }
    if (wb) { a0 = wobble_delay(Lb, pos); a1 = wobble_delay(Lb, pos + 64); }
    if (sw) { const int32_t P = kn_mul(Lb, kv[FX_SWAY]); sway_gains(P, pos, &a0, &b0); sway_gains(P, pos + 64, &a1, &b1); }   /* orange: 1/4 .. 4 beats */
    switch (f) {                                      /* the others ran above, or pass through */
#define FXL(F) case F: fx_loop(F, fq, aux, a0, a1, b0, b1, wet); break;
    FXL(FX_CLOSE) FXL(FX_THIN) FXL(FX_FILTER) FXL(FX_WAH) FXL(FX_PHASE) FXL(FX_GATE) FXL(FX_PUMP)
    FXL(FX_TREM) FXL(FX_FADE) FXL(FX_GRIT) FXL(FX_RING) FXL(FX_COMB) FXL(FX_SWAY) FXL(FX_WOBBLE) FXL(FX_PITCH)
#undef FXL
    }
    s->t += 64;
}
static void fx_stop(slot_t *s)                        /* a slot's effect is done: its pans back, its buffer to wipe */
{
    if (s->f == FX_SWAY) pans_release();
    wp_mark(s->f);
    s->f = -1; s->wet = 0; s->t = 0; s->tr = 0;
}
static int is_time(int f) { return f == FX_THROW || f == FX_BOUNCE || f == FX_GHOST; }
static void time_run(int f, int32_t Lb, int32_t w)   /* throw, bounce or ghost; w: its send while held (0: its tail) */
{
    if (f == FX_THROW) echo_run(Lb, w);
    else if (f == FX_BOUNCE) bounce_run(Lb);
    else ghost_run(w, w ? 32767 - (w >> 1) : 32767);  /* the dry dips 6 dB */
}

static void fx_block(int32_t adv)
{
    int32_t Lb; int64_t pos;                          /* beat length; this block's place on the beat grid */
    if (active) { Lb = (int32_t)(lenq >> 14); pos = (int64_t)x - g0; }
    else {                                            /* the beat clock; if it stands still, our own count */
        static int32_t last_next = -1; static int64_t own;
        op1_beat_t b; op1_beat_clock(&b);
        Lb = b.len > 0 ? (int32_t)(b.len >> 14) : 22050;
        if (b.next != last_next) { own = (int64_t)Lb - (((int64_t)b.next * (adv > 0 ? adv : 64)) >> 20); last_next = b.next; }
        pos = own; own += 64;
    }
    if (Lb < 512) Lb = 512;
    lb_now = Lb;
    if (!cur.on) fx_slow = 0;                          /* s6 let go: a too-slow effect may run again next time */
    const int8_t wn = cur.on && cur.fx >= 0 && !(fx_slow >> cur.fx & 1) ? cur.fx : -1;     /* the newest held, and the one before it */
    const int8_t wo = cur.on && cur.fx2 >= 0 && !(fx_slow >> cur.fx2 & 1) ? cur.fx2 : -1;
    wipe_run();
    for (int k = 0; k < 2; k++) {                     /* let go: it fades out, then its slot is free; held: it fades in */
        slot_t *s = &sl[k];
        if (s->f < 0) continue;
        if (s->f != wn && s->f != wo) { s->wet -= 8192; if (s->wet <= 0) fx_stop(s); }
        else if (s->wet < 32767 && !(s->f == FX_WOBBLE && s->t < (kv[FX_WOBBLE] <= 4 ? 448 : 896)) && !wp_busy(s->f)) {   /* wobble: once its delay is full */
            s->wet += 8192; if (s->wet > 32767) s->wet = 32767;
        }
    }
    for (int j = 0; j < 2; j++) {                     /* held and not running: it starts in a free slot (a fading one first ends) */
        const int8_t w = j ? wn : wo;
        if (w < 0 || fx_running(w)) continue;
        slot_t *s = sl[0].f < 0 ? &sl[0] : sl[1].f < 0 ? &sl[1] : 0;
        if (!s) continue;
        s->f = w; s->wet = 0; s->t = 0; fx_start(w);
    }
    for (int k = 0; k < 2; k++) {                     /* the tracks: the newest the keys held, the older its own (0.22) */
        slot_t *s = &sl[k];
        if (s->f < 0) continue;
        if (!cur.on) s->tr = 0;
        else if (s->f == wn) s->tr = cur.tracks;
        else if (s->f == wo) s->tr = cur.tracks2;    /* fading: the tracks it had */
    }
    if (sl[0].f >= 0 && sl[1].f >= 0) {              /* the order: the older first; while one fades, as it was */
        if ((sl[0].f == wo || sl[0].f == wn) && (sl[1].f == wo || sl[1].f == wn)) sl_first = sl[0].f == wo ? 0 : 1;
    } else sl_first = sl[0].f >= 0 ? 0 : 1;
    const int a = sl_first, b = a ^ 1;
    /* throw: its echo runs on its own; s6 up fades it */
    if (fx_running(FX_THROW)) tail_cut &= ~1;          /* a held effect's own tail is never cut */
    if (fx_running(FX_BOUNCE)) tail_cut &= ~2;
    if (fx_running(FX_GHOST)) tail_cut &= ~4;
    if (cur.on && !(tail_cut & 1)) echo_gain = 32767;   /* s6 up, or short of CPU: the tail fades in 16 blocks */
    else { echo_gain -= 2048; if (echo_gain <= 0) { echo_gain = 0; echo_live = 0; tail_cut &= ~1; } }
    if (cur.on && !(tail_cut & 2)) bo_gain = 32767;
    else { bo_gain -= 2048; if (bo_gain <= 0) { bo_gain = 0; bo_live = 0; tail_cut &= ~2; } }
    if (cur.on && !(tail_cut & 4)) gh_gain = 32767;
    else { gh_gain -= 2048; if (gh_gain <= 0) { gh_gain = 0; tail_cut &= ~4; if (gh_live > 0) { gh_live = 0; gh_clear(); } } }
    /* the chain (0.22): the time effects in their old order (throw, bounce, ghost), held or a tail, unless the second
     * slot holds one; then the first slot, then the second. One effect alone runs as before 0.22 */
    static const int8_t TIME_FX[3] = { FX_THROW, FX_BOUNCE, FX_GHOST };
    for (int j = 0; j < 3; j++) {
        const int f = TIME_FX[j];
        if (sl[b].f != f) time_run(f, Lb, sl[a].f == f ? sl[a].wet : 0);
    }
    slot_run(&sl[a], Lb, pos);
    if (is_time(sl[b].f)) time_run(sl[b].f, Lb, sl[b].wet); else slot_run(&sl[b], Lb, pos);
    vols_apply();
}

/* ---- 0.24: Record (Tim), a loop of what's played in FX mode ----
 * A word a tick, 768 ticks a beat, 4 bars at most: 12288 words, 6/8's 48 KB of the pool. A word's bits are the FX keys
 * held then (1 .. 19 effects, 20 .. 23 tracks; bit 0, Record, never), its top byte the generation of its bar: a word
 * counts only if that's its bar's now, so a bar is cleared by a new generation, not a wipe (the pool is wiped in 16
 * blocks only at the first use and when the generations run low). Orange's steps are a list in tick order. The loop
 * starts on the beat s6 came on (the juggler's bar 1), runs while the tape plays, and keeps its place when it grows;
 * shorter, it keeps the bars before the cut. Its keys play as if they were held with yours (merge). */
#define LP_TPB 768                                    /* ticks a beat */
#define LP_BAR (4 * LP_TPB)
#define LP_ROWS (4 * LP_BAR)                          /* = BX_N */
#define LP_KEYS 0x00FFFFFEu
#define KE_N 512
static uint32_t ke[KE_N]; static int32_t ke_n, ke_i;  /* orange's steps: tick << 12 | effect << 7 | step, in tick order */
static uint8_t lp_seen, lp_anch, lp_act, lp_n, lp_init, lp_gn = 1, lp_dirty, lp_bg[4];
static uint32_t lp_kvd;                               /* the effects whose orange the loop has set (kv_own holds yours) */
static uint32_t lp_wl; static int32_t lp_pe = -1;     /* the keys Record wrote last block (0: it didn't), its last tick */
static int32_t lp_t0, lp_tn;                          /* Record alone (Tim): the quiet stretch so far, lp_tn ticks from lp_t0 */
static uint8_t lp_rh;                                 /* Record held last block */
static int32_t lp_ez0, lp_ezn, lp_ezL;                /* rows still to clear: lp_ezn from lp_ez0 on, in a loop of lp_ezL */
static int32_t lp_wipe;                               /* words still to clear (from the end); the loop waits meanwhile */
static int32_t lp_x0, lp_nx;                          /* the loop's first beat (x frame); the tick the next block should start at */
static int64_t lp_P0;                                 /* the loop's start, in ticks from lp_x0 */
static uint32_t lp_keys;                              /* the keys the loop holds this block */
static uint32_t lp_st[24], lp_sc;                     /* each key's place in the order they went down, as last written: the
                                                       * loop's newest and older (merge) */
static uint32_t *lp_m0;                               /* the memory last seen (the pool's fixed on the OP-1: one wipe at the start) */
static volatile int32_t lp_pos; static volatile uint8_t lp_bars, lp_wr;   /* the screen: the tick it's at, its bars, writing */
#define LP_CELL 48                                    /* the screen's map (Tim): a bit each 48 ticks (1/16 beat), any effect */
static volatile uint32_t lp_map[LP_ROWS / LP_CELL / 32];   /* recorded there, as the play position last went by */
static int32_t lp_mc = -1, lp_ma;                     /* the cell it's in (its first tick; -1: none, after a jump), what it's seen */
static volatile int32_t lp_wn;                        /* the screen: Record held, the ticks this press has written (red) */
static void lp_mset(int32_t t, int on)                /* the cell of tick t: recorded or not */
{
    const int c = t / LP_CELL; const uint32_t bit = 1u << (c & 31);
    if (on) lp_map[c >> 5] |= bit; else lp_map[c >> 5] &= ~bit;
}
static int lp_mget(int32_t t) { const int c = t / LP_CELL; return (int)(lp_map[c >> 5] >> (c & 31) & 1u); }
static uint32_t lp_k;                                 /* ticks a sample, Q32 (768 << 46 / lenq), set at the anchor: lenq is fixed
                                                       * while the engine runs. A multiply a tick, not fdiv's two 64-bit divisions
                                                       * (0.21: thousands of cycles each on the OP-1); at most a tick under fdiv's,
                                                       * the same for writing and playing */
static int64_t lp_tick(int32_t v) { return (int64_t)(((uint64_t)(uint32_t)(v - lp_x0) * lp_k) >> 32); }
static int lp_bar(int32_t r) { return r < LP_BAR ? 0 : r < 2 * LP_BAR ? 1 : r < 3 * LP_BAR ? 2 : 3; }
static void lp_clear(void)                            /* every bar empty, no steps; orange the loop set back to yours */
{
    ke_n = 0; ke_i = 0; for (int k = 0; k < LP_ROWS / LP_CELL / 32; k++) lp_map[k] = 0; lp_mc = -1;
    for (int f = 0; f < FX_N; f++) if (lp_kvd >> f & 1u) kv[f] = kv_own[f];
    lp_kvd = 0; lp_tn = 0; lp_ezn = 0;
    if (!lp_init || lp_gn > 128) { if (!lp_wipe) lp_wipe = LP_ROWS; lp_dirty = 0; return; }   /* the first use, or low on
                                                       * generations (one under way goes on: nothing's written meanwhile) */
    for (int b = 0; b < 4; b++) if (lp_dirty >> b & 1) lp_bg[b] = lp_gn++;
    lp_dirty = 0;
}
static void lp_cut(int b)                             /* bar b dropped (the loop got shorter) */
{
    lp_map[2 * b] = lp_map[2 * b + 1] = 0;            /* (a bar: 64 cells) */
    if (lp_mc >= b * LP_BAR && lp_mc < (b + 1) * LP_BAR) lp_mc = -1;
    if (!(lp_dirty >> b & 1)) return;
    lp_dirty &= (uint8_t)~(1u << b);
    if (lp_gn < 255) { lp_bg[b] = lp_gn++; return; }
    uint32_t *m = lp_mem() + b * LP_BAR;               /* out of generations (~120 cuts in one press of key 6): clear it */
    touch((const int16_t *)m, 2 * LP_BAR);
    for (int k = 0; k < LP_BAR; k++) m[k] = 0;
}
static void lp_len(int n, int64_t t)                  /* orange set n bars (0: off), at tick t */
{
    const int o = lp_n; lp_n = (uint8_t)n;
    if (!n) { lp_clear(); return; }
    if (!o) { lp_P0 = fdiv(t, LP_BAR) * LP_BAR; lp_nx = -1; return; }   /* on again: from its bar, on the bar grid */
    const int32_t Lo = o * LP_BAR; int32_t p = (int32_t)r64(t - lp_P0, Lo); if (p < 0) p += Lo;
    if (n < o) {
        for (int b = n; b < o; b++) lp_cut(b);
        const int32_t L = n * LP_BAR; int k = 0;
        while (k < ke_n && (int32_t)(ke[k] >> 12) < L) k++;
        ke_n = k; if (ke_i > k) ke_i = k;
        p = (int32_t)r64(p, L);
    }
    lp_P0 = t - p;                                    /* the same place (or its place in the bars kept) */
}
static int ke_from(int32_t a)                         /* the first step at tick a or later: a binary search (a block
                                                       * nearly always starts on the last one's tick, so this runs most blocks) */
{
    int lo = 0, hi = ke_n;
    while (lo < hi) { const int k = (lo + hi) >> 1; if ((int32_t)(ke[k] >> 12) < a) lo = k + 1; else hi = k; }
    return lo;
}
static void ke_cut(int32_t lo, int32_t hi, int32_t L) /* the steps at ticks lo .. hi go (past L: from the start again) */
{
    for (int pass = 0; pass < 2; pass++) {
        const int32_t a = pass ? (lo >= L ? lo - L : 0) : lo, e = pass ? hi - L : (hi < L ? hi : L - 1);
        if ((pass && hi < L) || (!pass && lo >= L) || a > e) continue;
        const int k0 = ke_from(a), k1 = ke_from(e + 1), d = k1 - k0;
        if (d <= 0) continue;
        for (int j = k1; j < ke_n; j++) ke[j - d] = ke[j];
        ke_n -= d;
    }
}
static void ke_play(int32_t a, int32_t e, uint32_t hf)   /* orange's steps at ticks a .. e (in the loop, no wrap); not */
{                                                     /* for the effects in hf, the ones you hold (Tim: yours win) */
    while (ke_i < ke_n && (int32_t)(ke[ke_i] >> 12) <= e) {
        const uint32_t w = ke[ke_i++]; const int f = (int)(w >> 7 & 31u), v = (int)(w & 127u);
        if ((int32_t)(w >> 12) >= a && f < FX_N && v < KN_N[f] && !(hf >> f & 1u)) {
            if (!(lp_kvd >> f & 1u)) { kv_own[f] = kv[f]; lp_kvd |= 1u << f; }   /* yours, the first time the loop turns it */
            kv[f] = (uint8_t)v;
        }
    }
}
static void ke_put(int32_t t, int f, int v)           /* an orange step written at tick t (the same effect there: replaced) */
{
    int k = ke_from(t);
    for (int j = k; j < ke_n && (int32_t)(ke[j] >> 12) == t; j++)
        if ((int)(ke[j] >> 7 & 31u) == f) { ke[j] = (uint32_t)t << 12 | (uint32_t)f << 7 | (uint32_t)v; return; }
    while (k < ke_n && (int32_t)(ke[k] >> 12) == t) k++;   /* after the others there */
    if (ke_n >= KE_N) return;
    for (int j = ke_n; j > k; j--) ke[j] = ke[j - 1];
    ke[k] = (uint32_t)t << 12 | (uint32_t)f << 7 | (uint32_t)v; ke_n++;
    if (ke_i >= k) ke_i++;                            /* it isn't played again now */
}
static int lp_pend(int32_t r)                         /* row r still to clear */
{
    if (!lp_ezn || r >= lp_ezL) return 0;
    return (r >= lp_ez0 ? r - lp_ez0 : r + lp_ezL - lp_ez0) < lp_ezn;
}
static void lp_ez_run(uint32_t *m, int32_t max)       /* up to max of them cleared, each line read first */
{
    while (lp_ezn > 0 && max > 0) {
        int32_t k = lp_ezL - lp_ez0; if (k > lp_ezn) k = lp_ezn; if (k > max) k = max;
        touch((const int16_t *)(m + lp_ez0), 2 * k);
        for (int32_t j = lp_ez0; j < lp_ez0 + k; j++) m[j] = (uint32_t)lp_bg[lp_bar(j)] << 24;
        lp_ez0 += k; if (lp_ez0 >= lp_ezL) lp_ez0 = 0;
        lp_ezn -= k; max -= k;
    }
}
static void lp_erase(uint32_t *m, int32_t L)          /* the quiet stretch kept: its keys (256 rows a block, read as empty
                                                       * meanwhile) and orange's steps go */
{
    if (lp_tn <= 0) { lp_tn = 0; return; }
    if (lp_ezn) lp_ez_run(m, LP_ROWS);                /* the last one still going (a long one just before): done now */
    lp_ez0 = lp_t0 < L ? lp_t0 : 0; lp_ezn = lp_tn < L ? lp_tn : L; lp_ezL = L;
    ke_cut(lp_ez0, lp_ez0 + lp_ezn - 1, L);
    lp_tn = 0; lp_nx = -1;                            /* the steps go on from where the next block starts */
}
static void rec_block(int32_t adv)                    /* before the juggler: this block's x is still its start */
{
    uint32_t *m = lp_mem();
    if (m != lp_m0) { lp_m0 = m; lp_init = 0; lp_wipe = 0; if (m) lp_clear(); }   /* new memory: wiped before use */
    if (m && lp_wipe) {                               /* 256 words a block, from the end, each line read first (a store
                                                       * that misses the cache goes to SDRAM alone: 768 a block was ~77k) */
        const int32_t n = lp_wipe > 256 ? 256 : lp_wipe;
        touch((const int16_t *)(m + lp_wipe - n), 2 * n);
        for (int32_t k = lp_wipe - n; k < lp_wipe; k++) m[k] = 0;
        lp_wipe -= n;
        if (!lp_wipe) { lp_init = 1; lp_gn = 1; for (int b = 0; b < 4; b++) lp_bg[b] = lp_gn++; }
    }
    const int was = lp_act; lp_act = active;
    if (lp_sess != lp_seen || !cur.on) {              /* s6 let go, or a new press: the loop is gone */
        if (lp_anch || lp_sess != lp_seen) { lp_seen = lp_sess; lp_clear(); lp_anch = 0; lp_n = KN_D[FX_REC]; }
        lp_keys = 0; lp_wr = 0; lp_wl = 0; lp_rh = 0; lp_tn = 0; lp_bars = 0; kq_r = kq_w; return;
    }
    lp_bars = m ? kv[FX_REC] : 0;
    if (!m || lp_wipe) { lp_keys = 0; lp_wr = 0; lp_wl = 0; lp_rh = 0; lp_tn = 0; lp_ezn = 0; kq_r = kq_w; return; }   /* no memory, a wipe */
    if (!active || adv <= 0) {                        /* the tape stopped (chop_block stops on adv <= 0 too): orange still
                                                       * sets the length, off clears, shorter cuts; played again, bar 1 */
        if (lp_tn && lp_n) lp_erase(m, lp_n * LP_BAR);   /* is that beat (the anchor), so the tick doesn't matter. A quiet */
        if (lp_ezn) lp_ez_run(m, 256);                   /* stretch the tape stopped in is kept */
        if (kv[FX_REC] != lp_n) lp_len(kv[FX_REC], 0);
        lp_keys = 0; lp_wr = 0; lp_wl = 0; lp_rh = 0; kq_r = kq_w; return;
    }
    if (!lp_anch || !was) {                           /* s6 came on, or the tape plays again: bar 1 is the beat of the
                                                       * block the engine started on (the juggler's bar 1) */
        lp_x0 = beat_floor(x_blk); lp_P0 = 0; lp_anch = 1; lp_nx = -1; lp_mc = -1;
        lp_k = (uint32_t)(((uint64_t)LP_TPB << 46) / (uint64_t)lenq);   /* once an anchor: 64-bit, but once */
    }
    const int64_t t0 = lp_tick(x), t1 = lp_tick(x + adv - 1);   /* the ticks this block covers */
    const int n = kv[FX_REC], nt = n != lp_n;
    if (nt) { lp_tn = 0; lp_len(n, t0); }             /* orange set the length (Record up: a stretch not yet kept goes) */
    if (!n) { lp_keys = 0; lp_wr = 0; lp_wl = 0; lp_rh = 0; kq_r = kq_w; return; }
    const int32_t L = n * LP_BAR;
    int32_t a = (int32_t)r64(t0 - lp_P0, L); if (a < 0) a += L;
    int32_t cnt = (int32_t)(t1 - t0) + 1; if (cnt > L) cnt = L;
    const int32_t e = a + cnt - 1;                    /* ticks a .. e; past L, from the start again */
    uint32_t live = 0;                                /* the FX keys you hold (Record isn't written) */
    for (int k = 0; k < cur.nfk; k++) if (cur.fk[k] != K_REC) live |= 1u << cur.fk[k];
    /* Record (Tim): pure overwrite, always. Held with keys, it writes what you hold now and nothing from under it, and
     * only that plays. Held alone, the loop goes quiet at once, and that quiet is kept when you let go (or a key comes
     * in). Orange can't change the length while it's held (Record has no orange) */
    const int wr = cur.rec;
    if (wr && !lp_rh) lp_tn = 0;                      /* a new press */
    if (wr) { if (!lp_rh) lp_wn = 0; lp_wn += cnt - (lp_rh && a == lp_pe); if (lp_wn > L) lp_wn = L; }   /* (the screen) */
    if (lp_tn && (!wr || live)) {                     /* let go, or a key came in: the quiet stretch is kept */
        if (live && a == lp_pe) lp_tn--;              /* (this block writes the tick they share) */
        lp_erase(m, L);
    }
    lp_rh = (uint8_t)wr;
    const int wq = wr && live, tent = wr && !live;
    if (lp_ezn) {
        lp_ez_run(m, 256);
        if (wq && lp_ezn && (lp_pend(a) || lp_pend(e < L ? e : e - L))) lp_ez_run(m, LP_ROWS);   /* (writing into it: rare) */
    }
    const int sk = wq && lp_wl && a == lp_pe;         /* the tick the last block wrote, shared: it keeps that */
    uint32_t keys = 0;
    if (a != lp_nx && a != lp_pe) lp_mc = -1;         /* a jump: the cell it left isn't known whole */
    for (int32_t k = 0, r = a; k < cnt; k++, r = r + 1 < L ? r + 1 : 0) {
        const int b = lp_bar(r); uint32_t w = m[r];
        if ((w >> 24) != lp_bg[b] || lp_pend(r)) w = (uint32_t)lp_bg[b] << 24;   /* another generation's, or to clear: empty */
        if (wq && !(sk && !k)) { w = (uint32_t)lp_bg[b] << 24 | live; m[r] = w; lp_dirty |= (uint8_t)(1u << b); }
        keys |= w;
        if (lp_mc < 0 || (uint32_t)(r - lp_mc) >= LP_CELL) {   /* into the next cell: the last one's known (the map) */
            if (lp_mc >= 0) lp_mset(lp_mc, lp_ma != 0);
            const int32_t c0 = r / LP_CELL * LP_CELL;  /* came in at its start: from nothing; mid-cell (a jump): as it was */
            lp_ma = r == c0 ? 0 : lp_mget(r); lp_mc = c0;
        }
        if (!tent) lp_ma |= (int32_t)(w & 0x000FFFFEu);   /* an effect there (held alone, Record clears it) */
    }
    if (wr) keys = live;                              /* held: only what you hold plays (and shows), not the tick shared
                                                       * with the last block */
    if (tent) {                                       /* quiet: the stretch grows (the tick shared with the last block is
                                                       * the stretch's already, or the last write's) */
        const int s1 = (lp_tn || lp_wl) && a == lp_pe;
        if (!lp_tn) lp_t0 = a + s1 < L ? a + s1 : 0;
        lp_tn += cnt - s1; if (lp_tn > L) lp_tn = L;
    }
    if (wq) { for (int k = 0; k < cur.nfk; k++) lp_st[cur.fk[k]] = lp_sc + (uint32_t)k; lp_sc += 24; }
    lp_keys = keys & LP_KEYS;
    if (wq) {                                         /* writing: the steps under it go; an effect coming in (or there at
                                                       * the press) gets a step of its setting as you hear it */
        const int32_t a1 = a + sk, t = a1 < L ? a1 : a1 - L;
        ke_cut(a1, e, L);
        const uint32_t in = live & ~lp_wl & 0x000FFFFEu;
        for (int i = 1; i < 20; i++) if (in >> i & 1u) { const int f = KEY_FX[i]; if (f >= 0 && f < FX_N) ke_put(t, f, kv[f]); }
    } else if (!tent) {
        if (a != lp_nx) ke_i = ke_from(a); else if (!a) ke_i = 0;
        uint32_t hf = 0;                              /* the effects you hold */
        if (live & 0x000FFFFEu) for (int i = 1; i < 20; i++) if ((live >> i & 1u) && KEY_FX[i] >= 0) hf |= 1u << KEY_FX[i];
        ke_play(a, e < L ? e : L - 1, hf);
        if (e >= L) { ke_i = 0; ke_play(0, e - L, hf); }
    }
    lp_nx = e + 1 < L ? e + 1 : e + 1 - L;
    while (kq_r != kq_w) {                            /* your turns: written while Record writes */
        const uint16_t q = kq[kq_r & 31]; kq_r = (uint8_t)(kq_r + 1); const int f = q >> 8, v = q & 255;
        if (wq) ke_put(e < L ? e : e - L, f, v);
        if (f < FX_N && v < KN_N[f]) kv[f] = (uint8_t)v;   /* yours over a step ke_play just played */
    }
    if (wq || tent) ke_i = ke_from(lp_nx);            /* the next block goes on after this one */
    lp_wl = wq ? live | 1u : 0; lp_pe = e < L ? e : e - L; lp_wr = (uint8_t)(wq || tent);
    lp_pos = e < L ? e : e - L;
}

/* the keys that play (Tim): an effect you hold overrides the loop, Record or not: publish's, as before 0.24. No effect
 * held, the loop's as recorded: its last two effects that went down, the track keys (its and yours) with the newest,
 * the older keeps its own */
static uint8_t m_trk_of[FX_N]; static int8_t m_pv_fx = -1, m_pv_fx2 = -1; static uint8_t m_pv_keys, m_keep_own;
static uint8_t m_ovr;                                 /* last block, an effect you held overrode the loop */
static int8_t lv_fx = -1, lv_fx2 = -1; static uint8_t lv_tr, lv_tr2;   /* publish's, as the snapshot came */
static volatile int8_t vw_fx = -1, vw_fx2 = -1; static volatile uint8_t vw_tr, vw_loop;   /* the screen's, with the loop */
static void merge(void)
{
    uint32_t live = 0;
    for (int k = 0; k < cur.nfk; k++) if (cur.fk[k] != K_REC) live |= 1u << cur.fk[k];
    const uint32_t U = live | lp_keys;
    if (!(lp_keys & ~live) || (live & 0x000FFFFEu)) { /* the loop adds nothing, or you hold an effect (Tim: what you
                                                       * hold overrides the loop, Record or not, and only it shows) */
        cur.fx = lv_fx; cur.fx2 = lv_fx2; cur.tracks = lv_tr; cur.tracks2 = lv_tr2;
        if (lv_fx >= 0) m_trk_of[lv_fx] = lv_tr;
        if (lv_fx2 >= 0) m_trk_of[lv_fx2] = lv_tr2;
        m_pv_fx = lv_fx; m_pv_fx2 = lv_fx2; m_pv_keys = (uint8_t)(live >> 20); m_keep_own = 0; vw_loop = 0;
        m_ovr = (live & 0x000FFFFEu) != 0; return;
    }
    int8_t fx = -1, fx2 = -1; uint32_t s1 = 0, s2 = 0;   /* no effect held: the loop's as recorded, the last two that
                                                       * went down (lp_st) the newest and the older */
    for (int i = 1; i < 20; i++) if ((lp_keys >> i & 1u) && KEY_FX[i] >= 0) {
        const uint32_t st = lp_st[i];
        if (fx < 0 || (int32_t)(st - s1) > 0) { fx2 = fx; s2 = s1; fx = KEY_FX[i]; s1 = st; }
        else if (fx2 < 0 || (int32_t)(st - s2) > 0) { fx2 = KEY_FX[i]; s2 = st; }
    }
    const uint8_t keys = (uint8_t)(U >> 20 & 15u); uint8_t tr = keys, tr2 = 0;
    if (m_ovr && fx >= 0) {                           /* yours let go: the loop's on its own tracks, till a track key moves */
        m_trk_of[fx] = (uint8_t)(lp_keys >> 20 & 15u); m_pv_fx = fx; m_pv_keys = keys; m_keep_own = 1;
    }
    m_ovr = 0;
    if (fx >= 0) {
        if (fx != m_pv_fx) m_keep_own = fx == m_pv_fx2;
        if (keys != m_pv_keys) m_keep_own = 0;
        if (m_keep_own) tr = m_trk_of[fx];
        m_trk_of[fx] = tr;
    }
    if (fx2 >= 0) tr2 = m_trk_of[fx2];
    m_pv_fx = fx; m_pv_fx2 = fx2; m_pv_keys = keys;
    cur.fx = fx; cur.fx2 = fx2; cur.tracks = tr; cur.tracks2 = tr2;
    vw_fx = fx; vw_fx2 = fx2; vw_tr = tr; vw_loop = 1;
}

/* chop width: after Back (a backwards chop is gated as it plays), before the effects. The gate opens over [a, e) of each
 * step, in the steps' own time (step_at), with 1 ms edges inside it; a turn, or chops coming and going, move it at most
 * 1 ms from shut to open. Whole width and open: the sound passes untouched */
static int32_t wd_b0 = 1, wd_b1, wd_a, wd_e, wd_c, wd_g = 32767;
#define WD_RAMP 745                                   /* 32767 / 44: 1 ms */
static void width_run(void)
{
    const int32_t c = cw; const int on = wd_go && active && anchored && nseq && c;
    wd_go = 0;
    if (!on && wd_g >= 32767) return;
    int32_t xv = bk_x, g = wd_g;
    for (int i = 0; i < 64; i++, xv++) {
        int32_t t = 32767;
        if (on) {
            if (xv < wd_b0 || xv >= wd_b1 || c != wd_c) {   /* a new step, or a turn (64-bit maths: once a block at most) */
                step_at(xv, &wd_b0, &wd_b1); wd_c = c;
                const int32_t L = wd_b1 - wd_b0, cut = (int32_t)(((int64_t)L * (c < 0 ? -c : c)) >> 16);
                wd_a = c > 0 ? cut : 0; wd_e = c < 0 ? L - cut : L;
                if (wd_e - wd_a < 88) { if (c < 0) wd_e = wd_a + 88 < L ? wd_a + 88 : L; else wd_a = wd_e - 88 > 0 ? wd_e - 88 : 0; }   /* two edges at least */
            }
            const int32_t u = xv - wd_b0;
            if (u < wd_a || u >= wd_e) t = 0;
            else { const int32_t up = (u - wd_a + 1) * WD_RAMP, dn = (wd_e - u) * WD_RAMP; t = up < dn ? up : dn; if (t > 32767) t = 32767; }
        }
        if (t > g + WD_RAMP) t = g + WD_RAMP; else if (t < g - WD_RAMP) t = g - WD_RAMP;
        g = t;
        if (g < 32767) { OUT_L[i] = (int16_t)(mul16(OUT_L[i], g) >> 15); OUT_R[i] = (int16_t)(mul16(OUT_R[i], g) >> 15); }
    }
    wd_g = g;
}

static void tc_block(void)
{
    blk_count++;
    if (snap_seq != seen_seq) {                       /* a byte copy: kennel exports no memcpy */
        seen_seq = snap_seq;
        const volatile uint8_t *a = (const volatile uint8_t *)&snaps[snap_i]; uint8_t *b = (uint8_t *)&cur;
        for (unsigned k = 0; k < sizeof cur; k++) b[k] = a[k];
        lv_fx = cur.fx; lv_fx2 = cur.fx2; lv_tr = cur.tracks; lv_tr2 = cur.tracks2;
    }
    if (page_left) cur.on = 0;                         /* off the page: as if s6 let go */
    const int32_t p = TAPE_POS_Q6 >> 6;
    const int32_t adv = (int32_t)(TAPE_SPEED >> 21);
#if defined(TC_CPU) && !defined(OP1_HOST)
    uint32_t cr; __asm__ volatile ("%0 = CYCLES;" : "=d"(cr));
#endif
    rec_block(adv);                                   /* 0.24: Record's loop, then its keys with yours */
    merge();
#if defined(TC_CPU) && !defined(OP1_HOST)
    uint32_t cq; __asm__ volatile ("%0 = CYCLES;" : "=d"(cq));
#endif
    chop_block(p, adv);
    back_run();
    width_run();
#ifdef OP1_HOST
    fx_block(adv);
    const uint32_t cyc = host_cycles;
#ifdef TC_CPU
    const uint32_t chop_cyc = host_chop_cycles, rec_cyc = 0;
#endif
#else
    uint32_t c0, c1; __asm__ volatile ("%0 = CYCLES;" : "=d"(c0));
    fx_block(adv);
    __asm__ volatile ("%0 = CYCLES;" : "=d"(c1));
    const uint32_t cyc = c1 - c0;
#ifdef TC_CPU
    const uint32_t chop_cyc = c0 - cq, rec_cyc = cq - cr;   /* 0.24: the readout counts Record's loop too, in both modes */
#endif
#endif
#ifdef TC_CPU
    if (!cur.on) cpu_note(-1, 0);
    else if (cur.mode) cpu_note(sl[0].f >= 0 || sl[1].f >= 0 ? 1000 + (sl[0].f + 1) * 32 + sl[1].f + 1 + (cur.fx >= 0 ? kv[cur.fx] : 0) * 1024 : -1, cyc + rec_cyc);   /* the effects, the newest's setting */
    else cpu_note(cur.len * 2 + cur.back, chop_cyc + rec_cyc);
#endif
    /* too slow 16 blocks running (0.22: both effects and the tails together): first the tails of earlier effects fade
     * (0.11: Crunch was flagged on the OP-1, likely over a ghost or throw tail); if it's still too slow, the newest
     * effect stops at once and the label says so, with the block's cycles (thousands). The others still work */
    if ((sl[0].f >= 0 || sl[1].f >= 0) && cyc > FX_MAX_CYCLES && !tail_cut) {   /* while tails fade, the count waits */
        if (++fx_over >= 16) {
            fx_over = 0;
            tail_cut = (uint8_t)(((echo_live > 0 && !fx_running(FX_THROW)) ? 1 : 0) | ((bo_live && !fx_running(FX_BOUNCE)) ? 2 : 0) |
                                 ((gh_live > 0 && !fx_running(FX_GHOST)) ? 4 : 0));
            if (!tail_cut) {
                const int k = sl[0].f >= 0 && sl[1].f >= 0 ? (sl[0].f == cur.fx ? 0 : sl[1].f == cur.fx ? 1 : sl_first ^ 1) : sl[0].f >= 0 ? 0 : 1;
                slow_kc = (uint16_t)(cyc > 999000u ? 999 : cyc / 1000u);
                fx_slow |= 1u << sl[k].f; fx_stop(&sl[k]);
                vols_release(sl[k ^ 1].f >= 0 ? vol_ours : 0);   /* its tracks back next block, with the other's kept */
            }
        }
    } else fx_over = 0;
}

/* ---- main loop: the error report (only if a locate went wrong: the numbers for Tim's photo) ---- */
static char *put_s(char *o, const char *s) { while (*s) *o++ = *s++; return o; }
static char *put_i(char *o, int32_t v)
{
    char t[12]; int n = 0; uint32_t u = v < 0 ? (uint32_t)-v : (uint32_t)v;
    if (v < 0) *o++ = '-';
    do { t[n++] = (char)('0' + u % 10u); u /= 10u; } while (u);
    while (n) *o++ = t[--n];
    return o;
}
static void tc_service(void)
{
    if (report) {
        report = 0;
        const int erred = err_hi >= err_lo && (err_lo != 0 || err_hi != 0);   /* a locate landed off (0.21: the range is
                                                      * unset, lo > hi, when nothing jumped: 0.20 took that for an error) */
        if ((fail & ~1) || erred) {                   /* fail 1: the tape stopped under s6, nothing wrong */
            char t[48], *o = t;
            o = put_s(o, "s6 jumps "); o = put_i(o, n_jumps);
            if (err_hi >= err_lo) { o = put_s(o, " err"); o = put_i(o, err_lo); o = put_s(o, ".."); o = put_i(o, err_hi); }
            o = put_s(o, " lat"); o = put_i(o, tc_lat); o = put_s(o, " b"); o = put_i(o, tc_bias);
            if (fail) { o = put_s(o, " f"); o = put_i(o, fail); }
            *o = 0; op1_toast(t);
        }
    }
}
static void tc_event(int id, int32_t arg)
{
    if (id == OP1_EV_SERVICE) tc_service();
    else if (id == OP1_EV_MODE && arg != 2 && arg != 3) page_left = 1;   /* off tape and mixer: let s6 go */
}

/* ---- the pop-up while s6 is held (0.18, Tim's design; gone on release) ----
 * A little window on the left with an icon, Tim's: the butcher's knife for chop (in the UI blue), the fist for punch
 * (FX mode, in orange). The main window beside it:
 *   punch: the effect's name, and its orange value right-aligned (a warning takes the value's place); far right an
 *     orange bar (a master effect) or 4 squares (one with track options), tracks 1 to 4 from the top, a held one blue.
 *     Two effects (0.22, Tim's B): the newest's name and value a little higher, the older's name small and grey under
 *     them; the bar or squares are the newest's;
 *   chop: the length, an arrow in the LFO's darker blue (down: the press order, right: Up, left: Down), the width
 *     box top right (a light grey outline for the whole chop, dark blue for the part that plays), the chop bar below.
 *     With Back held, the main window is drawn mirrored: R246's text can't mirror, so the length is drawn then with
 *     our own line glyphs (tc_ui.h, test/gen_ui.py). */
#include "tc_ui.h"
static const uint8_t c_bg[4] = { 0, 0, 0, 0xFF }, c_frame[4] = { 0xB0, 0xB0, 0xBC, 0xFF }, c_lit[4] = { 0xB0, 0xB0, 0xBC, 0xFF },
                     c_dim[4] = { 0x60, 0x60, 0x68, 0xFF }, c_tick[4] = { 0x4B, 0x4B, 0x53, 0xFF },
                     c_head[4] = { 0xFF, 0xFF, 0xFF, 0xFF }, c_text[4] = { 0xFF, 0xFF, 0xFF, 0xFF },
                     c_fx[4] = { 0xFF, 0x5B, 0x37, 0xFF }, c_blue[4] = { 0x69, 0x8E, 0xFF, 0xFF },
                     c_leak[4] = { 0x36, 0x4B, 0x92, 0xFF },   /* Heaven's Gates' LFO fill (hl_screen.c C_LEAK) */
                     c_rec[4] = { 0xFF, 0x1E, 0x3C, 0xFF },    /* 0.24: Record writing (redder than the punch orange) */
                     c_fxd[4] = { 0x73, 0x29, 0x19, 0xFF };    /* 0.24: the loop's effects ahead of where it plays (c_fx dim) */
#define PX0 28
#define PX1 292
#define PY0 56
#define PY1 100
#define IX1 (PX0 + PY1 - PY0)                         /* the little window is square: 28 .. 72 */
#define MSUM (IX1 + PX1)                              /* the main window, 72 .. 292: a mirrored x is MSUM - x */
#define UPX(u) OP1_Q10((u) * 1.25)                    /* a line's width is in device pixels, 1.25 a unit */
#define LEN_X (IX1 + 8)                               /* chop: the length (size 11) */
#define LEN_Y 62
#define W_X0 251                                      /* chop: the width box */
#define W_X1 285
#define W_Y0 62
#define W_Y1 72
#define BAR_Y 89
#define NAME_Y 70                                     /* punch: the name and value (size 16), centred on the panel */
#define NAME_Y2 60                                    /* two effects (0.22, Tim's B): the newest's, a little higher */
#define OLD_Y 83                                      /* and the older's name under it (size 11, grey) */
#define TR_X0 279                                     /* punch: the bar, or the 4 squares */
#define TR_X1 285
#define TR_Y0 63
#define TR_Y1 93
#define VAL_X (TR_X0 - 6)                             /* the value ends here */
#define WARN_X (W_X0 - 6)                             /* chop's warning ends here */
#define LAT_Y 63                                      /* 0.24: "latch" (size 8, Tim: smaller, in line with the width box; test/gen_ui.py LAT has it and WARN_X) */
#define EDGE_GAP 2.5                                  /* 0.24: the loop on the bottom edge, between its bars */
static void tc_line(void *r, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t w, const uint8_t *c)
{
    op1_pt a = { x0, y0 }, b = { x1, y1 };
    op1_raster_line(r, &a, &b, w, c);
}
static void tc_poly(void *r, const int16_t *p, int mir, int32_t w, const uint8_t *c)   /* tc_ui.h's polylines */
{
    for (int n; (n = *p++) != 0; p += 2 * n)
        for (int i = 1; i < n; i++) {
            int32_t x0 = (int32_t)p[2 * i - 2] * 16, x1 = (int32_t)p[2 * i] * 16;
            if (mir) { x0 = OP1_Q10(MSUM) - x0; x1 = OP1_Q10(MSUM) - x1; }
            tc_line(r, x0, (int32_t)p[2 * i - 1] * 16, x1, (int32_t)p[2 * i + 1] * 16, w, c);
        }
}
typedef struct {                                      /* what the pop-up shows (make_view), as last drawn */
    char name[16], val[24];                           /* punch: the effect, its value or a warning; chop: the length, a warning */
    char name2[16];                                   /* punch: the older of two effects (0.22) */
    int8_t mode, trk, arrow;                          /* trk: -1 none, 0 the bar, 1 the squares; arrow: 0 down, 1 right, -1 left */
    uint8_t held, mirror;                             /* the held tracks (bit 0: track 1); Back's mirror */
    int32_t cw;                                       /* the width, as cw */
    uint8_t latch, inv, bars, wr;                     /* 0.24: Latch on; Record held (the fist turned over); the loop's bars
                                                       * (0: none), writing */
    int32_t pos, wn;                                  /* the loop's tick; Record held, the ticks this press wrote */
} view_t;
view_t tc_view;                                       /* the host test reads it */
#ifndef TC_CPU                                        /* the CPU build shows cycles in the value's place */
static const char *const KN_BAR[5] = { "1/4 bar", "1/2 bar", "1 bar", "2 bars", "4 bars" };
static const char *const KN_NOTE[6] = { "1/32", "1/16", "1/8", "1/4", "1/2", "1 bar" };
static const char *const KN_BEAT[5] = { "1/4 beat", "1/2 beat", "1 beat", "2 beats", "4 beats" };
static const char *const KN_FADE[5] = { "1/2 bar", "1 bar", "2 bars", "4 bars", "8 bars" };   /* bounce: the first 4 */
static const char *const KN_THROW[6] = { "1/16", "1/8", "1/8 dotted", "1/4", "1/4 dotted", "1/2" };
static const char *const KN_VOW[5] = { "oo", "oh", "ah", "eh", "ee" };
static const char *const KN_WOB[9] = { "none", "x0.25", "x0.5", "x0.75", "x1", "x1.25", "x1.5", "x1.75", "x2" };
static char *put_hz(char *o, int32_t hz)
{
    if (hz < 1000) { o = put_i(o, hz); return put_s(o, " hz"); }
    if (hz >= 10000) { o = put_i(o, (hz + 500) / 1000); return put_s(o, " khz"); }
    const int32_t t = (hz + 50) / 100;
    o = put_i(o, t / 10); *o++ = '.'; o = put_i(o, t % 10); return put_s(o, " khz");
}
static char *put_kn(char *o, int f)                   /* the effect's orange setting, as the label shows it */
{
    const int k = kv[f];
    switch (f) {
    case FX_CLOSE: case FX_THIN: case FX_PHASE: return put_s(o, KN_BAR[k]);
    case FX_WAH: case FX_TREM: return put_s(o, KN_NOTE[k]);
    case FX_GATE: return put_s(o, k ? KN_NOTE[k - 1] : "manual");
    case FX_FILTER: if (k == FL_FLAT) return put_s(o, "flat"); o = put_s(o, k < FL_FLAT ? "lp " : "hp ");   /* "low pass .. master" is too wide */ return put_hz(o, fl_hz(k));
    case FX_BOUNCE: return put_s(o, KN_FADE[k]);
    case FX_PUMP: if (!k) return put_s(o, "0 db"); *o++ = '-'; o = put_i(o, 2 * k); return put_s(o, " db");
    case FX_FADE: return put_s(o, KN_FADE[k]);
    case FX_WOBBLE: return put_s(o, KN_WOB[k]);
    case FX_CRUNCH: *o++ = '+'; o = put_i(o, 3 + 3 * k); return put_s(o, " db");
    case FX_GRIT: return put_hz(o, 44100 / GRIT_H[k]);
    case FX_RING: return put_hz(o, (int32_t)(((uint64_t)ring_step(lb_now, 0, k) * 44100) >> 32));
    case FX_COMB: return put_hz(o, 44100 * 256 / comb_dq8(lb_now, k));
    case FX_SWAY: return put_s(o, KN_BEAT[k]);
    case FX_GHOST: o = put_i(o, k + 1); return put_s(o, " s");
    case FX_PITCH: if (k < 12) { *o++ = '-'; return put_i(o, 12 - k); } *o++ = '+'; return put_i(o, k - 11);
    case FX_THROW: return put_s(o, KN_THROW[k]);
    case FX_FORMANT: return put_s(o, KN_VOW[(k + 4) >> 3]);   /* the nearest vowel */
    }
    return o;
}
#else
static char *put_cpu(char *o)                         /* "31k 40k": the last ~0.4 s, the peak since the change */
{
    const uint32_t n = cpu_now ? cpu_now : cpu_win, m = cpu_max;
    o = put_i(o, (int32_t)((n + 999) / 1000)); *o++ = 'k'; *o++ = ' ';
    o = put_i(o, (int32_t)((m + 999) / 1000)); *o++ = 'k'; return o;
}
#endif
static void make_view(const snap_t *s, view_t *v)
{
    v->mode = s->mode; v->name[0] = v->val[0] = v->name2[0] = 0; v->trk = -1; v->arrow = 0; v->held = 0; v->mirror = 0; v->cw = 0;
    v->latch = 0; v->inv = s->mode && s->rec && lp_mem(); v->bars = s->on ? lp_bars : 0; v->wr = lp_wr; v->pos = lp_pos; v->wn = lp_wn;
    const int lp = vw_loop;                           /* the loop plays keys too: what plays, not just what's held */
    const int8_t sfx = lp ? vw_fx : s->fx, sfx2 = lp ? vw_fx2 : s->fx2; const uint8_t str = lp ? vw_tr : s->tracks;
    if (s->mode == 0) {
        v->latch = lat_on;
        put_s(v->name, LEN_NAME[s->len])[0] = 0;
        v->arrow = s->order == 0 ? 0 : s->order == 1 ? 1 : -1;
        v->cw = cw;
        if (s->back) { if (bk_nomem) put_s(v->val, "no memory")[0] = 0; else v->mirror = 1; }   /* no memory: no mirror */
#ifdef TC_CPU
        if (!v->val[0]) put_cpu(v->val)[0] = 0;
#endif
        return;
    }
    const int f = sfx;                                /* the newest held. None: orange is the loop's length, and Record's
                                                       * name never shows (Tim) */
    if (f < 0) { if (s->rec && !lp_mem()) put_s(v->val, "no memory")[0] = 0; return; }   /* Record can't loop */
    put_s(v->name, FX_NAME[f])[0] = 0;
    if (sfx >= 0 && sfx2 >= 0) put_s(v->name2, FX_NAME[sfx2])[0] = 0;   /* two: the older under the newest */
    v->trk = fx_level(f) || f == FX_SWAY;
    char *o = v->val;
    if (v->trk) v->held = str;
    const int nomem = (f == FX_THROW && !tc_echo.ptr) || (f == FX_BOUNCE && !bo_mem());   /* ghost: its own (0.23) */
    if (nomem) o = put_s(o, "no memory");             /* a warning takes the value's place */
    else if (fx_slow >> f & 1) o = put_s(o, "too slow");   /* no cycle count: it would run into a long name */
#ifdef TC_CPU
    else o = put_cpu(o);                              /* the CPU build: the cycles in the value's place */
#else
    else o = put_kn(o, f);
#endif
    *o = 0;
}
enum { T_LEN, T_WARN, T_NAME, T_VAL, T_NAME_HI, T_VAL_HI, T_OLD, T_LATCH, T_N };   /* the text slots (0.22: two effects' three; 0.24 latch) */
#ifdef OP1_HOST
#ifdef TC_HOST_TEXT                                   /* a test that looks at the text defines it */
void host_text(int32_t xq, int y, int size, int align, const char *s, const uint8_t *c);
#else
static void host_text(int32_t xq, int y, int size, int align, const char *s, const uint8_t *c)
{ (void)xq; (void)y; (void)size; (void)align; (void)s; (void)c; }
#endif
#else
static uint32_t tobj[T_N][OP1_TEXT_SIZE / 4]; static uint8_t tmade[T_N]; static char tshown[T_N][24];
static const int32_t ident[9] = { 1024, 0, 0, 0, 1024, 0, 0, 0, 1024 };
static int streq(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
#endif
/* a text slot: its position, size, alignment (0 left of x, 2 right) and colour are fixed at its first draw */
static void tc_text(void *r, int slot, int32_t xq, int y, int size, int align, const uint8_t *c, const char *s)
{
    if (!*s) return;
#ifdef OP1_HOST
    (void)r; (void)slot; host_text(xq, y, size, align, s, c);
#else
    if (!tmade[slot]) { op1_text_ctor_a(tobj[slot], xq, y, size, c, align); tmade[slot] = 1; tshown[slot][0] = 1; }
    if (!streq(tshown[slot], s)) { put_s(tshown[slot], s)[0] = 0; op1_text_set(tobj[slot], tshown[slot]); }
    op1_text_draw(tobj[slot], r, ident);
#endif
}
static void tc_arrow(void *r, int32_t xq, int way, int mir)   /* xq: its left edge, Q10; the head in rows, as a fill */
{
#define MX(x) (mir ? OP1_Q10(MSUM) - (x) : (x))
    if (way == 0) {                                   /* down: 7.2 wide, 10 tall */
        const int32_t a = xq + OP1_Q10(3.5);
        tc_line(r, MX(a), OP1_Q10(LEN_Y + 0.5), MX(a), OP1_Q10(LEN_Y + 6.5), OP1_Q10(2), c_leak);
        for (int i = 0; i < 6; i++) {
            const int32_t y = OP1_Q10(LEN_Y + 5.8) + OP1_Q10(4.4) * (2 * i + 1) / 12, h = OP1_Q10(3.6) * (11 - 2 * i) / 12;
            tc_line(r, MX(a - h), y, MX(a + h), y, UPX(0.8), c_leak);
        }
        return;
    }
    const int32_t L = OP1_Q10(11.5), y = OP1_Q10(LEN_Y + 5.1), tip = way > 0 ? xq + L : xq;   /* right or left: 11.5 long */
    tc_line(r, MX(way > 0 ? xq : xq + L), y, MX(tip - way * OP1_Q10(3.5)), y, OP1_Q10(2), c_leak);
    for (int i = 0; i < 6; i++) {
        const int32_t x = tip - way * (OP1_Q10(4.4) - OP1_Q10(4.4) * (2 * i + 1) / 12), h = OP1_Q10(3.6) * (11 - 2 * i) / 12;
        tc_line(r, MX(x), y - h, MX(x), y + h, UPX(0.8), c_leak);
    }
}
static void tc_draw(void)
{
    const snap_t *s = &snaps[snap_i];
    if (!s->on || page_left || op1_tape_stefan()) return;
    void *r = op1_raster();
    view_t *v = &tc_view; make_view(s, v);
    for (int y = PY0 + 1; y < PY1; y += 2) tc_line(r, OP1_Q10(PX0), OP1_Q10(y), OP1_Q10(PX1), OP1_Q10(y), UPX(2.1), c_bg);
    if (v->inv)                                       /* 0.24: Record held, the fist turned over (Tim): an orange window */
        for (int y = PY0 + 1; y < PY1; y += 2) tc_line(r, OP1_Q10(PX0), OP1_Q10(y), OP1_Q10(IX1), OP1_Q10(y), UPX(2.1), c_fx);
    tc_poly(r, s->mode ? IC_PUNCH : IC_CHOP, 0, OP1_Q10(1.6), v->inv ? c_bg : s->mode ? c_fx : c_blue);
    tc_line(r, OP1_Q10(PX0), OP1_Q10(PY0), OP1_Q10(PX1), OP1_Q10(PY0), OP1_Q10(1), c_frame);
    if (v->bars) {                                    /* 0.24: the loop, its bars along the main window's bottom edge, filled
                                                       * as it plays. Tim: what it holds, a cell (lp_map) at a time: played,
                                                       * orange where an effect is recorded, white where not; ahead, dim orange
                                                       * or grey; red, what Record held writes in this press */
        tc_line(r, OP1_Q10(PX0), OP1_Q10(PY1), OP1_Q10(IX1), OP1_Q10(PY1), OP1_Q10(1), c_frame);
        const int n = v->bars; const int32_t L = n * LP_BAR, p1 = v->pos + 1, wn = v->wr ? v->wn : 0;
        const int32_t G = OP1_Q10(EDGE_GAP), seg = (OP1_Q10(PX1 - IX1) - G * (n - 1)) / n, yq = OP1_Q10(PY1);
        int32_t rs = p1 - wn; if (rs < 0) rs += L;    /* the red's first tick: wn ticks up to the play position */
        for (int i = 0; i < n; i++) {
            const int32_t a = OP1_Q10(IX1) + i * (seg + G), b0 = i * LP_BAR;
            const uint8_t *rc = 0; int32_t rx = a;    /* the run so far: its colour, where it starts */
            for (int32_t u = b0; u < b0 + LP_BAR; ) {   /* the bar in pieces: cells, cut where it plays and the red starts */
                int32_t u1 = u / LP_CELL * LP_CELL + LP_CELL;
                if (u < p1 && p1 < u1) u1 = p1;
                if (wn && u < rs && rs < u1) u1 = rs;
                int32_t d = v->pos - u; if (d < 0) d += L;   /* ticks behind the play position */
                const int rec = lp_mget(u);
                const uint8_t *c = wn && d < wn ? c_rec : u < p1 ? (rec ? c_fx : c_head) : rec ? c_fxd : c_tick;
                if (c != rc) { const int32_t x1 = a + seg * (u - b0) / LP_BAR; if (rc) tc_line(r, rx, yq, x1, yq, UPX(2), rc); rc = c; rx = x1; }
                u = u1;
            }
            tc_line(r, rx, yq, a + seg, yq, UPX(2), rc);
        }
    } else tc_line(r, OP1_Q10(PX0), OP1_Q10(PY1), OP1_Q10(PX1), OP1_Q10(PY1), OP1_Q10(1), c_frame);
    tc_line(r, OP1_Q10(PX0), OP1_Q10(PY0), OP1_Q10(PX0), OP1_Q10(PY1), OP1_Q10(1), c_frame);
    tc_line(r, OP1_Q10(PX1), OP1_Q10(PY0), OP1_Q10(PX1), OP1_Q10(PY1), OP1_Q10(1), c_frame);
    tc_line(r, OP1_Q10(IX1), OP1_Q10(PY0), OP1_Q10(IX1), OP1_Q10(PY1), OP1_Q10(1), c_frame);
    if (s->mode) {                                    /* punch */
        if (v->name2[0]) {                            /* two effects (0.22, Tim's B): the newest as one, a little higher;
                                                      * the older's name small and grey under it */
            tc_text(r, T_NAME_HI, OP1_Q10(IX1 + 8), NAME_Y2, 16, 0, c_fx, v->name);
            tc_text(r, T_VAL_HI, OP1_Q10(VAL_X), NAME_Y2, 16, 2, c_fx, v->val);
            tc_text(r, T_OLD, OP1_Q10(IX1 + 8), OLD_Y, 11, 0, c_lit, v->name2);
        } else {
            tc_text(r, T_NAME, OP1_Q10(IX1 + 8), NAME_Y, 16, 0, c_fx, v->name);
            tc_text(r, T_VAL, OP1_Q10(VAL_X), NAME_Y, 16, 2, c_fx, v->val);
        }
        if (v->trk == 0) tc_line(r, OP1_Q10(TR_X0), OP1_Q10((TR_Y0 + TR_Y1) / 2), OP1_Q10(TR_X1), OP1_Q10((TR_Y0 + TR_Y1) / 2), UPX(TR_Y1 - TR_Y0), c_fx);
        if (v->trk == 1)
            for (int t = 0; t < 4; t++) {                 /* 4 squares, 2.5 apart */
                const int32_t h = OP1_Q10(TR_Y1 - TR_Y0 - 7.5) / 4, yc = OP1_Q10(TR_Y0) + t * (h + OP1_Q10(2.5)) + h / 2;
                tc_line(r, OP1_Q10(TR_X0), yc, OP1_Q10(TR_X1), yc, h * 5 / 4, v->held >> t & 1 ? c_blue : c_fx);
            }
        return;
    }
    const int mir = v->mirror;                        /* chop */
    if (mir) tc_poly(r, LEN_MIR[s->len], 1, OP1_Q10(2), c_text);
    else tc_text(r, T_LEN, OP1_Q10(LEN_X), LEN_Y, 11, 0, c_text, v->name);
    tc_text(r, T_WARN, OP1_Q10(WARN_X), LEN_Y, 11, 2, c_text, v->val);
    if (v->latch && !v->val[0]) {                     /* a warning goes first */
        if (mir) tc_poly(r, LAT_MIR, 1, OP1_Q10(2), c_blue);   /* 0.25 (Tim): with Back it flips too, in our glyphs */
        else tc_text(r, T_LATCH, OP1_Q10(WARN_X), LAT_Y, 8, 2, c_blue, "latch");
    }
    tc_arrow(r, OP1_Q10(LEN_X + 5) + LEN_W[s->len] * 16, v->arrow, mir);
    {                                                 /* the width box */
        const int32_t c = v->cw < 0 ? -v->cw : v->cw, wq = OP1_Q10(W_X1 - W_X0), keep = wq - (int32_t)((int64_t)wq * c / CW_FULL);
        const int32_t a = v->cw > 0 ? OP1_Q10(W_X1) - keep : OP1_Q10(W_X0), b = a + keep, yc = OP1_Q10(W_Y0 + W_Y1) / 2;
        tc_line(r, MX(a), yc, MX(b), yc, UPX(W_Y1 - W_Y0), c_leak);
        const int32_t x0 = MX(OP1_Q10(W_X0)), x1 = MX(OP1_Q10(W_X1));   /* the outline */
        tc_line(r, x0, OP1_Q10(W_Y0), x1, OP1_Q10(W_Y0), OP1_Q10(1), c_frame);
        tc_line(r, x0, OP1_Q10(W_Y1), x1, OP1_Q10(W_Y1), OP1_Q10(1), c_frame);
        tc_line(r, x0, OP1_Q10(W_Y0), x0, OP1_Q10(W_Y1), OP1_Q10(1), c_frame);
        tc_line(r, x1, OP1_Q10(W_Y0), x1, OP1_Q10(W_Y1), OP1_Q10(1), c_frame);
    }
    const int n = d_n, play = d_play; const uint32_t held = d_held; const int h = d_head;
    if (n <= 0) return;
    const int32_t X0 = OP1_Q10(LEN_X), W = OP1_Q10(PX1 - 8 - LEN_X);
    for (int i = 0; i <= n; i++) {
        const int32_t xq = X0 + W * i / n;
        tc_line(r, MX(xq), OP1_Q10(BAR_Y - 3), MX(xq), OP1_Q10(BAR_Y + 3), 0x4CC, c_tick);
    }
    for (int c = 0; c < n; c++) {
        if (!(held >> c & 1) && c != play) continue;
        const int32_t xa = X0 + W * c / n + OP1_Q10(1.5), xb = X0 + W * (c + 1) / n - OP1_Q10(1.5);
        tc_line(r, MX(xa), OP1_Q10(BAR_Y), MX(xb > xa ? xb : xa + OP1_Q10(1)), OP1_Q10(BAR_Y), OP1_Q10(4), c == play ? c_lit : c_dim);
    }
    const int32_t xh = X0 + W * h / 1024;
    tc_line(r, MX(xh), OP1_Q10(BAR_Y - 6), MX(xh), OP1_Q10(BAR_Y + 6), OP1_Q10(1.4), c_head);
#undef MX
}

static const struct op1_tape_hooks tc_hooks = { .block = tc_block, .draw = tc_draw };
/* s6 on the tape screen and the mixer (0.20): two features that both take it can't both run, so the workshop asks which
 * one stays on (Chop And Punch and its CPU build, barcpu) */
static const char *const tc_claims[] = { "key:tape:s6", "key:mixer:s6", 0 };
#ifdef TC_CPU
#define TC_ID "barcpu"
#define TC_FEATURE FEATURE_barcpu
#else
#define TC_ID "chopunch"                             /* 0.22 (Tim): the file chopunch.knl; tapechop before */
#define TC_FEATURE FEATURE_chopunch
#endif
const op1_feature_t TC_FEATURE = {
    .api = OP1_FEATURE_API, .priority = 880, .name = TC_ID, .input = tc_input, .event = tc_event,
    .tape = &tc_hooks, .claims = tc_claims,
};
