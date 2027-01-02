/* homekeep - a copy of the card's settings in /home, for a card rewrite (#627).
 *
 *	homekeep save		/home/root/.keep/state.tar (mode 700 folder): the
 *				settings (/etc/flipper, notify.conf, launcher.conf,
 *				rc.conf, hostname.file), root's password hash
 *				(/etc/shadow) and the timers (/var/timers, with
 *				their owners and modes), and packages: the names
 *				of the installed packages.  Written only when
 *				something changed.  halt, reboot, INIT's power off
 *				and gzupdate apply run it (the user's decision
 *				2026-12-10: when it goes off, not at every start).
 *				Nothing is written while /etc/.restore is there:
 *				the card has the image's settings then.
 *	homekeep restore	the other way, after the card was written again over
 *				a /home that kept its key (/etc/setup leaves
 *				/etc/.restore; /etc/rc runs this and removes
 *				the flag when it exits 0; 3: /home is not open).  Then the packages of the list are
 *				installed from an .update file in /home/flipper,
 *				or the one that updask put into .keep when it was
 *				installed (gzupdate restore), when there is one.
 *
 * missing: the kept packages that the restore did not bring back (no .update
 * file, or not in it).  They are tried once per card rewrite, not at every
 * start, and a name goes when its package is installed again.
 *
 * /home/root is root's own (mode 700) and /home may be encrypted: the copy
 * is as safe as /home.  Nothing is written when /home is not mounted.
 * RAM: a few paths; tar, cmp, cp and gzupdate run as their own processes.
 */
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define KEEP	"/home/root/.keep"
#define STATE	KEEP "/state.tar"
#define PKGS	KEEP "/packages"
#define MISS	KEEP "/missing"
#define FLAG	"/etc/.restore"
/* the running system's own update file, put there by updask */
#define KEPT	KEEP "/system.update"
/* in root's own folder: in /tmp another user could make them first */
#define TMPT	KEEP "/new.tar"
#define TMPP	KEEP "/new.pkg"

static const char *const files[] = {
	"etc/flipper", "etc/notify.conf", "etc/launcher.conf", "etc/rc.conf",
	"etc/hostname.file", "etc/shadow", "var/timers", NULL
};

/* Runs argv; its exit status, or -1. */
static int run(char *const argv[])
{
	pid_t pid;
	int st = -1;

	if ((pid = fork()) == 0) {
		execv(argv[0], argv);
		_exit(127);
	}
	if (pid < 0 || waitpid(pid, &st, 0) != pid) return -1;
	return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

/* The installed packages' names, one a line, into TMPP. */
static int list_pkgs(void)
{
	DIR *d;
	struct dirent *e;
	FILE *f;
	char *dot;

	if (!(d = opendir("/usr/var/pkg/info"))) return -1;
	if (!(f = fopen(TMPP, "w"))) { closedir(d); return -1; }
	while ((e = readdir(d)) != NULL)
		if ((dot = strstr(e->d_name, ".control")) != NULL
		    && dot[8] == 0) {
			*dot = 0;
			fprintf(f, "%s\n", e->d_name);
		}
	closedir(d);
	return fclose(f);
}

/* from takes to's place unless they are the same; 0, or not when it failed. */
static int update(const char *from, const char *to)
{
	char *cmp[] = { "/bin/cmp", "-s", (char *) from, (char *) to, NULL };
	int r;

	if ((r = run(cmp)) != 0 && (r = rename(from, to)) == 0) return 0;
	unlink(from);
	return r;
}

/* The names of the list from that are not installed go to f; how many, or
 * -1.  base is not an app package: the card image has it. */
static int lacking(const char *from, FILE *f)
{
	FILE *in;
	char l[48], ctl[80];
	int n = 0;

	if (!(in = fopen(from, "r"))) return errno == ENOENT ? 0 : -1;
	while (fgets(l, sizeof l, in)) {
		l[strcspn(l, "\n")] = 0;
		sprintf(ctl, "/usr/var/pkg/info/%s.control", l);
		if (l[0] == 0 || strcmp(l, "base") == 0
		    || access(ctl, F_OK) == 0)
			continue;
		fprintf(f, "%s\n", l);
		n++;
	}
	fclose(in);
	return n;
}

/* Takes the installed packages out of MISS; with all (a new card) the names
 * in PKGS move there first, because the next save writes PKGS again.  How
 * many are left, or -1. */
static int missing(int all)
{
	FILE *f;
	int n, m = 0;

	if (!all && access(MISS, F_OK) != 0) return 0;
	if (!(f = fopen(TMPP, "w"))) return -1;
	n = lacking(MISS, f);
	if (all) m = lacking(PKGS, f);
	if (fclose(f) != 0 || n < 0 || m < 0) { unlink(TMPP); return -1; }
	if ((n += m) == 0) {
		unlink(TMPP);
		unlink(MISS);
	} else if (update(TMPP, MISS) != 0) return -1;
	chmod(MISS, 0600);
	if (all) { sync(); unlink(PKGS); }	/* once: no name twice */
	return n;
}

static int save(void)
{
	char *argv[16];
	int n = 0, i;
	char *tar = "/bin/tar";
	struct stat st;

	/* a card written again, not restored yet: its settings are not the
	 * user's, and they must not take the place of the kept ones */
	if (access(FLAG, F_OK) == 0) return 0;
	if (stat("/home/root", &st) < 0 || access("/home/root", W_OK) != 0)
		return 0;			/* /home is not there */
	if (stat(KEEP, &st) < 0 && mkdir(KEEP, 0700) < 0) return 1;
	chmod(KEEP, 0700);
	(void) umask(077);		/* root's password hash is in it */
	argv[n++] = tar;
	argv[n++] = "cf";
	argv[n++] = TMPT;
	if (chdir("/") < 0) return 1;
	for (i = 0; files[i]; i++)
		if (access(files[i], F_OK) == 0) argv[n++] = (char *) files[i];
	argv[n] = NULL;
	if (run(argv) != 0) { unlink(TMPT); return 1; }
	update(TMPT, STATE);
	if (list_pkgs() == 0) update(TMPP, PKGS);
	(void) missing(0);
	chmod(STATE, 0600);
	chmod(PKGS, 0600);
	return 0;
}

static int restore(void)
{
	char *tar[] = { "/bin/tar", "xf", STATE, NULL };
	DIR *d;
	struct dirent *e;
	char upd[64];
	char *gz[] = { "/bin/gzupdate", "restore", upd, MISS, NULL };
	int n, left;

	if (access("/home/root", W_OK) != 0) return 3;	/* /home is not open (yet) */
	if (access(STATE, R_OK) != 0) return 0;	/* nothing kept */
	if (chdir("/") < 0) return 1;
	if (run(tar) != 0) {
		fprintf(stderr, "homekeep: cannot restore the settings\n");
		return 1;
	}
	upd[0] = 0;
	/* /home is full: the whole list then, as it is.  Not again at the next
	 * start: tar would undo the user's changes at every one. */
	if ((left = missing(1)) < 0) left = rename(PKGS, MISS) == 0;
	if (left > 0 && (d = opendir("/home/flipper"))) {
		while ((e = readdir(d)) != NULL) {
			n = (int) strlen(e->d_name);
			if (n > 7 && n < 40
			    && strcmp(e->d_name + n - 7, ".update") == 0)
				sprintf(upd, "/home/flipper/%s", e->d_name);
		}
		closedir(d);
	}
	if (left > 0 && !upd[0] && access(KEPT, R_OK) == 0) strcpy(upd, KEPT);
	if (upd[0]) {
		(void) run(gz);
		left = missing(0);
	}
	if (left != 0)
		fprintf(stderr, "homekeep: not every package came back, see "
			MISS "\n");
	sync();			/* before rc removes the flag */
	printf("homekeep: settings, timers and root's password are back\n");
	return 0;
}

int main(int argc, char **argv)
{
	if (argc == 2 && strcmp(argv[1], "save") == 0) return save();
	if (argc == 2 && strcmp(argv[1], "restore") == 0) return restore();
	fprintf(stderr, "usage: homekeep save | restore\n");
	return 2;
}
