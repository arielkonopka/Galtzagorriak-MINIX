/* SPDX-License-Identifier: GPL-3.0-or-later
 * gen - see gen.h.
 */
#include "gen.h"

#define ONE	(1UL << 30)

void gen_reset(struct gen *g)
{
	g->x = ONE / 5;
	g->cells = 1 << 8;		/* one living cell in the middle */
	g->step = 0;
}

int gen_scale(int i)
{
	static const unsigned char penta[5] = { 0, 2, 4, 7, 9 };

	return 48 + 12 * (i / 5) + penta[i % 5];
}

static void logistic(struct gen *g)
{
	unsigned long t;

	/* x (1 - x), at most a quarter; then times r.  Dividing by 100
	 * first keeps it in 32 bits. */
	t = (unsigned long) (((unsigned long long) g->x * (ONE - g->x)) >> 30);
	g->x = t / 100 * g->r;
	/* 0 is a fixed point; rounding must not end the music there */
	if (g->x == 0 || g->x >= ONE) g->x = ONE / 5;
}

static void generation(struct gen *g)
{
	unsigned c = g->cells, next = 0, i, n;

	for (i = 0; i < 16; i++) {	/* a ring: left, self, right */
		n = ((c >> ((i + 1) & 15)) & 1) << 2 | ((c >> i) & 1) << 1
		  | ((c >> ((i + 15) & 15)) & 1);
		next |= ((g->rule >> n) & 1u) << i;
	}
	g->cells = (unsigned short) next;
	if (next == 0) g->cells = 1 << 8;	/* all died: again */
}

int gen_next(struct gen *g)
{
	unsigned i = g->step, v;
	int note = GEN_REST;

	g->step = (unsigned char) ((i + 1) & 15);
	switch (g->kind) {
	case GEN_LOGISTIC:
		logistic(g);
		return gen_scale((int) (((unsigned long long) g->x * 15) >> 30));
	case GEN_RULE:
		/* a living cell sounds; its pitch is the 4 cells from it
		 * (itself the lowest bit, so the value is odd, 1..15) */
		v = g->cells;
		v = ((v >> i) | (v << (16 - i))) & 15;
		if (v & 1) note = gen_scale((int) v - 1);
		if (i == 15) generation(g);
		return note;
	default:
		if (i * g->hits % 16 < g->hits) return GEN_KICK;
		return i % 4 == 2 ? GEN_HAT : GEN_REST;
	}
}
