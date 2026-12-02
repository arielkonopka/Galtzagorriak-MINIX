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

#endif /* CHAOS_CORE_H */
