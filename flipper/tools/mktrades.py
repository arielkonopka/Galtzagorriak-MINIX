#!/usr/bin/env python3
"""mktrades - who swaps what for what in the game Galtzagorriak.

  mktrades.py source-dir says.h trades        make the trades file

Reads trades.txt (its head tells the format), the numbers in citycore.h, the
lines in says.h and the places in warsaw.world.  It then plays the graph: from
what the city gives again and again (START), following only swaps that can be
repeated, every thing must be reachable, every swap must be possible, and
whatever Loti gets must lead somewhere.  Otherwise there is no file.

The file: 256 times 2 bytes, the first row of each guest (0: he has none),
then rows of 16 bytes (CcTrade), a guest's own row first.  Row 0 is empty."""
import os
import re
import struct
import sys

START = {"BREAD", "BEER", "WINE", "DANDELION"}
DUST = ("JAR", {"BREAD", "BEER", "WINE", "DANDELION", "KEY", "MEGAPHONE"}, "FORM")   # cc_dust
USED = {"PASSPORT"}                             # has a use of its own, on a roof
FLAGS = {"slot": 1, "formal": 2, "once": 4, "clothes": 8}
SORTS = ["", "coins", "dollars", "pebbles", "absurd", "life", "skill", "pierog"]
NONE = 255


def fail(text):
    sys.exit("mktrades: " + text)


def numbers(src):
    text = open(os.path.join(src, "citycore.h")).read()
    who = {m[1]: int(m[2]) for m in re.finditer(r"#define CC_(\w+)\s+(\d+)\b", text)}
    body = re.sub(r"/\*.*?\*/", "", re.search(r"enum \{ (CCI_WINE.*?)CCI_KINDS", text, re.S)[1], flags=re.S)
    return who, {n.strip()[4:]: i for i, n in enumerate(body.split(",")) if n.strip()}


def read(src, who, item, say):
    guests, cur = {}, None
    for no, line in enumerate(open(os.path.join(src, "trades.txt")), 1):
        f = line.split("#")[0].split()
        if not f:
            continue
        try:
            if f[0][0] == "@":
                name, hello, wants = f
                cur = guests.setdefault(name[1:], [])
                if cur:
                    fail("trades.txt:%d: %s is there twice" % (no, name))
                cur.append((who[name[1:]], NONE, NONE, 0, 0, 0, NONE, 0, say[hello], say[wants]))
                continue
            take, give, extra, text = f
            flags = sort = many = 0
            sign = NONE
            for x in extra.split("+") if extra != "-" else []:
                m = re.fullmatch(r"([a-z]+)(\d*)", x)
                if m[1] == "sign":
                    sign = int(m[2])
                elif m[1] in FLAGS:
                    flags |= FLAGS[m[1]]
                elif sort:
                    fail("trades.txt:%d: two rewards" % no)
                else:
                    sort, many = SORTS.index(m[1]), int(m[2] or 0)
            cur.append((cur[0][0], item[take], NONE if give == "-" else item[give], flags, sort, many,
                        sign, 0, say[text], 0))
        except (KeyError, ValueError, TypeError) as e:
            fail("trades.txt:%d: %r" % (no, e))
    return guests


def check(guests, item, world):
    name = {i: n for n, i in item.items()}
    n = struct.unpack_from("<H", world, 4)[0]
    there = {world[16 + 20 * i + 7] for i in range(n)}
    edges = []
    for g, rows in guests.items():
        if rows[0][0] not in there:
            fail("%s is nowhere in the city" % g)
        if not 2 <= len(rows) <= 6:
            fail("%s: one to five swaps" % g)
        if len({r[1] for r in rows}) != len(rows):
            fail("%s takes one thing in two ways" % g)
        edges += [(g, name[r[1]], name.get(r[2]), r[3] & FLAGS["once"], r[6]) for r in rows[1:]]
    have, size = set(START), 0
    while len(have) != size:
        size = len(have)
        have |= {give for _, take, give, once, _ in edges if take in have and give and not once}
        if DUST[0] in have and have & DUST[1]:
            have.add(DUST[2])
    for g, take, give, _, _ in edges:
        if take not in have:
            fail("%s wants %s, which nobody can bring" % (g, take))
    takes = {t for _, t, _, _, _ in edges} | USED
    for _, _, give, _, _ in edges:
        if give and give not in takes:
            fail("%s leads nowhere" % give)
    if len({s for *_, s in edges if s != NONE}) < 4:
        fail("somebody does not sign the list")
    fork = {t: sum(e[1] == t for e in edges) for t in sorted(takes)}
    print("mktrades: %d guests, %d swaps, all can be made; ways from each thing: %s" %
          (len(guests), len(edges), ", ".join("%s %d" % (t.lower(), c) for t, c in fork.items())))


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    src = sys.argv[1]
    who, item = numbers(src)
    say = {m[1]: int(m[2]) for m in re.finditer(r"#define SAY_(\w+) (\d+)", open(sys.argv[2]).read())}
    guests = read(src, who, item, say)
    check(guests, item, open(os.path.join(src, "warsaw.world"), "rb").read())
    first, rows = [0] * 256, [bytes(16)]
    for g in guests.values():
        first[g[0][0]] = len(rows)
        rows += [struct.pack("<8B2H4x", *r) for r in g]
    open(sys.argv[3], "wb").write(struct.pack("<256H", *first) + b"".join(rows))


main()
