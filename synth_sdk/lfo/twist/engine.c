#include "engine.h"
#include "../shared/mod_range.h"
#include "tables.h"
static const unsigned short div_ticks[TW_DIV_COUNT]={768,576,512,384,288,256,192,144,128,96,72,64,48,36,32,24,18,16,12};
static const char *const div_names[TW_DIV_COUNT]={"2/1","1/1d","1/1t","1/1","1/2d","1/2t","1/2","1/4d","1/4t","1/4","1/8d","1/8t","1/8","1/16d","1/16t","1/16","1/32d","1/32t","1/32"};
int tw_division(const volatile short *p){return tw_clamp(p[TW_DIV_PARAM],0,TW_DIV_COUNT-1);}
unsigned tw_div_ticks(int i){return div_ticks[tw_clamp(i,0,TW_DIV_COUNT-1)];}
const char *tw_div_name(int i){return div_names[tw_clamp(i,0,TW_DIV_COUNT-1)];}
int tw_period(int i){return tw_periods[tw_clamp(i,0,200)];}
int tw_rate_index(unsigned step){int lo=0,hi=200;while(lo<hi){int m=(lo+hi)/2;if(tw_steps[m]<step)lo=m+1;else hi=m;}return lo;}
/* Exact bounded division using native partial products, no soft divide. */
static unsigned mul_high(unsigned a,unsigned b)
{
 unsigned t=(a&65535u)*(b&65535u),carry=t>>16;
 t=(a>>16)*(b&65535u)+carry;
 unsigned middle=t&65535u,high=t>>16;
 t=(a&65535u)*(b>>16)+middle;
 return (a>>16)*(b>>16)+high+(t>>16);
}
static int div1000(int v)
{
 unsigned n=(unsigned)(v<0?-v:v),q=mul_high(n,274877907u)>>6;
 return v<0?-(int)q:(int)q;
}
int tw_scale_depth(int value,int depth)
{
 depth=tw_clamp(depth,0,1000);
 if(!depth)return 0;
 if(depth==1000)return value;
 if(depth==500)return value/2;
 return div1000(value*depth);
}
short tw_wave(unsigned phase,int wave)
{
 unsigned x=phase>>16,i=phase>>24,f=(phase>>8)&65535u;int a;
 switch(wave){
 case TW_TRIANGLE:return (short)(x<32768u?(int)x*2-32767:98303-(int)x*2);
 case TW_SQUARE:return phase<0x80000000u?32767:-32767;
 case TW_UP:return (short)((int)x-32768);
 case TW_DOWN:return (short)(32767-(int)x);
 default:a=tw_sine[i];return (short)(a+((tw_sine[i+1]-a)*(int)f)/65536);
 }
}
/* Coordinate-hashed random knots: no global RNG, deterministic per slot and
 * oscillator; continuity at segment/cycle wrap, no repeating one-cycle table. */
static unsigned hash(unsigned x){x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;return x^(x>>16);}
static int noise(unsigned phase,unsigned cycle,unsigned seed,struct tw_noise_cache *cache)
{
 unsigned knot=cycle*4u+(phase>>30),u=(phase&0x3fffffffu)>>15;
 unsigned u2=(u*u)>>15,smooth=(u2*(98304u-2u*u))>>15;
 int a,b;
 if(cache && cache->ready && cache->knot==knot && cache->seed==seed){a=cache->a;b=cache->b;}
 else {
  a=(int)(hash(knot^seed)>>16)-32768;b=(int)(hash((knot+1u)^seed)>>16)-32768;
  if(cache){cache->a=a;cache->b=b;cache->knot=knot;cache->seed=seed;cache->ready=1;}
 }
 return a+(b-a)*(int)smooth/32768;
}
/* With Random=100%, A..E are exactly 0/25/50/75/100%. */
int tw_morph(int random,int which){return tw_clamp(random,0,1000)*tw_clamp(which,0,4)/4;}
short tw_fold(int value,int amount)
{
 int input=tw_clamp(value,-32767,32767),fold=tw_clamp(amount,0,1000);
 if(!fold)return (short)value;
 /* Gain 1..9, triangle reflection, at most four folds. No iterative loop. */
 int driven=input+div1000(input*fold*8);
 int r=driven+32767;
 if(r<0)r+=262136;
 if(r>=131068)r-=131068;
 if(r>=131068)r-=131068;
 return (short)(r<=65534?r-32767:98301-r);
}
static short sample_cached(unsigned phase,unsigned cycle,unsigned seed,int which,int wave,int morph,int fold,struct tw_noise_cache *cache)
{
 int m=tw_clamp(morph,0,1000),base;
 unsigned local_seed=seed^(0x9e3779b9u*(unsigned)(which+1));
 if(!m)return tw_fold(tw_wave(phase,wave),fold);
 int random=noise(phase,cycle,local_seed,cache);
 if(m==1000)return tw_fold(random,fold);
 /* Separate smooth perturbation drives phase and amplitude, increasingly
  * deforming the periodic source, before the mix to smooth random. */
 int drift=noise(phase,cycle,local_seed^0x51ed270bu,cache?cache+1:0);
 int jitter=div1000(drift*m);
 unsigned warped=phase+(unsigned)(jitter*32768);
 base=tw_wave(warped,wave);
 int attenuation=div1000((drift+32768)*m)/2;
 base-=base*attenuation/65536;
 return tw_fold(div1000(base*(1000-m)+random*m),fold);
}
short tw_sample(unsigned phase,unsigned cycle,unsigned seed,int which,int wave,int morph,int fold)
{return sample_cached(phase,cycle,seed,which,wave,morph,fold,0);}
void tw_tick_clock_stride(struct tw_state *s,const short *p,const struct tw_clock *clock,unsigned stride)
{
 int sync=p[TW_SYNC_PARAM]==1&&clock!=0;
 unsigned division=tw_div_ticks(tw_division(p));
 unsigned base=sync?clock->step:tw_steps[tw_clamp(p[TW_SPEED],0,200)];
 int reset=sync&&(!s->was_sync||division!=s->last_div||
   (clock->playing&&!s->last_playing)||clock->ticks<s->last_clock_tick||
   (clock->ticks==s->last_clock_tick&&clock->frac<s->last_clock_frac));
 int source=p[TW_MOD_MODE]==1?tw_clamp(p[TW_MOD_SOURCE],0,4):-1;
 int v=0;
 if(p[TW_TDEPTH]>0||p[TW_RDEPTH]>0)v=source>=0?s->out[source]:tw_wave(s->mod_phase,TW_SINE);
 int random=esc_mod_range(tw_clamp(p[TW_RANDOM],0,1000),0,1000,v,p[TW_TDEPTH]);
 int fold=esc_mod_range(tw_clamp(p[TW_FOLD],0,1000),0,1000,v,p[TW_RDEPTH]);
 if(!stride)stride=1;
 if(stride>4)stride=4;
 if(!s->seed)s->seed=0x74776973u;
 s->mod_phase+=tw_steps[tw_clamp(p[TW_MOD_RATE],0,200)]*stride;
 /* All five share the same clock: advance and detect wrap only once. */
 unsigned old=s->phase[0],step=base*stride,phase=sync?clock->phase:old+step;
 unsigned cycle=sync&&reset?clock->ticks/division:s->cycle[0]+(phase<old);
 int previous_wave=-1,previous_fold=-1,previous_morph=-1;
 short previous_out=0;
 for(int i=0;i<5;++i){
   int wave=tw_clamp(p[tw_param(i,TW_WAVE)],0,4),m=tw_morph(random,i),f=tw_morph(fold,i);
   s->step[i]=step;s->phase[i]=phase;s->cycle[i]=cycle;
   /* Unmorphed identical waves do not depend on random seed/oscillator ID. */
   if(!m && !previous_morph && wave==previous_wave && f==previous_fold)s->out[i]=previous_out;
   else s->out[i]=sample_cached(phase,cycle,s->seed,i,wave,m,f,s->noise[i]);
   previous_wave=wave;previous_fold=f;previous_morph=m;previous_out=s->out[i];
 }
 s->twist=random;s->rotate=fold;s->last_base=base;s->ready=1;s->was_sync=(unsigned)sync;
 if(sync){s->last_div=division;s->last_clock_tick=clock->ticks;s->last_clock_frac=clock->frac;s->last_playing=clock->playing;}
 s->ticks+=stride;
 if(s->ticks==stride||(s->ticks&31u)==0){s->visual_random=(short)random;s->visual_fold=(short)fold;for(int i=0;i<5;++i)s->visual_dot[i]=(unsigned char)(s->phase[i]>>24);}
}
unsigned tw_plot_cycles(int speed,int random,int which){(void)random;(void)which;return tw_visual_cycles[tw_clamp(speed,0,200)];}
