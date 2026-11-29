#!/usr/bin/env python3
"""test(1) and [ (src/commands/simple/test.c, also built into the shell):
results for a table of expressions.  The binary is built for the PC with
the sanitizers, so an out-of-bounds read or a deep recursion shows too.

usage: testtest.py BINARY
"""
import os
import subprocess
import sys
import tempfile

SYN = b": syntax error\n"


def run(binary, name, args, cwd):
    p = subprocess.run([name] + args, executable=binary, cwd=cwd,
                       capture_output=True, stdin=subprocess.DEVNULL)
    return p.returncode, p.stderr


def main():
    binary = os.path.abspath(sys.argv[1])
    cases = [
        # name, arguments, status, end of stderr
        ("test", [], 1, b""),
        ("test", ["a"], 0, b""),
        ("test", [""], 1, b""),
        ("test", ["-f", "f"], 0, b""),
        ("test", ["-f", "d"], 1, b""),
        ("test", ["-d", "d"], 0, b""),
        ("test", ["-s", "empty"], 1, b""),
        ("test", ["-s", "f"], 0, b""),
        ("test", ["-e", "nofile"], 1, b""),
        ("test", ["-x", "f"], 0, b""),
        ("test", ["-z", ""], 0, b""),
        ("test", ["-n", ""], 1, b""),
        ("test", ["a", "=", "a"], 0, b""),
        ("test", ["a", "!=", "a"], 1, b""),
        ("test", ["5", "-gt", "3"], 0, b""),
        ("test", ["5", "-lt", "3"], 1, b""),
        ("test", [" 7 ", "-eq", "7"], 0, b""),
        ("test", ["-3", "-le", "-3"], 0, b""),
        ("test", ["f", "-newer", "nofile"], 0, b""),
        ("test", ["a", "-a", ""], 1, b""),
        ("test", ["a", "-o", ""], 0, b""),
        ("test", ["", "-o", "", "-o", "a"], 0, b""),
        ("test", ["a", "-a", "b", "-a", ""], 1, b""),
        ("test", ["", "-a", "a", "-o", "a"], 0, b""),
        ("test", ["!", "a"], 1, b""),
        ("test", ["!", ""], 0, b""),
        ("test", ["(", "a", ")"], 0, b""),
        ("test", ["(", "", "-o", "a", ")", "-a", "a"], 0, b""),
        # errors: status 1 and one message
        ("test", ["(", "a"], 1, b"test" + SYN),
        ("test", ["1x", "-eq", "1"], 1, b"test" + SYN),
        ("test", ["1", "-eq", "x1"], 1, b"test" + SYN),
        ("test", ["-f"], 1, b"test" + SYN),
        ("test", ["a", "="], 1, b"test" + SYN),
        ("test", ["a", "-a"], 1, b"test" + SYN),
        ("test", ["a", "-o"], 1, b"test" + SYN),
        ("test", ["-t", "x"], 1, b"test" + SYN),
        ("test", [")"], 1, b"test" + SYN),
        # [
        ("[", ["a", "=", "a", "]"], 0, b""),
        ("[", ["a", "=", "b", "]"], 1, b""),
        ("[", ["]"], 1, b""),
        ("[", ["a", "=", "a"], 1, b"test: ] missing\n"),
        ("[", ["(", "]"], 1, b"[" + SYN),
        # "!" and "(" nest 16 deep; "-a" and "-o" are loops
        ("test", ["!"] * 16 + ["a"], 0, b""),
        ("test", ["!"] * 15 + ["a"], 1, b""),
        ("test", ["!"] * 17 + ["a"], 1, b"test" + SYN),
        ("test", ["("] * 16 + ["a"] + [")"] * 16, 0, b""),
        ("test", ["("] * 400 + ["a"] + [")"] * 400, 1, b"test" + SYN),
        ("test", ["a", "-a"] * 2000 + ["a"], 0, b""),
        ("test", ["", "-o"] * 2000 + ["a"], 0, b""),
        ("test", ["a", "-a"] * 2000 + [""], 1, b""),
    ]
    fails = 0
    with tempfile.TemporaryDirectory() as d:
        with open(os.path.join(d, "f"), "w") as f:
            f.write("x")
        os.chmod(os.path.join(d, "f"), 0o755)
        open(os.path.join(d, "empty"), "w").close()
        os.mkdir(os.path.join(d, "d"))
        for name, args, status, err in cases:
            st, e = run(binary, name, args, d)
            ok = st == status and e == err
            if not ok:
                fails += 1
                shown = " ".join(args) if len(args) < 12 else \
                    "%s ... (%d words)" % (" ".join(args[:4]), len(args))
                print("FAIL %s %s: status %d (want %d), stderr %r"
                      % (name, shown, st, status, e[-80:]))
    print("testtest: %d cases, %d failed" % (len(cases), fails))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
