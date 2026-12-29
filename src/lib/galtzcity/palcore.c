/* SPDX-License-Identifier: GPL-3.0-or-later
 * palcore - the Palace of Culture (palcore.h).
 */
#include <string.h>
#include "palcore.h"

#define P V_PILLAR
#define B V_BRICK
#define F V_FLOOR
#define G V_WAITS		/* King Gong; and Jagna, who is the last of her row */

static const View cellar = {
	{ B, V_UP, F, F, F, F, F, B },
	{ F, F, F, P, P, F, F, V_SAFE },
	{ B, F, F, F, F, F, F, B } };
static const View hall = {
	{ P, V_DOWN, B, V_LIFT, B, P, V_UP, P },
	{ F, F, F, F, F, F, F, F },
	{ V_DESK, V_DESK2, P, F, F, P, B, P } };	/* the way out is below */
static const View storey = {
	{ P, V_DOWN, B, V_LIFT, V_ROOM, B, V_UP, P },
	{ F, F, F, F, F, F, F, F },
	{ P, B, B, P, P, B, B, P } };
static const View top = {
	{ P, V_DOWN, P, V_LIFT, P, G, G, B },
	{ F, F, F, F, F, G, G, G },
	{ F, F, F, F, F, F, F, F } };

void pal_view(int floor, View v)
{
	int x;

	memcpy(v, floor < 0 ? cellar : floor == 0 ? hall : floor == PAL_TOP ? top : storey, sizeof(View));
	/* a stair ends where the next one does not begin */
	if (floor & 1 && floor > 0) { v[0][1] = V_UP; v[0][6] = V_DOWN; }
	for (x = 1; x < 7; x++) {
		if (floor == PAL_POOL) v[2][x] = V_WATER;
		if (floor == PAL_FIVE && x < 6) v[2][x] = V_ROOM;
	}
}

void pal_enter(int did, int *hx, int *hy)
{
	if (did == PA_LIFT) *hx = 6;
	else if (did != PA_UP && did != PA_DOWN) *hx = 7;
	*hy = did == PA_UP || did == PA_DOWN || did == PA_LIFT ? 1 : 2 * VIEW_H - 2;
}

static int what(int tile, int x)
{
	return tile == V_UP ? PA_UP : tile == V_DOWN ? PA_DOWN : tile == V_LIFT ? PA_LIFT :
	       tile == V_DESK || tile == V_DESK2 ? PA_DESK : tile == V_ROOM ? PA_ROOM :
	       tile == V_WATER ? PA_POOL : tile == V_SAFE ? PA_SAFE :
	       tile == G ? (x == VIEW_W - 1 ? PA_JAGNA : PA_GONG) : PA_WALL;
}

int pal_step(int floor, View v, int *hx, int *hy, int dir)
{
	int x = *hx + (dir == CC_E) - (dir == CC_W);
	int y = *hy + (dir == CC_S) - (dir == CC_N), n;

	if (y > 2 * VIEW_H - 2 && floor == PAL_HALL) return PA_OUT;
	if (view_free(v, x, y)) {
		*hx = x; *hy = y;
		return PA_ON;
	}
	if (x < 0 || x > 2 * VIEW_W - 2 || y < 0 || y > 2 * VIEW_H - 2) return PA_WALL;
	n = what(v[(y + 1) / 2][x / 2], x / 2);
	return n != PA_WALL ? n : what(v[(y + 1) / 2][(x + 1) / 2], (x + 1) / 2);
}

void pal_devil(Devil *d)
{
	d->x = 11; d->y = 2; d->odd = 0;
}

static int far(int n) { return n < 0 ? -n : n; }

int pal_comes(Devil *d, int hx, int hy)
{
	int dx = hx - d->x, dy = hy - d->y;

	/* walls are nothing to him */
	if ((d->odd = (uint8_t) ((d->odd + 1) % 3)) == 0) {
		if (far(dx) >= far(dy)) d->x = (int8_t) (d->x + (dx > 0) - (dx < 0));
		else d->y = (int8_t) (d->y + (dy > 0) - (dy < 0));
	}
	return far(hx - d->x) < 2 && far(hy - d->y) < 2;
}
