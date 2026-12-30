/* SPDX-License-Identifier: GPL-3.0-or-later
 * beltcore - sushi on a belt (beltcore.h).
 */
#include "beltcore.h"

/* The next plate.  Never two in a row, so that each can be seen coming. */
static uint8_t next(Belt *b)
{
	static const uint8_t kind[16] = { BP_RICE, BP_RICE, BP_RICE, BP_RICE, BP_RICE, BP_RICE, BP_GOLD, BP_GOLD,
		BP_WASABI, BP_WASABI, BP_WASABI, BP_PLASTIC, BP_PLASTIC, BP_PLASTIC, BP_NONE, BP_NONE };
	uint32_t x = b->seed;

	x ^= x << 13; x ^= x >> 17; x ^= x << 5;
	b->seed = x;
	return b->plate[0] ? BP_NONE : kind[x >> 9 & 15];
}

void belt_new(Belt *b, uint32_t seed)
{
	int i;

	b->seed = seed ? seed : 1;
	b->off = b->tries = b->last = 0;
	for (i = 0; i < BELT_CELLS; i++) b->plate[i] = BP_NONE;
	for (i = 0; i < 4 * 4; i++) belt_tick(b);	/* a few are on their way */
}

void belt_tick(Belt *b)
{
	uint8_t come;
	int i;

	if ((b->off = (uint8_t) (b->off + BELT_STEP)) < 16) return;
	b->off = 0;
	come = next(b);
	for (i = BELT_CELLS - 1; i > 0; i--) b->plate[i] = b->plate[i - 1];
	b->plate[0] = come;
}

int belt_take(Belt *b)
{
	int i, x;

	b->last = BP_NONE;
	if (b->tries >= BELT_TRIES) return BP_NONE;
	b->tries++;
	for (i = 0; i < BELT_CELLS; i++) {
		x = BELT_AT(b, i) - BELT_STICKS;
		if (!b->plate[i] || x < -BELT_NEAR || x > BELT_NEAR) continue;
		b->last = b->plate[i];
		b->plate[i] = BP_NONE;
		break;
	}
	return b->last;
}
