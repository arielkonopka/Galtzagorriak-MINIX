/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests of src/lib/chaos: the Lorenz system settles where the maths
 * says it does and stays on the butterfly, the logistic map shows its
 * periods, and the bit-sliced life equals a plain neighbour count. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "chaoscore.h"

static int fails, total;
#define CHECK(c) do { total++; if (!(c)) { fails++; \
	printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static uint32_t st = 2463534242u;
static uint16_t rng(void *ctx, uint16_t n)
{
	(void) ctx;
	st ^= st << 13; st ^= st >> 17; st ^= st << 5;
	return (uint16_t) ((st >> 8) % n);
}

static double fl(int32_t q) { return q / 65536.0; }

static void lorenz(void)
{
	Lorenz a, b;
	int i, sx, sy, out = 0;
	double xmax = 0, zmin = 1e9, zmax = -1e9, d;

	/* rho 0.5: everything falls to the origin */
	lor_init(&a, LOR_ONE / 2);
	for (i = 0; i < 4000; i++) lor_step(&a);
	CHECK(fl(a.x) < 0.05 && fl(a.x) > -0.05 && fl(a.z) < 0.05);

	/* rho 10: a fixed point at z = rho - 1, x = sqrt(8/3 * 9) = 4.9 */
	lor_init(&a, 10 * LOR_ONE);
	for (i = 0; i < 20000; i++) lor_step(&a);
	CHECK(fl(a.z) > 8.9 && fl(a.z) < 9.1);
	CHECK(fl(a.x) > 4.8 && fl(a.x) < 5.0);

	/* rho 28: the orbit stays on the butterfly, bounded, and projects
	 * inside the picture */
	lor_init(&a, 28 * LOR_ONE);
	for (i = 0; i < 200000; i++) {
		lor_step(&a);
		if (fl(a.x) > xmax) xmax = fl(a.x);
		if (-fl(a.x) > xmax) xmax = -fl(a.x);
		if (fl(a.z) < zmin) zmin = fl(a.z);
		if (fl(a.z) > zmax) zmax = fl(a.z);
		lor_project(&a, &sx, &sy);
		if (sx < 0 || sx > 127 || sy < 0 || sy > 47) out++;
	}
	CHECK(xmax < 25 && xmax > 10 && zmin > 0 && zmax < 52 && zmax > 30 && out == 0);

	/* sensitive dependence: two starts 1e-4 apart end up far apart */
	lor_init(&a, 28 * LOR_ONE);
	lor_init(&b, 28 * LOR_ONE);
	b.x += 7;			/* about 1e-4 */
	for (i = 0; i < 3500; i++) { lor_step(&a); lor_step(&b); }
	d = fl(a.x - b.x);
	CHECK(d > 3 || d < -3);
}

static int popcount64(uint64_t v) { int n = 0; for (; v; v &= v - 1) n++; return n; }

static void logistic(void)
{
	int64_t lo = LG_RMIN, span = LG_RMAX - LG_RMIN, r, l2, s2;

	r = LG_ONE * 28 / 10;			/* 2.8: one fixed point 0.643 */
	CHECK(popcount64(lg_column(r)) == 1);
	CHECK(lg_column(r) == (uint64_t) 1 << (LG_ROWS - 1 - (int)(0.642857 * LG_ROWS)));
	CHECK(popcount64(lg_column(LG_ONE * 32 / 10)) == 2);	/* period 2 */
	CHECK(popcount64(lg_column(LG_ONE * 35 / 10)) == 4);	/* period 4 */
	CHECK(popcount64(lg_column(LG_ONE * 383 / 100)) == 3);	/* the period 3 window */
	CHECK(popcount64(lg_column(LG_ONE * 39 / 10)) > 10);	/* chaos */
	CHECK(popcount64(lg_column(LG_RMAX)) > 20);

	/* the columns of a window */
	CHECK(lg_r(lo, span, 0) == LG_RMIN && lg_r(lo, span, 127) == LG_RMAX);
	/* zoom in and out stays inside the allowed range */
	l2 = lo; s2 = span;
	lg_zoom(&l2, &s2, LG_ONE * 3, 1);
	CHECK(s2 == span / 2 && l2 >= LG_RMIN && l2 + s2 <= LG_RMAX);
	CHECK(l2 + s2 / 2 >= LG_ONE * 3 - LG_ONE / 1000 && l2 + s2 / 2 <= LG_ONE * 3 + LG_ONE / 1000);
	lg_zoom(&l2, &s2, LG_ONE * 4, 1);	/* at the edge: the window shifts in */
	CHECK(l2 + s2 == LG_RMAX);
	{
		int i;

		for (i = 0; i < 40; i++) lg_zoom(&l2, &s2, LG_ONE * 3, 1);
		CHECK(s2 >= 1024);		/* never below what a column resolves */
		for (i = 0; i < 40; i++) lg_zoom(&l2, &s2, LG_ONE * 3, 0);
		CHECK(s2 == LG_RMAX - LG_RMIN && l2 == LG_RMIN);
	}
}

/* A plain reference: count the eight neighbours on the torus. */
static void ref_step(const Life *l, uint64_t out[LIFE_H])
{
	int x, y, dx, dy, n;

	for (y = 0; y < LIFE_H; y++) {
		out[y] = 0;
		for (x = 0; x < LIFE_W; x++) {
			n = 0;
			for (dy = -1; dy <= 1; dy++)
				for (dx = -1; dx <= 1; dx++)
					if (dx || dy)
						n += life_cell(l, (x + dx + LIFE_W) % LIFE_W,
							       (y + dy + LIFE_H) % LIFE_H);
			if (n == 3 || (n == 2 && life_cell(l, x, y)))
				out[y] |= (uint64_t) 1 << x;
		}
	}
}

static void life(void)
{
	Life l, g;
	uint64_t ref[LIFE_H];
	int i, kind, y;

	/* the bit-sliced step equals the plain count, soup and shapes */
	for (kind = 0; kind < LIFE_SEEDS; kind++) {
		life_seed(&l, kind, rng, 0);
		for (i = 0; i < 60; i++) {
			ref_step(&l, ref);
			life_step(&l);
			if (memcmp(ref, l.row, sizeof ref) != 0) break;
		}
		CHECK(i == 60);
	}
	CHECK(l.gen == 60);

	/* a blinker has period 2 */
	life_clear(&l);
	l.row[5] = 7;
	life_step(&l);
	CHECK(l.row[5] == 2 && l.row[4] == 2 && l.row[6] == 2);
	life_step(&l);
	CHECK(l.row[5] == 7 && l.row[4] == 0 && l.row[6] == 0 && l.gen == 2);

	/* a block is still; a glider moves one cell diagonally in four */
	life_clear(&l);
	l.row[3] = 3; l.row[4] = 3;
	for (i = 0; i < 5; i++) life_step(&l);
	CHECK(l.row[3] == 3 && l.row[4] == 3 && life_pop(&l) == 4);
	life_seed(&g, 3, rng, 0);
	l = g;
	for (i = 0; i < 4; i++) life_step(&l);
	/* both gliders: every row moved down one and one cell to the right */
	CHECK(life_pop(&l) == life_pop(&g) && life_pop(&g) == 10);
	for (y = 0; y < LIFE_H; y++)
		if (l.row[(y + 1) % LIFE_H] != ((g.row[y] << 1) | (g.row[y] >> 63))) break;
	CHECK(y == LIFE_H);

	/* the r-pentomino grows (5 cells -> dozens) and a seed is repeatable */
	life_seed(&l, 1, 0, 0);
	CHECK(life_pop(&l) == 5);
	for (i = 0; i < 100; i++) life_step(&l);
	CHECK(life_pop(&l) > 20);
	st = 99; life_seed(&l, 0, rng, 0);
	st = 99; life_seed(&g, 0, rng, 0);
	CHECK(memcmp(l.row, g.row, sizeof l.row) == 0);
	i = life_pop(&l);
	CHECK(i > 200 && i < 600);		/* about a quarter of 1536 */
}

static void fractal(void)
{
	int lev, n, x, y, s, row, col, in = 0, out = 0;
	int32_t cr, ci;

	/* known orbits of z -> z^2 + c from 0 */
	CHECK(fr_iter(0, 0, 0, 0, 40) == 40);			/* c = 0: stays */
	CHECK(fr_iter(0, 0, FR_ONE, 0, 40) == 3);		/* c = 1: 0 1 2 5 */
	CHECK(fr_iter(0, 0, 2 * FR_ONE, 0, 40) == 2);		/* c = 2: 0 2 6 */
	CHECK(fr_iter(0, 0, -2 * FR_ONE, 0, 40) == 40);	/* c = -2: edge, stays */
	CHECK(fr_iter(0, 0, -FR_ONE, 0, 40) == 40);		/* c = -1: period 2 */
	CHECK(fr_iter(0, 0, FR_ONE / 4, 0, 400) == 400);	/* c = 1/4: the cusp */
	CHECK(fr_iter(0, 0, 0, FR_ONE, 40) == 40);		/* c = i: stays */
	/* Julia of c = 0: the unit circle is the edge */
	CHECK(fr_iter(FR_ONE / 2, 0, 0, 0, 40) == 40);
	CHECK(fr_iter(3 * FR_ONE / 2, 0, 0, 0, 40) < 6);
	/* no overflow however far the start (|z| <= 2 on the maps' windows) */
	CHECK(fr_iter(2 * FR_ONE, 2 * FR_ONE, 2 * FR_ONE, 2 * FR_ONE, 40) <= 2);
	CHECK(fr_iter(-2 * FR_ONE, -2 * FR_ONE, -2 * FR_ONE, 2 * FR_ONE, 40) <= 2);

	/* levels: monotonic, 16 only for a point that never left */
	CHECK(fr_level(0, 40) == 0 && fr_level(40, 40) == 16);
	for (s = 0, n = 0; n < 40; n++) {
		lev = fr_level(n, 40);
		CHECK(lev >= s && lev <= 15);
		s = lev;
	}
	/* Bayer: lev of the 16 cells of a tile are black, whatever the tile */
	for (lev = 0; lev <= 16; lev++) {
		for (s = 0; s < 3; s++) {
			int cnt = 0;

			for (y = 0; y < 4; y++)
				for (x = 0; x < 4; x++)
					cnt += fr_dither(lev, x + 4 * s, y + 8 * s);
			CHECK(cnt == lev);
		}
	}
	/* a whole map: black inside, some of every grey outside, symmetric */
	for (row = 0; row < FR_H; row++) {
		for (col = 0; col < FR_W; col++) {
			cr = (int32_t) ((int64_t) FR_ONE * 3 / 64 * (col - 40));
			ci = (int32_t) ((int64_t) FR_ONE * 3 / 64 * (row - 24));
			n = fr_iter(0, 0, cr, ci, 40);
			if (n == 40) in++; else out++;
		}
	}
	/* the set covers about 1.5 of the 6.75 square units: 20-30 percent */
	CHECK(in * 100 / (in + out) > 15 && in * 100 / (in + out) < 35);
	if (getenv("FRACTAL_PICTURE")) {
		for (row = 0; row < FR_H; row++) {
			for (col = 0; col < FR_W; col++) {
				cr = (int32_t) ((int64_t) FR_ONE * 3 / 64 * (col - 40));
				ci = (int32_t) ((int64_t) FR_ONE * 3 / 64 * (row - 24));
				n = fr_iter(0, 0, cr, ci, 40);
				putchar(fr_dither(fr_level(n, 40), col, row) ? '#' : '.');
			}
			putchar('\n');
		}
	}
}

/* #675: the Hilbert curve visits each pixel of the square once, a step
 * at a time; Riemersma's dither keeps the grey level on average. */
static void hilbert(void)
{
	static unsigned char seen[FR_HN * FR_HN];
	int d, x, y, px = 0, py = 0, ok = 1, lev, b, n;
	FrErr h;

	for (d = 0; d < FR_HN * FR_HN; d++) {
		fr_hilbert(d, &x, &y);
		if (x < 0 || x >= FR_HN || y < 0 || y >= FR_HN || seen[y * FR_HN + x]++)
			ok = 0;
		if (d > 0 && abs(x - px) + abs(y - py) != 1) ok = 0;
		px = x;
		py = y;
	}
	CHECK(ok);				/* 4096 points, each once, neighbours */
	fr_hilbert(0, &x, &y);
	CHECK(x == 0 && y == 0);
	for (lev = 0; lev <= 16; lev++) {
		memset(&h, 0, sizeof h);
		for (b = 0, n = 0; n < 4096; n++) b += fr_rdither(&h, lev);
		/* black share within 1/30 of lev/16; 1 and 15 not lost */
		CHECK(abs(b * 16 - lev * 4096) <= 4096 * 16 / 30);
		CHECK((lev == 0) == (b == 0) && (lev == 16) == (b == 4096));
	}
	memset(&h, 0, sizeof h);
	for (b = 0, n = 0; n < 1000; n++) b += fr_rdither(&h, 0);
	CHECK(b == 0);				/* white stays white */
	memset(&h, 0, sizeof h);
	for (b = 0, n = 0; n < 1000; n++) b += fr_rdither(&h, 16);
	CHECK(b == 1000);			/* black stays black */

	/* Floyd-Steinberg by columns: a 64 x 48 picture keeps each level's
	 * share; no int16 overflow on a checkerboard of 0 and 16 */
	for (lev = 0; lev <= 16; lev++) {
		static FrFs f;

		memset(&f, 0, sizeof f);
		for (b = 0, x = 0; x < FR_W; x++)
			for (y = 0; y < FR_H; y++) b += fr_fsdither(&f, lev, y);
		CHECK(abs(b * 16 - lev * FR_W * FR_H) <= FR_W * FR_H * 16 / 30);
		CHECK((lev == 0) == (b == 0) && (lev == 16) == (b == FR_W * FR_H));
	}
	{
		static FrFs f;
		int lo = 0, hi = 0;

		memset(&f, 0, sizeof f);
		for (x = 0; x < FR_W; x++)
			for (y = 0; y < FR_H; y++) {
				(void) fr_fsdither(&f, ((x ^ y) & 1) * 16, y);
				for (n = 0; n < FR_H; n++) {
					if (f.e[n] < lo) lo = f.e[n];
					if (f.e[n] > hi) hi = f.e[n];
				}
			}
		CHECK(lo > -512 && hi < 512);
	}
}

int main(void)
{
	fractal();
	hilbert();
	lorenz();
	logistic();
	life();
	printf("%d checks, %d failed\n", total, fails);
	return fails != 0;
}
