#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build irdb.idx, the model index of the Infrared app (issue #484).

    irdbindex.py IRDB_DIR > irdb.idx

IRDB_DIR is the folder that holds Flipper-IRDB's <Category>/<Brand>/<Model>.ir
(the stock SD card's infrared/assets).  One line per model file:

    N path<TAB>PROTO:addr=cmd,cmd,...;PROTO:addr=cmd,...

N is the number of buttons in the file, path is relative to IRDB_DIR, and addr
and cmd are the parsed signals' address and command as hex numbers (the four
bytes of the file read little endian, as the Flipper reads them).  A line is
at most 1000 characters (the Infrared app reads one line at a time into a
fixed buffer): commands that do not fit are left out, so the model can only be
missed, never wrongly matched.  Files with no parsed signal and the universal
databases directly in IRDB_DIR are not indexed.  Lines are sorted by path.
"""
import os
import sys

MAXLINE = 1000


def scan(path):
    n = 0
    groups = {}
    cur = {}
    for raw in open(path, encoding='latin-1'):
        ln = raw.strip()
        if ln.startswith('#') or ':' not in ln:
            continue
        k, v = ln.split(':', 1)
        k, v = k.strip(), v.strip()
        if k == 'name':
            if cur.get('type') == 'parsed' and {'protocol', 'address', 'command'} <= cur.keys():
                groups.setdefault((cur['protocol'], cur['address']), []).append(cur['command'])
            if cur is not None and 'name' in cur:
                n += 1
            cur = {'name': v}
        elif k in ('type', 'protocol'):
            cur[k] = v
        elif k in ('address', 'command'):
            try:
                cur[k] = int.from_bytes(bytes(int(x, 16) for x in v.split()), 'little')
            except ValueError:
                cur.pop(k, None)
    if cur.get('type') == 'parsed' and {'protocol', 'address', 'command'} <= cur.keys():
        groups.setdefault((cur['protocol'], cur['address']), []).append(cur['command'])
    if 'name' in cur:
        n += 1
    return n, groups


def line(rel, n, groups):
    head = '%d %s\t' % (n, rel)
    room = MAXLINE - len(head)
    out = []
    for (proto, addr), cmds in groups.items():
        g = '%s:%X=' % (proto, addr)
        cs = []
        for c in dict.fromkeys(cmds):
            piece = '%X' % c
            if room - len(g) - len(','.join(cs + [piece])) - 1 < 0:
                break
            cs.append(piece)
        if not cs:
            continue
        g += ','.join(cs)
        if room - len(g) - (1 if out else 0) < 0:
            continue
        room -= len(g) + (1 if out else 0)
        out.append(g)
    return head + ';'.join(out) if out else None


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    top = sys.argv[1]
    rows = []
    for dp, dn, fn in os.walk(top):
        for f in fn:
            if not f.lower().endswith('.ir'):
                continue
            full = os.path.join(dp, f)
            rel = os.path.relpath(full, top).replace(os.sep, '/')
            if '/' not in rel:
                continue
            n, groups = scan(full)
            ln = line(rel, n, groups) if '\t' not in rel else None
            if ln:
                rows.append((rel, ln))
    rows.sort()
    for _, ln in rows:
        print(ln)


if __name__ == '__main__':
    main()
