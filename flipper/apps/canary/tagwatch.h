/* SPDX-License-Identifier: GPL-3.0-or-later
 * tagwatch - the tags around you and the ones that follow you (spec M.2,
 * issue #507): folds the scan bursts of blescan into a short table and
 * gives each tag to the follower rule (follow.c).  Pure C, no I/O, no
 * malloc, no statics: the caller keeps `struct tw` (about 0.5 KB).
 * Host-tested (test_tag.c).
 *
 * Which tags: the ones blescan names (Find My, Tile, SmartTag, Find Hub)
 * and the cheap key finders that advertise as "iTAG" (kind TK_FINDER).
 * Who is "the same tag": a stable address is its own identity.  Find My
 * and Find Hub tags rotate their address, so for them the identity is the
 * kind alone ("some Find My tag keeps showing up") and a sighting counts
 * only when it is close (RSSI -75 dBm or more, a few metres), because
 * many phones and laptops of other people advertise Find My packets too.
 */
#ifndef TAGWATCH_H
#define TAGWATCH_H

#include <stdint.h>
#include "blescan.h"
#include "follow.h"

#define TW_N		12	/* tags kept */
#define TK_FINDER	8	/* a finder advertising as "iTAG" (Immediate Alert) */
#define TW_NEAR		(-75)	/* dBm: a rotating kind counts only this close */

struct tw_tag {
	uint8_t addr[6];	/* on the air order, as blescan */
	uint8_t atype;
	uint8_t kind;		/* BS_K_* or TK_FINDER */
	int8_t rssi;		/* dBm, strongest of the last burst */
	uint32_t id;		/* what the follower rule knows it by */
	unsigned long first, last;	/* ms: first and last time heard */
	char name[BS_NAME];
};

struct tw {
	struct tw_tag t[TW_N];
	uint8_t n;
	struct flw f;
};

void tw_init(struct tw *w);
const char *tw_kind_name(int kind);
int tw_rotates(int kind);	/* its address changes: kind is its identity */
int tw_beeps(int kind);		/* we can make it beep (Immediate Alert) */
/* The tag kind of a scanned device, 0 when it is not a tag. */
int tw_kind(const struct bs_dev *d);
/* A finished burst (the table bs of its reports) at now ms.  Returns how
 * many tags crossed the follower rule just now. */
int tw_fold(struct tw *w, const struct bs *s, unsigned long now);
/* Forget what was not heard for 30 minutes (twice the rule's span). */
void tw_expire(struct tw *w, unsigned long now);
int tw_flagged(const struct tw *w, const struct tw_tag *t);
/* The indexes: flagged first, then the closest first.  Returns w->n. */
int tw_order(const struct tw *w, uint8_t idx[TW_N]);

#endif
