/* SPDX-License-Identifier: GPL-3.0-or-later
 * gen - the note generators of the midi app: one call, one sixteenth note.
 * Integers only, no allocation (tests/midi runs it on the PC).
 */
#ifndef MIDI_GEN_H
#define MIDI_GEN_H

#define GEN_LOGISTIC	0	/* x -> r x (1 - x), the pitch is x */
#define GEN_RULE	1	/* an elementary cellular automaton, 16 cells */
#define GEN_EUCLID	2	/* k kicks spread evenly over 16 steps, hats */
#define GEN_KINDS	3

#define GEN_REST	(-1)
#define GEN_KICK	36	/* General MIDI drum notes */
#define GEN_HAT		42

struct gen {
	unsigned char kind, rule, hits, step;
	unsigned short r;	/* r of the logistic map, x 100: 250..400 */
	unsigned short cells;
	unsigned long x;	/* 0..1 as 0..2^30 */
};

void gen_reset(struct gen *g);		/* the start state; settings stay */
int gen_next(struct gen *g);		/* a MIDI note, or GEN_REST */
/* The i-th step (0..14) of a pentatonic scale up from C3 (note 48). */
int gen_scale(int i);

#endif
