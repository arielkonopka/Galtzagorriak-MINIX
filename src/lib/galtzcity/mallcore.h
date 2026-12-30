/* SPDX-License-Identifier: GPL-3.0-or-later
 * mallcore - inside Zlote Tarasy: five floors of shops, two car parks below
 * them, each one place of 16 x 16 tiles (view.h) with stairs between them, and
 * the 8 x 3 room of any shop.  Below the lower car park are the cellars, a place
 * of the city again.
 */
#ifndef MALLCORE_H
#define MALLCORE_H

#include "view.h"

enum { MALL_LOW = -2, MALL_CARS = -1, MALL_GROUND, MALL_GNOMES = 3, MALL_FOOD, MALL_SHOP };
#define MALL_SHOPS	5		/* to walk into, and as many counters, on a floor */
#define MALL_FOODS	7		/* counters on MALL_FOOD */

/* What a step did.  From MA_UP on he has walked into it; *n says which one. */
enum { MA_ON, MA_WALL, MA_OUT, MA_UP, MA_DOWN, MA_DOOR, MA_COUNTER, MA_GUEST };

/* In these Streets the codes from V_ZOGG on, which are somebody or something to
 * walk into for the phone's finger too, stand for the tiles of mall_tile. */
enum { M_UP = V_ZOGG, M_DOWN, M_DOOR, M_KEEPER, M_COUNTER, M_GUEST, M_GUEST2 = M_GUEST + 1,
	M_GOODS = V_UP, M_TABLE, M_PALM, M_CAR = V_BOARD, M_CAR4 = M_CAR + 3 };

/* The floor (MALL_SHOP: a shop's room); view_w and view_h are its size. */
void mall_make(int floor, Street v);
/* The tile to draw for v[y][x]; goods: the floor whose things are in the windows. */
int mall_tile(int floor, Street v, int x, int y, int goods);
int mall_step(int floor, Street v, int *hx, int *hy, int dir, int *n);
/* Where he stands when he came by did: MA_UP, MA_DOWN, else through the door. */
void mall_enter(int floor, int did, int *hx, int *hy);

/* Somebody in a car park who looks for their own car. */
typedef struct { int8_t x, y, dir; } Seeker;
void mall_seek(Seeker *s);			/* where they begin */
int mall_seeks(Seeker *s, int hx, int hy);	/* a step; 0: Loti is in the way */

/* What a counter of MALL_FOOD sells: gold coins, and what it does. */
typedef struct { uint8_t coins; int8_t hp, mp; } Food;
extern const Food mall_food[MALL_FOODS];
int mall_eat(CcState *s, int n);		/* 0: he has not the coins */

#endif
