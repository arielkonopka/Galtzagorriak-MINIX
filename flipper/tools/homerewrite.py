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
    /rescue/home.gzkey is still the key file (dckey check);
    homekeep brings back the package that the update file of the system
    (put into /home/root/.keep by updask) holds (hello), and keeps the name of the one it does not (music) in
    /home/root/.keep/missing, also over the next rewrite,
    until it is installed again.
  Before the first rewrite it also looks who makes that copy (#627): not
  /etc/rc at a start, but reboot, halt and INIT's power off (SIGPWR, the
  low battery and the buttons); and never while /etc/.restore is there.
  Before the fix the new key was refused (EEXIST), /etc/.setup-done was not
  made, and Rescue was made again, without its key file.
Exit status: the number of failures.
"""
import os
import sys
import time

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


def again(r):
	"""The card written again from the start (dd if=card.img), and a start."""
	r.p.kill()
	r.p.wait()
	with open(os.path.join(powercut.MB, "disk.img"), "rb") as f:
		fresh = f.read(ROOT_END)
	with open(os.path.join(r.dir, "build/qemu/minix/disk.img"), "r+b") as f:
		f.write(fresh)
	n = powercut.Run(0, 0, reuse=r.dir)
	n.pw = r.pw		# homekeep brings root's password back
	return n


def goes_off(r, how, name):
	"""A new setting, then how ends the system; is the setting in the copy
	after the next start?  The Run of that start."""
	r.output("test -d /etc/flipper || mkdir /etc/flipper; echo x >/etc/flipper/%s; sync" % name)
	r.seen = len(r.out)
	r.send(how)
	r.wait(rb"halted|login: ", 60) if "reboot" in how else r.wait(rb"halted", 20)
	r.p.kill()
	r.p.wait()
	n = powercut.Run(0, 0, reuse=r.dir)
	n.pw = r.pw
	check(n.login(), "%s: the next start" % how, n)
	o = (n.output("tar tf /home/root/.keep/state.tar 2>&1 | grep %s; echo end" % name, 60)
	     or b"").decode(errors="replace")
	check(name in o, "%s: the setting is in the copy (%r)" % (how, o), n)
	return n


KEPT = ("echo p:`cat /home/root/.keep/packages`; "
	"echo m:`cat /home/root/.keep/missing 2>/dev/null`; "
	"ls /etc/.restore /usr/var/pkg/info/hello.control 2>&1")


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
		out(r, "homekeep save; cp /lib/gzu/apply.upd /home/flipper/t.update; sync", 90)
		r = goes_off(r, "reboot", "k1")
		r = goes_off(r, "halt", "k2")
		r = goes_off(r, "kill -16 1", "k3")
		out(r, "echo x >/etc/flipper/k4; sync")
		r = goes_off(r, "sync; exit", "k3")	# no orderly end: no new copy
		o = out(r, "tar tf /home/root/.keep/state.tar 2>&1 | grep -c k4; "
			   ">/etc/.restore; homekeep save; echo rc=$?; "
			   "tar tf /home/root/.keep/state.tar 2>&1 | grep -c k4; rm /etc/.restore")
		check(o.split() == ["0", "rc=0", "0"], "a start makes no copy, nor "
		      "homekeep save before a restore (%r)" % o, r)
		out(r, "pkg install /lib/pkg/hello_1.0.tar; pkg install /lib/pkg/music_1.0.tar; "
		    "homekeep save", 180)
		for _ in range(12):	# the file of this very system: updask puts it away
			o = out(r, "ls /home/flipper/*.update /home/root/.keep/*.update 2>&1")
			if ".keep/system.update" in o:
				break
			time.sleep(4)
		check(".keep/system.update" in o and "flipper/t.update" not in o,
		      "the installed update file went to homekeep's copy (%r)" % o, r)
		o = out(r, KEPT)
		check("hello" in o and "music" in o and "m:\n" in o,
		      "before: hello and music in the kept list, none missing (%r)" % o, r)
		out(r, "sync; sync")

		r = again(r)
		m = r.wait(rb"kept, with Rescue|when it is saved|no key made", 900)
		said = m.group(0) if m else b""
		check(said == b"kept, with Rescue",
		      "stage 2: /home has its key, kept (said %r)" % said, r)
		if said != b"kept, with Rescue":
			return fails
		check(r.login(), "login with the old password (homekeep)", r)
		boot = r.out.decode(errors="replace")
		check("no key made" not in boot and "when it is saved" not in boot
		      and "Making /home" not in boot, "no new key, no mkfs of /home", r)
		o = out(r, "ls /etc/.setup-done; mount | grep -c 'on /home'; cat /home/root/marker")
		check(".setup-done" in o and "keepme" in o, "setup done, /home mounted, the file is there", r)
		o = out(r, "dckey state /dev/hd4; dckey check /rescue/home.gzkey; echo check=$?")
		check("open" in o and "check=0" in o, "the key is open, /rescue/home.gzkey kept", r)
		check("not every package came back" in boot, "the start says that a package is missing")
		o = out(r, KEPT)
		check("p:hello\n" in o and "m:music\n" in o and "info/hello.control\n" in o
		      and "/etc/.restore\n" not in o,
		      "hello is installed again, music is kept as missing (%r)" % o, r)

		# a second rewrite, without the update file: nothing is lost
		out(r, "rm /home/root/.keep/system.update; sync; sync")
		r = again(r)
		check(r.login(), "login after the second rewrite", r)
		o = out(r, KEPT)
		check("p:\n" in o and "m:music hello\n" in o, "both names are kept (%r)" % o, r)
		out(r, "pkg install /lib/pkg/hello_1.0.tar; homekeep save", 120)
		o = out(r, KEPT)
		check("p:hello\n" in o and "m:music\n" in o, "hello is no longer missing (%r)" % o, r)
		out(r, "pkg install /lib/pkg/music_1.0.tar; homekeep save", 120)
		o = out(r, KEPT + "; ls /home/root/.keep")
		check("music" in o.split("m:")[0] and "missing" not in o.split("m:")[1],
		      "no list of missing packages is left (%r)" % o, r)
	finally:
		r.close()
	return fails


if __name__ == "__main__":
	n = main()
	print("HOMEREWRITE PASS" if n == 0 else "HOMEREWRITE FAIL (%d)" % n)
	sys.exit(n)
