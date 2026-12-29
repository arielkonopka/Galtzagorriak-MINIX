/* SPDX-License-Identifier: GPL-3.0-or-later
 * sphinxcore - the Sphinx and her riddles (sphinxcore.h).
 */
#include <string.h>
#include "sphinxcore.h"

#define F V_FLOOR
#define S(n) (SPHX_OWN + (n))
#define T S(V_TABLE - V_LION)
#define P S(V_PALM - V_LION)

static const View room = {
	{ P, F, S(0), S(1), S(2), F, F, T },
	{ F, F, S(3), S(4), S(5), F, F, F },
	{ T, F, F, F, F, F, F, P } };

void sphinx_view(View v)
{
	memcpy(v, room, sizeof(View));
}

void sphinx_enter(int *hx, int *hy)
{
	*hx = 11;
	*hy = 2 * VIEW_H - 2;
}

static int what(int tile)
{
	return tile == T ? SX_TABLE : tile == P ? SX_PALM : tile >= SPHX_OWN ? SX_SPHINX : SX_WALL;
}

int sphinx_step(View v, int *hx, int *hy, int dir)
{
	int x = *hx + (dir == CC_E) - (dir == CC_W);
	int y = *hy + (dir == CC_S) - (dir == CC_N), n;

	if (y > 2 * VIEW_H - 2) return SX_OUT;
	if (view_free(v, x, y)) {
		*hx = x; *hy = y;
		return SX_ON;
	}
	if (x < 0 || x > 2 * VIEW_W - 2 || y < 0) return SX_WALL;
	n = what(v[(y + 1) / 2][x / 2]);
	return n != SX_WALL ? n : what(v[(y + 1) / 2][(x + 1) / 2]);
}

int sphinx_riddle(CcState *s)
{
	if (!(s->sphinx & CCR_RIDDLE)) s->sphinx = (uint8_t) (s->sphinx | cc_roll(s, SPHX_RIDDLES));
	return ((s->sphinx & CCR_RIDDLE) - 1) % SPHX_RIDDLES;	/* a damaged record too */
}

/* The same each time she asks, and another way in another game. */
int sphinx_row(const CcState *s, int row)
{
	return (row + (s->sphinx & CCR_RIDDLE) + s->cast) % SPHX_ANSWERS;
}

int sphinx_answer(CcState *s, int row)
{
	if (s->sphinx & CCR_OVER) return 0;
	s->sphinx |= CCR_OVER;
	if (sphinx_row(s, row) != 0) return 0;
	s->sphinx |= CCR_ORANGE | CCR_PITA;
	return 1;
}
