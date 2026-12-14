/* SPDX-License-Identifier: GPL-3.0-or-later
 * zaratacore - the maths and the log format of Zarata ("the noise"), a
 * radio-noise toy of Galtzagorriak MINIX.  Pure logic: no I/O, no malloc,
 * no globals, so the host tests run it unchanged.
 *
 * Zarata listens to the RSSI of the CC1101 at one frequency, writes the
 * readings as a time series (the ZRS1 log, below) and draws the series as a
 * delay portrait: the point (x(t - tau), x(t)) for the last readings, which
 * is the first look at the phase space of the noise.  Pure receiver noise
 * fills the picture with a blob; a signal source with structure draws
 * a shape.  The picture's good tau is the one where the shape is the most
 * open.
 *
 * The ZRS1 log (documented in docs/manual/zarata.md; a phone or PC reads it
 * the same way, a growing file included):
 *
 *	offset size
 *	0      4     "ZRS1"
 *	4      4     frequency in Hz, little endian
 *	8      2     the mean time between two readings in ms, little endian
 *	             (what the recorder measured; 0: not known)
 *	10     2     flags, little endian, 0 so far (bit 0 will mean: the
 *	             readings are the 30 ms peaks, not the instants)
 *	12     4     the start, UTC seconds since 1970, little endian (0: the
 *	             clock was not set)
 *	16     ...   one signed byte per reading: the RSSI in dBm, -128 when
 *	             the radio gave no reading
 *
 * The number of readings is the file size minus 16, so a log cut short by
 * a power loss or still being written is complete as far as it goes.
 */
#ifndef ZARATA_CORE_H
#define ZARATA_CORE_H

#include <stdint.h>

#define ZR_HDR		16
#define ZR_NODATA	(-128)
#define ZR_DBM_MIN	(-127)	/* a reading is clamped to -127..0 */
#define ZR_TAU_MAX	100	/* the delay, in readings */

struct zr_head {
	uint32_t freq;		/* Hz */
	uint16_t interval_ms;	/* 0: not known */
	uint16_t flags;
	uint32_t start;		/* UTC seconds, 0: not known */
};

void zr_head_put(uint8_t *b, const struct zr_head *h);	/* ZR_HDR bytes */
/* 1 if b (n bytes) starts a ZRS1 log; h gets its fields. */
int zr_head_get(const uint8_t *b, int n, struct zr_head *h);
/* The readings in a file of `size` bytes (0 if it has no header). */
unsigned long zr_count(unsigned long size);

/* A reading as the log keeps it: dBm clamped to -127..0. */
int8_t zr_sample(int dbm);

/* The "rssi=-92 peak=-41 freq=433919830" line of /dev/subghz: 1 and the
 * instant RSSI in *rssi, or 0 for "off" and junk. */
int zr_parse(const char *line, int n, int *rssi);

/* The live portrait: the last ZR_RING readings in a ring. */
#define ZR_RING		128

struct zr_live {
	int8_t ring[ZR_RING];
	uint16_t head;		/* the next place */
	uint16_t n;		/* readings kept, at most ZR_RING */
	int8_t lo, hi;		/* the scale, from the readings kept */
};

void zr_live_init(struct zr_live *l);
void zr_live_push(struct zr_live *l, int8_t v);	/* ZR_NODATA is skipped */
/* Reading k (0 the newest, 1 the one before ...); 1 if there is one. */
int zr_live_get(const struct zr_live *l, int k, int8_t *v);
/* Screen position in a w x h box for the pair (x(k+tau), x(k)): x is the
 * older reading on the horizontal axis, the newer on the vertical (up).
 * The scale is the readings' own range, at least 8 dB wide, so receiver
 * noise fills the box instead of a dot.  1 if both readings exist. */
int zr_live_xy(const struct zr_live *l, int k, int tau, int w, int h,
	       int *px, int *py);
/* The picture's spread: the mean of |x(t) - x(t - tau)| over the readings
 * kept, in 1/16 dB (0 if fewer than tau + 2 readings).  A bigger value at
 * a bigger tau is a picture that opens up; it is what the tau hint shows. */
unsigned zr_live_spread(const struct zr_live *l, int tau);

#endif /* ZARATA_CORE_H */
