/* SPDX-License-Identifier: GPL-3.0-or-later
 * arcadecore - the Arcade Museum around its table of Pong (pongcore.h): Loti's
 * paddle with two keys in place of a knob, who plays against him, and what a
 * win brings.
 */
#ifndef ARCADECORE_H
#define ARCADECORE_H

#include "citycore.h"
#include "pongcore.h"

#define ARC_PART	4		/* a paddle stands on quarters of a line */
#define ARC_MIDDLE	130		/* the first line of one in the middle */
#define ARC_PRIZE	5		/* gold coins, once */

/* The knob: a held key turns it faster and faster. */
typedef struct {
	int16_t at, by;			/* its first line and its speed, in quarters */
} ArcPaddle;
void arc_paddle(ArcPaddle *p);
int arc_turn(ArcPaddle *p, int dir);	/* a field: -1 up, 1 down, 0; its first line */

/* Who plays on the right looks once where the ball will come, and once more after each
 * edge.  It errs, the more the faster the ball is, and then waits in the middle. */
typedef struct {
	uint32_t dice;
	int16_t at;			/* as ArcPaddle */
	int16_t last;			/* the ball's line in the field before; -1: none */
	int16_t want;			/* the first line it goes to */
	uint8_t seen;			/* 0: not looked yet; else 1 + Pong.flip as it looked */
	int8_t off;			/* its mistake this time, in lines */
} ArcRival;
void arc_rival(ArcRival *r, uint32_t seed);
int arc_rival_turn(ArcRival *r, const Pong *g);	/* a field, before pong_field; its first line */

/* Loti has won: 1 for the first time, and the coins are his. */
int arc_prize(CcState *s);

#endif
