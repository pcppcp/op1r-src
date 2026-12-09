/* "quad" LFO: four LFOs in one LFO slot (6 waveforms, tempo sync, smoothing, phase offset, 6 types), each routed to a
 * synth / drum engine knob, an envelope stage or an FX knob.
 *
 * Runs in the MIDI LFO class (lfo type 4): the DB row "quad" resolves to it via the lfo_types name compare hook, and
 * the MIDI LFO vtable apply / trigger entries are redirected here (hook.S, make_firmware.py). Anything without the
 * quad marker keeps the original MIDI LFO code.
 *
 * Parameter words (8 x 16 bit, saved with the patch) = one 128-bit little-endian bit stream (bit 0 = w[0] bit 0):
 *   bits 0..119   4 LFOs x 30 bits, LFO i at bit 30 i:  rate 6 | sync 1 | wave 3 | smooth 3 | offset 3 | type 3 |
 *                 target 5 | amount 6 (+32)
 *                 rate 0..63: free 0.05 .. 20 Hz (exponential), sync: tempo division index (QL_DIVS)
 *                 wave 0 sine, 1 triangle, 2 ramp up, 3 ramp down, 4 square, 5 sample & hold, 6 lorenz x, 7 lorenz z
 *                 (Lorenz attractor, docs/62: one wing loop per cycle, the offset field is the chaos rho 28 .. 14)
 *                 smooth 0..7: one-pole slew, 2^smooth x 2.9 ms; offset 0..7: start phase in 1/8 cycles
 *                 amount -31..31 (full = +-32767); type see QT_*
 *                 target 0..11: synth (drum) knob blue..red, envelope A D S R, FX knob blue..red;
 *                 12..23: LFO j (0..3) x (frequency, amount, phase offset) = 12 + 3 j + k (not its own: skipped
 *                 by the white encoder, ignored if stored - a self target alone would reach no knob)
 *                 24..26: engine page 2 blue / green / white, 27..29: FX page 2 blue / green / white (plugin engines
 *                 / FX only: words 5..7 of the knob words, 0..32767; engine page 2 is synth only, none on drums)
 *   bits 120..127 marker 0xA5 (w[7] = 0xA5xx, negative: never a stock MIDI LFO word) = no LFO muted. Shift + push mutes one
 *                 LFO: its bit in the marker flips (family (b & 0xB2) == 0xA0, bits 6 / 3 / 2 / 0 = LFO 4 / 3 / 2 / 1)
 * Older quad formats (op1r <= 15, per-word markers) are not read any more.
 * LFO targets (modulation from the modulator's value of the previous block, so order and feedback are harmless):
 *   frequency  x 2^(+-2 octaves) at full amount;  amount  x (0 .. 2);  phase offset  +-1/2 cycle.
 *   Several LFOs on the same target add up. The modulator's own amount scales its effect.
 * Types: VOIC  per-voice phase, runs while the voice plays (never reset)
 *        FREE  one shared free-running phase
 *        GATE  per-voice phase, restarts at the voice's note-on
 *        MONO  shared phase, restarts at every note-on
 *        SHOT  per voice, restarts at note-on, stops after one cycle (holds the end value)
 *        RAND  per voice, a new random value at each note-on, held
 *   FX targets and drums have no per-voice state: there VOIC = FREE, GATE = MONO, 1SHT / RAND are shared.
 * Note-on: VoiceCtl calls the voice LFO object's vt+0x1c trigger(this, words) for every synth (0x019673DC) and
 * drum (0x0196735E) note-on while the LFO is active (lfo_active); for the MIDI LFO class these are bare RTS.
 *
 * Controls on the LFO page (encoder press blue..red selects LFO 1..4; turns edit the selected one):
 *   blue frequency / division, green amount, white target (21: own F / A / O skipped, wraps), red type (6, wraps)
 *   Shift held (table of all four): blue phase offset, green smoothing, white waveform, red sync on / off
 *   Shift + push of an encoder: mute / unmute that LFO (a 46 ms gain fade, the phase keeps running; the row goes grey)
 *
 * Firmware calls (fw 246, docs/10):
 *   synth knobs   Ranges::knob_range_synth(knob, &mod, engine, 0xFF801724)   (apply pass 0)
 *   envelope      0x019F69B0(stage, &mod, 0xFF801724)                         (apply pass 1)
 *   FX knobs      0x01A1DE68(&mod, 0x01DE5C50 + fx_type*0x30 + knob*6, 0xFF801724 + knob*2)
 *                 (FX-object apply, pass 2 = synth FX, 5 = drum FX)
 *   drum knobs    Ranges 0x01A1E57C(knob, &mod, drum engine 0xFF801704[drum slot], 0xFF801724)   (pass 3)
 *   drum env      0x01A1DE68(&mod, 0x01DE56C8 + stage*6, 0xFF801724 + stage*2)                     (pass 4)
 * mod = signed Q15 offset in knob units. The firmware calls apply once per ACTIVE voice and block: per-voice LFOs
 * advance there; shared LFOs advance by elapsed time from the Blackfin CYCLES counter (block length learned from
 * the per-voice calls), so they keep running between notes (screen included). */
#include "../op1_synth.h"
#include "../screens/op1r_settings.h"

#ifndef OP1_HOST
#define KNOB_RANGE_SYNTH ((void (*)(int, int16_t *, int, void *))0x01A1DFEC)
#define KNOB_RANGE_DRUM  ((void (*)(int, int16_t *, int, void *))0x01A1E57C)
#define DRUM_ENGINE()    (((const int *)0xFF801704)[*(volatile int *)0xFF8016D8 & 7])
#define DRUM_FX_TYPE()   (((const int *)0xFF801754)[*(volatile int *)0xFF8016D8 & 7])
#define DRUM_ENV_RANGE(k) ((const int16_t *)(0x01DE56C8 + (k) * 6))
#define FX_KNOB_MOD      ((void (*)(int16_t *, const int16_t *, int16_t *))0x01A1DE68)   /* (&mod, range, &param) */
#define FX_RANGE(type, k) ((const int16_t *)(0x01DE5C50 + (type) * 0x30 + (k) * 6))
#define FX_PARAM(k)      ((int16_t *)0xFF801724 + (k))
#define ENV_MOD          ((void (*)(int, int16_t *, void *))0x019F69B0)
#define STAGE_PARAMS     ((void *)0xFF801724)
#define SYNTH_LFO_OBJ    ((void *const *)0x01AAAD6C)          /* [6] per-voice LFO objects */
#define SYNTH_ENGINE()   (((const int *)0xFF8016E4)[*(volatile int *)0xFF8016D4 & 7])
#define SYNTH_FX_TYPE()  (((const int *)0xFF801734)[*(volatile int *)0xFF8016D4 & 7])
#define PAGE_POS(scr)    (QL_MASTER_SCR(scr) ? 2 : *(volatile int *)0x01DE4C40 == 1)   /* 2: the master LFO page (ql_master.h) */
#define PAGE_WORDS(pos)  ((pos) == 2 ? (const int16_t *)ml_words() : (const int16_t *)(((pos) ? 0xFF801644 : 0xFF8014C4) + \
                          (*(volatile int *)((pos) ? 0xFF8016D8 : 0xFF8016D4) & 7) * 16))
#define MASTER_TYPE()    (*(volatile int32_t *)0xFF801090)        /* master FX type 0..7 */
#define TEMPO_RATE()     (*(volatile uint32_t *)0x01AADAD4)   /* metronome: bpm x 1662149 = 8 cycles per beat per 128 samples at 44.1 kHz (2 audio blocks) */
#define SHIFT_HELD()     (*(volatile uint8_t *)0x01DD7F78)
/* LFO switched on (Shift + T4) in the current slot: synth 0x01AAAC28[synth slot], drum 0x01AAAC38[drum slot 0x01AAAC10]
 * (getters 0x0196726C / 0x0196724C; the stock note-on 0x019673DC / 0x0196735E checks the same bytes) */
#define LFO_ON(pos)      ((pos) == 2 ? ml_on : ((volatile uint8_t *)((pos) ? 0x01AAAC38 : 0x01AAAC28))[(pos) ? (*(volatile int *)0x01AAAC10 & 7) \
                                                                                        : (*(volatile int *)0xFF8016D4 & 7)])
extern int mx_engine_plugin(int n), mx_fx_plugin(int n);            /* dispatcher.c */
#define ENGINE_PLUGIN(sel) mx_engine_plugin((sel) - OP1_ENGINE_MAGIC)
#define FX_PLUGIN(sel)     mx_fx_plugin((sel) - OP1_ENGINE_MAGIC)
#define LFO_RANGE_OK     ((int (*)(int, int, const int16_t *))0x01A1DF9C)   /* stock LFO word range check */
static uint32_t irq_off(void) { uint32_t m; __asm__ volatile ("cli %0;" : "=d"(m) : : "memory"); return m; }
static void irq_on(uint32_t m) { __asm__ volatile ("sti %0;" : : "d"(m) : "memory"); }
#else                                                          /* host test: harness/quadlfo_test.c */
void host_knob_range_synth(int, int16_t *, int, void *);
void host_fx_knob_mod(int16_t *, const int16_t *, int16_t *);
extern int16_t host_fx_range[8][3], host_fx_params[8];
void host_env_mod(int, int16_t *, void *);
extern void *host_lfo_obj[6];
extern int16_t host_lfo_words[8];
#define KNOB_RANGE_SYNTH host_knob_range_synth
void host_knob_range_drum(int, int16_t *, int, void *);
#define KNOB_RANGE_DRUM  host_knob_range_drum
#define DRUM_ENGINE()    3
#define DRUM_FX_TYPE()   5
#define DRUM_ENV_RANGE(k) ((const int16_t *)host_fx_range[k])
#define FX_KNOB_MOD      host_fx_knob_mod
#define FX_RANGE(type, k) ((void)(type), (const int16_t *)host_fx_range[k])
#define FX_PARAM(k)      (&host_fx_params[k])
#define ENV_MOD          host_env_mod
extern int16_t host_stage[8]; extern int host_eng_plugin, host_fx_plugin;
#define STAGE_PARAMS     ((void *)host_stage)
#define ENGINE_PLUGIN(sel) ((void)(sel), host_eng_plugin)
#define FX_PLUGIN(sel)     ((void)(sel), host_fx_plugin)
#define SYNTH_LFO_OBJ    ((void *const *)host_lfo_obj)
#define SYNTH_ENGINE()   14
#define SYNTH_FX_TYPE()  5
#define PAGE_POS(scr)    (QL_MASTER_SCR(scr) ? 2 : host_pos)
#define PAGE_WORDS(pos)  ((pos) == 2 ? (const int16_t *)ml_words() : (const int16_t *)host_lfo_words)
extern int host_master_type;
#define MASTER_TYPE()    (host_master_type)
extern uint32_t host_cycles, host_tempo_rate; extern int host_shift, host_pos;
#define TEMPO_RATE()     (host_tempo_rate)
#define SHIFT_HELD()     (host_shift)
extern int host_lfo_on[2];
#define LFO_ON(pos)      ((pos) == 2 ? ml_on : host_lfo_on[pos])
#define READ_CYCLES()    (host_cycles)
int host_lfo_range_ok(int type, int i, const int16_t *v);
#define LFO_RANGE_OK     host_lfo_range_ok
static uint32_t irq_off(void) { return 0; }
static void irq_on(uint32_t m) { (void)m; }
#endif
#ifndef READ_CYCLES
static inline uint32_t READ_CYCLES(void) { uint32_t c; __asm__ volatile ("%0 = CYCLES;" : "=d"(c)); return c; }
#endif
enum { QL_SYNTH = 0, QL_ENV = 1, QL_FX = 2 };
/* master LFO (lfo/ql_master.h): LFO page 2 of this code (0 synth, 1 drum) */
void *ql_master_scr[2];                                       /* dispatcher.c: the master LFO's quad / pond screen objects */
#define QL_MASTER_SCR(scr) ((scr) && ((scr) == ql_master_scr[0] || (scr) == ql_master_scr[1]))
static volatile uint8_t ml_on;
static int16_t *ml_words(void);

enum { QT_VOICE, QT_FREE, QT_GATE, QT_MONO, QT_1SHT, QT_RAND, QT_N };
static const char *const ql_type_name[QT_N] = { "VOIC", "FREE", "GATE", "MONO", "SHOT", "RAND" };
#define QL_NTGT 30                                           /* 12 knob / env / fx, 4 LFOs x 3, 3 + 3 page 2 */
#define QL_P2   24                                           /* first page-2 target (engine 24..26, FX 27..29) */
#define QL_MARK 0xA5
/* The marker byte (bits 120..127) is also the per-LFO mute: the quad family is (b & 0xB2) == 0xA0 (bits 7 and 5 set, 4 and
 * 1 clear; fox 0xA6 and pond 0xA7 have bit 1 set, so they stay outside), and bits 6, 3, 2, 0 are the mutes of LFO 4, 3,
 * 2, 1: an LFO is muted when its bit differs from QL_MARK's (0xA5 = no LFO muted, so every earlier save reads as before). */
static const uint8_t ql_mute_bit[4] = { 0x01, 0x04, 0x08, 0x40 };
static inline int ql_mark_quad(unsigned hi) { return (hi & 0xB2) == 0xA0; }
#define FOX_MARK 0xA6                                        /* the dropped "fox" LFO (docs/63): its words still load, as silent quad */
#define POND_MARK 0xA7                                       /* "pond" LFO (docs/64): four competing species */
#define TILT_MARK 0xAA                                       /* "tilt" LFO (lfo/ql_tilt.h): its parameters in the patch JSON */
#define TWIST_MARK 0xAB                                      /* "twist" LFO (the same file) */
int ql_is_tilt(const int16_t *w), ql_is_twist(const int16_t *w), ql_is_esc(const int16_t *w);
static int tl_apply(int pos, int pass);

typedef struct { uint8_t wave, sync, smooth, off, rate, type, tgt, tl, tk; int8_t amt; int16_t a128; uint32_t inc, phoff; uint8_t bloom, mute; int8_t xpol; } ql_lfo;   /* bloom: the pond's chaos */
/* sv: the slewed waveform value; val: what everything reads = sv scaled by the mute gain (1 - mc / 32768; mc 0 = not
 * muted, so val == sv and a state at rest is unmuted); mc moves towards 32768 (muted) or 0 in ql_step */
typedef struct { uint32_t ph, cnt; int16_t val, rnd, sv; uint16_t mc; uint8_t done; int32_t lx, ly, lz, d1, d2; } ql_st;   /* lx..lz: Lorenz (lz 0 = start); pond: lx..d1 populations, d2 started */
static inline int ql_is_lfo(const ql_lfo *o) { return o->tgt >= 12 && o->tgt < QL_P2; }   /* LFO -> LFO target */
static inline int ql_p2(const ql_lfo *o) { return o->tgt >= QL_P2; }                      /* page-2 word 5 + k */
/* page-2 word (5..7) of a plugin engine / FX: + mod, 0..32767 (engine words: 0 = unset = 8192, kept >= 1) */
static void ql_p2_mod(int16_t *w, int16_t mod, int engine)
{
    int v = *w;
    if (engine && !v) v = 8192;
    v += mod;
    *w = (int16_t)(v < 1 ? 1 : v > 32767 ? 32767 : v);             /* >= 1: 0 = unset (engine 8192, tape mix 50 %) */
}

/* page-2 values as modulated last (0 engine, 1 synth FX, 2 drum FX; words 5..7) and when (CYCLES): plugin screens show
 * them through op1_page2_live while the LFO applies them (the stage copy is not what the screens read) */
static volatile int16_t ql_p2_shown[4][3];                    /* + 3: master FX */
static volatile uint32_t ql_p2_at[4][3];
static volatile uint8_t ql_p2_ok[4][3];                        /* set when applied, cleared when stale (CYCLES wraps)*/
/* page-1 FX words as modulated last (synth, drum, master FX; words 0..3): the same for screens that read the stored words */
static volatile int16_t ql_p1_shown[3][4];
static volatile uint32_t ql_p1_at[3][4];
static volatile uint8_t ql_p1_ok[3][4];
static inline void ql_p1_set(int pos, int k, int16_t v) { ql_p1_shown[pos][k] = v; ql_p1_at[pos][k] = READ_CYCLES(); ql_p1_ok[pos][k] = 1; }
static inline void ql_p1_note(int pos, int k) { ql_p1_set(pos & 1, k, *FX_PARAM(k)); }
static ql_st sh_st[3][4];                                     /* shared state per page (synth, drum, master) */
static ql_st v_st[6][4];                                      /* per synth voice */
static volatile int16_t disp_all[3][4];                       /* last per-voice output (before amount), screen */
static volatile uint32_t ph_cyc_all[3];                       /* CYCLES at the last shared update per page */
static volatile uint32_t cpb = 580500;                        /* cycles per audio block, 64 frames (learned; start: 400 MHz) */
static uint32_t voice_cyc[6];
static uint32_t ql_rng = 0x9E3779B9u;
volatile uint8_t ql_sel[3];                                   /* selected LFO per page (synth / drum / master) */

/* op1r <= 15 quad words: a 0x4000 / 0x6000 marker in each of words 4..7. Not decoded any more, but still a quad LFO
 * (never handed to the MIDI LFO code, whose range asserts would lock the OP-1): they read as defaults (silent) and
 * become the current format, all four LFOs at defaults, on the first edit. */
static inline int ql_old_ctrl(int16_t c) { uint16_t m = (uint16_t)c & 0xE000; return m == 0x4000 || m == 0x6000; }
static int ql_is_old(const int16_t *w)
{
    return !ql_mark_quad((uint16_t)w[7] >> 8) && ((uint16_t)w[7] >> 8) != FOX_MARK && ((uint16_t)w[7] >> 8) != POND_MARK && ql_old_ctrl(w[4]) && ql_old_ctrl(w[5]) && ql_old_ctrl(w[6]) && ql_old_ctrl(w[7]);
}
static int ql_is_fox(const int16_t *w) { return ((uint16_t)w[7] >> 8) == FOX_MARK; }   /* dropped: read as an old set */
int ql_is_pond(const int16_t *w) { return ((uint16_t)w[7] >> 8) == POND_MARK; }
/* every hook (apply / trigger stubs, range check, read, screen, keys): quad, pond, old and dropped fox words */
int kn_ext_match(const int16_t *w), kn_ext_marker(int hi);           /* Heaven's Gates (hvnsg8s/hl_glue.c) */
int kn_ext_apply(int which, void *self, const int16_t *w, int pass);
void kn_ext_trig(int which, void *self, const int16_t *w);
#ifdef OP1_HOST                                                   /* host tests: no Heaven's Gates */
__attribute__((weak)) int kn_ext_match(const int16_t *w) { (void)w; return 0; }
__attribute__((weak)) int kn_ext_marker(int hi) { (void)hi; return 0; }
__attribute__((weak)) int kn_ext_apply(int which, void *self, const int16_t *w, int pass) { (void)which; (void)self; (void)w; (void)pass; return 0; }
__attribute__((weak)) void kn_ext_trig(int which, void *self, const int16_t *w) { (void)which; (void)self; (void)w; }
#endif
int ql_is_quad(const int16_t *w) { return kn_ext_match(w) || ql_mark_quad((uint16_t)w[7] >> 8) || ql_is_fox(w) || ql_is_pond(w) || ql_is_esc(w) || ql_is_old(w); }

/* patch loading validates the 8 LFO words one by one against the LFO type's ranges (parse_patch_json, CALL
 * 0x01A1DF9C at 0x01A042A2, each word in one temporary, words 0..7 in order, stops at the first failure). A failure
 * ends in the assert patch.cpp:390 "Invalid synth patch ... error 27" = the OP-1 locks at boot, so quad words must
 * always pass. quad runs as the midi type (4). Current quad words: marker 0xA5 in the high byte of word 7 (or a per-LFO
 * mute variant of it, ql_mark_quad); op1r <= 15
 * quad words: 0x4000 / 0x6000 marker in words 4..7 (read as defaults, ql_is_old). For type 4 words that fail the midi
 * ranges are accepted provisionally; word 7 decides: a quad set -> ok, otherwise the stock result.
 * Patches are parsed on several threads (boot, background jobs, main loop, key thread) and one can preempt another
 * inside its word loop: the state is per parse, found by the address of its word temporary (a local of
 * parse_patch_json, so on that parse's own stack). Not found (table full): word 7 decides alone. */
static struct { const int16_t *v; uint8_t bad, oldq; } lr_st[8];   /* parses in progress (v 0: free) */
int lfo_range_ok(int type, int i, const int16_t *v)
{
    int ok = LFO_RANGE_OK(type, i, v);
    if (type != 4) return ok;
    int k = 0;
    if (i == 0) {
        uint32_t m = irq_off();
        while (k < 8 && lr_st[k].v != v) k++;                     /* (left by a parse that ended early) */
        if (k == 8) for (k = 0; k < 8 && lr_st[k].v; k++) ;
        if (k < 8) { lr_st[k].v = v; lr_st[k].bad = 0; lr_st[k].oldq = 1; }
        irq_on(m);
    } else while (k < 8 && lr_st[k].v != v) k++;
    uint8_t none[2] = { 0, 1 };                                   /* a word failed the midi ranges / old quad markers */
    uint8_t *bad = k < 8 ? &lr_st[k].bad : &none[0], *oldq = k < 8 ? &lr_st[k].oldq : &none[1];
    if (i >= 4) *oldq &= (uint8_t)ql_old_ctrl(*v);
    if (!ok) *bad = 1;
    if (i < 7) return 1;
    int was_bad = *bad, was_oldq = *oldq;
    if (k < 8) lr_st[k].v = 0;                                    /* this parse is done */
    if (((uint16_t)*v >> 8) >= QL_MARK && ((uint16_t)*v >> 8) <= POND_MARK) return 1;   /* quad / fox / pond words */
    if (((uint16_t)*v >> 8) == TILT_MARK || ((uint16_t)*v >> 8) == TWIST_MARK) return 1;   /* tilt / twist */
    if (kn_ext_marker((uint16_t)*v >> 8)) return 1;              /* Heaven's Gates */
    if (ql_mark_quad((uint16_t)*v >> 8)) return 1;                /* quad words with muted LFOs */
    if (was_oldq) return 1;                                       /* old quad words */
    return !was_bad;
}
/* bit stream over the 8 words */
static uint32_t ql_get(const int16_t *w, int pos, int n)
{
    uint32_t v = 0;
    for (int k = 0; k < n; k++, pos++) v |= (uint32_t)(((uint16_t)w[pos >> 4] >> (pos & 15)) & 1) << k;
    return v;
}
static void ql_put(int16_t *w, int pos, int n, uint32_t v)
{
    for (int k = 0; k < n; k++, pos++) {
        uint16_t m = (uint16_t)(1u << (pos & 15)), x = (uint16_t)w[pos >> 4];
        w[pos >> 4] = (int16_t)((v >> k) & 1 ? x | m : x & ~m);
    }
}
static int clampq(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

/* tempo divisions (cycle length): shift of the metronome rate (8 cycles per beat), triplet = x 3/2 */
#define QL_DIVS 11
static const char *const ql_div_name[QL_DIVS] = { "4/1", "2/1", "1/1", "1/2", "1/4", "1/4T", "1/8", "1/8T", "1/16", "1/16T", "1/32" };
static const uint8_t ql_div_shift[QL_DIVS] = { 7, 6, 5, 4, 3, 3, 2, 2, 1, 1, 0 };

/* phase increment per audio block (64 frames, 128 voice samples): 0.05 Hz * 400^(x/32768) */
uint32_t ql_inc(int32_t x)                                       /* (also the slot machine's LFOs, screens/tfscreen.c) */
{
    if (x < 0) x = 0;
    if (x > 32767) x = 32767;
    int32_t oct = (x * 17702) >> 10;                              /* x * log2(400) / 32768, Q16 */
    int32_t f = oct & 0xFFFF;                                     /* 2^f ~ 1 + f (0.6565 + 0.3435 f) */
    uint32_t frac = 65536 + (((uint32_t)f * (uint32_t)(43025 + ((f * 22511) >> 16))) >> 16);   /* < 2^32 */
    uint32_t base = 311601;                                       /* 0.05 Hz * 2^32 * 64 / 44100 */
    return (uint32_t)(((uint64_t)base * frac) >> 16) << (oct >> 16);
}
static uint32_t ql_div_inc(int r)                                /* tempo division r (cycle length) */
{
    if (r >= QL_DIVS) r = QL_DIVS - 1;
    uint32_t inc = TEMPO_RATE() >> (ql_div_shift[r] + 1);           /* TEMPO_RATE: 8 cycles per beat per 2.9 ms; blocks are 1.45 ms */
    return (r == 5 || r == 7 || r == 9) ? inc + (inc >> 1) : inc;   /* triplets: 3 per 2 */
}
/* waveform value, Q15 */
static int32_t ql_shape(int wave, uint32_t phase, uint32_t cnt, int i)
{
    switch (wave) {
    case 1: { int32_t q = (int32_t)((phase + 0x40000000u) >> 16); return (q < 32768 ? q : 65535 - q) * 2 - 32767; }
    case 2: return (int32_t)phase >> 16;
    case 3: return ~((int32_t)phase >> 16);                       /* -32768 .. 32767 */
    case 4: return phase < 0x80000000u ? 32767 : -32767;
    case 5: { uint32_t x = (cnt + (uint32_t)i * 0x9E37u) * 2654435761u; x ^= x >> 15; return (int16_t)(x >> 16); }
    default: return op1_sin(phase >> 19);                  /* sin(2 pi phase / 2^32) */
    }
}
/* Lorenz attractor (docs/62): dx = 10 (y - x), dy = x (rho - z) - y, dz = x y - 8/3 z; state Q16, products from Q8
 * copies (no 64-bit multiply). adv = phase advance of this step (2^32 = one LFO cycle = one wing loop ~ 0.7 time
 * units); Euler sub-steps of <= 0.01, at most 16 (faster: slowed down). rho_k 0..7 = 28 .. 14 (from 24 down it settles into a wing,
 * faster the lower). Returns Q15. */
#define QL_L1 65536
static int32_t ql_lorenz(ql_st *s, uint32_t adv, int rho_k, int out_z, int rnd_start)
{
    if (!s->lz || s->lx > 100 * QL_L1 || s->lx < -100 * QL_L1 || s->ly > 100 * QL_L1 || s->ly < -100 * QL_L1 ||
        s->lz > 100 * QL_L1 || s->lz < 0) {                          /* start / runaway (products stay in 32 bit) */
        s->lx = QL_L1 + (rnd_start ? (s->rnd & 0x3FFF) * 16 : 0); s->ly = QL_L1; s->lz = 20 * QL_L1;
    }
    uint32_t dt = (uint32_t)(((adv >> 8) * 179u) >> 16);          /* time units Q16: adv / 2^32 * 0.7 * 2^16 */
    int n = (int)((dt + 654) / 655);                                /* sub-steps of <= 0.01 */
    if (n > 16) { n = 16; dt = 16 * 655; }
    int32_t h = n ? (int32_t)(dt / (uint32_t)n) : 0, rho = (28 * 256) - rho_k * 512;   /* Q8: 28 .. 14 */
    int32_t x = s->lx, y = s->ly, z = s->lz;
    for (int k = 0; k < n; k++) {
        int32_t xs = x >> 8, ys = y >> 8, zs = z >> 8;
        int32_t dx = 10 * (y - x), dy = xs * (rho - zs) - y, dz = xs * ys - ((z >> 8) * 683);
        x += ((dx >> 8) * h) >> 8; y += ((dy >> 8) * h) >> 8; z += ((dz >> 8) * h) >> 8;
    }
    s->lx = x; s->ly = y; s->lz = z;
    int32_t v = out_z ? (((z - 24 * QL_L1) >> 4) * 1638) >> 12 : ((x >> 4) * 1638) >> 12;   /* x / 20, (z - 24) / 20 */
    return v > 32767 ? 32767 : v < -32767 ? -32767 : v;
}
/* one-pole slew towards x over 2^sm x 2.9 ms (2^(sm + 1) blocks); k = elapsed blocks Q16. Rounded away from y (ceil
 * upwards, floor downwards): no dead band, y reaches x */
static int16_t ql_slew(int16_t y, int32_t x, int sm, uint32_t k)
{
    if (!sm) return (int16_t)x;
    k >>= sm + 1;
    if (k >= 65536) return (int16_t)x;
    int32_t d = x - y, r = d > 0 ? 65535 : 0;                     /* |d| < 2^16 */
    if (k <= 32768) return (int16_t)(y + ((d * (int32_t)k + r) >> 16));   /* fits 32 bit */
    return (int16_t)(y + (int32_t)(((int64_t)d * (int32_t)k + r) >> 16));
}
/* (a * k) >> 16 mod 2^32, exact, without a 64-bit multiply (libgcc on the Blackfin) */
static inline uint32_t ql_mulq16(uint32_t a, uint32_t k)
{
    uint32_t kl = k & 0xFFFF;
    return a * (k >> 16) + (a >> 16) * kl + (((a & 0xFFFF) * kl) >> 16);
}

static inline int16_t ql_out(int16_t val, int a128) { return (int16_t)(((int32_t)val * a128) >> 7); }

/* decode / encode LFO i (bit stream, see top) */
static const uint8_t ql_def_rate[4] = { 19, 31, 42, 54 };       /* ~0.3 / 1 / 3 / 8 Hz (= make_firmware.py defaults) */
static void pond_dec(const int16_t *w, int i, ql_lfo *o);    /* lfo/ql_pond.h */
static void ql_dec(const int16_t *w, int i, ql_lfo *o)
{
    o->xpol = 0;                                                  /* page 2's polarity: ql_x */
    if (ql_is_pond(w)) { pond_dec(w, i, o); o->xpol = 0; return; }
    if (ql_is_old(w) || ql_is_fox(w)) {                           /* old format / dropped fox: defaults, amount 0 */
        o->rate = ql_def_rate[i]; o->sync = 0; o->wave = 0; o->smooth = 0; o->off = 0; o->type = QT_VOICE;
        o->tgt = (uint8_t)i; o->tl = o->tk = 0; o->amt = 0; o->a128 = 0; o->mute = 0; o->inc = ql_inc((o->rate << 9) | 0x100); o->phoff = 0;
        return;
    }
    int b = 30 * i;
    { unsigned hi = (uint16_t)w[7] >> 8; o->mute = (uint8_t)(ql_mark_quad(hi) && ((hi ^ QL_MARK) & ql_mute_bit[i & 3]) != 0); }
    o->rate = (uint8_t)ql_get(w, b, 6); o->sync = (uint8_t)ql_get(w, b + 6, 1);
    o->wave = (uint8_t)ql_get(w, b + 7, 3); o->smooth = (uint8_t)ql_get(w, b + 10, 3);
    o->off = (uint8_t)ql_get(w, b + 13, 3); o->type = (uint8_t)clampq((int)ql_get(w, b + 16, 3), 0, QT_N - 1);
    o->tgt = (uint8_t)clampq((int)ql_get(w, b + 19, 5), 0, QL_NTGT - 1);
    int lt = o->tgt >= 12 && o->tgt < QL_P2;
    o->tl = lt ? (uint8_t)((o->tgt - 12) / 3) : 0; o->tk = lt ? (uint8_t)((o->tgt - 12) % 3) : 0;
    o->amt = (int8_t)clampq((int)ql_get(w, b + 24, 6) - 32, -31, 31); o->a128 = (int16_t)(o->amt * 127 / 31);
    if (o->sync) o->rate = (uint8_t)clampq(o->rate, 0, QL_DIVS - 1);
    o->inc = o->sync ? ql_div_inc(o->rate) : ql_inc((o->rate << 9) | 0x100);
    o->phoff = (uint32_t)o->off << 29;
}
static void ql_enc(const ql_lfo *o, int16_t *w, int i)
{
    int b = 30 * i;
    ql_put(w, b, 6, o->rate); ql_put(w, b + 6, 1, o->sync); ql_put(w, b + 7, 3, o->wave); ql_put(w, b + 10, 3, o->smooth);
    ql_put(w, b + 13, 3, o->off); ql_put(w, b + 16, 3, o->type); ql_put(w, b + 19, 5, o->tgt);
    ql_put(w, b + 24, 6, (uint32_t)(o->amt + 32));
    unsigned hi = ql_get(w, 120, 8), bit = ql_mute_bit[i & 3];     /* the marker keeps the other LFOs' mutes */
    if (!ql_mark_quad(hi)) hi = QL_MARK;
    hi = (hi & ~bit) | ((QL_MARK & bit) ^ (o->mute ? bit : 0));
    ql_put(w, 120, 8, hi);
}
/* Shift + push: toggle LFO i's mute in the words (only the marker's bit flips: the LFO's own fields stay as stored) */
/* Shift page 2 (Shift + < / > switch the Shift view: table / this): per LFO a rate multiplier 2^e (e -8..2: /256 .. x4, free and synced alike) and, synth /
 * drum only, a polarity (0 +-, 1 +, -1 -; the master keeps its own in the type field). Not in the 8 words (all 128 bits
 * are used): the patch JSON "op1r_qlfo": {"e": [4], "p": [4]} (synth / drum slot), the master's in the setting "mlqx". */
#ifndef OP1_HOST
#define QX_SLOT(pos) (*(volatile int *)((pos) ? 0xFF8016D8 : 0xFF8016D4) & 7)
#else
#define QX_SLOT(pos) ((void)(pos), 0)
#endif
int8_t qx_e[2][8][4], qx_p[2][8][4], qx_me[4];
static volatile uint8_t qx_gen;                                   /* bumped on each change: the audio cache decodes again */
volatile uint8_t ql_page2;                                        /* page 2 shown (dispatcher.c: Shift + < / >) */
static int8_t *qx_ev(int pos) { return pos == 2 ? qx_me : qx_e[pos & 1][QX_SLOT(pos)]; }
static uint32_t qx_shift(uint32_t inc, int e)
{
    if (e < 0) return inc >> -e;
    uint64_t v = (uint64_t)inc << e;
    return v > 0x7FFFFFFFu ? 0x7FFFFFFFu : (uint32_t)v;
}
static void ql_x(int pos, ql_lfo *L)                              /* decoded LFOs: the multiplier into inc, the polarity */
{
    const int8_t *e = qx_ev(pos);
    for (int i = 0; i < 4; i++) {
        if (L[i].wave >= 10) continue;                            /* pond: none */
        L[i].inc = qx_shift(L[i].inc, e[i]);
        L[i].xpol = pos == 2 ? 0 : qx_p[pos & 1][QX_SLOT(pos)][i];
    }
}
static void ql_toggle_mute(int16_t *w, int i)
{
    unsigned hi = ql_get(w, 120, 8);
    if (!ql_mark_quad(hi)) hi = QL_MARK;
    ql_put(w, 120, 8, hi ^ ql_mute_bit[i & 3]);
}
/* LFO -> LFO modulation: src[i] = LFO i's value (before amount) in this context, from the previous block */
static void ql_mod(ql_lfo *L, const int16_t *src)
{
    int32_t acc[4][3] = { { 0 } };
    for (int i = 0; i < 4; i++)
        if (ql_is_lfo(&L[i]) && L[i].tl != i) acc[L[i].tl][L[i].tk] += ql_out(src[i], L[i].a128);
    for (int j = 0; j < 4; j++) {
        int32_t f = clampq(acc[j][0], -32767, 32767), a = clampq(acc[j][1], -32767, 32767), o = clampq(acc[j][2], -32767, 32767);
        if (f) {                                                      /* 2^(f * 2 / 32768) octaves */
            int32_t x = f * 4, e = x >> 16, fr = x & 0xFFFF;         /* Q16 octaves: integer + fraction */
            uint32_t m = 65536 + (((uint32_t)fr * (uint32_t)(43025 + ((fr * 22511) >> 16))) >> 16);
            uint64_t inc = ((uint64_t)L[j].inc * m) >> 16;
            inc = e >= 0 ? inc << e : inc >> -e;
            L[j].inc = inc > 0x7FFFFFFFu ? 0x7FFFFFFFu : (uint32_t)inc;
        }
        if (a) L[j].a128 = (int16_t)clampq((L[j].a128 * (32768 + a)) >> 15, -127, 127);
        if (o) L[j].phoff += (uint32_t)o << 16;
    }
}

static inline int ql_group(const ql_lfo *o) { return o->tgt < 12 ? o->tgt >> 2 : o->tgt >= QL_P2 + 3 ? QL_FX : QL_SYNTH; }   /* (LFO targets: callers skip them) */
static inline int ql_dest(const ql_lfo *o)  { return o->tgt < 12 ? o->tgt & 3 : (o->tgt - QL_P2) % 3; }
/* shared state (no per-voice phase): drums, FX targets, FREE and MONO */
/* master LFO polarity (after Hundekraft kennel 3.2.3 screens/mlfo.c): the master steps every LFO as FREE, so its type
 * field holds the polarity: FREE (and anything else) +-, GATE +, MONO - (both step exactly like FREE). Unipolar:
 * (v + 32767) / 2, negated for -, for the FX knob targets and the LFO-to-LFO targets alike. Pond (waves 10..13): its type
 * is the retrig flag (ql_pond.h), no polarity. */
static inline int ql_pol(int pos, const ql_lfo *o) { return o->wave >= 10 ? 0 : pos != 2 ? o->xpol : o->type == QT_GATE ? 1 : o->type == QT_MONO ? -1 : 0; }
static inline int16_t ql_polar(int16_t v, int pol)
{
    if (!pol) return v;
    int32_t u = ((int32_t)v + 32767) >> 1;
    return (int16_t)(pol > 0 ? u : -u);
}
static inline int ql_shared(int pos, const ql_lfo *o) { return pos || ql_group(o) == QL_FX || o->type == QT_FREE || o->type == QT_MONO; }

static int32_t pond_lv(ql_st *s, const ql_lfo *o, uint32_t adv, int i);   /* lfo/ql_pond.h */
/* advance one state by k blocks (Q16) */
static void ql_step(ql_st *s, const ql_lfo *o, uint32_t k, int i)
{
    int32_t x;
    if (o->type == QT_RAND && o->wave < 6) x = s->rnd;               /* RAND: held value; Lorenz: a random start */
    else {
        uint32_t adv = 0;
        if (!(o->type == QT_1SHT && s->done)) {
            adv = k == 65536 ? o->inc : ql_mulq16(o->inc, k);
            uint32_t n = s->ph + adv;
            if (n < s->ph) { s->cnt++; if (o->type == QT_1SHT) { s->done = 1; n = 0xFFFFFFFFu; } }
            s->ph = n;
        }
        x = o->wave >= 10 ? pond_lv(s, o, adv, i) :
            o->wave >= 6 ? ql_lorenz(s, adv, o->off, o->wave == 7, o->type == QT_RAND) : ql_shape(o->wave, s->ph + o->phoff, s->cnt, i);
    }
    s->sv = ql_slew(s->sv, x, o->smooth, k);
    if (o->mute || s->mc) {                                          /* the mute gain: 46 ms (32 blocks) from end to end */
        uint32_t d = k >> 6;
        if (d > 32768u) d = 32768u;
        if (!d) d = 1;
        s->mc = (uint16_t)(o->mute ? (s->mc + d > 32768u ? 32768u : s->mc + d) : (s->mc > d ? s->mc - d : 0));
    }
    s->val = s->mc ? (int16_t)(((int32_t)s->sv * (int32_t)(32768 - s->mc)) >> 15) : s->sv;
}
static void ql_restart(ql_st *s)
{
    s->ph = 0; s->done = 0; s->cnt++;
    ql_rng = ql_rng * 1664525u + 1013904223u; s->rnd = (int16_t)(ql_rng >> 16);
    s->lz = 0; s->d2 = 0;                                            /* Lorenz / pond: from the start again */
}

/* elapsed time since `since` in blocks, Q16 (capped at 64 blocks: no jumps after long pauses) */
static uint32_t blocks_q16(uint32_t now, uint32_t since)
{
    uint32_t d = now - since, c = cpb;
    if (d > 64 * c) d = 64 * c;
    return (uint32_t)(((uint64_t)d << 16) / c);
}
/* advance the shared states of a page to now (audio thread) */
static void ql_advance_pos(int pos, const ql_lfo *L)
{
    uint32_t now = READ_CYCLES();
    if (now - ph_cyc_all[pos] < (cpb >> 2)) return;              /* already advanced this block (other voice / pass) */
    uint32_t b = blocks_q16(now, ph_cyc_all[pos]);
    ph_cyc_all[pos] = now;
    for (int i = 0; i < 4; i++) ql_step(&sh_st[pos][i], &L[i], b, i);
}
static void ql_dec_all(const int16_t *w, ql_lfo *L) { for (int i = 0; i < 4; i++) ql_dec(w, i, &L[i]); }
/* decoded + LFO-modulated parameters for the shared states of a page (src: shared values, per-voice LFOs: last voice) */
static void ql_dec_shared(const int16_t *w, int pos, ql_lfo *L)
{
    int16_t src[4];
    ql_dec_all(w, L); ql_x(pos, L);
    for (int i = 0; i < 4; i++) src[i] = ql_shared(pos, &L[i]) ? sh_st[pos][i].val : disp_all[pos][i];
    ql_mod(L, src);
}

/* audio thread: the words decoded once per change (per page), not per voice / pass / block. has_mod: some LFO
 * targets another one (the copies then get ql_mod). Synced rates follow the tempo, so they are refreshed. */
static struct { int16_t w[8]; uint8_t valid, has_mod, any_sync, gen, slot; ql_lfo L[4]; } qc[3];
static const ql_lfo *ql_cached(const int16_t *w, int pos)
{
    int i, slot = pos == 2 ? 0 : QX_SLOT(pos), same = qc[pos].valid && qc[pos].gen == qx_gen && qc[pos].slot == slot;
    for (i = 0; same && i < 8; i++) same = qc[pos].w[i] == w[i];
    if (!same) {
        for (i = 0; i < 8; i++) qc[pos].w[i] = w[i];
        qc[pos].gen = qx_gen; qc[pos].slot = (uint8_t)slot;
        ql_dec_all(qc[pos].w, qc[pos].L); ql_x(pos, qc[pos].L);
        qc[pos].has_mod = qc[pos].any_sync = 0;
        for (i = 0; i < 4; i++) {
            if (ql_is_lfo(&qc[pos].L[i]) && qc[pos].L[i].tl != i && qc[pos].L[i].a128) qc[pos].has_mod = 1;
            if (qc[pos].L[i].sync) qc[pos].any_sync = 1;
        }
        qc[pos].valid = 1;
    } else if (qc[pos].any_sync)
        for (i = 0; i < 4; i++) if (qc[pos].L[i].sync) qc[pos].L[i].inc = qx_shift(ql_div_inc(qc[pos].L[i].rate), qx_ev(pos)[i]);
    return qc[pos].L;
}
/* cached parameters, LFO-modulated into buf when needed; src: shared values, per-voice LFOs from v_st[v] (v >= 0) or
 * the last voice (v < 0) */
static const ql_lfo *ql_params(const int16_t *w, int pos, int v, ql_lfo *buf)
{
    const ql_lfo *C = ql_cached(w, pos);
    if (!qc[pos].has_mod) return C;
    int16_t src[4];
    for (int i = 0; i < 4; i++) {
        buf[i] = C[i];
        src[i] = ql_shared(pos, &C[i]) ? sh_st[pos][i].val : (v >= 0 ? v_st[v][i].val : disp_all[pos][i]);
        src[i] = ql_polar(src[i], ql_pol(pos, &C[i]));            /* master: unipolar LFOs */
    }
    ql_mod(buf, src);
    return buf;
}

int ql_apply_synth(void *self, const int16_t *w, int pass)
{
    if (kn_ext_match(w)) return kn_ext_apply(0, self, w, pass);
    if (pass != 0 && pass != 1) return 0;                         /* synth knobs 0, envelope 1: nothing else here */
    if (!LFO_ON(0)) return 0;                                     /* LFO off: nothing runs, nothing applied */
    int engine = SYNTH_ENGINE();
    int applied = 0, v = 0;
    for (int k = 0; k < 6; k++) if (SYNTH_LFO_OBJ[k] == self) { v = k; break; }
    if (ql_is_esc(w)) {                                           /* tilt / twist (lfo/ql_tilt.h): one shared state, block-timed */
        if (pass == 0) { uint32_t now = READ_CYCLES(), d = now - voice_cyc[v]; if (d > cpb / 2 && d < cpb * 2) cpb += ((int32_t)(d - cpb)) / 16; voice_cyc[v] = now; }
        return tl_apply(0, pass);
    }
    ql_lfo Lb[4], Lvb[4];
    const ql_lfo *L = ql_params(w, 0, -1, Lb);                    /* shared states' parameters */
    const ql_lfo *Lv = ql_params(w, 0, v, Lvb);                   /* this voice's parameters (its own LFO values) */
    if (pass == 0) {
        /* learn the block length: each voice object is called once per block while active */
        uint32_t now = READ_CYCLES(), d = now - voice_cyc[v];
        if (d > cpb / 2 && d < cpb * 2) cpb += ((int32_t)(d - cpb)) / 16;
        voice_cyc[v] = now;
        ql_advance_pos(0, L);
        for (int i = 0; i < 4; i++) if (!ql_shared(0, &Lv[i])) { ql_step(&v_st[v][i], &Lv[i], 65536, i); disp_all[0][i] = v_st[v][i].val; }
    }
    for (int i = 0; i < 4; i++) {
        int sh = ql_shared(0, &L[i]), g = ql_group(&L[i]);
        int a128 = sh ? L[i].a128 : Lv[i].a128;
        if (!a128 || g == QL_FX || ql_is_lfo(&L[i])) continue;
        int16_t mod = ql_out(ql_polar(sh ? sh_st[0][i].val : v_st[v][i].val, ql_pol(0, &L[i])), a128);
        if (ql_p2(&L[i])) {                                       /* engine page 2: plugin engines only */
            if (pass == 0 && ENGINE_PLUGIN(((int16_t *)STAGE_PARAMS)[4])) {
                int16_t *pw = (int16_t *)STAGE_PARAMS + 5 + ql_dest(&L[i]);
                ql_p2_mod(pw, mod, 1); applied = 1;
                ql_p2_shown[0][ql_dest(&L[i])] = *pw; ql_p2_at[0][ql_dest(&L[i])] = READ_CYCLES(); ql_p2_ok[0][ql_dest(&L[i])] = 1;
            }
        } else if (g == QL_SYNTH && pass == 0) { KNOB_RANGE_SYNTH(ql_dest(&L[i]), &mod, engine, STAGE_PARAMS); applied = 1; }
        else if (g == QL_ENV && pass == 1) { ENV_MOD(ql_dest(&L[i]), &mod, STAGE_PARAMS); applied = 1; }
    }
    return applied;
}

/* drums: pass 3 = drum engine knobs (per drum voice), pass 4 = drum envelope. Shared states by elapsed time. */
static int ql_drum(const int16_t *w, int pass)
{
    if (pass != 3 && pass != 4) return 0;
    if (!LFO_ON(1)) return 0;
    if (ql_is_esc(w)) return tl_apply(1, pass);
    ql_lfo Lb[4]; const ql_lfo *L = ql_params(w, 1, -1, Lb);
    ql_advance_pos(1, L);
    int engine = DRUM_ENGINE(), applied = 0;
    for (int i = 0; i < 4; i++) {
        int g = ql_group(&L[i]);
        if (!L[i].a128 || g == QL_FX || ql_is_lfo(&L[i]) || ql_p2(&L[i])) continue;   /* (no engine page 2 on drums) */
        int16_t mod = ql_out(ql_polar(sh_st[1][i].val, ql_pol(1, &L[i])), L[i].a128);
        int k = ql_dest(&L[i]);
        if (g == QL_SYNTH && pass == 3) { KNOB_RANGE_DRUM(k, &mod, engine, STAGE_PARAMS); applied = 1; }
        else if (g == QL_ENV && pass == 4) { FX_KNOB_MOD(&mod, DRUM_ENV_RANGE(k), FX_PARAM(k)); applied = 1; }
    }
    return applied;
}
int ql_apply_drum(void *self, const int16_t *w, int pass) { return kn_ext_match(w) ? kn_ext_apply(1, self, w, pass) : ql_drum(w, pass); }

int ql_apply_fx(void *self, const int16_t *w, int pass)
{
    if (kn_ext_match(w)) return kn_ext_apply(2, self, w, pass);
    if (pass == 3 || pass == 4) return ql_drum(w, pass);         /* drum engine / envelope via this object */
    if (pass != 2 && pass != 5) return 0;                         /* 2 = synth FX, 5 = drum FX */
    int pos = pass == 5;
    if (!LFO_ON(pos)) return 0;
    if (ql_is_esc(w)) return tl_apply(pos, pass);
    int fxtype = pos ? DRUM_FX_TYPE() : SYNTH_FX_TYPE();
    int applied = 0;
    ql_lfo Lb[4]; const ql_lfo *L = ql_params(w, pos, -1, Lb);
    ql_advance_pos(pos, L);
    for (int i = 0; i < 4; i++) {
        if (ql_group(&L[i]) != QL_FX || ql_is_lfo(&L[i]) || !L[i].a128) continue;
        int16_t mod = ql_out(ql_polar(sh_st[pos][i].val, ql_pol(pos, &L[i])), L[i].a128);
        int k = ql_dest(&L[i]);
        if (ql_p2(&L[i])) {                                       /* FX page 2: plugin FX only */
            if (!FX_PLUGIN(*FX_PARAM(4))) continue;
            ql_p2_mod(FX_PARAM(5 + k), mod, 0);
            ql_p2_shown[1 + pos][k] = *FX_PARAM(5 + k); ql_p2_at[1 + pos][k] = READ_CYCLES(); ql_p2_ok[1 + pos][k] = 1;
        } else { FX_KNOB_MOD(&mod, FX_RANGE(fxtype, k), FX_PARAM(k)); ql_p1_note(pos, k); }
        applied = 1;
    }
    return applied;
}

/* page-2 word k (0..2) as a screen should show it: the LFO-modulated value while the quad LFO applies it (within
 * ~32 blocks), else the stored word. fx 0: synth engine; fx 1: FX at pos (0 synth, 1 drum; master: no quad) */
int16_t ql_page2_live(int fx, int pos, int k, int16_t stored)
{
#ifndef OP1_HOST
    { extern int scn_show(int, int32_t *); int32_t v; if (pos == 2 && k >= 0 && k < 3 && scn_show(16 + k, &v)) return (int16_t)v; }   /* scenes */
#endif
    if (k < 0 || k > 2 || (fx && (pos < 0 || pos > 2))) return stored;
    int g = fx ? 1 + pos : 0;                                     /* 3: master FX (master LFO) */
    if (ql_p2_ok[g][k] && READ_CYCLES() - ql_p2_at[g][k] < cpb * 32) return ql_p2_shown[g][k];
    ql_p2_ok[g][k] = 0;
    return stored;
}
#ifndef OP1_HOST
int16_t op1_page2_live(int fx, int pos, int k, int16_t stored) { return ql_page2_live(fx, pos, k, stored); }   /* plugin export */
#endif
int16_t ql_page1_live(int pos, int k, int16_t stored)          /* FX word k (0..3) at synth / drum / master FX as an LFO set it last */
{
    if (k < 0 || k > 3 || pos < 0 || pos > 2) return stored;
#ifndef OP1_HOST
    { extern int scn_show(int, int32_t *); int32_t v; if (pos == 2 && scn_show(12 + k, &v)) return (int16_t)v; }   /* scenes: M1 / M2 held */
#endif
    if (ql_p1_ok[pos][k] && READ_CYCLES() - ql_p1_at[pos][k] < cpb * 32) return ql_p1_shown[pos][k];
    ql_p1_ok[pos][k] = 0;
    return stored;
}
#ifndef OP1_HOST
int16_t op1_page1_live(int pos, int k, int16_t stored) { return ql_page1_live(pos, k, stored); }   /* plugin export */
#endif

/* note-on (LFO object vt+0x1c, called by VoiceCtl for each note-on; v = synth voice, -1 = drums) */
static void ql_trigger(int pos, int v, const int16_t *w)
{
    for (int i = 0; i < 4; i++) {
        ql_lfo o; ql_dec(w, i, &o);
        if (v >= 0 && !ql_shared(pos, &o)) v_st[v][i].mc = o.mute ? 32768 : 0;   /* a voice starts at its LFO's mute state */
        if (o.type == QT_VOICE || o.type == QT_FREE) continue;
        if (ql_shared(pos, &o)) ql_restart(&sh_st[pos][i]);
        else if (v >= 0) ql_restart(&v_st[v][i]);
    }
}
void ql_trig_synth(void *self, const int16_t *w)
{
    if (kn_ext_match(w)) { kn_ext_trig(0, self, w); return; }
    if (!ql_is_quad(w) || ql_is_esc(w)) return;                  /* MIDI LFO: original is a bare RTS (tilt: no note-on restart) */
    int v = -1;
    for (int k = 0; k < 6; k++) if (SYNTH_LFO_OBJ[k] == self) { v = k; break; }
    ql_trigger(0, v, w);
}
void ql_trig_drum(void *self, const int16_t *w) { if (kn_ext_match(w)) { kn_ext_trig(1, self, w); return; } if (ql_is_quad(w) && !ql_is_esc(w)) ql_trigger(1, -1, w); }
void ql_trig_fx(void *self, const int16_t *w) { if (kn_ext_match(w)) kn_ext_trig(2, self, w); }   /* shared restarts happen in the voice trigger */

/* ---- controls (KeyHandler thread, via dispatcher.c key/knob hooks) ---- */
static int32_t step_acc[4];
void ql_press(int pos, int knob) { ql_sel[pos > 2 ? 0 : pos] = (uint8_t)(knob & 3); }
static int ql_steps(int knob, int delta)                          /* one step per detent (1024) */
{
    int32_t *acc = &step_acc[knob & 3];
    if ((*acc > 0 && delta < 0) || (*acc < 0 && delta > 0)) *acc = 0;
    *acc += delta;
    int st = *acc / 1024;
    *acc -= st * 1024;
    return st;
}
static int wrapq(int v, int n) { return ((v % n) + n) % n; }
/* targets a page offers: the master LFO (2) only the master FX knobs (page 1 / 2) and LFO targets */
static int ql_tgt_ok(int pos, int t) { return pos != 2 || (t >= 8 && t < QL_P2) || t >= QL_P2 + 3; }
static void pond_turn(int16_t *w, int pos, int knob, int st, int shift);   /* lfo/ql_pond.h */
void ql_turn(int16_t *w, int pos, int knob, int delta, int shift)
{
    if (shift == 2 && !delta) {                                   /* Shift + push of encoder `knob` (dispatcher.c) */
        if (pos == 2 || ql_is_pond(w) || knob < 0 || knob > 3) return;   /* master LFO / pond: no per-LFO mute */
        if (ql_is_old(w) || ql_is_fox(w)) {
            ql_lfo d[4];
            for (int k = 0; k < 4; k++) ql_dec(w, k, &d[k]);
            for (int k = 0; k < 8; k++) w[k] = 0;
            for (int k = 0; k < 4; k++) ql_enc(&d[k], w, k);
        }
        ql_toggle_mute(w, knob);
        return;
    }
    int i = ql_sel[pos > 2 ? 0 : pos] & 3, st = ql_steps(knob, delta);
    if (!st) return;
    if (ql_is_pond(w)) { pond_turn(w, pos, knob, st, shift); return; }
    if (ql_is_old(w) || ql_is_fox(w)) {                           /* first edit of an old / fox set: all four to defaults */
        ql_lfo d[4];
        for (int k = 0; k < 4; k++) ql_dec(w, k, &d[k]);
        for (int k = 0; k < 8; k++) w[k] = 0;
        for (int k = 0; k < 4; k++) ql_enc(&d[k], w, k);
    }
    ql_lfo o; ql_dec(w, i, &o);
    if (!shift) switch (knob) {
        case 0: o.rate = (uint8_t)clampq(o.rate + st, 0, o.sync ? QL_DIVS - 1 : 63); break;
        case 1: o.amt = (int8_t)clampq(o.amt + st, -31, 31); break;
        case 2: {                                                 /* 27 targets (drums 24): own F / A / O skipped */
            /* turning order: each page 2 right after its page 1 (stored numbers unchanged: saved sounds keep them) */
            static const uint8_t order[QL_NTGT] = { 0, 1, 2, 3, 24, 25, 26, 4, 5, 6, 7, 8, 9, 10, 11, 27, 28, 29,
                                                    12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23 };
            int p = 0, d = st > 0 ? 1 : -1;
            while (p < QL_NTGT - 1 && order[p] != o.tgt) p++;
            for (int n = st < 0 ? -st : st; n--; ) {
                int t;
                do { p = wrapq(p + d, QL_NTGT); t = order[p]; }
                while ((t >= 12 && t < QL_P2 && (t - 12) / 3 == i) || (pos && t >= QL_P2 && t < QL_P2 + 3) || !ql_tgt_ok(pos, t));
            }
            o.tgt = order[p];
            break;
        }
        default:
            if (pos != 2) o.type = (uint8_t)wrapq(o.type + st, QT_N);
            else { int p = clampq(ql_pol(2, &o) + st, -1, 1); o.type = (uint8_t)(p > 0 ? QT_GATE : p < 0 ? QT_MONO : QT_FREE); }   /* master: polarity - +- + */
            break;
    } else switch (knob) {
        case 0: o.off = (uint8_t)wrapq(o.off + (o.wave >= 6 ? -st : st), 8);   /* Lorenz: rho = 28 - 2 x off, right = up */ break;
        case 1: o.smooth = (uint8_t)clampq(o.smooth + st, 0, 7); break;
        case 2: o.wave = (uint8_t)clampq(o.wave + st, 0, 7); break;
        default:
            if (st > 0 && !o.sync) { o.sync = 1; o.rate = 4; }    /* sync on: 1/4 */
            else if (st < 0 && o.sync) { o.sync = 0; o.rate = 31; }   /* free: ~1 Hz */
    }
    ql_enc(&o, w, i);
}

/* ======================= screen (GUI thread) =======================
 * display/quadlfo.svg (display/gen_quadlfo_svg.py, geometry in quadlfo_geom.h): per LFO a row with a dot in the
 * encoder colour and a short lane line. Code draws per row: amount span + moving output tick on the lane, then
 * frequency / division (blue), amount in % (green), target glyph (synth: wave, drum page: drum, envelope, fx) with
 * a dot in the target knob / stage colour, and the type (red). The selected row is bright with a bar under its
 * dot, the others lilac. Shift: table of all four (offset, smoothing, waveform, sync). */
#include "quadlfo_geom.h"

static void qline(void *r, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t w, const uint8_t *c)
{
    op1_pt a = { x0, y0 }, b = { x1, y1 };
    op1_raster_line(r, &a, &b, w, c);
}

static void ql_screen_init(void *scr) { (void)scr; }            /* no animated SVG nodes */

#define QT_OFF_X 30                                              /* Shift table columns (text top-left x) */
#define QT_SMOOTH_X 104
#define QT_WAVE_X 128
#define QT_SYNC_X 172
static char *ql_num(char *p, int v) { if (v >= 10) p = ql_num(p, v / 10); *p++ = (char)('0' + v % 10); *p = 0; return p; }
/* Hz of a free frequency word as text: "0.05" .. "9.99", "10.0" .. "20.0" */
void ql_hz_text(char *t, uint32_t inc)
{
    uint32_t c = (uint32_t)(((uint64_t)inc * 4410000u) >> 38);   /* Hz * 100 = inc * 44100 * 100 / (64 * 2^32) */
    if (c >= 1000) { c /= 10; t = ql_num(t, c / 10); *t++ = '.'; ql_num(t, c % 10); }
    else { t = ql_num(t, c / 100); *t++ = '.'; *t++ = (char)('0' + c / 10 % 10); *t++ = (char)('0' + c % 10); *t = 0; }
}
/* waveform glyph: 24 x 12 px, (x, y) = left end of the centre line, Q10 */
void ql_wave_glyph(void *r, int wave, int32_t x, int32_t y, const uint8_t *c)   /* (also the slot LFOs) */
{
    static const int8_t sh[4] = { 4, -3, 6, -5 };                  /* sample & hold: fixed steps */
    static const int8_t lor[2][25] = {                               /* a real Lorenz x / z stretch (docs/62), px */
        { 4, 4, 2, 1, 0, 0, 0, 0, -1, -1, -2, -4, -5, -4, -2, 0, 1, 1, 2, 2, 3, 4, 4, 3, 2 },
        { 3, 4, 3, 1, 0, -1, -2, -3, -4, -4, -3, -1, 4, 5, 3, 1, 0, -1, -2, -1, 0, 2, 3, 3, 1 } };
    int32_t px = 0, py = 0;
    if (wave > 7) return;                                          /* pond words (waves 10..13): no quad glyph */
    for (int k = 0; k <= 24; k++) {
        uint32_t a = (uint32_t)k * (0xFFFFFFFFu / 24);
        int32_t v = wave >= 6 ? lor[wave - 6][k] * 5461 : wave == 5 ? sh[k < 24 ? k / 6 : 3] * 5000 : ql_shape(wave, a, 0, 0);
        if (wave == 2 || wave == 3) v = (wave == 2 ? 2 : -2) * ((int32_t)(a >> 17) - 16384);   /* ramps without the wrap */
        int32_t nx = x + OP1_Q10(k), ny = y - (v * OP1_Q10(6) >> 15);
        if (k) {
            int step = wave == 4 || wave == 5;
            if (step && ny != py) qline(r, px, py, px, ny, 0x400, c);                   /* vertical edges */
            qline(r, px, step ? ny : py, nx, ny, 0x400, c);
        }
        px = nx; py = ny;
    }
}
/* stock font values (lower case; one text object per place, the string set when it changes, the colour each draw):
 * main rows 0..15 (row x 4 + freq / amount / target / type), Shift table 16..27 (row x 3 + offset / smoothing / sync) */
#define QL_TXT_SZ 14
static uint32_t ql_tx[40][OP1_TEXT_SIZE / 4];             /* + page 2: 28..39 (row x 3 + multiplier / period / polarity) */
static char ql_shown[40][12];
static uint8_t ql_made[40];
static void ql_t(void *r, int id, int32_t x, int32_t y, const char *t, const uint8_t *c)   /* x Q10, y = row centre Q10 */
{
    static const int32_t ident[9] = { 1024, 0, 0, 0, 1024, 0, 0, 0, 1024 };
    char lc[12]; int n = 0;
    for (; n < 11 && t[n]; n++) lc[n] = t[n] >= 'A' && t[n] <= 'Z' ? t[n] + 32 : t[n];
    lc[n] = 0;
    if (!ql_made[id]) { op1_text_ctor(ql_tx[id], x, (y >> 10) - 6, QL_TXT_SZ, c); ql_made[id] = 1; ql_shown[id][0] = 1; }
    int same = 1;
    for (int j = 0; j <= n; j++) if (ql_shown[id][j] != lc[j]) { same = 0; break; }
    if (!same) { op1_text_set(ql_tx[id], lc); for (int j = 0; j <= n; j++) ql_shown[id][j] = lc[j]; }
    uint8_t *k = op1_text_rgba(ql_tx[id]); for (int j = 0; j < 4; j++) k[j] = c[j];
    op1_text_draw(ql_tx[id], r, ident);
}
#define QL_PG_X 276                                              /* page dots: above T4 (the screen's right quarter) */
#define QL_PG_Y 141
static void ql_page_dots(void *r)                                 /* Shift pages: dots above T4 (two crossing bars each) */
{
    for (int k = 0; k < 2; k++) {
        int32_t dx = OP1_Q10(QL_PG_X + 8 * k), dy = OP1_Q10(QL_PG_Y);
        const uint8_t *c = k == ql_page2 ? ql_white : ql_dim;
        qline(r, dx - OP1_Q10(2), dy, dx + OP1_Q10(2), dy, OP1_Q10(3), c);
        qline(r, dx, dy - OP1_Q10(2), dx, dy + OP1_Q10(2), OP1_Q10(3), c);
    }
}
/* page 2's cycle: free: the period (s, m); synced: the division times the multiplier (1024/1 .. 1/128, t: triplet) */
static void ql_cycle_text(char *t, const ql_lfo *o, int e)
{
    if (o->sync) {
        int sh = ql_div_shift[o->rate] - e;                        /* cycle = 2^sh / 32 of a bar */
        if (sh >= 5) { char *q = ql_num(t, 1 << (sh - 5)); *q++ = '/'; *q++ = '1'; *q = 0; }
        else { t[0] = '1'; t[1] = '/'; ql_num(t + 2, 1 << (5 - sh)); }
        if (o->rate == 5 || o->rate == 7 || o->rate == 9) { char *q = t; while (*q) q++; *q++ = 't'; *q = 0; }
        return;
    }
    uint32_t inc = qx_shift(o->inc, e);
    uint32_t ms = (uint32_t)((64ull * 1000 << 32) / 44100 / (inc ? inc : 1));   /* one cycle = 2^32 / inc blocks of 64 frames */
    char *q;
    if (ms < 10000) { q = ql_num(t, ms / 1000); *q++ = '.'; *q++ = (char)('0' + ms / 100 % 10); *q++ = 's'; *q = 0; }
    else if (ms < 60000) { q = ql_num(t, ms / 1000); *q++ = 's'; *q = 0; }
    else if (ms < 600000) { uint32_t sec = (ms + 500) / 1000; q = ql_num(t, sec / 60); *q++ = 'm'; *q++ = (char)('0' + sec % 60 / 10); *q++ = (char)('0' + sec % 10); *q = 0; }
    else { q = ql_num(t, (ms + 30000) / 60000); *q++ = 'm'; *q = 0; }
}
/* page 2 turns (KeyHandler, Shift held): blue = multiplier, red = polarity (not the master's) of the selected LFO.
 * -> 0 not page 2, 1 taken, 2 changed (the caller saves) */
int ql_x_turn(const int16_t *w, int pos, int knob, int delta)
{
    if (!ql_page2 || ql_is_pond(w)) return 0;
    int i = ql_sel[pos > 2 ? 0 : pos] & 3, st = ql_steps(knob, delta);
    if (!st) return 1;
    int8_t *v = knob == 0 ? &qx_ev(pos)[i] : knob == 3 && pos != 2 ? &qx_p[pos & 1][QX_SLOT(pos)][i] : 0;
    if (!v) return 1;
    int n = knob == 0 ? clampq(*v + st, -8, 2) : clampq(*v + st, -1, 1);
    if (n == *v) return 1;
    *v = (int8_t)n; qx_gen++;
    return 2;
}
/* Shift held: one row per LFO: phase offset in degrees (blue), smoothing (green), waveform (white), sync (red).
 * The lane lines of the SVG are covered with black. */
static void ql_table(void *r, const int16_t *w, int sel)
{
    static const uint8_t black[4] = { 0, 0, 0, 0xFF };
    for (int i = 0; i < 4; i++) {
        int32_t y = OP1_Q10(ql_lane_y[i]);
        ql_lfo o; ql_dec(w, i, &o);
        char t[8];
        qline(r, OP1_Q10(QL_LANE_X0 - 1), y, OP1_Q10(QL_LANE_X1 + 1), y, 0x600, black);
        qline(r, OP1_Q10(QL_LANE_MID), y - OP1_Q10(5), OP1_Q10(QL_LANE_MID), y + OP1_Q10(5), 0x600, black);
        if (i == sel)
            qline(r, OP1_Q10(QL_DOT_X - 7), y + OP1_Q10(10), OP1_Q10(QL_DOT_X + 7), y + OP1_Q10(10), 0x600, ql_col[i]);
        if (o.wave >= 6) { t[0] = 'R'; ql_num(t + 1, 28 - 2 * o.off); }   /* Lorenz: chaos rho */
        else ql_num(t, o.off * 45);
        const uint8_t *c0 = o.mute ? ql_dim : ql_col[0], *c1 = o.mute ? ql_dim : ql_col[1], *c2 = o.mute ? ql_dim : ql_col[2];
        ql_t(r, 16 + 3 * i, OP1_Q10(QT_OFF_X), y, t, c0);
        ql_num(t, o.smooth);
        ql_t(r, 17 + 3 * i, OP1_Q10(QT_SMOOTH_X), y, t, c1);
        ql_wave_glyph(r, o.wave, OP1_Q10(QT_WAVE_X), y, c2);
        ql_t(r, 18 + 3 * i, OP1_Q10(QT_SYNC_X), y, o.mute ? "MUTE" : o.sync ? "SYNC" : "FREE",
                o.mute ? ql_dim : o.sync ? ql_col[3] : ql_dim);
    }
}

/* target glyph, 12 x 10 px, (x, y) = left end at the row centre: synth wave, drum (circle, centre dot, stick),
 * envelope (ADSR), fx */
static void ql_glyph(void *r, int pos, int g, int32_t gx, int32_t y, const uint8_t *c)
{
    if (g == QL_SYNTH && pos) {                                   /* drum: green circle, dot, line down from it */
        int32_t cx = gx + OP1_Q10(6), rr = OP1_Q10(5);
        for (int k = 0; k < 12; k++) {
            int32_t a0 = k * 8192 / 12, a1 = (k + 1) * 8192 / 12;
            qline(r, cx + (op1_sin(a0) * rr >> 15), y - (op1_sin((a0 + 2048) & 8191) * rr >> 15),
                     cx + (op1_sin(a1 & 8191) * rr >> 15), y - (op1_sin((a1 + 2048) & 8191) * rr >> 15), 0x300, ql_col[1]);
        }
        qline(r, cx - 0x180, y, cx + 0x180, y, 0x500, ql_col[1]);
        qline(r, cx, y, cx, y + OP1_Q10(9), 0x300, ql_col[1]);
        return;
    }
    switch (g) {
    case QL_SYNTH:                                                   /* wave */
        qline(r, gx, y, gx + OP1_Q10(3), y - OP1_Q10(4), 0x400, c);
        qline(r, gx + OP1_Q10(3), y - OP1_Q10(4), gx + OP1_Q10(9), y + OP1_Q10(4), 0x400, c);
        qline(r, gx + OP1_Q10(9), y + OP1_Q10(4), gx + OP1_Q10(12), y, 0x400, c);
        break;
    case QL_ENV:                                                     /* ADSR */
        qline(r, gx, y + OP1_Q10(4), gx + OP1_Q10(3), y - OP1_Q10(4), 0x400, c);
        qline(r, gx + OP1_Q10(3), y - OP1_Q10(4), gx + OP1_Q10(6), y, 0x400, c);
        qline(r, gx + OP1_Q10(6), y, gx + OP1_Q10(9), y, 0x400, c);
        qline(r, gx + OP1_Q10(9), y, gx + OP1_Q10(12), y + OP1_Q10(4), 0x400, c);
        break;
    default:                                                         /* fx: the text "fx" from lines */
        qline(r, gx + OP1_Q10(2), y + OP1_Q10(5), gx + OP1_Q10(2), y - OP1_Q10(3), 0x480, c);
        qline(r, gx + OP1_Q10(2), y - OP1_Q10(3), gx + OP1_Q10(4), y - OP1_Q10(5), 0x480, c);
        qline(r, gx + OP1_Q10(4), y - OP1_Q10(5), gx + OP1_Q10(6), y - OP1_Q10(5), 0x480, c);
        qline(r, gx, y - OP1_Q10(1), gx + OP1_Q10(5), y - OP1_Q10(1), 0x480, c);
        qline(r, gx + OP1_Q10(8), y - OP1_Q10(1), gx + OP1_Q10(14), y + OP1_Q10(5), 0x480, c);
        qline(r, gx + OP1_Q10(14), y - OP1_Q10(1), gx + OP1_Q10(8), y + OP1_Q10(5), 0x480, c);
    }
}

static void ml_off_overlay(void *r, int pos);                     /* lfo/ql_master.h: "LFO OFF" while the master LFO is off */
static void ql_screen_update(void *scr, int dt)
{
    int pos = PAGE_POS(scr);
    const int16_t *w = PAGE_WORDS(pos);
    int sel = ql_sel[pos] & 3;
    op1_screen_draw(scr, dt);
    void *r = op1_raster();
    ql_lfo L[4], Lm[4]; ql_dec_all(w, L); ql_dec_shared(w, pos, Lm);   /* text: set values, lane: modulated */
    int lfo_on = LFO_ON(pos);
    uint32_t b = blocks_q16(READ_CYCLES(), ph_cyc_all[pos]);
    if (lfo_on && b > (4u << 16)) ql_advance_pos(pos, Lm);       /* audio idle: advance here (LFO off: ticks centred) */
    int pg2 = SHIFT_HELD() && ql_page2;                                  /* Shift held: table (page 1) or page 2 */
    if (SHIFT_HELD() && !pg2) { ql_table(r, w, sel); ql_page_dots(r); ml_off_overlay(r, pos); return; }
    for (int i = 0; i < 4; i++) {
        const ql_lfo *o = &L[i];
        int32_t y = OP1_Q10(ql_lane_y[i]);
        int on = i == sel, muted = o->mute;                              /* muted: grey text, no span, tick at the centre, MUTE for the amount */
        const uint8_t *tc = muted ? ql_dim : on ? 0 : ql_lilac;
        /* amount span: centre +- |amount| (dim lane colour), output tick */
        int a = muted ? 0 : Lm[i].a128 < 0 ? -Lm[i].a128 : Lm[i].a128;
        int32_t span = (int32_t)(((int64_t)a * OP1_Q10(QL_LANE_HALF)) >> 7);
        if (span) {
            uint8_t dc[4];
            for (int k = 0; k < 3; k++) dc[k] = (uint8_t)(ql_col[i][k] * 3 / 8);
            dc[3] = 0xFF;
            const int side = ql_pol(pos, &Lm[i]) * (Lm[i].a128 < 0 ? -1 : 1);   /* master unipolar: one side of the set value */
            qline(r, OP1_Q10(QL_LANE_MID) - (side > 0 ? 0 : span), y, OP1_Q10(QL_LANE_MID) + (side < 0 ? 0 : span), y, QL_SPAN_W, dc);
        }
        int16_t out = lfo_on && !muted ? ql_out(ql_polar(ql_shared(pos, o) ? sh_st[pos][i].val : disp_all[pos][i], ql_pol(pos, &Lm[i])), Lm[i].a128) : 0;
        int32_t x = OP1_Q10(QL_LANE_MID) + (int32_t)(((int64_t)out * OP1_Q10(QL_LANE_HALF)) >> 15);
        qline(r, x, y - OP1_Q10(QL_TICK_H), x, y + OP1_Q10(QL_TICK_H), 0x800, ql_col[i]);
        if (on) qline(r, OP1_Q10(QL_DOT_X - 7), y + OP1_Q10(10), OP1_Q10(QL_DOT_X + 7), y + OP1_Q10(10), 0x600, ql_col[i]);
        char t[12];
        if (pg2) {                                                       /* page 2: multiplier, resulting cycle, polarity */
            int e = qx_ev(pos)[i];
            if (e < 0) { t[0] = '/'; ql_num(t + 1, 1 << -e); } else { t[0] = 'x'; ql_num(t + 1, 1 << e); }
            ql_t(r, 28 + 3 * i, OP1_Q10(QL_FREQ_X), y, t, tc ? tc : ql_col[0]);
            ql_cycle_text(t, o, e);
            ql_t(r, 29 + 3 * i, OP1_Q10(QL_AMT_X), y, t, muted ? ql_dim : ql_lilac);
            if (pos != 2) { static const char *const pn[3] = { "-", "+-", "+" };
                            ql_t(r, 30 + 3 * i, OP1_Q10(QL_TYPE_X), y, pn[ql_pol(pos, &Lm[i]) + 1], tc ? tc : ql_col[3]); }
            continue;
        }
        /* frequency / division, amount % */
        if (o->sync) { const char *n = ql_div_name[o->rate]; int k = 0; while ((t[k] = n[k])) k++; }
        else ql_hz_text(t, o->inc);
        ql_t(r, 4 * i, OP1_Q10(QL_FREQ_X), y, t, tc ? tc : ql_col[0]);
        int pc = o->amt * 100 / 31; char *p = t;
        if (pc < 0) { *p++ = '-'; pc = -pc; }
        ql_num(p, pc);
        if (muted) { t[0] = 'M'; t[1] = 'U'; t[2] = 'T'; t[3] = 'E'; t[4] = 0; }
        ql_t(r, 4 * i + 1, OP1_Q10(QL_AMT_X), y, t, tc ? tc : ql_col[1]);
        /* target: glyph + dot in the knob / stage colour; LFO targets: F / A / O + dot in the target LFO's colour */
        int dcol = ql_dest(o);
        if (ql_is_lfo(o)) {
            static const char *const kp[3] = { "F", "A", "O" };
            dcol = (o->tgt - 12) / 3;
            ql_t(r, 4 * i + 2, OP1_Q10(QL_GLYPH_X + 2), y, kp[(o->tgt - 12) % 3], tc ? tc : ql_white);
        } else ql_glyph(r, pos, ql_group(o), OP1_Q10(QL_GLYPH_X), y, tc ? tc : ql_white);
        int32_t dx = OP1_Q10(QL_TDOT_X);                                 /* dot: two crossing bars (no zero-length lines) */
        if (ql_p2(o)) {                                                  /* page 2: two dots above each other ( : ) */
            for (int k = -1; k <= 1; k += 2) {
                int32_t yy = y + k * OP1_Q10(5);                         /* same size as the single dot */
                qline(r, dx - OP1_Q10(3), yy, dx + OP1_Q10(3), yy, OP1_Q10(4), ql_col[dcol]);
                qline(r, dx, yy - OP1_Q10(3), dx, yy + OP1_Q10(3), OP1_Q10(4), ql_col[dcol]);
            }
        } else {
            qline(r, dx - OP1_Q10(3), y, dx + OP1_Q10(3), y, OP1_Q10(4), ql_col[dcol]);
            qline(r, dx, y - OP1_Q10(3), dx, y + OP1_Q10(3), OP1_Q10(4), ql_col[dcol]);
        }
        { static const char *const pn[3] = { "-", "+-", "+" };   /* master: the polarity where a sound's LFO has its type */
          ql_t(r, 4 * i + 3, OP1_Q10(QL_TYPE_X), y, pos == 2 ? pn[ql_pol(2, o) + 1] : ql_type_name[o->type], tc ? tc : ql_col[3]); }
    }
    if (pg2) ql_page_dots(r);
    ml_off_overlay(r, pos);
}

const op1_screen_t SCREEN_quadlfo = { ql_screen_init, ql_screen_update };

#include "ql_pond.h"                                       /* the pond LFO (docs/64): words, DSP, controls, screen */
#include "ql_tilt.h"                                       /* the tilt LFO (One-To-Many TILT): storage, apply, controls, screen */
#include "ql_master.h"                                     /* the master LFO: page 2 of this code */

#ifndef OP1_HOST
/* page 2 in the patch JSON: "op1r_qlfo": {"e": [4], "p": [4]} (KeyHandler; dispatcher.c then marks the patch changed) */
void qx_save(int pos, int slot)
{
    op1_patch_wait();
    void *json = (uint8_t *)TJ_PATCH(pos & 1, slot) + 4, *o = TJ_KEY(json, "op1r_qlfo");
    void *ae = TJ_KEY(o, "e"), *ap = TJ_KEY(o, "p");
    uint32_t tmp[4];
    for (unsigned k = 0; k < 4; k++) {
        TJ_FROM_INT(tmp, qx_e[pos & 1][slot & 7][k]); TJ_ASSIGN(TJ_IDX(ae, k), tmp); TJ_DTOR(tmp, 2);
        TJ_FROM_INT(tmp, qx_p[pos & 1][slot & 7][k]); TJ_ASSIGN(TJ_IDX(ap, k), tmp); TJ_DTOR(tmp, 2);
    }
}
void qx_slot_loaded(int drum, int slot, const void *op)          /* drumplus/dp_core.c dp_keep_op1r: a patch parsed into a slot */
{
    int8_t *e = qx_e[drum & 1][slot & 7], *p = qx_p[drum & 1][slot & 7];
    for (int k = 0; k < 4; k++) e[k] = p[k] = 0;                 /* none: x1, +- */
    if (op && tj_type(op) == 7) {
        const void *ae = TJ_CGET(op, "e"), *ap = TJ_CGET(op, "p");
        for (unsigned k = 0; k < 4; k++) {
            if (ae && tj_type(ae) == 6 && k < TJ_SIZE(ae)) { const void *v = TJ_IDX((void *)ae, k); if (tj_type(v) == 1) e[k] = (int8_t)clampq(*(const int32_t *)v, -8, 2); }
            if (ap && tj_type(ap) == 6 && k < TJ_SIZE(ap)) { const void *v = TJ_IDX((void *)ap, k); if (tj_type(v) == 1) p[k] = (int8_t)clampq(*(const int32_t *)v, -1, 1); }
        }
    }
    qx_gen++;
}
#endif
