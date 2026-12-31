/* SPDX-License-Identifier: GPL-3.0-or-later
 * pongcore - the arcade game of 1972, by the counters of its board.
 *
 * There was no processor in it and no program.  A chain of counters ran along each line
 * of the television, two more slipped against it, and where they met was the ball.  This
 * is that board line by line (262 of them, 60 times a second) with its registers under
 * their places on the board; what happens inside a line is worked out at once.
 *
 * Sources: S. A. Edwards, Reconstructing Pong on an FPGA (2012), and H. Holden, Atari Pong
 * E circuit analysis.  Numbers here are counts (374 to a visible line) and lines (246).
 */
#ifndef PONGCORE_H
#define PONGCORE_H

#include <stdint.h>

#define PONG_LINES	262
#define PONG_TOP	16		/* the first visible line */
#define PONG_WIDE	374		/* the ball's counter: columns of a line */
#define PONG_LEFT	47		/* columns of the paddles, 4 wide, and of the net */
#define PONG_RIGHT	303
#define PONG_NET	175
#define PONG_PADDLE	15		/* lines of a paddle */
#define PONG_HIGHEST	32		/* a paddle's timer cannot run shorter: it never gets */
#define PONG_LOWEST	241		/* to the top.  A fault that was left in on purpose */
#define PONG_WINS	11
typedef struct {
	uint16_t x;			/* where the line counter and the ball's meet (G7, H7, G6) */
	uint8_t vc;			/* the ball's lines (A3, B3): it is there from 252 to 255 */
	uint8_t lat;			/* the angle, from the eighth of the paddle (A5, B5) */
	uint8_t flip;			/* it has bounced off the edge (A2) */
	int8_t dir;			/* 1: to the right (H3) */
	uint8_t hits;			/* since the serve, 12 at most (F1): the speed */
	uint8_t p[2];			/* lines of each paddle, 15: over (B8, A8) */
	uint8_t run[2];			/* its timer runs: it comes further down (B9, A9) */
	uint8_t t[2];			/* the line where it ends, taken from the knob */
	uint8_t hsnd, bsnd;		/* the tones of a hit and of an edge (C2, F3) */
	uint8_t attract, serve;		/* nobody plays; the ball waits (Q1, B5) */
	uint16_t sc, wait;		/* the timers of the score's tone and the serve (G4, F4), in lines */
	uint8_t score[2];		/* C7, D7 */
	uint8_t stuck;			/* fields in a row with a bounce: see pong_field */
	uint8_t straight;		/* 1: with the two crossed wires put right */
} Pong;

/* What a field brought, for a sound, a buzz or a message. */
#define PONG_HIT	1
#define PONG_EDGE	2
#define PONG_POINT	4
#define PONG_OVER	8		/* the last point: PONG_WINS */

void pong_on(Pong *g);			/* the power comes on: it plays for nobody */
void pong_coin(Pong *g);
int pong_field(Pong *g, int left, int right);	/* 1/60 s; the first lines of the paddles */
int pong_ball(const Pong *g, int *x, int *y);	/* column and visible line; 0: no ball */
/* The digits are 4 x 8 cells of 4 x 4: row 0 to 7 of digit d, bit 3 is the left one. */
int pong_digit(int d, int row);

#endif
