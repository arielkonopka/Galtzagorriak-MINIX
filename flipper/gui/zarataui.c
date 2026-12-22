/* SPDX-License-Identifier: GPL-3.0-or-later
 * zarataui - Zarata ("the noise"): listens to the radio noise of the
 * CC1101 at one frequency, draws it as a delay portrait and can record it.
 *
 * The maths and the log format are src/lib/zarata (host-tested).  The
 * radio is /dev/subghz as Spectrum reads it: a read takes about 30 ms and
 * gives the RSSI at its start, so, with the 10 ms pause after each (the other programs run then), there are
 * about 25 readings a second.
 * Receive only; nothing here transmits.
 *
 *	frequency list	Up/Down choose, OK listen, Back leave
 *	portrait	the point (x(t - tau), x(t)) of the last 128 readings
 *			(older reading across, newer up), the newest as a
 *			cross.  Left/Right tau -/+1, Up/Down tau +/-10 (1..100).
 *			OK starts and stops the recording, Back stops it and
 *			goes back to the list.
 *	recording	/home/flipper/zarata/Z000.zrs, Z001.zrs ...: the ZRS1
 *			log (docs/manual/zarata.md).  Readings go to the card
 *			256 at a time, so the card is written about once in 9 s.
 *
 * Survey (long acquisition): every minute or every ten minutes the radio
 * listens for a 10 s window, one 8-byte record (min, p10, median, p90,
 * max, battery temperature and voltage, USB flags) goes to
 * /home/flipper/zarata/Snnn.zrs (the ZRS2 log) and the radio sleeps
 * until the next window.  Back stops it.
 *
 * The phone link (docs/manual/zarata.md): the app also serves the Zarata GATT
 * service (src/lib/zarata/zaratagatt.c) through a pair of FIFOs that the BLE
 * side (a daemon over raw HCI) opens; without them nothing changes.  A
 * client can start the stream (it records the same log), and can send a
 * picture back that is drawn straight into the screen: the "Phone picture"
 * view.  It shows "Waiting for a picture" until the first frame, and Back
 * returns to the local portrait.
 *
 * RAM: the ring (128 B), the 256 B write buffer, the link's 264 B and
 * state (about 90 B) and gui.c's frame buffer.
 */
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/times.h>
#include <sys/wait.h>
#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>	/* rename() */
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "gui.h"
#include "specmath.h"
#include "zaratacore.h"
#include "zaratagatt.h"
#include <errno.h>
#include <poll.h>
#include <sys/stat.h>

#define HOME		"/home/flipper"
#define ZDIR		"/home/flipper/zarata"
#define HINT_Y		58
#define BOX_TOP		9
#define BOX_H		46		/* rows 9..54, the rule at 56 */
#define DRAW_EVERY	3		/* readings between two redraws */
#define REC_BUF		256
#define POWER		"/dev/power"
#define WINDOW_S	10
#define PAUSE_MS	10		/* between two readings: the others run */
#define SURVEY_FLUSH	10		/* records between two writes to the card */
#define LINK_UP		"/tmp/zarata.up"	/* app -> bridge */
#define LINK_DN		"/tmp/zarata.dn"	/* bridge -> app */

static const struct { const char *name; unsigned long hz; } freqs[] = {
	{ "433.920 MHz  EU SRD", 433920000UL },
	{ "868.300 MHz  EU SRD", 868300000UL },
	{ "315.000 MHz  US", 315000000UL },
	{ "915.000 MHz  US", 915000000UL },
};
#define NFREQ	((int) (sizeof freqs / sizeof freqs[0]))

static int sg = -1;			/* /dev/subghz */
static struct zr_live live;
static int tau = 4;
static int rec = -1;			/* the log's fd, -1: not recording */
static unsigned long rec_n;		/* readings in the log */
static long rec_t0;			/* ticks at the start */
static unsigned char rbuf[REC_BUF];
static int rlen;
static struct zg zg;			/* the GATT service */
static int up = -1, dn = -1;		/* the link's FIFOs, -1: no bridge */
static unsigned char lbuf[264];		/* bytes of the down FIFO not used yet */
static unsigned llen;
static unsigned long cur_hz;		/* the frequency listened to */
static int phone;			/* 1: the Phone picture view */
static int pic;				/* 1: a frame has arrived in it */
static int newnote;			/* a note the loop shows (from a client) */

static long now(void)
{
	struct tms t;

	return (long) times(&t);
}

static char *num(char *p, unsigned long v)
{
	char t[12];
	int i = 0;

	do { t[i++] = (char) ('0' + v % 10); v /= 10; } while (v != 0);
	while (i > 0) *p++ = t[--i];
	return p;
}

/* ---- the radio ---- */

/* Tune; 1 if the radio took it. */
static int tune(unsigned long hz)
{
	char t[16];
	int i = (int) sizeof t, n;

	if (sg < 0) return 0;
	t[--i] = 0;
	do { t[--i] = (char) ('0' + hz % 10); hz /= 10; } while (hz != 0);
	n = (int) sizeof t - 1 - i;
	return write(sg, t + i, n) == n;
}

/* One reading, as the log keeps it; ZR_NODATA when the radio gave none. */
static int reading(void)
{
	char t[40];
	int n, v;

	lseek(sg, 0L, SEEK_SET);
	n = read(sg, t, sizeof t);
	/* the kernel holds its device task for the 30 ms of the read: a pause
	 * lets the other programs run (a console command starved without it) */
	(void) poll((struct pollfd *) 0, 0, PAUSE_MS);
	if (n <= 0) return ZR_NODATA;
	if (!zr_parse(t, n, &v)) return ZR_NODATA;
	return zr_sample(v);
}

/* ---- the recording ---- */

static void rec_flush(void)
{
	if (rec >= 0 && rlen > 0) (void) write(rec, rbuf, rlen);
	rlen = 0;
}

static void rec_head(unsigned long hz, unsigned ms)
{
	struct zr_head h;
	unsigned char b[ZR_HDR];

	h.freq = (uint32_t) hz;
	h.interval_ms = (uint16_t) ms;
	h.flags = 0;
	h.start = (uint32_t) time(NULL);
	if (h.start < 1700000000UL) h.start = 0;	/* the clock was never set */
	zr_head_put(b, &h);
	(void) write(rec, b, ZR_HDR);
	if (ms == 0) zg_put(&zg, b, ZR_HDR);	/* the start: the stream's first bytes */
}

/* Open the first free Z000.zrs ... Z999.zrs; 0, or -1 (no card, full). */
static int rec_open_as(unsigned long hz, char prefix, const unsigned char *head, int hn)
{
	char name[40], *p;
	int i;

	mkdir(HOME, 0755);
	mkdir(ZDIR, 0755);
	for (i = 0; i < 1000; i++) {
		p = name;
		strcpy(p, ZDIR "/Z");
		name[sizeof ZDIR] = prefix;
		p += strlen(p);
		*p++ = (char) ('0' + i / 100);
		*p++ = (char) ('0' + i / 10 % 10);
		*p++ = (char) ('0' + i % 10);
		strcpy(p, ".zrs");
		if ((rec = open(name, O_RDWR | O_CREAT | O_EXCL, 0644)) >= 0)
			break;
	}
	if (rec < 0) return -1;
	if (head != NULL) (void) write(rec, head, hn);
	else rec_head(hz, 0);
	rec_n = 0;
	rlen = 0;
	rec_t0 = now();
	return 0;
}

static int rec_open(unsigned long hz)
{
	return rec_open_as(hz, 'Z', NULL, 0);
}

static void rec_close(unsigned long hz)
{
	long ms;

	if (rec < 0) return;
	rec_flush();
	if (rec_n > 0) {		/* the measured interval into the header */
		ms = (now() - rec_t0) * 1000L / CLK_TCK / (long) rec_n;
		if (ms > 65535L) ms = 65535L;
		lseek(rec, 0L, SEEK_SET);
		rec_head(hz, (unsigned) ms);
	}
	close(rec);
	rec = -1;
}

static void rec_put(int v)
{
	unsigned char c = (unsigned char) (signed char) v;

	zg_put(&zg, &c, 1);
	rbuf[rlen++] = c;
	rec_n++;
	if (rlen == REC_BUF) rec_flush();
}

/* ---- the phone link ---- */

static int link_notify(void *c, const uint8_t *b, unsigned n)
{
	unsigned char r[2 + 4 + ZG_CHUNK];

	(void) c;
	if (up < 0 || n > sizeof r - 2) return -1;
	r[0] = ZG_CH_STREAM;
	r[1] = (unsigned char) n;
	memcpy(r + 2, b, n);
	return write(up, r, 2 + n) == (int) (2 + n) ? 0 : -1;	/* EAGAIN: lost */
}

static int link_start(void *c, uint32_t hz)
{
	(void) c;
	if (!sp_in_band(hz) || !tune(hz)) return 0;
	cur_hz = hz;
	if (rec >= 0) rec_close(hz);
	if (rec_open(hz) < 0) return 0;
	zr_live_init(&live);
	return 1;
}

static void link_stop(void *c)
{
	(void) c;
	if (rec >= 0) rec_close(cur_hz);
	newnote = 1;
}

/* Log bytes from off: the write buffer first goes to the card. */
static int link_reread(void *c, uint32_t off, uint8_t *b, unsigned n)
{
	long pos;
	int r;

	(void) c;
	if (rec < 0) return 0;
	rec_flush();
	pos = lseek(rec, 0L, SEEK_CUR);
	if (lseek(rec, (long) off, SEEK_SET) < 0) return 0;
	r = read(rec, b, n);
	lseek(rec, pos, SEEK_SET);
	return r < 0 ? 0 : r;
}

static void show_clear(void *c) { (void) c; gui_clear(); pic = 1; phone = 1; }
static void show_pixel(void *c, int x, int y) { (void) c; gui_pixel(x, y, 1); }

static void show_bits(void *c, unsigned off, const uint8_t *b, unsigned n)
{
	unsigned i, x, y, bit;

	(void) c;
	for (i = 0; i < n; i++, off++)
		for (bit = 0; bit < 8; bit++) {
			x = off % 128;
			y = off / 128 * 8 + bit;
			gui_pixel((int) x, (int) y, b[i] >> bit & 1);
		}
	pic = 1;
	phone = 1;
}

static void show_text(void *c, const char *t)
{
	(void) c;
	gui_fill(0, HINT_Y - 1, GUI_W - 1, 63, 0);
	gui_text(1, HINT_Y, t, 0);
}

static void show_present(void *c)
{
	(void) c;
	pic = 1;
	phone = 1;
	gui_flush();
}

static const struct zg_ops gops = {
	NULL, link_notify, link_start, link_stop, link_reread,
	show_clear, show_pixel, show_bits, show_text, show_present
};

/* Open the bridge's FIFOs, if it made them. */
static void bridge(int on);
static char phone_on;			/* the Bluetooth side runs (off at every start) */
/* What the user allowed when switching Phone link on (the user,
 * 2026-12-22): these work without asking for as long as the link is on;
 * the rest asks on the screen as before.  Empty at every switch on. */
#define G_SHELL	1
#define G_READ	2
#define G_WRITE	4
#define G_TOOLS	8
#define G_CLOCK	16
static unsigned char pre;
static long link_seen;			/* ticks when the bridge was last heard */

/* The bridge tells its state every 2 s.  With Phone link on and nothing
 * heard for 5 s, the app and the bridge are not on the same FIFOs (a bridge
 * that ended, or was started again, behind the app's back: #714): let go of
 * them, start the bridge if none listens, and open them again by name. */
static void link_watch(void)
{
	int k;

	if (!phone_on || now() - link_seen < 5 * CLK_TCK) return;
	if (dn >= 0) close(dn);
	if (up >= 0) close(up);
	dn = up = -1;
	llen = 0;
	link_seen = now();
	if ((k = open("/tmp/blezarata", O_WRONLY | O_NONBLOCK)) >= 0) close(k);
	else bridge(1);
}

static void link_open(void)
{
	struct stat st;

	if (dn >= 0) return;		/* kept from the menu */
	if (stat(LINK_DN, &st) < 0 || !S_ISFIFO(st.st_mode)) return;
	dn = open(LINK_DN, O_RDONLY | O_NONBLOCK);
	up = open(LINK_UP, O_WRONLY | O_NONBLOCK);	/* ENXIO: nobody reads */
	if (dn < 0 || up < 0) {
		if (dn >= 0) close(dn);
		if (up >= 0) close(up);
		dn = up = -1;
	}
}

static void files_gone(void);
static void files_step(void);
static int files_request(const unsigned char *d, unsigned dl);
static void tool_say(int code, const char *t);
static int clock_request(const unsigned char *d, unsigned dl);
static void clock_step(void);
static int files_busy(void);

/* Take what the bridge sent; 1 if the phone view needs a redraw.  The files
 * are served here too, beside the stream. */
static int link_poll(void)
{
	const unsigned char *d;
	int n, r, ch, was = zg.connected;
	unsigned used, at, dl;

	link_watch();
	link_open();
	if (dn < 0) return 0;
	n = read(dn, lbuf + llen, sizeof lbuf - llen);
	if (n <= 0) return 0;			/* EAGAIN: nothing */
	link_seen = now();
	llen += (unsigned) n;
	used = zg_feed(&zg, lbuf, llen);
	for (at = 0; at < used && (r = zg_rec_next(lbuf + at, used - at, sizeof lbuf,
						   &ch, &d, &dl)) > 0; at += (unsigned) r)
		if (ch == ZG_CH_FILES) (void) files_request(d, dl);
		else if (ch == ZG_CH_CLOCK) (void) clock_request(d, dl);
		else if (ch == ZG_CH_TOOL && dl >= 1 && d[0] == 'R')
			tool_say(EBUSY, NULL);	/* the readers wait for the radio */
	llen -= used;
	memmove(lbuf, lbuf + used, llen);
	if (zg.connected && !was) { phone = 1; pic = 0; }
	if (!zg.connected && was) {
		files_gone();
		phone = 0;
		pic = 0;
		if (rec >= 0) rec_close(cur_hz);
	}
	return 1;
}

/* ---- drawing ---- */

static void draw(unsigned long hz, int dbm, const char *note)
{
	char s[40], *p;
	int k, x, y, nx, ny;

	gui_clear();
	gui_title("ZARATA");
	p = s;
	sp_mhz(p, hz);
	p += strlen(p);
	strcpy(p, " MHz");
	gui_text(GUI_W - 1 - (int) strlen(s) * 4, 1, s, 1);
	for (k = 0; zr_live_xy(&live, k, tau, GUI_W, BOX_H, &x, &y); k++)
		gui_pixel(x, BOX_TOP + y, 1);
	if (zr_live_xy(&live, 0, tau, GUI_W, BOX_H, &nx, &ny)) {
		gui_hline(nx - 2, nx + 2, BOX_TOP + ny, 1);
		gui_vline(nx, BOX_TOP + ny - 2, BOX_TOP + ny + 2, 1);
	}
	gui_hline(0, GUI_W - 1, HINT_Y - 2, 1);
	p = s;
	if (note != NULL) strcpy(p, note);
	else if (rec >= 0) {
		strcpy(p, "REC ");
		p = num(p + 4, rec_n);
		strcpy(p, zg.streaming ? "  phone" : "  OK Stop");
	} else {
		strcpy(p, "</> tau ");
		p = num(p + 8, (unsigned long) tau);
		strcpy(p, " ^/v x10 OK Rec");
	}
	gui_text(1, HINT_Y, s, 0);
	if (dbm != ZR_NODATA) {		/* the newest reading, bottom right */
		p = s;
		*p++ = '-';
		p = num(p, (unsigned long) -dbm);
		*p = 0;
		gui_text(GUI_W - 1 - (int) strlen(s) * 4, HINT_Y, s, 0);
	}
	gui_flush();
}

/* The Phone picture before the first frame. */
static void draw_wait(void)
{
	gui_clear();
	gui_title("PHONE PICTURE");
	gui_center(24, "Connected", 0);
	gui_center(32, "Waiting for a picture", 0);
	gui_hline(0, GUI_W - 1, HINT_Y - 2, 1);
	gui_text(1, HINT_Y, "Back  Portrait", 0);
	gui_flush();
}

/* ---- the portrait ---- */

static void portrait(unsigned long hz)
{
	int k, dbm = ZR_NODATA, n = 0, bad = 0, redraw;
	long note_end = 0;
	const char *note = NULL;

	zr_live_init(&live);
	cur_hz = hz;
	zg_init(&zg, &gops);
	phone = pic = newnote = 0;
	if (!tune(hz)) {
		draw(hz, dbm, "The radio refused this");
		gui_key();
		return;
	}
	link_open();
	for (;;) {
		dbm = reading();
		if (dbm == ZR_NODATA) {
			if (++bad > 30) break;	/* a radio that went away */
		} else bad = 0;
		zr_live_push(&live, (int8_t) dbm);
		if (rec >= 0) rec_put(dbm);
		redraw = link_poll();
		if (newnote) {
			newnote = 0;
			note = "Saved";
			note_end = now() + 2 * CLK_TCK;
		}
		files_step();
		clock_step();
		if (note != NULL && now() - note_end >= 0) note = NULL;
		if (phone) {
			if (redraw && !pic) draw_wait();
		} else if (++n % DRAW_EVERY == 0)
			draw(cur_hz, dbm, note);
		k = gui_key_nowait();
		if (k == 0) continue;
		if (phone) {		/* the picture: only Back means anything */
			if (k == KEY_BACK) { phone = 0; draw(cur_hz, dbm, note); }
			continue;
		}
		if (k == KEY_BACK) break;
		if (k == KEY_LEFT && tau > 1) tau--;
		if (k == KEY_RIGHT && tau < ZR_TAU_MAX) tau++;
		if (k == KEY_UP) tau = tau + 10 > ZR_TAU_MAX ? ZR_TAU_MAX : tau + 10;
		if (k == KEY_DOWN) tau = tau - 10 < 1 ? 1 : tau - 10;
		if (k == KEY_OK && zg.streaming) {
			note = "The phone is recording";
			note_end = now() + 2 * CLK_TCK;
		} else if (k == KEY_OK) {
			if (rec >= 0) {
				rec_close(cur_hz);
				note = "Saved";
			} else if (rec_open(cur_hz) < 0)
				note = "No card or full";
			else
				note = NULL;
			note_end = now() + 2 * CLK_TCK;
		}
		draw(cur_hz, dbm, note);
	}
	zg_end(&zg);
	rec_close(cur_hz);
	/* the link stays open: the menus listen for the phone's start */
	(void) write(sg, "0", 1);		/* the radio sleeps */
}

/* ---- the survey ---- */

static const struct { const char *name; unsigned period; } modes[] = {
	{ "Live portrait", 0 },
	{ "Survey, a window a minute", 60 },
	{ "Survey, one in ten minutes", 600 },
};
#define NMODE	((int) (sizeof modes / sizeof modes[0]))

/* The battery's temperature (half degrees), voltage code and flags, as
 * /dev/power tells; a missing device leaves them at zero. */
static void power_read(struct zr_rec *r)
{
	char t[200];
	int fd, n, v;

	r->temp_half = 0;
	r->mv8 = 0;
	if ((fd = open(POWER, O_RDONLY)) < 0) return;
	n = read(fd, t, sizeof t);
	close(fd);
	if (n <= 0) return;
	if (zr_key(t, n, "temp=", &v)) r->temp_half = zr_temp_half(v);
	if (zr_key(t, n, "mv=", &v)) r->mv8 = zr_mv_enc(v);
	if (zr_key(t, n, "usb=", &v) && v) r->flags |= ZR2_F_USB;
	if (zr_key(t, n, "chg=", &v) && v) r->flags |= ZR2_F_CHG;
}

static void survey_draw(unsigned long hz, unsigned period, const struct zr_rec *r,
			const char *state)
{
	char s[40], *p;
	int y = 12;

	gui_clear();
	gui_title("SURVEY");
	p = s;
	sp_mhz(p, hz);
	p += strlen(p);
	strcpy(p, " MHz");
	gui_text(GUI_W - 1 - (int) strlen(s) * 4, 1, s, 1);
	p = s;
	strcpy(p, "Records ");
	p = num(p + 8, rec_n);
	strcpy(p, period == 60 ? "  every 1 min" : "  every 10 min");
	gui_text(2, y, s, 0);
	if (rec_n > 0 && !(r->flags & ZR2_F_NONE)) {
		p = s;
		strcpy(p, "Last  -");
		p = num(p + 7, (unsigned long) -r->min);
		strcpy(p, " / -");
		p = num(p + 4, (unsigned long) -r->med);
		strcpy(p, " / -");
		p = num(p + 4, (unsigned long) -r->max);
		strcpy(p, " dBm");
		gui_text(2, y + 10, s, 0);
	}
	if (rec_n > 0) {
		int h = r->temp_half;

		p = s;
		strcpy(p, "Battery ");
		p += 8;
		if (h < 0) { *p++ = '-'; h = -h; }
		p = num(p, (unsigned long) (h / 2));
		strcpy(p, h % 2 ? ".5 C  " : ".0 C  ");
		p = num(p + 6, (unsigned long) zr_mv_dec(r->mv8));
		strcpy(p, " mV");
		gui_text(2, y + 20, s, 0);
	}
	gui_text(2, y + 30, state, 0);
	gui_hline(0, GUI_W - 1, HINT_Y - 2, 1);
	gui_text(1, HINT_Y, "Back  Stop and save", 0);
	gui_flush();
}

/* Wait ms or until a key; 1 on Back. */
static int pause_ms(long ms)
{
	struct gui_in in;
	int k;

	memset(&in, 0, sizeof in);
	k = gui_input(&in, 0, (int) ms);
	return k == KEY_BACK;
}

static void survey(unsigned long hz, unsigned period)
{
	struct zr_hist hist;
	struct zr_rec r;
	struct zr_head2 h;
	unsigned char hb[ZR_HDR], rb[ZR2_REC];
	int i, pend = 0, stop = 0, dbm;
	long t_end, left;

	memset(&r, 0, sizeof r);
	h.freq = (uint32_t) hz;
	h.period_s = (uint16_t) period;
	h.window_s = WINDOW_S;
	h.start = (uint32_t) time(NULL);
	if (h.start < 1700000000UL) h.start = 0;
	zr_head2_put(hb, &h);
	if (rec_open_as(hz, 'S', hb, ZR_HDR) < 0) {
		survey_draw(hz, period, &r, "No card or full");
		gui_key();
		return;
	}
	while (!stop) {
		survey_draw(hz, period, &r, "Listening...");
		zr_hist_clear(&hist);
		memset(&r, 0, sizeof r);
		if (tune(hz)) {
			t_end = now() + WINDOW_S * CLK_TCK;
			for (i = 0; now() - t_end < 0; i++) {
				dbm = reading();
				zr_hist_add(&hist, (int8_t) dbm);
				if (i % 20 == 19 && gui_key_nowait() == KEY_BACK) {
					stop = 1;
					break;
				}
			}
		}
		(void) write(sg, "0", 1);		/* the radio sleeps */
		if (stop) break;			/* a window cut short is lost */
		zr_hist_sum(&hist, &r);
		power_read(&r);
		zr_rec_put(rb, &r);
		memcpy(rbuf + rlen, rb, ZR2_REC);
		rlen += ZR2_REC;
		rec_n++;
		if (++pend >= SURVEY_FLUSH) { rec_flush(); pend = 0; }
		for (left = (long) period - WINDOW_S; left > 0 && !stop; left--) {
			if (left % 10 == 0 || left == (long) period - WINDOW_S)
				survey_draw(hz, period, &r, "Next window in ...");
			stop = pause_ms(1000);
		}
	}
	rec_flush();
	if (rec >= 0) { close(rec); rec = -1; }
}

/* ---- a shell for the phone ---- */

static void shell_say(const char *t)
{
	unsigned char r[2 + ZG_CHUNK];
	unsigned n = (unsigned) strlen(t);

	if (up < 0 || n > ZG_CHUNK) return;
	r[0] = ZG_CH_SHELL; r[1] = (unsigned char) n;
	memcpy(r + 2, t, n);
	(void) write(up, r, 2 + n);
}

static void shell_screen(const char *a, const char *b, const char *hint)
{
	gui_clear();
	gui_title("PHONE SHELL");
	gui_center(20, a, 0);
	gui_center(30, b, 0);
	gui_hline(0, GUI_W - 1, HINT_Y - 2, 1);
	gui_text(1, HINT_Y, hint, 0);
	gui_flush();
}

/* The phone asked for a shell (the user, 2026-12-15: to show that this is
 * a Unix).  Nothing starts before OK here: the link asks for no passkey,
 * so the one holding the Flipper decides.  The shell is /bin/sh as this
 * app's user (not root), its input and output on two pipes that are moved
 * to and from the link; Back, the phone going away or the shell's own end
 * ends it. */
/* What the phone may run through ZG_CH_TOOL: the Flipper's own readers'
 * commands, and nothing else.  The words go to the program as they are, no
 * shell reads them. */
static const char *const tools[] = { "rfid", "ikey", "ir", "gpio", "nfc" };
static char tool_line[ZG_CHUNK];	/* the request that waits for relay() */
static char tools_ok;			/* this phone was allowed */

/* 'O' and a text, 'Z' and a status, or (code < 0) 'S': the tool started. */
/* ---- the clock, for the phone (ZG_CH_CLOCK) ----
 * The phone compares the Flipper's clock with its own, now and then, and
 * so finds how the clock drifts; it may also set it.  The time is told as
 * the second changes, so the phone knows it closer than a second. */
static char clock_ok;			/* this phone may set the clock */
static char clock_wait;			/* a Q waits for the second to change */
static time_t clock_was;

static void clock_say(int what, unsigned long v, unsigned n)
{
	unsigned char b[7];

	b[0] = ZG_CH_CLOCK; b[1] = (unsigned char) (1 + n);
	b[2] = (unsigned char) what;
	b[3] = (unsigned char) v; b[4] = (unsigned char) (v >> 8);
	b[5] = (unsigned char) (v >> 16); b[6] = (unsigned char) (v >> 24);
	if (up >= 0) (void) write(up, b, 3 + n);
}

static void clock_step(void)
{
	time_t tick = time((time_t *) 0);

	if (!clock_wait || tick == clock_was) return;
	clock_wait = 0;
	/* the link carries 32 unsigned bits of it: good until 2106 */
	clock_say('T', (unsigned long) tick, 4);	/* timecheck: ok */
}

/* A request of the phone; 1 if the screen was used to ask. */
static int clock_request(const unsigned char *d, unsigned dl)
{
	time_t want, off, came = time((time_t *) 0);
	int asked = 0, k, i;

	if (dl == 1 && d[0] == 'Q') {
		clock_was = time((time_t *) 0);
		clock_wait = 1;
	}
	if (dl != 5 || d[0] != 'S') return 0;
	if (!clock_ok) {
		shell_screen("The phone asks to set", "the Flipper's clock",
			     "OK Allow  Back Refuse");
		asked = 1;
		for (;;) {
			k = gui_key();
			if (k == KEY_OK) break;
			if (k == KEY_BACK || k == 0) {
				clock_say('Z', (unsigned long) EACCES, 1);
				return 1;
			}
		}
		clock_ok = 1;
	}
	want = (time_t) ((unsigned long) d[1] | (unsigned long) d[2] << 8
		| (unsigned long) d[3] << 16 | (unsigned long) d[4] << 24);
	want += time((time_t *) 0) - came;	/* the time the asking took */
	/* to the bridge: it is root's */
	clock_say('S', (unsigned long) want, 4);	/* timecheck: ok */
	for (i = 0; i < 20; i++) {	/* set?  the phone is told what became of it */
		(void) poll((struct pollfd *) 0, 0, 50);
		off = time((time_t *) 0) - want;
		if (off >= -1 && off <= 2) break;
	}
	clock_say('Z', (unsigned long) (i < 20 ? 0 : EPERM), 1);
	return asked;
}

static void tool_say(int code, const char *t)
{
	unsigned char b[2 + ZG_CHUNK];
	unsigned n = t != NULL ? (unsigned) strlen(t) : 1;

	if (up < 0 || n > ZG_CHUNK - 1) return;
	b[0] = ZG_CH_TOOL; b[1] = (unsigned char) (1 + n);
	b[2] = (unsigned char) (t != NULL ? 'O' : code < 0 ? 'S' : 'Z');
	if (t != NULL) memcpy(b + 3, t, n);
	else b[3] = (unsigned char) code;
	(void) write(up, b, 3 + n);
}

/* A program for the phone, its output sent as it comes: the shell (tool
 * NULL; the phone's bytes are its input) or one of tools[] with its
 * arguments (ZG_CH_TOOL: 'R' line starts it, 'O' bytes its output, 'Z'
 * status its end, 'X' from the phone stops it).  Asked on the Flipper's own
 * screen first: the shell every time, the tools once for each phone. */
static void relay(char *tool)
{
	unsigned char b[2 + ZG_CHUNK];
	const uint8_t *d;
	char *argv[14], path[24];
	unsigned dl, used, bn = 0, i, head = tool != NULL ? 3 : 2;
	int in[2], out[2], k, n, r, ch, st, busy, over = 0, argc = 0;
	pid_t p;

	if (tool != NULL) {
		for (; *tool != 0 && argc < 13; ) {	/* its words */
			while (*tool == ' ') *tool++ = 0;
			if (*tool == 0) break;
			argv[argc++] = tool;
			while (*tool != 0 && *tool != ' ') tool++;
		}
		argv[argc] = NULL;
		for (i = 0; argc > 0 && i < sizeof tools / sizeof tools[0]; i++)
			if (strcmp(argv[0], tools[i]) == 0) break;
		if (argc == 0 || i == sizeof tools / sizeof tools[0]) {
			tool_say(126, NULL);	/* not one of ours */
			return;
		}
		strcpy(path, "/bin/");
		strcat(path, argv[0]);
	}
	if (tool == NULL ? !(pre & G_SHELL) : !tools_ok) {
		if (tool == NULL)
			shell_screen("The phone asks for a shell", "(it runs as this app's user)",
				     "OK Allow  Back Refuse");
		else
			shell_screen("The phone asks to use", "the Flipper's readers and pins",
				     "OK Allow  Back Refuse");
		for (;;) {
			k = gui_key();
			if (k == KEY_OK) break;
			if (k == KEY_BACK || k == 0) {
				if (tool == NULL) shell_say("[refused on the Flipper]\n");
				else tool_say(EACCES, NULL);
				llen = 0;
				return;
			}
		}
		if (tool != NULL) tools_ok = 1;
	}
	if (pipe(in) < 0) return;
	if (pipe(out) < 0) { close(in[0]); close(in[1]); return; }
	if ((p = fork()) == 0) {
		(void) setsid();	/* its own group: ended as one */
		(void) dup2(in[0], 0); (void) dup2(out[1], 1); (void) dup2(out[1], 2);
		close(in[0]); close(in[1]); close(out[0]); close(out[1]);
		if (up >= 0) close(up);
		if (dn >= 0) close(dn);
		if (sg >= 0) close(sg);
		(void) chdir(tool != NULL ? HOME : "/");
		if (tool != NULL) execv(path, argv);
		else execl("/bin/sh", "sh", "-i", (char *) 0);
		_exit(127);
	}
	close(in[0]); close(out[1]);
	if (p < 0) {
		close(in[1]); close(out[0]);
		if (tool == NULL) shell_say("[no memory for a shell]\n");
		else tool_say(ENOMEM, NULL);
		return;
	}
	(void) fcntl(out[0], F_SETFL, O_NONBLOCK);
	if (tool == NULL) shell_screen("A shell runs for the phone", "", "Back Ends it");
	else {
		shell_screen(argv[0], "runs for the phone", "Back Ends it");
		tool_say(-1, NULL);
	}
	llen = 0;
	while (!over) {
		busy = 0;
		link_watch();
		link_open();
		if (dn >= 0 && (n = read(dn, lbuf + llen, sizeof lbuf - llen)) > 0) {
			link_seen = now();
			llen += (unsigned) n;
			busy = 1;
		}
		for (used = 0; (r = zg_rec_next(lbuf + used, llen - used, sizeof lbuf,
						&ch, &d, &dl)) > 0; used += (unsigned) r) {
			if (tool == NULL && ch == ZG_CH_SHELL && dl == 1 && d[0] == 3)
				(void) kill(-p, SIGINT);	/* ^C: no terminal makes it one */
			else if (tool == NULL && ch == ZG_CH_SHELL && dl > 0)
				(void) write(in[1], d, dl);
			else if (tool != NULL && ch == ZG_CH_TOOL && dl >= 1 && d[0] == 'X')
				over = 1;
			else if (ch == ZG_CH_CLOCK) {
				if (clock_request(d, dl)) {
					if (tool == NULL) shell_screen("A shell runs for the phone", "", "Back Ends it");
					else shell_screen(argv[0], "runs for the phone", "Back Ends it");
				}
			} else if (ch == ZG_CH_FILES) {	/* the files go on beside it */
				if (files_request(d, dl)) {
					if (tool == NULL) shell_screen("A shell runs for the phone", "", "Back Ends it");
					else shell_screen(argv[0], "runs for the phone", "Back Ends it");
				}
			} else if (ch == ZG_CH_STATE && dl == 3 && d[0] == 0) {
				files_gone();
				over = 1;
			}
		}
		if (r < 0) used = llen;
		llen -= used;
		memmove(lbuf, lbuf + used, llen);
		if (bn != 0 && up >= 0 && write(up, b, bn) == (int) bn) bn = 0;
		if (bn == 0) {		/* what the link has not taken waits, the program with it */
			n = read(out[0], b + head, ZG_CHUNK - 2);
			if (n > 0) {
				b[0] = (unsigned char) (tool != NULL ? ZG_CH_TOOL : ZG_CH_SHELL);
				b[1] = (unsigned char) (n + (int) head - 2);
				if (tool != NULL) b[2] = 'O';
				bn = head + (unsigned) n;
				if (up < 0 || write(up, b, bn) == (int) bn) bn = 0;
				busy = 1;
			} else if (n == 0) over = 2;	/* it ended by itself */
		}
		files_step();
		clock_step();
		if (gui_key_nowait() == KEY_BACK) over = 1;
		if (!busy) (void) poll((struct pollfd *) 0, 0, files_busy() || bn != 0 ? 5 : 50);
	}
	close(in[1]); close(out[0]);
	st = 0;
	r = 0;
	if (over != 2) {	/* a tool as Ctrl-C would end it: it puts its reader in order */
		(void) kill(-p, tool != NULL ? SIGINT : SIGHUP);
		for (i = 0; tool != NULL && i < 20 && (r = waitpid(p, &st, WNOHANG)) == 0; i++)
			(void) poll((struct pollfd *) 0, 0, 50);
		if (r == 0) (void) kill(p, SIGKILL);
	}
	if (r <= 0) (void) waitpid(p, &st, 0);
	if (bn != 0 && up >= 0) (void) write(up, b, bn);	/* its last words, if the link takes them */
	if (tool == NULL) shell_say("\n[the shell ended]\n");
	else tool_say(over == 2 && WIFEXITED(st) ? WEXITSTATUS(st) : 255, NULL);
	llen = 0;
}

/* ---- the files, for the phone ----
 * Channel ZG_CH_FILES of the phone link, served while a menu of the app is
 * on the screen, after one OK on the Flipper for each phone that connects
 * (the link asks for no passkey).  The app's user reads: what that user may
 * not read, the phone does not get.  A request is one record:
 *   'L' path   list a directory: 'E' kind ('d' or 'f'), size u32 LE, name
 *              for each entry, then 'Z' status
 *   'G' path   send a file: 'I' size u32 LE, then 'D' bytes ..., then 'Z'
 *              status
 *   'X'        stop what is being sent or taken
 *   'P' path   take a file (asked once more: the phone writes), under the
 *              user's home only: 'A' count u32 LE says it is open, then
 *              'W' bytes ... from the phone, each answered by 'A' with
 *              the bytes taken so far (the phone keeps a few ahead, no
 *              more), then 'C' size u32 LE: the file gets its name if
 *              that many bytes came, and 'Z' status ends it.  Until then
 *              the bytes are in path.part, and a file of that name stays.
 * status is 0 or the errno (13 also when it was refused on the Flipper).
 * A new request ends the one before it. */
static char files_ok;			/* this phone was allowed */
static char files_w;			/* and allowed to write */
static unsigned char fmode;		/* 0 idle, 1 listing, 2 sending a file, 3 taking one */
static unsigned long ftaken;
static DIR *fdir;
static int ffd = -1;
static char fpath[ZG_CHUNK];
static unsigned char fpend[2 + ZG_CHUNK], fpn;	/* a record that waits */

static void files_end(void)
{
	char part[ZG_CHUNK + 8];

	if (fdir != NULL) closedir(fdir);
	if (ffd >= 0) close(ffd);
	if (fmode == 3) {		/* not finished: not kept */
		strcpy(part, fpath);
		strcat(part, ".part");
		(void) unlink(part);
	}
	fdir = NULL;
	ffd = -1;
	fmode = 0;
	fpn = 0;
}

static int files_busy(void)
{
	return fmode != 0 || fpn != 0;
}

static void files_gone(void)
{
	files_end();
	files_ok = (char) ((pre & G_READ) != 0);	/* what was asked goes, */
	files_w = (char) ((pre & G_WRITE) != 0);	/* what was given at */
	tools_ok = (char) ((pre & G_TOOLS) != 0);	/* the switch stays */
	clock_ok = (char) ((pre & G_CLOCK) != 0);
}

static void files_status(int e)
{
	fpend[0] = ZG_CH_FILES; fpend[1] = 2;
	fpend[2] = 'Z'; fpend[3] = (unsigned char) e;
	fpn = 4;
}

static void put32(unsigned char *b, unsigned long v)
{
	b[0] = (unsigned char) v; b[1] = (unsigned char) (v >> 8);
	b[2] = (unsigned char) (v >> 16); b[3] = (unsigned char) (v >> 24);
}

/* The next record of what is being sent, when the link has taken the one
 * before it (a full FIFO: later). */
static void files_step(void)
{
	char full[2 * ZG_CHUNK];
	struct dirent *e;
	struct stat st;
	unsigned l;
	int n;

	if (fpn != 0) {
		if (up < 0) { files_end(); return; }
		if (write(up, fpend, fpn) != (int) fpn) return;
		fpn = 0;
	}
	if (fmode == 1) {
		do {
			if ((e = readdir(fdir)) == NULL) {
				files_end();
				files_status(0);
				return;
			}
		} while (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0);
		l = (unsigned) strlen(e->d_name);
		if (l > ZG_CHUNK - 7) l = ZG_CHUNK - 7;
		strcpy(full, fpath);
		strcat(full, "/");
		strncat(full, e->d_name, ZG_CHUNK - 1);
		st.st_mode = 0; st.st_size = 0;
		(void) stat(full, &st);
		fpend[0] = ZG_CH_FILES; fpend[1] = (unsigned char) (6 + l);
		fpend[2] = 'E'; fpend[3] = S_ISDIR(st.st_mode) ? 'd' : 'f';
		put32(fpend + 4, (unsigned long) st.st_size);
		memcpy(fpend + 8, e->d_name, l);
		fpn = (unsigned char) (8 + l);
	} else if (fmode == 2) {
		n = read(ffd, fpend + 3, ZG_CHUNK - 2);
		if (n <= 0) {
			files_end();
			files_status(n < 0 ? errno : 0);
			return;
		}
		fpend[0] = ZG_CH_FILES; fpend[1] = (unsigned char) (1 + n);
		fpend[2] = 'D';
		fpn = (unsigned char) (3 + n);
	}
}

/* A request of the phone; 1 if the screen was used to ask. */
static int files_request(const unsigned char *d, unsigned dl)
{
	struct stat st;
	int asked = 0, k;

	char part[ZG_CHUNK + 8];

	if (dl < 1) return 0;
	if (fmode == 3 && (d[0] == 'W' || d[0] == 'C')) {
		strcpy(part, fpath);
		strcat(part, ".part");
		k = 0;
		if (d[0] == 'W') {
			if (dl > 1 && write(ffd, d + 1, dl - 1) != (int) (dl - 1)) k = errno ? errno : EIO;
			ftaken += dl - 1;
			if (k == 0) {
				fpend[0] = ZG_CH_FILES; fpend[1] = 5;
				fpend[2] = 'A';
				put32(fpend + 3, ftaken);
				fpn = 7;
				return 0;
			}
		} else if (dl != 5 || ftaken != ((unsigned long) d[1] | (unsigned long) d[2] << 8
			   | (unsigned long) d[3] << 16 | (unsigned long) d[4] << 24))
			k = EIO;
		else {
			close(ffd);
			ffd = -1;
			if (rename(part, fpath) < 0) k = errno;
			else fmode = 0;		/* kept: nothing to take away */
		}
		files_end();
		files_status(k);
		return 0;
	}
	files_end();
	if (d[0] == 'X') return 0;
	if ((d[0] != 'L' && d[0] != 'G' && d[0] != 'P') || dl < 2 || dl > ZG_CHUNK - 1) return 0;
	if (d[0] == 'P' ? !files_w : !files_ok) {
		if (d[0] == 'P')
			shell_screen("The phone asks to write files", "(in this app's user's home)",
				     "OK Allow  Back Refuse");
		else
			shell_screen("The phone asks for the files", "(what this app's user may read)",
				     "OK Allow  Back Refuse");
		asked = 1;
		for (;;) {
			k = gui_key();
			if (k == KEY_OK) break;
			if (k == KEY_BACK || k == 0) {
				files_status(EACCES);
				return 1;
			}
		}
		if (d[0] == 'P') files_w = 1;
		files_ok = 1;
	}
	memcpy(fpath, d + 1, dl - 1);
	fpath[dl - 1] = 0;
	if (d[0] == 'P') {
		strcpy(part, fpath);
		strcat(part, ".part");
		if (strncmp(fpath, HOME "/", sizeof HOME) != 0 || strstr(fpath, "/..") != NULL)
			files_status(EACCES);
		else if ((ffd = open(part, O_WRONLY | O_CREAT | O_TRUNC, 0644)) < 0)
			files_status(errno ? errno : EIO);
		else {
			fmode = 3;
			ftaken = 0;
			fpend[0] = ZG_CH_FILES; fpend[1] = 5;
			fpend[2] = 'A';
			put32(fpend + 3, 0UL);
			fpn = 7;
		}
	} else if (d[0] == 'L') {
		if ((fdir = opendir(fpath)) == NULL) files_status(errno ? errno : ENOENT);
		else fmode = 1;
	} else if ((ffd = open(fpath, O_RDONLY | O_NONBLOCK)) < 0	/* (a FIFO's
			 * open waited for a writer for good: review Z2) */
		   || fstat(ffd, &st) < 0
		   || !S_ISREG(st.st_mode)) {
		k = ffd < 0 ? errno : EISDIR;
		files_end();
		files_status(k);
	} else {
		fpend[0] = ZG_CH_FILES; fpend[1] = 5;
		fpend[2] = 'I';
		put32(fpend + 3, (unsigned long) st.st_size);
		fpn = 7;
		fmode = 2;
	}
	return asked;
}

/* A key for a menu, or KEY_PHONE when the phone asked for a start or sent
 * a picture (the user, 2026-12-15: with a phone there the app goes to the
 * live screen by itself; Start on the phone did nothing unless that screen
 * was open already).  What the bridge sends before that is read and
 * dropped, but for the last state: portrait() finds the state and the
 * phone's records in the buffer and acts on them. */
#define KEY_PHONE	(-2)
#define KEY_SHELL	(-3)	/* the phone asks for a shell */
#define KEY_TOOL	(-5)	/* the phone asks for one of the readers' commands */
#define KEY_AGAIN	(-4)	/* the screen was used: draw the menu again */

static int menu_key(void)
{
	unsigned char st[5];
	unsigned used, len;
	int k, n, again = 0;

	st[0] = ZG_CH_STATE; st[1] = 3;		/* it writes: it is there */
	st[2] = 1; st[3] = ZG_MTU_MIN; st[4] = 0;
	for (;;) {
		if ((k = gui_key_nowait()) != 0) return k;
		link_watch();
		link_open();
		if (dn >= 0 && (n = read(dn, lbuf + llen, sizeof lbuf - llen)) > 0) {
			link_seen = now();
			llen += (unsigned) n;
			for (used = 0; llen - used >= 2; used += 2 + len) {
				len = lbuf[used + 1];
				if (llen - used < 2 + len) break;
				if (lbuf[used] == ZG_CH_SHELL) {
					llen = 0;	/* asking is enough */
					return KEY_SHELL;
				}
				if (lbuf[used] == ZG_CH_TOOL && len >= 2 && len <= ZG_CHUNK
				    && lbuf[used + 2] == 'R') {
					memcpy(tool_line, lbuf + used + 3, len - 1);
					tool_line[len - 1] = 0;
					llen = 0;
					return KEY_TOOL;
				}
				if (lbuf[used] == ZG_CH_FILES) {
					if (files_request(lbuf + used + 2, len))
						again = 1;
					continue;
				}
				if (lbuf[used] == ZG_CH_CLOCK) {
					if (clock_request(lbuf + used + 2, len))
						again = 1;
					continue;
				}
				if (lbuf[used] == ZG_CH_STATE && len == 3 && lbuf[used + 2] == 0)
					files_gone();	/* the next phone asks again */
				if (lbuf[used] == ZG_CH_STATE && len == 3)
					memcpy(st, lbuf + used, 5);
				else if (lbuf[used] == ZG_CH_SHOW
					 || (lbuf[used] == ZG_CH_CONTROL && len == 5
					     && lbuf[used + 2] == 0x01)) {
					/* the state, then all from this record on */
					llen -= used;
					if (llen > sizeof lbuf - 5) llen = sizeof lbuf - 5;
					memmove(lbuf + 5, lbuf + used, llen);
					memcpy(lbuf, st, 5);
					llen += 5;
					return KEY_PHONE;
				}
			}
			llen -= used;
			memmove(lbuf, lbuf + used, llen);
			if (llen == sizeof lbuf) llen = 0;	/* no record of ours */
			if (again) return KEY_AGAIN;
		}
		files_step();
		clock_step();
		(void) poll((struct pollfd *) 0, 0, fmode != 0 || fpn != 0 || clock_wait ? 5 : 100);
	}
}

static int choose_mode(int sel)
{
	int i, y, k;

	for (;;) {
		gui_clear();
		gui_title("ZARATA");
		for (i = 0; i < NMODE; i++) {
			y = 7 + i * 6;
			if (i == sel) gui_fill(0, y - 1, GUI_W - 1, y + 5, 1);
			gui_text(6, y, modes[i].name, i == sel);
			if (i == sel) gui_text(1, y, ">", 1);
		}
		gui_hline(0, GUI_W - 1, HINT_Y - 2, 1);
		gui_text(1, HINT_Y, "^/v Pick  OK Start  Back", 0);
		gui_flush();
		k = menu_key();
		if (k == KEY_PHONE || k == KEY_SHELL || k == KEY_TOOL) return k;
		if (k == KEY_BACK || k == 0) return -1;
		if (k == KEY_UP) sel = (sel + NMODE - 1) % NMODE;
		if (k == KEY_DOWN) sel = (sel + 1) % NMODE;
		if (k == KEY_OK) return sel;
	}
}


/* Phone link on or off (the user, 2026-12-16: off by default, as nobody in
 * range should be able to reach the app unasked).  Off ends the bridge and
 * lets go of the FIFOs and of what a phone was allowed. */
static int phone_link(int on)
{
	struct stat st;
	int t, k;

	if (on == phone_on) return 1;
	if (on) {
		bridge(1);
		if (stat(LINK_DN, &st) < 0) return 0;	/* Bluetooth off or in use */
		link_seen = now();
	} else {
		bridge(0);
		for (t = 0; t < 100; t++) {	/* its end (the kill FIFO goes last), so a switch back on starts it again */
			if ((k = open("/tmp/blezarata", O_WRONLY | O_NONBLOCK)) < 0) break;
			close(k);
			(void) poll((struct pollfd *) 0, 0, 50);
		}
		if (dn >= 0) close(dn);
		if (up >= 0) close(up);
		dn = up = -1;
		llen = 0;
		pre = 0;
		files_gone();
	}
	phone_on = (char) on;
	return 1;
}

/* The grants, asked when Phone link is switched on: each row is ticked
 * with OK, the last switches the link on; Back leaves it off.  1: on. */
static int grants(void)
{
	static const char *const what[] = { "Shell", "Read files",
		"Write files", "Readers and pins", "Set the clock" };
	char line[24];
	int i, y, k, sel = 5;
	unsigned char g = 0;

	for (;;) {
		gui_clear();
		gui_title("PHONE LINK: ALLOW");
		for (i = 0; i < 6; i++) {
			y = 7 + i * 6;
			if (i < 5) {
				strcpy(line, g & 1 << i ? "[x] " : "[ ] ");
				strcat(line, what[i]);
			} else
				strcpy(line, "Switch on");
			if (i == sel) gui_fill(0, y - 1, GUI_W - 1, y + 5, 1);
			gui_text(6, y, line, i == sel);
			if (i == sel) gui_text(1, y, ">", 1);
		}
		gui_text(1, 44, "Not ticked: asked on the screen", 0);
		gui_hline(0, GUI_W - 1, HINT_Y - 2, 1);
		gui_text(1, HINT_Y, sel == 5 ? "^/v Pick  OK Switch on  Back"
			 : "^/v Pick  OK Tick  Back", 0);
		gui_flush();
		k = gui_key();
		if (k == KEY_BACK || k == 0) return 0;
		if (k == KEY_UP) sel = (sel + 5) % 6;
		if (k == KEY_DOWN) sel = (sel + 1) % 6;
		if (k == KEY_OK && sel < 5) g ^= (unsigned char) (1 << sel);
		else if (k == KEY_OK) {
			pre = g;	/* G_SHELL .. G_CLOCK, in this order */
			return 1;
		}
	}
}

static int choose(int sel)
{
	int i, y, k, nrow = NFREQ + 1;
	const char *note = NULL;

	for (;;) {
		gui_clear();
		gui_title("ZARATA");
		for (i = 0; i < nrow; i++) {
			y = 7 + i * 6;
			if (i == sel) gui_fill(0, y - 1, GUI_W - 1, y + 5, 1);
			gui_text(6, y, i < NFREQ ? freqs[i].name :
				 phone_on ? "Phone link: on" : "Phone link: off", i == sel);
			if (i == sel) gui_text(1, y, ">", 1);
		}
		gui_hline(0, GUI_W - 1, HINT_Y - 2, 1);
		gui_text(1, HINT_Y, note != NULL ? note :
			 sel == NFREQ ? "^/v Pick  OK Switch  Back Quit" :
			 "^/v Pick  OK Listen  Back Quit", 0);
		gui_flush();
		note = NULL;
		k = menu_key();
		if (k == KEY_PHONE || k == KEY_SHELL || k == KEY_TOOL) return k;
		if (k == KEY_BACK || k == 0) return -1;
		if (k == KEY_UP) sel = (sel + nrow - 1) % nrow;
		if (k == KEY_DOWN) sel = (sel + 1) % nrow;
		if (k == KEY_OK && sel == NFREQ) {
			if (!phone_on && !grants()) continue;
			if (!phone_link(!phone_on)) {
				pre = 0;
				note = "Bluetooth is off or busy";
			} else
				files_gone();	/* the grants into force */
		} else if (k == KEY_OK) return sel;
	}
}

/* The Bluetooth side runs while Phone link is on (the user, 2026-12-15, as
 * the keyboard does for Teklatua; off at every start since 2026-12-16):
 * blezarata is started by the switch and stopped by it or at the end; it watches this process too, should it end another way.  With
 * Bluetooth off or in use it does not start, and the app works without a
 * phone.  The child only execs. */
static void bridge(int on)
{
	char pid[12], *q = pid + sizeof pid;
	unsigned v = (unsigned) getpid();
	int st, k;
	pid_t p;

	if (!on) {
		if ((k = open("/tmp/blezarata", O_WRONLY | O_NONBLOCK)) >= 0) {
			(void) write(k, "k", 1);
			close(k);
		}
		return;
	}
	*--q = 0;
	do *--q = (char) ('0' + v % 10); while ((v /= 10) != 0);
	if ((p = vfork()) == 0) {
		execl("/bin/blezarata", "blezarata", "-d", "-p", q, (char *) 0);
		_exit(127);
	}
	if (p > 0) (void) waitpid(p, &st, 0);
}

int main(int argc, char **argv)
{
	int sel = 0;
	const char *dev = "/dev/subghz";

	if (argc > 1) dev = argv[1];	/* m2test: /dev/null, the "no radio" screen */
	if (gui_open() < 0) return 1;
	sg = open(dev, O_RDWR);
	if (sg < 0) {
		gui_clear();
		gui_title("ZARATA");
		gui_center(26, "No radio", 0);
		gui_flush();
		gui_key();
		return 0;
	}
	for (;;) {
		int m, was = sel;

		if ((sel = choose(sel)) == -1) break;
		if (sel == KEY_SHELL || sel == KEY_TOOL) {
			relay(sel == KEY_TOOL ? tool_line : NULL);
			sel = was;
			continue;
		}
		if (sel == KEY_PHONE) {		/* it names the frequency itself */
			sel = was;
			portrait(freqs[sel].hz);
			continue;
		}
		m = choose_mode(0);
		if (m == KEY_SHELL || m == KEY_TOOL) {
			relay(m == KEY_TOOL ? tool_line : NULL);
			continue;
		}
		if (m == KEY_PHONE) m = 0;
		if (m < 0) continue;
		if (modes[m].period == 0) portrait(freqs[sel].hz);
		else survey(freqs[sel].hz, modes[m].period);
	}
	phone_link(0);
	return 0;
}
