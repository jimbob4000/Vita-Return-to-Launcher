#!/usr/bin/env python3
"""After changing an example theme: raise version= in its theme.ini, then run
this. It adds the new version to shipped.h (see there); older ones stay."""
import os
import re
import sys
import zlib

os.chdir(os.path.dirname(os.path.abspath(__file__)))
src = open("shipped.h").read()
known = {(n, int(v)): int(c, 16) for n, v, c in re.findall(r'\{"([^"]+)", (\d+), 0x([0-9A-F]+)u\}', src)}
for name in sorted(d for d in os.listdir(".") if os.path.exists(d + "/theme.ini")):
    crc = 0
    for f in ("theme.ini", "icon_resume.png", "icon_quit.png", "icon_livearea.png"):
        if os.path.exists(name + "/" + f):
            crc = zlib.crc32(open(name + "/" + f, "rb").read(), crc)
    version = int(re.search(r"^version=(\d+)", open(name + "/theme.ini").read(), re.M).group(1))
    if known.get((name, version), crc) != crc:
        sys.exit("%s was changed but is still version %d: raise version= in its theme.ini" % (name, version))
    known[name, version] = crc
rows = "".join('    {"%s", %d, 0x%08Xu},\n' % (n, v, c) for (n, v), c in sorted(known.items()))
open("shipped.h", "w").write(src[:src.index("] = {\n") + 6] + rows + "};\n")
