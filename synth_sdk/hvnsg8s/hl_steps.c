/* HEAVEN'S GATES (the LFO, 0.27): STEP mode's data (hl_steps.h) and its store.
 * Copyright (C) 2026 the Heaven's Gates authors. GPL-3.0-or-later with the OP-1 firmware permission (see LICENSE and NOTICE). */
#pragma GCC optimize("no-tree-loop-distribute-patterns")          /* the core exports no memcpy / memset */
#include "hl_steps.h"
#include "hl_store.h"

uint32_t hl_steps_mask(int len) { return len == HG_MAXSTEPS ? 0xFFFFFFFFu : 0xFFFFu; }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

void hl_steps_init(hl_steps *s, uint32_t bits, int len)
{
    (void)len;
    s->len = HG_STEPS;                                            /* (0.29: no two-bar patterns) */
    s->starts = bits & hl_steps_mask(s->len);
    if (!s->starts) s->starts = 1;
    for (int i = 0; i < HG_MAXSTEPS; i++) {
        s->has[i] = 0; s->shape[i] = HG_SQU; s->depth[i] = 100; s->width[i] = 50;
        s->target[i] = HL_T_VOL; s->pol[i] = HL_NEG; s->target2[i] = HL_OFF; s->depth2[i] = 50;
        s->ofs[i] = 100; s->pol2[i] = HL_POS;
    }
    s->orig = HL_ORIG_NONE;
    s->rnd = 0;
    s->ver++;
}
void hl_steps_copy(hl_steps *d, const hl_steps *s)
{
    d->starts = s->starts; d->len = s->len; d->orig = s->orig; d->rnd = s->rnd;
    for (int i = 0; i < HG_MAXSTEPS; i++) {
        d->has[i] = s->has[i]; d->shape[i] = s->shape[i]; d->depth[i] = s->depth[i]; d->width[i] = s->width[i];
        d->target[i] = s->target[i]; d->pol[i] = s->pol[i]; d->target2[i] = s->target2[i]; d->depth2[i] = s->depth2[i];
        d->ofs[i] = s->ofs[i]; d->pol2[i] = s->pol2[i];
    }
    d->ver++;
}

static int on(const hl_steps *s, int i) { return (int)((s->starts >> (i & 31)) & 1u); }
int hl_seg_start(const hl_steps *s, int step)
{
    const int n = s->len;
    for (int k = 0; k < n; k++) { const int i = ((step - k) % n + n) % n; if (on(s, i)) return i; }
    return 0;
}
int hl_seg_next(const hl_steps *s, int start)
{
    const int n = s->len;
    for (int k = 1; k <= n; k++) { const int i = (start + k) % n; if (on(s, i)) return i; }
    return start;
}
int hl_seg_prev(const hl_steps *s, int start)
{
    const int n = s->len;
    for (int k = 1; k <= n; k++) { const int i = ((start - k) % n + n) % n; if (on(s, i)) return i; }
    return start;
}
int hl_seg_len(const hl_steps *s, int start)
{
    const int b = hl_seg_next(s, start);
    return b == start ? s->len : ((b - start) % s->len + s->len) % s->len;
}
int hl_seg_count(const hl_steps *s)
{
    int n = 0;
    for (int i = 0; i < s->len; i++) n += on(s, i);
    return n;
}
static void vals_copy(hl_steps *s, int from, int to)
{
    s->has[to] = s->has[from]; s->shape[to] = s->shape[from]; s->depth[to] = s->depth[from]; s->width[to] = s->width[from];
    s->target[to] = s->target[from]; s->pol[to] = s->pol[from]; s->target2[to] = s->target2[from]; s->depth2[to] = s->depth2[from];
    s->ofs[to] = s->ofs[from]; s->pol2[to] = s->pol2[from];
}
int hl_seg_tie(hl_steps *s, int a, int dir)
{
    const int n = s->len, b = hl_seg_next(s, a), L = hl_seg_len(s, a);
    if (dir > 0) {
        if (L >= n) return 0;                                     /* the whole pattern already */
        const int bl = hl_seg_len(s, b), c = (b + 1) % n;
        s->starts &= ~(1u << b);
        if (bl > 1) { s->starts |= 1u << c; vals_copy(s, b, c); } /* the next segment starts a step later */
        s->has[b] = 0;
    } else {
        if (L <= 1) return 0;
        const int e = ((b - 1) % n + n) % n;                      /* its last step: a segment of its own */
        s->starts |= 1u << e;
        vals_copy(s, a, e);
    }
    s->ver++;
    return 1;
}
int hl_steps_any(const hl_steps *s, int what)
{
    for (int i = 0; i < s->len; i++) if (on(s, i) && (s->has[i] & what)) return 1;
    return 0;
}
void hl_steps_clear(hl_steps *s, int what)
{
    for (int i = 0; i < HG_MAXSTEPS; i++) s->has[i] = (uint16_t)(s->has[i] & ~what);
    s->rnd = (uint16_t)(s->rnd & ~what);
    s->ver++;
}

void hl_steps_rolls(hg_rolls *e, uint8_t *rnd, const hg_set *g, const hg_rolls *r, const hl_steps *s)
{
    const int rs = g->rnd & HG_R_SHAPE, rw = g->rnd & HG_R_WIDTH;
    *rnd = g->rnd;
    if (hl_steps_any(s, HL_S_SHAPE)) *rnd |= HG_R_SHAPE;
    if (hl_steps_any(s, HL_S_WIDTH)) *rnd |= HG_R_WIDTH;
    for (int i = 0; i < HG_MAXSTEPS; i++) {
        const int h = s->has[i];
        e->shape[i] = (uint8_t)((h & HL_S_SHAPE) ? s->shape[i] : (rs ? r->shape[i] % HG_SHAPE_N : g->shape));
        e->width[i] = (int16_t)((h & HL_S_WIDTH) ? ((int32_t)s->width[i] * 32767 + 50) / 100 : (rw ? r->width[i] : g->width));
        e->depth[i] = r->depth[i];
    }
    for (int i = 0; i < HG_PASSES; i++) e->rot[i] = r->rot[i];
}

static int rescale(int v, int r0, int r1) { return (v * r1 + (v < 0 ? -r0 : r0) / 2) / r0; }
void hl_seg_dest(const hl_cfg *c, const hl_steps *s, int which, int a, hl_dest *o, int *own)
{
    hl_dest_get(c, which, o);
    *own = 0;
    if (!s) return;
    const int h = s->has[a & 31];
    const int t1 = (h & HL_S_TARGET) ? s->target[a & 31] : c->target;
    if (!which) {
        if (t1 != c->target) {                                    /* the knobs' depth and offset: the same share */
            const int r0 = hl_range(c->target), r1 = hl_range(t1);
            o->depth = (uint8_t)clampi(rescale(o->depth, r0, r1), 0, r1);
            o->offset = (int8_t)clampi(rescale(o->offset, r0, r1), -r1, r1);
            o->target = (uint8_t)t1;
        }
        if (h & HL_S_DEPTH) { o->depth = (uint8_t)clampi(s->depth[a & 31], 0, hl_range(t1)); *own = 1; }
        if (h & HL_S_POL) o->pol = (uint8_t)(s->pol[a & 31] % HL_POL_N);
        if (h & HL_S_OFS) o->offset = (int8_t)clampi(s->ofs[a & 31] - 100, -hl_range(t1), hl_range(t1));
    } else {
        int t2 = (h & HL_S_TARGET2) ? s->target2[a & 31] : c->d2.target;
        if (t2 == t1 || t2 > HL_OFF) t2 = HL_OFF;                 /* never the segment's destination 1 */
        if (t2 != o->target) {
            if (t2 != HL_OFF && o->target != HL_OFF) o->depth = (uint8_t)clampi(rescale(o->depth, hl_range(o->target), hl_range(t2)), 0, hl_range(t2));
            o->target = (uint8_t)t2;
        }
        if (h & HL_S_DEPTH2) { o->depth = (uint8_t)clampi(s->depth2[a & 31], 0, hl_range(t2)); *own = 1; }
        if (h & HL_S_POL2) o->pol = (uint8_t)(s->pol2[a & 31] % HL_POL_N);
    }
}

/* ---- text: version 3 (0.35), the length (16), the named pattern it came from, the 9 HL_S_* bits a hold made random,
 * the starts, then per start its 9 HL_S_* bits and the values it has. Version 2 (0.29..0.34) had no random bits;
 * version 1 (0.27, 0.28) 7 bits a start and could be 32 steps: both read too ---- */
static const char AL[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz._";
typedef struct { char *o; const char *i; int n, max; uint32_t acc; int nb, bad; } bits_t;
static void put(bits_t *b, unsigned v, int nbits)
{
    for (int k = 0; k < nbits; k++) {
        b->acc |= ((v >> k) & 1u) << b->nb;
        if (++b->nb == 6) { if (b->n < b->max - 1) b->o[b->n++] = AL[b->acc]; else b->bad = 1; b->acc = 0; b->nb = 0; }
    }
}
static int val(char ch)
{
    for (int k = 0; k < 64; k++) if (AL[k] == ch) return k;
    return -1;
}
static unsigned get(bits_t *b, int nbits)
{
    unsigned v = 0;
    for (int k = 0; k < nbits; k++) {
        if (!b->nb) {
            const int x = *b->i ? val(*b->i) : -1;
            if (x < 0) { b->bad = 1; return v; }
            b->i++; b->acc = (uint32_t)x; b->nb = 6;
        }
        v |= (b->acc & 1u) << k; b->acc >>= 1; b->nb--;
    }
    return v;
}
#define NFIELD 9
static const int8_t FIELD_BITS[NFIELD] = { 3, 7, 7, 4, 2, 4, 7, 8, 2 };   /* shape depth width target pol target2 depth2 ofs pol2 */
static uint8_t *field(hl_steps *s, int f)                         /* the HL_S_* value f's table (1 << f) */
{
    return f == 0 ? s->shape : f == 1 ? s->depth : f == 2 ? s->width : f == 3 ? s->target : f == 4 ? s->pol : f == 5 ? s->target2
         : f == 6 ? s->depth2 : f == 7 ? s->ofs : s->pol2;
}
static const uint8_t FIELD_MAX[NFIELD] = { HG_SHAPE_N - 1, 100, 100, HL_T_N - 1, HL_POL_N - 1, HL_OFF, 100, 200, HL_POL_N - 1 };
int hl_steps_encode(const hl_steps *s, char *out, int n)
{
    bits_t b = { out, 0, 0, n, 0, 0, 0 };
    put(&b, 3, 4);
    put(&b, 0, 1);                                                /* 16 steps */
    put(&b, s->orig < HL_PAT_CODES ? s->orig : 63u, 6);
    put(&b, (unsigned)(s->rnd & HL_S_ALL), NFIELD);
    for (int i = 0; i < s->len; i++) put(&b, (unsigned)on(s, i), 1);
    for (int i = 0; i < s->len; i++) {
        if (!on(s, i)) continue;
        const int h = s->has[i] & HL_S_ALL;
        put(&b, (unsigned)h, NFIELD);
        for (int f = 0; f < NFIELD; f++) if (h & (1 << f)) put(&b, field((hl_steps *)s, f)[i], FIELD_BITS[f]);
    }
    if (b.nb) put(&b, 0, 6 - b.nb);
    out[b.n < n ? b.n : n - 1] = 0;
    return b.bad ? -1 : b.n;
}
int hl_steps_decode(hl_steps *s, const char *in)
{
    bits_t b = { 0, in, 0, 0, 0, 0, 0 };
    const int ver = (int)get(&b, 4);
    if (b.bad || ver < 1 || ver > 3) return 0;
    const int nf = ver == 1 ? 7 : NFIELD;                         /* 0.27 / 0.28: 7 values a start */
    const int len = get(&b, 1) ? HG_MAXSTEPS : HG_STEPS;          /* (32: a 0.27 set; it keeps its first bar) */
    const int orig = (int)get(&b, 6);
    const int rnd = ver >= 3 ? (int)get(&b, NFIELD) : 0;
    uint32_t st = 0;
    for (int i = 0; i < len; i++) st |= (uint32_t)get(&b, 1) << i;
    if (b.bad || !st) return 0;
    hl_steps_init(s, st, HG_STEPS);
    s->orig = (uint8_t)(orig < HL_PAT_CODES ? orig : HL_ORIG_NONE);
    s->rnd = (uint16_t)(rnd & HL_S_ALL);
    for (int i = 0; i < len; i++) {
        if (!((st >> i) & 1)) continue;
        const int h = (int)get(&b, nf), keep = i < HG_STEPS && on(s, i);
        for (int f = 0; f < nf; f++)
            if (h & (1 << f)) {
                const int v = clampi((int)get(&b, FIELD_BITS[f]), 0, FIELD_MAX[f]);
                if (keep) field(s, f)[i] = (uint8_t)v;
            }
        if (b.bad) return 0;
        if (keep) s->has[i] = (uint16_t)h;
    }
    s->ver++;
    return 1;
}

/* ======== the store (0.30, Tim): a set for each of PATTERN's places, shared by every sound ======== */
static hl_steps slot[HL_NPLACE], blank;
static volatile uint8_t own[HL_NPLACE], dirty[HL_NPLACE];
static volatile uint8_t loaded;
static volatile uint32_t touched;                                 /* clk.calls of the last edit */
static const hl_store_io *io;

void hl_store_init(const hl_store_io *x) { io = x; }
static int okp(int p) { return p >= 0 && p < HL_NPLACE; }
const hl_steps *hl_store_blank(void)
{
    if (!blank.starts) hl_steps_init(&blank, 0xFFFFu, HG_STEPS);
    return &blank;
}
int hl_store_custom(int p) { return okp(p) && own[p]; }
const hl_steps *hl_store_get(int p)
{
    if (!okp(p)) return 0;
    if (own[p]) return &slot[p];
    return p >= HL_NPAT ? hl_store_blank() : 0;
}
hl_steps *hl_store_edit(int p)
{
    if (!okp(p) || !loaded) return 0;
    if (!own[p]) {                                                /* the first edit: the pattern as it was */
        const unsigned c = hl_code_of(p);
        hl_steps_init(&slot[p], p < HL_NPAT ? hg_pat_bits((int)c) : 0xFFFFu, HG_STEPS);
        slot[p].orig = (uint8_t)(p < HL_NPAT ? c : HL_ORIG_NONE);
        own[p] = 1;                                               /* published last: the audio side may look */
    }
    dirty[p] = 1;
    return &slot[p];
}
void hl_store_touch(int p, uint32_t now) { if (okp(p)) dirty[p] = 1; touched = now; }
void hl_store_reset(int p, uint32_t now)
{
    if (!okp(p) || !loaded) return;
    own[p] = 0;
    dirty[p] = 1;
    touched = now;
}
/* op1rsettings ("hvnsg8s.p<n>", n = 1..40; main loop only): a place's text, "-" for none */
static void key(char *k, int p)
{
    const int v = p + 1;
    int n = 0;
    k[n++] = 'p';
    if (v >= 10) k[n++] = (char)('0' + v / 10);
    k[n++] = (char)('0' + v % 10);
    k[n] = 0;
}
static void save(int p)
{
    char t[160], k[4];
    key(k, p);
    if (!own[p]) { io->set("hvnsg8s", k, "-"); return; }          /* (not a letter: never read as a set) */
    if (hl_steps_encode(&slot[p], t, sizeof t) < 0) return;
    io->set("hvnsg8s", k, t);
}
void hl_store_boot(void)                                          /* main loop, once */
{
    if (!io || loaded) return;
    char t[160], k[4];
    for (int p = 0; p < HL_NPLACE; p++) {
        key(k, p);
        if (io->get("hvnsg8s", k, t, sizeof t) > 0 && hl_steps_decode(&slot[p], t)) {
            slot[p].orig = (uint8_t)(p < HL_NPAT ? hl_code_of(p) : HL_ORIG_NONE);
            own[p] = 1;
        }
    }
    loaded = 1;
}
void hl_store_service(uint32_t now)                               /* main loop, every pass */
{
    if (!io) return;
    if (!loaded) hl_store_boot();
    if (now - touched < 345u) return;                             /* half a second after the last edit */
    for (int p = 0; p < HL_NPLACE; p++)
        if (dirty[p]) { dirty[p] = 0; save(p); }                  /* (cleared first: an edit meanwhile sets it again) */
}
#ifdef OP1_HOST
void hl_store_clear(void)
{
    for (int p = 0; p < HL_NPLACE; p++) { own[p] = 0; dirty[p] = 0; }
    loaded = 0; touched = 0; blank.starts = 0;
}
void hl_store_put(int p, const hl_steps *s)                       /* the preview: a place's steps as if edited */
{
    if (!okp(p)) return;
    hl_steps_copy(&slot[p], s);
    own[p] = 1;
}
#endif
