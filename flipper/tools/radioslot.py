#!/usr/bin/env python3
"""radioslot - R2b.1a in QEMU (task T30a): `pkg flash` keeps out of the
radio slot.  Needs `make minix disk` (the QEMU image, normal INIT).

QEMU's flash layout (hal/qemu/board.c) has its installed region at 0x48000;
its first free page is 0x52000 (two directory pages and /dev/rom before
it).  With /etc/radio.slot = 0x08052000 nothing fits below the slot: the
install must fail and name the slot; a slot higher up leaves room; without
the file the install works as before.  `radio` prints the layout with the
slot, `radio list` the (empty) card.

Part 2, `radioslot.py sfsa`: QEMU with a fake SFSA (hal/qemu/board.c
FAKE_SFSA); the installed region goes from one QEMU run to the next
through the monitor (pmemsave, then a loader file), as a CPU2 stack swap
would leave it.  Run 1 today's layout, a program installed at 0x52000;
run 2 SFSA 0x5F000 (programs end at 0x53000): the record is past the
end, MM marks it dead at boot, sed runs from RAM; run 3 today's
layout again: the record stays dead.  Run 4 SFSA 0x5D000 (no room below
the guard): neither region, `pkg flash` refuses, the system runs.

Part 3, `radioslot.py cache`: the text cache gives way to installs (#510,
#109).  Part 4, `radioslot.py cachedead`: entries the cache gave up stay
dead after a reboot with a lower start, and a reinstalled text is not
left in the cache's pages (#520); an install drops the records of files
that are gone when it finds no room (#109).
"""
import importlib.util
import os
import re
import socket
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location(
	"powercut", os.path.join(HERE, "powercut.py"))
powercut = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(powercut)


FAKE_SFSA = 0x000CFFE0
REGION = (0x48000, 0x87F00)		# up to the config words (FAKE_SFSA, CUT_CFG)


def qemu_extra(sfsa, region, mon):
	a = ["-monitor", "unix:%s,server=on,wait=off" % mon]
	if sfsa:
		a += ["-device", "loader,addr=0x%x,data=%d,data-len=4"
			% (FAKE_SFSA, sfsa)]
	if region:
		a += ["-device", "loader,file=%s,addr=0x%x" % (region, REGION[0])]
	return a


def installed(r):
	"""The number of installed programs (free -v) and the CPU2 line."""
	out = r.output("free -v | grep installed")
	m = re.search(rb"installed programs: (\d+).*CPU2 flash from (\w+)",
		out or b"")
	return (int(m.group(1)), m.group(2).decode()) if m else (None, out)


def save_region(r, mon, path):
	"""sync, then the installed region to path (QEMU monitor)."""
	r.sh("sync")
	s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
	s.connect(mon)
	s.settimeout(10)
	got = b""
	try:
		while b"(qemu)" not in got:
			got += s.recv(4096)
		s.sendall(b"pmemsave 0x%x 0x%x \"%s\"\n" % (REGION[0],
						REGION[1], path.encode()))
		got = b""
		while b"(qemu)" not in got:
			got += s.recv(4096)
	except socket.timeout:
		print("radioslot: monitor: %r" % got)
	s.close()
	return os.path.exists(path) and os.path.getsize(path) == REGION[1]


def od_ok(r):
	"""/tmp/p is sed (10 KB of text: 3 pages from 0x52000)."""
	out = r.output("echo hi | /tmp/p s/h/j/")
	return out is not None and b"ji" in out


def boot(sfsa, region, reuse, tag):
	mon = os.path.join(tempfile.mkdtemp(prefix="rsmon"), "m")
	r = powercut.Run(0, 0, reuse=reuse,
			 extra=qemu_extra(sfsa, region, mon))
	return r, mon


def stop(r):
	"""QEMU off, the card kept for the next run."""
	r.p.kill()
	r.p.wait()


def sfsa_end(bad):
	for b in bad:
		print("radioslot: FAIL " + b)
	if not bad:
		print("radioslot: pass")
	return 1 if bad else 0


def sfsa_main():
	bad = []
	keep = tempfile.mkdtemp(prefix="rsregion")
	reg1, reg2 = os.path.join(keep, "r1"), os.path.join(keep, "r2")
	r, mon = boot(0, None, None, "1")
	try:
		if not r.login():
			return sfsa_end(["run 1: no login"])
		n0, c = installed(r)
		if n0 is None:
			return sfsa_end(["free: %r" % c])
		r.sh("cp /bin/sed /tmp/p; sync")
		for i in range(3):	# /usr may not be mounted yet
			out = r.output("pkg flash /tmp/p 2>&1; echo rc=$?", 120)
			if out is not None and b"is missing" not in out:
				break
			time.sleep(5)
		n1, c = installed(r)
		if out is None or b"rc=0" not in out or n1 != n0 + 1:
			bad.append("run 1: install: %r, %r -> %r" % (out, n0, n1))
		if not save_region(r, mon, reg1):
			bad.append("run 1: no region dump")
		card = r.dir
	finally:
		stop(r)
	if bad:
		return sfsa_end(bad)
	r, mon = boot(0x5F000, reg1, card, "2")
	try:
		if not r.login():
			return sfsa_end(["run 2: no login"])
		n2, c = installed(r)
		if c != "0005f000" or n2 != n0:
			bad.append("run 2 (SFSA 0x5F000): %r programs, CPU2 %r"
				% (n2, c))
		if b"past the region (SFSA moved): dead" not in r.out:
			bad.append("run 2: no 'dead' line: %r" % re.findall(
				rb"flash:[^\n]*", r.out))
		if not od_ok(r):
			bad.append("run 2: od from RAM")
		if not save_region(r, mon, reg2):
			bad.append("run 2: no region dump")
	finally:
		stop(r)
	r, mon = boot(0, reg2, card, "3")
	try:
		if not r.login():
			return sfsa_end(bad + ["run 3: no login"])
		n3, c = installed(r)
		if c != "000d0000" or n3 != n0:
			bad.append("run 3 (today's layout): %r programs, CPU2 %r"
				% (n3, c))
		if not od_ok(r):
			bad.append("run 3: od")
		if powercut.BAD.search(r.out):
			bad.append("run 3: console: %r"
				% powercut.BAD.search(r.out).group(0))
	finally:
		stop(r)
	r, mon = boot(0x5D000, None, card, "4")
	try:
		if not r.login():
			bad.append("run 4 (SFSA 0x5D000): no login")
		else:
			out = r.output("pkg flash /tmp/p 2>&1; echo rc=$?", 120)
			if out is None or b"rc=0" in out:
				bad.append("run 4 (SFSA 0x5D000): install: %r" % out)
			if not od_ok(r):
				bad.append("run 4: od")
	finally:
		r.close()
	return sfsa_end(bad)


def cache_line(r):
	"""(cache base, programs) of `free -v`; the cache line is there once
	the cache is formatted (idle work: polled for a minute)."""
	for i in range(30):
		out = r.output("free -v | grep 'text cache'") or b""
		m = re.search(rb"at ([0-9a-f]{8})", out)
		if m:
			return int(m.group(1), 16)
		time.sleep(2)
	return None


def budget_line(r, cmd):
	"""(cache pages erased today, installed pages erased in all) of
	`pkg budget [n]`."""
	out = r.output(cmd) or b""
	m = re.search(rb"cache: (\d+) of \d+ pages erased today.*"
		rb"installed programs: (\d+)", out)
	return (int(m.group(1)), int(m.group(2))) if m else None


def cache_main():
	"""#510: the text cache gives way to installed programs.  Fake SFSA
	0x7B000: programs may reach 0x6F000, the cache nominally starts at
	0x57000, so /bin/sed (3 pages from 0x52000) fits below it and /bin/ed
	(3 pages, 0x55000-0x58000) reaches into the cache's area: the cache
	moves to 0x58000 and is formatted there.  A third install, with the
	cache's erase budget at 0, is not held up by that budget (#109) and
	moves the cache to 0x59000.  After a reboot it starts above the
	programs again, found where it was left."""
	bad = []
	keep = tempfile.mkdtemp(prefix="rscache")
	reg1 = os.path.join(keep, "r1")
	r, mon = boot(0x7B000, None, None, "1")
	try:
		if not r.login():
			return sfsa_end(["cache run 1: no login"])
		n0, c = installed(r)
		b0 = cache_line(r)
		if b0 != 0x57000:
			bad.append("run 1: cache starts at %r, not 0x57000" % b0)
		r.sh("cp /bin/sed /tmp/p; cp /bin/ed /tmp/q; sync")
		for name in ("p", "q"):
			for i in range(3):	# /usr may not be mounted yet
				out = r.output("pkg flash /tmp/%s 2>&1; echo rc=$?"
						% name, 120)
				if out is not None and b"is missing" not in out:
					break
				time.sleep(5)
			if out is None or b"rc=0" not in out:
				bad.append("run 1: install %s: %r" % (name, out))
		n1, c = installed(r)
		if n1 != n0 + 2:
			bad.append("run 1: %r -> %r programs" % (n0, n1))
		b1 = cache_line(r)
		if b1 != 0x58000:
			bad.append("run 1: cache moved to %r, not 0x58000" % b1)
		if not od_ok(r):
			bad.append("run 1: sed from flash")
		# #109: an install is not the cache's erase, also above the
		# cache's nominal start (0x57000).  With no budget at all
		# for the cache, /bin/cat (1 page, at 0x58000) still goes
		# in, the cache's count for today stays and the installed
		# region's count goes up.
		r.sh("cp /bin/cat /tmp/s; sync")
		c0 = budget_line(r, "pkg budget 0")
		out = r.output("pkg flash /tmp/s 2>&1; echo rc=$?", 120)
		c1 = budget_line(r, "pkg budget 128")
		if out is None or b"rc=0" not in out:
			bad.append("run 1: install with no cache budget: %r" % out)
		elif c0 is None or c1 is None or c1[0] != c0[0] \
				or c1[1] <= c0[1]:
			bad.append("run 1: erases counted for the cache: "
				"(today, installed) %r -> %r" % (c0, c1))
		b1 = cache_line(r)
		if b1 != 0x59000:
			bad.append("run 1: cache moved to %r, not 0x59000" % b1)
		if not save_region(r, mon, reg1):
			bad.append("run 1: no region dump")
		card = r.dir
	finally:
		stop(r)
	if bad:
		return sfsa_end(bad)
	r, mon = boot(0x7B000, reg1, card, "2")
	try:
		if not r.login():
			return sfsa_end(["cache run 2: no login"])
		n2, c = installed(r)
		b2 = cache_line(r)
		if n2 is None or n2 < n1 or b2 != 0x59000:
			bad.append("run 2 (after reboot): %r programs (run 1: %r, %r), "
				"cache at %r" % (n2, n0, n1, b2))
		if not od_ok(r):
			bad.append("run 2: sed from flash")
		if powercut.BAD.search(r.out):
			bad.append("run 2: console: %r"
				% powercut.BAD.search(r.out).group(0))
	finally:
		r.close()
	return sfsa_end(bad)


def cache_count(r):
	"""(programs, KB used, base) of the `flash text cache:` line, or None."""
	out = r.output("free -v | grep 'text cache'") or b""
	m = re.search(rb"cache: (\d+) programs.*?(\d+) of \d+ KB at "
		rb"([0-9a-f]{8})", out)
	return (int(m.group(1)), int(m.group(2)), int(m.group(3), 16)) \
		if m else None


def flash(r, path):
	"""pkg flash path: its output, with rc=N (/usr may not be mounted
	yet right after the login)."""
	for i in range(6):
		out = r.output("pkg flash %s 2>&1; echo rc=$?" % path, 180) or b""
		if b"is missing" not in out:
			break
		time.sleep(5)
	return out


def rev_ok(r):
	out = r.output("echo abc | /tmp/c")
	return out is not None and b"cba" in out


def cache_dead_main():
	"""#520: a cached text below the start an install moved up is marked
	dead, so a later boot with the start low again (the install removed:
	its record dead, in_top() down; as after a DFU of the base image)
	does not run the install's leftover text in its place.  Fake SFSA
	0x7B000: the cache from 0x57000, programs from 0x52000.

	Run 1: rev is cached first (1 page, from 0x57000), then rfid (13
	pages, 0x52000-0x5F000) is installed over it and the cache moves to
	0x5F000; then rfid is removed again.  Run 2 (reboot, the region
	carried over): the cache starts at 0x57000 again and holds none of
	the entries given up; rev runs and reverses (before #520 its entry
	came back and ran rfid's text).

	Then rfid again (record only: its text is still there; the cache
	gives those pages up again, #520), and #109: m2test (13 pages) is
	installed and its file removed; the launcher does not fit in the 3
	pages left until the install drops m2test's record (its file is
	gone) and finds the room."""
	bad = []
	keep = tempfile.mkdtemp(prefix="rsdead")
	reg1 = os.path.join(keep, "r1")
	r, mon = boot(0x7B000, None, None, "1")
	try:
		if not r.login():
			return sfsa_end(["cachedead run 1: no login"])
		# rev first: it holds the cache's one job until it is copied,
		# so it gets one of the cache's first pages
		r.sh("cp /bin/rev /tmp/c; cp /bin/rfid /tmp/q; sync")
		for i in range(3):
			if not rev_ok(r):
				bad.append("run 1: rev from RAM")
		c = None
		for i in range(30):
			c = cache_count(r)
			if c is not None and c[0] >= 1:
				break
			time.sleep(2)
		time.sleep(10)			# whatever else is copying
		c = cache_count(r)
		if c is None or c[0] < 1 or c[2] != 0x57000:
			return sfsa_end(bad + ["run 1: nothing cached: %r" % (c,)])
		if 0x57000 + c[1] * 1024 > 0x5F000:
			return sfsa_end(bad + ["run 1: cached texts reach past "
				"rfid's end: %r" % (c,)])
		buried = c[0]			# all below 0x5F000
		out = flash(r, "/tmp/q")
		if b"rc=0" not in out:
			bad.append("run 1: install rfid: %r" % out)
		c1 = cache_count(r)
		if c1 is None or c1[2] != 0x5F000:
			bad.append("run 1: after the install the cache is %r, "
				"not at 0x5f000" % (c1,))
		out = r.output("pkg unflash /tmp/q 2>&1; echo rc=$?") or b""
		if b"rc=0" not in out:
			bad.append("run 1: unflash rfid: %r" % out)
		time.sleep(10)			# a copy in progress ends
		c1 = cache_count(r)		# the entries above 0x5F000
		if not save_region(r, mon, reg1):
			bad.append("run 1: no region dump")
		card = r.dir
	finally:
		stop(r)
	if bad:
		return sfsa_end(bad)
	r, mon = boot(0x7B000, reg1, card, "2")
	try:
		if not r.login():
			return sfsa_end(["cachedead run 2: no login"])
		c2 = cache_count(r)
		if c2 is None or c1 is None or c2[2] != 0x57000 \
				or c2[0] >= c1[0] + buried:
			bad.append("run 2 (after reboot): the cache is %r, not "
				"%r programs at 0x57000 (%d were given up in run 1)"
				% (c2, c1 and c1[0], buried))
		r.sh("cp /bin/rev /tmp/c; sync")
		if not rev_ok(r):
			bad.append("run 2: rev does not run (rfid's text?)")
		# rfid again: its text is still at 0x52000 (a dead record),
		# so only a record is written; the cache gives the pages up
		# again (#520), else it would erase them under rfid
		r.sh("cp /bin/rfid /tmp/q; cp /bin/m2test /tmp/m; "
			"cp /bin/launcher /tmp/l; sync")
		out = flash(r, "/tmp/q")
		c3 = cache_count(r)
		if b"rc=0" not in out:
			bad.append("run 2: install rfid again: %r" % out)
		elif c3 is None or c3[2] < 0x5F000:
			bad.append("run 2: rfid's text back at 0x52000, the cache "
				"is %r, not from 0x5f000" % (c3,))
		# #109: a record of a removed file holds its pages.  m2test
		# (13 pages) to 0x6C000, its file removed: the launcher (7
		# pages) does not fit in the 3 pages left unless the install
		# drops m2test's record
		out = flash(r, "/tmp/m")
		if b"rc=0" not in out:
			bad.append("run 2: install m2test: %r" % out)
		r.sh("rm /tmp/m; sync")
		out = flash(r, "/tmp/l")
		if b"rc=0" not in out:
			bad.append("run 2: install the launcher after m2test's "
				"file was removed: %r" % out)
		n, c = installed(r)
		if n != 2:
			bad.append("run 2: %r programs installed, not 2" % n)
		if not rev_ok(r):
			bad.append("run 2: rev at the end")
		if powercut.BAD.search(r.out):
			bad.append("run 2: console: %r"
				% powercut.BAD.search(r.out).group(0))
	finally:
		r.close()
	return sfsa_end(bad)


def main():
	if sys.argv[1:] == ["cache"]:
		return cache_main()
	if sys.argv[1:] == ["cachedead"]:
		return cache_dead_main()
	if sys.argv[1:] == ["sfsa"]:
		return sfsa_main()
	r = powercut.Run(0, 0)
	bad = []
	try:
		if not r.login():
			print("radioslot: no login")
			return 1
		out = r.output("radio list")
		if out is None or b"no images" not in out:
			bad.append("radio list: %r" % out)
		r.sh("cp /bin/sed /tmp/p; sync")
		r.sh("echo 0x08052000 > /etc/radio.slot")
		out = r.output("radio")
		if out is None or b"radio slot: 0x08052000" not in out \
		   or b"programs up to 0x08052000" not in out:
			bad.append("radio: %r" % out)
		out = r.output("pkg flash /tmp/p 2>&1; echo rc=$?", 120)
		if out is None or b"radio slot" not in out or b"rc=0" in out:
			bad.append("install into the slot: %r" % out)
		r.sh("echo 0x080A0000 > /etc/radio.slot")
		out = r.output("pkg flash /tmp/p 2>&1; echo rc=$?", 120)
		if out is None or b"rc=0" not in out:
			bad.append("install below a higher slot: %r" % out)
		r.sh("pkg unflash /tmp/p; rm /etc/radio.slot", 120)
		out = r.output("radio")
		if out is None or b"radio slot: none" not in out:
			bad.append("radio without a slot: %r" % out)
	finally:
		r.close()
	for b in bad:
		print("radioslot: FAIL " + b)
	if not bad:
		print("radioslot: pass")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
