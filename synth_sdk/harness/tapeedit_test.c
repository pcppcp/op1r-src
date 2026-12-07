/* Host test + preview frames for tape/te.c (the tape clip editor, docs/93): a fake tape file and clip list, the
 * streaming peak pass, detected peaks, trim / cut / row undo, the audio tools + audio undo (bit-exact), playback.
 * "render": JSON frames (harness/render_usbout.py style). */
#include "../op1_synth.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../tape/te.c"

#define LEN (44100 * 12)
static int16_t tape[4][LEN], undo_f[LEN], ref[LEN];
static te_span clips[4][64]; static int nclips[4];
int host_te_shift;
int te_io_read(int t, int32_t pos, int16_t *d, int n) { for (int i = 0; i < n; i++) d[i] = pos + i < LEN ? tape[t][pos + i] : 0; return 1; }
int te_io_write(int t, int32_t pos, const int16_t *d, int n) { for (int i = 0; i < n; i++) if (pos + i < LEN) tape[t][pos + i] = d[i]; return 1; }
int te_undo_io(int w, int32_t off, int16_t *d, int n) { for (int i = 0; i < n; i++) { if (w) undo_f[off + i] = d[i]; else d[i] = undo_f[off + i]; } return 1; }
int te_clips(int t, te_span *out, int max)
{
    int n = 0;
    for (int i = 0; i < nclips[t] && n < max; i++) out[n++] = clips[t][i];
    for (int i = 1; i < n; i++) for (int k = i; k > 0 && out[k].a < out[k - 1].a; k--) { te_span x = out[k]; out[k] = out[k - 1]; out[k - 1] = x; }
    return n;
}
int te_clip_add(int t, int32_t a, int32_t b) { if (b - a < 64) return 1; clips[t][nclips[t]].a = a; clips[t][nclips[t]].b = b; nclips[t]++; return 0; }
int te_clip_del(int t, int32_t a, int32_t b)
{
    for (int i = 0; i < nclips[t]; i++) if (clips[t][i].a == a && clips[t][i].b == b) { clips[t][i] = clips[t][--nclips[t]]; return 0; }
    return 1;
}
static int invalidated;
void te_invalidate(int32_t a, int32_t b) { (void)a; (void)b; invalidated++; }
void *te_alloc(unsigned n) { return calloc(1, n); }
static char saved_names[8][16]; static int nsaved_names; static int16_t sfile[TE_SAMPLE_MAX + 100]; static int32_t sfile_n, sfile_len;
int te_sample_exists(const char *name) { for (int i = 0; i < nsaved_names; i++) if (!strcmp(saved_names[i], name)) return 1; return 0; }
int te_sample_begin(const char *name) { (void)name; sfile_n = 0; return 0; }
int te_sample_write(const int16_t *d, int n) { memcpy(sfile + sfile_n, d, n * 2); sfile_n += n; return 0; }
int te_sample_end(const char *name, int32_t n) { if (!name) return 1; snprintf(saved_names[nsaved_names++], 16, "%s", name); sfile_len = n; return 0; }

static struct { int32_t x0, y0, x1, y1, w; uint8_t c[4]; } L[8192]; static int nl;
void host_raster_line(void *r, const void *p0, const void *p1, int32_t w, const uint8_t *c)
{ (void)r; const op1_pt *a = p0, *b = p1; if (nl < 8192) { L[nl].x0 = a->x; L[nl].y0 = a->y; L[nl].x1 = b->x; L[nl].y1 = b->y; L[nl].w = w; memcpy(L[nl].c, c, 4); nl++; } }
void *host_raster(void) { return (void *)1; }
static struct { int x, y, align; uint8_t c[4]; char s[40]; } T[64]; static int nt;
void host_text(int x, int y, int align, const char *s, const uint8_t *c)
{ if (nt < 64) { T[nt].x = x << 10; T[nt].y = y; T[nt].align = align; memcpy(T[nt].c, c, 4); snprintf(T[nt].s, 40, "%s", s); nt++; } }
static void frame(const char *label)
{
    nl = 0; nt = 0; te_draw((void *)1);
    printf("{\"label\": \"%s\", \"lines\": [", label);
    for (int i = 0; i < nl; i++) printf("%s[%d,%d,%d,%d,%d,[%d,%d,%d,%d]]", i ? "," : "", L[i].x0, L[i].y0, L[i].x1, L[i].y1, L[i].w, L[i].c[0], L[i].c[1], L[i].c[2], L[i].c[3]);
    printf("], \"text\": [");
    for (int i = 0; i < nt; i++) {                                 /* the renderer: align 1 = centred; right: x - width */
        int x = T[i].x;
        if (T[i].align == 2) x -= (int)(strlen(T[i].s) * 5.4 * 1024);
        printf("%s[%d,%d,[%d,%d,%d],\"%s\",%d]", i ? "," : "", x, T[i].y, T[i].c[0], T[i].c[1], T[i].c[2], T[i].s, T[i].align == 1);
    }
    printf("]}\n");
}
static void run(void) { while (te.job != TE_J_NONE) te_service(); }

static const int32_t CA = 44100 * 2, CB = CA + (int32_t)(44100 * 7.45);   /* a 7.45 s clip on track 2 */
static void make(void)
{
    memset(tape, 0, sizeof tape); nclips[1] = 0;
    srand(5);
    for (int b = 0; b < 15; b++) {                                  /* hits every 0.5 s, a pad after 5.2 s */
        int32_t s0 = CA + b * 22050;
        for (int i = 0; i < 15000 && s0 + i < CB; i++) tape[1][s0 + i] = (int16_t)(22000 * exp(-i / 2500.0) * sin(i * 0.11) + (rand() % 200 - 100));
    }
    for (int32_t s = CA + 5 * 44100; s < CB; s++) tape[1][s] += (int16_t)(7000 * sin(s * 0.03) * (double)(CB - s) / (CB - CA - 5 * 44100));
    tape[1][CA - 1] = 1234; tape[1][CB] = 4321;                     /* outside the clip: never touched */
    te_clip_add(1, CA, CB);
}

int main(int argc, char **argv)
{
    make();
    if (argc > 1 && !strcmp(argv[1], "render")) {
        assert(!te_open(1, CA + 13000)); run();
        frame("opened: whole clip (tape stopped), head = tape head, ticks = detected peaks");
        te.s0 = CA + 44100 * 2.6; te.s1 = CA + 44100 * 4.5; te.head = CA + 44100 * 3.5; te.last = 1;
        frame("blue / green: selection, red: scrub head");
        te_zoom(3); frame("white: zoom on the last moved marker");
        te.v0 = te.a0; te.vlen = te.a1 - te.a0;
        host_te_shift = 1; frame("Shift held: alternate tools"); host_te_shift = 0;
        te.mode = TE_M_FADE; te.fd_shape = 1; te.fd_pct = 100; te.s0 = CA + 44100 * 5.2; te.s1 = CB;
        frame("T4 fade: out 100 %, curve"); te.mode = TE_M_EDIT;
        te.s0 = CA + 44100 * 2.6; te.s1 = CA + 44100 * 4.5; te_cut(); te.s0 = te.s1 = 0;
        frame("T2 cut: silence (two clips)");
        te.mode = TE_M_GAIN; te.gain_db2 = -12; frame("Shift + T3 gain: red = dB"); te.mode = TE_M_EDIT;
        te.job = TE_J_NORM; te.pass = 2; te.jpos = te.ja = CA; te.jb = CB; frame("working: progress");
        te.job = TE_J_NONE; te.s0 = CA + 44100; te.s1 = CA + 44100 * 3; te_name_open(); te.msg = 0; te.nabc = 7; te_name_cursor(-2);
        frame("REC: save as a sample, the name (blue letter, push inserts, green cursor, Shift + green deletes)");
        return 0;
    }
    /* open: no clip under the head -> refused; the clip -> its range */
    assert(te_open(1, CA - 2 * 44100 - 5) == 1);                /* no clip within 2 s */
    assert(!te_open(1, CA - 5) && te.a0 == CA); te_close();      /* in a gap: the nearest clip */
    assert(!te_open(1, CA + 100) && te.a0 == CA && te.a1 == CB && te.job == TE_J_SCAN);
    run();
    assert(te.pk_done == CB - CA && te.non >= 14 && te.non <= 16);
    for (int i = 0; i < te.non; i++) { int d = (te.on[i] - CA) % 22050; assert(d < 600 || d > 22050 - TE_PK || te.on[i] >= CA + 5 * 44100); }
    assert(te_next_peak(CA, 1) == te.on[0] || te.on[0] <= CA);
    assert(te_next_peak(te.on[3], -1) == te.on[2]);
    /* the peak table matches the audio */
    for (int i = 0; i < te.npk; i++) {
        int m = 0; for (int k = 0; k < TE_PK && CA + i * TE_PK + k < CB; k++) { int v = abs(tape[1][CA + i * TE_PK + k]); if (v > m) m = v; }
        assert(te.pk[i] == (m > 32767 ? 32767 : m));
    }
    memcpy(ref, tape[1], sizeof ref);
    /* audio tools + undo: bit-exact, nothing outside the selection changes */
    /* curves: log above linear above power in the middle, all 0 at the start of a fade in */
    assert(fade_gain(CA, CA, CA + 1000, 0, 2, 100) == 0 && fade_gain(CA + 500, CA, CA + 1000, 0, 2, 100) > fade_gain(CA + 500, CA, CA + 1000, 0, 0, 100)
           && fade_gain(CA + 500, CA, CA + 1000, 0, 0, 100) > fade_gain(CA + 500, CA, CA + 1000, 0, 1, 100));
    static const int jobs[] = { TE_J_ZERO, TE_J_GAIN, TE_J_NORM, TE_J_FADE, TE_J_REV, TE_J_DC };
    for (int j = 0; j < 6; j++) {
        te.s0 = CA + 30001; te.s1 = CA + 30001 + 70003; te.gain_db2 = -12; te.fd_shape = 2; te.fd_curve = 1; te.fd_pct = 50;
        assert(te_tool(jobs[j])); run();
        assert(te.undo == TE_U_AUDIO && tape[1][CA - 1] == 1234 && tape[1][CB] == 4321);
        assert(!memcmp(tape[1], ref, (CA + 30001) * 2) && !memcmp(tape[1] + CA + 100004, ref + CA + 100004, (LEN - CA - 100004) * 2));
        if (jobs[j] == TE_J_ZERO) for (int s = te.s0; s < te.s1; s++) assert(tape[1][s] == 0);
        if (jobs[j] == TE_J_REV) for (int s = te.s0; s < te.s1; s++) assert(tape[1][s] == ref[te.s0 + te.s1 - 1 - s]);
        if (jobs[j] == TE_J_NORM) { int m = 0; for (int s = te.s0; s < te.s1; s++) if (abs(tape[1][s]) > m) m = abs(tape[1][s]); assert(m >= 32700); }
        if (jobs[j] == TE_J_GAIN) for (int s = te.s0; s < te.s1; s += 97) assert(abs(tape[1][s] - ref[s] / 2) <= 1 + abs(ref[s]) / 200);
        if (jobs[j] == TE_J_FADE) assert(tape[1][te.s0] == 0 && tape[1][te.s1 - 1] == 0);
        for (int i = 0; i < te.npk; i++) {                         /* peaks follow the edit */
            int m = 0; for (int k = 0; k < TE_PK && CA + i * TE_PK + k < CB; k++) { int v = abs(tape[1][CA + i * TE_PK + k]); if (v > m) m = v; }
            assert(te.pk[i] == m);
        }
        assert(te_undo_do()); run();
        assert(!memcmp(tape[1], ref, sizeof ref) && te.undo == TE_U_NONE);
    }
    /* whole clip without a selection */
    te.s0 = te.s1 = 0; assert(te_tool(TE_J_ZERO)); run();
    for (int s = CA; s < CB; s++) assert(tape[1][s] == 0);
    te_undo_do(); run(); assert(!memcmp(tape[1], ref, sizeof ref));
    /* cut leaves silence: two clips; trim; undo restores the rows */
    te.s0 = CA + 50000; te.s1 = CA + 90000; assert(te_cut());
    assert(nclips[1] == 2 && !te_covered(CA + 60000) && te_covered(CA + 49999) && te_covered(CA + 90000));
    assert(te_undo_do() && nclips[1] == 1 && clips[1][0].a == CA && clips[1][0].b == CB);
    te.s0 = CA + 50000; te.s1 = CA + 90000; assert(te_trim());
    assert(nclips[1] == 1 && clips[1][0].a == CA + 50000 && clips[1][0].b == CA + 90000);
    te_undo_do(); assert(nclips[1] == 1 && clips[1][0].a == CA && clips[1][0].b == CB);
    /* playback: from the selection start to its end, then back */
    te.s0 = CA + 1000; te.s1 = CA + 1000 + 64 * 10 + 7; te.head = te.s0;
    for (int k = 0; k < 20; k++) te_service();                     /* blocks around the head */
    te_play_key(); assert(te.play == 1 && te.play_from == te.s0);
    int16_t l[64], r[64]; int blocks = 0;
    while (te.play == 1 && blocks < 100) { te_block(l, r); if (blocks == 0) assert(l[0] == ref[CA + 1000] && l[5] == ref[CA + 1005]); blocks++; te_service(); }
    assert(blocks == 11 && te.head == te.s0);
    te_play_key(); te_block(l, r); te_play_key(); assert(te.play == 2); te_stop_key(); assert(te.play == 0 && te.head == te.s0);
    { int32_t s0 = te.s0, s1 = te.s1; te.s0 = te.s1 = 0; te.head = CA + 9999; te_stop_key(); assert(te.head == CA); te.s0 = s0; te.s1 = s1; }
    /* fade mode: playback heard through the fade (in, linear, 100 %: the first block starts at 0) */
    te.mode = TE_M_FADE; te.fd_shape = 0; te.fd_curve = 0; te.fd_pct = 100; te.s0 = CA + 22050; te.s1 = CA + 22050 + 6400; te.head = te.s0;
    for (int k = 0; k < 20; k++) te_service();
    te_play_key(); te_block(l, r);
    assert(l[0] == 0 && abs(l[63]) <= abs(ref[CA + 22050 + 63]) / 50 + 1);
    te_stop_key(); te.mode = TE_M_EDIT;
    /* scrub moves the head and slows down */
    te.head = CA + 100000; te_scrub_turn(1024);
    for (int k = 0; k < 200; k++) te_block(l, r);
    assert(te.scrub == 0 && te.head > CA + 100000 && te.head < CA + 100000 + 44100);
    /* save as a sample: default name, editing, the job writes the selection (gaps silent), a taken name refused */
    te.s0 = CA + 1000; te.s1 = CA + 1000 + 50000; te.mode = TE_M_EDIT;
    assert(te_name_open() && te.mode == TE_M_NAME && !strcmp(te.name, "tape 1") && te.ncur == 6);
    te_name_delete(-1); assert(!strcmp(te.name, "tape ") && te.ncur == 5);
    te.nabc = 0; te_name_letter(-2); assert(TE_ABC[te.nabc] == ' ');
    te_name_letter(3); assert(TE_ABC[te.nabc] == 'b'); te_name_insert(); assert(!strcmp(te.name, "tape b"));
    te_name_cursor(-10); assert(te.ncur == 0); te_name_delete(1); assert(!strcmp(te.name, "ape b") && te.ncur == 0);
    te_name_cursor(99); assert(te.ncur == 5);
    for (int i = 0; i < 20; i++) te_name_insert();
    assert(te.nlen == TE_NAME_MAX);
    te.nlen = 0; te.name[0] = 0; te.ncur = 0; te_name_insert(); te_name_insert();
    assert(te_name_save()); run();
    assert(sfile_n == 50000 && sfile_len == 50000 && !memcmp(sfile, tape[1] + CA + 1000, 50000 * 2) && te.msg && !strcmp(te.msg, "saved"));
    assert(te_name_open() && !strcmp(te.name, "tape 1"));
    strcpy(te.name, "bb"); te.nlen = 2; assert(!te_name_save() && !strcmp(te.msg, "name taken"));
    te.mode = TE_M_EDIT; te.s0 = CA; te.s1 = CA + TE_SAMPLE_MAX + 1; assert(!te_name_open() && !strcmp(te.msg, "max 6 s"));
    printf("tapeedit: ok\n");
    return 0;
}
