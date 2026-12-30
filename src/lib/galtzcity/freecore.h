/* SPDX-License-Identifier: GPL-3.0-or-later
 * freecore - FreeCell, the lock behind the lock of Bierut's safe.  All 52 cards lie
 * open in eight columns; four cells hold one card each; the homes take each suit from
 * the ace up.  The number from the folded page is the number of the deal, dealt as the
 * well-known FreeCell for Windows does it, so a deal can be looked up by its number.
 */
#ifndef FREECORE_H
#define FREECORE_H

#include <stdint.h>

#define FREE_COLS	8
#define FREE_CELLS	4
#define FREE_CELL	8		/* piles 8 to 11: the cells */
#define FREE_HOME	12		/* 12 to 15: the homes, by suit */
#define FREE_PILES	16
#define FREE_TALL	20		/* a column of 7 and a run from its king: 19 */
#define FREE_LOG	96		/* moves that can be taken back */
#define FREE_NONE	0xFF
#define FREE_DEALS	1000		/* what three wheels can say.  A search found a way to win each */

/* A card: 4 * rank + suit, the ace is rank 0; clubs, diamonds, hearts, spades. */
#define FREE_RANK(c)	((c) >> 2)
#define FREE_SUIT(c)	((c) & 3)
#define FREE_RED(c)	(FREE_SUIT(c) == 1 || FREE_SUIT(c) == 2)

typedef struct {			/* as it lies on the card between two visits */
	uint16_t deal;
	uint8_t n[FREE_COLS];
	uint8_t cell[FREE_CELLS];	/* FREE_NONE: empty */
	uint8_t home[4];		/* how many of the suit */
	uint8_t col[FREE_COLS][FREE_TALL];
} FreeTable;

typedef struct {
	FreeTable t;
	uint8_t logs;
	uint16_t log[FREE_LOG];		/* from, to << 4, cards << 8, by itself << 15 */
} Free;

void free_deal(Free *f, unsigned deal);
int free_sound(const FreeTable *t);	/* read from the card: every card once, and in its place? */
int free_top(const Free *f, int pile);	/* the card that can be taken, or FREE_NONE */
int free_run(const Free *f, int pile);	/* so many cards at its end are in order */
int free_can(const Free *f, int from, int to);	/* so many cards may go there at once, 0: none */
void free_move(Free *f, int from, int to, int n);
int free_auto(Free *f);			/* one card home that nobody will miss; 0: none */
int free_undo(Free *f);			/* a move back, with what went home after it */
int free_won(const Free *f);

#endif
