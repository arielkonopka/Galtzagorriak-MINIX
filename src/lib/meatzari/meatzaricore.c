/* SPDX-License-Identifier: GPL-3.0-or-later
 * meatzaricore - see meatzaricore.h. */
#include <string.h>
#include "meatzaricore.h"

static uint16_t rnd(Meatz *g, uint16_t n)
{
	uint32_t x = g->rs;

	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	g->rs = x;
	return (uint16_t)((x >> 8) % n);
}

static int mole_at(const Meatz *g, int x, int y)
{
	int i;

	for (i = 0; i < MZ_MOLES; i++)
		if (g->mole[i].alive && g->mole[i].x == x && g->mole[i].y == y)
			return i + 1;
	return 0;
}

/* A random earth cell outside the start corner. */
static int place(Meatz *g, uint8_t t)
{
	int i, x, y;

	for (i = 0; i < 300; i++) {
		x = 1 + rnd(g, MZ_W - 2);
		y = 1 + rnd(g, MZ_H - 2);
		if (g->tile[y][x] == MZ_EARTH && (x > 3 || y > 3)) {
			g->tile[y][x] = t;
			return (y << 8) | x;
		}
	}
	return -1;
}

int mz_check(const Meatz *g)
{
	uint8_t seen[MZ_H][MZ_W / 8];
	int x, y, ch = 1, t, k;

	memset(seen, 0, sizeof seen);
	seen[g->py][g->px >> 3] |= 1 << (g->px & 7);
	while (ch) {
		ch = 0;
		for (y = 1; y < MZ_H - 1; y++)
			for (x = 1; x < MZ_W - 1; x++) {
				if (seen[y][x >> 3] & (1 << (x & 7)))
					continue;
				if (g->tile[y][x] == MZ_WALL)
					continue;
				t = 0;
				if (seen[y - 1][x >> 3] & (1 << (x & 7)))
					t = 1;
				else if (seen[y + 1][x >> 3] & (1 << (x & 7)))
					t = 1;
				else if (seen[y][(x - 1) >> 3] & (1 << ((x - 1) & 7)))
					t = 1;
				else if (seen[y][(x + 1) >> 3] & (1 << ((x + 1) & 7)))
					t = 1;
				else if (g->tile[y][x] == MZ_TELE) {
					for (k = 0; k < 2; k++) {
						int ox = g->tele[1 - k][0], oy = g->tele[1 - k][1];

						if (g->tele[k][0] == x && g->tele[k][1] == y &&
						    ox && (seen[oy][ox >> 3] & (1 << (ox & 7))))
							t = 1;
					}
				}
				if (t) {
					seen[y][x >> 3] |= 1 << (x & 7);
					ch = 1;
				}
			}
	}
	for (y = 1; y < MZ_H - 1; y++)
		for (x = 1; x < MZ_W - 1; x++) {
			t = g->tile[y][x];
			if ((t == MZ_GEM || t == MZ_KEY || t == MZ_EXIT) &&
			    !(seen[y][x >> 3] & (1 << (x & 7))))
				return 0;
		}
	return 1;
}

static void build(Meatz *g, int n)
{
	int i, j, x, y, len, ng, nm, v;

	memset(g->tile, MZ_EARTH, sizeof g->tile);
	for (x = 0; x < MZ_W; x++)
		g->tile[0][x] = g->tile[MZ_H - 1][x] = MZ_WALL;
	for (y = 0; y < MZ_H; y++)
		g->tile[y][0] = g->tile[y][MZ_W - 1] = MZ_WALL;
	memset(g->mole, 0, sizeof g->mole);
	memset(g->tele, 0, sizeof g->tele);
	g->keys = 0;
	g->state = MZ_PLAY;
	g->moves = 0;
	g->last = MZ_E_NONE;
	g->px = 1;
	g->py = 1;

	/* wall bars */
	j = 3 + n / 2;
	if (j > 8)
		j = 8;
	for (i = 0; i < j; i++) {
		len = 3 + rnd(g, 4);
		x = 2 + rnd(g, MZ_W - 4);
		y = 2 + rnd(g, MZ_H - 4);
		v = rnd(g, 2);
		for (; len > 0 && x < MZ_W - 1 && y < MZ_H - 1; len--) {
			if (x > 3 || y > 3)
				g->tile[y][x] = MZ_WALL;
			if (v)
				y++;
			else
				x++;
		}
	}
	/* rocks */
	v = 10 + (n > 10 ? 10 : n);
	for (y = 1; y < MZ_H - 1; y++)
		for (x = 1; x < MZ_W - 1; x++)
			if (g->tile[y][x] == MZ_EARTH && rnd(g, 100) < v)
				g->tile[y][x] = MZ_ROCK;
	/* the start corner */
	for (y = 1; y <= 3; y++)
		for (x = 1; x <= 3; x++)
			g->tile[y][x] = (x + y < 5) ? MZ_EMPTY : MZ_EARTH;
	/* a vault with a door and a key */
	if (n >= 2) {
		x = 4 + rnd(g, MZ_W - 12);
		y = 4 + rnd(g, MZ_H - 9);
		for (j = 0; j < 4; j++)
			for (i = 0; i < 6; i++)
				g->tile[y + j][x + i] =
				    (i == 0 || i == 5 || j == 0 || j == 3) ?
				    MZ_WALL : MZ_EMPTY;
		g->tile[y][x + 1 + rnd(g, 4)] = MZ_DOOR;
		g->tile[y + 1][x + 1] = g->tile[y + 1][x + 2] =
		    g->tile[y + 2][x + 3] = MZ_GEM;
		place(g, MZ_KEY);
	}
	ng = 6 + 2 * n;
	if (ng > 24)
		ng = 24;
	for (i = 0; i < ng; i++)
		place(g, MZ_GEM);
	if (n >= 3) {
		for (i = 0; i < 2; i++) {
			j = place(g, MZ_TELE);
			if (j < 0)
				break;
			g->tele[i][0] = j & 255;
			g->tele[i][1] = j >> 8;
		}
		if (i < 2)
			memset(g->tele, 0, sizeof g->tele);
	}
	/* moles, each in a short tunnel */
	nm = n < 2 ? 0 : 1 + (n - 2) / 2;
	if (nm > MZ_MOLES)
		nm = MZ_MOLES;
	for (i = 0; i < nm; i++) {
		j = place(g, MZ_EMPTY);
		if (j < 0)
			break;
		x = j & 255;
		y = j >> 8;
		g->mole[i].x = x;
		g->mole[i].y = y;
		g->mole[i].dir = 1 + rnd(g, 4);
		g->mole[i].alive = 1;
		v = rnd(g, 2);
		for (len = 0; len < 4; len++) {
			if (v)
				y++;
			else
				x++;
			if (x >= MZ_W - 1 || y >= MZ_H - 1 ||
			    g->tile[y][x] != MZ_EARTH)
				break;
			g->tile[y][x] = MZ_EMPTY;
		}
	}
	/* the exit, far from the start */
	for (i = 0; i < 300; i++) {
		x = 1 + rnd(g, MZ_W - 2);
		y = 1 + rnd(g, MZ_H - 2);
		if (g->tile[y][x] == MZ_EARTH && x + y >= 22) {
			g->tile[y][x] = MZ_EXIT;
			break;
		}
	}
	if (i == 300)
		g->tile[MZ_H - 2][MZ_W - 2] = MZ_EXIT;
	g->gems = 0;
	for (y = 1; y < MZ_H - 1; y++)
		for (x = 1; x < MZ_W - 1; x++)
			if (g->tile[y][x] == MZ_GEM)
				g->gems++;
}

void mz_level(Meatz *g, int n)
{
	int tries;

	g->level = n;
	for (tries = 0; tries < 50; tries++) {
		g->seed = g->base * 2654435761u + n * 40503u + tries * 7919u + 1;
		g->rs = g->seed ? g->seed : 1;
		build(g, n);
		if (mz_check(g))
			return;
	}
}

void mz_init(Meatz *g, uint32_t seed)
{
	memset(g, 0, sizeof *g);
	g->base = seed;
	mz_level(g, 1);
}

void mz_next(Meatz *g)
{
	mz_level(g, g->level + 1);
}

void mz_restart(Meatz *g)
{
	uint32_t sc = g->score;
	int n = g->level;
	uint32_t s = g->seed;

	g->rs = s ? s : 1;
	build(g, n);
	g->score = sc;
}

uint32_t mz_seed(const Meatz *g)
{
	return g->seed;
}

/* Rocks fall, bottom row first. */
static void physics(Meatz *g)
{
	int x, y, m, nx;
	uint8_t t, b;

	for (y = MZ_H - 2; y >= 1; y--)
		for (x = 1; x < MZ_W - 1; x++) {
			t = g->tile[y][x];
			if (t != MZ_ROCK && t != MZ_FALL)
				continue;
			b = g->tile[y + 1][x];
			if (b == MZ_EMPTY) {
				if (g->px == x && g->py == y + 1) {
					if (t == MZ_FALL) {
						g->state = MZ_DEAD;
						g->last = MZ_E_CRUSH;
					}
					g->tile[y][x] = MZ_ROCK;
					continue;
				}
				m = mole_at(g, x, y + 1);
				g->tile[y][x] = MZ_EMPTY;
				if (m) {
					g->mole[m - 1].alive = 0;
					g->tile[y + 1][x] = MZ_GEM;
					g->gems++;
					g->last = MZ_E_MOLEKILL;
				} else
					g->tile[y + 1][x] = MZ_FALL;
				continue;
			}
			if (b == MZ_ROCK || b == MZ_FALL) {
				for (nx = x - 1; nx <= x + 1; nx += 2) {
					if (g->tile[y][nx] == MZ_EMPTY &&
					    g->tile[y + 1][nx] == MZ_EMPTY &&
					    !(g->px == nx && g->py <= y + 1 && g->py >= y) &&
					    !mole_at(g, nx, y) && !mole_at(g, nx, y + 1)) {
						g->tile[y][x] = MZ_EMPTY;
						g->tile[y + 1][nx] = MZ_FALL;
						break;
					}
				}
				if (nx <= x + 1)
					continue;
			}
			g->tile[y][x] = MZ_ROCK;
		}
}

static const int8_t dx[5] = { 0, 0, 0, -1, 1 };
static const int8_t dy[5] = { 0, -1, 1, 0, 0 };

static void moles(Meatz *g)
{
	int i, k, d, x, y;
	for (i = 0; i < MZ_MOLES; i++) {
		MzMole *m = &g->mole[i];

		if (!m->alive)
			continue;
		/* wall follower: try right of heading, ahead, left, back */
		for (k = 0; k < 4; k++) {
			static const uint8_t right[5] = { 0, 4, 3, 1, 2 };
			static const uint8_t left[5] = { 0, 3, 4, 2, 1 };
			static const uint8_t back[5] = { 0, 2, 1, 4, 3 };

			d = k == 0 ? right[m->dir] : k == 1 ? m->dir :
			    k == 2 ? left[m->dir] : back[m->dir];
			x = m->x + dx[d];
			y = m->y + dy[d];
			if (x == g->px && y == g->py) {
				g->state = MZ_DEAD;
				g->last = MZ_E_MOLE;
				return;
			}
			if (g->tile[y][x] == MZ_EMPTY && !mole_at(g, x, y)) {
				m->x = x;
				m->y = y;
				m->dir = d;
				break;
			}
		}
	}
}

void mz_turn(Meatz *g, int dir)
{
	int x, y, bx;
	uint8_t t;

	if (g->state != MZ_PLAY)
		return;
	g->last = MZ_E_NONE;
	if (dir >= MZ_UP && dir <= MZ_RIGHT) {
		x = g->px + dx[dir];
		y = g->py + dy[dir];
		t = g->tile[y][x];
		if (mole_at(g, x, y)) {
			g->state = MZ_DEAD;
			g->last = MZ_E_MOLE;
			return;
		}
		switch (t) {
		case MZ_EARTH:
			g->tile[y][x] = MZ_EMPTY;
			g->px = x;
			g->py = y;
			g->last = MZ_E_DUG;
			break;
		case MZ_EMPTY:
			g->px = x;
			g->py = y;
			break;
		case MZ_GEM:
			g->tile[y][x] = MZ_EMPTY;
			g->px = x;
			g->py = y;
			g->gems--;
			g->score += 10;
			g->last = MZ_E_GEM;
			break;
		case MZ_KEY:
			g->tile[y][x] = MZ_EMPTY;
			g->px = x;
			g->py = y;
			g->keys++;
			g->last = MZ_E_KEY;
			break;
		case MZ_DOOR:
			if (g->keys) {
				g->keys--;
				g->tile[y][x] = MZ_EMPTY;
				g->px = x;
				g->py = y;
				g->score += 5;
				g->last = MZ_E_DOOR;
			} else
				g->last = MZ_E_LOCKED;
			break;
		case MZ_ROCK:
			bx = x + dx[dir];
			if ((dir == MZ_LEFT || dir == MZ_RIGHT) &&
			    g->tile[y][bx] == MZ_EMPTY && !mole_at(g, bx, y)) {
				g->tile[y][bx] = MZ_ROCK;
				g->tile[y][x] = MZ_EMPTY;
				g->px = x;
				g->py = y;
				g->last = MZ_E_PUSH;
			}
			break;
		case MZ_EXIT:
			if (g->gems == 0) {
				g->px = x;
				g->py = y;
				g->score += 50;
				g->state = MZ_WON;
				return;
			}
			g->last = MZ_E_GEMS;
			break;
		case MZ_TELE:
			g->px = x;
			g->py = y;
			if (g->tele[0][0] == x && g->tele[0][1] == y) {
				g->px = g->tele[1][0];
				g->py = g->tele[1][1];
			} else if (g->tele[1][0] == x && g->tele[1][1] == y) {
				g->px = g->tele[0][0];
				g->py = g->tele[0][1];
			}
			g->last = MZ_E_TELE;
			break;
		default:
			break;
		}
	}
	g->moves++;
	physics(g);
	if (g->state == MZ_PLAY && (g->moves & 1))
		moles(g);
}
