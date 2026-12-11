#!/bin/sh
# Decodes sample icons with ../png.c and compares every pixel with PIL.
# Usage: test/png_test.sh <folder of .png files>
set -e
D=$(cd "$1" && pwd)
B=${TMPDIR:-/tmp}/rtl_png_test
cc -std=gnu11 -O2 -Wall -Wextra -o "$B" "$(dirname "$0")/png_test.c"
"$B" "$D"/*.png
python3 - "$D" <<'PY'
import sys, glob, struct
from PIL import Image
bad = 0
for p in sorted(glob.glob(sys.argv[1] + "/*.png")):
    b = open(p + ".rgba", "rb").read()
    w, h = struct.unpack("<ii", b[:8])
    ref = Image.open(p).convert("RGBA")
    ok = ref.size == (w, h) and ref.tobytes() == b[8:]
    bad += not ok
    print("PASS" if ok else "FAIL", p.rsplit("/", 1)[1], w, h, Image.open(p).mode, Image.open(p).info.get("interlace", 0))
print("ALL PASSED" if not bad else "FAILED: %d" % bad)
sys.exit(1 if bad else 0)
PY
