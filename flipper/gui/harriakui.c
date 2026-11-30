/* SPDX-License-Identifier: GPL-3.0-or-later
 * harriakui - Harriak ("stones"), a falling-block puzzle, drawn upright for
 * a Flipper held on its side (portrait: 64 x 128 pixels).
 *
 * The rules are src/lib/harriak (host-tested, pure logic).  This file
 * draws the 64 x 128 picture ("visual" coordinates) through one pixel
 * function that turns it a quarter, so the screen's left edge is the
 * game's top: hold the Flipper with its screen end to the right (rotated
 * clockwise; the user's choice 2026-11-30, #535: it was the other way).  The buttons turn with it, so they sit where the
 * thumb expects them:
 *
 *	Up / Down	move the stone right / left
 *	Left		turn it
 *	Right		let it fall one row (soft drop)
 *	OK		drop it all the way
 *	Back		leave
 *
 * Up, Down and Right repeat while held.  A tick every har_period_ms()
 * lowers the stone.  Not a window app: it draws pixels (about 2 KB of RAM
 * and the frame buffer, only while it runs).  No files, no flash writes.
 */
#include <sys/types.h>
#include <sys/times.h>
#include <time.h>
#include <string.h>
#include <unistd.h>
#include "gui.h"
#include "harriakcore.h"

#define VW	64		/* the upright picture */
#define VH	128
#define CELL	4		/* pixels a cell: 3 of stone and a gap */
#define PX	0		/* the pit's frame, left edge */
#define PY	9		/* and its top (under the title bar) */
#define PIT_W	(HAR_W * CELL + 2)
#define PIT_H	(HAR_H * CELL + 2)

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

/* A pixel of the upright picture: its top is the screen's left edge, its
 * left the screen's bottom. */
static void vpix(int vx, int vy, int on)
{
	gui_pixel(vy, GUI_H - 1 - vx, on);
}

static void vfill(int x0, int y0, int x1, int y1, int on)
{
	int x, y;

	for (y = y0; y <= y1; y++)
		for (x = x0; x <= x1; x++)
			vpix(x, y, on);
}

/* Text in the 4x6 font, upright; inverse draws light on a dark bar. */
static int vtext(int x, int y, const char *s, int inverse)
{
	int x0 = x, c, r, b, bits;

	for (; *s != 0; s++, x += 4) {
		c = (unsigned char) *s;
		for (r = 0; r < 6; r++) {
			bits = gui_glyph_row(c, r);
			if (inverse) bits = ~bits;
			for (b = 0; b < 4; b++)
				vpix(x + b, y + r, bits & (0x80 >> b));
		}
	}
	return x - x0;
}

/* Append the decimal of n to p; return the new end. */
static char *putnum(char *p, unsigned long n)
{
	char t[8];
	int i = 0;

	do { t[i++] = (char)('0' + n % 10); n /= 10; } while (n && i < 8);
	while (i) *p++ = t[--i];
	return p;
}

/* One cell at pit cell (x, y): settled is a solid 3 x 3, the falling stone
 * a ring, so they differ with no colour. */
static void cell(int x, int y, int falling)
{
	int vx = PX + 1 + x * CELL, vy = PY + 1 + y * CELL;

	vfill(vx, vy, vx + 2, vy + 2, 1);
	if (falling) vpix(vx + 1, vy + 1, 0);
}

static void draw(void)
{
	char sc[10], *p;
	int x, y, nx = PX + PIT_W + 2;

	gui_clear();
	/* the title bar, black, the name in light */
	vfill(0, 0, VW - 1, 7, 1);
	vtext(18, 1, "Harriak", 1);
	/* the pit: a frame and the cells */
	for (x = 0; x < PIT_W; x++) {
		vpix(PX + x, PY, 1);
		vpix(PX + x, PY + PIT_H - 1, 1);
	}
	for (y = 0; y < PIT_H; y++) {
		vpix(PX, PY + y, 1);
		vpix(PX + PIT_W - 1, PY + y, 1);
	}
	for (y = 0; y < HAR_H; y++)
		for (x = 0; x < HAR_W; x++) {
			int c = har_cell(&game, x, y);

			if (c) cell(x, y, c == 2);
		}
	/* the side strip: the next stone, level, rows, score */
	vtext(nx, PY, "NEXT", 0);
	for (y = 0; y < 3; y++)
		for (x = 0; x < 3; x++)
			if (har_next_cell(&game, x, y)) {
				int vx = nx + 4 + x * CELL, vy = PY + 9 + y * CELL;

				vfill(vx, vy, vx + 2, vy + 2, 1);
			}
	vtext(nx, PY + 26, "LVL", 0);
	p = sc; p = putnum(p, (unsigned long) har_level(&game)); *p = 0;
	vtext(nx, PY + 33, sc, 0);
	vtext(nx, PY + 44, "ROWS", 0);
	p = sc; p = putnum(p, game.lines); *p = 0;
	vtext(nx, PY + 51, sc, 0);
	vtext(nx, PY + 62, "SCORE", 0);
	p = sc; p = putnum(p, game.score); *p = 0;
	vtext(nx, PY + 69, sc, 0);
	if (game.state == HAR_OVER) {
		vfill(PX + 3, PY + 40, PX + PIT_W - 4, PY + 56, 0);
		vtext(PX + 5, PY + 42, "AMAIERA!", 0);
		vtext(PX + 5, PY + 50, "OK again", 0);
	}
	/* the hint line */
	vtext(0, PY + PIT_H + 3, "OK drop", 0);
	vtext(0, PY + PIT_H + 11, "Back exit", 0);
	gui_flush();
}

/* The stone falls one row on the clock, as it does on Left. */
static long now(void)
{
	struct tms t;

	return (long) times(&t);
}

int main(void)
{
	struct gui_in in;
	long next;
	int k, ms;

	if (gui_open() < 0) return 1;
	memset(&in, 0, sizeof in);
	in.rep = KEY_UP | KEY_DOWN | KEY_RIGHT;
	in.rep_ms = 110;
	seed_init();
	har_init(&game, rng, 0);
	draw();
	next = now() + ((long) har_period_ms(&game) * CLK_TCK + 999) / 1000;
	for (;;) {
		ms = (int) ((next - now()) * 1000 / CLK_TCK);
		if (ms < 0) ms = 0;
		k = gui_input(&in, KEY_BACK, ms) & ~KEY_LONG;
		if (k == KEY_BACK) break;
		if (game.state == HAR_OVER) {
			if (k == KEY_OK) {
				har_init(&game, rng, 0);
				next = now() + ((long) har_period_ms(&game)
						* CLK_TCK + 999) / 1000;
				draw();
			}
			continue;
		}
		if (k == KEY_UP) har_move(&game, 1);
		else if (k == KEY_DOWN) har_move(&game, -1);
		else if (k == KEY_LEFT) har_rotate(&game);
		else if (k == KEY_RIGHT) har_step(&game);
		else if (k == KEY_OK) har_drop(&game);
		if (k != 0 || now() >= next) {
			if (k == 0) har_step(&game);	/* the clock */
			if (now() >= next)
				next = now() + ((long) har_period_ms(&game)
						* CLK_TCK + 999) / 1000;
			draw();
		}
	}
	gui_close();
	return 0;
}
