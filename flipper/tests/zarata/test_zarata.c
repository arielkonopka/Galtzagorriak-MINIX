/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests of src/lib/zarata: the ZRS1 header, the /dev/subghz line, and
 * the delay portrait (positions, scale, the ring). */
#include <stdio.h>
#include <string.h>
#include "zaratacore.h"

static int fails, total;
#define CHECK(c) do { total++; if (!(c)) { fails++; \
	printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static void header(void)
{
	struct zr_head h, g;
	uint8_t b[ZR_HDR];

	h.freq = 433920000UL; h.interval_ms = 33; h.flags = 0;
	h.start = 1765750000UL;
	zr_head_put(b, &h);
	CHECK(memcmp(b, "ZRS1", 4) == 0);
	CHECK(b[4] == 0x00 && b[5] == 0x18 && b[6] == 0xDD && b[7] == 0x19);
	CHECK(b[8] == 33 && b[9] == 0);		/* little endian */
	CHECK(zr_head_get(b, ZR_HDR, &g) == 1);
	CHECK(g.freq == h.freq && g.interval_ms == 33 && g.start == h.start);
	CHECK(zr_head_get(b, ZR_HDR - 1, &g) == 0);	/* cut short */
	b[3] = '2';
	CHECK(zr_head_get(b, ZR_HDR, &g) == 0);		/* another version */
	CHECK(zr_count(0) == 0 && zr_count(15) == 0 && zr_count(16) == 0);
	CHECK(zr_count(16 + 1000) == 1000);
}

static void sample_and_line(void)
{
	int v = 99;
	const char *l = "rssi=-92 peak=-41 freq=433919830\n";

	CHECK(zr_sample(-92) == -92 && zr_sample(5) == 0);
	CHECK(zr_sample(-200) == -127 && zr_sample(-128) == -127);
	CHECK(zr_parse(l, (int) strlen(l), &v) == 1 && v == -92);
	l = "rssi=7 peak=7 freq=1\n";
	CHECK(zr_parse(l, (int) strlen(l), &v) == 1 && v == 7);
	l = "off freq=433919830\n";
	CHECK(zr_parse(l, (int) strlen(l), &v) == 0);
	l = "rssi=- peak=1\n";
	CHECK(zr_parse(l, (int) strlen(l), &v) == 0);
	l = "rssi=-9";			/* cut: still a number */
	CHECK(zr_parse(l, (int) strlen(l), &v) == 1 && v == -9);
}

static void portrait(void)
{
	struct zr_live l;
	int i, x, y, k;
	int8_t v;

	zr_live_init(&l);
	CHECK(zr_live_xy(&l, 0, 1, 64, 40, &x, &y) == 0);	/* empty */
	zr_live_push(&l, ZR_NODATA);
	CHECK(l.n == 0);					/* skipped */
	zr_live_push(&l, -90);
	zr_live_push(&l, -60);
	CHECK(l.n == 2 && l.lo == -90 && l.hi == -60);
	CHECK(zr_live_get(&l, 0, &v) && v == -60);
	CHECK(zr_live_get(&l, 1, &v) && v == -90);
	CHECK(!zr_live_get(&l, 2, &v));
	/* newest -60 on the vertical (top), the older -90 on the horizontal
	 * (left): the point is the top left corner */
	CHECK(zr_live_xy(&l, 0, 1, 64, 40, &x, &y) == 1);
	CHECK(x == 0 && y == 0);
	CHECK(zr_live_xy(&l, 0, 2, 64, 40, &x, &y) == 0);	/* no x(k+2) */

	/* a flat series is centred in a box 8 dB wide, never divided by 0 */
	zr_live_init(&l);
	for (i = 0; i < 5; i++) zr_live_push(&l, -80);
	CHECK(zr_live_xy(&l, 0, 1, 64, 40, &x, &y) == 1);
	CHECK(x >= 0 && x < 64 && y >= 0 && y < 40);
	CHECK(x > 20 && x < 44 && y > 12 && y < 28);

	/* the ring keeps the last ZR_RING readings; the scale follows them */
	zr_live_init(&l);
	zr_live_push(&l, -20);			/* an outlier that leaves */
	for (i = 0; i < ZR_RING; i++) zr_live_push(&l, (int8_t) (-100 + i % 10));
	CHECK(l.n == ZR_RING && l.hi == -91 && l.lo == -100);
	for (k = 0; k + 3 < ZR_RING; k++) {
		CHECK(zr_live_xy(&l, k, 3, 128, 48, &x, &y) == 1);
		CHECK(x >= 0 && x < 128 && y >= 0 && y < 48);
	}

	/* spread: a slow ramp has a small step at tau 1 and a bigger at 8 */
	zr_live_init(&l);
	for (i = 0; i < 100; i++) zr_live_push(&l, (int8_t) (-100 + i / 2));
	CHECK(zr_live_spread(&l, 1) < zr_live_spread(&l, 8));
	CHECK(zr_live_spread(&l, 99) == 0);		/* too few pairs */
	CHECK(zr_live_spread(&l, 8) == 4 * 16);		/* 8 steps of 1/2 dB */
}

static void survey(void)
{
	struct zr_head2 h, g;
	struct zr_rec r, q;
	struct zr_hist hi;
	uint8_t b[ZR_HDR], rb[ZR2_REC];
	int i, v;
	const char *l = "soc=87 mv=3912 ma=-6 avg=-5 temp=243 flags=0x0181 usb=0 chg=1";

	h.freq = 868300000UL; h.period_s = 600; h.window_s = 10; h.start = 1765750000UL;
	zr_head2_put(b, &h);
	CHECK(memcmp(b, "ZRS2", 4) == 0 && b[8] == 0x58 && b[9] == 0x02);
	CHECK(b[10] == 10 && b[11] == ZR2_REC);
	CHECK(zr_head2_get(b, ZR_HDR, &g) && g.freq == h.freq && g.period_s == 600 &&
	      g.window_s == 10 && g.start == h.start);
	b[11] = 9;				/* another record size: not ours */
	CHECK(!zr_head2_get(b, ZR_HDR, &g));
	CHECK(zr_count2(16 + 8 * 5 + 3) == 5 && zr_count2(10) == 0);
	{ struct zr_head x; uint8_t c[ZR_HDR]; zr_head2_put(c, &h);
	  CHECK(!zr_head_get(c, ZR_HDR, &x)); }	/* a ZRS1 reader refuses ZRS2 */

	/* the levels of a window: 100 readings, -100 .. -1 */
	zr_hist_clear(&hi);
	for (i = 0; i < 100; i++) zr_hist_add(&hi, (int8_t) (-100 + i));
	zr_hist_add(&hi, ZR_NODATA);		/* not counted */
	CHECK(hi.n == 100);
	memset(&r, 0, sizeof r);
	CHECK(zr_hist_sum(&hi, &r) == 1);
	CHECK(r.min == -100 && r.max == -1 && r.p10 == -91 && r.med == -51 && r.p90 == -11);
	CHECK((r.flags & ZR2_F_NONE) == 0);
	/* one level only: every figure is it */
	zr_hist_clear(&hi);
	for (i = 0; i < 7; i++) zr_hist_add(&hi, -83);
	zr_hist_sum(&hi, &r);
	CHECK(r.min == -83 && r.p10 == -83 && r.med == -83 && r.p90 == -83 && r.max == -83);
	/* the strongest possible, 0 dBm, and the weakest, -127 */
	zr_hist_clear(&hi);
	zr_hist_add(&hi, 0); zr_hist_add(&hi, -127);
	zr_hist_sum(&hi, &r);
	CHECK(r.min == -127 && r.max == 0);
	/* an empty window */
	zr_hist_clear(&hi);
	memset(&r, 0, sizeof r);
	CHECK(zr_hist_sum(&hi, &r) == 0 && r.med == -128 && (r.flags & ZR2_F_NONE));

	/* a record in 8 bytes and back */
	r.min = -100; r.p10 = -95; r.med = -90; r.p90 = -80; r.max = -40;
	r.temp_half = zr_temp_half(243); r.mv8 = zr_mv_enc(3912); r.flags = ZR2_F_CHG;
	zr_rec_put(rb, &r);
	zr_rec_get(rb, &q);
	CHECK(memcmp(&q, &r, sizeof r) == 0);
	CHECK(zr_temp_half(243) == 49 && zr_temp_half(-30) == -6 && zr_temp_half(2000) == 127);
	CHECK(zr_temp_half(-2000) == -128 && zr_temp_half(0) == 0 && zr_temp_half(24) == 5);
	CHECK(zr_mv_dec(zr_mv_enc(3912)) == 3912 && zr_mv_enc(2000) == 0 && zr_mv_enc(9999) == 255);

	/* /dev/power */
	CHECK(zr_key(l, (int) strlen(l), "temp=", &v) && v == 243);
	CHECK(zr_key(l, (int) strlen(l), "mv=", &v) && v == 3912);
	CHECK(zr_key(l, (int) strlen(l), "chg=", &v) && v == 1);
	CHECK(zr_key(l, (int) strlen(l), "ma=", &v) && v == -6);
	CHECK(!zr_key(l, (int) strlen(l), "nothing=", &v));
}

int main(void)
{
	survey();
	header();
	sample_and_line();
	portrait();
	printf("zarata: %d checks, %d failed\n", total, fails);
	return fails != 0;
}
