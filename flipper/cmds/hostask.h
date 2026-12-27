/* hostask - may the connected host have the keyboard? (#733, the user's
 * wish 2026-12-22).  Pairing is Just Works and CPU2's stack accepts it
 * without asking us, so the question comes after it: until the user says
 * OK on the Flipper's screen, a new host gets no report at all, and with
 * Back its bond is removed and the link ended.
 *
 * Pure C, no I/O, no malloc; blehid includes it, tests/hostask tests it on
 * the PC.  The caller asks ha_judge() while a host is connected and not
 * trusted:
 *	an allowed bond (a line of /etc/flipper/bt.list without " new"), and
 *	the link encrypted		-> trust it
 *	a bond that is not allowed	-> ask about it
 *	no bond, but the host is encrypted or listens to the reports for
 *	HA_LATE seconds (a host that never pairs, a pairing that never
 *	ends, a private address the stack does not resolve)
 *					-> ask about this link
 * Which bond is the link's: the one with its address, or with the identity
 * the stack finds for its private address (phones).  Only such a bond is
 * removed after a no (h->mine).  Without an identity a bond that came after
 * the link's start may be asked about, but a no only ends the link: the
 * bond stays " new", so it is not allowed either.
 * A bonded host that pairs again (the stack's "bond lost") is asked about
 * before the stack may go on.
 */
#ifndef HOSTASK_H
#define HOSTASK_H

#define HA_MAX		10	/* bonds looked at */
#define HA_LATE		10	/* seconds before a link without a bond is asked about */

#define HA_WAIT		0	/* ha_judge(): nothing yet */
#define HA_TRUST	1	/*   the host may have the reports */
#define HA_ASK		2	/*   show the question (h->addr) */

/* what a question is about (h->why) */
#define HA_BOND		1	/* a new bond */
#define HA_AGAIN	2	/* a bonded host pairs again */
#define HA_LINK		3	/* a host without a bond */

/* ha_answer(): what to do */
#define HA_ALLOW	1	/* h->addr is allowed from now on */
#define HA_REBOND	2	/* let the stack pair again */
#define HA_FORGET	4	/* remove h->addr's bond */
#define HA_END		8	/* end the link */

struct hostask {
	unsigned char peer[7];	/* the link's: type, address (as on the air) */
	unsigned char addr[7];	/* the question's */
	unsigned char up, enc, trust;
	unsigned char why;	/* the open question, 0: none */
	unsigned char old;	/* it was about a link that has gone */
	unsigned char mine;	/* HA_BOND: the bond is surely the link's */
	unsigned char nwas;
	unsigned char was[HA_MAX][7];	/* the bonds before the link */
};

static int ha_same(const unsigned char *a, const unsigned char *b)
{
	int i;

	for (i = 0; i < 7; i++) if (a[i] != b[i]) return 0;
	return 1;
}

static void ha_copy(unsigned char *d, const unsigned char *s)
{
	int i;

	for (i = 0; i < 7; i++) d[i] = s[i];
}

/* A link ends (or starts: the last one has gone).  A question about a new
 * bond stays, the bond does too; one about the link has no answer now. */
static void ha_down(struct hostask *h)
{
	h->up = h->enc = h->trust = 0;
	if (h->why != 0) h->old = 1;
}

/* b, n: the bonds before this link. */
static void ha_connect(struct hostask *h, const unsigned char *peer,
			unsigned char b[][7], int n)
{
	ha_down(h);
	ha_copy(h->peer, peer);
	h->peer[0] &= 1;	/* 2, 3: an identity the controller resolved */
	for (h->nwas = 0; (int) h->nwas < n && h->nwas < HA_MAX; h->nwas++)
		ha_copy(h->was[h->nwas], b[h->nwas]);
	h->up = 1;
}

/* The link's address is a resolvable private one: the stack may know whose. */
static int ha_private(const struct hostask *h)
{
	return h->peer[0] == 1 && (h->peer[6] & 0xC0) == 0x40;
}

/* The stack: a bonded host wants to pair again.  1: show the question. */
static int ha_again(struct hostask *h)
{
	h->trust = 0;
	if (!h->up || h->why != 0) return 0;	/* one at a time: it waits */
	h->why = HA_AGAIN;
	h->old = 0;
	ha_copy(h->addr, h->peer);
	return 1;
}

/* n bonds (< 0: the stack did not say), ok: bit i, bond i is allowed;
 * known: the stack finds the link's address among its bonds (private
 * addresses too); id: the identity address (6 bytes) it finds for the
 * link's private one, or 0; listens: the host turned a report on; secs
 * since the link's start. */
static int ha_judge(struct hostask *h, unsigned char b[][7], int n,
			unsigned ok, int known, const unsigned char *id,
			int listens, long secs)
{
	int i, j, own = -1, came = -1, ncame = 0;

	if (!h->up || h->trust || h->why != 0) return HA_WAIT;
	if (h->enc) {
		for (i = 0; i < n; i++)
			if (ha_same(b[i], h->peer)) own = i;
		if (own >= 0) id = 0;		/* the address itself */
		for (i = 0; i < n; i++) {
			if (id != 0) {
				for (j = 0; j < 6 && b[i][1 + j] == id[j]; j++) ;
				/* public and random alike: the one not allowed */
				if (j == 6 && (own < 0 || !(ok >> i & 1))) own = i;
			}
			if (ok >> i & 1) continue;
			for (j = 0; j < h->nwas && !ha_same(b[i], h->was[j]); j++) ;
			if (j == h->nwas) {
				came = i;
				ncame++;
			}
		}
		h->mine = own >= 0 && !(ok >> own & 1);
		/* a private address can be copied from the air: with a new
		 * bond since the link's start it proves nothing */
		if (own >= 0 && !h->mine && (id == 0 || ncame == 0)) {
			h->trust = 1;
			return HA_TRUST;
		}
		if (!h->mine) own = ncame == 1 ? came : -1;
		if (own >= 0) {
			h->why = HA_BOND;
			h->old = 0;
			ha_copy(h->addr, b[own]);
			return HA_ASK;
		}
		if (known && n > 0 && n < HA_MAX
		    && (ok & ((1U << n) - 1)) == (1U << n) - 1) {
			h->trust = 1;			/* all are allowed */
			return HA_TRUST;
		}
	}
	if ((h->enc || listens) && secs >= HA_LATE) {
		h->why = HA_LINK;
		h->old = 0;
		ha_copy(h->addr, h->peer);
		return HA_ASK;
	}
	return HA_WAIT;
}

/* The question's answer: what to do.  No answer in time is a no. */
static int ha_answer(struct hostask *h, int yes)
{
	int why = h->why, old = h->old, r = 0;

	h->why = h->old = 0;
	if (why == HA_BOND) {
		if (yes) {		/* ha_judge() trusts it next */
			if (h->up && !old && !h->mine) h->trust = 1;
			return HA_ALLOW;
		}
		if (h->mine) r = HA_FORGET;
		if (h->up && !h->trust && !old) r |= HA_END;
		return r;
	}
	if (old || !h->up) return 0;
	if (!yes) return HA_END;
	if (why == HA_AGAIN) return HA_REBOND;
	h->trust = 1;				/* this link only */
	return 0;
}

#endif
