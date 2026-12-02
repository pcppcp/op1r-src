/* Heaven's Gates on op1r: kennel's string settings (op1rsettings "feature.key", as kennel's kn_settings) and the
 * frame governor flag. Copyright (C) 2026 pcppcp. GPL-3.0-or-later with the OP-1 firmware permission. */
#include "op1_feature.h"
#include "screens/op1r_settings.h"
static void kn_key(char *k, const char *feature, const char *key)
{
    int n = 0;
    for (; *feature && n < 40; feature++) k[n++] = *feature;
    k[n++] = '.';
    for (; *key && n < 62; key++) k[n++] = *key;
    k[n] = 0;
}
int op1_setting_get_str(const char *feature, const char *key, char *out, int size)
{ char k[64]; kn_key(k, feature, key); return op1r_setting_get_str(k, out, size); }
void op1_setting_set_str(const char *feature, const char *key, const char *value)
{ static char k[48][64]; static int n; char t[64]; kn_key(t, feature, key);    /* (the host table keeps key pointers) */
  int i = 0; for (; i < n; i++) { const char *a = k[i], *b = t; while (*a && *a == *b) a++, b++; if (!*a && !*b) break; }
  if (i == n) { if (n == 48) return; for (int j = 0; j < 64; j++) k[n][j] = t[j]; n++; }
  op1r_setting_put_str(k[i], value); }
int op1_gfx_heavy(void) { return 0; }

/* ---- the core's calls (lfo/quadlfo.c, dispatcher.c, screens/fxroute.c, screens/overlay.c), plain C: Heaven's Gates
 * as kennel's core would drive its feature (kennel/kn_lfo.c, kn_features.c) ---- */
#include "op1_feature_lfo.h"
extern const op1_feature_t FEATURE_heavensgates;
#define T (FEATURE_heavensgates.lfo)
int kn_ext_match(const int16_t *w) { return T->match(w); }
int kn_ext_marker(int hi) { return hi == T->marker; }
int kn_ext_apply(int which, void *self, const int16_t *w, int pass)   /* which: 0 synth, 1 drum, 2 fx LFO object */
{
    int (*f)(void *, const int16_t *, int) = which == 0 ? T->apply_synth : which == 1 ? T->apply_drum : T->apply_fx;
    return f ? f(self, w, pass) : 0;
}
void kn_ext_trig(int which, void *self, const int16_t *w)
{
    void (*f)(void *, const int16_t *) = which == 0 ? T->trig_synth : which == 1 ? T->trig_drum : T->trig_fx;
    if (f) f(self, w);
}
void kn_ext_turn(int16_t *w, int pos, int knob, int delta, int shift) { if (T->turn) T->turn(w, pos, knob, delta, shift); }
void kn_ext_press(int pos, int knob) { if (T->press) T->press(pos, knob); }
const op1_screen_t *kn_ext_screen(void) { return T->screen; }
void kn_ext_midi_start(void) { if (T->midi_start) T->midi_start(); }
void kn_ext_tick(void)                                           /* audio: every 64-sample block */
{
    op1_beat_t b;
    op1_beat_clock(&b);
    FEATURE_heavensgates.tick(&b);
}
void kn_ext_service(void)                                        /* main loop: BOOT_DONE on the first pass, then SERVICE */
{
    static uint8_t booted;
    if (!booted) { booted = 1; FEATURE_heavensgates.event(OP1_EV_BOOT_DONE, 0); }
    FEATURE_heavensgates.event(OP1_EV_SERVICE, 0);
}
int kn_ext_input(int type, int code, int pressed, int shift, int delta, int mode, int screen)   /* KeyHandler: 1 = taken */
{
    op1_input in = { (uint8_t)type, (uint8_t)code, (uint8_t)pressed, (uint8_t)shift, (int16_t)delta, (int16_t)mode, screen };
    return FEATURE_heavensgates.input ? FEATURE_heavensgates.input(&in) : 0;
}
