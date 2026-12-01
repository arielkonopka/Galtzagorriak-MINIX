/* SPDX-License-Identifier: GPL-3.0-or-later
 * leizeaui - Leizea ("the cave"), a small roguelike for the Flipper.
 *
 * The rules are src/lib/leizea (host-tested, pure logic), the pictures
 * are 8x8 sprites (src/lib/sprite, leizeaart.h).  This file draws the
 * window onto the cave, 16 x 6 tiles, and reads the buttons:
 *
 *	arrows	step (into a beast: a blow)
 *	OK	down the stairs when standing on them, else rest a turn
 *	Back	leave
 *
 * A black title bar with the name, hit points, depth and gold; the bottom
 * line is the last thing that happened, or the keys.  About 0.5 KB of
 * state and the frame buffer, only while it runs; no files, no flash writes.
 */
#include <sys/types.h>
#include <sys/times.h>
#include <string.h>
#include <unistd.h>
#include "gui.h"
#include "leizeacore.h"
#include "leizeaart.h"

#define TILE	8
#define VCOLS	16		/* the window onto the cave, in tiles */
#define VROWS	6
#define VY	8		/* under the title bar */

static Leizea game;
static unsigned long seed;	/* xorshift state */

static uint16_t rng(void *ctx, uint16_t n)
{
	(void) ctx;
	seed ^= seed << 13;
	seed ^= seed >> 17;
	seed ^= seed << 5;
	return (uint16_t)((seed >> 3) % (n ? n : 1));
}

static void put(void *ctx, int x, int y, int on)
{
	(void) ctx;
	gui_pixel(x, y, on);
}

static const SprCanvas screen = { put, 0, 0 };

/* The names of the beasts: arratoi (rat), saguzar (bat), otso (wolf), mamu
 * (ghost), herensuge (dragon). */
static const char *const mname[LZ_KINDS] = {
	"", "Arratoi", "Saguzar", "Otso", "Mamu", "Herensuge"
};
static const Sprite *const msprite[LZ_KINDS] = {
	0, &sp_rat, &sp_bat, &sp_wolf, &sp_ghost, &sp_dragon
};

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

static void tile(int tx, int ty, int x, int y)
{
	const Leizea *g = &game;
	int t = lz_tile(g, x, y), i, sx = tx * TILE, sy = VY + ty * TILE;

	if (!lz_seen(g, x, y)) return;
	spr_draw(t == LZ_ROCK ? &sp_wall : t == LZ_STAIRS ? &sp_stairs : &sp_floor,
		 sx, sy, SPR_COPY, &screen);
	i = lz_item_at(g, x, y);
	if (i >= 0)
		spr_draw(g->item[i].kind == LZI_GOLD ? &sp_gold :
			 g->item[i].kind == LZI_POTION ? &sp_potion :
			 g->item[i].kind == LZI_BLADE ? &sp_blade : &sp_amulet,
			 sx, sy, SPR_COPY, &screen);
	i = lz_mon_at(g, x, y);
	if (i >= 0 && lz_visible(g, x, y))
		spr_draw(msprite[g->mon[i].kind], sx, sy, SPR_COPY, &screen);
}

/* The line at the bottom: what just happened, else the keys. */
static void message(char *b)
{
	const Leizea *g = &game;
	char *p = b;

	switch (g->ev) {
	case LZE_HIT:
		p = cat(p, "You hit "); p = cat(p, mname[g->evkind]);
		p = cat(p, ": "); p = num(p, g->evval);
		break;
	case LZE_KILL:
		p = cat(p, mname[g->evkind]); p = cat(p, " dies");
		break;
	case LZE_BITTEN:
		p = cat(p, mname[g->evkind]); p = cat(p, " bites you: -");
		p = num(p, g->evval);
		break;
	case LZE_MISSED:
		p = cat(p, mname[g->evkind]); p = cat(p, " misses you");
		break;
	case LZE_GOLD:
		p = cat(p, "+"); p = num(p, g->evval); p = cat(p, " gold");
		break;
	case LZE_POTION:
		p = cat(p, "Potion: +"); p = num(p, g->evval); p = cat(p, " hp");
		break;
	case LZE_BLADE:
		p = cat(p, "Blade! attack +"); p = num(p, g->evval);
		break;
	case LZE_STAIRS:
		p = cat(p, "Stairs: OK goes down");
		break;
	case LZE_DOWN:
		p = cat(p, "Depth "); p = num(p, g->evval);
		break;
	case LZE_REST:
		p = cat(p, "You rest");
		break;
	default:
		p = cat(p, g->state == LZ_PLAY ? "OK stairs/rest  Back exit"
					      : "OK again  Back exit");
		break;
	}
	*p = 0;
}

static void box(const char *l1, const char *l2, const char *l3)
{
	gui_fill(20, 14, 107, 49, 0);
	gui_frame(20, 14, 107, 49);
	gui_center(18, l1, 0);
	gui_center(27, l2, 0);
	gui_center(35, l3, 0);
	gui_center(43, "OK again", 0);
}

static void draw(void)
{
	const Leizea *g = &game;
	char b[34], *p;
	int x0, y0, tx, ty, w;

	gui_clear();
	/* the title bar */
	gui_fill(0, 0, GUI_W - 1, 6, 1);
	gui_text(2, 1, "Leizea", 1);
	p = b;
	p = cat(p, "HP "); p = num(p, g->hp); p = cat(p, "/"); p = num(p, g->maxhp);
	p = cat(p, " D"); p = num(p, g->depth);
	p = cat(p, " $"); p = num(p, g->gold);
	*p = 0;
	w = (int)(p - b) * 4;
	gui_text(GUI_W - 2 - w, 1, b, 1);
	/* the cave around you */
	x0 = g->px - VCOLS / 2;
	y0 = g->py - VROWS / 2;
	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x0 > LZ_W - VCOLS) x0 = LZ_W - VCOLS;
	if (y0 > LZ_H - VROWS) y0 = LZ_H - VROWS;
	for (ty = 0; ty < VROWS; ty++)
		for (tx = 0; tx < VCOLS; tx++)
			tile(tx, ty, x0 + tx, y0 + ty);
	spr_draw(&sp_hero, (g->px - x0) * TILE, VY + (g->py - y0) * TILE,
		 SPR_COPY, &screen);
	if (g->state != LZ_PLAY) {
		char c[24];

		p = c; p = cat(p, "score "); p = num(p, (long) g->score); *p = 0;
		if (g->state == LZ_DEAD) {
			p = b; p = cat(p, mname[g->evkind]); p = cat(p, " got you");
			*p = 0;
			box("HIL ZARA!", b, c);
		} else box("IRABAZI!", "The amulet is yours", c);
	}
	/* the bottom line */
	message(b);
	gui_text(2, 58, b, 0);
	gui_flush();
}

int main(void)
{
	struct gui_in in;
	struct tms t;
	int k;

	if (gui_open() < 0) return 1;
	memset(&in, 0, sizeof in);
	in.rep = KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT;
	in.rep_ms = 150;
	seed = (unsigned long) times(&t) ^ ((unsigned long) getpid() << 16);
	if (seed == 0) seed = 0x2468ACEu;
	lz_init(&game, rng, 0);
	draw();
	for (;;) {
		k = gui_input(&in, KEY_BACK, -1) & ~KEY_LONG;
		if (k == KEY_BACK) break;
		if (game.state != LZ_PLAY) {
			if (k == KEY_OK) {
				lz_init(&game, rng, 0);
				draw();
			}
			continue;
		}
		if (k == KEY_UP) lz_move(&game, 0, -1);
		else if (k == KEY_DOWN) lz_move(&game, 0, 1);
		else if (k == KEY_LEFT) lz_move(&game, -1, 0);
		else if (k == KEY_RIGHT) lz_move(&game, 1, 0);
		else if (k == KEY_OK) lz_act(&game);
		else continue;
		draw();
	}
	gui_close();
	return 0;
}
