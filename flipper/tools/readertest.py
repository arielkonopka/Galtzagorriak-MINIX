#!/usr/bin/env python3
"""readertest - usbreader (the Flipper as a computer's card reader) in QEMU.

Usage: readertest.py	(needs make minix disk, BOARD qemu)

Boots a fresh copy of the disk with QEMU's second serial line
(/dev/mtpline) as a socket, starts `usbreader card` and is the computer on
the line: CCID messages go in as the USB side gives them (a two byte
length, up to 64 bytes a frame) and come back the same way.  No card is in
QEMU's field, so it asks for the slot and tries a power on, then ends the
reader with `usbreader off`.  The card commands themselves are
tests/nfc/ccidtest.c.  Then the same from the window app.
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


def load(name):
	spec = importlib.util.spec_from_file_location(
		name, os.path.join(HERE, name + ".py"))
	m = importlib.util.module_from_spec(spec)
	spec.loader.exec_module(m)
	return m


nat = load("nattest")
check = nat.check


class Host:
	def __init__(self, path):
		self.s = socket.socket(socket.AF_UNIX)
		self.s.connect(path)
		self.s.settimeout(60)
		self.seq = 0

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
		return h, self.exact(h & 0x7FF)

	def call(self, kind, data=b""):
		"""the answer: (type, status, error, data)"""
		self.seq += 1
		m = struct.pack("<BIBBBH", kind, len(data), 0, self.seq, 0, 0)
		m += data
		for i in range(0, len(m), 64):
			p = m[i:i + 64]
			self.s.sendall(struct.pack("<H", len(p)) + p)
		out = b""
		while True:
			h, d = self.frame()
			if h & 0x8000:		# a slot change event
				continue
			out += d
			if h & 0x4000:
				break
		assert out[6] == self.seq, "sequence"
		n, = struct.unpack("<I", out[1:5])
		return out[0], out[7], out[8], out[10:10 + n]


def main():
	powercut = nat.powercut
	sock = os.path.join(tempfile.mkdtemp(prefix="ccid"), "line")
	r = powercut.Run(0, 0, extra=[
		"-chardev", "socket,id=l,path=%s,server=on,wait=off" % sock,
		"-serial", "chardev:l"])
	try:
		if not r.login():
			check(False, "login")
			return 1
		h = Host(sock)
		nat.keyfiles(r)
		out = r.output("usbreader card & sleep 2", 60)
		check(out is not None and b"Smart card reader" in out,
		      "usbreader card starts")
		time.sleep(3)
		out = r.output("usbreader status", 60)
		check(out is not None and b"USB reader: on" in out,
		      "the USB is a reader")
		t, st, err, d = h.call(0x65)
		check(t == 0x81 and st == 2 and err == 0,
		      "GetSlotStatus: no card")
		t, st, err, d = h.call(0x62)
		check(t == 0x80 and st == 0x42 and err == 0xFE and not d,
		      "IccPowerOn: no card, mute")
		t, st, err, d = h.call(0x6F, b"\xff\xca\0\0\0" + bytes(120))
		check(t == 0x80 and st & 0x40, "XfrBlock over two packets")
		out = r.output("usbreader off; sleep 3", 60)
		check(out is not None and b"Smart card reader: off" in out,
		      "usbreader off: it says so and ends")
		out = r.output("usbreader status", 60)
		check(out is not None and b"USB reader: off" in out,
		      "the USB is as before")
		# the iButton wedge: no contacts in QEMU, so it only waits
		out = r.output("usbreader keys -i & sleep 8", 60)
		check(out is not None and b"Touch a key" in out
		      and b"cannot" not in out, "usbreader keys -i waits")
		out = r.output("kill $!; sleep 3; echo gone", 60)
		check(out is not None and b"cannot" not in out,
		      "... reads without complaint until it is ended")
		# the window app: OK on its first line starts the reader
		r.sh("grep ':=/bin/usbreaderui$' /etc/apps >/tmp/a; "
		     "cp /tmp/a /etc/apps; echo 'GuiLog: on' >> /etc/launcher.conf",
		     20)
		nat.reread(r)
		check(nat.win_tap(r, "ok", rb"gui< win\tmain\t.*?gui< show", 120),
		      "the USB reader window opens")
		check(nat.win_tap(r, "ok", rb"gui< line\tWaiting for the", 90),
		      "OK: the reader starts, the window shows its lines")
		out = r.output("usbreader status", 60)
		check(out is not None and b"USB reader: on" in out,
		      "the USB is a reader")
		nat.tap(r, "back", 5, lit=True)
		out = r.output("usbreader status", 60)
		check(out is not None and b"USB reader: off" in out,
		      "Back: the USB is as before")
		if nat.fails:
			sys.stdout.write(r.out[-4000:].decode("latin-1"))
	finally:
		r.close()
	print("%d failed" % nat.fails)
	return nat.fails


if __name__ == "__main__":
	sys.exit(main())
