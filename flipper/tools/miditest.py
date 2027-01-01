#!/usr/bin/env python3
"""miditest - the midi app end to end in QEMU.

Usage: miditest.py	(needs make minix disk, BOARD qemu)

Boots a fresh copy of the disk with QEMU's second serial line
(/dev/mtpline) as a socket, installs the usbrem package, opens MIDI from
the launcher and is the computer on the line: the event packets come in
frames as the USB side gives them.  It starts the generator and reads its
notes, stops it, sends a note, and leaves with Back.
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
		self.s.settimeout(30)

	def exact(self, n):
		b = b""
		while len(b) < n:
			c = self.s.recv(n - len(b))
			if not c:
				raise OSError("closed")
			b += c
		return b

	def events(self, secs):
		"""The event packets of the next secs seconds."""
		out, end = [], time.time() + secs
		while time.time() < end:
			self.s.settimeout(max(end - time.time(), 0.1))
			try:
				head = self.s.recv(1)
			except socket.timeout:
				break
			self.s.settimeout(30)
			head += self.exact(1)
			n, = struct.unpack("<H", head)
			d = self.exact(n & 0x7FF)
			out += [d[i:i + 4] for i in range(0, len(d), 4)]
		return out

	def event(self, e):
		self.s.sendall(struct.pack("<H", len(e)) + e)


def main():
	powercut = nat.powercut
	sock = os.path.join(tempfile.mkdtemp(prefix="midi"), "line")
	r = powercut.Run(0, 0, extra=[
		"-chardev", "socket,id=l,path=%s,server=on,wait=off" % sock,
		"-serial", "chardev:l"])
	try:
		if not r.login():
			check(False, "login")
			return 1
		h = Host(sock)
		nat.keyfiles(r)
		check(r.sh("pkg install /lib/pkg/usbrem_1.6.tar", 300) == 0,
		      "install the usbrem package")
		nat.win_only(r, "midi")
		mark = len(r.out)
		nat.win_tap(r, "ok", rb"gui< win\tmain\t.*?gui< show", 120)
		log = r.out[mark:].replace(b"\r", b"")
		check(b"gui< action\tgo\tStart" in log
		      and b"Cannot use" not in log and b"busy" not in log,
		      "the app starts: the Flipper is a MIDI device")
		if nat.fails:
			print(log[-800:])
		out = r.output("usbdrive status", 60)
		check(out is not None and b"USB drive: on" in out,
		      "the USB is not the usual one")

		mark = len(r.out)
		nat.tap(r, "ok", lit=True)		# Start
		ev = h.events(8)
		ons = [e for e in ev if e[0] == 9]
		offs = [e for e in ev if e[0] == 8]
		check(len(ons) >= 8 and len(offs) >= 7,
		      "the generator plays (%d on, %d off)" % (len(ons), len(offs)))
		check(all(e[1] == 0x90 and 48 <= e[2] <= 81 and e[3] == 100
			  for e in ons), "scale notes on channel 1")
		nat.tap(r, "ok", lit=True)		# Stop
		ev = h.events(4)
		check(any(e[1] == 0xB0 and e[2] == 123 for e in ev),
		      "Stop: all notes off")
		check(h.events(3) == [], "and then silence")

		h.event(bytes([0x09, 0x90, 72, 90]))
		time.sleep(2)
		check(r.sh("cat /etc/motd >/dev/null", 30) == 0,
		      "a note from the computer is taken")

		nat.tap(r, "back", 5, lit=True)
		out = r.output("usbdrive status", 60)
		check(out is not None and b"USB drive: off" in out,
		      "Back: the USB is as before")
		if nat.fails:
			sys.stdout.write(r.out[-4000:].decode("latin-1"))
	finally:
		r.close()
	print("%d failed" % nat.fails)
	return nat.fails


if __name__ == "__main__":
	sys.exit(main())
