/* SPDX-License-Identifier: GPL-3.0-or-later
 * pongcore - the arcade game of 1972, by the counters of its board (pongcore.h).
 */
#include <string.h>
#include "pongcore.h"

#define SCORE_LINES	3808		/* 1.1 x 220 K x 1 uF */
#define SERVE_LINES	26844		/* 1.1 x 330 K x 4.7 uF */
#define SERVED		181		/* 6 counts right of the net */

/* A 7448 drives the segments; the 6 has no bar on top and the 9 none below. */
int pong_digit(int d, int row)
{
	static const uint32_t rows[10] = { 0xF999999FUL, 0x11111111UL, 0xF11F888FUL, 0xF11F111FUL, 0x999F1111UL,
		0xF88F111FUL, 0x888F999FUL, 0xF1111111UL, 0xF99F999FUL, 0xF99F1111UL };

	return (int) (rows[d] >> 4 * (7 - row) & 15);
}

void pong_on(Pong *g)
{
	memset(g, 0, sizeof *g);
	g->x = 100;
	g->vc = 100;
	g->dir = 1;
	g->attract = 1;
	g->p[0] = g->p[1] = PONG_PADDLE;
}

void pong_coin(Pong *g)
{
	g->score[0] = g->score[1] = g->hits = g->attract = 0;
	g->serve = 1;
	g->wait = SERVE_LINES;
}

/* The ball's vertical counter begins again at 7 to 13, not at 10: so many lines it is
 * early or late in the next field. */
static int load(const Pong *g)
{
	int n = g->lat ^ (g->flip ? 7 : 0);

	return n < 4 ? n + 7 : n + 6;
}

/* It has left the picture at a side. */
static int miss(Pong *g)
{
	int got = PONG_POINT;

	if (g->attract) {
		if (!g->sc) {
			g->dir = (int8_t) -g->dir;
			g->sc = SCORE_LINES;
		}
		return 0;
	}
	g->hits = 0;
	g->sc = SCORE_LINES;
	if (++g->score[g->dir < 0] >= PONG_WINS) {
		g->attract = 1;
		g->lat = 0;
		g->dir = (int8_t) -g->dir;
		got |= PONG_OVER;
	}
	g->serve = 1;
	g->wait = SERVE_LINES;
	return got;
}

int pong_field(Pong *g, int left, int right)
{
	int v, i, seg, there, got = 0, bounce = 0, slip = g->hits < 4 ? 2 : g->hits < 12 ? 3 : 4;
	int knob[2];

	knob[0] = left; knob[1] = right;
	for (v = 0; v < PONG_LINES; v++) {
		if (v == PONG_TOP) {			/* the edges: is it there when the picture begins? */
			bounce = g->vc >= 252;
			g->flip ^= (uint8_t) bounce;
			g->bsnd = bounce && !g->serve && !g->attract;
			if (g->bsnd) got |= PONG_EDGE;
		}
		if ((g->attract || !g->serve) && g->x >= PONG_WIDE - 4) got |= miss(g);
		if (v >= PONG_TOP) {
			g->vc = (uint8_t) (g->vc == 255 ? load(g) : g->vc + 1);
			if (g->vc == 240) g->hsnd = 0;
		}
		for (i = 0; i < 2; i++) {
			if (v == 256) {
				g->run[i] = 1;
				g->t[i] = (uint8_t) (knob[i] < PONG_HIGHEST ? PONG_HIGHEST : knob[i] > PONG_LOWEST ? PONG_LOWEST : knob[i]);
			}
			if (g->run[i]) {
				g->p[i] = 0;
				if (v == g->t[i]) g->run[i] = 0;
			} else if (g->p[i] < PONG_PADDLE) g->p[i]++;
		}
		there = g->attract || !g->serve;
		if (there && !g->attract && g->vc >= 252) for (i = 0; i < 2; i++) {
			int at = (i ? PONG_RIGHT : PONG_LEFT) - 3;

			if (g->run[i] || g->p[i] >= PONG_PADDLE || g->x < at || g->x > at + 6) continue;
			/* which eighth: one of the three wires comes from the other paddle's
			 * counter, on every board that was made */
			seg = ((g->p[i] & 12) | (g->p[g->straight ? i : !i] & 2)) >> 1;
			g->lat = (uint8_t) (7 - seg);
			g->dir = i ? -1 : 1;
			g->flip = 0;
			if (g->hsnd) continue;
			g->hsnd = 1;
			if (g->hits < 12) g->hits++;
			got |= PONG_HIT;
		}
		if (g->serve && !g->attract && !g->wait && !g->run[0] && g->p[0] < PONG_PADDLE) {
			g->serve = 0;
			g->x = SERVED;
		}
		if ((g->attract || !g->serve) && v < slip) g->x = (uint16_t) ((g->x + g->dir + PONG_WIDE) % PONG_WIDE);
		if (g->sc) g->sc--;
		if (g->wait) g->wait--;
	}
	/* The real one could stay at an edge, turning round in every field, until somebody
	 * kicked it.  Here somebody does. */
	g->stuck = (uint8_t) (bounce ? g->stuck + 1 : 0);
	if (g->stuck >= 8) {
		g->stuck = 0;
		g->vc = 200;
	}
	return got;
}

int pong_ball(const Pong *g, int *x, int *y)
{
	/* at the end of a field: line 261 is over, and the counter says how long ago it was there */
	int ago = (g->vc - 252 + 256) % 256, line, from;

	if (g->serve && !g->attract) return 0;
	from = load(g);				/* where it begins after 255 */
	if (g->vc < 252) ago = g->vc - from + 4;
	line = PONG_LINES - 1 - ago - PONG_TOP;
	/* on its way up its counter comes round in 243 to 245 lines, and the picture has 246: at
	 * the top it is there once more at the bottom.  The first place is the ball. */
	if (line >= 256 - from) line -= 256 - from;
	*x = g->x;
	*y = line < 0 ? 0 : line;
	return 1;
}
