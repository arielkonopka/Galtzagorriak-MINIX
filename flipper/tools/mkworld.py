#!/usr/bin/env python3
"""mkworld - turn OpenStreetMap data into the world file of the game
Galtzagorriak (src/lib/galtzcity/citycore.h has the format).

  mkworld.py centre.json praga.json wilanow.json [poi.json] world
  mkworld.py --english world      only gives an old file the English names below

centre.json is an Overpass answer (out body geom) with the named streets,
the stations and the parks of a city centre; poi.json (out tags center) has
shops and amenities.  praga.json has the right bank of the Vistula in the
same shape (made of the segments, stations and parks of Overture Maps, which
come from OpenStreetMap): its places follow after all the others, so nothing
that an older saved game knows gets another number.  wilanow.json is the same
for Miasteczko Wilanow, with nodes for its shops, bars and restaurants (what they
are and where, from Overture's places); no way leads there but a tram.  The real streets become places, one screen each,
joined by the four sides of the screen: the way out to the right leads in
from the left.  Metro tunnels, sewers and roofs are laid out by a fixed
seed, so the same data always gives the same world.

The data is (c) OpenStreetMap contributors, ODbL 1.0; so is the world file.
"""

import collections
import json
import math
import random
import struct
import sys
import unicodedata

NONE = 0xFFFF
STREET, PARK, STATION, TUNNEL, SEWER, ROOF, VAULT = range(7)
WALKED = STREET, PARK
POSTED = 2           # kinds with streets that have names
N, E, S, W, V = range(5)            # the ways out; V changes the level
DX, DY = (0, 1, 0, -1), (-1, 0, 1, 0)
POI = ["", "bar", "restaurant", "cafe", "shop", "pharmacy", "bank", "school",
       "theatre", "church", "library", "other", "siren I", "siren II", "Klobuk", "Giewont", "Skarbnik", "Twardowski",
       "Luce Brie", "bottle", "Bat John",
       "Bat Barbara", "mad knight", "dance", "fox", "Anatol I", "Anatol II", "Anatol III",
       "stale bread", "bison", "Hilary", "Bat Mateusz", "Cantore Valutor",
       "Sebastian I", "Sebastian II", "Sebastian III", "tram", "broken tram", "Bar Janusz",
       "hipster", "paper clips", "copper wire", "bicycle lamp",
       "Franciszek", "dandelions I", "dandelions II", "dandelions III",
       "Bald Zbyszek", "grate I", "grate II", "grate III", "grate IV", "grate V", "Tolek Banan", "man of steel",
       "the mole I", "the mole II", "the mole III", "the mole's spade", "Merry Romek"]
# Warsaw's two sirens: on the river bank at the end of Tamka, and in the Old Town;
# and a wet black hen from the Warmian tales, in the Saxon Garden
# (on the map the four sides of the market have names of their own)
SIRENS = [(12, "Wybrzeże Kościuszkowskie", None, 52.23953, 21.03065),
          (13, "Strona ", "Rynek Starego Miasta", 52.24972, 21.01222),
          (14, "", "Ogród Saski", 52.2405, 21.0085)]
# those who are far from home: the sleeping knight under Plac Defilad, the ghost of
# the Silesian mines in the metro by Rondo ONZ, the sorcerer from the Moon on a roof,
# and a master of the fist from the other side of the disc by Plac Grzybowski
GUESTS = [(15, SEWER, 52.2318, 21.0060), (16, TUNNEL, 52.2331, 20.9980),
          (17, ROOF, 52.2350, 21.0100), (18, STREET, 52.2360, 21.0033),
          # and five bottles, of course five
          (19, STREET, 52.2375, 21.0010), (19, STREET, 52.2335, 21.0185),
          (19, STREET, 52.2345, 21.0290), (19, STREET, 52.2475, 21.0135),
          (19, STREET, 52.2290, 21.0110),
          # Bat John lives in the sewers by the Palace of Culture, his wife has a bar in Tamka
          (20, SEWER, 52.2318, 21.0045), (21, STREET, 52.2378, 21.0235),
          # a side quest: the Royal Castle, the palace, and a fox on the square of five corners
          (22, STREET, 52.2479, 21.0150), (23, STREET, 52.2431, 21.0162),
          (24, STREET, 52.2324, 21.0152),
          # Mr Anatol and his horse walk between three places by Mariensztat; five bags of
          # stale bread hang here and there
          (25, STREET, 52.2462, 21.0170), (26, STREET, 52.2452, 21.0180),
          (27, STREET, 52.2466, 21.0171),
          (28, STREET, 52.2440, 21.0110), (28, STREET, 52.2365, 21.0240),
          (28, STREET, 52.2300, 21.0200), (28, STREET, 52.2405, 21.0010),
          (28, STREET, 52.2330, 21.0085),
          # four bison in a pit of mud, and Mr Hilary, who has the winch
          (29, PARK, 52.2405, 21.0104), (30, STREET, 52.25092, 21.00934),
          # Bat Mateusz, and the exchange that takes his valentine
          (31, STREET, 52.2335, 21.0195), (32, STREET, 52.2312, 21.0110),
          # and Sebastian, who prowls along Zelazna and asks whether there is a problem
          (33, STREET, 52.2331, 20.9920),
          (34, STREET, 52.2310, 20.9933),
          (35, STREET, 52.2283, 20.9950),
          # the tram, where it breaks down (the next place east), and a bar in Nowolipie
          (36, STREET, 52.2313, 21.0180),
          (37, STREET, 52.2313, 21.0185),
          (38, STREET, 52.2447, 20.9967),
          # the last hipster and what he needs: clips, wire, bulb (the reactor is in the palace)
          (39, STREET, 52.2196, 21.0184),
          (40, STREET, 52.2435, 21.0021),
          (41, STREET, 52.2203, 21.0124),
          (42, PARK, 52.2390, 21.0316),
          # Franciszek the tortoise on the Castle Square, and dandelions in three parks
          (43, STREET, 52.2482, 21.0140),
          (44, PARK, 52.2339, 21.0269),
          (45, PARK, 52.2424, 21.0111),
          (46, PARK, 52.2184, 21.0288),
          # bald Zbyszek, and five grates in the sewers
          (47, STREET, 52.22981, 21.02248),
          (48, SEWER, 52.23673, 21.03071),
          (49, SEWER, 52.24191, 21.02492),
          (50, SEWER, 52.23953, 21.01716),
          (51, SEWER, 52.22870, 21.01251),
          (52, SEWER, 52.24780, 20.99650),
          # Tolek Banan, from another story
          (53, STREET, 52.24602, 20.99998),
          # the steel sculpture in Ogrodowa, by number 18
          (54, STREET, 52.23860, 20.98832),
          # the mole in three parks, and his spade in the metro
          (55, PARK, 52.23271, 21.02743),
          (56, PARK, 52.24001, 21.00531),
          (57, PARK, 52.22248, 21.02702),
          (58, TUNNEL, 52.23639, 21.00726),
          # Merry Romek where Nowowiejska meets Marszalkowska
          (59, STREET, 52.21981, 21.01779),
          # the round of the papers (trades.txt): Furmanek, the clerk, the guide, the chairman, the
          # caretaker, the chef, a cabinet, the reading room, the milk bar and the Pinball Museum
          (60, STREET, 52.23296, 21.01788),
          (61, STREET, 52.24349, 21.00695),
          (62, STREET, 52.24082, 21.01645),
          (63, STREET, 52.22520, 21.02175),
          (64, STREET, 52.22893, 21.01270),
          (65, STREET, 52.23091, 21.01648),
          (66, STREET, 52.24308, 21.00975),
          (67, STREET, 52.22280, 21.00886),
          (68, STREET, 52.23645, 21.01835),
          (69, STREET, 52.22614, 20.98329),
          # the round of the joyful: Kory, Miron, Zofia on a ledge, the caretaker's ghost
          (70, STREET, 52.22373, 21.01613),
          (71, STREET, 52.22577, 21.01101),
          (72, ROOF, 52.22705, 21.01268),
          (73, TUNNEL, 52.23203, 21.00142),
          # a reactor in a fuse cabinet at the electrical faculty
          (74, STREET, 52.22328, 21.00685),
          # the grey alien in the cellar of the Politechnika's Main Building
          (75, STREET, 52.22060, 21.01112)]
ON = {21: "Tamka", 23: "Krakowskie Przedmiescie",         # the street it must be in
      25: "Mariensztat", 26: "Bednarska", 27: "Zrodlowa",
      29: "Aleksandra Fredry", 31: "Foksal", 32: "Chmielna",
      33: "Zelazna", 34: "Zelazna", 35: "Zelazna",
      36: "Aleje Jerozolimskie", 37: "Aleje Jerozolimskie", 38: "Nowolipie",
      39: "Plac Zbawiciela", 40: "Plac Bankowy", 41: "Plac Politechniki",
      42: "Wybrzeze", 43: "Plac Zamkowy", 47: "Plac Trzech Krzyzy",
      53: "Generala Wladyslawa Andersa", 54: "Ogrodowa", 59: "Nowowiejska",
      60: "Chmielna", 61: "Senatorska", 62: "Krakowskie Przedmiescie", 63: "Mokotowska",
      64: "Marszalkowska", 65: "Krucza", 66: "Wierzbowa", 67: "Koszykowa", 68: "Nowy Swiat",
      69: "Kolejowa", 70: "Piekna", 71: "Poznanska", 74: "Koszykowa"}
ROOMS = {20: "Bat Hole", 21: "Bat Pit, Tamka",      # they named their places themselves
         22: "Zamek Krolewski", 23: "Palac Prezydencki", 24: "Plac Pieciu Rogow",
         29: "Ogrod Saski", 30: "Barbakan", 32: "Cantore Valutor", 38: "Bar Janusz",
         67: "Reading room", 68: "Milk bar", 69: "Pinball Museum",
         75: "Gmach Glowny"}
POIMAP = {"bar": 1, "pub": 1, "nightclub": 1, "restaurant": 2, "fast_food": 2,
          "cafe": 3, "pharmacy": 5, "bank": 6, "school": 7, "university": 7,
          "kindergarten": 7, "theatre": 8, "cinema": 8, "arts_centre": 8,
          "place_of_worship": 9, "library": 10}
MERGE, STEP = 28.0, 110.0           # metres
# stations as they follow each other on the two lines (ASCII names)
LINES = [["Politechnika", "Centrum", "Swietokrzyska", "Ratusz-Arsenal"],
         ["Rondo Daszynskiego", "Rondo ONZ", "Swietokrzyska",
          "Nowy Swiat-Uniwersytet", "Centrum Nauki Kopernik"]]


def ascii_(s):
    s = s.replace("ł", "l").replace("Ł", "L").replace("–", "-")
    s = unicodedata.normalize("NFKD", s)
    return "".join(c for c in s if 32 <= ord(c) < 127)


# What the map data gets wrong for a game: Most Swietokrzyski is two roads there, side by
# side, and its landing a crossing.  Here it is one line from Zajecza on: a street, stairs
# down to the boulevards (the places of the second road), and then only along, over the
# water.  Places keep their numbers and kinds, for saved games and pins know them.
# The data ends at the river by Aleje Jerozolimskie, so the bridge there is three places more.
# At the far end of every bridge is border control, and behind it Praga (praga()).
# number: (name it has, x, y, {way: number or None}, its new name or None, how it looks)
BRIDGE, QUAY, BORDER, ALIKE, RAILWAY, UNDERPASS = 1, 2, 3, 4, 5, 6         # CcPlace.look
SMALL, WIDE, DEEP, SQUARE, TALL, ROUND_S, ROUND_L = range(7)   # CcPlace.size
LONG = 115           # metres of a street with no crossing: as the shortest bridge
# one place of each roundabout, though most are several; the first ones are large
ROUNDS = {**dict.fromkeys((42, 158, 163, 186, 440, 463, 777, 885, 2213, 2615), ROUND_L),
          **dict.fromkeys((474, 1413), ROUND_S)}
MOUTH = 7                       # and more by the way (N to W) that leads into the tunnel
MOST, BULWARY = "Most Swietokrzyski", "Bulwary Wislane"
PONIATOWSKI = "Most Poniatowskiego"
MEND = {
    1985: (MOST, None, None, {E: 2106, S: 2025}, None, 0),
    2106: (MOST, None, None, {W: 1985, V: None}, None, 0),
    2088: (MOST, None, None, {N: None, E: 2104, S: None}, None, 0),
    2104: (MOST, 3790, 1590, {N: None, E: 2116, S: None, W: 2088, V: 2063}, None, 0),
    2116: (MOST, None, None, {N: None, E: 2128, S: None, W: 2104}, None, BRIDGE),
    2128: (MOST, None, None, {N: None, E: 2135, S: None, W: 2116}, None, BRIDGE),
    2135: (MOST, None, None, {S: None, W: 2128}, None, BORDER),
    2025: ("Wybrzeze Kosciuszkowskie", None, None, {N: 1985, E: 2063, W: None}, None, 0),
    2063: (MOST, 3760, 1640, {N: 2105, S: None, W: 2025, V: 2104}, BULWARY, QUAY),
    2105: (MOST, 3735, 1545, {N: 2117, E: None, S: 2063, W: None}, BULWARY, QUAY),
    2117: (MOST, 3660, 1460, {N: 2129, E: None, S: 2105, W: None}, BULWARY, QUAY),
    2129: (MOST, 3565, 1385, {N: 2136, E: None, S: 2117, W: None, V: None}, BULWARY, QUAY),
    2136: (MOST, 3470, 1310, {S: 2129, W: 2042}, BULWARY, QUAY),
    2042: ("Wybrzeze Kosciuszkowskie", None, None, {E: 2136}, None, 0),
    # the roofs that began on the bridge: over the houses between two streets
    2118: ("Roofs", 3300, 1551, {V: 1973}, None, 0), 1973: ("Radna", None, None, {V: 2118}, None, 0),
    2130: ("Roofs", 3397, 1545, {}, None, 0),
    2137: ("Roofs", 3495, 1539, {V: 1974}, None, 0), 1974: ("Leszczynska", None, None, {V: 2137}, None, 0),
    2121: ("Most Slasko-Dabrowski", None, None, {}, None, BRIDGE),
    2133: ("Most Slasko-Dabrowski", None, None, {}, None, BRIDGE),
    2140: ("Most Slasko-Dabrowski", None, None, {}, None, BRIDGE),
    2143: ("Most Slasko-Dabrowski", None, None, {}, None, BORDER),
    1515: ("Aleje Jerozolimskie", None, None, {E: 2151}, None, 0),
    # new ones, after all the others
    2151: (PONIATOWSKI, 4180, 2228, {W: 1515, E: 2152}, None, BRIDGE),
    2152: (PONIATOWSKI, 4289, 2192, {W: 2151, E: 2153}, None, BRIDGE),
    2153: (PONIATOWSKI, 4399, 2156, {W: 2152}, None, BORDER)}


def mend(data):
    """The world with MEND done."""
    head = list(struct.unpack_from("<4s6H", data))
    places, count = head[1:3]
    row = [list(struct.unpack_from("<3H2B6H", data, 16 + 20 * i)) for i in range(places)]
    at = 16 + 20 * places
    names = [n.decode() for n in data[at + 2 * count:].split(b"\0")[:count]]
    old, names = names, sorted(set(names) | {BULWARY, PONIATOWSKI})
    for r in row:
        r[2] = names.index(old[r[2]])
    for i, (name, _, _, _, new, _) in MEND.items():
        if i == len(row) and name == PONIATOWSKI:
            row.append([0, 0, names.index(name), STREET, 0] + [NONE] * 5 + [0])
        if i >= len(row) or names[row[i][2]] not in (name, new or name):
            sys.exit("mkworld: place %d is not in %s: MEND is for other data" % (i, name))
    for i, (_, x, y, ways, name, look) in MEND.items():
        r = row[i]
        r[0], r[1] = x or r[0], y or r[1]
        for d, q in ways.items():
            r[5 + d] = NONE if q is None else q
        r[2] = names.index(name) if name else r[2]
        r[10] = look
    for i, r in enumerate(row):
        for d in range(5):
            q = r[5 + d]
            assert q == NONE or row[q][5 + (V if d == V else d ^ 2)] == i, (i, d, q)
    blob = b"".join(n.encode() + b"\0" for n in names)
    off, k = [], 0
    for n in names:
        off.append(k)
        k += len(n) + 1
    head[1], head[2], head[6] = len(row), len(names), len(blob)
    return (struct.pack("<4s6H", *head) + b"".join(struct.pack("<3H2B6H", *r) for r in row) +
            struct.pack("<%dH" % len(off), *off) + blob)


class Place:
    def __init__(self, x, y, name, kind):
        self.x, self.y, self.name, self.kind = x, y, name, kind
        self.poi, self.out = 0, [None] * 5
        self.way = [None] * 4           # the street each way goes along


def join(a, b, dirs=None, name=None):
    """Join two places by opposite sides, along a street; False if no fitting pair is free."""
    if a is b or b in a.out[:4]:
        return False
    if dirs is None:
        dx, dy = b.x - a.x, b.y - a.y
        dirs = sorted(range(4), key=lambda d: -(DX[d] * dx + DY[d] * dy))[:2]
    for d in dirs:
        if a.out[d] is None and b.out[d ^ 2] is None:
            a.out[d], b.out[d ^ 2] = b, a
            a.way[d] = b.way[d ^ 2] = name
            return True
    return False


def named(elements):
    return [e for e in elements if e["type"] == "way" and e.get("geometry")
            and "highway" in e["tags"] and "name" in e["tags"]]


def metres(elements):
    """The function from a point to metres east and south of the corner of the data."""
    pts = [p for w in named(elements) for p in w["geometry"]]
    lat0, lon0 = max(p["lat"] for p in pts), min(p["lon"] for p in pts)
    kx = 111320 * math.cos(math.radians(lat0))
    return lambda p: ((p["lon"] - lon0) * kx, (lat0 - p["lat"]) * 111320)


def streets(elements, xy):
    ways = named(elements)
    use, pos = collections.Counter(), {}
    for w in ways:
        for n, p in zip(w["nodes"], w["geometry"]):
            pos[n] = xy(p)
        use.update(set(w["nodes"]))
        use[w["nodes"][0]] += 1
        use[w["nodes"][-1]] += 1
    # junctions closer than MERGE are one place (dual carriageways)
    cell, home = collections.defaultdict(list), {}
    centre = []
    for n in sorted(k for k, v in use.items() if v > 1):
        x, y = pos[n]
        cx, cy = int(x // MERGE), int(y // MERGE)
        best = None
        for i in (-1, 0, 1):
            for j in (-1, 0, 1):
                for c in cell[cx + i, cy + j]:
                    d = math.hypot(centre[c][0] - x, centre[c][1] - y)
                    if d < MERGE and (best is None or d < best[0]):
                        best = d, c
        if best:
            home[n] = best[1]
        else:
            home[n] = len(centre)
            cell[cx, cy].append(len(centre))
            centre.append((x, y))
    edges, votes = {}, collections.defaultdict(collections.Counter)
    for w in ways:
        name, last, run = ascii_(w["tags"]["name"]), None, 0.0
        for a, n in enumerate(w["nodes"]):
            if a:
                p, q = pos[w["nodes"][a - 1]], pos[n]
                run += math.hypot(p[0] - q[0], p[1] - q[1])
            if n in home:
                h = home[n]
                votes[h][name] += 1
                if last is not None and last != h:
                    k = min(last, h), max(last, h)
                    if k not in edges or run < edges[k][0]:
                        edges[k] = run, name
                last, run = h, 0.0
    place = [Place(x, y, votes[i].most_common(1)[0][0] if votes[i] else "", STREET)
             for i, (x, y) in enumerate(centre)]
    dropped, spare = 0, []
    # the long streets first: they carry the player across the city
    for (a, b), (length, name) in sorted(edges.items(), key=lambda t: (-t[1][0], t[0])):
        a, b, k = place[a], place[b], int(length // STEP)
        chain = [a]
        for i in range(1, k):
            f = i / k
            chain.append(Place(a.x + (b.x - a.x) * f, a.y + (b.y - a.y) * f, name, STREET))
        chain.append(b)
        if k > 1:
            free = [d for d in range(4) if a.out[d] is None and b.out[d ^ 2] is None]
            dx, dy = b.x - a.x, b.y - a.y
            free.sort(key=lambda d: -(DX[d] * dx + DY[d] * dy))
            if not free or DX[free[0]] * dx + DY[free[0]] * dy <= 0:
                dropped += 1
                spare.append((a, b, name))
                continue
            for p, q in zip(chain, chain[1:]):
                join(p, q, free[:1], name)
            place += chain[1:-1]
        elif not join(a, b, None, name):
            dropped += 1
            spare.append((a, b, name))
    return place, len(edges), dropped, spare


def largest(place):
    seen, best = set(), []
    for p in place:
        if id(p) in seen:
            continue
        seen.add(id(p))
        comp = [p]
        for q in comp:
            for r in q.out:
                if r is not None and id(r) not in seen:
                    seen.add(id(r))
                    comp.append(r)
        if len(comp) > len(best):
            best = comp
    return best


def nearest(place, x, y, ok=lambda p: True):
    return min((p for p in place if ok(p)), key=lambda p: math.hypot(p.x - x, p.y - y))


def chain(a, b, n, name, kind):
    """n places between a and b, joined in a row by one pair of sides."""
    dx, dy = b.x - a.x, b.y - a.y
    free = [d for d in range(4) if a.out[d] is None and b.out[d ^ 2] is None]
    d = max(free, key=lambda d: DX[d] * dx + DY[d] * dy)
    row = [a] + [Place(a.x + dx * i / (n + 1), a.y + dy * i / (n + 1), name, kind)
                 for i in range(1, n + 1)] + [b]
    for p, q in zip(row, row[1:]):
        assert join(p, q, [d], name)
    return row[1:-1]


def parks(elements, city, xy):
    for e in elements:
        if e["tags"].get("leisure") == "park" and e.get("bounds"):
            b = e["bounds"]
            x0, y0 = xy({"lat": b["maxlat"], "lon": b["minlon"]})
            x1, y1 = xy({"lat": b["minlat"], "lon": b["maxlon"]})
            for p in city:
                if x0 <= p.x <= x1 and y0 <= p.y <= y1:
                    p.kind = PARK


def sewers(city, rnd, count):
    """Pieces of the street net again, one level down."""
    extra = []
    for _ in range(count):
        root = rnd.choice(city)
        piece, todo = {}, [root]
        while todo and len(piece) < 24:
            p = todo.pop(rnd.randrange(len(todo)))
            if id(p) in piece or p.kind == PARK:
                continue
            piece[id(p)] = p, Place(p.x, p.y, "Sewer", SEWER)
            todo += [q for q in p.out[:4] if q is not None]
        ends = []
        for p, s in piece.values():
            for d in range(4):
                q = p.out[d]
                if q is not None and id(q) in piece:
                    s.out[d] = piece[id(q)][1]
            if sum(o is not None for o in s.out) <= 1 or rnd.random() < 0.2:
                ends.append((p, s))
        ways = 0
        for p, s in ends:
            if p.out[V] is None:
                p.out[V], s.out[V] = s, p
                ways += 1
        if ways >= 2:
            extra += [s for _, s in piece.values()]
        else:
            for p, s in piece.values():
                if p.out[V] is s:
                    p.out[V] = None
    return extra


def roofs(city, rnd, count):
    """Short cuts from one gutter to another."""
    extra = []
    for _ in range(count):
        a = rnd.choice(city)
        b, d = a, rnd.randrange(4)
        for _ in range(rnd.randint(2, 4)):
            b = b.out[d] or b
        if b is a or a.out[V] or b.out[V] or PARK in (a.kind, b.kind):
            continue
        ra, rb = (Place(p.x, p.y, "Roofs", ROOF) for p in (a, b))
        a.out[V], ra.out[V], b.out[V], rb.out[V] = ra, a, rb, b
        extra += [ra, rb] + chain(ra, rb, 1, "Roofs", ROOF)
    return extra


# The right bank.  A bridge goes on behind its border control: number: the place of the
# barrier, and the street on the other side.
ENDS = {2143: "Aleja Solidarnosci", 2135: "Sokola", 2153: "Aleja Ksiecia Jozefa Poniatowskiego"}
# who lives there: the place's poi, its kind and its street, about where
EASTERN = [(76, STREET, "Plac generala Jozefa Hallera", 52.2607, 21.0301),
           (77, STREET, "Plac generala Jozefa Hallera", 52.2594, 21.0273),
           (78, TUNNEL, "Metro tunnel", 52.2480, 21.0417),
           (79, STREET, "Brzeska", 52.2519, 21.0431),
           (80, PARK, "Aleja Solidarnosci", 52.2523, 21.0305),
           (82, STREET, "Wybrzeze Szczecinskie", 52.2455, 21.0340),
           (83, STREET, "Zabkowska", 52.2535, 21.0420),
           (84, STREET, "Florianska", 52.2520, 21.0330),
           (85, STREET, "Miedzynarodowa", 52.2330, 21.0620),
           (86, PARK, None, 52.2420, 21.0540),
           (91, STREET, "Kijowska", 52.2515, 21.0480),
           (92, PARK, "Aleja Zieleniecka", 52.2460, 21.0470),
           (93, STREET, "Stalowa", 52.2600, 21.0420)]
EASTLINE = ["Centrum Nauki Kopernik", "Stadion Narodowy", "Dworzec Wilenski", "Szwedzka"]
SHORT = [("Aleja ", "Al. "), ("Ksiedza ", "Ks. "), ("Ksiecia ", "Ks. "), ("Swietego ", "Sw. "),
         ("Wybrzeze ", "Wyb. "), ("Generala ", "Gen. "), ("Stefana ", ""), ("Jerzego ", ""),
         ("Jozefa ", ""), ("Michala ", "")]


def short(name):
    """A name of 23 letters at most (CC_NAME)."""
    for a, b in SHORT:
        if len(name) > 23:
            name = name.replace(a, b)
    return name[:23].rstrip()


DEPOT, LOCALS, SECRET = 432, ("bar", "restaurant", "cafe", "shop", "pharmacy"), 101


def wilanow(elements, xy):
    """Streets only, all alike; the first place is where the tram stops."""
    place, _, dropped, _ = streets(elements, xy)
    city = largest(place)
    count = collections.defaultdict(collections.Counter)
    for e in elements:
        if e["type"] == "node":
            k = 3 if "shop" in e["tags"] else LOCALS.index(e["tags"]["amenity"])
            x, y = xy(e)
            p = nearest(city, x, y)
            if math.hypot(p.x - x, p.y - y) < 90:
                count[id(p)][k] += 1
    total = sum((c for c in count.values()), collections.Counter())
    stop = max((p for p in city if p.name == "Aleja Rzeczypospolitej" and not count[id(p)]),
               key=lambda p: (sum(o is not None for o in p.out), -p.y))
    for p in city:
        p.look = ALIKE
        if count[id(p)]:        # the rarest kind near a place tells most about it
            p.poi = 96 + min(count[id(p)], key=lambda k: (total[k], k))
    stop.poi = SECRET
    print("mkworld: Wilanow: %d of %d street places kept, %d links dropped, %d with a door" %
          (len(city), len(place), dropped, sum(96 <= p.poi < SECRET for p in city)))
    return [stop] + [p for p in city if p is not stop]


# where a pigeon stands: streets and parks that had nobody and nothing (mkpieces.py)
PIGEONS = """
7 24 41 57 75 96 124 151 175 199 215 233 254 269 281 300 317 338 362 382 406 414 427 459 479 500 523 539 560
576 595 619 646 655 678 693 717 739 757 782 805 830 844 866 882 902 929 948 966 981 1010 1031 1049 1067 1079
1094 1114 1141 1155 1172 1185 1212 1226 1244 1263 1288 1304 1319 1341 1363 1375 1389 1418 1429 1455 1490 1508
1529 1542 1558 1572 1602 1618 1637 1649 1664 1682 1696 1708 1726 1748 1758 1783 1820 1830 1852 1882 1908 1938
1961 1978 2010 2024 2054 2075 2095 2111 2124 2146 2163 2178 2190 2201 2215 2232 2247 2262 2282 2293 2307 2322
2334 2343 2354 2370 2383 2396 2411 2430 2441 2463 2479 2495 2503 2517 2533 2545 2567 2577 2591 2606 2619 2634
2644 2658 2680 2693 2708 2720 2741"""


# and where a neighbour is about
NEIGHBOURS = """
13 71 261 301 351 356 430 535 811 925 974 1015 1040 1072 1204 1282 1370 1385 1658 1691 1695 1732 1753 1761
1772 1833 1867 1891 1957 2004 2139 2148 2189 2221 2246 2292 2326 2333 2382 2529 2624 2645 2666 2690 2704 2721"""


# The letter boxes, in the order of CC_BOX_AT (citycore.h)
BOXES = """
259 1219 1139 1515 1646 2108 1571 1537 608 996 474 103 160 52 163 2211 2468 2613 2667 2737 2697 2409 2385 2275
2182"""


PHONES = """1252 1525 1738 457 943 1098 937 2230
3060 1728 2141 335 2508 371 263 1937"""


# A square of 16 by 8 for the buildings that need the room: marks[] in view.c
MARKED = (567, 792, 2261)


# What is no street has an English name; streets, squares and roundabouts keep the ones
# that stand on their signs.
ENGLISH = {
    "Tunel Wislostrady": "Vistulaway Tunnel", "Bulwary Wislane": "Vistula Boulevards",
    "Most Poniatowskiego": "Poniatowski Bridge", "Most Slasko-Dabrowski": "Slasko-Dabrowski Bridge",
    "Most Swietokrzyski": "Swietokrzyski Bridge", "Centrum Nauki Kopernik": "Copernicus Centre",
    "Dworzec Wilenski": "Wilenski Station", "Stadion Narodowy": "National Stadium",
    "Ogrod Saski": "Saxon Garden", "Palac Kultury i Nauki": "Palace of Culture",
    "Palac Prezydencki": "Presidential Palace", "Zamek Krolewski": "Royal Castle",
    "Rynek Starego Miasta": "Old Town Market", "Barbakan": "Barbican", "Gmach Glowny": "Main Building",
    "Galeria polnocna": "North Gallery", "Galeria srodkowa": "Middle Gallery",
    "Galeria poludniowa": "South Gallery", "Galeria wschodnia": "East Gallery", "Galeria zachodnia": "West Gallery"}


def english(data):
    """The world with the names of ENGLISH: the last step, the others look for the old ones."""
    head = list(struct.unpack_from("<4s6H", data))
    at = 16 + 20 * head[1]
    old = data[at + 2 * head[2]:][:head[6]]
    names = [ENGLISH.get(n.decode(), n.decode()) for n in old.split(b"\0")[:head[2]]]
    if max(map(len, ENGLISH.values())) > 23:
        sys.exit("mkworld: 23 letters at most")
    ways = data[at + 2 * head[2] + len(old) + (len(old) & 1):]
    blob, off = b"", []
    for n in names:
        off.append(len(blob))
        blob += n.encode() + b"\0"
    head[6] = len(blob)
    return (struct.pack("<4s6H", *head) + data[16:at] + struct.pack("<%dH" % len(off), *off) + blob +
            b"\0" * (len(blob) & 1) + ways)


def sizes(data):
    """The world with the size of each picture, CC_SIZE in citycore.h, in the upper byte
    of its look.  It follows from the ways and the lengths alone."""
    data = bytearray(data)
    count, words = struct.unpack_from("<2H", data, 4)
    at = 16 + 20 * count
    names = [n.decode() for n in bytes(data[at + 2 * words:]).split(b"\0")[:words]]
    row = [struct.unpack_from("<HhH2B6H", data, 16 + 20 * i) for i in range(count)]
    got = collections.Counter()
    for i, r in enumerate(row):
        kind, look, name = r[3], r[10], names[r[2]]
        n, e, s, w = (q != NONE for q in r[5:9])
        size = SMALL
        if look in (UNDERPASS, RAILWAY, BRIDGE):
            size = WIDE if (e or w) and not (n and s) else SMALL if e or w else TALL
        elif kind == STREET and look == 0:
            if i in ROUNDS:
                size = ROUNDS[i]
            elif i in MARKED:
                size = SQUARE
            elif name.startswith("Plac ") and n + e + s + w > 2:
                size = SQUARE
            elif n and s and not e and not w:
                size = TALL if sum(math.hypot(r[0] - row[q][0], r[1] - row[q][1])
                                   for q in (r[5], r[7])) / 2 >= LONG else DEEP
            elif n or s:
                size = DEEP
        elif i in MARKED:
            size = SQUARE
        got[size] += 1
        data[16 + 20 * i + 19] = size
    print("mkworld: sizes", dict(sorted(got.items())))
    return bytes(data)


def praga(data, elements, south, xy, along):
    """The world with the right bank after it.  Some of it lies north of the corner the
    metres count from: its y is below 0."""
    head = list(struct.unpack_from("<4s6H", data))
    count, words = head[1:3]
    at = 16 + 20 * count
    names = [n.decode() for n in data[at + 2 * words:].split(b"\0")[:words]]
    old = []
    for i in range(count):
        r = struct.unpack_from("<3H2B6H", data, 16 + 20 * i)
        p = Place(r[0], r[1], names[r[2]], r[3])
        p.poi, p.look, p.link = r[4], r[10], r[5:10]
        old.append(p)
    for p in old:
        p.out = [None if q == NONE else old[q] for q in p.link]
    spare = [(old[a], old[b], n) for a, b, n in along[2]]
    for p, way, was in zip(old, *along[:2]):       # what MEND did not turn elsewhere
        p.way = [w if q == o else None for w, q, o in zip(way, p.link, was)]
    rnd = random.Random(23)
    place, _, dropped, more = streets(elements, xy)
    city = largest(place)
    print("mkworld: Praga: %d of %d street places kept, %d links dropped" %
          (len(city), len(place), dropped))
    parks(elements, city, xy)
    extra = []
    for i, street in ENDS.items():
        a = old[i]
        b = nearest(city, a.x, a.y, lambda p: p.out[W] is None and p.x > a.x and p.name == street)
        n = int(math.hypot(a.x - b.x, a.y - b.y) // 160)
        over = chain(a, b, n, a.name, STREET)
        for p in over:
            p.look = BRIDGE
        extra += over
        print("mkworld: Praga: %s, %d more places to %s" % (a.name, n, b.name))
    line = [next(p for p in old if p.kind == STATION and p.name == EASTLINE[0])]
    for e in elements:
        if e["tags"].get("railway") == "station":
            x, y = xy(e)
            line.append(Place(x, y, ascii_(e["tags"]["name"]), STATION))
    line.sort(key=lambda p: EASTLINE.index(p.name))
    assert len(line) == len(EASTLINE)
    for a, b in zip(line, line[1:]):
        up = nearest(city, b.x, b.y, lambda p: p.out[V] is None and p.kind == STREET)
        b.out[V], up.out[V] = up, b
        n = max(3, int(math.hypot(a.x - b.x, a.y - b.y) // 160))
        extra += chain(a, b, n, "Metro tunnel", TUNNEL) + [b]
    extra += sewers(city, rnd, 6)
    extra += roofs(city, rnd, 45)
    new = city + extra
    for k, kind, street, lat, lon in EASTERN:
        x, y = xy({"lat": lat, "lon": lon})
        nearest(new, x, y, lambda p: p.kind == kind and street in (None, p.name) and not p.poi).poi = k
    x, y = xy({"lat": 52.2383, "lon": 20.9995})  # and a lettuce on the market of the left one
    nearest(old, x, y, lambda p: p.name == "Plac Mirowski" and not p.poi).poi = 81
    # and the last snowman in the Lane of the Lazy, where nobody hurries
    next(p for p in old if p.kind == PARK and p.name == "Leniuszkow" and not p.poi).poi = 87
    # Sindbad on the boulevards with his ship north of him, the Cactus where a palm might
    # stand, and a manager among the offices
    quay = [p for p in old if getattr(p, "look", 0) == 2]
    sindbad = next(p for p in quay if p.out[N] in quay and p.out[N].out[N] in quay and p.out[S] in quay)
    sindbad.poi, sindbad.out[N].poi = 88, 89
    # Rakowiec begins where the map ends: as far down Grojecka as one can go
    max((p for p in old if p.kind == STREET and p.name == "Grojecka" and not p.poi), key=lambda p: p.y).poi = 95
    for k, name in (90, "Rondo Generala Charles'a de Gaulle'a"), (94, "Rondo ONZ"):
        next(p for p in old if p.kind == STREET and p.name == name and not p.poi).poi = k
    gate = old[520]             # the Palace of Culture, from the west
    assert gate.name == "Emilii Plater" and not gate.poi and gate.kind == STREET
    gate.poi, gate.name = 102, "Palac Kultury i Nauki"
    assert old[DEPOT].name == "Marszalkowska" and not old[DEPOT].poi and old[DEPOT].kind == STREET
    old[DEPOT].poi = SECRET
    new += wilanow(south, xy)
    # Zogg east of the Main Building, his cab in the sewer by the Palace, and its passenger
    # above; the ticket machines (CC_NEXT_STOP) and the booths to Praga and back
    for i, k, kind, street in ((29, 103, STREET, "Nowowiejska"), (439, 104, SEWER, "Sewer"),
                               (588, 105, STREET, "Emilii Plater"), (43, 106, STREET, "Plac Politechniki"),
                               (502, 106, STREET, "Marszalkowska"), (1320, 106, STREET, "Plac Bankowy"),
                               (885, 106, STREET, "Rondo Ignacego Daszynskiego"),
                               (192, 106, STREET, "Aleje Jerozolimskie"), (1229, 107, STREET, "Swietokrzyska"),
                               (2380, 107, STREET, "Targowa"),
                               # the weather: Christmas just before Plac Zamkowy, umbrellas, a gateway, a shelter
                               (1941, 108, STREET, "Krakowskie Przedmiescie"), (703, 109, STREET, "Bracka"),
                               (450, 110, STREET, "Zurawia"), (575, 111, STREET, "Krucza"),
                               # George's door, his guard, the first he hit, and George outside
                               (366, 112, STREET, "Hoza"), (611, 113, STREET, "Wilcza"),
                               (222, 114, STREET, "Plac Konstytucji"), (9, 115, STREET, "Nowowiejska"),
                               # a lesson at home, and who plays for pebbles
                               (1905, 116, STREET, "Solec"), (1817, 117, STREET, "Plac Krasinskich"),
                               # by the Zoo
                               (2516, 118, PARK, "Ratuszowa"),
                               # who signs its acts, who asks, and the kitchens
                               (784, 121, STREET, "Wronia"), (285, 122, PARK, "Plac Sokratesa Starynkiewicza"),
                               (543, 123, STREET, "Hoza"), (172, 124, STREET, "Poznanska"),
                               (2489, 125, STREET, "Zabkowska"), (453, 126, STREET, "Krucza"),
                               # small certainties, television, the Honest Five, a courtyard, a bear
                               (1540, 127, STREET, "Krakowskie Przedmiescie"), (1589, 128, STATION, "Centrum Nauki Kopernik"),
                               (83, 129, STREET, "Stanislawa Noakowskiego"), (425, 130, ROOF, "Roofs"),
                               (609, 131, STREET, "Hoza"), (158, 132, STREET, "Rondo Czterdziestolatka"),
                               (116, 133, STREET, "Rondo Czterdziestolatka"), (280, 134, STREET, "Emilii Plater"),
                               (651, 135, STREET, "Emilii Plater"), (589, 136, STREET, "Emilii Plater"),
                               (851, 137, STREET, "Zgoda"), (1895, 138, PARK, "Skwer Herberta Clarka Hoovera"),
                               (1027, 139, STREET, "Szpitalna"), (547, 140, STREET, "Aleje Ujazdowskie"),
                               (1509, 141, STREET, "Plac Stanislawa Malachowskiego"), (180, 142, STREET, "Wilcza"),
                               (223, 143, ROOF, "Roofs"), (1287, 144, STREET, "Kubusia Puchatka"),
                               # they say: who noticed Loti, whom he tells, five ends, two witnesses, slabs
                               (1316, 145, STREET, "Graniczna"), (1976, 146, STREET, "Dobra"), (270, 147, STREET, "Marszalkowska"),
                               (1530, 148, STREET, "Nowolipki"), (521, 149, STREET, "Emilii Plater"),
                               (2451, 150, STREET, "Brzeska"), (1377, 151, STREET, "Swietokrzyska"),
                               (370, 152, STREET, "Mokotowska"), (564, 153, STREET, "Towarowa"),
                               (1685, 154, STREET, "Nowolipki"), (1755, 155, STREET, "Dluga"),
                               (954, 156, STREET, "Nowy Swiat"), (1672, 157, STREET, "Senatorska"),
                               (1374, 158, PARK, "Krolewska"), (1482, 159, STREET, "Dluga"),
                               (1388, 160, STREET, "Graniczna"), (1947, 161, STREET, "Dobra"), (272, 162, STREET, "Marszalkowska"),
                               # an Ex Angel, in one of two streets
                               (347, 163, STREET, "Chmielna"), (863, 164, STREET, "Nowy Swiat"), (231, 165, STREET, "Mokotowska"),
                               # the needle case from Lerga: who brings it, who has work for it, four ends
                               (1264, 166, STREET, "Chlodna"), (2129, 167, STREET, "Bulwary Wislane"),
                               (610, 168, STREET, "Wilcza"), (675, 169, STREET, "Wilcza"),
                               (267, 170, STREET, "Hoza"), (197, 171, STREET, "Poznanska"),
                               (1356, 172, STREET, "Swietokrzyska"), (195, 173, STREET, "Nowogrodzka"),
                               # between two sequels: a plumber on both banks, dots, a goat, an agent, a hunter
                               (390, 174, SEWER, "Sewer"), (2795, 174, SEWER, "Sewer"), (597, 175, TUNNEL, "Metro tunnel"),
                               (1939, 176, STREET, "Kozia"), (2259, 177, STREET, "Rondo Mariana Kociniaka"),
                               (2150, 178, STREET, "Wybrzeze Gdanskie"),
                               # and the neighbours: a carpet, a drill, a Fiat
                               (674, 179, STREET, "Wilcza"), (181, 180, STREET, "Wilcza"), (823, 181, STREET, "Wilcza"),
                               # and who is asked about wood
                               (1215, 182, PARK, "Aleja Slawomira Mrozka"),
                               # a restaurant with a riddle in it
                               (862, 183, STREET, "Krucza"),
                               # a court, an hour, a prescription, and seven alone
                               (1923, 184, STREET, "Kapitulna"), (1873, 185, STREET, "Kapitulna"), (1872, 186, STREET, "Podwale"),
                               (2007, 187, PARK, "Dobra"), (1606, 188, STREET, "Plac marszalka Jozefa Pilsudskiego"), (1921, 189, STREET, "Podwale"),
                               (820, 190, STREET, "Plac Trzech Krzyzy"), (749, 191, ROOF, "Roofs"), (839, 192, PARK, "Jazdow"),
                               (682, 193, PARK, "Agrykola"), (759, 194, PARK, "Aleja Szpitala Ujazdowskiego"), (914, 195, ROOF, "Roofs"),
                               (288, 196, STREET, "Swietej Barbary"), (488, 197, STREET, "Swietej Teresy"), (2471, 198, STREET, "Zabkowska"),
                               (2123, 199, STREET, "Nowomiejska"), (290, 200, STREET, "Swietej Barbary"), (2583, 201, STREET, "Inzynierska"),
                               (2136, 202, STREET, "Bulwary Wislane"), (2314, 202, STREET, "Wybrzeze Szczecinskie"), (1876, 203, STREET, "Plac Krasinskich"),
                               (1303, 204, PARK, "Krolewska"), (2492, 205, STREET, "Brzeska"), (2663, 206, STREET, "Stalowa"),
                               (2581, 207, STREET, "Stalowa"), (1344, 208, STREET, "Jaktorowska")):
        p = (old + new)[i]
        assert p.kind == kind and not p.poi and p.name == street, (i, p.name, p.kind, p.poi)
        p.poi = k
    for n, i in enumerate(map(int, PIGEONS.split())):
        p = (old + new)[i]
        assert p.kind in (STREET, PARK) and not p.poi, i
        p.poi = 119 + n % 2
    for i in map(int, NEIGHBOURS.split()):
        p = (old + new)[i]
        assert p.kind in (STREET, PARK) and not p.poi, i
        p.poi = 209
    for i in map(int, BOXES.split()):
        p = (old + new)[i]
        assert p.kind in (STREET, PARK) and not p.poi, i
        p.poi = 214
    p = old[1460]		# the end of the silence (folk.txt)
    assert p.kind == STREET and not p.poi
    p.poi = 215
    p = (old + new)[2960]
    assert p.name.startswith("Prymasa") and not p.poi	# two streets from the tram
    p.poi = 216
    p = old[998]		# by the stock exchange: a haunted house
    assert p.name == "Ksiazeca" and not p.poi
    p.poi = 217
    p = (old + new)[2433]	# the old bazaar was behind these houses
    assert p.name == "Targowa" and not p.poi
    p.poi = 219
    p = old[1256]		# a milk bar, where Solidarnosci crosses Jana Pawla II
    assert p.name == "Aleja Solidarnosci" and not p.poi
    p.poi = 220
    p = old[1462]		# vegan ramen, where Nowolipki crosses Jana Pawla II
    assert p.name == "Aleja Jana Pawla II" and not p.poi
    p.poi = 221
    p = old[1167]		# cherry liqueur, next to the old milk bar
    assert p.name == "Nowy Swiat" and not p.poi
    p.poi = 222
    p = old[1694]		# a kebab kiosk, and spring rolls opposite
    assert p.name == "Wolnosc" and not p.poi
    p.poi = 223
    p = old[189]		# Ryszard the clochard, by the central station
    assert p.name == "Aleje Jerozolimskie" and p.kind == STREET and not p.poi
    p.poi = 224
    # a beat too many: the tuner, the three who count, and four who want what they give
    for i, k, street in ((697, 226, "Widok"), (1190, 227, "Chlodna"), (1124, 228, "Grzybowska"), (1838, 229, "Trebacka"),
                         (1666, 230, "Tamka"), (705, 231, "Sienna"), (1536, 232, "Okopowa"), (220, 233, "Piekna"),
                         # six who teach, and what is locked (locks[] in citycore.c)
                         (593, 234, "Zelazna"), (2320, 235, "Targowa"), (2628, 236, "Stalowa"), (658, 237, "Prosta"),
                         (2453, 238, "Brzeska"), (198, 239, "Hoza"), (803, 240, "Prosta"), (2473, 240, "Zabkowska"),
                         (349, 240, "Zlota"), (579, 240, "Twarda"), (864, 240, "Smolna"), (1463, 240, "Nowolipie"),
                         (2008, 240, "Dobra"), (743, 240, "Wilcza")):
        p = (old + new)[i]
        assert p.name == street and p.kind == STREET and not p.poi and not (i < 2953 and getattr(p, "look", 0)), (i, p.name, p.poi)
        p.poi = k
    for i in map(int, PHONES.split()):          # as in citycore.c
        p = (old + new)[i]
        assert p.kind == STREET and not p.poi and not (i < 2953 and getattr(p, "look", 0)), i
        p.poi = 218
    for p in new:
        p.name = short(p.name)
    for p in old + new:
        if p.kind == TUNNEL and p.name == "Metro tunnel":
            p.look = RAILWAY
        if p.name == "Tunel Wislostrady":     # the map's data has some of it as a park
            p.look = UNDERPASS
    # the tunnel of the W-Z route under the Old Town, from one mouth to the other; by the
    # east one an escalator goes up to Plac Zamkowy
    west, east, castle = old[1995], old[2036], old[1979]
    assert west.out[E] is east and east.kind == west.kind == castle.kind == STREET
    assert castle.name == "Plac Zamkowy" and castle.out[V] is None and east.out[V] is None
    west.look = east.look = UNDERPASS
    east.out[V], castle.out[V] = castle, east
    # over the tunnel of Wislostrada: the street above it comes back to the road at the south
    # mouth (on the map a path without a name joins them), as it leaves it at the north one
    above, road = old[2014], old[1938]
    assert above.name == "Stefana Jaracza" and road.name.startswith("Wybrzeze Kosciuszk")
    assert above.out[E] is None and road.out[W] is None and road.out[N].look == UNDERPASS
    above.out[E], road.out[W] = road, above
    # the road before a tunnel has its mouth on the side where it goes in
    for i, d in ((1964, S), (1966, E), (1938, N), (1759, N), (1955, E), (2071, W)):
        p = old[i]
        assert not getattr(p, "look", 0) and p.kind in (STREET, PARK) and p.out[d].look == UNDERPASS, i
        p.look = MOUTH + d
    place = old + new
    index = {id(p): i for i, p in enumerate(place)}
    # the street of a way: what the map says; where it says nothing, what both ends are called
    for p in place:
        for d, q in enumerate(p.out[:4]):
            if q is None or not (p.kind in WALKED and q.kind in WALKED):
                p.way[d] = None
            elif p.way[d] is None:
                p.way[d] = min(p, q, key=lambda r: (r.name != p.name or r.name != q.name, index[id(r)])).name
            else:
                p.way[d] = short(p.way[d])
    # the streets that found no free side: from post to post, POSTED of them at a place at
    # most; not in Wilanow, where one is lost on purpose
    extra = []
    for a, b, name in spare + more:
        if a is b or b in a.out or not all(id(p) in index and p.kind in WALKED and getattr(p, "look", 0) in (0, 2)
                                           for p in (a, b)):
            continue
        i, j = sorted((index[id(a)], index[id(b)]))
        if any(e[:2] == (i, j) for e in extra) or any(sum(k in e[:2] for e in extra) >= POSTED for k in (i, j)):
            continue
        extra.append((i, j, short(name or min(a.name, b.name))))
    names = sorted({p.name for p in place} | {w for p in place for w in p.way if w} | {e[2] for e in extra})
    nid = {n: i for i, n in enumerate(names)}
    blob, off = b"", []
    for n in names:
        off.append(len(blob))
        blob += n.encode() + b"\0"
    body = b""
    for p in place:
        out = [NONE if q is None else index[id(q)] for q in p.out]
        for d, q in enumerate(out):
            assert q == NONE or place[q].out[V if d == V else d ^ 2] is p
        body += struct.pack("<HhH2B6H", int(max(0, p.x)), int(p.y), nid[p.name], p.kind,
                            p.poi, *out, getattr(p, "look", 0))
    head[1], head[2], head[6] = len(place), len(names), len(blob)
    ways = b"".join(struct.pack("<H", NONE if w is None else nid[w]) for p in place for w in p.way)
    print("mkworld: %d streets more, from post to post" % len(extra))
    table = sorted([(i, j, nid[n]) for i, j, n in extra] + [(j, i, nid[n]) for i, j, n in extra])
    ways += struct.pack("<H", len(table)) + b"".join(struct.pack("<3H", *e) for e in table)
    return (struct.pack("<4s6H", *head) + body + struct.pack("<%dH" % len(off), *off) + blob +
            b"\0" * (len(blob) & 1) + ways)


def main(argv):
    centre = json.load(open(argv[1]))["elements"]
    east = json.load(open(argv[2]))["elements"]
    south = json.load(open(argv[3]))["elements"]
    pois = json.load(open(argv[4]))["elements"] if len(argv) == 6 else []
    rnd = random.Random(1223)
    xy = metres(centre)
    place, nedges, dropped, spare = streets(centre, xy)
    total = len(place)
    city = place = largest(place)
    parks(centre, city, xy)
    count = collections.defaultdict(collections.Counter)
    for e in pois:
        t, at = e["tags"], e.get("center", e)
        k = 4 if "shop" in t else POIMAP.get(t.get("amenity"))
        if k and "lat" in at:
            x, y = xy(at)
            p = nearest(city, x, y)
            if math.hypot(p.x - x, p.y - y) < 90:
                count[id(p)][k] += 1
    for p in city:
        if count[id(p)]:
            # the rarest kind near a place tells most about it
            p.poi = min(count[id(p)], key=lambda k: (count[id(p)][k], k))
    for k, street, name, lat, lon in SIRENS:
        x, y = xy({"lat": lat, "lon": lon})
        p = nearest(city, x, y, lambda q: q.name.startswith(ascii_(street)))
        if math.hypot(p.x - x, p.y - y) > 200:
            sys.exit("mkworld: %s is too far from its siren" % street)
        p.poi = k
        p.name = ascii_(name) if name else p.name
    # the metro
    station, extra = {}, []
    for e in centre:
        if e["tags"].get("railway") == "station" and e["tags"].get("station") == "subway":
            x, y = xy(e)
            s = Place(x, y, ascii_(e["tags"]["name"]), STATION)
            station[s.name] = s
            up = nearest(city, x, y, lambda p: p.out[V] is None)
            s.out[V], up.out[V] = up, s
            extra.append(s)
    for line in LINES:
        for a, b in zip(line, line[1:]):
            a, b = station[a], station[b]
            n = max(3, int(math.hypot(a.x - b.x, a.y - b.y) // 160))
            extra += chain(a, b, n, "Metro tunnel", TUNNEL)
    # the vault under Zlote Tarasy, off the tunnel nearest to it
    zt = next(e for e in centre if e["tags"].get("name") == "Złote Tarasy")["bounds"]
    x, y = xy({"lat": (zt["minlat"] + zt["maxlat"]) / 2, "lon": (zt["minlon"] + zt["maxlon"]) / 2})
    vault = Place(x, y, "Under Zlote Tarasy", VAULT)
    door = nearest(extra, x, y, lambda p: p.kind == TUNNEL)
    extra += chain(door, vault, 3, "Old service tunnel", TUNNEL) + [vault]
    extra += sewers(city, rnd, 14)
    extra += roofs(city, rnd, 90)
    place = largest(city + extra)
    index = {id(p): i for i, p in enumerate(place)}
    # where it starts, and the forge
    kop, das = station["Centrum Nauki Kopernik"], station["Rondo Daszynskiego"]
    street = [p for p in city if p.kind == STREET and id(p) in index]
    home = nearest(street, kop.x - 250, kop.y + 350)
    forge = nearest(street, das.x + 60, das.y - 200, lambda p: p.out[V] is not kop)
    for k, kind, lat, lon in GUESTS:
        x, y = xy({"lat": lat, "lon": lon})
        q = nearest(place, x, y, lambda q: q.kind == kind and not q.poi and q not in (home, forge)
                    and q.name.startswith(ON.get(k, "")))
        q.poi = k
        q.name = ROOMS.get(k, q.name)
    names = sorted({p.name for p in place})
    nid = {n: i for i, n in enumerate(names)}
    blob, off = b"", []
    for n in names:
        off.append(len(blob))
        blob += n.encode() + b"\0"
    head = struct.pack("<4s6H", b"GZW1", len(place), len(names), index[id(home)],
                       index[id(forge)], index[id(vault)], len(blob))
    body = b"".join(struct.pack("<3H2B5HH", int(max(0, p.x)), int(max(0, p.y)), nid[p.name],
                                p.kind, p.poi,
                                *[NONE if q is None else index[id(q)] for q in p.out], 0)
                    for p in place)
    data = mend(head + body + struct.pack("<%dH" % len(off), *off) + blob)
    along = [p.way for p in place], [[NONE if q is None else index[id(q)] for q in p.out[:4]] for p in place]
    along += [(index[id(a)], index[id(b)], n) for a, b, n in spare if id(a) in index and id(b) in index],
    data = english(sizes(praga(data, east, south, xy, along)))
    open(argv[-1], "wb").write(data)
    kinds = collections.Counter(p.kind for p in place)
    print("mkworld: %d of %d street places kept, %d of %d links dropped" %
          (len(city), total, dropped, nedges))
    print("mkworld: %d places %s on the left bank, home %s, forge %s" %
          (len(place), dict(sorted(kinds.items())), home.name, forge.name))
    print("mkworld: %d places in all, %d bytes" %
          (struct.unpack_from("<H", data, 4)[0], len(data)))


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--english":
        renamed = english(open(sys.argv[2], "rb").read())
        open(sys.argv[2], "wb").write(renamed)
        sys.exit()
    if len(sys.argv) not in (5, 6):
        sys.exit(__doc__)
    main(sys.argv)
