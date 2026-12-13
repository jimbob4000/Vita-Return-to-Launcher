#!/usr/bin/env python3
"""Mac preview of the 1.7 PS menu. Usage:
  menu_preview.py <background.png|jpg> <icon0.png> "<name>" <out dir> [label1 label2 label3]
Text is drawn here with Helvetica Bold (the Vita uses its own font);
everything else runs through the Vita's C code (menu_preview.c)."""
import os, subprocess, sys
from PIL import Image, ImageDraw, ImageFont
HERE = os.path.dirname(os.path.abspath(__file__))
bg, iconp, name, out = sys.argv[1:5]
labels = sys.argv[5:8] or ["Resume game", "Quit game", "Go to LiveArea"]
os.makedirs(out, exist_ok=True)
F = os.environ.get("RTL_PREVIEW_FONT", "/System/Library/Fonts/HelveticaNeue.ttc")
FI = int(os.environ.get("RTL_PREVIEW_FONT_INDEX", "1"))  # Helvetica Neue Bold; other fonts for CJK
def text_alpha(t, w, h, base, size):
    f = ImageFont.truetype(F, size, index=FI)
    im = Image.new("L", (w, h), 0)
    d = ImageDraw.Draw(im)
    tw = d.textlength(t, font=f)
    d.text(((w - tw) / 2, base), t, font=f, fill=255, anchor="ls")
    im = im.point(lambda v: 0 if v == 0 else max(0, min(255, (v - 40) * 255 // 175)))  # as menu_art.c
    return im, int(tw + 0.5)
Image.open(bg).convert("RGBA").resize((960, 544)).save(os.path.join(out, "bg.png"))
open(os.path.join(out, "bg.rgba"), "wb").write(Image.open(bg).convert("RGBA").resize((960, 544)).tobytes())
ic = Image.open(iconp).convert("RGBA").resize((128, 128), Image.LANCZOS)
m = Image.new("L", (512, 512), 0); ImageDraw.Draw(m).ellipse([0, 0, 511, 511], fill=255)
m = m.resize((128, 128), Image.LANCZOS)
px = bytearray()
for (r, g, b, a), mm in zip(ic.getdata(), m.getdata()):
    a = a * mm // 255
    px += bytes([r * a // 255, g * a // 255, b * a // 255, a])
open(os.path.join(out, "icon.rgba"), "wb").write(px)
n, _ = text_alpha(name, 960, 40, 29, 24)
open(os.path.join(out, "name.a"), "wb").write(n.tobytes())
widest = 0
for i, t in enumerate(labels):
    im, tw = text_alpha(t, 940, 40, 28, 23)
    widest = max(widest, tw)
    open(os.path.join(out, "label%d.a" % i), "wb").write(im.tobytes())
open(os.path.join(out, "widest.txt"), "w").write(str(widest))
# 1.2.0 minimal style: RTL_PREVIEW_STYLE=min [RTL_PREVIEW_HINTS="Select|Back"] [RTL_PREVIEW_CIRCLE=1]
sp = os.path.join(out, "style.txt")
if os.environ.get("RTL_PREVIEW_STYLE") == "min":
    ws = []
    for i, t in enumerate(labels):
        _, tw = text_alpha(t, 940, 40, 28, 23)
        ws.append(tw)
    hws = []
    for i, t in enumerate(os.environ.get("RTL_PREVIEW_HINTS", "Choose|Resume").split("|")):
        im, tw = text_alpha(t, 400, 32, 24, 17)
        hws.append(tw)
        open(os.path.join(out, "hint%d.a" % i), "wb").write(im.tobytes())
    open(sp, "w").write("1 %d %d %d %d %d %s" % (ws[0], ws[1], ws[2], hws[0], hws[1], os.environ.get("RTL_PREVIEW_CIRCLE", "0")))
elif os.path.exists(sp):
    os.remove(sp)
exe = os.path.join(os.environ.get("TMPDIR", "/tmp"), "rtl_menu_preview")
subprocess.check_call(["cc", "-std=gnu11", "-O2", "-Wall", "-Wextra", "-o", exe, os.path.join(HERE, "menu_preview.c")])
subprocess.check_call([exe, out])
for k in range(3):
    raw = open(os.path.join(out, "screen%d.rgba" % k), "rb").read()
    Image.frombytes("RGBA", (960, 544), raw).convert("RGB").save(os.path.join(out, "screen%d.png" % k))
print("wrote", out)
