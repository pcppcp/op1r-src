/* Chop And Punch on op1r as a tool plugin (docs/94): kennel's feature hooks for this one feature.
 *   keys          op1_tool_t.key (dispatcher.c tool_key)          -> FEATURE_chopunch.input
 *   encoders      op1_tool_x_t.knob (knob_event_hook)              -> input (OP1_IN_KNOB)
 *   main loop     op1_tool_t.service: OP1_EV_SERVICE, OP1_EV_MODE on a mode change; the first pass registers the
 *                 extension and takes the pool buffer (op1_big_alloc)
 *   audio block   op1_tool_x_t.block (ci_metro_render, after the master FX capture, as kennel's kn_tape.c)
 *   tape screen   op1_tool_x_t.tape_draw (after the stock draw and the markers)
 * Copyright (C) 2026 pcppcp. GPL-3.0-or-later with the OP-1 firmware permission. */
#include "op1_feature.h"
#include "op1_feature_tape.h"

extern const op1_feature_t FEATURE_chopunch;
extern op1_bigbuf_t tc_echo;
#define CUR_MODE_ID   (*(volatile int *)0xFF907D58)
#define CUR_SCREEN    (*(volatile int32_t *)0x018B65C8)
#define SHIFT_HELD    (*(volatile uint8_t *)0x01DD7F78)
#define TAPE_HELD_KEY 0x04

static uint8_t tape_down;                                 /* TAPE held: TAPE + S3 is op1r's clip library */
static int cp_in(int type, int code, int pressed, int delta)
{
    op1_input in = { (uint8_t)type, (uint8_t)code, (uint8_t)(pressed != 0), SHIFT_HELD != 0, (int16_t)delta,
                     (int16_t)CUR_MODE_ID, CUR_SCREEN };
    return FEATURE_chopunch.input(&in);
}
static int cp_key(int code, int pressed)
{
    if (code == TAPE_HELD_KEY) tape_down = (uint8_t)(pressed != 0);
    if (tape_down && pressed) return 0;
    return cp_in(OP1_IN_KEY, code, pressed, 0);
}
static int cp_knob(int knob, int delta) { return cp_in(OP1_IN_KNOB, knob, 0, delta); }
static void cp_block(void) { FEATURE_chopunch.tape->block(); }
static void cp_draw(void *r) { (void)r; FEATURE_chopunch.tape->draw(); }
static const op1_tool_x_t cp_x = { cp_knob, cp_block, cp_draw };
static void cp_service(void)
{
    static int mode = -1; static uint8_t up;
    if (!up) {
        up = 1;
        void *p = op1_big_alloc(tc_echo.max);
        if (p) { tc_echo.ptr = p; tc_echo.size = tc_echo.max; }   /* else Throw / Bounce / Record are silent, as kennel's */
        op1_tool_x_add(&cp_x);
    }
    if (CUR_MODE_ID != mode) { mode = CUR_MODE_ID; FEATURE_chopunch.event(OP1_EV_MODE, mode); }
    FEATURE_chopunch.event(OP1_EV_SERVICE, 0);
}
const op1_tool_t TOOL_chopunch = { cp_key, cp_service, 0 };
