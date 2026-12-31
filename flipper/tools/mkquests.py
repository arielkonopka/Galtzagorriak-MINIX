#!/usr/bin/env python3
"""mkquests - the quests of the game Galtzagorriak.

  mkquests.py source-dir quests.h quests      make the tests and the file of texts

Reads quests.txt (its head tells the format).  quests.h has the number of quests and
lines, and for whoever defines them first: QUEST_PLACES the places that a test asks for,
QUEST_RULES the tests themselves (questcore.c).  A quest's number is its place in
quests.txt, from 1.  The file has QUEST_LINE bytes for each line: first the titles, then
what is said of the quests that are over, then the hints."""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from telling import marked, packed

TITLE, ROW, LINE, MOST = 24, 28, 60, 56


def fail(no, text):
    sys.exit("quests.txt:%d: %s" % (no, text))


def main(src, header, out):
    quests = []
    for no, line in enumerate(open(os.path.join(src, "quests.txt"), encoding="ascii"), 1):
        line = line.rstrip()
        if not line or line[0] == "#":
            continue
        if line.startswith("= "):
            if len(line) - 2 > TITLE:
                fail(no, "a title has %d letters at most" % TITLE)
            quests.append({"no": no, "title": line[2:], "end": "Done.", "steps": []})
            continue
        if not quests:
            fail(no, "a quest begins with its title")
        q = quests[-1]
        m = re.match(r"(known|done|end):\s*(.+)", line)
        if m:
            q[m[1]] = m[2]
        elif line.startswith("* "):
            q["steps"].append([line[2:].strip()])
        elif line.startswith("  ") and q["steps"] and len(q["steps"][-1]) < 3:
            q["steps"][-1].append(line.strip())
        else:
            fail(no, "what is this?")
        for text in ([q["end"]] if m and m[1] == "end" else
                     [line.strip()] if line.startswith("  ") and len(q["steps"][-1]) == 2 else []):
            if text.count("|") > 1 or max(map(len, marked(text, "quests.txt:%d" % no).split("|"))) > ROW:
                fail(no, "two rows of %d letters at most" % ROW)
    if len(quests) > MOST:
        sys.exit("quests.txt: %d quests at most (CcState.news)" % MOST)
    for q in quests:
        if "known" not in q or "done" not in q or not q["steps"] or q["steps"][-1][0] != "1":
            fail(q["no"], "known, done and steps, the last one * 1")
        for s in q["steps"]:
            if len(s) != 3 or not s[2].startswith("-> "):
                fail(q["no"], "a step is a hint and a goal")
    n = len(quests)
    lines = [q["title"] for q in quests] + [q["end"] for q in quests]
    seen = sorted(set(re.findall(r"\bseen\((\w+)\)", open(os.path.join(src, "quests.txt")).read())) - {"place"})
    with open(header, "w") as f:
        f.write("/* made by flipper/tools/mkquests.py from quests.txt */\n#define QUESTS %d\n#define QUEST_LINE %d\n"
                "#define QUEST_LINES %d\n" % (n, LINE, 2 * n + sum(len(q["steps"]) for q in quests)))
        f.write("/* its goal goes about the city */\n#define QUEST_GOES(n)\t(%s)\n" %
                " || ".join("(n) == %d" % i for i, q in enumerate(quests, 1) if "CC_ROUND" in str(q["steps"])))
        f.write("#ifdef QUEST_PLACES\nstatic const uint16_t quest_seen[] = { %s };\n#endif\n#ifdef QUEST_RULES\n" % ", ".join(seen))
        for what in ("known", "done"):
            f.write("static int %s(const Quests *q, const CcState *s, int n)\n{\n\tswitch (n) {\n" % what)
            for i, q in enumerate(quests, 1):
                f.write("\tcase %d: return (%s) != 0;\n" % (i, q[what]))
            f.write("\t}\n\t(void) q;\n\treturn 0;\n}\n\n")
        f.write("static int step(const Quests *q, const CcState *s, int n, int *goal)\n{\n\tswitch (n) {\n")
        for i, q in enumerate(quests, 1):
            f.write("\tcase %d:\n" % i)
            for when, hint, goal in q["steps"]:
                goal = re.sub(r"\bnone\b", "0", re.sub(r"^place\s+(.*)$", r"QUEST_AT(\1)", goal[3:].strip()))
                f.write("\t\t%s{ *goal = %s; return %d; }\n" % ("" if when == "1" else "if (%s) " % when, goal, len(lines)))
                lines.append(hint)
        f.write("\t}\n\treturn 0;\n}\n#endif\n")
    open(out, "wb").write(b"".join(packed(marked(l, "quests.txt")).ljust(LINE, b"\0") for l in lines))
    print("mkquests: %d quests, %d steps, %d places asked for" % (n, len(lines) - 2 * n, len(seen)))


if len(sys.argv) != 4:
    sys.exit(__doc__)
main(*sys.argv[1:])
