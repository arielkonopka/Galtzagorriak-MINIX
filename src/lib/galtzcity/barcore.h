/* SPDX-License-Identifier: GPL-3.0-or-later
 * barcore - a shift at the Bat Pit: three bars, a tap at the end of each, and
 * guests who come along them.  Loti jumps from bar to bar, fills a mug and
 * lets it slide.  The shift ends when a guest reaches the tap thirsty, when
 * a mug finds nobody and falls off, or when all have had their beer.
 */
#ifndef BARCORE_H
#define BARCORE_H

#include <stdint.h>

#define BAR_ROWS	3
#define BAR_SEATS	4		/* guests on one bar at once */
#define BAR_MUGS	4		/* mugs sliding on one bar */
#define BAR_SHIFT	23		/* guests in a shift */
#define BAR_LOOKS	5		/* kinds of guests */
#define BAR_MS		50		/* a tick */
#define BAR_WIDTH	104		/* pixels: guests come from 0, the tap is here */
#define BAR_GUEST	16		/* a guest's width */
#define BAR_POUR	6		/* ticks to fill a mug */

enum { BG_NONE, BG_THIRSTY, BG_HAPPY };
typedef struct {
	int16_t x;			/* its left side, in quarters of a pixel */
	uint8_t is, look;
} BarGuest;

enum { BAR_ON, BAR_DONE, BAR_BROKEN, BAR_THIRST };
typedef struct {
	uint32_t seed;
	uint8_t row;			/* the bar Loti stands at */
	uint8_t pour;			/* ticks left to fill the mug, 0: idle */
	uint8_t came, served;
	uint8_t next;			/* ticks to the next guest */
	uint8_t end, end_row;		/* BAR_, and where it went wrong */
	BarGuest g[BAR_ROWS][BAR_SEATS];
	int16_t mug[BAR_ROWS][BAR_MUGS];	/* its left side, 0: none */
} Bar;

void bar_new(Bar *b, uint32_t seed);
void bar_move(Bar *b, int by);		/* to another bar, round and round */
int bar_pour(Bar *b);			/* 0: his hands are full */
int bar_tick(Bar *b);			/* returns b->end */
int bar_pay(const Bar *b);		/* a coin for every five, one more for all */

#endif
