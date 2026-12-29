/* SPDX-License-Identifier: GPL-3.0-or-later
 * cabcore - the cab (cabcore.h).
 */
#include <string.h>
#include "cabcore.h"

#define H V_HULL
#define F V_FLOOR

static const View plan = {
	{ H, V_WHEEL, H, V_METER, V_PINE, H, V_CASE, H },
	{ F, F, F, F, F, F, F, V_FARE },
	{ H, H, F, F, H, H, H, H } };		/* the way out is below */

void cab_view(int paid, View v)
{
	memcpy(v, plan, sizeof plan);
	if (paid) { v[0][1] = V_ZOGG; v[0][6] = H; v[1][7] = F; }
}

void cab_enter(int *hx, int *hy)
{
	*hx = 5;
	*hy = 2 * VIEW_H - 2;
}

static int what(int tile)
{
	return tile == V_WHEEL || tile == V_ZOGG ? CA_WHEEL : tile == V_METER ? CA_METER :
	       tile == V_PINE ? CA_PINE : tile == V_CASE ? CA_CASE : tile == V_FARE ? CA_FARE : CA_WALL;
}

int cab_step(View v, int *hx, int *hy, int dir)
{
	int x = *hx + (dir == CC_E) - (dir == CC_W);
	int y = *hy + (dir == CC_S) - (dir == CC_N), n;

	if (y > 2 * VIEW_H - 2) return CA_OUT;
	if (view_free(v, x, y)) {
		*hx = x; *hy = y;
		return CA_ON;
	}
	if (x < 0 || x > 2 * VIEW_W - 2 || y < 0) return CA_WALL;
	n = what(v[(y + 1) / 2][x / 2]);
	return n != CA_WALL ? n : what(v[(y + 1) / 2][(x + 1) / 2]);
}
