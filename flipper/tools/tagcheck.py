#!/usr/bin/env python3
"""tagcheck.py vX.Y.Z - before a release is published: the tag must be
GZ_RELEASE of the source, and GZ_EPOCH higher than in the release before
(the newest tag v* below this commit).  versioncheck.py cannot see either
once the tag is there: the newest tag is then the new one itself."""
import re
import subprocess
import sys

HEADER = "include/minix/gzversion.h"


def git(*a):
    r = subprocess.run(["git", *a], capture_output=True, text=True)
    return r.stdout.strip() if r.returncode == 0 else ""


def field(text, name):
    m = re.search(rf'#define\s+GZ_{name}\s+"?([0-9.]+)', text)
    return m.group(1) if m else ""


tag = sys.argv[1]
now = git("show", f"HEAD:{HEADER}")
release, epoch = field(now, "RELEASE"), int(field(now, "EPOCH") or 0)
if tag != "v" + release:
    sys.exit(f"tagcheck: the tag is {tag}, but GZ_RELEASE is {release}")
before = git("describe", "--tags", "--abbrev=0", "--match", "v*",
             "--exclude", tag, "HEAD")
if not before:
    sys.exit("tagcheck: no earlier tag v* in the history (a shallow clone?)")
old = int(field(git("show", f"{before}:{HEADER}"), "EPOCH") or 0)
if epoch <= old:
    sys.exit(f"tagcheck: GZ_EPOCH {epoch} is not higher than {before}'s {old}")
print(f"tagcheck: {tag} ok, epoch {epoch} ({before}: {old})")
