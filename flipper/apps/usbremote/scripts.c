/* SPDX-License-Identifier: GPL-3.0-or-later
 * scripts.c - Teklatua's Scripts page (spec R11.3.4): DuckyScript files,
 * the Bad USB window app of before, now part of Teklatua.
 *
 *	Script	the shared picker of libgm (#608: any folder this app may
 *		read, the .txt files; it starts in /home/flipper/badusb),
 *		then a confirm window: the script, the layout, "Run?";
 *		nothing runs without it
 *	run	a text window: the state (waiting for the host, running,
 *		press OK, done, error at line N, stopped) and "Line n / total"
 *
 * The script runs in the badusb command (package badusb), a child with
 * its progress records (badusb -p) on a pipe; the app sleeps in poll()
 * on that pipe and on its events (0 wakeups while nothing happens).  Back
 * on the run window sends the child SIGTERM: it lets every key go and
 * ends within 100 ms.  OK on "Continue" answers a
 * WAIT_FOR_BUTTON_PRESS (a line on the child's stdin).
 *
 * The keyboard layout, for every page of Teklatua, and the default delay
 * are kept in /etc/flipper/badusb.conf (the file of the Bad USB app of
 * before), written only when the user changes one (K.7).
 */
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/times.h>
#include <sys/wait.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "gm.h"
#include "libhid.h"
#include "scripts.h"

#define SDIR	"/home/flipper/badusb"		/* /ext/badusb */
#define LDIR1	"/usr/share/hid/layouts"
#define LDIR2	SDIR "/assets/layouts"
#define CONF	"/etc/flipper/badusb.conf"
#define BADUSB	"/usr/bin/badusb"
#define NAMEMAX	60				/* V3 entries (spec O.4) */
#define GM_EVSIZE 128				/* main's event buffer */
#define SHOW_MS	250				/* "Line n" at most this often */
#define TERM_MS	500				/* SIGTERM -> SIGKILL */
#define PATHMAX	128				/* a script's or layout's path */

enum { S_HOST, S_RUN, S_WAIT, S_DONE, S_ERROR, S_STOP };

static struct {
	char script[PATHMAX];		/* the chosen one: its path */
	char layout[PATHMAX];		/* settings: "" = en-US; a name or a path */
	char *ev;			/* main's event buffer, for the picker */
	short delay;
	/* the run */
	pid_t pid;			/* 0: none */
	int pfd, ifd;			/* its progress (read), its stdin */
	char st;			/* S_* */
	char dirty;			/* the run window is out of date */
	int line, total, skipped;
	char msg[48];			/* the error */
	clock_t shown;			/* ticks: the run window last sent */
	char pb[64];			/* progress bytes, a line not ended */
	int pn;
} a;

static void run_end(void);

static void conf_read(void);

static long ticks(void)
{
	struct tms t;

	return (long) times(&t);
}

static char *num(char *t, long v)		/* t[12] */
{
	char *p = t + 11;
	unsigned long u = (unsigned long) (v < 0 ? -v : v);

	*p = 0;
	do *--p = (char) ('0' + u % 10); while ((u /= 10) > 0);
	if (v < 0) *--p = '-';
	return p;
}

/* ---- settings ---- */

void sc_init(char *ev)
{
	a.ev = ev;
	conf_read();
}

static void conf_read(void)
{
	char b[PATHMAX + 32], *l, *nl, *v;
	int fd, n;

	a.layout[0] = 0;
	a.delay = 0;
	if ((fd = open(CONF, O_RDONLY)) < 0) return;
	n = (int) read(fd, b, sizeof b - 1);
	close(fd);
	if (n <= 0) return;
	b[n] = 0;
	for (l = b; *l != 0; l = nl) {
		if ((nl = strchr(l, '\n')) != NULL) *nl++ = 0;
		else nl = l + strlen(l);
		if ((v = strchr(l, ':')) == NULL) continue;
		*v++ = 0;
		while (*v == ' ') v++;
		if (strcmp(l, "Layout") == 0 && strlen(v) < sizeof a.layout
		    && (strchr(v, '/') == NULL || v[0] == '/'))
			strcpy(a.layout, v);
		else if (strcmp(l, "Delay") == 0) {
			n = atoi(v);
			if (n >= 0 && n <= SC_MAXDELAY) a.delay = (short) n;
		}
	}
}

/* Only on a change (K.7). */
static void conf_write(void)
{
	char b[PATHMAX + 32], t[12];
	int fd, n;

	strcpy(b, "Layout: ");
	strcat(b, a.layout[0] ? a.layout : HID_KL_US);
	strcat(b, "\nDelay: ");
	strcat(b, num(t, a.delay));
	strcat(b, "\n");
	n = (int) strlen(b);
	if ((fd = open(CONF, O_WRONLY | O_CREAT | O_TRUNC, 0644)) < 0) return;
	(void) write(fd, b, (unsigned) n);
	(void) close(fd);
}

/* ---- settings the page and the keyboard share ---- */

static const char *base(const char *p)
{
	const char *s = strrchr(p, '/');

	return s ? s + 1 : p;
}

const char *sc_layout(void)
{
	return a.layout[0] ? a.layout : HID_KL_US;
}

const char *sc_layout_name(void)
{
	return base(sc_layout());
}

void sc_layout_us(void)
{
	if (a.layout[0]) {
		a.layout[0] = 0;
		conf_write();
	}
}

int sc_delay(void)
{
	return a.delay;
}

void sc_set_delay(int ms)
{
	if (ms >= 0 && ms <= SC_MAXDELAY && ms != a.delay) {
		a.delay = (short) ms;
		conf_write();
	}
}

/* The script's name without its folder and ".txt" into nm (NAMEMAX + 1). */
static void script_name(char *nm)
{
	size_t l;

	strncpy(nm, base(a.script), NAMEMAX);
	nm[NAMEMAX] = 0;
	l = strlen(nm);
	if (l > 4 && strcmp(nm + l - 4, ".txt") == 0) nm[l - 4] = 0;
}

#define KEEP	SDIR "/.lastdir"	/* the folder of the last Saved file */

/* The folder of the file f (a chosen Saved file) into KEEP, so that the
 * next Saved starts there, also after the app ends; written only when it
 * changed. */
static void keep_dir(const char *f)
{
	char d[PATHMAX], k[PATHMAX], *s;

	if (strlen(f) >= sizeof d) return;
	strcpy(d, f);
	if ((s = strrchr(d, '/')) == NULL) return;
	if (s != d) *s = 0;
	else s[1] = 0;
	if (gm_dirload(KEEP, k, sizeof k, NULL) != 1 || strcmp(k, d) != 0)
		(void) gm_dirsave(KEEP, d);
}

int sc_ready(void)
{
	return access(BADUSB, X_OK) == 0;
}

/* Choose a script with the picker: the folder of the last one, else the
 * one kept in SDIR/.lastdir, else SDIR. */
int sc_pick(void)
{
	char p[PATHMAX], *s;
	int r;

	mkdir("/home/flipper", 0755);
	mkdir(SDIR, 0755);
	if (gm_dirload(KEEP, p, sizeof p, SDIR) < 0) strcpy(p, SDIR);
	if (a.script[0] && (s = strrchr(a.script, '/')) != NULL && s != a.script) {
		strcpy(p, a.script);
		p[s - a.script] = 0;
	}
	r = gm_pick(a.ev, GM_EVSIZE, p, sizeof p, "Scripts", ".txt", GM_PICK_FILE);
	if (r <= 0) return r;
	strcpy(a.script, p);
	keep_dir(p);
	return 1;
}

/* Choose a layout (.kl) with the picker.  One in a standard folder keeps
 * just its name, any other its whole path. */
int sc_layout_pick(void)
{
	char p[PATHMAX], *s;
	int r;

	strcpy(p, LDIR1);
	r = gm_pick(a.ev, GM_EVSIZE, p, sizeof p, "Layout", ".kl", GM_PICK_FILE);
	if (r == 1) {
		s = strrchr(p, '/');
		*s++ = 0;
		if (strcmp(p, LDIR1) == 0 || strcmp(p, LDIR2) == 0) {
			if (strlen(s) - 3 <= HID_KL_NAME) {
				s[strlen(s) - 3] = 0;
				strcpy(a.layout, strcmp(s, HID_KL_US) == 0 ? "" : s);
				conf_write();
			}
		} else {
			s[-1] = '/';
			strcpy(a.layout, p);
			conf_write();
		}
	}
	return r;
}

void sc_confirm(int ble)
{
	char l[40], nm[NAMEMAX + 1];

	script_name(nm);
	gm_win("conf", "confirm", "Script", 0, 0);
	gm_line(nm);
	strcpy(l, "Layout: ");
	strncat(l, sc_layout_name(), sizeof l - 9);
	gm_line(l);
	gm_line(ble ? "Over Bluetooth." : "Connect the USB cable");
	gm_line(ble ? "Run?" : "to the target. Run?");
	gm_show();
}

void sc_run_window(void)
{
	static const char state[][21] = { "Waiting for the host",
		"Running", "Press OK to go on", "Done", "Error", "Stopped" };
	char l[48], t[12], nm[NAMEMAX + 1];

	script_name(nm);
	gm_win("run", "text", "Script", 0, 0);
	gm_line(nm);
	if (a.st == S_ERROR && a.line > 0) {
		strcpy(l, "Error at line ");
		strcat(l, num(t, a.line));
		gm_line(l);
	} else
		gm_line(state[(int) a.st]);
	if (a.st == S_ERROR) gm_line(a.msg);
	else if (a.st == S_DONE && a.skipped > 0) {
		strcpy(l, num(t, a.skipped));
		strcat(l, " characters left out");
		gm_line(l);
	}
	if (a.line > 0 && a.st != S_ERROR) {
		strcpy(l, "Line ");
		strcat(l, num(t, a.line));
		strcat(l, " / ");
		strcat(l, num(t, a.total));
		gm_line(l);
	}
	if (a.st == S_WAIT) gm_action("go", "Continue");
	gm_show();
	a.dirty = 0;
	a.shown = (clock_t) ticks();
}

void sc_run_start(void)
{
	char dd[12], *dp;
	int p[2], in[2], fd;

	dp = num(dd, a.delay);
	a.st = S_HOST;
	a.line = a.total = a.skipped = 0;
	a.msg[0] = 0;
	a.pn = 0;
	if (pipe(p) < 0) {
		a.st = S_ERROR;
		strcpy(a.msg, "no pipe");
		return;
	}
	if (pipe(in) < 0) {
		close(p[0]);
		close(p[1]);
		a.st = S_ERROR;
		strcpy(a.msg, "no pipe");
		return;
	}
	if ((a.pid = fork()) == 0) {
		dup2(in[0], 0);
		dup2(p[1], 1);
		/* the desktop's pipes and our files stay ours */
		for (fd = 3; fd < 20; fd++) close(fd);
		execl(BADUSB, "badusb", "-p", "-l", sc_layout(), "-d", dp, a.script, (char *) NULL);
		_exit(127);
	}
	close(p[1]);
	close(in[0]);
	if (a.pid < 0) {
		a.pid = 0;
		close(p[0]);
		close(in[1]);
		a.st = S_ERROR;
		strcpy(a.msg, "cannot start badusb");
		return;
	}
	a.pfd = p[0];
	a.ifd = in[1];
}

/* One progress record of badusb -p. */
static void record(char *l)
{
	char *sp;

	switch (l[0]) {
	case 'L':
		a.line = atoi(l + 2);
		sp = strchr(l + 2, ' ');
		if (sp != NULL) a.total = atoi(sp + 1);
		if (a.st != S_WAIT) a.st = S_RUN;
		break;
	case 'H': a.st = S_HOST; break;
	case 'W': a.st = S_WAIT; break;
	case 'R': a.st = S_RUN; break;
	case 'D':
		a.st = S_DONE;
		a.skipped = atoi(l + 2);
		break;
	case 'X': a.st = S_STOP; break;
	case 'E':
		a.st = S_ERROR;
		a.line = atoi(l + 2);
		sp = strchr(l + 2, ' ');
		strncpy(a.msg, sp != NULL ? sp + 1 : "", sizeof a.msg - 1);
		a.msg[sizeof a.msg - 1] = 0;
		break;
	default:
		return;
	}
	a.dirty = 1;
}

/* The child is gone: its status, the pipes closed. */
static void run_end(void)
{
	int status = 0;

	if (a.pid == 0) return;
	close(a.pfd);
	close(a.ifd);
	(void) waitpid(a.pid, &status, 0);
	a.pid = 0;
	if (a.st == S_HOST || a.st == S_RUN || a.st == S_WAIT) {
		if (WIFEXITED(status) && WEXITSTATUS(status) == 3)
			a.st = S_STOP;
		else {
			a.st = S_ERROR;
			strcpy(a.msg, WIFEXITED(status) && WEXITSTATUS(status)
			       == 127 ? "no " BADUSB : "badusb ended");
		}
	}
	a.dirty = 1;
}

/* What badusb wrote; at its end (EOF), run_end(). */
static void progress(void)
{
	char *nl;
	int n;

	n = (int) read(a.pfd, a.pb + a.pn, sizeof a.pb - 1 - (unsigned) a.pn);
	if (n < 0 && errno == EINTR) return;
	if (n <= 0) {
		run_end();
		return;
	}
	a.pn += n;
	a.pb[a.pn] = 0;
	while ((nl = strchr(a.pb, '\n')) != NULL) {
		*nl = 0;
		record(a.pb);
		a.pn -= (int) (nl + 1 - a.pb);
		memmove(a.pb, nl + 1, (unsigned) a.pn + 1);
	}
	if (a.pn == (int) sizeof a.pb - 1) a.pn = 0;	/* overlong: dropped */
}

/* Stop the script: SIGTERM (badusb lets every key go and ends within
 * 100 ms), SIGKILL if it is still there after TERM_MS. */
void sc_run_stop(void)
{
	struct pollfd p;
	long end;
	int left;

	a.dirty = 0;			/* its window is gone */
	if (a.pid == 0) return;
	(void) kill(a.pid, SIGTERM);
	end = ticks() + (TERM_MS * CLK_TCK + 999) / 1000;
	while (a.pid != 0) {
		left = (int) ((end - ticks()) * 1000 / CLK_TCK);
		if (left <= 0) {
			(void) kill(a.pid, SIGKILL);
			run_end();
			break;
		}
		p.fd = a.pfd;
		p.events = POLLIN;
		p.revents = 0;
		if (poll(&p, 1, left) > 0) progress();
	}
	a.dirty = 0;
}

void sc_go(void)
{
	if (a.pid != 0 && a.st == S_WAIT) {
		(void) write(a.ifd, "\n", 1);
		a.st = S_RUN;
	}
	sc_run_window();
}

int sc_active(void)
{
	return a.pid != 0 || a.dirty;
}

/* Sleep on the desktop and the script until there is an event for the
 * app (1) or only the script had news (0).  The run window is sent at
 * most every SHOW_MS while lines go by, at once when the state changes. */
int sc_wait(const char *ev)
{
	struct pollfd p[2];
	int t, wait = -1;

	if (gm_pending(ev)) return 1;
	if (a.dirty) {
		t = (int) ((ticks() - (long) a.shown) * 1000 / CLK_TCK);
		if (a.st != S_RUN || t >= SHOW_MS) sc_run_window();
		else wait = SHOW_MS - t;
	}
	if (a.pid == 0 && wait < 0) return 0;
	p[0].fd = GM_EVFD;
	p[0].events = POLLIN;
	p[0].revents = 0;
	p[1].fd = a.pid != 0 ? a.pfd : -1;
	p[1].events = POLLIN;
	p[1].revents = 0;
	if (poll(p, 2, wait) <= 0) return 0;
	if (a.pid != 0 && p[1].revents != 0) progress();
	return p[0].revents != 0;
}
