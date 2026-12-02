/* HEAVEN'S GATES (the LFO, 0.30): where the edited patterns are kept (hl_steps.c). The steps belong to PATTERN's 40
 * places, not to sounds (Tim): an edit of 01 CLASS changes 01 for every sound that plays it, and it reads 01 CUST until
 * RESET; USER 01..10 are the user's own (16 single steps until edited). RAM for the audio side and the page, op1.db's
 * settings for the next boot ("hvnsg8s.p1" .. "p40", written on the main loop). Threads: get (any), edit / touch /
 * reset (KeyHandler), boot / service (main loop).
 * Copyright (C) 2026 the Heaven's Gates authors. GPL-3.0-or-later with the OP-1 firmware permission (see LICENSE and NOTICE). */
#ifndef HL_STORE_H
#define HL_STORE_H
#include <stdint.h>
#include "hl_steps.h"

typedef struct {
    int (*get)(const char *feature, const char *key, char *out, int size);
    void (*set)(const char *feature, const char *key, const char *value);
} hl_store_io;
void hl_store_init(const hl_store_io *io);
const hl_steps *hl_store_get(int place);                    /* its steps: edited, or a USER one's; 0: the named pattern */
int hl_store_custom(int place);                             /* edited (a named one reads NN CUST) */
const hl_steps *hl_store_blank(void);                       /* a USER pattern unedited: 16 single steps */
hl_steps *hl_store_edit(int place);                         /* to change it (the named pattern's steps the first time);
                                                               0 until the boot has read the store */
void hl_store_touch(int place, uint32_t now);               /* it changed (now: clk.calls): saved half a second on */
void hl_store_reset(int place, uint32_t now);               /* RESET: the named pattern again, or USER's blank */
void hl_store_boot(void);                                   /* OP1_EV_BOOT_DONE */
void hl_store_service(uint32_t now);                        /* OP1_EV_SERVICE */
#ifdef OP1_HOST
void hl_store_clear(void);                                  /* a power cycle: RAM forgotten */
void hl_store_put(int place, const hl_steps *s);
#endif
#endif
