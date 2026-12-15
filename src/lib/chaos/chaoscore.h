/* SPDX-License-Identifier: GPL-3.0-or-later
 * chaoscore - three toys of nonlinear mathematics (Galtzagorriak MINIX):
 * the Lorenz attractor, the logistic map with its bifurcation diagram,
 * and the game of life on a torus.  Pure integer code (no float, no
 * malloc, no globals); the caller owns the state and draws it.
 */
#ifndef CHAOS_CORE_H
#define CHAOS_CORE_H

#include <stdint.h>

/*---------------------------------------------------------------------------*
 * Lorenz:  x' = s (y - x),  y' = x (r - z) - y,  z' = x y - b z
 * with s = 10, b = 8/3 and the Rayleigh number r (rho) you choose.
 * Numbers are Q16.16 (65536 = 1.0); one step is the midpoint method with
 * dt = 1/64.  Below r = 1 everything falls to the origin, up to about 24.7
 * to one of two fixed points, and above it the orbit never settles: the
 * butterfly.
 *---------------------------------------------------------------------------*/
typedef struct { int32_t x, y, z; int32_t rho; } Lorenz;

#define LOR_ONE 65536

/* Start near (1, 1, 1) with rho = rho_q16 (28 * LOR_ONE is the classic). */
void lor_init(Lorenz *l, int32_t rho_q16);
void lor_step(Lorenz *l);
/* The picture: the x-z plane.  sx in 0..127, sy in 0..47 (0 = top). */
void lor_project(const Lorenz *l, int *sx, int *sy);

/*---------------------------------------------------------------------------*
 * Logistic map  x -> r x (1 - x), 2.5 <= r <= 4.
 * r is Q28 (1 << 28 = 1.0), as is x.
 *---------------------------------------------------------------------------*/
#define LG_ONE		((int64_t)1 << 28)
#define LG_ROWS		48		/* bits of a column's mask */
#define LG_COLS		128
#define LG_RMIN		(5 * LG_ONE / 2)
#define LG_RMAX		(4 * LG_ONE)

/* r of column col (0..127) of a window starting at lo, span wide. */
int64_t lg_r(int64_t lo, int64_t span, int col);
/* The rows the orbit visits at r after it has settled: bit k is set when
 * some x falls in row k (k = 0 is x near 1, the top of the picture). */
uint64_t lg_column(int64_t r);
/* The window after zooming at r: half as wide, centred on r, kept inside
 * [LG_RMIN, LG_RMAX]; zoom -1 doubles it instead.  *lo and *span in/out. */
void lg_zoom(int64_t *lo, int64_t *span, int64_t r, int zoom_in);

/*---------------------------------------------------------------------------*
 * Life on a torus of 64 x 24 cells: a row is a 64-bit word, bit x the cell
 * x.  A generation is computed a whole row at a time (bit-sliced adders).
 *---------------------------------------------------------------------------*/
#define LIFE_W 64
#define LIFE_H 24
#define LIFE_SEEDS 4	/* soup, r-pentomino, acorn, gliders */

typedef struct {
	uint64_t row[LIFE_H];
	uint32_t gen;
} Life;

typedef uint16_t (*chaos_rng)(void *ctx, uint16_t n);

void life_clear(Life *l);
void life_seed(Life *l, int kind, chaos_rng rng, void *ctx);
void life_step(Life *l);
int life_cell(const Life *l, int x, int y);
int life_pop(const Life *l);

/*---------------------------------------------------------------------------*
 * Mandelbrot and Julia sets: z -> z^2 + c, Q4.28 fixed point (1 << 28 = 1.0;
 * a product is one 32x32 -> 64 bit multiply).  A pixel is the number of
 * steps before |z| > 2 (FR_MAXIT: it never left); the screen has one bit per
 * pixel, so that number becomes a grey level (fr_level: 0 white .. 16 black)
 * and an ordered 4x4 Bayer matrix turns the level into black and white
 * pixels (fr_dither).  Mandelbrot: z starts at 0 and c is the pixel; Julia:
 * z starts at the pixel and c is fixed.
 *---------------------------------------------------------------------------*/
#define FR_ONE		((int32_t)1 << 28)
#define FR_W		64		/* one map is 64 x 48 pixels */
#define FR_H		48
/* The map's zoom: x4 a step, FR_ZOOMS steps (x1 .. x16384).  FR_STEP is the
 * pixel size at step z, FR_ZMAXIT its step limit.  Q4.28 is not exact that
 * deep (at x16384 a pixel is 768 units of 2^-28).  Pixels of the 3072 whose
 * grey level differs from a double-precision map, on 2000 random maps a
 * user reaches (zooming in on a grey pixel beside a black one, step by step):
 *		x256	x1024	x4096	x16384	x65536
 *	median	1	4	12	30	66
 *	mean	2	6	16	36	73
 *	worst	11	37	82	154	266
 * Three in four are one grey level off, 94 % at most two.  After the dither
 * about 3 pixels of the screen differ at x16384 (19 at worst): the picture
 * stays right, a little noisier at the edge.  Each x4 deeper doubles the
 * differences, so x16384 stays the deepest. */
#define FR_ZOOMS	8
#define FR_STEP(z)	((int32_t) (3 * (FR_ONE / 64)) >> (2 * (z)))
#define FR_ZMAXIT(z)	(32 + 16 * (z))

/* Steps of z -> z^2 + c from (zr, zi) before |z|^2 > 4; maxit if never. */
int fr_iter(int32_t zr, int32_t zi, int32_t cr, int32_t ci, int maxit);
/* A step count as a grey level 0..16 (16: never escaped; up to 3 steps:
 * 0, white).  The level grows like the square root of the count, so the
 * slow edge is not all black. */
int fr_level(int n, int maxit);
/* 1 when pixel (x, y) is black at grey level lev (0..16): lev of the 16
 * cells of every 4x4 tile are black. */
int fr_dither(int lev, int x, int y);

/* The other dither (#675, Riemersma): the pixels are visited along a
 * Hilbert curve and each pixel's error (its level minus the black or white
 * it got) is carried to the next ones, weighted, newest most, over the
 * last FR_RQ pixels.  fr_hilbert gives the d-th point (0..4095) of the
 * curve that fills a 64 x 64 square; on the 64 x 48 maps the points below
 * row 47 are skipped.  fr_rdither: 1 when the next pixel is black. */
#define FR_HN		64		/* the curve's square */
#define FR_RQ		16		/* the error history */
typedef struct { int8_t e[FR_RQ]; } FrErr;	/* zeroed: a new picture */
void fr_hilbert(int d, int *x, int *y);
int fr_rdither(FrErr *h, int lev);

/* The third (#675, for comparison): Floyd-Steinberg, the pictures being
 * drawn a column at a time, so turned on its side: 7/16 of a pixel's error
 * to the one below, 3, 5 and 1 sixteenths to the next column's pixels
 * above, beside and below.  One column's carried errors (units: a
 * sixteenth of a level) and two scalars; zeroed: a new picture.  y runs
 * 0..FR_H-1 within each column. */
typedef struct { int16_t e[FR_H]; int16_t down, carry; } FrFs;
int fr_fsdither(FrFs *f, int lev, int y);

/*---------------------------------------------------------------------------*
 * IFS (iterated function systems): up to IFS_MAX affine maps of the plane,
 * each p -> M p + t; the attractor is drawn by the chaos game (start
 * anywhere, apply a map chosen at random, plot; again).  A map is given by
 * what a person turns (IfsPar), in steps: scale s (sixtieths: 20 = 1/3),
 * squeeze q (the y scale over the x scale, x0.05), shear k (x along y,
 * x0.1), rotation (x15 degrees), mirror (x -> -x first), move tx, ty
 * (sixtieths).  M = R(rot)
 * [s, k s q; 0, s q] (mirror: its first column negated).  Numbers Q16;
 * the plane's useful part is [0,1] x [0,1], y up.
 *---------------------------------------------------------------------------*/
#define IFS_MAX		4
#define IFS_ONE		65536
#define IFS_PRESETS	3	/* Sierpinski, Koch curve, dragon */

typedef struct { int8_t s, q, k, rot, mir, tx, ty; } IfsPar;
typedef struct { int32_t a, b, c, d, e, f; } IfsMap;	/* x' = a x + b y + e */

void ifs_make(const IfsPar *p, IfsMap *m);
/* p -> m(p); a point that runs off (|x| or |y| > 8) starts again at 0. */
void ifs_apply(const IfsMap *m, int32_t *x, int32_t *y);
/* Which map, for a random r (0..65535): weighted by the area it keeps
 * (|det M|, at least 1/64 of the largest), so a small map gets few points
 * and the picture fills evenly. */
int ifs_pick(const IfsMap *m, int n, uint16_t r);
/* Preset k: the maps' parameters into p, their number returned. */
int ifs_preset(int k, IfsPar *p);
const char *ifs_preset_name(int k);

/*---------------------------------------------------------------------------*
 * The Koch snowflake by substitution: every segment becomes four (forward,
 * left 60, forward, right 120, forward, left 60, forward), level times, on
 * the three sides of a triangle.  Segment i (0 .. 3 * 4^level - 1) points
 * in direction koch_dir(level, i), in 60 degree steps (0 = east, 1 = 60
 * degrees anticlockwise ...); all have length side / 3^level, so the
 * curve is drawn by walking.
 *---------------------------------------------------------------------------*/
#define KOCH_MAXLEV	5
int koch_dir(int level, long i);

#endif /* CHAOS_CORE_H */
