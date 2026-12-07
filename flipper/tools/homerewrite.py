#!/usr/bin/env python3
"""homerewrite - the card written again over an encrypted /home, in QEMU
(issue #606).

Usage: homerewrite.py

  A fresh copy of build/qemu/minix/disk.img (make minix disk, BOARD qemu)
  goes through the first onboarding (as tools/homesetup.py), and a file is
  left in /home.  Then the start of the card is written again with the
  fresh image, as `dd if=card.img` does on the PC: the MBR and the root
  file system are new, the rest of the card (Rescue with home.gzkey, the
  key check sector before /home, /home itself) is as it was.  At the next
  boots stage 1 makes the same partitions and stage 2 must find that
  /home still has its key (QEMU's test KEK is the same at every start):
    no passphrase screen, no "no key made";
    "setup: /home has its key: kept, with Rescue";
    /etc/.setup-done is made, /home is mounted and the file is there;
    /rescue/home.gzkey is still the key file (dckey check).
  Before the fix the new key was refused (EEXIST), /etc/.setup-done was not
  made, and Rescue was made again, without its key file.
Exit status: the number of failures.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import powercut		# noqa: E402

fails = 0
ROOT_END = (8192 + 32 * 2048) * 512	# MBR, partition 1 at 4 MB, 32 MB root


def check(ok, what, r=None):
	global fails
	print("  %s %s" % ("ok:  " if ok else "FAIL:", what), flush=True)
	if not ok:
		fails += 1
		if r is not None:
			print(r.out[-1500:].decode(errors="replace"), flush=True)


def onboard(r):
	"""The first onboarding (homesetup.py), then a login."""
	if not r.wait(b"when it is saved", 600):
		return False
	r.send("")
	for _ in range(90):
		if r.wait(b"/home is made", 20):
			break
		r.send("")
	else:
		return False
	return r.login()


def main():
	r = powercut.Run(0, 0)
	dirs = [r.dir]
	try:
		if not onboard(r):
			check(False, "the first onboarding", r)
			return 1

		def out(run, cmd, secs=90):
			return (run.output(cmd, secs) or b"").decode(errors="replace")

		out(r, "echo keepme >/home/root/marker; sync")
		o = out(r, "cat /home/root/marker; dckey check /rescue/home.gzkey; echo check=$?")
		check("keepme" in o and "check=0" in o, "before: a file in /home, the key file in Rescue", r)
		out(r, "sync; sync")
		r.p.kill()
		r.p.wait()

		# the card written again from the start: dd if=card.img
		with open(os.path.join(powercut.MB, "disk.img"), "rb") as f:
			fresh = f.read(ROOT_END)
		with open(os.path.join(r.dir, "build/qemu/minix/disk.img"), "r+b") as f:
			f.write(fresh)

		r = powercut.Run(0, 0, reuse=dirs[0])
		m = r.wait(rb"kept, with Rescue|when it is saved|no key made", 900)
		said = m.group(0) if m else b""
		check(said == b"kept, with Rescue",
		      "stage 2: /home has its key, kept (said %r)" % said, r)
		if said != b"kept, with Rescue":
			return fails
		check(r.login(), "login (a new root: its password asked again)", r)
		boot = r.out.decode(errors="replace")
		check("no key made" not in boot and "when it is saved" not in boot
		      and "Making /home" not in boot, "no new key, no mkfs of /home", r)
		o = out(r, "ls /etc/.setup-done; mount | grep -c 'on /home'; cat /home/root/marker")
		check(".setup-done" in o and "keepme" in o, "setup done, /home mounted, the file is there", r)
		o = out(r, "dckey state /dev/hd4; dckey check /rescue/home.gzkey; echo check=$?")
		check("open" in o and "check=0" in o, "the key is open, /rescue/home.gzkey kept", r)
	finally:
		r.close()
	return fails


if __name__ == "__main__":
	n = main()
	print("HOMEREWRITE PASS" if n == 0 else "HOMEREWRITE FAIL (%d)" % n)
	sys.exit(n)
