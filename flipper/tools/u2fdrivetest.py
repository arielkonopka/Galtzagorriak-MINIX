#!/usr/bin/env python3
"""u2fdrivetest - the u2f app (spec R17.1) end to end in QEMU.

Usage: u2fdrivetest.py	(needs make minix disk, BOARD qemu)

Boots a fresh copy of the disk with QEMU's second serial line
(/dev/mtpline) as a socket, installs the u2f package, opens U2F from the
launcher and is the computer on the line: U2FHID reports go in as the USB
side gives them (a two byte length, the 64 bytes) and come back the same
way.  It does INIT, VERSION, REGISTER and AUTHENTICATE with OK on the
Flipper, pulls the cable, and leaves with Back.  openssl checks the
certificate made at the first start and both signatures.
Exit status: the number of failures.
"""
import hashlib
import importlib.util
import os
import re
import socket
import struct
import subprocess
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
		self.cid = b"\xff" * 4

	def exact(self, n):
		b = b""
		while len(b) < n:
			c = self.s.recv(n - len(b))
			if not c:
				raise OSError("closed")
			b += c
		return b

	def report(self):
		n, = struct.unpack("<H", self.exact(2))
		assert n == 64, "a report of %d bytes" % n
		return self.exact(n)

	def packet(self, d):
		self.s.sendall(struct.pack("<H", len(d)) + d)

	def gone(self):
		self.s.sendall(b"\0\0")

	def call(self, cmd, data):
		first = self.cid + bytes([cmd]) + struct.pack(">H", len(data))
		self.packet((first + data[:57]).ljust(64, b"\0"))
		data, seq = data[57:], 0
		while data:
			self.packet((self.cid + bytes([seq]) + data[:59])
				    .ljust(64, b"\0"))
			data, seq = data[59:], seq + 1
		r = self.report()
		assert r[:4] == self.cid, "another channel"
		n = r[5] << 8 | r[6]
		out, seq = r[7:], 0
		while len(out) < n:
			c = self.report()
			assert c[4] == seq, "sequence"
			out, seq = out + c[5:], seq + 1
		return r[4], out[:n]

	def apdu(self, ins, p1, data):
		"""(data, status word)"""
		a = bytes([0, ins, p1, 0, 0]) + struct.pack(">H", len(data))
		cmd, out = self.call(0x83, a + data + b"\0\0")
		assert cmd == 0x83, "not a MSG answer: %02x" % cmd
		return out[:-2], struct.unpack(">H", out[-2:])[0]


def openssl(*args):
	return subprocess.run(("openssl",) + args, capture_output=True)


def verify(pub_pem, data, sig):
	with tempfile.TemporaryDirectory() as d:
		for name, b in (("k", pub_pem), ("d", data), ("s", sig)):
			with open(os.path.join(d, name), "wb") as f:
				f.write(b)
		return openssl("dgst", "-sha256", "-verify", d + "/k",
			"-signature", d + "/s", d + "/d").returncode == 0


def pem_of_point(point):
	spki = bytes.fromhex("3059301306072a8648ce3d020106082a8648ce3d03010703"
			     "4200") + point
	return subprocess.run(("openssl", "pkey", "-pubin", "-inform", "der"),
			      input=spki, capture_output=True).stdout


def der_len(b):
	"""Total length of the DER element at the start of b."""
	if b[1] < 0x80:
		return 2 + b[1]
	n = b[1] & 0x7F
	return 2 + n + int.from_bytes(b[2:2 + n], "big")


def main():
	powercut = nat.powercut
	sock = os.path.join(tempfile.mkdtemp(prefix="u2f"), "line")
	r = powercut.Run(0, 0, extra=[
		"-chardev", "socket,id=l,path=%s,server=on,wait=off" % sock,
		"-serial", "chardev:l"])
	try:
		if not r.login():
			check(False, "login")
			return 1
		h = Host(sock)
		nat.keyfiles(r)
		check(r.sh("pkg install /lib/pkg/u2f_1.2.tar", 300) == 0,
		      "install the u2f package")
		out = r.output("ls -l /usr/bin/u2f", 60)
		check(out is not None and out.startswith(b"-rws"),
		      "u2f is set-uid root")
		if nat.fails: print(out)
		nat.win_only(r, "u2f")
		mark = len(r.out)
		nat.win_tap(r, "ok", rb"gui< win\tmain\t.*?gui< show", 120)
		log = r.out[mark:].replace(b"\r", b"")
		check(b"gui< line\tReady: plug in and log in" in log,
		      "the app starts: the Flipper is a U2F key")
		if nat.fails: print(log[-800:])

		cmd, out = h.call(0x86, b"12345678")
		check(cmd == 0x86 and out[:8] == b"12345678" and len(out) == 17,
		      "U2FHID INIT")
		h.cid = out[8:12]
		d, sw = h.apdu(3, 0, b"")
		check(sw == 0x9000 and d == b"U2F_V2", "VERSION")

		chal, app = os.urandom(32), os.urandom(32)
		mark = len(r.out)
		d, sw = h.apdu(1, 3, chal + app)
		check(sw == 0x6985, "REGISTER waits for OK")
		check(nat.seen(r, mark, rb"gui< win\task\t.*?gui< show", 60),
		      "and the Flipper asks")
		nat.tap(r, "ok", 2, lit=True)
		d, sw = h.apdu(1, 3, chal + app)
		check(sw == 0x9000 and len(d) > 300 and d[0] == 5
		      and d[66] == 64, "REGISTER after OK")
		if sw == 0x9000:
			point, handle = d[1:66], d[67:131]
			cert = d[131:131 + der_len(d[131:])]
			sig = d[131 + len(cert):]
			pem = openssl_cert(cert)
			check(pem is not None,
			      "openssl takes the certificate as self-signed")
			check(pem is not None and verify(pem, b"\0" + app + chal
				+ handle + point, sig),
			      "the registration signature verifies")

			d, sw = h.apdu(2, 7, chal + app + b"\x40" + handle)
			check(sw == 0x6985, "check-only: the handle is ours")
			mark = len(r.out)
			d, sw = h.apdu(2, 3, chal + app + b"\x40" + handle)
			check(sw == 0x6985, "AUTHENTICATE waits for OK")
			check(nat.seen(r, mark, rb"gui< win\task\t.*?gui< show",
				       60), "and the Flipper asks")
			nat.tap(r, "ok", 2, lit=True)
			d, sw = h.apdu(2, 3, chal + app + b"\x40" + handle)
			check(sw == 0x9000 and d[0] == 1, "AUTHENTICATE after OK")
			check(sw == 0x9000 and verify(pem_of_point(point),
				app + d[:5] + chal, d[5:]),
			      "the login signature verifies")

		h.gone()
		time.sleep(2)
		h.cid = b"\xff" * 4
		cmd, out = h.call(0x86, b"abcdefgh")
		check(cmd == 0x86 and out[:8] == b"abcdefgh",
		      "the cable pulled and back: it goes on")
		out = r.output("usbdrive status", 60)
		check(out is not None and b"USB drive: on" in out,
		      "while the app is open the USB is not the usual one")
		mark = len(r.out)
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


def openssl_cert(der):
	"""The certificate's public key (PEM) when it verifies itself."""
	with tempfile.TemporaryDirectory() as d:
		p = os.path.join(d, "c.pem")
		a = subprocess.run(("openssl", "x509", "-inform", "der", "-out",
			p), input=der, capture_output=True)
		if a.returncode or openssl("verify", "-CAfile", p, p).returncode:
			return None
		return openssl("x509", "-in", p, "-noout", "-pubkey").stdout


if __name__ == "__main__":
	sys.exit(main())
