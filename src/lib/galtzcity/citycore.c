/* SPDX-License-Identifier: GPL-3.0-or-later
 * citycore - the rules of Galtzagorriak (citycore.h).
 */
#include <sys/types.h>
#include <string.h>
#include <unistd.h>
#include "citycore.h"

#define DEFENCE		11		/* what a being needs to hit Loti */

static int at(int fd, long off, void *to, unsigned n)
{
	return lseek(fd, (off_t) off, SEEK_SET) == (off_t) off &&
	       read(fd, (char *) to, n) == (int) n;
}

int cc_world(int fd, CcWorld *w)
{
	return at(fd, 0L, w, sizeof *w) && memcmp(w->magic, "GZW1", 4) == 0 &&
	       w->places > 0 && w->home < w->places && w->forge < w->places &&
	       w->vault < w->places;
}

void cc_hunt_at(CcState *s, int hx, int hy)
{
	s->hunt_at = (uint8_t) (hx < 0 ? CC_BEHIND : (hx & 15) | (hy & 15) << 4);
	s->hunt_far = (uint8_t) ((s->hunt_far & ~7) | (hx < 0 ? 0 : hx >> 4 | hy >> 4 << 1 |
						       (s->hunt_at == CC_BEHIND) << 2));
}

int cc_place(int fd, const CcWorld *w, unsigned n, CcPlace *p)
{
	int i;

	if (n >= w->places ||
	    !at(fd, (long) sizeof *w + (long) n * (long) sizeof *p, p, sizeof *p))
		return 0;
	/* a damaged card must not lead out of the world */
	if (p->kind >= CC_KINDS) return 0;
	if (p->look >= CC_UNDERPASS) p->kind = CC_STREET;
	if (p->size >= CC_SIZES) p->size = CC_SMALL;
	for (i = 0; i < 5; i++)
		if (p->out[i] >= w->places) p->out[i] = CC_NONE;
	return 1;
}

int cc_name(int fd, const CcWorld *w, unsigned name, char *to)
{
	long tab = (long) sizeof *w + (long) w->places * (long) sizeof(CcPlace);
	uint16_t off;
	int n;

	to[0] = 0;
	if (name >= w->names || !at(fd, tab + 2L * name, &off, 2) ||
	    off >= w->text) return 0;
	if (lseek(fd, (off_t) (tab + 2L * w->names + off), SEEK_SET) < 0) return 0;
	n = read(fd, to, CC_NAME - 1);
	to[n > 0 ? n : 0] = 0;		/* the next names follow its own NUL */
	return n > 0;
}

int cc_ways(int fd, const CcWorld *w, unsigned n, uint16_t way[4])
{
	long tab = (long) sizeof *w + (long) w->places * (long) sizeof(CcPlace) + 2L * w->names +
		   w->text + (w->text & 1);
	int d;

	if (n >= w->places || !at(fd, tab + 8L * (long) n, way, 8)) n = CC_NONE;
	for (d = 0; d < 4; d++) if (n == CC_NONE || way[d] >= w->names) way[d] = CC_NONE;
	return n != CC_NONE;
}

int cc_extras(int fd, const CcWorld *w, unsigned first, CcExtra *to, int most)
{
	long tab = (long) sizeof *w + (long) w->places * (long) (sizeof(CcPlace) + 8) + 2L * w->names +
		   w->text + (w->text & 1);
	uint16_t n;
	int i;

	if (!at(fd, tab, &n, 2) || first >= n) return 0;
	if (most > (int) (n - first)) most = (int) (n - first);
	if (!at(fd, tab + 2 + (long) first * (long) sizeof *to, to, (unsigned) most * sizeof *to)) return 0;
	for (i = 0; i < most; i++)
		if (to[i].from >= w->places || to[i].to >= w->places || to[i].name >= w->names) return i;
	return most;
}

int cc_extra(int fd, const CcWorld *w, unsigned n, CcExtra to[CC_EXTRAS])
{
	CcExtra row[16];
	unsigned first = 0;
	int i, k, got = 0;

	while ((k = cc_extras(fd, w, first, row, 16)) > 0) {
		for (i = 0; i < k && row[i].from <= n; i++)
			if (row[i].from == n && got < CC_EXTRAS) to[got++] = row[i];
		if (i < k) break;
		first += (unsigned) k;
	}
	return got;
}

static const uint16_t booth[CC_BOOTHS] = { 1252, 1525, 1738, 457, 943, 1098, 937, 2230, 3060, 1728, 2141, 335, 2508, 371, 263, 1937 };	/* as BOOTH_1 on in says.txt */

unsigned cc_booth_at(int n) { return booth[n]; }

int cc_booth(unsigned place)
{
	int i;

	for (i = 0; i < CC_BOOTHS; i++) if (booth[i] == place) return i;
	return -1;
}

int cc_being(int fd, unsigned n, CcBeing *b)
{
	if (!at(fd, (long) n * (long) sizeof *b, b, sizeof *b)) return 0;
	b->name[sizeof b->name - 1] = 0;
	return b->die > 0;
}

/*---- state ---------------------------------------------------------------*/

static uint32_t sum(const void *s, unsigned n)
{
	const uint8_t *p = (const uint8_t *) s;
	uint32_t h = 2166136261UL;

	while (n--) h = (h ^ *p++) * 16777619UL;
	return h;
}

#define SUMMED	(sizeof(CcState) - 4)
#define COPY(i)	(2L * (CC_OLD + 4) + 2L * (CC_MID + 4) + 2L * (CC_LATE + 4) + 2L * (CC_THEN + 4) + 2L * (CC_FIVE + 4) + (long) (i) * (long) sizeof(CcState))

/* A copy as 1.0 to 1.2 (i 0, 1), 1.3 to 1.11 (2, 3), 1.12 to 1.42 (4, 5) or 1.43 to
 * 1.52 (6, 7) wrote it, made into a new one.  It keeps its sum: a phone may have started from it. */
static int old(int fd, int i, CcState *t)
{
	static const struct { uint8_t size; uint32_t magic; } was[5] = {
		{ CC_OLD, CC_MAGIC1 }, { CC_MID, CC_MAGIC2 }, { CC_LATE, CC_MAGIC3 }, { CC_THEN, CC_MAGIC4 },
		{ CC_FIVE, CC_MAGIC5 } };
	int n = was[i / 2].size, k;
	long from = (long) (i & 1) * (n + 4);

	for (k = 0; k < i / 2; k++) from += 2L * (was[k].size + 4);
	memset(t, 0, sizeof *t);
	if (!at(fd, from, t, n) || read(fd, (char *) &t->sum, 4) != 4 ||
	    t->magic != was[i / 2].magic || t->sum != sum(t, (unsigned) n)) return 0;
	t->magic = CC_MAGIC;
	if (i > 1) return 1;
	t->packed = t->pack[CCI_WINE] = t->lies;
	t->lies = 0;
	return 1;
}

void cc_new(CcState *s, const CcWorld *w, uint32_t seed)
{
	memset(s, 0, sizeof *s);
	s->scale = 1;
	s->magic = CC_MAGIC;
	s->seed = seed ? seed : 1;
	s->place = s->from = w->home;
	s->hp = s->hpmax = 20;
	s->mp = s->mpmax = 12;
	s->euros = CC_GRANT;
	s->scene = CCS_TALE;
	s->hx = CC_CENTRE;
	s->fate = (uint8_t) (s->seed ^ s->seed >> 7);
	s->cast = (uint8_t) (s->seed >> 9 ^ s->seed >> 17);
}

int cc_load(int fd, CcState *s)
{
	CcState t;
	int i, ok = 0;

	for (i = 0; i < 12; i++) {
		if (i < 2 ? !at(fd, COPY(i), &t, sizeof t) || t.magic != CC_MAGIC ||
		    t.sum != sum(&t, SUMMED) : !old(fd, i - 2, &t)) continue;
		if (t.seed == 0) continue;
		if (!ok || t.turn > s->turn) *s = t;
		ok = 1;
	}
	/* before 1.60 Nostalgia was no skill, and always on */
	if (ok && s->angel == CCG_NOSTALGIA) cc_give(s, CC_NOST);
	if (ok && !s->scale) {		/* and every use past CC_EXACT was written down */
		for (i = 0; i < SP_ALL; i++)
			if (s->uses[i] > CC_EXACT) s->uses[i] = (uint8_t) (CC_EXACT + (s->uses[i] - CC_EXACT) / CC_COARSE);
		s->scale = 1;
	}
	return ok;
}

int cc_save(int fd, CcState *s)
{
	s->turn++;			/* odd and even turns: the two copies */
	s->sum = sum(s, SUMMED);
	if (lseek(fd, (off_t) COPY(s->turn & 1), SEEK_SET) >= 0 &&
	    write(fd, (char *) s, sizeof *s) == (int) sizeof *s) return 1;
	s->turn--;			/* the next one goes here again, not over the good copy */
	return 0;
}

void cc_hide(CcState *s, int fd, const CcWorld *w)
{
	CcPlace p;
	int i, n;

	/* one place in eight there is such a sewer */
	for (i = 0; s->remote == 0 && i < 500; i++) {
		n = cc_roll(s, CC_PRAGA) - 1;
		if (n < w->places && cc_place(fd, w, (unsigned) n, &p) && p.kind == CC_SEWER && !p.poi)
			s->remote = (uint16_t) n;
	}
}

void cc_cab(CcState *s, int fd, const CcWorld *w, int forge)
{
	CcPlace p;
	int d, to = CC_POLI;

	if (forge && cc_place(fd, w, w->forge, &p))
		for (d = 0; d < 5; d++) if (p.out[d] != CC_NONE) { to = p.out[d]; break; }
	s->from = s->place;
	s->place = (uint16_t) to;
	s->stands = s->lies = 0;
	s->hx = CC_CENTRE;
}

int cc_gulik(CcState *s)
{
	s->guliks++;
	/* the first two show both kinds, then the dice choose */
	s->favour = (uint8_t) (s->guliks <= 2 ? s->guliks : cc_roll(s, CCF_KINDS - 1));
	s->favour_left = s->guliks % 5 ? CCF_STEPS : CCF_ERIS;
	return s->favour;
}

int cc_owns(const CcState *s, int gift)
{
	return gift >= 1 && gift <= CC_BAG &&
	       (s->bag[(gift - 1) / 8] >> ((gift - 1) % 8) & 1);
}

static int on(const CcState *s, int gift)
{
	int i;

	for (i = 0; i < CC_WORN; i++) if (s->worn[i] == gift) return 1;
	return 0;
}

/* The doll goes on (was: it was on before) or off. */
static void doll(CcState *s, int was)
{
	int is = on(s, CC_HUDU);

	if (is && !was) s->mpmax = (uint8_t) (s->mpmax > 255 - CC_DOLL ? 255 : s->mpmax + CC_DOLL);
	if (was && !is) s->mpmax = (uint8_t) (s->mpmax > CC_DOLL + 5 ? s->mpmax - CC_DOLL : 5);
	if (s->mp > s->mpmax) s->mp = s->mpmax;
}

void cc_give(CcState *s, int gift)
{
	int i;

	if (gift < 1 || gift > CC_BAG || cc_owns(s, gift)) return;
	s->bag[(gift - 1) / 8] |= (uint8_t) (1 << (gift - 1) % 8);
	i = CC_CLOTHES(gift) ? CC_USED : 0;
	for (; i < (CC_CLOTHES(gift) ? CC_WORN : CC_USED); i++)
		if (s->worn[i] == 0) {
			s->worn[i] = (uint8_t) gift;
			if (gift == CC_HUDU) { doll(s, 0); s->mp = (uint8_t) (s->mp > s->mpmax - CC_DOLL ? s->mpmax : s->mp + CC_DOLL); }
			return;
		}
}

int cc_wear(CcState *s, int slot, int gift)
{
	int i, was = on(s, CC_HUDU);

	if (slot < 0 || slot >= CC_WORN || (gift && !cc_owns(s, gift))) return 0;
	if (gift && CC_CLOTHES(gift) != (slot >= CC_USED)) return 0;
	for (i = 0; gift && i < CC_WORN; i++)
		if (s->worn[i] == gift && i != slot) return 0;
	if (slot < CC_USED && s->worn[slot] && s->worn[slot] != gift) (void) CC_CLINK(s);
	s->worn[slot] = (uint8_t) gift;
	doll(s, was);
	return 1;
}

/*---- the player's graph --------------------------------------------------*/

int cc_marks(int fd, unsigned place)
{
	uint16_t m;

	return at(fd, 2L * place, &m, 2) ? m : 0;
}

int cc_mark(int fd, unsigned place, unsigned bits)
{
	uint16_t old = (uint16_t) cc_marks(fd, place), m = (uint16_t) (old | bits);

	if (m == old) return 1;		/* nothing new: no write */
	/* past the end the file system fills the gap with zeros */
	return lseek(fd, (off_t) (2L * place), SEEK_SET) >= 0 &&
	       write(fd, (char *) &m, 2) == 2;
}

/*---- play ----------------------------------------------------------------*/

int cc_roll(CcState *s, int sides)
{
	uint32_t x = s->seed;

	if (!x) x = 1;			/* what a scene adds to it can make 0, and that stays 0 */
	x ^= x << 13; x ^= x >> 17; x ^= x << 5;	/* xorshift32 */
	s->seed = x;
	return 1 + (int) ((x >> 8) % (uint32_t) sides);
}

static void burnt(CcState *s);

void cc_mirror(CcState *s)
{
	uint8_t n = s->absurd;

	if (!(s->round & CCO_MIRROR)) return;
	s->absurd = s->formal;
	s->formal = n;
	s->round ^= CCO_TURNED;
}

/* Loti has left a place: what the mirror showed was for that one, and an
 * audited one keeps an eye on the apple in the next. */
void cc_moved(CcState *s)
{
	s->stands = s->lies = 0;	/* whoever waited there stays behind */
	s->hunt = 0;			/* lotiui.c lets it follow */
	s->wampiurs = 0;		/* they give up, here */
	s->round &= (uint8_t) ~CCO_CORE;
	if (!(s->round & CCO_TURNED)) return;
	cc_mirror(s);
	if (s->round & CCO_AUDIT) s->round |= CCO_CORE;
}

int cc_go(CcState *s, const CcPlace *p, int dir)
{
	if (dir < 0 || dir > CC_V || p->out[dir] == CC_NONE) return 0;
	s->from = s->place;
	s->place = p->out[dir];
	cc_moved(s);
	if (s->immortal) s->immortal--;
	if (s->tipsy) s->tipsy--;
	if (++s->steps % 5 == 0 && !s->venom) {
		if (s->hp < s->hpmax) s->hp++;
		if (s->mp < s->mpmax) s->mp++;
	}
	if (s->steps % 10 == 0 && s->mp < s->mpmax && on(s, CC_HUDU)) s->mp++;	/* venom or not */
	if (s->hour == CCH_HUNG && s->hour_at != CC_ROUND115(s)) {	/* the bell, wherever he is */
		s->hour_at = CC_ROUND115(s);
		if (s->mp < s->mpmax) s->mp++;
	}
	if (s->favour_left && --s->favour_left == 0) s->favour = CCF_NONE;
	if (s->straw & CCZ_STEPS && (--s->straw & CCZ_STEPS) == 0) burnt(s);
	return 1;
}

int cc_legs(CcState *s)
{
	int got = 0;

	while (s->legs < 24 && s->steps >= CC_LEGS << s->legs) {
		s->legs++;
		if (s->hpmax <= 250 - CC_LEGS_LIFE) got += CC_LEGS_LIFE, s->hpmax += CC_LEGS_LIFE;
	}
	if (s->hp) s->hp = (uint8_t) (s->hp + got);
	return got;
}

void cc_back(CcState *s)
{
	s->place = s->from;
	cc_moved(s);
	s->hx = CC_CENTRE;
}

void cc_home(CcState *s, const CcWorld *w)
{
	s->place = s->from = CC_HOMED(s) == CCO_DRAWER ? CC_TAILOR : w->home;
	cc_moved(s);
	s->hx = CC_CENTRE;
	s->hp = (uint8_t) (s->hpmax / 2);
	s->mp = (uint8_t) (s->mpmax / 2);
	s->venom = s->tipsy = 0;
}

int cc_venom(CcState *s)
{
	if (s->venom == 0) return 0;
	if (++s->venom > CC_VENOM && s->ward) {
		s->venom = s->ward = 0;
		s->wares &= (uint8_t) ~CCW_PAINTED;
		return 0;
	}
	if (s->venom > 250) s->venom -= 2;	/* never round to 0 */
	if (s->venom & 1 && !(s->hp <= 1 && (s->ward || s->immortal))) s->hp--;
	return s->hp == 0;
}

static int sip(CcState *s, int much)
{
	int i, life, barrel = CC_HOMED(s) == CCO_BARREL, nap = CC_NAP << barrel;

	s->tipsy = (uint8_t) (s->tipsy + much);
	if (s->tipsy <= (1 + barrel) * CC_SIP) return CCD_FINE;	/* one more with the barrel, */
	if (s->tipsy <= (2 + barrel) * CC_SIP) return CCD_TIPSY;
	s->mp /= 2;
	s->steps += nap;		/* and twice the sleep */
	s->tipsy = s->immortal = 0;
	s->packed = (uint8_t) (s->packed - s->pack[CCI_WINE]);
	s->pack[CCI_WINE] = 0;
	s->favour = CCF_NONE;
	s->favour_left = 0;
	if (s->venom) {
		for (i = 0; i < nap; i++) if (cc_venom(s)) return CCD_DEAD;
	} else {
		life = s->hp + CC_NAP / 5;
		s->hp = (uint8_t) (life > s->hpmax ? s->hpmax : life);
	}
	return CCD_ASLEEP;
}

int cc_drink(CcState *s)
{
	if (!CC_TAKE(s, CCI_WINE)) return CCD_NONE;
	s->mp = s->mpmax;
	return sip(s, CC_SIP);
}

int cc_cider(CcState *s)
{
	if (!s->cider) return CCD_NONE;
	s->cider--;
	s->hp = s->hpmax;
	s->mp = s->mpmax;
	return sip(s, CC_SIP);
}

int cc_beer(CcState *s)
{
	if (s->coins == 0) return CCD_NONE;
	s->coins--;
	s->hp = s->hpmax;
	return sip(s, CC_SIP);
}

int cc_trumpet(CcState *s)
{
	if (!CC_CAN_TOOT(s)) return 0;
	s->mp = (uint8_t) (s->mp - CC_COST(s, CC_TOOT));
	if (s->coins < 255) s->coins++;
	return 1;
}

int cc_trades(int fd, unsigned who, CcTrade *t)
{
	uint16_t row;
	int n;

	if (who > 255 || !at(fd, 2L * who, &row, 2) || row == 0) return 0;
	if (lseek(fd, (off_t) (512L + row * (long) sizeof *t), SEEK_SET) < 0) return 0;
	n = read(fd, (char *) t, CC_TRADES * sizeof *t);
	for (row = 0; (int) ((row + 1) * sizeof *t) <= n && t[row].who == who; row++) ;
	return row;
}

int cc_dust(CcState *s, int thing)
{
	if (thing != CCI_WINE && thing != CCI_BEER && thing != CCI_BREAD &&
	    thing != CCI_DANDELION && thing != CCI_KEY && thing != CCI_MEGAPHONE) return 0;
	if (!s->pack[thing] || !CC_TAKE(s, CCI_JAR)) return 0;
	(void) CC_TAKE(s, thing);
	return CC_PUT(s, CCI_FORM);
}

int cc_pierog(CcState *s)
{
	if (s->pierog != 1) return 0;
	s->pierog = 2;
	s->ate = 1;
	s->hpmax = (uint8_t) (s->hpmax > 127 ? 255 : 2 * s->hpmax);
	s->hp = s->hpmax;
	return 1;
}

int cc_gaze(CcState *s)
{
	uint8_t now = (uint8_t) (s->steps / CC_STAY % 255 + 1);

	if (!s->pack[CCI_PASSPORT] || s->absurd >= CC_SCALE || s->gaze == now) return 0;
	s->gaze = now;
	s->absurd++;
	return 1;
}

int cc_zeal(CcState *s)
{
	if (!CC_TAKE(s, CCI_PASSPORT)) return 0;
	s->straw |= CCZ_HAS;
	return 1;
}

int cc_jump(CcState *s, int fd, const CcWorld *w, const CcPlace *p)
{
	CcPlace q[8];
	long x, y, d, best = 0x7FFFFFFFL;
	unsigned i, k, n;
	int to = -1;

	if (!(s->straw & CCZ_HAS) || p->kind != CC_ROOF || s->mp < CC_COST(s, CC_JUMP)) return 0;
	for (i = 0; i < w->places; i += n) {
		n = w->places - i < 8 ? w->places - i : 8;
		if (!at(fd, (long) sizeof *w + (long) i * (long) sizeof *q, q, n * sizeof *q)) return 0;
		for (k = 0; k < n; k++) {
			if (q[k].kind != CC_STREET) continue;
			x = (long) q[k].x - p->x; y = (long) q[k].y - p->y;
			if ((d = x * x + y * y) < best) { best = d; to = (int) (i + k); }
		}
	}
	if (to < 0) return 0;
	s->mp = (uint8_t) (s->mp - CC_COST(s, CC_JUMP));
	k = CC_FALL(s, 2);
	s->hp = (uint8_t) (s->hp > k ? s->hp - k : 1);
	s->from = s->place;
	s->place = (uint16_t) to;
	cc_moved(s);
	s->hx = CC_CENTRE;
	s->straw = (uint8_t) ((s->straw & ~CCZ_STEPS) | 2);
	return 1;
}

/* The straw has burnt out: one of the skills in use, whichever, is put off. */
static void burnt(CcState *s)
{
	int i, n = 0;

	s->straw |= CCZ_OUT;
	for (i = 0; i < CC_USED; i++) n += s->worn[i] != 0;
	if (n == 0) return;
	n = cc_roll(s, n);
	for (i = 0; i < CC_USED; i++)
		if (s->worn[i] && --n == 0) { s->worn[i] = 0; (void) CC_CLINK(s); }
}

int cc_hum(CcState *s)
{
	if (!s->joy || !s->pack[CCI_REACTOR] || s->reactor != CCE_THESIS ||
	    CC_FROZEN(s, CCI_REACTOR)) return 0;
	s->joy--;
	return 1;
}

int cc_review(CcState *s, int thing)
{
	uint8_t *seen;

	if (!(s->round & CCO_REVIEW) || thing < 0 || thing >= CCI_KINDS || !s->pack[thing]) return 0;
	if (CC_FROZEN(s, thing)) { s->frozen = 0; return 1; }
	s->frozen = (uint8_t) (thing + 1);
	seen = &s->stamped[thing / 8];
	if (!(*seen >> thing % 8 & 1) && s->curious < CC_SCALE) s->curious++;
	*seen |= (uint8_t) (1 << thing % 8);
	return 1;
}

/* A line keeps its side of the places from one station to the next (mkworld.py). */
unsigned cc_draft(int fd, const CcWorld *w, const CcPlace *p, int dir)
{
	CcPlace q = *p;
	unsigned to = CC_NONE;
	int i;

	for (i = 0; i < 60; i++) {
		if (q.out[dir] == CC_NONE || !cc_place(fd, w, to = q.out[dir], &q)) break;
		if (q.kind == CC_STATION) return to;
		if (q.kind != CC_TUNNEL) break;
	}
	return CC_NONE;
}

int cc_blow(CcState *s, unsigned to)
{
	if (s->mp < CC_COST(s, CC_BLOW)) return 0;
	s->mp = (uint8_t) (s->mp - CC_COST(s, CC_BLOW));
	s->from = s->place;
	s->place = (uint16_t) to;
	cc_moved(s);
	s->hx = CC_CENTRE;
	return 1;
}

int cc_sparks(CcState *s)
{
	int n = (s->sparks & 15) - (s->sparks >> 4);

	if (n <= 0) return 0;
	s->sparks = (uint8_t) ((s->sparks & 15) * 17);
	s->mpmax = (uint8_t) (s->mpmax > 255 - n ? 255 : s->mpmax + n);
	s->mp = s->mpmax;
	return n;
}

int cc_comb(CcState *s)
{
	unsigned last = s->tune[0] | s->tune[1] << 8;

	if (!(s->quest & CCQ_DIPLOMA) && !(s->known & CCK_VALENTINE)) return CCC_PAPER;
	if (s->comb == 2 && (uint16_t) (s->steps - last) < CC_STAY) return CCC_REST;
	s->comb = 2;
	s->tune[0] = (uint8_t) s->steps;
	s->tune[1] = (uint8_t) (s->steps >> 8);
	s->hp = s->hpmax;
	return CCC_PLAYED;
}

int cc_kebab(CcState *s)
{
	if (s->coins == 0) return 0;
	s->coins--;
	s->ate = 1;
	if (s->kebab) return 1;
	s->kebab = 1;
	s->mpmax = (uint8_t) (s->mpmax > 253 ? 255 : s->mpmax + 2);
	s->mp = (uint8_t) (s->mp > s->mpmax - 2 ? s->mpmax : s->mp + 2);
	return 2;
}

int cc_valentine(CcState *s, int cash)
{
	if (!(s->known & CCK_VALENTINE)) return 0;
	s->known &= (uint8_t) ~CCK_VALENTINE;
	if (cash) s->dollars = (uint8_t) (s->dollars < 252 ? s->dollars + 3 : 255);
	else s->pebbles = (uint16_t) (s->pebbles < 0xFFFE ? s->pebbles + 2 : 0xFFFF);
	return 1;
}

int cc_change(CcState *s, int coins)
{
	if (s->euros < CC_CHANGE * coins || s->coins + coins > 255) return 0;
	s->euros = (uint8_t) (s->euros - CC_CHANGE * coins);
	s->coins = (uint8_t) (s->coins + coins);
	return 1;
}

int cc_cocoa(CcState *s)
{
	if (s->coins == 0) return 0;
	s->coins--;
	s->hp = s->hpmax;
	s->mp = s->mpmax;
	s->tipsy = 0;
	return 1;
}

int cc_takeaway(CcState *s)
{
	if (!CC_TAKE(s, CCI_BEER)) return CCD_NONE;
	if (s->empties < CC_FEW) s->empties++;	/* a sixth one stays where he drank */
	s->hp = s->hpmax;
	return sip(s, CC_SIP);
}

int cc_eat(CcState *s, uint8_t *what)
{
	if (!*what || s->hp >= s->hpmax) return 0;
	--*what;
	s->ate = 1;
	s->hp = s->hpmax;
	return 1;
}

int cc_pint(CcState *s)
{
	if (s->coins < 2) return CCD_NONE;
	s->coins--;
	return cc_beer(s);
}

/* price coins for hp of life and mp of magic. */
static int bite(CcState *s, int price, int hp, int mp)
{
	if (s->coins < price) return CCY_POOR;
	if (s->hp >= s->hpmax && (!mp || s->mp >= s->mpmax)) return CCY_NEEDLESS;
	s->coins = (uint8_t) (s->coins - price);
	hp += s->hp; mp += s->mp;
	if (s->hp < s->hpmax) s->hp = (uint8_t) (hp > s->hpmax ? s->hpmax : hp);
	if (s->mp < s->mpmax) s->mp = (uint8_t) (mp > s->mpmax ? s->mpmax : mp);
	return CCY_SOLD;
}

/* The same of a meal. */
static int meal(CcState *s, int price, int hp, int mp)
{
	int r = bite(s, price, hp, mp);

	if (r == CCY_SOLD) s->ate = 1;
	return r;
}

int cc_nuts(CcState *s) { return bite(s, 1, 3, 0); }
int cc_plate(CcState *s) { return meal(s, 3, 5, 5); }

int cc_course(CcState *s) { return meal(s, CC_COURSE, s->hpmax, s->mpmax); }

int cc_water(CcState *s)
{
	int r = bite(s, CC_WATER, 2, 0);

	if (r == CCY_NEEDLESS && s->tipsy) {
		s->coins = (uint8_t) (s->coins - CC_WATER);
		r = CCY_SOLD;
	}
	if (r == CCY_SOLD) s->tipsy = 0;
	return r;
}

int cc_feast(CcState *s, int first)
{
	uint8_t *most = first == CCU_PARLOR ? &s->hpmax : &s->mpmax;

	if (s->coins < CC_COURSES) return CCY_POOR;
	if (s->pubs & first && s->hp >= s->hpmax && s->mp >= s->mpmax) return CCY_NEEDLESS;
	s->coins = (uint8_t) (s->coins - CC_COURSES);
	s->ate = 1;
	if (!(s->pubs & first)) {
		s->pubs |= (uint8_t) first;
		*most = (uint8_t) (*most > 255 - CC_FEAST ? 255 : *most + CC_FEAST);
	}
	s->hp = s->hpmax;
	s->mp = s->mpmax;
	return CCY_SOLD;
}

int cc_mixed(CcState *s, int n)
{
	static const uint8_t price[] = { CC_MIXED_0, CC_MIXED_1, CC_MIXED_2 };

	if (s->coins < price[n]) return CCD_NONE;
	s->coins = (uint8_t) (s->coins - price[n]);
	s->mp = n == 0 && s->mp + 10 < s->mpmax ? (uint8_t) (s->mp + 10) : s->mpmax;
	if (n == 2) s->hp = s->hpmax;
	return sip(s, CC_SIP);
}

int cc_khinkali(CcState *s, int fork) { return meal(s, 2, fork ? 5 : s->hpmax, 0); }
int cc_khachapuri(CcState *s) { return meal(s, 3, 10, 6); }
int cc_cutlet(CcState *s) { return meal(s, 3, s->hpmax, 2); }
int cc_pizza(CcState *s, int side) { return meal(s, CC_PIZZA(s, side), (s->hpmax + 1) / 2, 2); }
int cc_wish(CcState *s) { return s->mp >= s->mpmax ? CCY_NEEDLESS : bite(s, CC_WISH, 0, s->mpmax); }
int cc_song(CcState *s) { return s->mp >= s->mpmax ? CCY_NEEDLESS : bite(s, 1, 0, 3); }
int cc_biscuit(CcState *s) { return meal(s, 1, 4, 0); }

/* n coins less, if he has them. */
static int pays(CcState *s, int n)
{
	if (s->coins < n) return 0;
	s->coins = (uint8_t) (s->coins - n);
	return 1;
}

int cc_pea(CcState *s)
{
	if (s->coins < CC_PEA) return CCY_POOR;
	if (s->dined & CCD_PEA && s->mp >= s->mpmax && s->hp >= s->hpmax) return CCY_NEEDLESS;
	(void) pays(s, CC_PEA);
	if (!(s->dined & CCD_PEA) && s->mpmax < 255) s->mpmax++;
	s->dined |= CCD_PEA;
	s->mp = s->mpmax;
	if (s->hp < s->hpmax) s->hp++;
	return CCY_SOLD;
}

int cc_belt(CcState *s) { return pays(s, CC_BELT); }

void cc_plateful(CcState *s, int plate)
{
	static const int8_t gives[][2] = { { 0, 0 }, { 4, 1 }, { 6, 6 }, { -2, 4 }, { 0, 0 } };
	int hp = s->hp + gives[plate][0], mp = s->mp + gives[plate][1];

	s->hp = (uint8_t) (hp < 1 ? 1 : hp > s->hpmax ? s->hpmax : hp);
	s->mp = (uint8_t) (mp > s->mpmax ? s->mpmax : mp);
}

int cc_luck(CcState *s)
{
	if (s->ward) return CCY_NEEDLESS;
	if (!pays(s, CC_LUCK)) return CCY_POOR;
	s->ward = 1;
	return CCY_SOLD;
}

int cc_flask(CcState *s)
{
	if (s->flasks >= CC_FEW) return CCY_NEEDLESS;
	if (!pays(s, CC_FLASK)) return CCY_POOR;
	s->flasks++;
	return CCY_SOLD;
}

int cc_box(CcState *s)
{
	int n;

	if (!pays(s, CC_BOX)) return -1;
	n = cc_roll(s, 12);			/* the flask is one in twelve */
	n = n == 12 ? CCB_BRIGHT : n > 9 ? CCB_MOTH : CCB_STONE + (n - 1) % 4;
	if (n == CCB_STONE && s->pebbles < 0xFFFF) s->pebbles++;
	if ((n == CCB_LOAF && !CC_PUT(s, CCI_BREAD)) || (n == CCB_CAN && !CC_PUT(s, CCI_BEER)) ||
	    (n == CCB_BAR && s->soy >= CC_FEW) || (n == CCB_BRIGHT && s->flasks >= CC_FEW)) return CCB_MOTH;
	if (n == CCB_BAR) s->soy++;
	if (n == CCB_BRIGHT) s->flasks++;
	return n;
}

int cc_battery(CcState *s)
{
	if (!(s->haunt & CCG_PISTOL) || CC_SHOTS(s) + CC_CELL > 7) return CCY_NEEDLESS;
	if (!pays(s, CC_BATTERY)) return CCY_POOR;
	s->haunt = (uint8_t) (s->haunt + (CC_CELL << 4));
	s->once |= CC_ONCE_SHOT;
	return CCY_SOLD;
}

int cc_ticket(CcState *s)
{
	if (s->tickets >= CC_FARES) return CCY_NEEDLESS;
	if (!pays(s, 1)) return CCY_POOR;
	s->tickets++;
	return CCY_SOLD;
}

int cc_ware(CcState *s, int what)
{
	if (s->wares & what) return CCY_NEEDLESS;
	if (!pays(s, CC_WARE)) return CCY_POOR;
	s->wares |= (uint8_t) what;
	return CCY_SOLD;
}

int cc_wash(CcState *s, int now)
{
	int what = s->venom ? CCW_VENOM : s->trucks & (CCV_DOG | CCV_BALLS) ? CCW_SAUCE :
		s->ward && s->wares & CCW_PAINTED ? CCW_PAINT : CCW_CLEAN;

	if (!now || what == CCW_CLEAN || !(s->wares & CCW_BIRCH)) return what;
	s->wares &= (uint8_t) ~CCW_BIRCH;
	if (what == CCW_VENOM) s->venom = 0;
	else if (what == CCW_SAUCE) s->trucks &= (uint8_t) ~(CCV_DOG | CCV_BALLS);
	else { s->ward = 0; s->wares &= (uint8_t) ~CCW_PAINTED; }
	return what;
}

void cc_looked(CcState *s)
{
	if (!(s->smokes & CCZ_LOOKED)) s->smokes |= (uint8_t) (CCZ_LOOKED | (CC_KIOSK_LOOK(s) ? CCZ_GLASS : 0));
}

int cc_kiosk(uint32_t now, unsigned place)
{
	int t = (int) ((now + place) % CC_KIOSK_DAY);

	return t < CC_KIOSK_SHUT ? CC_KIOSK_SHUT - t : t - CC_KIOSK_DAY;
}

int cc_smokes(CcState *s, int what)
{
	if (s->smokes & what) return CCY_NEEDLESS;
	if (!pays(s, what == CCZ_PACKET ? CC_SMOKES : 1)) return CCY_POOR;
	s->smokes |= (uint8_t) what;
	return CCY_SOLD;
}

int cc_paper(CcState *s)
{
	int page = s->paper % CC_PAGES;

	if (!pays(s, 1)) return -1;
	s->paper = (uint8_t) ((page + 1) % CC_PAGES);
	return page;
}

int cc_grog(CcState *s)
{
	if (!pays(s, CC_GROG)) return CCD_NONE;
	s->hp = s->hpmax;
	s->mp = (uint8_t) (s->mp + 5 > s->mpmax ? s->mpmax : s->mp + 5);
	return sip(s, CC_SIP);
}

int cc_soup(CcState *s) { return meal(s, 1, 5, 0); }
int cc_dumplings(CcState *s) { return meal(s, 2, s->hpmax, 0); }

int cc_shop(CcState *s, int what)
{
	if (s->coins == 0) return CCY_POOR;
	if (!CC_PUT(s, what)) return CCY_NEEDLESS;
	s->coins--;
	return CCY_SOLD;
}

int cc_fluid(CcState *s)
{
	if (s->pubs & CCU_FLUID) return CCY_NEEDLESS;
	if (s->coins < 3) return CCY_POOR;
	s->coins = (uint8_t) (s->coins - 3);
	s->pubs |= CCU_FLUID;
	return CCY_SOLD;
}

int cc_dine(CcState *s, int jars)
{
	int price = CC_DINNER * (jars ? CC_FEW : 1);

	if (s->coins < price) return CCY_POOR;
	if (jars && s->dinners) return CCY_FULL;
	if (!jars && s->hp >= s->hpmax) return CCY_NEEDLESS;
	s->coins = (uint8_t) (s->coins - price);
	if (jars) s->dinners = CC_FEW;
	else { s->hp = s->hpmax; s->ate = 1; }
	return CCY_SOLD;
}

int cc_hot(CcState *s, int rolls)
{
	int quick, life = s->hp + (s->hpmax + 1) / 2;

	if (s->coins == 0) return 0;
	if (!(s->hot & CC_HOT_DRAWN)) s->hot = (uint8_t) (CC_HOT_DRAWN | (cc_roll(s, 2) == 1 ? CC_HOT_KEBAB : 0));
	quick = !rolls == !!(s->hot & CC_HOT_KEBAB);
	s->hot = (uint8_t) ((s->hot & (CC_HOT_DRAWN | CC_HOT_KEBAB)) | (quick ? CC_HOT_QUICK : 0) | CC_HOT);
	s->coins--;
	s->hp = (uint8_t) (life > s->hpmax ? s->hpmax : life);
	s->ate = 1;
	return quick ? 1 : 2;
}

int cc_cool(CcState *s)
{
	if (!CC_HEAT(s)) return 0;
	s->hot--;
	return !CC_HEAT(s);
}

int cc_toy_price(int k)
{
	static const uint8_t price[CC_TOYS] = { 3, 4, 6, 5, 5, 5, 7, 2, 1 };

	return price[k];
}

int cc_toy(CcState *s, int k)
{
	if (CC_HAS_TOY(s, k)) return CCY_NEEDLESS;
	if (!pays(s, cc_toy_price(k))) return CCY_POOR;
	s->toys |= (uint16_t) (1 << k);
	return CCY_SOLD;
}

int cc_mask(CcState *s)
{
	uint8_t other = s->said;

	if (!CC_HAS_ODD(s, CCL_MOUSTACHE)) return -1;
	s->face ^= 1;
	/* what he told the patrol is the stranger's own, too */
	s->said = s->posted & (CCL_TOLD | CCL_LIED);
	s->posted = (uint8_t) ((s->posted & ~(CCL_TOLD | CCL_LIED)) | other);
	return CC_MASKED(s);
}

int cc_odd_price(int k)
{
	static const uint8_t price[CC_ODDS] = { 2, 2, 4, 3, 5, 4, 3, 4, 5, 2, 1 };

	return price[k];
}

int cc_odd(CcState *s, int k)
{
	int n = cc_odd_price(k);

	if (CC_HAS_ODD(s, k)) return CCY_NEEDLESS;
	if (s->empties >= n) s->empties = (uint8_t) (s->empties - n);
	else if (!pays(s, 1)) return CCY_POOR;
	s->odd |= (uint16_t) (1 << k);
	return CCY_SOLD;
}

int cc_hudo(CcState *s)
{
	if (s->toys & CC_TOY_BROKEN || cc_roll(s, 5) != 1) return 0;
	s->toys |= CC_TOY_BROKEN;
	return 1;
}

int cc_hotdog(CcState *s)
{
	int n = s->hp + (s->hpmax + 1) / 2;

	if (s->coins < CC_SNACK) return CCY_POOR;
	if (s->hp >= s->hpmax) return CCY_NEEDLESS;
	s->coins = (uint8_t) (s->coins - CC_SNACK);
	s->hp = (uint8_t) (n > s->hpmax ? s->hpmax : n);
	return CCY_SOLD;
}

int cc_empties(CcState *s, int n)
{
	if (n < 5 || s->empties < n) return 0;
	s->empties = (uint8_t) (s->empties - n);
	s->coins = (uint8_t) (s->coins + n / 5 > 255 ? 255 : s->coins + n / 5);
	return 1;
}

int cc_clock(int hour, int minute)
{
	return (CC_STOPPED + 12 * 60 - (hour % 12 * 60 + minute)) % (12 * 60);
}

int cc_snack(CcState *s, int falafel)
{
	uint8_t *has = falafel ? &s->mp : &s->hp, most = falafel ? s->mpmax : s->hpmax;
	int n = *has + (most + 1) / 2;

	if (s->coins < CC_SNACK) return CCY_POOR;
	if (*has >= most) return CCY_NEEDLESS;
	s->coins = (uint8_t) (s->coins - CC_SNACK);
	*has = (uint8_t) (n > most ? most : n);
	if (falafel) s->ate = 1;		/* Frank has them without gluten */
	s->trucks = (uint8_t) ((s->trucks & ~(CCV_DOG | CCV_BALLS)) | (falafel ? CCV_BALLS : CCV_DOG));
	return CCY_SOLD;
}

int cc_ramen(CcState *s)
{
	if (s->coins < CC_BOWL) return CCY_POOR;
	if (s->hp >= s->hpmax && s->mp >= s->mpmax) return CCY_NEEDLESS;
	s->coins = (uint8_t) (s->coins - CC_BOWL);
	s->ate = 1;
	s->hp = s->hpmax;
	s->mp = s->mpmax;
	return CCY_SOLD;
}

int cc_cherry(CcState *s)
{
	if (s->coins == 0) return CCD_NONE;
	s->coins--;
	s->mp = s->mpmax;
	return sip(s, CC_SIP / 2);
}

int cc_buy(CcState *s, int local, int item)
{
	int ok = 1, life;

	if (s->pebbles < CC_PRICE) return CCY_POOR;
	switch (2 * local + item) {
	case 2 * CCW_BAR: ok = CC_PUT(s, CCI_BEER); break;
	case 2 * CCW_LUNCH + 1: ok = CC_PUT(s, CCI_BREAD); break;
	case 2 * CCW_SHOP: ok = CC_PUT(s, CCI_WINE); break;
	case 2 * CCW_SHOP + 1:
		if (s->lettuce) return CCY_FULL;
		s->lettuce = 1;
		break;
	case 2 * CCW_BAR + 1:
		if (!s->tipsy) return CCY_NEEDLESS;
		s->tipsy = 0;
		break;
	case 2 * CCW_LUNCH:
		if (s->hp >= s->hpmax) return CCY_NEEDLESS;
		s->hp = s->hpmax;
		break;
	case 2 * CCW_CAFE: case 2 * CCW_CAFE + 1:	/* they are the same */
		if (s->mp >= s->mpmax) return CCY_NEEDLESS;
		s->mp = s->mpmax;
		break;
	case 2 * CCW_PHARMACY:
		if (!s->venom) return CCY_NEEDLESS;
		s->venom = 0;
		break;
	default:
		if (s->hp >= s->hpmax) return CCY_NEEDLESS;
		life = s->hp + 5;
		s->hp = (uint8_t) (life > s->hpmax ? s->hpmax : life);
	}
	if (!ok) return CCY_FULL;
	s->pebbles = (uint16_t) (s->pebbles - CC_PRICE);
	return CCY_SOLD;
}

/* Is guest poi in this game, by now?  The seed and what Loti did decide. */
static int cc_cast(const CcState *s, int poi)
{
	int stage = CC_STAGE(s), n;

	if (poi >= CC_JUDGE) {
		n = CC_MISSING(s);
		switch (poi) {
		case CC_LAWY: return CC_IN(CC_LAWYED, s->court);
		case CC_JAIL: return CC_IN(CC_JAILED, s->court);
		case CC_LIBG: return CC_IN(CC_LIBGED, s->court) && (s->court != CCT_ALOUD || CC_FIFTH(s));
		case CC_THIEF: return CC_IN(CC_THIEVED, s->court) && (s->court != CCT_GIVING || CC_FIFTH(s));
		case CC_BONG: return CC_IN(CC_BONGED, s->hour);
		case CC_BEEK: return CC_IN(CC_BEEKED, s->hour);
		case CC_QGK: return CC_IN(CC_QUIETED, s->hour);
		case CC_CHEM: return n != 1 && CC_IN(CC_CHEMED, s->cure);
		case CC_BAKER: return n != 2 && CC_IN(CC_BAKED, s->cure);
		case CC_SOUL: return n != 0 && CC_IN(CC_SOULED, s->cure);
		case CC_ROBOT: return CC_IN(CC_ROBOTED, s->cure);
		case CC_LOAN: return !CC_GUSTAW(s);
		case CC_AUCT: return CC_GUSTAW(s);
		case CC_TERESA: case CC_BOGUMIL: case CC_RELEVE: return CC_COUNTS(s, poi - CC_TERESA);
		case CC_NEARLY: case CC_CATLADY: case CC_GLASSMAN: case CC_STUDY:
			return CC_IN(CC_AWAITS(poi - CC_NEARLY), CC_TICK(s));
		}
		return 1;
	}
	if (poi >= CC_PLUMB) {
		if (poi == CC_GOAT) return !CC_TWOWAY(s) && s->steps / 23 % 5 < 2;	/* on his way */
		if (poi == CC_AGENT) return CC_TWOWAY(s);
		return poi != CC_GERALD || !(s->told & CCT_FAMOUS);	/* no trophy, no Gerald */
	}
	if (poi >= CC_OLE) {
		stage = CC_HOMED(s);
		switch (poi) {
		case CC_CEL: return stage <= CCO_BOTTLE;
		case CC_WIE: return stage <= CCO_CASE || stage >= CCO_STILL;
		case CC_ZEN: return stage == CCO_OPEN || stage == CCO_BARREL;
		case CC_MAR: return stage == CCO_BOTTLE;
		case CC_BOZ: return stage == CCO_STILL || stage == CCO_LETTER;
		case CC_IGN: return stage == CCO_DRAWER || s->home == (CCO_STILL | CCO_NOST);
		}
		return poi - CC_OLE == CC_POST(s);
	}
	if (poi == CC_BAL) return 1;
	if (poi >= CC_PAF) return poi - CC_PAF == (s->cast >> 5 & 1) && !CC_PAF_AWAY(s);
	if (poi >= CC_SLAB) return CC_END(s) == CCE_LEGEND && poi - CC_SLAB == CC_OPENER(s);
	if (poi >= CC_FAF) return poi - CC_FAF == CC_WITNESS(s);
	if (poi >= CC_PASTE) return stage >= 3 && poi - CC_PASTE + 1 == CC_FATE(s);
	if (poi == CC_SLIP) return stage >= 2;
	poi -= CC_JOLA;
	if (poi >= 0) return stage >= 2 ? poi == CC_TOLD(s) : CC_MAY_TELL(s, poi);
	return poi + CC_JOLA - CC_WAL == CC_OPENER(s);
}

int cc_poi(const CcState *s, const CcPlace *p)
{
	if (p->poi == CC_BISON && s->quest & CCQ_BISON) return CC_BISON_OUT;
	if (p->poi == CC_JUDGE && s->court == CCT_ROSE) return CC_RISEN;
	if (p->poi == CC_GAZE && !CC_IN(CC_GAZED, s->hour)) return CC_BEES;
	if (p->poi == CC_POSTBOX || p->poi == CC_HUSH || p->poi == CC_HAUNT || p->poi == CC_BOOTH || (p->poi >= CC_DINNERS && p->poi <= CC_RYSZARD)) return p->poi;
	if (p->poi == CC_RADEK) return s->radek & CCK_COUNCIL ? CC_LEMMINGS : CC_RADEK;
	if (p->poi == CC_NEIGH) return CC_NEIGH + (int) CC_WHO(s) / 4;
	if (p->poi >= CC_WAL && p->poi <= CC_UNIQUE) return cc_cast(s, p->poi) ? p->poi : 0;
	if (p->poi >= CC_ANATOL && p->poi < CC_BREAD &&
	    p->poi - CC_ANATOL != (int) CC_ROUND(s->steps)) return 0;
	if (p->poi >= CC_SEBASTIAN && p->poi < CC_STOP &&
	    p->poi - CC_SEBASTIAN != (int) CC_ROUND(s->steps)) return 0;
	if (p->poi >= CC_MOLE && p->poi < CC_SPADE && (s->trumpet ||
	    p->poi - CC_MOLE != (int) CC_ROUND(s->steps))) return 0;
	if (p->poi == CC_SPADE && (s->trumpet || s->pack[CCI_SPADE])) return 0;
	if (p->poi == (s->tram ? CC_STOP : CC_BROKEN)) return 0;
	if (p->poi == CC_PAWEL && s->yard & CCJ_TROPHY) return 0;
	if (p->poi == CC_BROKEN && s->bear & CCM_TRAM && CC_BEAR_IN(s)) return CC_SITS;
	if (p->poi == CC_BEAR && (s->bear & CCM_TRAM || !CC_BEAR_IN(s))) return 0;
	if (p->poi == CC_VOICE && !CC_BEAR_IN(s)) return CC_GOODNIGHT;
	if (p->poi == CC_RPT && s->box & CCB_RPT) return CC_PREMIERE;
	if (p->poi == CC_LENA && s->told & CCT_DARK) return CC_LAMPOUT;
	if (p->poi == CC_ZBYSZEK && s->comb == CC_GIVEN) return CC_HAIRY;
	if (p->kind == CC_SEWER && s->remote && s->place == s->remote && !(s->cab & CCX_REMOTE)) return CC_REMOTE;
	if (p->poi == (s->fare == CC_PAID ? CC_ZOGG : CC_FARE)) return 0;
	if (p->poi == CC_GEORGE && s->george & CCY_OUT) return CC_LABDOOR;
	if (p->poi == CC_KREDA && !(s->school & CCN_DOWN)) return 0;
	if (p->poi == CC_BEGS && !(s->george & CCY_OUT)) return 0;
	if (p->poi == CC_DANCER && !(s->steps / CC_STAY % 5 & 1)) return 0;	/* two stays in five */
	if (p->poi == CC_TRAPIST && s->weather & CCW_NOBODY) return CC_SHELTER;
	if (p->poi == CC_MOOSE && s->tour & CCU_BOLD) return 0;
	if (p->poi == CC_SECRET && p->look != CC_ALIKE && !(s->tour & CCU_SECRET)) return 0;
	if (p->poi == CC_BALWAN && CC_MELTED(s)) return CC_MELT + CC_MELTED(s) - 1;
	if (p->poi >= CC_GRATE && p->poi < CC_GRATE + CC_GRATES &&
	    s->torch >> (p->poi - CC_GRATE) & 1) return 0;
	if (p->poi == CC_HIPSTER && s->hipster & CCH_GONE) return 0;
	return p->poi;
}

int cc_pebble(CcState *s, const CcPlace *p)
{
	int n;

	if (p->kind == CC_VAULT || CC_END(s) == CCE_SECRET) return 0;
	n = cc_roll(s, p->kind == CC_PARK ? 10 : 23);
	if (n < 5 || n > 5 + (s->curious + 1) / 2) return 0;
	if (s->pebbles < 0xFFFF) s->pebbles++;
	if (s->mp < s->mpmax) s->mp++;
	return s->pebbles % 5 == 0 ? CC_PEBBLES + 1 : cc_roll(s, CC_PEBBLES);
}

int cc_dropped(const CcState *s, const CcPlace *p)
{
	uint32_t r = (s->place * 7919UL + s->steps + 1) * 2654435761UL, n;

	if ((p->kind != CC_STREET && p->kind != CC_PARK) || p->look == CC_ALIKE) return 0;
	n = p->kind == CC_PARK || p->look == CC_QUAY ? 8 : 15;
	r = (r >> 16) % (8 * n);
	if (r % (2 * n) == 1) return CCB_EMPTY + 1;	/* four of these, and four below */
	if (r % n) return 0;
	r /= n;
	return r == 0 ? CCB_FLASK + 1 : r == 1 ? CCB_SOY + 1 : r == 2 || r == 6 ? CCB_AMARENA + 1 : CCB_EMPTY + 1;
}

int cc_muse(CcState *s, int empty)
{
	int n = (empty ? s->mused >> 4 : s->mused & 15) % CC_MUSES, next = (n + 1) % CC_MUSES;

	s->mused = (uint8_t) (empty ? (s->mused & 15) | next << 4 : (s->mused & 0xF0) | next);
	return n;
}

int cc_pass(CcState *s, const CcBeing *b)
{
	if (b->flags & (CCB_FRIEND | CCB_BLIND)) return 0;
	if (s->favour == (b->flags & CCB_MACHINE ? CCF_SPARKS : CCF_UNSEEN)) return CC_PASSED;
	if (!(s->round & CCO_CLINK)) return 0;
	s->round &= (uint8_t) ~CCO_CLINK;
	s->capped = (uint8_t) s->steps;
	return CC_PASSED | CC_LURED;
}

int cc_meet(CcState *s, int fd, const CcPlace *p, int marks)
{
	CcBeing b;
	int n, all = 0, pick, where = p->look == CC_QUAY ? 1 << CC_PARK | 0x80 : 1 << p->kind;	/* no cars there */

	if (marks & CCG_CLEAR || (p->poi == CC_HOLE && !(s->haunt & CCG_DRILL))) return -1;	/* nobody likes the drill */
	/* a place seen before is mostly quiet: wandering stays a pleasure */
	/* in a street more of those who come only pass by */
	n = p->kind == CC_STREET ? 6 : 0;
	if (cc_roll(s, 100) > (marks & CCG_SEEN ? 8 + n / 3 : 25 + n)) return -1;
	for (n = 0; cc_being(fd, n, &b); n++)
		if (b.where & where) all += b.weight;
	if (all == 0) return -1;
	pick = cc_roll(s, all);
	for (n = 0; cc_being(fd, n, &b); n++)
		if (b.where & where && (pick -= b.weight) <= 0) {
			if (CC_CYCLES(n) && s->bikes & CCJ_BACK) {	/* it was a staircase */
				s->bikes ^= CCJ_BACK;
				n = CC_SEEKER;
			}
			s->being = (uint8_t) n;
			s->foe_hp = b.hp;
			return b.flags & CCB_COMES ? n | cc_pass(s, &b) : n | CC_WAITS;
		}
	return -1;
}

int cc_chance(int bonus, int need)
{
	int n = 21 - (need - bonus);	/* faces that do it */

	if (n < 1) n = 1;		/* a 20 always does, a 1 never */
	if (n > 19) n = 19;
	return n * 5;
}

/* The die, how much easier it lands than a strike, and for how many turns it stays. */
static const struct { uint8_t die, ease, turns; } spell[SP_ATTACKS] = {
	{ 8, 2, 0 }, { 10, 0, 0 }, { 4, 1, 3 }, { 0, 3, 6 }, { 0, 2, 4 }, { 0, 2, 3 },
	{ 6, 1, 0 }, { 3, 1, 2 }, { 4, 1, 0 }, { 6, 3, 0 } };

int cc_need(const CcState *s, const CcBeing *b, const CcTurn *t, int action)
{
	int need = b->def - 2 - t->hit;	/* Loti is quick: +2 */

	if (action == CCA_SPARK) need -= spell[CC_ATTACK(s)].ease;
	if (action == CCA_TRICK) need = 12 - t->hit;
	if (action == CCA_FLEE) need = 8 - (t->hidden ? 6 : 0) - (t->stun ? 6 : 0);
	need -= CC_LUCKY(s);
	if (need < 2) need = 2;
	if (need > 20) need = 20;
	return need;
}

void cc_nerd(CcState *s, int stage) { s->nerd = (uint8_t) ((s->nerd & ~7) | stage); }
void cc_alfred(CcState *s, int stage) { s->nerd = (uint8_t) ((s->nerd & ~0x30) | stage << 4); }

void cc_shoe_job(CcState *s)
{
	if (CC_SHOD(s)) return;
	s->shoes = CCK_WANTS << 4;
	s->coins = (uint8_t) (s->coins > 255 - CC_SHOE_MONEY ? 255 : s->coins + CC_SHOE_MONEY);
}

int cc_shoe_buy(CcState *s)
{
	if (CC_SHOD(s) != CCK_WANTS) return CCY_NEEDLESS;
	if (s->coins < CC_SHOE_SET) return CCY_POOR;
	s->coins = (uint8_t) (s->coins - CC_SHOE_SET);
	s->shoes = CCK_BOUGHT << 4 | CC_SHOE_SET;
	return CCY_SOLD;
}

void cc_shoe_put(CcState *s)
{
	if (CC_SHOD(s) == CCK_BOUGHT) s->shoes = CCK_SHOD << 4 | (CC_SHOE_SET - 1);
}

int cc_shoe_give(CcState *s)
{
	if (!CC_LUCKY(s)) return 0;
	s->shoes--;
	if (s->mpmax < 255) s->mpmax++;
	return 1;
}

int cc_fists(const CcState *s)
{
	int n = 0;

	while (n < CC_SURE && s->hits >= CC_HITS << n) n++;
	return s->dojo == CCJ_AIM ? n + 5 : n;	/* a face of the die more */
}

int cc_odds(const CcState *s, const CcBeing *b, const CcTurn *t, int action)
{
	int n = cc_chance(0, cc_need(s, b, t, action));

	if (action == CCA_STRIKE && (n += cc_fists(s)) > 95) n = 95;
	return n;
}

/* What a strike has to reach.  A face of the die is five percent: of what is left
 * over he gets one more face now and then. */
static int fist(CcState *s, const CcBeing *b, const CcTurn *t)
{
	int n = cc_fists(s), need = cc_need(s, b, t, CCA_STRIKE) - n / 5;

	if (n % 5 && cc_roll(s, 5) <= n % 5) need--;
	return need < 2 ? 2 : need;
}

static void lands(CcState *s)
{
	if (s->hits < 0xFFFF) s->hits++;
}

void cc_ready(CcState *s)
{
	s->hunt_at = 0;
	s->hunt_far &= (uint8_t) ~7;
}

int cc_uses(const CcState *s, int spell)
{
	int n = s->uses[spell];

	return n <= CC_EXACT ? n : CC_EXACT + CC_COARSE * (n - CC_EXACT);
}

int cc_level(const CcState *s, int spell)
{
	int i, n = CC_BORN(s, spell) ? 4 : 8, uses = cc_uses(s, spell);

	for (i = 0; i < CC_TOP - 1 && uses >= n; i++) n *= 3;
	return i == CC_TOP - 1 && uses >= CC_PERFECT ? CC_TOP : i;
}

int cc_goal(const CcState *s, int spell)
{
	int i, n = CC_BORN(s, spell) ? 4 : 8, level = cc_level(s, spell);

	if (level >= CC_TOP - 1) return level == CC_TOP ? 0 : CC_PERFECT;
	for (i = 0; i < level; i++) n *= 3;
	return n;
}

int cc_power(const CcState *s, int spell)
{
	return cc_level(s, spell) - (CC_BORN(s, spell) ? 0 : 2);
}

int cc_pebbled(const CcState *s)
{
	int n = 5 + 2 * cc_power(s, SP_ADHD);

	return n < 2 ? 2 : n;
}

void cc_choose(CcState *s, int spell)
{
	uint8_t n = (uint8_t) (CC_BORN(s, spell) ? 0 : spell + 1);

	if (!CC_KNOWS(s, spell)) return;
	if (spell < SP_ATTACKS) s->attack = n;
	else s->guard = n;
}

int cc_learn(CcState *s)
{
	int i, n = 0;

	if (!s->flasks) return -1;
	s->flasks--;
	for (i = 0; i < SP_ALL; i++) n += !CC_KNOWS(s, i);
	if (n == 0) { s->mp = s->mpmax; return SP_ALL; }
	n = cc_roll(s, n);
	for (i = 0; i < SP_ALL; i++) if (!CC_KNOWS(s, i) && --n == 0) break;
	s->learnt |= (uint16_t) (1U << i);
	return i;
}

static void works(CcState *s, int spell)
{
	if (s->uses[spell] < 255 && (s->uses[spell] < CC_EXACT || cc_roll(s, CC_COARSE) == 1)) s->uses[spell]++;
}

/* The guard was of some help: once in each casting. */
static void helps(CcState *s, int spell)
{
	if (!(s->hunt_at & CC_HELPED)) works(s, spell);
	s->hunt_at |= CC_HELPED;
}

int cc_defend(CcState *s)
{
	int which = CC_GUARD(s), level = cc_power(s, which);

	if (which != SP_BOLT && CC_ON(s)) return CCY_NEEDLESS;
	if (s->mp < CC_COST(s, CC_GUARD_MP)) return CCY_POOR;
	s->mp = (uint8_t) (s->mp - CC_COST(s, CC_GUARD_MP));
	if (which == SP_PANTS) {
		level = s->hpmax + 5 * level + 1;
		s->hunt_at = (uint8_t) (level > 127 ? 127 : level);
		return CCY_SOLD;
	}
	s->hunt_at = (uint8_t) (which == SP_VANISH ? (4 + level) / 2 : which != SP_BOLT);
	if (which == SP_VANISH && level & 1 && cc_roll(s, 2) == 1) s->hunt_at++;
	return CCY_SOLD;
}

int cc_bolt(CcState *s, const CcPlace *p)
{
	int i, d = cc_roll(s, 4);

	for (i = 0; i < 4; i++, d++) {
		d &= 3;
		if (p->out[d] == CC_NONE || (p->look == CC_BORDER && d == CC_E)) continue;
		(void) cc_go(s, p, d);
		s->hx = CC_CENTRE;
		i = s->hp + 2 * cc_power(s, SP_BOLT);	/* the wind does him good, or a chimney not */
		s->hp = (uint8_t) (i > s->hpmax ? s->hpmax : i < 1 ? 1 : i);
		works(s, SP_BOLT);
		return 1;
	}
	return 0;
}

/* What a blow that lands takes.  which: a spell, or -1 for his fist. */
static int blow(CcState *s, const CcTurn *t, int which, int best)
{
	int die = which < 0 ? 4 : spell[which].die, n = 0, i;

	if (die) n = cc_roll(s, die);
	if (which == SP_LAUGHTER) n++;
	if (which == SP_KITCHEN) for (i = cc_roll(s, 3); i > 1; i--) n += cc_roll(s, die);	/* the other plates */
	if (die && best) n += cc_roll(s, die);
	if (which < 0 && s->dojo == CCJ_FORCE) n++;
	if (which < 0 && CC_TUSKED(s)) n += CC_TUSKS;
	n += t->dmg;
	if (n < 1) n = die != 0;
	return t->twice ? 2 * n : n;
}

/* It is d20 against need, and a 20 always does, a 1 never. */
#define LANDS(d20, need)	((d20) == 20 || ((d20) != 1 && (d20) >= (need)))

/* Written down as the practice of a learnt spell is. */
int cc_craft(int piece)
{
	return piece >= CC_PICKS && piece < CC_PICKS + 3 ? CCP_LOCKS : piece == CC_GLUTEN ? CCP_GLUTEN : piece == CC_JUDO ? CCP_JUDO :
		piece >= CC_DISCO && piece <= CC_BARGAIN ? CCP_DISCO + piece - CC_DISCO : -1;
}

int cc_craft_uses(const CcState *s, int k)
{
	int n = s->craft[k];

	return n <= CC_EXACT ? n : CC_EXACT + CC_COARSE * (n - CC_EXACT);
}

int cc_craft_level(const CcState *s, int k)
{
	int i, n = 8, uses = cc_craft_uses(s, k);

	for (i = 0; i < CC_TOP - 1 && uses >= n; i++) n *= 3;
	return i == CC_TOP - 1 && uses >= CC_PERFECT ? CC_TOP : i;
}

int cc_craft_goal(const CcState *s, int k)
{
	int i, n = 8, level = cc_craft_level(s, k);

	if (level >= CC_TOP - 1) return level == CC_TOP ? 0 : CC_PERFECT;
	for (i = 0; i < level; i++) n *= 3;
	return n;
}

void cc_practise(CcState *s, int k)
{
	int was = cc_craft_level(s, k);

	if (s->craft[k] < 255 && (s->craft[k] < CC_EXACT || cc_roll(s, CC_COARSE) == 1)) s->craft[k]++;
	if (cc_craft_level(s, k) > was) s->grown = (uint8_t) (k + 1);
}

static const CcLock locks[CC_LOCKS] = {
	{ 803, CCQ_DOOR, 1 }, { 2473, CCQ_CHEST, 1 }, { 349, CCQ_CHEST, 2 }, { 579, CCQ_DOOR, 2 },
	{ 864, CCQ_SAFE, 3 }, { 1463, CCQ_DOOR, 3 }, { 2008, CCQ_SAFE, 4 }, { 743, CCQ_SAFE, 5 } };

int cc_lock(unsigned place, CcLock *l)
{
	int i;

	for (i = 0; i < CC_LOCKS && locks[i].place != place; i++) ;
	if (i == CC_LOCKS) return -1;
	*l = locks[i];
	return i;
}

int cc_hand(const CcState *s)
{
	int i, best = 0;

	for (i = 0; i < CC_USED; i++)
		if (s->worn[i] >= CC_PICKS && s->worn[i] < CC_PICKS + 3 && s->worn[i] - CC_PICKS + 1 > best) best = s->worn[i] - CC_PICKS + 1;
	return best ? best + cc_craft_level(s, CCP_LOCKS) : 0;
}

int cc_pick(CcState *s, unsigned place)
{
	CcLock l = { 0, 0, 0 };
	int i = cc_lock(place, &l), hand = cc_hand(s), coins;

	if (i < 0 || s->opened[i / 8] >> i % 8 & 1) return CCO_EMPTY;
	if (!hand) return CCO_NOHAND;
	if (hand < l.grade) return CCO_HARD;
	if (cc_roll(s, 4) > 2 + hand - l.grade) {	/* one in two, and surer with a better hand */
		if (s->mp) s->mp--;
		return CCO_SLIPS;
	}
	cc_practise(s, CCP_LOCKS);
	if (l.kind == CCQ_DOOR) {		/* it falls shut behind him, so it is there again */
		s->hp = (uint8_t) (s->hp + 5 > s->hpmax ? s->hpmax : s->hp + 5);
		return CCO_OPENS;
	}
	s->opened[i / 8] |= (uint8_t) (1 << i % 8);
	coins = s->coins + CC_IN_LOCK(l);
	s->coins = (uint8_t) (coins > 255 ? 255 : coins);
	return CCO_OPENS;
}

int cc_refund(CcState *s, int paid)
{
	int n, back;

	if (paid <= 0 || !CC_HAS_ON(s, CC_BARGAIN)) return 0;
	n = s->change + paid * 10 * (cc_craft_level(s, CCP_BARGAIN) + 1);
	back = n / 100;
	s->change = (uint8_t) (n % 100);
	s->coins = (uint8_t) (s->coins + back > 255 ? 255 : s->coins + back);
	cc_practise(s, CCP_BARGAIN);
	return back;
}

int cc_can_brew(const CcState *s, int from)
{
	if (s->brew >= CC_FEW) return 0;
	return from == CCF_BREAD ? s->pack[CCI_BREAD] && !CC_FROZEN(s, CCI_BREAD) :
		from == CCF_LION ? s->pack[CCI_DANDELION] && !CC_FROZEN(s, CCI_DANDELION) :
		from == CCF_SOY ? s->soy > 0 : s->dinners > 0;
}

int cc_brew(CcState *s, int from)
{
	if (!cc_can_brew(s, from)) return 0;
	if (from == CCF_BREAD) (void) CC_TAKE(s, CCI_BREAD);
	else if (from == CCF_LION) (void) CC_TAKE(s, CCI_DANDELION);
	else if (from == CCF_SOY) s->soy--;
	else s->dinners--;
	s->brew++;
	return 1;
}

static void more(uint8_t *has, int n, int most)
{
	if (*has < most) *has = (uint8_t) (*has + n > most ? most : *has + n);
}

int cc_taste(CcState *s)
{
	int n = cc_roll(s, 5) - 1, level = cc_craft_level(s, CCP_CRAFT);

	if (!s->brew) return 4;
	s->brew--;
	if (n == 0 || n == 2) more(&s->hp, 4 + 2 * level, s->hpmax);
	if (n == 1 || n == 2) more(&s->mp, 3 + level, s->mpmax);
	if (n == 3 && s->hp > 1) s->hp--;	/* sometimes it is better not to know */
	if (n < 3) cc_practise(s, CCP_CRAFT);
	return n;
}

int cc_spared(CcState *s)
{
	/* a tenth fewer, and with each level a tenth of those who are left */
	static const uint8_t left[CC_TOP + 1] = { 90, 81, 73, 66, 59 };

	if (!CC_HAS_ON(s, CC_GLUTEN) || cc_roll(s, 100) <= left[cc_craft_level(s, CCP_GLUTEN)]) return 0;
	cc_practise(s, CCP_GLUTEN);
	return 1;
}

int cc_spiel(CcState *s)
{
	return CC_HAS_ON(s, CC_BARGAIN) && cc_roll(s, 2) == 1;
}

/* In a fight a bottle opens by itself, one time in three; it is empty only when it helps. */
static int froth(CcState *s)
{
	return CC_HAS_ON(s, CC_CRAFT) && s->brew && cc_roll(s, 3) == 1;
}

int cc_duel(CcState *s, int end)
{
	if (s->duel != CCDU_STADIUM || end <= CCDU_STADIUM || end > CCDU_PEACE) return 0;
	s->duel = (uint8_t) end;
	if (end == CCDU_VOLAPUK) { more(&s->mpmax, 2, 250); s->mp = 0; }
	if (end == CCDU_ESPERANTO) { more(&s->hpmax, 2, 250); more(&s->hp, 2, s->hpmax); s->steps += 115; }
	if (end == CCDU_INTERLINGUA) {	/* a little of each, and a dictionary */
		more(&s->hpmax, 1, 250);
		more(&s->mpmax, 1, 250);
		s->coins = (uint8_t) (s->coins < 3 ? 0 : s->coins - 3);
	}
	if (end == CCDU_BASQUE) more(&s->coins, 5, 250);
	if (end == CCDU_PEACE) { s->hp = s->hpmax; s->mp = s->mpmax; }
	return 1;
}

int cc_film(CcState *s, int boar)
{
	if (s->film != CCFM_ON || boar < 0 || boar > CC_TAKES) return 0;
	s->film = boar == 0 ? CCFM_MAN : boar == CC_TAKES ? CCFM_BOAR : CCFM_HERO;
	if (s->film == CCFM_MAN) more(&s->coins, 15, 250);	/* an actor's pay */
	else if (s->film == CCFM_BOAR) cc_give(s, CC_BOARMAN);	/* they can not get it off him */
	else {
		more(&s->coins, 5, 250);
		more(&s->hpmax, 1, 250);
		more(&s->hp, 1, s->hpmax);
	}
	return s->film;
}

int cc_lesson(CcState *s, int what)
{
	if (s->dojo) return CCY_NEEDLESS;
	s->dojo = (uint8_t) what;
	return CCY_SOLD;
}

int cc_judo(CcState *s)
{
	if (cc_owns(s, CC_JUDO)) return CCY_NEEDLESS;
	if (s->hp <= CC_FALLS) return CCY_POOR;
	s->hp -= CC_FALLS;
	cc_give(s, CC_JUDO);
	return CCY_SOLD;
}

CcBlow cc_fight(CcState *s, const CcBeing *b, const CcTurn *t, int action)
{
	CcBlow r;
	int done, n, raw, stun = t->stun, never = s->immortal > 0;
	int times = 1, which = CC_ATTACK(s), guard = CC_ON(s) ? CC_GUARD(s) : -1, ill = CC_ILL(s), sick = ill, all = 0;
	int level = guard < 0 ? 0 : cc_power(s, guard), power = cc_power(s, which);

	if (cc_level(s, which) == CC_TOP) {	/* so many times what level I does */
		times = CC_BORN(s, which) ? CC_TIMES : CC_TIMES_L;
		power = 0;
	}
	memset(&r, 0, sizeof r);
	r.need = (uint8_t) (action == CCA_STRIKE ? fist(s, b, t) : cc_need(s, b, t, action));
	if (action == CCA_SPARK && s->mp < CC_COST(s, CC_SPARK_MP)) { r.end = CCR_NOMAGIC; return r; }
	/* it works four times of five, for what needs it */
	if (guard == SP_ADHD && !t->fixed && (action == CCA_SPARK || action == CCA_FLEE)) r.lost = cc_roll(s, cc_pebbled(s)) == 1;
	if (!r.lost) {
		if (action == CCA_SPARK) s->mp = (uint8_t) (s->mp - CC_COST(s, CC_SPARK_MP));
		r.d20 = t->fixed ? t->fixed : (uint8_t) cc_roll(s, 20);
		if (t->again && !t->fixed && r.d20 != 20 && (r.d20 == 1 || r.d20 < r.need)) {
			r.d20 = (uint8_t) cc_roll(s, 20);
			r.again = 1;
		}
		if (r.d20 == 5 && s->mp < s->mpmax) { s->mp++; r.eris = 1; }
		done = LANDS(r.d20, r.need);
		if (t->denied && action <= CCA_SPARK) done = 0;
		if (action == CCA_FLEE && (done || guard == SP_ADHD)) {
			if (guard == SP_ADHD) helps(s, guard);
			r.end = CCR_AWAY;
			return r;
		}
		if (done && action == CCA_TRICK) stun = 1;
		if (action <= CCA_SPARK && !(b->flags & CCB_NOFIGHT)) {
			if (done && action == CCA_STRIKE) lands(s);
			if (done) all = blow(s, t, action == CCA_SPARK ? which : -1, r.d20 == 20);
			if (done && action == CCA_STRIKE && all && froth(s)) {
				all += 2 + 2 * cc_craft_level(s, CCP_CRAFT);
				s->brew--;
				cc_practise(s, CCP_CRAFT);
				r.craft = CCS_FROTH;
			}
			if (done && action == CCA_SPARK) {
				all += power;
				if (all < (spell[which].die != 0)) all = spell[which].die != 0;
				all *= times;
				works(s, which);
				if (which == SP_BREAKING) { stun = 1; r.why = SP_BREAKING + 1; }
				if (spell[which].turns) ill += spell[which].turns - (power < 0) + (r.d20 == 20 ? 2 : 0);
				if (ill > 7) ill = 7;
				if (!spell[which].die) sick = ill;	/* it begins at once */
			}
			if (guard == SP_ADHD && action == CCA_SPARK) {	/* and the fist too */
				r.needb = (uint8_t) fist(s, b, t);
				r.d20b = (uint8_t) cc_roll(s, 20);
				if (LANDS(r.d20b, r.needb) && !t->denied) {
					all += blow(s, t, -1, r.d20b == 20);
					lands(s);
					helps(s, guard);
				}
			}
		}
	}
	if (sick && !t->extra) {	/* what is in it goes on, whatever Loti does */
		n = which == SP_INFERNO ? 2 : which == SP_FUNGUS && ill < 3 ? 4 - ill : 1;
		if (which == SP_VISIONS) {	/* it fights a lamp post, or finds Loti */
			n = cc_roll(s, 2) == 1 ? cc_roll(s, 4) : 0;
			if (n) { stun = 1; r.why = SP_VISIONS + 1; }
		}
		n *= times;
		r.ill = (uint8_t) n;
		all += n;
		ill--;
	}
	s->hunt_far = (uint8_t) ((s->hunt_far & ~7) | ill);
	if (all) {
		if (all > s->foe_hp) all = s->foe_hp;
		r.dealt = (uint8_t) all;
		s->foe_hp = (uint8_t) (s->foe_hp - all);
		if (s->foe_hp == 0) { r.end = CCR_WON; return r; }
	}
	if (t->extra) return r;
	if (s->immortal) s->immortal--;
	n = s->hp + t->heal;
	s->hp = (uint8_t) (n > s->hpmax ? s->hpmax : n);
	if (guard == SP_VANISH) {
		s->hunt_at--;
		if (!stun) helps(s, guard);
		stun = 1;
		r.why = SP_VANISH + 1;
	}
	if (guard == SP_MUSIC && !stun && cc_roll(s, 20) <= (b->flags & CCB_MACHINE ? 5 : 10) + level) {
		helps(s, guard);
		stun = 1;
		r.why = SP_MUSIC + 1;
	}
	if (stun) return r;
	r.foe_need = (uint8_t) (DEFENCE + (t->hidden ? 8 : 0));
	r.foe_d20 = (uint8_t) cc_roll(s, 20);
	if (r.foe_d20 != 20 && (r.foe_d20 == 1 || r.foe_d20 + b->hit < r.foe_need))
		return r;
	if (CC_HAS_ON(s, CC_DISCO)) {		/* a tenth of all blows with each level, two when he flees */
		n = cc_craft_level(s, CCP_DISCO) + 1;
		if (cc_roll(s, 10) <= (action == CCA_FLEE ? 2 * n : n)) {
			cc_practise(s, CCP_DISCO);
			r.craft = CCS_DODGED;
			return r;
		}
	}
	if (b->flags & CCB_THIEF) {
		r.stolen = s->mp < 4 ? s->mp : 4;
		s->mp = (uint8_t) (s->mp - r.stolen);
		r.end = CCR_AWAY;	/* it runs with it */
		return r;
	}
	raw = cc_roll(s, b->die);
	n = raw - t->armor;
	if (n < 0) n = 0;
	if (guard == SP_FALLS && n) {	/* half of it, and a twentieth less with each level */
		n = (n * (10 - level) + cc_roll(s, 20) - 1) / 20;
		helps(s, guard);
	}
	if (guard == SP_PANTS) {
		r.held = (uint8_t) (n < CC_ON(s) - 1 ? n : CC_ON(s) - 1);
		s->hunt_at = (uint8_t) (s->hunt_at - r.held);
		if (r.held) helps(s, guard);
		n -= r.held;
	}
	if (n > 0 && CC_HAS_ON(s, CC_MORDOR)) {	/* half of it, and a tenth less with each level */
		int left = (n * (5 - cc_craft_level(s, CCP_MORDOR)) + cc_roll(s, 10) - 1) / 10;

		if (left < n) { cc_practise(s, CCP_MORDOR); r.craft = CCS_BORED; }
		n = left;
	}
	if (n > 0 && r.craft != CCS_FROTH && froth(s)) {
		int level = cc_craft_level(s, CCP_CRAFT);

		s->brew--;
		cc_practise(s, CCP_CRAFT);
		r.craft = (uint8_t) (CCS_FOAM + cc_roll(s, 4) - 1);
		if (r.craft == CCS_FOAM || r.craft == CCS_OFF) n = n > 2 + level ? n - 2 - level : 0;
		else if (r.craft == CCS_LIFE) more(&s->hp, 4 + 2 * level, s->hpmax);
		else more(&s->mp, 3 + level, s->mpmax);
		if (r.craft == CCS_OFF) r.end = CCR_AWAY;	/* it would rather go home */
	}
	if (n > s->hp) n = s->hp;
	if (never && n == s->hp) n--;	/* nothing can end him */
	r.taken = (uint8_t) n;
	s->hp = (uint8_t) (s->hp - n);
	if (CC_HAS_ON(s, CC_JUDO) && r.craft != CCS_OFF && !(b->flags & CCB_NOFIGHT)) {	/* a fifth of its own force with each level */
		n = (raw * (cc_craft_level(s, CCP_JUDO) + 1) + 4) / 5;
		if (n > raw) n = raw;
		if (n > s->foe_hp) n = s->foe_hp;
		r.judo = (uint8_t) n;
		s->foe_hp = (uint8_t) (s->foe_hp - n);
		cc_practise(s, CCP_JUDO);
		if (s->foe_hp == 0) r.end = CCR_WON;
	}
	if (s->hp == 0) r.end = CCR_DOWN;
	return r;
}

/*---- crowds and silences -------------------------------------------------*/

int cc_area(int fd, const CcState *s, unsigned place, int *group)
{
	CcFolkHead h;
	unsigned i, n, all;

	*group = -1;
	if (lseek(fd, (off_t) 0, SEEK_SET) < 0 || read(fd, (char *) &h, sizeof h) != (int) sizeof h) return CCA_NOWHERE;
	all = h.crowds + h.silences;
	if (all > CC_FOLK_AREA) return CCA_NOWHERE;
	for (i = 0; i < all && h.place[i] != place; i++) ;
	if (i == all) return CCA_NOWHERE;
	if (i >= h.crowds && !(s->letter & CCL_SHOUTED)) return CCA_SILENT;
	/* another round in each game, and on they go; the corners without a group
	 * are spread among the others */
	n = (i + (s->cast >> 1 & 3) * 6u + s->steps / CC_FOLK_STEPS) % all;
	if (n * (all - h.groups) % all >= all - h.groups) *group = (int) (n - 1 - n * (all - h.groups) / all);
	return CCA_CROWD;
}

#define FOLK_SIZE	(sizeof(CcFolk) + CC_FOLK_LINES * sizeof(CcFolkLine))

int cc_folk(int fd, int group, CcFolk *f)
{
	return lseek(fd, (off_t) (sizeof(CcFolkHead) + (unsigned) group * FOLK_SIZE), SEEK_SET) >= 0 &&
	       read(fd, (char *) f, sizeof *f) == (int) sizeof *f;
}

int cc_folk_line(int fd, int group, int n, CcFolkLine *l)
{
	return lseek(fd, (off_t) (sizeof(CcFolkHead) + (unsigned) group * FOLK_SIZE + sizeof(CcFolk) +
				  (unsigned) n * sizeof *l), SEEK_SET) >= 0 &&
	       read(fd, (char *) l, sizeof *l) == (int) sizeof *l;
}
