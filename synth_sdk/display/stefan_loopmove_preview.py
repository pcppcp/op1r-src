#!/usr/bin/env python3
"""Preview: STEFAN's scheduled loop move (Shift + < / >, docs/82). The active track's loop in green; the range it
moves to at the next wrap drawn the same way in grey (#6F7173), as stock tape shows a scheduled loop.
    python3 display/stefan_loopmove_preview.py [OUT.png]"""
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import tapemachine_preview2 as tp
from tapemachine_preview2 import cairo, line, text, GREEN, GREY, WHITE, BLUE, DIM

def markers(ctx, X, x0, x1, y, h, a, b, c):
    """loop in: tick + open circle; out: tick + filled circle; the range bar above (as the device's lane, big)"""
    for v, filled in ((a, False), (b, True)):
        xv = X(v)
        if not x0 <= xv <= x1: continue
        line(ctx, xv, y - h, xv, y + h, c, 2)
        cy = y - h - 3
        ctx.set_source_rgb(*(q / 255 for q in c)); ctx.set_line_width(0.75)
        ctx.arc(xv, cy, 2, 0, 6.2832)
        ctx.fill() if filled else ctx.stroke()
    xa, xb = max(x0, X(a)), min(x1, X(b))
    if xb > x0 and xa < x1: line(ctx, xa, y - h, xb, y - h, c, 2)

def scene(ctx, head, loop, shift, label):
    x0, x1, y, win, thick = 10, 310, 68, 8, 9
    cx = (x0 + x1) / 2
    X = lambda t: cx + (t - head) / win * (x1 - x0) / 2
    line(ctx, x0, y, x1, y, DIM, 1)
    for a, b in [(0.5, 6.0), (6.5, 14.5)]:
        line(ctx, max(x0, X(a)), y, min(x1, X(b)), y, BLUE, thick)
    h = thick / 2 + 3
    if shift: markers(ctx, X, x0, x1, y, h, loop[0] + shift, loop[1] + shift, GREY)   # under the current loop
    markers(ctx, X, x0, x1, y, h, loop[0], loop[1], GREEN)
    line(ctx, cx, 48, cx, 88, WHITE, 1.5)                                              # the head
    text(ctx, label, 10, 120, 9, WHITE)

def main(out=None):
    S, W, H, pad = 3, 320, 160, 12
    scenes = [(4.6, (3.0, 6.0), 0, 'LOOP 3..6 S'), (4.6, (3.0, 6.0), 3.0, 'SHIFT + >: NEXT 6..9 S (GREY)'),
              (4.6, (3.0, 6.0), 6.0, 'SHIFT + > TWICE: 9..12 S')]
    surf = cairo.ImageSurface(cairo.FORMAT_RGB24, W * S + 2 * pad, len(scenes) * (H * S + pad) + pad)
    ctx = cairo.Context(surf); ctx.set_source_rgb(0.25, 0.25, 0.27); ctx.paint()
    for n, sc in enumerate(scenes):
        ctx.save(); ctx.translate(pad, pad + n * (H * S + pad)); ctx.rectangle(0, 0, W * S, H * S); ctx.clip()
        ctx.set_source_rgb(0, 0, 0); ctx.paint(); ctx.scale(S, S)
        scene(ctx, *sc)
        ctx.restore()
    out = out or os.path.join(HERE, 'stefan_loopmove_preview.png')
    surf.write_to_png(out); print('->', out)

if __name__ == '__main__':
    main(*sys.argv[1:2])
