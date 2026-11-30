#include "engine.h"
#include "../shared/mod_range.h"
#include "tables.h"
static const unsigned short div_ticks[TL_DIV_COUNT]={768,576,512,384,288,256,192,144,128,96,72,64,48,36,32,24,18,16,12};
static const char *const div_names[TL_DIV_COUNT]={"2/1","1/1d","1/1t","1/1","1/2d","1/2t","1/2","1/4d","1/4t","1/4","1/8d","1/8t","1/8","1/16d","1/16t","1/16","1/32d","1/32t","1/32"};
int tl_division(const volatile short *p) { return tl_clamp(p[TL_DIV_PARAM],0,TL_DIV_COUNT-1); }
unsigned tl_div_ticks(int i) { return div_ticks[tl_clamp(i,0,TL_DIV_COUNT-1)]; }
const char *tl_div_name(int i) { return div_names[tl_clamp(i,0,TL_DIV_COUNT-1)]; }
int tl_period(int i) { return tl_periods[tl_clamp(i,0,200)]; }
int tl_rate_index(unsigned step)
{
    int lo=0,hi=200;
    while(lo<hi) { int mid=(lo+hi)/2; if(tl_steps[mid]<step) lo=mid+1; else hi=mid; }
    return lo;
}
short tl_wave(unsigned phase,int wave)
{
    unsigned x=phase>>16, i=phase>>24, f=(phase>>8)&65535u;
    int a;
    switch(wave) {
    case TL_TRIANGLE: return (short)(x<32768u ? (int)x*2-32767 : 98303-(int)x*2);
    case TL_SQUARE: return phase<0x80000000u?32767:-32767;
    case TL_UP: return (short)((int)x-32768);
    case TL_DOWN: return (short)(32767-(int)x);
    default:
        a=tl_sine[i];
        return (short)(a+((tl_sine[i+1]-a)*(int)f)/65536);
    }
}
/* High half of a native unsigned 32x32 product, without a wide helper. */
static unsigned mul_high(unsigned a,unsigned b)
{
    unsigned t=(a&65535u)*(b&65535u),carry=t>>16;
    t=(a>>16)*(b&65535u)+carry;
    unsigned middle=t&65535u,high=t>>16;
    t=(a&65535u)*(b>>16)+middle;
    return (a>>16)*(b>>16)+high+(t>>16);
}
static int div1000(int value)
{
    unsigned n=(unsigned)(value<0?-value:value);
    unsigned q=mul_high(n,274877907u)>>6;
    return value<0?-(int)q:(int)q;
}
int tl_scale_depth(int value,int depth)
{
    depth=tl_clamp(depth,0,1000);
    if(!depth)return 0;
    if(depth==1000)return value;
    if(depth==500)return value/2;
    return div1000(value*depth);
}
static unsigned factor(int exponent)
{
    return tl_factors[tl_clamp(exponent,-2000,2000)+2000];
}
/* Exact Q16 products using native 32-bit operations. All callers stay within
 * the documented phase/tilt ranges; unsigned wrap matches the old wide cast. */
static unsigned mul_q16(unsigned a,unsigned b)
{
    return (a>>16)*b+(a&65535u)*(b>>16)+((a&65535u)*(b&65535u)>>16);
}
static int smooth_delta(int delta)
{
    unsigned magnitude=(unsigned)(delta<0?-delta:delta);
    unsigned step=(magnitude>>16)*4587u+((magnitude&65535u)*4587u>>16);
    return delta<0?-(int)step:(int)step;
}
static unsigned rotation_offset(int rotation,int position)
{
    int value=rotation*position;
    /* Split before scaling, preserving signed division's truncation to zero. */
    int quotient=div1000(value);
    return (unsigned)quotient*16384u+(unsigned)div1000((value-quotient*1000)*16384);
}
static unsigned anchor_phase(const struct tl_clock *clock,unsigned n,unsigned ratio)
{
    unsigned whole=(clock->ticks/n)*ratio;
    unsigned long long part=((unsigned long long)(clock->ticks%n)<<16)+(clock->frac&65535u);
    return (whole<<16)+(unsigned)(part*ratio/n);
}
void tl_tick(struct tl_state *s,const short *p) { tl_tick_clock(s,p,0); }
void tl_tick_clock(struct tl_state *s,const short *p,const struct tl_clock *clock)
{tl_tick_clock_stride(s,p,clock,1);}
void tl_tick_clock_stride(struct tl_state *restrict s,const short *restrict p,const struct tl_clock *clock,unsigned stride)
{
    int i,src=p[TL_MOD_MODE]==1?-tl_clamp(p[TL_MOD_SOURCE],0,4)-1:tl_clamp(p[TL_MOD_RATE],0,200),v,tilt,rotate;
    int speed=tl_clamp(p[TL_SPEED],0,200);
    int sync=p[TL_SYNC_PARAM]==1 && clock!=0, reset=0;
    unsigned division=tl_div_ticks(tl_division(p));
    unsigned base=sync?clock->step:tl_steps[speed];
    if(sync) reset=!s->was_sync || division!=s->last_div ||
        (clock->playing && !s->last_playing) || clock->ticks<s->last_clock_tick ||
        (clock->ticks==s->last_clock_tick && clock->frac<s->last_clock_frac);
    /* Read the previous block's output before updating ANY oscillator. */
    v=0;
    if(p[TL_TDEPTH]>0 || p[TL_RDEPTH]>0) v=src<0?s->out[-src-1]:tl_wave(s->mod_phase,TL_SINE);
    tilt=tl_clamp(p[TL_TILT],-1000,1000);
    rotate=tl_clamp(p[TL_ROTATE],-1000,1000);
    tilt=esc_mod_range(tilt,-1000,1000,v,p[TL_TDEPTH]);
    rotate=esc_mod_range(rotate,-1000,1000,v,p[TL_RDEPTH]);
    if(!s->ready) {
        s->last_tilt=3000;
        s->rotate_q16=rotate*65536; s->ready=1;
    }
    /* alpha = 1-exp(-64/(44100*.020)), Q16. Offset follows continuously. */
    for(unsigned n=0;n<stride;++n)s->rotate_q16+=smooth_delta(rotate*65536-s->rotate_q16);
    s->tilt=tilt; s->rotate=rotate;
    if(!s->ticks || base!=s->last_base || tilt!=s->last_tilt) {
        for(i=0;i<5;++i)
            s->step[i]=mul_q16(base,factor((i-2)*tilt))*stride;
        s->last_tilt=tilt; s->last_base=base;
    }
    s->mod_phase+=tl_steps[src<0?100:src]*stride;
    unsigned offset1=rotation_offset(s->rotate_q16,1),offset2=rotation_offset(s->rotate_q16,2);
    for(i=0;i<5;++i) {
        /* One rotation unit is 1/4000 of a cycle per position. */
        unsigned offset=i==0?0u-offset2:i==1?0u-offset1:i==2?0u:i==3?offset1:offset2;
        if(sync && i==2) s->phase[i]=clock->phase;
        else if(reset) s->phase[i]=anchor_phase(clock,division,factor((i-2)*tilt));
        else s->phase[i]+=s->step[i];
        s->out[i]=tl_wave(s->phase[i]+offset,tl_clamp(p[tl_param(i,TL_WAVE)],0,4));
    }
    s->was_sync=(unsigned)sync;
    if(sync) {
        s->last_div=division; s->last_clock_tick=clock->ticks;
        s->last_clock_frac=clock->frac; s->last_playing=clock->playing;
    }
    s->ticks+=stride;
    if(s->ticks==stride || (s->ticks&31u)==0) {
        s->visual_tilt=(short)tilt;
        s->visual_rotate=(short)(s->rotate_q16/65536);
        for(i=0;i<5;++i) s->visual_dot[i]=(unsigned char)(s->phase[i]>>24);
    }
}
unsigned tl_plot_cycles(int speed,int tilt,int lfo)
{
    /* Visual speed is compressed logarithmically; exactly five C cycles at
       1 Hz (index 130). Tilt preserves its exact ratios in every view. */
    return (unsigned)(((unsigned long long)tl_visual_cycles[tl_clamp(speed,0,200)]*
        factor((tl_clamp(lfo,0,4)-2)*tl_clamp(tilt,-1000,1000)))>>16);
}
unsigned tl_plot_step(int speed,int tilt,int lfo)
{
    return (unsigned)(((unsigned long long)tl_visual_cycles[tl_clamp(speed,0,200)]*
        factor((tl_clamp(lfo,0,4)-2)*tl_clamp(tilt,-1000,1000)))/TL_PLOT_SEGMENTS);
}
unsigned tl_plot_offset(int rotate,int lfo)
{
    return (unsigned)((long long)tl_clamp(rotate,-1000,1000)*(tl_clamp(lfo,0,4)-2)*1073741824LL/1000);
}
