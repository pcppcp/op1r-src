/* Heaven's Gates (kennel LFO type) on op1r: the few kennel names its unchanged sources use beyond op1r's headers
 * (force-included into the hvnsg8s sources by make_firmware.py; the kennel feature headers beside it are kennel 3.3.2's).
 * Copyright (C) 2026 pcppcp. GPL-3.0-or-later with the OP-1 firmware permission. */
#ifndef KN_COMPAT_H
#define KN_COMPAT_H
#include <stdint.h>
#ifndef OP1_HOST                                            /* the panel's scale, as kennel's op1_plugin.h (0x01DE5E74) */
static inline int32_t op1_dev_scale(void) { int32_t s = *(const volatile int32_t *)0x01DE5E74; return s == 0x4B3 || s == 0x400 ? s : 0x500; }
#else
static inline int32_t op1_dev_scale(void) { return 0x500; }
#endif
static inline int32_t op1_dev_xoff(void) { return (-320 * op1_dev_scale()) & 1023; }   /* Q10 px */
#define OP1_HAS_DEV_SCALE 1
#ifndef OP1_HOST
#define op1_text_ctor_a(obj, x_q10, y, size, rgba, align)   /* align: 0 left, 1 centre, 2 right of x */ \
    (((void *(*)(void *, int32_t, int32_t, int32_t, const uint8_t *, int32_t))0x01A61904)((obj), (x_q10), (y), (size), (rgba), (align)))
#endif
int op1_gfx_heavy(void);                                     /* hvnsg8s/hl_glue.c: 0, op1r has no frame governor */
static inline int op1_db_has(void *db, const char *sql) { (void)db; (void)sql; return 1; }   /* (REGISTER only: not sent) */
#endif
