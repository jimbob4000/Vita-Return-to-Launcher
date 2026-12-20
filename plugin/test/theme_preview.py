#!/usr/bin/env python3
"""Pictures of PS menu themes, through the Vita's own drawing code (only the
font is the Mac's). Usage:
  theme_preview.py <out folder> <game picture> <game icon> "<game name>" [theme folder ...]
One PNG a theme, the second choice highlighted, named after it; no theme
folder: the two built-in ones. RTL_PREVIEW_LANG=0..19 (default 1),
RTL_PREVIEW_FOCUS=0..2."""
import os
import sys
from PIL import Image
import themelib as T

out, bgp, iconp, name = sys.argv[1:5]
lang, focus = int(os.environ.get("RTL_PREVIEW_LANG", 1)), int(os.environ.get("RTL_PREVIEW_FOCUS", 1))
os.makedirs(out, exist_ok=True)
bg = Image.open(bgp).convert("RGBA").resize((960, 544)).tobytes()
game = Image.open(iconp)
m = T.Menu()
for t in sys.argv[5:] or [0, 1]:
    icons, bad = None, (0, 0)
    if isinstance(t, int):
        m.theme(t)
        label = ["Full", "Minimal"][t]
    else:
        bad = m.theme(0, open(os.path.join(t, "theme.ini"), encoding="utf-8").read())
        label = os.path.basename(t.rstrip("/"))
        p = [os.path.join(t, "icon_%s.png" % n) for n in ("resume", "quit", "livearea")]
        icons = [Image.open(x) if os.path.exists(x) else None for x in p]
    r, why, size = m.draw(name, T.vita_texts()[lang], int(lang == 0), icons)
    print("%-10s %s; not understood: %d (line %d); packed L %d F %d bytes; text size %.1f" %
          (label, "ok" if r == 0 else "NOT USABLE: " + why, *bad, *size, m.L.lib_label_size() / 10))
    if r == 0:
        spec = m.icon_spec()
        raw = m.screen(bg, T.game_icon(game, *spec) if spec else None, focus)
        Image.frombytes("RGBA", (960, 544), raw).convert("RGB").save(os.path.join(out, label + ".png"))
