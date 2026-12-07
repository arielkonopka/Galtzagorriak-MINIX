/* SPDX-License-Identifier: GPL-3.0-or-later
 * meatzariui - Meatzari ("the miner"), a digging and falling-rocks game.
 *
 * The rules are src/lib/meatzari (host-tested, pure logic), the pictures
 * are 8x8 sprites (src/lib/sprite, meatzariart.h).  The window shows 16 x 6
 * tiles of the 32 x 20 map and follows the miner:
 *
 *	arrows	step (dig, push a rock sideways, take, open)
 *	OK	wait a moment (rocks and moles move); after a run: next / again
 *	Back	leave
 *
 * Title bar: name, level, gems left, keys, score.  The bottom line is what
 * just happened.  About 0.7 KB of state and the frame buffer, only while it
 * runs; no files, no flash writes.
 */
#include <sys/types.h>
#include <sys/times.h>
#include <time.h>
#include <string.h>
#include <unistd.h>
#include "gui.h"
#include "meatzaricore.h"
#include "meatzariart.h"

#define TILE	8
#define VCOLS	16
#define VROWS	6
#define VY	8

static Meatz game;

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

static const Sprite *tilespr(int t)
{
	switch (t) {
	case MZ_EARTH: return &sp_earth;
	case MZ_WALL: return &sp_wall;
	case MZ_ROCK: case MZ_FALL: return &sp_rock;
	case MZ_GEM: return &sp_gem;
	case MZ_KEY: return &sp_key;
	case MZ_DOOR: return &sp_door;
	case MZ_EXIT: return &sp_exit;
	case MZ_TELE: return &sp_tele;
	}
	return 0;
}

static void message(char *b)
{
	const Meatz *g = &game;
	char *p = b;

	switch (g->last) {
	case MZ_E_GEM: p = cat(p, "Gem! +10"); break;
	case MZ_E_KEY: p = cat(p, "A key"); break;
	case MZ_E_DOOR: p = cat(p, "Door open +5"); break;
	case MZ_E_LOCKED: p = cat(p, "Locked: find the key"); break;
	case MZ_E_PUSH: p = cat(p, "You push"); break;
	case MZ_E_TELE: p = cat(p, "Zip!"); break;
	case MZ_E_GEMS: p = cat(p, "Gems left: "); p = num(p, g->gems); break;
	case MZ_E_MOLEKILL: p = cat(p, "Mole crushed: gem"); break;
	default:
		p = cat(p, g->state == MZ_PLAY ? "OK wait  Back exit"
					      : "OK go on  Back exit");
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
	gui_center(43, "OK go on", 0);
}

static void draw(void)
{
	const Meatz *g = &game;
	char b[34], *p;
	int x0, y0, tx, ty, w, i;
	const Sprite *s;

	gui_clear();
	gui_fill(0, 0, GUI_W - 1, 6, 1);
	gui_text(2, 1, "Meatzari", 1);
	p = b;
	p = cat(p, "L"); p = num(p, g->level);
	p = cat(p, " *"); p = num(p, g->gems);
	if (g->keys) { p = cat(p, " K"); p = num(p, g->keys); }
	p = cat(p, " "); p = num(p, g->score);
	*p = 0;
	w = (int)(p - b) * 4;
	gui_text(GUI_W - 2 - w, 1, b, 1);
	x0 = g->px - VCOLS / 2;
	y0 = g->py - VROWS / 2;
	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x0 > MZ_W - VCOLS) x0 = MZ_W - VCOLS;
	if (y0 > MZ_H - VROWS) y0 = MZ_H - VROWS;
	for (ty = 0; ty < VROWS; ty++)
		for (tx = 0; tx < VCOLS; tx++) {
			s = tilespr(g->tile[y0 + ty][x0 + tx]);
			if (s)
				spr_draw(s, tx * TILE, VY + ty * TILE, SPR_COPY, &screen);
		}
	for (i = 0; i < MZ_MOLES; i++) {
		const MzMole *m = &g->mole[i];

		if (m->alive && m->x >= x0 && m->x < x0 + VCOLS &&
		    m->y >= y0 && m->y < y0 + VROWS)
			spr_draw(&sp_mole, (m->x - x0) * TILE,
				 VY + (m->y - y0) * TILE, SPR_COPY, &screen);
	}
	spr_draw(&sp_miner, (g->px - x0) * TILE, VY + (g->py - y0) * TILE,
		 SPR_COPY, &screen);
	if (g->state == MZ_DEAD) {
		char c[24];

		p = c; p = cat(p, "score "); p = num(p, (long) g->score); *p = 0;
		box("HIL ZARA!", g->last == MZ_E_MOLE ? "A mole got you" :
		    "A rock got you", c);
	} else if (g->state == MZ_WON) {
		char c[24];

		p = c; p = cat(p, "score "); p = num(p, (long) g->score); *p = 0;
		box("IRABAZI!", "Out of the mine", c);
	}
	message(b);
	gui_text(2, 58, b, 0);
	gui_flush();
}

/* The world moves on its own: a turn of waiting when no key came for
 * IDLE_MS, so a rock or a mole does not stand still while the miner does. */
#define IDLE_MS	600

static long now(void)
{
	struct tms t;

	return (long) times(&t);
}

int main(void)
{
	struct gui_in in;
	struct tms t;
	unsigned long seed;
	long next;
	int k, ms;

	if (gui_open() < 0) return 1;
	memset(&in, 0, sizeof in);
	in.rep = KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT;
	in.rep_ms = 170;
	seed = (unsigned long) times(&t) ^ ((unsigned long) getpid() << 16);
	if (seed == 0) seed = 0x2468ACEu;
	mz_init(&game, (uint32_t) seed);
	draw();
	next = now() + (long) IDLE_MS * CLK_TCK / 1000;
	for (;;) {
		ms = -1;			/* after a run: wait for a key */
		if (game.state == MZ_PLAY) {
			ms = (int) ((next - now()) * 1000 / CLK_TCK);
			if (ms < 0) ms = 0;
		}
		k = gui_input(&in, KEY_BACK, ms) & ~KEY_LONG;
		if (k == KEY_BACK) break;
		if (game.state == MZ_PLAY && k == 0) {
			if (now() < next) continue;
			mz_turn(&game, 0);
			next = now() + (long) IDLE_MS * CLK_TCK / 1000;
			draw();
			continue;
		}
		if (game.state != MZ_PLAY) {
			if (k == KEY_OK) {
				if (game.state == MZ_WON) mz_next(&game);
				else mz_restart(&game);
				next = now() + (long) IDLE_MS * CLK_TCK / 1000;
				draw();
			}
			continue;
		}
		if (k == KEY_UP) mz_turn(&game, MZ_UP);
		else if (k == KEY_DOWN) mz_turn(&game, MZ_DOWN);
		else if (k == KEY_LEFT) mz_turn(&game, MZ_LEFT);
		else if (k == KEY_RIGHT) mz_turn(&game, MZ_RIGHT);
		else if (k == KEY_OK) mz_turn(&game, 0);
		else continue;
		next = now() + (long) IDLE_MS * CLK_TCK / 1000;
		draw();
	}
	gui_close();
	return 0;
}
