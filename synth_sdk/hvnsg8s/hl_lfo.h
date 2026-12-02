/* HEAVENS LFO: state shared by the LFO type (hl_lfo.c, audio and key threads) and its page (hl_screen.c, GUI thread).
 * Index: the page position, 0 synth, 1 drum.
 * Copyright (C) 2026 the Heaven's Gates authors. GPL-3.0-or-later with the OP-1 firmware permission (see LICENSE and NOTICE). */
#ifndef HL_LFO_H
#define HL_LFO_H
#include <stdint.h>
#include "hl_words.h"

typedef struct {                             /* for the page: where the gate is (the last voice to run, or the shared one) */
    volatile uint8_t step, pass;
    volatile uint8_t still;                  /* SHOT after its pass: the gate has stopped (no playhead dot) */
    volatile int32_t q;                      /* where in the pattern, Q16 steps (the playhead dot, 0.15) */
    volatile uint8_t pass2, still2;          /* destination 2's playhead, at its RATE 2 (0.20) */
    volatile int32_t q2;
    volatile uint32_t blocks;
} hl_ui_t;
extern hl_ui_t hl_ui[2];
extern volatile uint8_t hl_page[2];          /* 1: the settings page is up (red push), per position; RAM only */
extern volatile uint8_t hl_step[2];          /* 1: STEP (blue push, 0.27), per position; RAM only */
extern volatile uint8_t hl_sel[2];           /* STEP's segment: its start step (the pattern's own, before ROTATE), or: */
#define HL_SEL_RESET 0x40                    /* before the first segment: the blue push out goes back to the named pattern */
#define HL_SEL_CLEAR 0x41                    /* before that: the push out leaves every step a period of its own */
extern volatile int32_t hl_page_screen;      /* the screen id while the page last drew, and when (hl_ui.blocks): */
extern volatile uint32_t hl_page_drawn;      /* the holds take the encoder pushes only while it is up (0.35) */
/* the holds (0.35) and how the page shows them (0.36, Tim): past HL_HOLD_BLOCKS the held value spins, three random
 * characters about 17 times a second, a slot machine; on release it blinks off twice (the first time too) */
#define HL_HOLD_BLOCKS 276u                  /* 0.4 s of 64-sample blocks at 44.1 kHz (hl_ui.blocks) */
typedef struct { volatile uint8_t down, code, knob, shift, pos, held; volatile uint32_t t0; } hl_hold_t;   /* shift: held or latched; held: Shift held */
extern hl_hold_t hl_hold;                    /* the encoder push held now (KeyHandler) */
/* the Shift latch (0.38, Tim; as Sketch+ 0.26): a quick tap of Shift on the page turns the Shift row on, another tap
 * off; held, Shift works as always. Turns and holds follow it, quick pushes don't (STEPS / SETTINGS still go), and
 * leaving the page lets it go */
extern volatile uint8_t hl_latch;
#define HL_TAP_BLOCKS 172u                   /* 0.25 s: a tap of Shift (Sketch+'s quick push) */
typedef struct { volatile uint8_t live, pos, settings, field; volatile uint32_t t; } hl_rolled_t;
extern hl_rolled_t hl_rolled;                /* the last hold that rolled: the page's value (0..7) and when (hl_ui.blocks) */
static inline int hl_hold_field(int settings, int knob, int shift)   /* the value a hold rolls, as the page's 0..7; -1: none */
{
    if (!settings) return knob == 1 || knob == 2 ? knob + (shift ? 4 : 0) : -1;   /* green depths / widths, white shapes / rotations */
    return knob == 2 ? -1 : knob + (shift ? 4 : 0);   /* blue targets, green offsets / depths 2, orange polarities (Shift: 2's) */
}

/* the LFO page: which position it shows (0 synth, 1 drum) and its words (the current slot's) */
#ifdef OP1_HOST
extern int host_pos;
extern int16_t host_lfo_words[2][8];
#define HL_PAGE_POS() (host_pos)
#define HL_PAGE_WORDS(pos) (host_lfo_words[(pos) & 1])
#else
#define HL_PAGE_POS() (*(volatile int *)0x01DE4C40 == 1)
#define HL_PAGE_WORDS(pos) ((int16_t *)(((pos) ? 0xFF801644 : 0xFF8014C4) + \
                            (*(volatile int *)((pos) ? 0xFF8016D8 : 0xFF8016D4) & 7) * 16))
#endif
#endif
