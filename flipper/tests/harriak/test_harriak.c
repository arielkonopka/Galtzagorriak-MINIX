/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host unit tests for the Harriak rules (src/lib/harriak).
 * Built and run on the PC (make -C flipper/tests/harriak test), ASan/UBSan.
 */
#include <stdio.h>
#include <stdlib.h>
#include "harriakcore.h"

static int fails;
#define CHECK(c) do { if (!(c)) { \
	printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static int cells(const Harri *h, int what)
{
	int x, y, n = 0;

	for (y = 0; y < HAR_H; y++)
		for (x = 0; x < HAR_W; x++)
			if (har_cell(h, x, y) == what) n++;
	return n;
}

/* Without an rng the stones come in table order: dot first. */
static void test_start(void)
{
	Harri h;

	har_init(&h, NULL, NULL);
	CHECK(h.state == HAR_PLAY);
	CHECK(cells(&h, 2) == 1);		/* the dot */
	CHECK(cells(&h, 1) == 0);
	CHECK(har_next_cell(&h, 1, 1) && har_next_cell(&h, 2, 1));	/* domino */
	CHECK(har_level(&h) == 0 && har_period_ms(&h) == 450);
}

static void test_walls(void)
{
	Harri h;
	int i, moved = 0;

	har_init(&h, NULL, NULL);		/* the dot, centre cell */
	for (i = 0; i < 30; i++) moved += har_move(&h, -1);
	CHECK(h.x + 1 == 0);			/* its cell is at the wall */
	CHECK(moved == (HAR_W - 3) / 2 + 1);
	CHECK(har_move(&h, -1) == 0);
	for (i = 0; i < 30; i++) har_move(&h, 1);
	CHECK(h.x + 1 == HAR_W - 1);
}

static void test_fall_and_lock(void)
{
	Harri h;
	HarStep st = HAR_NONE;
	int n = 0;

	har_init(&h, NULL, NULL);
	while ((st = har_step(&h)) == HAR_MOVED) n++;
	CHECK(st == HAR_LOCKED);
	CHECK(n == HAR_H - 2);			/* centre cell from row 1 to the floor */
	CHECK(cells(&h, 1) == 1);
	CHECK(h.rows[HAR_H - 1] != 0);
	CHECK(cells(&h, 2) == 2);		/* the domino came in */
}

static void test_rotate(void)
{
	Harri h;
	int i;

	har_init(&h, NULL, NULL);
	har_step(&h); har_step(&h);
	har_drop(&h);				/* dot lands; domino now */
	CHECK(har_rotate(&h) == 1);		/* horizontal -> vertical */
	CHECK(h.mask == (1u << 4) + (1u << 7));
	for (i = 0; i < 4; i++) har_rotate(&h);
	CHECK(h.mask == (1u << 4) + (1u << 7));	/* four more turns: same again */
}

static void test_kick(void)
{
	Harri h;
	int i;

	har_init(&h, NULL, NULL);
	har_drop(&h);				/* dot out of the way */
	har_drop(&h);				/* domino */
	har_drop(&h);				/* bar: horizontal at the floor */
	/* put the next stone (corner) against the left wall and turn it */
	for (i = 0; i < 30; i++) har_move(&h, -1);
	CHECK(h.x >= -1);
	CHECK(har_rotate(&h) == 1);		/* fits in place or kicks */
	CHECK(h.x >= -1 && h.x + 3 <= HAR_W + 1);
}

/* Fill a row but one cell by hand, then a dot into the gap clears it. */
static void test_clear(void)
{
	Harri h;
	HarStep st;
	int i;

	har_init(&h, NULL, NULL);		/* the dot */
	h.rows[HAR_H - 1] = (uint16_t)(((1u << HAR_W) - 1) & ~(1u << 5));
	h.rows[HAR_H - 2] = 0x001;		/* something above it */
	for (i = 0; i < 20 && h.x + 1 > 5; i++) har_move(&h, -1);
	for (i = 0; i < 20 && h.x + 1 < 5; i++) har_move(&h, 1);
	CHECK(h.x + 1 == 5);
	st = har_drop(&h);
	CHECK(st == HAR_CLEARED);
	CHECK(h.lines == 1);
	CHECK(h.rows[HAR_H - 1] == 0x001);	/* the row above fell */
	CHECK(h.score >= 10);
}

/* Stack the pit to the top: the next stone has no room. */
static void test_over(void)
{
	Harri h;
	HarStep st = HAR_NONE;
	int n = 0;

	har_init(&h, NULL, NULL);
	while (h.state == HAR_PLAY && n < 1000) {
		st = har_drop(&h);		/* always in the middle: a tower */
		n++;
	}
	CHECK(h.state == HAR_OVER);
	CHECK(st == HAR_DIED);
	CHECK(n < 1000);
	CHECK(har_step(&h) == HAR_NONE);
	CHECK(har_drop(&h) == HAR_NONE);
	CHECK(har_move(&h, 1) == 0 && har_rotate(&h) == 0);
	CHECK(cells(&h, 2) == 0);
}

static uint16_t rng_ctr(void *ctx, uint16_t n)
{
	unsigned *s = ctx;

	*s = *s * 1103515245u + 12345u;
	return (uint16_t)((*s >> 16) % n);
}

/* Random play: the invariants hold (the stone never overlaps the pit,
 * rows stay inside the width), whatever the stones and the keys. */
static void test_random(void)
{
	Harri h;
	unsigned seed = 7, k = 99;
	int i, y, games = 0;

	har_init(&h, rng_ctr, &seed);
	for (i = 0; i < 20000; i++) {
		k = k * 1664525u + 1013904223u;
		switch ((k >> 24) % 5) {
		case 0: har_move(&h, -1); break;
		case 1: har_move(&h, 1); break;
		case 2: har_rotate(&h); break;
		case 3: har_step(&h); break;
		case 4: if (((k >> 16) & 7) == 0) har_drop(&h); break;
		}
		for (y = 0; y < HAR_H; y++) {
			CHECK(h.rows[y] < (1u << HAR_W));
			CHECK(h.rows[y] != (1u << HAR_W) - 1);
		}
		if (h.state == HAR_PLAY) {
			int x;

			for (y = 0; y < HAR_H; y++)
				for (x = 0; x < HAR_W; x++)
					if (har_cell(&h, x, y) == 2)
						CHECK(!(h.rows[y] & (1u << x)));
		} else {
			har_init(&h, rng_ctr, &seed);
			games++;
		}
	}
	CHECK(games > 0);
	CHECK(har_period_ms(&h) >= 100);
}

int main(void)
{
	test_start();
	test_walls();
	test_fall_and_lock();
	test_rotate();
	test_kick();
	test_clear();
	test_over();
	test_random();
	if (fails) { printf("%d FAILED\n", fails); return 1; }
	printf("harriak: all tests passed\n");
	return 0;
}
