/* SPDX-License-Identifier: GPL-3.0-or-later
 * jamcan - the Sub-GHz jamming canary (Galtzagorriak MINIX, spec M.2 row
 * `subghz`, R9.2.1): it listens on one band and warns when the band stays
 * occupied, even if the jammer pauses now and then.  Receive only: it
 * never transmits (M.0).
 *
 * The rule is apps/canary/jamdet.c (pure C, host-tested): the band is
 * loud (default: -60 dBm or stronger) for at least half of the last 6 s,
 * or has had no quiet gap of 0.1 s or longer for 6 s, is an alarm; 2 s
 * below the threshold clears it.  A short burst, such as a neighbour's
 * doorbell, never raises it, and a gap in the samples longer than the
 * window (the Flipper slept) restarts the count.
 *
 *	band list	Up/Down choose, OK listen, Back leave
 *	listening	Left/Right move the threshold (-90 .. -40 dBm, steps of
 *			5), Back stops and goes back to the list
 *	alarm		the screen says JAMMING, the red LED lights and the
 *			vibration pulses once a second until the band is quiet
 *
 * It reads /dev/subghz as Spectrum does: one tune and one read of about
 * 30 ms a sample (so the keys wait at most that long).  The radio sleeps
 * when the app ends.  Nothing is written to a file: no flash writes, no
 * address or signal is kept; the counter of alarms is a number in RAM.
 * RAM: the frame buffer and a few dozen bytes.
 */
#include <sys/types.h>
#include <sys/times.h>
#include <fcntl.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "gui.h"
#include "specmath.h"
#include "jamdet.h"

#define HINT_Y	58
#define THR_MIN	(-90)
#define THR_MAX	(-40)

static const struct band {
	const char *name;
	unsigned long hz;
} bands[] = {
	{ "433.92 MHz  EU", 433920000UL },
	{ "868.35 MHz  EU", 868350000UL },
	{ "315.00 MHz  US", 315000000UL },
};
#define NBAND	((int) (sizeof bands / sizeof bands[0]))

static int sg = -1;
static struct jd_rule rule = JD_DEFAULT;
static struct jd_state st;
static unsigned long loud_since;	/* when the band went loud (0: quiet) */

static unsigned long now_ms(void)
{
	struct tms t;
	unsigned long k = (unsigned long) times(&t);

	return (k / CLK_TCK) * 1000UL + (k % CLK_TCK) * 1000UL / CLK_TCK;
}

/* Tune to hz and read one line: 1 and the peak in *pk, or 0. */
static int sample(unsigned long hz, int *pk)
{
	char t[40];
	int i = (int) sizeof t, n;

	t[--i] = 0;
	do { t[--i] = (char) ('0' + hz % 10); hz /= 10; } while (hz != 0);
	if (write(sg, t + i, sizeof t - 1 - i) != (int) (sizeof t - 1 - i))
		return 0;
	lseek(sg, 0L, SEEK_SET);
	if ((n = read(sg, t, sizeof t)) <= 0) return 0;
	return sp_parse(t, n, pk);
}

static void radio_off(void)
{
	if (sg >= 0) (void) write(sg, "0", 1);
}

static char *num(char *p, long v)
{
	char t[12];
	int i = 0;

	if (v < 0) { *p++ = '-'; v = -v; }
	do { t[i++] = (char) ('0' + v % 10); v /= 10; } while (v && i < 11);
	while (i) *p++ = t[--i];
	return p;
}

static void hints(const char *s)
{
	gui_hline(0, GUI_W - 1, HINT_Y - 2, 1);
	gui_text(1, HINT_Y, s, 0);
}

static int choose(int sel)
{
	int i, y, k;

	for (;;) {
		gui_clear();
		gui_title("JAM CANARY");
		for (i = 0; i < NBAND; i++) {
			y = 7 + i * 6;
			if (i == sel) gui_fill(0, y - 1, GUI_W - 1, y + 5, 1);
			gui_text(6, y, bands[i].name, i == sel);
			if (i == sel) gui_text(1, y, ">", 1);
		}
		gui_text(1, 32, "Warns when a band stays loud", 0);
		gui_text(1, 39, "for 3 s. Listens, never sends.", 0);
		hints("^/v Pick  OK Listen  Back Quit");
		gui_flush();
		k = gui_key();
		if (k == KEY_BACK || k == 0) return -1;
		if (k == KEY_UP) sel = (sel + NBAND - 1) % NBAND;
		if (k == KEY_DOWN) sel = (sel + 1) % NBAND;
		if (k == KEY_OK) return sel;
	}
}

static void draw(int b, int pk, int alarms, unsigned long t)
{
	char s[40], *p;
	int x;

	gui_clear();
	gui_title("JAM CANARY");
	gui_text(GUI_W - 1 - 7 * 4, 1, "MHz", 1);
	p = s;
	p = num(p, (long) (bands[b].hz / 1000000UL));
	*p = 0;
	gui_text(GUI_W - 1 - 7 * 4 - (int) strlen(s) * 4 - 4, 1, s, 1);
	/* the level, -110 .. -30 dBm, and the threshold mark */
	x = (pk - SP_DBM_MIN) * (GUI_W - 1) / (SP_DBM_MAX - SP_DBM_MIN);
	if (x < 0) x = 0;
	if (x > GUI_W - 1) x = GUI_W - 1;
	gui_fill(0, 10, x, 16, 1);
	x = (rule.hi - SP_DBM_MIN) * (GUI_W - 1) / (SP_DBM_MAX - SP_DBM_MIN);
	gui_fill(x, 9, x, 18, 1);
	gui_fill(x - 1, 9, x + 1, 9, 1);
	p = s;
	p = num(p, pk); *p++ = ' '; *p++ = 'd'; *p++ = 'B'; *p++ = 'm';
	*p++ = ' '; *p++ = ' '; *p++ = 'l'; *p++ = 'i'; *p++ = 'm'; *p++ = 'i';
	*p++ = 't'; *p++ = ' ';
	p = num(p, rule.hi);
	*p = 0;
	gui_text(1, 21, s, 0);
	if (st.alarm) {
		gui_fill(0, 30, GUI_W - 1, 44, 1);
		gui_center(34, "JAMMING!", 1);
	} else if (loud_since != 0) {
		unsigned long run = t - loud_since;

		p = s;
		*p++ = 'L'; *p++ = 'o'; *p++ = 'u'; *p++ = 'd'; *p++ = ' ';
		p = num(p, (long) (run / 1000UL)); *p++ = '.';
		*p++ = (char) ('0' + run / 100UL % 10); *p++ = ' '; *p++ = 's';
		*p = 0;
		gui_center(34, s, 0);
	} else {
		gui_center(34, "Quiet", 0);
	}
	p = s;
	*p++ = 'A'; *p++ = 'l'; *p++ = 'a'; *p++ = 'r'; *p++ = 'm'; *p++ = 's';
	*p++ = ':'; *p++ = ' ';
	p = num(p, alarms);
	*p = 0;
	gui_text(1, 47, s, 0);
	hints("<> Limit  Back Stop");
	gui_flush();
}

/* The alarm's warning: red LED, a buzz every second. */
static void warn(int on, unsigned long t, unsigned long *last)
{
	static const unsigned char red[3] = { 255, 0, 0 }, off[3] = { 0, 0, 0 };
	int fd;

	if (on && t - *last >= 1000UL) {
		*last = t;
		if ((fd = open("/dev/vibro", O_WRONLY)) >= 0) {
			(void) write(fd, "300", 3);
			close(fd);
		}
	}
	if ((fd = open("/dev/led", O_WRONLY)) >= 0) {
		(void) write(fd, on ? red : off, 3);
		close(fd);
	}
}

/* Listen on band b until Back; -1 when the radio does not answer. */
static int watch(int b)
{
	int k, pk = -128, r, alarms = 0, n = 0, was = 0;
	unsigned long t, last = 0;

	jd_reset(&st);
	loud_since = 0;
	draw(b, pk, alarms, now_ms());
	for (;;) {
		while ((k = gui_key_nowait()) != 0) {
			if (k == KEY_BACK) {
				warn(0, 0, &last);
				return 0;
			}
			if (k == KEY_LEFT && rule.hi > THR_MIN) rule.hi -= 5;
			if (k == KEY_RIGHT && rule.hi < THR_MAX) rule.hi += 5;
			if (k == KEY_LEFT || k == KEY_RIGHT) { jd_reset(&st); loud_since = 0; }
			draw(b, pk, alarms, now_ms());
		}
		if (!sample(bands[b].hz, &pk)) {
			warn(0, 0, &last);
			return -1;
		}
		t = now_ms();
		if (pk >= rule.hi) { if (!loud_since) loud_since = t ? t : 1; }
		else loud_since = 0;
		r = jd_sample(&rule, &st, t, pk);
		if (r == JD_ALARM) alarms++;
		if (st.alarm || was) warn(st.alarm, t, &last);
		was = st.alarm;
		if (r != JD_NONE || (++n & 3) == 0) draw(b, pk, alarms, t);
	}
}

int main(void)
{
	int sel = 0, pk;

	if (gui_open() < 0) return 1;
	sg = open("/dev/subghz", O_RDWR);
	if (sg < 0 || !sample(bands[0].hz, &pk)) {
		gui_clear();
		gui_title("JAM CANARY");
		gui_center(26, "No radio", 0);
		gui_center(34, "(is Sub-GHz busy?)", 0);
		hints("Back");
		gui_flush();
		radio_off();
		(void) gui_key();
		return 0;
	}
	radio_off();
	for (;;) {
		if ((sel = choose(sel)) < 0) break;
		if (watch(sel) < 0) {
			radio_off();
			break;
		}
		radio_off();
	}
	radio_off();
	return 0;
}
