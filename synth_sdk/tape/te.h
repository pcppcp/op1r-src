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

enum { TE_J_NONE, TE_J_SCAN, TE_J_ZERO, TE_J_GAIN, TE_J_NORM, TE_J_FADE, TE_J_REV, TE_J_DC, TE_J_UNDO, TE_J_SAVE };
enum { TE_M_EDIT, TE_M_FADE, TE_M_GAIN, TE_M_NAME };   /* tool modes (key labels); NAME: save as a sampler preset */
#define TE_NAME_MAX 14                       /* sampler preset name */
#define TE_SAMPLE_MAX 264592                 /* the sampler buffer (6 s, docs/27) */
#define TE_ABC "abcdefghijklmnopqrstuvwxyz0123456789 -"
#define TE_NABC 38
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
    char name[TE_NAME_MAX + 1]; uint8_t nlen, ncur, nabc;   /* name, cursor (insert position), letter in TE_ABC */
    /* playback buffers */
    int16_t *rb; volatile int32_t rb_at[TE_RB]; uint32_t rb_used[TE_RB];
} te_state;

extern te_state te;

/* clip library (tape + S1 / S2 / S3): clips saved as files user/cliplib/<n>.raw (n 1..TE_LIB_MAX), their names in
 * op1rsettings "clip.<n>"; loaded into the clipboard (90 s) for a drop */
#define TE_LIB_MAX 64
#define TE_CLIPBOARD_MAX 3969000                 /* R246's lift / clipboard: 90 s */
enum { TE_LIB_LIST, TE_LIB_NAME, TE_LIB_DELETE };
enum { TE_LIB_SAVE = 1, TE_LIB_RENAME };
typedef struct {
    uint8_t on, page, purpose;                   /* shown; list / name / delete prompt; what the name is for */
    int n, sel;                                  /* entries, the chosen one */
    struct { uint8_t idx; char name[TE_NAME_MAX + 1]; int32_t len; } e[TE_LIB_MAX];
    int8_t st; int32_t sa, sb;                   /* save: track, range */
    volatile uint8_t job; volatile int32_t pos, len;   /* 1 saving, 2 loading: progress */
    volatile uint8_t pv;                         /* PLAY: the chosen clip previewed (1 playing, 2 paused) */
} te_lib_t;
extern te_lib_t te_lib;
void te_lib_draw(void *raster);
void te_name_set(const char *name);              /* the name screen starts with this */
/* platform (tape/te.c firmware glue, or the host test) */
int  te_io_read(int t, int32_t pos, int16_t *d, int n);           /* samples of track t's audio */
int  te_io_write(int t, int32_t pos, const int16_t *d, int n);
int  te_undo_io(int write, int32_t off, int16_t *d, int n);        /* the undo file (sample offset) */
int  te_clips(int t, te_span *out, int max);                        /* track t's clips, sorted by start */
int  te_clip_add(int t, int32_t a, int32_t b);                       /* 0 = ok */
int  te_clip_del(int t, int32_t a, int32_t b);
void te_invalidate(int32_t a, int32_t b);                           /* caches after an audio write */
void *te_alloc(unsigned n);
int  te_sample_exists(const char *name);                           /* a preset file of that name */
int  te_sample_begin(const char *name);                            /* 0 = the file is open */
int  te_sample_write(const int16_t *d, int n);
int  te_sample_end(const char *name, int32_t n);                   /* close, add the preset row, reload the list; 0 ok */

int  te_open(int t, int32_t head);           /* 0 ok, else a reason (message) */
void te_close(void);
int  te_service(void);                       /* main loop: 1 = work done */
void te_block(int16_t *l, int16_t *r);       /* audio: 64 samples while playing / scrubbing */
int  te_tool(int job);                       /* start an audio tool on the selection (0 = busy / refused) */
int  te_trim(void);
int  te_cut(void);
int  te_undo_do(void);
int  te_name_open(void);                     /* REC: the selection (<= 6 s) to be saved, a free default name */
void te_name_letter(int steps);
void te_name_insert(void);
void te_name_cursor(int steps);
void te_name_delete(int dir);   /* -1 before, +1 after the cursor */
int  te_name_save(void);                     /* T1: the save job (0: refused, msg says why) */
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
