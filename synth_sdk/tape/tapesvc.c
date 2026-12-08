/* Tape services for tool plugins (op1_plugin.h, docs/94), as kennel's kennel/kn_tapesvc.c on R246's tape.
 * Copyright (C) 2026 pcppcp. GPL-3.0-or-later with the OP-1 firmware permission. */
#include "../op1_synth.h"

#define TAPE_STATE    (*(volatile int32_t *)0x018C17D4)
#define TAPE_RUN      (*(volatile int32_t *)0xFF802960)
#define LOOP_ON       (*(volatile uint8_t *)0xFF8029C5)
#define GET_LOOP_IN   ((int32_t (*)(void))0x01A53DA0)
#define GET_LOOP_OUT  ((int32_t (*)(void))0x01A53D88)
#define LOCATE        ((void (*)(int32_t))0x01A55024)
#define HEAP_MALLOC   ((void *(*)(int, uint32_t))0x01AA0318)   /* ADI heap_malloc(heap, size) */
extern volatile uint8_t tm_on;                                 /* tape/tm.c: STEFAN (1) / slot machine (2) */

int op1_tape_stefan(void) { return tm_on != 0; }
int op1_tape_loop_get(int *on, int32_t *in, int32_t *out)
{
    if (in) *in = GET_LOOP_IN();
    if (out) *out = GET_LOOP_OUT();
    if (on) *on = LOOP_ON != 0;
    return LOOP_ON != 0;
}
int op1_tape_pos_set(int32_t samples)
{
    if (samples < 0 || samples > 0xF23FA0) return -1;
    LOCATE(samples);
    return 0;
}
int op1_tape_transport(void)
{
    int s = TAPE_STATE;
    if (TAPE_RUN == 1 || s == 4 || s == 5) return 2;
    if (s == 9 || s == 10) return 1;
    return 0;
}
void *op1_big_alloc(uint32_t size)
{
    uint32_t *p = HEAP_MALLOC(1, (size + 3) & ~3u);
    if (p) for (uint32_t i = 0; i < (size + 3) / 4; i++) p[i] = 0;
    return p;
}
