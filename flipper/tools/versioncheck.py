#!/usr/bin/env python3
"""make versioncheck (spec J.4, RS.19): GZ_MAJOR/MINOR/PATCH, GZ_RELEASE and
the newest released section of CHANGELOG.md must agree, and GZ_EPOCH must go
up with every release: compared with the newest tag v* in the history, a new
GZ_RELEASE needs a higher GZ_EPOCH, the same GZ_RELEASE the same GZ_EPOCH (a
tag without GZ_EPOCH, before T33a, counts as epoch 0).  Without git or tags
(a tarball, a shallow clone) the epoch rule is skipped and says so.

--from-min X.Y.Z (UPDATE_FROM_MIN, the oldest release that may install the
update file): from release 0.1.5 on it must be 0.1.5 or newer.  The 0.1.4
system cannot install any update file, it writes over the table of its swap
container.  --from-old allows it for a private build; --only-from checks
nothing else (make update).

Usage: versioncheck.py [--from-min X.Y.Z [--from-old] [--only-from]]
           include/minix/gzversion.h CHANGELOG.md"""
import argparse
import os
import re
import subprocess
import sys


def fields(h):
    v = {}
    for k in ("MAJOR", "MINOR", "PATCH", "RELEASE", "EPOCH"):
        m = re.search(rf"#define\s+GZ_{k}\s+(\S+)", h)
        v[k] = m.group(1) if m else None
    return v


FROM_FIRST = "0.1.5"	# the first release whose gzupdate can install a file


def nums_of(x):
    return tuple(int(n) for n in re.findall(r"\d+", x)[:3])


ap = argparse.ArgumentParser()
ap.add_argument("--from-min")
ap.add_argument("--from-old", action="store_true")
ap.add_argument("--only-from", action="store_true")
ap.add_argument("header")
ap.add_argument("changelog")
a = ap.parse_args()
hpath = a.header
h = open(hpath).read()
v = fields(h)
nums = f"{v['MAJOR']}.{v['MINOR']}.{v['PATCH']}"
rel = v["RELEASE"].strip('"')
bad = []
if (a.from_min is not None and nums_of(rel) >= nums_of(FROM_FIRST)
        > nums_of(a.from_min)):
    why = (f"UPDATE_FROM_MIN {a.from_min} is older than {FROM_FIRST}: the 0.1.4"
           " system cannot install an update file and loses its swap/Rescue"
           " table")
    if a.from_old:
        print(f"versioncheck: {why}; allowed by UPDATE_FROM_OLD=1, do not"
              " publish this file")
    else:
        bad.append(f"{why} (minix.mk; private build: UPDATE_FROM_OLD=1)")
if a.only_from:
    for b in bad:
        print("versioncheck:", b)
    sys.exit(1 if bad else 0)
m = re.search(r"^## (\d+\.\d+\.\d+)", open(a.changelog).read(), re.M)
log = m.group(1) if m else None
if nums != rel:
    bad.append(f"GZ_MAJOR.MINOR.PATCH is {nums}, GZ_RELEASE is {rel}")
if log != rel:
    bad.append(f"CHANGELOG.md's newest release is {log}, GZ_RELEASE is {rel}")
if v["EPOCH"] is None or not v["EPOCH"].isdigit():
    bad.append("GZ_EPOCH missing (spec RS.19)")


def git(*a):
    r = subprocess.run(["git", "-C", os.path.dirname(os.path.abspath(hpath)),
                        *a], capture_output=True, text=True)
    return r.stdout.strip() if r.returncode == 0 else None


note = ""
if not bad:
    tag = git("describe", "--tags", "--abbrev=0", "--match", "v*", "HEAD")
    top = git("rev-parse", "--show-toplevel")
    if tag and top:
        rp = os.path.relpath(os.path.abspath(hpath), top)
        old = git("show", f"{tag}:{rp}")
        if old is None:
            note = f", no {rp} in {tag}: epoch rule skipped"
        else:
            o = fields(old)
            orel = (o["RELEASE"] or '""').strip('"')
            oep = int(o["EPOCH"]) if o["EPOCH"] and o["EPOCH"].isdigit() else 0
            ep = int(v["EPOCH"])
            if orel != rel and ep <= oep:
                bad.append(f"GZ_RELEASE {rel} is new since {tag} ({orel}) but"
                           f" GZ_EPOCH {ep} is not higher than its {oep}"
                           " (spec RS.19: +1 every release)")
            elif orel == rel and o["EPOCH"] and ep != oep:
                bad.append(f"GZ_EPOCH {ep} differs from {tag}'s {oep} but "
                           f"GZ_RELEASE is still {rel}: raise both together")
            else:
                note = f", epoch {ep} ({tag}: {oep})"
    else:
        note = ", no git tag v*: epoch rule skipped"
for b in bad:
    print("versioncheck:", b)
if bad:
    sys.exit(1)
print(f"versioncheck: {rel} ok{note}")
