#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""The title picture of Galtzagorriak: Warsaw before dawn, a golden apple for
a moon.  Shaded by Riemersma's dither along a Hilbert curve.

  mktitle.py title.pbm

The lowest 15 rows stay white: the menu goes there (flipper/gui/lotititle.c
draws it, the name and Loti on his roof).
"""
import math
import sys

W, H, GROUND = 128, 64, 48
SKY = 15                                # the name stands above it
MOON = (24, 27, 9)
Q = 16                                  # errors that are remembered
WEIGHT = [math.exp(-i * math.log(16) / (Q - 1)) for i in range(Q)]


def hilbert(n, d):
    x = y = 0
    s = 1
    while s < n:
        rx = 1 & (d // 2)
        ry = 1 & (d ^ rx)
        if ry == 0:
            if rx == 1:
                x, y = s - 1 - x, s - 1 - y
            x, y = y, x
        x += s * rx
        y += s * ry
        d //= 4
        s *= 2
    return x, y


def apple(x, y):
    """how bright the moon is at x, y; None beside it"""
    cx, cy, r = MOON
    u, v = (x - cx) / r, (y - cy) / r
    if u * u + (v + 1.05) ** 2 * 3 < 0.16 or u * u * 0.95 + v * v > 1:
        return None
    z = math.sqrt(max(0, 1 - u * u - v * v))
    return min(1, max(0, 0.45 - 0.45 * u - 0.45 * v + 0.45 * z))


def light(x, y):
    a = apple(x, y)
    if a is not None:
        return a
    if math.hypot(x - MOON[0], y - MOON[1]) < MOON[2] + 2.2:
        return 0                        # a dark ring: it stands out
    return 0.04 + 0.86 * ((y - SKY) / (GROUND - SKY)) ** 1.3


def main():
    pix = [[0] * W for _ in range(H)]   # 1: white
    err = [0.0] * Q
    for d in range(W * W):
        x, y = hilbert(W, d)
        if not SKY <= y < GROUND:
            continue
        v = light(x, y)
        a = v + sum(e * k for e, k in zip(err, WEIGHT)) / sum(WEIGHT) * 4
        o = int(a > 0.5)
        pix[y][x] = o
        err = [v - o] + err[:-1]

    dark = [[0] * W for _ in range(H)]  # the houses

    def block(x0, x1, top):
        for y in range(top, GROUND):
            for x in range(x0, x1 + 1):
                dark[y][x] = 1

    for x0, x1, top in ((0, 9, 38), (10, 17, 42), (30, 38, 40), (71, 80, 31), (82, 88, 37),
                        (89, 127, 45), (120, 123, 39),      # Loti's roof, a chimney
                        (39, 69, 41), (43, 65, 35), (48, 60, 27), (51, 57, 23),
                        (53, 55, 19), (54, 54, 15)):        # the Palace of Culture
        block(x0, x1, top)
    for y in range(SKY, GROUND):
        for x in range(W):
            if dark[y][x]:
                lit = x < 89 and y % 3 == 1 and x % 3 and (x // 3 * 7 + y * 5) % 11 < 4 and \
                    all(dark[y + j][x + i] for i, j in ((-1, 0), (1, 0), (0, -1), (0, -2))
                        if 0 <= x + i < W)
                pix[y][x] = int(lit)
            elif any(dark[y + j][x + i] for i in (-1, 0, 1) for j in (-1, 0, 1)
                     if 0 <= x + i < W and y + j < GROUND):
                pix[y][x] = 1           # an edge against the sky
    # a stalk and a leaf
    cx, cy, r = MOON
    for x, y in ((cx, cy - r + 1), (cx, cy - r), (cx + 1, cy - r - 1), (cx + 1, cy - r - 2),
                 (cx + 3, cy - r - 1), (cx + 4, cy - r - 1), (cx + 4, cy - r - 2), (cx + 5, cy - r - 2)):
        pix[y][x] = 1
    for y in range(GROUND, H):
        pix[y] = [1] * W
    with open(sys.argv[1], "wb") as f:
        f.write(b"P4\n128 64\n")
        for row in pix:
            for x in range(0, W, 8):
                f.write(bytes([sum((1 - row[x + i]) << (7 - i) for i in range(8))]))


main()
