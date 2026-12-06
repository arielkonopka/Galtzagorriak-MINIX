/* SPDX-License-Identifier: GPL-3.0-or-later
 * heganui - Hegan ("flying"), a cave flyer.
 *
 * The rules are src/lib/hegan (host-tested, pure logic); this file draws
 * the cave and reads the buttons.  Black title bar with the name and the
 * score, the keys and the fuel gauge on the bottom line, as the other games.
 *
 *	Up or OK	hold to fire the engine (gravity pulls the ship down)
 *	Back		leave; after a crash OK flies again
 *
 * The ship sits at the left; the cave moves past it.  Fly through a ring to
 * refill the tank.  Nothing is saved: no files, no flash writes.  About
 * 0.4 KB of state and the frame buffer, only while it runs.
 */
#include <sys/types.h>
#include <sys/times.h>
#include <time.h>
#include <string.h>
#include <unistd.h>
#include "gui.h"
#include "hegancore.h"

#define HINT	58
#define GAUGE_X	92		/* the fuel gauge: 32 pixels, at the right */
#define GAUGE_W	32

static Hegan game;
static unsigned long seed;

static uint16_t rng(void *ctx, uint16_t n)
{
	(void) ctx;
	seed ^= seed << 13;
	seed ^= seed >> 17;
	seed ^= seed << 5;
	return (uint16_t)((seed >> 3) % (n ? n : 1));
}

static long now(void)
{
	struct tms t;

	return (long) times(&t);
}

static void seed_init(void)
{
	seed = (unsigned long) now() ^ ((unsigned long) getpid() << 16);
	if (seed == 0) seed = 0x2468ACEu;
}

static char *num(char *p, unsigned long n)
{
	char t[12];
	int i = 0;

	do { t[i++] = (char)('0' + n % 10); n /= 10; } while (n && i < 11);
	while (i) *p++ = t[--i];
	return p;
}

static void draw(int thrust)
{
	char sc[16], *p;
	int x, y, prev_c = -1, prev_f = -1, c, f, py, n;

	gui_clear();
	gui_fill(0, 0, GUI_W - 1, 6, 1);
	gui_text(2, 1, "Hegan", 1);
	p = sc; p = num(p, hg_score(&game)); *p = 0;
	gui_text(GUI_W - 2 - (int) strlen(sc) * 4, 1, sc, 1);
	/* the cave: two lines thick, each joined to the one before it */
	for (x = 0; x < GUI_W; x++) {
		c = hg_ceil(&game, x) - 1;
		f = hg_floor(&game, x) + 1;
		gui_pixel(x, c, 1);
		gui_pixel(x, c - 1, 1);
		gui_pixel(x, f, 1);
		gui_pixel(x, f + 1, 1);
		if (prev_c >= 0) {
			for (y = prev_c < c ? prev_c : c; y <= (prev_c < c ? c : prev_c); y++)
				gui_pixel(x, y, 1);
			for (y = prev_f < f ? prev_f : f; y <= (prev_f < f ? f : prev_f); y++)
				gui_pixel(x, y, 1);
		}
		prev_c = c;
		prev_f = f;
		/* a ring around a pod: 3 x 3 with an empty middle */
		if ((y = hg_pod(&game, x)) != 0 && x > 0 && x < GUI_W - 1) {
			gui_pixel(x - 1, y - 1, 1); gui_pixel(x, y - 1, 1); gui_pixel(x + 1, y - 1, 1);
			gui_pixel(x - 1, y, 1); gui_pixel(x + 1, y, 1);
			gui_pixel(x - 1, y + 1, 1); gui_pixel(x, y + 1, 1); gui_pixel(x + 1, y + 1, 1);
		}
	}
	/* the ship, a little jet, and the engine's flame */
	py = hg_ship_y(&game);
	if (game.state == HG_FLY) {
		gui_fill(HG_SX, py, HG_SX + 1, py, 1);
		gui_fill(HG_SX, py + 1, HG_SX + HG_SW - 1, py + 1, 1);
		gui_fill(HG_SX, py + 2, HG_SX + 1, py + 2, 1);
		if (thrust && game.fuel > 0) {
			gui_pixel(HG_SX - 1, py + 1, 1);
			gui_pixel(HG_SX - 3, py + 1, 1);
		}
	} else {			/* a burst */
		gui_pixel(HG_SX + 2, py + 1, 1);
		gui_pixel(HG_SX, py - 1, 1); gui_pixel(HG_SX + 4, py - 1, 1);
		gui_pixel(HG_SX, py + 3, 1); gui_pixel(HG_SX + 4, py + 3, 1);
		gui_pixel(HG_SX - 2, py + 1, 1); gui_pixel(HG_SX + 6, py + 1, 1);
		gui_fill(30, 24, 97, 40, 0);
		gui_text(34, 26, "ERORI DA!", 0);
		gui_text(34, 33, "OK again", 0);
	}
	/* the bottom line: the keys and the fuel gauge */
	gui_text(2, HINT, "Up/OK thrust", 0);
	n = game.fuel * (GAUGE_W - 2) / HG_FUEL;
	gui_fill(GAUGE_X, HINT, GAUGE_X + GAUGE_W - 1, HINT + 5, 1);
	gui_fill(GAUGE_X + 1, HINT + 1, GAUGE_X + GAUGE_W - 2, HINT + 4, 0);
	if (n > 0) gui_fill(GAUGE_X + 1, HINT + 1, GAUGE_X + n, HINT + 4, 1);
	gui_flush();
}

int main(void)
{
	struct gui_in in;
	long next, crashed = 0;
	int k, ms, thrust = 0;

	if (gui_open() < 0) return 1;
	memset(&in, 0, sizeof in);
	seed_init();
	hg_init(&game, rng, 0);
	draw(0);
	next = now() + ((long) hg_period_ms(&game) * CLK_TCK + 999) / 1000;
	for (;;) {
		ms = (int) ((next - now()) * 1000 / CLK_TCK);
		if (ms < 0) ms = 0;
		if (game.state == HG_OVER) ms = -1;	/* wait for a key */
		k = gui_input(&in, KEY_BACK, ms) & ~KEY_LONG;
		if (k == KEY_BACK) break;
		if (game.state == HG_OVER) {
			/* a press of OK flies again, not one still held from the flight */
			if (k == KEY_OK && now() - crashed > CLK_TCK) {
				hg_init(&game, rng, 0);
				next = now() + ((long) hg_period_ms(&game)
						* CLK_TCK + 999) / 1000;
				draw(0);
			}
			continue;
		}
		if (now() >= next) {
			thrust = (in.down & (KEY_UP | KEY_OK)) != 0;
			if (hg_tick(&game, thrust) == HG_CRASH) crashed = now();
			next = now() + ((long) hg_period_ms(&game) * CLK_TCK + 999) / 1000;
			draw(thrust);
		}
	}
	gui_close();
	return 0;
}
