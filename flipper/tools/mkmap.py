#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""The schematic map of Galtzagorriak: the bigger streets of the city centre
as dotted lines, and the Vistula.

  mkmap.py centre.json map.pbm

centre.json is the file mkworld.py makes the world of, so that a place's
metres, by CC_MAP to the pixel (citycore.h), fall on the same map.  The game
draws the ways Loti has walked in full over the dots (flipper/gui/lotimap.c).
The data is (c) OpenStreetMap contributors, ODbL 1.0; so is the map.
"""
import json
import math
import sys

SIZE, MAP = 64, 75                      # pixels; CC_MAP, metres to a pixel
BIG = ("primary", "secondary")
# the left bank from the north, by the boulevards along it, and how wide it is
BANK = [(52.2600, 21.0080), (52.2530, 21.0147), (52.2481, 21.0197), (52.2453, 21.0239),
        (52.2408, 21.0319), (52.2356, 21.0381), (52.2290, 21.0440), (52.2100, 21.0590)]
WIDE = 420


def main():
    with open(sys.argv[1], encoding="utf-8") as f:
        ways = json.load(f)["elements"]
    # as streets() in mkworld.py: metres from the north-west corner of them
    ways = [e for e in ways if e["type"] == "way" and e.get("geometry")
            and "highway" in e["tags"] and "name" in e["tags"]]
    pts = [p for e in ways for p in e["geometry"]]
    lat0, lon0 = max(p["lat"] for p in pts), min(p["lon"] for p in pts)
    kx = 111320 * math.cos(math.radians(lat0))

    def xy(lat, lon):
        return (lon - lon0) * kx / MAP, (lat0 - lat) * 111320 / MAP

    pix = [[0] * SIZE for _ in range(SIZE)]     # 1: black
    for e in ways:
        if e["tags"]["highway"] not in BIG:
            continue
        g = [xy(p["lat"], p["lon"]) for p in e["geometry"]]
        for (x0, y0), (x1, y1) in zip(g, g[1:]):
            flat = abs(x1 - x0) > abs(y1 - y0)
            n = int(max(abs(x1 - x0), abs(y1 - y0)) * 4) + 1
            for k in range(n + 1):
                x, y = int(x0 + (x1 - x0) * k / n), int(y0 + (y1 - y0) * k / n)
                if 0 <= x < SIZE and 0 <= y < SIZE and (x if flat else y) % 2 == 0:
                    pix[y][x] = 1
    bank = [xy(*p) for p in BANK]
    for y in range(SIZE):
        for (x0, y0), (x1, y1) in zip(bank, bank[1:]):
            if y0 <= y < y1:
                left = x0 + (x1 - x0) * (y - y0) / (y1 - y0)
                wide = WIDE / MAP * math.hypot(1, (x1 - x0) / (y1 - y0))
                for x in range(SIZE):
                    if left <= x < left + wide:
                        edge = x < left + 1 or x >= left + wide - 1
                        pix[y][x] = int(edge or (y % 4 == 1 and (x + y // 4) % 3 == 0))
    with open(sys.argv[2], "wb") as f:
        f.write(b"P4\n64 64\n")
        for row in pix:
            for x in range(0, SIZE, 8):
                f.write(bytes([sum(row[x + i] << (7 - i) for i in range(8))]))


main()
