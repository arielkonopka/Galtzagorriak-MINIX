/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests of src/lib/sprite: the blit modes, mirroring, clipping by the
 * canvas, 16x16 sprites and the collisions. */
#include <stdio.h>
#include <string.h>
#include "sprite.h"

static int fails, total;
#define CHECK(c) do { total++; if (!(c)) { fails++; \
	printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

#define CW 32
#define CH 20
static unsigned char cv[CH][CW];

static void put(void *ctx, int x, int y, int on)
{
	(void) ctx;
	if (x < 0 || y < 0 || x >= CW || y >= CH) return;	/* clips */
	cv[y][x] = (unsigned char) (on != 0);
}
static int get(void *ctx, int x, int y)
{
	(void) ctx;
	if (x < 0 || y < 0 || x >= CW || y >= CH) return 0;
	return cv[y][x];
}
static const SprCanvas canvas = { put, get, 0 };
static const SprCanvas noget = { put, 0, 0 };

/* An arrow with a one-pixel hole and a mask that owns a 6x6 box. */
static const uint8_t arrow_b[8] = {
	0x18, 0x3C, 0x7E, 0xFF, 0x18, 0x18, 0x18, 0x00 };
static const uint8_t arrow_m[8] = {
	0x3C, 0x7E, 0xFF, 0xFF, 0x3C, 0x3C, 0x3C, 0x00 };
static const Sprite arrow = { 8, 8, arrow_b, 0 };
static const Sprite arrowm = { 8, 8, arrow_b, arrow_m };

/* 16 x 16: a frame with a dot, two bytes a row. */
static uint8_t big_b[32];
static Sprite big = { 16, 16, big_b, 0 };

static int count(void)
{
	int x, y, n = 0;

	for (y = 0; y < CH; y++) for (x = 0; x < CW; x++) n += cv[y][x];
	return n;
}

int main(void)
{
	int i;

	/* COPY with no mask: the whole box, ink and blanks */
	memset(cv, 1, sizeof cv);
	spr_draw(&arrow, 2, 3, SPR_COPY, &canvas);
	CHECK(cv[3][5] == 1 && cv[3][2] == 0);	/* ink; blank copied as 0 */
	CHECK(cv[10][9] == 0);			/* last row blank, box 8x8 */
	CHECK(cv[2][2] == 1 && cv[3][10] == 1);	/* outside untouched */

	/* COPY with a mask: blanks outside the mask stay as they were */
	memset(cv, 1, sizeof cv);
	spr_draw(&arrowm, 0, 0, SPR_COPY, &canvas);
	CHECK(cv[0][2] == 0);			/* in the mask, no ink: cleared */
	CHECK(cv[0][0] == 1);			/* outside the mask: kept */
	CHECK(cv[0][3] == 1);			/* ink */

	/* OR leaves the rest alone; ERASE clears only ink */
	memset(cv, 0, sizeof cv);
	spr_draw(&arrow, 0, 0, SPR_OR, &canvas);
	CHECK(count() == 2 + 4 + 6 + 8 + 2 + 2 + 2);
	i = count();
	spr_draw(&arrow, 0, 0, SPR_ERASE, &canvas);
	CHECK(count() == 0 && i == 26);

	/* XOR twice is the identity; without get it does nothing */
	memset(cv, 0, sizeof cv);
	cv[1][1] = 1;
	spr_draw(&arrow, 0, 0, SPR_XOR, &canvas);
	CHECK(count() > 0);
	spr_draw(&arrow, 0, 0, SPR_XOR, &canvas);
	CHECK(count() == 1 && cv[1][1] == 1);
	spr_draw(&arrow, 0, 0, SPR_XOR, &noget);
	CHECK(count() == 1);

	/* mirroring: FLIPY puts the stem on top, FLIPX mirrors a lopsided one */
	memset(cv, 0, sizeof cv);
	spr_draw(&arrow, 0, 0, SPR_OR | SPR_FLIPY, &canvas);
	CHECK(cv[0][3] == 0 && cv[7][3] == 1 && cv[3][3] == 1 && cv[4][3] == 1);
	CHECK(spr_ink(&arrow, 3, 0, 0) == 1 && spr_ink(&arrow, 3, 7, SPR_FLIPY) == 1);
	CHECK(spr_ink(&arrow, 3, 7, 0) == 0);
	{
		static const uint8_t l_b[8] = { 0x80, 0x80, 0x80, 0xF0, 0, 0, 0, 0 };
		static const Sprite el = { 8, 8, l_b, 0 };

		CHECK(spr_ink(&el, 0, 0, 0) == 1 && spr_ink(&el, 7, 0, 0) == 0);
		CHECK(spr_ink(&el, 7, 0, SPR_FLIPX) == 1 && spr_ink(&el, 0, 0, SPR_FLIPX) == 0);
	}

	/* drawing off the canvas is clipped by put (no crash, sanitizers on) */
	spr_draw(&arrow, -5, -5, SPR_COPY, &canvas);
	spr_draw(&arrow, CW - 3, CH - 3, SPR_COPY, &canvas);
	CHECK(1);

	/* 16 x 16 */
	memset(big_b, 0, sizeof big_b);
	big_b[0] = 0xFF; big_b[1] = 0xFF;		/* top row */
	big_b[2 * 15] = 0xFF; big_b[2 * 15 + 1] = 0xFF;	/* bottom row */
	big_b[2 * 8 + 1] = 0x01;			/* a dot at (15, 8) */
	memset(cv, 0, sizeof cv);
	spr_draw(&big, 4, 2, SPR_OR, &canvas);
	CHECK(cv[2][4] == 1 && cv[2][19] == 1 && cv[17][4] == 1 && cv[17][19] == 1);
	CHECK(cv[10][19] == 1 && cv[10][18] == 0);
	CHECK(count() == 16 + 16 + 1);
	memset(cv, 0, sizeof cv);
	spr_draw(&big, 4, 2, SPR_OR | SPR_FLIPX, &canvas);
	CHECK(cv[10][4] == 1 && cv[10][19] == 0);

	/* collisions */
	CHECK(spr_box(&arrow, 0, 0, &arrow, 7, 7) == 1);
	CHECK(spr_box(&arrow, 0, 0, &arrow, 8, 0) == 0);
	CHECK(spr_box(&arrow, 0, 0, &big, 7, 7) == 1);
	/* boxes overlap, ink does not: the arrow's blank corner vs. another */
	CHECK(spr_hit(&arrow, 0, 0, &arrow, 6, 0) == 1);	/* wings touch */
	CHECK(spr_hit(&arrow, 0, 0, &arrow, 7, 4) == 0);	/* box, no ink */
	CHECK(spr_box(&arrow, 0, 0, &arrow, 7, 4) == 1);
	CHECK(spr_hit(&arrow, 0, 0, &arrow, 0, 7) == 0);	/* blank row */
	CHECK(spr_hit(&arrow, 0, 0, &big, 0, 0) == 1);
	CHECK(spr_hit(&arrow, 20, 0, &big, 0, 0) == 0);
	CHECK(spr_at(&arrow, 10, 10, 13, 10) == 1 && spr_at(&arrow, 10, 10, 10, 10) == 0);
	CHECK(spr_at(&arrow, 10, 10, 9, 10) == 0);

	printf("%d checks, %d failed\n", total, fails);
	return fails != 0;
}
