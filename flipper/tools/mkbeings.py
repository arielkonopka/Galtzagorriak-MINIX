#!/usr/bin/env python3
"""mkbeings - beings.txt to the fixed records the game Galtzagorriak reads
(CcBeing in src/lib/galtzcity/citycore.h).  mkbeings.py beings.txt out"""
import struct
import sys

out, n = b"", 0
for no, line in enumerate(open(sys.argv[1]), 1):
    line = line.split("#")[0].rstrip()
    if not line:
        continue
    name, rest = line[:16].strip(), line[16:].split()
    if len(rest) != 7 or not 0 < len(name) < 14:
        sys.exit("%s:%d: a name of 1 to 13 letters and 7 fields" % (sys.argv[1], no))
    where = sum(1 << "sptuwrvq".index(c) for c in rest[0])
    flags = sum(1 << "FTMNBCAS".index(c) for c in rest[1] if c != "-")
    hp, dfn, hit, die, weight = map(int, rest[2:])
    out += struct.pack("<14s8B", name.encode("ascii"), where, flags, hp, dfn, hit, die, weight, 0)
    n += 1
open(sys.argv[2], "wb").write(out)
print("mkbeings: %d beings, %d bytes" % (n, len(out)))
