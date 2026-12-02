/* SPDX-License-Identifier: GPL-3.0-or-later
 * kaosui - Kaosa ("chaos"): three toys of nonlinear mathematics, a menu of
 * Lorenz attractor, Logistic map and Game of life.
 *
 * The maths is src/lib/chaos (pure integer code, host-tested); this file
 * draws it and reads the buttons.  Black title bar with the name, the
 * keys on the bottom line, as the other games.  Only one toy runs at a
 * time and they share one block of memory (about 0.4 KB) besides the
 * frame buffer.  Nothing is saved: no files, no flash writes.
 *
 *	menu	Up/Down choose, OK open, Back leave
 *	Lorenz	Up/Down change rho (the orbit follows at once), OK restart
 *	Logistic Left/Right move the cursor along r, Up zoom in, Down out,
 *		OK the whole picture again
 *	Life	OK pause/run, Up/Down speed, Left a new start, Right one
 *		step while paused
 *	Back	back to the menu
 */
#include <sys/types.h>
#include <sys/times.h>
#include <string.h>
#include <unistd.h>
#include "gui.h"
#include "chaoscore.h"

#define TOP	8		/* the picture starts under the title bar */
#define HINT	58

static unsigned long seed;

static uint16_t rng(void *ctx, uint16_t n)
{
	(void) ctx;
	seed ^= seed << 13;
	seed ^= seed >> 17;
	seed ^= seed << 5;
	return (uint16_t)((seed >> 3) % (n ? n : 1));
}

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

/* The black title bar: the name on the left, an optional status on the right. */
static void title(const char *name, const char *right)
{
	gui_fill(0, 0, GUI_W - 1, 6, 1);
	gui_text(2, 1, name, 1);
	if (right) gui_text(GUI_W - 2 - (int) strlen(right) * 4, 1, right, 1);
}

static void hint(const char *s)
{
	gui_fill(0, 56, GUI_W - 1, 63, 0);
	gui_text(2, HINT, s, 0);
}

/*===========================================================================*
 *				the toys' memory			     *
 *===========================================================================*/

#define TRAIL 160

static union {
	struct {
		Lorenz l;
		uint16_t pt[TRAIL];	/* x in the high byte, y in the low */
		uint8_t head, n;
	} lor;
	struct {
		int64_t lo, span;
		uint8_t col, cur;	/* the column being drawn, the cursor */
	} lg;
	struct {
		Life l;
		uint8_t seed, speed, paused;
	} life;
} u;

/*===========================================================================*
 *				Lorenz					     *
 *===========================================================================*/

/* A line between two points (Bresenham): the trail is a worm, not dust. */
static void seg(int x0, int y0, int x1, int y1)
{
	int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
	int dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
	int err = dx + dy, e2;

	for (;;) {
		gui_pixel(x0, y0, 1);
		if (x0 == x1 && y0 == y1) break;
		e2 = 2 * err;
		if (e2 >= dy) { err += dy; x0 += sx; }
		if (e2 <= dx) { err += dx; y0 += sy; }
	}
}

static void lor_draw(void)
{
	char b[16], *p = b;
	int i, k, v, w, rho = (int)(u.lor.l.rho >> 15);	/* half units */

	gui_clear();
	p = cat(p, "rho "); p = num(p, rho / 2);
	if (rho & 1) p = cat(p, ".5");
	*p = 0;
	title("Lorenz", b);
	for (i = 1; i < u.lor.n; i++) {
		k = (u.lor.head - 1 - i + TRAIL) % TRAIL;
		v = u.lor.pt[k];
		w = u.lor.pt[(k + 1) % TRAIL];
		seg(v >> 8, TOP + (v & 0xFF), w >> 8, TOP + (w & 0xFF));
	}
	if (u.lor.n) {		/* the head, a little bigger */
		v = u.lor.pt[(u.lor.head + TRAIL - 1) % TRAIL];
		gui_fill((v >> 8) - 1, TOP + (v & 0xFF) - 1, (v >> 8) + 1,
			 TOP + (v & 0xFF) + 1, 1);
	}
	hint("Up/Down rho  OK restart");
	gui_flush();
}

static void lor_start(int32_t rho)
{
	lor_init(&u.lor.l, rho);
	u.lor.head = u.lor.n = 0;
}

static void lor_tick(void)
{
	int i, sx, sy;

	for (i = 0; i < 6; i++) {
		lor_step(&u.lor.l);
		if (i % 3 == 0) {
			lor_project(&u.lor.l, &sx, &sy);
			u.lor.pt[u.lor.head] = (uint16_t)((sx << 8) | sy);
			u.lor.head = (uint8_t)((u.lor.head + 1) % TRAIL);
			if (u.lor.n < TRAIL) u.lor.n++;
		}
	}
}

/*===========================================================================*
 *				logistic map				     *
 *===========================================================================*/

static void lg_status(void)
{
	char b[32], *p = b;
	int64_t r = lg_r(u.lg.lo, u.lg.span, u.lg.cur);
	long frac = (long)(((r & (LG_ONE - 1)) * 10000) >> 28);

	gui_fill(0, 56, GUI_W - 1, 63, 0);
	/* the cursor: a little triangle under the picture */
	gui_pixel(u.lg.cur, 56, 1);
	gui_hline(u.lg.cur - 1, u.lg.cur + 1, 57, 1);
	p = cat(p, "r="); p = num(p, (long)(r >> 28)); p = cat(p, ".");
	if (frac < 1000) p = cat(p, "0");
	if (frac < 100) p = cat(p, "0");
	if (frac < 10) p = cat(p, "0");
	p = num(p, frac);
	p = cat(p, "  Up zoom  OK all");
	*p = 0;
	gui_text(2, HINT, b, 0);
	gui_flush();
}

static void lg_restart(void)
{
	char b[16], *p = b;

	gui_clear();
	p = cat(p, "x"); p = num(p, (long)((LG_RMAX - LG_RMIN) / u.lg.span));
	*p = 0;
	title("Logistic map", b);
	u.lg.col = 0;
	lg_status();
}

static void lg_sweep(int ncols)
{
	uint64_t m;
	int k, c;

	for (c = 0; c < ncols && u.lg.col < LG_COLS; c++, u.lg.col++) {
		m = lg_column(lg_r(u.lg.lo, u.lg.span, u.lg.col));
		for (k = 0; k < LG_ROWS; k++)
			if ((m >> k) & 1) gui_pixel(u.lg.col, TOP + (LG_ROWS - 1 - k), 1);
	}
	gui_flush();
}

/* Move the cursor, or the window when the cursor is at its edge. */
static void lg_move(int d)
{
	int c = u.lg.cur + d;

	if (c >= 0 && c < LG_COLS) {
		u.lg.cur = (uint8_t) c;
		lg_status();
		return;
	}
	if (u.lg.span == LG_RMAX - LG_RMIN) return;	/* all of it is shown */
	u.lg.lo += d * (u.lg.span / 4);
	if (u.lg.lo < LG_RMIN) u.lg.lo = LG_RMIN;
	if (u.lg.lo + u.lg.span > LG_RMAX) u.lg.lo = LG_RMAX - u.lg.span;
	lg_restart();
}

static void lg_zoom_at(int in)
{
	int64_t r = lg_r(u.lg.lo, u.lg.span, u.lg.cur);

	lg_zoom(&u.lg.lo, &u.lg.span, r, in);
	u.lg.cur = (uint8_t)((r - u.lg.lo) * (LG_COLS - 1) / u.lg.span);
	if (r < u.lg.lo || r > u.lg.lo + u.lg.span) u.lg.cur = LG_COLS / 2;
	lg_restart();
}

static void lg_open(void)
{
	u.lg.lo = LG_RMIN;
	u.lg.span = LG_RMAX - LG_RMIN;
	u.lg.cur = LG_COLS / 2;
	lg_restart();
}

/*===========================================================================*
 *				life					     *
 *===========================================================================*/

static void life_draw(void)
{
	char b[24], *p = b;
	int x, y;

	gui_clear();
	p = cat(p, "gen "); p = num(p, (long) u.life.l.gen);
	p = cat(p, "  pop "); p = num(p, life_pop(&u.life.l));
	*p = 0;
	title("Life", b);
	for (y = 0; y < LIFE_H; y++)
		for (x = 0; x < LIFE_W; x++)
			if (life_cell(&u.life.l, x, y))
				gui_fill(x * 2, TOP + y * 2, x * 2 + 1, TOP + y * 2 + 1, 1);
	hint(u.life.paused ? "paused  Right step  OK run"
			   : "OK pause  Left new  Up/Down speed");
	gui_flush();
}

static const int life_ms[5] = { 400, 200, 100, 50, 20 };

static void life_open(void)
{
	life_seed(&u.life.l, u.life.seed, rng, 0);
	life_draw();
}

/*===========================================================================*
 *				menu and main loop			     *
 *===========================================================================*/

static const char *const toy[3] = { "Lorenz attractor", "Logistic map", "Game of life" };

static void menu_draw(int sel)
{
	int i, y;

	gui_clear();
	title("Kaosa", 0);
	for (i = 0; i < 3; i++) {
		y = 12 + i * 12;
		if (i == sel) gui_fill(2, y - 2, GUI_W - 3, y + 8, 1);
		gui_text(8, y, toy[i], i == sel);
	}
	hint("OK open  Back exit");
	gui_flush();
}

#define S_MENU 0
#define S_LOR 1
#define S_LG 2
#define S_LIFE 3

int main(void)
{
	struct gui_in in;
	struct tms t;
	int scr = S_MENU, sel = 0, k, ms;

	if (gui_open() < 0) return 1;
	memset(&in, 0, sizeof in);
	seed = (unsigned long) times(&t) ^ ((unsigned long) getpid() << 16);
	if (seed == 0) seed = 0x13579BDu;
	menu_draw(sel);
	for (;;) {
		in.rep = scr == S_MENU || scr == S_LIFE ? 0 : KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT;
		in.rep_ms = 80;
		ms = -1;
		if (scr == S_LOR) ms = 40;
		else if (scr == S_LG && u.lg.col < LG_COLS) ms = 1;
		else if (scr == S_LIFE && !u.life.paused) ms = life_ms[u.life.speed];
		k = gui_input(&in, KEY_BACK | (scr == S_MENU ? KEY_OK : 0), ms) & ~KEY_LONG;
		if (k == KEY_BACK) {
			if (scr == S_MENU) break;
			scr = S_MENU;
			menu_draw(sel);
			continue;
		}
		switch (scr) {
		case S_MENU:
			if (k == KEY_UP) sel = (sel + 2) % 3;
			else if (k == KEY_DOWN) sel = (sel + 1) % 3;
			else if (k == KEY_OK) {
				scr = S_LOR + sel;
				memset(&u, 0, sizeof u);
				if (scr == S_LOR) lor_start(28 * LOR_ONE);
				else if (scr == S_LG) lg_open();
				else { u.life.speed = 2; life_open(); }
				break;
			}
			menu_draw(sel);
			break;
		case S_LOR:
			if (k == KEY_UP && u.lor.l.rho < 45 * LOR_ONE) u.lor.l.rho += LOR_ONE / 2;
			else if (k == KEY_DOWN && u.lor.l.rho > LOR_ONE / 2) u.lor.l.rho -= LOR_ONE / 2;
			else if (k == KEY_OK) lor_start(u.lor.l.rho);
			lor_tick();
			lor_draw();
			break;
		case S_LG:
			if (k == KEY_LEFT) lg_move(-3);
			else if (k == KEY_RIGHT) lg_move(3);
			else if (k == KEY_UP) lg_zoom_at(1);
			else if (k == KEY_DOWN) lg_zoom_at(0);
			else if (k == KEY_OK) lg_open();
			if (u.lg.col < LG_COLS) lg_sweep(6);
			break;
		default:	/* life */
			if (k == KEY_OK) u.life.paused ^= 1;
			else if (k == KEY_UP && u.life.speed < 4) u.life.speed++;
			else if (k == KEY_DOWN && u.life.speed > 0) u.life.speed--;
			else if (k == KEY_LEFT) {
				u.life.seed = (uint8_t)((u.life.seed + 1) % LIFE_SEEDS);
				life_seed(&u.life.l, u.life.seed, rng, 0);
			} else if (k == KEY_RIGHT && u.life.paused) life_step(&u.life.l);
			else if (k == 0 && !u.life.paused) life_step(&u.life.l);
			life_draw();
			break;
		}
	}
	gui_close();
	return 0;
}
