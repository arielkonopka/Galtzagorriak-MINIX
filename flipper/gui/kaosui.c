/* SPDX-License-Identifier: GPL-3.0-or-later
 * kaosui - Kaosa ("chaos"): six toys of nonlinear mathematics, a menu of
 * Lorenz attractor, Logistic map, Game of life, Mandelbrot / Julia, IFS and
 * Koch snowflake.
 *
 * The maths is src/lib/chaos (pure integer code, host-tested); this file
 * draws it and reads the buttons.  Black title bar with the name, the
 * keys on the bottom line, as the other games.  Only one toy runs at a
 * time and they share one block of memory (about 0.7 KB) besides the
 * frame buffer.  Nothing is saved: no files, no flash writes.
 *
 *	menu	Up/Down choose, OK open, Back leave
 *	Lorenz	Up/Down change rho (the orbit follows at once), OK restart
 *	Logistic Left/Right move the cursor along r, Up zoom in, Down out,
 *		OK the whole picture again
 *	Life	OK pause/run, Up/Down speed, Left a new start, Right one
 *		step while paused
 *	Mandelbrot / Julia  the Mandelbrot map on the left, the Julia set of the
 *		point under its cursor on the right, redrawn while you move:
 *		arrows move the cursor, OK zooms the map in on it (x4 a
 *		step up to x16384, then the whole map), OK held zooms out a
 *		step.  Grey levels
 *		are ordered (Bayer) dithering of how long a point takes to
 *		escape; drawn a few columns at a time so the keys stay alive.
 *		The menu's last row, Dither, also offers Floyd-Steinberg and
 *		Hilbert (Riemersma, #675: each picture is drawn along a
 *		Hilbert curve, carrying the error).
 *	IFS	the chaos game of 1-4 affine maps: Up/Down a row, Left/Right
 *		its value (maps, which map, scale, squeeze, shear, turn,
 *		mirror, move), OK the next preset
 *	Koch	the snowflake by substitution: OK/Right a level up, Left down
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
	struct {
		int32_t mx, my, step;	/* the map's centre and pixel size (Q28) */
		int32_t cr, ci;		/* the cursor's c */
		uint8_t zoom, mcol, jcol;	/* columns drawn so far */
		uint8_t px, py, opx, opy;	/* the cursor's pixel, the last one */
		uint16_t mi, ji;	/* Hilbert: the curve's points done */
		FrErr me, je;		/* Hilbert: the two error histories */
		FrFs mf, jf;		/* Floyd-Steinberg: the carried errors */
		uint64_t map[FR_H];	/* the map as drawn: what the cursor
					 * covers (Hilbert pixels cannot be
					 * computed again on their own) */
	} fr;
	struct {
		IfsPar p[IFS_MAX];
		IfsMap m[IFS_MAX];
		int32_t x, y;		/* the chaos game's point */
		int32_t bx, by, bw, bh;	/* its box, found first (fitting) */
		uint16_t pts;		/* points so far, the fitting's too */
		uint8_t n, cur, row, preset, edited;
	} ifs;
	struct {
		uint8_t level;
	} koch;
} u;
#define D_BAYER	0		/* the fractals' dither */
#define D_FS	1
#define D_HIL	2
static uint8_t fr_dmode;	/* D_*, until Kaosa ends; nothing is saved */
static const char *const dname[3] = { "Bayer", "Floyd-Steinberg", "Hilbert" };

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
 *				Mandelbrot and Julia			     *
 *===========================================================================*/

#define JSTEP	(FR_ONE / 20)	/* the Julia plane: 3.2 x 2.4 around 0 */
#define FR_COLS	8		/* columns drawn between two looks at the keys */

static int fr_maxit(void)
{
	return FR_ZMAXIT(u.fr.zoom);
}

/* Is the map's pixel (x, y) black? */
static int fr_mpix(int x, int y)
{
	int32_t cr = u.fr.mx + (x - 32) * u.fr.step;
	int32_t ci = u.fr.my + (y - 24) * u.fr.step;
	int m = fr_maxit();

	int lev = fr_level(fr_iter(0, 0, cr, ci, m), m);

	return fr_dmode == D_FS ? fr_fsdither(&u.fr.mf, lev, y) : fr_dither(lev, x, y);
}

/* A pixel of the map onto the screen and into u.fr.map. */
static void fr_mset(int x, int y, int b)
{
	uint64_t bit = (uint64_t) 1 << x;

	if (b) u.fr.map[y] |= bit;
	else u.fr.map[y] &= ~bit;
	gui_pixel(x, TOP + y, b);
}

static void fr_mcolumn(int x)
{
	int y;

	for (y = 0; y < FR_H; y++) fr_mset(x, y, fr_mpix(x, y));
}

/* Hilbert: the next points of a picture's curve, until n pixels are drawn
 * (points below the map are skipped).  julia: the right picture. */
static void fr_hsteps(int julia, int n)
{
	uint16_t *d = julia ? &u.fr.ji : &u.fr.mi;
	FrErr *h = julia ? &u.fr.je : &u.fr.me;
	int x, y, it, m = fr_maxit();

	while (n > 0 && *d < FR_HN * FR_HN) {
		fr_hilbert((*d)++, &x, &y);
		if (y >= FR_H) continue;
		n--;
		if (julia) {
			it = fr_iter((x - 32) * JSTEP, (y - 24) * JSTEP,
				     u.fr.cr, u.fr.ci, 40);
			gui_pixel(FR_W + x, TOP + y, fr_rdither(h, fr_level(it, 40)));
		} else {
			it = fr_iter(0, 0, u.fr.mx + (x - 32) * u.fr.step,
				     u.fr.my + (y - 24) * u.fr.step, m);
			fr_mset(x, y, fr_rdither(h, fr_level(it, m)));
		}
	}
}

static void fr_jcolumn(int x)
{
	int y, n;

	for (y = 0; y < FR_H; y++) {
		n = fr_iter((x - 32) * JSTEP, (y - 24) * JSTEP, u.fr.cr, u.fr.ci, 40);
		n = fr_level(n, 40);
		gui_pixel(FR_W + x, TOP + y, fr_dmode == D_FS
			  ? fr_fsdither(&u.fr.jf, n, y) : fr_dither(n, x, y));
	}
}

/* The cursor: a plus of five pixels, the opposite of the map under it.
 * Setting, not toggling: drawing it twice changes nothing. */
static void fr_plus(int px, int py, int show)
{
	static const signed char d[5][2] = { {0, 0}, {-1, 0}, {1, 0}, {0, -1}, {0, 1} };
	int i, x, y, b;

	for (i = 0; i < 5; i++) {
		x = px + d[i][0];
		y = py + d[i][1];
		if (x < 0 || x >= FR_W || y < 0 || y >= FR_H) continue;
		b = (int) (u.fr.map[y] >> x) & 1;	/* as drawn */
		gui_pixel(x, TOP + y, show ? !b : b);
	}
}

static char *fr_q(char *p, int32_t v, int plus)
{
	long a, f;

	if (v < 0) { *p++ = '-'; v = -v; }
	else if (plus) *p++ = '+';
	a = v >> 28;
	f = (long) (((int64_t) (v & (FR_ONE - 1)) * 100) >> 28);
	p = num(p, a);
	*p++ = '.';
	*p++ = (char) ('0' + f / 10);
	*p++ = (char) ('0' + f % 10);
	return p;
}

static void fr_title(void)
{
	char b[24], *p = b;

	p = fr_q(p, u.fr.cr, 0);
	p = fr_q(p, u.fr.ci, 1);
	*p++ = 'i';
	if (u.fr.zoom) { *p++ = ' '; *p++ = 'x'; p = num(p, 1L << (2 * u.fr.zoom)); }
	*p = 0;
	title("Mandelbrot", b);
}

/* The pixel of c in the map, or -1 when it is outside. */
static int fr_locate(void)
{
	int64_t x = (int64_t) (u.fr.cr - u.fr.mx) / u.fr.step + 32;
	int64_t y = (int64_t) (u.fr.ci - u.fr.my) / u.fr.step + 24;

	if (x < 0 || x >= FR_W || y < 0 || y >= FR_H) return -1;
	u.fr.px = (uint8_t) x;
	u.fr.py = (uint8_t) y;
	return 0;
}

static void fr_redraw(void)
{
	gui_clear();
	fr_title();
	hint("Arrows c  OK in  hold OK out");
	u.fr.mcol = 0;
	u.fr.jcol = 0;
	u.fr.mi = u.fr.ji = 0;
	memset(&u.fr.me, 0, sizeof u.fr.me);
	memset(&u.fr.je, 0, sizeof u.fr.je);
	memset(&u.fr.mf, 0, sizeof u.fr.mf);
	memset(&u.fr.jf, 0, sizeof u.fr.jf);
	memset(u.fr.map, 0, sizeof u.fr.map);	/* gui_clear: all white */
}

static void fr_open(void)
{
	u.fr.mx = -3 * (FR_ONE / 4);
	u.fr.my = 0;
	u.fr.step = FR_STEP(0);
	u.fr.cr = -2 * (FR_ONE / 5);
	u.fr.ci = 3 * (FR_ONE / 5);
	u.fr.zoom = 0;
	fr_locate();
	u.fr.opx = u.fr.px;
	u.fr.opy = u.fr.py;
	fr_redraw();
}

/* The cursor moved by (dx, dy) pixels: c follows and the Julia set starts
 * again (the old picture stays until its columns are redrawn). */
static void fr_move(int dx, int dy)
{
	int32_t cr = u.fr.cr + dx * u.fr.step, ci = u.fr.ci + dy * u.fr.step;
	int32_t ocr = u.fr.cr, oci = u.fr.ci;

	u.fr.cr = cr;
	u.fr.ci = ci;
	if (fr_locate() < 0) {		/* the edge of the map: stay */
		u.fr.cr = ocr;
		u.fr.ci = oci;
		fr_locate();
		return;
	}
	u.fr.jcol = 0;
	u.fr.ji = 0;
	memset(&u.fr.je, 0, sizeof u.fr.je);
	memset(&u.fr.jf, 0, sizeof u.fr.jf);
	fr_title();
}

/* OK: zoom in on c (x4 each, up to x16384, then the whole map again); a
 * held OK (out): one step back out, around c.  First c comes back into the
 * whole map, to the nearest point inside it: zoomed in near its edge the
 * cursor can go past it, and zooming there again and again would carry c
 * ever further, to the end of Q4.28. */
static void fr_zoom(int out)
{
	int64_t x, y;

	if (out && u.fr.zoom == 0) return;	/* already the whole map */
	u.fr.zoom = (uint8_t) ((u.fr.zoom + (out ? FR_ZOOMS - 1 : 1)) % FR_ZOOMS);
	u.fr.mx = -3 * (FR_ONE / 4);		/* the whole map */
	u.fr.my = 0;
	u.fr.step = FR_STEP(0);
	if (fr_locate() < 0) {		/* c is outside it: to its edge */
		x = (int64_t) (u.fr.cr - u.fr.mx) / u.fr.step + 32;
		y = (int64_t) (u.fr.ci - u.fr.my) / u.fr.step + 24;
		/* the last Q4.28 unit fr_locate still takes (it truncates) */
		if (x < 0) u.fr.cr = u.fr.mx - 33 * u.fr.step + 1;
		if (x >= FR_W) u.fr.cr = u.fr.mx + (FR_W - 32) * u.fr.step - 1;
		if (y < 0) u.fr.ci = u.fr.my - 25 * u.fr.step + 1;
		if (y >= FR_H) u.fr.ci = u.fr.my + (FR_H - 24) * u.fr.step - 1;
		fr_locate();
	}
	if (u.fr.zoom) {			/* around c */
		u.fr.mx = u.fr.cr;
		u.fr.my = u.fr.ci;
		u.fr.step = FR_STEP(u.fr.zoom);
		fr_locate();
	}
	u.fr.opx = u.fr.px;
	u.fr.opy = u.fr.py;
	fr_redraw();
}

static int fr_busy(void)
{
	if (fr_dmode == D_HIL) return u.fr.mi < FR_HN * FR_HN || u.fr.ji < FR_HN * FR_HN;
	return u.fr.mcol < FR_W || u.fr.jcol < FR_W;
}

/* A few more columns of the two pictures, then the cursor on top. */
static void fr_work(void)
{
	int i;

	fr_plus(u.fr.opx, u.fr.opy, 0);
	if (fr_dmode == D_HIL) {	/* as many pixels as FR_COLS columns */
		fr_hsteps(0, FR_COLS * FR_H);
		fr_hsteps(1, FR_COLS * FR_H);
	} else {
		for (i = 0; i < FR_COLS && u.fr.mcol < FR_W; i++)
			fr_mcolumn(u.fr.mcol++);
		for (i = 0; i < FR_COLS && u.fr.jcol < FR_W; i++)
			fr_jcolumn(u.fr.jcol++);
	}
	fr_plus(u.fr.px, u.fr.py, 1);
	u.fr.opx = u.fr.px;
	u.fr.opy = u.fr.py;
	gui_flush();
}

/*===========================================================================*
 *				IFS					     *
 *===========================================================================*/

#define IFS_PW	80		/* the picture: 80 x 48 on the left */
#define IFS_FIT	400		/* points to find the attractor's box */
#define IFS_PTS	8000		/* points drawn, then it rests */
#define IFS_ROWS 9

static void ifs_restart(void)
{
	int i;

	for (i = 0; i < u.ifs.n; i++) ifs_make(&u.ifs.p[i], &u.ifs.m[i]);
	u.ifs.x = u.ifs.y = 0;
	u.ifs.pts = 0;
	gui_fill(0, TOP, IFS_PW - 1, TOP + 47, 0);
}

static void ifs_load(int k)
{
	memset(u.ifs.p, 0, sizeof u.ifs.p);
	u.ifs.n = (uint8_t) ifs_preset(k, u.ifs.p);
	u.ifs.preset = (uint8_t) k;
	u.ifs.cur = 0;
	u.ifs.edited = 0;
	ifs_restart();
}

static char *fx(char *p, int v, int den)	/* v/den with two decimals */
{
	int h;

	if (v < 0) { *p++ = '-'; v = -v; }
	h = (v * 100 + den / 2) / den;
	p = num(p, h / 100);
	*p++ = '.';
	*p++ = (char) ('0' + h / 10 % 10);
	*p++ = (char) ('0' + h % 10);
	return p;
}

static void ifs_panel(void)
{
	static const char *const lab[IFS_ROWS] = { "Maps", "Map", "Scale", "Sqz",
		"Shear", "Turn", "Mirror", "X", "Y" };
	const IfsPar *q = &u.ifs.p[u.ifs.cur];
	char b[16], *p;
	int i, first = u.ifs.row > 6 ? u.ifs.row - 6 : 0, y;

	gui_fill(IFS_PW, TOP, GUI_W - 1, 55, 0);
	gui_vline(IFS_PW, TOP, 55, 1);
	for (i = first; i < first + 7 && i < IFS_ROWS; i++) {
		p = cat(b, lab[i]);
		*p++ = ' ';
		switch (i) {
		case 0: p = num(p, u.ifs.n); break;
		case 1: p = num(p, u.ifs.cur + 1); *p++ = '/'; p = num(p, u.ifs.n); break;
		case 2: p = fx(p, q->s, 60); break;
		case 3: p = fx(p, q->q, 20); break;
		case 4: p = fx(p, q->k, 10); break;
		case 5: p = num(p, q->rot * 15); break;
		case 6: p = cat(p, q->mir ? "yes" : "no"); break;
		case 7: p = fx(p, q->tx, 60); break;
		default: p = fx(p, q->ty, 60); break;
		}
		*p = 0;
		y = 9 + (i - first) * 7;
		if (i == u.ifs.row) gui_fill(IFS_PW + 2, y - 1, GUI_W - 1, y + 5, 1);
		gui_text(IFS_PW + 3, y, b, i == u.ifs.row);
	}
}

static void ifs_title(void)
{
	char b[16], *p = cat(b, ifs_preset_name(u.ifs.preset));

	if (u.ifs.edited) *p++ = '*';
	*p = 0;
	title("IFS", b);
}

static void ifs_open(void)
{
	gui_clear();
	ifs_load(0);
	ifs_title();
	ifs_panel();
	hint("^/v row  </> set  OK preset");
}

/* Left/Right on the chosen row. */
static void ifs_change(int d)
{
	IfsPar *q = &u.ifs.p[u.ifs.cur];
	int v;

	switch (u.ifs.row) {
	case 0:				/* a new map: half size, unturned */
		v = u.ifs.n + d;
		if (v < 1 || v > IFS_MAX) return;
		if (v > u.ifs.n) {
			memset(&u.ifs.p[u.ifs.n], 0, sizeof u.ifs.p[0]);
			u.ifs.p[u.ifs.n].s = 30;
			u.ifs.p[u.ifs.n].q = 20;
		}
		u.ifs.n = (uint8_t) v;
		if (u.ifs.cur >= v) u.ifs.cur = (uint8_t) (v - 1);
		break;
	case 1:
		u.ifs.cur = (uint8_t) ((u.ifs.cur + u.ifs.n + d) % u.ifs.n);
		ifs_panel();
		gui_flush();
		return;			/* only which map is shown */
	case 2: v = q->s + d; if (v < 1 || v > 60) return; q->s = (int8_t) v; break;
	case 3: v = q->q + d; if (v < 1 || v > 40) return; q->q = (int8_t) v; break;
	case 4: v = q->k + d; if (v < -20 || v > 20) return; q->k = (int8_t) v; break;
	case 5: q->rot = (int8_t) ((q->rot + d + 36) % 24 - 12); break;
	case 6: q->mir = (int8_t) !q->mir; break;
	case 7: v = q->tx + d; if (v < -90 || v > 90) return; q->tx = (int8_t) v; break;
	default: v = q->ty + d; if (v < -90 || v > 90) return; q->ty = (int8_t) v; break;
	}
	u.ifs.edited = 1;
	ifs_title();
	ifs_panel();
	ifs_restart();
}

static int ifs_busy(void)
{
	return u.ifs.pts < IFS_FIT + IFS_PTS;
}

/* More points of the chaos game: first unseen, to find the box the
 * attractor needs, then drawn into it (an edited system always fits). */
static void ifs_work(int n)
{
	int k, px, py, w, h, ox, oy, num, den;
	int64_t dx, dy;

	while (n-- > 0 && ifs_busy()) {
		k = ifs_pick(u.ifs.m, u.ifs.n, rng(0, 65535));
		ifs_apply(&u.ifs.m[k], &u.ifs.x, &u.ifs.y);
		u.ifs.pts++;
		if (u.ifs.pts < 20) continue;		/* onto the attractor */
		if (u.ifs.pts == 20) {
			u.ifs.bx = u.ifs.x; u.ifs.by = u.ifs.y;
			u.ifs.bw = u.ifs.bh = 0;
		}
		if (u.ifs.pts <= IFS_FIT) {		/* the box */
			if (u.ifs.x < u.ifs.bx) { u.ifs.bw += u.ifs.bx - u.ifs.x; u.ifs.bx = u.ifs.x; }
			if (u.ifs.x > u.ifs.bx + u.ifs.bw) u.ifs.bw = u.ifs.x - u.ifs.bx;
			if (u.ifs.y < u.ifs.by) { u.ifs.bh += u.ifs.by - u.ifs.y; u.ifs.by = u.ifs.y; }
			if (u.ifs.y > u.ifs.by + u.ifs.bh) u.ifs.bh = u.ifs.y - u.ifs.by;
			continue;
		}
		/* scale: the box into 76 x 44, the tighter side decides */
		w = u.ifs.bw > 0 ? u.ifs.bw : 1;
		h = u.ifs.bh > 0 ? u.ifs.bh : 1;
		if ((int64_t) 76 * h > (int64_t) 44 * w) { num = 44; den = h; }
		else { num = 76; den = w; }
		ox = 2 + (76 - (int) ((int64_t) w * num / den)) / 2;
		oy = 2 + (44 - (int) ((int64_t) h * num / den)) / 2;
		dx = (int64_t) (u.ifs.x - u.ifs.bx) * num / den;
		dy = (int64_t) (u.ifs.y - u.ifs.by) * num / den;
		px = ox + (int) dx;
		py = TOP + 47 - oy - (int) dy;		/* y up */
		if (px >= 0 && px < IFS_PW && py >= TOP && py < TOP + 48)
			gui_pixel(px, py, 1);
	}
	gui_flush();
}

static void ifs_key(int k)
{
	if (k == KEY_UP) { u.ifs.row = (uint8_t) ((u.ifs.row + IFS_ROWS - 1) % IFS_ROWS); ifs_panel(); }
	else if (k == KEY_DOWN) { u.ifs.row = (uint8_t) ((u.ifs.row + 1) % IFS_ROWS); ifs_panel(); }
	else if (k == KEY_LEFT) ifs_change(-1);
	else if (k == KEY_RIGHT) ifs_change(1);
	else if (k == KEY_OK) {
		ifs_load((u.ifs.preset + 1) % IFS_PRESETS);
		ifs_title();
		ifs_panel();
	}
	ifs_work(300);
}

/*===========================================================================*
 *				Koch snowflake				     *
 *===========================================================================*/

#define KSIDE	41		/* pixels: the snowflake fits 48 rows */

static void koch_draw(void)
{
	/* the six directions, Q8, screen y down */
	static const short kx[6] = { 256, 128, -128, -256, -128, 128 };
	static const short ky[6] = { 0, -222, -222, 0, 222, 222 };
	char b[20], *p;
	long i, n = 3L << (2 * u.koch.level);
	int32_t x, y, len, nx, ny;
	int d, l;

	gui_clear();
	p = cat(b, "level ");
	p = num(p, u.koch.level);
	*p++ = ' ';
	p = num(p, n);
	*p = 0;
	title("Koch", b);
	len = (int32_t) KSIDE << 8;			/* Q8 */
	for (l = 0; l < u.koch.level; l++) len /= 3;
	x = (64 << 16) - ((int32_t) KSIDE << 15);	/* Q16: the top-left corner */
	y = (int32_t) (32 << 16) - (int32_t) (KSIDE * 65536L * 289 / 1000);
	for (i = 0; i < n; i++) {
		d = koch_dir(u.koch.level, i);
		nx = x + kx[d] * len;
		ny = y + ky[d] * len;
		seg((int) (x >> 16), (int) (y >> 16), (int) (nx >> 16), (int) (ny >> 16));
		x = nx;
		y = ny;
	}
	hint("OK next level  </> level");
	gui_flush();
}

static void koch_key(int k)
{
	if (k == KEY_OK || k == KEY_RIGHT)
		u.koch.level = (uint8_t) ((u.koch.level + 1) % (KOCH_MAXLEV + 1));
	else if (k == KEY_LEFT)
		u.koch.level = (uint8_t) ((u.koch.level + KOCH_MAXLEV) % (KOCH_MAXLEV + 1));
	else return;
	koch_draw();
}

/*===========================================================================*
 *				menu and main loop			     *
 *===========================================================================*/

#define NTOYS 6
#define NROWS 7		/* the toys and the fractals' dither */
#define MROWS 5		/* rows on the screen */
static const char *const toy[NROWS] = { "Lorenz attractor", "Logistic map", "Game of life",
					 "Mandelbrot / Julia", "IFS", "Koch snowflake",
					 "Dither" };

static void menu_draw(int sel)
{
	int i, y, first;

	gui_clear();
	title("Kaosa", 0);
	first = sel >= MROWS ? sel - MROWS + 1 : 0;
	for (i = first; i < first + MROWS; i++) {
		y = 10 + (i - first) * 9;
		if (i == sel) gui_fill(2, y - 1, GUI_W - 3, y + 7, 1);
		gui_text(8, y, toy[i], i == sel);
		if (i == NTOYS)
			gui_text(GUI_W - 2 - 4 * (int) strlen(dname[fr_dmode]), y,
				 dname[fr_dmode], i == sel);
	}
	hint("OK open  Back exit");
	gui_flush();
}

#define S_MENU 0
#define S_LOR 1
#define S_LG 2
#define S_LIFE 3
#define S_FR 4
#define S_IFS 5
#define S_KOCH 6

#define FR_OUT	0x40		/* fr_key: OK held */

/* The fractals read the keys raw (presses, repeats, releases) to tell a
 * held OK from a short one: a short OK (its release) zooms in, OK held
 * past the first repeat (~0.4 s) zooms out once.  Back counts on its
 * release, so that release does not reach the menu as a second Back. */
static int fr_key(struct gui_in *in, int k)
{
	static uint8_t okdown, okout;

	if (k & GUI_UP) {
		if ((k & KEY_BACK) && (k & GUI_CLICK)) return KEY_BACK;
		if (k & KEY_OK) {
			k = okdown && !okout && (k & GUI_CLICK) ? KEY_OK : 0;
			okdown = okout = 0;
			return k;
		}
		return 0;
	}
	if (k == KEY_OK) {
		if (!okdown) { okdown = 1; return 0; }	/* the press */
		if (okout || !(in->down & KEY_OK)) return 0;
		okout = 1;				/* the first repeat */
		return FR_OUT;
	}
	return k == KEY_BACK ? 0 : k;
}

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
		if (scr == S_FR) in.rep |= KEY_OK;
		in.raw = scr == S_FR;
		in.rep_ms = 80;
		ms = -1;
		if (scr == S_LOR) ms = 40;
		else if (scr == S_LG && u.lg.col < LG_COLS) ms = 1;
		else if (scr == S_LIFE && !u.life.paused) ms = life_ms[u.life.speed];
		else if (scr == S_FR && fr_busy()) ms = 1;
		else if (scr == S_IFS && ifs_busy()) ms = 1;
		k = gui_input(&in, KEY_BACK | (scr == S_MENU || scr == S_FR ? KEY_OK : 0), ms);
		k = scr == S_FR ? fr_key(&in, k) : k & ~KEY_LONG;
		if (k == KEY_BACK) {
			if (scr == S_MENU) break;
			scr = S_MENU;
			menu_draw(sel);
			continue;
		}
		switch (scr) {
		case S_MENU:
			if (k == KEY_UP) sel = (sel + NROWS - 1) % NROWS;
			else if (k == KEY_DOWN) sel = (sel + 1) % NROWS;
			else if (k == KEY_OK && sel == NTOYS)
				fr_dmode = (uint8_t) ((fr_dmode + 1) % 3);
			else if (k == KEY_OK) {
				scr = S_LOR + sel;
				memset(&u, 0, sizeof u);
				if (scr == S_LOR) lor_start(28 * LOR_ONE);
				else if (scr == S_LG) lg_open();
				else if (scr == S_FR) { fr_open(); fr_work(); }
				else if (scr == S_IFS) { ifs_open(); ifs_work(300); }
				else if (scr == S_KOCH) koch_draw();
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
		case S_FR:
			if (k == KEY_LEFT) fr_move(-1, 0);
			else if (k == KEY_RIGHT) fr_move(1, 0);
			else if (k == KEY_UP) fr_move(0, -1);
			else if (k == KEY_DOWN) fr_move(0, 1);
			else if (k == KEY_OK) fr_zoom(0);
			else if (k == FR_OUT) fr_zoom(1);
			fr_work();
			break;
		case S_IFS:
			ifs_key(k);
			break;
		case S_KOCH:
			koch_key(k);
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
