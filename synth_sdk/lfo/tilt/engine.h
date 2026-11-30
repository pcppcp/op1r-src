#ifndef TILT_ENGINE_H
#define TILT_ENGINE_H
/* Fixed-point engine; no firmware dependencies, heap, floating point or I/O. */
enum { TL_COUNT=5, TL_PLOT_SEGMENTS=96, TL_GLOBALS=10, TL_STRIDE=5,
       TL_PARAMS=TL_GLOBALS+TL_COUNT*TL_STRIDE };
enum { TL_SPEED, TL_TILT, TL_ROTATE, TL_TDEPTH, TL_RDEPTH,
       TL_MOD_RATE, TL_MOD_SOURCE, TL_MOD_MODE, TL_SYNC_PARAM, TL_DIV_PARAM };
enum { TL_WAVE, TL_DEPTH, TL_ENV, TL_TARGET, TL_FX };
enum { TL_SINE, TL_TRIANGLE, TL_SQUARE, TL_UP, TL_DOWN };
enum { TL_DIV_COUNT=19, TL_DEFAULT_DIV=15 };
/* Explicit draft record: no legacy fields or migrations before release. */
struct tl_clock { unsigned phase,step,ticks,frac; unsigned playing; };
int tl_division(const volatile short *p);
unsigned tl_div_ticks(int index);
const char *tl_div_name(int index);
struct tl_state {
    unsigned phase[5], step[5], mod_phase, ticks;
    int rotate_q16, tilt, rotate, reserved_speed, last_tilt;
    short out[5];
    volatile short visual_tilt, visual_rotate;
    unsigned ready,last_base,was_sync,last_div,last_clock_tick,last_clock_frac,last_playing;
    volatile unsigned char visual_dot[5];
};
static inline int tl_clamp(int v,int lo,int hi){return v<lo?lo:v>hi?hi:v;}
int tl_scale_depth(int value,int depth);
int tl_period(int index);
int tl_rate_index(unsigned step);
short tl_wave(unsigned phase,int wave);
void tl_tick(struct tl_state *s,const short *p);
void tl_tick_clock(struct tl_state *s,const short *p,const struct tl_clock *clock);
void tl_tick_clock_stride(struct tl_state *s,const short *p,const struct tl_clock *clock,unsigned stride);
static inline int tl_param(int lfo,int field){return TL_GLOBALS+lfo*TL_STRIDE+field;}
/* Presentation model: anchored phase, compressed SPEED scale, exact tilt ratios. */
unsigned tl_plot_cycles(int speed,int tilt,int lfo);
unsigned tl_plot_step(int speed,int tilt,int lfo);
unsigned tl_plot_offset(int rotate,int lfo);
#endif
