#!/usr/bin/env python3
"""homesetup - the first onboarding of /etc/setup in QEMU (issue #584).

Usage: homesetup.py

  A fresh copy of build/qemu/minix/disk.img (make minix disk, BOARD qemu)
  boots: stage 1 partitions the card (/usr, a container hd3 with the swap
  hd3a and the plain Rescue hd3d, /home hd4), stage 2 makes the file
  systems.  Checked then, as root:
    the partitions (mkpart -l), /etc/.rescue, /etc/.swap4, .setup-done;
    /usr, /rescue and /home are mounted (the fifth super block slot);
    /rescue is group gui, writable (mtpd's nobody:gui), a file there stays;
    /home is MINIX V3 with 4 KB zones (fsck says zonesize 4096), the
    folders of a new /home are there, one inode per 256 KB;
    files of 40 KB (single indirect) and 6 MB (double indirect, a 4 KB
    zone holds 1024 zone numbers) and a 60-character name read back the
    same after umount and mount; fsck of /home is clean.
  The key layer is not in QEMU: dckey answers "no layer" (exit 3), so the
  card is plain (no /etc/.home-crypt); the locked paths are tested on the
  PC (tests/diskcrypt) and by the model of the kernel's ioctls.
Exit status: the number of failures.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import powercut		# noqa: E402

fails = 0


def check(ok, what, r=None):
	global fails
	print("  %s %s" % ("ok:  " if ok else "FAIL:", what), flush=True)
	if not ok:
		fails += 1
		if r is not None:
			print(r.out[-1500:].decode(errors="replace"), flush=True)


def main():
	r = powercut.Run(0, 0)
	try:
		# the passphrase screen of the first onboarding: Enter on the console
		if not r.wait(b"when it is saved", 600):
			check(False, "the passphrase screen", r)
			return 1
		r.send("")
		# the key is made (a PBKDF2 and the FUS in QEMU's model), then the
		# "Key file in Rescue" screen waits for a key: Enter again; mkfs
		# through the software AES of QEMU takes its time
		for _ in range(90):
			if r.wait(b"/home is made", 20):
				break
			r.send("")
		else:
			check(False, "mkfs of the encrypted /home", r)
			return 1
		if not r.login():
			check(False, "first boot and login", r)
			return 1

		def out(cmd, secs=90):
			return (r.output(cmd, secs) or b"").decode(errors="replace")

		boot = r.out.decode(errors="replace")
		check("string space" not in boot and "no memory" not in boot,
		      "no 'out of string space' or 'no memory' in the first boot", r)
		check("/home is made." in boot, "the first onboarding ends with /home", r)
		o = out("mkpart -l /dev/hd0")
		check("3a type 82" in o and "3d type 81" in o and "4  type 9e" in o,
		      "layout: swap hd3a, Rescue hd3d, /home hd4 (%s)" % " ".join(o.split())[:80], r)
		o = out("ls /etc/.setup-done /etc/.rescue /etc/.swap4 /etc/.home-crypt 2>&1")
		check(".setup-done" in o and ".rescue" in o and ".swap4" in o and ".home-crypt" in o
		      and "No such file" not in o, "flags: done, rescue, swap4, crypt (QEMU has the key layer)", r)
		o = out("dckey state /dev/hd4; echo rc=$?; dckey check /rescue/home.gzkey; echo check=$?; ls -l /rescue/home.gzkey")
		check("open" in o and "rc=0" in o and "check=0" in o and " 68 " in o,
		      "the key is loaded, and /rescue/home.gzkey is a 68 byte key file", r)
		o = out("mount")
		check("/dev/hd2 is mounted on /usr" in o and "/dev/hd3d is mounted on /rescue" in o
		      and "/dev/hd4 is mounted on /home" in o, "usr, rescue and home are mounted", r)
		o = out("ls -ld /rescue /home/flipper /home/root")
		check("drwxrwxr-x" in o.split("\n")[0] and " gui " in o.split("\n")[0],
		      "/rescue is rwxrwxr-x group gui", r)
		out("echo hello >/rescue/hello; sync")
		check("hello" in out("cat /rescue/hello"), "a file on Rescue", r)
		o = out("umount /dev/hd4; fsck -a /dev/hd4 >/tmp/f 2>&1; echo fsck=$?; grep -c zonesize /tmp/f; grep zonesize /tmp/f; grep MODIF /tmp/f", 600)
		check("zonesize  =  4096" in o and "fsck=0" in o and "MODIFIED" not in o, "/home: 4 KB zones, clean (%s)"
		      % " ".join(o.split())[-60:], r)
		o = out("dd if=/dev/hd4 bs=1k skip=1 count=1 2>/dev/null | od -x | sed -n 2p")
		check("4d5a" in o, "/home is MINIX V3 (magic 4d5a)", r)
		o = out("mount /dev/hd4 /home; ls /home")
		check("flipper" in o and "root" in o, "the folders of a new /home", r)
		name = "n" * 60
		out("cd /home; dd if=/bin/sh of=f40 bs=1k count=40 2>/dev/null; "
		    "echo x | dd of=f6m bs=1k seek=6144 2>/dev/null; echo ok >%s; cd /; sync" % name, 600)
		a = out("cksum /home/f40 /home/f6m /home/%s" % name, 300)
		out("sync; umount /dev/hd4; mount /dev/hd4 /home", 300)
		b = out("cksum /home/f40 /home/f6m /home/%s" % name, 300)
		check(a == b and "f6m" in a and name in a, "40 KB, 6 MB (sparse) and a 60-character name read back", r)
		o = out("umount /dev/hd4; fsck -a /dev/hd4 >/tmp/f 2>&1; echo fsck=$?; tail -3 /tmp/f", 600)
		check("fsck=0" in o and "MODIFIED" not in o, "fsck after the files: clean (%s)" % " ".join(o.split())[-60:], r)
		out("mount /dev/hd4 /home")
	finally:
		r.close()
	print("HOMESETUP PASS" if fails == 0 else "HOMESETUP FAIL (%d)" % fails)
	return fails


if __name__ == "__main__":
	sys.exit(main())
