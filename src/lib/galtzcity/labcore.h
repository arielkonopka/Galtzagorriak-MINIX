/* SPDX-License-Identifier: GPL-3.0-or-later
 * labcore - George's laboratory: its lock of five bolts, and one view (view.h)
 * of tiles behind it.
 */
#ifndef LABCORE_H
#define LABCORE_H

#include "view.h"

/* The lock in CcState: bit n is set when bolt n is out, 0 the rightmost one;
 * above them where the cursor is, from the left. */
#define LAB_BOLTS	5
#define LAB_OUT		0x1F
#define LAB_AT(lock)	((lock) >> 5)
/* Pull bolt n out or push it in: 1, or 0 when it only rattles.  The rightmost
 * one always moves, another only when its right neighbour is in and all beyond
 * that are out. */
int lab_bolt(uint8_t *lock, int n, int out);

/* What a step did.  All but floor is walked into. */
enum { LA_ON, LA_WALL, LA_OUT, LA_BOARD, LA_JAR, LA_KETTLE, LA_BLASTER, LA_DEVICE };

/* What he has taken leaves a clean square. */
void lab_view(int blaster, int device, View v);
void lab_enter(int *hx, int *hy);
int lab_step(View v, int *hx, int *hy, int dir);

#endif
