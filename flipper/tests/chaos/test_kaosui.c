/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host test of Kaosa's Mandelbrot cursor: flipper/gui/kaosui.c itself, its
 * screen stubbed.  However the cursor and the zoom go, c stays near the
 * whole map, the cursor is drawn where c is, and the arrows move it. */
#include <stdio.h>
#include "gui.h"

/* No screen and no keys: the drawing goes nowhere. */
int gui_open(void) { return 0; }
void gui_close(void) { }
void gui_clear(void) { }
void gui_flush(void) { }
void gui_pixel(int x, int y, int on) { (void) x; (void) y; (void) on; }
void gui_hline(int x0, int x1, int y, int on)
{ (void) x0; (void) x1; (void) y; (void) on; }
void gui_vline(int x, int y0, int y1, int on)
{ (void) x; (void) y0; (void) y1; (void) on; }
void gui_fill(int x0, int y0, int x1, int y1, int on)
{ (void) x0; (void) y0; (void) x1; (void) y1; (void) on; }
int gui_text(int x, int y, const char *s, int inverse)
{ (void) x; (void) y; (void) s; (void) inverse; return 0; }
int gui_input(struct gui_in *in, int clicks, int ms)
{ (void) in; (void) clicks; (void) ms; return KEY_BACK; }

#define main kaosa_main
#include "kaosui.c"
#undef main

static int fails, total;
#define CHECK(c) do { total++; if (!(c)) { fails++; \
	printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

#define WX	(-3 * (FR_ONE / 4))	/* the whole map's centre (Q28) */
#define WSTEP	FR_STEP(0)

/* c's column in the whole map (may be outside it) */
static int64_t wx(void) { return ((int64_t) u.fr.cr - WX) / WSTEP + 32; }

/* The cursor is drawn where c is, in the map shown. */
static int at_c(void)
{
	return ((int64_t) u.fr.cr - u.fr.mx) / u.fr.step + 32 == u.fr.px &&
	       ((int64_t) u.fr.ci - u.fr.my) / u.fr.step + 24 == u.fr.py;
}

static void keys(int dx, int dy, int n)
{
	while (n-- > 0) fr_move(dx, dy);
}

/* The arrows move c (and the cursor with it) again. */
static int arrows_move(void)
{
	int32_t cr = u.fr.cr, ci = u.fr.ci;

	fr_move(u.fr.px ? -1 : 1, 0);
	fr_move(0, u.fr.py ? -1 : 1);
	return u.fr.cr != cr && u.fr.ci != ci && at_c();
}

int main(void)
{
	int i;
	int32_t cr, ci;

	/* zooming in all the way round on a c inside moves nothing */
	fr_open();
	cr = u.fr.cr;
	ci = u.fr.ci;
	for (i = 0; i < FR_ZOOMS; i++) {
		fr_zoom(0);
		CHECK(u.fr.cr == cr && u.fr.ci == ci && at_c());
		CHECK(i == FR_ZOOMS - 1 || (u.fr.px == 32 && u.fr.py == 24));
	}
	CHECK(u.fr.zoom == 0);

	/* the left edge of the whole map, OK, Left past its edge at x4, held
	 * OK: c comes back to the edge, where the cursor is, and arrows work;
	 * again and again, c stays there */
	fr_open();
	keys(-1, 0, 40);
	CHECK(u.fr.px == 0);
	for (i = 0; i < 20; i++) {
		fr_zoom(0);
		keys(-1, 0, 40);
		CHECK(wx() < 0);		/* past the whole map */
		fr_zoom(1);
		CHECK(u.fr.zoom == 0 && at_c() && u.fr.px == 0);
		CHECK(wx() == 0 && u.fr.ci == 3 * (FR_ONE / 5));	/* ci kept */
		if (i == 0) cr = u.fr.cr;
		CHECK(u.fr.cr == cr);
	}
	CHECK(arrows_move());

	/* the same at the opposite corner */
	fr_open();
	keys(1, 0, 70);
	keys(0, 1, 70);
	CHECK(u.fr.px == FR_W - 1 && u.fr.py == FR_H - 1);
	for (i = 0; i < 20; i++) {
		fr_zoom(0);
		keys(1, 0, 40);
		keys(0, 1, 40);
		fr_zoom(1);
		CHECK(at_c() && u.fr.px == FR_W - 1 && u.fr.py == FR_H - 1);
		if (i == 0) { cr = u.fr.cr; ci = u.fr.ci; }
		CHECK(u.fr.cr == cr && u.fr.ci == ci);
	}
	CHECK(arrows_move());

	/* x4 and x16 in turn without the whole map: c does not drift */
	fr_open();
	keys(-1, 0, 40);
	fr_zoom(0);
	for (i = 0; i < 20; i++) {
		keys(-1, 0, 40);
		fr_zoom(0);
		CHECK(u.fr.zoom == 2 && at_c());
		fr_zoom(1);
		CHECK(u.fr.zoom == 1 && at_c());
		CHECK(wx() == 0);
	}
	CHECK(arrows_move());

	printf("%d checks, %d failed\n", total, fails);
	return fails != 0;
}
