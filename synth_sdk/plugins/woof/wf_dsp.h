/* WOOF's sound: an overdrive / distortion / fuzz in fixed point (no floats: the OP-1's Blackfin has no FPU), the
 * same code on the OP-1 and on the host (test/clips.c renders it to WAV).
 *
 * The chain, per position (synth, drum, master):
 *   FAT (a low shelf into the drive), the model's pre-EQ, an envelope follower (sag and dynamic bias), the drive gain,
 *   2x oversampling (31-tap halfband), the model's clipping curve with first-order antiderivative antialiasing (ADAA:
 *   (F(v) - F(v')) / (v - v'), a reciprocal table instead of a division), back to 1x, a DC blocker, the model's post-EQ
 *   and TONE, the level match (turning DRIVE changes grit, not loudness, except TAPE, which gets louder), MIX against the
 *   dry signal delayed to match; then, on dry and wet together, LOW CUT and HIGH CUT (two poles each), COMP, OUTPUT.
 * Models: TAPE (bright, dense, louder as it's pushed), TUBE (uneven, sag), AMP (two stages into a speaker), DIST (hard,
 * op-amp), FUZZ (huge gain, scooped, sputters as it starves), WHINE (auto-gain, a feedback loop ringing at three resonant
 * modes that TONE tunes, choking itself, into a wavefolder, a torn cone), BITE (16-bit wrap, dropped bits, AND / XOR / OR
 * between the signal and scrambled grains of itself, on an exponential taper). */
#pragma once
#include <stdint.h>

#define WF_BLOCK 64
#define WF_LOWCUTS 12                /* OFF, 20, 30, 40, 60, 80, 100, 150, 200, 300, 400, 600 Hz */
#define WF_HIGHCUTS 12               /* 1k, 1.5k, 2k, 3k, 4k, 5k, 6k, 8k, 10k, 12k, 16k Hz, OFF (0.6: clockwise opens it up) */
#define WF_HC_OFF (WF_HIGHCUTS - 1)
#define WF_OUT_STEPS 37              /* -24 .. +12 dB */
#define WF_OUT_0DB 24
#define WF_MODELS 7                  /* (wf_tables.h says the same) */
#define WF_M_TAPE 0                  /* the models, as the MODEL knob steps through them */
#define WF_M_TUBE 1
#define WF_M_AMP 2
#define WF_M_DIST 3
#define WF_M_FUZZ 4
#define WF_M_WHINE 5
#define WF_M_BITE 6

typedef struct {
    int model;                       /* WF_M_... */
    int drive, tone, mix;            /* 0..32767 */
    int lowcut, highcut;             /* steps */
    int comp;                        /* 0..100 % */
    int out;                         /* 0..36: -24..+12 dB */
    int fat, bypass;                 /* 0 / 1 */
} wf_params;

typedef struct { int32_t vp, Fp; } wf_adaa;   /* ADAA's last input and antiderivative */

typedef struct {
    /* the smoothed controls, and what they set */
    int32_t gain_q8, gain1_q8, match_q13, mix_q15, tone_q15;
    int16_t k_lc, k_hc, k_tone_lp, k_tone_hp, k_gbw, k_roll;
    int32_t comp_thr, comp_slope, comp_make;   /* the comp's line, Q8 dB */
    int32_t out_q12;
    int model, fat;
    /* filter states, Q23 (sample << 8) */
    int32_t lc1, lc2, fat_lp, pre_a, pre_b, gbw, dc_lp, post_a, post_b, post_c, tone_lp, tone_hp, hc1, hc2, is_lp, sub1, sub2;
    int32_t sv1_lp, sv1_bp, sv2_lp, sv2_bp;   /* state-variable filters (AMP's speaker) */
    int32_t env, env2;               /* the input's envelope (Q23): 2 ms up, 150 ms down; slow (~0.4 s down) */
    /* oversampler and ADAA */
    int16_t up[32];                  /* the 1x input, twice over (no wrap test) */
    int16_t dn[64];                  /* the 2x shaper output, twice over */
    int ui, di;
    wf_adaa a1, a2;                  /* the curve (and AMP's second stage) */
    /* dry delay, matching the oversampler's 15 samples */
    int16_t dry[32]; int dri;
    /* comp */
    int32_t cenv_db, cgain_q12;
    /* bypass crossfade, 0 (processing) .. 4096 (bypassed) */
    int32_t byp;
    /* WHINE: auto-gain, the loop's gain, its level and choke, its three modes */
    int32_t whine_ge, fb_c, fb_peak, pump_db, fbl[3], fbb[3];
    uint32_t rng;
    /* WHINE's feedback delay (2x rate) or BITE's grain buffer (1x): one model at a time */
    int16_t ring[512]; int ri;
    int16_t wd[32]; int wdi;         /* WHINE's input at 1x, 15 samples back (0.14) */
    int16_t bite_m, bite_m2, bite_f; /* BITE: the kept bits' masks (this many, one more) and how far to the next, Q8 */
    int16_t bite_c, bite_o;          /* BITE: its grain (chunk) size, the operator's bits */
    int started;
} wf_state;

void wf_init(wf_state *s);
void wf_render(wf_state *s, const wf_params *p, int16_t *buf);   /* WF_BLOCK samples in place */
void wf_render_x(wf_state *s, const wf_params *p, int16_t *buf, const int16_t *model_in, int32_t *wet_out, const int32_t *wet_in);   /* wf_dsp.c */
