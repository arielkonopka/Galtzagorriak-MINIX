#!/usr/bin/env python3
"""dctest - dcutil and dckey on the PC (make -C tests/diskcrypt test)."""
import hashlib, os, re, subprocess, sys, tempfile, collections

B = sys.argv[1]
DCKEY = os.path.join(B, "dckey")
CLI = os.path.join(B, "kdfcli")
fails = 0

def check(cond, what):
    global fails
    print(("  ok: " if cond else "  FAIL: ") + what)
    if not cond:
        fails += 1

def run(args, inp=None, env=None):
    e = dict(os.environ)
    e.update(env or {})
    p = subprocess.run(args, input=inp, capture_output=True, text=True, env=e)
    return p.returncode, p.stdout, p.stderr

print("dctest: the key derivation (PBKDF2-HMAC-SHA-256) against hashlib")
for pw, salt, it in [("password", "000102030405060708090a0b0c0d0e0f", 1),
                     ("password", "000102030405060708090a0b0c0d0e0f", 2),
                     ("K7pm!2QXw-9rTd", "ffffffffffffffffffffffffffffffff", 1000),
                     ("x" * 32, "00000000000000000000000000000000", 4096),
                     ("a", "a5" * 16, 20000)]:
    rc, out, _ = run([CLI, "kdf", pw, salt, str(it)])
    want = hashlib.pbkdf2_hmac("sha256", pw.encode(), bytes.fromhex(salt), it, 32).hex()
    check(rc == 0 and out.strip() == want, f"kdf {pw[:8]!r} x{it}")

print("dctest: AES key wrap (RFC 3394 section 4.6) and its integrity check")
kek = bytes(range(32)).hex()
key = bytes.fromhex("00112233445566778899aabbccddeeff000102030405060708090a0b0c0d0e0f").hex()
rc, out, _ = run([CLI, "wrap", kek, key])
check(rc == 0 and out.strip() ==
      "28c9f404c4b810f4cbccb35cfb87f8263f5786e2d80ed326cbc7f0e71a99f43bfb988b9b7a02dd21",
      "the RFC vector, and a flipped bit is refused")

print("dctest: calibration")
check(run([CLI, "cal", "0"])[1].strip() == "180000", "a timer that read 0 ticks counts as 1")
check(run([CLI, "cal", "12"])[1].strip() == "20000", "never below 20000 iterations")
check(run([CLI, "cal", "2"])[1].strip() == "90000", "2 ticks of 60: 90000 for 1.5 s")

print("dctest: the passphrase generator")
cs = set("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"
         ".,-_/:;!?@#&*()+=<>[]%$~^|")
check(len(cs) == 88, "88 characters")
kb = set("abcdefghijklmnop" "qrstuvwxyz.,-_'/" "0123456789:;!?@#" "&*()+=<>[]%$\"~^|") \
     | set("ABCDEFGHIJKLMNOPQRSTUVWXYZ")
check(cs == kb - {"'", '"'}, "= the on-screen keyboard's set without the quotes")
lens = collections.Counter()
freq = collections.Counter()
seen = set()
bad = 0
N = 4000
for _ in range(N):
    rc, out, _ = run([DCKEY, "gen"])
    p = out.strip()
    if rc != 0 or not (12 <= len(p) <= 24) or set(p) - cs:
        bad += 1
    lens[len(p)] += 1
    freq.update(p)
    seen.add(p)
check(bad == 0, f"{N} passphrases: 12-24 characters, only the set")
check(len(seen) == N, "all different")
check(sorted(lens) == list(range(12, 25)), "every length 12..24 occurs")
tot = sum(freq.values())
exp = tot / 88
chi = sum((freq[c] - exp) ** 2 / exp for c in cs)
# 87 degrees of freedom: p = 0.001 is about 124
check(chi < 124, f"characters uniform (chi2 {chi:.0f} < 124)")
lexp = N / 13
lchi = sum((lens[n] - lexp) ** 2 / lexp for n in range(12, 25))
check(lchi < 32.9, f"lengths uniform (chi2 {lchi:.1f} < 32.9, 12 d.f.)")
rc, out, _ = run([DCKEY, "gen", "20"])
check(rc == 0 and len(out.strip()) == 20, "gen 20: that long")
check(run([DCKEY, "gen", "25"])[0] != 0, "gen 25: refused")

print("dctest: dckey on a model partition")
d = tempfile.mkdtemp()
dev = os.path.join(d, "hd4")
open(dev, "wb").write(b"\0" * 4096)
plain = os.path.join(d, "hd5")
open(plain, "wb").write(b"\0" * 4096)
open(dev + ".enc", "w").close()
key_file = os.path.join(d, "home.gzkey")

check(run([DCKEY, "state", plain])[0] == 2, "state: a plain partition is plain (exit 2)")
check(run([DCKEY, "state", plain], env={"DCMODEL_NOLAYER": "1"})[0] == 3,
      "state: a kernel without the layer: exit 3 (setup makes /home plain then)")
rc, out, _ = run([DCKEY, "state", dev])
check(rc == 4 and out.strip() == "blank", "state: no key yet, blank (exit 4)")
check(run([DCKEY, "state", os.path.join(d, "nothing")])[0] == 3, "state: no device (exit 3)")
check(run([DCKEY, "wait", dev, "0"])[0] == 4, "wait: blank is not waited for (exit 4)")

rc, out, err = run([DCKEY, "new", "-i", "50", dev, key_file])
pw = out.strip()
check(rc == 0 and 12 <= len(pw) <= 24 and not (set(pw) - cs), "new: a generated passphrase on stdout")
check(os.path.getsize(key_file) == 68, "new: the key file is 68 bytes")
blob = open(key_file, "rb").read()
check(blob[:4] == b"GZKB" and blob[4] == 1 and blob[5] == 1 and
      int.from_bytes(blob[8:12], "little") == 50, "new: header (GZKB, v1, PBKDF2, 50 iterations)")
check(pw.encode() not in blob, "new: the passphrase is not in the file")
check(run([DCKEY, "state", dev])[1].strip() == "open", "new: the partition is open")
check(run([DCKEY, "check", key_file])[0] == 0, "check: a key file")
check(run([DCKEY, "check", dev])[0] == 3, "check: not a key file")

# a lost key (the secure storage wiped): locked again
os.unlink(dev + ".slot")
check(run([DCKEY, "state", dev])[1].strip() == "locked", "slot wiped: locked")
before = open(dev, "rb").read(), open(dev + ".sector0", "rb").read()
rc, _, err = run([DCKEY, "restore", dev, key_file], inp="wrong-passphrase\n")
check(rc == 4, "restore with a wrong passphrase: exit 4")
check(os.path.exists(key_file), "  the file is kept")
check(not os.path.exists(dev + ".slot"), "  nothing stored")
check(run([DCKEY, "restore", dev, key_file], inp="")[0] == 1, "restore with no passphrase: exit 1")
check(run([DCKEY, "restore", dev, dev], inp="x\n")[0] == 3, "restore from a file that is no key file: exit 3")
# the key of another card: same file format, a different partition
other = os.path.join(d, "other")
open(other, "wb").write(b"\0" * 4096)
open(other + ".enc", "w").close()
okey = os.path.join(d, "other.gzkey")
rc, opw, _ = run([DCKEY, "new", "-i", "50", other, okey])
rc, _, _ = run([DCKEY, "restore", dev, okey], inp=opw)
check(rc == 4 and not os.path.exists(dev + ".slot"),
      "restore with another card's key and its own right passphrase: refused, nothing stored")
check(open(dev, "rb").read() == before[0] and open(dev + ".sector0", "rb").read() == before[1],
      "the partition and its key-check sector are unchanged by the failed restores")
rc, _, err = run([DCKEY, "restore", dev, key_file], inp=pw + "\n")
check(rc == 0, "restore with the right passphrase: exit 0")
check(run([DCKEY, "state", dev])[1].strip() == "open", "  open again")
check(not os.path.exists(key_file), "  the key file is wiped from Rescue")
check(run([DCKEY, "wait", dev, "3"])[0] == 0, "wait: open at once")
check(run([DCKEY, "state", dev], env={"DCMODEL_NOKEY": "1"})[0] == 1, "no key at boot: locked")

os.unlink(dev + ".slot")
rc, out, err = run([DCKEY, "new", "-p", "-i", "30", dev, key_file], inp="abcDEF123!?\n")
check(rc == 0 and out == "", "new -p: the passphrase from stdin, nothing printed")
os.unlink(dev + ".slot")
check(run([DCKEY, "restore", dev, key_file], inp="abcDEF123!?\n")[0] == 0, "restore with the typed one")
check(run([DCKEY, "new", "-p", dev, key_file], inp="")[0] == 1, "new -p with nothing on stdin: exit 1")
check(run([DCKEY, "new", "-p", "-i", "30", dev, os.path.join(d, "nodir", "x")], inp="abc\n")[0] == 1,
      "new with an unwritable file: exit 1 (and it says so)")


# --- the on-screen keyboard (homelock.c) offers exactly the generator's characters
import re, subprocess, stat, shutil, tempfile
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
hl = open(os.path.join(ROOT, "gui", "homelock.c")).read()
pages = re.search(r"/\* KB-PAGES \*/(.*?)/\* END-KB-PAGES \*/", hl, re.S).group(1)
kb = set("".join(re.findall(r'"([^"]*)"', pages))) - {" "}
dcs = open(os.path.join(ROOT, "..", "src", "lib", "diskcrypt", "dcutil.c")).read()
cs = "".join(re.findall(r'"([^"]*)"', re.search(r"dc_charset\[DC_CHARSET_N \+ 1\] =(.*?);\n", dcs, re.S).group(1)))
check(kb == set(cs) and len(cs) == 88, "the keyboard pages hold exactly the 88 passphrase characters")

# --- /etc/homeopen against stub dckey / homelock: a locked /home is never touched
def homeopen(dckey_rc, homelock_rcs, crypt=True):
    t = tempfile.mkdtemp()
    for sub in ("etc", "bin"):
        os.mkdir(os.path.join(t, sub))
    log = os.path.join(t, "log")
    def stub(name, body):
        f = os.path.join(t, "bin", name)
        open(f, "w").write("#!/bin/sh\n" + body)
        os.chmod(f, 0o755)
    stub("dckey", 'echo dckey "$@" >>%s\nexit %s\n' % (log, dckey_rc))
    stub("homelock", 'echo homelock "$@" >>%s\nr=`cat %s/n 2>/dev/null || echo 0`\n'
         'set -- %s\nshift $r\necho `expr $r + 1` >%s/n\nexit ${1:-3}\n'
         % (log, t, " ".join(map(str, homelock_rcs)) or "3", t))
    stub("expr", 'exec /usr/bin/expr "$@"\n')
    if crypt:
        open(os.path.join(t, "etc", ".home-crypt"), "w").close()
    src = open(os.path.join(ROOT, "rootfs", "etc", "homeopen")).read()
    src = src.replace("/etc/", t + "/etc/").replace("/bin/", t + "/bin/")
    src = src.replace("sh " + t + "/etc/setup", "echo setup-F >>" + log + "; false")
    open(os.path.join(t, "homeopen"), "w").write(src)
    r = subprocess.run(["sh", "-c", 'PATH=%s/bin:$PATH; home=/dev/hd4; . %s/homeopen; echo "homefs=[$homefs]"; '
                        'echo "locked=`test -f %s/etc/.home-locked && echo y || echo n`"' % (t, t, t)],
                       capture_output=True, text=True)
    lg = open(log).read() if os.path.exists(log) else ""
    shutil.rmtree(t)
    return r.stdout, lg

o, lg = homeopen(0, [])
check("homefs=[/dev/hd4 /home]" in o and "locked=n" in o and "homelock" not in lg, "homeopen: key open: /home is checked and mounted")
o, lg = homeopen(1, [3])
check("homefs=[]" in o and "locked=y" in o and lg.count("homelock") == 1,
      "homeopen: locked, user says continue without: no /home, flag set, no check")
o, lg = homeopen(1, [0, 0, 0])
check("homefs=[]" in o and "locked=y" in o and lg.count("homelock") == 3,
      "homeopen: unlock claims success but the key stays away: three tries, still locked")
o, lg = homeopen(3, [3])
check("homefs=[]" in o, "homeopen: crypt flag and no readable state: stays locked")
o, lg = homeopen(2, [], crypt=False)
check("homefs=[/dev/hd4 /home]" in o and "homelock" not in lg, "homeopen: plain /home: as before")


# the kernel's rules: NEWKEY while open, a KEK slot that does not load
open(dev + ".slot", "wb").write(b"k" * 32)
check(run([DCKEY, "new", "-p", "-i", "30", dev, key_file], inp="x\n")[0] == 1, "new while the key is loaded: refused")
os.unlink(dev + ".slot")
run([DCKEY, "new", "-p", "-i", "30", dev, key_file], inp="abcDEF123!?\n")
os.unlink(dev + ".slot")
rc, _, _ = run([DCKEY, "restore", dev, key_file], inp="abcDEF123!?\n", env={"DCMODEL_NOKEL": "1"})
check(rc == 0, "restore when this Flipper's KEK slot does not load: a new KEK, still opens")
print("DCTEST PASS" if fails == 0 else f"DCTEST FAIL ({fails})")
sys.exit(1 if fails else 0)
