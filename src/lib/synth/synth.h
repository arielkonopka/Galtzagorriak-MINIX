/* synth.h - a four-voice synthesizer for the piezo (integer only).
 *
 * The song is a text (docs/manual/synth.md):
 *
 *	tempo 120			# quarter notes a minute
 *	gain 100			# the whole mix, 1-400 %
 *	inst violin saw 80 sine 20 env 40 80 80 90 vib 30 55
 *	1: @violin v80 c5/8 d#5 r/4 e5/4. f5/8t g5/4+8
 *	2: ...				# up to voice 4
 *
 * syn_open() checks the whole text; syn_render() then gives unsigned 8-bit
 * samples (128 the middle) at SYN_RATE.  No allocation: the caller keeps the
 * text as long as it renders.
 */
#ifndef SYNTH_H
#define SYNTH_H

#include <stdint.h>

#ifndef SYN_RATE
#define SYN_RATE	31250		/* 250000 / 8, exact; at half of it
					 * twice as much hisses */
#endif
#define SYN_VOICES	4
#define SYN_INSTS	12
#define SYN_NAME	12		/* an instrument's name, with the NUL */
#define SYN_BLOCK	64		/* samples between envelope steps */

struct syn_inst {
	char name[SYN_NAME];
	uint8_t saw, sine, square, noise;	/* the mix, 0-100 each */
	uint16_t a, d, r;		/* envelope times, ms */
	uint8_t s;			/* sustain level, 0-100 */
	uint8_t vib_cents, vib_rate;	/* depth; rate in 0.1 Hz */
	uint8_t drop;			/* semitones the pitch falls by ... */
	uint16_t drop_ms;		/* ... in this time */
	uint8_t detune;			/* cents of a second oscillator, 0 none */
	uint16_t buzz;			/* ms of the vibration motor, 0 none */
};

struct syn_voice {
	const char *p;			/* next token; NULL: the text ended */
	uint32_t ticks;			/* score position, 192 a whole note */
	uint32_t pos, len;		/* samples into the note, its length */
	uint32_t inc, inc_end;		/* phase step, and after a drop */
	uint32_t ph, ph2;		/* phases */
	uint32_t noise;			/* xorshift state */
	int8_t held;			/* the noise sample being held */
	uint8_t inst, vol, octave, length, dots, rest;
};

struct syn {
	const char *text;
	struct syn_inst inst[SYN_INSTS];
	struct syn_voice v[SYN_VOICES];
	uint32_t spt;			/* samples a tick, 24.8 */
	uint16_t tempo, gain;
	uint16_t buzz;			/* ms of motor due, set by render */
	uint8_t ninst, rest;		/* rest: of the last output's rounding */
	int line;			/* of an error */
	const char *err;
};

/* 0, or -1 with err and line set. */
int syn_open(struct syn *s, const char *text);
/* Up to n samples into out; fewer (at last 0) only at the song's end.
 * s->buzz is the longest motor pulse of a note that started within them. */
int syn_render(struct syn *s, unsigned char *out, int n);

#endif
