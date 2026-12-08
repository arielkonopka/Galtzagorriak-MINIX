/* The folder chooser core over fake folders, in both raw entry formats. */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <fcntl.h>
#include <unistd.h>

/* ---- the fake file system ---- */
#define MAXF 32
struct fn { const char *path; mode_t mode; uid_t uid; gid_t gid; };
static struct fn fs[MAXF];
static int nfs;
static int esz = 16;		/* 16 (V2) or 64 (V3) */
static uid_t euid = 100;
static gid_t egid = 7;

static void add(const char *p, mode_t m, uid_t u, gid_t g)
{
	fs[nfs++] = (struct fn){ p, m, u, g };
}

static unsigned char dbuf[4096];
static int dlen, dpos;

static int fake_open(const char *dir)
{
	int i, ino = 1, nl = esz == 64 ? 60 : 14, hd = esz == 64 ? 4 : 2;
	char pre[64];
	const char *rest;

	for (i = 0; i < nfs; i++)
		if (strcmp(fs[i].path, dir) == 0 && S_ISDIR(fs[i].mode))
			break;
	if (i == nfs && strcmp(dir, "/") != 0)
		return -1;
	snprintf(pre, sizeof pre, "%s%s", dir, strcmp(dir, "/") ? "/" : "");
	memset(dbuf, 0, sizeof dbuf);
	dlen = dpos = 0;
	dbuf[0] = 1;				/* "." first, as on disk */
	dbuf[hd] = '.';
	dlen = 2 * esz;				/* and a free slot after it */
	for (i = 0; i < nfs; i++) {
		if (strncmp(fs[i].path, pre, strlen(pre)) != 0)
			continue;
		rest = fs[i].path + strlen(pre);
		if (*rest == 0 || strchr(rest, '/') != NULL)
			continue;
		dbuf[dlen] = (unsigned char) ++ino;
		strncpy((char *) dbuf + dlen + hd, rest, (size_t) nl);
		dlen += esz;
	}
	return 5;
}
static long fake_read(int fd, void *b, size_t n)
{
	(void) fd;
	if (dpos >= dlen)
		return 0;
	if ((int) n > dlen - dpos)
		n = (size_t) (dlen - dpos);
	memcpy(b, dbuf + dpos, n);
	dpos += (int) n;
	return (long) n;
}
static int fake_stat(const char *p, struct stat *st)
{
	int i;

	for (i = 0; i < nfs; i++)
		if (strcmp(fs[i].path, p) == 0) {
			memset(st, 0, sizeof *st);
			st->st_mode = fs[i].mode;
			st->st_uid = fs[i].uid;
			st->st_gid = fs[i].gid;
			return 0;
		}
	return -1;
}

#define FB_OPEN(p) fake_open(p)
#define FB_READ(fd, b, n) fake_read(fd, b, n)
#define FB_CLOSE(fd) ((void) (fd))
#define FB_STAT(p, st) fake_stat(p, st)
#define FB_EUID() euid
#define FB_EGID() egid
#include "gm.c"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static void world(void)
{
	nfs = 0;
	add("/home", S_IFDIR | 0755, 0, 0);
	add("/home/flipper", S_IFDIR | 0755, 0, 0);
	add("/home/flipper/zeta", S_IFDIR | 0755, 100, 7);
	add("/home/flipper/alfa", S_IFDIR | 0755, 0, 0);
	add("/home/flipper/secret", S_IFDIR | 0700, 55, 55);	/* not ours */
	add("/home/flipper/grp", S_IFDIR | 0750, 55, 7);	/* group's: ok */
	add("/home/flipper/one.nfc", S_IFREG | 0644, 100, 7);
	add("/home/flipper/two.nfc", S_IFREG | 0600, 55, 55);	/* unreadable */
	add("/home/flipper/three.txt", S_IFREG | 0644, 0, 0);
	add("/home/flipper/.hidden", S_IFREG | 0644, 0, 0);
	add("/home/flipper/four.nfc", S_IFREG | 0640, 55, 7);
}

static void list(const char *dir, const char *ext, char names[16][64], int kinds[16], int *cnt)
{
	int i, n = gm_dirrow(dir, ext, -1, names[0], kinds);

	*cnt = n;
	for (i = 0; i < n && i < 16; i++) {
		CHECK(gm_dirrow(dir, ext, i, names[i], &kinds[i]) == 1);
	}
}

static void run(int size)
{
	char nm[16][64];
	int kd[16], n;

	esz = size;
	world();
	list("/home/flipper", ".nfc", nm, kd, &n);
	/* "..", folders (alfa grp zeta in directory order), then nfc files */
	CHECK(n == 1 + 3 + 2);
	CHECK(kd[0] == GM_DIR_UP && strcmp(nm[0], "..") == 0);
	CHECK(kd[1] == GM_DIR_FOLDER && kd[2] == GM_DIR_FOLDER && kd[3] == GM_DIR_FOLDER);
	CHECK(kd[4] == GM_DIR_FILE && kd[5] == GM_DIR_FILE);
	{
		int i, seen_secret = 0, seen_two = 0, seen_one = 0, seen_four = 0, seen_grp = 0;

		for (i = 0; i < n; i++) {
			seen_secret |= !strcmp(nm[i], "secret");
			seen_two |= !strcmp(nm[i], "two.nfc");
			seen_one |= !strcmp(nm[i], "one.nfc");
			seen_four |= !strcmp(nm[i], "four.nfc");
			seen_grp |= !strcmp(nm[i], "grp");
		}
		CHECK(!seen_secret && !seen_two && seen_one && seen_four && seen_grp);
	}
	/* every file */
	list("/home/flipper", NULL, nm, kd, &n);
	CHECK(n == 1 + 3 + 3);		/* one three four */
	/* folders only */
	list("/home/flipper", GM_ONLYDIRS, nm, kd, &n);
	CHECK(n == 1 + 3);
	/* the root has no ".." */
	list("/", NULL, nm, kd, &n);
	CHECK(n == 1 && kd[0] == GM_DIR_FOLDER && !strcmp(nm[0], "home"));
	/* a folder that cannot be opened */
	CHECK(gm_dirrow("/nowhere", NULL, -1, nm[0], kd) == -1);
	/* past the end */
	CHECK(gm_dirrow("/home/flipper", ".nfc", 99, nm[0], kd) == 0);
	CHECK(gm_namemax("/home/flipper") == (size == 64 ? 60 : 14));
	CHECK(gm_namemax("/nowhere") == -1);
	/* root sees everything */
	euid = 0;
	list("/home/flipper", ".nfc", nm, kd, &n);
	CHECK(n == 1 + 4 + 3);
	euid = 100;
}

static int run_pick(const char *events, char *path, int size, const char *ext, int dirs)
{
	int pe[2], pr[2], r;
	char buf[128], ev[128];
	int t[2], u[2];

	CHECK(pipe(t) == 0 && pipe(u) == 0);	/* move them out of 3 and 4 */
	pe[0] = fcntl(t[0], F_DUPFD, 10); pe[1] = fcntl(t[1], F_DUPFD, 10);
	pr[0] = fcntl(u[0], F_DUPFD, 10); pr[1] = fcntl(u[1], F_DUPFD, 10);
	close(t[0]); close(t[1]); close(u[0]); close(u[1]);
	dup2(pe[0], 3);
	dup2(pr[1], 4);
	close(pe[0]);
	close(pr[1]);
	CHECK(write(pe[1], events, strlen(events)) == (long) strlen(events));
	close(pe[1]);
	CHECK(gm_init(buf, sizeof buf) == 0);
	r = gm_pick(ev, sizeof ev, path, size, "Pick", ext, dirs);
	close(3);
	close(4);
	close(pr[0]);
	return r;
}

static void picker(void)
{
	char p[64];

	esz = 16;
	world();
	strcpy(p, "/home/flipper");
	CHECK(run_pick("ok\tpick\te0002\nok\tpick\te0000\n", p, sizeof p, NULL, GM_PICK_DIR) == 1);
	CHECK(!strcmp(p, "/home/flipper/zeta"));
	/* up from an empty folder, then use it */
	strcpy(p, "/home/flipper/zeta");
	CHECK(run_pick("ok\tpick\te0001\nok\tpick\te0000\n", p, sizeof p, NULL, GM_PICK_DIR) == 1);
	CHECK(!strcmp(p, "/home/flipper"));
	/* a file */
	strcpy(p, "/home/flipper");
	CHECK(run_pick("ok\tpick\te0004\n", p, sizeof p, ".nfc", GM_PICK_FILE) == 1);
	CHECK(!strcmp(p, "/home/flipper/one.nfc"));
	/* Back, and the desktop gone */
	strcpy(p, "/home/flipper");
	CHECK(run_pick("back\tpick\n", p, sizeof p, NULL, GM_PICK_DIR) == 0);
	CHECK(!strcmp(p, "/home/flipper"));
	CHECK(run_pick("", p, sizeof p, NULL, GM_PICK_DIR) == -1);
	/* a start that is no folder opens at "/"; the row after "Use" is "home" */
	strcpy(p, "/nowhere");
	CHECK(run_pick("ok\tpick\te0001\nok\tpick\te0000\n", p, sizeof p, NULL, GM_PICK_DIR) == 1);
	CHECK(!strcmp(p, "/home"));
	/* a result that does not fit refuses and goes on */
	strcpy(p, "/home/flipper");
	CHECK(run_pick("ok\tpick\te0000\nback\tpick\n", p, 8, NULL, GM_PICK_DIR) == 0);
	/* the shared core, without the window: rows and steps (ui_pick uses them) */
	{
		char nm[64], d[64];
		int kd;

		strcpy(d, "/home/flipper");
		CHECK(gm_pickrow(d, NULL, 1, 0, nm, &kd) == 1 && kd == GM_DIR_USE
		      && !strcmp(nm, "Use this folder"));
		CHECK(gm_pickrow(d, NULL, 1, 1, nm, &kd) == 1 && kd == GM_DIR_UP);
		CHECK(gm_pickrow(d, NULL, 0, 0, nm, &kd) == 1 && kd == GM_DIR_UP);
		CHECK(gm_pickrow("/nowhere", NULL, 0, -1, nm, NULL) == -1);
		CHECK(gm_pickstep(d, sizeof d, NULL, 0, 0, p, sizeof p) == 0
		      && !strcmp(d, "/home"));			/* up */
		strcpy(d, "/home/flipper");
		CHECK(gm_pickstep(d, sizeof d, NULL, 1, 0, p, sizeof p) == 1
		      && !strcmp(p, "/home/flipper"));		/* use */
		strcpy(d, "/home/flipper");
		CHECK(gm_pickstep(d, sizeof d, NULL, 1, 99, p, sizeof p) == -1);
		strcpy(d, "/home/flipper");
		CHECK(gm_pickstep(d, sizeof d, NULL, 1, 0, p, 8) == -1
		      && !strcmp(d, "/home/flipper"));		/* does not fit */
		gm_pickdir(d, sizeof d, "/nowhere");
		CHECK(!strcmp(d, "/"));
		gm_pickdir(d, sizeof d, "/home/flipper");
		CHECK(!strcmp(d, "/home/flipper"));
	}
}

static void paths(void)
{
	char d[64] = "/home/flipper/zeta";

	gm_dirup(d);
	CHECK(!strcmp(d, "/home/flipper"));
	gm_dirup(d);
	gm_dirup(d);
	CHECK(!strcmp(d, "/"));
	gm_dirup(d);
	CHECK(!strcmp(d, "/"));
	strcpy(d, "/a/b/");
	gm_dirup(d);
	CHECK(!strcmp(d, "/a"));
	strcpy(d, "/a");
	CHECK(gm_dirjoin(d, sizeof d, "b") == 0 && !strcmp(d, "/a/b"));
	strcpy(d, "/");
	CHECK(gm_dirjoin(d, sizeof d, "b") == 0 && !strcmp(d, "/b"));
	strcpy(d, "/abcdef");
	CHECK(gm_dirjoin(d, 10, "xyz") == -1 && !strcmp(d, "/abcdef"));
}

static void keep(void)
{
	char d[64];
	char f[] = "/tmp/gmdirXXXXXX";
	int fd = mkstemp(f);

	close(fd);
	world();
	CHECK(gm_dirsave(f, "/home/flipper/zeta") == 0);
	CHECK(gm_dirload(f, d, sizeof d, "/home/flipper") == 1 && !strcmp(d, "/home/flipper/zeta"));
	CHECK(gm_dirsave(f, "/gone") == 0);
	CHECK(gm_dirload(f, d, sizeof d, "/home/flipper") == 0 && !strcmp(d, "/home/flipper"));
	CHECK(gm_dirsave(f, "/home/flipper/secret") == 0);
	CHECK(gm_dirload(f, d, sizeof d, NULL) == -1);
	unlink(f);
	CHECK(gm_dirload(f, d, sizeof d, "/home") == 0);
}

int main(void)
{
	run(16);
	run(64);
	paths();
	keep();
	picker();
	if (fails) { printf("%d failed\n", fails); return 1; }
	printf("gmdir: all tests passed\n");
	return 0;
}
