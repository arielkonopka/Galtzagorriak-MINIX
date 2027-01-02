/* SPDX-License-Identifier: GPL-3.0-or-later
 * updask - the question about a new system update (#627, spec S RS.8).
 *
 * Looks in /home/flipper for a file *.update, has `gzupdate check` look at
 * it and, when it is good, asks on the screen:
 *
 *	System update
 *	0.1.4 -> 0.1.5
 *	first lines of the notes
 *	OK:install  Back:later
 *
 * OK restarts the Flipper (.update-go marks the file); the next start's
 * updask runs `gzupdate apply -y FILE` in fresh memory, without asking
 * again (it stages the file and restarts; atea installs it).  At that start
 * the launcher finds .update-go and becomes `updask -g` before it draws or
 * allocates anything: the screen says at once what goes on, and no app can
 * be started that takes the memory away.  Without an update to install, or
 * when it failed, updask -g becomes the launcher again.  When memory
 * is too short even to check the file, the question is a plain one.  Back is
 * "later": the file's size and time go to /home/flipper/.update-later and it is not asked about again; a new copy
 * of the file (another size or time) is.  A file that is refused (bad
 * signature, older, another board) is shown once, with the reason.
 *
 * updask -b ADDRESS WHY asks another question the same way: may this
 * Bluetooth host have the keyboard (blehid, #733; WHY is hostask.h's)?
 * Right, then OK allows it (askhost.h: it comes over the locked screen too).
 * The light stays on meanwhile, with a short buzz if the settings let it;
 * a question nobody answered leaves a notification.  It exits 10 for yes, 1
 * for Back, SIGTERM or 25 s without an answer, 2 if it cannot show.
 *
 * Started by the launcher (above), and by devd at boot and when the PC lets
 * go of MTP, as root; it takes the screen as alert does (FGIOCPREEMPT) and gives it back.
 * No file: it exits at once, silent.  RAM: the frame buffer and a few
 * hundred bytes; the only write is the 24 byte "later" mark.
 */
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <minix/fg.h>
#include <minix/gzversion.h>
#include "gui.h"
#include "cardlog.h"
#include "askhost.h"

#define DIR_	"/home/flipper"
#define LATER	DIR_ "/.update-later"
#define LINES	6
#define LW	34

static char path[96];
static char key[32];
static char line[LINES][LW + 1];
static int nline;

/* The first FILE.update of the folder (not hidden), its path in `path`. */
static int find(void)
{
	DIR *d;
	struct dirent *e;
	struct stat st;
	int n, found = 0;

	if (!(d = opendir(DIR_))) return 0;
	while ((e = readdir(d)) != NULL) {
		n = (int) strlen(e->d_name);
		if (e->d_name[0] == '.' || n < 8 || n > 60
		    || strcmp(e->d_name + n - 7, ".update") != 0)
			continue;
		sprintf(path, DIR_ "/%s", e->d_name);
		if (stat(path, &st) < 0 || !S_ISREG(st.st_mode)) continue;
		found = 1;
		break;
	}
	closedir(d);
	return found;
}

/* The file the running system came from: its size and its signed first
 * sector, which holds the hashes of all the rest, are those of gzupdate's
 * copy.  It needs no memory; check() found none at the first start of a new
 * system, and the installed file was offered again (device, 2026-12-29).
 * 1: it is, and it may go; 2: gzupdate holds it, but the new system has not
 * started yet or gzupdate commit has not said yes to it; 0: another file. */
#define CUR	"/usr/.gzupdate/cur.update"
#define TRIAL	"/usr/.gzupdate/trial"

static int ours(void)
{
	char a[2][512];
	long size[2];
	unsigned int epoch;
	int i, fd, n;

	for (i = 0; i < 2; i++) {
		if ((fd = open(i ? CUR : path, O_RDONLY)) < 0) return 0;
		n = read(fd, a[i], sizeof a[i]);
		size[i] = (long) lseek(fd, (off_t) 0, SEEK_END);
		close(fd);
		if (n != sizeof a[i]) return 0;
	}
	if (size[0] != size[1] || memcmp(a[0], a[1], sizeof a[0]) != 0) return 0;
	if (access(TRIAL, F_OK) == 0) return 2;
	memcpy(&epoch, a[0] + 40, 4);		/* little endian, gzsig/gzu.c */
	return epoch == GZ_EPOCH;		/* a cut apply: not installed */
}

static int mykey(void)
{
	struct stat st;

	if (stat(path, &st) < 0) return -1;
	/* a change mark only: a wrapped time still differs from the last */
	sprintf(key, "%ld %ld\n", (long) st.st_size, (long) st.st_mtime); /* timecheck: ok */
	return 0;
}

/* .update-later: the file's key line, then the second it was put off
 * ("later": asked again after a day) or 0 (refused, or the install
 * failed: not asked again for this file). */
#define DAY	86400L

/* The file of the system that runs: out of the user's folder, into the copy
 * that homekeep restore reads after a card rewrite, for the packages (#627).
 * Without that folder (or not root) it just goes. */
#define KEPT	"/home/root/.keep/system.update"

static void put_away(const char *f)
{
	if (rename(f, KEPT) < 0) unlink(f);
}

static int was_asked(void)
{
	char b[64];
	int fd, n, kl = (int) strlen(key);
	time_t when;

	if ((fd = open(LATER, O_RDONLY)) < 0) return 0;
	n = read(fd, b, sizeof b - 1);
	close(fd);
	if (n <= kl) return 0;
	b[n] = 0;
	if (strncmp(b, key, kl) != 0) return 0;
	when = (time_t) atol(b + kl);
	return when == 0 || time((time_t *) 0) - when < DAY;
}

static void remember(int again)
{
	int fd;
	char t[16];

	if ((fd = open(LATER, O_WRONLY | O_CREAT | O_TRUNC, 0600)) >= 0) {
		(void) write(fd, key, strlen(key));
		sprintf(t, "%ld\n", again ? (long) time((time_t *) 0) : 0L); /* timecheck: ok */
		(void) write(fd, t, strlen(t));
		close(fd);
	}
}

/* `gzupdate check FILE`: its lines into line[]; 0 good, 1 refused, 2 it
 * could not run (no pipe, no fork, no hole for gzupdate: exec fails, 127).
 * A 2 is not the file's fault and is not remembered: a refusal mark made
 * then hid a good update for good (2026-12-13, device: free 85 KB, the
 * largest hole 32 KB, "no memory to start it"). */
static int check(void)
{
	int p[2], st = 1, n, i;
	char b[256], *s, *e;
	pid_t pid;

	if (pipe(p) < 0) return 2;
	if ((pid = fork()) == 0) {
		close(p[0]);
		dup2(p[1], 1);
		close(p[1]);
		execl("/bin/gzupdate", "gzupdate", "check", path, (char *) 0);
		_exit(127);
	}
	close(p[1]);
	if (pid < 0) { close(p[0]); return 2; }
	/* All of it, to the end: the first 255 bytes are kept, the rest goes.
	 * Closing the pipe early killed gzupdate with SIGPIPE when the notes
	 * were long, and a good file was shown as refused (#630, device). */
	for (n = 0; ; ) {
		char junk[64];

		if (n < (int) sizeof b - 1) i = read(p[0], b + n, sizeof b - 1 - n);
		else i = read(p[0], junk, sizeof junk);
		if (i <= 0) break;
		if (n < (int) sizeof b - 1) n += i;
	}
	b[n] = 0;
	close(p[0]);
	if (waitpid(pid, &st, 0) != pid || WIFSIGNALED(st)
	    || (WIFEXITED(st) && WEXITSTATUS(st) == 127))
		return 2;
	for (s = b, nline = 0; *s && nline < LINES; s = e + 1) {
		e = strchr(s, '\n');
		if (e) *e = 0;
		while (*s == ' ') s++;
		if (*s && strncmp(s, "OK install", 10) != 0) {
			strncpy(line[nline], s, LW);
			line[nline++][LW] = 0;
		}
		if (!e) break;
	}
	return st != 0;
}

static void show(const char *title, const char *hint, int from)
{
	int i;

	gui_clear();
	gui_title(title);
	for (i = from; i < nline; i++)
		gui_text(2, 10 + (i - from) * 8, line[i], 0);
	gui_text(0, GUI_H - 6, hint, 1);
	gui_flush();
}

/* While the question holds the screen (take()) no alert can show: after this
 * many seconds without an answer it lets go.  alert.c's WAIT_S is longer. */
#define ASK_S	120

static int held;		/* the screen is taken from somebody */

/* KEY_OK, KEY_BACK, or 0: nobody answered (only when held). */
static int ask(const char *title, const char *hint, int from)
{
	struct gui_in in;
	time_t t0 = time((time_t *) 0);
	int k;

	memset(&in, 0, sizeof in);
	show(title, hint, from);
	/* OK too as a click, on its release: OK is the chip's BOOT0 pin, and
	 * a restart while it is held starts ST's ROM loader (DFU, a dark
	 * screen; seen on the device 2026-12-13) */
	do {
		k = gui_input(&in, KEY_BACK | KEY_OK, held ? 1000 : -1) & ~KEY_LONG;
		if (k == KEY_OK || k == KEY_BACK) return k;
	} while (!held || time((time_t *) 0) - t0 < ASK_S);
	return 0;
}

/* The screen from the start until the new system is there: the words of the
 * DFU screen (hal/flipper/board.c dfu_splash) and of atea's, and what goes
 * on now (at most 30 letters). */
static void installing(const char *what)
{
	char now[31];

	strncpy(now, what, sizeof now - 1);
	now[sizeof now - 1] = 0;
	gui_clear();
	gui_text_big(16, 10, "Galtzagorria", 2);
	gui_text_big(20, 26, "updating...", 2);
	gui_center(46, now, 0);
	gui_center(56, "It restarts by itself", 0);
	gui_flush();
}

/* A screen of up to three lines and OK (the -f row of Settings > System). */
static void say3(const char *title, const char *a, const char *b)
{
	nline = 0;
	strcpy(line[nline++], a);
	if (b) strcpy(line[nline++], b);
	if (gui_open() == 0) {
		(void) ask(title, "OK", 0);
		gui_close();
	}
}

/* A notification on the launcher's NOTES page: a "later" is not lost. */
static void notify(const char *name, const char *text)
{
	pid_t pid;

	if ((pid = fork()) == 0) {
		execl("/bin/guimod", "guimod", "notify", name, text,
		      (char *) 0);
		_exit(127);
	}
	if (pid > 0) (void) waitpid(pid, (int *) 0, 0);
}

/* .update-go: the key of the file the user said OK to.  The install runs
 * at the next start, in fresh memory (the user's design, 2026-12-13: after
 * a long uptime MM's holes were too small to start gzupdate; a restart is
 * instant).  Read once and removed, so a failure never restarts again. */
#define GO	DIR_ "/.update-go"

static int going(void)
{
	char b[40];
	struct stat st;
	int fd, n;

	/* only what restart_to_install() wrote: root's, a plain file */
	if ((fd = open(GO, O_RDONLY | O_NONBLOCK)) < 0) return 0;
	unlink(GO);
	n = fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && st.st_uid == 0
		? read(fd, b, sizeof b - 1) : 0;
	close(fd);
	if (n <= 0) return 0;
	b[n] = 0;
	return strcmp(b, key) == 0;
}

/* One install at a time: the one that installs holds an fcntl lock, which
 * goes with the process, and devd's updask, five seconds later, asks nothing.
 * 0: another one installs. */
#define BUSY	DIR_ "/.update-busy"

static int alone(int hold)
{
	struct flock l;
	int fd, r;

	if ((fd = open(BUSY, O_RDWR | O_CREAT, 0600)) < 0) return 1;
	memset(&l, 0, sizeof l);
	l.l_type = F_WRLCK;
	l.l_whence = SEEK_SET;
	r = fcntl(fd, F_SETLK, &l) == 0;
	if (!r || !hold) close(fd);
	return r;
}

static void restart_to_install(void)
{
	int fd;

	unlink(GO);			/* never somebody's file: going() */
	if ((fd = open(GO, O_WRONLY | O_CREAT | O_EXCL, 0600)) >= 0) {
		(void) write(fd, key, strlen(key));
		close(fd);
	}
	installing("Restarting");
	/* OK is up (ask() took it on its release); its line has an RC
	 * filter: let it settle before the reset samples BOOT0 */
	(void) poll((struct pollfd *) 0, 0, 500);
	cardlog("updask", "OK pressed: restarting to install the update");
	sync();
	reboot(RBT_REBOOT);
}

/* gzupdate apply -y FILE (it stages the file and restarts; atea installs
 * it), each line it prints on the screen; a failure is shown and marked. */
static void install(void)
{
	int st = 1, pp[2];
	pid_t pid;

	cardlog("updask", "installing the update, then restarting");
	installing("Preparing the update");
	if (pipe(pp) < 0) pp[0] = pp[1] = -1;
	if ((pid = fork()) == 0) {
		if (pp[0] >= 0) {
			close(pp[0]);
			dup2(pp[1], 1);
			close(pp[1]);
		}
		execl("/bin/gzupdate", "gzupdate", "apply", "-y", path,
		      (char *) 0);
		_exit(127);
	}
	if (pp[1] >= 0) close(pp[1]);
	/* each line gzupdate prints ("gzupdate: Copying 40%") is the
	 * screen's text; read to the end (SIGPIPE) */
	if (pp[0] >= 0) {
		char ch, ln[LW + 11];		/* with "gzupdate: " */
		int ll = 0;

		while (read(pp[0], &ch, 1) == 1) {
			if (ch != '\n') {
				if (ll < (int) sizeof ln - 1) ln[ll++] = ch;
				continue;
			}
			ln[ll] = 0;
			ll = 0;
			installing(strncmp(ln, "gzupdate: ", 10) == 0
			       ? ln + 10 : ln);
		}
		close(pp[0]);
	}
	if (pid > 0) (void) waitpid(pid, &st, 0);
	/* 3: one typed on the console runs already (#715), and restarts */
	if (WIFEXITED(st) && WEXITSTATUS(st) == 3) return;
	if (st == 0) return;
	if (pid < 0 || (WIFEXITED(st) && WEXITSTATUS(st) == 127))
		st = 2;			/* it never ran: no memory */
	else {
		/* the file was not checked again before (apply does it): why? */
		installing("Not installed: looking why");
		st = check();
		if (st == 1 && strstr(line[0], "already installed")) {
			put_away(path);
			return;
		}
		if (st != 2) remember(0);
	}
	if (st == 1) {
		(void) ask("Update refused", "OK", 0);
		return;
	}
	nline = 0;
	if (st == 2) {			/* asked again at the next start */
		strcpy(line[nline++], "Not enough memory to");
		strcpy(line[nline++], "install, even after");
		strcpy(line[nline++], "a restart.");
	} else {
		strcpy(line[nline++], "The update failed.");
		strcpy(line[nline++], "gzupdate apply has");
		strcpy(line[nline++], "the reason.");
	}
	(void) ask("System update", "OK", 0);
}

/* The screen from whoever has it, its picture into `under` (*saved: 1 when
 * there is one); the descriptor, -1: an alert shows. */
static int take(unsigned char *under, int *saved)
{
	int fg;

	*saved = 0;
	if ((fg = open("/dev/lcd", O_RDWR)) < 0) return -1;
	if (ioctl(fg, FGIOCPREEMPT, (void *) 0) < 0) {
		close(fg);
		return -1;
	}
	*saved = read(fg, (char *) under, 1024) == 1024;
	return fg;
}

static void give(int fg, unsigned char *under, int saved)
{
	if (saved) {
		lseek(fg, 0L, SEEK_SET);
		(void) write(fg, (char *) under, 1024);
	}
	(void) ioctl(fg, FGIOCRELEASE, (void *) 0);
	close(fg);
}

/* ---- updask -b ---- */

#define HOST_S	25

static int h_fg, h_saved, h_bl = -1;	/* for host_end(), SIGTERM's too */
static unsigned char *h_under;
static unsigned char h_light[4];	/* level, timeout (2), forced mode */

/* The backlight's settings, to light the screen with them (as alert.c). */
static void light_open(void)
{
	unsigned char b[4];

	if ((h_bl = open("/dev/backlight", O_RDWR)) < 0) return;
	if (read(h_bl, (char *) b, 4) != 4) {
		close(h_bl);
		h_bl = -1;
		return;
	}
	h_light[0] = b[2] ? b[2] : 255;		/* hal.h HAL_BL_* */
	h_light[1] = b[0];
	h_light[2] = b[1] & 0x3F;
	h_light[3] = b[1] >> 6;
}

/* On, also when it is forced off (R6.10), its idle timeout from now; this
 * wakes an LCD that sleeps as well. */
static void light(void)
{
	unsigned char b[4];

	if (h_bl < 0) return;
	memcpy(b, h_light, 4);
	if (b[3] == 1) b[3] = 0;
	(void) write(h_bl, (char *) b, 4);
}

/* The picture, the screen and the light as they were. */
static void host_end(void)
{
	(void) signal(SIGTERM, SIG_IGN);	/* once */
	if (h_bl >= 0 && h_light[3] == 1)
		(void) write(h_bl, (char *) h_light, 4);
	give(h_fg, h_under, h_saved);
}

/* The host went (blehid), or Back was held (the kernel). */
static void host_term(int sig)
{
	(void) sig;
	host_end();
	_exit(1);
}

/* The settings that can keep the vibration off: the notification policy
 * (/etc/notify.conf, then the user's own), and Settings > Sound. */
static int buzz_ok(void)
{
	static const char *const f[3] = { "/etc/notify.conf",
		"/home/flipper/.config/notify", "/etc/flipper/sound.conf" };
	char b[512];
	time_t now = time((time_t *) 0);
	struct tm *tm = localtime(&now);
	int i, fd, n, st = 0, no = 0;

	for (i = 0; i < 3; i++) {
		if (i == 2) { no = st; st = 0; }
		if ((fd = open(f[i], O_RDONLY)) < 0) continue;
		n = read(fd, b, sizeof b - 1);
		close(fd);
		b[n > 0 ? n : 0] = 0;
		st = ah_quiet(b, tm->tm_hour * 60 + tm->tm_min, st);
	}
	return (no | st) == 0;
}

/* A key of the first second is not an answer: it was meant for the app
 * that had the screen. */
static int ask_host(const char *addr, int why)
{
	unsigned char under[1024];
	struct gui_in in;
	time_t t0;
	int fd, k, step = 0, was, a = 0;

	if ((h_fg = take(under, &h_saved)) < 0) return 2;
	h_under = under;
	light_open();
	(void) signal(SIGTERM, host_term);
	if (gui_open() != 0) {
		host_end();
		return 2;
	}
	strcpy(line[0], why == '2' ? "A paired device pairs again:"
		: why == '3' ? "A device without pairing:" : "A new device has paired:");
	strncpy(line[1], addr, LW);
	strcpy(line[2], "");
	strcpy(line[3], "May it be typed to from here?");
	nline = 4;
	show("Bluetooth", AH_HINT0, 0);
	light();
	if (buzz_ok() && (fd = open("/dev/vibro", O_WRONLY)) >= 0) {
		(void) write(fd, "200", 3);	/* ms */
		close(fd);
	}
	(void) poll((struct pollfd *) 0, 0, 1000);
	memset(&in, 0, sizeof in);
	while (gui_input(&in, AH_KEYS, 50) != 0) ;
	t0 = time((time_t *) 0);
	do {
		light();
		k = gui_input(&in, AH_KEYS, 1000) & ~KEY_LONG;
		was = step;
		a = ah_key(&step, k);
		if (a == 0 && step != was)
			show("Bluetooth", step ? AH_HINT1 : AH_HINT0, 0);
	} while (a == 0 && time((time_t *) 0) - t0 < HOST_S);
	gui_close();
	host_end();
	if (a == 0) notify("Bluetooth", "New device refused: no answer");
	return a > 0 ? 10 : 1;
}

/* updask: at start and when MTP ends it asks over whatever is on the
 * screen; updask -f is the "Update" row of Settings > System: the
 * foreground app, asks now whatever "later" said, and says when there is
 * no file or it is installed already.  OK restarts first; the install
 * itself is the next start's updask (.update-go), without a question.
 * updask -g (boot) is that one: it is in the launcher's place, and like the
 * launcher it does not become the foreground app, or a long Back would kill
 * it (flipdev.c fg_hold) and leave the Flipper without a launcher.  Any other
 * question is devd's updask's, five seconds later. */
static int update(int force, int boot)
{
	int fg = -1, r, go;
	unsigned char under[1024];
	int saved = 0;

	if (!find() || mykey() < 0) {
		if (force) say3("System update", "No update file.",
				"Copy a .update file to the SD card");
		return 0;
	}
	go = going();
	if (boot && !go) return 0;
	if (!alone(go)) return 0;
	r = ours();
	if (r == 2 && !force) return 0;	/* the next start removes it */
	if (r != 1 && !go) {
		if (!force && was_asked()) return 0;
		r = check();
		if (r == 1 && !strstr(line[0], "already installed")) r = 3;
	}
	if (r == 1) {
		put_away(path);		/* the update came: the file goes (#627) */
		if (force) say3("System update", "Up to date.", NULL);
		return 0;
	}
	if (r == 2) {			/* gzupdate could not run: no memory */
		nline = 0;
		/* it is read after the restart */
		strcpy(line[nline++], "An update file is here.");
		strcpy(line[nline++], "Memory is short to read");
		strcpy(line[nline++], "it now: OK restarts and");
		strcpy(line[nline++], "installs it.");
	}
	if (!force && !boot) {
		if ((fg = take(under, &saved)) < 0)
			return 1;	/* an alert shows: the next boot asks */
		held = 1;
	}
	if (gui_open() == 0) {
		if (go) {
			install();	/* the user said OK before the restart */
		} else if (r == 3) {
			/* "gzupdate: why": one line, shown once */
			remember(0);
			if (ask("Update refused", "OK", 0) == 0)
				notify("update", "Update refused: gzupdate check says why");
		} else if (ask("System update", "OK:install  Back:later",
			       r == 2 ? 0 : 1) == KEY_OK) {
			restart_to_install();
		} else if (!force) {
			remember(1);	/* later: asked again after a day */
			notify("update", "Update ready: Settings > System > Update");
		}
		gui_close();
	}
	if (fg >= 0) give(fg, under, saved);
	return 0;
}

int main(int argc, char **argv)
{
	int i, r, boot = argc > 1 && strcmp(argv[1], "-g") == 0;

	if (argc == 4 && strcmp(argv[1], "-b") == 0)
		return ask_host(argv[2], argv[3][0]);
	r = geteuid() != 0 ? 0 : update(argc > 1 && strcmp(argv[1], "-f") == 0, boot);
	if (!boot) return r;
	/* the launcher made room for it; with arguments it does not look for
	 * .update-go again.  No memory for it: some program of the start still
	 * runs, so again until there is. */
	for (i = 3; i < 20; i++) (void) close(i);	/* OPEN_MAX */
	for (;;) {
		execl("/bin/launcher", "launcher", "-g", "", (char *) 0);
		(void) poll((struct pollfd *) 0, 0, 1000);
	}
}
