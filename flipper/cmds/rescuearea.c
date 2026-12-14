/* rescuearea - give a card made before #627 the rollback area behind Rescue.
 *
 * atea (the boot stage) keeps a copy of the running system in a raw 1 MB
 * area at the end of the swap container, so a new system that does not
 * start can be replaced by the old one.  New cards get the area from
 * mkpart -r.  A card made earlier has Rescue (hd3d) up to the container's
 * end; this program, started by devd at every start (it does nothing when
 * there is nothing to do), cuts that MB off Rescue without losing a file:
 *
 *   stage 1 (no area, no saved files): tar Rescue's files to
 *	/usr/.rescue.tar, check the archive, unmount Rescue, mkpart -R (one
 *	512 byte write of the container's table), restart.
 *   stage 2 (the area is there, the saved files are): the kernel has read
 *	the shorter table; make Rescue's file system again, put the files back
 *	(owner and mode kept), remove the archive.  Run again after a power
 *	cut it starts over: nothing is removed before the files are back.
 *
 * Rescue holds the wrapped key of an encrypted /home (home.gzkey), so
 * nothing here changes the table until the archive has been read back.  A
 * failed step is left as it is, said on stderr, and /usr/.rescue.failed
 * stops stage 1 from trying again at every start.
 * RAM: nothing but a few paths.
 */
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <minix/callnr.h>

#define DISK	"/dev/hd0"
#define RESC	"/dev/hd3d"
#define TARF	"/usr/.rescue.tar"
#define FAILED	"/usr/.rescue.failed"

/* Runs a program; its exit status, or -1.  Its standard output goes to
 * /dev/null: devd runs this at every start, and mkpart -a's "rollback area"
 * line landed on the console in the middle of whatever ran there (a CI
 * power-cut run read it as a test program's output).  Errors (stderr) and
 * this program's own messages still show; tar tf's listing (on stderr) is
 * sent away where it runs. */
static int run(const char *p, const char *a1, const char *a2, const char *a3)
{
	char *av[5];
	int st = -1, n = 0, fd;
	pid_t pid;

	av[n++] = (char *) p;
	if (a1) av[n++] = (char *) a1;
	if (a2) av[n++] = (char *) a2;
	if (a3) av[n++] = (char *) a3;
	av[n] = NULL;
	if ((pid = fork()) == 0) {
		if ((fd = open("/dev/null", O_WRONLY)) >= 0) {
			dup2(fd, 1);
			if (fd != 1) close(fd);
		}
		execv(p, av);
		_exit(127);
	}
	if (pid < 0 || waitpid(pid, &st, 0) != pid) return -1;
	return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

static int sh(const char *cmd)
{
	return run("/bin/sh", "-c", cmd, NULL);
}

static int fail(const char *why)
{
	int fd;

	fprintf(stderr, "rescuearea: %s\n", why);
	if ((fd = open(FAILED, O_WRONLY | O_CREAT, 0600)) >= 0) close(fd);
	return 1;
}

int main(void)
{
	struct stat st;
	int area, saved;

	if (geteuid() != 0 || access("/etc/.rescue", F_OK) != 0 ||
	    access("/etc/.swap4", F_OK) != 0)
		return 0;
	area = run("/bin/mkpart", "-a", DISK, NULL) == 0;
	saved = access(TARF, F_OK) == 0;
	if (area && !saved) return 0;			/* nothing to do */
	if (!area && access(FAILED, F_OK) == 0) return 0;
	if (!area) {
		/* stage 1: the files first, read back (tar tf lists them on
		 * stderr: away from the console), then the table */
		if (access("/rescue/.", F_OK) != 0) return 0;
		unlink(TARF);
		if (sh("cd /rescue && tar cf " TARF " .") != 0 ||
		    sh("tar tf " TARF " 2>/dev/null") != 0 ||
		    stat(TARF, &st) < 0 || st.st_size < 512) {
			unlink(TARF);
			return fail("cannot save Rescue's files, nothing changed");
		}
		sync();
		if (run("/bin/umount", RESC, NULL, NULL) != 0) {
			unlink(TARF);
			return fail("cannot unmount Rescue, nothing changed");
		}
		if (run("/bin/mkpart", "-R", DISK, NULL) != 0) {
			(void) run("/bin/mount", RESC, "/rescue", NULL);
			unlink(TARF);
			return fail("cannot cut Rescue, nothing changed");
		}
		fprintf(stderr, "rescuearea: restarting to read the new table\n");
		sync();
		reboot(RBT_REBOOT);
		return 0;
	}
	/* stage 2: the table is short, the files are in the archive */
	(void) run("/bin/umount", RESC, NULL, NULL);
	if (run("/bin/mkfs", RESC, NULL, NULL) != 0) {
		fprintf(stderr, "rescuearea: mkfs failed, will try again\n");
		return 1;
	}
	if (run("/bin/mount", RESC, "/rescue", NULL) != 0 ||
	    sh("cd /rescue && tar xf " TARF) != 0) {
		fprintf(stderr, "rescuearea: cannot put the files back, will try again\n");
		return 1;
	}
	(void) sh("chgrp gui /rescue; chmod 775 /rescue");
	unlink(TARF);
	sync();
	return 0;
}
