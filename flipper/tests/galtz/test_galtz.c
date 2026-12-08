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

static void lock(void)
{
	GzPet p, q;
	uint8_t a[GZ_SLOT], b[GZ_SLOT];
	uint8_t order[GZ_NLOCK];
	int i, word = -1, seen[GZ_NLOCK] = { 0 };

	gz_born(&p, 55, 0);
	CHECK(p.lock_word < GZ_NLOCK);
	gz_lock_order(p.seed, order);
	for (i = 0; i < GZ_NLOCK; i++) {
		CHECK(order[i] < GZ_NLOCK);
		CHECK(!seen[order[i]]);
		seen[order[i]] = 1;
	}
	/* the same seed gives the same order every time */
	{
		uint8_t order2[GZ_NLOCK];

		gz_lock_order(p.seed, order2);
		CHECK(memcmp(order, order2, GZ_NLOCK) == 0);
	}
	/* trying one word at a time eventually opens it, and never loses it
	 * once open; it never tries more than GZ_NLOCK in total */
	for (i = 0; i < GZ_NLOCK && !p.lock_open; i++) gz_lock_try(&p, 1, &word);
	CHECK(p.lock_open == 1);
	CHECK(word == p.lock_word);
	CHECK(p.lock_tries <= GZ_NLOCK);
	CHECK(gz_lock_try(&p, 5, &word) == 1);		/* stays open */
	CHECK(p.lock_tries <= GZ_NLOCK);		/* no further tries wasted */

	/* a big n is capped, never runs past the order */
	gz_born(&p, 9, 0);
	CHECK(gz_lock_try(&p, 1000, &word) == 1);
	CHECK(p.lock_tries <= GZ_NLOCK && p.lock_tries >= 1);
	CHECK(word == p.lock_word);
	CHECK(gz_lock_try(&p, 1000, &word) == 1);	/* stays capped, stays open */
	CHECK(p.lock_tries <= GZ_NLOCK);

	/* round trips through the slot */
	gz_born(&p, 123, 0);
	gz_lock_try(&p, 3, &word);
	gz_pack(&p, a);
	CHECK(gz_unpack(a, &q) == 0);
	CHECK(q.lock_word == p.lock_word && q.lock_tries == p.lock_tries
		&& q.lock_open == p.lock_open);
	/* a version-1 slot (no lock fields) is refused, not misread */
	memcpy(b, a, GZ_SLOT);
	b[1] = 1;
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
	CHECK(gz_task_parse("l01\tlock\t1\t-\t-\tPicking at the toy lock", &t) == 0);
	CHECK(t.kind == GZ_K_LOCK);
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
	slots(); lock(); tasks(); clock();
	printf(fails ? "galtz: %d FAILED\n" : "galtz: all ok\n", fails);
	return fails != 0;
}
