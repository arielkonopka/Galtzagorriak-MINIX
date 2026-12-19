/* SPDX-License-Identifier: GPL-3.0-or-later
 * biltegiacore - rules and level generator of Biltegia; see the header. */
#include <string.h>
#include "biltegiacore.h"

static uint32_t rnd(Bilt *g)
{
	uint32_t x = g->rs;

	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	g->rs = x;
	return x;
}

static const int8_t DX[5] = { 0, 0, 0, -1, 1 };
static const int8_t DY[5] = { 0, -1, 1, 0, 0 };

static int floorat(const Bilt *g, int x, int y)
{
	return x >= 0 && x < BG_W && y >= 0 && y < BG_H &&
	       !(g->t[y][x] & BG_WALL);
}

/* The cells the player can walk to (crates in the way), marked in r. */
static void reach(const Bilt *g, uint8_t r[BG_H][BG_W])
{
	uint8_t q[BG_W * BG_H];
	int h = 0, n = 0, d, x, y;

	memset(r, 0, BG_W * BG_H);
	r[g->py][g->px] = 1;
	q[n++] = (uint8_t) (g->py * BG_W + g->px);
	while (h < n) {
		x = q[h] % BG_W;
		y = q[h++] / BG_W;
		for (d = 1; d <= 4; d++) {
			int nx = x + DX[d], ny = y + DY[d];

			if (floorat(g, nx, ny) && !(g->t[ny][nx] & BG_CRATE) &&
			    !r[ny][nx]) {
				r[ny][nx] = 1;
				q[n++] = (uint8_t) (ny * BG_W + nx);
			}
		}
	}
}

static int floorcount(const Bilt *g)
{
	int x, y, n = 0;

	for (y = 0; y < BG_H; y++)
		for (x = 0; x < BG_W; x++)
			if (!(g->t[y][x] & BG_WALL)) n++;
	return n;
}

/* Is the floor in one piece, seen from (px, py)?  Crates do not count. */
static int connected(const Bilt *g)
{
	Bilt c = *g;
	uint8_t r[BG_H][BG_W];
	int x, y, n = 0;

	for (y = 0; y < BG_H; y++)
		for (x = 0; x < BG_W; x++)
			c.t[y][x] &= (uint8_t) ~BG_CRATE;
	reach(&c, r);
	for (y = 0; y < BG_H; y++)
		for (x = 0; x < BG_W; x++)
			n += r[y][x];
	return n == floorcount(g);
}

int bg_check(const Bilt *g)
{
	int x, y, c = 0, s = 0;

	for (y = 0; y < BG_H; y++)
		for (x = 0; x < BG_W; x++) {
			uint8_t t = g->t[y][x];

			if ((t & BG_WALL) && (t & (BG_CRATE | BG_GOAL))) return 0;
			if (t & BG_CRATE) c++;
			if (t & BG_GOAL) s++;
		}
	if (c != s || c != g->crates || c < 1) return 0;
	if (!floorat(g, g->px, g->py) || (g->t[g->py][g->px] & BG_CRATE))
		return 0;
	return connected(g);
}

static int count_home(const Bilt *g)
{
	int x, y, n = 0;

	for (y = 0; y < BG_H; y++)
		for (x = 0; x < BG_W; x++)
			if ((g->t[y][x] & (BG_CRATE | BG_GOAL)) ==
			    (BG_CRATE | BG_GOAL)) n++;
	return n;
}

/* One try at a level: walls, spots with crates on them, then pulls. */
static int try_level(Bilt *g, int n)
{
	uint8_t r[BG_H][BG_W];
	int i, k, tries, pulls, want, walls, x, y, d, cx, cy, qx, qy, ok;
	int cxs[BG_MAXCRATES], cys[BG_MAXCRATES];

	memset(g->t, 0, sizeof g->t);
	walls = 6 + (n < 12 ? n : 12) * 2;
	for (i = 0; i < walls; i++) {
		x = (int) (rnd(g) % BG_W);
		y = (int) (rnd(g) % BG_H);
		g->t[y][x] = BG_WALL;
		/* now and then a bar of two */
		if (rnd(g) & 1) {
			d = 1 + (int) (rnd(g) & 3);
			if (floorat(g, x + DX[d], y + DY[d]))
				g->t[y + DY[d]][x + DX[d]] = BG_WALL;
		}
	}
	/* keep one piece: the biggest one around a random start, the rest
	 * becomes wall */
	for (tries = 0; tries < 40; tries++) {
		x = (int) (rnd(g) % BG_W);
		y = (int) (rnd(g) % BG_H);
		if (floorat(g, x, y)) break;
	}
	if (tries == 40) return 0;
	g->px = (uint8_t) x;
	g->py = (uint8_t) y;
	reach(g, r);
	for (y = 0; y < BG_H; y++)
		for (x = 0; x < BG_W; x++)
			if (!r[y][x]) g->t[y][x] = BG_WALL;
	if (floorcount(g) < 36) return 0;

	k = 1 + n / 2;
	if (k > 4) k = 4 + (n - 7) / 4;
	if (k > BG_MAXCRATES) k = BG_MAXCRATES;
	g->crates = (uint8_t) k;
	for (i = 0; i < k; i++) {
		for (tries = 0; tries < 200; tries++) {
			x = (int) (rnd(g) % BG_W);
			y = (int) (rnd(g) % BG_H);
			if (floorat(g, x, y) && !(g->t[y][x] & BG_CRATE)) break;
		}
		if (tries == 200) return 0;
		g->t[y][x] |= BG_GOAL | BG_CRATE;
		cxs[i] = x;
		cys[i] = y;
	}
	/* the porter: any free floor cell */
	for (tries = 0; tries < 200; tries++) {
		x = (int) (rnd(g) % BG_W);
		y = (int) (rnd(g) % BG_H);
		if (floorat(g, x, y) && !(g->t[y][x] & BG_CRATE)) break;
	}
	if (tries == 200) return 0;
	g->px = (uint8_t) x;
	g->py = (uint8_t) y;
	if (!connected(g)) return 0;

	/* Pull backwards: standing on q with a crate at q+e, step to q-e and
	 * drag the crate onto q.  A forward push undoes it. */
	want = 12 + 8 * (n < 20 ? n : 20);
	pulls = 0;
	for (tries = 0; tries < want * 12 && pulls < want; tries++) {
		i = (int) (rnd(g) % (uint32_t) k);
		d = 1 + (int) (rnd(g) & 3);
		cx = cxs[i];
		cy = cys[i];
		qx = cx - DX[d];
		qy = cy - DY[d];
		if (!floorat(g, qx, qy) || (g->t[qy][qx] & BG_CRATE)) continue;
		if (!floorat(g, qx - DX[d], qy - DY[d]) ||
		    (g->t[qy - DY[d]][qx - DX[d]] & BG_CRATE)) continue;
		reach(g, r);
		if (!r[qy][qx]) continue;
		g->t[cy][cx] &= (uint8_t) ~BG_CRATE;
		g->t[qy][qx] |= BG_CRATE;
		cxs[i] = qx;
		cys[i] = qy;
		g->px = (uint8_t) (qx - DX[d]);
		g->py = (uint8_t) (qy - DY[d]);
		pulls++;
	}
	/* a worthwhile puzzle: at least half of the crates off their spots
	 * (one, from level 1) and enough pulls to have moved them */
	ok = k - count_home(g);
	if (ok < (k + 1) / 2 || pulls < want / 2) return 0;
	return bg_check(g);
}

void bg_level(Bilt *g, int n)
{
	uint32_t base = g->base;
	int i;

	if (n < 1) n = 1;
	if (n > 255) n = 255;
	g->level = (uint8_t) n;
	g->rs = base * 2654435761u + (uint32_t) n * 40503u + 12345u;
	if (g->rs == 0) g->rs = 0x2468ACEu;
	for (i = 0; i < 200; i++)
		if (try_level(g, n)) break;
	if (i == 200) {		/* cannot happen in practice: a plain level */
		memset(g->t, 0, sizeof g->t);
		g->t[3][2] = BG_GOAL;
		g->t[3][4] = BG_CRATE;
		g->px = 6;
		g->py = 3;
		g->crates = 1;
	}
	g->nh = 0;
	g->state = BG_PLAY;
	g->last = BG_E_NONE;
	g->moves = 0;
	g->pushes = 0;
	g->home = (uint8_t) count_home(g);
	/* keep the start of the level for restart: the generator state is
	 * rebuilt from base and n, so there is nothing more to store */
}

void bg_init(Bilt *g, uint32_t seed)
{
	memset(g, 0, sizeof *g);
	g->base = seed;
	bg_level(g, 1);
}

void bg_next(Bilt *g)
{
	bg_level(g, g->level + 1);
}

void bg_restart(Bilt *g)
{
	bg_level(g, g->level);
	g->last = BG_E_RESTART;
}

void bg_move(Bilt *g, int dir)
{
	int x, y, nx, ny, push = 0;

	if (g->state != BG_PLAY || dir < 1 || dir > 4) return;
	x = g->px + DX[dir];
	y = g->py + DY[dir];
	g->last = BG_E_BLOCK;
	if (!floorat(g, x, y)) return;
	if (g->t[y][x] & BG_CRATE) {
		nx = x + DX[dir];
		ny = y + DY[dir];
		if (!floorat(g, nx, ny) || (g->t[ny][nx] & BG_CRATE)) return;
		g->t[y][x] &= (uint8_t) ~BG_CRATE;
		g->t[ny][nx] |= BG_CRATE;
		push = 1;
		g->pushes++;
	}
	g->px = (uint8_t) x;
	g->py = (uint8_t) y;
	if (g->nh == BG_UNDO) {
		memmove(g->hist, g->hist + 1, BG_UNDO - 1);
		g->nh--;
	}
	g->hist[g->nh++] = (uint8_t) (dir | (push ? 8 : 0));
	g->moves++;
	g->last = push ? BG_E_PUSH : BG_E_STEP;
	if (push) {
		int h = count_home(g);

		if (h > g->home) g->last = BG_E_HOME;
		g->home = (uint8_t) h;
		if (h == g->crates) g->state = BG_WON;
	}
}

void bg_undo(Bilt *g)
{
	int e, dir, x, y, bx, by;

	if (g->state != BG_PLAY) return;
	if (g->nh == 0) {
		bg_restart(g);
		return;
	}
	e = g->hist[--g->nh];
	dir = e & 7;
	x = g->px;
	y = g->py;
	if (e & 8) {		/* the crate is in front of us: bring it back */
		bx = x + DX[dir];
		by = y + DY[dir];
		g->t[by][bx] &= (uint8_t) ~BG_CRATE;
		g->t[y][x] |= BG_CRATE;
		g->pushes--;
	}
	g->px = (uint8_t) (x - DX[dir]);
	g->py = (uint8_t) (y - DY[dir]);
	g->moves--;
	g->home = (uint8_t) count_home(g);
	g->last = BG_E_UNDO;
}
