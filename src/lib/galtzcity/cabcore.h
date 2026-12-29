/* SPDX-License-Identifier: GPL-3.0-or-later
 * cabcore - inside the saucer in the sewer, which is a cab: one view (view.h)
 * of tiles.
 */
#ifndef CABCORE_H
#define CABCORE_H

#include "view.h"

/* What a step did.  All but floor is walked into. */
enum { CA_ON, CA_WALL, CA_OUT, CA_WHEEL, CA_METER, CA_PINE, CA_CASE, CA_FARE };

/* paid: the passenger is gone with his case, and Zogg sits at the wheel. */
void cab_view(int paid, View v);
void cab_enter(int *hx, int *hy);
int cab_step(View v, int *hx, int *hy, int dir);

#endif
