#ifndef TWIST_ENGINE_H
#define TWIST_ENGINE_H
/* Fixed-point modulation, bounded work; no firmware, allocation, I/O or drawing. */
enum { TW_COUNT=5, TW_GLOBALS=10, TW_STRIDE=5, TW_PARAMS=35 };
enum { TW_SPEED,TW_RANDOM,TW_FOLD,TW_TDEPTH,TW_RDEPTH,TW_MOD_RATE,TW_MOD_SOURCE,TW_MOD_MODE,TW_SYNC_PARAM,TW_DIV_PARAM };
enum { TW_WAVE,TW_DEPTH,TW_ENV,TW_TARGET,TW_FX };
enum { TW_SINE,TW_TRIANGLE,TW_SQUARE,TW_UP,TW_DOWN };
enum { TW_DIV_COUNT=19,TW_DEFAULT_DIV=15 };
struct tw_clock { unsigned phase,step,ticks,frac,playing; };
struct tw_noise_cache { unsigned knot,seed,ready; int a,b; };
struct tw_state {
 unsigned phase[5],step[5],mod_phase,ticks,seed,cycle[5];
 struct tw_noise_cache noise[5][2];
 short out[5];
 int twist,rotate;
 volatile short visual_random,visual_fold;
 unsigned ready,last_base,was_sync,last_div,last_clock_tick,last_clock_frac,last_playing;
 volatile unsigned char visual_dot[5];
};
static inline int tw_clamp(int v,int lo,int hi){return v<lo?lo:v>hi?hi:v;}
static inline int tw_param(int lfo,int field){return TW_GLOBALS+lfo*TW_STRIDE+field;}
int tw_scale_depth(int value,int depth);
int tw_period(int index);
int tw_rate_index(unsigned step);
int tw_division(const volatile short *p);
unsigned tw_div_ticks(int index);
const char *tw_div_name(int index);
short tw_wave(unsigned phase,int wave);
int tw_morph(int random,int which);
short tw_fold(int value,int amount);
short tw_sample(unsigned phase,unsigned cycle,unsigned seed,int which,int wave,int morph,int fold);
void tw_tick_clock_stride(struct tw_state *s,const short *p,const struct tw_clock *clock,unsigned stride);
unsigned tw_plot_cycles(int speed,int random,int which);
#endif
