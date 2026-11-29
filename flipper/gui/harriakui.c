/* SPDX-License-Identifier: GPL-3.0-or-later
 * harriakui - Harriak ("stones"), a falling-block puzzle as a window app
 * (spec K.8).  The rules are src/lib/harriak (host-tested, pure logic);
 * this file is only the window: a pad window whose keys arrive as GM_KEY,
 * the pit drawn as text lines, one character a cell.
 *
 * Left/Right move the stone, Up turns it, Down lets it fall one row, OK
 * drops it.  A tick every har_period_ms() lowers it; full rows go and the
 * pace rises.  After the game is over OK starts again, Back leaves.  No
 * files, no flash writes; the state is .bss, and the program is loaded
 * from the card into RAM only while it runs.
 */
#include <sys/types.h>
#include <sys/times.h>
#include <string.h>
#include <unistd.h>
#include <gm.h>
#include "harriakcore.h"

static Harri game;
static unsigned long seed;	/* xorshift state for the stones */

static uint16_t rng(void *ctx, uint16_t n)
{
	(void) ctx;
	seed ^= seed << 13;
	seed ^= seed >> 17;
	seed ^= seed << 5;
	return (uint16_t)(seed % (n ? n : 1));
}

static void seed_init(void)
{
	struct tms t;

	seed = (unsigned long) times(&t);
	seed ^= (unsigned long) getpid() << 16;
	if (seed == 0) seed = 0x1234567u;
}

/* Append the decimal of n (0..99999) to p; return the new end. */
static char *putnum(char *p, unsigned long n)
{
	char t[6];
	int i = 0;

	do { t[i++] = (char)('0' + n % 10); n /= 10; } while (n && i < 6);
	while (i) *p++ = t[--i];
	return p;
}

/* The pit, a '|' wall, then a side strip: the next stone and the level. */
static void draw(void)
{
	char line[HAR_W + 5], sc[32], *p;
	int x, y;

	gm_win_pad("harriak", "Harriak", 0);
	for (y = 0; y < HAR_H; y++) {
		for (x = 0; x < HAR_W; x++) {
			int c = har_cell(&game, x, y);

			line[x] = c == 2 ? '+' : c == 1 ? '#' : ' ';
		}
		line[HAR_W] = '|';
		for (x = 0; x < 3; x++)
			line[HAR_W + 1 + x] = (y >= 1 && y <= 3 &&
				har_next_cell(&game, x, y - 1)) ? '+' : ' ';
		if (y == 5) {
			line[HAR_W + 1] = 'L';
			line[HAR_W + 2] = (char)('0' + har_level(&game) % 10);
		}
		line[HAR_W + 4] = 0;
		gm_line(line);
	}
	p = sc;
	if (game.state == HAR_OVER) { memcpy(p, "Amaiera! ", 9); p += 9; }
	memcpy(p, "Score ", 6); p += 6;
	p = putnum(p, game.score);
	if (game.state == HAR_OVER) { memcpy(p, " OK", 3); p += 3; }
	*p = 0;
	gm_line(sc);
	if (gm_show() < 0) _exit(0);		/* the desktop is gone */
}

static void key(const char *k, const char *what)
{
	int rep = strcmp(what, "repeat") == 0;

	if (strcmp(what, "press") != 0 && !rep)
		return;
	if (game.state == HAR_OVER) {
		if (strcmp(k, "ok") == 0 && !rep) {
			har_init(&game, rng, 0);
			draw();
		}
		return;
	}
	if (strcmp(k, "left") == 0)	har_move(&game, -1);
	else if (strcmp(k, "right") == 0) har_move(&game, 1);
	else if (strcmp(k, "up") == 0)	har_rotate(&game);
	else if (strcmp(k, "down") == 0)  har_step(&game);
	else if (strcmp(k, "ok") == 0 && !rep) har_drop(&game);
	else return;
	draw();
}

int main(int argc, char **argv)
{
	char buf[160], ev[160], *f[GM_FIELDS];

	(void) argc; (void) argv;
	if (gm_init(buf, sizeof buf) < 0) {
		(void) write(2, "harriakui: start Harriak from the launcher\n", 43);
		return 1;
	}
	seed_init();
	har_init(&game, rng, 0);
	draw();
	for (;;) {
		if (gm_wait(ev, har_period_ms(&game)) == 0) {	/* a tick */
			if (game.state != HAR_OVER) {
				har_step(&game);
				draw();
			}
			continue;
		}
		switch (gm_event(ev, sizeof ev, f, GM_FIELDS)) {
		case GM_KEY:
			if (f[1] != 0 && f[2] != 0) key(f[1], f[2]);
			break;
		case GM_REDRAW:
		case GM_PAGE:
			draw();
			break;
		case GM_BACK:
		case GM_CLOSE:
			return 0;
		}
	}
}
