/* SPDX-License-Identifier: GPL-3.0-or-later
 * harriakcore - the rules of Harriak ("stones"), a falling-block puzzle
 * (Galtzagorriak MINIX).  Pure logic: no I/O, no malloc, no globals.
 *
 * An original game, not a clone of any other: seven stones of 1 to 5
 * cells (a dot, a domino, a bar of three, a corner, a diagonal pair, a
 * cross and a bowl), a tall 10 x 24 pit, the next stone shown, and the pace
 * rising with the cleared rows.  The pit is a bitmap (one uint16_t a row),
 * a stone is a 3 x 3 bitmask that rotates around its centre, so the whole
 * state is a few dozen bytes; the caller owns it and renders it.  The
 * randomness is injected so the host tests are deterministic.
 *
 * RAM: sizeof(Harri) (about 40 B).  No flash writes.
 */
#ifndef HARRIAK_CORE_H
#define HARRIAK_CORE_H

#include <stdint.h>

#define HAR_W 10		/* pit width in cells */
#define HAR_H 24		/* pit height in cells: a tall pit, played upright */
#define HAR_KINDS 7		/* number of different stones */

typedef enum {
	HAR_PLAY = 0,		/* running */
	HAR_OVER		/* the next stone had no room; pit frozen */
} HarState;

/* What a step or a drop did, so the caller can redraw or beep. */
typedef enum {
	HAR_NONE = 0,		/* nothing (game over, or a blocked move) */
	HAR_MOVED,		/* the stone fell one row */
	HAR_LOCKED,		/* the stone landed, no row full */
	HAR_CLEARED,		/* the stone landed and rows were cleared */
	HAR_DIED		/* landed, and the next stone does not fit */
} HarStep;

/* Randomness: a number in [0, n), n >= 1. */
typedef uint16_t (*har_rng)(void *ctx, uint16_t n);

typedef struct {
	uint16_t rows[HAR_H];	/* settled cells: bit x of rows[y] */
	uint16_t mask;		/* the falling stone, 3x3, bit r*3+c */
	uint16_t nextmask;	/* the next stone, same layout */
	int8_t x, y;		/* top-left of the falling stone's 3x3 box */
	uint16_t lines;		/* rows cleared so far */
	uint32_t score;
	HarState state;
	uint8_t seq;		/* table position when there is no rng */
	har_rng rng;
	void *rngctx;
} Harri;

/* Start a new game (rng may be NULL: the stones then run in table order). */
void har_init(Harri *h, har_rng rng, void *rngctx);

/* Shift the stone by dx (-1 or +1) if it fits; returns 1 if it moved. */
int har_move(Harri *h, int dx);

/* Rotate a quarter turn clockwise; tries a one-cell kick to either side
 * when it does not fit in place.  Returns 1 if it turned. */
int har_rotate(Harri *h);

/* Let the stone fall one row (the clock tick or the soft drop). */
HarStep har_step(Harri *h);

/* Drop the stone all the way and land it. */
HarStep har_drop(Harri *h);

/* The cell at (x, y): 0 empty, 1 settled, 2 the falling stone. */
int har_cell(const Harri *h, int x, int y);

/* 1 if the next-stone preview has a cell at (c, r), 0..2 each. */
int har_next_cell(const Harri *h, int c, int r);

/* The level (every 4 rows) and the tick period for it, in ms. */
int har_level(const Harri *h);
int har_period_ms(const Harri *h);

#endif /* HARRIAK_CORE_H */
