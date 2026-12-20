"""Python side of theme_lib.c: builds it, draws text with a Mac font, makes
the game's icon. Used by theme_test.py, theme_preview.py and
../../hide-livearea/menu/make_menu.py. Needs Pillow."""
import ctypes as C
import os
import re
import subprocess
import tempfile
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
W, H = 960, 544
NEUE = "/System/Library/Fonts/HelveticaNeue.ttc"  # 0 regular, 1 bold
TEXTFN = C.CFUNCTYPE(C.c_int, C.c_void_p, C.c_char_p, C.c_int, C.c_int, C.POINTER(C.c_ubyte), C.c_int, C.c_int,
                     C.c_int, C.c_int)


class Scene(C.Structure):
    _fields_ = [("box", C.c_int * 4 * 3), ("hit", C.c_int * 4 * 3), ("icon", C.c_int * 3), ("blur", C.c_int),
                ("keep", C.c_int), ("over", C.c_int * 3)]


def build():
    so = os.path.join(tempfile.mkdtemp(), "theme_lib.dylib")
    subprocess.check_call(["cc", "-std=gnu11", "-O2", "-ffp-contract=off", "-Wall", "-Wextra",
                           "-Wno-unused-function", "-shared", "-fPIC", "-o", so, os.path.join(HERE, "theme_lib.c")])
    L = C.CDLL(so)
    L.lib_why.restype = C.c_char_p
    L.lib_builtin_ini.restype = C.c_char_p
    L.lib_scene.restype = C.POINTER(Scene)
    return L


def steep(v):  # the plugin's steeper edges (menu_art.c art_text)
    return 0 if v == 0 else max(0, min(255, (v - 40) * 255 // 175))


def mac_font(size, bold, text):
    """Helvetica Neue, or Arial Unicode for what it lacks; size in tenths."""
    px = {175: 17, 210: 23, 220: 24, 250: 24}.get(size, round(size * 0.109))
    if any(ord(c) > 0x24F and not 0x2000 <= ord(c) < 0x2100 for c in text):
        return ImageFont.truetype("/System/Library/Fonts/Supplemental/Arial Unicode.ttf", px)
    return ImageFont.truetype(NEUE, px, index=1 if bold else 0)


def text_fn(font=mac_font, exact=False):
    """exact: as the built-in art was made, between pixels; the Vita places whole ones"""
    def draw(_, s, size, bold, buf, w, h, base, maxw):
        t = s.decode("utf-8")
        f = font(size, bold, t)
        im = Image.new("L", (w, h), 0)
        d = ImageDraw.Draw(im)
        tw = d.textlength(t, font=f)
        if maxw and tw > maxw:
            while t and d.textlength(t + "…", font=f) > maxw:
                t = t[:-1].rstrip()
            t += "…"
            tw = d.textlength(t, font=f)
        d.text(((w - tw) / 2 if exact else (w - int(tw + 0.5)) // 2, base), t, font=f, fill=255, anchor="ls")
        C.memmove(buf, im.point(steep).tobytes(), w * h)
        return int(tw + 0.5)
    return TEXTFN(draw)


def premul(im):
    out = bytearray()
    for r, g, b, a in im.convert("RGBA").getdata():
        out += bytes([r * a // 255, g * a // 255, b * a // 255, a])
    return bytes(out)


def game_icon(im, size, radius):
    ic = im.convert("RGBA").resize((size, size), Image.LANCZOS)
    m = Image.new("L", (size * 4, size * 4), 0)
    ImageDraw.Draw(m).rounded_rectangle([0, 0, size * 4 - 1, size * 4 - 1], min(radius, size // 2) * 4, fill=255)
    m = m.resize((size, size), Image.LANCZOS)
    a = Image.composite(ic.getchannel("A"), Image.new("L", (size, size), 0), m)
    ic.putalpha(a)
    return premul(ic)


def vita_texts():
    """The 20 languages' texts from menu_art.c: [labels x3, paused, confirm, back]."""
    src = open(os.path.join(HERE, "..", "menu_art.c"), encoding="utf-8").read()
    def table(name):
        body = src.split(name + "[20][3] = {", 1)[1].split("\n};", 1)[0]
        return [re.findall(r'"([^"]*)"', l) for l in body.splitlines() if l.strip().startswith("{")]
    a, b = table("art_labels"), table("art_min_text")
    assert len(a) == len(b) == 20 and all(len(x) == 3 for x in a + b)
    return [x + y for x, y in zip(a, b)]


class Menu:
    def __init__(self, lib=None, font=mac_font, exact=False):
        self.L = lib or build()
        self.fn = text_fn(font, exact)

    def theme(self, built_in=0, ini=None, lang=-1):
        bad = C.c_int(0)
        b = ini.encode("utf-8") if ini is not None else None
        return self.L.lib_theme(built_in, b, len(b) if b else 0, C.byref(bad), lang), bad.value

    def draw(self, title, texts, circle=0, icons=None):
        """icons: three RGBA images or None. (result, why, (L bytes, F bytes))"""
        size = C.c_int(0)
        keep, arr = [], None
        if self.L.lib_icons(C.byref(size)) and icons:
            keep = [C.create_string_buffer(premul(i.convert("RGBA").resize((size.value,) * 2, Image.LANCZOS)))
                    if i else None for i in icons]
            arr = (C.c_void_p * 3)(*[C.cast(k, C.c_void_p).value if k else None for k in keep])
        t = (C.c_char_p * 6)(*[x.encode("utf-8") for x in texts])
        sz = (C.c_int * 2)()
        r = self.L.lib_draw(title.encode("utf-8"), t, circle, arr, self.fn, sz)
        return r, self.L.lib_why().decode(), (sz[0], sz[1])

    def scene(self):
        return self.L.lib_scene().contents

    def screen(self, bg, icon, focus, move_from=-1):
        """bg: 960 x 544 RGBA bytes or None; icon: premultiplied bytes or None"""
        fb = C.create_string_buffer(W * H * 4)
        self.L.lib_screen(fb, bg, icon, focus, move_from)
        return fb.raw[:W * H * 4]

    def icon_spec(self):
        s, r = C.c_int(0), C.c_int(0)
        return (s.value, r.value) if self.L.lib_game_icon(C.byref(s), C.byref(r)) else None
