/* SPDX-License-Identifier: GPL-3.0-or-later
 * gongcore - King Gong and the planes: they come down four lanes, one from each
 * corner, in five steps, and a paw has to be there for the last.  As on the small
 * games with a wolf and eggs, one lane moves at a time.
 */
#ifndef GONGCORE_H
#define GONGCORE_H

#include <stdint.h>

#define GONG_LANES	4		/* bit 0: from the right, bit 1: the lower one */
#define GONG_STEPS	5
#define GONG_CATCH	23
#define GONG_MISS	3

enum { GONG_ON, GONG_CAUGHT, GONG_PASSED, GONG_WON, GONG_LOST };	/* what a tick did */

typedef struct {
	uint32_t seed;
	uint8_t lane[GONG_LANES];	/* bit k: a plane that has made k steps */
	uint8_t paw;			/* the lane he watches */
	uint8_t turn;			/* the lane that moves next */
	uint8_t caught, missed;
} Gong;

void gong_new(Gong *g, uint32_t seed);
void gong_paw(Gong *g, int dir);	/* CC_N to CC_W */
int gong_tick(Gong *g);
int gong_ms(const Gong *g);		/* how long until the next tick */

#endif
