/* SPDX-License-Identifier: GPL-3.0-or-later
 * pincore - the small pinball table of the Pinball Museum: three balls, two
 * flippers, three bumpers and five letters.  All in whole numbers, 1/256 of a
 * pixel; the scene draws it and gives it the buttons.
 */
#ifndef PINCORE_H
#define PINCORE_H

#include <stdint.h>

#define PIN_W		96		/* pixels; the screen shows a part */
#define PIN_H		112
#define PIN_ONE		256
#define PIN_R		3		/* the ball */
#define PIN_BALLS	3
#define PIN_MS		33		/* a tick */
#define PIN_LETTERS	5		/* E R I S ! */
#define PIN_LETTER_Y	24
#define PIN_LETTER_X(i)	(20 + 14 * (i))
#define PIN_BUMPERS	3
#define PIN_BUMPER_R	6
#define PIN_WALLS	10
#define PIN_COIN	2300		/* points for a gold coin back */
#define PIN_COINS	5		/* at most */

#define PIN_LEFT	1		/* buttons held, for pin_tick */
#define PIN_RIGHT	2

/* What a tick brought, or-ed together. */
#define PIN_HIT		1
#define PIN_LIT		2		/* a letter */
#define PIN_ERIS	4		/* all five */
#define PIN_LOST	8		/* a ball */
#define PIN_OVER	16

typedef struct { int16_t x, y; } PinDot;
extern const PinDot pin_bumper[PIN_BUMPERS];
extern const PinDot pin_wall[PIN_WALLS][2];

typedef struct {
	int32_t x, y, vx, vy;		/* the ball; speed: a quarter of a tick */
	uint32_t seed, score;
	uint16_t still;			/* ticks it has hardly moved */
	uint8_t balls;			/* left, with the one in play */
	uint8_t letters;		/* bit i: lit */
	uint8_t flip[2];		/* 0 down, to PIN_UP up */
	uint8_t nudges;			/* left for this ball */
} Pin1;
#define PIN_UP		4

void pin_new(Pin1 *p, uint32_t seed);
int pin_tick(Pin1 *p, int buttons);
int pin_nudge(Pin1 *p);			/* 0: tilt, no more for this ball */
/* Where a flipper is now: from its pivot to its tip. */
void pin_flipper(const Pin1 *p, int right, PinDot *pivot, PinDot *tip);
int pin_pay(const Pin1 *p);		/* gold coins */

#endif
