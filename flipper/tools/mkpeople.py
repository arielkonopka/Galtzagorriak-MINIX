#!/usr/bin/env python3
"""mkpeople - whom Loti can meet in the game Galtzagorriak.

  mkpeople.py source-dir people        make the people file

Reads people.txt (its head tells the format), the numbers in citycore.h, the
tiles in view.h, the names in beings.txt and the sprites in sprites.txt.

The file (CcPerson in citycore.h): 512 bytes, for each who the number of the
person or 255 (0 to 255 the guests of places, then 128 beings, then CCM_); then
a record of 256 bytes a person: two pictures, name, place and story."""
import os
import re
import struct
import sys
import textwrap

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from telling import marked, packed

NAME, WHERE, LINES, COLS = 24, 28, 5, 31
BEING = 256


def fail(text):
    sys.exit("mkpeople: " + text)


def enum(body, given):
    n = -1
    for item in re.sub(r"/\*.*?\*/", "", body, flags=re.S).split(","):
        if not item.strip():
            continue
        name, _, value = (x.strip() for x in item.partition("="))
        n = sum(int(x) if x.isdigit() else given[x] for x in re.split(r"\s*\+\s*", value)) if value else n + 1
        given[name] = n


def main(src, out):
    read = lambda name: open(os.path.join(src, name), encoding="ascii").read()
    city = read("citycore.h")
    who = {m[1]: int(m[2]) for m in re.finditer(r"#define CC_(\w+)\s+(\d+)\b", city)}
    scene = {}
    enum(re.search(r"enum \{ (CCM_.*?)\};", city, re.S)[1], scene)
    # tiles: everything V_, with CC_LOCALS - 1 in it
    view = read("view.h").replace("CC_LOCALS - 1", str(who["LOCALS"] - 1))
    tile = {}
    enum(re.search(r"enum \{\s*(V_\w+,.*?)\};", view, re.S)[1], tile)
    being = [re.split(r"\s{2,}|\t", l)[0].strip().replace(" ", "_") for l in read("beings.txt").splitlines() if l and l[0] != "#"]
    sprites = len(re.findall(r"^= ", read("sprites.txt"), re.M))
    index, people = [255] * 512, []
    for no, line in enumerate(read("people.txt").splitlines(), 1):
        if not line or line[0] == "#":
            continue
        f = line.split("|")
        at = "people.txt:%d: " % no
        if len(f) != 5:
            fail(at + "five parts, please")
        for w in f[0].split():
            try:
                if w[:2] == "b:":
                    first, many = BEING + being.index(w[2:]), 1
                elif w[:2] == "m:":
                    first, many = scene["CCM_" + w[2:]], 1
                else:
                    n, _, many = w.partition("+")
                    first, many = int(n) if n.isdigit() else who[n], int(many or 1)
            except (KeyError, ValueError):
                fail(at + "who is " + w)
            for i in range(first, first + many):
                if index[i] != 255:
                    fail(at + w + " is somebody else already")
                index[i] = len(people)
        pics = []
        for p in f[1].split("+"):
            if re.fullmatch(r"s\d+", p) and int(p[1:]) < sprites:
                pics.append(0x8000 | int(p[1:]))
            elif re.fullmatch(r"\w+(:\d+)?", p) and "V_" + p.split(":")[0] in tile:
                pics.append(tile["V_" + p.split(":")[0]] + int((p + ":0").split(":")[1]))
            else:
                fail(at + "no picture " + p)
        story = textwrap.wrap(marked(f[4], at[:-2]), COLS)
        if marked(f[2] + f[3], at[:-2]) != f[2] + f[3]:
            fail(at + "only the story can say Loti")
        if len(story) > LINES or len(f[2]) >= NAME or len(f[3]) > 26:
            fail(at + "too long: %d lines, name %d, place %d" % (len(story), len(f[2]), len(f[3])))
        people.append(struct.pack("<2H%ds%ds200s" % (NAME, WHERE), *(pics + [0xFFFF])[:2],
                                  f[2].encode(), f[3].encode(), packed("|".join(story))))
    if len(people) > 255:
        fail("more than 255 people")
    for name, n in scene.items():
        if name != "CCM_END" and index[n] == 255:
            fail(name + " is nobody")
    open(out, "wb").write(bytes(index) + b"".join(people))
    print("mkpeople: %d people, %d bytes" % (len(people), 512 + 256 * len(people)))


main(*sys.argv[1:])
