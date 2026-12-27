#!/usr/bin/env python3
"""mktiles - the pictures of the game Galtzagorriak (src/lib/galtzcity).

  mktiles.py sprites.txt tiles sprites [sheet.pbm]

tiles: 32 bytes a tile, 16 rows of two bytes, MSB left, 1 is ink, in the
order of the V_ names of view.h.  sprites: 64 bytes each, the picture and
then its mask.  A tile is a function that gives the light of a pixel, 0 to 1;
0 and 1 stay as they are, greys are shaded by Riemersma's method: the error
is carried along a Hilbert curve, with 16 steps of memory."""
import struct
import sys

HIST = 16


def hilbert(n, d):
    x = y = 0
    s = 1
    while s < n:
        rx = 1 & (d // 2)
        ry = 1 & (d ^ rx)
        if ry == 0:
            if rx:
                x, y = s - 1 - x, s - 1 - y
            x, y = y, x
        x, y = x + s * rx, y + s * ry
        d //= 4
        s *= 2
    return x, y


CURVE = [hilbert(16, d) for d in range(256)]
WEIGHT = [16 ** (i / (HIST - 1)) / 16 for i in range(HIST)]


def shade(f):
    ink, err = [[0] * 16 for _ in range(16)], [0.0] * HIST
    for x, y in CURVE:
        v = f(x, y)
        if v <= 0 or v >= 1:
            ink[y][x] = int(v <= 0)
            continue
        want = v + sum(e * w for e, w in zip(err, WEIGHT)) / 4
        ink[y][x] = int(want < 0.5)
        err = err[1:] + [v - (0 if want < 0.5 else 1)]
    return ink


def box(x, y, x0, y0, x1, y1):
    return x0 <= x <= x1 and y0 <= y <= y1


def edge(x, y, x0, y0, x1, y1):
    return box(x, y, x0, y0, x1, y1) and (x in (x0, x1) or y in (y0, y1))


def ball(x, y, cx, cy, r):
    return ((x - cx) ** 2 + (y - cy) ** 2) / (r * r)


# ---- the ground ----
def pave(x, y):
    return 0 if (x, y) in ((3, 12), (4, 12), (5, 12), (3, 11), (11, 4), (12, 4), (12, 3)) else 1


def pave2(x, y):
    return 0 if (x, y) in ((7, 7), (8, 7), (15, 9), (1, 2), (2, 2)) else 1


def road(x, y):
    if y in (0, 15):
        return 1 if y == 15 else 0
    return 1 if y == 8 and 3 <= x <= 10 else (1 if (x * 7 + y * 5) % 37 == 0 else 0)


def zebra(x, y):
    return 0 if y == 0 else 1 if y == 15 or x % 5 in (1, 2, 3) and 1 < y < 14 else 0


def grass(x, y):
    return 0 if (x, y) in ((2, 3), (3, 2), (4, 3), (10, 9), (11, 8), (12, 9), (6, 13)) else 1


def grass2(x, y):
    return 0 if (x, y) in ((8, 4), (7, 3), (9, 3), (3, 11), (2, 10), (13, 13)) else 1


def path(x, y):
    return 0 if (x * 5 + y * 11) % 23 == 0 else 1


def floor(x, y):
    return 0 if (x == 0 or y == 0) and (x + y) % 2 == 0 else 1


def rails(x, y):
    if y in (4, 11):
        return 1
    if y in (3, 5, 10, 12):
        return 0
    return 1 if x % 5 in (1, 2) and 1 < y < 14 else 0


def niche(x, y):
    return 0.42 - y * 0.02


def walk(x, y):
    return 0 if (x + 5 * y) % 13 == 0 else 1 if y % 8 else 0.6


def gravel(x, y):
    return 0 if (x * 7 + y * 3) % 29 == 0 else 1


def gravel2(x, y):
    return 0 if (x * 3 + y * 13) % 31 == 0 or y == 8 and x % 3 == 0 else 1


# ---- ways to another level: one walks on them ----
def stairs(x, y):
    if edge(x, y, 0, 0, 15, 15):
        return 0
    return 1 if (y - 1) % 3 == 0 and x > (y - 1) // 3 * 2 + 1 else 0


def manhole(x, y):
    r = ball(x, y, 7.5, 7.5, 6.8)
    return 1 if r > 1 else 0 if r > 0.72 else (x + y) % 3 and 1 or 0


def pipe(x, y):
    if x in (5, 10):
        return 0
    if 5 < x < 10:
        return 0 if y % 6 == 0 else 1 if x < 8 else 0.5
    return 0 if y % 6 == 0 and 3 <= x <= 12 else 1


def ladder(x, y):
    return 0 if x in (4, 5, 10, 11) or y % 4 == 1 and 4 < x < 11 else 1


# ---- solid things ----
def house(x, y):
    if y < 6:
        return 0 if y == 0 or y == 5 else 0.35 + 0.05 * y
    if x == 0 or y == 15:
        return 0
    for w in (3, 9):
        if edge(x, y, w, 8, w + 3, 12):
            return 0
        if box(x, y, w, 8, w + 3, 12):
            return 1
    return 0.93 if x > 12 else 1


def tower(x, y):
    if x in (0, 15) or y == 15:
        return 0
    return 1 if x % 4 in (1, 2) and y % 4 in (1, 2) and (x // 4 * 3 + y // 4 * 5) % 4 else 0


def door(x, y):
    if y < 6:
        return house(x, y)
    if edge(x, y, 5, 7, 10, 15):
        return 0
    if box(x, y, 6, 8, 9, 14):
        return 0 if (x, y) == (8, 11) else 0.55
    return 0 if y == 15 else 1


def shop(x, y):
    if y < 6:
        return 0 if y in (0, 5) or x // 3 % 2 else 1
    if edge(x, y, 1, 7, 9, 13) or edge(x, y, 11, 7, 14, 15) or y == 15:
        return 0
    if box(x, y, 2, 8, 8, 12):
        return 0.45 + 0.07 * (x - 2)
    return 1


def tree(x, y):
    if box(x, y, 7, 11, 8, 15):
        return 0
    r = ball(x, y, 7.5, 6, 6.4)
    if r > 1:
        return 1
    if r > 0.8:
        return 0
    return max(0.12, min(0.98, 1.05 - ball(x, y, 4, 3, 11)))


def bush(x, y):
    r = min(ball(x, y, 4.5, 10, 4.4), ball(x, y, 11, 10, 4.4), ball(x, y, 8, 7, 4.4))
    return 1 if r > 1 else 0 if r > 0.75 else 0.75 - 0.05 * (y - 4)


def lamp(x, y):
    if box(x, y, 7, 5, 8, 14) or box(x, y, 5, 15, 10, 15) or edge(x, y, 5, 0, 10, 4):
        return 0
    return 1


def bin_(x, y):
    if edge(x, y, 4, 5, 11, 15) or box(x, y, 3, 4, 12, 4) or box(x, y, 6, 2, 9, 3):
        return 0
    return 0.7 if box(x, y, 5, 6, 10, 14) and x % 2 else 1


def bench(x, y):
    if y in (6, 9) and 1 <= x <= 14 or x in (2, 13) and 6 <= y <= 13:
        return 0
    return 0.6 if y in (7, 8) and 2 < x < 13 else 1


def pond(x, y):
    r = ball(x, (y - 8) * 1.25 + 8, 7.5, 8, 7.6)
    return 1 if r > 1 else 0 if r > 0.85 else 0.25 + 0.5 * ((x + 2 * y) % 9 < 3)


def pillar(x, y):
    if edge(x, y, 4, 0, 11, 15):
        return 0
    return 1 - (x - 4) * 0.11 if box(x, y, 5, 1, 10, 14) else floor(x, y)


def metro(x, y):
    rows = ("#.....#", "##...##", "#.#.#.#", "#..#..#", "#.....#", "#.....#")
    if edge(x, y, 2, 1, 12, 10):
        return 0
    if box(x, y, 3, 2, 11, 9):
        return 1 if box(x, y, 4, 3, 10, 8) and rows[y - 3][x - 4] == "#" else 0
    return 0 if box(x, y, 7, 11, 8, 15) else 1


def brick(x, y):
    if y % 4 == 3 or (x + (y // 4 % 2) * 4) % 8 == 7:
        return 1
    return 0


def water(x, y):
    return 0 if y in (0, 15) else 1 if (x + (y // 4) * 6) % 13 < 5 and y % 4 == 2 else 0.12


def chimney(x, y):
    if edge(x, y, 3, 4, 12, 15) or box(x, y, 2, 3, 13, 4):
        return 0
    if box(x, y, 4, 5, 11, 14):
        return 0.8 - 0.07 * (x - 4)
    return 1


def antenna(x, y):
    if x == 7 or y == 3 and 2 <= x <= 12 or y == 6 and 3 <= x <= 11 or y == 9 and 5 <= x <= 9:
        return 0
    return 0 if y == 15 and 4 <= x <= 10 else 1


def skylight(x, y):
    if edge(x, y, 1, 3, 14, 13) or x in (5, 10) and 3 <= y <= 13:
        return 0
    return 0.85 - 0.05 * (x + y - 4) / 2 if box(x, y, 2, 4, 13, 12) else 1


def gap(x, y):                      # over the edge of a roof
    if y in (0, 1) or y == 3:
        return 0
    return 1 if y == 2 else 1 if x % 5 == 2 and y % 5 == 1 else 0


def apple(x, y):
    if (x, y) in ((8, 1), (8, 2), (9, 0), (10, 1), (11, 1), (10, 2)):
        return 0
    if edge(x, y, 2, 13, 13, 15):
        return 0
    r = ball(x, y, 7.5, 7.5, 5.4)
    return 1 if r > 1 else 0 if r > 0.8 else max(0.15, 1.1 - ball(x, y, 5, 5, 8))


SIREN = ("  #    ###      ", "  #   #####     ", "  #   #...#     ", "  #   #.#.#     ",
         "  #    ...  ### ", " ### ####  #.#.#", "  ########## # #", "  ## ####  #.#.#",
         "     ####  ## ##", "    ######  ### ", "    #.#.#.#     ", "     #.#.#.# #  ",
         "      #.#.#.### ", "       ####  ## ", "  ############  ", " ############## ")


KLOBUK = ("  .    .    .   ", "    .    .    . ", "         ###    ", " .      #####  .",
          "        ##o##   ", "  #   . #####   ", " ###    ####  . ", " ####  #####    ",
          " ###########  . ", "  ##########    ", "  #o#######   . ", " . ##o####      ",
          "    #####  .    ", "  .  # #      . ", "     # #  .     ", " ############## ")


GIEWONT = ("     ##         ", "    #####       ", "   #######      ", "   ##ooooo   #  ",
           "   #######   #  ", "   ##o#o##   #  ", "    #####   ### ", "   #######   #  ",
           "  #########o##  ", "  ##o###o#####  ", "  ##o###o##  #  ", "  #########  #  ",
           "   ###o###   #  ", "   ###o###   #  ", "  ####o####  #  ", " ############## ")
SKARBNIK = ("     ####       ", "    ######      ", "   ########     ", "    #o##o#      ",
            "    ######      ", "   #oooooo#     ", "   ##oooo###    ", "  ###oooo####   ",
            "  ####oo## ##   ", "  ########  #   ", "  ########  ### ", "   ######  #   #",
            "   ######  # # #", "   ##  ##  #   #", "   ##  ##   ### ", " ############## ")
TWARDOWSKI = ("  ####          ", " ##       ##    ", "##       ####   ", "##       #o###  ",
              " ##      ####   ", "  ####  ######  ", "       ######## ", " # #   ##o##o## ",
              " ###   ######## ", "##o##   ######  ", " #######  ##    ", " ########### ## ",
              "  ############# ", "   #########    ", "    #   #       ", " ############## ")

LUCE = ("    #####       ", "   #     #      ", "   # # # ###    ", "   #     # ##   ",
        "    #   #   ##  ", "   ########  #  ", "  ## ## ## ###  ", " ## #  ##  ##   ",
        " ##  ####   #   ", "  ########  ##  ", "    ######   #  ", "   ########  ## ",
        "  ###   ####    ", " ###      ###   ", " ##        ###  ", " ############## ")
BOTTLE = ("                ", "       ##       ", "       ##       ", "       ##       ",
          "      ####      ", "      #  #      ", "      ####      ", "      #  #      ",
          "      ####      ", " ############## ", " #  #  #  #  ## ", " ############## ",
          " ## #  #  #  #  ", " ############## ", " #  #  #  #  ## ", " ############## ")

BAT = ("   #        #   ", "   ##      ##   ", "   ##########   ", "   ##########   ",
       "   #  ####  #   ", "   ##########   ", "    ###  ###    ", "  ############  ",
       " ############## ", " ############## ", " ############## ", " ############## ",
       " #### #### #### ", " ###  #  #  ### ", " ##  ##  ##  ## ", " ############## ")
BARBARA = ("   #        #   ", "   ##      ##   ", "   ##########   ", "  ############  ",
           "  ##  ####  ##  ", "  ############  ", " #### #  # #### ", " ##  ######  ## ",
           " # ########## # ", "  ####    ####  ", "   ####  ####  #", "   ########## ##",
           " ############## ", " #            # ", " # #  #  #  # # ", " ############## ")
CASTLE = ("#  ##  ##  ##  #", "################", "##  ########  ##", "##### ## #######",
          "####      ######", "###  #     #####", "##         #####", "##  ##     #####",
          "#####     ######", "####      ######", "###       ######", "###        #####",
          "##          ####", "# # # # # # # # ", " # # # # # # # #", "################")
PALACE = ("       ##       ", "     ######     ", "   ####  ####   ", " ############## ",
          "################", " #  #  ##  #  # ", " #  #      #  # ", " #  #  ##  #  # ",
          " #  #  ### #  # ", " #  #  # # #  # ", " #  #  #   #  # ", " #  # ##   #  # ",
          " #  # ##   #  # ", " #  #      #  # ", "################", "################")
FOX = ("  #      #      ", "  ##    ##      ", "  ########    # ", "  ########   ###",
       "  # #### #   ###", "  ########   ###", "   ######    ###", "  # #  # #   ###",
       "     ##     ####", "    #####   ### ", "   ######## ### ", "   ###########  ",
       "   ##########   ", "   ##  #####    ", "   ##  #####    ", "   ## ########  ")

ANATOL = ("                ", "     ######     ", "    ########    ", "   ##########   ",
          "    #      #    ", "    # #  # #    ", "    #      #    ", "    # #### #    ",
          "     #    #     ", "    ########    ", "   ## #### ##   ", "   ##  ##  #### ",
          "   ##  ##    ###", "    ########    ", "    ###  ###    ", " ############## ")
HORSE = ("    # #         ", "   #####        ", "  ## ####       ", " ########       ",
         "##### ####      ", "###   #####     ", "      ######### ", "      ##########",
         "      ##########", "      ######## #", "      ######## #", "      ## # ##   ",
         "      ## # ##   ", "      #  #  #   ", "      ## ## ##  ", " ############## ")
BREAD = (" #            # ", " #            # ", "################", " #    ##      # ",
         " #   #  #     # ", " #  ######    # ", "################", " # ##    ##   # ",
         " # #  ##  #   # ", " # # # ## #   # ", " # # ## # #   # ", " # #  ##  #   # ",
         "################", " #  ######    # ", " #            # ", " ############## ")
BISON = ("                ", "#     # #     # ", "## # ## ## # ## ", " #####   #####  ",
         " # # #   # # #  ", " #####   #####  ", " #####   #####  ", "  # #     # #   ",
         "  ###     ###   ", "################", "# ## ## ## ## ##", "## ## ### ## ## ",
         " ###### ####### ", "## ## ## ### ## ", "  ############  ", "                ")
HILARY = ("   ##########   ", "  ############  ", " ####      #### ", " ###  ####  ### ",
          " ##  ######  ## ", " ##  # ## #  ## ", " ##  ######  ## ", " ##  ##  ##  ## ",
          " ##   ####   ## ", " ##  ######  ## ", " ## ######## ## ", " ## ## ## ## ## ",
          " ## ######## ## ", " ##  ##  ##  ## ", " ##  ##  ##  ## ", " ############## ")
MATTI = ("                ", "    #      #    ", "    ##    ##    ", "    ########    ",
         "    # #### #    ", "    ########    ", "     ##  ##     ", "  #  ######  #  ",
         " ##  ######  ## ", " ############## ", " ## ######## ## ", " #   ######   # ",
         "     ######     ", "     ##  ##     ", "    ###  ###    ", " ############## ")
VALUTOR = ("################", "# # #  ## #  # #", "################", "#              #",
           "#  ###    ###  #", "# #      #     #", "#  ##     ##   #", "#    #      #  #",
           "# ###    ###   #", "#              #", "################", "##    ####    ##",
           "##    #  #    ##", "##    ####    ##", "################", "################")
SEBASTIAN = ("     ######     ", "    ########    ", "   ##########   ", "    #      #    ",
             "    # #  # #    ", "    #      #    ", "    #  ### #    ", "     ######     ",
             "   ## #  # ##   ", "  # ## ## ## #  ", "  # ## ## ## #  ", "  # ## ## ## #  ",
             "    ########    ", "    # ## # #    ", "    # ## # #    ", " ############## ")
TRAM = ("            ## #", "             #  ", "            # # ", "  ##############",
        " ###############", " #              ", " # #### #### ###", " # #  # #  # #  ",
        " # #  # #  # #  ", " # #### #### ###", " #              ", " ###############",
        " # ## ## ## ## #", " ###############", "    ###    ###  ", "################")
TRAM2 = ("# ##            ", " #              ", "# #             ", "############### ",
         "################", "              ##", "# #### ######  #", "# #  # #    #  #",
         "# #  # #    #  #", "# #### #    #  #", "       #    # ##", "################",
         "# ## ## ## ## ##", "############### ", " ###    ###     ", "################")
JANUSZ = ("################", "#              #", "# #  #   #  #  #", "#  ###   ###   #",
          "#              #", "################", " #            # ", " # ####  #### # ",
          " # #  #  #  # # ", " # #  #  #  # # ", " # ####  #  # # ", " #       # ## # ",
          " # ####  #  # # ", " # #  #  #  # # ", " # #  #  #  # # ", "################")
HIPSTER = ("     ######     ", "    ########    ", "   ##########   ", "   ##########   ",
        "    #      #    ", "   ### ## ###   ", "   # # ## # #   ", "   ####  ####   ",
        "    ########    ", "    ########    ", "     ######     ", "   # ###### #   ",
        "  ## # ## # ##  ", "  ## ## # # ##  ", "     ### ###    ", " ############## ")
CLIPS = ("                ", "      ####      ", "     #    #     ", "     # ## #     ",
        "     # ## #     ", "     # ## #     ", "     #  # #     ", "      ### #     ",
        " ############## ", " #            # ", " ############## ", " #  ##    ##  # ",
        " #  ##    ##  # ", " #  ##    ##  # ", " #            # ", "################")
WIRE = ("                ", "                ", "     ######     ", "   ## #  # ##   ",
        "  # #  ##  # #  ", "  #  ##  ##  #  ", " # ## #  # ## # ", " ##  #    #  ## ",
        " # ## #  # ## # ", " ##  # ## #  ## ", "  # # #  # # #  ", "  #  # ## #  #  ",
        "   ## #  # ##  #", "     ######   ##", "        ######  ", "################")
BULB = ("                ", "  # #      ###  ", " #   #      #   ", "  ###       #   ",
        " #####  ######  ", "  ###  ##  # #  ", " #   #  # #   # ", "  # #   ##    # ",
        "      ####     #", "     #  # #    #", "    #   #  #   #", "    #  #   #    ",
        "    #      #    ", "     #    #     ", "      ####      ", "################")
FRANCIS = ("                ", "                ", "     ######     ", "   ##  ##  ##   ",
        "  # #  ##  # #  ", "  #  ######  #  ", " # ##  ##  ## # ", " ##    ##    ## ",
        " #  ########  # ", " # #   ##  # ###", " ########### # #", " #          #  #",
        "  ############ #", "  ###    ###  # ", "  ###    ###    ", "################")
DANDELION = ("   # #          ", "  #####    # #  ", " #######  ##### ", "  ##### ####### ",
        "   # #   #####  ", "    #     # #   ", "    #      #    ", "    #  # # #    ",
        "  # #  #####    ", " ##  # #######  ", "  ## #  #####   ", "   ###   # #    ",
        " #  ##  # #  #  ", " ## ## ## # ##  ", "  #########  #  ", "################")
ZBYSZEK = ("     ######     ", "    #      #    ", "   #  #      #  ", "   #         #  ",
        "   # ##  ##  #  ", "   #    #    #  ", "    # ####  #   ", "  ## ###### ##  ",
        " ##  ######  ## ", " ## ######## ## ", " ## ######## ## ", "    ########    ",
        "    ### ####    ", "    ##   ###    ", "   ###   ###    ", "################")
GRATE = ("################", "#              #", "# ## ## ## ##  #", "# ## ## ## ##  #",
        "################", "# ## ## ## ##  #", "# ## ## ## ##  #", "# ## ## ## ##  #",
        "# ## ## ## ##  #", "# ## ## ## ##  #", "################", "# ## ## ## ##  #",
        "# ## ## ## ##  #", "#              #", "################", "################")
HAIRY = ("   ##########   ", "  ############  ", " ####      #### ", " ###        ### ",
        " ### ##  ## ### ", " ###    #   ### ", " #### #### #### ", " ############## ",
        " ### ###### ### ", " ## ######## ## ", " ## ######## ## ", " #  ########  # ",
        " #  ### ####  # ", "    ##   ###    ", "   ###   ###    ", "################")
TOLEK = ("    #######     ", "   #########    ", "  ###     ###   ", "  ## # # # ##   ",
         "  ##       ##   ", "  ### ### ###   ", "   ##     ##    ", "   # ##### #    ",
         "  ## # # # ##   ", " ##  #####  ##  ", " ## # # # # ##  ", " ##  #####  ##  ",
         "    ### ###     ", "    ##   ##     ", "   ###   ###    ", "  ####   ####   ")
STEELMAN = ("                ", "     ######     ", "     ## # #     ", "      #  #      ",
            "       ##       ", " ############## ", " # ##  ##  ## # ", " #  ## ## ##  # ",
            " ##  ######  ## ", "  ##  # ##  ##  ", "   #   ##   #   ", "     ######     ",
            "     # ## #     ", "    ##  # ##    ", "    # # ## #    ", "   ###   ####   ")
MOLE = ("                ", "   #        #   ", "    ########    ", "   ##########   ",
        "  ### #### ###  ", "  ##  #  #  ##  ", "  ###  ##  ###  ", "  ##   ##   ##  ",
        "   ##      ##   ", " ############## ", "## ##########  #", "# ###      ### #",
        "  ##        ##  ", "  ###      ###  ", "   ##########   ", " ####      #### ")
SPADE = ("                ", "      ####      ", "      #  #      ", "      ####      ",
        "       ##       ", "       ##       ", "       ##       ", "       ##       ",
        "       ##       ", "    ########    ", "    #      #    ", "    # #  # #    ",
        "    # #  # #    ", "    #      #    ", "     #    #     ", "################")
ROMEK = ("                ", "    ######      ", "   ########     ", "  ##########    ",
         "   #      #     ", "   # #  # #     ", "   #      #   ##", "    # ## #   ###",
         "   ######## ##  ", "  #### ######   ", " ## ##### ###   ", " # #### ##  #   ",
         "   ## # ##      ", "   ########     ", "    ##  ##      ", "################")
BISON_OUT = ("  #  ####       ", "  ##########    ", " ############## ", " # ########### #",
             " ############# #", "  ### ##  ##    ", "      ##  ##    ", "                ",
             "  #  ####       ", "  ##########    ", " ############## ", " # ########### #",
             " ############# #", "  ### ##  ##    ", "      ##  ##    ", "                ")


def art(rows):
    return lambda x, y: 0 if rows[y][x] == "#" else 1


def siren(x, y):
    return 0 if SIREN[y][x] == "#" else 1


def klobuk(x, y):           # with rain: an o is the paper inside it
    return 0 if KLOBUK[y][x] in "#." else 1


# view.h has the same order
TILES = [pave, pave2, road, zebra, grass, grass2, path, floor, rails, niche, walk,
         gravel, gravel2, stairs, manhole, pipe, ladder,
         house, tower, door, shop, tree, bush, lamp, bin_, bench, pond, pillar, metro,
         brick, water, chimney, antenna, skylight, gap, apple, siren, klobuk,
         art(GIEWONT), art(SKARBNIK), art(TWARDOWSKI), art(LUCE), art(BOTTLE),
         art(BAT), art(BARBARA), art(CASTLE), art(PALACE), art(FOX),
         art(ANATOL), art(HORSE), art(BREAD),
         art(BISON), art(HILARY), art(MATTI), art(VALUTOR),
         art(SEBASTIAN), art(TRAM), art(TRAM2), art(JANUSZ), art(HIPSTER), art(CLIPS), art(WIRE),
         art(BULB), art(FRANCIS), art(DANDELION), art(ZBYSZEK), art(GRATE),
         art(TOLEK), art(STEELMAN), art(MOLE), art(SPADE), art(ROMEK),
         art(BISON_OUT), art(HAIRY)]


def pack(rows):
    return b"".join(struct.pack(">H", sum(b << 15 - i for i, b in enumerate(r))) for r in rows)


def sprites(path):
    out, cur = [], None
    for line in open(path):
        line = line.rstrip("\n")
        if line.startswith("="):
            cur = []
            out.append((line[1:].strip(), cur))
        elif cur is not None:
            cur.append(line)
    res = []
    for name, rows in out:
        while len(rows) > 16 and not rows[-1].strip():
            rows.pop()
        if len(rows) > 16 or max(map(len, map(str.rstrip, rows))) > 16:
            sys.exit("mktiles: %s is larger than 16x16" % name)
        rows = [(r + " " * 16)[:16] for r in rows + [""] * (16 - len(rows))]
        own = [[c != " " for c in r] for r in rows]
        mask = [[int(any(own[j][i] for j in range(max(0, y - 1), min(16, y + 2))
                         for i in range(max(0, x - 1), min(16, x + 2))))
                 for x in range(16)] for y in range(16)]
        res.append(([[int(c == "#") for c in r] for r in rows], mask))
    return res


def main():
    if len(sys.argv) < 4:
        sys.exit(__doc__)
    tiles, spr = [shade(f) for f in TILES], sprites(sys.argv[1])
    open(sys.argv[2], "wb").write(b"".join(map(pack, tiles)))
    open(sys.argv[3], "wb").write(b"".join(pack(b) + pack(m) for b, m in spr))
    if len(sys.argv) > 4:
        cells = tiles + [b for b, _ in spr]
        rows = -(-len(cells) // 12)
        with open(sys.argv[4], "w") as f:
            f.write("P1\n%d %d\n" % (12 * 18, rows * 18))
            for y in range(rows * 18):
                for x in range(12 * 18):
                    n = y // 18 * 12 + x // 18
                    ok = n < len(cells) and x % 18 < 16 and y % 18 < 16
                    f.write("%d " % (cells[n][y % 18][x % 18] if ok else 0))
                f.write("\n")
    print("mktiles: %d tiles, %d sprites" % (len(tiles), len(spr)))


main()
