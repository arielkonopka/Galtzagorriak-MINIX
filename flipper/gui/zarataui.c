/* SPDX-License-Identifier: GPL-3.0-or-later
 * zarataui - Zarata ("the noise"): listens to the radio noise of the
 * CC1101 at one frequency, draws it as a delay portrait and can record it.
 *
 * The maths and the log format are src/lib/zarata (host-tested).  The
 * radio is /dev/subghz as Spectrum reads it: a read takes about 30 ms and
 * gives the RSSI at its start, so there are about 30 readings a second.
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
 * RAM: the ring (128 B), the 256 B write buffer and gui.c's frame buffer.
 */
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/times.h>
#include <fcntl.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "gui.h"
#include "specmath.h"
#include "zaratacore.h"

#define HOME		"/home/flipper"
#define DIR		"/home/flipper/zarata"
#define HINT_Y		58
#define BOX_TOP		9
#define BOX_H		46		/* rows 9..54, the rule at 56 */
#define DRAW_EVERY	3		/* readings between two redraws */
#define REC_BUF		256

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
	if ((n = read(sg, t, sizeof t)) <= 0) return ZR_NODATA;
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
}

/* Open the first free Z000.zrs ... Z999.zrs; 0, or -1 (no card, full). */
static int rec_open(unsigned long hz)
{
	char name[40], *p;
	int i;

	mkdir(HOME, 0755);
	mkdir(DIR, 0755);
	for (i = 0; i < 1000; i++) {
		p = name;
		strcpy(p, DIR "/Z");
		p += strlen(p);
		*p++ = (char) ('0' + i / 100);
		*p++ = (char) ('0' + i / 10 % 10);
		*p++ = (char) ('0' + i % 10);
		strcpy(p, ".zrs");
		if ((rec = open(name, O_WRONLY | O_CREAT | O_EXCL, 0644)) >= 0)
			break;
	}
	if (rec < 0) return -1;
	rec_head(hz, 0);
	rec_n = 0;
	rlen = 0;
	rec_t0 = now();
	return 0;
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
	rbuf[rlen++] = (unsigned char) (signed char) v;
	rec_n++;
	if (rlen == REC_BUF) rec_flush();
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
		strcpy(p, "  OK Stop");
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

/* ---- the portrait ---- */

static void portrait(unsigned long hz)
{
	int k, dbm = ZR_NODATA, n = 0, bad = 0;
	long note_end = 0;
	const char *note = NULL;

	zr_live_init(&live);
	if (!tune(hz)) {
		draw(hz, dbm, "The radio refused this");
		gui_key();
		return;
	}
	for (;;) {
		dbm = reading();
		if (dbm == ZR_NODATA) {
			if (++bad > 30) break;	/* a radio that went away */
		} else bad = 0;
		zr_live_push(&live, (int8_t) dbm);
		if (rec >= 0) rec_put(dbm);
		if (note != NULL && now() - note_end >= 0) note = NULL;
		if (++n % DRAW_EVERY == 0) draw(hz, dbm, note);
		k = gui_key_nowait();
		if (k == 0) continue;
		if (k == KEY_BACK) break;
		if (k == KEY_LEFT && tau > 1) tau--;
		if (k == KEY_RIGHT && tau < ZR_TAU_MAX) tau++;
		if (k == KEY_UP) tau = tau + 10 > ZR_TAU_MAX ? ZR_TAU_MAX : tau + 10;
		if (k == KEY_DOWN) tau = tau - 10 < 1 ? 1 : tau - 10;
		if (k == KEY_OK) {
			if (rec >= 0) {
				rec_close(hz);
				note = "Saved";
			} else if (rec_open(hz) < 0)
				note = "No card or full";
			else
				note = NULL;
			note_end = now() + 2 * CLK_TCK;
		}
		draw(hz, dbm, note);
	}
	rec_close(hz);
	(void) write(sg, "0", 1);		/* the radio sleeps */
}

static int choose(int sel)
{
	int i, y, k;

	for (;;) {
		gui_clear();
		gui_title("ZARATA");
		for (i = 0; i < NFREQ; i++) {
			y = 7 + i * 6;
			if (i == sel) gui_fill(0, y - 1, GUI_W - 1, y + 5, 1);
			gui_text(6, y, freqs[i].name, i == sel);
			if (i == sel) gui_text(1, y, ">", 1);
		}
		gui_hline(0, GUI_W - 1, HINT_Y - 2, 1);
		gui_text(1, HINT_Y, "^/v Pick  OK Listen  Back Quit", 0);
		gui_flush();
		k = gui_key();
		if (k == KEY_BACK || k == 0) return -1;
		if (k == KEY_UP) sel = (sel + NFREQ - 1) % NFREQ;
		if (k == KEY_DOWN) sel = (sel + 1) % NFREQ;
		if (k == KEY_OK) return sel;
	}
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
	while ((sel = choose(sel)) >= 0)
		portrait(freqs[sel].hz);
	return 0;
}
