/* SPDX-License-Identifier: GPL-3.0-or-later
 * galtzcore - see galtzcore.h. */
#include <string.h>
#include "galtzcore.h"

#define MINV(a, b)	((a) < (b) ? (a) : (b))

uint32_t gz_minutes(long t)
{
	return t > GZ_EPOCH ? (uint32_t) ((t - GZ_EPOCH) / 60) : 0;
}

static uint32_t rnd(uint32_t *s)	/* xorshift32 */
{
	uint32_t x = *s;

	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	return *s = x;
}

void gz_born(GzPet *p, uint32_t seed, uint32_t now)
{
	uint32_t s = seed ? seed : 1;
	int i;

	memset(p, 0, sizeof *p);
	p->seed = seed;
	p->born = p->water = p->food = p->work = now;
	for (i = 0; i < GZ_NTRAITS; i++) p->trait[i] = (uint8_t) (rnd(&s) >> 11 & 15);
}

uint32_t gz_work_limit(uint32_t age_min)
{
	return GZ_WORK_MIN + MINV(GZ_WORK_CAP - GZ_WORK_MIN, age_min / 20);
}

void gz_use(GzPet *p, uint32_t awake_s, uint32_t now)
{
	uint32_t delta = awake_s >= p->awake_seen ? awake_s - p->awake_seen : awake_s;
	uint32_t day = now / GZ_DAY, allow, bonus;

	p->awake_seen = awake_s;
	if (p->died) return;
	if (p->credit_day != day) {
		uint32_t gap = p->credit_day ? day - p->credit_day : 1;

		if (day < p->credit_day) gap = 1;
		allow = GZ_USE_DAY * MINV(gap, 7);
		p->credit_day = (uint16_t) day;
		p->credit_used = 0;
	} else {
		allow = p->credit_used < GZ_USE_DAY ? GZ_USE_DAY - p->credit_used : 0;
	}
	bonus = delta / 60 * GZ_USE_MULT;
	bonus = MINV(bonus, allow);
	p->credit_used = (uint16_t) MINV((uint32_t) p->credit_used + bonus, 65535u);
	if (p->work < now) p->work = MINV(p->work + bonus, now);
}

static void deadlines(const GzPet *p, uint32_t d[3])
{
	d[0] = p->water + GZ_WATER_MAX;
	d[1] = p->food + GZ_FOOD_MAX;
	d[2] = p->work + gz_work_limit(p->work > p->born ? p->work - p->born : 0);	/* the age at the last work */
}

int gz_check(GzPet *p, uint32_t now)
{
	uint32_t d[3];
	int i, c = -1;

	if (p->died) return p->cause;
	deadlines(p, d);
	for (i = 0; i < 3; i++)
		if (d[i] <= now && (c < 0 || d[i] < d[c])) c = i;
	if (c < 0) return GZ_ALIVE;
	p->died = d[c] ? d[c] : 1;
	p->cause = (uint8_t) (c + 1);
	return p->cause;
}

void gz_left(const GzPet *p, uint32_t now, uint32_t left[3])
{
	uint32_t d[3];
	int i;

	deadlines(p, d);
	for (i = 0; i < 3; i++)
		left[i] = (!p->died && d[i] > now) ? d[i] - now : 0;
}

int gz_give_water(GzPet *p, uint32_t now)
{
	if (gz_check(p, now)) return -1;
	p->water = now;
	return 0;
}

int gz_give_food(GzPet *p, uint32_t now, int favourite)
{
	if (gz_check(p, now)) return -1;
	p->food = now;
	if (favourite && p->work < now) p->work = MINV(p->work + 60, now);
	return 0;
}

int gz_work_done(GzPet *p, uint32_t now, int full)
{
	if (gz_check(p, now)) return -1;
	p->work = full ? now : p->work + (now - p->work) / 2;
	if (full) {
		if (p->done < 65535) p->done++;
		if (p->streak < 65535) p->streak++;
	}
	return 0;
}

int gz_calling(const GzPet *p, uint32_t now)
{
	uint32_t l[3];

	if (p->died) return 0;
	gz_left(p, now, l);
	return l[0] < 720 || l[1] < 720 || l[2] < 720;
}

uint32_t gz_unlocked(const GzPet *p, uint32_t now)
{
	uint32_t age = (now > p->born ? now - p->born : 0) / GZ_DAY, m = 0;

	if (age >= 3) m |= 1;			/* hat */
	if (age >= 7) m |= 2;			/* scarf */
	if (age >= 14) m |= 4;			/* boots */
	if (p->done >= 20) m |= 8;		/* cloak */
	if (age >= 30) m |= 16;			/* belt */
	if (p->done >= 50) m |= 32;		/* glasses */
	if (age >= 100) m |= 64;		/* crown */
	if (p->done >= 100 && p->nfriends) m |= 128;	/* medal */
	return m;
}

/* +1: alike is good, -1: different is good, 0: does not matter. */
static const signed char kind[GZ_NTRAITS] = { 1, 0, -1, 1, 1, -1, 1, -1, 1, -1 };

int gz_liking(const uint8_t *ta, uint32_t ida, const uint8_t *tb, uint32_t idb)
{
	uint32_t lo = ida < idb ? ida : idb, hi = ida < idb ? idb : ida, h;
	int i, score = 0, d;

	for (i = 0; i < GZ_NTRAITS; i++) {
		d = ta[i] > tb[i] ? ta[i] - tb[i] : tb[i] - ta[i];
		score += kind[i] * ((15 - d) - 7);
	}
	h = lo * 2654435761u ^ hi * 40503u;
	h ^= h >> 15;
	score += (int) (h % 17) - 8;
	return score >= 10 ? 2 : score <= -10 ? 0 : 1;
}

int gz_befriend(GzPet *p, uint32_t id, int liking)
{
	int i, low = 0;
	uint32_t v = (id & 0xFFFFFFu) << 8 | (uint32_t) (liking & 3);

	for (i = 0; i < p->nfriends; i++) {
		if (p->friend_[i] >> 8 == (id & 0xFFFFFFu)) {
			p->friend_[i] = v;
			return 0;
		}
		if ((p->friend_[i] & 3) < (p->friend_[low] & 3)) low = i;
	}
	if (p->nfriends < GZ_NFRIENDS) {
		p->friend_[p->nfriends++] = v;
		return 0;
	}
	if ((uint32_t) (liking & 3) > (p->friend_[low] & 3)) p->friend_[low] = v;
	return 0;
}

/* ---- the slot: little endian, CRC-16/CCITT at the end ----
 * A version bump must only APPEND fields before the CRC, never move or
 * drop one: gz_unpack keeps reading every past version (slotsize below),
 * so an update never un-births a running pet by discarding its save. */

static int slotsize(int ver)
{
	return ver == 2 ? GZ_SLOT_V2 : ver == 3 ? GZ_SLOT : -1;
}

static uint16_t crc16(const uint8_t *b, int n)
{
	uint16_t c = 0xFFFF;
	int i;

	while (n--) {
		c ^= (uint16_t) (*b++ << 8);
		for (i = 0; i < 8; i++) c = (uint16_t) (c & 0x8000 ? c << 1 ^ 0x1021 : c << 1);
	}
	return c;
}

static uint8_t *p32(uint8_t *b, uint32_t v)
{
	b[0] = (uint8_t) v; b[1] = (uint8_t) (v >> 8);
	b[2] = (uint8_t) (v >> 16); b[3] = (uint8_t) (v >> 24);
	return b + 4;
}

static uint8_t *p16(uint8_t *b, uint32_t v)
{
	b[0] = (uint8_t) v; b[1] = (uint8_t) (v >> 8);
	return b + 2;
}

static uint32_t g32(const uint8_t **b)
{
	const uint8_t *s = *b;

	*b += 4;
	return (uint32_t) s[0] | (uint32_t) s[1] << 8 | (uint32_t) s[2] << 16 | (uint32_t) s[3] << 24;
}

static uint32_t g16(const uint8_t **b)
{
	const uint8_t *s = *b;

	*b += 2;
	return (uint32_t) s[0] | (uint32_t) s[1] << 8;
}

void gz_pack(const GzPet *p, uint8_t *b)
{
	uint8_t *o = b;
	int i;

	memset(b, 0, GZ_SLOT);
	*o++ = 'G'; *o++ = 3;
	o = p32(o, p->counter);
	o = p32(o, p->born); o = p32(o, p->water); o = p32(o, p->food);
	o = p32(o, p->work); o = p32(o, p->died);
	*o++ = p->cause;
	o = p32(o, p->seed);
	for (i = 0; i < GZ_NTRAITS; i += 2) *o++ = (uint8_t) ((p->trait[i] & 15) | (p->trait[i + 1] << 4));
	o = p32(o, p->items); o = p32(o, p->worn);
	o = p16(o, p->done); o = p16(o, p->streak);
	o = p16(o, p->mers); o = p16(o, p->finds);
	o = p32(o, p->awake_seen);
	o = p16(o, p->credit_day); o = p16(o, p->credit_used);
	*o++ = p->nfriends;
	for (i = 0; i < GZ_NFRIENDS; i++) o = p32(o, p->friend_[i]);
	*o++ = p->bertso_found;
	for (i = 0; i < GZ_BERTSO_LINES; i++) o = p16(o, p->bertso_tries[i]);
	(void) p16(b + GZ_SLOT - 2, crc16(b, GZ_SLOT - 2));
}

int gz_unpack(const uint8_t *b, GzPet *p)
{
	const uint8_t *o = b + 2;
	int i, ver = b[1], sz = slotsize(ver);

	if (b[0] != 'G' || sz < 0) return -1;
	if (crc16(b, sz - 2) != (b[sz - 2] | b[sz - 1] << 8)) return -1;
	memset(p, 0, sizeof *p);
	p->counter = g32(&o);
	p->born = g32(&o); p->water = g32(&o); p->food = g32(&o);
	p->work = g32(&o); p->died = g32(&o);
	p->cause = *o++;
	p->seed = g32(&o);
	for (i = 0; i < GZ_NTRAITS; i += 2, o++) {
		p->trait[i] = *o & 15;
		p->trait[i + 1] = *o >> 4;
	}
	p->items = g32(&o); p->worn = g32(&o);
	p->done = (uint16_t) g16(&o); p->streak = (uint16_t) g16(&o);
	p->mers = (uint16_t) g16(&o); p->finds = (uint16_t) g16(&o);
	p->awake_seen = g32(&o);
	p->credit_day = (uint16_t) g16(&o); p->credit_used = (uint16_t) g16(&o);
	p->nfriends = *o++;
	if (p->nfriends > GZ_NFRIENDS) return -1;
	for (i = 0; i < GZ_NFRIENDS; i++) p->friend_[i] = g32(&o);
	if (ver < 3) return 0;		/* v2: no bertso yet, leave it at 0 */
	p->bertso_found = *o++;
	for (i = 0; i < GZ_BERTSO_LINES; i++) {
		p->bertso_tries[i] = (uint16_t) g16(&o);
		if (p->bertso_tries[i] > GZ_BERTSO_SPACE) return -1;
	}
	if (p->bertso_found >= (1 << GZ_BERTSO_LINES)) return -1;
	return 0;
}

/* Two slots, alternating, but a version bump also changes the slot size
 * (the gap before the CRC): try the current size first, then every past
 * one, so a file saved just before an update still reads back as itself
 * instead of as a freshly born pet. */
int gz_load(const uint8_t *buf, int n, GzPet *p)
{
	static const int sizes[] = { GZ_SLOT, GZ_SLOT_V2 };
	unsigned i;

	for (i = 0; i < sizeof sizes / sizeof sizes[0]; i++)
		if (n >= 2 * sizes[i] && gz_choose(buf, buf + sizes[i], p) == 0)
			return 0;
	return -1;
}

int gz_choose(const uint8_t *a, const uint8_t *b, GzPet *p)
{
	GzPet x, y;
	int okx = gz_unpack(a, &x) == 0, oky = gz_unpack(b, &y) == 0;

	if (!okx && !oky) return -1;
	if (okx && (!oky || (int32_t) (x.counter - y.counter) >= 0)) *p = x;
	else *p = y;
	return 0;
}

/* ---- tasks ---- */

static const char *const kname[GZ_NKINDS] = { "", "sortmenu", "sorttunes", "blediff",
	"dupes", "empty", "noise", "field", "mersenne", "pi", "collatz", "primes",
	"life", "fiction", "game", "bertso" };

static const char *field(const char *s, char *out, int max)	/* up to a TAB; returns next */
{
	int n = 0;

	while (*s && *s != '\t') {
		if (n < max - 1) out[n++] = *s;
		s++;
	}
	out[n] = 0;
	return *s == '\t' ? s + 1 : s;
}

static int flagset(const char *list, const char *const *names, int nn)
{
	char w[12];
	int m = 0, i, n;

	while (*list) {
		n = 0;
		while (*list && *list != ',') {
			if (n < 11) w[n++] = *list;
			list++;
		}
		w[n] = 0;
		if (*list) list++;
		for (i = 0; i < nn; i++)
			if (strcmp(w, names[i]) == 0) m |= 1 << i;
	}
	return m;
}

int gz_task_parse(const char *line, GzTask *t)
{
	static const char *const nn[] = { "launcher", "radio", "ble", "power", "sd" };
	static const char *const fn[] = { "ck", "bg", "real" };
	char f[16];
	int i, v;

	if (!*line || *line == '#') return -1;
	memset(t, 0, sizeof *t);
	line = field(line, f, sizeof f);
	if (!f[0] || strlen(f) >= sizeof t->id) return -1;
	strcpy(t->id, f);
	line = field(line, f, sizeof f);
	for (i = 1; i < GZ_NKINDS; i++)
		if (strcmp(f, kname[i]) == 0) t->kind = (uint8_t) i;
	if (!t->kind) return -1;
	line = field(line, f, sizeof f);
	for (v = 0, i = 0; f[i] >= '0' && f[i] <= '9' && i < 5; i++) v = v * 10 + f[i] - '0';
	if (i == 0 || f[i] || v < 1 || v > 9999) return -1;
	t->minutes = (uint16_t) v;
	line = field(line, f, sizeof f);
	t->needs = (uint8_t) flagset(f, nn, 5);
	line = field(line, f, sizeof f);
	t->flags = (uint8_t) flagset(f, fn, 3);
	(void) field(line, t->title, sizeof t->title);
	return t->title[0] ? 0 : -1;
}

void gz_bertso_pair(int line, int idx, int *a, int *b)
{
	/* A bijection of 0..GZ_BERTSO_SPACE-1 with no storage: multiplying
	 * by an odd number is invertible mod a power of two, so as idx
	 * runs over the whole range, v does too, in a different order a
	 * different (odd) line gets - good enough for "what order does
	 * the pet try things in", not a cryptographic shuffle. */
	uint32_t m = (uint32_t) (2 * line + 1);
	uint32_t v = ((uint32_t) idx * m + (uint32_t) line * 97u + 13u)
		& (uint32_t) (GZ_BERTSO_SPACE - 1);

	*a = (int) (v / GZ_NLOCK);
	*b = (int) (v % GZ_NLOCK);
}

int gz_bertso_next(GzPet *p, int line, int *a, int *b)
{
	if (p->bertso_found >> line & 1) return 0;
	if (p->bertso_tries[line] >= GZ_BERTSO_SPACE) return 0;
	gz_bertso_pair(line, p->bertso_tries[line], a, b);
	p->bertso_tries[line]++;
	return 1;
}

void gz_bertso_mark(GzPet *p, int line)
{
	p->bertso_found = (uint8_t) (p->bertso_found | 1 << line);
}

int gz_bertso_done(const GzPet *p)
{
	return (p->bertso_found & ((1 << GZ_BERTSO_LINES) - 1))
		== (1 << GZ_BERTSO_LINES) - 1;
}
int gz_offer(uint32_t n, uint32_t key, const uint16_t *recent, int nrecent, uint16_t out[3])
{
	uint32_t s = key ? key : 1, c;
	int got = 0, pass, tries, j, bad;

	if (n == 0) return 0;
	for (pass = 0; pass < 2 && got < 3; pass++)
		for (tries = 0; tries < 96 && got < 3 && got < (int) n; tries++) {
			c = rnd(&s) % n;
			bad = 0;
			for (j = 0; j < got; j++) if (out[j] == c) bad = 1;
			if (pass == 0)
				for (j = 0; j < nrecent; j++) if (recent[j] == c) bad = 1;
			if (!bad) out[got++] = (uint16_t) c;
		}
	return got;
}
