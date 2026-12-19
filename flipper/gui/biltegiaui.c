/* SPDX-License-Identifier: GPL-3.0-or-later
 * biltegiaui - Biltegia ("the warehouse"), a crate-pushing puzzle.
 *
 * The rules and the level generator are src/lib/biltegia (host-tested,
 * pure logic), the pictures are 8x8 sprites (src/lib/sprite,
 * biltegiaart.h).  The whole 16 x 6 warehouse is on the screen:
 *
 *	arrows	step; into a crate it is a push
 *	OK	take the last move back; hold it to rewind; a tap with nothing
 *		to take back plays the level again; after a win: next level
 *	Back	leave
 *
 * Title bar: name, level, crates home / crates, moves.  The bottom line is
 * what just happened.  About 0.4 KB of state and the frame buffer, only
 * while it runs; no files, no flash writes.
 */
#include <sys/types.h>
#include <sys/times.h>
#include <string.h>
#include <unistd.h>
#include "gui.h"
#include "biltegiacore.h"
#include "biltegiaart.h"

#define TILE	8
#define VY	8

static Bilt game;

static void put(void *ctx, int x, int y, int on)
{
	(void) ctx;
	gui_pixel(x, y, on);
}

static const SprCanvas screen = { put, 0, 0 };

static char *cat(char *p, const char *s)
{
	while (*s) *p++ = *s++;
	return p;
}

static char *num(char *p, long n)
{
	char t[12];
	int i = 0;

	if (n < 0) { *p++ = '-'; n = -n; }
	do { t[i++] = (char)('0' + n % 10); n /= 10; } while (n && i < 11);
	while (i) *p++ = t[--i];
	return p;
}

static const char *caption(const Bilt *g)
{
	switch (g->last) {
	case BG_E_PUSH: return "You push";
	case BG_E_HOME: return "Crate home!";
	case BG_E_BLOCK: return "It does not move";
	case BG_E_UNDO: return "Back one move";
	case BG_E_RESTART: return "Again from the start";
	}
	return g->state == BG_PLAY ? "OK undo (hold: rewind)  Back exit"
				   : "OK next level  Back exit";
}

static void draw(void)
{
	const Bilt *g = &game;
	char b[30], *p;
	int x, y, t, w;

	gui_clear();
	gui_fill(0, 0, GUI_W - 1, 6, 1);
	gui_text(2, 1, "Biltegia", 1);
	p = b;
	p = cat(p, "L"); p = num(p, g->level);
	p = cat(p, " "); p = num(p, g->home);
	p = cat(p, "/"); p = num(p, g->crates);
	p = cat(p, " m"); p = num(p, g->moves);
	*p = 0;
	w = (int)(p - b) * 4;
	gui_text(GUI_W - 2 - w, 1, b, 1);
	for (y = 0; y < BG_H; y++)
		for (x = 0; x < BG_W; x++) {
			const Sprite *s;

			t = g->t[y][x];
			if (t & BG_WALL) s = &sp_wall;
			else if ((t & (BG_CRATE | BG_GOAL)) == (BG_CRATE | BG_GOAL))
				s = &sp_crateok;
			else if (t & BG_CRATE) s = &sp_crate;
			else if (t & BG_GOAL) s = &sp_spot;
			else s = &sp_floor;
			spr_draw(s, x * TILE, VY + y * TILE, SPR_COPY, &screen);
		}
	spr_draw(&sp_porter, g->px * TILE, VY + g->py * TILE, SPR_COPY, &screen);
	if (g->state == BG_WON) {
		char c[24];

		gui_fill(20, 14, 107, 49, 0);
		gui_frame(20, 14, 107, 49);
		gui_center(18, "ONDO!", 0);
		gui_center(27, "All crates home", 0);
		p = c; p = num(p, g->moves); p = cat(p, " moves, ");
		p = num(p, g->pushes); p = cat(p, " pushes"); *p = 0;
		gui_center(35, c, 0);
		gui_center(43, "OK go on", 0);
	}
	gui_text(2, 58, caption(g), 0);
	gui_flush();
}

int main(void)
{
	struct gui_in in;
	struct tms t;
	unsigned long seed;
	int k;

	if (gui_open() < 0) return 1;
	memset(&in, 0, sizeof in);
	in.rep = KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT | KEY_OK;
	in.rep_ms = 170;
	seed = (unsigned long) times(&t) ^ ((unsigned long) getpid() << 16);
	if (seed == 0) seed = 0x2468ACEu;
	bg_init(&game, (uint32_t) seed);
	draw();
	for (;;) {
		k = gui_input(&in, KEY_BACK, -1) & ~KEY_LONG;
		if (k == KEY_BACK) break;
		if (game.state == BG_WON) {
			if (k != KEY_OK) continue;
			bg_next(&game);
		} else if (k == KEY_UP) bg_move(&game, BG_UP);
		else if (k == KEY_DOWN) bg_move(&game, BG_DOWN);
		else if (k == KEY_LEFT) bg_move(&game, BG_LEFT);
		else if (k == KEY_RIGHT) bg_move(&game, BG_RIGHT);
		else if (k == KEY_OK) bg_undo(&game);
		else continue;
		draw();
	}
	gui_close();
	return 0;
}
