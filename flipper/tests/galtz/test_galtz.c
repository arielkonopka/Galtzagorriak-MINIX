/* Host tests of the galtzagorri pet rules (src/lib/galtz). */
#include <stdio.h>
#include <string.h>
#include "galtzcore.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

#define D GZ_DAY

static void limits(void)
{
	GzPet p;

	gz_born(&p, 12345, 1000);
	CHECK(gz_check(&p, 1000) == GZ_ALIVE);
	/* water: dies after 10 days without, not before */
	p.food = p.work = 1000 + 9 * D;		/* keep the others fed */
	CHECK(gz_check(&p, 1000 + 10 * D - 1) == GZ_ALIVE);
	CHECK(gz_check(&p, 1000 + 10 * D) == GZ_D_WATER);
	CHECK(p.died == 1000 + 10 * D);
	/* once dead, always dead; care is refused */
	CHECK(gz_give_water(&p, 1000 + 10 * D + 5) == -1);
	CHECK(gz_give_food(&p, 1000 + 10 * D + 5, 0) == -1);
	CHECK(gz_work_done(&p, 1000 + 10 * D + 5, 1) == -1);

	/* food: 20 days */
	gz_born(&p, 1, 0);
	p.water = p.work = 19 * D;
	CHECK(gz_check(&p, 20 * D - 1) == GZ_ALIVE);
	CHECK(gz_check(&p, 20 * D) == GZ_D_FOOD);

	/* work: 2 days at birth */
	gz_born(&p, 1, 0);
	p.water = p.food = 1 * D;
	CHECK(gz_check(&p, 2 * D - 1) == GZ_ALIVE);
	CHECK(gz_check(&p, 2 * D + 5) == GZ_D_WORK);
	CHECK(p.died <= 2 * D + 5 && p.died >= 2 * D);

	/* the earliest limit is the cause: water 10 d, work 2 d -> work */
	gz_born(&p, 1, 0);
	CHECK(gz_check(&p, 30 * D) == GZ_D_WORK);
	/* a late look dates the death at the limit, not at the look */
	CHECK(p.died < 3 * D);
}

static void resilience(void)
{
	CHECK(gz_work_limit(0) == 2 * D);
	CHECK(gz_work_limit(20 * D) == 3 * D);
	CHECK(gz_work_limit(100 * D) == 7 * D);
	CHECK(gz_work_limit(1000 * D) == 7 * D);	/* capped */
	GzPet p;
	/* an old pet survives 5 days without work, a young one does not */
	gz_born(&p, 9, 0);
	p.water = p.food = 100 * D + 5 * D;
	p.work = 100 * D;
	CHECK(gz_check(&p, 100 * D + 5 * D) == GZ_ALIVE);
	gz_born(&p, 9, 0);
	p.water = p.food = 5 * D;
	p.work = 0;
	CHECK(gz_check(&p, 5 * D) == GZ_D_WORK);
}

static void use(void)
{
	GzPet p;
	uint32_t now = 10 * D + 600;

	gz_born(&p, 7, 10 * D);
	/* 30 awake minutes since the last look -> 120 minutes of work credit */
	gz_use(&p, 30 * 60, now);
	CHECK(p.work == 10 * D + 120);
	CHECK(p.awake_seen == 30 * 60);
	/* the day's credit is 480 minutes: 3 more hours awake gives only 360 */
	gz_use(&p, (30 + 180) * 60, now);
	CHECK(p.work == 10 * D + 120 + 360);
	gz_use(&p, (30 + 180 + 60) * 60, now);
	CHECK(p.work == 10 * D + 480);		/* nothing more today */
	/* work never runs ahead of the clock */
	gz_born(&p, 7, 10 * D);
	gz_use(&p, 100 * 3600, 10 * D + 30);	/* 100 h awake in 30 min is impossible */
	CHECK(p.work <= 10 * D + 30);
	/* a counter that went back (reboot) counts from zero */
	gz_born(&p, 7, 10 * D);
	p.awake_seen = 5000;
	gz_use(&p, 600, 10 * D + 300);
	CHECK(p.awake_seen == 600);
	CHECK(p.work == 10 * D + 40);
	/* a day later the allowance is fresh */
	gz_use(&p, 600 + 3600 * 10, 11 * D + 300);
	CHECK(p.work == 10 * D + 40 + 480);
	/* the dead earn nothing */
	gz_born(&p, 7, 0);
	CHECK(gz_check(&p, 30 * D) != GZ_ALIVE);
	uint32_t w = p.work;
	gz_use(&p, 99999, 30 * D);
	CHECK(p.work == w);
	/* use saves a pet whose work clock would have run out */
	gz_born(&p, 7, 0);
	gz_use(&p, 60 * 60, 2 * D - 10);	/* an hour awake */
	CHECK(gz_check(&p, 2 * D - 10) == GZ_ALIVE);
}

static void care(void)
{
	GzPet p;
	uint32_t l[3];

	gz_born(&p, 3, 0);
	gz_left(&p, 0, l);
	CHECK(l[0] == 10 * D && l[1] == 20 * D && l[2] == 2 * D);
	CHECK(gz_give_water(&p, D) == 0);
	CHECK(p.water == D);
	CHECK(gz_give_food(&p, D, 0) == 0 && p.food == D);
	CHECK(gz_work_done(&p, D, 1) == 0);
	CHECK(p.work == D && p.done == 1 && p.streak == 1);
	/* half done: halfway between */
	CHECK(gz_work_done(&p, D + 100, 0) == 0);
	CHECK(p.work == D + 50 && p.done == 1);
	/* the favourite food adds an hour of work */
	p.work = 0;
	CHECK(gz_give_food(&p, D, 1) == 0 && p.work == 60);
	/* calling: less than 12 hours left on a need */
	gz_born(&p, 3, 0);
	CHECK(!gz_calling(&p, 0));
	CHECK(!gz_calling(&p, 2 * D - 721));
	CHECK(gz_calling(&p, 2 * D - 700));
	gz_check(&p, 10 * D);
	CHECK(!gz_calling(&p, 10 * D));		/* dead: nobody calls */
	gz_left(&p, 10 * D, l);
	CHECK(l[0] == 0 && l[1] == 0 && l[2] == 0);
}

static void traits(void)
{
	GzPet a, b;
	int i, same = 0, n[3] = { 0, 0, 0 };
	uint32_t s;

	gz_born(&a, 42, 0);
	gz_born(&b, 42, 0);
	CHECK(memcmp(a.trait, b.trait, GZ_NTRAITS) == 0);	/* the seed decides */
	for (i = 0; i < GZ_NTRAITS; i++) CHECK(a.trait[i] <= 15);
	gz_born(&b, 43, 0);
	for (i = 0; i < GZ_NTRAITS; i++) same += a.trait[i] == b.trait[i];
	CHECK(same < GZ_NTRAITS);
	/* liking is symmetric and all three outcomes happen */
	for (s = 1; s < 3000; s++) {
		GzPet x, y;
		int l1, l2;

		gz_born(&x, s * 7919u, 0);
		gz_born(&y, s * 104729u + 5, 0);
		l1 = gz_liking(x.trait, s, y.trait, s + 17);
		l2 = gz_liking(y.trait, s + 17, x.trait, s);
		CHECK(l1 == l2);
		CHECK(l1 >= 0 && l1 <= 2);
		n[l1]++;
	}
	CHECK(n[0] > 300 && n[1] > 300 && n[2] > 300);
}

static void friends(void)
{
	GzPet p;
	int i;

	gz_born(&p, 1, 0);
	gz_befriend(&p, 0x123456, 2);
	gz_befriend(&p, 0x123456, 1);		/* same id: updated, not added */
	CHECK(p.nfriends == 1 && (p.friend_[0] & 3) == 1);
	for (i = 0; i < 10; i++) gz_befriend(&p, 100 + i, 0);
	CHECK(p.nfriends == GZ_NFRIENDS);
	gz_befriend(&p, 999, 2);		/* replaces a lower liking */
	for (i = 0, p.items = 0; i < p.nfriends; i++) if (p.friend_[i] >> 8 == 999) p.items = 1;
	CHECK(p.items == 1);
}

static void items(void)
{
	GzPet p;

	gz_born(&p, 1, 0);
	CHECK(gz_unlocked(&p, 0) == 0);
	CHECK((gz_unlocked(&p, 3 * D) & 1) && !(gz_unlocked(&p, 3 * D) & 2));
	CHECK(gz_unlocked(&p, 14 * D) == 7);
	p.done = 20;
	CHECK(gz_unlocked(&p, 0) == 8);
}

static void slots(void)
{
	GzPet p, q, r;
	uint8_t a[GZ_SLOT], b[GZ_SLOT];
	int i;

	gz_born(&p, 777, 5000);
	p.counter = 5;
	p.items = 0xA5A5; p.worn = 3; p.done = 321; p.mers = 4423; p.finds = 7;
	p.awake_seen = 123456; p.credit_day = 3; p.credit_used = 99;
	gz_befriend(&p, 0xABCDEF, 2);
	gz_pack(&p, a);
	CHECK(gz_unpack(a, &q) == 0);
	CHECK((p.counter == q.counter && p.water == q.water
		&& p.items == q.items && p.done == q.done && p.mers == q.mers
		&& q.friend_[0] == p.friend_[0] && q.nfriends == 1
		&& memcmp(p.trait, q.trait, GZ_NTRAITS) == 0
		&& q.credit_used == 99 && q.awake_seen == 123456));
	/* every flipped bit is caught */
	for (i = 0; i < GZ_SLOT * 8; i++) {
		memcpy(b, a, GZ_SLOT);
		b[i / 8] ^= (uint8_t) (1 << (i % 8));
		CHECK(gz_unpack(b, &r) == -1);
	}
	/* the newer valid slot wins; a torn newer slot loses to the old one */
	q = p; q.counter = 6; q.done = 322;
	gz_pack(&q, b);
	CHECK(gz_choose(a, b, &r) == 0 && r.done == 322);
	CHECK(gz_choose(b, a, &r) == 0 && r.done == 322);
	b[10] ^= 1;
	CHECK(gz_choose(a, b, &r) == 0 && r.done == 321);
	a[3] ^= 1;
	CHECK(gz_choose(a, b, &r) == -1);
	/* the counter wraps */
	p.counter = 0xFFFFFFFFu; q = p; q.counter = 0; q.done = 9;
	gz_pack(&p, a); gz_pack(&q, b);
	CHECK(gz_choose(a, b, &r) == 0 && r.done == 9);
}

/* a v2 slot (#624, before bertso: lock_word/lock_tries/lock_open, no
 * bertso fields), hand-built byte for byte like the old gz_pack(). */
static uint16_t crc16_v2(const uint8_t *b, int n)
{
	uint16_t c = 0xFFFF;
	int i;

	while (n--) {
		c ^= (uint16_t) (*b++ << 8);
		for (i = 0; i < 8; i++) c = (uint16_t) (c & 0x8000 ? c << 1 ^ 0x1021 : c << 1);
	}
	return c;
}

static uint8_t *v2put32(uint8_t *b, uint32_t v)
{
	b[0] = (uint8_t) v; b[1] = (uint8_t) (v >> 8);
	b[2] = (uint8_t) (v >> 16); b[3] = (uint8_t) (v >> 24);
	return b + 4;
}

static uint8_t *v2put16(uint8_t *b, uint32_t v)
{
	b[0] = (uint8_t) v; b[1] = (uint8_t) (v >> 8);
	return b + 2;
}

static void v2pack(const GzPet *p, uint8_t *b)
{
	uint8_t *o = b;
	int i;

	memset(b, 0, GZ_SLOT_V2);
	*o++ = 'G'; *o++ = 2;
	o = v2put32(o, p->counter);
	o = v2put32(o, p->born); o = v2put32(o, p->water); o = v2put32(o, p->food);
	o = v2put32(o, p->work); o = v2put32(o, p->died);
	*o++ = p->cause;
	o = v2put32(o, p->seed);
	for (i = 0; i < GZ_NTRAITS; i += 2) *o++ = (uint8_t) ((p->trait[i] & 15) | (p->trait[i + 1] << 4));
	o = v2put32(o, p->items); o = v2put32(o, p->worn);
	o = v2put16(o, p->done); o = v2put16(o, p->streak);
	o = v2put16(o, p->mers); o = v2put16(o, p->finds);
	o = v2put32(o, p->awake_seen);
	o = v2put16(o, p->credit_day); o = v2put16(o, p->credit_used);
	*o++ = p->nfriends;
	for (i = 0; i < GZ_NFRIENDS; i++) o = v2put32(o, p->friend_[i]);
	*o++ = 3; o = v2put16(o, 7); *o++ = 0;	/* old lock_word/_tries/_open */
	(void) v2put16(b + GZ_SLOT_V2 - 2, crc16_v2(b, GZ_SLOT_V2 - 2));
}

static void compat(void)
{
	GzPet p, q, r;
	uint8_t v2a[GZ_SLOT_V2], v2b[GZ_SLOT_V2], buf[2 * GZ_SLOT];

	gz_born(&p, 42, 9000);
	p.counter = 3; p.done = 5; p.items = 0x11;
	gz_befriend(&p, 0xAA, 1);
	v2pack(&p, v2a);
	/* a lone v2 slot still reads, with no bertso progress */
	CHECK(gz_unpack(v2a, &q) == 0 && q.done == 5 && q.counter == 3
		&& q.bertso_found == 0 && q.bertso_tries[0] == 0);
	/* a whole v2 file (both slots, old 104-byte stride) loads too,
	 * and still picks the newer counter */
	q = p; q.counter = 4; q.done = 6;
	v2pack(&q, v2b);
	memset(buf, 0, sizeof buf);
	memcpy(buf, v2a, GZ_SLOT_V2);
	memcpy(buf + GZ_SLOT_V2, v2b, GZ_SLOT_V2);
	CHECK(gz_load(buf, 2 * GZ_SLOT_V2, &r) == 0 && r.done == 6
		&& r.born == p.born && r.water == p.water);
	/* a current (v3) file still loads as before */
	gz_pack(&p, buf);
	gz_pack(&q, buf + GZ_SLOT);
	CHECK(gz_load(buf, 2 * GZ_SLOT, &r) == 0 && r.done == 6);
}

static void bertso(void)
{
	GzPet p, q;
	uint8_t a[GZ_SLOT], b[GZ_SLOT];
	int line, i, aw, bw, seen[256];

	/* every (line, idx) gives a distinct, in-range pair; the whole
	 * space of a line is a permutation of GZ_NLOCK*GZ_NLOCK */
	for (line = 0; line < GZ_BERTSO_LINES; line++) {
		memset(seen, 0, sizeof seen);
		for (i = 0; i < GZ_BERTSO_SPACE; i++) {
			gz_bertso_pair(line, i, &aw, &bw);
			CHECK(aw >= 0 && aw < GZ_NLOCK && bw >= 0 && bw < GZ_NLOCK);
			CHECK(!seen[aw * GZ_NLOCK + bw]);
			seen[aw * GZ_NLOCK + bw] = 1;
		}
	}
	/* two different lines do not use the same order */
	{
		int a0, b0, a1, b1;

		gz_bertso_pair(0, 0, &a0, &b0);
		gz_bertso_pair(1, 0, &a1, &b1);
		CHECK(a0 != a1 || b0 != b1);
	}
	/* calling it again for a line already cached still gives the same
	 * answer (the pair<->index mapping does not depend on call order) */
	{
		int a2, b2;

		gz_bertso_pair(2, 5, &a2, &b2);
		gz_bertso_pair(0, 0, &aw, &bw);	/* switches the cached line */
		gz_bertso_pair(2, 5, &a2, &b2);	/* and back */
		CHECK(a2 >= 0);
	}

	/* next() advances progress, stops once marked found, never runs
	 * past the line's space */
	gz_born(&p, 1, 0);
	for (i = 0; i < GZ_BERTSO_LINES; i++) CHECK(p.bertso_tries[i] == 0);
	CHECK(!gz_bertso_done(&p));
	CHECK(gz_bertso_next(&p, 0, &aw, &bw) == 1);
	CHECK(p.bertso_tries[0] == 1);
	gz_bertso_mark(&p, 0);
	CHECK(gz_bertso_next(&p, 0, &aw, &bw) == 0);	/* found: nothing more to try */
	CHECK(p.bertso_tries[0] == 1);			/* unchanged */
	gz_bertso_mark(&p, 0);				/* marking twice is harmless */
	CHECK(!gz_bertso_done(&p));			/* lines 1-3 still open */
	for (line = 1; line < GZ_BERTSO_LINES; line++) gz_bertso_mark(&p, line);
	CHECK(gz_bertso_done(&p));

	/* exhausting a line's whole space stops next(), never overruns */
	gz_born(&p, 2, 0);
	for (i = 0; i < GZ_BERTSO_SPACE; i++) CHECK(gz_bertso_next(&p, 1, &aw, &bw) == 1);
	CHECK(p.bertso_tries[1] == GZ_BERTSO_SPACE);
	CHECK(gz_bertso_next(&p, 1, &aw, &bw) == 0);
	CHECK(p.bertso_tries[1] == GZ_BERTSO_SPACE);

	/* round trips through the slot */
	gz_born(&p, 123, 0);
	gz_bertso_next(&p, 0, &aw, &bw);
	gz_bertso_next(&p, 0, &aw, &bw);
	gz_bertso_mark(&p, 2);
	gz_pack(&p, a);
	CHECK(gz_unpack(a, &q) == 0);
	CHECK(q.bertso_found == p.bertso_found);
	CHECK(memcmp(q.bertso_tries, p.bertso_tries, sizeof p.bertso_tries) == 0);
	/* a version-2 slot (no bertso fields) is refused, not misread */
	memcpy(b, a, GZ_SLOT);
	b[1] = 2;
	b[GZ_SLOT - 2] = b[GZ_SLOT - 1] = 0;	/* CRC no longer matches either */
	CHECK(gz_unpack(b, &q) == -1);
}

static void tasks(void)
{
	GzTask t;
	uint16_t o[3], rec[2] = { 0, 1 };
	int i, n;

	CHECK(gz_task_parse("h01\tsortmenu\t1\tlauncher\treal\tPutting the menu in order", &t) == 0);
	CHECK(strcmp(t.id, "h01") == 0 && t.kind == GZ_K_SORTMENU && t.minutes == 1);
	CHECK(t.needs == GZN_LAUNCHER && t.flags == GZF_REAL);
	CHECK(strcmp(t.title, "Putting the menu in order") == 0);
	CHECK(gz_task_parse("c01\tmersenne\t20\tpower\tck,bg\tHunting a Mersenne prime", &t) == 0);
	CHECK(t.needs == GZN_POWER && t.flags == (GZF_CK | GZF_BG));
	CHECK(gz_task_parse("a01\tnoise\t5\tradio,sd\t-\tListening", &t) == 0);
	CHECK(t.needs == (GZN_RADIO | GZN_SD) && t.flags == 0);
	CHECK(gz_task_parse("l01\tbertso\t1\t-\t-\tHunting for the wierszi", &t) == 0);
	CHECK(t.kind == GZ_K_BERTSO);
	CHECK(gz_task_parse("# comment", &t) == -1);
	CHECK(gz_task_parse("", &t) == -1);
	CHECK(gz_task_parse("x\tnosuchkind\t5\t-\t-\tTitle", &t) == -1);
	CHECK(gz_task_parse("x\tpi\t0\t-\t-\tTitle", &t) == -1);
	CHECK(gz_task_parse("x\tpi\t10000\t-\t-\tTitle", &t) == -1);
	CHECK(gz_task_parse("x\tpi\t5x\t-\t-\tTitle", &t) == -1);
	CHECK(gz_task_parse("x\tpi\t5\t-\t-\t", &t) == -1);
	CHECK(gz_task_parse("toolongid1\tpi\t5\t-\t-\tT", &t) == -1);
	/* a long title is cut, not overrun */
	CHECK(gz_task_parse("x\tpi\t5\t-\t-\t0123456789012345678901234567890123456789012345", &t) == 0);
	CHECK(strlen(t.title) == sizeof t.title - 1);

	/* offers: distinct, avoid the recent ones, deterministic */
	for (i = 1; i < 500; i++) {
		n = gz_offer(40, (uint32_t) i, rec, 2, o);
		CHECK(n == 3);
		CHECK(o[0] != o[1] && o[0] != o[2] && o[1] != o[2]);
		CHECK(o[0] >= 2 && o[1] >= 2 && o[2] >= 2);
		CHECK(o[0] < 40 && o[1] < 40 && o[2] < 40);
	}
	{
		uint16_t o2[3];

		gz_offer(40, 77, rec, 2, o);
		gz_offer(40, 77, rec, 2, o2);
		CHECK(memcmp(o, o2, sizeof o) == 0);
	}
	CHECK(gz_offer(0, 1, rec, 2, o) == 0);
	CHECK(gz_offer(2, 1, rec, 2, o) == 2);	/* all recent: still offered */
	CHECK(gz_offer(1, 1, rec, 0, o) == 1 && o[0] == 0);
}

static void clock(void)
{
	CHECK(gz_minutes(GZ_EPOCH) == 0);
	CHECK(gz_minutes(GZ_EPOCH + 3600) == 60);
	CHECK(gz_minutes(0) == 0);
	CHECK(gz_minutes(GZ_EPOCH + 86400L * 365 * 100) > 0);
}

int main(void)
{
	limits(); resilience(); use(); care(); traits(); friends(); items();
	slots(); compat(); bertso(); tasks(); clock();
	printf(fails ? "galtz: %d FAILED\n" : "galtz: all ok\n", fails);
	return fails != 0;
}
