/* SPDX-License-Identifier: GPL-3.0-or-later
 * palcore - inside the Palace of Culture: a hall, thirty floors above it and a
 * cellar, each one view (view.h) of tiles with stairs between them; a lift goes
 * everywhere but down.  In the cellar lives Bierut's devil, and comes nearer
 * with every third step of Loti's.
 */
#ifndef PALCORE_H
#define PALCORE_H

#include "view.h"

enum { PAL_CELLAR = -1, PAL_HALL, PAL_POOL = 2, PAL_FIVE = 5, PAL_TOUR = 11, PAL_LAW = 23,
	PAL_TOP = 30 };

/* What a step did.  All but floor is walked into. */
enum { PA_ON, PA_WALL, PA_OUT, PA_UP, PA_DOWN, PA_LIFT, PA_DESK, PA_ROOM, PA_POOL, PA_SAFE,
	PA_GONG, PA_JAGNA };

void pal_view(int floor, View v);
/* Where Loti stands when he came by did: PA_UP, PA_DOWN, PA_LIFT, else from the street. */
void pal_enter(int did, int *hx, int *hy);
int pal_step(int floor, View v, int *hx, int *hy, int dir);

typedef struct { int8_t x, y; uint8_t odd; } Devil;
void pal_devil(Devil *d);			/* where he waits */
int pal_comes(Devil *d, int hx, int hy);	/* after a step of Loti's; 1: he has him */

#endif
