#!/usr/bin/env python3
"""mkpieces - the registry of the game Galtzagorriak's logic (piece.h and
pieces.txt in src/lib/galtzcity).

  mkpieces.py says source-dir says.h says        the lines pieces can say, and
                                                 cocoa and notices beside them
                                                 (cocoa.txt, notices.txt)
  mkpieces.py native source-dir native.c         every piece for host tests
  mkpieces.py pins source-dir world pins         what is pinned to the places
  mkpieces.py build CROSS source-dir gen-dir registry   compile them all

The heads come first (32 bytes, an unused number all zeros), then the code.
A piece may have 4176 bytes (4 KB + 2%); longer logic is split into several.
One that has data or needs the linker is refused: it could not run from the
game's buffer."""
import os
import random
import re
import struct
import subprocess
import sys
import tempfile
import textwrap

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from telling import marked, packed

MOST, HEAD, EVENTS, SAY, NOTICE = 4176, 32, "emtauxf", 86, 168
# pins: kind of place (0 street, 1 park, 3 tunnel, 4 sewer, 5 roof): piece, percent
TEMPERS = [("Sleepy", 12), ("Proud", 12), ("Playful", 8), ("Old hunter", 5)]
CATS = (0, 1, 5)
SIRENS = {12: "Siren I", 13: "Siren II", 14: "Klobuk", 15: "Giewont",
          16: "Skarbnik", 17: "Twardowski", 18: "Luce Brie",
          19: "Bottle", 20: "Bat John",
          21: "Bat Barbara", 22: "Mad knight", 23: "Dance", 24: "Fox",
          25: "Anatol I", 26: "Anatol II", 27: "Anatol III", 28: "Stale bread",
          29: "Bison", 30: "Hilary", 31: "Bat Mateusz", 32: "Cantore Valutor",
          33: "Sebastian I", 34: "Sebastian II", 35: "Sebastian III",
          36: "Tram stop", 37: "Broken tram", 38: "Bar Janusz",
          39: "The last hipster", 40: "Paper clips", 41: "Copper wire",
          42: "Bike lamp bulb",
          43: "Franciszek", 44: "Dandelions I", 45: "Dandelions II",
          46: "Dandelions III",
          47: "Bald Zbyszek", 48: "Steel grate I", 49: "Steel grate II",
          50: "Steel grate III", 51: "Steel grate IV", 52: "Steel grate V",
          53: "Tolek Banan", 54: "Man of steel",
          55: "The mole I", 56: "The mole II", 57: "The mole III", 58: "The mole's spade", 59: "Merry Romek",
          64: "Mr. Angel", 69: "Pinball Museum",
          70: "Kory", 71: "Miron", 72: "Zofia", 73: "Caretaker's ghost", 74: "Thesis of 1974",
          75: "Grey examiner", 76: "King Ubu", 77: "The flower seller", 78: "Baldy the pit pony",
          79: "Bohdan Boneh", 80: "Master Bartosh", 81: "A head of lettuce", 82: "Fleet Admiral",
          83: "Wes Golden Hands", 84: "The lamplighter", 85: "The Map Maker", 86: "The Tea Master", 87: "Final Balwan", 88: "Sindbad",
          89: "Sindbad's ship", 90: "Ernest's Cactus", 91: "Train Bot", 92: "Mad Moose",
          93: "Johnny the Brave", 94: "Andrew the Manager",
          95: "Irek from Rakowiec", 101: "Secret tram", 102: "Palace of Culture", 103: "Zogg", 104: "Something round",
          105: "The Passenger", 106: "Ticket machine", 107: "Booth to Praga",
          108: "Xmas That Was Not", 109: "The Umbrella Maker", 110: "Mr Litmus", 111: "A bus shelter",
          112: "Mad George", 113: "The Lockpicker", 114: "The Funky Dancer", 115: "George, outside", 116: "Magister Kreda", 117: "Nike", 118: "Animal Parliament", 119: "Pigeon", 120: "Pigeon", 121: "The Crow President", 122: "The Asking Boar",
          123: "Cook Bogna", 124: "Leaf Kuba", 125: "Aunt Bronka", 126: "Mr Tadek",
          **dict.fromkeys(range(96, 101), "Same door"),
          **dict.fromkeys((60, 61, 62, 63, 65, 66, 67, 68), "Trader"),
          127: "Bronze Copernicus",
          128: "Pendulum Keeper",
          129: "Magister Edek",
          130: "Night Astronomer",
          131: "Docent Quint",
          132: "Weather Wanda",
          133: "Quizmaster Lucjan",
          134: "The Repeat",
          135: "The Test Card",
          136: "The Voice-Over",
          137: "Ola Opens",
          138: "Bench Borys",
          139: "Stas in the Queue",
          140: "Lamp Lena",
          141: "Pigeon Pawel",
          142: "Window Krysia",
          143: "Heniek of the Roof",
          144: "Mis Uszaczek",
          145: "Waldek of the Lift", 146: "Halina, Locker 23", 147: "Kiosk Danuta", 148: "Salon Jola", 149: "Zygmunt, cab 5", 150: "Mrs Leokadia", 151: "One-Line Felek", 152: "The Slipper Post", 153: "Zdzich with Paste", 154: "Spokesman Wacek", 155: "Engraver Teofil", 156: "Compere Gucio", 157: "Cloakroom Lucyna", 158: "Lady with Fafik", 159: "Crossword Kazik",
          160: "A slab", 161: "A slab", 162: "A slab", 163: "Pafnucy, Ex Angel", 164: "Pafnucy, Ex Angel", 165: "Wartosz Balaszek",
          166: "Olentzero", 167: "A lamia", 168: "Press Celina", 169: "Caretaker Wiesia", 170: "Plank Zenek", 171: "Marian, Returns", 172: "Bozena, window 5", 173: "Tailor Ignacy",
          174: "Mariusz, plumber", 175: "Yellow Chomp", 176: "Goat Matolko", 177: "Agent J-24", 178: "Gerald of Zoliborz", 179: "Mr Zenon", 180: "Mr One More Hole", 181: "Mietek and Fiat", 182: "Woodchuck", 183: "The Sphinx",
         184: "The Late Judge", 185: "Counsel Later", 186: "Warder of Cell 5", 187: "Ghost on Page 412", 188: "The Sorry Thief", 189: "The Ghost Writer", 190: "Bong Bonifacy", 191: "Beekeeper Roman", 192: "The Quiet Keeper", 193: "Label Gardener", 194: "Daytime Stargazer", 195: "Hook in the tower", 196: "Doctor Maybe", 197: "Chemist Pelagia", 198: "Baker Bolek", 199: "The Soul Tailor", 200: "Night Nurse Wera", 201: "Robot of 1974", 202: "Mr One Plank", 203: "Keeper of 5 Clocks", 204: "Lost Shadow Office", 205: "The Loan Pike", 206: "Going Twice Gustaw", 207: "Detective Junior", 208: "The Last One", 209: "Neighbour", 214: "Letter box", 215: "The silent bench", 216: "Lemming Radek", 217: "Haunted house", 218: "Phone booth", 219: "Mrs. Pelagia", 220: "Milk bar", 221: "Vegan ramen", 222: "The Tipsy Cherry", 223: "Kebab kiosk", 224: "Ryszard, clochard",
         226: "Tuner Klemens", 227: "Timetable Teresa", 228: "Watchman Bogumil", 229: "Madame Releve",
         230: "Mr Nearly", 231: "Lady of 12 Cats", 232: "Glassblower Szymon", 233: "The Understudy",
         234: "Auntie Latch", 235: "Disco Danuta", 236: "Brewer Chmielek", 237: "Team Lead Slawek", 238: "Bazaar Hania", 239: "Celina, no crumbs", 240: "A lock"}    # by the place's poi
PINNED = {0: [("Tram line", 5), ("Camera", 6), ("Vending machine", 3), ("Radio", 4)],
          1: [("Radio", 3)], 2: [("Vending machine", 60), ("Camera", 100)],
          3: [("Radio", 25), ("Warm vent", 15)], 4: [("Warm vent", 14), ("Radio", 5)],
          5: [("Gust of wind", 45), ("Radio", 25), ("Warm vent", 15)]}


def registry(src):
    out = []
    for no, line in enumerate(open(os.path.join(src, "pieces.txt")), 1):
        line = line.split("#")[0].rstrip()
        if line.startswith("= "):
            if int(line[2:]) <= len(out):
                sys.exit("pieces.txt:%d: the number is taken" % no)
            out += [None] * (int(line[2:]) - 1 - len(out))
        elif line:
            f = line[23:].split()
            if len(f) != 4 or len(line[:23].strip()) > 18 or set(f[2]) - set(EVENTS):
                sys.exit("pieces.txt:%d: name, code, level, events, cost" % no)
            out.append((line[:23].strip(), f[0], int(f[1]),
                        sum(1 << EVENTS.index(c) for c in f[2]), int(f[3])))
    return out


def says(src, header, out):
    names, data, radio, advice = [], b"\0" * SAY, 0, 0
    for no, line in enumerate(open(os.path.join(src, "says.txt")), 1):
        if line.startswith("#") or not line.strip():
            continue
        name, text = line.rstrip().split(None, 1)
        text = marked(text, "says.txt:%d" % no)
        if len(packed(text)) > 84 or text.count("|") > 2 or max(map(len, text.split("|"))) > 30:
            sys.exit("says.txt:%d: too long, with a name of 8 letters and she for he" % no)
        # lotimap.c has 15 letters beside the map
        if name in ("MAP_HOME", "MAP_APPLE", "MAP_FORGE") and max(map(len, text.split("|"))) > 15:
            sys.exit("says.txt:%d: too long beside the map" % no)
        names.append(name)
        radio += name.startswith("RADIO")
        advice += name.startswith("ADVICE")
        data += struct.pack("%ds" % SAY, packed(text))
    cocoa = b""
    for no, line in enumerate(open(os.path.join(src, "cocoa.txt")), 1):
        if line.startswith("#"):
            continue
        rows = textwrap.wrap(line.strip(), 30)
        if len(rows) > 3 or len("|".join(rows)) > 84:
            sys.exit("cocoa.txt:%d: too long" % no)
        cocoa += struct.pack("%ds" % SAY, "|".join(rows).encode("ascii"))
    notes = b""
    for no, line in enumerate(open(os.path.join(src, "notices.txt")), 1):
        if line.startswith("#") or not line.strip():
            continue
        rows = textwrap.wrap(marked(line.strip(), "notices.txt:%d" % no), 30)
        if len(rows) > 6 or len(packed("|".join(rows))) >= NOTICE or "|" in line:
            sys.exit("notices.txt:%d: too long" % no)
        notes += struct.pack("%ds" % NOTICE, packed("|".join(rows)))
    with open(header, "w") as f:
        f.write("/* made by flipper/tools/mkpieces.py from says.txt */\n")
        f.write("#define SAY_SIZE %d\n#define SAY_RADIOS %d\n"
                "#define SAY_ADVICES %d\n#define SAY_COCOAS %d\n" %
                (SAY, radio, advice, len(cocoa) // SAY))
        f.write("#define NOTICE_SIZE %d\n#define NOTICES %d\n" % (NOTICE, len(notes) // NOTICE))
        for i, n in enumerate(names, 1):
            f.write("#define SAY_%s %d\n" % (n, i))
    open(out, "wb").write(data)
    open(os.path.join(os.path.dirname(out), "cocoa"), "wb").write(cocoa)
    open(os.path.join(os.path.dirname(out), "notices"), "wb").write(notes)


def native(src, out):
    reg = registry(src)
    with open(out, "w") as f:
        f.write('#include "piece.h"\n')
        for i, r in enumerate(reg, 1):
            if not r:
                continue
            code, level = r[1:3]
            f.write("#undef PIECE\n#undef LEVEL\n#undef PIECE_FN\n#define PIECE %s\n"
                    "#define LEVEL %d\n#define PIECE_FN piece_%d\n"
                    '#include "pieces.c"\n' % (code, level, i))
        f.write("int (*const native[])(PieceEnv *) = { 0, %s };\n" %
                ", ".join("piece_%d" % i if r else "0" for i, r in enumerate(reg, 1)))
        f.write("const int natives = %d;\n" % len(reg))


def pins(src, world, out):
    reg = registry(src)
    number = {r[0]: i for i, r in enumerate(reg, 1) if r}
    data, rnd, n, res = open(world, "rb").read(), random.Random(77), 0, b""
    places = struct.unpack_from("<H", data, 4)[0]
    for i in range(places):
        kind = data[16 + 20 * i + 6]
        got = [number[p] for p, c in PINNED.get(kind, []) if rnd.random() * 100 < c][:3]
        siren = SIRENS.get(data[16 + 20 * i + 7])
        if siren:                # nothing else speaks there
            got = [number[siren]] + [number["Under review"]] * (data[16 + 20 * i + 7] == 60)
            if siren[:5] != "Siren" and kind in CATS:   # the dice of later places stay the same
                rnd.random()
        elif data[16 + 20 * i + 18] == 4:
            got = []            # Wilanow: nothing there is unlike the rest
        if not siren and kind in CATS:
            k = rnd.random() * 100
            for p, c in TEMPERS:
                if 0 <= k < c:
                    got.append(number[p])
                k -= c
        n += len(got)
        for p in got + [0] * (4 - len(got)):
            res += bytes([p & 255, reg[p - 1][3] | p >> 8 << 7 if p else 0])
    open(out, "wb").write(res)
    print("mkpieces: %d pins on %d places, %d bytes" % (n, places, len(res)))


def fnv(b):
    h = 2166136261
    for c in b:
        h = (h ^ c) * 16777619 & 0xFFFFFFFF
    return h


def registry_file(rows):
    heads, text = struct.pack("<II24x", 0x33505A47, len(rows)), b""
    for r in rows:
        if not r:
            heads += bytes(HEAD)
            continue
        name, level, events, cost, code = r
        head = struct.pack("<IH3B19s", HEAD * (len(rows) + 1) + len(text), len(code),
                           events, level, cost, name.encode("ascii"))
        heads += struct.pack("<I", fnv(head + code)) + head
        text += code + bytes(-len(code) % 4)
    return heads + text


def build(cross, src, gen, out):
    rows, most, made = [], (0, ""), 0
    with tempfile.TemporaryDirectory() as tmp:
        obj, raw = os.path.join(tmp, "p.o"), os.path.join(tmp, "p.bin")
        for r in registry(src):
            if not r:
                rows.append(None)
                continue
            name, code, level, events, cost = r
            made += 1
            if not cross:       # host tests on a machine without the ARM compiler
                rows.append((name, level, events, cost, bytes(2)))
                continue
            subprocess.check_call(
                [cross + "gcc", "-mcpu=cortex-m4", "-mthumb", "-mfloat-abi=soft", "-Os",
                 "-std=gnu89", "-ffreestanding", "-fno-jump-tables", "-fno-tree-switch-conversion", "-Wall", "-Werror",
                 "-DPIECE=" + code, "-DLEVEL=%d" % level, "-I" + src, "-I" + gen,
                 "-c", os.path.join(src, "pieces.c"), "-o", obj])
            rel = subprocess.check_output([cross + "objdump", "-r", "-j", ".text", obj], text=True)
            if "R_ARM" in rel:
                sys.exit("mkpieces: %s is not self-contained:\n%s" % (name, rel))
            size = subprocess.check_output([cross + "size", "-A", obj], text=True)
            if re.search(r"^\.(data|bss|rodata)\S*\s+[1-9]", size, re.M):
                sys.exit("mkpieces: %s has data:\n%s" % (name, size))
            subprocess.check_call([cross + "objcopy", "-O", "binary", "-j", ".text", obj, raw])
            text = open(raw, "rb").read()
            if not 0 < len(text) <= MOST:
                sys.exit("mkpieces: %s: %d bytes of code, split it" % (name, len(text)))
            most = max(most, (len(text), name))
            rows.append((name, level, events, cost, text))
    data = registry_file(rows)
    open(out, "wb").write(data)
    print("mkpieces: %d pieces, %d bytes, the longest code %d bytes (%s)" %
          ((made, len(data)) + most))


JOB = {"says": says, "native": native, "pins": pins, "build": build}
if len(sys.argv) < 4 or sys.argv[1] not in JOB:
    sys.exit(__doc__)
JOB[sys.argv[1]](*sys.argv[2:])
