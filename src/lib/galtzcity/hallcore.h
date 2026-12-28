/* SPDX-License-Identifier: GPL-3.0-or-later
 * hallcore - inside the Main Building of the Politechnika: a cellar, the
 * hall and a gallery, each one view (view.h) of tiles, with stairs between
 * them.  In the cellar somebody grey sits at a desk.
 */
#ifndef HALLCORE_H
#define HALLCORE_H

#include "view.h"

enum { HALL_CELLAR, HALL_MAIN, HALL_GALLERY, HALL_FLOORS };

/* What a step did.  Stairs, the desk and the like are walked into. */
enum { HA_ON, HA_WALL, HA_OUT, HA_UP, HA_DOWN, HA_DESK, HA_DEAN, HA_RAIL };

void hall_view(int floor, View v);
/* Where Loti stands when he came by did: HA_UP, HA_DOWN, else from the street. */
void hall_enter(int did, int *hx, int *hy);
int hall_step(int floor, View v, int *hx, int *hy, int dir);

#endif
