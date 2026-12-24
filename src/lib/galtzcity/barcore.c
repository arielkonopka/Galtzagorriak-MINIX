/* SPDX-License-Identifier: GPL-3.0-or-later
 * barcore - a shift at the Bat Pit (barcore.h).
 */
#include <string.h>
#include "barcore.h"

#define TAP	(4 * BAR_WIDTH)
#define MUG_V	14			/* quarters of a pixel a tick */
#define HAPPY_V	10

static unsigned dice(Bar *b, unsigned sides)
{
	b->seed ^= b->seed << 13; b->seed ^= b->seed >> 17; b->seed ^= b->seed << 5;
	return (unsigned) (b->seed >> 8) % sides;
}

void bar_new(Bar *b, uint32_t seed)
{
	memset(b, 0, sizeof *b);
	b->seed = seed ? seed : 1;
	b->row = 1;
	b->next = 10;
}

void bar_move(Bar *b, int by)
{
	if (b->pour == 0) b->row = (uint8_t) ((b->row + BAR_ROWS + by) % BAR_ROWS);
}

int bar_pour(Bar *b)
{
	int i;

	if (b->pour || b->end) return 0;
	for (i = 0; i < BAR_MUGS; i++) if (b->mug[b->row][i] == 0) {
		b->pour = BAR_POUR;
		return 1;
	}
	return 0;
}

/* One more guest, on a bar with a free seat and nobody at its door. */
static void enter(Bar *b)
{
	int first = (int) dice(b, BAR_ROWS), r, i, k, room;

	for (k = 0; k < BAR_ROWS; k++) {
		r = (first + k) % BAR_ROWS;
		for (i = 0, room = -1; i < BAR_SEATS; i++) {
			if (b->g[r][i].is == BG_NONE) { if (room != -2) room = i; }
			else if (b->g[r][i].is == BG_THIRSTY && b->g[r][i].x < 4 * BAR_GUEST) room = -2;
		}
		if (room < 0) continue;
		b->g[r][room].x = 0;
		b->g[r][room].is = BG_THIRSTY;
		b->g[r][room].look = (uint8_t) dice(b, BAR_LOOKS);
		b->came++;
		b->next = (uint8_t) (46 - b->came + dice(b, 8));
		return;
	}
	b->next = 5;			/* full: they wait outside */
}

static void stop(Bar *b, int end, int row)
{
	if (b->end == BAR_ON) { b->end = (uint8_t) end; b->end_row = (uint8_t) row; }
}

static void slide(Bar *b, int r)
{
	BarGuest *g, *who;
	int i, k;

	for (i = 0; i < BAR_MUGS; i++) {
		if (b->mug[r][i] == 0) continue;
		b->mug[r][i] -= MUG_V;
		for (k = 0, who = 0; k < BAR_SEATS; k++) {
			g = &b->g[r][k];
			if (g->is == BG_THIRSTY && g->x + 4 * BAR_GUEST / 2 >= b->mug[r][i] &&
			    (!who || g->x > who->x)) who = g;
		}
		if (who) {
			who->is = BG_HAPPY;
			b->served++;
			b->mug[r][i] = 0;
		} else if (b->mug[r][i] <= 0) {
			b->mug[r][i] = 0;
			stop(b, BAR_BROKEN, r);
		}
	}
}

int bar_tick(Bar *b)
{
	BarGuest *g;
	int r, i, v = 2 + (b->came > 8) + (b->came > 16);

	if (b->end) return b->end;
	if (b->came < BAR_SHIFT && --b->next == 0) enter(b);
	if (b->pour && --b->pour == 0)
		for (i = 0; i < BAR_MUGS; i++) if (b->mug[b->row][i] == 0) {
			b->mug[b->row][i] = TAP - 4;
			break;
		}
	for (r = 0; r < BAR_ROWS; r++) {
		slide(b, r);
		for (i = 0; i < BAR_SEATS; i++) {
			g = &b->g[r][i];
			if (g->is == BG_THIRSTY && (g->x += v) >= TAP - 4 * BAR_GUEST) stop(b, BAR_THIRST, r);
			if (g->is == BG_HAPPY && (g->x -= HAPPY_V) <= -4 * BAR_GUEST) g->is = BG_NONE;
		}
	}
	if (b->served == BAR_SHIFT) stop(b, BAR_DONE, 0);
	return b->end;
}

int bar_pay(const Bar *b)
{
	return b->served / 5 + (b->end == BAR_DONE);
}
