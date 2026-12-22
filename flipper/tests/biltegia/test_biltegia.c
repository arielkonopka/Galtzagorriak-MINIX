/* Biltegia rules: host tests.  Every generated level is checked for
 * soundness, and the small ones are solved by a search (the generator
 * pulls backwards, so a solution must exist). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "biltegiacore.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static void blank(Bilt *g)
{
	memset(g, 0, sizeof *g);
	g->px = 1;
	g->py = 0;
	g->level = 1;
}

static void rules(void)
{
	Bilt g;

	blank(&g);
	g.t[0][3] = BG_CRATE;
	g.t[0][5] = BG_GOAL;
	g.t[1][1] = BG_WALL;
	g.crates = 1;
	bg_move(&g, BG_DOWN);			/* wall */
	CHECK(g.px == 1 && g.py == 0 && g.last == BG_E_BLOCK && g.nh == 0);
	bg_move(&g, BG_UP);			/* the edge */
	CHECK(g.py == 0 && g.last == BG_E_BLOCK);
	bg_move(&g, BG_RIGHT);
	CHECK(g.px == 2 && g.last == BG_E_STEP);
	bg_move(&g, BG_RIGHT);			/* push */
	CHECK(g.px == 3 && g.t[0][4] == BG_CRATE && g.t[0][3] == 0 && g.last == BG_E_PUSH);
	bg_move(&g, BG_RIGHT);			/* onto the spot: won */
	CHECK(g.t[0][5] == (BG_CRATE | BG_GOAL) && g.last == BG_E_HOME && g.state == BG_WON);
	bg_move(&g, BG_LEFT);			/* no move after the win */
	CHECK(g.px == 4);
	/* undo walks it back; a won game cannot undo */
	g.state = BG_PLAY;
	g.home = 0;
	bg_undo(&g);
	CHECK(g.px == 3 && g.t[0][4] == BG_CRATE && g.t[0][5] == BG_GOAL && g.last == BG_E_UNDO);
	bg_undo(&g);
	CHECK(g.px == 2 && g.t[0][3] == BG_CRATE);
	bg_undo(&g);
	CHECK(g.px == 1 && g.moves == 0 && g.pushes == 0);
}

static void blocked(void)
{
	Bilt g;

	blank(&g);
	g.t[0][2] = BG_CRATE;
	g.t[0][3] = BG_CRATE;
	g.crates = 2;
	bg_move(&g, BG_RIGHT);			/* two crates in a row */
	CHECK(g.px == 1 && g.last == BG_E_BLOCK);
	g.t[0][3] = BG_WALL;
	bg_move(&g, BG_RIGHT);			/* crate against a wall */
	CHECK(g.px == 1 && g.t[0][2] == BG_CRATE);
	g.t[0][3] = 0;
	g.t[0][2] = 0;
	g.t[0][BG_W - 1] = BG_CRATE;
	g.px = BG_W - 2;
	bg_move(&g, BG_RIGHT);			/* crate against the edge */
	CHECK(g.px == BG_W - 2);
}

static void history(void)
{
	Bilt g;
	int i;

	blank(&g);
	g.crates = 1;
	g.t[2][0] = BG_CRATE;
	g.t[3][3] = BG_GOAL;
	for (i = 0; i < 1000; i++)
		bg_move(&g, (i & 1) ? BG_LEFT : BG_RIGHT);
	CHECK(g.nh == BG_UNDO);
	for (i = 0; i < BG_UNDO; i++) bg_undo(&g);
	CHECK(g.nh == 0);
}

/* Breadth-first search over (porter, crates).  A state is the sorted crate
 * cells and the porter's cell, folded to the reachable region's smallest
 * cell.  Returns 1 solved, 0 no solution, -1 gave up. */
#define MAXC 3
static unsigned char *seen;
static int ncr;

typedef struct { uint8_t p; uint8_t c[MAXC]; } St;

static uint32_t key(const St *s)
{
	uint32_t k = s->p;
	int i;

	for (i = 0; i < ncr; i++) k = k * 128 + s->c[i];
	return k;
}

static void sortc(St *s)
{
	int i, j;

	for (i = 0; i < ncr; i++)
		for (j = i + 1; j < ncr; j++)
			if (s->c[j] < s->c[i]) { uint8_t t = s->c[i]; s->c[i] = s->c[j]; s->c[j] = t; }
}

static int solve(const Bilt *g)
{
	static const int dx[5] = { 0, 0, 0, -1, 1 }, dy[5] = { 0, -1, 1, 0, 0 };
	int x, y, head = 0, tail = 0, cap = 3000000, d, i, goals[MAXC], ng = 0;
	uint32_t total;
	St *q;

	ncr = 0;
	for (y = 0; y < BG_H; y++)
		for (x = 0; x < BG_W; x++) {
			if (g->t[y][x] & BG_GOAL) goals[ng++] = y * BG_W + x;
		}
	ncr = g->crates;
	if (ncr > MAXC) return -1;
	total = 1;
	for (i = 0; i <= ncr; i++) total *= 128;
	seen = calloc(total / 8 + 1, 1);
	q = malloc((size_t) cap * sizeof *q);
	{
		St s;
		int n = 0;

		memset(&s, 0, sizeof s);
		s.p = (uint8_t) (g->py * BG_W + g->px);
		for (y = 0; y < BG_H; y++)
			for (x = 0; x < BG_W; x++)
				if (g->t[y][x] & BG_CRATE) s.c[n++] = (uint8_t) (y * BG_W + x);
		sortc(&s);
		q[tail++] = s;
		seen[key(&s) / 8] |= (uint8_t) (1 << (key(&s) % 8));
	}
	while (head < tail) {
		St s = q[head++];
		int done = 1;

		for (i = 0; i < ncr; i++) {
			int j, hit = 0;

			for (j = 0; j < ng; j++) if (goals[j] == s.c[i]) hit = 1;
			if (!hit) done = 0;
		}
		if (done) { free(seen); free(q); return 1; }
		for (d = 1; d <= 4; d++) {
			St n = s;
			int px = s.p % BG_W + dx[d], py = s.p / BG_W + dy[d], c = -1;

			if (px < 0 || px >= BG_W || py < 0 || py >= BG_H) continue;
			if (g->t[py][px] & BG_WALL) continue;
			for (i = 0; i < ncr; i++) if (s.c[i] == py * BG_W + px) c = i;
			if (c >= 0) {
				int cx = px + dx[d], cy = py + dy[d], j;

				if (cx < 0 || cx >= BG_W || cy < 0 || cy >= BG_H) continue;
				if (g->t[cy][cx] & BG_WALL) continue;
				for (j = 0; j < ncr; j++) if (s.c[j] == cy * BG_W + cx) break;
				if (j < ncr) continue;
				n.c[c] = (uint8_t) (cy * BG_W + cx);
				sortc(&n);
			}
			n.p = (uint8_t) (py * BG_W + px);
			if (seen[key(&n) / 8] & (1 << (key(&n) % 8))) continue;
			seen[key(&n) / 8] |= (uint8_t) (1 << (key(&n) % 8));
			if (tail == cap) { free(seen); free(q); return -1; }
			q[tail++] = n;
		}
	}
	free(seen);
	free(q);
	return 0;
}

static void levels(void)
{
	Bilt g, h;
	uint32_t s;
	int n, solved = 0, gaveup = 0, c;

	for (s = 1; s <= 300; s++)
		for (n = 1; n <= 10; n++) {
			bg_init(&g, s);
			bg_level(&g, n);
			CHECK(bg_check(&g));
			CHECK(g.home < g.crates);
			CHECK(g.crates >= 1 + n / 2 || g.crates == BG_MAXCRATES || n > 6);
			bg_init(&h, s);
			bg_level(&h, n);
			CHECK(!memcmp(g.t, h.t, sizeof g.t) && g.px == h.px && g.py == h.py);
			/* restart gives the same level back */
			bg_move(&g, BG_RIGHT);
			bg_restart(&g);
			CHECK(!memcmp(g.t, h.t, sizeof g.t) && g.px == h.px);
			if (g.crates <= MAXC && s <= 100) {
				c = solve(&g);
				CHECK(c != 0);
				if (c == 1) solved++; else gaveup++;
			}
		}
	printf("levels: %d solved by search, %d too big to search\n", solved, gaveup);
	CHECK(solved >= 500);
}

int main(void)
{
	rules();
	blocked();
	history();
	levels();
	if (fails) { printf("%d FAILED\n", fails); return 1; }
	printf("biltegia: ok\n");
	return 0;
}
