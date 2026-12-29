#!/usr/bin/env python3
"""mkfolk - the crowds and the silences of the game Galtzagorriak.

  mkfolk.py folk.txt folk        make the folk file

The head of folk.txt tells its format.  The file (citycore.h, cc_area and
cc_folk): how many places are crowded, how many silent, how many groups; the
places, two bytes each, CC_FOLK_AREA in all; then a record for each group."""
import struct
import sys

AREA, NAME, LINE, LINES = 32, 14, 86, 5
HEADS, BODIES = "scarf cap hat hair bald".split(), "apron coat bag stick".split()


def fail(text):
    sys.exit("mkfolk: " + text)


def main(src, out):
    area, groups = {"crowd": [], "silence": []}, []
    for no, line in enumerate(open(src, encoding="ascii").read().splitlines(), 1):
        at = "%s:%d: " % (src, no)
        if not line or line[0] == "#":
            continue
        word, _, rest = line.partition(" ")
        if word in area:
            area[word] += map(int, rest.split())
        elif word == "=":
            who = []
            for p in rest.split(", "):
                name, _, look = p.strip().rpartition(" ")
                head, _, body = look.partition(".")
                if not name or len(name) >= NAME or head not in HEADS or body not in BODIES:
                    fail(at + p)
                who.append((name, len(BODIES) * HEADS.index(head) + BODIES.index(body)))
            if len(who) != 3:
                fail(at + "three, please")
            groups.append((who, []))
        elif word in "123" and groups:
            part = rest.split("|")
            if len(part) > 3 or max(map(len, part)) > 30 or len(rest) > 84:
                fail(at + "too long")
            groups[-1][1].append((int(word) - 1, rest))
        else:
            fail(at + "what is " + word)
    places = area["crowd"] + area["silence"]
    if len(places) > AREA or len(set(places)) != len(places):
        fail("too many places, or one twice")
    if any(len(l) != LINES for _, l in groups) or len(groups) >= len(places):
        fail("each group says %d things, and there are more places than groups" % LINES)
    with open(out, "wb") as f:
        f.write(struct.pack("<4B%dH" % AREA, len(area["crowd"]), len(area["silence"]), len(groups), 0,
                            *(places + [0xFFFF] * AREA)[:AREA]))
        for who, said in groups:
            f.write(bytes(l for _, l in who) + bytes(1) + b"".join(struct.pack("14s", n.encode()) for n, _ in who))
            f.write(b"".join(struct.pack("B85s", n, t.encode()) for n, t in said))
    print("mkfolk: %d crowded, %d silent, %d groups" % (len(area["crowd"]), len(area["silence"]), len(groups)))


main(*sys.argv[1:])
