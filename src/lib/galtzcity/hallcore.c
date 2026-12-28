/* SPDX-License-Identifier: GPL-3.0-or-later
 * hallcore - the Main Building of the Politechnika (hallcore.h).
 */
#include <string.h>
#include "hallcore.h"

#define P V_PILLAR
#define B V_BRICK
#define F V_FLOOR

static const View plan[HALL_FLOORS] = {
	{ { B, V_UP, B, B, B, B, V_PIPE, B },
	  { F, F, F, F, V_DESK, V_DESK2, F, F },
	  { P, F, F, F, F, F, F, P } },
	{ { P, V_DOWN, P, B, B, P, V_UP, P },
	  { F, F, F, F, F, F, F, F },
	  { P, B, P, F, F, P, B, P } },		/* the way out is below */
	{ { P, B, V_DEAN, B, P, B, V_DOWN, P },
	  { F, F, F, F, F, F, F, F },
	  { V_RAIL, V_RAIL, V_RAIL, V_RAIL, V_RAIL, V_RAIL, V_RAIL, V_RAIL } }
};

void hall_view(int floor, View v)
{
	memcpy(v, plan[floor], sizeof plan[floor]);
}

void hall_enter(int did, int *hx, int *hy)
{
	/* the stairs down from the hall are on the left, those up on the right,
	 * and they end in the same column */
	*hx = did == HA_UP || did == HA_DOWN ? *hx : 7;
	*hy = did == HA_UP || did == HA_DOWN ? 1 : 2 * VIEW_H - 2;
}

static int what(int tile)
{
	return tile == V_UP ? HA_UP : tile == V_DOWN ? HA_DOWN :
	       tile == V_DESK || tile == V_DESK2 ? HA_DESK :
	       tile == V_DEAN ? HA_DEAN : tile == V_RAIL ? HA_RAIL : HA_WALL;
}

int hall_step(int floor, View v, int *hx, int *hy, int dir)
{
	int x = *hx + (dir == CC_E) - (dir == CC_W);
	int y = *hy + (dir == CC_S) - (dir == CC_N), n;

	if (y > 2 * VIEW_H - 2 && floor == HALL_MAIN) return HA_OUT;
	if (view_free(v, x, y)) {
		*hx = x; *hy = y;
		return HA_ON;
	}
	if (x < 0 || x > 2 * VIEW_W - 2 || y < 0 || y > 2 * VIEW_H - 2) return HA_WALL;
	n = what(v[(y + 1) / 2][x / 2]);
	return n != HA_WALL ? n : what(v[(y + 1) / 2][(x + 1) / 2]);
}
