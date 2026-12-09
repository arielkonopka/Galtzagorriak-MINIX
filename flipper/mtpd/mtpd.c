/* mtpd - files to a PC over MTP (spec R10.4; T29a: the core and the test
 * transport).
 *
 * Usage:	mtpd [-r ROOT] [-R RESCUE] [-L FLAG] [-l LINE]
 *
 * Offers ROOT (default /home/flipper, the same tree as /ext) as the MTP
 * storage "SD card" and, next to it, RESCUE (default /rescue on the
 * Flipper; the PC build only with -R) as the storage "Rescue": the plain
 * partition that holds the key backup (issue #584), so a key file can be
 * put there when /home is locked.  While the file FLAG (default
 * /etc/.home-locked, which /etc/rc makes when /home will not open) exists
 * /home is not offered, only Rescue.  A storage that is not there is
 * left out; with neither mtpd ends.  The host speaks to it on LINE (a serial line: the QEMU
 * test line /dev/mtpline) or, without -l, on standard input and output
 * (a pipe: tools/mtphost.py on the PC), in the framed stream of mtpfd.c.
 * It exits when the host goes (end of file, a broken frame); a file the
 * host was sending then is removed.  Started as root it runs as the owner
 * of ROOT (/home/flipper: the user flipper, spec R10.4), or as nobody in
 * ROOT's group when ROOT is root's and group writable (#572), never as root:
 * no more rights than that user, and no password file read for it.
 *
 * T29b adds the USB transport; devd starts mtpd when the host configures
 * the device and stops it on detach.
 *
 * RAM (spec: <= 8 KB while it runs, 0 when it is not running): the 1 KB
 * buffer, the 2 KB parent ring, path buffers, opendir's 1 KB; no stdio.
 * Exit status: 0 the host went, 1 an error, 2 usage.
 */
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <signal.h>
#include <string.h>
#include <unistd.h>
#include "mtp.h"
#ifdef _MINIX
#include "cardlog.h"			/* #593: when it starts and why it ends */
#define LOGLINE(s)	cardlog("mtpd", s)
#else
#define LOGLINE(s)
#endif

#define ROOT	"/home/flipper"
#define LOCKED	"/etc/.home-locked"	/* /etc/rc: /home is locked (#584) */
#ifdef _MINIX
#define RESCUE	"/rescue"		/* the plain partition, if mounted */
#else
#define RESCUE	NULL			/* on the PC only with -R */
#endif
#define NOBODY_UID	9999	/* nobody in /etc/passwd (rootfs) */

void tr_fd(int in, int out);

static void say(const char *s)
{
	if (write(2, "mtpd: ", 6) < 0 || write(2, s, strlen(s)) < 0
	    || write(2, "\n", 1) < 0)
		return;
}

int main(int argc, char **argv)
{
	const char *root = ROOT, *line = NULL, *rescue = RESCUE, *flag = LOCKED;
	const char *own;
	struct stat st;
	int fd, i;

	for (i = 1; i < argc; i++) {
		if (strcmp(argv[i], "-r") == 0 && i + 1 < argc) root = argv[++i];
		else if (strcmp(argv[i], "-R") == 0 && i + 1 < argc) rescue = argv[++i];
		else if (strcmp(argv[i], "-L") == 0 && i + 1 < argc) flag = argv[++i];
		else if (strcmp(argv[i], "-l") == 0 && i + 1 < argc) line = argv[++i];
		else {
			say("usage: mtpd [-r root] [-R rescue] [-L flag] [-l line]");
			return 2;
		}
	}
	LOGLINE("started");
	if (line != NULL) {
		if ((fd = open(line, O_RDWR)) < 0) {
			say("cannot open the line");
			LOGLINE("cannot open the line");
			return 1;
		}
		tr_fd(fd, fd);
	} else {
		tr_fd(0, 1);
	}
	if (access(flag, F_OK) == 0) root = NULL;	/* /home is locked */
	own = root != NULL ? root : rescue;	/* whose rights it runs with */
	if (geteuid() == 0) {
		uid_t u;

		/* The root's owner; or, for a root owned by root that its
		 * group may write (a real card's /home/flipper is root:gui
		 * 775, and the apps' folders are gui's or nobody's), nobody
		 * in that group (#572): files from the PC then belong to
		 * whom the apps' own files do, and what is private (u2f,
		 * 700) stays closed.  Never root. */
		if (own == NULL || stat(own, &st) < 0) {
			say("no storage root");
			LOGLINE("no storage root");
			return 1;
		}
		u = st.st_uid;
		if (u == 0 && (st.st_mode & S_IWGRP) && st.st_gid != 0)
			u = NOBODY_UID;
		if (u == 0 || setgid(st.st_gid) < 0 || setuid(u) < 0
		    || geteuid() == 0) {
			say("will not run as root; the root is root's and not "
			    "group writable");
			return 1;
		}
	}
	signal(SIGPIPE, SIG_IGN);	/* a gone host: write() fails */
	if (fs_init(root, rescue) < 0) {
		say("no storage root");
		LOGLINE("no storage root");
		return 1;
	}
	mtp_init();
	while (mtp_step())
		;
	LOGLINE("ended: the host went");
	return 0;
}
