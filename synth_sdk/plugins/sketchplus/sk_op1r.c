/* Sketch+ (github.com/lessavyfav/sketchplus) as an op1r sequencer plugin file: kennel's sequencer type and feature
 * hooks on op1r's op1_seq_t. Encoder pushes go to press() (their releases swallowed), other keys on its page to key();
 * the feature's input filter sees every key first (a tool hook, op1_tool_add, from the first player_get), and the main
 * loop sends SERVICE (saving), TRANSPORT and SLOT. Notes: op1r's VoiceCtl path (eu_fw_note_on), never Scale-mapped
 * (so _quantized is the same). Copyright (C) 2026 pcppcp. GPL-3.0-or-later with the OP-1 firmware permission. */
#include "sk_kennel.h"
int  eu_fw_note_on(int pos, int note, int key, int vel);
void eu_fw_note_off(int midi);
extern const op1_feature_t FEATURE_sketchplus;
#define T (FEATURE_sketchplus.seq)
#define SHIFT_HELD() (*(volatile uint8_t *)0x01DD7F78)
#define CUR_MODE()   (*(volatile int *)0x01DE4C40 == 1)
#define CUR_SCREEN() (*(volatile int32_t *)0x018B65C8)
#define SYNTH_SLOT() (*(volatile int *)0xFF8016D4)

int op1_seq_note_on(int mode, int note, int key, int vel) { return eu_fw_note_on(mode, note, key, vel); }
int op1_seq_note_on_quantized(int mode, int note, int key, int vel) { return eu_fw_note_on(mode, note, key, vel); }
void op1_seq_note_off(int id) { if (id >= 0) eu_fw_note_off(id); }
void op1_seq_position(int mode, int counter, int pos) { (void)mode; (void)counter; (void)pos; }   /* (no Clock T2 page) */
int op1_tape_transport(void)                                     /* as kennel's kn_tapesvc.c */
{
    int s = *(volatile int32_t *)0x018C17D4;
    if (*(volatile int32_t *)0xFF802960 == 1 || s == 4 || s == 5) return 2;
    return s == 9 || s == 10 ? 1 : 0;
}

static int tool_key(int code, int pressed)                       /* every key, before the core's handling */
{
    op1_input in = { OP1_IN_KEY, (uint8_t)code, (uint8_t)(pressed != 0), SHIFT_HELD(), 0, (int16_t)CUR_MODE(), CUR_SCREEN() };
    return FEATURE_sketchplus.input(&in);
}
static void tool_service(void)
{
    static int slot = -1;
    if (slot >= 0 && slot != SYNTH_SLOT()) FEATURE_sketchplus.event(OP1_EV_SLOT, 0);
    slot = SYNTH_SLOT();
    FEATURE_sketchplus.event(OP1_EV_TRANSPORT, 0);               /* (it keeps the edge itself) */
    FEATURE_sketchplus.event(OP1_EV_SERVICE, 0);
}
static const op1_tool_t tool = { tool_key, tool_service, 0 };
static volatile uint8_t active[2];
static void *player_get(void)
{
    static uint8_t hooked;
    if (!hooked) hooked = op1_tool_add(&tool) == 0;
    return T->player();
}
static int key(int mode, int code, int pressed, int knob, int shift)
{
    (void)knob;
    if (code >= 0x3B && code <= 0x3E) { if (pressed) T->press(mode, code - 0x3B, shift); return 1; }
    return T->key ? T->key(mode, code, pressed, shift) : 0;
}
static void turn(int mode, int knob, int delta, int shift) { T->turn(mode, knob, delta, shift); }
static void midi_start(void) { T->midi_start(); }
const op1_seq_t SEQ_sketchplus = { active, player_get, key, turn, midi_start, 0 };
