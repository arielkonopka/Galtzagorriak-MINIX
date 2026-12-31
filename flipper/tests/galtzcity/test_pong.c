/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests of the table of Pong (pongcore.h) against the numbers of the board of
 * 1972, and of who plays at it (arcadecore.h).  A part of test_city.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "arcadecore.h"

static int total, fails;
#define CHECK(c) do { total++; if (!(c)) { fails++; \
	printf("FAIL test_pong.c line %d: %s\n", __LINE__, #c); } } while (0)

/* A paddle that has the ball at its line off, wherever it is. */
static int follow(const Pong *g, int off)
{
	int x, y;

	return pong_ball(g, &x, &y) ? y + PONG_TOP - off : 120;
}

/* For nobody: 2 counts and 3 lines a field, from side to side in 185, up and down in 82. */
static void attract(void)
{
	Pong g;
	int i, d, last = 0, sides = 0, edges = 0;

	pong_on(&g);
	for (i = 0; i < 4000; i++) {
		d = g.dir;
		CHECK(pong_field(&g, 100, 100) == 0);
		if (g.dir == d) continue;
		if (last) { CHECK(abs(i - last - 185) < 4); sides++; }
		last = i;
	}
	CHECK(sides > 15);
	for (i = 0, last = -1; i < 2000; i++) {
		d = g.flip;
		pong_field(&g, 0, 0);
		if (g.flip == d) continue;
		if (last >= 0) { CHECK(abs(i - last - 82) < 4); edges++; }
		last = i;
	}
	CHECK(edges > 20);
}

/* A serve, 1.7 s after the coin, and then from paddle to paddle: 374 columns less what is
 * behind them, at 2, 3 and, after twelve hits, 4 a field. */
static void rally(void)
{
	Pong g;
	int i, r = 0, last = -1, hits = 0, times = 0;

	pong_on(&g);
	pong_coin(&g);
	for (i = 0; g.serve && i < 200; i++) pong_field(&g, 100, 100);
	CHECK(i > 100 && i < 106 && g.score[0] == 0 && g.score[1] == 0 && g.dir == 1);
	for (i = 0; i < 100 && !(r & PONG_HIT); i++) r = pong_field(&g, follow(&g, 6), follow(&g, 6));
	CHECK(abs(2 * i - 120) < 6 && g.dir == -1);
	for (i = 0; i < 6000 && hits < 16; i++) {
		int before = g.hits, want = before < 4 ? 125 : before < 12 ? 84 : 63;

		r = pong_field(&g, follow(&g, 6), follow(&g, 6));
		CHECK(!(r & PONG_POINT));
		if (!(r & PONG_HIT)) continue;
		if (last >= 0) { CHECK(abs(i - last - want) < 4); times++; }
		last = i;
		hits++;
		CHECK(g.hits == (before < 12 ? before + 1 : 12));
	}
	CHECK(times == 15 && g.hits == 12);
}

/* How far the ball goes in a field after the right paddle met it: its top line was n below
 * the paddle's.  other: the first line of the left paddle, 0: just as high.  99: no hit. */
static int angle(int n, int straight, int other)
{
	Pong h;
	int i, x, y, y0, y1, r = 0, at;

	pong_on(&h);
	pong_coin(&h);
	h.straight = (uint8_t) straight;
	h.serve = 0; h.wait = 0;
	h.x = 290; h.dir = 1; h.lat = 3; h.vc = 100;
	h.p[0] = h.p[1] = PONG_PADDLE;
	for (i = 0; i < 2; i++) pong_field(&h, 0, 0);
	pong_ball(&h, &x, &y);
	for (i = 0; i < 40 && !(r & PONG_HIT); i++) {
		at = y + PONG_TOP - n;
		r = pong_field(&h, other ? other : at, at);
		pong_ball(&h, &x, &y);
	}
	if (!(r & PONG_HIT)) return 99;
	pong_field(&h, 0, 0); pong_ball(&h, &x, &y0);
	pong_field(&h, 0, 0); pong_ball(&h, &x, &y1);
	return y1 - y0;
}

/* The ball meets the paddle at each of its lines.  As the board was meant: seven angles.
 * With the two crossed wires a third of the angle comes from the other paddle: four
 * angles, and other ones when that is far above and far below. */
static void angles(void)
{
	static const struct {
		int straight, other;
		signed char at[18];	/* for n = -3 to 14 */
	} want[] = {
		{ 1, 0, { -3, -3, -2, -2, -1, -1, 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 3, 3 } },
		{ 0, 0, { -3, -3, -2, -2, -1, -1, 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 3, 3 } },
		{ 0, PONG_HIGHEST, { -2, -2, -2, -2, 0, 0, 0, 0, 1, 1, 1, 1, 3, 3, 3, 3, 3, 3 } },
		{ 0, PONG_LOWEST, { -3, -3, -3, -3, -1, -1, -1, -1, 0, 0, 0, 0, 2, 2, 2, 2, 2, 2 } } };
	int k, n, seen;

	for (k = 0; k < 4; k++) {
		for (seen = 0, n = -5; n < 17; n++) {
			int got = angle(n, want[k].straight, want[k].other);

			CHECK(got == (n < -3 || n > 14 ? 99 : want[k].at[n + 3]));
			seen += got != 99;
		}
		CHECK(seen == 18);
	}
}

/* The paddle's timer: never at the top, whatever the knob says. */
static void reach(void)
{
	Pong g;
	int i;

	pong_on(&g);
	pong_coin(&g);
	for (i = 0; i < 3; i++) pong_field(&g, 0, 255);
	CHECK(g.t[0] == PONG_HIGHEST && g.t[1] == PONG_LOWEST);
	/* the shapes of the digits: no bar on top of the 6, and none below the 9 */
	CHECK(pong_digit(6, 0) == 8 && pong_digit(6, 7) == 15 && pong_digit(9, 0) == 15 && pong_digit(9, 7) == 1);
	CHECK(pong_digit(1, 0) == 1 && pong_digit(0, 3) == 9 && pong_digit(4, 3) == 15);
}

/* Two that follow, with a mistake now and then: a game ends, and nothing leaves its range. */
static void games(void)
{
	Pong g;
	int i, k, r, x, y, a, b, last, stuck, tops = 0;

	srand(5);
	pong_on(&g);
	for (k = 0; k < 40; k++) {
		a = b = 6;
		pong_coin(&g);
		g.straight = (uint8_t) (k & 1);
		last = -1;
		for (i = 0; i < 200000 && !g.attract; i++) {
			if (rand() % 50 == 0) { a = rand() % 26 - 6; b = rand() % 26 - 6; }
			stuck = g.stuck;
			r = pong_field(&g, follow(&g, a), follow(&g, b));
			if (r & PONG_HIT) { a = rand() % 22 - 4; b = rand() % 22 - 4; }
			if (pong_ball(&g, &x, &y) && (x < 0 || x >= PONG_WIDE || y < 0 || y > 246)) { CHECK(0); break; }
			/* it never jumps, and least of all from the top to the bottom (only the
			 * kick of one that is stuck does that) */
			if (g.serve) y = -1;
			if (last >= 0 && y >= 0 && stuck < 7 && abs(y - last) > 3) { CHECK(0); break; }
			tops += last > 0 && last < 3 && y >= 0;
			last = y;
		}
		CHECK(g.attract && (g.score[0] == PONG_WINS) != (g.score[1] == PONG_WINS));
	}
	CHECK(tops > 100);
}

/* Loti against who plays there.  How: 0 he does nothing, 1 he waves, 2 he looks where the
 * ball will come, late and not well, 3 the same, and worse.  Of 100 games he
 * wins so many. */
static int match(int how)
{
	Pong g;
	ArcPaddle p;
	ArcRival r;
	int k, i, x, y, was, by, to, dir, want, seen, off, left, right, won = 0;

	srand(7);
	for (k = 0; k < 100; k++) {
		pong_on(&g);
		pong_coin(&g);
		arc_paddle(&p);
		arc_rival(&r, (uint32_t) k * 65537U);
		was = -1; want = ARC_MIDDLE; seen = off = 0;
		for (i = 0; i < 100000 && !g.attract; i++) {
			dir = how == 1 ? (i / 40 % 2 ? 1 : -1) : 0;
			if (!pong_ball(&g, &x, &y)) y = -1;
			if (y < 0 || g.dir > 0) { seen = 0; want = ARC_MIDDLE; }
			else if (how > 1 && was >= 0 && x < 230 && seen != 1 + g.flip && abs(by = y - was) <= 3) {
				if (!seen) off = how == 2 ? rand() % 19 - 9 : rand() % 31 - 15;
				seen = 1 + g.flip;
				to = y + by * (x > 50 ? (x - 50) / (g.hits < 4 ? 2 : g.hits < 12 ? 3 : 4) : 0);
				while (to < 0 || to > 242) to = to < 0 ? -to : 484 - to;
				want = to + 10 + off;
			}
			if (how > 1 && abs(ARC_PART * want - p.at) > 10) dir = ARC_PART * want > p.at ? 1 : -1;
			was = y;
			right = arc_rival_turn(&r, &g);
			left = arc_turn(&p, dir);
			if (left < PONG_HIGHEST || left > PONG_LOWEST || right < PONG_HIGHEST || right > PONG_LOWEST) CHECK(0);
			pong_field(&g, left, right);
		}
		CHECK(g.attract);
		won += g.score[0] == PONG_WINS;
	}
	return won;
}

static void museum(void)
{
	ArcPaddle p;
	CcState s;
	int i, won[4];

	/* a press moves it by little, a held key by more and more, and it stays in its range */
	arc_paddle(&p);
	CHECK(arc_turn(&p, 0) == ARC_MIDDLE);
	(void) arc_turn(&p, 1); CHECK(p.at == ARC_PART * ARC_MIDDLE + 2);
	(void) arc_turn(&p, 1); CHECK(p.at == ARC_PART * ARC_MIDDLE + 6);
	(void) arc_turn(&p, -1); CHECK(p.at == ARC_PART * ARC_MIDDLE + 4);	/* round at once */
	(void) arc_turn(&p, 0); CHECK(p.at == ARC_PART * ARC_MIDDLE + 4 && p.by == 0);
	for (i = 0; i < 200; i++) (void) arc_turn(&p, 1);
	CHECK(arc_turn(&p, 1) == PONG_LOWEST);
	for (i = 0; i < 200; i++) (void) arc_turn(&p, -1);
	CHECK(arc_turn(&p, -1) == PONG_HIGHEST);
	for (i = 0; i < 4; i++) won[i] = match(i);
	printf("pong: of 100 games idle %d, waving %d, looking %d, looking badly %d\n", won[0], won[1], won[2], won[3]);
	CHECK(won[0] == 0 && won[1] < 5 && won[2] >= 40 && won[2] <= 90 && won[3] < won[2] && won[3] > 5);	/* no gift, no wall */
	/* the prize: once, and there is no room for more than 255 */
	memset(&s, 0, sizeof s);
	s.once = CC_ONCE_RULE; s.coins = 7;
	CHECK(arc_prize(&s) == 1 && s.coins == 7 + ARC_PRIZE && s.once == (CC_ONCE_RULE | CC_ONCE_PONG));
	CHECK(arc_prize(&s) == 0 && s.coins == 7 + ARC_PRIZE);
	s.once = 0; s.coins = 253;
	CHECK(arc_prize(&s) == 1 && s.coins == 255);
}

void pong_tests(int *all, int *bad)
{
	attract(); rally(); angles(); reach(); games(); museum();
	printf("pong: %d checks, %d failed\n", total, fails);
	*all += total;
	*bad += fails;
}
