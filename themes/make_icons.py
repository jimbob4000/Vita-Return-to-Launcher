#!/usr/bin/env python3
"""Draws the example themes' icons (our own, MIT like the rest): white, 64 x
64, to be tinted by the theme. Run: python3 make_icons.py"""
import math
import os
from PIL import Image, ImageDraw
HERE = os.path.dirname(os.path.abspath(__file__))
S = 8  # drawn 8 times larger

def canvas():
    im = Image.new("L", (64 * S, 64 * S), 0)
    return im, ImageDraw.Draw(im)

def arc(d, r, a0, a1, w):
    c = 32 * S
    d.arc([c - r * S, c - r * S, c + r * S, c + r * S], a0, a1, fill=255, width=int(w * S))
    for a in (a0, a1):
        x, y = c + (r - w / 2) * S * math.cos(math.radians(a)), c + (r - w / 2) * S * math.sin(math.radians(a))
        d.ellipse([x - w / 2 * S, y - w / 2 * S, x + w / 2 * S, y + w / 2 * S], fill=255)

def line(d, x0, y0, x1, y1, w):
    d.line([x0 * S, y0 * S, x1 * S, y1 * S], fill=255, width=int(w * S))
    for x, y in ((x0, y0), (x1, y1)):
        d.ellipse([(x - w / 2) * S, (y - w / 2) * S, (x + w / 2) * S, (y + w / 2) * S], fill=255)

def resume():  # play
    im, d = canvas()
    pts = [(21, 14), (21, 50), (50, 32)]
    d.polygon([(x * S, y * S) for x, y in pts], fill=255)
    for (a, b), (c, e) in zip(pts, pts[1:] + pts[:1]):
        line(d, a, b, c, e, 5)
    return im

def quit_():  # power
    im, d = canvas()
    arc(d, 23, -55, 235, 5)
    line(d, 32, 8, 32, 30, 5)
    return im

def livearea():  # home
    im, d = canvas()
    line(d, 9, 32, 32, 11, 5)
    line(d, 32, 11, 55, 32, 5)
    for a in ((16, 30, 16, 53), (16, 53, 48, 53), (48, 53, 48, 30)):
        line(d, *a, 5)
    d.rounded_rectangle([27 * S, 38 * S, 37 * S, 53 * S], S, fill=255)
    return im

if __name__ == "__main__":
    for t in sorted(os.listdir(HERE)):
        if os.path.exists(os.path.join(HERE, t, "theme.ini")) and "[icons]" in open(os.path.join(HERE, t, "theme.ini")).read():
            for n, f in (("resume", resume), ("quit", quit_), ("livearea", livearea)):
                a = f().resize((64, 64), Image.LANCZOS)
                im = Image.new("RGBA", (64, 64), (255, 255, 255, 0))
                im.putalpha(a)
                im.save(os.path.join(HERE, t, "icon_%s.png" % n), optimize=True)
