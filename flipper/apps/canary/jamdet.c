/* jamdet.c - the jamming alarm (spec M.2, task T35); see jamdet.h. */
#include <string.h>
#include "jamdet.h"

void jd_reset(struct jd_state *s)
{
	memset(s, 0, sizeof *s);
}

/* Start (or restart) the clock at now, with empty counters. */
static void jd_start(struct jd_state *s, unsigned long now)
{
	memset(s->loud, 0, sizeof s->loud);
	s->started = 1;
	s->in_q = s->in_busy = s->alarm = 0;
	s->bucket_i = 0;
	s->last = s->bucket = s->quiet = s->busy = now;
}

int jd_sample(const struct jd_rule *r, struct jd_state *s,
					unsigned long now, int rssi)
{
	int loud = rssi >= r->hi, ret = JD_NONE;
	unsigned long gap, sum;
	unsigned i;

	if (!s->started) {
		jd_start(s, now);
		return JD_NONE;
	}
	gap = now - s->last;
	if (gap > JD_WINDOW_MS) {	/* the caller slept: restart */
		jd_start(s, now);
		return JD_NONE;
	}
	s->last = now;
	if (gap > JD_BUCKET_MS) gap = JD_BUCKET_MS;  /* a pause is not loud time */
	while (now - s->bucket >= JD_BUCKET_MS) {	/* rotate the buckets */
		s->bucket += JD_BUCKET_MS;
		if (++s->bucket_i == JD_NBUCKETS) s->bucket_i = 0;
		s->loud[s->bucket_i] = 0;
	}
	if (gap > r->gap && s->in_busy) s->in_busy = 0;  /* a clean gap may have passed */
	if (loud) {
		/* rule A: the loud time of the last window */
		s->loud[s->bucket_i] += gap;
		s->in_q = 0;
		if (!s->in_busy) { s->in_busy = 1; s->busy = now; }
		if (!s->alarm) {
			for (sum = 0, i = 0; i < JD_NBUCKETS; i++) sum += s->loud[i];
			if (sum >= r->need) { s->alarm = 1; ret = JD_ALARM; }
		}
	} else {
		if (!s->in_q) { s->in_q = 1; s->quiet = now; }
		/* rule B: a quiet interval of gap ms ends the busy period */
		if (s->in_busy && now - s->quiet >= r->gap) s->in_busy = 0;
		if (s->alarm && now - s->quiet >= r->clear) {	/* quiet long enough */
			s->alarm = 0;
			ret = JD_CLEAR;
			jd_start(s, now);	/* a fresh start after the alarm */
		}
	}
	if (!s->alarm && s->in_busy && now - s->busy >= JD_WINDOW_MS) {
		s->alarm = 1;			/* rule B: busy for a whole window */
		ret = JD_ALARM;
	}
	return ret;
}
