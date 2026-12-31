/* SPDX-License-Identifier: GPL-3.0-or-later
 * arcadecore - the Arcade Museum around its table of Pong (arcadecore.h).
 */
#include "arcadecore.h"

#define FASTEST		20		/* Loti's paddle, in quarters a field, */
#define RIVAL		10		/* and the other */
#define FLOOR		242		/* the lowest line of a ball: it turns back there */
#define LOOKS		(PONG_NET - 30)	/* the ball has come so far: now it looks */

static int16_t within(int at)
{
	if (at < ARC_PART * PONG_HIGHEST) at = ARC_PART * PONG_HIGHEST;
	if (at > ARC_PART * PONG_LOWEST) at = ARC_PART * PONG_LOWEST;
	return (int16_t) at;
}

void arc_paddle(ArcPaddle *p)
{
	p->at = ARC_PART * ARC_MIDDLE;
	p->by = 0;
}

int arc_turn(ArcPaddle *p, int dir)
{
	if (p->by * dir <= 0) p->by = 0;	/* let go, or the other way */
	p->by = (int16_t) (p->by + 2 * dir);
	if (p->by > FASTEST) p->by = FASTEST;
	if (p->by < -FASTEST) p->by = -FASTEST;
	p->at = within(p->at + p->by);
	return p->at / ARC_PART;
}

void arc_rival(ArcRival *r, uint32_t seed)
{
	r->dice = seed;
	r->at = ARC_PART * ARC_MIDDLE;
	r->last = -1;
	r->want = ARC_MIDDLE;
	r->seen = 0;
	r->off = 0;
}

int arc_rival_turn(ArcRival *r, const Pong *g)
{
	int x, y, by, to, there = pong_ball(g, &x, &y);
	int fast = g->hits < 4 ? 2 : g->hits < 12 ? 3 : 4, err = 4 * fast + 2;

	if (!there || g->dir < 0) {
		r->seen = 0;
		r->want = ARC_MIDDLE;
	} else if (r->last >= 0 && x > LOOKS && r->seen != 1 + g->flip) {
		/* At line 0 a part of the way is over the edge, and it takes the ball for slower
		 * than it is.  That stays: without this mistake it is hard to beat. */
		by = y - r->last;
		if (by >= -3 && by <= 3) {	/* else it was kicked: pong_field */
			if (!r->seen) {
				r->dice = r->dice * 1664525UL + 1013904223UL;
				r->off = (int8_t) ((int) (r->dice >> 16) % (2 * err + 1) - err);
			}
			r->seen = (uint8_t) (1 + g->flip);
			to = (PONG_RIGHT - 3 - x) / fast;
			to = y + by * (to < 0 ? 0 : to);
			while (to < 0 || to > FLOOR) to = to < 0 ? -to : 2 * FLOOR - to;
			r->want = (int16_t) (to + PONG_TOP - PONG_PADDLE / 2 + 1 + r->off);
		}
	}
	r->last = (int16_t) (there ? y : -1);
	by = within(ARC_PART * r->want) - r->at;
	r->at = (int16_t) (r->at + (by > RIVAL ? RIVAL : by < -RIVAL ? -RIVAL : by));
	return r->at / ARC_PART;
}

int arc_prize(CcState *s)
{
	if (s->once & CC_ONCE_PONG) return 0;
	s->once |= CC_ONCE_PONG;
	s->coins = (uint8_t) (s->coins > 255 - ARC_PRIZE ? 255 : s->coins + ARC_PRIZE);
	return 1;
}
