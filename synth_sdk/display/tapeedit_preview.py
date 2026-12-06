#!/usr/bin/env python3
"""Host preview of the proposed tape clip editor (tape + scissors; docs/93): the sample editor's layout (sampedit.c)
on a tape clip, plus the track / clip position line and the red scrub head. Mock only (no firmware code yet).
Stock font on the device, Iosevka here (harness/iosevka.py). -> display/tapeedit_preview.png"""
import math, os, random, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(HERE, '..', 'harness'))
import cairocffi as cairo
import iosevka

S = 3
BLUE, GREEN, WHITE, RED, GREY = (0x4D, 0x9E, 0xFF), (0x00, 0xED, 0x95), (255, 255, 255), (0xFF, 0x3A, 0x5D), (0x6F, 0x71, 0x73)
LILAC = (0xAE, 0xB1, 0xDC)
X0, X1, YT, YB, YM = 10, 310, 26, 104, 65            # waveform box (units)

random.seed(3)
SR = 44100
N = int(SR * 7.45)                                    # a 7.45 s clip: a drum loop with a vocal-ish tail
env = [0.0] * N
def hit(t, a, dec):
    s = int(t * SR)
    for i in range(min(int(dec * 6), N - s)): env[s + i] = max(env[s + i], a * math.exp(-i / dec))
for b in range(14):
    hit(b * 0.5, 0.9, 2500); hit(b * 0.5 + 0.25, 0.45, 1200)
for i in range(int(5.2 * SR), N): env[i] = max(env[i], 0.35 * (1 - (i - 5.2 * SR) / (N - 5.2 * SR)))
peaks = []                                            # 300 columns of the whole clip
for c in range(300):
    a, b = c * N // 300, (c + 1) * N // 300
    peaks.append(max(env[a:b]) * (0.85 + 0.15 * random.random()))

def line(ctx, x0, y0, x1, y1, w, c):
    ctx.set_source_rgb(*(v / 255 for v in c)); ctx.set_line_width(w); ctx.set_line_cap(cairo.LINE_CAP_BUTT)
    ctx.move_to(x0, y0); ctx.line_to(x1, y1); ctx.stroke()

def text(ctx, x, y, s, c, em=9, align=0):
    s = s.lower()                                     # stock font: lower case only (the preview shows it upper as the renderers do)
    s = s.upper()
    if align == 1: x -= iosevka.width(s, em) / 2
    if align == 2: x -= iosevka.width(s, em)
    ctx.set_source_rgb(*(v / 255 for v in c)); ctx.move_to(x, y + em); iosevka.show(ctx, s, em)

def tsec(t): return '%d:%05.2f' % (int(t) // 60, t % 60)

def frame(ctx, sel=(0.0, 1.0), view=(0.0, 1.0), head=0.3, keys=('trim', 'cut', 'norm', 'fade'), fade=None,
          info=None, cut_gap=False):
    v0, v1 = view
    def X(f): return X0 + (f - v0) / (v1 - v0) * (X1 - X0)
    # top line: track, clip position on the tape, length of the selection
    text(ctx, X0, 4, 't2', WHITE)
    text(ctx, X0 + 22, 4, '%s - %s' % (tsec(12.40 + sel[0] * 7.45), tsec(12.40 + sel[1] * 7.45)), LILAC)
    text(ctx, X1, 4, '%.2f s' % ((sel[1] - sel[0]) * 7.45), WHITE, align=2)
    if info: text(ctx, 160, 4, info, RED, align=1)
    # waveform: selection white, rest grey; fade preview scales the selection
    for c in range(X0, X1):
        f = v0 + (c + 0.5 - X0) / (X1 - X0) * (v1 - v0)
        if not 0 <= f < 1: continue
        p = peaks[min(299, int(f * 300))]
        insel = sel[0] <= f <= sel[1]
        if cut_gap and insel: continue
        if fade and insel:
            u = (f - sel[0]) / max(1e-9, sel[1] - sel[0])
            g = {'in': u, 'out': 1 - u, 'both': min(1, 2 * min(u, 1 - u) / 0.6)}[fade]
            p *= g
        h = max(0.5, p * (YB - YT) / 2)
        line(ctx, c + 0.5, YM - h, c + 0.5, YM + h, 1, WHITE if insel else GREY)
    line(ctx, X0, YM, X1, YM, 0.6, GREY)
    if fade:                                          # the gain curve over the selection
        pts = []
        for i in range(41):
            u = i / 40; g = {'in': u, 'out': 1 - u, 'both': min(1, 2 * min(u, 1 - u) / 0.6)}[fade]
            pts.append((X(sel[0] + u * (sel[1] - sel[0])), YB - g * (YB - YT)))
        for a, b in zip(pts, pts[1:]): line(ctx, a[0], a[1], b[0], b[1], 1, RED)
    # markers: start blue, end green (flags as the sample editor's)
    for f, c, d in ((sel[0], BLUE, 1), (sel[1], GREEN, -1)):
        x = X(f)
        if X0 <= x <= X1:
            line(ctx, x, YT - 6, x, YB + 2, 1.2, c); line(ctx, x, YT - 5.5, x + 4 * d, YT - 5.5, 1.2, c)
    # scrub head: red
    x = X(head)
    if X0 <= x <= X1:
        line(ctx, x, YT - 2, x, YB + 2, 1.2, RED)
        line(ctx, x - 2.5, YB + 4.5, x + 2.5, YB + 4.5, 1.2, RED); line(ctx, x, YB + 3, x, YB + 6, 1.2, RED)
    # overview strip: the whole clip, the view in white, the head red
    line(ctx, X0, 116, X1, 116, 1, GREY)
    line(ctx, X0 + v0 * (X1 - X0), 116, X0 + v1 * (X1 - X0), 116, 1.6, WHITE)
    hx = X0 + head * (X1 - X0); line(ctx, hx, 113, hx, 119, 1, RED)
    # key labels above T1..T4
    for i, k in enumerate(keys): text(ctx, 40 + i * 80, 128, k, WHITE, align=1)

def main(out=None):
    frames = [
        ('opened (tape stopped): whole clip, head = tape head', dict(sel=(0.0, 1.0), head=0.31)),
        ('blue / green: selection, red: scrub (heard)', dict(sel=(0.36, 0.61), head=0.47)),
        ('white: zoom on the last moved marker', dict(sel=(0.36, 0.61), view=(0.30, 0.68), head=0.47)),
        ('Shift held: alternate tools', dict(sel=(0.36, 0.61), head=0.47, keys=('zero', 'rev', 'gain', 'dc'))),
        ('T4 fade: in / out / both, blue = length', dict(sel=(0.70, 1.0), head=0.70, fade='out',
                                                       keys=('ok', 'out', 'linear', 'cancel'))),
        ('T2 cut: the rest of the clip closes up', dict(sel=(0.36, 0.36), head=0.36, info='cut 1.86 s')),
    ]
    W, H, pad, lab = 320 * S, 160 * S, 12, 22
    cols = 2; rows = (len(frames) + 1) // 2
    surf = cairo.ImageSurface(cairo.FORMAT_RGB24, cols * (W + pad) + pad, rows * (H + pad + lab) + pad)
    ctx = cairo.Context(surf); ctx.set_source_rgb(0.25, 0.25, 0.27); ctx.paint()
    for n, (label, kw) in enumerate(frames):
        x0, y0 = pad + (n % cols) * (W + pad), pad + (n // cols) * (H + pad + lab)
        ctx.save(); ctx.translate(x0, y0); ctx.set_source_rgb(1, 1, 1); ctx.move_to(0, 15); iosevka.show(ctx, label, 14); ctx.restore()
        ctx.save(); ctx.translate(x0, y0 + lab); ctx.rectangle(0, 0, W, H); ctx.clip()
        ctx.set_source_rgb(0, 0, 0); ctx.paint(); ctx.scale(S, S); frame(ctx, **kw); ctx.restore()
    out = out or os.path.join(HERE, 'tapeedit_preview.png')
    surf.write_to_png(out); print('->', out)

if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else None)
