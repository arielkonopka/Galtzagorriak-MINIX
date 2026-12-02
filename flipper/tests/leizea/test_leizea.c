/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests of src/lib/leizea: the generated caves are connected and
 * well filled over many seeds, and the rules of a turn. */
#include <stdio.h>
#include <string.h>
#include "leizeacore.h"

static int fails, total;
#define CHECK(c) do { total++; if (!(c)) { fails++; \
	printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static uint32_t st;
static uint16_t rng(void *ctx, uint16_t n)
{
	(void) ctx;
	st ^= st << 13; st ^= st >> 17; st ^= st << 5;
	return (uint16_t) ((st >> 4) % (n ? n : 1));
}

/* Flood fill over floor and stairs from the player. */
static int reach[LZ_W * LZ_H];
static int flood(const Leizea *g)
{
	int stack[LZ_W * LZ_H], sp = 0, n = 0, i, x, y;

	memset(reach, 0, sizeof reach);
	stack[sp++] = g->py * LZ_W + g->px;
	reach[g->py * LZ_W + g->px] = 1;
	while (sp) {
		i = stack[--sp]; n++;
		x = i % LZ_W; y = i / LZ_W;
		static const int d[4][2] = { {1,0}, {-1,0}, {0,1}, {0,-1} };
		for (int k = 0; k < 4; k++) {
			int nx = x + d[k][0], ny = y + d[k][1], j = ny * LZ_W + nx;

			if (lz_tile(g, nx, ny) != LZ_ROCK && !reach[j]) {
				reach[j] = 1;
				stack[sp++] = j;
			}
		}
	}
	return n;
}

static void caves(void)
{
	int seed, depth, i, floor_, bad = 0, nmon, x, y, found;

	for (seed = 1; seed <= 300; seed++) {
		Leizea g;

		st = (uint32_t) seed * 2654435761u | 1;
		lz_init(&g, rng, 0);
		for (depth = 1; depth <= LZ_DEPTHS; depth++) {
			if (g.depth != depth) bad++;
			floor_ = found = 0;
			for (y = 0; y < LZ_H; y++)
				for (x = 0; x < LZ_W; x++) {
					int t = lz_tile(&g, x, y);

					floor_ += t != LZ_ROCK;
					/* the border stays rock */
					if ((x == 0 || y == 0 || x == LZ_W - 1 ||
					     y == LZ_H - 1) && t != LZ_ROCK) bad++;
					if (t == LZ_STAIRS) {
						found++;
						g.px = (int8_t) x; g.py = (int8_t) y;
					}
				}
			if (flood(&g) != floor_) bad++;	/* connected */
			if (floor_ < 40) bad++;
			nmon = 0;
			for (i = 0; i < LZ_MON; i++)
				if (g.mon[i].kind) {
					nmon++;
					if (g.mon[i].kind >= LZ_KINDS) bad++;
					if (lz_tile(&g, g.mon[i].x, g.mon[i].y) == LZ_ROCK) bad++;
				}
			if (nmon < 1) bad++;
			if (depth < LZ_DEPTHS) {
				if (found != 1) bad++;
				memset(g.mon, 0, sizeof g.mon);
				if (!lz_act(&g)) bad++;	/* down the stairs */
			} else {
				if (found != 0 || g.item[0].kind != LZI_AMULET) bad++;
			}
		}
	}
	CHECK(bad == 0);
}

static void rules(void)
{
	Leizea g;
	int x, y, i;

	st = 12345;
	lz_init(&g, rng, 0);
	CHECK(g.depth == 1 && g.hp == 12 && g.maxhp == 12 && g.state == LZ_PLAY);
	CHECK(lz_seen(&g, g.px, g.py) && lz_visible(&g, g.px, g.py));
	CHECK(!lz_seen(&g, 0, 0) && lz_tile(&g, -1, 3) == LZ_ROCK);

	/* the same seed, the same cave */
	{
		Leizea a, b;

		st = 777; lz_init(&a, rng, 0);
		st = 777; lz_init(&b, rng, 0);
		CHECK(memcmp(a.map, b.map, sizeof a.map) == 0 && a.px == b.px);
	}

	/* walking into rock uses no turn; diagonal is refused */
	memset(g.mon, 0, sizeof g.mon);
	memset(g.item, 0, sizeof g.item);
	for (x = 0; x < 4; x++) {
		int dx = x == 0 ? 1 : x == 1 ? -1 : 0, dy = x == 2 ? 1 : x == 3 ? -1 : 0;

		if (lz_tile(&g, g.px + dx, g.py + dy) == LZ_ROCK) {
			uint32_t t = g.turns;

			CHECK(lz_move(&g, dx, dy) == 0 && g.turns == t);
		}
	}
	CHECK(lz_move(&g, 1, 1) == 0);

	/* a straight corridor, hand-made through the 2-bit map */
	memset(g.map, 0, sizeof g.map);
	memset(g.seen, 0, sizeof g.seen);
	for (x = 2; x < 30; x++) {
		int idx = 5 * LZ_W + x;

		g.map[idx >> 2] = (uint8_t) ((g.map[idx >> 2] & ~(3 << ((idx & 3) * 2)))
					     | (LZ_FLOOR << ((idx & 3) * 2)));
	}
	g.px = 3; g.py = 5;
	g.state = LZ_PLAY; g.hp = g.maxhp = 12; g.blade = 0; g.gold = 0; g.tick = 0;
	g.item[0].x = 4; g.item[0].y = 5; g.item[0].kind = LZI_GOLD;
	g.item[1].x = 5; g.item[1].y = 5; g.item[1].kind = LZI_POTION;
	g.item[2].x = 6; g.item[2].y = 5; g.item[2].kind = LZI_POTION;
	g.item[3].x = 7; g.item[3].y = 5; g.item[3].kind = LZI_POTION;
	CHECK(lz_move(&g, 1, 0) == 1 && g.px == 4 && g.gold > 0 && g.ev == LZE_GOLD);
	CHECK(g.item[0].kind == 0 && g.score == g.gold);
	g.hp = 5;
	CHECK(lz_move(&g, 1, 0) == 1 && g.ev == LZE_POTION && g.evval == 6 && g.hp == 11);
	CHECK(lz_move(&g, 1, 0) == 1 && g.evval == 1 && g.hp == 12);	/* topped up */
	CHECK(lz_move(&g, 1, 0) == 1 && g.maxhp == 13 && g.hp == 13);	/* full: +1 max */

	/* a blow: a rat of 3 hp dies in one to three blows */
	g.mon[0].kind = LZM_RAT; g.mon[0].hp = 3; g.mon[0].x = 8; g.mon[0].y = 5;
	for (i = 0; g.mon[0].kind && i < 10; i++) lz_move(&g, 1, 0);
	CHECK(g.mon[0].kind == 0 && g.kills == 1 && g.px == 7 && g.hp > 0);
	CHECK(g.score >= g.gold + 5u);
	CHECK(g.ev == LZE_KILL || g.ev == LZE_BITTEN || g.ev == LZE_MISSED);

	/* a blade raises the damage */
	g.item[4].x = 8; g.item[4].y = 5; g.item[4].kind = LZI_BLADE;
	CHECK(lz_move(&g, 1, 0) == 1 && g.blade == 1 && g.ev == LZE_BLADE);

	/* a wolf next to you bites or misses; a dead player cannot move */
	g.mon[1].kind = LZM_WOLF; g.mon[1].hp = 100; g.mon[1].x = 9; g.mon[1].y = 5;
	g.hp = 1;
	for (i = 0; i < 50 && g.state == LZ_PLAY; i++) lz_act(&g);
	CHECK(g.state == LZ_DEAD && g.ev == LZE_DIED && g.evkind == LZM_WOLF && g.hp == 0);
	CHECK(lz_move(&g, -1, 0) == 0 && lz_act(&g) == 0);

	/* resting heals one point every ten turns */
	st = 5; lz_init(&g, rng, 0);
	memset(g.mon, 0, sizeof g.mon);
	g.hp = 3;
	for (i = 0; i < 25; i++) lz_act(&g);
	CHECK(g.hp == 5 && g.ev == LZE_REST);

	/* the amulet wins */
	g.item[7].x = g.px; g.item[7].y = g.py;
	g.item[7].kind = LZI_AMULET;
	/* step off and on again */
	{
		static const int d[4][2] = { {1,0}, {-1,0}, {0,1}, {0,-1} };
		int k, ok = 0;

		for (k = 0; k < 4 && !ok; k++)
			if (lz_tile(&g, g.px + d[k][0], g.py + d[k][1]) != LZ_ROCK) {
				lz_move(&g, d[k][0], d[k][1]);
				lz_move(&g, -d[k][0], -d[k][1]);
				ok = 1;
			}
		CHECK(ok && g.state == LZ_WON && g.ev == LZE_WON && g.score >= 500);
	}

	/* a ghost walks through rock; others do not */
	st = 9; lz_init(&g, rng, 0);
	memset(g.mon, 0, sizeof g.mon);
	for (y = 1; y < LZ_H - 1; y++) for (x = 1; x < LZ_W - 1; x++)
		if (lz_tile(&g, x, y) == LZ_ROCK && lz_tile(&g, x + 1, y) == LZ_ROCK
		    && lz_tile(&g, x + 2, y) == LZ_ROCK) goto found;
	goto nofind;
found:
	g.mon[0].kind = LZM_GHOST; g.mon[0].hp = 8; g.mon[0].x = (int8_t) x; g.mon[0].y = (int8_t) y;
	g.px = (int8_t) (x + 2); g.py = (int8_t) y;	/* close: it notices you */
	{
		int ox = g.mon[0].x;

		lz_act(&g);
		CHECK(g.mon[0].x == ox + 1 || g.state != LZ_PLAY);
	}
nofind:
	(void) 0;
}

int main(void)
{
	caves();
	rules();
	printf("%d checks, %d failed\n", total, fails);
	return fails != 0;
}
