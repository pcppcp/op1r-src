/* Host test for screens/scenes.c (docs/95): locks by hold + turn, morph, partial locks, ranges, storage. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../screens/scenes.c"
#include "../screens/op1r_settings.c"

static int32_t val[SCN_V], lo[SCN_V], hi[SCN_V]; static int fx_on = 1, wrote;
int scn_range(int i, int32_t *mn, int32_t *mx) { if (i >= 12 && i < 19 && !fx_on) return 0; *mn = lo[i]; *mx = hi[i]; return hi[i] > lo[i]; }
int32_t scn_read(int i) { return val[i]; }
void scn_write(int i, int32_t v) { val[i] = v; }
void scn_wrote(void) { wrote++; }

int main(void)
{
    for (int i = 0; i < SCN_V; i++) { lo[i] = 0; hi[i] = 32767; val[i] = 16000; }
    for (int i = 4; i < 8; i++) { lo[i] = -16384; hi[i] = 16384; val[i] = 0; }
    for (int i = 8; i < 12; i++) { hi[i] = 100; val[i] = 0; }
    op1r_setting_host_clear(); scn_load();
    assert(scn_a == 0 && scn_b == 1 && scn_f == 0 && !scn_locks(0));
    /* scene A, M1 held: blue up (vol 1), Shift + white (pan 3) left; the sound stays */
    scn_hold(0, 1); assert(scn_edit(0, 0, 1024 * 4)); scn_edit(6, 2, -1024 * 40); scn_hold(0, 0);
    assert(val[0] == 16000 && val[6] == 0 && scn[0][0] == norm(16000, 0, 32767) + 32 && scn[0][6] == 1 && scn_locks(0) == 2);
    assert(!scn_edit(0, 0, 1024));                                  /* not held: nothing */
    /* scene B: vol 1 to the bottom, send 2 half, master FX knob 1 to the top */
    scn_hold(1, 1); scn_edit(0, 0, -1024 * 40); scn_edit(9, 1, 1024 * 16); scn_edit(12, 0, 1024 * 40); scn_hold(1, 0);
    assert(scn[1][0] == 1 && scn[1][9] == 129 && scn[1][12] == 255 && val[9] == 0 && scn_locks(1) == 3);
    /* the popup: base = the values now */
    val[13] = 1234; scn_f = 0; scn_popup(1);
    assert(val[0] == 16000);                                         /* opening changes nothing */
    scn_apply();
    assert(val[0] == denorm(scn[0][0], 0, 32767) && val[6] == -16384 && val[9] == 0 && val[12] == 16000 && val[13] == 1234);
    scn_f = 1000; scn_apply();
    assert(val[0] == 0 && val[6] == 0 && val[9] == 50 && val[12] == 32767 && val[13] == 1234);   /* pan: A only -> base */
    scn_f = 500; scn_apply();
    assert(val[0] == denorm(scn[0][0], 0, 32767) / 2 && val[6] == -8192 && val[9] == 25);
    /* the fader by turns: 1024 = 2 steps of 2 % */
    scn_f = 0; facc = 0; scn_fader(1024, 0); assert(scn_f == 40); scn_fader(-4096, 0); assert(scn_f == 0);
    scn_fader(1024, 1); assert(scn_f == 10); scn_fader(-512, 1); assert(scn_f == 5); scn_fader(-4096, 1); assert(scn_f == 0);
    /* another master FX: the lock follows its range (1..255 of 0..100 -> 100) */
    lo[12] = 0; hi[12] = 100; scn_f = 1000; scn_apply(); assert(val[12] == 100);
    fx_on = 0; val[12] = 7; scn_apply(); assert(val[12] == 7); fx_on = 1;   /* master FX off: untouched */
    /* scenes 3 / 4 empty: nothing moves */
    scn_a = 3; scn_b = 4; for (int i = 0; i < SCN_V; i++) val[i] = 77; scn_apply();
    for (int i = 0; i < SCN_V; i++) assert(val[i] == 77);
    /* storage */
    scn_a = 0; scn_b = 1; dirty_sel = 1; scn_flush();
    uint8_t keep[SCN_N][SCN_V]; memcpy(keep, scn, sizeof scn); memset(scn, 0, sizeof scn); scn_a = scn_b = 9;
    scn_load(); assert(!memcmp(keep, scn, sizeof scn) && scn_a == 0 && scn_b == 1 && scn_f == 1000);
    scn_clear(1); assert(!scn_locks(1));
    /* copy / paste / cut */
    memset(scn, 0, sizeof scn); scn[1][3] = 99; scn[1][20] = 7;
    scn_clip(2, 1); assert(scn[2][3] == 0);                       /* nothing copied yet: paste does nothing */
    scn_clip(1, 0); scn_clip(2, 1); assert(scn[2][3] == 99 && scn[2][20] == 7 && scn[1][3] == 99);
    scn_clip(1, 2); assert(scn[1][3] == 0 && scn[1][20] == 0); scn_clip(5, 1); assert(scn[5][3] == 99);
    /* CC crossfader without the popup: base taken at the first CC */
    memset(scn, 0, sizeof scn); scn_a = 0; scn_b = 1; scn_open = 0; base_ok = 0;
    for (int i = 0; i < SCN_V; i++) { lo[i] = 0; hi[i] = 32767; val[i] = 1000; }
    scn[1][0] = 255; scn_cc(0); assert(val[0] == 1000 && scn_f == 0);
    scn_cc(127); assert(val[0] == 32767 && scn_f == 1000);
    scn_cc(0); assert(val[0] == 1000);
    printf("scenes: ok\n");
    return 0;
}
