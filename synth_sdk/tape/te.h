/* Tape clip editor (docs/93): the clip under the selected track's head, streamed from the tape file (no whole-clip
 * load), tools applied at once with one undo step. Core in tape/te.c (host-tested: harness/tapeedit_test.c). */
#ifndef TE_H
#define TE_H
#include <stdint.h>

#define TE_PK      256                       /* samples per peak entry */
#define TE_MAXLEN  (0xF23FA0)                /* a whole track (R246's kTape_length) */
#define TE_NPK     (TE_MAXLEN / TE_PK + 2)
#define TE_MAXON   1024                      /* detected peaks (< / >) */
#define TE_STEP    0x4000                    /* samples per job step (main loop) */
#define TE_RB      4                         /* playback buffers of TE_STEP samples */
#define TE_SAVED   16                        /* clips saved for a row undo */

enum { TE_J_NONE, TE_J_SCAN, TE_J_ZERO, TE_J_GAIN, TE_J_NORM, TE_J_FADE, TE_J_REV, TE_J_DC, TE_J_UNDO };
enum { TE_M_EDIT, TE_M_FADE, TE_M_GAIN };    /* tool modes (key labels) */
enum { TE_U_NONE, TE_U_ROWS, TE_U_AUDIO };

typedef struct { int32_t a, b; } te_span;

typedef struct {
    int8_t t;                                /* track; < 0: closed */
    int32_t a0, a1;                          /* the window: the clip as opened (stays: cut leaves gaps in it) */
    int32_t s0, s1;                          /* selection (absolute samples) */
    int32_t head, play_from;                 /* play / scrub head */
    uint8_t last;                            /* last moved marker: 0 start, 1 end */
    int32_t v0, vlen;                        /* view */
    volatile uint8_t play;                   /* 0 stopped, 1 playing, 2 paused */
    volatile int32_t scrub;                  /* scrub speed Q16 (decays) */
    uint32_t hfrac;                          /* head fraction Q16 */
    /* peaks: max |x| per TE_PK samples from a0 */
    int16_t *pk; int32_t npk; volatile int32_t pk_done;   /* samples scanned from a0 */
    int32_t on[TE_MAXON]; int32_t non;       /* detected peaks (absolute) */
    /* the job (main loop) */
    uint8_t job, pass, jfade, jcurve; int32_t ja, jb, jpos, jparam; int64_t jacc; int32_t jpeak;
    /* undo */
    uint8_t undo; int32_t ua, ub; te_span saved[TE_SAVED]; int nsaved;
    /* UI */
    uint8_t mode, fd_shape, fd_curve, fd_pct; int16_t gain_db2;   /* gain in 0.5 dB */
    const char *msg; uint32_t msg_t;
    /* playback buffers */
    int16_t *rb; volatile int32_t rb_at[TE_RB]; uint32_t rb_used[TE_RB];
} te_state;

extern te_state te;
/* platform (tape/te.c firmware glue, or the host test) */
int  te_io_read(int t, int32_t pos, int16_t *d, int n);           /* samples of track t's audio */
int  te_io_write(int t, int32_t pos, const int16_t *d, int n);
int  te_undo_io(int write, int32_t off, int16_t *d, int n);        /* the undo file (sample offset) */
int  te_clips(int t, te_span *out, int max);                        /* track t's clips, sorted by start */
int  te_clip_add(int t, int32_t a, int32_t b);                       /* 0 = ok */
int  te_clip_del(int t, int32_t a, int32_t b);
void te_invalidate(int32_t a, int32_t b);                           /* caches after an audio write */
void *te_alloc(unsigned n);

int  te_open(int t, int32_t head);           /* 0 ok, else a reason (message) */
void te_close(void);
int  te_service(void);                       /* main loop: 1 = work done */
void te_block(int16_t *l, int16_t *r);       /* audio: 64 samples while playing / scrubbing */
int  te_tool(int job);                       /* start an audio tool on the selection (0 = busy / refused) */
int  te_trim(void);
int  te_cut(void);
int  te_undo_do(void);
int  te_next_peak(int32_t from, int dir);    /* -1: none */
void te_play_key(void);
void te_stop_key(void);
void te_rescan(void);
void te_marker(int which, int32_t delta);
void te_zoom(int steps);
void te_scrub_turn(int32_t delta);
int  te_busy(void);
int  te_covered(int32_t s);                  /* s lies in a clip (not a cut gap) */
void te_draw(void *raster);
void te_texts_init(void);
#endif
