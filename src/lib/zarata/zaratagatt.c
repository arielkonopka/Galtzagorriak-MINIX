/* SPDX-License-Identifier: GPL-3.0-or-later
 * zaratagatt - see zaratagatt.h. */
#include <string.h>
#include "zaratagatt.h"

static uint32_t le32(const uint8_t *b)
{
	return (uint32_t) b[0] | (uint32_t) b[1] << 8 |
	       (uint32_t) b[2] << 16 | (uint32_t) b[3] << 24;
}

static void put32(uint8_t *b, uint32_t v)
{
	b[0] = (uint8_t) v;
	b[1] = (uint8_t) (v >> 8);
	b[2] = (uint8_t) (v >> 16);
	b[3] = (uint8_t) (v >> 24);
}

void zg_init(struct zg *z, const struct zg_ops *ops)
{
	memset(z, 0, sizeof *z);
	z->ops = ops;
	z->mtu = ZG_MTU_MIN;
}

unsigned zg_chunk(const struct zg *z)
{
	unsigned c = z->mtu > ZG_MTU_MIN + 7 ? z->mtu - 7 : ZG_MTU_MIN - 7;

	return c > ZG_CHUNK ? ZG_CHUNK : c;
}

void zg_connect(struct zg *z, unsigned mtu)
{
	z->connected = 1;
	z->mtu = (uint16_t) (mtu < ZG_MTU_MIN ? ZG_MTU_MIN : mtu);
}

void zg_mtu(struct zg *z, unsigned mtu)
{
	if (mtu >= ZG_MTU_MIN) z->mtu = (uint16_t) mtu;
}

void zg_disconnect(struct zg *z)
{
	if (z->streaming && z->ops->stop != NULL) z->ops->stop(z->ops->ctx);
	z->connected = 0;
	z->streaming = 0;
	z->n = 0;
	z->mtu = ZG_MTU_MIN;
}

/* One frame: the offset and n log bytes.  The offset moves on whether or
 * not the link took it. */
static void send_buf(struct zg *z)
{
	if (z->n == 0) return;
	put32(z->buf, z->sent);
	(void) z->ops->notify(z->ops->ctx, z->buf, 4u + z->n);
	z->sent += z->n;
	z->n = 0;
}

void zg_put(struct zg *z, const uint8_t *b, unsigned n)
{
	unsigned c = zg_chunk(z), k;

	z->total += n;
	if (!z->streaming || !z->connected) {
		z->sent = z->total;	/* nobody listens: nothing waits */
		return;
	}
	while (n > 0) {
		k = c - z->n;
		if (k > n) k = n;
		memcpy(z->buf + 4 + z->n, b, k);
		z->n = (uint8_t) (z->n + k);
		b += k;
		n -= k;
		if (z->n >= c) send_buf(z);
	}
}

void zg_flush(struct zg *z)
{
	if (z->streaming && z->connected) send_buf(z);
}

static void resend(struct zg *z, uint32_t off)
{
	uint8_t f[4 + ZG_CHUNK];
	unsigned c = zg_chunk(z), frames;
	int r;

	if (z->ops->reread == NULL) return;
	zg_flush(z);
	for (frames = 0; frames < ZG_RESEND && off < z->sent; frames++) {
		unsigned want = c;

		if (z->sent - off < want) want = z->sent - off;
		r = z->ops->reread(z->ops->ctx, off, f + 4, want);
		if (r <= 0) return;
		put32(f, off);
		if (z->ops->notify(z->ops->ctx, f, 4u + (unsigned) r) < 0)
			return;		/* busy: the client asks again */
		off += (uint32_t) r;
	}
}

static void control(struct zg *z, const uint8_t *b, unsigned n)
{
	if (n == 0) return;
	switch (b[0]) {
	case 1:
		if (n != 5 || !z->connected) return;
		if (z->streaming && z->ops->stop != NULL)
			z->ops->stop(z->ops->ctx);
		z->streaming = 0;
		z->total = z->sent = 0;
		z->n = 0;
		z->streaming = 1;	/* the header comes from start() */
		if (!z->ops->start(z->ops->ctx, le32(b + 1))) {
			z->streaming = 0;
			z->total = z->sent = 0;
			z->n = 0;
		}
		break;
	case 2:
		if (n != 1 || !z->streaming) return;
		zg_flush(z);
		z->streaming = 0;
		if (z->ops->stop != NULL) z->ops->stop(z->ops->ctx);
		break;
	case 3:
		if (n != 5 || !z->streaming) return;
		resend(z, le32(b + 1));
		break;
	}
}

static void show(struct zg *z, const uint8_t *b, unsigned n)
{
	const struct zg_ops *o = z->ops;
	unsigned i, off;
	char s[ZG_TEXT_MAX + 1];

	if (n == 0) return;
	switch (b[0]) {
	case 0:
		if (n == 1) o->clear(o->ctx);
		break;
	case 1:
		if (n < 3 || (n - 1) % 2 != 0) return;
		for (i = 1; i + 1 < n; i += 2)
			if (b[i] < 128 && b[i + 1] < 64)
				o->pixel(o->ctx, b[i], b[i + 1]);
		break;
	case 2:
		if (n < 4) return;
		off = (unsigned) b[1] | (unsigned) b[2] << 8;
		if (off + (n - 3) > ZG_BITMAP) return;
		o->bits(o->ctx, off, b + 3, n - 3);
		break;
	case 3:
		if (n < 2 || n - 1 > ZG_TEXT_MAX) return;
		for (i = 1; i < n; i++)
			if (b[i] < 0x20 || b[i] > 0x7E) return;
		memcpy(s, b + 1, n - 1);
		s[n - 1] = 0;
		o->text(o->ctx, s);
		break;
	case 4:
		if (n == 1) o->present(o->ctx);
		break;
	}
}

void zg_write(struct zg *z, int ch, const uint8_t *b, unsigned n)
{
	if (!z->connected) return;
	if (ch == ZG_CH_CONTROL) control(z, b, n);
	else if (ch == ZG_CH_SHOW) show(z, b, n);
}

void zg_end(struct zg *z)
{
	zg_flush(z);
	z->streaming = 0;
}

int zg_rec_next(const uint8_t *b, unsigned n, unsigned max, int *ch,
		const uint8_t **data, unsigned *len)
{
	unsigned l;

	if (n < 2) return 0;
	l = b[1];
	if (2 + l > max) return -1;
	if (n < 2 + l) return 0;
	*ch = b[0];
	*data = b + 2;
	*len = l;
	return (int) (2 + l);
}

unsigned zg_feed(struct zg *z, const uint8_t *b, unsigned n)
{
	unsigned used = 0, len;
	const uint8_t *d;
	int ch, r;

	while ((r = zg_rec_next(b + used, n - used, 257, &ch, &d, &len)) > 0) {
		if (ch == ZG_CH_STATE) {
			if (len == 3 && d[0] != 0) {
				unsigned mtu = (unsigned) d[1] | (unsigned) d[2] << 8;

				if (!z->connected) zg_connect(z, mtu);
				else zg_mtu(z, mtu);
			} else if (len == 3) zg_disconnect(z);
		} else
			zg_write(z, ch, d, len);
		used += (unsigned) r;
	}
	return used;
}
