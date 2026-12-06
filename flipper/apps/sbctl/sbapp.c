/* SPDX-License-Identifier: GPL-3.0-or-later
 * sbctl - remote for Storz & Bickel vaporizers (Galtzagorriak MINIX, spec
 * 16.4, K.8): a window app that scans for a Venty, Veazy, Volcano or
 * Crafty, connects as the BLE central, shows the temperature and sets the
 * target, the heater, the pump, boost, the light and the auto-off time.
 *
 *	sbctl		the app (started by the launcher: "=" in /etc/apps, its
 *			pipes on fd 3 and 4)
 *
 * main:	Scan		6 s of listening; the devices heard, strongest
 *				first as they come, one row each
 * device:	Target		40..230 C (Volcano; 210 C for the others), 1 C
 *				a step; sent 150 ms after the last change
 *		Heater		on/off; Venty and Veazy: Off, On, Boost, Super
 *		Pump		Volcano
 *		Light		brightness (Venty, Veazy 1-9; the others 0-100)
 *		Auto-off	minutes, 1 or more (Volcano, Crafty); the device's
 *				own auto-off is never turned off from here
 *		Find		makes the device flash or buzz
 *
 * The protocol is sbproto.c (host-tested), the radio is sbgatt.c over
 * /dev/ble (user sbctl, group ble).  The app never pairs and keeps nothing:
 * 0 flash writes, nothing on the card, the device list is RAM and gone when
 * the app ends.  The device heats on its own, so leaving or losing the link
 * never leaves it in an unknown state; it keeps its own auto-off.
 *
 * No stdio, no malloc, no signal handler (libgm ignores SIGPIPE).
 */
#include <sys/types.h>
#include <sys/times.h>
#include <sys/wait.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "gm.h"
#include "sbproto.h"
#include "sbgatt.h"

#ifndef CLK_TCK			/* a host build only checks syntax */
#define CLK_TCK	sysconf(_SC_CLK_TCK)
#endif

#define SCAN_MS		6000
#define CONNECT_MS	8000
#define COALESCE_MS	150	/* the last change this long ago is sent */
#define EDIT_MS		1200	/* the screen is not redrawn this long after one */
#define POLL_MS		1000	/* Venty, Veazy: ask for the status */
#define READ_MS		2000	/* Volcano, Crafty: read the registers */
#define TICK_MS		100	/* the radio is looked at this often */

#define WIN_MAIN	0
#define WIN_DEV		1

/* what the person changed and the radio has not got yet */
#define P_TARGET	0x01
#define P_HEATER	0x02
#define P_PUMP		0x04
#define P_LIGHT		0x08
#define P_AUTO		0x10
#define P_FIND		0x20
#define P_SET		0x40	/* Venty/Veazy settings: s.pset */

/* the settings rows: keys, in the order of SB_BOOSTOFF .. SB_BOOSTVIS */
static const char setkey[] = "oskecvz";
#define NSET		7

static struct sbg g;
static struct sb_state st;
static struct sbg_dev dev[SBG_MAXDEV];
static unsigned short hh[SB_NCHARS];	/* value handles found, 0: not yet */
static unsigned char nuuid[16];		/* the status characteristic, qvap */
static unsigned nhandle;
static struct {
	char win;
	char ndev;
	char sel;		/* the device connected to */
	char dirty;		/* the screen shows an older state */
	char ready0;		/* "ready" as last seen, for the one notice */
	unsigned char pend;	/* P_* */
	short w_target;		/* what was asked for */
	unsigned char w_heater, w_pump, w_light;
	unsigned short w_auto;	/* seconds */
	unsigned char w_set[NSET], pset;	/* settings asked for, which */
	long edit_at;		/* the last change */
	long poll_at;		/* the next status request */
	long draw_at;		/* the last redraw */
} s;

static const char *note;	/* the last line, when there is one */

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

/* tenths of a degree: "185.4" */
static char *putt(char *p, int v)
{
	p = putn(p, v / 10);
	*p++ = '.';
	*p++ = (char) ('0' + v % 10);
	return p;
}

static const char *mname(int m)
{
	return m == SB_VOLCANO ? "Volcano" : m == SB_VENTY ? "Venty"
	     : m == SB_VEAZY ? "Veazy" : m == SB_CRAFTY ? "Crafty" : "?";
}

static int is_qvap(int m)
{
	return m == SB_VENTY || m == SB_VEAZY;
}

/* guimod notify, fire and forget (a grandchild, so INIT reaps it). */
static void notify(const char *text)
{
	pid_t pid;
	int st_, fd;

	if ((pid = fork()) < 0) return;
	if (pid == 0) {
		if (fork() != 0) _exit(0);
		for (fd = 3; fd < 20; fd++) close(fd);
		execl("/bin/guimod", "guimod", "notify", "sbctl", text,
		      (char *) 0);
		_exit(127);
	}
	while (waitpid(pid, &st_, 0) < 0 && errno == EINTR) ;
}

/*===========================================================================*
 *				The device				     *
 *===========================================================================*/
/* The value handle of the characteristic with this UUID, found once. */
static int handle_of(const unsigned char *uuid, unsigned *vh)
{
	int c = sb_charno(uuid);

	if (c < 0) return -1;
	if (hh[c] == 0) {
		unsigned h;

		if (sbg_find(&g, uuid, &h) != 0) return -1;
		hh[c] = (unsigned short) h;
	}
	*vh = hh[c];
	return 0;
}

static void on_notify(void *ctx, unsigned h, const unsigned char *d, int n)
{
	(void) ctx;
	if (h == nhandle && nhandle != 0 && sb_decode(&st, nuuid, d, n) == 0)
		s.dirty = 1;
}

/* The registers, Volcano and Crafty: the first npoll of the list, or all. */
static void read_regs(int all)
{
	unsigned char uu[12][16], b[24];
	unsigned vh;
	int n, i, r, lim = st.model == SB_CRAFTY ? 6 : 3;

	n = sb_reads(st.model, uu, 12);
	if (!all && n > lim) n = lim;
	for (i = 0; i < n; i++) {
		if (handle_of(uu[i], &vh) < 0) continue;
		if ((r = sbg_read(&g, vh, b, sizeof b)) > 0
		    && sb_decode(&st, uu[i], b, r) == 0)
			s.dirty = 1;
		if (g.conn == SBG_NOCONN) return;
	}
}

/* Venty and Veazy: the status is sent as a notification when asked. */
static void ask_status(void)
{
	struct sb_write w;
	unsigned vh;

	if (sb_request(st.model, &w) == 1 && handle_of(w.uuid, &vh) == 0)
		(void) sbg_write(&g, vh, w.data, w.len, w.response);
}

/* Venty and Veazy: the settings (brightness, vibration, boost timeout). */
static void ask_settings(void)
{
	struct sb_write w;
	unsigned vh;

	if (sb_request_settings(st.model, &w) == 1 && handle_of(w.uuid, &vh) == 0)
		(void) sbg_write(&g, vh, w.data, w.len, w.response);
}

static void update(int all)
{
	if (is_qvap(st.model)) ask_status();
	else read_regs(all);
}

/* Send one request: the writes of sb_encode, in order. */
static int send_req(int req, long v)
{
	struct sb_write w[SB_MAXW];
	unsigned vh;
	int n, i;

	if ((n = sb_encode(&st, req, v, w)) < 0)
		return n == SB_ERANGE ? -2 : -1;
	for (i = 0; i < n; i++) {
		if (handle_of(w[i].uuid, &vh) < 0) return -3;
		if (w[i].delay) (void) poll((struct pollfd *) 0, 0, w[i].delay * 10);
		if (sbg_write(&g, vh, w[i].data, w[i].len, w[i].response) != 0)
			return -3;
	}
	return 0;
}

static void flush(void)
{
	int r = 0, p = s.pend;

	s.pend = 0;
	if (p & P_TARGET) {
		int e = send_req(SB_TARGET, s.w_target);

		r |= e;
		if (e == 0) st.target = s.w_target;	/* sent: shown at once */
	}
	if (p & P_HEATER) {
		if (is_qvap(st.model)) r |= send_req(SB_MODE, s.w_heater);
		else r |= send_req(SB_HEATER, s.w_heater);
	}
	if (p & P_PUMP) r |= send_req(SB_PUMP, s.w_pump);
	if (p & P_LIGHT) r |= send_req(SB_BRIGHTNESS, s.w_light);
	if (p & P_AUTO) r |= send_req(SB_AUTOOFF, s.w_auto);
	if (p & P_FIND) r |= send_req(SB_FIND, 1);
	if (p & P_SET) {
		int i, ps = s.pset;

		s.pset = 0;
		for (i = 0; i < NSET; i++)
			if (ps & 1 << i) r |= send_req(SB_BOOSTOFF + i, s.w_set[i]);
	}
	if (p & (P_SET | P_LIGHT) && is_qvap(st.model)) ask_settings();
	note = r == 0 ? NULL : "Not accepted";
	s.poll_at = now_ms() + 300;	/* look at what it did, soon */
	s.edit_at = now_ms();
}

/*===========================================================================*
 *				Windows					     *
 *===========================================================================*/
static void w_main(void)
{
	char key[4], lab[16], right[12], *p;
	int i;

	gm_win("main", "list", "S&B remote", 0, 0);
	gm_action("scan", "Scan");
	for (i = 0; i < s.ndev; i++) {
		key[0] = 'd';
		key[1] = (char) ('a' + i);
		key[2] = 0;
		p = put(lab, mname(dev[i].model));
		*p = 0;
		p = putn(right, dev[i].rssi);
		p = put(p, " dBm");
		*p = 0;
		gm_item(key, lab, right);
	}
	if (s.ndev == 0 && note == NULL) gm_line("No device yet: Scan");
	if (note != NULL) gm_line(note);
	else gm_line("Turn the device on first");
	if (gm_show() < 0) _exit(0);
	s.win = WIN_MAIN;
}

static void w_dev(void)
{
	char l[32], tl[24], *p;
	short lo = 0, hi = 0;
	int m = st.model, t, b;

	(void) sb_temp_limits(m, &lo, &hi);
	/* the battery in the title: seen however far the list scrolls */
	p = put(tl, mname(m));
	if (st.battery != 255) {
		p = putn(put(p, " "), st.battery);
		p = put(p, st.charger ? "% chg" : "%");
	}
	*p = 0;
	gm_win_live("dev", "list", tl, 1);
	if (st.cur != SB_TEMP_NONE) {
		p = put(l, "Now ");
		p = putt(p, st.cur);
		p = put(p, "C");
		*p = 0;
		gm_line(l);
	}
	t = st.target == SB_TEMP_NONE ? lo : st.target;
	t = (t + 5) / 10;
	if (t < (lo + 9) / 10) t = (lo + 9) / 10;
	if (t > hi / 10) t = hi / 10;
	/* a Venty met in boost at its limit does not say its target: no
	 * row to change (a guess would be sent back), until it does */
	if (is_qvap(m) && st.target == SB_TEMP_NONE && st.heater >= 2)
		gm_line(st.heater == 2 ? "Target: ? in Boost"
				       : "Target: ? in Super");
	else gm_int("t", "Target", (lo + 9) / 10, hi / 10, 1, t, "C");
	if (is_qvap(m))
		gm_enum("h", "Heater", st.heater > 3 ? 0 : st.heater,
			"Off|On|Boost|Super");
	else gm_bool("h", "Heater", st.heater != 0);
	if (m == SB_VOLCANO) gm_bool("p", "Pump", st.pump != 0);
	b = st.brightness;
	if (is_qvap(m)) {
		gm_int("b", "Light", 1, 9, 1, b < 1 ? 1 : b > 9 ? 9 : b, "");
	} else {
		gm_int("b", "Light", 0, 100, 10, (b > 100 ? 100 : b) / 10 * 10, "%");
	}
	if (!is_qvap(m)) {
		t = (st.auto_off + 59) / 60;
		gm_int("a", "Auto-off", 1, 120, 1, t < 1 ? 1 : t > 120 ? 120 : t,
		       "min");
	}
	if (is_qvap(m)) {	/* the settings, once the device has told them */
		if (st.boost != SB_TEMP_NONE && st.superboost != SB_TEMP_NONE) {
			gm_int("o", "Boost +", 0, SB_OFF_MAX, 1,
			       st.boost > SB_OFF_MAX ? SB_OFF_MAX : st.boost, "C");
			gm_int("s", "Super +", 0, SB_OFF_MAX, 1, st.superboost
			       > SB_OFF_MAX ? SB_OFF_MAX : st.superboost, "C");
		}
		if (st.boost_keep != 255) gm_bool("k", "Boost stays", st.boost_keep);
		if (st.eco_charge != 255) gm_bool("e", "Eco charge", st.eco_charge);
		if (st.charge_limit != 255)
			gm_bool("c", "Charge to 90%", st.charge_limit);
		if (st.vibration != 255) gm_bool("v", "Vibration", st.vibration);
		if (st.boost_vis != 255) gm_bool("z", "Boost shown", st.boost_vis);
	}
	if (m != SB_VOLCANO) gm_action("f", "Find device");
	if (note != NULL) gm_line(note);
	else if (st.heater == 0) gm_line("Heater off");
	else if (st.heater >= 2 && st.setpoint != SB_TEMP_NONE) {
		/* boost: it heats past the target, say to what */
		p = put(l, st.heater == 2 ? "Boost " : "Super ");
		p = putt(p, st.setpoint);
		p = put(p, st.ready ? "C ready" : "C heating");
		*p = 0;
		gm_line(l);
	} else gm_line(st.ready ? "Ready" : "Heating...");
	if (gm_show() < 0) _exit(0);
	s.win = WIN_DEV;
	s.dirty = 0;
	s.draw_at = now_ms();
}

static void redraw(void)
{
	if (s.win == WIN_DEV) w_dev();
	else w_main();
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
	n = sbg_scan(&g, SCAN_MS, dev, SBG_MAXDEV);
	(void) gm_busy(0);
	if (n == SBG_CANCEL) {
		note = NULL;
		return;
	}
	if (n < 0) {
		note = "Scan failed: Bluetooth on?";
		return;
	}
	s.ndev = (char) n;
	note = n == 0 ? "None heard: is it on?" : NULL;
}

static int connect_dev(int i)
{
	unsigned vh;
	int r;

	note = "Connecting...";
	w_main();
	(void) gm_busy(1);
	r = sbg_connect(&g, dev[i].addr, CONNECT_MS);
	g.cancelfd = -1;	/* a key never cuts a write or a read short */
	if (r != 0) {
		(void) gm_busy(0);
		g.cancelfd = GM_EVFD;
		note = r == SBG_CANCEL ? NULL : "No answer";
		return -1;
	}
	sb_init(&st, dev[i].model);
	memset(hh, 0, sizeof hh);
	nhandle = 0;
	g.notify = on_notify;
	if (sb_notify_uuid(st.model, nuuid) == 1) {
		if (handle_of(nuuid, &vh) != 0 || sbg_subscribe(&g, vh) != 0) {
			(void) gm_busy(0);
			sbg_disconnect(&g);
			g.cancelfd = GM_EVFD;
			note = "Not a S&B device?";
			return -1;
		}
		nhandle = vh;
	}
	update(1);
	if (is_qvap(st.model)) ask_settings();
	(void) gm_busy(0);
	if (g.conn == SBG_NOCONN) {
		g.cancelfd = GM_EVFD;
		note = "Link lost";
		return -1;
	}
	s.sel = (char) i;
	s.pend = 0;
	s.ready0 = 0;
	s.poll_at = now_ms() + POLL_MS;
	note = NULL;
	return 0;
}

static void leave_dev(void)
{
	if (g.conn != SBG_NOCONN) {
		(void) gm_busy(1);
		sbg_disconnect(&g);
		(void) gm_busy(0);
	}
	g.cancelfd = GM_EVFD;
	s.win = WIN_MAIN;
}

/*===========================================================================*
 *				Events					     *
 *===========================================================================*/
static void submit(char **f)
{
	char *k, *v;
	int i, val;

	for (i = 2; f[i] != NULL && i < GM_FIELDS; i++) {
		k = gm_kv(f[i], &v);
		if (k == NULL || v == NULL) continue;
		val = 0;
		while (*v >= '0' && *v <= '9') val = val * 10 + (*v++ - '0');
		switch (k[0]) {
		case 't': s.w_target = (short) (val * 10); s.pend |= P_TARGET; break;
		case 'h': s.w_heater = (unsigned char) (val > 3 ? 0 : val);
			  s.pend |= P_HEATER; break;
		case 'p': s.w_pump = (unsigned char) (val != 0); s.pend |= P_PUMP; break;
		case 'b': s.w_light = (unsigned char) (val > 100 ? 100 : val);
			  s.pend |= P_LIGHT; break;
		case 'a': s.w_auto = (unsigned short) (val < 1 ? 60 : val * 60);
			  s.pend |= P_AUTO; break;
		default: {
			const char *c = strchr(setkey, k[0]);

			if (c == NULL || k[0] == 0) break;
			s.w_set[c - setkey] = (unsigned char) (val > 255 ? 255 : val);
			s.pset |= (unsigned char) (1 << (c - setkey));
			s.pend |= P_SET;
		}
		}
	}
	s.edit_at = now_ms();
}

static void ok(const char *win, const char *k)
{
	int i;

	if (strcmp(win, "main") == 0) {
		if (strcmp(k, "scan") == 0) do_scan();
		else if (k[0] == 'd' && k[1] != 0 && (i = k[1] - 'a') >= 0
			 && i < s.ndev) {
			if (connect_dev(i) == 0) {
				w_dev();
				return;
			}
		}
		w_main();
	} else if (strcmp(win, "dev") == 0) {
		if (strcmp(k, "f") == 0) {
			s.pend |= P_FIND;
			s.edit_at = now_ms() - COALESCE_MS;	/* at once */
			note = "Find sent";
			w_dev();
		}
	}
}

/* Between events, while connected: what is due. */
static void tick(void)
{
	long t = now_ms();
	int was_ready;

	if (s.win != WIN_DEV) return;
	if (!sbg_pump(&g, 0)) {
		note = "Link lost";
		g.cancelfd = GM_EVFD;
		s.win = WIN_MAIN;
		w_main();
		return;
	}
	if (s.pend != 0 && t - s.edit_at >= COALESCE_MS) flush();
	if (t >= s.poll_at && s.pend == 0) {
		update(0);
		s.poll_at = t + (is_qvap(st.model) ? POLL_MS : READ_MS);
		if (g.conn == SBG_NOCONN) return;
	}
	/* the setpoint reached: once, with a notice (R16.4.5, in the app) */
	was_ready = s.ready0;
	s.ready0 = (char) (st.heater != 0 && st.ready);
	if (s.ready0 && !was_ready) {
		notify("Ready");
		s.dirty = 1;
	}
	if (s.dirty && s.pend == 0 && t - s.edit_at >= EDIT_MS
	    && t - s.draw_at >= 500)
		w_dev();
}

int main(int argc, char **argv)
{
	char buf[128], ev[128], *f[GM_FIELDS];
	struct pollfd p;
	int n, tmo;

	(void) argv;
	sbg_init(&g, -1, GM_EVFD);
	g.fd = -1;
	sb_init(&st, SB_UNKNOWN);
	if (argc != 1 || gm_init(buf, sizeof buf) < 0) {
		(void) write(2, "sbctl: start it from the launcher\n", 34);
		return 1;
	}
	w_main();
	for (;;) {
		if (!gm_pending(ev)) {
			p.fd = GM_EVFD;
			p.events = POLLIN;
			p.revents = 0;
			tmo = s.win == WIN_DEV ? TICK_MS : -1;
			n = poll(&p, 1, tmo);
			if (n == 0 || (n < 0 && errno == EINTR)) {
				tick();
				continue;
			}
			if (n < 0 || !(p.revents & (POLLIN | POLLHUP))) continue;
		}
		switch (gm_event(ev, sizeof ev, f, GM_FIELDS)) {
		case GM_OK:
			if (f[1] != NULL && f[2] != NULL) ok(f[1], f[2]);
			break;
		case GM_SUBMIT:
			if (f[1] != NULL && strcmp(f[1], "dev") == 0) submit(f);
			break;
		case GM_BACK:
			if (s.win == WIN_DEV) leave_dev();
			note = NULL;
			redraw();
			break;
		case GM_PAGE:
		case GM_REDRAW:
			redraw();
			break;
		case GM_CLOSE:
			leave_dev();
			return 0;
		}
		if (s.win == WIN_DEV) tick();
	}
}
