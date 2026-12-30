/* SPDX-License-Identifier: GPL-3.0-or-later
 * beltcore - sushi in The Tired Belt: plates ride past Loti, and he has a few
 * tries to take a good one just as it is under his sticks.  With each try the
 * belt gets quicker.
 */
#ifndef BELTCORE_H
#define BELTCORE_H

#include <stdint.h>

#define BELT_CELLS	9		/* of 16 pixels: one more than the screen has */
#define BELT_STEP	4		/* pixels a tick */
#define BELT_STICKS	64		/* where the sticks are */
#define BELT_NEAR	4		/* and how far from there he still gets it */
#define BELT_TRIES	5
#define BELT_MS(b)	(100 - 10 * (b)->tries)	/* a tick */

enum { BP_NONE, BP_RICE, BP_GOLD, BP_WASABI, BP_PLASTIC, BP_KINDS };	/* on a plate */
typedef struct {
	uint32_t seed;
	uint8_t plate[BELT_CELLS];	/* BP_, from the left */
	uint8_t off;			/* pixels they have moved on: 0 to 15 */
	uint8_t tries;			/* so far */
	uint8_t last;			/* what the last one gave: BP_ */
} Belt;

void belt_new(Belt *b, uint32_t seed);
void belt_tick(Belt *b);
/* Where the middle of plate i is, in pixels from the left of the screen. */
#define BELT_AT(b, i)	(16 * (i) + (b)->off - 8)
/* The sticks come down: what he takes off the belt. */
int belt_take(Belt *b);

#endif
