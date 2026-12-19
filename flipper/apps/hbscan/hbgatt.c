/* hbgatt.c - see hbgatt.h. */
#include <sys/types.h>
#include <sys/times.h>
#include <errno.h>
#include <poll.h>
#include <string.h>
#include <unistd.h>
#include "hbgatt.h"

#ifndef CLK_TCK
#define CLK_TCK	sysconf(_SC_CLK_TCK)
#endif

#define EV_COMPLETE	0x0C10
#define EV_ERROR	0x0C11
#define EV_TYPE		0x0C06	/* read by type response (characteristics) */
#define EV_GROUP	0x0C0A	/* read by group type response (services) */
#define EV_GAPEND	0x0407

static long now_ms(void)
{
	struct tms t;
	long k = (long) times(&t);

	return k / CLK_TCK * 1000 + k % CLK_TCK * 1000 / CLK_TCK;
}

/* The next event within ms into g->pk, as sbgatt.c's own; its length, 0, or
 * SBG_CANCEL / SBG_FAIL. */
static int ev(struct sbg *g, int ms)
{
	struct pollfd p;
	int r;

	for (;;) {
		r = bleio_read(&g->io, g->pk, (int) sizeof g->pk);
		if (r >= 3) {
			g->evn = (short) r;
			return r;
		}
		if (r < 0 && errno != EAGAIN && errno != EINTR) return SBG_FAIL;
		if (g->cancelfd >= 0) {
			p.fd = g->cancelfd;
			p.events = POLLIN;
			p.revents = 0;
			if (ms <= 0) {
				if (poll(&p, 1, 0) > 0
				    && (p.revents & (POLLIN | POLLHUP)))
					return SBG_CANCEL;
				return 0;
			}
			if (poll(&p, 1, 20) > 0 && (p.revents & (POLLIN | POLLHUP)))
				return SBG_CANCEL;
		} else {
			if (ms <= 0) return 0;
			(void) poll((struct pollfd *) 0, 0, 20);
		}
		ms -= 20;
	}
}

static unsigned ecode(const struct sbg *g)
{
	return g->pk[1] == 0xFF && g->evn >= 5 ? (unsigned) (g->pk[3] | g->pk[4] << 8)
		: 0;
}

/*===========================================================================*
 *				Names and reports			     *
 *===========================================================================*/
static int has(const char *s, const char *w)
{
	int i, j;

	for (i = 0; s[i]; i++) {
		for (j = 0; w[j]; j++) {
			char c = s[i + j];

			if (c >= 'a' && c <= 'z') c = (char) (c - 32);
			if (c != w[j]) break;
		}
		if (w[j] == 0) return 1;
	}
	return 0;
}

int hb_likely(const char *name)
{
	return has(name, "HAIER") || has(name, "HON") || has(name, "CANDY")
	    || has(name, "HOOVER") || has(name, "HWD") || has(name, "HW")
	    || has(name, "U+") || has(name, "UPLUS") || has(name, "WASH");
}

int hb_adv(const unsigned char *pk, int len, struct hb_dev *d)
{
	int n, i, l;

	if (len < 15 || pk[1] != 0x3E || pk[3] != 0x02) return 0;
	n = pk[13];
	if (14 + n + 1 > len) return 0;
	memcpy(d->addr, pk + 6, 7);
	d->rssi = (signed char) pk[14 + n];
	d->name[0] = 0;
	d->likely = 0;
	for (i = 14; i + 1 < 14 + n && pk[i] != 0; i += pk[i] + 1) {
		if (pk[i + 1] != 0x09 && pk[i + 1] != 0x08) continue;
		l = pk[i] - 1;
		if (l < 1 || i + 2 + l > 14 + n) continue;
		if (l > (int) sizeof d->name - 1) l = (int) sizeof d->name - 1;
		memcpy(d->name, pk + i + 2, l);
		d->name[l] = 0;
		d->likely = (char) hb_likely(d->name);
		break;
	}
	return 1;
}

int hb_scan(struct sbg *g, int ms, struct hb_dev *d, int max)
{
	static const unsigned char go[6] = { 0x10, 0, 0x10, 0, 0, 0 };
	static const unsigned char two = 2;
	struct hb_dev x;
	long end = now_ms() + ms;
	int n = 0, r, i, st, cfd;

	if ((st = sbg_cmd(g, 0xFC97, go, 6, (unsigned char *) 0, 0)) != 0)
		return st < 0 ? st : SBG_FAIL;
	while (now_ms() < end) {
		if ((r = ev(g, 100)) == SBG_CANCEL || r == SBG_FAIL) {
			n = r;
			break;
		}
		if (r <= 0) continue;
		if (hb_adv(g->pk, r, &x)) {
			for (i = 0; i < n && memcmp(d[i].addr, x.addr, 7) != 0; i++)
				;
			if (i < n) {		/* again: newer RSSI, keep a name */
				if (x.name[0] == 0)
					memcpy(x.name, d[i].name, sizeof x.name);
				x.likely = (char) hb_likely(x.name);
				d[i] = x;
			} else if (n < max) d[n++] = x;
			else {			/* full: the weakest goes */
				int w = 0;

				for (i = 1; i < n; i++)
					if (d[i].rssi < d[w].rssi) w = i;
				if (x.rssi > d[w].rssi) d[w] = x;
			}
		} else if (ecode(g) == EV_GAPEND)
			(void) sbg_cmd(g, 0xFC97, go, 6, (unsigned char *) 0, 0);
	}
	cfd = g->cancelfd;
	g->cancelfd = -1;
	(void) sbg_cmd(g, 0xFC9D, &two, 1, (unsigned char *) 0, 0);
	for (i = 0; i < 10; i++)
		if ((r = ev(g, 100)) > 0 && ecode(g) == EV_GAPEND) break;
	g->cancelfd = cfd;
	return n;
}

/*===========================================================================*
 *				Discovery				     *
 *===========================================================================*/
/* 0x0C0A: connection (2), event data length (1), attribute data length (1),
 * then entries: handle (2), end handle (2), UUID (2 or 16). */
int hb_parse_groups(const unsigned char *pk, int len, struct hb_svc *s,
							int have, int max)
{
	int al, i, n = have;

	if (len < 9) return 0;
	al = pk[8];
	if (al != 6 && al != 20) return 0;
	for (i = 9; i + al <= len; i += al) {
		if (n >= max) break;
		s[n].start = (unsigned short) (pk[i] | pk[i + 1] << 8);
		s[n].end = (unsigned short) (pk[i + 2] | pk[i + 3] << 8);
		s[n].ul = (unsigned char) (al - 4);
		memcpy(s[n].uuid, pk + i + 4, al - 4);
		n++;
	}
	return n - have;
}

/* 0x0C06: connection (2), event data length (1), pair length (1), then:
 * declaration handle (2), properties (1), value handle (2), UUID (2 or 16). */
int hb_parse_chars(const unsigned char *pk, int len, struct hb_chr *c,
							int have, int max)
{
	int al, i, n = have;

	if (len < 9) return 0;
	al = pk[8];
	if (al != 7 && al != 21) return 0;
	for (i = 9; i + al <= len; i += al) {
		if (n >= max) break;
		c[n].h = (unsigned short) (pk[i] | pk[i + 1] << 8);
		c[n].props = pk[i + 2];
		c[n].vh = (unsigned short) (pk[i + 3] | pk[i + 4] << 8);
		c[n].ul = (unsigned char) (al - 5);
		memcpy(c[n].uuid, pk + i + 5, al - 5);
		n++;
	}
	return n - have;
}

/* After a discovery command: collect its entries until the procedure ends.
 * what 0: services into s, 1: characteristics into c.  The count kept, or
 * SBG_FAIL / SBG_CANCEL. */
static int collect(struct sbg *g, int what, struct hb_svc *s, struct hb_chr *c,
						int max, unsigned char *cut)
{
	long end = now_ms() + 8000;
	int r, n = 0, k;
	unsigned e;

	while (now_ms() < end) {
		if ((r = ev(g, 100)) < 0) return r;
		if (r == 0) continue;
		e = ecode(g);
		if (e == EV_COMPLETE) return n;
		if (e == EV_ERROR) {
			if (g->evn >= 11 && g->pk[10] == 0x0A) continue;
			return SBG_FAIL;
		}
		if (what == 0 && e == EV_GROUP) {
			k = hb_parse_groups(g->pk, r, s, n, max);
			if (k == 0 && n >= max) *cut = 1;
			n += k;
		} else if (what == 1 && e == EV_TYPE) {
			k = hb_parse_chars(g->pk, r, c, n, max);
			if (k == 0 && n >= max) *cut = 1;
			n += k;
		} else if (g->pk[1] == 0x05 && g->evn >= 7) {
			return SBG_FAIL;	/* the link ended */
		}
	}
	return SBG_FAIL;
}

int hb_explore(struct hb *h, struct sbg *g,
	       void (*emit)(void *ctx, const struct hb_item *it), void *ctx)
{
	struct hb_item it;
	unsigned char p[6];
	int i, j, n, r;

	memset(h, 0, sizeof *h);
	if (g->conn == SBG_NOCONN) return SBG_FAIL;
	p[0] = (unsigned char) g->conn;
	p[1] = (unsigned char) (g->conn >> 8);
	if ((r = sbg_cmd(g, 0xFD12, p, 2, (unsigned char *) 0, 0)) != 0)
		return r < 0 ? r : SBG_FAIL;
	if ((n = collect(g, 0, h->svc, (struct hb_chr *) 0, HB_MAXSVC,
			 &h->truncated)) < 0)
		return n;
	h->nsvc = (unsigned char) n;
	for (i = 0; i < n; i++) {
		struct hb_svc *s = &h->svc[i];
		int nc, ro;

		memset(&it, 0, sizeof it);
		it.ul = s->ul;
		memcpy(it.uuid, s->uuid, s->ul);
		it.handle = s->start;
		it.vn = -1;
		emit(ctx, &it);
		p[0] = (unsigned char) g->conn;
		p[1] = (unsigned char) (g->conn >> 8);
		{
			unsigned char q[6];

			q[0] = p[0]; q[1] = p[1];
			q[2] = (unsigned char) s->start;
			q[3] = (unsigned char) (s->start >> 8);
			q[4] = (unsigned char) s->end;
			q[5] = (unsigned char) (s->end >> 8);
			if ((r = sbg_cmd(g, 0xFD15, q, 6, (unsigned char *) 0, 0)) != 0)
				return r < 0 ? r : SBG_FAIL;
		}
		if ((nc = collect(g, 1, (struct hb_svc *) 0, h->chr, HB_MAXCHR,
				  &h->truncated)) < 0)
			return nc;
		for (j = 0; j < nc; j++) {
			struct hb_chr *c = &h->chr[j];

			memset(&it, 0, sizeof it);
			it.chr = 1;
			it.ul = c->ul;
			memcpy(it.uuid, c->uuid, c->ul);
			it.props = c->props;
			it.handle = c->vh;
			it.vn = -1;
			if (c->props & 0x02) {		/* readable: read it */
				ro = sbg_read(g, c->vh, it.val, HB_VAL);
				if (ro >= 0) it.vn = (short) ro;
				if (ro == SBG_CANCEL) return ro;
				if (g->conn == SBG_NOCONN) return SBG_FAIL;
			}
			if ((c->props & 0x30) && h->nnot < HB_MAXNOT) {
				struct hb_not *t = &h->nots[h->nnot++];

				t->vh = c->vh;
				t->ul = c->ul;
				t->ind = (unsigned char) !(c->props & 0x10);
				memcpy(t->uuid, c->uuid, c->ul);
			}
			emit(ctx, &it);
		}
	}
	return 0;
}

/*===========================================================================*
 *				Sensor values				     *
 *===========================================================================*/
static char *pn(char *p, long v)
{
	char t[12];
	int i = 0;

	if (v < 0) { *p++ = '-'; v = -v; }
	do { t[i++] = (char) ('0' + v % 10); v /= 10; } while (v && i < 11);
	while (i) *p++ = t[--i];
	return p;
}

static char *ps(char *p, const char *s)
{
	while (*s) *p++ = *s++;
	return p;
}

/* hundredths: "-3.07" */
static char *p100(char *p, long h)
{
	if (h < 0) {
		*p++ = '-';
		h = -h;
	}
	p = pn(p, h / 100);
	*p++ = '.';
	*p++ = (char) ('0' + h / 10 % 10);
	*p++ = (char) ('0' + h % 10);
	return p;
}

/* IEEE 11073 FLOAT (32 bit): 24-bit signed mantissa, 8-bit exponent of 10;
 * hundredths, or 0x7FFFFFFF for NaN and the like. */
static long float11073(const unsigned char *v)
{
	long m = v[0] | v[1] << 8 | (long) v[2] << 16;
	int e = (signed char) v[3], i;

	if (m >= 0x7FFFFE && m <= 0x800002) return 0x7FFFFFFF;	/* NaN, infinities */
	if (m & 0x800000) m -= 0x1000000;
	e += 2;				/* to hundredths */
	if (e > 6 || e < -8) return 0x7FFFFFFF;
	for (i = 0; i < e; i++) m *= 10;
	for (i = 0; i > e; i--) m = (m + (m < 0 ? -5 : 5)) / 10;
	return m;
}

static const unsigned char xiaomi[16] = {	/* EBE0CCC1-7A0A-4B0C-8A1A-6FF2997DA3A6, as on air */
	0xA6, 0xA3, 0x7D, 0x99, 0xF2, 0x6F, 0x1A, 0x8A,
	0x0C, 0x4B, 0x0A, 0x7A, 0xC1, 0xCC, 0xE0, 0xEB };

int hb_decode(const unsigned char *uuid, int ul, const unsigned char *v, int n,
							char *out, int max)
{
	char t[32], *p = t;
	unsigned u = 0;
	long x;

	if (ul == 2) u = (unsigned) (uuid[0] | uuid[1] << 8);
	else if (ul == 16 && memcmp(uuid, xiaomi, 16) == 0) u = 0xFFFF;
	else if (ul == 16 && uuid[0] == 0xFB && uuid[1] == 0x34 && uuid[2] == 0x9B
		 && uuid[3] == 0x5F && uuid[12] + (uuid[13] << 8) != 0
		 && uuid[14] == 0 && uuid[15] == 0)	/* the base UUID */
		u = (unsigned) (uuid[12] | uuid[13] << 8);
	else return 0;
	switch (u) {
	case 0x2A6E:			/* Temperature, sint16, 0.01 C */
		if (n < 2) return 0;
		p = p100(ps(p, "T "), (short) (v[0] | v[1] << 8));
		p = ps(p, "C");
		break;
	case 0x2A6F:			/* Humidity, uint16, 0.01 % */
		if (n < 2) return 0;
		p = p100(ps(p, "RH "), v[0] | v[1] << 8);
		p = ps(p, "%");
		break;
	case 0x2A6D:			/* Pressure, uint32, 0.1 Pa */
		if (n < 4) return 0;
		x = (long) (v[0] | v[1] << 8 | (unsigned long) v[2] << 16
			    | (unsigned long) v[3] << 24) / 10;	/* Pa */
		p = p100(ps(p, "P "), x);	/* hundredths of hPa */
		p = ps(p, "hPa");
		break;
	case 0x2A19:			/* Battery level */
		if (n < 1) return 0;
		p = ps(pn(ps(p, "Bat "), v[0]), "%");
		break;
	case 0x2A1C: case 0x2A1E:	/* Temperature measurement */
		if (n < 5) return 0;
		x = float11073(v + 1);
		if (x == 0x7FFFFFFF) return 0;
		p = p100(ps(p, "T "), x);
		p = ps(p, (v[0] & 1) ? "F" : "C");
		break;
	case 0xFFFF:			/* Xiaomi: temp int16 0.01 C, RH byte, mV */
		if (n < 3) return 0;
		p = p100(ps(p, "T "), (short) (v[0] | v[1] << 8));
		p = ps(pn(ps(p, "C H"), v[2]), "%");
		break;
	default:
		return 0;
	}
	*p = 0;
	x = (long) (p - t);
	if (x > max - 1) x = max - 1;
	memcpy(out, t, x);
	out[x] = 0;
	return (int) x;
}

int hb_subscribe(struct hb *h, struct sbg *g)
{
	unsigned char d[2];
	int i, k = 0;

	for (i = 0; i < h->nnot; i++) {
		d[0] = h->nots[i].ind ? 2 : 1;	/* the descriptor 0x2902 is next */
		d[1] = 0;
		if (sbg_write(g, (unsigned) h->nots[i].vh + 1, d, 2, 1) == 0) k++;
		if (g->conn == SBG_NOCONN) return SBG_FAIL;
	}
	return k;
}

int hb_pump(struct hb *h, struct sbg *g, int ms,
	    void (*cb)(void *ctx, const struct hb_not *nt,
		       const unsigned char *d, int n), void *ctx)
{
	long end = now_ms() + ms;
	unsigned e, ah, ln;
	int r, i;

	while (now_ms() < end && g->conn != SBG_NOCONN) {
		if ((r = ev(g, 100)) == SBG_CANCEL) return r;
		if (r < 0) return 0;
		if (r == 0) continue;
		if (g->pk[1] == 0x05 && g->evn >= 7) {
			if ((unsigned) (g->pk[4] | g->pk[5] << 8) == g->conn)
				g->conn = SBG_NOCONN;
			continue;
		}
		e = ecode(g);
		if ((e != 0x0C0F && e != 0x0C0E) || g->evn < 10) continue;
		/* connection (2), attribute handle (2), length (1), value */
		ah = (unsigned) (g->pk[7] | g->pk[8] << 8);
		ln = g->pk[9];
		if (10 + ln > (unsigned) g->evn) continue;
		for (i = 0; i < h->nnot && h->nots[i].vh != ah; i++)
			;
		if (i < h->nnot) cb(ctx, &h->nots[i], g->pk + 10, (int) ln);
		if (e == 0x0C0E) {		/* an indication: confirm it */
			unsigned char q[2];

			q[0] = (unsigned char) g->conn;
			q[1] = (unsigned char) (g->conn >> 8);
			(void) sbg_cmd(g, 0xFD25, q, 2, (unsigned char *) 0, 0);
		}
	}
	return g->conn != SBG_NOCONN;
}
