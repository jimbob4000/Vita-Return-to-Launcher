#!/usr/bin/env python3
"""Builds docs/designer/data.js, what the theme designer's page takes from the
rest of the repository: the engine (engine.c with the plugin's drawing code,
as WebAssembly), the menu's texts in the 20 languages and the example themes.
Run it after changing any of them. Needs clang with wasm32 and wasm-ld
(macOS: brew install lld)."""
import base64
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
LD = shutil.which("wasm-ld") or "/opt/homebrew/bin/wasm-ld"


def engine():
    d = tempfile.mkdtemp()
    o, w = os.path.join(d, "e.o"), os.path.join(d, "e.wasm")
    subprocess.check_call(["clang", "--target=wasm32", "-std=gnu11", "-O2", "-ffreestanding", "-fno-builtin",
                           "-ffp-contract=off", "-Wall", "-Wextra", "-Wno-unused-function",
                           "-Wno-unused-const-variable", "-c", os.path.join(HERE, "engine.c"), "-o", o])
    subprocess.check_call([LD, "--no-entry", "--strip-all", "-z", "stack-size=65536", o, "-o", w])
    return base64.b64encode(open(w, "rb").read()).decode()


def texts():
    """[resume, quit, livearea, paused, confirm, back] by system language."""
    src = open(os.path.join(ROOT, "plugin", "menu_art.c"), encoding="utf-8").read()
    def table(name):
        body = src.split(name + "[20][3] = {", 1)[1].split("\n};", 1)[0]
        return [re.findall(r'"([^"]*)"', l) for l in body.splitlines() if l.strip().startswith("{")]
    t = [a + b for a, b in zip(table("art_labels"), table("art_min_text"))]
    assert len(t) == 20 and all(len(x) == 6 for x in t)
    return t


def codes():
    src = open(os.path.join(ROOT, "plugin", "theme.c"), encoding="utf-8").read()
    c = re.findall(r'"([a-z_]+)"', src.split("th_langs[20] = {", 1)[1].split("}", 1)[0])
    assert len(c) == 20
    return c


def themes():
    out, d = [], os.path.join(ROOT, "themes")
    for n in sorted(os.listdir(d)):
        ini = os.path.join(d, n, "theme.ini")
        if os.path.exists(ini):
            icons = {}
            for k in ("resume", "quit", "livearea"):
                p = os.path.join(d, n, "icon_%s.png" % k)
                if os.path.exists(p):
                    icons[k] = base64.b64encode(open(p, "rb").read()).decode()
            out.append({"name": n, "ini": open(ini, encoding="utf-8").read(), "icons": icons})
    return out


data = {"version": open(os.path.join(ROOT, "VERSION")).read().strip(), "codes": codes(), "texts": texts(), "themes": themes(), "engine": engine()}
js = "// Made by designer/build.py: don't edit.\nwindow.DATA = " + json.dumps(data, ensure_ascii=False) + ";\n"
out = os.path.join(ROOT, "docs", "designer", "data.js")
if "--check" in sys.argv:  # for a release: is it up to date? (the engine's bytes depend on the compiler)
    old = json.loads(open(out, encoding="utf-8").read().split("window.DATA = ", 1)[1].rstrip().rstrip(";"))
    same = all(old[k] == data[k] for k in ("codes", "texts", "themes"))
    sys.exit(0 if same else "docs/designer/data.js is out of date: run designer/build.py")
open(out, "w", encoding="utf-8").write(js)
print("docs/designer/data.js: %d KB" % (len(js) // 1024))
