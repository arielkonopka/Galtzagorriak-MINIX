#!/usr/bin/env python3
"""mknames - what the player of Galtzagorriak may be called (namecore.h).

  mknames.py names.txt names

Ten bytes for each line of names.txt (its head tells the format): f or m, and the name."""
import re
import struct
import sys


def main(src, out):
    names = []
    for no, line in enumerate(open(src, encoding="ascii"), 1):
        if line.startswith("#") or not line.strip():
            continue
        m = re.fullmatch(r"([fm]) ([A-Z][a-z]{2,7})", line.strip())
        if not m or m[2] in [n for _, n in names]:
            sys.exit("%s:%d: f or m and a new name of 3 to 8 letters" % (src, no))
        names.append((m[1], m[2]))
    if names[:1] != [("m", "Loti")] or not 2 <= len(names) <= 256:
        sys.exit("%s: Loti first, and 255 more at most" % src)
    open(out, "wb").write(b"".join(struct.pack("c9s", s.encode(), n.encode()) for s, n in names))
    print("mknames: %d names, %d of them hers" % (len(names), sum(s == "f" for s, _ in names)))


if len(sys.argv) != 3:
    sys.exit(__doc__)
main(*sys.argv[1:])
