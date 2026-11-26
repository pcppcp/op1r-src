/* Host test of the free tape machine (tape/tm.c, docs/82): synthetic tape (track t, sample n = (t + 1) * 4000 +
 * (n & 1023)), R246's transport faked; checks 1x playback against the data, 2x, and a track looping half the global
 * loop on its own. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
uint8_t host_tm_xport[0x80]; int32_t host_tm_loop[2]; uint8_t host_tm_loopon;
int16_t host_tm_out[2][64];
void *host_tm_malloc(unsigned n) { return malloc(n); }
static int16_t val(int t, int32_t n) { return (int16_t)((t + 1) * 4000 + (n & 1023)); }
int host_tm_read(int t, int c, int16_t *dst) { for (int k = 0; k < 0x8000; k++) dst[k] = val(t, c * 0x8000 + k); return 1; }
#include "../tape/tm.c"

#define SET32(o, v) (*(int32_t *)(host_tm_xport + (o)) = (v))
#define GL(t) (tm_g[t])
#define GR(t) (tm_g[4 + (t)])

static void run(int32_t start, int blocks, int pos_step)          /* pos_step: transport samples per block */
{
    for (int b = 0; b < blocks; b++) {
        SET32(0x14, (start + b * pos_step) << 6);
        tm_block();
        while (tm_service()) {}
    }
}

int main(void)
{
    tm_on = 1;
    SET32(0x00, 2); SET32(0x08, 0x08000000);
    for (int k = 0; k < 8; k++) tm_g[k] = 0;
    GL(0) = 0x7FFF; GR(0) = 0x7FFF;
    tm_service();                                                 /* allocates */
    run(100000, 8, 64);                                           /* 1x, track 1: warms the cache */
    SET32(0x14, (100000 + 8 * 64) << 6); tm_block();
    /* the head is at 100000 + 9 * 64 - 64 after resync + 9 blocks; compare against the data around it */
    int32_t h = (int32_t)(head[0] >> 32) - 64;
    for (int i = 0; i < 64; i++) { int e = val(0, h + i) * 0x7FFF >> 15; assert(abs(host_tm_out[0][i] - e) <= 1); }
    /* 2x: track 2 alone */
    GL(0) = GR(0) = 0; GL(1) = GR(1) = 0x7FFF; tm_tr[1].speed = 0x20000;
    run(200000, 8, 64);                                           /* a locate: resync */
    SET32(0x14, (200000 + 8 * 64) << 6); tm_block();
    h = (int32_t)(head[1] >> 32) - 128;
    for (int i = 0; i < 64; i++) { int e = val(1, h + 2 * i) * 0x7FFF >> 15; assert(abs(host_tm_out[0][i] - e) <= 1); }
    /* track 3 loops its own [2048, 6144) while the transport loops [0, 8192) */
    GL(1) = GR(1) = 0; GL(2) = GR(2) = 0x7FFF; tm_tr[1].speed = 0x10000;
    host_tm_loop[0] = 0; host_tm_loop[1] = 8192; host_tm_loopon = 1; tm_tr[2].lin = 2048; tm_tr[2].lout = 6144; tm_tr[2].lon = 1;
    for (int b = 0; b < 300; b++) {                               /* the transport loops too (wraps are no locate) */
        SET32(0x14, ((b * 64) % 8192) << 6);
        tm_block(); while (tm_service()) {}
        const int32_t n = (int32_t)(head[2] >> 32);
        assert(n >= 2048 && n < 6144);
    }
    /* a recording (mode 1) in between: the next play reloads what we hold (stale chunks) */
    host_tm_loopon = 0; tm_tr[2].lon = 0;
    run(300000, 4, 64);
    const uint32_t before = tm_loads;
    SET32(0x00, 1); tm_block(); SET32(0x00, 2);
    run(300000 + 5 * 64, 2, 64);
    assert(tm_loads > before);
    /* 1/2x on a straight ramp: the Hermite interpolation hits the midpoints exactly (no dulling of a line) */
    host_tm_loopon = 0; tm_tr[2].lon = 0; tm_tr[2].speed = 0x8000;
    run(400000, 6, 32);
    SET32(0x14, (400000 + 6 * 32) << 6); tm_block();
    h = (int32_t)(head[2] >> 32) - 32;
    for (int i = 2; i < 62; i++) {
        const int32_t n = h + i / 2, e0 = val(2, n), e1 = val(2, n + 1);
        if ((n & 1023) > 1020 || (n & 1023) < 2) continue;              /* the synthetic ramp wraps every 1024 */
        const int e = ((i & 1) ? (e0 + e1) / 2 : e0) * 0x7FFF >> 15;
        assert(abs(host_tm_out[0][i] - e) <= 2);
    }
    /* Shift + STOP on a track: its head stands and it is silent while the transport and the others run on;
     * Shift + PLAY: it goes on from where it stopped */
    tm_tr[2].speed = 0x10000; tm_tr[2].lon = 0;
    run(500000, 4, 64);
    tm_tr[2].stop = 1;
    const int64_t hs = head[2], h1 = head[1];
    run(500000 + 4 * 64, 8, 64);
    assert(head[2] == hs && head[1] != h1);
    for (int i = 0; i < 64; i++) assert(host_tm_out[0][i] == 0 && tm_v[2][i] == 0);   /* only track 3 has gain here */
    tm_tr[2].stop = 0;
    run(500000 + 12 * 64, 2, 64);
    assert(head[2] == hs + ((int64_t)2 * 64 << 32));
    /* Shift + > on a looping track: the next loop range is scheduled and taken at the wrap, the head at the same
     * place in it (stock tape's loop move) */
    tm_tr[2].lin = 2048; tm_tr[2].lout = 6144; tm_tr[2].lon = 1;
    run(600000, 3, 64);                                                  /* the transport runs on (no resync) */
    tm_set_head(2, 6144 - 100); tm_tr[2].lsh = 4096;
    run(600000 + 3 * 64, 1, 64);
    assert(tm_tr[2].lsh == 4096 && tm_tr[2].lin == 2048 && head[2] >> 32 == 6144 - 36);   /* no wrap yet */
    run(600000 + 4 * 64, 1, 64);
    assert(tm_tr[2].lsh == 0 && tm_tr[2].lin == 6144 && tm_tr[2].lout == 10240);
    assert(head[2] >> 32 == 6144 + 28);                                  /* 6108 + 64 wrapped, then moved by 4096 */
    run(600000 + 5 * 64, 70, 64);
    assert(head[2] >> 32 >= 6144 && head[2] >> 32 < 10240);              /* it loops in the new range */
    /* PLAY with a range scheduled: the move at once, the head at the same place in the new range */
    run(600000 + 75 * 64, 1, 64);
    {   const int64_t hp = head[2] >> 32; const int32_t lin0 = tm_tr[2].lin;
        tm_tr[2].lsh = -4096; tm_ljump[2] = 1;
        run(600000 + 76 * 64, 1, 64);
        assert(tm_tr[2].lsh == 0 && tm_tr[2].lin == lin0 - 4096 && tm_ljump[2] == 0);
        const int64_t hn = head[2] >> 32;
        assert(hn == hp + 64 - 4096 || hn == hp + 64 - 4096 - 4096);   /* (or it wrapped in this block) */
    }
    tm_tr[2].lon = 0;
    printf("tm ok (loads %u, misses %u)\n", tm_loads, tm_miss);
    return 0;
}
