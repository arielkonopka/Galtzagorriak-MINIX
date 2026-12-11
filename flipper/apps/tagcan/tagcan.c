/* SPDX-License-Identifier: GPL-3.0-or-later
 * tagcan - the tag canary (Galtzagorriak MINIX, spec M.2, R16.5, K.8,
 * issue #507): a window app that lists the BLE trackers around you, marks
 * the ones that travel with you, helps you find one and makes a key
 * finder beep.
 *
 *	tagcan		the app (started by the launcher: "=" in /etc/apps,
 *			its pipes on fd 3 and 4)
 *
 * main:	Watch / Stop watching   scan bursts of 8 s every 65 s (about
 *					12 % of the time) while the window
 *					is open; it uses battery
 *		Scan now		one burst at once
 *		the tags		kind or name, bars, minutes around, "!"
 *					when the follower rule (follow.c: six
 *					sightings a minute or more apart over
 *					15 minutes) says it travels with you
 * tag:		Find			bars of the signal, "hot and cold"
 *		Beep 3 s		the Immediate Alert (1802/2A06) of a
 *					cheap "iTAG" finder; the other kinds
 *					say that we cannot (see the manual)
 *
 * It never opens /dev/ble itself: the radio is the `ble` command, started
 * here with a pipe (`ble scan 8`: HCI events, parsed by blescan and
 * tagwatch) or for `ble beep ADDR 3`; one at a time.  The app runs as the
 * user tagcan, group ble, the only group besides root that may open
 * /dev/ble.  Nothing is written to a file: 0 flash writes, the table is
 * RAM and gone when the app ends; no address leaves the Flipper.
 *
 * No stdio, no malloc, no signal handler (libgm ignores SIGPIPE).
 */
#include <sys/types.h>
#include <sys/times.h>
#include <sys/wait.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "gm.h"
#include "tagwatch.h"

#define BURST_S		8	/* the scan, seconds */
#define PERIOD_MS	65000UL	/* from one burst's start to the next */
#define FIND_S		3	/* a burst while finding */
#ifndef BEEP_MS			/* the host test (tests/tagcan) sets both */
#define BEEP_MS		30000UL	/* a beep child longer than this is ended
				 * (ble beep itself gives up within ~25 s) */
#endif
#ifndef BLE_PATH
#define BLE_PATH	"/bin/ble"
#endif

#define W_NONE		0	/* what the radio child does */
#define W_SCAN		1
#define W_FIND		2
#define W_BEEP		3

#define WIN_MAIN	0
#define WIN_TAG		1
#define WIN_FIND	2

static struct tw tw;
static struct bs bs;
static struct {
	char win;		/* WIN_* shown */
	char watching;
	char what;		/* W_*: the child running */
	char pend;		/* W_*: to start when the child has ended */
	char finding;		/* the find window is up: burst after burst */
	char fseen;		/* the wanted tag was heard in the last burst */
	signed char fd;		/* the scan's pipe, -1 */
	signed char fbars;	/* 0..8 */
	signed char frssi;
	pid_t child;
	unsigned long next;	/* ms: the next watching burst */
	unsigned long dead;	/* ms: the beep child is ended then */
	uint32_t selid;		/* the tag of the tag window */
	uint8_t sel_addr[6];	/* ... its address and type, for find/beep */
	uint8_t sel_atype;
} s;

static const char *note;	/* the last line, when there is one */
static const char nobeep[] = "No beep:";
static char why[36];		/* ... and why, after nobeep */
static unsigned char pb[3 + 255];	/* the H4 packet being read (a beep:
				 * ble's message on its stderr) */
static int pl;

static unsigned long now_ms(void)
{
	struct tms t;
	unsigned long k = (unsigned long) times(&t);

	return k / CLK_TCK * 1000 + k % CLK_TCK * 1000 / CLK_TCK;
}

static char *num(char *t, unsigned v)	/* t: 8 bytes */
{
	char *p = t + 7;

	*p = 0;
	do *--p = (char) ('0' + v % 10); while ((v /= 10) > 0 && p > t);
	return p;
}

static void cat(char *d, const char *a)
{
	strcat(d, a);
}

/*===========================================================================*
 *				The radio				     *
 *===========================================================================*/
/* `ble ...` as a child, its fd 'to' (1: a scan's HCI events, 2: a beep's
 * message) the pipe read here; the pipe's end is the child's end, so a
 * beep is watched as a scan is (#676: no WNOHANG polling).  0, or -1. */
static int spawn(int to, char **argv)
{
	static const char p1[] = BLE_PATH, p2[] = "/usr/bin/ble";
	int pf[2], fd;
	pid_t pid;

	if (pipe(pf) < 0) return -1;
	if ((pid = fork()) < 0) {
		close(pf[0]);
		close(pf[1]);
		return -1;
	}
	if (pid == 0) {
		if ((fd = open("/dev/null", O_RDWR)) >= 0) {
			dup2(fd, 0);
			dup2(fd, 1);
			dup2(fd, 2);
		}
		dup2(pf[1], to);
		for (fd = 3; fd < 20; fd++) close(fd);
		execv(p1, argv);
		execv(p2, argv);
		_exit(127);
	}
	s.child = pid;
	close(pf[1]);
	s.fd = (signed char) pf[0];
	pl = 0;
	return 0;
}

static void addr_str(char *o, const uint8_t *a, int atype)
{
	static const char hex[] = "0123456789ABCDEF";
	int i;

	for (i = 0; i < 6; i++) {
		*o++ = hex[a[5 - i] >> 4];
		*o++ = hex[a[5 - i] & 15];
		if (i < 5) *o++ = ':';
	}
	if (atype) { *o++ = '/'; *o++ = 'r'; }
	*o = 0;
}

/* Start a scan burst for what (W_SCAN, W_FIND) or a beep. */
static void launch(int what)
{
	char secs[8], ad[24], *argv[5];

	bs_init(&bs);
	if (what == W_SCAN) s.next = now_ms() + PERIOD_MS;	/* even if it fails */
	argv[0] = "ble";
	if (what == W_BEEP) {
		addr_str(ad, s.sel_addr, s.sel_atype);
		argv[1] = "beep";
		argv[2] = ad;
		argv[3] = "3";
		argv[4] = NULL;
	} else {
		argv[1] = "scan";
		argv[2] = num(secs, what == W_FIND ? FIND_S : BURST_S);
		argv[3] = NULL;
	}
	if (spawn(what == W_BEEP ? 2 : 1, argv) < 0) {
		note = "Cannot start ble";
		s.finding = 0;
		return;
	}
	s.what = (char) what;
	s.dead = now_ms() + BEEP_MS;
	why[0] = 0;
	note = what == W_BEEP ? "Beeping..." : NULL;
}

/* guimod notify, fire and forget (a grandchild, so INIT reaps it). */
static void notify(const char *text)
{
	static const char p1[] = "/bin/guimod";
	pid_t pid;
	int st, fd;

	if ((pid = fork()) < 0) return;
	if (pid == 0) {
		if (fork() != 0) _exit(0);
		for (fd = 3; fd < 20; fd++) close(fd);
		execl(p1, "guimod", "notify", "tagcan", text, (char *) 0);
		_exit(127);
	}
	while (waitpid(pid, &st, 0) < 0 && errno == EINTR) ;
}

static void feed(const unsigned char *b, int n)
{
	if (s.what == W_BEEP) {		/* "ble: REASON\n": keep REASON */
		while (n-- > 0) {
			if (*b == '\n') {
				if (pl > 5) {
					if (pl - 5 >= (int) sizeof why)
						pl = 5 + sizeof why - 1;
					memcpy(why, pb + 5, pl - 5);
					why[pl - 5] = 0;
				}
				pl = 0;
			} else if (pl < (int) sizeof pb) pb[pl++] = *b;
			b++;
		}
		return;
	}
	while (n-- > 0) {
		if (pl == 0 && *b != 0x04) { b++; continue; }
		pb[pl++] = *b++;
		if (pl >= 3 && pl == 3 + pb[2]) {
			(void) bs_hci(&bs, pb, pl);
			pl = 0;
		}
	}
}

static int tag_index(uint32_t id)
{
	int i;

	for (i = 0; i < tw.n; i++)
		if (tw.t[i].id == id) return i;
	return -1;
}

static void redraw(void);

/* The child has ended: what it found goes into the table. */
static void finished(int st)
{
	int i, n, ok = WIFEXITED(st) && WEXITSTATUS(st) == 0;
	unsigned long t = now_ms();

	if (s.what == W_BEEP) {
		note = ok ? "Beeped" : nobeep;
		if (ok) why[0] = 0;
		else if (WIFEXITED(st) && WEXITSTATUS(st) == 127)
			strcpy(why, "cannot start ble");
		else if (!WIFEXITED(st)) strcpy(why, "no answer in time");
		else if (why[0] == 0) strcpy(why, "not a finder?");
		return;
	}
	if (!ok && bs.n == 0) {
		note = "Scan failed: Bluetooth on?";
		s.watching = 0;
		s.finding = 0;
		return;
	}
	n = tw_fold(&tw, &bs, t);
	tw_expire(&tw, t);
	if (s.what == W_FIND) {
		s.fseen = 0;
		for (i = 0; i < bs.n; i++)
			if (memcmp(bs.d[i].addr, s.sel_addr, 6) == 0
			    && bs.d[i].atype == s.sel_atype) {
				s.fseen = 1;
				s.frssi = bs.d[i].rssi;
				s.fbars = (signed char) bs_bars(bs.d[i].rssi);
			}
	}
	if (n > 0) {
		note = "A tag follows you!";
		notify("A tag follows you");
	}
}

/* The scan's pipe has something, or has ended. */
static void pump(void)
{
	unsigned char b[64];
	int r, st;

	if ((r = (int) read(s.fd, b, sizeof b)) > 0) {
		feed(b, r);
		return;
	}
	if (r < 0 && errno == EINTR) return;
	close(s.fd);
	s.fd = -1;
	while (waitpid(s.child, &st, 0) < 0 && errno == EINTR) ;
	s.child = 0;
	finished(st);
	s.what = W_NONE;
	redraw();
}

/* A beep child past its time: it is ended (its pipe then ends, and pump
 * reaps it), so "Beeping..." never stays up. */
static void overdue(void)
{
	if (s.what == W_BEEP && s.child != 0 && now_ms() >= s.dead)
		(void) kill(s.child, SIGKILL);
}

/*===========================================================================*
 *				Windows					     *
 *===========================================================================*/
static void age(char *o, unsigned long ms)
{
	char a[8];
	unsigned m = (unsigned) (ms / 60000UL);

	*o = 0;
	if (m < 100) { cat(o, num(a, m)); cat(o, "m"); }
	else { cat(o, num(a, m / 60)); cat(o, "h"); }
}

static void bars(char *o, int rssi)
{
	int b = (bs_bars(rssi) + 1) / 2, i;

	for (i = 0; i < 4; i++) o[i] = i < b ? '#' : '.';
	o[4] = 0;
}

static void w_main(void)
{
	uint8_t idx[TW_N];
	char key[4], lab[24], right[16];
	const struct tw_tag *t;
	int i, n = tw_order(&tw, idx);
	unsigned long nw = now_ms();

	gm_win("main", "list", "Tag canary", 0, 0);
	gm_action("watch", s.watching ? "Stop watching" : "Watch");
	gm_action("scan", "Scan now");
	for (i = 0; i < n; i++) {
		t = &tw.t[idx[i]];
		lab[0] = 0;
		if (tw_flagged(&tw, t)) cat(lab, "! ");
		cat(lab, tw_kind_name(t->kind));
		if (t->name[0] != 0 && strlen(lab) < 12) {
			cat(lab, " ");
			strncat(lab, t->name, 22 - strlen(lab));
		}
		bars(right, t->rssi);
		cat(right, " ");
		age(right + 5, nw - t->first);
		key[0] = 't';
		key[1] = (char) ('a' + idx[i]);
		key[2] = 0;
		gm_item(key, lab, right);
	}
	if (n == 0) gm_line("No tags heard yet");
	if (note != NULL) gm_line(note);
	if (note == nobeep) gm_line(why);
	else if (s.what == W_SCAN) gm_line("Scanning...");
	else gm_line(s.watching ? "Watching" : "Not watching");
	if (s.watching) gm_line("Watching uses battery");
	if (gm_show() < 0) _exit(0);
}

static const char *beep_why(int kind)
{
	switch (kind) {
	case BS_K_FINDMY: return "Find My: the owner's";
	case BS_K_TILE: return "Tile: its app only";
	case BS_K_SMARTTAG: return "SmartTag: its app only";
	case BS_K_FMDN: return "Find Hub: the owner's";
	}
	return "";
}

static void w_tag(void)
{
	char l[28], a[8];
	const struct tw_tag *t;
	int i = tag_index(s.selid);

	if (i < 0) { s.win = WIN_MAIN; w_main(); return; }
	t = &tw.t[i];
	gm_win("tag", "list", tw_kind_name(t->kind), 0, 0);
	if (t->name[0] != 0) gm_line(t->name);
	strcpy(l, "Around ");
	age(l + 7, now_ms() - t->first);
	gm_line(l);
	strcpy(l, "Signal ");
	bars(l + 7, t->rssi);
	cat(l, " ");
	if (t->rssi < 0) { cat(l, "-"); cat(l, num(a, (unsigned) -t->rssi)); }
	else cat(l, num(a, (unsigned) t->rssi));
	cat(l, " dBm");
	gm_line(l);
	if (tw_flagged(&tw, t)) gm_line("It travels with you!");
	gm_action("find", "Find");
	if (tw_beeps(t->kind)) gm_action("beep", "Beep 3 s");
	else {
		gm_line("We cannot make it beep:");
		gm_line(beep_why(t->kind));
		gm_line("rings it (see manual)");
	}
	if (tw_rotates(t->kind)) gm_line("Address changes: Find may lose it");
	if (note != NULL) gm_line(note);
	if (note == nobeep) gm_line(why);
	if (gm_show() < 0) _exit(0);
}

static void w_find(void)
{
	char l[28], a[8];
	int i;

	gm_win("find", "list", "Find", 0, 0);
	if (s.fseen) {
		strcpy(l, "[");
		for (i = 0; i < 8; i++) cat(l, i < s.fbars ? "#" : " ");
		cat(l, "] -");
		cat(l, num(a, (unsigned) (s.frssi < 0 ? -s.frssi : s.frssi)));
		cat(l, " dBm");
		gm_line(l);
		gm_line(s.fbars >= 7 ? "Very close" : s.fbars >= 4 ? "Warm" : "Cold");
	} else gm_line(s.what == W_NONE && !s.finding ? "Stopped" : "Listening...");
	gm_line("Walk: more bars = closer");
	gm_line("Back: stop");
	if (gm_show() < 0) _exit(0);
}

static void redraw(void)
{
	if (s.win == WIN_TAG) w_tag();
	else if (s.win == WIN_FIND) w_find();
	else w_main();
}

/*===========================================================================*
 *				Events					     *
 *===========================================================================*/
static void select_tag(int i)
{
	const struct tw_tag *t = &tw.t[i];

	s.selid = t->id;
	memcpy(s.sel_addr, t->addr, 6);
	s.sel_atype = t->atype;
	s.win = WIN_TAG;
	note = NULL;
}

static void ok(const char *win, const char *k)
{
	int i;

	if (strcmp(win, "main") == 0) {
		if (strcmp(k, "watch") == 0) {
			s.watching = (char) !s.watching;
			s.next = now_ms();
			note = NULL;
		} else if (strcmp(k, "scan") == 0) {
			if (s.what == W_NONE) s.pend = W_SCAN;
			note = NULL;
		} else if (k[0] == 't' && k[1] != 0 && (i = k[1] - 'a') >= 0
			   && i < tw.n)
			select_tag(i);
	} else if (strcmp(win, "tag") == 0) {
		if (strcmp(k, "find") == 0) {
			s.win = WIN_FIND;
			s.finding = 1;
			s.fseen = 0;
			s.pend = W_FIND;
		} else if (strcmp(k, "beep") == 0) {
			s.pend = W_BEEP;
			note = "Beeping...";
			why[0] = 0;
		}
	}
	redraw();
}

int main(int argc, char **argv)
{
	char buf[128], ev[128], *f[GM_FIELDS];
	struct pollfd p[2];
	unsigned long t, wait;
	int n;

	(void) argv;
	s.fd = -1;
	tw_init(&tw);
	bs_init(&bs);
	if (argc != 1 || gm_init(buf, sizeof buf) < 0) {
		(void) write(2, "tagcan: start it from the launcher\n", 35);
		return 1;
	}
	w_main();
	for (;;) {
		/* the radio is free: what is wanted starts */
		if (s.child == 0 && s.what == W_NONE) {
			t = now_ms();
			if (s.pend == W_NONE && s.finding && s.win == WIN_FIND)
				s.pend = W_FIND;
			if (s.pend == W_NONE && s.watching && t >= s.next)
				s.pend = W_SCAN;
			if (s.pend != W_NONE) {
				launch(s.pend);
				s.pend = W_NONE;
				redraw();
			}
		}
		if (!gm_pending(ev)) {
			n = 1;
			p[0].fd = GM_EVFD;
			p[0].events = POLLIN;
			if (s.fd >= 0) {
				p[1].fd = s.fd;
				p[1].events = POLLIN;
				n = 2;
			}
			/* idle: sleep until the next burst, or the beep's
			 * time is up */
			wait = (unsigned long) -1;
			if (s.what == W_BEEP) {
				t = now_ms();
				wait = t >= s.dead ? 0 : s.dead - t;
			} else if (s.what == W_NONE && s.watching) {
				t = now_ms();
				wait = t >= s.next ? 0 : s.next - t;
			}
			if (s.pend != W_NONE && s.what != W_NONE) wait = 300;
			n = poll(p, (unsigned) n, wait == (unsigned long) -1 ? -1 : (int) wait);
			if (n > 0 && s.fd >= 0 && (p[1].revents & (POLLIN | POLLHUP)))
				pump();
			overdue();
			if (n <= 0 || !(p[0].revents & POLLIN)) continue;
		}
		switch (gm_event(ev, sizeof ev, f, GM_FIELDS)) {
		case GM_OK:
			if (f[1] != NULL && f[2] != NULL) ok(f[1], f[2]);
			break;
		case GM_BACK:
			if (s.win == WIN_FIND) {
				s.finding = 0;
				s.win = WIN_TAG;
			} else s.win = WIN_MAIN;
			note = NULL;
			redraw();
			break;
		case GM_PAGE:
		case GM_REDRAW:
			redraw();
			break;
		case GM_CLOSE:
			return 0;
		}
	}
}
