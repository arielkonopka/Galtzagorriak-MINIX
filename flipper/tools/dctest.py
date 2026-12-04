#!/usr/bin/env python3
"""dctest - encrypted /home and swap (#584) in QEMU: the kernel's sector
layer, its key handling and the DCIOC* ioctls (tests/dctest.c).

Usage: dctest.py

Boots a fresh copy of build/qemu/minix/disk.img (make minix disk pkgs,
BOARD qemu) through the first boot, installs the tests package, then
marks /home (hd4) DC_PTYPE (0x9E) and swap (hd3) DC_PTYPE_SWAP (0x9F) in
the MBR, as /etc/setup will:

  boot 2, blank: hd4 DC_BLANK, I/O EKEYLOCKED; rc's fsck and mount fail
         and hd4's bytes are unchanged; swap opens with a key of its own
         (a round trip reads back, the card holds other bytes);
         DCIOCNEWKEY (slot 0: a new KEK, QEMU's 13), DC_OPEN, mkfs -3,
         a file with a marker; DCIOCREWRAP; DCIOCUNWRAP while open EEXIST
  host:  the key-check sector says GZDC; the marker is nowhere on hd4
  boot 3: rc opens /home by itself (the device KEK): the file is there;
         swapon /dev/hd3 crypt (MM takes type 9F), and says crypt
  boot 4, the key storage lost (disk.img.nokek): DC_LOCKED, I/O
         EKEYLOCKED, and hd4 unchanged after rc's fsck and mount
  boot 5, lost again: DCIOCUNWRAP with a wrong passphrase KEK: EACCES;
         with the right one but no storage for a new KEK: EIO; the card
         in another Flipper (DIOCFAKECARD 6: another KEK in the slot):
         still DC_LOCKED; DCIOCUNWRAP with the right passphrase KEK:
         DC_OPEN, mount, the file is there; the key-check sector now
         holds the key wrapped with the other KEK
  boot 6, in the other Flipper (disk.img.otherkek): rc mounts /home
Exit status: the number of failures.
"""
import hashlib
import importlib.util
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location(
	"powercut", os.path.join(HERE, "powercut.py"))
powercut = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(powercut)

fails = 0
KEK = "11" * 16 + "22" * 16		# a passphrase KEK (userland's PBKDF2)
BAD = "33" * 32
MARK = "GZDC-PLAINTEXT-MARKER-584"


def check(ok, what):
	global fails
	print("%s %s" % ("PASS" if ok else "FAIL", what))
	sys.stdout.flush()
	if not ok:
		fails += 1


def mbr(img, types=None):
	"""The four (type, start, size); with types {n: type} set them."""
	with open(img, "r+b") as f:
		m = bytearray(f.read(512))
		if types:
			for n, t in types.items():
				m[446 + 16 * (n - 1) + 4] = t
			f.seek(0)
			f.write(m)
	return [(m[446 + 16 * i + 4],) + struct.unpack("<II",
		bytes(m[454 + 16 * i:462 + 16 * i])) for i in range(4)]


def digest(img, start, size):
	h = hashlib.sha256()
	with open(img, "rb") as f:
		f.seek(start * 512)
		left = size * 512
		while left > 0:
			b = f.read(min(left, 1 << 22))
			if not b:
				break
			h.update(b)
			left -= len(b)
	return h.hexdigest()


def find(img, start, size, what):
	with open(img, "rb") as f:
		f.seek(start * 512)
		left, tail = size * 512, b""
		while left > 0:
			b = f.read(min(left, 1 << 22))
			if not b:
				return False
			if what in tail + b:
				return True
			tail = b[-len(what):]
			left -= len(b)
	return False


def dc(r, args, secs=60):
	out = (r.output("/usr/tests/dctest " + args, secs) or b"").decode(
		errors="replace")
	m = re.findall(r"r=(-?\d+)", out)
	return out, int(m[-1]) if m else None


def state(r, dev):
	out, e = dc(r, "state " + dev)
	m = re.search(r"^(\d+)\r?$", out, re.M)
	return int(m.group(1)) if m and e == 0 else None


def errno(name):
	with open(os.path.join(HERE, "../../include/errno.h")) as f:
		m = re.search(r"#define %s\s+\(_SIGN\s*(\d+)\)" % name, f.read())
	return int(m.group(1))


def boot(keep, nokek=False):
	flag = os.path.join(keep, "build/qemu/minix/disk.img.nokek")
	if nokek:
		open(flag, "w").close()
	elif os.path.exists(flag):
		os.remove(flag)
	r = powercut.Run(0, 0, reuse=keep)
	if not r.login():
		check(False, "login")
		r.close()
		return None
	return r


def stop(r):
	r.sh("sync", 30)
	r.p.kill()
	r.p.wait()


def main():
	EKEYLOCKED, EACCES, EEXIST, EIO = (errno(n) for n in
		("EKEYLOCKED", "EACCES", "EEXIST", "EIO"))
	r = powercut.Run(0, 0)
	keep = r.dir
	img = os.path.join(keep, "build/qemu/minix/disk.img")
	try:
		if not r.login():
			check(False, "first boot and login")
			return 1
		check(r.sh("pkg install /lib/pkg/tests_1.0.tar && sync", 120)
			== 0, "install the tests package")
		stop(r)
		parts = mbr(img, {3: 0x9F, 4: 0x9E})
		_, h4, n4 = parts[3]
		_, h3, n3 = parts[2]
		before = digest(img, h4, n4)

		# boot 2: blank
		r = boot(keep)
		if r is None:
			return fails + 1
		check(state(r, "/dev/hd4") == 3, "blank /home: DC_BLANK")
		out, e = dc(r, "read /dev/hd4")
		check(e == EKEYLOCKED, "blank /home: read EKEYLOCKED (r=%s)" % e)
		out, e = dc(r, "write /dev/hd4")
		check(e == EKEYLOCKED, "blank /home: write refused (r=%s)" % e)
		mnt = (r.output("mount", 30) or b"").decode(errors="replace")
		check("/home" not in mnt, "rc did not mount a blank /home")
		check(state(r, "/dev/hd3") == 2, "swap: DC_OPEN at boot")
		check(r.sh("dd if=/bin/sh of=/dev/hd3 bs=1k count=4 2>/dev/null"
			" && dd if=/dev/hd3 bs=1k count=4 2>/dev/null >/tmp/sw &&"
			" dd if=/bin/sh bs=1k count=4 2>/dev/null >/tmp/sw0 &&"
			" cmp /tmp/sw /tmp/sw0", 60) == 0, "swap: a round trip")
		stop(r)
		check(digest(img, h4, n4) == before,
			"blank /home: not a byte written by rc, fsck and the tries")
		with open(img, "rb") as f:
			f.seek(h3 * 512)
			sw = f.read(4096)
		with open(os.path.join(powercut.MB, "bin/sh"), "rb") as f:
			plain = f.read(4096)
		check(sw != plain and plain[:64] not in sw,
			"swap: other bytes on the card than were written")

		r = boot(keep)
		if r is None:
			return fails + 1
		out, e = dc(r, "newkey /dev/hd4 %s 0" % KEK)
		m = re.search(r"slot (\d+) wrapped ([0-9a-f]{80})", out)
		check(e == 0 and m is not None, "DCIOCNEWKEY: %s" % out.strip())
		wrapped = m.group(2) if m else "00" * 40
		slot = int(m.group(1)) if m else 0
		check(state(r, "/dev/hd4") == 2, "after DCIOCNEWKEY: DC_OPEN")
		out, e = dc(r, "slot /dev/hd4")
		check(out.split()[0:1] == [str(slot)], "DCIOCSLOT: %s" % slot)
		out, e = dc(r, "rewrap /dev/hd4 %s" % KEK)
		check(e == 0 and wrapped in out, "DCIOCREWRAP, same KEK: same blob")
		out, e = dc(r, "unwrap /dev/hd4 %s %s 0" % (KEK, wrapped))
		check(e == EEXIST, "DCIOCUNWRAP while open: EEXIST (r=%s)" % e)
		check(r.sh("mkfs -3 /dev/hd4 && mount /dev/hd4 /home && "
			"(i=0; while test $i -lt 200; do echo %s $i; i=`expr $i + 1`;"
			" done) >/home/mark && umount /dev/hd4 && sync" % MARK, 300)
			== 0, "mkfs -3, mount, a file, umount")
		out, e = dc(r, "write /dev/hd4")
		check(e == 0, "open /home: write and bwrite (r=%s)" % e)
		stop(r)
		with open(img, "rb") as f:
			f.seek(h4 * 512)
			hdr = f.read(80)
		check(hdr[:4] == b"GZDC" and hdr[4] == 1 and hdr[5] == slot
			and hdr[6] == 1, "key-check sector: GZDC v1, slot %d" % slot)
		check(not find(img, h4, n4, MARK.encode()),
			"the marker is nowhere on the card's /home")
		check(not find(img, h4, n4, b"lost+found") and
			not find(img, h4, n4, b"mark\0"),
			"no directory names on the card's /home either")

		# boot 3: rc opens /home with the device KEK
		r = boot(keep)
		if r is None:
			return fails + 1
		mnt = (r.output("mount", 30) or b"").decode(errors="replace")
		check("/dev/hd4 is mounted on /home" in mnt,
			"boot: rc mounted /home by itself")
		out = (r.output("grep -c %s /home/mark" % MARK, 30) or b"").decode()
		check("200" in out, "the file reads back (%s)" % out.strip())
		check(r.sh("swapon /dev/hd3 crypt", 30) == 0,
			"swapon /dev/hd3 crypt (type 9F)")
		out = (r.output("swapon", 30) or b"").decode(errors="replace")
		check("crypt" in out, "swapon says crypt: %s" % out.strip()
			.replace("\r\n", " | "))
		check(r.sh("swapon off", 30) == 0, "swapon off")
		stop(r)
		after = digest(img, h4, n4)

		# boot 4: the key storage lost
		r = boot(keep, nokek=True)
		if r is None:
			return fails + 1
		check(state(r, "/dev/hd4") == 1, "KEK lost: DC_LOCKED")
		out, e = dc(r, "read /dev/hd4")
		check(e == EKEYLOCKED, "KEK lost: read EKEYLOCKED (r=%s)" % e)
		mnt = (r.output("mount", 30) or b"").decode(errors="replace")
		check("/home" not in mnt, "KEK lost: /home not mounted")
		stop(r)
		check(digest(img, h4, n4) == after,
			"KEK lost: not a byte of /home written by rc and fsck")

		# boot 5: restore from the passphrase-wrapped key
		r = boot(keep, nokek=True)
		if r is None:
			return fails + 1
		out, e = dc(r, "unwrap /dev/hd4 %s %s 0" % (BAD, wrapped))
		check(e == EACCES, "a wrong passphrase KEK: EACCES (r=%s)" % e)
		out, e = dc(r, "unwrap /dev/hd4 %s %s 0" % (KEK, wrapped))
		check(e == EIO, "no storage for a new KEK: EIO (r=%s)" % e)
		dc(r, "fake 6")
		check(state(r, "/dev/hd4") == 1,
			"in another Flipper: still DC_LOCKED")
		out, e = dc(r, "unwrap /dev/hd4 %s %s 0" % (KEK, wrapped))
		check(e == 0, "restore: DCIOCUNWRAP (%s)" % out.strip())
		check(state(r, "/dev/hd4") == 2, "restored: DC_OPEN")
		check(r.sh("mount /dev/hd4 /home && grep -c %s /home/mark"
			% MARK, 60) == 0, "restored: mount, the file is there")
		r.sh("umount /dev/hd4", 30)
		stop(r)
		with open(img, "rb") as f:
			f.seek(h4 * 512)
			hdr2 = f.read(80)
		check(hdr2[:8] == hdr[:8] and hdr2[8:48] != hdr[8:48]
			and hdr2[48:80] == hdr[48:80],
			"key-check sector: the key wrapped with the other KEK, "
			"the same check value")

		# boot 6: the other Flipper opens it by itself
		flag = os.path.join(keep, "build/qemu/minix/disk.img.otherkek")
		open(flag, "w").close()
		r = boot(keep)
		if r is None:
			return fails + 1
		mnt = (r.output("mount", 30) or b"").decode(errors="replace")
		check("/dev/hd4 is mounted on /home" in mnt,
			"the other Flipper: rc mounted /home by itself")
		stop(r)
	finally:
		r.close()
	print("dctest: %d failures" % fails)
	return fails


if __name__ == "__main__":
	sys.exit(main())
