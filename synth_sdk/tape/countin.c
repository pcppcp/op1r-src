/* Count-in before recording + metronome accent (docs/25).
 * REC held + metronome: the arm is latched (tape state 6, as Shift+REC), the stock metronome counts N beats (4/8/16,
 * settings page), then PLAY is pressed from the main loop: recording runs until STOP. STOP or REC + metronome again
 * cancels. Beats come from the stock metronome's own beat clock, so count-in and metronome clicks never double;
 * the first beat of each 4/4 bar is accented (higher click), also for the normal metronome. */
#include "../op1_synth.h"

/* stock metronome state (metronome.cpp, docs/25) */
#ifdef OP1_HOST
extern uint8_t host_metro[0x40];
extern int32_t host_tape_state, host_tape_run, host_tape_speed;
void host_metro_render(void);
int host_tape_service(int arg);
void host_dispatch_key(int code, int pressed);
#define MB              host_metro
#define TAPE_STATE      host_tape_state
#define TAPE_RUN        host_tape_run
#define TAPE_SPEED      host_tape_speed
extern int32_t host_tape_pos;
#define TAPE_POS        host_tape_pos
#else
#define MB              ((volatile uint8_t *)0x01AADABC)
#define TAPE_STATE      (*(volatile int32_t *)0x018C17D4)
#define TAPE_RUN        (*(volatile int32_t *)0xFF802960)      /* 1 / 2: tape (re)started: the render resets the phase */
#define TAPE_SPEED      (*(volatile int32_t *)0xFF802970)      /* phase step while M_TAPE: (speed >> 21) * 0x4000 */
#define TAPE_POS        (*(volatile int32_t *)0xFF802974)      /* tape position, 1/64 samples (docs/22) */
#endif
#define M_ENV     (*(volatile uint16_t *)(MB + 0x00))          /* click envelope, decays per sample */
#define M_START   (*(volatile uint16_t *)(MB + 0x02))          /* envelope start value */
#define M_LEVEL   (*(volatile int16_t  *)(MB + 0x04))          /* metronome level 0..0x7FFF */
#define M_ON      (*(volatile int16_t  *)(MB + 0x08))          /* the metronome level (0..32768: the orange knob x 0x1FF,
                                                                * metronome_set_level 0x019DE670): clicks on beat wraps only
                                                                * if != 0; the tempo screen draws it (0x019DE6F0, Q15) */
#define M_HALF    (*(volatile int32_t  *)(MB + 0x0C))          /* square half period (samples): pitch */
#define M_TAPE    (*(volatile uint8_t  *)(MB + 0x14))          /* phase follows the tape speed (0x01AADAD0) */
#define M_RESET   (*(volatile uint8_t  *)(MB + 0x16))          /* phase was reset on tape start (0x01AADAD2) */
#define M_LEN     (*(volatile int32_t  *)(MB + 0x1C))          /* beat length in phase units */
#define M_PHASE   (*(volatile int32_t  *)(MB + 0x20))          /* beat phase, counts down, wraps by the length */

#define CI_LEVEL_MIN  0x3000                 /* count-in level when the metronome level is 0 */
#define ACC_BLOCKS    12                     /* accent pitch held this many blocks (~17 ms, the click's decay) */

uint8_t ci_beats = 4;                        /* setting: 4 / 8 / 16 */
static volatile uint8_t ci_on, ci_play_req;  /* counting (audio), PLAY wanted (main loop) */
static volatile uint8_t ci_ext;              /* count-in for the MIDI recorder: tape not armed, PLAY from stop */
static volatile int ci_left;
static int32_t bar_beat;                     /* beat in the bar, 0 = accent */
static int32_t acc_left, acc_half;
static int32_t since_wrap = 0x7FFFFFFF;      /* blocks since the last beat */
static int32_t bar_anchor;                   /* tape position (samples) of a beat 1: 0, or where a count-in recorded */

/* accent from the tape position while the beats follow the tape: the stock phase moves with the tape, so a beat
 * is a tape position; beat length in samples = len / 0x4000 (0x4000 phase units per sample at 1x) */
static int tape_accent(void)
{
    int32_t beat = M_LEN / 0x4000;                                /* (once per beat, not per sample) */
    if (beat <= 0) return 0;
    int32_t d = (TAPE_POS >> 6) - bar_anchor + beat / 2;
    int32_t idx = d >= 0 ? d / beat : -((-d + beat - 1) / beat);
    return (idx & 3) == 0;
}           /* accent: blocks left, the stock half period to restore */
static uint8_t on_forced, saved_level_set;              /* on_forced: the count turned a level of 0 to 1 */
static int16_t saved_level;


static void restore_metro(void)
{
    /* only a level the count raised from 0 goes back (after hundekraft 3.3.2: the whole level used to be saved in a byte,
     * so after any count-in 0x3FE0 came back as 0xE0 and the tempo screen showed the metronome at 0) */
    if (on_forced) { if (M_ON == 1) M_ON = 0; on_forced = 0; }
    if (saved_level_set) { M_LEVEL = saved_level; saved_level_set = 0; }
}

/* L1 audio callback: replaces the call to metronome::render (0x019DE548) */
extern void pu_block(void), pu_service(void);              /* tape/punch.c */
extern void ms_fw_block(void), ms_fw_service(void);        /* seqdev/ms_fw.c */
extern void tool_service(void);                            /* screens/overlay.c: tool plugins */
extern void inst_fade_block(void);
void ci_metro_render(void)
{
#ifndef OP1_HOST
    { extern void mix_post(void); mix_post(); }                     /* docs/81: instrument-into-master check */
#endif
#ifdef FORCE_MFX
    if (*(volatile int32_t *)0x01AAAD68) *(volatile uint8_t *)0x01AAAC40 = 1;   /* test builds: master FX on */
#endif
#ifdef FORCE_HP
    *(volatile uint8_t *)0x018B621D = 1;                            /* test builds (op1emu has no jack): headphones */
#endif
    { extern void fr_capture(void); fr_capture(); }               /* master FX source: instrument part (docs/54) */
#ifndef OP1_HOST
    { extern void tool_block(void); tool_block(); }               /* tool plugins' audio block (screens/overlay.c; e.g. Chop And Punch) */
#endif
    pu_block();                                                   /* punch: marker crossings (audio thread) */
#ifndef OP1_HOST
    { extern void kn_ext_tick(void); kn_ext_tick(); }             /* Heaven's Gates: its clock (hvnsg8s/hl_glue.c) */
#endif
    { extern void pc_block(void); pc_block(); }                   /* pulse clock in: edges on the input (midi/pclk.c) */
    inst_fade_block();                                            /* tools: instrument fade (screens/overlay.c) */
#ifndef OP1_HOST
    ms_fw_block();                                                /* MIDI sequencer device (docs/39) */
#endif
    /* will this block wrap (as the render computes it)? then set the accent pitch before the click starts */
    int restart = (TAPE_RUN == 1 || TAPE_RUN == 2) && !M_RESET;  /* the render resets the phase to 0 first */
    int32_t step = M_TAPE ? (TAPE_SPEED >> 21) * 0x4000 : 0x100000;   /* the render's own phase step */
    if (ci_on && step < 0x100000)                                 /* tape-synced phase stands still while stopped: */
        M_PHASE -= 0x100000 - step;                               /* count in at the tempo (the untied step) */
    int32_t before = M_PHASE;
    int will = (restart ? 0 : before) - step < 0;
    if (restart) bar_beat = 0;
    int tape_bar = M_TAPE && !ci_on;                              /* beats follow the tape: bar from its position */
    int acc_now = tape_bar ? (will && tape_accent()) : (will && bar_beat == 0);
    if (acc_now && (M_ON || ci_on) && !acc_left) {
        acc_half = M_HALF; M_HALF = acc_half > 1 ? acc_half / 2 : 1; acc_left = ACC_BLOCKS + 1;
    }
    /* the count's start beat: silent, the tape start's re-sync click (moments later, where recording really
     * starts) is beat 1 instead (hardware: a double click); the accent pitch is held until that click */
    int mute = will && ci_on && ci_left <= 0;
    int16_t on = M_ON;
    if (mute) { M_ON = 0; if (acc_left) acc_left = (M_LEN >> 21) + ACC_BLOCKS; }
    ((void (*)(void))
#ifdef OP1_HOST
        host_metro_render
#else
        0x019DE548
#endif
    )();
    if (mute) M_ON = on;
    int wrapped = restart || M_PHASE > before;                    /* counts down; a wrap jumps up by the length */
    if (acc_left && !--acc_left) M_HALF = acc_half;               /* accent click over: stock pitch again */
    if (since_wrap < 0x7FFFFFFF) since_wrap++;
    if (!wrapped) return;
    /* a beat less than half a beat after the previous one is the stock re-sync on tape start (the phase is reset
     * to 0): the same beat again, so the bar does not advance (hardware: else the bar after the count had 3 beats) */
    int resync = since_wrap < (M_LEN >> 21);                      /* len / 0x100000 blocks per beat, / 2 */
    since_wrap = 0;
    if (resync) {
        if (acc_left > ACC_BLOCKS) acc_left = ACC_BLOCKS;          /* the held start accent: this click, then stock */
        return;
    }
    bar_beat = restart ? 1 : (bar_beat + 1) & 3;                  /* (counted bar: count-in, untied metronome) */
    if (ci_on) {
        if (ci_left <= 0) {                                       /* the beat after the count: start recording */
            ci_on = 0; ci_play_req = 1;
        } else if (--ci_left == 0) restore_metro();               /* last count click: the start beat is stock */
    }
}

/* key thread: REC held + metronome pressed, tape armed by the held REC (state 3) */
static void ci_begin(void);
int ci_start(void)
{
    if (ci_on || TAPE_STATE != 3) return 0;
    TAPE_STATE = 6;                                               /* latched arm (Shift+REC): REC can be released */
    ci_begin();
    return 1;
}
/* MIDI recorder (seqdev/ms_fw.c): the same count from stop without arming the tape; PLAY afterwards (it then
 * latches its own recording) */
int ci_start_ext(void)
{
    if (ci_on || ci_play_req || TAPE_STATE != 0) return 0;
    ci_ext = 1;
    ci_begin();
    return 1;
}
static void ci_begin(void)
{
    on_forced = M_ON == 0;
    if (M_LEVEL == 0) { saved_level = M_LEVEL; saved_level_set = 1; M_LEVEL = CI_LEVEL_MIN; }
    bar_beat = 0;
    since_wrap = 0x7FFFFFFF;
    bar_anchor = TAPE_POS >> 6;                                   /* recording starts here: beat 1 */
    ci_left = ci_beats;
    if (on_forced) M_ON = 1;                                      /* clicks on the stock beat clock (a level that is on stays) */
    M_PHASE = 0;                                                  /* first click on the next block */
    ci_on = 1;
}
int ci_counting(void) { return ci_on; }
int ci_pending(void) { return ci_on || ci_play_req; }        /* counting or its PLAY not pressed yet */
void ci_cancel(void)
{
    if (!ci_on && !ci_play_req) return;
    if (ci_on && ci_left > 0) restore_metro();
    ci_on = 0; ci_play_req = 0; ci_ext = 0;
}

/* main loop: replaces CALL tape_c::service(0) at 0x019F0A24; presses PLAY once the count is over */
int tape_service(int arg);
int ci_service(int arg)
{
    int r =
#ifdef OP1_HOST
        host_tape_service(arg);
#else
        tape_service(arg);                                        /* tape_c::service, throttled saves (safewrite.c) */
#endif
    pu_service();                                                 /* punch in / out (main loop) */
#ifndef OP1_HOST
    ms_fw_service();                                              /* MIDI sequencer: load, prefetch, save */
    tool_service();                                               /* tool plugins: services, overlay */
    extern void sp_hook_update(void);
    sp_hook_update();                                             /* sampler+: envelope hook on / off */
    extern void bgs_service(void);
    bgs_service();                                                /* delayed background saves (bgsave.c) */
#endif
    extern void du_service(void) __attribute__((weak));
    if (du_service) du_service();                                 /* dev update over SysEx (--dev, docs/35) */
    extern void plug_service(void) __attribute__((weak));
    if (plug_service) plug_service();                             /* plugin crash marker (plugload, docs/37) */
    if (ci_play_req) {
        int ext = ci_ext;
        ci_ext = 0;
        if (ext ? TAPE_STATE == 0 : TAPE_STATE == 6) {            /* still armed / stopped (not cancelled) */
#ifdef OP1_HOST
            host_dispatch_key(0x22, 1); host_dispatch_key(0x22, 0);
#else
            ((void (*)(int, int))0x019B6C74)(0x22, 1);            /* KeyHandler::dispatch_key: as a user PLAY */
            ((void (*)(int, int))0x019B6C74)(0x22, 0);
#endif
        }
        ci_play_req = 0;                                          /* (after PLAY: ci_pending() never gaps) */
    }
    return r;
}
