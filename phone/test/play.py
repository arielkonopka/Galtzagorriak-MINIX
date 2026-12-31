#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""play.py program data-folder [shot.ppm [fight pinball street]] - play the phone's engine a little
through its pipes: the title, a new game, a few steps, and the game is kept
when the app goes away.  The saved game stays in a new folder under /tmp."""
import colorsys
import os
import re
import select
import shutil
import subprocess
import sys
import tempfile
import time

UP, DOWN, LEFT, RIGHT, OK, BACK = 1, 2, 4, 8, 16, 32
HEAD = 7
SIZE = HEAD + 128 * 64


def check(ok, what):
    if not ok:
        sys.exit("FAIL: " + what)


class Game:
    def __init__(self, prog, data, home, name="loti"):
        env = dict(os.environ, LOTI_DATA=data, LOTI_HOME=home)
        self.p = subprocess.Popen([name], executable=prog, env=env, bufsize=0,
                                  stdin=subprocess.PIPE, stdout=subprocess.PIPE)

    def frame(self, wait=3.0):
        """The newest frame: read until the game is quiet."""
        got, last = b"", None
        while select.select([self.p.stdout], [], [], wait if last is None else 0.25)[0]:
            chunk = os.read(self.p.stdout.fileno(), 65536)
            if not chunk:
                break
            got += chunk
            while len(got) >= SIZE:
                last, got = got[:SIZE], got[SIZE:]
                check(last[:2] == b"LF", "frame header")
            if last is not None and len(got) == 0 and wait == 0:
                break
        return last

    def moving(self, ms):
        """The newest frame after that time, of a game that is never quiet."""
        end, got, last = time.time() + ms, b"", None
        while time.time() < end or len(got) % SIZE:
            if not select.select([self.p.stdout], [], [], 0.05)[0]:
                continue
            got += os.read(self.p.stdout.fileno(), 65536)
        for i in range(0, len(got), SIZE):
            last = got[i:i + SIZE]
            check(last[:2] == b"LF", "frame header")
        return last

    def touch(self, x, y, wait=1.0, pause=0.3):
        """A finger on the picture; not sooner than it can mean this one."""
        time.sleep(pause)
        self.p.stdin.write(bytes([0x80 | x, y, 0x80 | x, 0x80 | y]))
        return self.frame(wait)

    def slide(self, x, *way):
        """A finger that comes down, goes over some rows and lifts."""
        time.sleep(0.6)
        for i, y in enumerate(way):
            if isinstance(y, tuple):
                x, y = y
            self.p.stdin.write(bytes([0x80 | x, (0x40 if i else 0) | y]))
            time.sleep(0.03)
        self.p.stdin.write(bytes([0x80 | x, 0x80 | y]))
        return self.frame(1.0)

    def stick(self, dx, dy, wait=1.0, here=0):
        """The stick leans there and stays."""
        self.p.stdin.write(bytes([0x40 | dx + 32, here << 7 | dy + 32]))
        return self.frame(wait)

    def tap(self, key):
        self.p.stdin.write(bytes([key, 1, key, 0]))
        return self.frame(1.0)


def ppm(frame, name, k=6):
    hue = {1: 50, 2: 30, 3: 24, 4: 352, 8: 228, 12: 118, 15: 36}

    def rgb(c):
        h, y = c >> 4, 0.06 + 0.88 * (c & 15) / 15
        if h == 0:
            return bytes([int(y * 255)] * 3)
        s = 0.72 if h in (3, 4) else 0.55
        return bytes(int(v * 255) for v in colorsys.hls_to_rgb(hue[h] / 360, y, s))

    out = bytearray()
    for y in range(64):
        row = b"".join(rgb(c) * k for c in frame[HEAD + 128 * y:HEAD + 128 * (y + 1)])
        out += row * k
    with open(name, "wb") as f:
        f.write(b"P6\n%d %d\n255\n" % (128 * k, 64 * k) + out)


def main():
    prog, data = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
    home = tempfile.mkdtemp(prefix="lotiphone")
    g = Game(prog, data, home)
    first = g.frame()
    check(first is not None, "no title screen")
    title = g.frame(0.5) or first
    # each program loti.c starts is known here: one that is not would show the title
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../flipper/gui/loti.c")) as f:
        names = re.findall(r'"/usr/bin/(loti\w+)"', f.read())
    names.remove("lotihop")     # no scene: it makes room on the Flipper, the phone has enough
    check(len(names) > 20, "no list of scenes")
    for name in names:
        s = Game(prog, data, tempfile.mkdtemp(prefix="lotiphone"), name)
        check(s.frame() not in (None, title), "%s shows the title screen" % name)
        s.p.stdin.close()
        s.p.wait(timeout=10)
    with open(os.path.join(home, "version")) as f:
        check(f.read().startswith("1."), "version file")
    for _ in range(20):                         # New game, prologue, map
        f = g.tap(OK) or g.tap(LEFT)            # Mr Angel's question takes no OK
        if f and len(set(f[HEAD:])) > 12:          # the street
            break
    check(os.path.exists(os.path.join(home, "lock")), "no lock while playing")
    walk = None
    for key in (RIGHT, RIGHT, DOWN, LEFT):
        walk = g.tap(key) or walk
    check(walk is not None, "no walk screen")
    check(len(set(walk[HEAD:])) > 12, "the street has no colours: %s" % set(walk[HEAD:]))
    check(0 < walk[2] <= walk[3], "life in the header")
    if len(sys.argv) > 3:
        ppm(walk, sys.argv[3])
    g.p.stdin.close()                           # the app is gone
    check(g.p.wait(timeout=10) == 0, "exit code %s" % g.p.returncode)
    check(os.path.getsize(os.path.join(home, "state")) > 0, "no saved game")
    check(not os.path.exists(os.path.join(home, "lock")), "lock left behind")
    g = Game(prog, data, home)                  # and it goes on
    check(g.frame() is not None, "no title the second time")
    # only with a finger: Continue, and out of the street at some edge
    street = g.touch(30, 52)
    check(street and len(set(street[HEAD:])) > 12, "Continue by a finger")
    name = street[HEAD:HEAD + 128 * 7]
    for x, y in ((3, 31), (124, 31), (64, 10), (64, 51)) * 3:
        street = g.touch(x, y, 0.6) or street
        if street[HEAD:HEAD + 128 * 7] != name:
            break
    else:
        check(False, "no walk by a finger")
    g.p.stdin.close()
    check(g.p.wait(timeout=10) == 0, "exit code after the walk")

    with open(os.path.join(home, "cards"), "w") as f:
        f.write("of the game before")
    g = Game(prog, data, home)                  # New game puts all of the old one away
    g.frame()
    for key in (RIGHT, OK, LEFT):
        g.tap(key)
    g.p.stdin.close()
    check(g.p.wait(timeout=10) == 0, "exit code after New game")
    for name in ("state", "cards"):
        check(os.path.exists(os.path.join(home, name + ".old")), "New game left the old %s" % name)
    check(not os.path.exists(os.path.join(home, "cards")), "New game goes on with the old cards")

    home = tempfile.mkdtemp(prefix="lotiphone")     # a new game, only by fingers
    g = Game(prog, data, home)
    g.frame()
    for _ in range(30):
        f = g.touch(100, 60)
        if f and len(set(f[HEAD:])) > 12 and os.path.exists(os.path.join(home, "graph")):
            break
    else:
        check(False, "no street by a finger")
    g.p.stdin.close()
    check(g.p.wait(timeout=10) == 0, "exit code after the fingers")

    if len(sys.argv) > 4:                       # a fight, only by fingers
        home = tempfile.mkdtemp(prefix="lotiphone")
        shutil.copy(sys.argv[4], os.path.join(home, "state"))
        g = Game(prog, data, home)
        g.frame()
        before = g.touch(30, 52)
        for _ in range(4):                      # still tapping: that chooses nothing
            busy = g.touch(40, 31, 0.2, 0.05)
            check(busy is None, "tapping on into the fight chose something")

        def said(f):                            # the two lines under the choices
            return f[HEAD + 128 * 45:HEAD + 128 * 56]

        def lit(f):                             # the row in white on black
            return [i for i in range(6) if f[HEAD + 128 * (8 + 6 * i) + 84] == 0]
        check(before and lit(before) == [0], "no fight by a finger")
        side = g.slide(20, 11, (110, 11))       # off to the side, over the beast
        check(side is None or said(side) == said(before), "sliding aside chose something")
        off = g.slide(20, 11, 23, 60)           # over the rows and off the list
        check(off and lit(off) == [2], "the row under the finger is not lit")
        check(said(off) == said(before), "a finger that slid off chose something")
        # from Flee up to Strike, with a thumb that rests on an arrow
        g.p.stdin.write(bytes([LEFT, 1]))
        hit = g.slide(20, 28, 22, 11)
        g.p.stdin.write(bytes([LEFT, 0]))
        check(hit and lit(hit) == [0], "Strike is not lit")
        check(said(hit) != said(before), "Strike by a finger does nothing")
        ppm(hit, sys.argv[3].replace(".ppm", "-fight.ppm"))
        g.p.stdin.close()
        check(g.p.wait(timeout=10) == 0, "exit code after the fight")
    if len(sys.argv) > 6:
        home = tempfile.mkdtemp(prefix="lotiphone")     # the stick: he walks until it is let go
        shutil.copy(sys.argv[6], os.path.join(home, "state"))
        g = Game(prog, data, home)
        g.frame()
        street = g.tap(OK)
        check(street and len(set(street[HEAD:])) > 12, "no street for the stick")
        check(street[6] == 0, "arrows are wanted in the street")
        seen = {bytes(street[HEAD:])}
        g.stick(31, 0, 0)
        for _ in range(12):
            f = g.moving(0.1)
            if f:
                seen.add(bytes(f[HEAD:]))
        check(len(seen) > 5, "the stick moves nobody: %d pictures" % len(seen))
        g.stick(0, 0, 0)
        g.moving(0.3)
        f = g.stick(3, -3, 1.0)                  # near the middle: nobody walks
        check(f is None, "he walks on without the stick")
        check(g.p.poll() is None, "the stick ended the game")
        g.p.stdin.close()
        g.p.wait(timeout=10)

        home = tempfile.mkdtemp(prefix="lotiphone")     # pinball: two arrows, no stick
        shutil.copy(sys.argv[5], os.path.join(home, "state"))
        g = Game(prog, data, home)
        g.frame()
        menu = g.tap(OK)
        check(menu and menu[6] == 0, "arrows are wanted in a menu")
        time.sleep(0.6)
        lit = g.stick(0, 31, 0.5)                # the stick chooses in a menu, a row for a flick
        check(lit and lit[HEAD:] != menu[HEAD:], "the stick chooses nothing")
        g.stick(0, 0, 0.1)
        back = g.stick(0, -31, 0.5)
        check(back and back[HEAD:] == menu[HEAD:], "and not back")
        g.stick(0, 0, 0.1)
        g.stick(0, 31, 0.5)
        g.stick(0, 0, 0.1)
        # a push up and OK, all at once: OK is for the row that the push went to
        g.p.stdin.write(bytes([0x60, 0x01, 0x60, 0x20, OK, 1, OK, 0]))
        table = g.moving(1.0)
        check(table and table[6] == 1, "no arrows for the flippers")
        g.p.stdin.write(bytes([BACK, 1, BACK, 0]))
        for _ in range(12):
            f = g.touch(60, 30, 0.5) or table
            if f[6] == 0:
                break
        else:
            check(False, "the arrows stay after the game")
        g.p.stdin.close()
        g.p.wait(timeout=10)
    print("play: all passed")


main()
