/* bleown routing: blehid (peripheral) and blekbd (central) at once;
 * blehid and Zarata's bridge on one host's link. */
#include <stdio.h>
#include <string.h>
#include "bleown.h"

static int fails;
#define T(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, \
		__LINE__, #c); fails++; } } while (0)

static unsigned route(struct bo *b, const unsigned char *e, int n)
{
	return bo_route(b, e, n);
}

static void cmd(struct bo *b, int cl, unsigned op, int par)
{
	unsigned char p[6] = { 0x01, (unsigned char) op, (unsigned char) (op >> 8), 1, (unsigned char) par };

	T(bo_cmd(b, cl, p, 5) == 0);
}

int main(void)
{
	struct bo b;
	int hid, kbd, scn;
	unsigned short h[4];
	/* command complete of 0x0C03 (opcode 03 0C): status 0 */
	unsigned char cc_reset[] = { 0x04, 0x0E, 4, 1, 0x81, 0xFC, 0 };	/* not discoverable */
	unsigned char cc_scan[] = { 0x04, 0x0E, 4, 1, 0x0C, 0x20, 0 };
	/* command status of 0xFC9C (opcode 9C FC) */
	unsigned char cs_create[] = { 0x04, 0x0F, 4, 0, 1, 0x9C, 0xFC };
	/* LE connection complete: status 0, handle 0x0041, role 0 (central) */
	unsigned char conn_c[] = { 0x04, 0x3E, 19, 0x01, 0, 0x41, 0x00, 0 };
	/* a host connects to us: handle 0x0042, role 1 */
	unsigned char conn_p[] = { 0x04, 0x3E, 19, 0x01, 0, 0x42, 0x00, 1 };
	/* notification (ACI 0x0C0F) on handle 0x0041 / a write on 0x0042 */
	unsigned char note_c[] = { 0x04, 0xFF, 8, 0x0F, 0x0C, 0x41, 0x00, 0x2A, 0, 1, 1 };
	unsigned char wr_p[] = { 0x04, 0xFF, 8, 0x0C, 0x0C, 0x42, 0x00, 0x2A, 0, 1, 1 };
	unsigned char adv[] = { 0x04, 0x3E, 12, 0x02, 1, 0, 1, 2, 3, 4, 5, 6, 7 };
	unsigned char disc_c[] = { 0x04, 0x05, 4, 0, 0x41, 0x00, 0x13 };
	unsigned char disc_p[] = { 0x04, 0x05, 4, 0, 0x42, 0x00, 0x13 };
	unsigned char gapend[] = { 0x04, 0xFF, 5, 0x07, 0x04, 1, 0, 0 };
	unsigned char reset[] = { 0x01, 0x03, 0x0C, 0 };
	unsigned char ev[7];

	bo_init(&b);
	hid = bo_add(&b, BO_PERIPH);
	kbd = bo_add(&b, BO_CENTRAL);
	scn = bo_add(&b, BO_CENTRAL);
	T(hid == 0 && kbd == 1 && scn == 2);

	/* answers go to the one who asked, also when interleaved */
	cmd(&b, hid, 0xFC81, 0);
	cmd(&b, kbd, 0x200C, 1);
	T(route(&b, cc_scan, sizeof cc_scan) == 1u << kbd);
	T(route(&b, cc_reset, sizeof cc_reset) == 1u << hid);
	T(route(&b, cc_reset, sizeof cc_reset) == 0);	/* nobody waits */

	/* kbd connects out, hid gets a host */
	cmd(&b, kbd, 0xFC9C, 0);
	T(route(&b, cs_create, sizeof cs_create) == 1u << kbd);
	T(route(&b, conn_c, sizeof conn_c) == 1u << kbd);
	T(route(&b, conn_p, sizeof conn_p) == 1u << hid);
	T(route(&b, note_c, sizeof note_c) == 1u << kbd);
	T(route(&b, wr_p, sizeof wr_p) == 1u << hid);
	T(bo_links(&b, kbd) && bo_links(&b, hid));

	/* a reset by the third client is refused while others have links */
	T(bo_cmd(&b, scn, reset, 4) == 1);
	bo_refusal(reset, ev);
	T(ev[1] == 0x0F && ev[3] == 0x0C && ev[5] == 0x03 && ev[6] == 0x0C);

	/* advertising reports: only to the scanners */
	cmd(&b, scn, 0xFC97, 0);
	T(route(&b, adv, sizeof adv) == ((1u << scn) | (1u << kbd)));	/* kbd scanned too (0x200C) */
	T(route(&b, gapend, sizeof gapend) != 0);
	T(route(&b, adv, sizeof adv) == 0);

	/* a link of an unknown handle goes nowhere */
	note_c[5] = 0x77;
	T(route(&b, note_c, sizeof note_c) == 0);

	/* disconnection: to the owner, the handle is free */
	T(route(&b, disc_c, sizeof disc_c) == 1u << kbd);
	T(route(&b, disc_c, sizeof disc_c) == 0);
	T(!bo_links(&b, kbd));
	T(bo_cmd(&b, scn, reset, 4) == 1);	/* hid still has its host */
	T(route(&b, disc_p, sizeof disc_p) == 1u << hid);
	T(bo_cmd(&b, scn, reset, 4) == 1);	/* no links, but others are there */

	/* a client that goes: its links are handed back to be ended */
	cmd(&b, kbd, 0xFC9C, 0);
	T(route(&b, conn_c, sizeof conn_c) == 1u << kbd);
	T(bo_drop(&b, kbd, h, 4) == 1 && h[0] == 0x41);
	T(route(&b, note_c, sizeof note_c) == 0);
	T(bo_add(&b, BO_CENTRAL) == kbd);
	T(bo_add(&b, BO_CENTRAL) == 3);
	T(bo_add(&b, BO_CENTRAL) == -1);

	/* two peripherals (Teklatua's blehid and Zarata's bridge) share a
	 * host's link; a peripheral that joins later shares it too */
	{
		struct bo c;
		int k, z, z2;
		unsigned char pair[] = { 0x04, 0xFF, 5, 0x01, 0x04, 0x42, 0x00, 0 };

		bo_init(&c);
		k = bo_add(&c, BO_PERIPH);
		T(route(&c, conn_p, sizeof conn_p) == 1u << k);
		z = bo_add(&c, BO_PERIPH);
		T(route(&c, wr_p, sizeof wr_p) == ((1u << k) | (1u << z)));
		T(route(&c, pair, sizeof pair) == ((1u << k) | (1u << z)));
		T(bo_links(&c, z));
		/* the bridge leaves: the link stays, it is the keyboard's */
		T(bo_drop(&c, z, h, 4) == 0);
		T(route(&c, wr_p, sizeof wr_p) == 1u << k);
		/* both there when the host comes */
		z2 = bo_add(&c, BO_PERIPH);
		T(route(&c, disc_p, sizeof disc_p) == ((1u << k) | (1u << z2)));
		T(route(&c, conn_p, sizeof conn_p) == ((1u << k) | (1u << z2)));
		/* the last one leaving ends it */
		T(bo_drop(&c, k, h, 4) == 0);
		T(bo_drop(&c, z2, h, 4) == 1 && h[0] == 0x42);
		T(route(&c, wr_p, sizeof wr_p) == 0);
		/* a reset is for the one alone (blehid -S at boot) */
		z = bo_add(&c, BO_PERIPH);
		T(bo_cmd(&c, z, reset, 4) == 0);
		k = bo_add(&c, BO_PERIPH);
		T(bo_cmd(&c, z, reset, 4) == 1);
	}

	printf(fails ? "bleown: %d failures\n" : "bleown: all ok\n", fails);
	return fails != 0;
}
