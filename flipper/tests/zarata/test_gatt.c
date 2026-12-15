/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests of src/lib/zarata/zaratagatt.c over a fake link: the stream
 * rebuilds the ZRS1 log exactly (also across a dropped frame, by a resend),
 * CONTROL starts and stops, SHOW draws into a fake screen and refuses bad
 * values whole. */
#include <stdio.h>
#include <string.h>
#include "zaratacore.h"
#include "zaratagatt.h"

static int fails, total;
#define CHECK(c) do { total++; if (!(c)) { fails++; \
	printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static uint8_t log_[4096];	/* what the recorder produced */
static unsigned log_n;
static uint8_t got[4096];	/* what the client rebuilt */
static unsigned got_n;
static int frames, busy_at = -1, max_frame;
static int started, stopped, tuned_hz, refuse;
static uint8_t screen[ZG_BITMAP];
static int px_n, cleared, presented;
static char caption[32];

static uint32_t le32(const uint8_t *b)
{
	return (uint32_t) b[0] | (uint32_t) b[1] << 8 | (uint32_t) b[2] << 16 |
	       (uint32_t) b[3] << 24;
}

static int notify(void *c, const uint8_t *b, unsigned n)
{
	uint32_t off;

	(void) c;
	frames++;
	if (n > (unsigned) max_frame) max_frame = (int) n;
	if (busy_at == frames) return -1;	/* this one is lost */
	off = le32(b);
	if (off + (n - 4) <= sizeof got) {
		memcpy(got + off, b + 4, n - 4);
		if (off + (n - 4) > got_n) got_n = off + (n - 4);
	}
	return 0;
}

static struct zg z;

static void put(const void *b, unsigned n)
{
	memcpy(log_ + log_n, b, n);
	log_n += n;
	zg_put(&z, b, n);
}

static int start(void *c, uint32_t hz)
{
	struct zr_head h;
	uint8_t hb[ZR_HDR];

	(void) c;
	if (refuse) return 0;
	started++;
	tuned_hz = (int) hz;
	log_n = 0;
	h.freq = hz; h.interval_ms = 0; h.flags = 0; h.start = 0;
	zr_head_put(hb, &h);
	put(hb, ZR_HDR);
	return 1;
}

static void stop(void *c) { (void) c; stopped++; }

static int reread(void *c, uint32_t off, uint8_t *b, unsigned n)
{
	(void) c;
	if (off >= log_n) return 0;
	if (off + n > log_n) n = log_n - off;
	memcpy(b, log_ + off, n);
	return (int) n;
}

static void clear(void *c) { (void) c; memset(screen, 0, sizeof screen); cleared++; }
static void pixel(void *c, int x, int y)
{
	(void) c;
	screen[(y / 8) * 128 + x] |= (uint8_t) (1 << (y % 8));
	px_n++;
}
static void bits(void *c, unsigned off, const uint8_t *b, unsigned n)
{
	(void) c;
	memcpy(screen + off, b, n);
}
static void text(void *c, const char *s) { (void) c; strcpy(caption, s); }
static void present(void *c) { (void) c; presented++; }

static const struct zg_ops ops = { NULL, notify, start, stop, reread, clear,
				   pixel, bits, text, present };

static void ctl_start(unsigned long hz)
{
	uint8_t c[5] = { 1, (uint8_t) hz, (uint8_t) (hz >> 8),
			 (uint8_t) (hz >> 16), (uint8_t) (hz >> 24) };

	zg_write(&z, ZG_CH_CONTROL, c, 5);
}

static void stream(void)
{
	int i;
	int8_t v;
	uint8_t c3[5] = { 3, 0, 0, 0, 0 };

	zg_init(&z, &ops);
	ctl_start(433920000UL);			/* not connected: ignored */
	CHECK(started == 0 && !z.streaming);
	zg_connect(&z, 23);			/* the ATT default */
	CHECK(zg_chunk(&z) == 16);
	zg_mtu(&z, 247);
	CHECK(zg_chunk(&z) == ZG_CHUNK);
	ctl_start(433920000UL);
	CHECK(started == 1 && tuned_hz == 433920000 && z.streaming);
	for (i = 0; i < 300; i++) {
		v = (int8_t) (-100 + i % 37);
		put(&v, 1);
		if (i == 150) busy_at = frames + 1;	/* the next frame drops */
	}
	zg_flush(&z);
	CHECK(log_n == ZR_HDR + 300);
	CHECK(max_frame <= 4 + ZG_CHUNK && max_frame <= 247 - 3);
	CHECK(got_n == log_n);			/* the end arrived */
	CHECK(memcmp(got, log_, log_n) != 0);	/* but a gap is in it */
	/* the client sees the gap in the offsets and asks from there */
	zg_write(&z, ZG_CH_CONTROL, c3, 5);	/* everything from offset 0 */
	CHECK(memcmp(got, log_, ZG_RESEND * ZG_CHUNK < log_n ? ZG_RESEND * ZG_CHUNK : log_n) == 0);
	CHECK(memcmp(got, log_, log_n) == 0);	/* 316 B fit in 16 frames */
	{ struct zr_head h; CHECK(zr_head_get(got, (int) got_n, &h) && h.freq == 433920000UL); }
	/* a smaller MTU: more, smaller frames */
	zg_mtu(&z, 23);
	CHECK(zg_chunk(&z) == 16);
	/* stop */
	{ uint8_t s[1] = { 2 }; zg_write(&z, ZG_CH_CONTROL, s, 1); }
	CHECK(stopped == 1 && !z.streaming);
	/* bad CONTROL values do nothing */
	{ uint8_t bad[3] = { 1, 1, 2 }; zg_write(&z, ZG_CH_CONTROL, bad, 3); }
	CHECK(started == 1);
	/* a refused start leaves nothing running */
	refuse = 1;
	ctl_start(433920000UL);
	CHECK(!z.streaming);
	refuse = 0;
	/* leaving stops a running stream */
	ctl_start(868300000UL);
	CHECK(z.streaming && started == 2);
	zg_disconnect(&z);
	CHECK(stopped == 2 && !z.streaming && !z.connected);
}

static void showing(void)
{
	uint8_t b[300];
	unsigned i;

	zg_init(&z, &ops);
	b[0] = 0;
	zg_write(&z, ZG_CH_SHOW, b, 1);		/* not connected: ignored */
	CHECK(cleared == 0);
	zg_connect(&z, 247);
	zg_write(&z, ZG_CH_SHOW, b, 1);
	CHECK(cleared == 1);
	b[0] = 1; b[1] = 0; b[2] = 0; b[3] = 127; b[4] = 63; b[5] = 200; b[6] = 5;
	b[7] = 3; b[8] = 9;
	zg_write(&z, ZG_CH_SHOW, b, 9);
	CHECK(px_n == 3);			/* (0,0), (127,63), (3,9); (200,5) is out */
	CHECK(screen[0] & 1);
	CHECK(screen[7 * 128 + 127] & 0x80);
	CHECK(screen[128 + 3] & 0x02);
	b[0] = 1;
	zg_write(&z, ZG_CH_SHOW, b, 4);		/* an odd tail: refused whole */
	CHECK(px_n == 3);
	/* the bitmap in two pieces */
	memset(b, 0xA5, sizeof b);
	b[0] = 2; b[1] = 0; b[2] = 0;
	zg_write(&z, ZG_CH_SHOW, b, 3 + 200);
	CHECK(screen[0] == 0xA5 && screen[199] == 0xA5 && screen[200] != 0xA5);
	b[0] = 2; b[1] = 0x00; b[2] = 0x03;	/* offset 768 */
	for (i = 3; i < 3 + 256; i++) b[i] = 0x3C;
	zg_write(&z, ZG_CH_SHOW, b, 3 + 256);
	CHECK(screen[768] == 0x3C && screen[1023] == 0x3C);
	b[0] = 2; b[1] = 0x01; b[2] = 0x03;	/* offset 769: 256 bytes overrun */
	zg_write(&z, ZG_CH_SHOW, b, 3 + 256);
	CHECK(screen[768] == 0x3C);		/* nothing partial was written */
	/* the caption */
	b[0] = 3;
	memcpy(b + 1, "tau 12 FNN 0.31", 15);
	zg_write(&z, ZG_CH_SHOW, b, 16);
	CHECK(strcmp(caption, "tau 12 FNN 0.31") == 0);
	caption[0] = 0;
	memcpy(b + 1, "123456789012345678901", 21);	/* 21: too long */
	zg_write(&z, ZG_CH_SHOW, b, 22);
	CHECK(caption[0] == 0);
	b[1] = 'a'; b[2] = 0x01;			/* a control character */
	zg_write(&z, ZG_CH_SHOW, b, 3);
	CHECK(caption[0] == 0);
	b[0] = 4;
	zg_write(&z, ZG_CH_SHOW, b, 1);
	CHECK(presented == 1);
	b[0] = 9;					/* an unknown type */
	zg_write(&z, ZG_CH_SHOW, b, 1);
	CHECK(presented == 1 && cleared == 1);
}

static void feed(void)
{
	/* STATE connected mtu 247, CONTROL start (cut in two), SHOW clear */
	static const uint8_t rec[] = {
		3, 3, 1, 247, 0,
		1, 5, 1, 0x00, 0x18, 0xDD, 0x19,
		2, 1, 0 };
	unsigned used;
	int before = started;

	zg_init(&z, &ops);
	used = zg_feed(&z, rec, 5 + 4);		/* the start record is cut */
	CHECK(used == 5 && z.connected && z.mtu == 247);
	used += zg_feed(&z, rec + used, sizeof rec - used);
	CHECK(used == sizeof rec);
	CHECK(started == before + 1 && tuned_hz == 433920000);
	CHECK(cleared >= 2 || z.streaming);
	{ static const uint8_t gone[] = { 3, 3, 0, 0, 0 };
	  zg_feed(&z, gone, sizeof gone);
	  CHECK(!z.connected && !z.streaming); }
	{ uint8_t junk[2] = { 9, 0 };		/* an unknown channel: skipped */
	  CHECK(zg_feed(&z, junk, 2) == 2); }
	zg_end(&z);
}

static void records(void)
{
	/* the bridge's reader: two records, then a third cut in two reads */
	static const uint8_t in[] = { 0, 3, 1, 2, 3,  0, 0,  0, 4, 9, 8, 7, 6 };
	const uint8_t *d;
	unsigned len, used = 0;
	int ch, r, got = 0;
	uint8_t big[300];

	CHECK(zg_rec_next(in, 1, 140, &ch, &d, &len) == 0);	/* one byte */
	CHECK(zg_rec_next(in, 4, 140, &ch, &d, &len) == 0);	/* cut short */
	CHECK(zg_rec_next(in, 5, 140, &ch, &d, &len) == 5 && ch == 0 &&
	      len == 3 && d[0] == 1 && d[2] == 3);
	while ((r = zg_rec_next(in + used, 9 - used, 140, &ch, &d, &len)) > 0) {   /* 9 bytes read so far */
		used += (unsigned) r;
		got++;
	}
	CHECK(got == 2 && used == 7);		/* the third needs 6 bytes, 2 are here */
	CHECK(zg_rec_next(in + used, sizeof in - used, 140, &ch, &d, &len) == 6 &&
	      len == 4 && d[3] == 6);
	/* a record that can never fit the buffer */
	memset(big, 0, sizeof big);
	big[0] = 0; big[1] = 200;
	CHECK(zg_rec_next(big, sizeof big, 140, &ch, &d, &len) == -1);
	CHECK(zg_rec_next(big, 3, 140, &ch, &d, &len) == -1);	/* known from its length */
	CHECK(zg_rec_next(big, sizeof big, 257, &ch, &d, &len) == 202);
	big[1] = 255;			/* the longest length: 257 bytes in all */
	CHECK(zg_rec_next(big, sizeof big, 257, &ch, &d, &len) == 257 && len == 255);
}

int main(void)
{
	records();
	stream();
	showing();
	feed();
	printf("zarata gatt: %d checks, %d failed\n", total, fails);
	return fails != 0;
}
