/* Screens of plugins written for Hundekraft's kennel (lessavyfav's bitsy, woof, sketchplus): the kennel 3.3.2 drawing
 * helpers op1r's headers lack. Include instead of kennel's "seq/seq_text.h". kn_seq_text.h is kennel 3.3.2's
 * seq/seq_text.h unchanged (pixel-snapped lines, veils, bars); its exported functions are op1r's (seq/seq_core.c).
 * Copyright (C) 2026 pcppcp. GPL-3.0-or-later with the OP-1 firmware permission. */
#ifndef KN_SCREEN_H
#define KN_SCREEN_H
#include "../op1_plugin.h"
#include "../op1_synth.h"
#ifndef OP1_HAS_DEV_SCALE
#ifndef OP1_HOST                                        /* the panel's scale (kennel's op1_plugin.h, 0x01DE5E74) */
static inline int32_t op1_dev_scale(void) { int32_t s = *(const volatile int32_t *)0x01DE5E74; return s == 0x4B3 || s == 0x400 ? s : 0x500; }
#else
static inline int32_t op1_dev_scale(void) { return 0x500; }
#endif
static inline int32_t op1_dev_xoff(void) { return (-320 * op1_dev_scale()) & 1023; }
#define OP1_HAS_DEV_SCALE 1
#endif
#if !defined(OP1_HOST) && !defined(op1_text_ctor_a)
#define op1_text_ctor_a(obj, x_q10, y, size, rgba, align)   /* align: 0 left, 1 centre, 2 right of x */ \
    (((void *(*)(void *, int32_t, int32_t, int32_t, const uint8_t *, int32_t))0x01A61904)((obj), (x_q10), (y), (size), (rgba), (align)))
#endif
static inline int op1_gfx_heavy(void) { return 0; }     /* op1r has no frame governor */
#ifdef OP1_HOST                                         /* kennel plugins' host text hook (their tests define it) */
__attribute__((weak)) void host_text(int x, int y, int size, int align, const char *s, const uint8_t *c)
{ (void)x; (void)y; (void)size; (void)align; (void)s; (void)c; }
#endif
#include "kn_seq_text.h"
#endif
