/* jamdet - the `subghz` canary's jamming alarm (Galtzagorriak MINIX, spec
 * M.2, task T35): a band that stays occupied is being jammed.
 *
 * Pure C, no I/O, no malloc, no writable statics.  Receive only (M.0).
 * Times are ms from a free-running counter (unsigned differences).  The
 * caller samples the CC1101's RSSI (dBm) every 10..100 ms.  Host-tested.
 *
 * Two rules, either one raises the alarm:
 *
 *   A (occupancy): the RSSI has been at or above `hi` for at least `need`
 *   ms within the last JD_WINDOW_MS.  A continuous carrier alarms after
 *   `need` ms; a duty-cycled jammer alarms when its loud time adds up,
 *   so pausing the carrier does not hide it.
 *
 *   B (clean gap): the band has been busy for a whole JD_WINDOW_MS without
 *   a single quiet interval of `gap` ms or longer.  A quiet interval counts
 *   once it has lasted `gap` ms.  This catches a fast-keyed jammer whose
 *   quiet gaps are too short for a real transmission, and a continuous
 *   carrier if rule A's `need` is set high.
 *
 * A jammer that evades both rules must leave clean gaps of `gap` ms or
 * longer often enough for rule B, and stay below `need` loud ms per window
 * for rule A: the band is then usable, and jamming is unreliable.  Rule B
 * needs samples at least every `gap` ms; with slower sampling a pause may
 * hide a clean gap, so the busy period ends and only rule A applies.
 *
 * The alarm clears after `clear` ms below `hi`, and the counters start
 * fresh.  A short burst, such as a neighbour's doorbell, never raises it,
 * and a gap in the samples longer than JD_WINDOW_MS (the Flipper slept)
 * restarts everything, so a sleeping gadget never cries wolf.
 */
#ifndef JAMDET_H
#define JAMDET_H

#define JD_BUCKET_MS	500	/* one occupancy bucket */
#define JD_NBUCKETS	12	/* buckets per window */
#define JD_WINDOW_MS	(JD_BUCKET_MS * JD_NBUCKETS)  /* 6000 */

struct jd_rule {
	signed char hi;		/* dBm: at or above is "carrier" (-60) */
	unsigned short need;	/* loud ms within JD_WINDOW_MS: alarm (3000) */
	unsigned short gap;	/* ms: a quiet interval this long is a clean gap (100) */
	unsigned short clear;	/* ms below hi before the alarm clears (2000) */
};
#define JD_DEFAULT { -60, 3000, 100, 2000 }

struct jd_state {
	unsigned short loud[JD_NBUCKETS];	/* loud ms per bucket (rule A) */
	unsigned long last;	/* time of the last sample */
	unsigned long bucket;	/* start of the current bucket */
	unsigned long quiet;	/* start of the current quiet interval (in_q) */
	unsigned long busy;	/* start of the current busy period (in_busy) */
	unsigned char bucket_i;	/* the current bucket's index */
	unsigned char started, in_q, in_busy, alarm;
};

#define JD_NONE		0
#define JD_ALARM	1	/* jamming began */
#define JD_CLEAR	2	/* back to quiet */

void jd_reset(struct jd_state *s);
/* One sample.  A sample gap longer than JD_WINDOW_MS is not trusted: the
 * state restarts (a sleeping caller must not raise an alarm). */
int jd_sample(const struct jd_rule *r, struct jd_state *s,
					unsigned long now, int rssi);

#endif /* JAMDET_H */
