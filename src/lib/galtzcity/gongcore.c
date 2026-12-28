/* SPDX-License-Identifier: GPL-3.0-or-later
 * gongcore - King Gong and the planes (gongcore.h).
 */
#include <string.h>
#include "citycore.h"
#include "gongcore.h"

static int dice(Gong *g, int sides)
{
	g->seed ^= g->seed << 13; g->seed ^= g->seed >> 17; g->seed ^= g->seed << 5;
	return (int) ((g->seed >> 8) % (uint32_t) sides);
}

void gong_new(Gong *g, uint32_t seed)
{
	memset(g, 0, sizeof *g);
	g->seed = seed ? seed : 1;
}

void gong_paw(Gong *g, int dir)
{
	if (dir == CC_E) g->paw |= 1;
	if (dir == CC_W) g->paw &= 2;
	if (dir == CC_S) g->paw |= 2;
	if (dir == CC_N) g->paw &= 1;
}

int gong_ms(const Gong *g) { return 230 - 4 * g->caught; }

int gong_tick(Gong *g)
{
	int i = g->turn, k, all = 0, near = 0, got = GONG_ON;

	g->turn = (uint8_t) ((i + 1) % GONG_LANES);
	g->lane[i] = (uint8_t) (g->lane[i] << 1);
	if (g->lane[i] >> GONG_STEPS & 1) {
		g->lane[i] &= (1 << GONG_STEPS) - 1;
		if (g->paw == i) got = ++g->caught == GONG_CATCH ? GONG_WON : GONG_CAUGHT;
		else got = ++g->missed == GONG_MISS ? GONG_LOST : GONG_PASSED;
	}
	for (k = 0; k < GONG_LANES * GONG_STEPS; k++)
		if (g->lane[k / GONG_STEPS] >> k % GONG_STEPS & 1) {
			all++;
			near |= k % GONG_STEPS < 2;	/* two together could not both be caught */
		}
	if (!near && all < 1 + g->caught / 6 && (all == 0 || dice(g, 3) == 0)) g->lane[dice(g, GONG_LANES)] |= 1;
	return got;
}
