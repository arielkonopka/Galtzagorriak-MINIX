/* SPDX-License-Identifier: GPL-3.0-or-later
 * hegancore - see hegancore.h. */
#include <stddef.h>
#include "hegancore.h"

#define GRAV	24		/* 1/256 pixel a tick, down */
#define PUSH	72		/* the engine, up (net 48 up) */
#define VMAX	(3 * 256)	/* the fastest the ship falls or climbs */
#define GAP0	34		/* the opening at the start, rows */
#define GAPMIN	17		/* and the narrowest */
#define POD_EVERY 70		/* columns between pods, at least */
#define POD_FUEL 90

static unsigned rnd(Hegan *g, unsigned n)
{
	return g->rng != NULL ? g->rng(g->ctx, (uint16_t) n) : 0;
}

/* Make the cave's next column in the ring slot i. */
static void make_col(Hegan *g, int i)
{
	int top, bot, c, half;

	if (rnd(g, 7) == 0) {		/* now and then the cave leans another way */
		g->drift = (int8_t) ((int) rnd(g, 9) - 4);
	}
	g->centre = (int16_t) (g->centre + g->drift);
	/* the gap narrows with the distance, 1 row a 100 ticks */
	g->gap = g->dist >= (GAP0 - GAPMIN) * 100 ? GAPMIN
		 : (uint16_t) (GAP0 - g->dist / 100);
	half = (int) g->gap / 2;
	if (g->centre < (HG_TOP + half + 1) * 16) {
		g->centre = (int16_t) ((HG_TOP + half + 1) * 16);
		if (g->drift < 0) g->drift = 2;
	}
	if (g->centre > (HG_BOT - half - 1) * 16) {
		g->centre = (int16_t) ((HG_BOT - half - 1) * 16);
		if (g->drift > 0) g->drift = -2;
	}
	c = g->centre / 16;
	top = c - half;
	bot = top + (int) g->gap - 1;
	g->ceil[i] = (uint8_t) top;
	g->floor[i] = (uint8_t) bot;
	g->pod[i] = 0;
	if (g->since >= POD_EVERY && rnd(g, 16) == 0) {
		g->pod[i] = (uint8_t) c;
		g->since = 0;
	} else if (g->since < 0xFFFF) {
		g->since++;
	}
}

void hg_init(Hegan *g, hg_rng rng, void *ctx)
{
	int i;

	g->rng = rng;
	g->ctx = ctx;
	g->head = 0;
	g->state = HG_FLY;
	g->fuel = HG_FUEL;
	g->drift = 0;
	g->centre = (int16_t) (((HG_TOP + HG_BOT) / 2) * 16);
	g->gap = GAP0;
	g->since = 0;
	g->dist = 0;
	g->pods = 0;
	g->vy = 0;
	g->y = (int16_t) (((HG_TOP + HG_BOT) / 2 - HG_SH / 2) * 256);
	/* a straight, wide start: the first screen is a calm corridor */
	for (i = 0; i < HG_W; i++) {
		g->ceil[i] = (uint8_t) (g->centre / 16 - GAP0 / 2);
		g->floor[i] = (uint8_t) (g->ceil[i] + GAP0 - 1);
		g->pod[i] = 0;
	}
}

int hg_ceil(const Hegan *g, int x)
{
	return g->ceil[(g->head + x) % HG_W];
}

int hg_floor(const Hegan *g, int x)
{
	return g->floor[(g->head + x) % HG_W];
}

int hg_pod(const Hegan *g, int x)
{
	return g->pod[(g->head + x) % HG_W];
}

int hg_ship_y(const Hegan *g)
{
	return g->y >> 8;
}

unsigned long hg_score(const Hegan *g)
{
	return g->dist / 8 + g->pods * 10;
}

int hg_period_ms(const Hegan *g)
{
	int ms = 50 - (int) (g->dist / 150);

	return ms < 28 ? 28 : ms;
}

HgStep hg_tick(Hegan *g, int thrust)
{
	int x, top, bot, py;
	HgStep r = HG_NONE;

	if (g->state != HG_FLY) return HG_NONE;
	/* the ship: gravity, the engine, a speed limit */
	g->vy = (int16_t) (g->vy + GRAV);
	if (thrust && g->fuel > 0) {
		g->vy = (int16_t) (g->vy - PUSH);
		g->fuel--;
	}
	if (g->vy > VMAX) g->vy = VMAX;
	if (g->vy < -VMAX) g->vy = -VMAX;
	g->y = (int16_t) (g->y + g->vy);
	/* the cave moves one column: the left one is gone, a new right one */
	make_col(g, g->head);
	g->head = (uint8_t) ((g->head + 1) % HG_W);
	g->dist++;
	/* the ship against the columns it covers */
	py = hg_ship_y(g);
	top = py;
	bot = py + HG_SH - 1;
	for (x = HG_SX; x < HG_SX + HG_SW; x++) {
		if (top < hg_ceil(g, x) || bot > hg_floor(g, x)) {
			g->state = HG_OVER;
			return HG_CRASH;
		}
		if (hg_pod(g, x) != 0 && hg_pod(g, x) + 1 >= top
		    && hg_pod(g, x) - 1 <= bot) {
			int i = (g->head + x) % HG_W;

			g->pod[i] = 0;
			g->pods++;
			g->fuel = (uint8_t) (g->fuel > HG_FUEL - POD_FUEL
					     ? HG_FUEL : g->fuel + POD_FUEL);
			r = HG_POD;
		}
	}
	return r;
}
