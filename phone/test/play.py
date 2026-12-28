#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""play.py program data-folder [shot.ppm] - play the phone's engine a little
through its pipes: the title, a new game, a few steps, and the game is kept
when the app goes away.  The saved game stays in a new folder under /tmp."""
import colorsys
import os
import select
import subprocess
import sys
import tempfile

UP, DOWN, LEFT, RIGHT, OK, BACK = 1, 2, 4, 8, 16, 32
SIZE = 6 + 128 * 64


def check(ok, what):
    if not ok:
        sys.exit("FAIL: " + what)


class Game:
    def __init__(self, prog, data, home):
        env = dict(os.environ, LOTI_DATA=data, LOTI_HOME=home)
        self.p = subprocess.Popen(["loti"], executable=prog, env=env, bufsize=0,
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
        row = b"".join(rgb(c) * k for c in frame[6 + 128 * y:6 + 128 * (y + 1)])
        out += row * k
    with open(name, "wb") as f:
        f.write(b"P6\n%d %d\n255\n" % (128 * k, 64 * k) + out)


def main():
    prog, data = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
    home = tempfile.mkdtemp(prefix="lotiphone")
    g = Game(prog, data, home)
    check(g.frame() is not None, "no title screen")
    with open(os.path.join(home, "version")) as f:
        check(f.read().startswith("1."), "version file")
    for _ in range(20):                         # New game, prologue, map
        f = g.tap(OK)
        if f and len(set(f[6:])) > 12:          # the street
            break
    check(os.path.exists(os.path.join(home, "lock")), "no lock while playing")
    walk = None
    for key in (RIGHT, RIGHT, DOWN, LEFT):
        walk = g.tap(key) or walk
    check(walk is not None, "no walk screen")
    check(len(set(walk[6:])) > 12, "the street has no colours: %s" % set(walk[6:]))
    check(0 < walk[2] <= walk[3], "life in the header")
    if len(sys.argv) > 3:
        ppm(walk, sys.argv[3])
    g.p.stdin.close()                           # the app is gone
    check(g.p.wait(timeout=10) == 0, "exit code %s" % g.p.returncode)
    check(os.path.getsize(os.path.join(home, "state")) > 0, "no saved game")
    check(not os.path.exists(os.path.join(home, "lock")), "lock left behind")
    g = Game(prog, data, home)                  # and it goes on
    check(g.frame() is not None, "no title the second time")
    g.tap(BACK)
    check(g.p.wait(timeout=10) == 0, "Back on the title")
    print("play: all passed")


main()
