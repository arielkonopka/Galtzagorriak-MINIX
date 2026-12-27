/* make -C tests/hostask test (#733): who may have the keyboard
 * (cmds/hostask.h). */
#include <stdio.h>
#include <string.h>
#include "../../cmds/hostask.h"

static int fails;
#define CHECK(c, why) do { if (!(c)) { printf("FAIL %s\n", why); fails++; } } while (0)

static unsigned char PC[7] = { 0, 1, 2, 3, 4, 5, 6 };
static unsigned char PHONE[7] = { 1, 9, 9, 9, 9, 9, 0xC9 };	/* its identity */
static unsigned char RPA[7] = { 1, 7, 7, 7, 7, 7, 0x47 };	/* on the air */
static unsigned char EVIL[7] = { 1, 6, 6, 6, 6, 6, 0xC6 };

static unsigned char b[HA_MAX][7];

static int nb = 2;			/* bonds before the link: b[0..nb-1] */
static const unsigned char *id;		/* the identity the stack finds, or 0 */

static void link_up(struct hostask *h, const unsigned char *a, int enc)
{
	ha_connect(h, a, b, nb);
	h->enc = (unsigned char) enc;
}

/* The host is on a private address, and there is an older bond nobody has
 * allowed (b[2], EVIL: a phone of another program, an old keyboard). */
static void private_address(struct hostask *h)
{
	unsigned char r[7];

	nb = 3;				/* PC, PHONE allowed, EVIL not */
	/* the stack says whose address it is: the allowed phone's */
	id = PHONE + 1;
	link_up(h, RPA, 1);
	CHECK(ha_judge(h, b, 3, 3, 1, id, 1, 1) == HA_TRUST && h->trust,
	      "allowed phone, another bond is new: no question");
	/* the new one's: that bond, and a no removes it */
	id = EVIL + 1;
	link_up(h, RPA, 1);
	CHECK(ha_judge(h, b, 3, 3, 1, id, 1, 1) == HA_ASK && h->why == HA_BOND
	      && ha_same(h->addr, EVIL), "its own bond is asked about");
	CHECK(ha_answer(h, 0) == (HA_FORGET | HA_END), "and removed");
	/* the link has gone before the answer: still its bond */
	link_up(h, RPA, 1);
	(void) ha_judge(h, b, 3, 3, 1, id, 1, 1);
	ha_down(h);
	CHECK(ha_answer(h, 0) == HA_FORGET, "removed after the link too");
	/* the stack does not say: only the link is asked about */
	id = 0;
	link_up(h, RPA, 1);
	CHECK(ha_judge(h, b, 3, 3, 1, id, 1, 1) == HA_WAIT && !h->trust,
	      "unknown whose: the old bond is not asked about");
	CHECK(ha_judge(h, b, 3, 3, 1, id, 1, HA_LATE) == HA_ASK
	      && h->why == HA_LINK && ha_same(h->addr, RPA), "the link is");
	CHECK(ha_answer(h, 0) == HA_END, "no: no bond is removed");
	link_up(h, RPA, 1);
	(void) ha_judge(h, b, 3, 3, 1, id, 1, HA_LATE);
	CHECK(ha_answer(h, 1) == 0 && h->trust, "yes: this link, no bond allowed");
	/* a copied private address of an allowed phone, but a new pairing */
	nb = 2;
	id = PHONE + 1;
	link_up(h, RPA, 1);
	CHECK(ha_judge(h, b, 3, 3, 1, id, 1, 1) == HA_ASK && !h->trust
	      && ha_same(h->addr, EVIL), "a new bond meanwhile: asked");
	CHECK(ha_answer(h, 0) == HA_END, "no: ended, the phone's bond stays");
	/* two new bonds: whose is not known */
	nb = 1;
	id = 0;
	link_up(h, RPA, 1);
	CHECK(ha_judge(h, b, 3, 1, 1, id, 1, 1) == HA_WAIT, "two new bonds: wait");
	CHECK(ha_judge(h, b, 3, 1, 1, id, 1, HA_LATE) == HA_ASK
	      && h->why == HA_LINK, "then the link");
	(void) ha_answer(h, 0);
	/* the same number, public and random: the one not allowed counts */
	nb = 3;
	memcpy(r, b[2], 7);
	memcpy(b[2], PHONE, 7);
	b[2][0] = 0;
	id = PHONE + 1;
	link_up(h, RPA, 1);
	CHECK(ha_judge(h, b, 3, 3, 1, id, 1, 1) == HA_ASK, "same number: asked");
	(void) ha_answer(h, 0);
	memcpy(b[2], r, 7);
	/* an identity that is in no bond proves nothing */
	id = r + 1;
	r[1] ^= 1;
	link_up(h, RPA, 1);
	CHECK(ha_judge(h, b, 3, 3, 1, id, 1, 1) == HA_WAIT && !h->trust,
	      "identity without a bond: no trust");
	CHECK(ha_private(h), "a resolvable private address");
	link_up(h, EVIL, 0);
	CHECK(!ha_private(h), "a static random one is not");
	link_up(h, PC, 0);
	CHECK(!ha_private(h), "nor a public one");
	nb = 2;
	id = 0;
}

int main(void)
{
	struct hostask h;
	unsigned char r[7];
	int i;

	memset(&h, 0, sizeof h);
	memcpy(b[0], PC, 7);
	memcpy(b[1], PHONE, 7);

	/* an allowed host comes back: trusted once encrypted, not before */
	link_up(&h, PC, 0);
	CHECK(ha_judge(&h, b, 2, 3, 1, id, 1, 1) == HA_WAIT, "not encrypted: wait");
	h.enc = 1;
	CHECK(ha_judge(&h, b, 2, 3, 1, id, 1, 1) == HA_TRUST && h.trust, "allowed host");
	CHECK(ha_judge(&h, b, 2, 0, 0, id, 1, 99) == HA_WAIT, "trusted: no question");
	/* a phone with a private address the stack resolves */
	link_up(&h, RPA, 1);
	CHECK(!h.trust, "a new link starts without trust");
	CHECK(ha_judge(&h, b, 2, 3, 1, id, 1, 1) == HA_TRUST, "private address");
	/* an identity address the controller resolved (type 3) */
	memcpy(r, PHONE, 7);
	r[0] = 3;
	link_up(&h, r, 1);
	CHECK(ha_judge(&h, b, 2, 3, 0, id, 1, 1) == HA_TRUST, "resolved identity");

	/* a new bond: asked, no trust before the answer */
	memcpy(b[2], EVIL, 7);
	link_up(&h, EVIL, 1);
	CHECK(ha_judge(&h, b, 3, 3, 1, id, 1, 1) == HA_ASK && h.why == HA_BOND
	      && ha_same(h.addr, EVIL) && !h.trust, "new bond: asked");
	CHECK(ha_judge(&h, b, 3, 3, 1, id, 1, 99) == HA_WAIT, "one question at a time");
	CHECK(ha_answer(&h, 0) == (HA_FORGET | HA_END) && !h.trust, "no: gone");
	link_up(&h, EVIL, 1);
	(void) ha_judge(&h, b, 3, 3, 1, id, 1, 1);
	CHECK(ha_answer(&h, 1) == HA_ALLOW, "yes: allowed");
	CHECK(ha_judge(&h, b, 3, 7, 1, id, 1, 1) == HA_TRUST, "then trusted");
	/* a new phone on a private address, no identity from the stack: the
	 * bond that came during the link; a no removes nothing */
	link_up(&h, RPA, 1);
	CHECK(ha_judge(&h, b, 3, 3, 1, id, 1, 1) == HA_ASK && ha_same(h.addr, EVIL),
	      "private address: the new bond is asked about");
	CHECK(ha_answer(&h, 0) == HA_END && !h.trust, "a guess: not removed");
	link_up(&h, RPA, 1);
	(void) ha_judge(&h, b, 3, 3, 1, id, 1, 1);
	CHECK(ha_answer(&h, 1) == HA_ALLOW && h.trust, "yes: allowed, one question");
	private_address(&h);
	memcpy(b[2], EVIL, 7);
	link_up(&h, EVIL, 1);
	CHECK(ha_judge(&h, b, 3, 3, 1, id, 1, 1) == HA_ASK, "new bond: asked");
	/* the host goes while the question shows; another one comes */
	ha_down(&h);
	link_up(&h, PC, 1);
	CHECK(ha_judge(&h, b, 3, 3, 1, id, 1, 1) == HA_WAIT, "waits for the answer");
	CHECK(ha_answer(&h, 0) == HA_FORGET, "the other link stays");
	CHECK(ha_judge(&h, b, 2, 3, 1, id, 1, 1) == HA_TRUST, "and is judged");

	/* no bond: a pairing that never ends, a host that never pairs */
	link_up(&h, EVIL, 1);
	CHECK(ha_judge(&h, b, 2, 3, 0, id, 1, HA_LATE - 1) == HA_WAIT, "still pairing");
	CHECK(ha_judge(&h, b, 2, 3, 0, id, 1, HA_LATE) == HA_ASK && h.why == HA_LINK,
	      "encrypted without a bond: asked");
	CHECK(ha_answer(&h, 0) == HA_END && !h.trust, "no: ended");
	link_up(&h, EVIL, 0);
	CHECK(ha_judge(&h, b, 2, 3, 0, id, 0, 99) == HA_WAIT, "it does not listen");
	CHECK(ha_judge(&h, b, 2, 3, 0, id, 1, 99) == HA_ASK, "it listens unpaired");
	CHECK(ha_answer(&h, 1) == 0 && h.trust, "yes: this link");
	link_up(&h, EVIL, 0);
	CHECK(!h.trust, "only that link");
	(void) ha_judge(&h, b, 2, 3, 0, id, 1, 99);
	link_up(&h, PC, 0);
	CHECK(ha_answer(&h, 1) == 0 && !h.trust, "a late yes is not the next link's");

	/* a bonded host pairs again */
	link_up(&h, PC, 1);
	(void) ha_judge(&h, b, 2, 3, 1, id, 1, 1);
	CHECK(ha_again(&h) == 1 && !h.trust && h.why == HA_AGAIN, "again: asked");
	CHECK(ha_judge(&h, b, 2, 3, 1, id, 1, 1) == HA_WAIT, "no trust meanwhile");
	CHECK(ha_answer(&h, 0) == HA_END, "no: ended, the old bond stays");
	link_up(&h, PC, 0);
	(void) ha_again(&h);
	CHECK(ha_answer(&h, 1) == HA_REBOND, "yes: pairs again");

	/* the stack does not answer, or has more bonds than we look at */
	link_up(&h, PC, 1);
	CHECK(ha_judge(&h, b, -1, 0, 0, id, 1, 1) == HA_WAIT, "no list: wait");
	for (i = 0; i < HA_MAX; i++) { memcpy(b[i], PC, 7); b[i][1] = (unsigned char) (50 + i); }
	link_up(&h, RPA, 1);
	CHECK(ha_judge(&h, b, HA_MAX, 0x3FF, 1, id, 1, 1) == HA_WAIT, "a full list proves nothing");

	printf("hostask: %d failure(s)\n", fails);
	return fails != 0;
}
