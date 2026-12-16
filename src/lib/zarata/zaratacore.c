/* SPDX-License-Identifier: GPL-3.0-or-later
 * zaratacore - see zaratacore.h. */
#include <string.h>
#include "zaratacore.h"

static void put16(uint8_t *b, uint16_t v)
{
	b[0] = (uint8_t) v;
	b[1] = (uint8_t) (v >> 8);
}

static void put32(uint8_t *b, uint32_t v)
{
	put16(b, (uint16_t) v);
	put16(b + 2, (uint16_t) (v >> 16));
}

static uint16_t get16(const uint8_t *b)
{
	return (uint16_t) (b[0] | b[1] << 8);
}

static uint32_t get32(const uint8_t *b)
{
	return (uint32_t) get16(b) | (uint32_t) get16(b + 2) << 16;
}

void zr_head_put(uint8_t *b, const struct zr_head *h)
{
	memcpy(b, "ZRS1", 4);
	put32(b + 4, h->freq);
	put16(b + 8, h->interval_ms);
	put16(b + 10, h->flags);
	put32(b + 12, h->start);
}

int zr_head_get(const uint8_t *b, int n, struct zr_head *h)
{
	if (n < ZR_HDR || memcmp(b, "ZRS1", 4) != 0) return 0;
	h->freq = get32(b + 4);
	h->interval_ms = get16(b + 8);
	h->flags = get16(b + 10);
	h->start = get32(b + 12);
	return 1;
}

unsigned long zr_count(unsigned long size)
{
	return size >= ZR_HDR ? size - ZR_HDR : 0;
}

int8_t zr_sample(int dbm)
{
	if (dbm > 0) dbm = 0;
	if (dbm < ZR_DBM_MIN) dbm = ZR_DBM_MIN;
	return (int8_t) dbm;
}

int zr_key(const char *line, int n, const char *key, int *v)
{
	int i, j, kl = (int) strlen(key), neg = 0, x = 0, digits = 0;

	for (i = 0; i + kl <= n; i++) {
		for (j = 0; j < kl && line[i + j] == key[j]; j++) ;
		if (j == kl) break;
	}
	if (i + kl > n) return 0;
	i += kl;
	if (i < n && line[i] == '-') { neg = 1; i++; }
	for (; i < n && line[i] >= '0' && line[i] <= '9' && digits < 6; i++) {
		x = x * 10 + (line[i] - '0');
		digits++;
	}
	if (digits == 0) return 0;
	*v = neg ? -x : x;
	return 1;
}

int zr_parse(const char *line, int n, int *rssi)
{
	return zr_key(line, n, "rssi=", rssi);
}

void zr_head2_put(uint8_t *b, const struct zr_head2 *h)
{
	memcpy(b, "ZRS2", 4);
	put32(b + 4, h->freq);
	put16(b + 8, h->period_s);
	b[10] = h->window_s;
	b[11] = ZR2_REC;
	put32(b + 12, h->start);
}

int zr_head2_get(const uint8_t *b, int n, struct zr_head2 *h)
{
	if (n < ZR_HDR || memcmp(b, "ZRS2", 4) != 0 || b[11] != ZR2_REC)
		return 0;
	h->freq = get32(b + 4);
	h->period_s = get16(b + 8);
	h->window_s = b[10];
	h->start = get32(b + 12);
	return 1;
}

unsigned long zr_count2(unsigned long size)
{
	return size >= ZR_HDR ? (size - ZR_HDR) / ZR2_REC : 0;
}

void zr_rec_put(uint8_t *b, const struct zr_rec *r)
{
	b[0] = (uint8_t) r->min;
	b[1] = (uint8_t) r->p10;
	b[2] = (uint8_t) r->med;
	b[3] = (uint8_t) r->p90;
	b[4] = (uint8_t) r->max;
	b[5] = (uint8_t) r->temp_half;
	b[6] = r->mv8;
	b[7] = r->flags;
}

void zr_rec_get(const uint8_t *b, struct zr_rec *r)
{
	r->min = (int8_t) b[0];
	r->p10 = (int8_t) b[1];
	r->med = (int8_t) b[2];
	r->p90 = (int8_t) b[3];
	r->max = (int8_t) b[4];
	r->temp_half = (int8_t) b[5];
	r->mv8 = b[6];
	r->flags = b[7];
}

void zr_hist_clear(struct zr_hist *h)
{
	memset(h, 0, sizeof *h);
}

void zr_hist_add(struct zr_hist *h, int8_t v)
{
	if (v == ZR_NODATA || h->n == 0xFFFF) return;
	h->bin[-v]++;			/* v is -127..0 */
	h->n++;
}

/* The level below which p/100 of the readings lie (rank rounded up). */
static int8_t level_at(const struct zr_hist *h, unsigned p)
{
	unsigned long need = ((unsigned long) h->n * p + 99) / 100, c = 0;
	int b;

	if (need == 0) need = 1;
	for (b = 127; b >= 0; b--) {	/* from the weakest signal up */
		c += h->bin[b];
		if (c >= need) return (int8_t) -b;
	}
	return 0;
}

int zr_hist_sum(const struct zr_hist *h, struct zr_rec *r)
{
	if (h->n == 0) {
		r->min = r->p10 = r->med = r->p90 = r->max = ZR_NODATA;
		r->flags |= ZR2_F_NONE;
		return 0;
	}
	r->min = level_at(h, 0);
	r->p10 = level_at(h, 10);
	r->med = level_at(h, 50);
	r->p90 = level_at(h, 90);
	r->max = level_at(h, 100);
	return 1;
}

int8_t zr_temp_half(int tenths)
{
	int h = tenths >= 0 ? (tenths + 2) / 5 : -((-tenths + 2) / 5);

	if (h > 127) h = 127;
	if (h < -128) h = -128;
	return (int8_t) h;
}

uint8_t zr_mv_enc(int mv)
{
	int e = (mv - 2800) / 8;

	if (mv < 2800) e = 0;
	return (uint8_t) (e > 255 ? 255 : e);
}

int zr_mv_dec(uint8_t e)
{
	return 2800 + 8 * e;
}

void zr_live_init(struct zr_live *l)
{
	memset(l, 0, sizeof *l);
}

static void rescale(struct zr_live *l)
{
	int i;
	int8_t lo = 127, hi = -128;

	for (i = 0; i < l->n; i++) {
		if (l->ring[i] < lo) lo = l->ring[i];
		if (l->ring[i] > hi) hi = l->ring[i];
	}
	l->lo = lo;
	l->hi = hi;
}

void zr_live_push(struct zr_live *l, int8_t v)
{
	if (v == ZR_NODATA) return;
	l->ring[l->head] = v;
	l->head = (uint16_t) ((l->head + 1) % ZR_RING);
	if (l->n < ZR_RING) l->n++;
	rescale(l);
}

int zr_live_get(const struct zr_live *l, int k, int8_t *v)
{
	if (k < 0 || k >= l->n) return 0;
	*v = l->ring[(l->head + ZR_RING - 1 - k) % ZR_RING];
	return 1;
}

int zr_live_xy(const struct zr_live *l, int k, int tau, int w, int h,
	       int *px, int *py)
{
	int8_t a, b;
	int lo = l->lo, hi = l->hi, span;

	if (tau < 1 || !zr_live_get(l, k, &b) || !zr_live_get(l, k + tau, &a))
		return 0;
	span = hi - lo;
	if (span < 8) {			/* a flat series: centre it */
		lo -= (8 - span) / 2;
		span = 8;
	}
	*px = (a - lo) * (w - 1) / span;
	*py = (h - 1) - (b - lo) * (h - 1) / span;
	if (*px < 0) *px = 0;
	if (*px > w - 1) *px = w - 1;
	if (*py < 0) *py = 0;
	if (*py > h - 1) *py = h - 1;
	return 1;
}

unsigned zr_live_spread(const struct zr_live *l, int tau)
{
	int k, n = 0;
	int8_t a, b;
	unsigned long sum = 0;

	for (k = 0; zr_live_get(l, k + tau, &a); k++) {
		zr_live_get(l, k, &b);
		sum += (unsigned long) (a > b ? a - b : b - a);
		n++;
	}
	return n < 2 ? 0 : (unsigned) (sum * 16 / (unsigned long) n);
}
