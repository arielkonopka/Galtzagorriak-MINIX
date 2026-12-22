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
			if (mx_furn_at(g, g->s.room, g->s.x + DX[d],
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

int main(void)
{
	uint32_t seed;
	int unsolved = 0, badlayout = 0, pass, r, i, j, drives, dark = 0, maxp = 0;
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
		for (pass = 0; pass < 6 && !(g.s.flags & MXS_DONE); pass++) {
			memset(seen, 0, sizeof seen);
			walk(&g);
		}
		if (!(g.s.flags & MXS_DONE)) unsolved++;
		if (pass > maxp) maxp = pass;
	}
	printf("3000 ships: %d unsolved, %d passes at most, %d dark rooms\n",
	       unsolved, maxp, dark);
	CHECK(unsolved == 0);
	CHECK(badlayout == 0 && wrong_events == 0 && dark > 3000);

	/* rules one by one */
	mx_init(&g, 12345);
	CHECK(g.s.room == 0 && g.s.items == 0 && g.s.flags == 0);
	CHECK(mx_code(&g, (g.ship.code + 1) % 1000).ev == MXE_WRONG &&
	      g.s.lost == MX_PENALTY);
	CHECK(mx_tune(&g, 4).ev == MXE_NONE);
	/* a save loads into the same ship */
	CHECK(mx_load(&h, &g.s) == 1 && memcmp(&h.ship, &g.ship, sizeof g.ship) == 0);
	g.s.room = 99;
	CHECK(mx_load(&h, &g.s) == 0);

	printf("%d checks, %d failed\n", total, fails);
	return fails != 0;
}
