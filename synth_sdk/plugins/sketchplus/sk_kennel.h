/* Sketch+ on op1r: the few kennel names (op1_feature.h, op1_feature_seq.h, kennel 3.3.2) its unchanged sources use.
 * sk_op1r.c drives the feature as kennel's core does. Copyright (C) 2026 pcppcp. GPL-3.0-or-later with the OP-1
 * firmware permission (NOTICE). */
#ifndef SK_KENNEL_H
#define SK_KENNEL_H
#include "../../op1_plugin.h"
#define OP1_FEATURE_API 1
#ifndef OP1_HOST                                        /* the panel's scale (kennel's op1_plugin.h, 0x01DE5E74) */
static inline int32_t op1_dev_scale(void) { int32_t s = *(const volatile int32_t *)0x01DE5E74; return s == 0x4B3 || s == 0x400 ? s : 0x500; }
#else
static inline int32_t op1_dev_scale(void) { return 0x500; }
#endif
static inline int32_t op1_dev_xoff(void) { return (-320 * op1_dev_scale()) & 1023; }
#define OP1_HAS_DEV_SCALE 1
#ifndef OP1_HOST
#define op1_text_ctor_a(obj, x_q10, y, size, rgba, align)   /* align: 0 left, 1 centre, 2 right of x (kennel's op1_synth.h) */ \
    (((void *(*)(void *, int32_t, int32_t, int32_t, const uint8_t *, int32_t))0x01A61904)((obj), (x_q10), (y), (size), (rgba), (align)))
#endif
enum { OP1_IN_KEY = 1, OP1_IN_KNOB = 2 };
typedef struct { uint8_t type, code, pressed, shift; int16_t delta, mode; int32_t screen; } op1_input;
enum { OP1_EV_SERVICE = 1, OP1_EV_TRANSPORT, OP1_EV_SLOT, OP1_EV_DISK, OP1_EV_NOTES_RESET };
typedef struct op1_seq_type {
    const char *name, *alias;
    void *(*player)(void);
    const char *svg;
    const op1_screen_t *screen;
    int (*key)(int mode, int code, int pressed, int shift);
    void (*press)(int mode, int knob, int shift);
    void (*turn)(int mode, int knob, int delta, int shift);
    int (*shift_wants)(int key);
    void (*midi_start)(void);
} op1_seq_type_t;
typedef struct {
    int api, priority;
    const char *name;
    const op1_seq_type_t *seq;
    int (*input)(const op1_input *in);
    void (*event)(int id, int32_t arg);
} op1_feature_t;
int  op1_seq_note_on(int mode, int note, int key, int vel);
int  op1_seq_note_on_quantized(int mode, int note, int key, int vel);
void op1_seq_note_off(int id);
void op1_seq_position(int mode, int counter, int pos);
int  op1_tape_transport(void);
#endif
