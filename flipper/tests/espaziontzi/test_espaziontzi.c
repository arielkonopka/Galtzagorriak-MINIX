/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests of src/lib/espaziontzi: a robot that only walks and presses OK
 * (mx_move, mx_act, mx_code, mx_tune) repairs 3000 generated ships. */
#include <stdio.h>
#include <string.h>
#include "espaziontzicore.h"

static int fails, total;
#define CHECK(c) do { total++; if (!(c)) { fails++; \
	printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static const int DX[4] = { 0, 1, 0, -1 }, DY[4] = { -1, 0, 1, 0 };
static int wrong_events;

/* Depth first over (room, tile): a copy of the game for every branch, the
 * items and flags found are merged into the real one. */
static char seen[MX_ROOMS][MX_W][MX_W];

static void use(Espaziontzia *g)
{
	MxResult r = mx_act(g);
	int c, i;

	if (r.ev == MXE_ASKCODE && (g->s.items & MXI_NOTE))
		r = mx_code(g, g->ship.code);
	if (r.ev == MXE_TALK) {
		for (i = 0; i < MX_QUESTIONS; i++)
			mx_say(g, mx_right(g, g->s.talk));
		return;
	}
	if (r.ev == MXE_TUNE) {
		/* try every set of presses */
		for (c = 0; c < 512; c++) {
			Espaziontzia t = *g;

			for (i = 0; i < 9; i++)
				if (c & (1 << i)) mx_tune(&t, i);
			if (t.s.flags & MXS_DONE) { *g = t; return; }
		}
		wrong_events++;
	}
}

static void walk(Espaziontzia *g)
{
	int d;

	seen[g->s.room][g->s.x][g->s.y] = 1;
	for (d = 0; d < 4; d++) {
		Espaziontzia t = *g;
		MxResult r = mx_move(&t, d);

		if (r.ev == MXE_BLOCKED) {
			if (!(g->s.flags & MXS_FREE) &&
			    mx_furn_at(g, g->s.room, g->s.x + DX[d],
				       g->s.y + DY[d]) >= 0) {
				g->s.face = (uint8_t) d;
				use(g);
			}
			continue;
		}
		if (r.ev == MXE_LOCKED || r.ev == MXE_DEAD) continue;
		if (seen[t.s.room][t.s.x][t.s.y]) continue;
		{
			int room = g->s.room, x = g->s.x, y = g->s.y;

			*g = t;
			walk(g);
			g->s.room = (uint8_t) room;
			g->s.x = (uint8_t) x;
			g->s.y = (uint8_t) y;
		}
	}
}

/* In every room with a drone, from every door's tile, every other door and
 * every piece of furniture can be reached by moving and waiting without
 * being touched.  Returns the rooms with a drone that fail. */
static int drones_passable(const Espaziontzia *g0)
{
	static const int entry[4][2] = { { 3, 0 }, { 5, 3 }, { 3, 5 }, { 0, 3 } };
	static uint16_t q[6 * 6 * 10];
	static char vis[6 * 6 * 10];
	int r, e, i, d, bad = 0;

	for (r = 1; r < MX_ROOMS; r++) {
		if (!g0->ship.drone[r]) continue;
		for (e = 0; e < 4; e++) {
			int head = 0, tail = 0, ph, ok = 1;
			char tile[6][6] = { { 0 } };

			if (g0->ship.door[r][e] == MXD_WALL) continue;
			for (ph = 0; ph < 10; ph++) {
			memset(vis, 0, sizeof vis);
			memset(tile, 0, sizeof tile);
			head = tail = 0;
			q[tail++] = (uint16_t)((entry[e][0] * 6 + entry[e][1]) * 10 + ph);
			vis[q[0]] = 1;
			while (head < tail) {
				int s = q[head++], x = s / 10 / 6, y = s / 10 % 6;

				tile[x][y] = 1;
				for (d = 0; d < 5; d++) {
					Espaziontzia t = *g0;
					MxResult res_;
					int k;

					t.s.room = (uint8_t) r;
					t.s.x = (uint8_t) x; t.s.y = (uint8_t) y;
					t.s.turns = (uint16_t)(s % 10);
					t.s.flags |= MXS_DOOR1 | MXS_POWER;
					if (d < 4) {
						if (x + DX[d] < 0 || x + DX[d] > 5 ||
						    y + DY[d] < 0 || y + DY[d] > 5) continue;
						res_ = mx_move(&t, d);
						if (res_.ev != MXE_STEP) continue;
					} else if (mx_wait(&t).ev != MXE_NONE) continue;
					k = (t.s.x * 6 + t.s.y) * 10 + t.s.turns % 10;
					if (!vis[k]) { vis[k] = 1; q[tail++] = (uint16_t) k; }
				}
			}
			for (i = 0; i < 4; i++)
				if (g0->ship.door[r][i] != MXD_WALL &&
				    !tile[entry[i][0]][entry[i][1]]) ok = 0;
			for (i = 0; i < MX_FURN; i++) {
				const MxFurn *f = &g0->ship.furn[r][i];
				int near = 0;

				if (f->kind == MXF_NONE) continue;
				for (d = 0; d < 4; d++) {
					int x = f->x + DX[d], y = f->y + DY[d];

					if (x >= 0 && x < 6 && y >= 0 && y < 6 && tile[x][y])
						near = 1;
				}
				if (!near) ok = 0;
			}
			if (!ok) { bad++; ph = 10; e = 4; }
			}
		}
	}
	return bad;
}

int main(void)
{
	uint32_t seed;
	int unsolved = 0, badlayout = 0, pass, r, i, j, drives, dark = 0, maxp = 0, ndrone = 0;
	Espaziontzia g, h;

	for (seed = 1; seed <= 3000; seed++) {
		mx_init(&g, seed * 2654435761u);
		drives = 0;
		for (r = 0; r < MX_ROOMS; r++) {
			if (mx_dark(&g, r)) dark++;
			for (i = 0; i < MX_FURN; i++) {
				const MxFurn *f = &g.ship.furn[r][i];

				if (f->kind == MXF_NONE) continue;
				drives += f->kind == MXF_DRIVE;
				if (f->x == MX_DOOR || f->y == MX_DOOR) badlayout++;
				for (j = 0; j < i; j++)
					if (g.ship.furn[r][j].x == f->x &&
					    g.ship.furn[r][j].y == f->y &&
					    g.ship.furn[r][j].kind) badlayout++;
			}
		}
		if (drives != 1 || g.s.tune == 0x1FF) badlayout++;
		/* the drones are tested on their own below */
		ndrone += drones_passable(&g);
		memset(g.ship.drone, 0, sizeof g.ship.drone);
		for (pass = 0; pass < 8 && !(g.s.flags & MXS_FREE); pass++) {
			memset(seen, 0, sizeof seen);
			walk(&g);
		}
		if (!(g.s.flags & MXS_FREE)) unsolved++;
		if (pass > maxp) maxp = pass;
	}
	printf("3000 ships: %d unsolved, %d passes at most, %d dark rooms\n",
	       unsolved, maxp, dark);
	CHECK(unsolved == 0);
	CHECK(ndrone == 0);
	CHECK(badlayout == 0 && wrong_events == 0 && dark > 3000);

	/* rules one by one */
	mx_init(&g, 12345);
	CHECK(g.s.room == 0 && g.s.items == 0 && g.s.flags == 0);
	CHECK(mx_code(&g, (g.ship.code + 1) % 1000).ev == MXE_WRONG &&
	      g.s.lost == MX_PENALTY);
	CHECK(mx_tune(&g, 4).ev == MXE_NONE);
	CHECK(mx_say(&g, 0).ev == MXE_NONE);
	/* the second act: wrong words, words with no proof, then won */
	g.s.flags |= MXS_DONE;
	CHECK(mx_say(&g, (mx_right(&g, 0) + 1) % 3).ev == MXE_NOPE);
	CHECK(mx_say(&g, mx_right(&g, 0)).ev == MXE_PROOF && g.s.talk == 0);
	g.s.items |= MXI_LOGS;
	CHECK(mx_say(&g, mx_right(&g, 0)).ev == MXE_TALK && g.s.talk == 1);
	CHECK(mx_say(&g, mx_right(&g, 1)).ev == MXE_TALK);
	CHECK(mx_say(&g, mx_right(&g, 2)).ev == MXE_FREE &&
	      (g.s.flags & MXS_FREE));
	/* drones: three robots, then it is over */
	mx_init(&g, 12345);
	g.ship.drone[0] = 1;		/* row 2, at column 0 on turn 0 */
	for (i = 0; i < 2; i++) {
		MxResult m;

		g.s.turns = 0;
		g.s.x = 2; g.s.y = 3;	/* step up to where it comes */
		m = mx_move(&g, MX_N);
		CHECK(m.ev == MXE_KILLED && m.val == 2 - i && g.s.room == 0 &&
		      g.s.x == MX_DOOR);
	}
	CHECK(g.s.lost == 2 * MX_REBUILD);
	g.s.turns = 0; g.s.x = 2; g.s.y = MX_LANE;
	CHECK(mx_wait(&g).ev == MXE_LOST);
	mx_init(&g, 12345);
	/* a save loads into the same ship */
	CHECK(mx_load(&h, &g.s) == 1 && memcmp(&h.ship, &g.ship, sizeof g.ship) == 0);
	g.s.room = 99;
	CHECK(mx_load(&h, &g.s) == 0);

	printf("%d checks, %d failed\n", total, fails);
	return fails != 0;
}
