/* SPDX-License-Identifier: GPL-3.0-or-later
 * hegancore - the rules of Hegan ("flying"), a cave flyer (Galtzagorriak
 * MINIX).  Pure logic: no I/O, no malloc, no globals.
 *
 * An original game.  A small ship flies through a cave that scrolls past
 * one column a tick.  Gravity pulls it down; thrust pushes it up and burns
 * fuel.  Fuel pods lie in the cave: fly through one to refill.  The cave
 * narrows and the ticks get shorter the farther you go.  Touching a wall
 * ends the flight; the score is the distance and the pods.
 *
 * The cave is a ring of HG_W columns (the screen), each a ceiling row, a
 * floor row and maybe a pod row, so the whole state is about 400 bytes
 * the caller owns and renders.  Numbers are integers: the ship's height
 * and speed are in 1/256 pixel.  The randomness is injected so the host
 * tests are deterministic.
 *
 * RAM: sizeof(Hegan) (about 400 B).  No flash writes.
 */
#ifndef HEGAN_CORE_H
#define HEGAN_CORE_H

#include <stdint.h>

#define HG_W	128		/* columns on the screen */
#define HG_TOP	9		/* the highest row a wall can take (under the title bar) */
#define HG_BOT	55		/* the lowest */
#define HG_SX	24		/* the ship's column (its left edge) */
#define HG_SW	5		/* the ship's width and height */
#define HG_SH	3
#define HG_FUEL	255		/* a full tank */

typedef enum {
	HG_FLY = 0,		/* flying */
	HG_OVER			/* crashed; nothing moves */
} HgState;

/* What a tick did. */
typedef enum {
	HG_NONE = 0,		/* the ship flew on */
	HG_POD,			/* it took a fuel pod */
	HG_CRASH		/* it touched a wall */
} HgStep;

/* Randomness: a number in [0, n), n >= 1. */
typedef uint16_t (*hg_rng)(void *ctx, uint16_t n);

typedef struct {
	hg_rng rng;
	void *ctx;
	uint8_t ceil[HG_W];	/* the first free row of a column (a ring) */
	uint8_t floor[HG_W];	/* the last free row */
	uint8_t pod[HG_W];	/* the centre row of a pod there, or 0 */
	uint8_t head;		/* ring index of the column on the screen's left */
	uint8_t state;
	uint8_t fuel;
	int16_t y;		/* the ship's top row, 1/256 pixel */
	int16_t vy;		/* its speed down, 1/256 pixel a tick */
	int8_t drift;		/* the generator: 1/16 row a column the cave leans */
	int16_t centre;		/* the generator's centre row, 1/16 pixel */
	uint16_t gap;		/* the generator's opening, rows */
	uint16_t since;		/* columns since the last pod */
	uint32_t dist;		/* ticks flown */
	uint32_t pods;		/* pods taken */
} Hegan;

void hg_init(Hegan *g, hg_rng rng, void *ctx);

/* One tick; thrust non-zero when the engine fires. */
HgStep hg_tick(Hegan *g, int thrust);

/* The column x (0 = the screen's left edge) of the cave. */
int hg_ceil(const Hegan *g, int x);
int hg_floor(const Hegan *g, int x);
int hg_pod(const Hegan *g, int x);	/* the pod's centre row or 0 */

int hg_ship_y(const Hegan *g);		/* the ship's top row, pixels */
unsigned long hg_score(const Hegan *g);
int hg_period_ms(const Hegan *g);	/* the tick: shorter the farther you fly */

#endif
