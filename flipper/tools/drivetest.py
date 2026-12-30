#!/usr/bin/env python3
"""drivetest - usbdrive (spec R10.3) end to end in QEMU.

Usage: drivetest.py	(needs make minix disk, BOARD qemu)

Boots a fresh copy of the disk with QEMU's second serial line
(/dev/mtpline) as a socket, and is the computer on it: the packets go in as
the USB side gives them to usbdrive (a two byte length, the bytes; length 0:
the computer is gone), and what usbdrive writes comes back with its lengths
and end marks.  It reads and writes an image as a disk, reads it as a
CD-ROM, ejects it, pulls the cable, and ends usbdrive the other ways.
Exit status: the number of failures.
"""
import importlib.util
import os
import socket
import struct
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location(
	"powercut", os.path.join(HERE, "powercut.py"))
powercut = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(powercut)

F_END = 0x4000
fails = 0


def check(ok, what):
	global fails
	print(("  ok   " if ok else "  FAIL ") + what, flush=True)
	if not ok:
		fails += 1


class Host:
	def __init__(self, path):
		self.s = socket.socket(socket.AF_UNIX)
		self.s.connect(path)
		self.s.settimeout(30)
		self.tag = 0

	def packet(self, d):
		self.s.sendall(struct.pack("<H", len(d)) + d)

	def gone(self):
		self.s.sendall(b"\0\0")

	def exact(self, n):
		b = b""
		while len(b) < n:
			c = self.s.recv(n - len(b))
			if not c:
				raise OSError("closed")
			b += c
		return b

	def frame(self):
		h, = struct.unpack("<H", self.exact(2))
		return self.exact(h & ~F_END), bool(h & F_END)

	def command(self, cdb, length=0, out=None):
		"""(data, status, residue); out: the data to send."""
		self.tag += 1
		if out is not None:
			length = len(out)
		self.packet(b"USBC" + struct.pack("<IIBBB", self.tag, length,
			0x80 if out is None and length else 0, 0, len(cdb))
			+ cdb.ljust(16, b"\0"))
		for i in range(0, len(out or b""), 64):
			self.packet(out[i:i + 64])
		data, ended = b"", False
		while True:
			d, end = self.frame()
			if len(d) == 13 and end and d[:4] == b"USBS" and (
					ended or out is not None
					or len(data) >= length):
				tag, res, st = struct.unpack("<IIB", d[4:])
				check(tag == self.tag, "the status has the tag")
				return data, st, res
			data += d
			ended = end


def rw(op, lba, count):
	return struct.pack(">BBIBHB", op, 0, lba, 0, count, 0)


INQUIRY = bytes([0x12, 0, 0, 0, 36, 0])
CAPACITY = bytes([0x25]) + bytes(9)
EJECT = bytes([0x1B, 0, 0, 0, 2, 0])


def main():
	sock = os.path.join(tempfile.mkdtemp(prefix="drive"), "line")
	r = powercut.Run(0, 0, seed=False, extra=[
		"-chardev", "socket,id=l,path=%s,server=on,wait=off" % sock,
		"-serial", "chardev:l"])
	try:
		if not r.login():
			check(False, "login")
			return 1
		h = Host(sock)
		time.sleep(8)		# devd's nap: it polls the line too
		check(r.sh("cat /bin/sh /bin/sh >/tmp/t; dd if=/tmp/t "
			   "of=/tmp/a.img bs=1024 count=40 2>/dev/null", 60) == 0,
		      "an image of 40 KB")
		check(r.sh("cp /tmp/a.img /tmp/b.iso; cp /tmp/a.img /tmp/a.ref",
			   60) == 0, "copies")

		r.send("usbdrive -w /tmp/a.img &")
		check(r.wait(rb"Waiting for the computer", 60) is not None,
		      "usbdrive -w: a writable disk")
		d, st, _ = h.command(INQUIRY, 36)
		check(st == 0 and len(d) == 36 and d[0] == 0, "inquiry: a disk")
		check(r.wait(rb"The computer reads it", 20) is not None, "says so")
		d, st, _ = h.command(CAPACITY, 8)
		check(st == 0 and struct.unpack(">II", d) == (79, 512),
		      "capacity: 80 blocks of 512")
		first, st, res = h.command(rw(0x28, 0, 8), 4096)
		check(st == 0 and res == 0 and len(first) == 4096
		      and first[:2] != bytes(2), "read 4 KB")
		pat = bytes((i * 3 + 1) & 0xFF for i in range(1536))
		_, st, res = h.command(rw(0x2A, 8, 3), out=pat)
		check(st == 0 and res == 0, "write 3 blocks")
		d, st, _ = h.command(rw(0x28, 8, 3), 1536)
		check(st == 0 and d == pat, "read them back")
		_, st, _ = h.command(rw(0x28, 80, 1), 512)
		check(st == 1, "past the end: failed")
		h.gone()
		check(r.wait(rb"The computer is gone", 20) is not None,
		      "the cable pulled")
		d, st, _ = h.command(INQUIRY, 36)
		check(st == 0, "and back: it goes on")
		_, st, _ = h.command(EJECT)
		check(st == 0, "eject")
		check(r.wait(rb"Ejected by the computer.*USB drive: off", 20)
		      is not None, "usbdrive ends, the drive is off")
		out = r.output("dd if=/tmp/a.img bs=512 skip=8 count=3 2>/dev/null "
			"| sum; dd if=/tmp/a.img bs=512 count=8 2>/dev/null | sum; "
			"dd if=/tmp/a.ref bs=512 count=8 2>/dev/null | sum", 60)
		bsd = 0
		for c in pat:
			bsd = ((bsd >> 1 | (bsd & 1) << 15) + c) & 0xFFFF
		v = [int(x) for x in (out or b"").split()[0::2]]
		check(len(v) == 3 and v[0] == bsd, "the file has the written blocks")
		check(len(v) == 3 and v[1] == v[2], "and the rest is unchanged")

		r.send("usbdrive /tmp/b.iso &")
		check(r.wait(rb"CD-ROM, .*Waiting for the computer", 60)
		      is not None, "a .iso is a CD-ROM")
		d, st, _ = h.command(INQUIRY, 36)
		check(st == 0 and d[0] == 5, "inquiry: a CD-ROM")
		d, st, _ = h.command(rw(0x28, 0, 2), 4096)
		check(st == 0 and d == first, "read two CD blocks")
		_, st, res = h.command(rw(0x2A, 0, 1), out=bytes(2048))
		check(st == 1 and res == 2048, "write refused")
		out = r.output("usbdrive status; usbdrive /tmp/a.img; "
			       "usbdrive off", 30)
		check(out is not None and b"USB drive: on" in out
		      and b"already on" in out, "status; a second one refused")
		check(r.wait(rb"USB drive: off", 20) is not None,
		      "usbdrive off ends it")

		r.send("usbdrive /tmp/a.img")
		check(r.wait(rb"Waiting for the computer", 60) is not None,
		      "read-only by default, in the foreground")
		_, st, _ = h.command(rw(0x2A, 0, 1), out=bytes(512))
		check(st == 1, "write refused")
		r.p.stdin.write(b"\x03")
		r.p.stdin.flush()
		check(r.wait(rb"USB drive: off", 20) is not None, "^C ends it")
		check(r.sh("usbdrive status", 30) == 0, "the shell is back")
		if fails:
			sys.stdout.write(r.out[-3000:].decode("latin-1"))
	finally:
		r.close()
	print("%d failed" % fails)
	return fails


if __name__ == "__main__":
	sys.exit(main())
