#!/usr/bin/env python3
"""Design preview of the scene popup (docs/95), for approval: Shift + M1 on the tape screen opens it over the tape.
Blue = the crossfader between scene A (left, green) and scene B (right, white); green / white turn pick the scenes
(1..16), a press stores the current mixer + master FX into that scene. Under the fader: what moves, one short bar per
value (4 volumes, 4 pans, 4 aux sends, 8 master FX words) from A's value to B's, the current point white.
Text in Iosevka (harness/iosevka.py; on the device the stock font), butt line caps. Only the popup is drawn (the
tape screen behind it is TE's art: not in previews).
    python3 display/scenes_preview.py [OUT.png]"""
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'harness'))
import cairocffi as cairo, iosevka

BLUE, GREEN, WHITE, RED, GREY = (0x4D, 0x9E, 0xFF), (0x00, 0xED, 0x95), (255, 255, 255), (0xFF, 0x3A, 0x5D), (0x6F, 0x71, 0x73)
LILAC, DIM, FRAME = (0xAE, 0xB1, 0xDC), (0x40, 0x42, 0x44), (0xB0, 0xB0, 0xBC)
def rgb(c): return tuple(v / 255 for v in c)
def line(ctx, x1, y1, x2, y2, c, w=1.5):
    ctx.set_source_rgb(*rgb(c)); ctx.set_line_width(w); ctx.set_line_cap(cairo.LINE_CAP_BUTT)
    ctx.move_to(x1, y1); ctx.line_to(x2, y2); ctx.stroke()
def text(ctx, s, x, y, size, c, align='left'):
    em = size * 0.78; w = iosevka.width(s, em)
    if align == 'right': x -= w
    elif align == 'center': x -= w / 2
    ctx.set_source_rgb(*rgb(c)); ctx.move_to(x, y); iosevka.show(ctx, s, em); ctx.fill()

# per value: A and B (0..1 of its range); groups: vol 4, pan 4, send 4, master FX 8
A = [.9, .8, .6, .9, .5, .3, .5, .7, .0, .2, .0, .1, .2, .5, .3, .9, .4, .4, .6, .2]
B = [.6, .9, .2, .9, .5, .7, .5, .3, .8, .6, .9, .4, .9, .3, .8, .2, .4, .7, .1, .8]
GROUPS = [('VOL', 0, 4), ('PAN', 4, 4), ('SEND', 8, 4), ('FX', 12, 8)]

def popup(ctx, f, sa, sb, stored=None, held_shift=False):
    X0, X1, Y0, Y1 = 22, 298, 18, 134
    ctx.set_source_rgb(0, 0, 0); ctx.rectangle(X0, Y0, X1 - X0, Y1 - Y0); ctx.fill()
    for a, b, c, d in ((X0, Y0, X1, Y0), (X0, Y1, X1, Y1), (X0, Y0, X0, Y1), (X1, Y0, X1, Y1)): line(ctx, a, b, c, d, FRAME, 1)
    text(ctx, 'SCENES', X0 + 10, Y0 + 15, 13, LILAC)
    text(ctx, 'A', X0 + 10, Y0 + 43, 18, GREEN); text(ctx, f'{sa:02d}', X0 + 26, Y0 + 43, 18, GREEN)
    text(ctx, f'{sb:02d}', X1 - 26, Y0 + 43, 18, WHITE, 'right'); text(ctx, 'B', X1 - 10, Y0 + 43, 18, WHITE, 'right')
    if stored: text(ctx, stored, (X0 + X1) / 2, Y0 + 15, 13, GREEN if stored.endswith('A') else WHITE, 'center')
    # the fader
    fx0, fx1, fy = X0 + 62, X1 - 62, Y0 + 36
    line(ctx, fx0, fy, fx1, fy, GREY, 1.5)
    for k in range(0, 9): line(ctx, fx0 + (fx1 - fx0) * k / 8, fy - 2, fx0 + (fx1 - fx0) * k / 8, fy + 2, DIM, 1)
    x = fx0 + (fx1 - fx0) * f
    line(ctx, fx0, fy, x, fy, BLUE, 3)
    line(ctx, x, fy - 8, x, fy + 8, BLUE, 3)
    text(ctx, f'{round(f * 100)}', x, fy + 22, 11, BLUE, 'center')
    # what moves: per value a short vertical range A..B, the current point
    gx, gy0, gy1 = X0 + 14, Y0 + 70, Y1 - 18
    for name, i0, n in GROUPS:
        text(ctx, name, gx, Y1 - 5, 9, GREY)
        for j in range(n):
            a, b = A[i0 + j], B[i0 + j]; xx = gx + 3 + j * 7
            ya, yb = gy1 - (gy1 - gy0) * a, gy1 - (gy1 - gy0) * b
            line(ctx, xx, gy0, xx, gy1, DIM, 1)
            if abs(a - b) > .02: line(ctx, xx, ya, xx, yb, GREY, 2.5)
            v = a + (b - a) * f; yv = gy1 - (gy1 - gy0) * v
            line(ctx, xx - 2.5, yv, xx + 2.5, yv, WHITE, 2)
        gx += 3 + n * 7 + 18

def main(out):
    S = 3; W, H = 320 * S, 160 * S; pad, lab = 12, 22
    frames = [('Shift + M1 on the tape screen: the popup, fader at A (0)', dict(f=0.0, sa=3, sb=11)),
              ('blue turned: halfway, every value between A and B', dict(f=0.5, sa=3, sb=11)),
              ('blue at B (100)', dict(f=1.0, sa=3, sb=11)),
              ('green press: the current mix stored into scene A', dict(f=0.25, sa=3, sb=11, stored='STORED IN A'))]
    surf = cairo.ImageSurface(cairo.FORMAT_RGB24, 2 * (W + pad) + pad, 2 * (H + pad + lab) + pad)
    ctx = cairo.Context(surf); ctx.set_source_rgb(0.25, 0.25, 0.27); ctx.paint()
    for n, (label, kw) in enumerate(frames):
        x0, y0 = pad + (n % 2) * (W + pad), pad + (n // 2) * (H + pad + lab)
        ctx.save(); ctx.set_source_rgb(1, 1, 1); ctx.move_to(x0, y0 + 15); iosevka.show(ctx, label, 14); ctx.fill(); ctx.restore()
        ctx.save(); ctx.translate(x0, y0 + lab); ctx.rectangle(0, 0, W, H); ctx.clip()
        ctx.set_source_rgb(0.05, 0.05, 0.06); ctx.paint(); ctx.scale(S, S); popup(ctx, **kw); ctx.restore()
    surf.write_to_png(out); print('->', out)

if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, 'scenes_preview.png'))
