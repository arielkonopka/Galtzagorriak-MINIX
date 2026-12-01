/* make -C tests/leash test (#550): the phone leash's rule (cmds/leash.h). */
#include <stdio.h>
#include "../../cmds/leash.h"

static int bad;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); bad++; } } while (0)

int main(void)
{
	struct leash l;
	int i, r;

	/* the link lost out of reach rings, but only when bonded */
	lsh_init(&l, 0, 10);
	lsh_connect(&l);
	CHECK(lsh_down(&l, 0x08) == LSH_NONE);		/* never encrypted */
	lsh_connect(&l); lsh_encrypted(&l);
	CHECK(lsh_down(&l, 0x08) == LSH_WARN);
	CHECK(lsh_down(&l, 0x08) == LSH_NONE);		/* disarmed by the loss */
	lsh_connect(&l); lsh_encrypted(&l);
	CHECK(lsh_down(&l, 0x13) == LSH_NONE);		/* phone: user ended it */
	lsh_connect(&l); lsh_encrypted(&l);
	CHECK(lsh_down(&l, 0x16) == LSH_NONE);		/* we ended it */
	lsh_connect(&l); lsh_encrypted(&l);
	CHECK(lsh_down(&l, 0x22) == LSH_WARN);
	lsh_connect(&l); lsh_encrypted(&l);
	CHECK(lsh_down(&l, 0x3E) == LSH_WARN);

	/* thr 0: no RSSI rule */
	for (i = 0; i < 100; i++) CHECK(lsh_rssi(&l, -100, 2) == LSH_NONE);

	/* RSSI: -85 for 10 s */
	lsh_init(&l, -85, 10);
	lsh_connect(&l);
	CHECK(lsh_rssi(&l, -100, 2) == LSH_NONE);	/* not armed */
	lsh_encrypted(&l);
	for (i = 0, r = 0; i < 4; i++) r |= lsh_rssi(&l, -60, 2);
	CHECK(r == LSH_NONE);
	/* a short dip does not ring: the filter and the grace */
	CHECK(lsh_rssi(&l, -100, 2) == LSH_NONE);
	for (i = 0; i < 6; i++) lsh_rssi(&l, -60, 2);
	CHECK(l.below == 0);
	/* a lasting weak link rings once */
	for (i = 0, r = 0; i < 30; i++)
		if (lsh_rssi(&l, -100, 2) == LSH_WARN) r++;
	CHECK(r == 1);
	/* back above thr + 5: near, once */
	for (i = 0, r = 0; i < 12; i++)
		if (lsh_rssi(&l, -50, 2) == LSH_NEAR) r++;
	CHECK(r == 1);
	/* and it can ring again */
	for (i = 0, r = 0; i < 30; i++)
		if (lsh_rssi(&l, -100, 2) == LSH_WARN) r++;
	CHECK(r == 1);
	/* the loss after an RSSI warning does not ring twice */
	CHECK(lsh_down(&l, 0x08) == LSH_NONE);
	/* in the dead band (thr..thr+5) nothing flips */
	lsh_connect(&l); lsh_encrypted(&l);
	for (i = 0; i < 20; i++) CHECK(lsh_rssi(&l, -83, 2) == LSH_NONE);
	/* garbage readings (0, 127) are ignored */
	CHECK(lsh_rssi(&l, 0, 2) == LSH_NONE);
	CHECK(lsh_rssi(&l, 127, 2) == LSH_NONE);
	/* bad config is clamped */
	lsh_init(&l, 5, 0);
	CHECK(l.thr == 0 && l.grace == 1);

	printf(bad ? "%d failed\n" : "leash: ok\n", bad);
	return bad != 0;
}
