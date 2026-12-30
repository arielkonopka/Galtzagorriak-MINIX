/* SPDX-License-Identifier: GPL-3.0-or-later
 * waycore - the way to a place, for the arrow that does not blink.
 *
 * It is worked out once for a goal, from every place of the city at the same time, and
 * kept in a file: a head, then half a byte for each place, the way out that is the next
 * one from there.
 */
#ifndef WAYCORE_H
#define WAYCORE_H

#include "citycore.h"

#define WAY_HERE	5		/* this is the goal; 0 to 4: CC_N to CC_V */
#define WAY_NONE	7		/* no way leads there */
#define WAY_BLOCK	64		/* places read at once */
typedef struct {
	char magic[4];			/* "GZR1" */
	uint16_t goal, places;		/* goal: CC_NONE when there is no way to show */
	uint16_t follow, sig;		/* CcState.follow, and quest_sig when it was worked out */
} WayHead;

/* Works it out: papers: he may pass the border.  dist has a byte for each place, next half a byte (places / 2 + 1).
 * The steps through sewers, roofs and tunnels count more, so he is sent there only when
 * it is much shorter.  0: the world cannot be read. */
int way_find(int world, const CcWorld *w, unsigned goal, int papers, uint8_t *dist, uint8_t *next);
/* next 0: only the head is new, the way is the same.  0: not written. */
int way_write(int fd, const WayHead *h, const uint8_t *next);
int way_head(int fd, const CcWorld *w, WayHead *h);	/* 0: no whole file for this world */
int way_read(int fd, unsigned n);	/* the next way out of place n, or WAY_; after way_head */

#endif
