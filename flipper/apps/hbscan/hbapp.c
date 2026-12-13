/* SPDX-License-Identifier: GPL-3.0-or-later
 * hbscan - "BLE Devices", a read-only Bluetooth explorer, first made for Haier
 * washing machines (Galtzagorriak MINIX; window app on libgm).
 *
 * Nobody has published a Bluetooth protocol for Haier / hOn washers: the
 * known projects use Haier's cloud or the Wi-Fi port 56800, and Bluetooth is
 * (most likely) only for pairing in the hOn app.  So hbscan does not control
 * anything: it scans, connects without pairing, lists the GATT services and
 * characteristics, reads what may be read and can listen to notifications,
 * and writes it all to /home/flipper/hbscan/log.txt, so the real layout of
 * the user's machine can be seen and a decoder written from it.
 *
 *	main:	Scan		6 s; every device with a report, strongest
 *				first, "*" before names that look like Haier
 *	device:	lines		one per service (S) and characteristic (C:
 *				short UUID, R read, w write no response, W
 *				write, N notify, I indicate, and the value)
 *		Listen 60 s	switches the notifications on (the only write:
 *				a descriptor) and logs what arrives
 *
 * No stdio, no malloc.  The log is on the card; nothing is written to flash.
 */
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/times.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <string.h>
#include <unistd.h>
#include "gm.h"
#include "hbgatt.h"

#ifndef CLK_TCK
#define CLK_TCK	sysconf(_SC_CLK_TCK)
#endif

#define SCAN_MS		6000
#define CONNECT_MS	8000
#define LISTEN_MS	60000
#define NLINES		26
#define LINEW		30
#define LOGDIR		"/home/flipper/hbscan"
#define LOGFILE		LOGDIR "/log.txt"

static struct sbg g;
static struct hb hb;
static struct hb_dev dev[HB_MAXDEV];
static char lines[NLINES][LINEW];
static int nlines, nmore, ndev, sel, logfd = -1, inpage;
static long t0;
static const char *note;

static long now_ms(void)
{
	struct tms t;
	long k = (long) times(&t);

	return k / CLK_TCK * 1000 + k % CLK_TCK * 1000 / CLK_TCK;
}

static char *put(char *p, const char *a)
{
	while (*a) *p++ = *a++;
	return p;
}

static char *putn(char *p, long v)
{
	char t[12];
	int i = 0;

	if (v < 0) { *p++ = '-'; v = -v; }
	do { t[i++] = (char) ('0' + v % 10); v /= 10; } while (v && i < 11);
	while (i) *p++ = t[--i];
	return p;
}

static char *hex2(char *p, unsigned v)
{
	static const char x[] = "0123456789ABCDEF";

	*p++ = x[v >> 4 & 15];
	*p++ = x[v & 15];
	return p;
}

/* The UUID: 4 hex digits for a 16-bit one; the first 8 of a 128-bit (short
 * form, for the screen) or all of it with dashes (full, for the log). */
static char *uuid(char *p, const unsigned char *u, int ul, int full)
{
	int i;

	if (ul == 2) return hex2(hex2(p, u[1]), u[0]);
	for (i = 15; i >= (full ? 0 : 12); i--) {
		p = hex2(p, u[i]);
		if (full && (i == 12 || i == 10 || i == 8 || i == 6)) *p++ = '-';
	}
	return p;
}

static char *props(char *p, unsigned pr)
{
	if (pr & 0x02) *p++ = 'R';
	if (pr & 0x04) *p++ = 'w';
	if (pr & 0x08) *p++ = 'W';
	if (pr & 0x10) *p++ = 'N';
	if (pr & 0x20) *p++ = 'I';
	return p;
}

/* A value: as text when it is all printable, else hex. */
static char *value(char *p, const unsigned char *v, int n, int max)
{
	int i, txt = n > 0;

	for (i = 0; i < n; i++)
		if (v[i] < 32 || v[i] > 126) txt = 0;
	if (txt) {
		for (i = 0; i < n && i < max; i++) *p++ = (char) v[i];
	} else {
		for (i = 0; i < n && i * 2 < max; i++) p = hex2(p, v[i]);
	}
	return p;
}

static void logw(const char *s, int n)
{
	if (logfd >= 0 && write(logfd, s, n) != n) {
		(void) close(logfd);
		logfd = -1;
	}
}

static void addline(const char *s)
{
	if (nlines < NLINES) {
		strncpy(lines[nlines], s, LINEW - 1);
		lines[nlines][LINEW - 1] = 0;
		nlines++;
	} else nmore++;
}

/* The explorer's report: one line on the screen, a longer one in the log. */
static void emit(void *ctx, const struct hb_item *it)
{
	char a[LINEW + 1], b[200], *p, *q;

	(void) ctx;
	p = a;
	q = b;
	if (!it->chr) {
		p = put(p, "S ");
		p = uuid(p, it->uuid, it->ul, 0);
		q = put(q, "S ");
		q = uuid(q, it->uuid, it->ul, 1);
	} else {
		p = put(p, " ");
		p = uuid(p, it->uuid, it->ul, 0);
		*p++ = ' ';
		p = props(p, it->props);
		q = put(q, "  C ");
		q = uuid(q, it->uuid, it->ul, 1);
		*q++ = ' ';
		q = props(q, it->props);
		if (it->vn >= 0) {
			char dv[20];
			int dn = hb_decode(it->uuid, it->ul, it->val, it->vn, dv, sizeof dv);

			*p++ = ' ';
			if (dn > 0) p = put(p, dv);
			else p = value(p, it->val, it->vn, (int) (a + LINEW - 1 - p));
			if (dn > 0) {
				q = put(q, " [");
				q = put(q, dv);
				q = put(q, "]");
			}
			q = put(q, " val=");
			q = value(q, it->val, it->vn, 40);	/* hex only when binary */
			q = put(q, " raw=");
			{
				int i;

				for (i = 0; i < it->vn; i++) q = hex2(q, it->val[i]);
			}
		}
	}
	*p = 0;
	*q++ = '\n';
	addline(a);
	logw(b, (int) (q - b));
}

static int changed;

static void on_notify(void *ctx, const struct hb_not *nt, const unsigned char *d,
								int n)
{
	char a[LINEW + 1], b[200], dv[20], *p, *q;
	int i, dn;

	(void) ctx;
	dn = hb_decode(nt->uuid, nt->ul, d, n, dv, sizeof dv);
	p = put(a, "N ");
	if (dn > 0) p = put(p, dv);
	else {
		p = uuid(p, nt->uuid, nt->ul, 0);
		*p++ = ' ';
		for (i = 0; i < n && p < a + LINEW - 3; i++) p = hex2(p, d[i]);
	}
	*p = 0;
	q = put(b, "notify t=");
	q = putn(q, (now_ms() - t0) / 1000);
	q = put(q, "s ");
	q = uuid(q, nt->uuid, nt->ul, 1);
	q = put(q, " raw=");
	for (i = 0; i < n && i < 20; i++) q = hex2(q, d[i]);
	if (dn > 0) {
		q = put(q, " [");
		q = put(q, dv);
		q = put(q, "]");
	}
	*q++ = '\n';
	if (nlines >= NLINES) {		/* the newest values matter: drop the oldest N line */
		int k;

		for (k = 0; k < nlines && lines[k][0] != 'N'; k++)
			;
		if (k < nlines) {
			memmove(lines[k], lines[k + 1], (nlines - 1 - k) * LINEW);
			nlines--;
		}
	}
	addline(a);
	logw(b, (int) (q - b));
	changed = 1;
}

/*===========================================================================*
 *				Windows					     *
 *===========================================================================*/
static void devname(const struct hb_dev *d, char *out)
{
	char *p = out;
	int i;

	if (d->likely) *p++ = '*';
	if (d->name[0]) p = put(p, d->name);
	else {		/* no name: the last three bytes of the address */
		p = put(p, "? ");
		for (i = 3; i >= 1; i--) p = hex2(p, d->addr[i]);
	}
	*p = 0;
}

static void w_main(void)
{
	char key[4], lab[24], right[12], *p;
	int i;

	inpage = 0;
	gm_win("main", "list", "BLE Devices", 0, 0);
	gm_action("scan", "Scan");
	for (i = 0; i < ndev; i++) {
		key[0] = 'd';
		key[1] = (char) ('a' + i);
		key[2] = 0;
		devname(&dev[i], lab);
		p = putn(right, dev[i].rssi);
		*p = 0;
		gm_item(key, lab, right);
	}
	if (ndev == 0 && note == NULL) gm_line("Press OK on Scan");
	if (note != NULL) gm_line(note);
	else gm_line("* = maybe an appliance. Read-only");
	if (gm_show() < 0) _exit(0);
}

static void w_dev(void)
{
	char t[24];
	int i;

	inpage = 1;
	devname(&dev[sel], t);
	gm_win("dev", "list", t, 0, 0);
	for (i = 0; i < nlines; i++) gm_line(lines[i]);
	if (nmore > 0) gm_line("...more in the log");
	if (note != NULL) gm_line(note);
	if (hb.nnot > 0) gm_action("listen", "Listen 60 s");
	if (gm_show() < 0) _exit(0);
}

/*===========================================================================*
 *				The radio				     *
 *===========================================================================*/
static int openble(void)
{
	int t, fd;

	for (t = 0; (fd = open("/dev/ble", O_RDWR | O_NONBLOCK)) < 0; t++) {
		if (errno != EAGAIN || t == 60) return -1;
		(void) poll((struct pollfd *) 0, 0, 50);
	}
	return fd;
}

static void do_scan(void)
{
	int fd, n;

	if (g.fd < 0 && (fd = openble()) >= 0) sbg_init(&g, fd, GM_EVFD);
	if (g.fd < 0) {
		note = "No Bluetooth stack";
		return;
	}
	note = "Scanning...";
	w_main();
	(void) gm_busy(1);
	n = hb_scan(&g, SCAN_MS, dev, HB_MAXDEV);
	(void) gm_busy(0);
	if (n == SBG_CANCEL) {
		note = NULL;
		return;
	}
	if (n < 0) {
		note = "Scan failed: Bluetooth on?";
		return;
	}
	ndev = n;
	note = n == 0 ? "None heard" : NULL;
}

static void openlog(const struct hb_dev *d)
{
	char b[80], *p;
	int i;

	(void) mkdir(LOGDIR, 0755);
	logfd = open(LOGFILE, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	p = put(b, "# hbscan ");
	for (i = 6; i >= 1; i--) {
		p = hex2(p, d->addr[i]);
		if (i > 1) *p++ = ':';
	}
	p = put(p, d->addr[0] ? " random " : " public ");
	p = put(p, d->name);
	*p++ = '\n';
	logw(b, (int) (p - b));
}

static void do_connect(int i)
{
	int r;

	sel = i;
	nlines = nmore = 0;
	memset(&hb, 0, sizeof hb);
	note = "Connecting...";
	w_main();
	(void) gm_busy(1);
	r = sbg_connect(&g, dev[i].addr, CONNECT_MS);
	if (r != 0) {
		(void) gm_busy(0);
		note = r == SBG_CANCEL ? NULL : "No answer";
		return;
	}
	openlog(&dev[i]);
	r = hb_explore(&hb, &g, emit, NULL);
	if (r == SBG_CANCEL) {
		sbg_disconnect(&g);
		(void) gm_busy(0);
		note = NULL;
		if (logfd >= 0) (void) close(logfd);
		logfd = -1;
		return;
	}
	(void) gm_busy(0);
	if (g.conn == SBG_NOCONN) note = "Link lost";
	else if (r != 0) note = "Discovery failed";
	else if (nlines == 0) note = "No services";
	else if (hb.truncated) note = "Cut: more in the log";
	else note = logfd >= 0 ? "Saved: hbscan/log.txt" : "Log not saved";
	w_dev();
}

static void do_listen(void)
{
	long end;
	int k, r = 1;

	if (g.conn == SBG_NOCONN) {
		note = "Link lost";
		w_dev();
		return;
	}
	t0 = now_ms();
	note = "Listening: any key stops";
	w_dev();
	(void) gm_busy(1);
	k = hb_subscribe(&hb, &g);
	end = t0 + LISTEN_MS;
	while (k > 0 && now_ms() < end) {
		changed = 0;
		r = hb_pump(&hb, &g, 1000, on_notify, NULL);
		if (r <= 0) break;
		if (changed) w_dev();
	}
	(void) gm_busy(0);
	if (r == SBG_CANCEL) {
		note = NULL;
		w_dev();
		return;
	}
	note = k < 0 ? "Listen failed" : k == 0 ? "No notifications on"
		: g.conn == SBG_NOCONN ? "Link lost" : "Done: see the log";
	w_dev();
}

static void leave_dev(void)
{
	if (g.conn != SBG_NOCONN) {
		(void) gm_busy(1);
		sbg_disconnect(&g);
		(void) gm_busy(0);
	}
	if (logfd >= 0) (void) close(logfd);
	logfd = -1;
	note = NULL;
}

int main(int argc, char **argv)
{
	char buf[128], ev[128], *f[GM_FIELDS];
	struct pollfd p;
	int n;

	(void) argv;
	sbg_init(&g, -1, GM_EVFD);
	g.fd = -1;
	if (argc != 1 || gm_init(buf, sizeof buf) < 0) {
		(void) write(2, "hbscan: start it from the launcher\n", 35);
		return 1;
	}
	w_main();
	for (;;) {
		if (!gm_pending(ev)) {
			p.fd = GM_EVFD;
			p.events = POLLIN;
			p.revents = 0;
			n = poll(&p, 1, -1);
			if (n < 0 && errno == EINTR) continue;
			if (n < 0 || !(p.revents & (POLLIN | POLLHUP))) continue;
		}
		switch (gm_event(ev, sizeof ev, f, GM_FIELDS)) {
		case GM_OK:
			if (f[1] == NULL || f[2] == NULL) break;
			if (strcmp(f[1], "main") == 0) {
				int i;

				if (strcmp(f[2], "scan") == 0) do_scan();
				else if (f[2][0] == 'd' && f[2][1] != 0
					 && (i = f[2][1] - 'a') >= 0 && i < ndev) {
					do_connect(i);
					if (inpage) break;
				}
				w_main();
			} else if (strcmp(f[1], "dev") == 0
				   && strcmp(f[2], "listen") == 0)
				do_listen();
			break;
		case GM_BACK:
			if (inpage) leave_dev();
			w_main();
			break;
		case GM_PAGE:
		case GM_REDRAW:
			if (inpage) w_dev();
			else w_main();
			break;
		case GM_CLOSE:
			leave_dev();
			return 0;
		}
	}
}
