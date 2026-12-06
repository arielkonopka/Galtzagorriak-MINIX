/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host unit tests for the Hegan rules (src/lib/hegan).
 * Built and run on the PC (make -C flipper/tests/hegan test), ASan/UBSan.
 */
#include <stdio.h>
#include <stdlib.h>
#include "hegancore.h"

static int fails;
#define CHECK(c) do { if (!(c)) { \
	printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static unsigned long seed;

static uint16_t rng(void *ctx, uint16_t n)
{
	(void) ctx;
	seed ^= seed << 13;
	seed ^= seed >> 17;
	seed ^= seed << 5;
	return (uint16_t) ((seed >> 3) % (n ? n : 1));
}

/* Without thrust the ship falls into the floor of the calm start. */
static void test_fall(void)
{
	Hegan g;
	int i;

	hg_init(&g, NULL, NULL);
	CHECK(g.state == HG_FLY && g.fuel == HG_FUEL);
	for (i = 0; i < 200 && g.state == HG_FLY; i++) hg_tick(&g, 0);
	CHECK(g.state == HG_OVER);
	CHECK(g.dist < 100);
	CHECK(hg_tick(&g, 1) == HG_NONE);	/* nothing moves after the crash */
}

/* Thrust costs fuel, and none is left to spend at zero. */
static void test_fuel(void)
{
	Hegan g;
	int i;

	hg_init(&g, NULL, NULL);
	for (i = 0; i < 5; i++) hg_tick(&g, 1);
	CHECK(g.fuel == HG_FUEL - 5);
	g.fuel = 0;
	g.vy = 0;
	hg_tick(&g, 1);
	CHECK(g.vy > 0);		/* only gravity */
	CHECK(g.fuel == 0);
}

/* Every column is inside the play area, with room for the ship, and a
 * column never leans more than a ship can follow. */
static void check_cave(const Hegan *g)
{
	int x;

	for (x = 0; x < HG_W; x++) {
		CHECK(hg_ceil(g, x) >= HG_TOP);
		CHECK(hg_floor(g, x) <= HG_BOT);
		CHECK(hg_floor(g, x) - hg_ceil(g, x) + 1 >= 17);
		if (x > 0) {
			int d = hg_ceil(g, x) - hg_ceil(g, x - 1);

			CHECK(d >= -2 && d <= 2);
		}
		if (hg_pod(g, x)) {
			CHECK(hg_pod(g, x) > hg_ceil(g, x) + 1);
			CHECK(hg_pod(g, x) < hg_floor(g, x) - 1);
		}
	}
}

/* A simple autopilot: aim at the middle of the cave a little ahead (or
 * at a pod when one is near), and thrust when it is above its aim.  If it
 * lives 12000 ticks on every seed, the cave can be flown. */
static int pilot(Hegan *g, int ticks)
{
	int i, x, aim, thrust, pods = 0;

	for (i = 0; i < ticks; i++) {
		x = HG_SX + 12;
		aim = (hg_ceil(g, x) + hg_floor(g, x)) / 2 - 1;
		for (x = HG_SX; x < HG_SX + 40; x++)
			if (hg_pod(g, x)) { aim = hg_pod(g, x) - 1; break; }
		/* thrust when the ship, carried on at its speed, is below the aim */
		thrust = (hg_ship_y(g) + g->vy / 32 > aim);
		if (hg_tick(g, thrust) == HG_POD) pods++;
		if (g->state == HG_OVER) return -i;
		if (i % 500 == 0) check_cave(g);
	}
	return pods;
}

static void test_flyable(void)
{
	int s, bad = 0, podsum = 0, r;
	Hegan g;

	for (s = 1; s <= 300; s++) {
		seed = 0x9E3779B9u * (unsigned long) s + 1;
		hg_init(&g, rng, NULL);
		r = pilot(&g, 12000);
		if (r < 0) {
			if (bad < 5) printf("seed %d crashed at tick %d (fuel %d gap %u)\n",
					    s, -r, g.fuel, g.gap);
			bad++;
		} else podsum += r;
	}
	CHECK(bad == 0);
	CHECK(podsum > 300 * 100);		/* pods keep appearing */
	printf("autopilot: %d of 300 seeds crashed, %d pods in all\n", bad, podsum);
}

static void test_score(void)
{
	Hegan g;

	hg_init(&g, NULL, NULL);
	g.dist = 80;
	g.pods = 2;
	CHECK(hg_score(&g) == 30);
	g.dist = 0;
	CHECK(hg_period_ms(&g) == 50);
	g.dist = 100000;
	CHECK(hg_period_ms(&g) == 28);
}

int main(void)
{
	test_fall();
	test_fuel();
	test_flyable();
	test_score();
	if (fails) { printf("%d FAILED\n", fails); return 1; }
	printf("hegan: all tests passed\n");
	return 0;
}
