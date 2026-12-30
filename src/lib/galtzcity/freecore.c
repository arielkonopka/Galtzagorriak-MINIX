/* SPDX-License-Identifier: GPL-3.0-or-later
 * freecore - see freecore.h.
 */
#include <string.h>
#include "freecore.h"

#define ALONE	0x8000U			/* in the log: the card went by itself */

void free_deal(Free *f, unsigned deal)
{
	uint8_t deck[52];
	uint32_t seed = deal;
	int i, k, left = 52;

	memset(f, 0, sizeof *f);
	f->t.deal = (uint16_t) deal;
	memset(f->t.cell, FREE_NONE, sizeof f->t.cell);
	for (i = 0; i < 52; i++) deck[i] = (uint8_t) i;
	for (i = 0; i < 52; i++) {
		seed = seed * 214013UL + 2531011UL;
		k = (int) ((seed >> 16 & 0x7FFF) % (unsigned) left);
		f->t.col[i % FREE_COLS][f->t.n[i % FREE_COLS]++] = deck[k];
		deck[k] = deck[--left];
	}
}

/* No column may grow out of its place either: a card can carry a run down to its ace. */
int free_sound(const FreeTable *t)
{
	uint8_t seen[52];
	int i, k, c, cards = 0;

	memset(seen, 0, sizeof seen);
	for (i = 0; i < 4; i++) {
		if (t->home[i] > 13) return 0;
		for (k = 0; k < t->home[i]; k++, cards++) seen[4 * k + i] = 1;
	}
	for (i = 0; i < FREE_COLS; i++) {
		if (t->n[i] >= FREE_TALL) return 0;
		for (k = 0; k < t->n[i]; k++, cards++) {
			if ((c = t->col[i][k]) >= 52 || seen[c] || k + FREE_RANK(c) >= FREE_TALL) return 0;
			seen[c] = 1;
		}
	}
	for (i = 0; i < FREE_CELLS; i++) {
		if ((c = t->cell[i]) == FREE_NONE) continue;
		if (c >= 52 || seen[c]) return 0;
		seen[c] = 1;
		cards++;
	}
	return cards == 52;
}

int free_top(const Free *f, int p)
{
	if (p < FREE_CELL) return f->t.n[p] ? f->t.col[p][f->t.n[p] - 1] : FREE_NONE;
	return p < FREE_HOME ? f->t.cell[p - FREE_CELL] : FREE_NONE;
}

/* a may lie on b */
static int fits(int a, int b)
{
	return FREE_RANK(a) + 1 == FREE_RANK(b) && FREE_RED(a) != FREE_RED(b);
}

int free_run(const Free *f, int p)
{
	int k = 1;

	if (free_top(f, p) == FREE_NONE) return 0;
	if (p >= FREE_CELL) return 1;
	while (k < f->t.n[p] && fits(f->t.col[p][f->t.n[p] - k], f->t.col[p][f->t.n[p] - k - 1])) k++;
	return k;
}

int free_can(const Free *f, int from, int to)
{
	int c = free_top(f, from), run, room = 1, i, k;

	if (from == to || c == FREE_NONE) return 0;
	if (to >= FREE_HOME) return f->t.home[FREE_SUIT(c)] == FREE_RANK(c);
	if (to >= FREE_CELL) return from < FREE_CELL && f->t.cell[to - FREE_CELL] == FREE_NONE;
	/* one by one through what is free: each empty column doubles it */
	for (i = 0; i < FREE_CELLS; i++) room += f->t.cell[i] == FREE_NONE;
	for (i = 0; i < FREE_COLS; i++) if (!f->t.n[i] && i != to) room *= 2;
	run = free_run(f, from);
	if (run > room) run = room;
	if (!f->t.n[to]) return run;
	for (k = 1; k <= run; k++)
		if (fits(from < FREE_CELL ? f->t.col[from][f->t.n[from] - k] : c, free_top(f, to))) return k;
	return 0;
}

/* n cards, as they lie; nobody asks whether they may. */
static void shift(Free *f, int from, int to, int n)
{
	uint8_t hand[FREE_TALL];
	int i;

	for (i = n - 1; i >= 0; i--) {
		if (from < FREE_CELL) {
			hand[i] = f->t.col[from][--f->t.n[from]];
			f->t.col[from][f->t.n[from]] = 0;
		}
		else if (from < FREE_HOME) { hand[i] = f->t.cell[from - FREE_CELL]; f->t.cell[from - FREE_CELL] = FREE_NONE; }
		else hand[i] = (uint8_t) (4 * --f->t.home[from - FREE_HOME] + from - FREE_HOME);
	}
	for (i = 0; i < n; i++) {
		if (to < FREE_CELL) f->t.col[to][f->t.n[to]++] = hand[i];
		else if (to < FREE_HOME) f->t.cell[to - FREE_CELL] = hand[i];
		else f->t.home[to - FREE_HOME]++;
	}
}

static void go(Free *f, int from, int to, int n, unsigned alone)
{
	if (to >= FREE_HOME) to = FREE_HOME + FREE_SUIT(free_top(f, from));	/* its own, whichever was meant */
	shift(f, from, to, n);
	if (f->logs == FREE_LOG) memmove(f->log, f->log + 1, --f->logs * sizeof f->log[0]);
	f->log[f->logs++] = (uint16_t) ((unsigned) from | (unsigned) to << 4 | (unsigned) n << 8 | alone);
}

void free_move(Free *f, int from, int to, int n) { go(f, from, to, n, 0); }

/* Does every column only go down?  Then nothing is in the way of anything. */
static int easy(const Free *f)
{
	int i, k;

	for (i = 0; i < FREE_COLS; i++) for (k = 1; k < f->t.n[i]; k++)
		if (FREE_RANK(f->t.col[i][k]) > FREE_RANK(f->t.col[i][k - 1])) return 0;
	return 1;
}

/* A card may go by itself when no card is left that could lie on it: both suits of
 * the other colour are home up to the rank below. */
int free_auto(Free *f)
{
	int p, c, all = easy(f);

	for (p = 0; p < FREE_HOME; p++) {
		if ((c = free_top(f, p)) == FREE_NONE || !free_can(f, p, FREE_HOME)) continue;
		if (!all && FREE_RANK(c) > 1 &&
		    (f->t.home[FREE_RED(c) ? 0 : 1] < FREE_RANK(c) || f->t.home[FREE_RED(c) ? 3 : 2] < FREE_RANK(c))) continue;
		go(f, p, FREE_HOME, 1, ALONE);
		return 1;
	}
	return 0;
}

int free_undo(Free *f)
{
	unsigned m;

	if (!f->logs) return 0;
	do {
		m = f->log[--f->logs];
		shift(f, (int) (m >> 4 & 15), (int) (m & 15), (int) (m >> 8 & 31));
	} while (m & ALONE && f->logs);
	return 1;
}

int free_won(const Free *f)
{
	return f->t.home[0] + f->t.home[1] + f->t.home[2] + f->t.home[3] == 52;
}
