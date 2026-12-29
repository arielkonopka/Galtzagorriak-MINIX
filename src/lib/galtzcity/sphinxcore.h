/* SPDX-License-Identifier: GPL-3.0-or-later
 * sphinxcore - the restaurant by Plac Pieciu Rogow: one view (view.h), a Sphinx
 * in it, and her twenty riddles, of which a game hears one.
 */
#ifndef SPHINXCORE_H
#define SPHINXCORE_H

#include "view.h"

#define SPHX_RIDDLES	20
#define SPHX_ANSWERS	3

/* In this View from SPHX_OWN on: V_LION and the tiles after it. */
#define SPHX_OWN	0xF0
#define SPHX_TILE(v)	((v) >= SPHX_OWN ? V_LION + (v) - SPHX_OWN : (v))

/* What a step did.  From SX_SPHINX on: he walked into it. */
enum { SX_ON, SX_WALL, SX_OUT, SX_SPHINX, SX_TABLE, SX_PALM };

void sphinx_view(View v);
void sphinx_enter(int *hx, int *hy);
int sphinx_step(View v, int *hx, int *hy, int dir);

/* The riddle of this game, 0 to SPHX_RIDDLES - 1; drawn when it is asked first. */
int sphinx_riddle(CcState *s);
/* Which of the three answers of the says file stands in this row: 0 is right. */
int sphinx_row(const CcState *s, int row);
/* Loti says what stands there, once a game: 1, and he has the bread and the
 * orange, or 0. */
int sphinx_answer(CcState *s, int row);

#endif
