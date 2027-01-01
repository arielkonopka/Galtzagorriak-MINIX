/* make -C tests/hostask test (#733): the question on the screen, updask -b
 * (gui/updask.c with gui/askhost.h), and the update file that is installed.  The LCD, the backlight and the vibro
 * are files in a scratch directory, the keys a list. */
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static int fails;
#define CHECK(c, why) do { if (!(c)) { printf("FAIL %s\n", why); fails++; } } while (0)

static char dir[] = "/tmp/uatest.XXXXXX";
static const int *keys;			/* gui_input()'s answers, 0: a second */
static int nkeys, at, clicks_seen;
static long skew;			/* the clock of the test */
static int drains;

/* A path of the device under the scratch directory. */
static const char *here(const char *p)
{
	static char b[2][128];
	static int i;
	const char *q;

	i ^= 1;
	q = strrchr(p, '/');
	if (strcmp(q, "/cur.update") == 0) q = "/.cur";	/* hidden from find() */
	sprintf(b[i], "%s/%s", dir, q + 1);
	return b[i];
}

static int t_open(const char *p, int fl)
{
	/* the backlight is read at 0, its writes add up after it */
	return open(here(p), fl | (strcmp(p, "/dev/backlight") == 0 ? O_APPEND : 0));
}
static int t_open3(const char *p, int fl, int mode) { return open(here(p), fl, mode); }
#define PICK(a, b, c, f, ...) f
#define open(...) PICK(__VA_ARGS__, t_open3, t_open, 0)(__VA_ARGS__)

static void put(const char *p, const void *d, int n)
{
	int fd = (open)(here(p), O_WRONLY | O_CREAT | O_TRUNC, 0600);

	if (fd < 0 || write(fd, d, (size_t) n) != n) exit(3);
	close(fd);
}

static int get(const char *p, void *d, int n)
{
	int fd = (open)(here(p), O_RDONLY), r;

	if (fd < 0) return -1;
	r = (int) read(fd, d, (size_t) n);
	close(fd);
	return r;
}

static void note(const char *s)
{
	int fd = (open)(here("/x/log"), O_WRONLY | O_CREAT | O_APPEND, 0600);

	if (write(fd, s, strlen(s)) < 0) exit(3);
	close(fd);
}

static int t_ioctl(int fd, unsigned long op, void *a);
static time_t t_time(time_t *t) { (void) t; return 1766800000 + skew; }
static int t_poll(void *p, int n, int ms) { (void) p; (void) n; (void) ms; return 0; }
static int rc_apply = 127, rc_check = 127;	/* gzupdate's ends */
static const char *why = "";			/* what its check prints */
static int no_room;				/* so often no memory for the launcher */
static int t_execl(const char *p, const char *a0, const char *a1,
		   const char *a2, const char *a3, char *e)
{
	if (strcmp(a0, "launcher") == 0) {
		note(no_room > 0 ? "no room\n" : *a1 ? "launcher\n" : "launcher without arguments\n");
		if (no_room-- > 0) return -1;
		_exit(0);
	}
	if (strcmp(a0, "gzupdate") == 0) {
		note(a1); note("\n");
		if (strcmp(a1, "check") == 0 && write(1, why, strlen(why)) < 0) _exit(3);
		_exit(strcmp(a1, "apply") == 0 ? rc_apply : rc_check);
	}
	(void) p; (void) a0; (void) a1; (void) a3; (void) e;
	note("notify ");
	note(a2);
	note("\n");
	_exit(0);
}

/* the calls about an update file */
static int t_access(const char *p, int m) { return access(here(p), m); }
static int t_unlink(const char *p) { return unlink(here(p)); }
static int t_stat(const char *p, struct stat *st) { return stat(here(p), st); }
static int not_root;			/* the mark is another user's */
static int t_fstat(int fd, struct stat *st)
{
	int r = fstat(fd, st);

	st->st_uid = (uid_t) not_root;
	return r;
}

#include <dirent.h>
#include <poll.h>
#define opendir(p)	opendir(dir)
#define geteuid()	0
#define access	t_access
#define unlink	t_unlink
#define stat(p, s)	t_stat(p, s)
#define fstat(f, s)	t_fstat(f, s)
#define ioctl	t_ioctl
#define time(t)	t_time(t)
#define poll	t_poll
#define execl(p, a0, a1, ...)	t_exec_(p, a0, a1, __VA_ARGS__, 0, 0, 0)
#define t_exec_(p, a0, a1, a2, a3, e, ...) \
		t_execl(p, a0, a1, a2, a3, (char *) 0)
#define reboot(x)	((void) 0)
#define RBT_REBOOT	1
#define main	updask_main
#include "../../gui/updask.c"
#undef main
#undef opendir
#undef geteuid
#undef access
#undef unlink
#undef stat
#undef fstat
#undef ioctl
#undef open
#undef time

static int t_ioctl(int fd, unsigned long op, void *a)
{
	(void) fd; (void) a;
	note(op == FGIOCPREEMPT ? "take\n" : op == FGIOCRELEASE ? "give\n" : "?\n");
	return 0;
}

void cardlog(const char *a, const char *b) { (void) a; (void) b; }
int gui_open(void) { return 0; }
void gui_close(void) { }
void gui_clear(void) { }
void gui_title(const char *s) { (void) s; }
int gui_text_big(int x, int y, const char *s, int k) { (void) x; (void) y; (void) s; return k; }
void gui_center(int y, const char *s, int inv) { (void) y; (void) s; (void) inv; }
int gui_text(int x, int y, const char *s, int inv)
{
	(void) x; (void) y;
	CHECK(strlen(s) <= GUI_COLS, "a line fits the screen");
	if (inv) { note(s); note("\n"); }
	return 0;
}
void gui_flush(void)			/* the question over the picture */
{
	char b[1024];

	memset(b, 'Q', sizeof b);
	put("/dev/lcd", b, sizeof b);
}
int gui_input(struct gui_in *in, int clicks, int ms)
{
	int k;

	(void) in;
	clicks_seen = clicks;
	if (ms == 50) { drains++; return 0; }
	if (at >= nkeys) { skew++; return 0; }
	k = keys[at++];
	if (k < 0) raise(SIGTERM);
	if (k == 0) skew++;
	return k;
}

/* updask -b with these keys (-1: SIGTERM): its exit status; the log in out,
 * the LCD in lcd[0], the bytes written to the backlight in *nbl. */
static char out[2048], lcd[1024];
static unsigned char bl[1024];
static int nbl;

static int run(const int *k, int n, int mode)
{
	static const unsigned char st[3] = { 15, 0, 200 };
	char *av[] = { "updask", "-b", "11:22:33:44:55:66", "1", 0 };
	unsigned char b[4];
	pid_t p;
	int s, r;

	memset(lcd, 'P', sizeof lcd);		/* the app's picture */
	put("/dev/lcd", lcd, sizeof lcd);
	b[0] = st[0]; b[1] = (unsigned char) (mode << 6); b[2] = st[2]; b[3] = 0;
	put("/dev/backlight", b, 4);
	put("/dev/vibro", "", 0);
	put("/x/log", "", 0);
	keys = k;
	nkeys = n;
	at = 0;
	fflush(stdout);
	if ((p = fork()) == 0) _exit(updask_main(4, av) + (fails ? 100 : 0));
	(void) waitpid(p, &s, 0);
	r = get("/x/log", out, sizeof out - 1);
	out[r > 0 ? r : 0] = 0;
	(void) get("/dev/lcd", lcd, sizeof lcd);
	nbl = get("/dev/backlight", bl, sizeof bl) - 4;
	return WIFEXITED(s) ? WEXITSTATUS(s) : -1;
}

/* A start with an update file in the folder and gzupdate's copy: 1 when a
 * question came on the screen.  diff: the byte in which they differ, or -1.
 * execl() is not gzupdate here, so check() always finds "no memory". */
static int start(int epoch, int diff, int more, int trial, const char *arg)
{
	char *av[] = { "updask", (char *) arg, 0 };
	static const int back[] = { KEY_BACK };
	static char f[2000];
	pid_t p;
	int s, r;

	memset(f, 7, sizeof f);
	memcpy(f + 40, &epoch, 4);
	put("/x/.cur", f, 1500);
	if (diff >= 0) f[diff] ^= 1;
	put("/x/new.update", f, 1500 + more);
	(void) unlink(here("/x/trial"));
	if (trial) put("/x/trial", "1", 1);
	(void) unlink(here("/x/.update-later"));
	put("/dev/lcd", f, 1024);
	put("/x/log", "", 0);
	keys = back; nkeys = 1; at = 0;
	fflush(stdout);
	if ((p = fork()) == 0) { (void) updask_main(arg ? 2 : 1, av); _exit(fails ? 100 : 0); }
	(void) waitpid(p, &s, 0);
	CHECK(WIFEXITED(s) && WEXITSTATUS(s) == 0, "updask ends");
	r = get("/x/log", out, sizeof out - 1);
	out[r > 0 ? r : 0] = 0;
	return strstr(out, "OK:install") != NULL;
}
/* updask -g, the launcher's place at a start: with .update-go of this file
 * (go 1), of another (2) or none (0). */
static int boot(int go, int apply, int chk, const char *text)
{
	char *av[] = { "updask", "-g", 0 };
	static const int back[] = { KEY_BACK };
	static char f[2000];
	struct stat st;
	char k[64];
	pid_t p;
	int s, r;

	(void) unlink(here("/x/.cur")); (void) unlink(here("/x/trial")); (void) unlink(here("/x/.update-later"));
	put("/x/new.update", f, 1700);
	if ((stat)(here("/x/new.update"), &st) != 0) exit(3);
	sprintf(k, "%ld %ld\n", (long) st.st_size + (go == 2), (long) st.st_mtime); /* timecheck: ok */
	(void) unlink(here("/x/.update-go"));
	if (go) put("/x/.update-go", k, (int) strlen(k));
	put("/dev/lcd", f, 1024);
	put("/x/log", "", 0);
	rc_apply = apply; rc_check = chk; why = text;
	keys = back; nkeys = 1; at = 0;
	fflush(stdout);
	if ((p = fork()) == 0) { (void) updask_main(2, av); _exit(99); }
	(void) waitpid(p, &s, 0);
	rc_apply = rc_check = 127; why = "";
	r = get("/x/log", out, sizeof out - 1);
	out[r > 0 ? r : 0] = 0;
	CHECK(WIFEXITED(s) && WEXITSTATUS(s) == 0, "it ends as the launcher");
	CHECK(strstr(out, "take") == 0, "never the foreground app: a long Back would kill it");
	CHECK(r >= 9 && strcmp(out + r - 9, "launcher\n") == 0, "the launcher, with arguments");
	CHECK(access(here("/x/.update-go"), F_OK) != 0 || go == 0, "asked once");
	return strstr(out, "apply\n") != 0;
}
static int marked(void) { return access(here("/x/.update-later"), F_OK) == 0; }

static int there(void) { return access(here("/x/new.update"), F_OK) == 0; }

static int restored(void)
{
	int i;

	for (i = 0; i < 1024 && lcd[i] == 'P'; i++) ;
	return i == 1024 && strstr(out, "give\n") != 0;
}

static int buzzed(void)
{
	char v[8];

	return get("/dev/vibro", v, sizeof v) == 3;
}

int main(void)
{
	static const int yes[] = { KEY_RIGHT, KEY_OK };
	static const int yes2[] = { KEY_OK, KEY_OK, 0, KEY_RIGHT, 0, 0, KEY_OK };
	static const int no[] = { KEY_BACK }, no2[] = { KEY_RIGHT, KEY_BACK };
	static const int ok[] = { KEY_OK, KEY_OK, KEY_OK };
	static const int mixed[] = { KEY_RIGHT, KEY_UP, KEY_OK };
	static const int term[] = { 0, -1 }, term2[] = { KEY_RIGHT, -1 };
	int i, one;

#define RUN(k) run(k, (int) (sizeof k / sizeof k[0]), 0)
	if (mkdtemp(dir) == 0) return 3;
	/* the keys: Right, then OK; one key, however often, is not enough */
	CHECK(RUN(yes) == 10 && restored(), "Right, OK: allowed");
	CHECK(strstr(out, AH_HINT0 "\n" AH_HINT1 "\n") != 0, "the hints");
	CHECK(strstr(out, "notify") == 0, "an answer leaves no notification");
	CHECK(RUN(yes2) == 10, "OK first is not counted");
	CHECK(RUN(ok) == 1 && restored(), "only OK: not allowed");
	CHECK(RUN(mixed) == 1, "a key between: not allowed");
	CHECK(RUN(no) == 1 && restored(), "Back: refused");
	CHECK(strstr(out, "notify") == 0, "Back leaves no notification");
	CHECK(RUN(no2) == 1, "Right, Back: refused");
	one = 0;
	CHECK(ah_key(&one, 0) == 0 && one == 0 && ah_key(&one, KEY_RIGHT) == 0
	      && ah_key(&one, 0) == 0 && one == 1, "no key changes nothing");
	/* nobody there */
	CHECK(run(yes, 0, 0) == 1 && restored(), "25 s: refused");
	CHECK(strstr(out, "give\nnotify Bluetooth\n") != 0, "a notification");
	/* the host went, or Back is held */
	CHECK(RUN(term) == 1 && restored(), "SIGTERM: the picture is back");
	CHECK(strstr(out, "notify") == 0, "SIGTERM: no notification");
	CHECK(RUN(term2) == 1 && restored(), "SIGTERM after Right");
	/* the light: on with the level and timeout kept, again every second */
	(void) run(yes, 0, 0);
	CHECK(nbl >= 4 * HOST_S, "the light stays on");
	for (i = 0; i < nbl; i += 4)
		CHECK(bl[4 + i] == 200 && bl[5 + i] == 15 && bl[6 + i] == 0
		      && bl[7 + i] == 0, "level, timeout, mode");
	(void) run(yes, 2, 1);			/* forced off */
	CHECK(bl[7] == 0 && bl[nbl + 3] == 1, "forced off: lit, then off again");
	(void) run(term, 2, 1);
	CHECK(bl[7] == 0 && bl[nbl + 3] == 1, "the same after SIGTERM");
	(void) run(yes, 2, 2);			/* forced on */
	CHECK(bl[7] == 2 && bl[nbl + 3] == 2, "forced on stays");
	/* the vibration and the settings */
	(void) RUN(yes);
	CHECK(buzzed(), "a buzz");
	put("/etc/flipper/sound.conf", "Volume: 40\nVibro: off\n", 22);
	(void) RUN(yes);
	CHECK(!buzzed(), "Settings > Sound > Vibro off");
	put("/etc/flipper/sound.conf", "Vibro: on\n", 10);
	put("/etc/notify.conf", "# Vibro: yes\nVibro: no\n", 23);
	(void) RUN(yes);
	CHECK(!buzzed(), "notify.conf Vibro: no");
	put("/x/notify", "Vibro: yes", 10);
	(void) RUN(yes);
	CHECK(buzzed(), "the user's own file wins");
	put("/x/notify", "Dnd: 00:00-23:59\n", 17);
	put("/etc/notify.conf", "Vibro: yes\n", 11);
	(void) RUN(yes);
	CHECK(!buzzed(), "do not disturb");
	CHECK(ah_quiet("Dnd: 22:00-07:00\n", 1330, 0) == AH_DND
	      && ah_quiet("Dnd: 22:00-07:00\n", 419, 0) == AH_DND
	      && ah_quiet("Dnd: 22:00-07:00\n", 420, 0) == 0, "over midnight");
	CHECK(ah_quiet("\n\nDnd: 8:00-9:30\n", 500, 0) == AH_DND
	      && ah_quiet("Dnd: 8:00-9:30\n", 570, 0) == 0, "a short window");
	CHECK(ah_quiet("Dnd: off\nVibro: yes\n", 500, AH_DND | AH_NOVIBRO) == 0,
	      "a later file switches it back");
	CHECK(ah_quiet("", 0, AH_DND) == AH_DND, "an empty file changes nothing");
	CHECK(ah_quiet("Vibro:\tno\r\n", 0, 0) == AH_NOVIBRO, "a tab, as libapp takes it");

	CHECK(!start(GZ_EPOCH, -1, 0, 0, 0) && !there() && !*out, "the installed file goes without a word");
	CHECK(!start(GZ_EPOCH, -1, 0, 1, 0) && there() && !*out, "not before commit, and no question");
	CHECK(!start(GZ_EPOCH + 1, -1, 0, 1, 0) && there(), "staged with apply -n: no question");
	CHECK(start(GZ_EPOCH + 1, -1, 0, 0, 0) && there(), "a cut apply: the file stays, and it asks");
	CHECK(start(GZ_EPOCH + 1, 100, 0, 0, 0) && there(), "another file: it asks");
	CHECK(start(GZ_EPOCH, 511, 0, 0, 0) && there(), "one byte of the signed sector: another file");
	CHECK(start(GZ_EPOCH, -1, 1, 0, 0) && there(), "another size: another file");
	CHECK(!start(GZ_EPOCH, -1, 0, 0, "-f") && !there(), "the row in Settings: up to date");

	CHECK(!boot(0, 0, 0, "") && strcmp(out, "launcher\n") == 0, "no OK: the launcher at once, no question");
	CHECK(!boot(2, 0, 0, "") && strcmp(out, "launcher\n") == 0, "OK to another file: no install");
	CHECK(boot(1, 0, 0, "") && strstr(out, "check") == 0 && !marked(), "OK: apply, without a check before");
	CHECK(boot(1, 3, 0, "") && strstr(out, "check") == 0 && !marked(), "another install runs");
	not_root = 1;
	CHECK(!boot(1, 0, 0, "") && strcmp(out, "launcher\n") == 0, "a mark that is not root's: no install");
	not_root = 0;
	CHECK(boot(1, 1, 1, "gzupdate: bad signature\n") && marked() && there(), "refused: said once");
	CHECK(boot(1, 1, 1, "gzupdate: already installed\n") && !marked() && !there(), "installed already: the file goes");
	CHECK(boot(1, 127, 0, "") && strstr(out, "check") == 0 && !marked(), "no memory for apply: not the file's fault");
	CHECK(boot(1, 1, 0, "") && marked(), "apply failed on a good file: not again by itself");
	CHECK(boot(1, 1, 127, "") && !marked(), "no memory to look why");
	no_room = 3;
	CHECK(boot(1, 1, 0, "") && strstr(out, "no room\nno room\nno room\nlauncher\n") != 0, "no memory for the launcher: again");
	no_room = 0;
	{					/* while one installs nobody asks */
		struct flock l;
		int fd = (open)(here("/x/.update-busy"), O_RDWR | O_CREAT, 0600);

		memset(&l, 0, sizeof l);
		l.l_type = F_WRLCK;
		CHECK(fcntl(fd, F_SETLK, &l) == 0, "the lock");
		CHECK(!start(GZ_EPOCH + 1, 100, 0, 0, 0) && !*out, "one installs: no question");
		close(fd);
		CHECK(start(GZ_EPOCH + 1, 100, 0, 0, 0), "it has ended: a question");
	}
	{
		static const char *const f[] = { "/new.update", "/.cur", "/trial",
			"/.update-later", "/lcd", "/backlight",
			"/vibro", "/log", "/sound.conf", "/notify.conf",
			"/notify", "/.update-busy", "/.update-go" };

		for (i = 0; i < 13; i++) (void) unlink(here(f[i]));
	}
	(void) rmdir(dir);
	printf("updask: %d failure(s)\n", fails);
	return fails != 0;
}
