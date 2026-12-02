#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Leizea's pictures: draw them below in ASCII, run `python3 leizeaart.py ../../src/lib/leizea/leizeaart.h`.
import sys
A = {}
A['wall'] = ("""
XXXXXXXX
X...X...
X...X...
X...X...
XXXXXXXX
..X...X.
..X...X.
..X...X.""", False)
A['floor'] = ("""
........
........
........
...X....
........
........
........
.....X..""", False)
A['stairs'] = ("""
XX......
XX......
XXXX....
XXXX....
XXXXXX..
XXXXXX..
XXXXXXXX
XXXXXXXX""", False)
A['hero'] = ("""
...XX...
..XooX..
..XooX..
...XX...
.XXXXXX.
X.XXXX.X
..X..X..
.XX..XX.""", True)
A['rat'] = ("""
........
........
.X.XX...
XXXXXXX.
XoXXXXXX
.XXXXXX.
..X..X..
........""", True)
A['bat'] = ("""
X......X
XX.XX.XX
XXXXXXXX
XoXXXXoX
.XXXXXX.
..X..X..
........
........""", True)
A['wolf'] = ("""
.X....X.
.XX..XX.
.XXXXXX.
XXoXXoXX
XXXXXXXX
.XXooXX.
..XXXX..
...XX...""", True)
A['ghost'] = ("""
..XXXX..
.XXXXXX.
.XooXoX.
.XXXXXX.
.XXooXX.
.XXXXXX.
.XXXXXX.
.X.XX.X.""", True)
A['dragon'] = ("""
X.X..X.X
XXXXXXXX
.XoXXoX.
.XXXXXX.
XXXXXXXX
X.XXXX.X
..X..X..
.XX..XX.""", True)
A['gold'] = ("""
........
...XX...
..XooX..
.XoXXoX.
.XoXXoX.
..XooX..
...XX...
........""", True)
A['potion'] = ("""
...XX...
....X...
..XooX..
.XooooX.
.XXXXXX.
.XooooX.
.XooooX.
..XXXX..""", True)
A['blade'] = ("""
.......X
......XX
.....XX.
.X..XX..
..XXX...
...XX...
..X.XX..
.X...X..""", True)
A['amulet'] = ("""
..XXXX..
.X....X.
.X....X.
..XXXX..
...XX...
..XXXX..
..XooX..
...XX...""", True)

out = []
out.append("""/* SPDX-License-Identifier: GPL-3.0-or-later
 * leizeaart - the 8x8 pictures of Leizea (original art, drawn here).
 * Generated from the pictures in the comments ("X" ink, "." clear and
 * see-through, "o" clear but opaque); a mask is only kept for the ones that
 * stand on the floor.  `const`: they stay in the program image, no RAM.
 */
#ifndef LEIZEA_ART_H
#define LEIZEA_ART_H

#include "sprite.h"
""")
for name,(art,mask) in A.items():
    rows = [r for r in art.strip().split('\n')]
    assert len(rows)==8 and all(len(r)==8 for r in rows), name
    bits=[];msk=[]
    for r in rows:
        b=m=0
        for i,c in enumerate(r):
            if c=='X': b|=0x80>>i; m|=0x80>>i
            elif c=='o': m|=0x80>>i
        bits.append(b);msk.append(m)
    out.append("/*\n"+"\n".join(" * "+r for r in rows)+"\n */")
    out.append("static const uint8_t a_%s_b[8] = { %s };" % (name, ", ".join("0x%02X"%x for x in bits)))
    if mask:
        out.append("static const uint8_t a_%s_m[8] = { %s };" % (name, ", ".join("0x%02X"%x for x in msk)))
        out.append("static const Sprite sp_%s = { 8, 8, a_%s_b, a_%s_m };\n" % (name,name,name))
    else:
        out.append("static const Sprite sp_%s = { 8, 8, a_%s_b, 0 };\n" % (name,name))
out.append("#endif /* LEIZEA_ART_H */\n")
open(sys.argv[1],'w').write("\n".join(out))
