#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""mkcolour - the phone's colour pictures of Galtzagorriak.

  mkcolour.py mktiles.py sprites.txt ctiles csprites

ctiles: 256 bytes a tile, in the order of the V_ names of view.h.  csprites: 256
bytes a sprite, 0xFF where the ground shows through.  A byte is hue << 4 | light,
as on the 8-bit Atari; the app has the palette.  The shapes are the Flipper's
(mktiles.py); greys are shaded between eight lights along the same Hilbert
curve."""
import math
import sys

GREY, GOLD, OCHRE, SKIN, RED, BLUE, GREEN, BROWN = 0, 1, 2, 3, 4, 8, 12, 15
CLEAR = 0xFF


def code(hue, light):
    return hue << 4 | max(0, min(15, int(round(light))))


def shaded(t, look):
    """look(x, y) -> (hue, light 0..14)."""
    img, err = [0] * 256, [0.0] * t["HIST"]
    for x, y in t["CURVE"]:
        hue, light = look(x, y)
        want = light / 2 + sum(e * w for e, w in zip(err, t["WEIGHT"])) / 4
        q = max(0, min(7, round(want)))
        img[y * 16 + x] = code(hue, q * 2)
        err = err[1:] + [light / 2 - q]
    return bytes(img)


def grass(t, x, y):
    return (GREEN, 4.6 + 0.8 * math.sin(x * .8 + y * .5) if t["grass"](x, y) else 2)


def pave(t, x, y):
    joint = y % 8 == 0 or (x + (y // 8) * 4) % 8 == 0
    return (GREY, (10.4 if t["pave"](x, y) else 7) - (1.6 if joint else 0))


# What stands on the street in one colour: tile name -> hue.
HUES = {"bush": GREEN, "gravel": OCHRE, "gravel2": OCHRE, "path": OCHRE, "floor": OCHRE,
        "rails": BROWN, "track_w": BROWN, "track_e": BROWN, "pipe": GREY, "brick": RED, "niche": RED, "pond": BLUE,
        "front": GOLD, "castle": RED, "palace": GOLD, "metro": BLUE, "stairs": GREY,
        "manhole": GREY, "ladder": BROWN, "chimney": RED, "skylight": BLUE,
        "apple": GOLD, "siren": BLUE, "fox": GOLD, "bread": OCHRE,
        "dandelion": GOLD, "bison": BROWN, "horse": BROWN,
        "klobuk": BROWN, "bat": BROWN, "barbara": BROWN, "ghost": BLUE,
        "wares": BLUE, "sushi": GREEN, "maki": GOLD, "wasabi": GREEN, "plastic": GREY, "dish": GOLD, "car": RED, "van": GREY}


def tile(t, f):
    name = f.__name__

    def look(x, y):
        v = f(x, y)
        clip = max(0, min(1, v))
        if name in ("pave", "pave2"):
            return pave(t, x, y)
        if name == "road":
            return (GREY, 13 if v and y == 8 else 3 if y in (0, 15) else 6)
        if name in ("lane_w", "lane_e", "cross"):
            kerb, line = (0, 15) if name == "lane_w" else (15, 0)
            if name != "cross" and x == kerb:
                return (GREY, 3)
            return (GREY, 13 if name != "cross" and v and x == line else 6)
        if name in ("road_n", "road_s"):    # a wide road along: a lane, lying down
            kerb, line = (0, 15) if name == "road_n" else (15, 0)
            return (GREY, 3 if y == kerb else 13 if v and y == line else 6)
        if name == "ring":
            a, b = 16 * f.at[0] + x - 31.5, 16 * f.at[1] + y - 31.5
            r = (a * a + b * b) ** .5
            if r > 30.5 and abs(a) > 15 and abs(b) > 15:
                return pave(t, x, y) if r > 31.5 else (GREY, 3)
            if r < 12:
                return (GREEN, 3 + 10 * clip) if r < 5 else grass(t, x, y)
            return (GREY, 3 if r < 13 else 12 if r < 14 else 13 if 21.5 < r < 22.5 and v else 6)
        if name == "ring12":
            a, b = 16 * f.at[0] + x - 95.5, 16 * f.at[1] + y - 95.5
            r = (a * a + b * b) ** .5
            if r > 94.5 and abs(a) > 15 and abs(b) > 15:
                return pave(t, x, y) if r > 95.5 else (GREY, 3)
            if r < 61:
                return grass(t, x, y)
            return (GREY, 3 if r < 62 else 12 if r < 63 else 13 if 78 < r < 79 and v else 6)
        if name == "mark":                      # a monument, or a building (mktiles.py)
            s = f.shape(x, y)
            if s == " " and f.ground == "lawn":     # light, or the leaves are lost in it
                return (GREEN, 11)
            if s == " ":
                return grass(t, x, y) if f.ground == "grass" else pave(t, x, y)
            light, dark = (globals()[h] for h in f.hues)
            return (light, 12) if s == "o" else (dark, 3 if f.ground != "lawn" else 2)
        if name == "zebra":
            return (GREY, 14 if v and 1 < y < 14 else 2 if y in (0, 15) else 5)
        if name in ("grass", "grass2"):
            return grass(t, x, y)
        if name == "tree":
            if 7 <= x <= 8 and y >= 11:
                return (BROWN, 5)
            if ((x - 7.5) ** 2 + (y - 6) ** 2) / 6.4 ** 2 > 1:
                return grass(t, x, y)
            return (GREEN, 2 + 9 * clip)
        if name in ("house", "door", "shop"):
            if y < 6:
                if name == "shop":
                    if x // 3 % 2 == 0 and 0 < y < 5:
                        return (RED, 9)
                    return (GREY, 14 if 0 < y < 5 else 2)
                return (RED, 3 + 6 * clip)
            if name == "house":
                for w in (3, 9):
                    if w <= x <= w + 3 and 8 <= y <= 12:
                        if x in (w, w + 3) or y in (8, 12):
                            return (GREY, 3)
                        return (GOLD, 13) if w == 9 else (BLUE, 9 + (12 - y) * .7)
            if name == "door" and 5 <= x <= 10 and y >= 7:
                if x in (5, 10) or y in (7, 15):
                    return (GREY, 2)
                return (GOLD, 14) if (x, y) == (8, 11) else (BROWN, 6)
            if name == "shop" and 2 <= x <= 8 and 8 <= y <= 12:
                return (BLUE, 5 + 1.3 * (x - 2))
            return (OCHRE, 2 if v < .5 else 8.5 if x > 12 else 10)
        if name == "tower":
            if x in (0, 15) or y == 15:
                return (BLUE, 2)
            if x % 4 in (1, 2) and y % 4 in (1, 2):
                return (GOLD, 13) if not v else (BLUE, 11 - y * .3)
            return (BLUE, 6 - y * .2)
        if name == "water":
            return (BLUE, 12 if x % 13 < 5 and y % 4 == 2 else 4 + 2 * math.sin((x + y) * .5))
        if name in ("bench", "lamp", "bin_"):
            if v >= 1:
                return pave(t, x, y)
            if name == "lamp" and 5 < x < 10 and 0 < y < 4:
                return (GOLD, 15)
            return (BROWN, 4 + 6 * v) if name == "bench" else (GREY, 3 + 5 * v)
        if name == "column":                    # a green cap, bills of two colours
            if y < 4 or y > 13:
                return (GREEN, 4) if not v else pave(t, x, y)
            if x < 3 or x > 12:
                return pave(t, x, y)
            if x in (3, 12):
                return (GREY, 3)
            if 5 <= y <= 9 and 5 <= x <= 10:
                return (GOLD, 13) if v else (RED, 7)
            return (OCHRE, 13) if v else (BLUE, 5)
        if name in ("tram", "tram2", "sits"):   # yellow, a red roof, black glass
            ink = [i for i in range(16) if not f(i, y)]
            if y == 15 and v or y < 4 and v or v and (x < ink[0] if name != "tram2" else x > ink[-1]):
                return pave(t, x, y)
            if v:
                return (GOLD, 13)
            return (RED, 8) if y in (4, 5) else (GREY, 2)
        if name in ("sushi", "maki", "wasabi", "plastic") and v:    # on the belt, not on a floor
            return (GREY, 15)
        if name in HUES:
            return (HUES[name], 3 + 10 * clip)
        return (OCHRE, 2 + 11 * clip)

    return shaded(t, look)


def mask_inner(rows, x, y):
    """Is this ink of the liquid, with glass on both sides of it?"""
    return "." in rows[y][:x] and "." in rows[y][x + 1:]


def sprite(name, rows, mask):
    img = bytearray([CLEAR] * 256)
    for y in range(16):
        for x in range(16):
            if not mask[y][x]:
                continue
            ch = rows[y][x]
            if ch == " ":
                c = code(GREY, 0)
            elif name.startswith("Loti"):       # a red-clad imp
                if ch == ".":
                    c = code(SKIN, 12) if y < 10 else code(GREY, 14)
                elif 5 <= y <= 8:
                    c = code(BROWN, 6)          # the beard
                else:
                    c = code(RED, 8 if x < 8 else 6)
            elif name == "Amarena":             # dark red glass, a pale label, a cherry
                if ch == ".":
                    c = code(GREY, 14)
                else:
                    c = code(GOLD, 12) if y < 6 else code(RED, 9 if y in (10, 11) else 5)
            elif name in ("Hot dog truck", "Falafel truck"):    # what it sells is on the roof
                dog = name[0] == "H"
                if ch == "#":
                    c = code(RED, 9) if dog and y == 2 else code(GREY, 2)
                elif y < 4:
                    c = code(GOLD, 11) if dog else code(BROWN, 8)
                elif x > 11 and y in (6, 7):
                    c = code(BLUE, 12)          # the windscreen
                elif y == 7:
                    c = code(GREY, 14)          # the hatch
                elif y > 13:
                    c = code(GREY, 10)
                else:
                    c = code(RED, 11) if dog else code(GREEN, 10)
            elif name == "Soy bar":             # a green wrapper, a cream stripe
                c = code(GREEN, 6 if x % 5 else 9) if ch == "#" else code(GOLD, 14)
            elif name == "Empty bottle":        # green glass, and light through it
                c = code(GREEN, 5) if ch == "#" else code(GREEN, 13)
            elif name == "Flask":               # clear glass, a bright green in it
                if y < 4:
                    c = code(BROWN, 6)          # the cork
                elif ch == ".":
                    c = code(GREEN, 14) if (y, x) == (12, 7) else code(GREY, 14)
                else:
                    c = code(GREEN, 10) if y in (9, 10, 11, 12, 13) and mask_inner(rows, x, y) else code(GREY, 7)
            elif name == "Cantore Valutor":     # a green eyeshade, a black tie
                if ch == ".":
                    c = code(SKIN, 12) if y < 12 else code(GREY, 14)
                elif y in (2, 3):
                    c = code(GREEN, 9 if y == 2 else 6)
                else:
                    c = code(BROWN, 4) if y < 12 else code(GREY, 3)
            elif ch == ".":
                c = code(GOLD, 13)
            else:
                c = code(OCHRE, 7 if (x + y // 2) % 4 else 4)
            img[y * 16 + x] = c
    return bytes(img)


def main():
    if len(sys.argv) != 5:
        sys.exit(__doc__)
    with open(sys.argv[1]) as f:
        source = f.read().rsplit("\nmain()", 1)[0]
    t = {"__name__": "mktiles"}
    exec(compile(source, sys.argv[1], "exec"), t)
    names, raw = [], []
    with open(sys.argv[2]) as f:
        for line in f:
            line = line.rstrip("\n")
            if line.startswith("="):
                names.append(line[1:].strip())
                raw.append([])
            elif raw:
                raw[-1].append(line)
    shapes = t["sprites"](sys.argv[2])
    with open(sys.argv[3], "wb") as f:
        f.write(b"".join(tile(t, fn) for fn in t["TILES"]))
    pictures = []
    for name, rows, (_, mask) in zip(names, raw, shapes):
        rows = [(r + " " * 16)[:16] for r in (rows + [""] * 16)[:16]]
        pictures.append(sprite(name, rows, mask))
    with open(sys.argv[4], "wb") as f:
        f.write(b"".join(pictures))
    print("mkcolour: %d tiles, %d sprites" % (len(t["TILES"]), len(pictures)))


main()
