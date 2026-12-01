/* leash - the phone leash's rule (issue #550 point 1, the user's request
 * 2026-12-01; spec Phase 15): when to warn that the phone paired with the
 * Flipper has gone out of reach.  Pure C, no I/O, no malloc, 8 bytes of
 * state; blehid includes it, tests/leash tests it on the PC.
 *
 * Phones change their advertising address all the time, so watching a
 * phone's advertisements cannot work.  What works is the link of a
 * bonded phone (the one blehid pairs with): the controller reports its
 * loss, and while it lasts it reports its RSSI.
 *
 *	connect		a link starts; nothing is armed until it is encrypted,
 *			so a stranger that connects and never pairs rings
 *			nothing
 *	encrypted	the bonded phone: armed
 *	down(reason)	the link ended: warn when armed and the reason is
 *			"out of reach" (0x08 supervision timeout, 0x22 LMP
 *			response timeout, 0x3E failed to establish); not
 *			when the phone or we ended it on purpose (0x13, 0x14,
 *			0x15, 0x16): turning Bluetooth off on the phone is
 *			not losing it
 *	rssi(dBm, secs)	a reading `secs` after the last; a smoothed value
 *			(3/4 old + 1/4 new) below `thr` for `grace` seconds
 *			warns once ("far"); back above thr + 5 it says "near"
 *			(once, after a "far")
 * thr 0: no RSSI rule, only the loss of the link.
 */
#ifndef LEASH_H
#define LEASH_H

#define LSH_NONE	0
#define LSH_WARN	1	/* ring now */
#define LSH_NEAR	2	/* the phone is back in range */

struct leash {
	signed char thr;	/* dBm, e.g. -85; 0: off */
	unsigned char grace;	/* seconds below thr before the warning */
	signed char avg;
	unsigned char have, armed, warned;
	unsigned char below;	/* seconds below thr so far (to 251) */
};

static void lsh_init(struct leash *l, int thr, int grace)
{
	l->thr = (signed char) (thr > 0 || thr < -120 ? 0 : thr);
	l->grace = (unsigned char) (grace < 1 ? 1 : grace > 250 ? 250 : grace);
	l->avg = 0;
	l->have = l->armed = l->warned = 0;
	l->below = 0;
}

static void lsh_connect(struct leash *l)
{
	l->have = l->armed = l->warned = 0;
	l->below = 0;
}

static void lsh_encrypted(struct leash *l)
{
	l->armed = 1;
}

/* The link ended.  LSH_WARN: ring (not when an RSSI warning rings already). */
static int lsh_down(struct leash *l, int reason)
{
	int w = l->armed && !l->warned
		&& (reason == 0x08 || reason == 0x22 || reason == 0x3E);

	lsh_connect(l);
	return w ? LSH_WARN : LSH_NONE;
}

static int lsh_rssi(struct leash *l, int dbm, int secs)
{
	if (!l->armed || l->thr == 0 || dbm >= 0 || dbm < -127) return LSH_NONE;
	if (!l->have) {
		l->avg = (signed char) dbm;
		l->have = 1;
	} else
		l->avg = (signed char) ((3 * l->avg + dbm) / 4);
	if (l->avg < l->thr) {
		if (l->below < 250) l->below = (unsigned char) (l->below + secs);
		if (l->below >= l->grace && !l->warned) {
			l->warned = 1;
			return LSH_WARN;
		}
	} else if (l->avg > l->thr + 5) {
		l->below = 0;
		if (l->warned) {
			l->warned = 0;
			return LSH_NEAR;
		}
	}
	return LSH_NONE;
}

#endif
