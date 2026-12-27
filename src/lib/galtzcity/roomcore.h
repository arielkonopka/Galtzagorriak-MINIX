/* SPDX-License-Identifier: GPL-3.0-or-later
 * roomcore - two halls with a chequered floor, played in turns: a step of
 * Loti, then the others move.  In the Royal Castle a mad chess knight leaps
 * at him, twice in a row every fifth turn; he has to reach the door on the
 * right.  In the palace there is a dance, and mannequins stand about.
 */
#ifndef ROOMCORE_H
#define ROOMCORE_H

#include <stdint.h>

#define ROOM_W		9
#define ROOM_H		4
#define ROOM_WAIT	(-1)		/* as a direction (CC_N..CC_W): stay */
#define ROOM_DUMMIES	5		/* one of them is a woman */
#define ROOM_DANCERS	3
#define ROOM_WHO	(ROOM_DUMMIES + ROOM_DANCERS)

/* What a turn did. */
enum { RM_ON, RM_WALL, RM_HIT, RM_OUT, RM_DUMMY, RM_WOMAN, RM_DANCER };

typedef struct {
	uint32_t seed;
	uint8_t x, y;			/* Loti */
	uint8_t kx, ky;			/* the knight */
	uint8_t door;			/* the row of the way out, on the right */
	uint8_t turn;			/* 0 to 4; after 4 he leaps twice */
	uint8_t wx[ROOM_WHO], wy[ROOM_WHO];	/* mannequins, then dancers */
	uint8_t woman;
} Room;

void room_knight(Room *r, uint32_t seed);
void room_again(Room *r);		/* after a blow: both back to their places */
int room_leaps(const Room *r, int x, int y);	/* 1: he can leap there now */
int room_flee(Room *r, int dir);	/* Loti's turn, then the knight's */

void room_dance(Room *r, uint32_t seed);
int room_walk(Room *r, int dir);	/* left from column 0 is RM_OUT */

#endif
