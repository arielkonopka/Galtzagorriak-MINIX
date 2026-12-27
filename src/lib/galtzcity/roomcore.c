/* SPDX-License-Identifier: GPL-3.0-or-later
 * roomcore - the knight's hall and the dance (roomcore.h).
 */
#include <string.h>
#include "citycore.h"
#include "roomcore.h"

static const int8_t leap[8][2] = { { 1, 2 }, { 2, 1 }, { 2, -1 }, { 1, -2 },
	{ -1, -2 }, { -2, -1 }, { -2, 1 }, { -1, 2 } };

static int dice(Room *r, int sides)
{
	r->seed ^= r->seed << 13; r->seed ^= r->seed >> 17; r->seed ^= r->seed << 5;
	return (int) ((r->seed >> 8) % (uint32_t) sides);
}

static int inside(int x, int y)
{
	return x >= 0 && x < ROOM_W && y >= 0 && y < ROOM_H;
}

void room_again(Room *r)
{
	r->x = 0;
	r->y = (uint8_t) dice(r, ROOM_H);
	/* on a square of the colour of Loti's: then each step has to be thought over */
	r->kx = 6;
	r->ky = (uint8_t) ((r->y & 1) + 2 * dice(r, ROOM_H / 2));
	r->turn = 0;
}

void room_knight(Room *r, uint32_t seed)
{
	memset(r, 0, sizeof *r);
	r->seed = seed ? seed : 1;
	r->door = (uint8_t) dice(r, ROOM_H);
	room_again(r);
}

int room_leaps(const Room *r, int x, int y)
{
	int dx = x - r->kx, dy = y - r->ky;

	return inside(x, y) && dx * dx + dy * dy == 5;
}

/* One leap: onto Loti if he can, else to where he can reach the most squares
 * next to him, else (mad: or every other time) anywhere.  1: a blow. */
static int knight(Room *r, int mad)
{
	Room t = *r;
	int i, k, x, y, n, best = -1, most = -1;

	if (!mad && room_leaps(r, r->x, r->y)) {
		r->kx = r->x; r->ky = r->y;
		return 1;
	}
	mad |= dice(r, 2);
	k = dice(r, 8);
	for (i = 0; i < 8; i++, k = (k + 1) % 8) {
		x = r->kx + leap[k][0]; y = r->ky + leap[k][1];
		if (!inside(x, y)) continue;
		t.kx = (uint8_t) x; t.ky = (uint8_t) y;
		n = mad ? 0 : room_leaps(&t, r->x, r->y - 1) + room_leaps(&t, r->x, r->y + 1) +
			2 * room_leaps(&t, r->x + 1, r->y) + room_leaps(&t, r->x - 1, r->y);
		if (n > most) { most = n; best = k; }
	}
	r->kx = (uint8_t) (r->kx + leap[best][0]);
	r->ky = (uint8_t) (r->ky + leap[best][1]);
	return r->kx == r->x && r->ky == r->y;
}

/* Where a step leads; 0: into a wall. */
static int aim(const Room *r, int dir, int *x, int *y)
{
	*x = r->x + (dir == CC_E) - (dir == CC_W);
	*y = r->y + (dir == CC_S) - (dir == CC_N);
	return inside(*x, *y);
}

int room_flee(Room *r, int dir)
{
	int x, y, hit;

	if (!aim(r, dir, &x, &y)) return x == ROOM_W && y == r->door ? RM_OUT : RM_WALL;
	r->x = (uint8_t) x; r->y = (uint8_t) y;
	if (x == r->kx && y == r->ky) return RM_HIT;	/* he kicks, too */
	hit = knight(r, 0);
	if (!hit && r->turn == 4) hit = knight(r, 1);	/* the second leap is blind */
	r->turn = (uint8_t) ((r->turn + 1) % 5);
	return hit ? RM_HIT : RM_ON;
}

static int taken(const Room *r, int x, int y)
{
	int i;

	for (i = 0; i < ROOM_WHO; i++) if (r->wx[i] == x && r->wy[i] == y) return i + 1;
	return 0;
}

void room_dance(Room *r, uint32_t seed)
{
	int i, x, y;

	memset(r, 0, sizeof *r);
	r->seed = seed ? seed : 1;
	r->y = 1;
	memset(r->wx, 0xFF, sizeof r->wx);
	/* the mannequins stand on every second square, so nobody is shut in */
	for (i = 0; i < ROOM_WHO; i++) {
		do {
			x = i < ROOM_DUMMIES ? 2 + 2 * dice(r, 4) : 1 + dice(r, ROOM_W - 1);
			y = i < ROOM_DUMMIES ? 2 * dice(r, 2) : dice(r, ROOM_H);
		} while (taken(r, x, y) || (x < 2 && y == 1));
		r->wx[i] = (uint8_t) x; r->wy[i] = (uint8_t) y;
	}
	r->woman = (uint8_t) dice(r, ROOM_DUMMIES);
}

int room_walk(Room *r, int dir)
{
	int x, y, i, k, res = RM_ON;

	if (!aim(r, dir, &x, &y)) return x < 0 ? RM_OUT : RM_WALL;
	i = taken(r, x, y) - 1;
	if (dir != ROOM_WAIT && i >= 0)
		res = i == r->woman ? RM_WOMAN : i < ROOM_DUMMIES ? RM_DUMMY : RM_DANCER;
	else { r->x = (uint8_t) x; r->y = (uint8_t) y; }
	for (i = ROOM_DUMMIES; i < ROOM_WHO; i++) {	/* the others dance on */
		k = dice(r, 4);
		x = r->wx[i] + (k == 0) - (k == 1);
		y = r->wy[i] + (k == 2) - (k == 3);
		if (!inside(x, y) || x == 0 || taken(r, x, y) || (x == r->x && y == r->y)) continue;
		r->wx[i] = (uint8_t) x; r->wy[i] = (uint8_t) y;
	}
	return res;
}
