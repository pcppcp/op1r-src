#!/usr/bin/env python3
"""Mixer T1 with FX2 = aux (docs/54), as screens/mixaux.c draws it: under each pan knob a send knob drawn like it (the
pan ring and pointer moved down 29 units, the pointer turned -135..+135 degrees for send 0..100 %, ring grey, pointer
in the track colour) and the volume digits at half size under it. Our parts only: no stock art (meters, labels) and
no stock font (digits in Iosevka, harness/iosevka.py). Left: a pan knob selected for editing (press), right: all aux.
Usage: mixaux_preview.py <out.png>"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__)); SDK = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(SDK, 'harness'))
import render as R, iosevka
cairo = R.cairo
COLS = ['#4D9EFF', '#00ED95', '#FFFFFF', '#FF3A5D']; DARK = '#656579'; SEL = '#8C8CA4'
CX = [42.058, 122.058, 199.393, 276.727]; PAN_CY = 65.997; R_RING = 10.582; PTR = 13.333; DY = 29
VOL = [91, 99, 64, 99]; SEND = [10, 50, 100, 90]; PAN = [0, -20, 0, 35]

def rgb(h): return tuple(int(h[i:i + 2], 16) / 255 for i in (1, 3, 5))

def knob(ctx, cx, cy, deg, ring, ptr):
    ctx.set_line_width(1.25); ctx.set_line_cap(cairo.LINE_CAP_BUTT)
    ctx.new_path(); ctx.set_source_rgb(*rgb(ring)); ctx.arc(cx, cy, R_RING, 0, 2 * math.pi); ctx.stroke()
    a = math.radians(deg); ctx.set_source_rgb(*rgb(ptr))
    ctx.move_to(cx, cy); ctx.line_to(cx + PTR * math.sin(a), cy - PTR * math.cos(a)); ctx.stroke()

def page(ctx, pan_sel):
    for t in range(4):
        sel = t in pan_sel
        knob(ctx, CX[t], PAN_CY, PAN[t] * 1.35, SEL if sel else DARK, SEL if sel else DARK)
        knob(ctx, CX[t], PAN_CY + DY, -135 + 270 * SEND[t] / 100, DARK, COLS[t] if not sel else DARK)
        s = str(VOL[t]); h = 27; w = iosevka.width(s, h)
        ctx.set_source_rgb(*rgb(COLS[t])); ctx.move_to(CX[t] - w / 2, 112 + h * 0.75); iosevka.show(ctx, s, h)
        ctx.set_source_rgb(*rgb(DARK)); ctx.move_to(CX[t] - 20, PAN_CY + 4); iosevka.show(ctx, 'L', 11)
        ctx.move_to(CX[t] + 14, PAN_CY + 4); iosevka.show(ctx, 'R', 11)

def main(out):
    S = 3; W, H = 320 * S, 160 * S; pad = 12
    surf = cairo.ImageSurface(cairo.FORMAT_RGB24, 2 * W + 3 * pad, H + 2 * pad)
    ctx = cairo.Context(surf); ctx.set_source_rgb(0.25, 0.25, 0.27); ctx.paint()
    for n, sel in enumerate(({1}, set())):
        ctx.save(); ctx.translate(pad + n * (W + pad), pad); ctx.rectangle(0, 0, W, H); ctx.clip()
        ctx.set_source_rgb(0, 0, 0); ctx.paint(); ctx.scale(S, S); page(ctx, sel); ctx.restore()
    surf.write_to_png(out); print('->', out)

if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else '/tmp/mixaux.png')
