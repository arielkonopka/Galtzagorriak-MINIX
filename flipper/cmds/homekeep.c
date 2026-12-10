/* homekeep - a copy of the card's settings in /home, for a card rewrite (#627).
 *
 *	homekeep save		/home/root/.keep/state.tar (mode 700 folder): the
 *				settings (/etc/flipper, notify.conf, launcher.conf,
 *				rc.conf, hostname.file), root's password hash
 *				(/etc/shadow) and the timers (/var/timers, with
 *				their owners and modes), and packages: the names
 *				of the installed packages.  Written only when
 *				something changed.
 *	homekeep restore	the other way, after the card was written again over
 *				a /home that kept its key (/etc/setup leaves
 *				/etc/.restore; /etc/rc runs this and removes
 *				the flag when it exits 0; 3: /home is not open).  Then the packages of the list are
 *				installed from an .update file in /home/flipper
 *				(gzupdate restore), when there is one.
 *
 * /home/root is root's own (mode 700) and /home may be encrypted: the copy
 * is as safe as /home.  Nothing is written when /home is not mounted.
 * RAM: a few paths; tar, cmp, cp and gzupdate run as their own processes.
 */
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define KEEP	"/home/root/.keep"
#define STATE	KEEP "/state.tar"
#define PKGS	KEEP "/packages"
#define TMPT	"/tmp/keep.tar"
#define TMPP	"/tmp/keep.pkg"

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

/* Copies from to to unless they are the same. */
static void update(const char *from, const char *to)
{
	char *cmp[] = { "/bin/cmp", "-s", (char *) from, (char *) to, NULL };
	char *cp[] = { "/bin/cp", (char *) from, (char *) to, NULL };

	if (run(cmp) != 0) (void) run(cp);
	unlink(from);
}

static int save(void)
{
	char *argv[16];
	int n = 0, i;
	char *tar = "/bin/tar";
	struct stat st;

	if (stat("/home/root", &st) < 0 || access("/home/root", W_OK) != 0)
		return 0;			/* /home is not there */
	if (stat(KEEP, &st) < 0 && mkdir(KEEP, 0700) < 0) return 1;
	chmod(KEEP, 0700);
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
	char *gz[] = { "/bin/gzupdate", "restore", upd, PKGS, NULL };
	int n;

	if (access("/home/root", W_OK) != 0) return 3;	/* /home is not open (yet) */
	if (access(STATE, R_OK) != 0) return 0;	/* nothing kept */
	if (chdir("/") < 0) return 1;
	if (run(tar) != 0) {
		fprintf(stderr, "homekeep: cannot restore the settings\n");
		return 1;
	}
	upd[0] = 0;
	if (access(PKGS, R_OK) == 0 && (d = opendir("/home/flipper"))) {
		while ((e = readdir(d)) != NULL) {
			n = (int) strlen(e->d_name);
			if (n > 7 && n < 40
			    && strcmp(e->d_name + n - 7, ".update") == 0)
				sprintf(upd, "/home/flipper/%s", e->d_name);
		}
		closedir(d);
	}
	if (upd[0] && run(gz) != 0)
		fprintf(stderr, "homekeep: not every package came back\n");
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
