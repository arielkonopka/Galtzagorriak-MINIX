#!/usr/bin/env python3
"""mkrats - rats.txt to the rats file of the game Galtzagorriak (RatFile,
RatFacts and RatLine in src/lib/galtzcity/rats.h).  mkrats.py rats.txt out"""
import re
import struct
import sys

src = sys.argv[1]
rats, lines = [], []


def die(no, why):
    sys.exit("%s:%d: %s" % (src, no, why))


for no, line in enumerate(open(src, encoding="ascii"), 1):
    line = line.rstrip()
    if not line or line.startswith("#"):
        continue
    m = re.fullmatch(r"rat (\w{1,9}): (\w+) (\w+) (\w+)", line)
    if m:
        rats.append([m.group(1), m.groups()[1:], len(lines), 0, no])
        continue
    m = re.fullmatch(r"\s+\[([^]]*)\] (.+)", line)
    if not m or not rats:
        die(no, "neither a rat nor a line")
    met, sent, quest, noquest, gift, again = 1, 0, 0, 0, 0, 0
    for w in m.group(1).split():
        if w.isdigit():
            met = int(w)
        elif w == "sent":
            sent = 1
        elif w == "again":
            again = 1
        elif w == "apple":
            quest = 1
        elif w == "noapple":
            noquest = 1
        elif w.startswith("gift="):
            gift = int(w[5:])
        else:
            die(no, "what is '%s'?" % w)
    text = m.group(2)
    if len(text) > 84 or text.count("|") > 2 or max(map(len, text.split("|"))) > 30:
        die(no, "too long: at most 3 lines of 30 letters, 84 in all")
    lines.append(struct.pack("<6B86s", met, sent, quest, noquest, gift, again, text.encode()))
    rats[-1][3] += 1
who = [r[0] for r in rats]
out = struct.pack("<4s2BH", b"GZR1", len(rats), 0, len(lines))
for name, friends, first, count, no in rats:
    for f in friends:
        if f not in who or f == name:
            die(no, "who is %s?" % f)
    if not 0 < count <= 32:
        die(no, "1 to 32 lines a rat")
    out += struct.pack("<10s4BH", name.encode(), *[who.index(f) for f in friends], count, first)
open(sys.argv[2], "wb").write(out + b"".join(lines))
print("mkrats: %d rats, %d lines, %d bytes" % (len(rats), len(lines), len(out) + 92 * len(lines)))
