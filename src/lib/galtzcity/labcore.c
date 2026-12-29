/* SPDX-License-Identifier: GPL-3.0-or-later
 * labcore - George's laboratory (labcore.h).
 */
#include <string.h>
#include "labcore.h"

#define B V_BRICK
#define F V_FLOOR
#define TABLE_X	2
#define SHELF_X	6

static const View plan = {
	{ B, V_CHALK, B, V_JAR, B, V_KETTLE, V_UP, B },
	{ F, F, F, F, F, F, F, F },
	{ B, B, V_BLASTER, F, F, B, V_COSY, B } };

int lab_bolt(uint8_t *lock, int n, int out)
{
	int bit = 1 << n, right = *lock & (bit - 1);

	if (!(*lock & bit) == !out) return 0;
	if (n > 0 && right != (bit >> 1) - 1) return 0;
	*lock ^= (uint8_t) bit;
	return 1;
}

void lab_view(int blaster, int device, View v)
{
	memcpy(v, plan, sizeof plan);
	if (blaster) v[2][TABLE_X] = V_BARE;
	if (device) v[2][SHELF_X] = V_BARE;
}

void lab_enter(int *hx, int *hy)
{
	*hx = 12;
	*hy = 1;
}

static int what(int tile, int x)
{
	return tile == V_UP ? LA_OUT : tile == V_CHALK ? LA_BOARD : tile == V_JAR ? LA_JAR :
	       tile == V_KETTLE ? LA_KETTLE : tile == V_BLASTER || (tile == V_BARE && x == TABLE_X) ? LA_BLASTER :
	       tile == V_COSY || tile == V_BARE ? LA_DEVICE : LA_WALL;
}

int lab_step(View v, int *hx, int *hy, int dir)
{
	int x = *hx + (dir == CC_E) - (dir == CC_W);
	int y = *hy + (dir == CC_S) - (dir == CC_N), n;

	if (view_free(v, x, y)) {
		*hx = x; *hy = y;
		return LA_ON;
	}
	if (x < 0 || x > 2 * VIEW_W - 2 || y < 0 || y > 2 * VIEW_H - 2) return LA_WALL;
	n = what(v[(y + 1) / 2][x / 2], x / 2);
	return n != LA_WALL ? n : what(v[(y + 1) / 2][(x + 1) / 2], (x + 1) / 2);
}
