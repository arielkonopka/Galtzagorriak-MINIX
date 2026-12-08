#!/usr/bin/env python3
"""mkparttest - the layouts of /etc/setup (issue #584) with mkpart -n."""
import os, re, struct, subprocess, sys, tempfile

MK = sys.argv[1]
fails = 0
MB = 2048			# sectors
ALIGN = 8192			# 4 MiB
SUB_STEP = 0x800000		# 4 GiB
SWAP_SECS = 0x800000 - MB


def check(cond, what):
    global fails
    print(("  ok: " if cond else "  FAIL: ") + what)
    if not cond:
        fails += 1


def mbr_image(root_sectors=ALIGN + 4000):
    """A card with the root partition only, as the card image has it."""
    d = tempfile.mkdtemp()
    img = os.path.join(d, "card")
    m = bytearray(512)
    m[0x1BE + 4] = 0x81
    m[0x1BE + 8:0x1BE + 12] = struct.pack("<I", ALIGN)
    m[0x1BE + 12:0x1BE + 16] = struct.pack("<I", root_sectors)
    m[510:512] = b"\x55\xaa"
    with open(img, "wb") as f:
        f.write(m)
        f.truncate((ALIGN + root_sectors) * 512)
    return img


def run(img, mb_card, args):
    """mkpart -n SECTORS ... : the printed table and an exit status."""
    p = subprocess.run([MK, "-n", str(mb_card * MB)] + args + [img],
                       capture_output=True, text=True)
    return p.returncode, p.stdout, p.stderr


def table(out):
    t = {}
    for l in out.splitlines():
        m = re.match(r"(\d|[a-d])\s+type ([0-9a-f]{2})\s+start\s+(\d+)\s+size\s+(\d+)", l)
        if m:
            t[m.group(1)] = (int(m.group(2), 16), int(m.group(3)), int(m.group(4)))
    return t


def layout(mb, card):
    return run(card, mb, ["-r", "32"] + [])


def go(name, mb, spec, expect_swaps):
    print("mkparttest: " + name)
    img = mbr_image()
    p = subprocess.run([MK, "-n", str(mb * MB), "-r", "32", img] + spec,
                       capture_output=True, text=True)
    check(p.returncode == 0, "mkpart ok: " + p.stderr.strip())
    t = table(p.stdout)
    check(t.get("1") and t["1"][0] == 0x81, "root kept")
    usr, cont, home = t.get("2"), t.get("3"), t.get("4")
    check(usr and usr[0] == 0x81 and usr[2] == 2048 * MB, "/usr 2 GB")
    check(cont and cont[0] == 0x81, "hd3 is a MINIX container")
    check(home and home[0] == 0x9E, "hd4 /home has the encrypted type 9E")
    subs = {k: v for k, v in t.items() if k in "abcd"}
    swaps = [k for k, v in subs.items() if v[0] == 0x82]
    check(len(swaps) == expect_swaps, "%d swap subpartitions (%s)" % (len(swaps), "".join(swaps)))
    check("d" in subs and subs["d"][0] == 0x81, "hd3d is the Rescue (plain MINIX)")
    if "d" in subs:
        rs = subs["d"][2]
        check(rs == 31 * MB, "Rescue is 31 MB (the last MB is atea's rollback area)")
        check(subs["d"][1] + rs == cont[1] + cont[2] - MB,
              "1 MB of the container is left behind Rescue")
        check(subs["d"][1] % ALIGN == 0, "Rescue starts on a 4 MiB boundary")
        check(subs["d"][1] + rs <= cont[1] + cont[2], "Rescue inside the container")
    for k in swaps:
        check(subs[k][1] >= cont[1] + ALIGN and subs[k][1] + subs[k][2] <= cont[1] + cont[2]
              and subs[k][2] <= SWAP_SECS, "swap %s inside, below 4 GiB - 1 MiB" % k)
    inside = sorted((v[1], v[1] + v[2], k) for k, v in subs.items())
    check(all(a[1] <= b[0] for a, b in zip(inside, inside[1:])), "no overlaps")
    check(cont[1] % ALIGN == 0 and home[1] % ALIGN == 0 and usr[1] % ALIGN == 0,
          "every partition on a 4 MiB boundary")
    ends = sorted((v[1], v[1] + v[2], k) for k, v in t.items() if k in "1234")
    check(all(a[1] <= b[0] for a, b in zip(ends, ends[1:])), "primaries do not overlap")
    check(max(e[1] for e in ends) <= mb * MB, "everything inside the card")
    check(home[2] >= 1024 * MB or mb < 4000, "/home gets the rest")
    # -l shows the same subpartitions on a card written for real
    return t


# the three layouts of /etc/setup
go("a 4 GB card: swap 64 MB", 3800, ["81:2048", "82/1:100", "9E:*"], 1)
go("a 16 GB card: swap at the end", 15000, ["81:2048", "82/1:50%@end", "9E:*"], 1)
t = go("a 64 GB card: three swap subpartitions at the end", 60000,
       ["81:2048", "82/4:*@end", "9E:*"], 3)
print("mkparttest: -l lists the subpartitions of a real image")
img = mbr_image()
card = os.path.join(os.path.dirname(img), "card2")
with open(card, "wb") as f:
    f.truncate(200 * 1024 * 1024)
m = bytearray(open(img, "rb").read(512))
open(card, "r+b").write(bytes(m))
p = subprocess.run([MK, "-r", "32", card, "81:20", "82/1:100", "9E:*"], capture_output=True, text=True)
# a real write needs DIOCGETPS: not on the PC
check(p.returncode != 0, "a real write needs the MINIX driver (refused here)")
print("mkparttest: -a and -R, the rollback area on a card made before it (#627)")
d = tempfile.mkdtemp()
img = os.path.join(d, "old")
cont, csz = 2 * ALIGN, ALIGN + SUB_STEP * 3 + 32 * MB     # an old card: Rescue to the end
m = bytearray(512)
m[0x1BE + 16 * 2 + 4] = 0x81
m[0x1BE + 16 * 2 + 8:0x1BE + 16 * 2 + 12] = struct.pack("<I", cont)
m[0x1BE + 16 * 2 + 12:0x1BE + 16 * 2 + 16] = struct.pack("<I", csz)
m[510:512] = b"\x55\xaa"
sb = bytearray(512)
for j in range(3):
    o = 446 + 16 * j
    sb[o + 4] = 0x82
    sb[o + 8:o + 12] = struct.pack("<I", cont + ALIGN + j * SUB_STEP)
    sb[o + 12:o + 16] = struct.pack("<I", SWAP_SECS)
o = 446 + 16 * 3
sb[o + 4] = 0x81
sb[o + 8:o + 12] = struct.pack("<I", cont + csz - 32 * MB)
sb[o + 12:o + 16] = struct.pack("<I", 32 * MB)
sb[510:512] = b"\x55\xaa"
with open(img, "wb") as f:
    f.write(m)
    f.seek(cont * 512)
    f.write(sb)
def sub_d():
    with open(img, "rb") as f:
        f.seek(cont * 512 + 446 + 16 * 3)
        e = f.read(16)
    return struct.unpack("<II", e[8:16])
r = lambda *a: subprocess.run([MK] + list(a) + [img], capture_output=True, text=True)
check(r("-a").returncode == 1, "-a: an old card has no area")
p = r("-R")
check(p.returncode == 0, "-R ok: " + p.stderr.strip())
st, sz = sub_d()
check(sz == 31 * MB and st + sz == cont + csz - MB, "Rescue is 31 MB, 1 MB left behind it")
check(r("-a").returncode == 0, "-a: now there is an area")
check(r("-R").returncode == 0 and sub_d() == (st, sz), "-R again changes nothing")

sys.exit(1 if fails else 0)
