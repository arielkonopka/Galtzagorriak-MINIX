/* Meatzari rules: host tests. */
#include <stdio.h>
#include <string.h>
#include "meatzaricore.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static void blank(Meatz *g)
{
	int x, y;

	memset(g, 0, sizeof *g);
	for (y = 0; y < MZ_H; y++)
		for (x = 0; x < MZ_W; x++)
			g->tile[y][x] = (x == 0 || y == 0 || x == MZ_W - 1 || y == MZ_H - 1) ? MZ_WALL : MZ_EMPTY;
	g->px = 5;
	g->py = 5;
	g->level = 1;
}

static void levels(void)
{
	Meatz g, h;
	uint32_t s;
	int n, x, y, ng, ne, nk;

	for (s = 1; s <= 300; s++)
		for (n = 1; n <= 7; n++) {
			mz_init(&g, s);
			mz_level(&g, n);
			CHECK(mz_check(&g));
			ng = ne = nk = 0;
			for (y = 0; y < MZ_H; y++)
				for (x = 0; x < MZ_W; x++) {
					if (g.tile[y][x] == MZ_GEM) ng++;
					if (g.tile[y][x] == MZ_EXIT) ne++;
					if (g.tile[y][x] == MZ_KEY) nk++;
				}
			CHECK(ng == g.gems && ng >= 6);
			CHECK(ne == 1);
			CHECK(nk == (n >= 2));
			CHECK(g.tile[g.py][g.px] == MZ_EMPTY);
			/* the same seed gives the same level */
			mz_init(&h, s);
			mz_level(&h, n);
			CHECK(!memcmp(g.tile, h.tile, sizeof g.tile));
			if (n >= 3)
				CHECK(g.tele[0][0] && g.tele[1][0]);
		}
}

static void moves(void)
{
	Meatz g;

	blank(&g);
	g.tile[5][6] = MZ_EARTH;
	mz_turn(&g, MZ_RIGHT);
	CHECK(g.px == 6 && g.last == MZ_E_DUG && g.tile[5][6] == MZ_EMPTY);
	g.tile[5][7] = MZ_GEM;
	g.gems = 1;
	mz_turn(&g, MZ_RIGHT);
	CHECK(g.gems == 0 && g.score == 10);
	g.tile[5][8] = MZ_EXIT;
	mz_turn(&g, MZ_RIGHT);
	CHECK(g.state == MZ_WON);
	mz_turn(&g, MZ_LEFT);
	CHECK(g.px == 8);

	blank(&g);
	g.tile[5][6] = MZ_DOOR;
	mz_turn(&g, MZ_RIGHT);
	CHECK(g.px == 5 && g.last == MZ_E_LOCKED);
	g.tile[5][4] = MZ_KEY;
	mz_turn(&g, MZ_LEFT);
	CHECK(g.keys == 1);
	mz_turn(&g, MZ_RIGHT);
	mz_turn(&g, MZ_RIGHT);
	CHECK(g.px == 6 && g.keys == 0);

	blank(&g);
	g.gems = 2;
	g.tile[5][6] = MZ_EXIT;
	mz_turn(&g, MZ_RIGHT);
	CHECK(g.state == MZ_PLAY && g.last == MZ_E_GEMS);

	blank(&g);
	g.tile[5][6] = MZ_TELE;
	g.tile[10][20] = MZ_TELE;
	g.tele[0][0] = 6; g.tele[0][1] = 5;
	g.tele[1][0] = 20; g.tele[1][1] = 10;
	mz_turn(&g, MZ_RIGHT);
	CHECK(g.px == 20 && g.py == 10 && g.last == MZ_E_TELE);
}

static void rocks(void)
{
	Meatz g;
	int i;

	/* a rock is pushed sideways but not up or down, not into a rock */
	blank(&g);
	g.tile[5][6] = MZ_ROCK;
	g.tile[6][6] = MZ_WALL; g.tile[6][7] = MZ_WALL;
	mz_turn(&g, MZ_RIGHT);
	CHECK(g.px == 6 && g.tile[5][7] == MZ_ROCK && g.last == MZ_E_PUSH);
	g.tile[5][8] = MZ_ROCK;
	mz_turn(&g, MZ_RIGHT);
	CHECK(g.px == 6);

	/* a rock falls and stops at the floor */
	blank(&g);
	g.tile[3][10] = MZ_ROCK;
	for (i = 0; i < 20; i++)
		mz_turn(&g, 0);
	CHECK(g.tile[MZ_H - 2][10] == MZ_ROCK);
	CHECK(g.state == MZ_PLAY);

	/* a falling rock kills; a resting one does not */
	blank(&g);
	g.tile[3][5] = MZ_ROCK;
	g.tile[4][5] = MZ_EMPTY;
	mz_turn(&g, 0);
	CHECK(g.tile[4][5] == MZ_FALL);
	mz_turn(&g, 0);
	CHECK(g.state == MZ_DEAD && g.last == MZ_E_CRUSH);

	blank(&g);
	g.tile[4][5] = MZ_ROCK;		/* sits right on the miner */
	mz_turn(&g, 0);
	CHECK(g.state == MZ_PLAY);

	/* a rock rolls off a rock */
	blank(&g);
	g.tile[8][10] = MZ_ROCK;
	g.tile[9][10] = MZ_WALL;
	g.tile[7][10] = MZ_ROCK;
	mz_turn(&g, 0);
	CHECK(g.tile[8][9] == MZ_FALL || g.tile[8][11] == MZ_FALL);

	/* a rock kills a mole and leaves a gem */
	blank(&g);
	g.tile[3][10] = MZ_ROCK;
	g.mole[0].x = 10; g.mole[0].y = 4; g.mole[0].alive = 1; g.mole[0].dir = 1;
	mz_turn(&g, 0);
	CHECK(!g.mole[0].alive && g.tile[4][10] == MZ_GEM && g.gems == 1);
}

static void mole(void)
{
	Meatz g;
	int i;

	blank(&g);
	for (i = 4; i < 12; i++)
		g.tile[4][i] = g.tile[6][i] = MZ_WALL;
	g.mole[0].x = 8; g.mole[0].y = 5; g.mole[0].alive = 1; g.mole[0].dir = MZ_LEFT;
	for (i = 0; i < 10 && g.state == MZ_PLAY; i++)
		mz_turn(&g, 0);
	CHECK(g.state == MZ_DEAD && g.last == MZ_E_MOLE);

	/* a mole stays in the tunnels */
	blank(&g);
	g.px = 20; g.py = 15;
	memset(g.tile[1] + 1, MZ_EARTH, MZ_W - 2);
	memset(g.tile[2] + 1, MZ_EARTH, MZ_W - 2);
	g.tile[1][5] = MZ_EMPTY;
	g.mole[0].x = 5; g.mole[0].y = 1; g.mole[0].alive = 1; g.mole[0].dir = 3;
	for (i = 0; i < 50; i++)
		mz_turn(&g, 0);
	CHECK(g.mole[0].x == 5 && g.mole[0].y == 1);
}

static void play(void)
{
	Meatz g;
	int i;
	uint32_t s = 7;

	/* random walking never breaks an invariant */
	for (s = 1; s < 60; s++) {
		mz_init(&g, s);
		mz_level(&g, 1 + s % 7);
		for (i = 0; i < 3000 && g.state == MZ_PLAY; i++) {
			mz_turn(&g, (int)((i * 2654435761u + s) >> 13) % 5);
			CHECK(g.px > 0 && g.px < MZ_W - 1 && g.py > 0 && g.py < MZ_H - 1);
			CHECK(g.tile[g.py][g.px] != MZ_WALL);
		}
		mz_restart(&g);
		CHECK(g.state == MZ_PLAY && mz_check(&g));
	}
}

int main(void)
{
	levels();
	moves();
	rocks();
	mole();
	play();
	if (fails) {
		printf("%d failed\n", fails);
		return 1;
	}
	printf("meatzari: all tests passed\n");
	return 0;
}
