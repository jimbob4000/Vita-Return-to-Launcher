#!/usr/bin/env python3
"""Tests of the PS menu's themes on the Mac: python3 theme_test.py [ref]
ref: a build of plugin/test/menu_preview.c as it was in v1.2.1, with
-ffp-contract=off: the built-in
Full and Minimal themes must come out the same to the pixel, in all 20
languages. Without it, the rest."""
import os
import random
import subprocess
import sys
import tempfile
from PIL import Image
import themelib as T

fails = checks = 0
def ok(name, good, info=""):
    global fails, checks
    checks += 1
    if not good:
        fails += 1
        print("FAIL  %s %s" % (name, info))

random.seed(3)
small = Image.new("RGB", (24, 14))
small.putdata([tuple(random.randrange(256) for _ in range(3)) for _ in range(24 * 14)])
bg = small.resize((960, 544), Image.BICUBIC).convert("RGBA").tobytes()
icon_im = small.resize((128, 128), Image.BICUBIC)
icon128 = T.game_icon(icon_im, 128, 64)
texts = T.vita_texts()
m = T.Menu()

def reference(exe, style, tx, title, circle, picture):
    d = tempfile.mkdtemp()
    def put(n, b):
        open(os.path.join(d, n), "wb").write(b)
    import ctypes as C
    def strip(s, size, w, h, base, maxw):
        buf = (C.c_ubyte * (w * h))()
        return m.fn(None, s.encode("utf-8"), size, 1, buf, w, h, base, maxw), bytes(buf)
    if picture:
        put("bg.rgba", bg)
    lw = []
    for i in range(3):
        w, b = strip(tx[i], 210, 940, 40, 28, 0)
        lw.append(w)
        put("label%d.a" % i, b)
    put("widest.txt", str(max(lw)).encode())
    if style:
        put("name.a", strip(tx[3], 250, 960, 40, 29, 880)[1])
        hw = []
        for i in range(2):
            w, b = strip(tx[4 + i], 175, 400, 32, 24, 0)
            hw.append(w)
            put("hint%d.a" % i, b)
        put("style.txt", ("1 %d %d %d %d %d %d" % (*lw, *hw, circle)).encode())
    else:
        put("name.a", strip(title, 220, 960, 40, 29, 880)[1])
        put("icon.rgba", icon128)
    subprocess.run([exe, d], check=True, stdout=subprocess.DEVNULL)
    return [open(os.path.join(d, "screen%d.rgba" % k), "rb").read() for k in range(3)]

if len(sys.argv) > 1:
    for lang in range(20):
        for style in (0, 1):
            title, circle, picture = "A Game: The Longer Title 2", int(lang == 0), lang != 5
            ref = reference(sys.argv[1], style, texts[lang], title, circle, picture)
            m.theme(style)
            r, why, size = m.draw(title, texts[lang], circle)
            ok("language %d style %d drawn" % (lang, style), r == 0, why)
            for k in range(3):
                new = m.screen(bg if picture else None, icon128, k)
                n = sum(1 for a, b in zip(new, ref[k]) if a != b) if new != ref[k] else 0
                ok("language %d %s, item %d: the same as 1.2.1" % (lang, ["Full", "Minimal"][style], k), n == 0,
                   "%d bytes differ" % n)

# a highlight move (only the two boxes again) is the same as drawing it all
def moves(name):
    for a, b in ((0, 1), (1, 2), (2, 1), (2, 0)):
        ok("%s: move %d to %d" % (name, a, b), m.screen(bg, None, b, a) == m.screen(bg, None, b))

for style in (0, 1):
    m.theme(style)
    m.draw("A Game", texts[1])
    moves("built-in %d" % style)

# a sharp background: the game's own pixels under the overlay
bad = m.theme(0, "[background]\nblur=0\noverlay=#204060\noverlay_opacity=50\n")
r = m.draw("A Game", texts[1])[0]
s, k = m.screen(bg, None, 0), m.scene().keep
ok("blur=0 is understood", bad == (0, 0) and r == 0 and m.scene().blur == 0, bad)
ok("  the game's picture, darkened, pixel for pixel",
   all(s[(y * 960 + x) * 4 + c] == (bg[(y * 960 + x) * 4 + c] * k + (0x20, 0x40, 0x60)[c] * (256 - k)) >> 8
       for y in (0, 1, 7, 300, 543) for x in range(0, 200) for c in range(3)))
moves("sharp")
m.theme(0, "[background]\nblur=0\nsource=color\n")
ok("  not for a colour", m.draw("A Game", texts[1])[0] == 0 and m.scene().blur > 0)

# the example themes, in every language
root = os.path.join(T.HERE, "..", "..", "themes")
for t in sorted(os.listdir(root)):
    ini = os.path.join(root, t, "theme.ini")
    if not os.path.exists(ini):
        continue
    pics = [os.path.join(root, t, "icon_%s.png" % n) for n in ("resume", "quit", "livearea")]
    pics = [Image.open(x) for x in pics] if os.path.exists(pics[0]) else None
    for lang in range(20):
        bad = m.theme(0, open(ini, encoding="utf-8").read())
        r, w, size = m.draw("A Game: The Longer Title 2", texts[lang], int(lang == 0), pics)
        ok("theme %s, language %d: all understood, usable, fits the kernel plugin's memory" % (t, lang),
           bad == (0, 0) and r == 0 and sum(size) < 100000, (bad, w, size))
        ok("  its text not much smaller", m.L.lib_label_size() >= 140, m.L.lib_label_size())
    moves("theme " + t)

# the reader
def why(ini, built_in=0, tx=texts[1], icons=None):
    bad = m.theme(built_in, ini)
    return bad, m.draw("A Game", tx, 0, icons)

bad, (r, w, _) = why("")
ok("empty theme.ini: the usual menu", bad == (0, 0) and r == 0)
bad, (r, w, _) = why("\ufeff[heading]\r\ntext = own words ; a comment\r\n# one more\r\n\r\n[buttons]\r\nTEXT_SIZE=18.5\r\n")
ok("Windows line ends, comments, any case", bad == (0, 0) and r == 0, (bad, w))
bad, (r, w, _) = why("[heading]\nsize=big\n[nonsense]\nx=1\n[buttons]\nheight=60\ncolour=#fff\n")
ok("settings not understood are counted, the rest used", bad == (4, 2) and r == 0, bad)
ok("  the first button is 60 high", m.scene().box[0][3] - m.scene().box[0][1] == 60)
bad, (r, w, _) = why("[button]\ntext=none\ncolor_bottom=none\nicon=none\n")
ok("none only where a colour may be left out", bad == (1, 2) and r == 0, bad)
bad, (r, w, _) = why("[buttons]\nheight=99999\n")
ok("buttons off the screen are refused", r < 0 and "off the screen" in w, w)
bad, (r, w, _) = why("[button.quit]\ny=260\n")
ok("buttons on top of each other are refused", r < 0, w)
bad, (r, w, _) = why("[buttons]\nlabel=none\n")
ok("buttons with neither text nor icon are refused", r < 0 and "neither" in w, w)
bad, (r, w, _) = why("format=2\n")
ok("a newer format is refused", r < 0 and "newer" in w, w)
bad, (r, w, _) = why("[buttons]\nwidth_mode=fixed\nwidth=60\n")
ok("text too long for a fixed button: smaller, then cut", r == 0 and m.L.lib_label_size() == 126, (w, m.L.lib_label_size()))
for s in ("[", "]", "[]", "=", "a=", "[button", "\xff\xfe", "[heading]\ntext=" + "ä" * 300, "x" * 9000):
    why(s)  # no crash

# gradients
B = "border=4\nborder_color=#2F6FE0\nborder_color_2=#E8C8E8\nborder_color_3=#8FC4F0\nborder_color_bottom=#2F6FE0\n"
F = "color=#FF7A59\ncolor_2=#FFC36B\ncolor_3=#E85D9E\ncolor_bottom=#7A5CFF\n"
def layer(k):
    b = (T.C.c_uint32 * (960 * 544))()
    m.L.lib_layer(b, k)
    return b
def pixel(k, x, y):
    c = layer(k)[y * 960 + x]
    return c & 255, c >> 8 & 255, c >> 16 & 255
near = lambda a, b, d=14: all(abs(p - q) <= d for p, q in zip(a, b))
def drawn(ini):
    r = why(ini)
    return r, m.scene().box[0]
flat = "[buttons]\nradius=0\n[button:active]\ntext_opacity=0\n"
for angle, a, z in ((0, "l", "r"), (180, "r", "l"), (90, "t", "b"), (270, "b", "t"), (45, "lt", "rb"), (225, "rb", "lt"), (315, "lb", "rt")):
    (bad, (r, w, _)), b = drawn(flat + F + "color_angle=%d\n" % angle)
    at = lambda s: (b[2] - 2 if "r" in s else b[0] + 1 if "l" in s else (b[0] + b[2]) // 2, b[3] - 2 if "b" in s else b[1] + 1 if "t" in s else (b[1] + b[3]) // 2)
    p, q = pixel(1, *at(a)), pixel(1, *at(z))
    ok("gradient at %d: from the first colour to the last" % angle, bad == (0, 0) and r == 0 and near(p, (0xFF, 0x7A, 0x59)) and near(q, (0x7A, 0x5C, 0xFF)), (bad, w, p, q))
(_, _), b = drawn(flat + F + "color_angle=0\n")
x = lambda t: int(b[0] + (b[2] - b[0]) * t)
ok("  the middle ones a third and two thirds in", near(pixel(1, x(1 / 3), b[1] + 9), (0xFF, 0xC3, 0x6B)) and near(pixel(1, x(2 / 3), b[1] + 9), (0xE8, 0x5D, 0x9E)))
drawn(flat + "color=#102030\ncolor_bottom=#C0D0E0\n")
one = bytes(layer(1))
drawn(flat + "color=#102030\ncolor_2=#C0D0E0\ncolor_angle=90\n")
ok("color_2 alone is as color_bottom", bytes(layer(1)) == one)
drawn(flat + "color=#102030\ncolor_angle=30\n")
one = bytes(layer(1))
drawn(flat + "color=#102030\n")
ok("an angle without a gradient changes nothing", bytes(layer(1)) == one)
bad, (r, w, _) = why("[button]\ncolor_angle=400\ncolor_2=none\nborder_color_3=none\n[panel]\nborder_angle=-5\ncolor_2=#fff\n")
ok("angles are limited; the panel's own colour has no more colours", bad == (1, 7) and r == 0, bad)
for name, ini in (("an outline", "[button:active]\nborder_angle=30\n" + B), ("a filled highlight", "[button:active]\ncolor_angle=30\n" + F),
                  ("all buttons and the panel", "[panel]\nshow=1\nborder_angle=45\n" + B + "[button]\nopacity=100\nborder_angle=60\ncolor_angle=30\n" + B + F + "[button:active]\nborder_angle=200\ncolor_angle=120\n" + B + F)):
    for lang in range(20):
        m.theme(0, ini)
        r, w, size = m.draw("A Game: The Longer Title 2", texts[lang], int(lang == 0))
        ok("gradients, %s, language %d: fits the kernel plugin's memory" % (name, lang), r == 0 and sum(size) < 100000, (w, size))
    moves("gradients, " + name)
# version= and text_xx
m.theme(0, "format=1\nversion=7\n")
ok("version=7 read", m.L.lib_version() == 7)
m.L.lib_item_text.restype = T.C.c_char_p
def heading():
    s = T.C.c_char_p()
    return m.L.lib_heading(T.C.byref(s)), s.value.decode()
def quit_text(ini, lang):
    bad = m.theme(0, ini, lang)
    return m.L.lib_item_text(1).decode(), bad
EN, FR, PT, BR, GB = 1, 2, 7, 17, 18
two = "[button.quit]\ntext_fr=Retour\ntext_en=Back\n"
for lang, want in ((EN, "Back"), (GB, "Back"), (FR, "Retour"), (3, ""), (-1, "")):
    ok("text_en and text_fr, language %d" % lang, quit_text(two, lang) == (want, (0, 0)), quit_text(two, lang))
for ini in ("[button.quit]\ntext=All\ntext_fr=Retour\n", "[button.quit]\ntext_fr=Retour\ntext=All\n"):
    ok("text and text_fr, in any order", quit_text(ini, FR)[0] == "Retour" and quit_text(ini, EN)[0] == "All")
for ini in ("[button.quit]\ntext_pt=A\ntext_pt_br=B\n", "[button.quit]\nTEXT_PT_BR=B\ntext_pt=A\n"):
    ok("text_pt and text_pt_br", quit_text(ini, PT)[0] == "A" and quit_text(ini, BR)[0] == "B")
ok("an empty text_fr is left out", quit_text("[button.quit]\ntext=All\ntext_fr=\n", FR)[0] == "All")
ok("a language code that isn't one is counted", quit_text("[button.quit]\ntext_xx=A\n", FR) == ("", (1, 2)))
ok("text_ only where there is a text", quit_text("[buttons]\ntext_fr=A\n", FR)[1] == (1, 2))
m.theme(0, "[heading]\ntext=paused\ntext_fr=game\n", FR)
ok("heading text_fr is words, never game or paused", heading() == (3, "game"), heading())
m.theme(0, "[heading]\ntext=paused\ntext_fr=Pause\n", EN)
ok("  another language: what text says", heading()[0] == 2, heading())
for n in range(4000):  # rubbish never crashes; what is accepted is safe for the kernel plugin
    keys = ["x", "y", "width", "height", "gap", "padding", "radius", "border", "label", "label_position", "size", "text_size",
            "direction", "anchor", "width_mode", "align", "position", "show", "text_offset_x", "offset_y", "opacity", "around"]
    vals = ["0", "1", "-5", "17", "300", "959", "99999999999", "vertical", "horizontal", "below", "none", "active", "left", "right",
            "center", "above", "fit", "equal", "fixed", "buttons", "#123", "#1234567", "1.5", ""]
    secs = ["background", "panel", "heading", "game_icon", "buttons", "button", "button:active", "icons", "line.1", "hints",
            "button.resume", "button.quit", "button.livearea"]
    ini = "".join("[%s]\n" % random.choice(secs) + "".join("%s=%s\n" % (random.choice(keys), random.choice(vals)) for _ in range(6))
                  for _ in range(4))
    m.theme(n & 1, ini)
    if n % 16 == 0:  # drawing is slow with Python's text
        r, w, _ = m.draw("A Game", texts[n % 20], 0, [icon_im] * 3)
        if r == 0:
            moves("random theme %d" % n)
            s = m.scene()
            ok("random theme %d: in bounds" % n, all(0 <= b[0] < b[2] <= 960 and 0 <= b[1] < b[3] <= 544 for b in s.box))
print("%s: %d of %d failed" % ("FAILED" if fails else "ALL PASSED", fails, checks))
sys.exit(fails != 0)
