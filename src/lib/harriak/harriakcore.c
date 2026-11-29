/* SPDX-License-Identifier: GPL-3.0-or-later
 * harriakcore - the rules of Harriak.  See harriakcore.h. */
#include "harriakcore.h"

/* The stones as 3x3 masks, bit r*3+c.  Each turns around the middle cell. */
static const uint16_t shape[HAR_KINDS] = {
	0x010,	/* dot       . . . / . # . / . . . */
	0x030,	/* domino    . . . / . # # / . . . */
	0x038,	/* bar       . . . / # # # / . . . */
	0x0B0,	/* corner    . . . / . # # / . # . */
	0x011,	/* diagonal  # . . / . # . / . . . */
	0x0BA,	/* cross     . # . / # # # / . # . */
	0x1E8	/* bowl      . . . / # . # / # # # */
};
/* Odds out of 16: small stones come often, the big ones seldom. */
static const uint8_t weight[HAR_KINDS] = { 3, 3, 3, 3, 2, 1, 1 };

#define FULL ((uint16_t)((1u << HAR_W) - 1))

static uint16_t rnd(Harri *h, uint16_t n)
{
	return h->rng ? (uint16_t)(h->rng(h->rngctx, n) % n) : 0;
}

/* A random stone's mask, with the odds above; without an rng the table
 * order (so tests can predict it). */
static uint16_t pick(Harri *h)
{
	uint16_t r;
	int k;

	if (!h->rng) {
		k = h->seq++ % HAR_KINDS;
		return shape[k];
	}
	r = rnd(h, 16);
	for (k = 0; k < HAR_KINDS - 1; k++) {
		if (r < weight[k]) break;
		r = (uint16_t)(r - weight[k]);
	}
	return shape[k];
}

/* The mask turned a quarter clockwise: new[r][c] = old[2-c][r]. */
static uint16_t turn(uint16_t m)
{
	uint16_t n = 0;
	int r, c;

	for (r = 0; r < 3; r++)
		for (c = 0; c < 3; c++)
			if (m & (1u << ((2 - c) * 3 + r)))
				n |= (uint16_t)(1u << (r * 3 + c));
	return n;
}

/* Does the mask fit at (x, y): inside the walls and the floor, not on a
 * settled cell?  Nothing may be above the top. */
static int fits(const Harri *h, uint16_t m, int x, int y)
{
	int r, c;

	for (r = 0; r < 3; r++)
		for (c = 0; c < 3; c++) {
			if (!(m & (1u << (r * 3 + c)))) continue;
			if (x + c < 0 || x + c >= HAR_W) return 0;
			if (y + r < 0 || y + r >= HAR_H) return 0;
			if (h->rows[y + r] & (1u << (x + c))) return 0;
		}
	return 1;
}

/* Bring in the next stone at the top middle; 0 if it has no room. */
static int spawn(Harri *h)
{
	h->mask = h->nextmask;
	h->nextmask = pick(h);
	h->x = (HAR_W - 3) / 2;
	h->y = 0;
	return fits(h, h->mask, h->x, h->y);
}

void har_init(Harri *h, har_rng rng, void *rngctx)
{
	int i;

	for (i = 0; i < HAR_H; i++) h->rows[i] = 0;
	h->lines = 0;
	h->score = 0;
	h->seq = 0;
	h->state = HAR_PLAY;
	h->rng = rng;
	h->rngctx = rngctx;
	h->nextmask = pick(h);
	(void) spawn(h);
}

int har_move(Harri *h, int dx)
{
	if (h->state != HAR_PLAY || !fits(h, h->mask, h->x + dx, h->y))
		return 0;
	h->x = (int8_t)(h->x + dx);
	return 1;
}

int har_rotate(Harri *h)
{
	uint16_t m = turn(h->mask);
	static const int8_t kick[3] = { 0, 1, -1 };
	int i;

	if (h->state != HAR_PLAY) return 0;
	for (i = 0; i < 3; i++)
		if (fits(h, m, h->x + kick[i], h->y)) {
			h->mask = m;
			h->x = (int8_t)(h->x + kick[i]);
			return 1;
		}
	return 0;
}

static int popcount(uint16_t m)
{
	int n = 0;

	for (; m; m &= (uint16_t)(m - 1)) n++;
	return n;
}

/* Fix the stone into the pit, clear full rows, bring the next stone. */
static HarStep land(Harri *h)
{
	int r, c, y, n = 0;

	for (r = 0; r < 3; r++)
		for (c = 0; c < 3; c++)
			if (h->mask & (1u << (r * 3 + c)))
				h->rows[h->y + r] |= (uint16_t)(1u << (h->x + c));
	h->score += (uint32_t) popcount(h->mask);
	for (y = HAR_H - 1; y >= 0; ) {
		if (h->rows[y] == FULL) {
			int k;

			for (k = y; k > 0; k--) h->rows[k] = h->rows[k - 1];
			h->rows[0] = 0;
			n++;			/* same y again: it moved down */
		} else
			y--;
	}
	h->lines = (uint16_t)(h->lines + n);
	h->score += (uint32_t) (10 * n * n);
	if (!spawn(h)) {
		h->mask = 0;
		h->state = HAR_OVER;
		return HAR_DIED;
	}
	return n ? HAR_CLEARED : HAR_LOCKED;
}

HarStep har_step(Harri *h)
{
	if (h->state != HAR_PLAY) return HAR_NONE;
	if (fits(h, h->mask, h->x, h->y + 1)) {
		h->y++;
		return HAR_MOVED;
	}
	return land(h);
}

HarStep har_drop(Harri *h)
{
	if (h->state != HAR_PLAY) return HAR_NONE;
	while (fits(h, h->mask, h->x, h->y + 1)) h->y++;
	h->score += 1;			/* a little for the nerve */
	return land(h);
}

int har_cell(const Harri *h, int x, int y)
{
	int c = x - h->x, r = y - h->y;

	if (x < 0 || x >= HAR_W || y < 0 || y >= HAR_H) return 0;
	if (h->rows[y] & (1u << x)) return 1;
	if (h->state == HAR_PLAY && c >= 0 && c < 3 && r >= 0 && r < 3 &&
	    (h->mask & (1u << (r * 3 + c))))
		return 2;
	return 0;
}

int har_next_cell(const Harri *h, int c, int r)
{
	return c >= 0 && c < 3 && r >= 0 && r < 3 &&
		(h->nextmask & (1u << (r * 3 + c))) != 0;
}

int har_level(const Harri *h)
{
	return h->lines / 4;
}

int har_period_ms(const Harri *h)
{
	int p = 600 - 50 * har_level(h);

	return p < 150 ? 150 : p;
}
