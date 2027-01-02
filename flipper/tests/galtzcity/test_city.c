/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests of citycore and of the shipped world and beings files.
 */
#include <fcntl.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <stddef.h>
#include "questcore.h"
#include "quests.h"
#include "namecore.h"
#include "waycore.h"
#include "barcore.h"
#include "beltcore.h"
#include "freecore.h"
#include "forkcore.h"
#include "quizcore.h"
#include "discord.h"
#include "piece.h"
#include "pincore.h"
#include "gongcore.h"
#include "palcore.h"
#include "cabcore.h"
#include "roomcore.h"
#include "hallcore.h"
#include "mallcore.h"
#include "says.h"
#include "labcore.h"
#include "parlcore.h"
#include "sphinxcore.h"
#include "view.h"
#include "rats.h"

static int total, fails;
#define CHECK(c) do { total++; if (!(c)) { fails++; \
	printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static CcPlace pl[8000];
static uint16_t dist[8000], queue[8000];

/* A text of a file, told to everybody there is: no row is too wide, no mark is left. */
static void told(const char *text, const char (*who)[NM_SIZE], int many, int wide, int rows, int room)
{
	char to[400], loti[400];
	const char *c;
	int i, n, row, ok, marks = 0;

	for (c = text; *c; c++) marks += (unsigned char) *c < ' ';
	nm_tell(loti, text, sizeof loti, "mLoti");
	for (i = 0; i < (marks ? many : 1); i++) {
		nm_tell(to, text, sizeof to, who[i]);
		for (c = to, n = 0, row = 1, ok = 1; *c; c++) {
			if (*c < ' ' || *c > '~') ok = 0;
			if (*c == '|') { row++; n = 0; } else if (++n > wide) ok = 0;
		}
		if (!ok || row > rows || (int) strlen(to) >= room) printf("%s: %s\n", who[i] + 1, to);
		CHECK(ok && row <= rows && (int) strlen(to) < room);
		/* only a name or a word for her makes it another text than Loti's */
		if (!strpbrk(text, "\7")) CHECK(!strcmp(to, loti) == !(i && (strpbrk(text, "\1\10") || (who[i][0] == 'f' && strpbrk(text, "\2\3\4\5\6")))));
	}
}

static void names(void)
{
	static char who[256][NM_SIZE];
	char text[256], to[64];
	int fd = open("names", O_RDONLY), many, i, n, hers = 0, seen[256];
	CcPerson p;

	n = (int) read(fd, who, sizeof who);
	close(fd);
	many = n / NM_SIZE;
	CHECK(n > 0 && n % NM_SIZE == 0 && many > 100 && !strcmp(who[0], "mLoti"));
	/* saved games have these numbers: names are only ever added at the end */
	CHECK(!strcmp(who[1], "fAiala") && !strcmp(who[2], "mAdur") && !strcmp(who[40], "mEki") && !strcmp(who[146], "fZiortza"));
	for (i = 0; i < many; i++) {
		CHECK((who[i][0] == 'f' || who[i][0] == 'm') && strlen(who[i] + 1) >= 3 && strlen(who[i] + 1) <= NM_LONGEST);
		hers += who[i][0] == 'f';
	}
	CHECK(hers > many / 3 && hers < many * 2 / 3);
	/* everybody is drawn by some second, Loti never, and nobody twice running */
	memset(seen, 0, sizeof seen);
	for (i = n = 0; i < 20000; i++) {
		int was = n;

		n = nm_draw(1798755000UL + (unsigned long) i, many, was);
		CHECK(n > 0 && n < many && n != was);
		seen[n]++;
	}
	for (i = 1; i < many; i++) CHECK(seen[i] > 20000 / many / 2);
	CHECK(nm_draw(5, 1, 0) == 0 && nm_draw(5, 0, 0) == 0 && nm_draw(5, 2, 1) == 1);
	/* the words */
	nm_tell(to, "\5 took \4 cap; \3self, \1, \2.|\6 \7: \10", sizeof to, "fHaizea");
	CHECK(!strcmp(to, "She took her cap; herself, Haizea, she.|Her six: _A_Z_A"));
	nm_tell(to, "\5 took \4 cap; \3self, \1, \2.|\6 \7: \10", sizeof to, "mLoti");
	CHECK(!strcmp(to, "He took his cap; himself, Loti, he.|His four: _O_I"));
	nm_tell(to, "ab\1", 5, "mLoti"); CHECK(!strcmp(to, "abLo"));
	nm_tell(to, "ab\1", 1, "mLoti"); CHECK(!to[0]);
	/* every text there is */
	fd = open("says", O_RDONLY);
	for (n = 0; read(fd, text, SAY_SIZE) == SAY_SIZE; n++) { text[SAY_SIZE] = 0; told(text, who, many, 30, 3, 96); }
	CHECK(n > SAY_CORP_NO_3 && lseek(fd, 0, SEEK_END) == (long) n * SAY_SIZE);
	pread(fd, text, SAY_SIZE, (long) SAY_SIZE * SAY_EXCHANGE1); CHECK(text[0] == NM_NAME);
	pread(fd, text, SAY_SIZE, (long) SAY_SIZE * SAY_HUSH_SAT); CHECK(text[0] == NM_CAP_HE);
	pread(fd, text, SAY_SIZE, (long) SAY_SIZE * SAY_RADEK_ART2); CHECK(text[0] == 'H');	/* that is Radek */
	close(fd);
	fd = open("notices", O_RDONLY);
	for (n = 0; read(fd, text, NOTICE_SIZE) == NOTICE_SIZE; n++) { text[NOTICE_SIZE] = 0; told(text, who, many, 30, 6, 200); }
	CHECK(n == NOTICES); close(fd);
	fd = open("quests", O_RDONLY);
	for (n = 0; read(fd, text, QUEST_LINE) == QUEST_LINE; n++) { CHECK(!text[QUEST_LINE - 1]); told(text, who, many, 28, 2, 80); }
	CHECK(n == QUEST_LINES); close(fd);
	fd = open("people", O_RDONLY);
	CHECK(lseek(fd, CC_PEOPLE_AT, SEEK_SET) == CC_PEOPLE_AT);
	for (n = 0; read(fd, &p, sizeof p) == (int) sizeof p; n++) told(p.story, who, many, 31, 5, (int) sizeof p.story + 40);
	CHECK(n > 100); close(fd);
}

static int temp(void)
{
	char n[] = "/tmp/cityXXXXXX";
	int fd = mkstemp(n);

	unlink(n);
	return fd;
}

static void bfs(const CcWorld *w, unsigned from)
{
	unsigned h = 0, t = 0, d;

	memset(dist, 0xFF, sizeof dist);
	dist[from] = 0; queue[t++] = (uint16_t) from;
	(void) w;
	while (h < t) {
		unsigned p = queue[h++];
		for (d = 0; d < 5; d++) {
			unsigned q = pl[p].out[d];
			if (q == CC_NONE || dist[q] != CC_NONE) continue;
			dist[q] = (uint16_t) (dist[p] + 1);
			queue[t++] = (uint16_t) q;
		}
	}
}

static void world(int fd)
{
	CcWorld w;
	char name[CC_NAME];
	unsigned i, d, bad = 0, far = 0, unnamed = 0, dead = 0, longest = 0;

	CHECK(sizeof(CcWorld) == 16 && sizeof(CcPlace) == 20);
	CHECK(cc_world(fd, &w));
	for (i = 0; i < w.places; i++) {
		CHECK(cc_place(fd, &w, i, &pl[i]) || (bad++, 0));
		if (!cc_name(fd, &w, pl[i].name, name) || !name[0]) unnamed++;
		if (strlen(name) > longest) longest = strlen(name);
	}
	CHECK(!cc_place(fd, &w, w.places, &pl[i]));
	for (i = 0; i < w.places; i++) {
		int n = 0;
		for (d = 0; d < 5; d++) {
			unsigned q = pl[i].out[d];
			if (q == CC_NONE) continue;
			n++;
			/* the way back is on the opposite side */
			if (pl[q].out[d == CC_V ? CC_V : d ^ 2] != i) bad++;
			if (d != CC_V && (pl[i].kind >= CC_TUNNEL) != (pl[q].kind >= CC_TUNNEL)
			    && pl[i].kind != CC_STATION && pl[q].kind != CC_STATION) bad++;
		}
		if (n < 2) dead++;
	}
	CHECK(bad == 0);
	CHECK(unnamed == 0);
	bfs(&w, w.home);
	for (i = 0; i < w.places; i++) if (dist[i] == CC_NONE) far++;
	CHECK(far + CC_WILANOW == w.places);	/* no way to Wilanow: only the tram */
	for (i = CC_WILANOW; i < w.places; i++) CHECK(dist[i] == CC_NONE && pl[i].look == CC_ALIKE);
	bfs(&w, CC_WILANOW);
	for (i = 0; i < w.places; i++) CHECK((dist[i] == CC_NONE) == (i < CC_WILANOW));
	CHECK(pl[CC_WILANOW].poi == CC_SECRET && pl[CC_DEPOT].poi == CC_SECRET);
	bfs(&w, w.home);
	CHECK(pl[w.vault].kind == CC_VAULT && pl[w.home].kind == CC_STREET);
	cc_name(fd, &w, pl[w.home].name, name);
	printf("world: %u places, %u dead ends, home %s, vault %u steps, forge %u steps, longest name %u\n",
	       w.places, dead, name, dist[w.vault], dist[w.forge], longest);
	CHECK(dist[w.vault] > 10 && dist[w.forge] > 10);
	/* walking: out and back again */
	{
		CcState s;
		cc_new(&s, &w, 7);
		for (d = 0; d < 5; d++) {
			unsigned a = s.place;
			if (!cc_go(&s, &pl[a], (int) d)) { CHECK(s.place == a); continue; }
			CHECK(s.from == a);
			CHECK(cc_go(&s, &pl[s.place], d == CC_V ? CC_V : (int) (d ^ 2)) && s.place == a);
		}
	}
}

static void state(int wfd)
{
	CcWorld w;
	CcState s, t;
	int fd = temp(), i;
	char x = 0x55;

	CHECK(offsetof(CcState, toys) == CC_FIVE + 14 && offsetof(CcState, odd) == CC_FIVE + 16 && offsetof(CcState, face) == CC_FIVE + 18);
	CHECK(sizeof(CcState) == 280 && offsetof(CcState, craft) == CC_FIVE && offsetof(CcState, uses) == CC_LATE && offsetof(CcState, roams) == CC_THEN && offsetof(CcState, later) == CC_THEN + 10 && offsetof(CcState, sum) == 276);
	CHECK(cc_world(wfd, &w));
	CHECK(!cc_load(fd, &s));
	cc_new(&s, &w, 42);
	CHECK(!s.called);		/* loti.c draws the name */
	s.called = 40;
	for (i = 0; i < 5; i++) {
		s.steps = (uint32_t) i;
		CHECK(cc_save(fd, &s));
		CHECK(cc_load(fd, &t) && t.steps == (uint32_t) i && t.called == 40);
	}
	CHECK(lseek(fd, 0, SEEK_END) == 2 * (CC_OLD + 4) + 2 * (CC_MID + 4) + 2 * (CC_LATE + 4) + 2 * (CC_THEN + 4) + 2 * (CC_FIVE + 4) + 2 * (long) sizeof s);
	/* power cut in the middle of the newest copy: the one before is used */
	CHECK(lseek(fd, 2 * (CC_OLD + 4) + 2 * (CC_MID + 4) + 2 * (CC_LATE + 4) + 2 * (CC_THEN + 4) + 2 * (CC_FIVE + 4) + (s.turn & 1) * (long) sizeof s + 20, SEEK_SET) >= 0 && write(fd, &x, 1) == 1);
	CHECK(cc_load(fd, &t) && t.steps == 3);
	/* gifts */
	for (i = 1; i <= 7; i++) cc_give(&s, i);
	CHECK(s.worn[0] == 1 && s.worn[4] == 5 && cc_owns(&s, 7) && !cc_owns(&s, 8));
	CHECK(!cc_owns(&s, 0) && !cc_owns(&s, 65));
	CHECK(cc_wear(&s, 0, 7) && s.worn[0] == 7);
	CHECK(!cc_wear(&s, 1, 7) && !cc_wear(&s, 1, 9) && !cc_wear(&s, 5, 1));
	CHECK(cc_wear(&s, 1, 0) && s.worn[1] == 0);
	/* clothes have slots of their own */
	{	/* the Hudu doll: ten points more while it is worn, and one back every ten steps */
		CcState h;
		int j;

		cc_new(&h, &w, 42); h.mp = 3; h.steps = 0;
		cc_give(&h, CC_HUDU); CHECK(h.worn[CC_USED] == CC_HUDU && h.mpmax == 22 && h.mp == 13);
		for (j = 0; j < 9; j++) { CHECK(cc_wear(&h, CC_USED + j % 3, 0) && cc_wear(&h, CC_USED + (j + 1) % 3, CC_HUDU)); CHECK(h.mpmax == 22 && h.mp == 12); }
		CHECK(cc_wear(&h, CC_USED, 0) && h.mpmax == 12 && h.mp == 12);
		cc_new(&h, &w, 42);
		cc_give(&h, 41); cc_give(&h, 42); cc_give(&h, 43); h.mp = 3; cc_give(&h, CC_HUDU);
		CHECK(h.mpmax == 12 && h.mp == 3 && cc_owns(&h, CC_HUDU));
		CHECK(cc_wear(&h, CC_USED, CC_HUDU) && h.mpmax == 22 && h.mp == 3);
		CHECK(cc_wear(&h, CC_USED, 41) && h.mpmax == 12 && h.mp == 3);
		for (j = 0; j < 4; j++) {	/* bit 0: worn, bit 1: with venom in him */
			CcPlace a;
			int k;

			cc_new(&h, &w, 42); h.mpmax = 40; h.steps = 0;
			if (j & 1) cc_give(&h, CC_HUDU);
			h.mp = 1; h.venom = (uint8_t) (j >> 1);
			for (k = 0; k < 20; k++) {
				cc_place(wfd, &w, h.place, &a);
				for (i = 0; i < 4 && a.out[i] == CC_NONE; i++) ;
				CHECK(cc_go(&h, &a, i));
			}
			CHECK(h.mp == 1 + (j & 2 ? 0 : 4) + (j & 1 ? 2 : 0));
		}
	}
	cc_give(&s, 41);
	CHECK(s.worn[CC_USED] == 41 && !cc_wear(&s, 1, 41) && !cc_wear(&s, 6, 1));
	cc_give(&s, 65);
	CHECK(!cc_owns(&s, 65));
	close(fd);
	/* the graph */
	fd = temp();
	CHECK(cc_marks(fd, 2000) == 0);
	CHECK(cc_mark(fd, 2000, CCG_SEEN) && cc_mark(fd, 2000, 1 << CC_E));
	CHECK(cc_marks(fd, 2000) == (CCG_SEEN | 1 << CC_E) && cc_marks(fd, 1999) == 0);
	close(fd);
}

/* The file of a game saved by package 1.0: every later version goes on with it. */
static const uint8_t saved[] = {
	0x47, 0x5A, 0x53, 0x31, 0x02, 0x00, 0x00, 0x00, 0xEA, 0x07, 0x00, 0x00, 0xCE, 0x08, 0x00, 0x00,
	0x0A, 0x04, 0x50, 0x04, 0x11, 0x14, 0x05, 0x0C, 0x04, 0x00, 0x01, 0x00, 0x04, 0x0C, 0x00, 0x00,
	0x00, 0x29, 0x00, 0x00, 0x08, 0x08, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x06, 0x00,
	0x09, 0x00, 0xFF, 0x00, 0xE5, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x96, 0x94, 0x32, 0x06,
	0x47, 0x5A, 0x53, 0x31, 0x01, 0x00, 0x00, 0x00, 0xEA, 0x07, 0x00, 0x00, 0xCD, 0x08, 0x00, 0x00,
	0x0A, 0x04, 0x50, 0x04, 0x11, 0x14, 0x05, 0x0C, 0x04, 0x00, 0x01, 0x00, 0x04, 0x0C, 0x00, 0x00,
	0x00, 0x29, 0x00, 0x00, 0x08, 0x08, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x06, 0x00,
	0x09, 0x00, 0xFF, 0x00, 0xE5, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0xE2, 0x35, 0xC9, 0xCA
};

static void wine(CcState *s, int n)
{
	while (CC_TAKE(s, CCI_WINE)) ;
	while (n--) CHECK(CC_PUT(s, CCI_WINE));
}

static void old_save(void)
{
	CcState s;
	int fd = open("test_old", O_RDWR | O_CREAT | O_TRUNC, 0600);

	CHECK(fd >= 0 && write(fd, saved, sizeof saved) == (int) sizeof saved);
	CHECK(sizeof saved == 2 * (CC_OLD + 4) && cc_load(fd, &s));
	CHECK(!s.called);		/* that is Loti */
	CHECK(s.place == 1034 && s.from == 1104 && s.steps == 2254 && s.hp == 17 && s.mp == 5);
	CHECK(s.quest == CCQ_APPLE && s.guliks == 6 && s.wins == 9 && s.ward == 1);
	CHECK(cc_owns(&s, 4) && cc_owns(&s, 12) && cc_owns(&s, 41));
	CHECK(!s.packed && !s.pack[CCI_WINE] && !s.coins && !s.tipsy && !s.venom && !s.known);	/* what 1.0 did not know */
	CHECK(cc_save(fd, &s) && cc_load(fd, &s) && s.steps == 2254);
	{	/* the old copies stay, and one that 1.2 wrote later wins, wine and all */
		static uint8_t was[sizeof saved];
		uint32_t h = 2166136261UL;

		CHECK(pread(fd, was, sizeof was, 0) == (int) sizeof was && !memcmp(was, saved, sizeof was));
		s.turn += 9; s.lies = 4; s.steps = 3000; s.magic = CC_MAGIC1;
		for (unsigned i = 0; i < CC_OLD; i++) h = (h ^ ((uint8_t *) &s)[i]) * 16777619UL;
		CHECK(pwrite(fd, &s, CC_OLD, 0) == CC_OLD && pwrite(fd, &h, 4, CC_OLD) == 4);
		CHECK(cc_load(fd, &s) && s.steps == 3000 && s.packed == 4 && s.pack[CCI_WINE] == 4 && !s.lies);
		CHECK(cc_save(fd, &s) && cc_save(fd, &s) && cc_load(fd, &s) && s.packed == 4);
		{	/* a card that is full once and once more: the copy that is good stays */
			CcState a = s, b;
			int no = open("/dev/full", O_RDWR);

			a.steps++; CHECK(cc_save(fd, &a));
			a.steps++; CHECK(!cc_save(no, &a) && a.turn == s.turn + 1);
			CHECK(cc_save(fd, &a) && a.turn == s.turn + 2 && cc_load(fd, &b) && b.steps == a.steps);
			close(no);
			a.seed = 0; CHECK(cc_roll(&a, 6) > 0 && a.seed);
			a.mpmax = 254; a.mp = 254; a.kebab = 0; a.coins = 1; CHECK(cc_kebab(&a) == 2 && a.mpmax == 255 && a.mp == 255);
			CHECK(cc_save(fd, &s) && cc_save(fd, &s));
		}
		/* and one of 1.3 to 1.11, with a snowman and nothing known of a cab */
		s.turn += 9; s.steps = 4000; s.magic = CC_MAGIC2; s.snow = 77; s.tour = 0xFF; s.stands = 9;
		s.zogg = s.fare = s.cab = s.tickets = 1; s.remote = 5; s.weather = s.left = s.shade = s.george = s.lock = s.school = 7; s.funk = 7; s.house = s.gossip = s.crumbs = 7; s.fed = s.speech = 7; s.acts = s.box = s.told = s.bear = 7; s.still = 7; s.angel = s.hunt = s.hunt_at = 7; s.home = s.home_at = s.cider = 7; s.yard = s.bikes = s.bike_at = s.sphinx = 7; s.court = s.court_at = s.hour = s.hour_at = s.cure = s.cure_at = s.loan = s.alone = 7; s.birds[0] = s.birds[3] = s.bird = 7; s.letter = s.posted = 7;
		for (h = 2166136261UL, was[0] = 0; was[0] < CC_MID; was[0]++) h = (h ^ ((uint8_t *) &s)[was[0]]) * 16777619UL;
		CHECK(pwrite(fd, &s, CC_MID, 2 * (CC_OLD + 4) + CC_MID + 4) == CC_MID && pwrite(fd, &h, 4, 2 * (CC_OLD + 4) + 2 * CC_MID + 4) == 4);
		CHECK(cc_load(fd, &s) && s.steps == 4000 && s.packed == 4 && s.snow == 77 && s.tour == 0xFF && s.stands == 9);
		CHECK(!s.zogg && !s.fare && !s.cab && !s.tickets && !s.remote && !s.weather && !s.left && !s.shade && !s.george && !s.lock && !s.school && !s.funk && !s.house && !s.gossip && !s.crumbs && !s.fed && !s.speech && !s.acts && !s.box && !s.told && !s.bear && !s.still && !s.angel && !s.hunt && !s.hunt_at && !s.home && !s.home_at && !s.cider && !s.yard && !s.bikes && !s.bike_at && !s.sphinx && !s.court && !s.court_at && !s.hour && !s.hour_at && !s.cure && !s.cure_at && !s.loan && !s.alone && !s.birds[0] && !s.birds[3] && !s.bird && !s.letter && !s.posted && s.magic == CC_MAGIC);
		CHECK(cc_save(fd, &s) && cc_load(fd, &s) && s.steps == 4000 && s.snow == 77);
		/* and one of 1.12 to 1.42, in either place, in the middle of a fight: all of it is
		 * there but the practice, and its sum, from which a phone may have started */
		for (int half = 0; half < 2; half++) {
			CcState n;
			long from = 2 * (CC_OLD + 4) + 2 * (CC_MID + 4) + half * (CC_LATE + 4);

			s.turn += 9; s.steps = 5000 + (uint32_t) half; s.magic = CC_MAGIC3; s.posted = 9; s.hunt_at = 21;
			memset(s.uses, 7, sizeof s.uses); s.called = 7; s.legs = s.flasks = s.attack = s.guard = s.sort = s.soy = s.dinners = s.spoon = s.trucks = s.hot = s.pubs = 7; s.hits = s.learnt = 777;
			for (h = 2166136261UL, was[0] = 0; was[0] < CC_LATE; was[0]++) h = (h ^ ((uint8_t *) &s)[was[0]]) * 16777619UL;
			CHECK(pwrite(fd, &s, CC_LATE, from) == CC_LATE && pwrite(fd, &h, 4, from + CC_LATE) == 4);
			CHECK(cc_load(fd, &n) && n.steps == s.steps && n.posted == 9 && !n.called && CC_ON(&n) == 21 && n.sum == h && n.magic == CC_MAGIC);
			CHECK(!memcmp((char *) &n + 4, (char *) &s + 4, CC_LATE - 4));
			for (int i = 0; i < 16; i++) CHECK(!n.uses[i]);
			CHECK(!n.hits && !n.legs && !n.flasks && !n.learnt && !n.attack && !n.guard && !n.sort && !n.soy && !n.dinners && !n.spoon && !n.trucks && !n.hot && !n.pubs);
			CHECK(!n.called);
			n.uses[3] = 40; s = n;
			CHECK(cc_save(fd, &s) && cc_save(fd, &s) && cc_load(fd, &n) && n.uses[3] == 40 && n.steps == s.steps);
			CHECK(pwrite(fd, "x", 1, from + 30) == 1 && cc_load(fd, &n) && n.uses[3] == 40);
		}
		/* and one of 1.43 to 1.52: all but the buildings that move */
		for (int half = 0; half < 2; half++) {
			CcState n;
			long from = 2 * (CC_OLD + 4) + 2 * (CC_MID + 4) + 2 * (CC_LATE + 4) + half * (CC_THEN + 4);

			s.turn += 9; s.steps = 6000 + (uint32_t) half; s.magic = CC_MAGIC4; s.pubs = 15; s.hits = 99; s.uses[3] = 41;
			memset(s.roams, 7, sizeof s.roams); s.slice = s.dined = s.mused = s.paper = s.smokes = s.wares = 7; s.later[0] = 7; memset(s.room, 7, sizeof s.room);
			for (h = 2166136261UL, was[0] = 0; was[0] < CC_THEN; was[0]++) h = (h ^ ((uint8_t *) &s)[was[0]]) * 16777619UL;
			CHECK(pwrite(fd, &s, CC_THEN, from) == CC_THEN && pwrite(fd, &h, 4, from + CC_THEN) == 4);
			CHECK(cc_load(fd, &n) && n.steps == s.steps && n.pubs == 15 && n.hits == 99 && n.sum == h && n.magic == CC_MAGIC);
			CHECK(!memcmp((char *) &n + 4, (char *) &s + 4, CC_THEN - 4));
			CHECK(!n.roams[0] && !n.roams[1] && !n.roams[2] && !n.slice && !n.dined && !n.mused && !n.paper && !n.smokes && !n.wares && !n.later[0]);
			for (unsigned i = 0; i < sizeof n.room; i++) CHECK(!n.room[i]);
			n.roams[1] = 1234; s = n;
			CHECK(cc_save(fd, &s) && cc_save(fd, &s) && cc_load(fd, &n) && n.roams[1] == 1234 && n.steps == s.steps);
			CHECK(pwrite(fd, "x", 1, from + 30) == 1 && cc_load(fd, &n) && n.roams[1] == 1234);
		}
		/* and one of 1.53 to 1.60: all but the skills that grow */
		for (int half = 0; half < 2; half++) {
			CcState n;
			long from = 2 * (CC_OLD + 4) + 2 * (CC_MID + 4) + 2 * (CC_LATE + 4) + 2 * (CC_THEN + 4) + half * (CC_FIVE + 4);

			s.turn += 9; s.steps = 7000 + (uint32_t) half; s.magic = CC_MAGIC5; s.tick = 5; s.scale = 1; s.uses[3] = 120;
			memset(s.craft, 7, sizeof s.craft); s.opened[0] = s.opened[1] = s.change = s.brew = s.ate = s.grown = 7;
			for (h = 2166136261UL, was[0] = 0; was[0] < CC_FIVE; was[0]++) h = (h ^ ((uint8_t *) &s)[was[0]]) * 16777619UL;
			CHECK(pwrite(fd, &s, CC_FIVE, from) == CC_FIVE && pwrite(fd, &h, 4, from + CC_FIVE) == 4);
			CHECK(cc_load(fd, &n) && n.steps == s.steps && n.tick == 5 && n.uses[3] == 120 && n.magic == CC_MAGIC);
			CHECK(!memcmp((char *) &n + 4, (char *) &s + 4, CC_FIVE - 4));
			for (int i = 0; i < CCP_ALL; i++) CHECK(!n.craft[i]);
			CHECK(!n.opened[0] && !n.opened[1] && !n.change && !n.brew && !n.ate && !n.grown);
			n.craft[2] = 9; s = n;
			CHECK(cc_save(fd, &s) && cc_save(fd, &s) && cc_load(fd, &n) && n.craft[2] == 9 && n.steps == s.steps);
			CHECK(pwrite(fd, "x", 1, from + 30) == 1 && cc_load(fd, &n) && n.craft[2] == 9);
		}
	}
	close(fd);
	unlink("test_old");
}

/* The skills that grow with use, the locks, the beer and the rest of 1.61. */
static void crafts(int wfd, int bfd)
{
	static const int left[] = { 90, 81, 73, 66, 59 };
	static const int goal[] = { 0, 8, 24, 72, CC_EXACT + 112 };
	CcWorld w; CcState s; CcPlace p; CcBeing b; CcTurn t; CcLock l; CcBlow r;
	int i, k, n, lv, got[8], coins;

	CHECK(cc_world(wfd, &w));
	cc_new(&s, &w, 5);
	CHECK(cc_craft(1) == CCP_LOCKS && cc_craft(3) == CCP_LOCKS && cc_craft(4) == -1 && cc_craft(36) == -1 && cc_craft(37) == CCP_DISCO &&
	      cc_craft(40) == CCP_BARGAIN && cc_craft(41) == -1 && cc_craft(45) == CCP_GLUTEN && cc_craft(CC_JUDO) == CCP_JUDO && cc_craft(CC_BOARMAN) == -1 && CC_CLOTHES(CC_BOARMAN) && cc_craft(0) == -1);
	CHECK(!CC_CLOTHES(40) && CC_CLOTHES(41) && CC_CLOTHES(44) && !CC_CLOTHES(45) && !CC_CLOTHES(CC_JUDO));
	for (i = 0; i < 20000 && cc_craft_level(&s, CCP_DISCO) < CC_TOP; i++) {
		lv = cc_craft_level(&s, CCP_DISCO);
		cc_practise(&s, CCP_DISCO);
		CHECK(cc_craft_level(&s, CCP_DISCO) == lv ? !s.grown : s.grown == CCP_DISCO + 1);
		if (s.grown) CHECK(cc_craft_level(&s, CCP_DISCO) == lv + 1 && (lv > 2 || cc_craft_uses(&s, CCP_DISCO) == goal[lv + 1]));
		s.grown = 0;
	}
	CHECK(i > 700 && i < 1400 && !cc_craft_goal(&s, CCP_DISCO) && !s.craft[CCP_LOCKS]);
	/* a skill with number 45 goes where skills go */
	cc_new(&s, &w, 5);
	cc_give(&s, CC_GLUTEN); CHECK(CC_HAS_ON(&s, CC_GLUTEN) && cc_wear(&s, 0, 0) && !cc_wear(&s, CC_USED, CC_GLUTEN) && cc_wear(&s, 1, CC_GLUTEN));
	for (lv = 0; lv <= CC_TOP; lv++) {
		for (i = n = 0; i < 4000; i++) { s.craft[CCP_GLUTEN] = (uint8_t) goal[lv]; n += cc_spared(&s); }
		CHECK(n > (100 - left[lv]) * 40 - 160 && n < (100 - left[lv]) * 40 + 160);
	}
	/* money comes back: a tenth, up to a half, of one coin at a time as well */
	CHECK(cc_refund(&s, 50) == 0);
	cc_give(&s, CC_BARGAIN);
	for (lv = 0; lv <= CC_TOP; lv++) {
		s.change = 0; s.coins = 0;
		for (i = n = 0; i < 100; i++) { s.craft[CCP_BARGAIN] = (uint8_t) goal[lv]; n += cc_refund(&s, 1); }
		CHECK(n == 10 * (lv + 1) && s.coins == n && !s.change);
		s.craft[CCP_BARGAIN] = (uint8_t) goal[lv]; CHECK(cc_refund(&s, 50) == 5 * (lv + 1));
		CHECK(!cc_refund(&s, 0) && !cc_refund(&s, -5));
	}
	for (i = n = 0; i < 2000; i++) n += cc_spiel(&s);
	CHECK(n > 900 && n < 1100);
	/* each lock is where the map has it, and no other is */
	for (i = n = 0; i < w.places; i++) {
		CHECK(cc_place(wfd, &w, (unsigned) i, &p));
		k = cc_lock((unsigned) i, &l);
		CHECK((k >= 0) == (p.poi == CC_LOCKED)); n += k >= 0;
	}
	CHECK(n == CC_LOCKS);
	for (i = 0; i < w.places; i++) if ((k = cc_lock((unsigned) i, &l)) >= 0) {
		cc_new(&s, &w, 7);
		CHECK(cc_pick(&s, (unsigned) i) == CCO_NOHAND);
		cc_give(&s, 1); s.hp = 3;
		if (l.grade > 1) CHECK(cc_hand(&s) == 1 && cc_pick(&s, (unsigned) i) == CCO_HARD && s.mp == 12);
		cc_give(&s, 3); s.craft[CCP_LOCKS] = 24; CHECK(cc_hand(&s) == 5);
		for (n = 0; (lv = cc_pick(&s, (unsigned) i)) == CCO_SLIPS && n < 99; n++) CHECK(s.hp == 3 && !s.coins);
		CHECK(lv == CCO_OPENS && s.craft[CCP_LOCKS] == 25 && s.mp == (n < 12 ? 12 - n : 0));
		if (l.kind == CCQ_DOOR) CHECK(s.hp == 8 && !s.coins && cc_pick(&s, (unsigned) i) != CCO_EMPTY);
		else CHECK(s.coins == CC_IN_LOCK(l) && cc_pick(&s, (unsigned) i) == CCO_EMPTY && s.coins == CC_IN_LOCK(l));
	}
	/* beer from all that can be eaten, five bottles */
	cc_new(&s, &w, 9);
	for (i = 0; i < CCF_ALL; i++) CHECK(!cc_can_brew(&s, i) && !cc_brew(&s, i));
	(void) CC_PUT(&s, CCI_BREAD); (void) CC_PUT(&s, CCI_DANDELION); s.soy = 2; s.dinners = 2;
	for (i = 0; i < CCF_ALL; i++) CHECK(cc_brew(&s, i));
	CHECK(s.brew == 4 && !s.packed && s.soy == 1 && s.dinners == 1 && cc_brew(&s, CCF_SOY) && !cc_can_brew(&s, CCF_JAR));
	memset(got, 0, sizeof got);
	for (i = 0; i < 500; i++) {
		s.brew = 1; s.hp = 1 + i % 3; s.mp = 2; k = cc_taste(&s); got[k]++;
		CHECK(!s.brew && s.hp >= 1 && s.hp <= s.hpmax && s.mp <= s.mpmax && (k == 0 || k == 2) == (s.hp > 3) && (k == 1 || k == 2) == (s.mp > 2));
	}
	for (i = 0; i < 5; i++) CHECK(got[i] > 60);
	/* and what they do in a fight */
	CHECK(cc_being(bfd, 0, &b));
	b.flags = 0; b.die = 10; b.hit = 40; b.hp = 200;
	memset(&t, 0, sizeof t);
	for (lv = 0; lv <= CC_TOP; lv++) {
		int away = 0, hurt = 0, plain = 0;

		cc_new(&s, &w, 11); cc_give(&s, CC_DISCO);
		for (i = n = 0; i < 2000; i++) {
			s.craft[CCP_DISCO] = (uint8_t) goal[lv]; s.hp = s.hpmax = 200; s.foe_hp = 200;
			r = cc_fight(&s, &b, &t, CCA_TRICK);
			if (r.foe_d20 && r.foe_d20 != 1) { away++; n += r.craft == CCS_DODGED; if (r.craft == CCS_DODGED) CHECK(!r.taken && r.end == CCR_ON); }
		}
		CHECK(away > 400 && n * 10 > away * (lv + 1) - away / 2 && n * 10 < away * (lv + 1) + away / 2);
		for (i = n = away = 0; i < 2000; i++) {		/* fleeing: twice that, and always at the end */
			s.craft[CCP_DISCO] = (uint8_t) goal[lv]; s.hp = 200; s.foe_hp = 200;
			r = cc_fight(&s, &b, &t, CCA_FLEE);
			if (r.end == CCR_ON && r.foe_d20 > 1) { away++; n += r.craft == CCS_DODGED; }
		}
		CHECK(lv == CC_TOP ? n == away : n * 10 > away * 2 * (lv + 1) - away && n * 10 < away * 2 * (lv + 1) + away);
		for (k = 0; k < 2; k++) {
			cc_new(&s, &w, 13); if (k) cc_give(&s, CC_MORDOR);
			for (i = 0; i < 3000; i++) {
				s.craft[CCP_MORDOR] = (uint8_t) goal[lv]; s.hp = s.hpmax = 200; s.foe_hp = 200;
				r = cc_fight(&s, &b, &t, CCA_FLEE);
				if (r.end == CCR_ON) *(k ? &hurt : &plain) += r.taken;
			}
		}
		CHECK(plain > 2000 && hurt * 10 > plain * (5 - lv) - plain && hurt * 10 < plain * (5 - lv) + plain);
	}
	memset(got, 0, sizeof got);
	cc_new(&s, &w, 17); cc_give(&s, CC_CRAFT);
	for (i = 0; i < 6000; i++) {
		int brew = i % 4 ? 3 : 0;

		s.brew = (uint8_t) brew; s.craft[CCP_CRAFT] = 0; s.hp = 100; s.hpmax = 200; s.mp = 5; s.foe_hp = 200;
		r = cc_fight(&s, &b, &t, i & 1 ? CCA_STRIKE : CCA_TRICK);
		CHECK(s.brew == brew - (r.craft != 0) && s.craft[CCP_CRAFT] == (r.craft != 0) && r.craft < 8);
		CHECK(r.craft != CCS_FROTH || r.dealt > 2); CHECK((r.craft == CCS_OFF) == (r.end == CCR_AWAY));
		got[r.craft]++;
	}
	CHECK(got[CCS_FROTH] > 50 && got[CCS_FOAM] > 50 && got[CCS_LIFE] > 50 && got[CCS_MAGIC] > 50 && got[CCS_OFF] > 50 && !got[CCS_DODGED] && !got[CCS_BORED]);
	/* the white dojo: one lesson.  The aim is a face of the die, the force a point of each blow */
	{
		static const CcBeing post = { .hp = 200, .def = 5, .hit = 0, .die = 1 };
		int odds = 0, hits[3], hurt[3];

		for (k = 0; k < 3; k++) {
			cc_new(&s, &w, 5); memset(&t, 0, sizeof t); s.hits = 0; t.stun = 1;
			if (k) CHECK(cc_lesson(&s, k) == CCY_SOLD && cc_lesson(&s, 3 - k) == CCY_NEEDLESS && s.dojo == k);
			if (!k) odds = cc_odds(&s, &post, &t, CCA_STRIKE);
			CHECK(cc_odds(&s, &post, &t, CCA_STRIKE) == odds + (k == CCJ_AIM ? 5 : 0));
			for (i = hits[k] = hurt[k] = 0; i < 20000; i++) {
				s.foe_hp = 200; s.hits = 0; r = cc_fight(&s, &post, &t, CCA_STRIKE);
				if (r.dealt) { hits[k]++; hurt[k] += r.dealt; }
			}
		}
		CHECK(hits[1] - hits[0] > 700 && hits[1] - hits[0] < 1300 && abs(hits[2] - hits[0]) < 300);
		CHECK(abs(hurt[2] * 100 / hits[2] - hurt[0] * 100 / hits[0] - 100) < 8);
	}
	/* BoarMan: one film, once; what each brings, and the costume: a harder fist, dearer magic */
	for (k = -1; k <= CC_TAKES + 1; k++) {
		int end = k < 0 || k > CC_TAKES ? 0 : k == 0 ? CCFM_MAN : k == CC_TAKES ? CCFM_BOAR : CCFM_HERO, plain;
		long fists = 0, plain_fist = 0;
		int m;
		CcBeing post;
		CcTurn t;

		memset(&post, 0, sizeof post); post.hp = 200; post.def = 5; post.die = 1;

		cc_new(&s, &w, 5); s.coins = 1; s.hp = 3; n = s.hpmax;
		CHECK(!cc_film(&s, k) && !s.film); s.film = CCFM_ON;
		CHECK(cc_film(&s, k) == end && s.film == (end ? end : CCFM_ON));
		CHECK(s.coins == 1 + 15 * (end == CCFM_MAN) + 5 * (end == CCFM_HERO) && s.hpmax == n + (end == CCFM_HERO) && s.hp == 3 + (end == CCFM_HERO));
		CHECK(cc_owns(&s, CC_BOARMAN) == (end == CCFM_BOAR) && CC_TUSKED(&s) == (end == CCFM_BOAR));
		if (end != CCFM_BOAR) continue;
		CHECK(!cc_film(&s, 0) && CC_COST(&s, 2) == 3);
		for (i = 0; i < CC_WORN; i++) if (s.worn[i] == CC_BOARMAN) CHECK(cc_wear(&s, i, 0));
		CHECK(CC_COST(&s, 2) == 2);
		for (plain = 1; plain >= 0; plain--) {
			CHECK(plain || cc_wear(&s, CC_USED, CC_BOARMAN));
			memset(&t, 0, sizeof t);
			for (i = m = 0, fists = 0; i < 20000; i++) {
				CcBlow r;

				s.foe_hp = 200; s.hp = s.hpmax; s.hits = 0; r = cc_fight(&s, &post, &t, CCA_STRIKE);
				if (r.dealt) { m++; fists += r.dealt * 100L; }
			}
			fists /= m ? m : 1;
			if (plain) plain_fist = fists;
		}
		CHECK(labs(fists - plain_fist - 100 * CC_TUSKS) < 10);
	}
	/* the duel of languages: one end, once, and what each brings; Schleyer walks over */
	for (k = CCDU_NONE; k <= CCDU_PEACE + 1; k++) {
		CcState o;
		CcPlace here, there;

		cc_new(&s, &w, 5); s.hp = 3; s.mp = 2; s.coins = 1;
		CHECK(!cc_duel(&s, k) && !s.duel); s.duel = CCDU_STADIUM; o = s;
		CHECK(cc_duel(&s, k) == (k > CCDU_STADIUM && k <= CCDU_PEACE) && s.duel == (k > CCDU_STADIUM && k <= CCDU_PEACE ? k : CCDU_STADIUM));
		CHECK(s.mpmax == o.mpmax + 2 * (k == CCDU_VOLAPUK) + (k == CCDU_INTERLINGUA) && s.hpmax == o.hpmax + 2 * (k == CCDU_ESPERANTO) + (k == CCDU_INTERLINGUA));
		CHECK(s.hp == (k == CCDU_PEACE ? s.hpmax : k == CCDU_ESPERANTO ? 5 : 3) && s.mp == (k == CCDU_PEACE ? s.mpmax : k == CCDU_VOLAPUK ? 0 : 2));
		CHECK(s.coins == (k == CCDU_INTERLINGUA ? 0 : 1 + 5 * (k == CCDU_BASQUE)) && s.steps == o.steps + 115 * (k == CCDU_ESPERANTO));
		if (k > CCDU_STADIUM) CHECK(!cc_duel(&s, CCDU_BASQUE) || k > CCDU_PEACE);
		if (k > CCDU_PEACE) continue;
		s.duel = (uint8_t) k; view_roaming = &s;
		CHECK(cc_place(wfd, &w, CC_ESPERANTO, &here) && cc_place(wfd, &w, CC_ZAMENHOF, &there));
		CHECK(!view_mark(&here, CC_ESPERANTO, 0) == (k >= CCDU_SENT) && !view_mark(&there, CC_ZAMENHOF, 0) == (k == CCDU_STADIUM));
		CHECK(!view_mark(&there, CC_ZAMENHOF, 1) == (k != CCDU_SENT && k != CCDU_PEACE));
		if (view_mark(&there, CC_ZAMENHOF, 1)) {
			const ViewMark *m = view_mark(&there, CC_ZAMENHOF, 1);
			Street v;
			int a, c, near = 0;

			view_make(&there, CC_ZAMENHOF, 0, v);
			CHECK(m->said == MARK_DUEL && v[m->row][m->col] == V_WAITS);
			for (a = 0; a < 2 * view_w - 1; a++) for (c = 0; c < 2 * view_h - 1; c++) near |= view_open(v, a, c) && view_touch(1 + m->col + view_w * m->row, a, c, CC_N);
			CHECK(near);
		}
		view_roaming = 0;
	}
	/* judo: to fall costs life; then part of each blow goes back, more with each level */
	cc_new(&s, &w, 5);
	s.hp = CC_FALLS; CHECK(cc_judo(&s) == CCY_POOR && !cc_owns(&s, CC_JUDO) && s.hp == CC_FALLS);
	s.hp++; CHECK(cc_judo(&s) == CCY_SOLD && s.hp == 1 && cc_owns(&s, CC_JUDO) && cc_judo(&s) == CCY_NEEDLESS && s.hp == 1);
	memset(s.worn, 0, sizeof s.worn); CHECK(!cc_wear(&s, CC_USED, CC_JUDO) && cc_wear(&s, 0, CC_JUDO));
	{
		static const CcBeing ox = { .hp = 200, .def = 30, .hit = 30, .die = 10 };
		int back[6], took;

		for (lv = 0; lv < 6; lv++) {
			for (i = back[lv] = took = 0; i < 4000; i++) {
				memset(&t, 0, sizeof t); s.worn[0] = lv < 5 ? CC_JUDO : 0;
				s.craft[CCP_JUDO] = (uint8_t) goal[lv % 5]; s.hp = s.hpmax = 200; s.foe_hp = 200;
				r = cc_fight(&s, &ox, &t, CCA_TRICK);
				CHECK(r.judo <= 10 && r.judo <= r.taken && (lv == 5 || !r.taken || r.judo) && s.foe_hp == 200 - r.judo);
				back[lv] += r.judo; took += r.taken;
			}
			CHECK(lv == 5 ? !back[5] : back[lv] * 5 >= took * (lv + 1) && back[lv] * 10 <= took * (2 * lv + 4));
			if (lv && lv < 5) CHECK(back[lv] > back[lv - 1]);
		}
		/* the last point of the other is won with its own blow; but who falls has lost */
		for (i = n = k = 0; i < 400; i++) {
			memset(&t, 0, sizeof t); s.worn[0] = CC_JUDO; s.craft[CCP_JUDO] = CC_EXACT; s.foe_hp = 1; s.hp = (uint8_t) (i & 1 ? 200 : 1); s.immortal = 0;
			r = cc_fight(&s, &ox, &t, CCA_TRICK);
			if (!r.taken) continue;
			CHECK(!s.foe_hp && r.end == (i & 1 ? CCR_WON : CCR_DOWN));
			if (i & 1) n++; else k++;
		}
		CHECK(n && k);
	}
	/* gluten: bread and its kind, not the hot dogs and not the beer */
	cc_new(&s, &w, 19); s.hp = 2; s.coins = 200;
	CHECK(cc_snack(&s, 0) == CCY_SOLD && !s.ate); (void) cc_beer(&s); (void) cc_pint(&s); CHECK(!s.ate);
	s.hp = 2; CHECK(cc_dumplings(&s) == CCY_SOLD && s.ate); s.ate = 0; s.mp = 1; CHECK(cc_snack(&s, 1) == CCY_SOLD && s.ate);
	s.ate = 0; s.hp = 2; s.dinners = 1; CHECK(cc_eat(&s, &s.dinners) && s.ate); s.ate = 0; s.hp = s.hpmax; CHECK(!cc_eat(&s, &s.dinners) && !s.ate);
	(void) coins;
}

static void third(const CcWorld *w, int bfd)		/* the hand's blow: no answer, no time */
{
	CcState s, was;
	CcBeing b;
	CcTurn t;
	CcBlow r;
	int i, hits = 0;

	memset(&t, 0, sizeof t);
	t.extra = 1; t.heal = 3;
	CHECK(cc_being(bfd, 0, &b));
	for (i = 0; i < 600; i++) {
		cc_new(&s, w, (uint32_t) (i * 7919 + 1));
		s.foe_hp = 50; s.immortal = 7; s.hp = 5; s.mp = 9; s.hunt_far |= 3;
		was = s;
		r = cc_fight(&s, &b, &t, i % 3);
		CHECK(r.end == CCR_ON && !r.foe_d20 && !r.taken && !r.stolen && s.hp == 5 && s.immortal == 7 && !r.ill);
		CHECK(CC_ILL(&s) >= CC_ILL(&was) && was.foe_hp - s.foe_hp == r.dealt);
		hits += r.dealt > 0;
	}
	CHECK(hits > 100);
}

static void fights(int wfd, int bfd)
{
	static const char *const act[] = { "strike", "spark", "best" };
	CcWorld w;
	CcState s;
	CcBeing b;
	CcTurn t0;
	int n, i, a, seen = 0, met = 0;

	memset(&t0, 0, sizeof t0);
	CHECK(sizeof(CcBeing) == 22);
	CHECK(cc_world(wfd, &w));
	third(&w, bfd);
	for (n = 0; cc_being(bfd, n, &b); n++) {
		seen |= b.where;
		if (b.flags & CCB_FRIEND) continue;
		printf("%-14s", b.name);
		for (a = 0; a < 3; a++) {
			int won = 0, away = 0, left = 0, rounds = 0;
			for (i = 0; i < 4000; i++) {
				CcBlow r;
				int k, end = CCR_ON;
				cc_new(&s, &w, (uint32_t) (i * 7919 + 1));
				s.foe_hp = b.hp;
				for (k = 0; k < 300 && end == CCR_ON; k++) {
					int m = a == 0 ? CCA_STRIKE : s.mp >= CC_SPARK_MP ? CCA_SPARK : CCA_STRIKE;
					if (a == 2 && (b.flags & CCB_NOFIGHT)) m = CCA_FLEE;
					r = cc_fight(&s, &b, &t0, m);
					end = r.end;
					if (r.dealt && (b.flags & CCB_NOFIGHT)) end = 99;
				}
				rounds += k;
				if (end == 99 || end == CCR_ON) CHECK(end == CCR_ON);
				won += end == CCR_WON; away += end == CCR_AWAY; left += s.hp;
			}
			printf("  %s %d%% won %d%% away %d hp left %d turns", act[a],
			       won / 40, away / 40, left / 4000, rounds / 4000);
			/* with a cool head nobody in the street is hopeless */
			if (a == 2) CHECK(won + away >= 4000 * 70 / 100);
		}
		printf("\n");
	}
	CHECK(n == CC_FALAFEL + 1);
	for (i = CC_COURIER; i <= CC_FALAFEL; i++)
		CHECK(cc_being(bfd, (unsigned) i, &b) && b.where == 1 << CC_STREET && b.flags == (CCB_FRIEND | CCB_BLIND) && CC_DRIVES(b.flags));
	CHECK(cc_being(bfd, CC_PAFNUCY, &b) && !strcmp(b.name, "Pafnucy") && !b.weight && CC_PERSON(b.flags) && b.flags & CCB_COMES);
	CHECK(cc_being(bfd, CC_WAGON, &b) && !b.weight && CC_DRIVES(b.flags) && b.flags & CCB_NOFIGHT);
	CHECK(cc_being(bfd, CC_UTOPIEC, &b) && b.where == 0x80 && b.flags == CCB_COMES);
	CHECK(cc_being(bfd, CC_LOST, &b) && b.flags == CCB_FRIEND);
	CHECK(cc_being(bfd, CC_RAT, &b) && strcmp(b.name, "rat") == 0);
	CHECK(cc_being(bfd, CC_CYBORG, &b) && strcmp(b.name, "cyborg") == 0);
	CHECK((seen & 0x3F) == 0x3F);	/* somebody lives in every kind */
	/* the shown chance is the true one */
	CHECK(cc_chance(0, 11) == 50 && cc_chance(0, 2) == 95 && cc_chance(0, 25) == 5);
	/* no magic: refused, nothing rolled */
	cc_new(&s, &w, 5); s.mp = 2; i = (int) s.seed;
	cc_being(bfd, 0, &b); s.foe_hp = b.hp;
	CHECK(cc_fight(&s, &b, &t0, CCA_SPARK).end == CCR_NOMAGIC && (int) s.seed == i);
	/* meetings */
	for (i = 0; i < 20000; i++) met += cc_meet(&s, bfd, &pl[w.home], 0) >= 0;
	CHECK(met > 5600 && met < 6800);
	CHECK(cc_meet(&s, bfd, &pl[w.home], CCG_CLEAR) == -1);
	CHECK(cc_meet(&s, bfd, &pl[w.vault], 0) == -1);
}

/* A game whose Loti is born with these two. */
static void born(CcState *s, const CcWorld *w, unsigned seed, int attack, int guard)
{
	int i;

	cc_new(s, w, seed);
	for (i = 0; i < 256; i++) {
		s->cast = (uint8_t) i;
		if (CC_ATTACK(s) == attack && CC_GUARD(s) == guard) return;
	}
	CHECK(0);
}

/* What Loti is born with: each pair can be drawn, none is much worse than the spark,
 * and each does what the text says. */
static void spells(int wfd, int bfd)
{
	static const char *const name[SP_ALL] = { "spark", "blast", "gamma", "stench", "visions", "fungus", "breaking", "inferno",
		"kitchen", "laughter", "bolt", "vanish", "falls", "pants", "music", "adhd" };
	static const int foe[3] = { 0, 2, 7 };
	CcWorld w;
	CcBeing b, dummy;
	CcTurn t;
	CcState s;
	CcBlow r;
	int a, g, i, k, n, spark[3] = { 0, 0, 0 }, drawn[SP_ALL] = { 0 };

	CHECK(cc_world(wfd, &w));
	memset(&t, 0, sizeof t);
	for (a = 0; a < SP_ATTACKS; a++) for (g = SP_BOLT; g < SP_ALL; g++) {
		born(&s, &w, 9, a, g);
		CHECK(CC_ATTACK(&s) == a && CC_GUARD(&s) == g && !CC_ILL(&s) && !CC_ON(&s));
	}
	for (i = 0; i < 16000; i++) { cc_new(&s, &w, (uint32_t) i * 7919 + 1); drawn[CC_ATTACK(&s)]++; drawn[CC_GUARD(&s)]++; }
	for (a = 0; a < SP_ALL; a++) CHECK(drawn[a] > (a < SP_BOLT ? 1200 : 2200) && drawn[a] < (a < SP_BOLT ? 2000 : 3200));
	for (a = 0; a < SP_ALL; a++) {
		printf("%-9s", name[a]);
		for (n = 0; n < 3; n++) {
			int won = 0, away = 0;

			CHECK(cc_being(bfd, (unsigned) foe[n], &b));
			for (i = 0; i < 6000; i++) {
				born(&s, &w, (unsigned) i * 7919 + 1, a < SP_BOLT ? a : SP_SPARK, a < SP_BOLT ? SP_BOLT : a);
				s.foe_hp = b.hp; cc_ready(&s);
				if (a > SP_BOLT) CHECK(cc_defend(&s) == CCY_SOLD && s.mp == 9);
				for (k = 0, r.end = CCR_ON; k < 300 && !r.end; k++) {
					if (a == SP_BOLT && s.hp < 8 && cc_defend(&s) == CCY_SOLD) { r.end = CCR_AWAY; break; }
					if (a == SP_VANISH && !CC_ON(&s) && s.hp < 14) (void) cc_defend(&s);
					r = cc_fight(&s, &b, &t, s.mp >= CC_SPARK_MP && CC_ILL(&s) < 2 ? CCA_SPARK : CCA_STRIKE);
				}
				won += r.end == CCR_WON; away += r.end == CCR_AWAY;
			}
			printf("  %s %d%% won %d%% away", b.name, won / 60, away / 60);
			if (a == SP_SPARK) spark[n] = won;
			else CHECK(won + away > spark[n] - 6000 / 10 && won < spark[n] + 6000 * 30 / 100);
			if (a > SP_BOLT) CHECK(won + away > spark[n]);
		}
		printf("\n");
	}
	/* one that hits always, for 4 points, and never falls */
	memset(&dummy, 0, sizeof dummy);
	dummy.hp = 255; dummy.def = 1; dummy.hit = 30; dummy.die = 1;
	t.armor = -3; t.fixed = 19;
	/* the spells that stay: how much and how long, and nothing after that */
	{
		static const struct { int a; int now[2]; int then[8]; } stay[] = {
			{ SP_GAMMA, { 1, 4 }, { 1, 1, 1 } }, { SP_STENCH, { 1, 1 }, { 1, 1, 1, 1, 1 } },
			{ SP_FUNGUS, { 1, 1 }, { 2, 3 } }, { SP_INFERNO, { 1, 3 }, { 2, 2 } }, { SP_SPARK, { 1, 8 }, { 0 } },
			{ SP_BLAST, { 1, 10 }, { 0 } }, { SP_LAUGHTER, { 2, 7 }, { 0 } }, { SP_KITCHEN, { 1, 12 }, { 0 } } };

		for (i = 0; i < (int) (sizeof stay / sizeof stay[0]); i++) for (n = 1; n < 200; n++) {
			born(&s, &w, (unsigned) n * 7919, stay[i].a, SP_BOLT); s.foe_hp = 255;
			t.fixed = 19; r = cc_fight(&s, &dummy, &t, CCA_SPARK);
			CHECK(s.mp == 9 && r.dealt >= stay[i].now[0] && r.dealt <= stay[i].now[1] && s.foe_hp == 255 - r.dealt);
			t.fixed = 1;			/* and he misses from now on */
			for (k = 0; k < 8; k++) { s.hp = 20; r = cc_fight(&s, &dummy, &t, CCA_STRIKE); CHECK(r.dealt == stay[i].then[k] && r.ill == r.dealt); }
			CHECK(!CC_ILL(&s));
		}
	}
	t.fixed = 19;
	/* what stays wins by itself, and never lasts more than seven turns */
	born(&s, &w, 5, SP_STENCH, SP_BOLT); s.foe_hp = 3; s.mp = 12;
	(void) cc_fight(&s, &dummy, &t, CCA_SPARK); (void) cc_fight(&s, &dummy, &t, CCA_TRICK);
	r = cc_fight(&s, &dummy, &t, CCA_TRICK); CHECK(r.end == CCR_WON && r.ill == 1 && !s.foe_hp);
	for (s.foe_hp = 255, i = 0; i < 4; i++) { s.mp = 12; s.hp = 20; (void) cc_fight(&s, &dummy, &t, CCA_SPARK); CHECK(CC_ILL(&s) == 6 || i == 0); }
	cc_ready(&s); CHECK(!CC_ILL(&s) && !CC_ON(&s));
	/* who watches the dance does nothing; who sees things does so half the time */
	born(&s, &w, 5, SP_BREAKING, SP_BOLT); s.foe_hp = 255;
	r = cc_fight(&s, &dummy, &t, CCA_SPARK); CHECK(r.dealt && !r.foe_d20 && r.why == SP_BREAKING + 1);
	for (i = n = 0; i < 2000; i++) {
		born(&s, &w, (unsigned) i * 7919 + 1, SP_VISIONS, SP_BOLT); s.foe_hp = 255;
		r = cc_fight(&s, &dummy, &t, CCA_SPARK); CHECK(CC_ILL(&s) == 3 && !r.foe_d20 == !!r.ill && (!r.ill || r.why == SP_VISIONS + 1));
		n += r.ill != 0;
	}
	CHECK(n > 900 && n < 1100);
	/* the guards: paid once, on once */
	for (g = SP_VANISH; g < SP_ALL; g++) {
		born(&s, &w, 5, SP_SPARK, g); s.foe_hp = 255; s.mp = 2;
		CHECK(cc_defend(&s) == CCY_POOR && s.mp == 2 && !CC_ON(&s)); s.mp = 7;
		CHECK(cc_defend(&s) == CCY_SOLD && s.mp == 4 && CC_ON(&s) && cc_defend(&s) == CCY_NEEDLESS && s.mp == 4);
	}
	born(&s, &w, 5, SP_SPARK, SP_VANISH); s.foe_hp = 255; (void) cc_defend(&s);
	for (i = 0; i < 3; i++) { r = cc_fight(&s, &dummy, &t, CCA_STRIKE); CHECK(r.taken == (i == 2 ? 4 : 0) && (i == 2 || r.why == SP_VANISH + 1)); }
	CHECK(cc_defend(&s) == CCY_SOLD);
	born(&s, &w, 5, SP_SPARK, SP_FALLS); s.foe_hp = 255; (void) cc_defend(&s);
	r = cc_fight(&s, &dummy, &t, CCA_STRIKE); CHECK(r.taken == 2);
	/* the pants take twenty, tear, stay torn, and are whole in the next fight */
	born(&s, &w, 5, SP_SPARK, SP_PANTS); s.foe_hp = 255; (void) cc_defend(&s); CHECK(CC_ON(&s) == 21);
	for (i = 0; i < 5; i++) { r = cc_fight(&s, &dummy, &t, CCA_STRIKE); CHECK(r.held == 4 && !r.taken && s.hp == 20); }
	r = cc_fight(&s, &dummy, &t, CCA_STRIKE); CHECK(!r.held && r.taken == 4 && CC_ON(&s) == 1 && cc_defend(&s) == CCY_NEEDLESS);
	cc_ready(&s); CHECK(cc_defend(&s) == CCY_SOLD && CC_ON(&s) == 21);
	/* music: the living listen half the time, machines a quarter */
	for (k = 0; k < 2; k++) {
		dummy.flags = k ? CCB_MACHINE : 0;
		for (i = n = 0; i < 4000; i++) {
			born(&s, &w, (unsigned) i * 7919 + 1, SP_SPARK, SP_MUSIC); s.foe_hp = 255; (void) cc_defend(&s);
			r = cc_fight(&s, &dummy, &t, CCA_STRIKE); CHECK(!r.foe_d20 == (r.why == SP_MUSIC + 1)); n += !r.foe_d20;
		}
		CHECK(k ? n > 900 && n < 1100 : n > 1850 && n < 2150);
	}
	/* two blows in one, four times of five; and away, as often.  The pebbles cost no magic */
	dummy.flags = 0; t.fixed = 0;
	for (k = 0; k < 2; k++) for (i = n = 0; i < 4000; i++) {
		born(&s, &w, (unsigned) i * 7919 + 1, SP_SPARK, SP_ADHD); s.foe_hp = 255; (void) cc_defend(&s);
		r = cc_fight(&s, &dummy, &t, k ? CCA_FLEE : CCA_SPARK);
		n += r.lost;
		if (r.lost) CHECK(!r.d20 && !r.dealt && r.end == CCR_ON && s.mp == 9);
		else if (k) CHECK(r.end == CCR_AWAY);
		else CHECK(r.d20 && r.d20b && s.mp == 6 + r.eris && r.dealt <= 24);
		if (i == 3999) CHECK(n > 700 && n < 900);
	}
	/* a strike is only a strike */
	born(&s, &w, 5, SP_SPARK, SP_ADHD); s.foe_hp = 255; (void) cc_defend(&s);
	for (i = 0; i < 300; i++) { s.hp = 20; r = cc_fight(&s, &dummy, &t, CCA_STRIKE); CHECK(!r.lost && !r.d20b); }
	/* blind flight: over some edge, never past the guard of the bridge */
	for (i = 0; i < w.places; i++) {
		CcPlace p;

		CHECK(cc_place(wfd, &w, (unsigned) i, &p));
		cc_new(&s, &w, (unsigned) i * 7919 + 1); s.place = (uint16_t) i;
		for (k = 0; k < 4 && (p.out[k] == CC_NONE || (p.look == CC_BORDER && k == CC_E)); k++) ;
		CHECK(cc_bolt(&s, &p) == (k < 4));
		if (k == 4) { CHECK(s.place == i); continue; }
		for (k = 0; k < 4 && p.out[k] != s.place; k++) ;
		CHECK(k < 4 && !(p.look == CC_BORDER && k == CC_E) && s.from == i && s.hp == (CC_BORN(&s, SP_BOLT) ? 20 : 16) && s.steps == 1);
	}
	/* a fight on the street hands back the bytes of who runs */
	cc_new(&s, &w, 9); s.hunt = 0; s.hunt_at = 21; s.hunt_far = 0xF8 | 5;
	CHECK(!CC_HUNTS(&s)); s.hunt = 1; cc_hunt_at(&s, 20, 17); CHECK(CC_HUNT_X(&s) == 20 && CC_HUNT_Y(&s) == 17 && s.hunt_far >> 3 == 0x1F);
}

/* Practice: a casting that worked is one use, each level takes three times the uses of
 * the one before, and what a spell does grows with it. */
static void practice(int wfd, int bfd)
{
	static const int goal[2][CC_TOP] = { { 4, 12, 36, 220 }, { 8, 24, 72, 220 } };
	CcWorld w;
	CcBeing b, dummy;
	CcTurn t;
	CcState s;
	CcBlow r;
	int a, g, i, k, n, level, sum[CC_TOP + 1];

	CHECK(cc_world(wfd, &w) && cc_being(bfd, 0, &b));
	for (n = 0; n < 2; n++) for (i = 0; i < 256; i++) {
		born(&s, &w, 3, n ? SP_BLAST : SP_SPARK, SP_PANTS); s.uses[SP_SPARK] = (uint8_t) i;
		for (k = 0; k < CC_TOP && i >= goal[n][k]; k++) ;
		CHECK(cc_level(&s, SP_SPARK) == k && cc_goal(&s, SP_SPARK) == (k == CC_TOP - 1 ? CC_PERFECT : k < CC_TOP ? goal[n][k] : 0));
		CHECK(cc_uses(&s, SP_SPARK) == (i <= CC_EXACT ? i : CC_EXACT + CC_COARSE * (i - CC_EXACT)));
	}
	memset(&dummy, 0, sizeof dummy);
	dummy.hp = 255; dummy.def = 1; dummy.hit = 30; dummy.die = 1;
	memset(&t, 0, sizeof t); t.armor = -3;
	/* perfection takes a thousand uses, more or less */
	for (sum[0] = 0, i = 1; i <= 200; i++) {
		born(&s, &w, (unsigned) i * 7919, SP_SPARK, SP_BOLT); t.fixed = 19;
		for (n = 0; cc_level(&s, SP_SPARK) < CC_TOP && n < 5000; n++) { s.foe_hp = 255; s.hp = 20; s.mp = 9; (void) cc_fight(&s, &dummy, &t, CCA_SPARK); }
		CHECK(n > 600 && n < 1600);
		sum[0] += n;
	}
	CHECK(sum[0] / 200 > 960 && sum[0] / 200 < 1050);
	/* an attack: only the throws that land count, once however long it stays, and no strike */
	for (a = 0; a < SP_ATTACKS; a++) {
		born(&s, &w, 5, a, SP_BOLT); s.foe_hp = 255;
		t.fixed = 1; (void) cc_fight(&s, &dummy, &t, CCA_SPARK); CHECK(!s.uses[a]);
		t.fixed = 19; r = cc_fight(&s, &dummy, &t, CCA_SPARK); CHECK(s.uses[a] == 1);
		for (i = 0; i < 6; i++) { s.hp = 20; (void) cc_fight(&s, &dummy, &t, CCA_STRIKE); }
		CHECK(s.uses[a] == 1);
		s.mp = 0; CHECK(cc_fight(&s, &dummy, &t, CCA_SPARK).end == CCR_NOMAGIC && s.uses[a] == 1);
		s.mp = 9; t.denied = 1; (void) cc_fight(&s, &dummy, &t, CCA_SPARK); t.denied = 0; CHECK(s.uses[a] == 1);
		s.uses[a] = 255; s.hp = 20; (void) cc_fight(&s, &dummy, &t, CCA_SPARK); CHECK(s.uses[a] == 255);
		/* and a point more with each level, and with the last ten times what the first does */
		for (level = 0; level <= CC_TOP; level++) for (sum[level] = 0, i = 1; i <= 3000; i++) {
			born(&s, &w, (unsigned) i * 7919, a, SP_BOLT); s.foe_hp = 255; s.uses[a] = level ? (uint8_t) goal[0][level - 1] : 0;
			sum[level] += cc_fight(&s, &dummy, &t, CCA_SPARK).dealt;
		}
		for (level = 1; level < CC_TOP; level++) CHECK(sum[level] == sum[0] + 3000 * level);
		CHECK(sum[CC_TOP] >= 95 * sum[0] / 10 && sum[CC_TOP] <= 105 * sum[0] / 10 && sum[CC_TOP] > sum[CC_TOP - 1]);
	}
	/* a guard: once in a casting, and only when it was of use */
	for (g = SP_VANISH; g < SP_ALL; g++) {
		int act = g == SP_ADHD ? CCA_SPARK : CCA_STRIKE;

		born(&s, &w, 5, SP_SPARK, g); s.foe_hp = 255; (void) cc_defend(&s); CHECK(!s.uses[g]);
		dummy.hit = -40; t.stun = 1; r = cc_fight(&s, &dummy, &t, CCA_TRICK); CHECK(!s.uses[g]);
		t.stun = 0; dummy.hit = 30;
		for (n = i = 0; i < 60; i++) {
			s.hp = 20; s.mp = 9; s.foe_hp = 255; k = s.uses[g];
			if (g == SP_VANISH && !CC_ON(&s)) { CHECK(cc_defend(&s) == CCY_SOLD); n++; }
			(void) cc_fight(&s, &dummy, &t, act);
			CHECK(s.uses[g] == k || (k + 1 == s.uses[g] && s.hunt_at & CC_HELPED));
			if (g != SP_VANISH) CHECK(s.uses[g] <= 1);
		}
		CHECK(g == SP_VANISH ? s.uses[g] >= n && n > 9 : s.uses[g] == 1);
		cc_ready(&s); (void) cc_defend(&s); CHECK(CC_ON(&s) && !(s.hunt_at & CC_HELPED));
	}
	born(&s, &w, 5, SP_SPARK, SP_ADHD); (void) cc_defend(&s); s.foe_hp = 255;
	for (i = 0; i < 99 && (r = cc_fight(&s, &dummy, &t, CCA_FLEE)).end != CCR_AWAY; i++) s.hp = 20;
	CHECK(r.end == CCR_AWAY && s.uses[SP_ADHD] == 1);
	{	/* blind flight, and the wind */
		CcPlace p;

		CHECK(cc_place(wfd, &w, 1034, &p));
		for (level = 0; level <= CC_TOP; level++) {
			born(&s, &w, 5, SP_SPARK, SP_BOLT); s.place = 1034; s.hp = 13; n = s.uses[SP_BOLT] = level ? (uint8_t) goal[0][level - 1] : 0;
			CHECK(cc_bolt(&s, &p) && (s.uses[SP_BOLT] == n + 1 || (n > CC_EXACT && s.uses[SP_BOLT] == n)) && s.hp == (13 + 2 * level > 20 ? 20 : 13 + 2 * level));
		}
	}
	/* what the others take off, or hold, or last, with each level */
	dummy.die = 6; t.armor = 0; t.fixed = 1;
	for (g = SP_VANISH; g < SP_ALL; g++) {
		if (g == SP_ADHD) t.fixed = 0;
		for (level = 0; level <= CC_TOP; level++) {
			for (sum[level] = 0, i = 1; i <= 8000; i++) {
				born(&s, &w, (unsigned) i * 7919, SP_SPARK, g); s.foe_hp = 255; s.uses[g] = level ? (uint8_t) goal[0][level - 1] : 0;
				(void) cc_defend(&s);
				if (g == SP_PANTS) CHECK(CC_ON(&s) == 21 + 5 * level);
				if (g == SP_VANISH) { sum[level] += CC_ON(&s); continue; }
				r = cc_fight(&s, &dummy, &t, g == SP_ADHD ? CCA_SPARK : CCA_STRIKE);
				sum[level] += g == SP_FALLS ? r.taken : g == SP_MUSIC ? !r.foe_d20 : g == SP_ADHD ? r.lost : 0;
			}
			printf("%d %d  ", g, sum[level]);
			if (g == SP_PANTS || !level) continue;
			CHECK(g == SP_VANISH || g == SP_MUSIC ? sum[level] > sum[level - 1] : sum[level] < sum[level - 1]);
		}
		printf("\n");
	}
	/* the thickest pants still fit into their byte */
	born(&s, &w, 5, SP_SPARK, SP_PANTS); s.hpmax = 80; s.uses[SP_PANTS] = 255; (void) cc_defend(&s); CHECK(CC_ON(&s) == 101 && !(s.hunt_at & CC_HELPED));
	s.hpmax = 250; cc_ready(&s); (void) cc_defend(&s); CHECK(CC_ON(&s) == 127);
	/* fists: what lands counts, and the next ones land a little more often, as shown */
	memset(&dummy, 0, sizeof dummy); memset(&t, 0, sizeof t); dummy.hp = 255; dummy.def = 13; dummy.die = 1; t.armor = 9;
	born(&s, &w, 5, SP_SPARK, SP_ADHD); s.foe_hp = 255;
	t.fixed = 2; (void) cc_fight(&s, &dummy, &t, CCA_STRIKE); CHECK(!s.hits);
	t.fixed = 19; (void) cc_fight(&s, &dummy, &t, CCA_SPARK); (void) cc_fight(&s, &dummy, &t, CCA_TRICK); CHECK(!s.hits);
	t.denied = 1; (void) cc_fight(&s, &dummy, &t, CCA_STRIKE); t.denied = 0; CHECK(!s.hits);
	(void) cc_fight(&s, &dummy, &t, CCA_STRIKE); CHECK(s.hits == 1);
	s.hits = 0xFFFF; (void) cc_fight(&s, &dummy, &t, CCA_STRIKE); CHECK(s.hits == 0xFFFF && cc_fists(&s) == CC_SURE);
	t.fixed = 0;
	for (k = 0, level = 0; level <= CC_SURE; level++) {
		int low = level ? 8 << (level - 1) : 0;

		s.hits = (uint16_t) low; CHECK(cc_fists(&s) == level);
		if (level) { s.hits--; CHECK(cc_fists(&s) == level - 1); s.hits++; }
		CHECK(cc_odds(&s, &dummy, &t, CCA_STRIKE) == 50 + level && cc_odds(&s, &dummy, &t, CCA_SPARK) == 60);
		for (n = i = 0; i < 100000; i++) {
			s.foe_hp = 255; s.hits = (uint16_t) low;
			r = cc_fight(&s, &dummy, &t, CCA_STRIKE); n += r.dealt != 0;
			CHECK((r.dealt != 0) == (s.hits == low + 1) && (r.dealt != 0) == (r.d20 == 20 || (r.d20 != 1 && r.d20 >= r.need)));
		}
		CHECK(n > (50 + level) * 1000 - 500 && n < (50 + level) * 1000 + 500);
	}
	dummy.def = 1; CHECK(cc_odds(&s, &dummy, &t, CCA_STRIKE) == 95);
	/* legs: two points at 50 steps, and whenever they have doubled; an old game at once */
	cc_new(&s, &w, 9);
	for (n = 0, s.steps = 1; s.steps <= 7000; s.steps++) {
		k = s.steps >= 50 && s.steps % 25 == 0 && !(s.steps / 25 & (s.steps / 25 - 1)) ? 2 : 0;
		CHECK(cc_legs(&s) == k && s.hpmax == 20 + (n += k) && s.hp == s.hpmax && !cc_legs(&s));
	}
	CHECK(n == 16 && s.legs == 8);
	cc_new(&s, &w, 9); s.steps = 2254; s.hp = 3; CHECK(cc_legs(&s) == 12 && s.hpmax == 32 && s.hp == 15 && !cc_legs(&s));
	s.steps = 0xFFFFFFFFUL; s.hpmax = 245; CHECK(cc_legs(&s) == 4 && s.hpmax == 249 && !cc_legs(&s));
	/* a real fight, at each level: practice shows */
	for (a = 0; a < SP_ALL; a++) {
		printf("%2d ", a);
		for (level = 0; level <= CC_TOP; level += 2) {
			for (sum[level] = 0, i = 1; i <= 4000; i++) {
				born(&s, &w, (unsigned) i * 7919, a < SP_BOLT ? a : SP_SPARK, a < SP_BOLT ? SP_BOLT : a);
				s.uses[a] = level ? (uint8_t) goal[0][level - 1] : 0; s.foe_hp = b.hp; cc_ready(&s);
				if (a > SP_BOLT) (void) cc_defend(&s);
				t.fixed = 0;
				for (r.end = CCR_ON, k = 0; k < 300 && !r.end; k++) {
					if (a == SP_VANISH && !CC_ON(&s) && s.hp < 14) (void) cc_defend(&s);
					r = cc_fight(&s, &b, &t, s.mp >= CC_SPARK_MP && CC_ILL(&s) < 2 ? CCA_SPARK : CCA_STRIKE);
				}
				sum[level] += r.end == CCR_WON;
			}
			printf(" %d%%", sum[level] / 40);
			if (level && a != SP_BOLT) CHECK(sum[level] >= sum[level - 2]);
		}
		printf("\n");
	}
}

/* What a flask teaches: each spell once, never one he knows; and a learnt one is
 * always weaker than the same spell when he is born with it. */
static void learning(int wfd)
{
	CcWorld w;
	CcBeing dummy;
	CcTurn t;
	CcState s;
	CcBlow r;
	int a, i, k, n, born_, level, seen[SP_ALL] = { 0 };
	long sum[2][CC_TOP + 1];

	CHECK(cc_world(wfd, &w));
	for (i = 0; i < 2000; i++) {
		cc_new(&s, &w, (uint32_t) i * 7919 + 1);
		CHECK(!s.flasks && !s.learnt && cc_learn(&s) == -1 && !s.learnt);
		for (n = 0; n < SP_ALL - 2; n++) {
			uint16_t was = s.learnt;

			s.flasks = 1; k = cc_learn(&s);
			CHECK(k >= 0 && k < SP_ALL && !CC_BORN(&s, k) && !(was >> k & 1) && s.learnt == (was | 1U << k) && !s.flasks);
			CHECK(CC_ATTACK(&s) == CC_BORN_A(&s) && CC_GUARD(&s) == CC_BORN_G(&s));
			if (n == 0) seen[k]++;
		}
		s.flasks = 2; s.mp = 1; CHECK(cc_learn(&s) == SP_ALL && s.mp == s.mpmax && s.flasks == 1);
	}
	for (k = 0; k < SP_ALL; k++) CHECK(seen[k] > 60);
	/* only what he knows can be chosen, one of each sort, and the inborn ones come back */
	born(&s, &w, 5, SP_SPARK, SP_BOLT); s.learnt = 1U << SP_STENCH | 1U << SP_MUSIC;
	for (k = 0; k < SP_ALL; k++) {
		cc_choose(&s, k);
		CHECK(CC_ATTACK(&s) == (k >= SP_STENCH ? SP_STENCH : SP_SPARK) && CC_GUARD(&s) == (k >= SP_MUSIC ? SP_MUSIC : SP_BOLT));
	}
	cc_choose(&s, SP_SPARK); cc_choose(&s, SP_BOLT); CHECK(!s.attack && !s.guard);
	/* how good: what it takes, or saves, in eight turns */
	memset(&dummy, 0, sizeof dummy); dummy.hp = 255; dummy.def = 1; dummy.hit = 30; dummy.die = 6;
	for (a = 0; a < SP_ALL; a++) {
		int other = a < SP_BOLT ? a != SP_SPARK ? SP_SPARK : SP_BLAST : a != SP_BOLT ? SP_BOLT : SP_FALLS;

		printf("%2d ", a);
		for (born_ = 0; born_ < 2; born_++) for (level = 0; level <= CC_TOP; level++) {
			sum[born_][level] = 0;
			for (i = 1; i <= 3000; i++) {
				born(&s, &w, (unsigned) i * 7919, a < SP_BOLT ? born_ ? a : other : SP_SPARK, a < SP_BOLT ? SP_BOLT : born_ ? a : other);
				if (!born_) { s.learnt = (uint16_t) (1U << a); cc_choose(&s, a); }
				CHECK((a < SP_BOLT ? CC_ATTACK(&s) : CC_GUARD(&s)) == a && CC_BORN(&s, a) == born_);
				s.uses[a] = 0; while (cc_level(&s, a) < level) s.uses[a]++;
				s.foe_hp = 255; s.hp = s.hpmax = 200; memset(&t, 0, sizeof t);
				if (a == SP_BOLT) {
					CcPlace p;

					if (i == 1) CHECK(cc_place(wfd, &w, 1034, &p));
					s.place = 1034; s.hp = 100;
					if (i < 9) { CHECK(cc_place(wfd, &w, 1034, &p) && cc_bolt(&s, &p)); sum[born_][level] += s.hp; }
					continue;
				}
				if (a > SP_BOLT) { s.hpmax = 20; CHECK(cc_defend(&s) == CCY_SOLD); s.hpmax = 200; }
				else { t.fixed = 19; r = cc_fight(&s, &dummy, &t, CCA_SPARK); CHECK(r.dealt || a == SP_VISIONS); }
				t.fixed = a == SP_ADHD ? 0 : 1;
				for (k = 0; k < 8; k++) { s.mp = 9; (void) cc_fight(&s, &dummy, &t, a == SP_ADHD ? CCA_SPARK : CCA_STRIKE); if (a < SP_BOLT) s.hp = 200; }
				sum[born_][level] += a < SP_BOLT || a == SP_ADHD ? 255 - s.foe_hp : s.hp;
			}
		}
		for (born_ = 0; born_ < 2; born_++) for (level = 0; level <= CC_TOP; level++) {
			printf(" %ld", sum[born_][level]);
			if (level) CHECK(sum[born_][level] >= sum[born_][level - 1]);
			if (!born_) CHECK(sum[0][level] < sum[1][level]);
		}
		printf("\n");
	}
}

/* The ARM code cannot run here: the same source built for the host stands in,
 * found by the number of the piece that was loaded. */
extern int (*const native[])(PieceEnv *);
extern const int natives;
#define GREY 144	/* the grey examiner: the traders and their neighbours are counted back from him */
int piece_run(const Piece *g, PieceEnv *e) { return native[g->n](e); }

static int here(const PieceFiles *f, PieceEnv *e, int place, int event, int being)
{
	static uint32_t room[PIECE_MOST / 4];
	static Piece g = { { 0, 0, 0, 0, 0, 0, "" }, (uint8_t *) room, sizeof room, 0 };

	e->event = (uint8_t) event; e->being = (uint8_t) being;
	e->what = e->say = 0;
	return piece_place(f, &g, e, (unsigned) place);
}

/* Bat Barbara, as the counter of the Bat Pit calls her. */
static void pub(const PieceFiles *f, PieceEnv *e, int place)
{
	e->thing = PT_PUB;
	here(f, e, place, PE_THING, 0);
	e->thing = 0;
}

static void pieces(int wfd, int bfd, int real, int pins)
{
	uint8_t own[2];
	enum { SLEEPY = 65, PROUD, PLAYFUL, HUNTER, TRAM = 81, VENT, CAMERA, VENDING,
		GUST, RADIO, SIREN, KLOBUK = SIREN + 2, GIEWONT,
		SKARBNIK, TWARDOWSKI, LUCE, BOTTLE, BATJOHN, BARBARA,
		KNIGHT, DANCE, FOX, ANATOL, BREAD = ANATOL + 3,
		BISON, HILARY, MATTI, VALUTOR, SEBASTIAN, STOP = SEBASTIAN + 3, BROKEN, JANUSZ, HIPSTER, PART, FRANCIS = PART + 3, DANDELION, ZBYSZEK = DANDELION + 3, GRATE,
		TOLEK = GRATE + 5, STEELMAN, MOLE, SPADE = MOLE + 3, ROMEK, TRADER, ANGEL, MUSEUM, REVIEW, KORY, THESIS = KORY + 4, ALIEN,
		UBU, FLORA, BALDY, BONEH, BARTOSH, LETTUCE, ADMIRAL, RINGER, BALWAN = RINGER + 4,
		SINDBAD, SHIP, ERNEST, TRAINBOT, MOOSE, JOHNNY, ANDREW, IREK, LOCAL, SECRET, CULTURE, ZOGG, SAUCER, FARE, TICKETS, BEAMER,
		XMAS, UMBRELLAS, LITMUS, TRAPIST, GEORGE, PICK, DANCER, BEGS, KREDA, NIKE, PARL, PIGEON, PRES, ASKING, BOGNA, KUBA, BRONKA, TADEK,
		COP, PEND, EDEK, ASTRO, QUINT, WANDA, QUIZ, RPT, TEST, VOICE, OLA, BORYS, STAS, LENA, PAWEL, KRYSIA, HENIEK, BEAR,
		WAYO, WAYM = WAYO + 3, SLIP = WAYM + 4, WAYE, WAYW = WAYE + 5, SLAB = WAYW + 2, PAF, BAL, OPEN, PRESS = OPEN + 2, WIESIA, ZENEK, MARIAN, BOZENA, IGNACY, PLUMB, CHOMP, GOAT, AGENT, GERALD, ZENON, HOLE, MIETEK, WOODCHUCK, SPHINX,
	JUDGE, LAWY, JAIL, LIBG, THIEF, WRIT, BONG, BEEK, QGK, LABEL, GAZE, HOOK, DOC, CHEM, BAKER, SOUL, NURSE, ROBOT, PLANK, CLOCK, SHADOW, LOAN, AUCT, DET, LAST, NEIGH, POSTBOX, HUSH, RADEK, HAUNT, BOOTH, STALL, DINNERS, RAMEN, CHERRY, KEBAB, RYSZARD,
	TUNER, TERESA, BOGUMIL, RELEVE, NEARLY, CATLADY, GLASSMAN, STUDY, TEACHER, LOCKED = TEACHER + 6 };
	CcWorld w;
	CcState s, was;
	CcBeing b;
	CcTurn t;
	Piece g;
	PieceEnv e;
	PieceFiles f;
	Pin pin[PINS];
	int i, k, n, made = 0, pinned = 0, won[2] = { 0, 0 };
	uint32_t room[PIECE_MOST / 4 + 1];
	static uint8_t masks[512], all[90000];
	long size;

	CHECK(sizeof(PieceHead) == 32 && sizeof pin == 8 && natives < 512);
	/* the shipped registry: every record whole, unused numbers refused */
	g.code = (uint8_t *) room; g.room = PIECE_MOST; g.n = 0;
	for (n = 1; n <= natives; n++) {
		k = piece_load(real, n, &g);
		CHECK(k == (native[n] != 0));
		if (!k) continue;
		made++;
		masks[n] = g.h.events;
	}
	CHECK(!piece_load(real, 0, &g) && !piece_load(real, natives + 1, &g));
	/* the shipped pins: only pieces that exist, with their own masks */
	cc_world(wfd, &w);
	CHECK(lseek(pins, 0, SEEK_END) == (long) w.places * (long) sizeof pin);
	for (i = 0; i < w.places; i++) {
		CHECK(pread(pins, pin, sizeof pin, (long) i * (long) sizeof pin) == sizeof pin);
		for (k = 0; k < PINS; k++) if (PIN_PIECE(pin[k])) {
			pinned++;
			CHECK(PIN_PIECE(pin[k]) > CC_BAG && masks[PIN_PIECE(pin[k])] &&
			      masks[PIN_PIECE(pin[k])] == (pin[k].events & 0x7F));
		}
	}
	printf("registry: %d pieces, %d pinned\n", made, pinned);

	/* places of our own, one piece each: place n has piece CC_BAG + n */
	f.reg = real; f.pins = temp(); f.own = temp();
	for (n = 0; n <= natives - CC_BAG; n++) {
		memset(pin, 0, sizeof pin);
		if (n && masks[CC_BAG + n]) {
			pin[2].piece = (uint8_t) (CC_BAG + n); pin[2].events = (uint8_t) (masks[CC_BAG + n] | (CC_BAG + n) >> 8 << 7);
		}
		CHECK(write(f.pins, pin, sizeof pin) == sizeof pin);
	}
#define AT(p) ((p) - CC_BAG)
	cc_new(&s, &w, 9);
	memset(&e, 0, sizeof e); memset(&t, 0, sizeof t);
	e.s = &s; e.t = &t; e.roll = cc_roll;
	/* nothing pinned, not listening, or past the end: nothing runs */
	CHECK(!here(&f, &e, 0, PE_ENTER, 0) && !here(&f, &e, AT(TRAM), PE_MEET, 0));
	CHECK(!here(&f, &e, 5000, PE_ENTER, 0) && lseek(f.own, 0, SEEK_END) == 0);

	/* cats.  A temper is no business of a squirrel */
	was = s;
	for (n = SLEEPY; n <= HUNTER; n++) {
		here(&f, &e, AT(n), PE_MEET, 0);
		CHECK(e.what == 0 && e.say == 0 && memcmp(&s, &was, sizeof s) == 0);
	}
	/* the proud one fights until it is beaten, then nods for good */
	CHECK(!piece_calm(&f, AT(PROUD)));
	CHECK(here(&f, &e, AT(PROUD), PE_MEET, CCB_TEMPER) == 1 && e.what == PW_FIGHT);
	e.arg = CCR_AWAY; here(&f, &e, AT(PROUD), PE_AFTER, CCB_TEMPER);
	e.arg = 0; here(&f, &e, AT(PROUD), PE_MEET, CCB_TEMPER); CHECK(e.what == PW_FIGHT);
	e.arg = CCR_WON; here(&f, &e, AT(PROUD), PE_AFTER, CCB_TEMPER);
	e.arg = 0; here(&f, &e, AT(PROUD), PE_MEET, CCB_TEMPER);
	CHECK(e.what == PW_PASS && (e.say == SAY_CAT_NODS || (e.say >= SAY_CAT_TIP1 && e.say <= SAY_CAT_TIP8)));
	/* it sits still now, as the sleepy one and the playful one do; who came
	 * running from another street fights, whatever is pinned here */
	CHECK((int) SLEEPY == (int) PIECE_SLEEPY && (int) HUNTER == (int) PIECE_HUNTER);
	CHECK(piece_calm(&f, AT(SLEEPY)) && piece_calm(&f, AT(PROUD)) && piece_calm(&f, AT(PLAYFUL)));
	CHECK(!piece_calm(&f, AT(HUNTER)) && !piece_calm(&f, AT(TRAM)) && !piece_calm(&f, 5000));
	was = s;
	for (n = SLEEPY; n <= HUNTER; n++) {
		e.arg = 1; here(&f, &e, AT(n), PE_MEET, CCB_TEMPER); CHECK(e.what == PW_FIGHT);
	}
	CHECK(memcmp(&s, &was, sizeof s) == 0);
	/* walked into, they give advice every other time, all eight of it */
	e.arg = 0;
	for (i = k = 0; i < 400; i++) {
		here(&f, &e, AT(i & 1 ? PROUD : SLEEPY), PE_MEET, CCB_TEMPER);
		if (e.what == PW_FIGHT) { CHECK(!(i & 1) && e.say == SAY_CAT_WOKEN); continue; }
		CHECK(e.what == PW_PASS && ((e.say >= SAY_CAT_TIP1 && e.say <= SAY_CAT_TIP8) ||
			e.say == (i & 1 ? SAY_CAT_NODS : SAY_CAT_SLEEPS)));
		if (e.say >= SAY_CAT_TIP1) k |= 1 << (e.say - SAY_CAT_TIP1);
	}
	CHECK(k == 0xFF && SAY_CAT_TIP8 - SAY_CAT_TIP1 == 7);
	/* the old hunter remembers each fight, up to three */
	for (i = 0; i < 5; i++) {
		memset(&t, 0, sizeof t);
		here(&f, &e, AT(HUNTER), PE_TURN, CCB_TEMPER);
		CHECK(t.armor == -(i < 3 ? i : 3));
		here(&f, &e, AT(HUNTER), PE_AFTER, CCB_TEMPER);
	}
	for (i = k = 0; i < 4000; i++) {
		here(&f, &e, AT(SLEEPY), PE_MEET, CCB_TEMPER);
		k += e.what == PW_FIGHT;
	}
	CHECK(k > 850 && k < 1150);
	s.hp = 5;
	for (i = 0; i < 3; i++) here(&f, &e, AT(PLAYFUL), PE_MEET, CCB_TEMPER);
	CHECK(s.hp == 11 && s.mp == 6 && e.say == SAY_CAT_FRIEND);

	/* places */
	s.hp = 1; s.mp = 0; s.steps = 65530;
	here(&f, &e, AT(VENT), PE_ENTER, 0); CHECK(s.hp == 6 && e.say == SAY_VENT);
	s.steps += 39; here(&f, &e, AT(VENT), PE_ENTER, 0); CHECK(s.hp == 6 && !e.say);
	s.steps += 1; here(&f, &e, AT(VENT), PE_ENTER, 0); CHECK(s.hp == 11);
	here(&f, &e, AT(VENDING), PE_ENTER, 0); CHECK(s.mp == 6);
	s.steps += 5000; here(&f, &e, AT(VENDING), PE_ENTER, 0); CHECK(s.mp == 6);
	here(&f, &e, AT(CAMERA), PE_ENTER, 0); CHECK(s.mp == 5 && e.say == SAY_CAMERA);
	s.favour = CCF_UNSEEN;
	here(&f, &e, AT(CAMERA), PE_ENTER, 0); CHECK(s.mp == 5);
	/* neither trams nor wind can end the walk */
	for (i = k = 0; i < 4000; i++) {
		here(&f, &e, AT(TRAM), PE_ENTER, 0); k += e.say == SAY_TRAM;
		here(&f, &e, AT(GUST), PE_ENTER, 0); CHECK(!e.say == !(e.what & PW_FALL));
	}
	CHECK(s.hp > 0 && s.hp <= 3 && k > 480 && k < 720);
	for (i = k = 0; i < 20; i++) {
		here(&f, &e, AT(RADIO), PE_ENTER, 0);
		if (e.say) k |= 1 << (e.say - SAY_RADIO);
	}
	CHECK(k == (1 << SAY_RADIOS) - 1);

	/* the sirens: both are on the map, each with only her own piece */
	for (i = n = 0; i < w.places; i++) if (pl[i].poi >= CC_SIREN) {
		CHECK(pread(pins, pin, sizeof pin, (long) i * (long) sizeof pin) == sizeof pin);
		CHECK(PIN_PIECE(pin[0]) == (pl[i].poi == CC_LOCKED ? LOCKED : pl[i].poi >= CC_TEACHER ? TEACHER + pl[i].poi - CC_TEACHER : pl[i].poi >= CC_TUNER ? TUNER + pl[i].poi - CC_TUNER : pl[i].poi == CC_RYSZARD ? RYSZARD : pl[i].poi == CC_KEBAB ? KEBAB : pl[i].poi == CC_CHERRY ? CHERRY : pl[i].poi == CC_RAMEN ? RAMEN : pl[i].poi == CC_DINNERS ? DINNERS : pl[i].poi == CC_STALL ? STALL : pl[i].poi == CC_BOOTH ? BOOTH : pl[i].poi == CC_HAUNT ? HAUNT : pl[i].poi == CC_RADEK ? RADEK : pl[i].poi == CC_HUSH ? HUSH : pl[i].poi == CC_POSTBOX ? POSTBOX : pl[i].poi >= CC_BAL ? BAL + pl[i].poi - CC_BAL : pl[i].poi >= CC_PAF ? PAF : pl[i].poi >= CC_SLAB ? SLAB : pl[i].poi < CC_FURMAN ? SIREN + pl[i].poi - CC_SIREN :
				pl[i].poi == CC_ANGEL ? ANGEL : pl[i].poi > CC_PIGEON ? PIGEON + pl[i].poi - CC_PIGEON2 : pl[i].poi >= CC_CULTURE ? CULTURE + pl[i].poi - CC_CULTURE : pl[i].poi == CC_SECRET ? SECRET : pl[i].poi >= CC_LOCAL ? LOCAL : pl[i].poi >= CC_KORY ? KORY + pl[i].poi - CC_KORY :
				pl[i].poi == CC_MUSEUM ? MUSEUM : TRADER) &&
				pin[1].piece == (pl[i].poi == CC_FURMAN ? REVIEW : 0));
		if (pl[i].poi < CC_LOCAL) n += pl[i].poi - CC_SIREN + 1;
		else CHECK(i >= CC_WILANOW || i == CC_DEPOT || pl[i].poi >= CC_CULTURE);
	}
	CHECK(n == 28 + 5 * 8 + 9 + 10 + 11 + 12 + 13 + 14 + 15 + 16 + 5 * 17 + 18 + 19 + 20 + 21 + 22 + 23 + 24 + 25 + 26 + 27 +
		28 + 29 + 30 + 31 +
		32 + 33 + 34 + 35 + 36 + 37 + 38 + 39 + 40 + 41 + 42 + 43 +
		44 + 45 + 46 + 47 + 48 +
		49 + 50 + 51 + 52 + 53 + 54 + 55 + 56 + 57 + 58 + 59 + 60 + 61 + 62 + 63 + 64 +
		65 + 66 + 67 + 68 + 69 + 70 +
		71 + 72 + 73 + 74 + 75 + 76 +
		77 + 78 + 79 + 80 + 81 + 82 + 83 + 84);
				/* each guest and siren once, five bottles, five loaves */
	/* the second one is kind: a kiss of venom, a cure, and no end */
	cc_new(&s, &w, 9); s.fate = 1;
	here(&f, &e, AT(SIREN), PE_THING, 0); CHECK(s.venom == 1 && e.say == SAY_SIREN_BITES);
	here(&f, &e, AT(SIREN + 1), PE_THING, 0);
	CHECK(s.venom == 0 && s.immortal == CC_IMMORTAL && e.say == SAY_SIREN_GIVES);
	here(&f, &e, AT(SIREN), PE_THING, 0); CHECK(!s.venom && e.say == SAY_SIREN_AGAIN);
	s.venom = 1; here(&f, &e, AT(SIREN + 1), PE_THING, 0);
	CHECK(!s.venom && e.say == SAY_SIREN_HEALS);
	/* the Klobuk: warmed for 3 magic, then it brings things in its own time */
	cc_new(&s, &w, 9); s.mp = 2;
	here(&f, &e, AT(KLOBUK), PE_THING, 0); CHECK(s.mp == 2 && e.say == SAY_KLOBUK_COLD);
	s.mp = 5; here(&f, &e, AT(KLOBUK), PE_THING, 0); CHECK(s.mp == 2 && e.say == SAY_KLOBUK_WET);
	here(&f, &e, AT(KLOBUK), PE_THING, 0); CHECK(s.mp == 2 && e.say == SAY_KLOBUK_BUSY);
	for (i = 0; i < 11; i++) {
		s.steps += 23; s.hp = 3; s.mp = 0;
		e.what = 0;
		here(&f, &e, AT(KLOBUK), PE_THING, 0);
		CHECK(s.mp == s.mpmax && s.hp == 8 && !(e.what & PW_GIFT) == (i % 5 != 0));
	}
	/* the guests: advice in a circle, bread now and then, a mirror */
	cc_new(&s, &w, 9);
	for (i = 0; i < 300; i++) {
		was = s;
		here(&f, &e, AT(GIEWONT), PE_THING, 0);
		CHECK(e.say == (i ? SAY_ADVICE + (i - 1) % SAY_ADVICES : SAY_GIEWONT));
		CHECK(!memcmp(&was, &s, sizeof s));	/* only words */
	}
	s.hp = 3; here(&f, &e, AT(SKARBNIK), PE_THING, 0); CHECK(s.hp == s.hpmax);
	s.hp = 3; here(&f, &e, AT(SKARBNIK), PE_THING, 0); CHECK(s.hp == 3 && e.say == SAY_SKARBNIK_DARK);
	s.steps += 23; here(&f, &e, AT(SKARBNIK), PE_THING, 0); CHECK(s.hp == s.hpmax);
	for (i = 1; i <= s.hpmax; i++) for (n = 0; n <= s.mpmax; n++) {
		s.hp = (uint8_t) i; s.mp = (uint8_t) n;
		here(&f, &e, AT(TWARDOWSKI), PE_THING, 0);
		CHECK(s.hp >= 1 && s.hp <= s.hpmax && s.mp <= s.mpmax);
		if (i == s.hpmax && n == 0) CHECK(s.hp == 1 && s.mp == s.mpmax);
	}
	/* Luce Brie: wine buys a favour and three lessons, five wins apart; no wine is a risk */
	cc_new(&s, &w, 9);
	for (i = n = 0; i < 40; i++, s.wins++) {
		e.arg = 0; wine(&s, 2); s.known = 0;
		here(&f, &e, AT(LUCE), PE_THING, 0);
		CHECK(s.pack[CCI_WINE] == 1 && s.known == CCK_ALLY && !(e.what & PW_FIGHT));
		if (e.what & PW_GIFT) { CHECK(i == 5 * n && e.arg == 10); n++; }
	}
	CHECK(n == 3 && e.say == SAY_LUCE_DRINKS);
	wine(&s, 0); s.known = 0;
	for (i = n = 0; i < 400; i++) {
		here(&f, &e, AT(LUCE), PE_THING, 0);
		if (e.what & PW_FIGHT) { CHECK(e.being == CC_LUCE); n++; }
	}
	CHECK(n > 150 && n < 250 && !s.known);
	CHECK(cc_being(bfd, CC_LUCE, &b) && !strcmp(b.name, "Luce Brie"));
	for (i = 0; i < 1100; i++, s.steps++) here(&f, &e, AT(BOTTLE), PE_THING, 0);
	CHECK(s.pack[CCI_WINE] == CC_FEW && s.packed == CC_FEW && e.say == SAY_PACK_FULL);
	/* five of a kind; what somebody waits for always fits, and an older game keeps what it has */
	cc_new(&s, &w, 9);
	for (n = 0; n < CCI_KINDS; n++) {
		int plain = n == CCI_WINE || n == CCI_BEER || n == CCI_BREAD || n == CCI_DANDELION;

		for (i = 0; CC_PUT(&s, n); i++) ;
		CHECK(i == (plain ? CC_FEW : 99) && s.pack[n] == i && !CC_FITS(&s, n));
		CHECK(CC_TAKE(&s, n) && CC_FITS(&s, n));
	}
	cc_new(&s, &w, 9); s.packed = s.pack[CCI_WINE] = 10;
	CHECK(!CC_PUT(&s, CCI_WINE) && s.packed == 10 && CC_PUT(&s, CCI_BEER) && CC_TAKE(&s, CCI_WINE) && s.pack[CCI_WINE] == 9);
	s.empties = 9; CHECK(cc_takeaway(&s) == CCD_FINE && s.empties == 9);
	s.empties = 4; CHECK(CC_PUT(&s, CCI_BEER) && CC_PUT(&s, CCI_BEER) && cc_takeaway(&s) >= 0 && cc_takeaway(&s) >= 0 && s.empties == CC_FEW);
	/* bottles in the street: some, more in a park, on another corner each time */
	{
		int got[CC_KINDS] = { 0 }, all[CC_KINDS] = { 0 }, none = 0, cells = 0, flasks = 0, soy = 0, empty = 0;
		unsigned char seen[256] = { 0 };
		Street v, u;

		cc_new(&s, &w, 9);
		for (i = 0; i < w.places; i++) for (n = 0; n < 5; n++) {
			CcPlace p, q;
			int hx, hy, c;

			CHECK(cc_place(wfd, &w, (unsigned) i, &p));
			s.place = (uint16_t) i; s.steps = (uint32_t) (n * 977 + i * 3);
			all[p.kind]++;
			if (!cc_dropped(&s, &p)) continue;
			got[p.kind]++; flasks += cc_dropped(&s, &p) == CCB_FLASK + 1; soy += cc_dropped(&s, &p) == CCB_SOY + 1; empty += cc_dropped(&s, &p) == CCB_EMPTY + 1;
			q.kind = 0;
			if (p.out[CC_V] != CC_NONE) cc_place(wfd, &w, p.out[CC_V], &q);
			view_make(&p, (unsigned) i, q.kind, v);
			memcpy(u, v, sizeof u);
			view_enter(-1, &hx, &hy);
			c = view_lies(v, hx, hy, (unsigned) (s.steps * 31 + s.place));
			CHECK(c >= 0 && c < 256 && !memcmp(u, v, sizeof u));
			if (c == 0) { none++; continue; }
			CHECK(c <= view_w * view_h && v[(c - 1) / view_w][(c - 1) % view_w] < V_SOLID);
			CHECK(view_open(v, 2 * ((c - 1) % view_w), 2 * ((c - 1) / view_w)));
			CHECK(!view_near(2 * ((c - 1) % view_w), 2 * ((c - 1) / view_w), hx, hy));
			cells += !seen[c]; seen[c] = 1;
		}
		printf("bottles: %d of %d streets, %d of %d parks, %d with no room, %d cells, %d flasks, %d soy bars, %d empty\n",
		       got[CC_STREET], all[CC_STREET], got[CC_PARK], all[CC_PARK], none, cells, flasks, soy, empty);
		n = got[CC_STREET] + got[CC_PARK];
		k = n - empty - flasks - soy;			/* the full ones: one of five */
		CHECK(empty > 3 * k && empty < 5 * k && k > 100);
		for (i = 0; i < CC_KINDS; i++) CHECK(i == CC_STREET || i == CC_PARK || !got[i]);
		CHECK(got[CC_STREET] * 12 > all[CC_STREET] && got[CC_STREET] * 8 < all[CC_STREET]);
		CHECK(got[CC_PARK] * 7 > all[CC_PARK] && got[CC_PARK] * 4 < all[CC_PARK]);
		CHECK(none * 5 < got[CC_STREET] + got[CC_PARK] && cells > 40);
		CHECK(soy * 16 > n && soy * 9 < n);
		CHECK(flasks * 16 > n && flasks * 9 < n);
		memset(&s, 0, sizeof s);		/* all five in turn, each kind for itself */
		for (i = 0; i < 12; i++) { CHECK(cc_muse(&s, 0) == i % CC_MUSES); if (i & 1) CHECK(cc_muse(&s, 1) == i / 2 % CC_MUSES); }
	}
	/* pebbles: some, not many, more in a park, never in the bag */
	cc_new(&s, &w, 9);
	for (n = 0; n < 2; n++) {
		CcPlace q;
		int got, last = s.pebbles;

		memset(&q, 0, sizeof q); q.kind = n ? CC_PARK : CC_STREET;
		for (i = 0; i < 4600; i++) {
			s.mp = 3;
			got = cc_pebble(&s, &q);
			CHECK(got >= 0 && got <= CC_PEBBLES + 1 && s.mp == 3 + (got != 0));
			CHECK((got == CC_PEBBLES + 1) == (got && s.pebbles % 5 == 0));
		}
		CHECK(n ? s.pebbles - last > 380 && s.pebbles - last < 540 : s.pebbles > 140 && s.pebbles < 260);
		q.kind = CC_VAULT;
		for (i = 0; i < 100; i++) CHECK(!cc_pebble(&s, &q));
	}
	CHECK(s.packed == 0 && SAY_PEBBLE6 == SAY_PEBBLE1 + CC_PEBBLES);
	/* Bat John does nothing, whatever is done to him */
	cc_new(&s, &w, 9);
	here(&f, &e, AT(BARBARA), PE_ENTER, 0); CHECK(e.say == 0 && e.what == 0);
	here(&f, &e, AT(BARBARA), PE_THING, 0); CHECK(e.say == 0 && e.what == PW_SCENE && e.arg == CCS_BAR && s.known == 0);
	pub(&f, &e, AT(BARBARA)); CHECK(e.say == SAY_BARBARA && e.what == 0 && s.known == CCK_BARBARA);
	pub(&f, &e, AT(BARBARA)); CHECK(e.say == 0 && e.what == 0);
	was = s; was.known = CCK_JOHN | CCK_POKED | CCK_BARBARA;
	for (i = 0; i < 6; i++) {
		here(&f, &e, AT(BATJOHN), PE_ENTER, 0); CHECK(e.say == (i ? 0 : SAY_BAT));
		here(&f, &e, AT(BATJOHN), PE_THING, 0); CHECK(e.say == (i & 1 ? SAY_BAT_LATIN : SAY_BAT_AVE));
		here(&f, &e, AT(GIEWONT), PE_ENTER, 0); CHECK(e.say == 0);
		/* and he remembers Loti: his memory is on the card */
		CHECK(pread(f.own, own, 2, (long) (AT(BATJOHN) * PINS + 2) * PIECE_OWN) == 2 && own[0] == 1 && own[1] == i + 1);
	}
	for (; i < 600; i++) {
		here(&f, &e, AT(BATJOHN), PE_THING, 0); CHECK(e.say == (i & 1 ? SAY_BAT_LATIN : SAY_BAT_AVE));
	}
	/* his wife has heard of it */
	while (CC_PUT(&s, CCI_WINE)) ;
	pub(&f, &e, AT(BARBARA)); CHECK(e.say == SAY_PACK_FULL && !e.what && s.packed == CC_FEW);
	while (CC_TAKE(&s, CCI_WINE)) ;
	here(&f, &e, AT(BARBARA), PE_ENTER, 0); CHECK(!e.say && !s.packed);
	here(&f, &e, AT(BARBARA), PE_THING, 0); CHECK(!e.say && e.what == PW_SCENE && !s.packed);
	pub(&f, &e, AT(BARBARA)); CHECK(e.say == SAY_BARBARA_KNOWS && !e.what && s.pack[CCI_WINE] == 1);
	pub(&f, &e, AT(BARBARA)); CHECK(e.say == 0 && !e.what && s.pack[CCI_WINE] == 1);
	was.steps = s.steps; was.packed = s.packed; memcpy(was.pack, s.pack, sizeof was.pack);
		CHECK(!memcmp(&was, &s, sizeof s));
	/* Loti drinks too: magic, magic, sleep */
	/* the side quest: diploma, gum, fox, and nothing out of turn */
	cc_new(&s, &w, 9);
	for (i = 0; i < 2; i++) {
		here(&f, &e, AT(KNIGHT), PE_ENTER, 0); CHECK(e.say == (i ? 0 : SAY_KNIGHT));
		here(&f, &e, AT(DANCE), PE_ENTER, 0); CHECK(e.say == (i ? 0 : SAY_DANCE));
		here(&f, &e, AT(FOX), PE_ENTER, 0); CHECK(e.say == (i ? 0 : SAY_FOX));
	}
	here(&f, &e, AT(DANCE), PE_THING, 0); CHECK(e.say == SAY_DANCE_DOOR && !e.what);
	here(&f, &e, AT(FOX), PE_THING, 0); CHECK(e.say == SAY_FOX_WAITS && !s.quest);
	here(&f, &e, AT(KNIGHT), PE_THING, 0); CHECK(!e.say && e.what == PW_SCENE && e.arg == CCS_ROOM);
	s.quest = CCQ_APPLE | CCQ_DIPLOMA;
	here(&f, &e, AT(KNIGHT), PE_THING, 0); CHECK(!e.say && e.what == PW_SCENE && e.arg == CCS_ROOM);	/* the horseshoe */
	s.shoes = CCK_SHOD << 4 | 3;
	here(&f, &e, AT(KNIGHT), PE_THING, 0); CHECK(e.say == SAY_KNIGHT_BOWS && !e.what);
	here(&f, &e, AT(DANCE), PE_THING, 0); CHECK(!e.say && e.what == PW_SCENE && e.arg == CCS_ROOM);
	s.quest |= CCQ_GUM;
	here(&f, &e, AT(FOX), PE_THING, 0); CHECK(e.say == SAY_FOX_WISDOM);
	CHECK(s.quest == (CCQ_APPLE | CCQ_DIPLOMA | CCQ_FOX));
	here(&f, &e, AT(FOX), PE_THING, 0); CHECK(e.say == SAY_FOX_AFTER);
	/* Mr Anatol is at one place at a time; five loaves, five parables */
	cc_new(&s, &w, 9); s.fate = 0xF1; s.steps = 0;
	for (i = n = 0; i < 3 * CC_STAY; i++, s.steps++)
		for (k = 0; k < 3; k++) {
			CcPlace p;

			p.poi = (uint8_t) (CC_ANATOL + k);
			here(&f, &e, AT(ANATOL + k), PE_THING, 0);
			CHECK((e.say == SAY_ANATOL_ASKS) == (i / CC_STAY == k) && !e.what);
			CHECK(cc_poi(&s, &p) == (i / CC_STAY == k ? p.poi : 0));
			here(&f, &e, AT(ANATOL + k), PE_ENTER, 0);
			CHECK(e.say == (i % CC_STAY == 0 && i / CC_STAY == k ? SAY_ANATOL : 0));
		}
	s.steps = 0;
	for (i = n = 0; i < 2 * CC_PARABLES; i++) {
		s.steps += 50 - s.steps % 50;
		here(&f, &e, AT(BREAD), PE_THING, 0); CHECK(e.say == SAY_BREAD && s.pack[CCI_BREAD] == 1);
		here(&f, &e, AT(BREAD), PE_THING, 0); CHECK(e.say == SAY_BREAD_NONE && s.packed == 1);
		here(&f, &e, AT(ANATOL + (int) CC_ROUND(s.steps)), PE_THING, 0);
		CHECK(!e.say && e.what == PW_SCENE && e.arg == CCS_TALE && !s.packed);
		k = s.tale - CCT_PARABLE;
		CHECK(k >= 0 && k < CC_PARABLES && (n >> k & 1) == i / CC_PARABLES);
		n ^= 1 << k;
		CHECK((s.fate & 0xF1) == 0xF1);		/* the sirens keep theirs */
		here(&f, &e, AT(BREAD), PE_THING, 0); CHECK(e.say == SAY_BREAD_NONE && !s.packed);	/* not yet */
	}
	CHECK(SAY_PARABLE5C - SAY_PARABLE1A == 3 * CC_PARABLES - 1);
	/* Mr Hilary takes every beer; for one of them, once the bison were seen, a winch */
	cc_new(&s, &w, 9); s.known = CCK_ALLY; s.quest = CCQ_APPLE;
	for (i = 0; i < 2; i++) CHECK(CC_PUT(&s, CCI_BEER));
	here(&f, &e, AT(HILARY), PE_ENTER, 0); CHECK(e.say == SAY_HILARY);
	here(&f, &e, AT(HILARY), PE_THING, 0); CHECK(e.say == SAY_HILARY_DRINKS && s.pack[CCI_BEER] == 1);
	here(&f, &e, AT(HILARY), PE_THING, 0); CHECK(e.say == SAY_HILARY_DRINKS && s.known == CCK_ALLY);
	here(&f, &e, AT(HILARY), PE_THING, 0); CHECK(e.say == SAY_HILARY_DRY && s.quest == CCQ_APPLE);
	here(&f, &e, AT(BISON), PE_ENTER, 0); CHECK(e.say == SAY_BISON);
	here(&f, &e, AT(BISON), PE_ENTER, 0); CHECK(!e.say && s.known == (CCK_ALLY | CCK_BISON));
	here(&f, &e, AT(BISON), PE_THING, 0); CHECK(e.say == SAY_BISON_WAIT);
	here(&f, &e, AT(HILARY), PE_THING, 0); CHECK(e.say == SAY_HILARY_ASKED && s.quest == CCQ_APPLE);
	while (CC_PUT(&s, CCI_BEER)) ;
	here(&f, &e, AT(HILARY), PE_THING, 0); CHECK(e.say == SAY_HILARY_WINCH && s.pack[CCI_WINCH] == 1 && s.packed == CC_FEW);
	here(&f, &e, AT(HILARY), PE_THING, 0); CHECK(e.say == SAY_HILARY_DRINKS && s.pack[CCI_WINCH] == 1 && s.packed == CC_FEW - 1);
	s.hp = 1; s.mp = 0;
	here(&f, &e, AT(BISON), PE_ENTER, 0); CHECK(!e.say && s.hp == 1);
	here(&f, &e, AT(BISON), PE_THING, 0); CHECK(e.say == SAY_BISON_FREE && s.quest == (CCQ_APPLE | CCQ_BISON));
	CHECK(s.hp == s.hpmax && s.mp == s.mpmax);
	s.hp = 1; s.steps += 22;
	here(&f, &e, AT(BISON), PE_THING, 0); CHECK(e.say == SAY_BISON_NOD && s.hp == 1);
	s.steps++;
	here(&f, &e, AT(BISON), PE_ENTER, 0); CHECK(!e.say && s.hp == 1);
	here(&f, &e, AT(BISON), PE_THING, 0); CHECK(e.say == SAY_BISON_REST && s.hp == s.hpmax);
	here(&f, &e, AT(HILARY), PE_THING, 0); CHECK(e.say == SAY_HILARY_DRINKS && !s.pack[CCI_WINCH]);
	{
		CcPlace p;

		p.poi = CC_BISON; CHECK(cc_poi(&s, &p) == CC_BISON_OUT);
		s.quest = 0; CHECK(cc_poi(&s, &p) == CC_BISON);
	}
	/* the bat camera: nobody has it before Bat-Matti asks; then the valentine */
	cc_new(&s, &w, 9);
	here(&f, &e, AT(BATJOHN), PE_THING, 0); CHECK(e.say != SAY_BAT_CAMERA && !s.packed);
	here(&f, &e, AT(MATTI), PE_ENTER, 0); CHECK(e.say == SAY_MATTI && s.known & CCK_CAMERA);
	here(&f, &e, AT(MATTI), PE_ENTER, 0); CHECK(!e.say);
	here(&f, &e, AT(MATTI), PE_THING, 0); CHECK(e.say == SAY_MATTI_WAITS);
	while (CC_PUT(&s, CCI_BEER)) ;
	here(&f, &e, AT(BATJOHN), PE_THING, 0); CHECK(e.say == SAY_BAT_CAMERA && s.pack[CCI_CAMERA] == 1);
	here(&f, &e, AT(BATJOHN), PE_THING, 0); CHECK(e.say != SAY_BAT_CAMERA && s.pack[CCI_CAMERA] == 1);
	CHECK(CC_TAKE(&s, CCI_CAMERA));		/* left somewhere: he has it again */
	here(&f, &e, AT(BATJOHN), PE_THING, 0); CHECK(e.say == SAY_BAT_CAMERA);
	here(&f, &e, AT(VALUTOR), PE_THING, 0); CHECK(e.what == PW_SCENE && e.arg == CCS_VALUTOR && !e.say);
	CHECK(!cc_valentine(&s, 0) && !cc_valentine(&s, 1) && !s.pebbles && !s.dollars);
	here(&f, &e, AT(MATTI), PE_THING, 0);
	CHECK(e.say == SAY_MATTI_PHOTO && s.known & CCK_VALENTINE && !s.pack[CCI_CAMERA] && s.packed == CC_FEW);
	here(&f, &e, AT(MATTI), PE_THING, 0); CHECK(e.say == SAY_MATTI_AFTER);
	here(&f, &e, AT(BATJOHN), PE_THING, 0); CHECK(e.say != SAY_BAT_CAMERA && !s.pack[CCI_CAMERA]);
	here(&f, &e, AT(VALUTOR), PE_ENTER, 0); CHECK(e.say == SAY_VALUTOR);
	for (i = 1; i < 3; i++) {
		s.known |= CCK_VALENTINE;
		here(&f, &e, AT(VALUTOR), PE_THING, 0);
		CHECK(e.what == PW_SCENE && s.known & CCK_VALENTINE);
		CHECK(cc_valentine(&s, i == 2) && !cc_valentine(&s, i == 2));
		CHECK(!(s.known & CCK_VALENTINE) && s.pebbles == 2 && s.dollars == (i == 2 ? 3 : 0));
	}
	s.known |= CCK_VALENTINE; s.dollars = 253; CHECK(cc_valentine(&s, 1) && s.dollars == 255);
	s.known |= CCK_VALENTINE; s.pebbles = 0xFFFF; CHECK(cc_valentine(&s, 0) && s.pebbles == 0xFFFF);
	s.pebbles = 2;
	/* Sebastian: a beating every time, until he has a Canadian dollar; Loti lives */
	e.arg = 0; s.dollars = 0; s.hp = 16; s.steps = 0;
	for (i = 0; i < 8; i++) {
		here(&f, &e, AT(SEBASTIAN), i ? PE_ENTER : PE_THING, 0);
		CHECK(!e.what && e.say == SAY_SEBA_BROKE && s.hp == (i < 4 ? 8 >> i : 1));
	}
	s.dollars = 3; s.hp = 9;
	here(&f, &e, AT(SEBASTIAN), PE_ENTER, 0); CHECK(e.what == PW_ASK && e.say == SAY_SEBA_ASKS && s.dollars == 3);
	e.arg = 2; here(&f, &e, AT(SEBASTIAN), PE_ENTER, 0); CHECK(!e.what && e.say == SAY_SEBA_NO && s.dollars == 3 && s.hp == 5);
	e.arg = 1; here(&f, &e, AT(SEBASTIAN), PE_ENTER, 0); CHECK(!e.what && e.say == SAY_SEBA_PAID && s.dollars == 2 && s.hp == 5);
	e.arg = 0; s.dollars = 0;
	here(&f, &e, AT(SEBASTIAN), PE_ENTER, 0); CHECK(!e.what && !e.say);
	here(&f, &e, AT(SEBASTIAN), PE_THING, 0); CHECK(!e.what && e.say == SAY_SEBA_CALM);
	s.calm = 0;				/* he is in one of three places at a time */
	for (s.steps = 0; s.steps < 200; s.steps++) {
		CcPlace p;

		for (i = n = 0; i < 3; i++) {
			p.poi = (uint8_t) (CC_SEBASTIAN + i); s.hp = 9;
			here(&f, &e, AT(SEBASTIAN + i), PE_ENTER, 0);
			CHECK((cc_poi(&s, &p) == p.poi) == (e.say == SAY_SEBA_BROKE) && s.hp == (e.say ? 5 : 9));
			n += e.say != 0;
		}
		CHECK(n == 1);
	}
	/* the tram takes one dollar, once, and gets as far as the next place */
	for (i = 0; i < w.places; i++) if (pl[i].poi == CC_STOP)
		CHECK(pl[i].out[CC_E] != CC_NONE && pl[pl[i].out[CC_E]].poi == CC_BROKEN);
	cc_new(&s, &w, 9);
	{
		CcPlace p, q;

		p.poi = CC_STOP; q.poi = CC_BROKEN;
		CHECK(cc_poi(&s, &p) == CC_STOP && !cc_poi(&s, &q));
		here(&f, &e, AT(BROKEN), PE_ENTER, 0); CHECK(!e.say);
		here(&f, &e, AT(STOP), PE_ENTER, 0); CHECK(e.say == SAY_STOP);
		here(&f, &e, AT(STOP), PE_THING, 0); CHECK(e.say == SAY_STOP_BROKE && !e.what);
		s.dollars = 2;
		here(&f, &e, AT(STOP), PE_THING, 0); CHECK(e.what == PW_ASK);
		e.arg = 2; here(&f, &e, AT(STOP), PE_THING, 0); CHECK(!e.what && s.dollars == 2 && !s.tram);
		e.arg = 1; here(&f, &e, AT(STOP), PE_THING, 0);
		CHECK(e.what == PW_RIDE && e.arg == CC_E && s.dollars == 1 && s.tram);
		CHECK(!cc_poi(&s, &p) && cc_poi(&s, &q) == CC_BROKEN);
		e.arg = 0;
		here(&f, &e, AT(BROKEN), PE_ENTER, 0); CHECK(e.say == SAY_BROKEN);
		here(&f, &e, AT(BROKEN), PE_THING, 0); CHECK(e.say == SAY_BROKEN_KICK);
		here(&f, &e, AT(STOP), PE_THING, 0); CHECK(!e.say && s.dollars == 1);
	}
	/* Franciszek: flowers for a comb, and a tune needs paper and a rest */
	{
		CcState was = s;

		cc_new(&s, &w, 9); e.arg = 0;
		here(&f, &e, AT(FRANCIS), PE_ENTER, 0); CHECK(e.say == SAY_FRANCIS);
		here(&f, &e, AT(FRANCIS), PE_THING, 0); CHECK(e.say == SAY_FRANCIS_ASKS && !s.comb);
		/* lettuce is unhealthy for tortoises, and Loti keeps it */
		here(&f, &e, AT(LETTUCE), PE_ENTER, 0); CHECK(e.say == SAY_LETTUCE && !s.lettuce);
		here(&f, &e, AT(LETTUCE), PE_THING, 0); CHECK(e.say == SAY_LETTUCE_TAKE && s.lettuce == 1);
		here(&f, &e, AT(LETTUCE), PE_THING, 0); CHECK(e.say == SAY_LETTUCE_NONE && s.lettuce == 1);
		here(&f, &e, AT(FRANCIS), PE_THING, 0); CHECK(e.say == SAY_FRANCIS_LETTUCE && s.lettuce == 1 && !s.comb);
		here(&f, &e, AT(FRANCIS), PE_THING, 0); CHECK(e.say == SAY_FRANCIS_ASKS && !s.comb);
		here(&f, &e, AT(DANDELION), PE_ENTER, 0); CHECK(!e.say && !s.packed);
		here(&f, &e, AT(DANDELION), PE_THING, 0); CHECK(e.say == SAY_DANDELION && s.pack[CCI_DANDELION] == 1);
		here(&f, &e, AT(DANDELION), PE_THING, 0); CHECK(e.say == SAY_DANDELION_NONE && s.packed == 1);
		here(&f, &e, AT(FRANCIS), PE_THING, 0); CHECK(e.say == SAY_FRANCIS_SWAP && s.comb == 1 && !s.packed);
		s.steps += 50;
		here(&f, &e, AT(DANDELION), PE_THING, 0); CHECK(e.say == SAY_DANDELION);
		here(&f, &e, AT(FRANCIS), PE_THING, 0); CHECK(e.say == SAY_FRANCIS_AFTER && s.packed == 1);
		s.hp = 3; CHECK(cc_comb(&s) == CCC_PAPER && s.hp == 3 && s.comb == 1);
		s.quest |= CCQ_DIPLOMA; CHECK(cc_comb(&s) == CCC_PLAYED && s.hp == s.hpmax);
		s.hp = 3; s.steps += CC_STAY - 1; CHECK(cc_comb(&s) == CCC_REST && s.hp == 3);
		s.steps++; CHECK(cc_comb(&s) == CCC_PLAYED && s.hp == s.hpmax);
		s.quest = 0; s.known = CCK_VALENTINE; s.steps += 70000L; s.hp = 3;
		CHECK(cc_comb(&s) == CCC_PLAYED && s.hp == s.hpmax);
		s = was;
	}
	/* bald Zbyszek: the comb for a torch, and five grates to cut */
	{
		CcState was = s;
		CcPlace q;
		int k;

		memset(&q, 0, sizeof q);
		cc_new(&s, &w, 9); e.arg = 0;
		here(&f, &e, AT(ZBYSZEK), PE_ENTER, 0); CHECK(e.say == SAY_ZBY);
		here(&f, &e, AT(ZBYSZEK), PE_THING, 0); CHECK(e.say == SAY_ZBY_WAITS && !s.torch);
		here(&f, &e, AT(GRATE), PE_ENTER, 0); CHECK(e.say == SAY_GRATE);
		here(&f, &e, AT(GRATE), PE_THING, 0); CHECK(e.say == SAY_GRATE_SHUT && !s.torch && !s.coins);
		s.comb = 2; q.poi = CC_ZBYSZEK;
		here(&f, &e, AT(ZBYSZEK), PE_THING, 0); CHECK(e.what & PW_ASK && e.say == SAY_ZBY_ASKS && s.comb == 2);
		e.arg = 2;
		here(&f, &e, AT(ZBYSZEK), PE_THING, 0); CHECK(e.say == SAY_ZBY_NO && s.comb == 2 && !s.torch);
		CHECK(cc_poi(&s, &q) == CC_ZBYSZEK);
		e.arg = 1;
		here(&f, &e, AT(ZBYSZEK), PE_THING, 0); CHECK(e.say == SAY_ZBY_SWAP && s.comb == CC_GIVEN && s.torch == CC_TORCH);
		CHECK(cc_poi(&s, &q) == CC_HAIRY);
		e.arg = 0;
		here(&f, &e, AT(ZBYSZEK), PE_THING, 0); CHECK(e.say == SAY_ZBY_AFTER && !(e.what & PW_ASK));
		here(&f, &e, AT(FRANCIS), PE_THING, 0); CHECK(e.say == SAY_FRANCIS_AFTER && s.comb == CC_GIVEN);
		for (k = 0; k < CC_GRATES; k++) {
			q.poi = (uint8_t) (CC_GRATE + k);
			CHECK(cc_poi(&s, &q) == CC_GRATE + k);
			here(&f, &e, AT(GRATE + k), PE_THING, 0);
			CHECK(e.say && e.say != SAY_GRATE_SHUT && !(e.what & PW_GIFT) == (k != 1 && k != 4));
			CHECK(cc_poi(&s, &q) == 0 && s.torch >> k & 1);
			here(&f, &e, AT(GRATE + k), PE_THING, 0); CHECK(!e.say && !e.what);
		}
		CHECK(s.coins == 5 && s.dollars == 1 && s.pebbles == 23 && s.torch == (CC_TORCH | 31));
		s = was;
	}
	/* Tolek Banan: his name first, then five sayings in a ring */
	{
		int k;

		e.arg = 0;
		here(&f, &e, AT(TOLEK), PE_ENTER, 0); CHECK(e.say == SAY_TOLEK);
		here(&f, &e, AT(TOLEK), PE_ENTER, 0); CHECK(!e.say);
		for (k = 1; k <= 10; k++) {
			here(&f, &e, AT(TOLEK), PE_THING, 0);
			CHECK(e.say == SAY_TOLEK + k % 5 && !e.what);
		}
	}
	/* the man of steel: four things to notice, five with the torch */
	{
		uint8_t was = s.torch;
		int k;

		s.torch = 0; e.arg = 0;
		here(&f, &e, AT(STEELMAN), PE_ENTER, 0); CHECK(e.say == SAY_STEEL);
		here(&f, &e, AT(STEELMAN), PE_ENTER, 0); CHECK(!e.say);
		for (k = 0; k < 8; k++) {
			here(&f, &e, AT(STEELMAN), PE_THING, 0); CHECK(e.say == SAY_STEEL_KNOCK + k % 4);
		}
		s.torch = CC_TORCH;
		here(&f, &e, AT(STEELMAN), PE_THING, 0); CHECK(e.say == SAY_STEEL_TORCH && s.torch == CC_TORCH);
		here(&f, &e, AT(STEELMAN), PE_THING, 0); CHECK(e.say == SAY_STEEL_KNOCK);
		s.torch = was;
	}
	/* the mole: in one park at a time; his spade for a trumpet */
	{
		CcState was = s;
		CcPlace q;
		CcBeing b;
		int k, people = 0;

		memset(&q, 0, sizeof q);
		cc_new(&s, &w, 9); e.arg = 0;
		for (k = 0; k < 9; k++) {
			s.steps = (uint32_t) (k / 3 * CC_STAY);
			q.poi = (uint8_t) (CC_MOLE + k % 3);
			CHECK(cc_poi(&s, &q) == (k / 3 == k % 3 ? q.poi : 0));
			here(&f, &e, AT(MOLE + k % 3), PE_THING, 0);
			CHECK(e.say == (k / 3 == k % 3 ? SAY_MOLE_ASKS : 0) && !s.trumpet);
		}
		s.steps = 0; q.poi = CC_SPADE;
		here(&f, &e, AT(MOLE), PE_ENTER, 0); CHECK(e.say == SAY_MOLE);
		CHECK(cc_poi(&s, &q) == CC_SPADE);
		here(&f, &e, AT(SPADE), PE_ENTER, 0); CHECK(e.say == SAY_SPADE && !s.packed);
		here(&f, &e, AT(SPADE), PE_THING, 0); CHECK(e.say == SAY_TAKE_SPADE && s.pack[CCI_SPADE] == 1);
		CHECK(cc_poi(&s, &q) == 0);
		here(&f, &e, AT(SPADE), PE_THING, 0); CHECK(!e.say && s.packed == 1);
		CHECK(!cc_trumpet(&s) && !s.coins);
		here(&f, &e, AT(MOLE), PE_THING, 0); CHECK(e.say == SAY_MOLE_GIVES && s.trumpet && !s.packed);
		CHECK(cc_poi(&s, &q) == 0);
		q.poi = CC_MOLE; CHECK(cc_poi(&s, &q) == 0);
		here(&f, &e, AT(MOLE), PE_THING, 0); CHECK(!e.say);
		s.mp = CC_TOOT; CHECK(cc_trumpet(&s) && s.mp == 0 && s.coins == 1);
		CHECK(!cc_trumpet(&s) && s.coins == 1);
		for (k = 0; cc_being(bfd, (unsigned) k, &b); k++)
			if (CC_PERSON(b.flags)) { people++; CHECK(!strcmp(b.name, "passer-by") || k == CC_PAFNUCY); }
		CHECK(people == 2);
		s = was;
	}
	/* Merry Romek: his song goes round, with numbers over 255 */
	{
		int k;

		e.arg = 0;
		CHECK(SAY_ROMEK_AGAIN > 255);
		for (k = 0; k <= 23; k++) {	/* the second time to the end: Joy, once */
			CHECK(s.joy == (k > 9 ? CC_JOY : 0));
			e.what = 0;		/* the first song is his idea */
			here(&f, &e, AT(ROMEK), k ? PE_THING : PE_ENTER, 0);
			CHECK(e.say == (k == 9 ? SAY_ROMEK_JOY : SAY_ROMEK + k % 5));
			CHECK(!(e.what & PW_MORE) == (k % 5 == 4));
			if (k % 5 == 4) { e.what = 0; here(&f, &e, AT(ROMEK), PE_ENTER, 0); CHECK(!e.say && !e.what); }
		}
		/* the price: rounded up, never free, and paid everywhere */
		CHECK(CC_COST(&s, 0) == 0 && CC_COST(&s, 1) == 1 && CC_COST(&s, 3) == 2 && CC_COST(&s, 4) == 2);
		s.trumpet = 1; s.mp = 2; k = s.coins;
		CHECK(cc_trumpet(&s) && s.mp == 0 && s.coins == k + 1);
		s.mp = 1; CHECK(!cc_trumpet(&s) && s.mp == 1);
		s.joy = 1; CHECK(CC_COST(&s, 3) == 3);
		s.joy = 5; CHECK(CC_COST(&s, 3) == 1);
		s.joy = 0; CHECK(CC_COST(&s, 3) == 3);
		s.trumpet = 0; s.coins = (uint8_t) k;
	}
	/* the last hipster: any order, no part twice, and he is gone for good */
	{
		CcState was = s;
		CcPlace p;
		int k;

		cc_new(&s, &w, 9); p.poi = CC_HIPSTER; e.arg = 0;
		here(&f, &e, AT(HIPSTER), PE_ENTER, 0); CHECK(e.say == SAY_HIPSTER);
		here(&f, &e, AT(HIPSTER), PE_THING, 0); CHECK(e.say == SAY_HIP_LIST);
		for (k = 2; k >= 0; k--) {
			here(&f, &e, AT(PART) + k, PE_ENTER, 0); CHECK(e.say == SAY_PART_CLIPS + k && !s.packed);
			here(&f, &e, AT(PART) + k, PE_THING, 0); CHECK(e.say == SAY_TAKE_CLIP + k && s.pack[CCI_CLIP + k] == 1);
			here(&f, &e, AT(PART) + k, PE_THING, 0); CHECK(e.say == (k ? SAY_PART_NONE : SAY_TAKE_CLIP));
			if (k == 0) { CHECK(CC_TAKE(&s, CCI_CLIP)); }	/* he leaves one */
			here(&f, &e, AT(HIPSTER), PE_THING, 0);
			CHECK(e.say == SAY_HIP_CLIPS && !s.packed && cc_poi(&s, &p) == CC_HIPSTER);
		}
		CHECK(CCH_HAS(s.hipster, 0) == 1);
		here(&f, &e, AT(PART), PE_THING, 0); CHECK(e.say == SAY_TAKE_CLIP);
		here(&f, &e, AT(PART), PE_THING, 0); CHECK(e.say == SAY_PART_NONE);
		here(&f, &e, AT(HIPSTER), PE_THING, 0); CHECK(e.say == SAY_HIP_REACTOR && !s.packed);
		/* the reactor: no dance, and the guards want what nobody can get */
		CHECK(CC_DANCE(0) && CC_DANCE(91) && !CC_DANCE(92) && !CC_DANCE(114) && CC_DANCE(115));
		s.steps = 92; s.quest = CCQ_DIPLOMA;
		here(&f, &e, AT(DANCE), PE_ENTER, 0); CHECK(e.say == SAY_QUIET);
		for (k = 0; k < 4; k++) {
			here(&f, &e, AT(DANCE), PE_THING, 0);
			CHECK(e.say == SAY_GUARD_ORDER + k % 3 && !e.what && !s.packed);
		}
		s.potato = 1;		/* a later version may give it */
		here(&f, &e, AT(DANCE), PE_THING, 0); CHECK(e.say == SAY_TAKE_REACTOR && s.pack[CCI_REACTOR] == 1);
		here(&f, &e, AT(DANCE), PE_THING, 0); CHECK(e.say == SAY_PART_NONE);
		s.steps = 0; s.hp = 1; s.mp = 0;
		here(&f, &e, AT(HIPSTER), PE_THING, 0);
		CHECK(e.say == SAY_HIP_GONE && s.hp == s.hpmax && s.mp == s.mpmax && !s.packed && !cc_poi(&s, &p));
		here(&f, &e, AT(HIPSTER), PE_THING, 0); CHECK(!e.say);
		for (k = 0; k < 3; k++) { here(&f, &e, AT(PART) + k, PE_THING, 0); CHECK(e.say == SAY_PART_NONE); }
		/* two more reactors: under his feet, with a catalyst or for a skill; and
		 * the thesis, which hums the Joy away */
		for (k = 0; k < 5; k++) {
			static const uint16_t lift[] = { SAY_FEET_APPLE, SAY_FEET_CURIOUS, SAY_FEET_SKILL, SAY_FEET_HEAVY };
			int i, worn = 0;

			cc_new(&s, &w, (uint32_t) k + 9); memset(s.worn, 0, CC_USED);
			s.hipster = 2 + 4 + 8;
			if (k < 4) {
				if (k == 0) s.quest = CCQ_APPLE;
				if (k < 2) s.curious = 2;
				if (k < 3) { cc_give(&s, 1); cc_give(&s, 2); }
				e.arg = 0; here(&f, &e, AT(HIPSTER), PE_THING, 0);
				if (e.what & PW_ASK) { e.arg = 2; here(&f, &e, AT(HIPSTER), PE_THING, 0); }
				CHECK(e.say == SAY_HIP_REACTOR && !s.packed);
				e.arg = 0; here(&f, &e, AT(HIPSTER), PE_THING, 0); CHECK(e.what == PW_ASK && e.say == SAY_FEET_ASKS);
				e.arg = 1; here(&f, &e, AT(HIPSTER), PE_THING, 0); CHECK(e.say == lift[k] && s.packed == (k < 3));
				for (i = 0; i < CC_USED; i++) worn += s.worn[i] != 0;
				CHECK(worn == (k < 2 ? 2 : k == 2) && s.curious == (k == 0 ? 2 : k == 1));
				if (k == 3) continue;
				CHECK(s.reactor == CCE_FEET);
				s.joy = 2; CHECK(!cc_hum(&s));
			} else {
				here(&f, &e, AT(THESIS), PE_ENTER, 0); CHECK(e.say == SAY_THESIS);
				here(&f, &e, AT(THESIS), PE_THING, 0); CHECK(e.say == SAY_THESIS_TAKE && s.pack[CCI_REACTOR] == 1);
				here(&f, &e, AT(THESIS), PE_THING, 0); CHECK(e.say == SAY_THESIS_AFTER && s.packed == 1);
				CHECK(!cc_hum(&s)); s.joy = 2;
				s.round = CCO_REVIEW; cc_review(&s, CCI_REACTOR); CHECK(!cc_hum(&s)); cc_review(&s, CCI_REACTOR);
				CHECK(cc_hum(&s) && s.joy == 1 && CC_COST(&s, 3) == 3 && cc_hum(&s) && !s.joy && !cc_hum(&s));
			}
			e.arg = 0; here(&f, &e, AT(HIPSTER), PE_THING, 0);
			CHECK(e.say == (k < 4 ? SAY_GONE_FEET : SAY_GONE_THESIS) && s.hipster & CCH_GONE && !s.packed);
		}
		s = was;
	}
	{	/* the grey examiner: too rough an answer stops him for 32 steps */
		CcState was = s;

		here(&f, &e, AT(ALIEN), PE_ENTER, 0); CHECK(e.say == SAY_MAIN && !e.what);
		here(&f, &e, AT(ALIEN), PE_ENTER, 0); CHECK(!e.say);
		here(&f, &e, AT(ALIEN), PE_THING, 0); CHECK(e.what == PW_SCENE && e.arg == CCS_HALL && !e.say);
		e.thing = PT_DESK;
		here(&f, &e, AT(ALIEN), PE_ENTER, 0); CHECK(e.say == SAY_ALIEN && !e.what);
		e.arg = 0; here(&f, &e, AT(ALIEN), PE_THING, 0); CHECK(e.what == PW_ASK && e.say == SAY_ALIEN_ASKS);
		e.arg = 3; here(&f, &e, AT(ALIEN), PE_THING, 0); CHECK(e.say == SAY_ALIEN_MOON);
		e.arg = 1; here(&f, &e, AT(ALIEN), PE_THING, 0); CHECK(e.say == SAY_ALIEN_STOPS && e.what == PW_PASS);
		s.steps += 31;
		here(&f, &e, AT(ALIEN), PE_ENTER, 0); CHECK(!e.say && e.what == PW_PASS);
		e.arg = 2; here(&f, &e, AT(ALIEN), PE_THING, 0); CHECK(e.say == SAY_ALIEN_OFF);
		s.steps++;
		here(&f, &e, AT(ALIEN), PE_ENTER, 0); CHECK(e.say == SAY_ALIEN);
		e.arg = 2; here(&f, &e, AT(ALIEN), PE_THING, 0); CHECK(e.say == SAY_ALIEN_PASS);
		here(&f, &e, AT(ALIEN), PE_ENTER, 0); CHECK(!e.say);
		e.arg = 0; here(&f, &e, AT(ALIEN), PE_THING, 0); CHECK(e.say == SAY_ALIEN_AFTER && !e.what);
		e.thing = 0;
		s.steps = was.steps; CHECK(!memcmp(&s, &was, sizeof s));
	}
	{	/* the tourists, once with the lettuce and once with Johnny */
		CcState was = s;
		CcPlace q;

		memset(&q, 0, sizeof q); q.poi = CC_MOOSE;
		for (k = 0; k < 2; k++) {
			CHECK(!ftruncate(f.own, 0));
			s = was; s.tour = 0; s.lettuce = 0; s.pebbles = 7; e.arg = 0;
			here(&f, &e, AT(SINDBAD), PE_ENTER, 0); CHECK(e.say == SAY_SINDBAD);
			here(&f, &e, AT(SINDBAD), PE_THING, 0); CHECK(e.say == SAY_SINDBAD_ASKS);
			here(&f, &e, AT(SHIP), PE_ENTER, 0); CHECK(e.say == SAY_SHIP);
			here(&f, &e, AT(SHIP), PE_THING, 0); CHECK(e.say == SAY_SHIP_CLOSED);
			here(&f, &e, AT(ERNEST), PE_ENTER, 0); CHECK(e.say == SAY_ERNEST);
			here(&f, &e, AT(ERNEST), PE_THING, 0); CHECK(e.say == SAY_ERNEST_ASKS);
			here(&f, &e, AT(ERNEST), PE_THING, 0); CHECK(e.say == SAY_ERNEST_LIGHT);
			here(&f, &e, AT(TRAINBOT), PE_ENTER, 0); CHECK(e.say == SAY_TRAINBOT);
			here(&f, &e, AT(TRAINBOT), PE_THING, 0); CHECK(e.say == SAY_TRAINBOT_ASKS);
			here(&f, &e, AT(JOHNNY), PE_ENTER, 0); CHECK(e.say == SAY_JOHNNY);
			here(&f, &e, AT(JOHNNY), PE_THING, 0); CHECK(e.say == SAY_JOHNNY && !e.what && !s.tour);
			here(&f, &e, AT(MOOSE), PE_ENTER, 0); CHECK(e.say == SAY_MOOSE && s.tour == CCU_MOOSE);
			here(&f, &e, AT(MOOSE), PE_ENTER, 0); CHECK(!e.say);
			here(&f, &e, AT(MOOSE), PE_THING, 0); CHECK(e.say == SAY_MOOSE_ASKS);
			CHECK(cc_poi(&s, &q) == CC_MOOSE);
			if (k) {
				here(&f, &e, AT(JOHNNY), PE_THING, 0); CHECK(e.what == PW_ASK && e.say == SAY_JOHNNY_ASKS);
				e.arg = 2; here(&f, &e, AT(JOHNNY), PE_THING, 0); CHECK(!e.say && s.tour == CCU_MOOSE);
				e.arg = 1; here(&f, &e, AT(JOHNNY), PE_THING, 0); CHECK(e.say == SAY_JOHNNY_GOES);
				e.arg = 0; here(&f, &e, AT(JOHNNY), PE_THING, 0); CHECK(e.say == SAY_JOHNNY_AFTER);
				CHECK(cc_poi(&s, &q) == 0 && s.pebbles == 7);
			} else {
				s.lettuce = 1;
				here(&f, &e, AT(MOOSE), PE_THING, 0); CHECK(e.say == SAY_MOOSE_EATS && !s.lettuce && s.pebbles == 12);
				here(&f, &e, AT(MOOSE), PE_THING, 0); CHECK(e.say == SAY_MOOSE_AFTER && s.pebbles == 12);
				here(&f, &e, AT(JOHNNY), PE_THING, 0); CHECK(e.say == SAY_JOHNNY && !e.what);
				CHECK(cc_poi(&s, &q) == CC_MOOSE);
			}
			here(&f, &e, AT(TRAINBOT), PE_THING, 0); CHECK(e.say == SAY_TRAINBOT_GIVES && s.tour & CCU_SPIKE);
			here(&f, &e, AT(TRAINBOT), PE_THING, 0); CHECK(e.say == SAY_TRAINBOT_AFTER);
			here(&f, &e, AT(SINDBAD), PE_THING, 0); CHECK(e.say == SAY_SINDBAD_ASKS);
			here(&f, &e, AT(ERNEST), PE_THING, 0); CHECK(e.say == SAY_ERNEST_THORN && !(s.tour & CCU_SPIKE));
			here(&f, &e, AT(ERNEST), PE_THING, 0); CHECK(e.say == SAY_ERNEST_AFTER);
			here(&f, &e, AT(TRAINBOT), PE_THING, 0); CHECK(e.say == SAY_TRAINBOT_AFTER);
			here(&f, &e, AT(SINDBAD), PE_THING, 0); CHECK(e.say == SAY_SINDBAD_CARD && !(s.tour & CCU_THORN));
			here(&f, &e, AT(SINDBAD), PE_THING, 0); CHECK(e.say == SAY_SINDBAD_AFTER);
			here(&f, &e, AT(ERNEST), PE_THING, 0); CHECK(e.say == SAY_ERNEST_AFTER);
			here(&f, &e, AT(TRAINBOT), PE_THING, 0); CHECK(e.say == SAY_TRAINBOT_AFTER && s.tour & CCU_CARD);
			s.hp = 1; s.mp = 0;
			here(&f, &e, AT(SHIP), PE_THING, 0); CHECK(e.say == SAY_SHIP_FABULOUS && s.hp == s.hpmax && s.mp == s.mpmax);
			s.hp = 1; s.steps += CC_STAY - 1;
			here(&f, &e, AT(SHIP), PE_THING, 0); CHECK(e.say == SAY_SHIP_REST && s.hp == 1);
			s.steps++;
			here(&f, &e, AT(SHIP), PE_THING, 0); CHECK(e.say == SAY_SHIP_FABULOUS && s.hp == s.hpmax);
			here(&f, &e, AT(ANDREW), PE_ENTER, 0); CHECK(e.say == SAY_ANDREW);
			for (i = 0; i < 7; i++) {
				here(&f, &e, AT(ANDREW), PE_THING, 0); CHECK(e.say == SAY_ANDREW_1 + i % 3);
			}
			here(&f, &e, AT(IREK), PE_ENTER, 0); CHECK(e.say == SAY_IREK);
			for (i = 0; i < 7; i++) {
				s.tram = i == 6;
				here(&f, &e, AT(IREK), PE_THING, 0);
				CHECK(e.say == (i == 6 ? SAY_IREK_BROKEN : SAY_IREK_1 + i % 4));
				CHECK(!(s.tour & CCU_SECRET) == (i < 3));
			}
		}
		s = was; e.arg = 0;
	}
	{	/* Zogg, his remote, his cab and its passenger */
		CcState was = s;
		CcPlace q;
		int home[2] = { 0, 0 }, hidden[40], j;

		CHECK(!ftruncate(f.own, 0));
		for (i = 0; i < (int) w.places; i++) if (pl[i].poi == CC_ZOGG || pl[i].poi == CC_FARE) home[pl[i].poi == CC_FARE] = i;
		q = pl[home[0]]; CHECK(q.kind == CC_STREET && cc_poi(&s, &q) == CC_ZOGG);
		q = pl[home[1]]; CHECK(q.kind == CC_STREET && cc_poi(&s, &q) == 0);
		here(&f, &e, AT(ZOGG), PE_ENTER, 0); CHECK(e.say == SAY_ZOGG);
		e.arg = 2; here(&f, &e, AT(ZOGG), PE_THING, 0); CHECK(!e.say && s.zogg == CCO_NEW);
		e.arg = 0; here(&f, &e, AT(ZOGG), PE_THING, 0); CHECK(e.what == PW_ASK && e.say == SAY_ZOGG_ASKS);
		/* the examiner has nothing to sign yet, and passes Loti */
		e.thing = PT_DESK; e.arg = 2; here(&f, &e, AT(ALIEN), PE_THING, 0); CHECK(e.say == SAY_ALIEN_PASS);
		e.thing = 0; e.arg = 1; here(&f, &e, AT(ZOGG), PE_THING, 0); CHECK(e.say == SAY_ZOGG_INDEX && s.zogg == CCO_INDEX);
		e.arg = 0; here(&f, &e, AT(ZOGG), PE_THING, 0); CHECK(e.say == SAY_ZOGG_WAITS && !s.cab);
		here(&f, &e, AT(ZOGG), PE_THING, 0); CHECK(e.say == SAY_ZOGG_CAB && s.cab == CCX_BLIP);
		e.thing = PT_DESK; here(&f, &e, AT(ALIEN), PE_THING, 0); CHECK(e.say == SAY_ALIEN_ASKS && e.what == PW_ASK);
		e.arg = 3; here(&f, &e, AT(ALIEN), PE_THING, 0); CHECK(e.say == SAY_ALIEN_MOON && s.zogg == CCO_INDEX);
		e.arg = 2; here(&f, &e, AT(ALIEN), PE_THING, 0); CHECK(e.say == SAY_ALIEN_INDEX && s.zogg == CCO_SIGNED);
		e.arg = 0; here(&f, &e, AT(ALIEN), PE_THING, 0); CHECK(e.say == SAY_ALIEN_AFTER);
		e.thing = 0; here(&f, &e, AT(ZOGG), PE_THING, 0);
		CHECK(e.say == SAY_ZOGG_CRYSTAL && s.zogg == CCO_GROWN && s.cab == (CCX_BLIP | CCX_CRYSTAL));
		here(&f, &e, AT(ZOGG), PE_THING, 0); CHECK(e.say == SAY_ZOGG_CAB);
		s.hipster = 2 | 4 | 8;
		here(&f, &e, AT(HIPSTER), PE_THING, 0); here(&f, &e, AT(HIPSTER), PE_THING, 0);
		/* the saucer */
		s.cab = 0; here(&f, &e, AT(SAUCER), PE_ENTER, 0); CHECK(e.say == SAY_SAUCER && !e.what);
		here(&f, &e, AT(SAUCER), PE_THING, 0); CHECK(e.say == SAY_SAUCER_SHUT && !e.what && s.cab == CCX_BLIP);
		s.cab |= CCX_REMOTE;
		for (k = 0; k < 2; k++) {
			here(&f, &e, AT(SAUCER), PE_THING, 0);
			CHECK(e.say == (k ? 0 : SAY_SAUCER_OPENS) && e.what == PW_SCENE && e.arg == CCS_CAB && s.cab & CCX_OPEN);
			e.arg = 0;
		}
		s.fare = CC_PAID; q = pl[home[0]]; CHECK(cc_poi(&s, &q) == 0);
		q = pl[home[1]]; CHECK(cc_poi(&s, &q) == CC_FARE);
		here(&f, &e, AT(FARE), PE_ENTER, 0); CHECK(e.say == SAY_FARE_AFTER);
		here(&f, &e, AT(FARE), PE_ENTER, 0); CHECK(!e.say);
		here(&f, &e, AT(FARE), PE_THING, 0); CHECK(e.say == SAY_FARE_TOWN);
		/* the remote: a sewer one can walk to, another in nearly every game */
		bfs(&w, w.home);
		for (k = 0; k < 40; k++) {
			cc_new(&s, &w, (uint32_t) (1000 + 77 * k)); s.immortal = 0;
			cc_hide(&s, wfd, &w); hidden[k] = s.remote; j = s.remote;
			cc_hide(&s, wfd, &w); CHECK(s.remote == j && j > 0 && j < CC_PRAGA);
			CHECK(pl[j].kind == CC_SEWER && !pl[j].poi && dist[j] != CC_NONE);
			CHECK(cc_poi(&s, &pl[j]) == 0);
			s.place = (uint16_t) j; q = pl[j]; CHECK(cc_poi(&s, &q) == CC_REMOTE);
			s.cab = CCX_REMOTE; CHECK(cc_poi(&s, &q) == 0);
		}
		for (n = k = 0; k < 40; k++) for (j = 0; j < k; j++) n += hidden[k] == hidden[j];
		CHECK(n < 12);
		for (k = 0; k < 2; k++) {
			s.place = 439; cc_cab(&s, wfd, &w, k);
			CHECK(k ? dist[s.place] != CC_NONE && dist[s.place] + 1 >= dist[w.forge] && s.place != w.forge : pl[s.place].poi == CC_ALIEN);
			CHECK(s.from == 439 && !s.stands);
		}
		/* tickets: five stops in a ring */
		s = was; e.arg = 0; CHECK(!ftruncate(f.own, 0));
		s.coins = s.tickets = 0; s.place = 43;
		here(&f, &e, AT(TICKETS), PE_ENTER, 0); CHECK(e.say == SAY_TICKETS);
		here(&f, &e, AT(TICKETS), PE_THING, 0); CHECK(e.say == SAY_TICKETS_POOR && !e.what);
		s.coins = 9;
		here(&f, &e, AT(TICKETS), PE_THING, 0); CHECK(e.say == SAY_TICKETS_ASKS && e.what == PW_ASK);
		e.arg = 1; here(&f, &e, AT(TICKETS), PE_THING, 0); CHECK(e.say == SAY_TICKETS_SOLD && s.coins == 8 && s.tickets == 1);
		for (k = 0; k < 5; k++) {
			e.arg = 3; here(&f, &e, AT(TICKETS), PE_THING, 0);
			CHECK(e.say == (k < 4 ? SAY_TICKETS_SOLD : SAY_TICKETS_FULL) && s.tickets == (k < 4 ? k + 2 : 5) && s.coins == (k < 4 ? 7 - k : 4));
		}
		for (k = 0; k < 5; k++) {
			CHECK(pl[s.place].poi == CC_TICKETS && (k == 0 || s.place != 43));
			e.arg = 0; here(&f, &e, AT(TICKETS), PE_THING, 0); CHECK(e.say == SAY_TICKETS_RIDE && e.what == PW_ASK);
			e.arg = 1; here(&f, &e, AT(TICKETS), PE_THING, 0);
			CHECK((e.say == SAY_TICKETS_GO || e.say == SAY_TICKETS_GO2) && s.tickets == 4 - k);
		}
		CHECK(s.place == 43);
		/* the booth */
		e.arg = 0; s.place = CC_BEAM_OUT; s.mp = 5; n = (int) s.pebbles;
		CHECK(pl[CC_BEAM_OUT].poi == CC_BEAMER && pl[CC_BEAM_IN].poi == CC_BEAMER && CC_BEAM_IN >= CC_PRAGA);
		here(&f, &e, AT(BEAMER), PE_ENTER, 0); CHECK(e.say == SAY_BEAMER);
		for (k = 0; k < 2; k++) {
			e.arg = 0; here(&f, &e, AT(BEAMER), PE_THING, 0); CHECK(e.say == SAY_BEAMER_ASKS && e.what == PW_ASK);
			e.arg = 1; here(&f, &e, AT(BEAMER), PE_THING, 0);
			CHECK(e.say == SAY_BEAMER_1 + k && s.place == (k ? CC_BEAM_OUT : CC_BEAM_IN) && s.mp == 3 - 2 * k);
		}
		CHECK(s.pebbles == (unsigned) n + 1);
		e.arg = 0; here(&f, &e, AT(BEAMER), PE_THING, 0); CHECK(e.say == SAY_BEAMER_TIRED && !e.what);
		s = was; e.arg = 0;
	}
	{	/* the weather: what he left, a memory of rain, an umbrella and its ends */
		CcState was = s;

#define POKE(p, a) (e.arg = (a), here(&f, &e, AT(p), PE_THING, 0))
		for (k = 0; k < 8; k++) {
			CHECK(!ftruncate(f.own, 0));
			s = was; memset(s.pack, 0, sizeof s.pack); s.packed = 0;
			s.weather = s.left = s.shade = 0; s.coins = 1; s.mpmax = 9; s.mp = 1; s.fate = (uint8_t) (k >> 2); e.arg = 0;
			here(&f, &e, AT(XMAS), PE_ENTER, 0); CHECK(e.say == SAY_XMAS);
			here(&f, &e, AT(XMAS), PE_ENTER, 0); CHECK(!e.say);
			POKE(XMAS, 0); CHECK(e.say == SAY_XMAS_ASKS);
			POKE(XMAS, 0); CHECK(e.say == SAY_XMAS_NONE && !s.weather);
			s.left = CCI_BEER + 1; s.pack[CCI_BEER] = CC_FEW;
			POKE(XMAS, 0); CHECK(e.say == SAY_XMAS_FULL && !s.weather && s.pack[CCI_BEER] == CC_FEW);
			s.left = CCI_CAMERA + 1; s.pack[CCI_BEER] = 0;
			POKE(XMAS, 0); CHECK(e.say == SAY_XMAS_GIVES && s.pack[CCI_CAMERA] == 1 && s.packed == 1);
			here(&f, &e, AT(UMBRELLAS), PE_ENTER, 0); CHECK(e.say == SAY_UMB);
			POKE(UMBRELLAS, 0); CHECK(e.say == SAY_UMB_WHY);
			POKE(UMBRELLAS, 0); CHECK(e.say == SAY_UMB_ASKS && !(s.weather & CCW_MADE));
			POKE(XMAS, 0); CHECK(e.say == SAY_XMAS_RAIN && s.weather & CCW_EARS);
			POKE(XMAS, 0); CHECK(e.say == SAY_XMAS_AFTER && s.pack[CCI_CAMERA] == 1);
			here(&f, &e, AT(LITMUS), PE_ENTER, 0); CHECK(e.say == SAY_LITMUS);
			POKE(LITMUS, 0); CHECK(e.say == SAY_LITMUS_RAIN && !e.what);
			POKE(LITMUS, 0); CHECK(e.say == SAY_LITMUS_STUCK);
			here(&f, &e, AT(TRAPIST), PE_ENTER, 0); CHECK(e.say == SAY_TRAP);
			POKE(TRAPIST, 0); CHECK(e.say == SAY_TRAP_WHY && !e.what);
			POKE(TRAPIST, 0); CHECK(e.say == SAY_TRAP_DRY);
			POKE(UMBRELLAS, 0); CHECK(e.say == SAY_UMB_EARS && s.weather & CCW_HAS && !(s.weather & CCW_EARS));
			POKE(UMBRELLAS, 0); CHECK(e.say == SAY_UMB_GIVES);
			POKE(UMBRELLAS, 0); CHECK(e.say == SAY_UMB_AFTER);
			if ((k & 3) == 0) {
				POKE(LITMUS, 0); CHECK(e.what == PW_ASK && e.say == SAY_LITMUS_ASKS);
				POKE(LITMUS, 2); CHECK(e.say == SAY_LITMUS_STUCK && s.weather & CCW_HAS && s.mp == 1);
				POKE(LITMUS, 1); CHECK(e.say == (k ? SAY_LITMUS_TOWN : SAY_LITMUS_RIVER) && s.mp == 9);
				POKE(LITMUS, 0); CHECK(e.say == SAY_LITMUS_AFTER && !e.what);
				/* and it is true: the siren by the river is the first one */
				s.venom = s.immortal = 0;
				here(&f, &e, AT(SIREN + (k ? 1 : 0)), PE_THING, 0); CHECK(e.say == SAY_SIREN_GIVES);
			} else if ((k & 3) == 1) {
				CcPlace q = pl[575];

				CHECK(cc_poi(&s, &q) == CC_TRAPIST);
				POKE(TRAPIST, 0); CHECK(e.what == PW_ASK && e.say == SAY_TRAP_ASKS);
				POKE(TRAPIST, 2); CHECK(e.say == SAY_TRAP_NO && s.coins == 1);
				POKE(TRAPIST, 1); CHECK(e.say == SAY_TRAP_GIVES && s.coins == 6 && cc_poi(&s, &q) == CC_SHELTER);
				POKE(TRAPIST, 0); CHECK(e.say == SAY_TRAP_AFTER && !e.what);
			} else if ((k & 3) == 2) {
				CcPlace q;

				memset(&q, 0, sizeof q); q.poi = CC_BALWAN;
				s.snow = 0; s.steps = 100; here(&f, &e, AT(BALWAN), PE_ENTER, 0);
				s.steps += 115;
				POKE(BALWAN, 0); CHECK(e.what == PW_ASK && e.say == SAY_BALWAN_UMB_ASKS);
				POKE(BALWAN, 2); CHECK(e.say == SAY_BALWAN_2 && s.weather & CCW_HAS);
				POKE(BALWAN, 1); CHECK(e.say == SAY_BALWAN_UMB && s.shade == 2);
				s.steps += 9999;
				POKE(BALWAN, 0); CHECK(e.say == SAY_BALWAN_SHADED && !e.what && cc_poi(&s, &q) == CC_MELT);
			} else {
				int blown = 0;

				for (i = 0; i < 400; i++) {
					s.hp = 9; here(&f, &e, AT(GUST), PE_ENTER, 0);
					blown += e.say == SAY_UMBRELLA_GUST;
					CHECK(!(e.what & PW_FALL) && s.hp == 9);
				}
				CHECK(blown > 20);
			}
			CHECK((k & 3) == 3 || !(s.weather & CCW_HAS));
			POKE(UMBRELLAS, 0); CHECK(e.say == SAY_UMB_AFTER);	/* there is only the one */
		}
		s = was; e.arg = 0;
	}
	{	/* George smells the crystal; his guard, and the first he hit */
		CcState was = s;
		CcPlace door = pl[366], out = pl[9], lamp = pl[222];

		CHECK(!ftruncate(f.own, 0));
		s.george = s.lock = s.zogg = s.cab = 0; e.arg = 0;
		CHECK(cc_poi(&s, &door) == CC_GEORGE && cc_poi(&s, &out) == 0);
		here(&f, &e, AT(GEORGE), PE_ENTER, 0); CHECK(e.say == SAY_GEORGE);
		POKE(GEORGE, 0); CHECK(e.say == SAY_GEORGE_ASKS && !e.what);
		POKE(GEORGE, 0); CHECK(e.say == SAY_GEORGE_HOME);
		here(&f, &e, AT(PICK), PE_ENTER, 0); CHECK(e.say == SAY_PICK);
		here(&f, &e, AT(DANCER), PE_ENTER, 0); CHECK(e.say == SAY_FUNK);
		POKE(DANCER, 0); CHECK(e.what == PW_ASK && e.say == SAY_FUNK_ASKS);	/* nothing to forgive yet */
		POKE(PICK, 0); CHECK(e.say == SAY_PICK_ASKS && s.george == CCY_GUILT);
		POKE(PICK, 0); CHECK(e.say == SAY_PICK_WAITS);
		POKE(DANCER, 0); CHECK(e.say == SAY_FUNK_FORGIVES && !e.what && s.george == (CCY_GUILT | CCY_FORGIVEN));
		for (k = 0; k < 9; k++) { POKE(PICK, 0); CHECK(e.say == SAY_PICK_HINT + k % 3); }
		for (k = 0; k < 3; k++) {
			s.steps = 23; s.hp = s.mp = 1; s.coins = 2;
			s.quest = (uint8_t) (k ? s.quest | CCQ_DIPLOMA : s.quest & ~CCQ_DIPLOMA);
			POKE(DANCER, 2); CHECK(e.say == SAY_FUNK_WATCH && s.hp == 1 && s.steps == 23);
			CHECK(cc_poi(&s, &lamp) == CC_DANCER);
			POKE(DANCER, 1); CHECK(e.say == (k == 1 ? SAY_FUNK_LEADS : SAY_FUNK_DANCE));
			CHECK(s.steps == 46 && s.hp == s.hpmax && s.mp == s.mpmax && s.coins == (k == 1 ? 7 : 2));
			CHECK(cc_poi(&s, &lamp) == 0);
		}
		s.zogg = CCO_GROWN; s.cab = 0;		/* he need not carry it any more */
		POKE(GEORGE, 0); CHECK(e.say == SAY_GEORGE_RUNS && !e.what && s.george & CCY_OUT);
		CHECK(cc_poi(&s, &door) == CC_LABDOOR && cc_poi(&s, &out) == CC_BEGS);
		POKE(GEORGE, 0); CHECK(e.what == PW_SCENE && e.arg == CCS_LAB && !e.say);
		here(&f, &e, AT(GEORGE), PE_ENTER, 0); CHECK(!e.say && !e.what);
		here(&f, &e, AT(BEGS), PE_ENTER, 0); CHECK(e.say == SAY_GEORGE_BEGS);
		here(&f, &e, AT(BEGS), PE_ENTER, 0); CHECK(!e.say);
		s.george |= CCY_DOOM; POKE(BEGS, 0); CHECK(e.say == SAY_GEORGE_WORKS);
		s.george |= CCY_LAB;
		for (k = 0; k < 9; k++) { POKE(PICK, 0); CHECK(e.say >= SAY_PICK_HINT && e.say <= SAY_PICK_AFTER); }
		s = was; e.arg = 0;
	}
	{	/* pigeons: noises, then gossip, and what a loaf does */
		CcState was = s;
		uint8_t told[CC_GOSSIP];
		int round;

		CHECK(!ftruncate(f.own, 0));
		memset(s.pack, 0, sizeof s.pack); s.packed = 0; e.arg = 0;
		s.house = s.gossip = s.facts = s.crumbs = 0; s.fed = 0; s.steps = 1000; s.place = 2010;	/* the sixth noise at 5 */
		here(&f, &e, AT(PARL), PE_ENTER, 0); CHECK(e.say == SAY_PARL_DOOR && !e.what);
		here(&f, &e, AT(PARL), PE_ENTER, 0); CHECK(!e.say);
		POKE(PARL, 0); CHECK(e.what == PW_SCENE && e.arg == CCS_PARL && !e.say);
		for (k = 0; k < 6; k++) {
			s.place = (uint16_t) (2010 + k);
			here(&f, &e, AT(PIGEON), PE_ENTER, 0); CHECK(!e.say && !e.what);
			for (n = 0; n < 2; n++) { POKE(PIGEON, 0); CHECK(e.say == SAY_PIG_NOISE1 + s.place % 6 && !e.what); }
		}
		CHECK(CC_PUT(&s, CCI_BREAD));
		POKE(PIGEON, 0); CHECK(e.say == SAY_PIG_ASKS && e.what == PW_ASK);
		POKE(PIGEON, 2); CHECK(e.say == SAY_PIG_NOISE1 + s.place % 6 && s.packed == 1 && !e.what);
		s.frozen = CCI_BREAD + 1; POKE(PIGEON, 0); CHECK(!e.what); s.frozen = 0;
		POKE(PIGEON, 1); CHECK(e.say == SAY_PIG_FED_DUMB && !s.packed && !e.what && s.fed == 1001);
		s.house = CCP_FLOOR; s.fed = 0;
		here(&f, &e, AT(PARL), PE_ENTER, 0); CHECK(e.say == SAY_PARL_DOOR_KNOWN);
		here(&f, &e, AT(PARL), PE_ENTER, 0); CHECK(!e.say);
		/* every piece once before one comes again, in both walks */
		for (round = 0; round < 2; round++) {
			int all = round ? CC_FACTS : CC_GOSSIP;

			memset(told, 0, sizeof told);
			s.fed = round ? CC_NOW(&s) : 0;
			for (k = 0; k < all; k++) {
				s.place = (uint16_t) (7 * k);
				here(&f, &e, AT(PIGEON), PE_ENTER, 0);
				POKE(PIGEON, 0); CHECK(e.what == PW_MORE && e.say == SAY_PIG_NAME1 + CC_BIRD(&s));
				POKE(PIGEON, 0); CHECK(!e.what);
				POKE(PIGEON, 0);
				CHECK(e.say >= CC_PAIR && (e.say >> 8 & 15) == s.place % 12 && (e.say & 0xFF) < CC_GOSSIP && !e.what);
				CHECK(!round || (e.say & 0xFF) < 35 || (e.say & 0xFF) >= 50);
				told[e.say & 0xFF]++;
				POKE(PIGEON, 0); CHECK(e.say >= SAY_PIG_AGAIN1 && e.say <= SAY_PIG_AGAIN3);
			}
			for (k = 0; k < CC_GOSSIP; k++) CHECK(told[k] == (!round || k < 35 || k >= 50));
		}
		{	/* 25 birds: each knows whether it has seen Loti, and who has last */
			CcState now = s;
			int had[CC_BIRDS] = { 0 }, last = 0, b, kinds = 0;

			memset(s.birds, 0, sizeof s.birds); s.bird = 0;
			for (k = 0; k < 2000; k++) {
				s.place = (uint16_t) (cc_roll(&s, w.places) % w.places); s.steps += (uint16_t) (k % 9 * 23);
				if (k == 1000) { s.house = 0; }		/* they see him also when he does not understand */
				if (k == 1100) { s.house = CCP_FLOOR; }
				b = (int) CC_BIRD(&s);
				here(&f, &e, AT(PIGEON), PE_ENTER, 0); CHECK(!e.say && s.bird == b + 1);
				if (s.house) {
					POKE(PIGEON, 0); CHECK(e.say == SAY_PIG_NAME1 + b && e.what == PW_MORE);
					POKE(PIGEON, 0); CHECK(!e.what);
					n = !last ? 1 : last == b + 1 ? 2 : had[b] ? 4 : 8;
					kinds |= n;
					CHECK(e.say == (n == 1 ? SAY_PIG_FIRST : n == 2 ? SAY_PIG_SAME :
						(int) (CC_PAIR | (n == 4 ? 13 : 12) << 8 | (CC_GOSSIP + last - 1))));
				}
				had[b] = 1; last = b + 1;
			}
			CHECK(kinds == 15 && s.birds[0] == 255 && s.birds[1] == 255 && s.birds[2] == 255 && s.birds[3] == 1);
			s = now;
			here(&f, &e, AT(PIGEON), PE_ENTER, 0); for (k = 0; k < 3; k++) POKE(PIGEON, 0);
			s = now;
		}
		s.steps += CC_LATER - 1; CHECK(CC_SINCE(&s, s.fed) < CC_LATER);
		s.steps++; CHECK(CC_SINCE(&s, s.fed) >= CC_LATER);
		for (k = 0; k < 11; k++) {
			CHECK(CC_PUT(&s, CCI_BREAD)); s.steps += 200;
			POKE(PIGEON, 0); CHECK(e.what == PW_ASK);
			POKE(PIGEON, 1); CHECK(e.what == PW_MORE && e.say == SAY_PIG_FED1 + k % 5 && !s.packed);
			POKE(PIGEON, 0); CHECK(!e.what && e.say >= CC_PAIR && ((e.say & 0xFF) < 35 || (e.say & 0xFF) >= 50));
			POKE(PIGEON, 0); CHECK(e.say >= SAY_PIG_AGAIN1 && e.say <= SAY_PIG_AGAIN3 && !e.what);
		}
		s.acts = CCA_LAW; CHECK(CC_PUT(&s, CCI_BREAD));		/* a crumb is not a loaf */
		for (k = 0; k < 3; k++) { POKE(PIGEON, 0); POKE(PIGEON, 1); CHECK(e.what == PW_MORE && s.packed == 1); POKE(PIGEON, 0); }
		CHECK(CC_TAKE(&s, CCI_BREAD));
		s.steps = 0xFFFF; CHECK(CC_NOW(&s) == 1); s.steps += 5; s.fed = 1; CHECK(CC_SINCE(&s, s.fed) == 4);	/* one step lost */
		s = was; e.arg = 0;
	}
	{	/* the President of the Crows, the boar who asks, the kitchens */
		CcState was = s;

		CHECK(!ftruncate(f.own, 0));
		memset(s.pack, 0, sizeof s.pack); s.packed = 0; e.arg = 0;
		s.house = s.acts = s.lettuce = s.venom = s.curious = 0; s.steps = 1000; s.pebbles = 0; s.coins = 0;
		here(&f, &e, AT(PRES), PE_ENTER, 0); CHECK(e.say == SAY_PRES_NOISE);
		here(&f, &e, AT(PRES), PE_ENTER, 0); CHECK(!e.say);
		POKE(PRES, 0); CHECK(e.say == SAY_PRES_NOISE && !e.what);
		here(&f, &e, AT(ASKING), PE_ENTER, 0); CHECK(e.say == SAY_SOK_NOISE);
		POKE(ASKING, 0); CHECK(e.say == SAY_SOK_NOISE && !e.what);
		s.house = CCP_FLOOR;
		here(&f, &e, AT(PRES), PE_ENTER, 0); CHECK(e.say == SAY_PRES);
		here(&f, &e, AT(PRES), PE_ENTER, 0); CHECK(!e.say);
		POKE(PRES, 0); CHECK(e.say == SAY_PRES_WAITS);
		POKE(PRES, 0); CHECK(e.say == SAY_PRES_BIRDS);
		s.acts = CCA_HAS;
		POKE(PRES, 0); CHECK(e.say == SAY_PRES_READS && !e.what);
		POKE(PRES, 0); CHECK(e.say == SAY_PRES_NOSEAL && !e.what);
		s.pebbles = 1;
		POKE(PRES, 0); CHECK(e.say == SAY_PRES_SEAL_ASKS && e.what == PW_ASK);
		POKE(PRES, 2); CHECK(e.say == SAY_PRES_NOSEAL && s.pebbles == 1);
		POKE(PRES, 1); CHECK(e.say == SAY_PRES_SIGNS && e.what == PW_MORE && !s.pebbles && s.acts == (CCA_HAS | CCA_SIGNED));
		POKE(PRES, 0); CHECK(e.say == SAY_PRES_GIVES && !e.what);
		s.acts = CCA_LAW;
		POKE(PRES, 0); CHECK(e.say == SAY_PRES_LAW);
		POKE(PRES, 0); CHECK(e.say == SAY_PRES_FIVE);
		for (n = 1; n < 3; n++) {
			CHECK(!ftruncate(f.own, 0)); s.pebbles = 0xFFFE;
			here(&f, &e, AT(ASKING), PE_ENTER, 0); CHECK(e.say == SAY_SOK);
			POKE(ASKING, 0); CHECK(e.say == SAY_SOK_ASKS && e.what == PW_ASK);
			if (n == 1) { s.pack[CCI_DANDELION] = CC_FEW; POKE(ASKING, 1); CHECK(e.say == SAY_PACK_FULL); s.pack[CCI_DANDELION] = 0; }
			POKE(ASKING, n); CHECK(e.say == (n == 1 ? SAY_SOK_GUEST : SAY_SOK_HOST) && !e.what);
			CHECK(s.packed == 1 && s.pack[CCI_DANDELION] == 1 && s.curious == n - 1);
			for (k = 0; k < 7; k++) {
				POKE(ASKING, 0); CHECK(e.say == SAY_SOK_Q1 + k % 5 && e.what == PW_MORE && s.pebbles == 0xFFFF);
				POKE(ASKING, 0); CHECK(e.say == SAY_SOK_DIGS && !e.what);
				s.steps += CC_LATER - 1;
				POKE(ASKING, 0); CHECK(e.say == SAY_SOK_THINKS);
				s.steps++;
			}
			if (n == 1) s.packed = 1;
		}
		CHECK(!ftruncate(f.own, 0));
		here(&f, &e, AT(BOGNA), PE_ENTER, 0); CHECK(e.say == SAY_CUTLET);
		POKE(BOGNA, 0); CHECK(e.say == SAY_CUTLET_BROKE);
		s.coins = 3; s.hp = s.mp = 1;
		POKE(BOGNA, 0); CHECK(e.say == SAY_CUTLET_ASKS && e.what == PW_ASK);
		POKE(BOGNA, 2); CHECK(!e.say && !e.what && s.coins == 3);
		POKE(BOGNA, 1); CHECK(e.say == SAY_CUTLET_EATS && e.what == PW_MORE && s.coins == 2 && s.hp == s.hpmax);
		POKE(BOGNA, 0); CHECK(e.say == SAY_CUTLET_WHO && !e.what);
		POKE(BOGNA, 1); POKE(BOGNA, 0); CHECK(e.say == SAY_CUTLET_BOAR && s.coins == 1);
		here(&f, &e, AT(TADEK), PE_ENTER, 0); CHECK(e.say == SAY_OAT && e.what == PW_MORE);
		POKE(TADEK, 0); CHECK(e.say == SAY_OAT_CARD && !e.what);
		POKE(TADEK, 0); CHECK(e.say == SAY_OAT_ASKS && e.what == PW_ASK);
		POKE(TADEK, 1); CHECK(e.say == SAY_OAT_EATS && e.what == PW_MORE && !s.coins && s.mp == s.mpmax);
		POKE(TADEK, 0); CHECK(e.say == SAY_OAT_REPLY && !e.what);
		POKE(TADEK, 0); CHECK(e.say == SAY_OAT_BROKE);
		here(&f, &e, AT(KUBA), PE_ENTER, 0); CHECK(e.say == SAY_LEAVES);
		s.pebbles = 3; s.lettuce = 1; s.packed = s.pack[CCI_DANDELION] = 1;
		for (k = 0; k < 3; k++) {		/* flowers, then lettuce, then pebbles */
			s.hp = 1; s.venom = 5;
			POKE(KUBA, 0); CHECK(e.say == (k < 2 ? SAY_LEAVES_GREEN_ASKS : SAY_LEAVES_ASKS) && e.what == PW_ASK);
			POKE(KUBA, 2); CHECK(!e.say && s.venom == 5);
			POKE(KUBA, 1); CHECK(e.say == (k < 2 ? SAY_LEAVES_GREEN : SAY_LEAVES_EATS) && !s.venom && s.hp == 6);
			if (k < 2) { CHECK(e.what == PW_MORE); POKE(KUBA, 0); CHECK(e.say == SAY_LEAVES_EATS && !e.what); }
			CHECK(!s.packed && s.lettuce == (k == 0) && s.pebbles == (k < 2 ? 3 : 0));
		}
		POKE(KUBA, 0); CHECK(e.say == SAY_LEAVES_POOR && !e.what);
		here(&f, &e, AT(BRONKA), PE_ENTER, 0); CHECK(e.say == SAY_LOW && e.what == PW_MORE);
		POKE(BRONKA, 0); CHECK(e.say == SAY_LOW_1 && !e.what);
		for (k = 0; k < 3; k++) {		/* pays, has nothing, need not */
			s.hp = 1; s.pebbles = k == 1 ? 1 : 2; s.acts = k == 2 ? CCA_LAW : 0;
			if (k == 0) {
				POKE(BRONKA, 0); CHECK(e.say == SAY_LOW_ASKS && e.what == PW_ASK);
				POKE(BRONKA, 2); CHECK(!e.say && s.hp == 1 && s.pebbles == 2);
				POKE(BRONKA, 1); CHECK(e.say == SAY_LOW_EATS && !e.what && s.pebbles == 0);
			} else {
				POKE(BRONKA, 0); CHECK(e.say == (k == 1 ? SAY_LOW_POOR : SAY_LOW_LAW) && e.what == PW_MORE && s.pebbles == k);
				POKE(BRONKA, 0); CHECK(e.say == SAY_LOW_EATS && !e.what);
			}
			CHECK(s.hp == 6);
			s.steps += CC_LATER - 1;
			POKE(BRONKA, 0); CHECK(e.say == SAY_LOW_LATER && s.hp == 6);
			s.steps++;
		}
		s = was; e.arg = 0;
	}
	{	/* they say: every way through it, with the pieces themselves.  Nothing comes
		 * back, nobody is stuck, and five ends are not one */
		CcState was = s;
		int cast, angel, way, next, ends, all_ends = 0, ways = 0, steps = 0, there, p, a, j, paths[64];
		static const uint8_t may[3] = { 0, 1 << 1 | 1 << 2 | 1 << 4 | 1 << 5, 1 << 1 | 1 << 2 | 1 << 3 };

		for (cast = 0; cast < 64; cast++) for (angel = CCG_SLEPT; angel <= CCG_NOSTALGIA; angel++) {
			memset(paths, 0, sizeof paths);
			paths[0] = 1; ends = 0;
			for (j = 0; j < 5 * 64; j++) {	/* by stages: 0 before 1 and so on */
				way = j % 64;
				if ((way & 7) != j / 64 || !paths[way]) continue;
				s = was; s.cast = (uint8_t) cast; s.angel = (uint8_t) angel; s.way = (uint8_t) way;
				/* who is there */
				for (n = there = 0; n < 15; n++) {
					CcPlace q;
					memset(&q, 0, sizeof q); q.poi = (uint8_t) (CC_WAL + n);
					if (cc_poi(&s, &q)) there |= 1 << n;
				}
#define COUNT(from, to) __builtin_popcount((unsigned) there >> (from) & ((1U << ((to) - (from) + 1)) - 1))
				CHECK(COUNT(0, 2) == 1 && COUNT(3, 6) == ((way & 7) < 2 ? 2 : 1) && COUNT(7, 7) == ((way & 7) >= 2) &&
				      COUNT(8, 12) == ((way & 7) >= 3) && COUNT(13, 14) == 1);
				for (n = CC_SLAB, a = 0; n < CC_PAF; n++) {
					CcPlace q;
					memset(&q, 0, sizeof q); q.poi = (uint8_t) n; a += cc_poi(&s, &q) != 0;
				}
				CHECK(a == (CC_END(&s) == CCE_LEGEND));
				if (CC_STAGE(&s) == 4) {
					ends |= 1 << CC_END(&s); ways += paths[way];
				}
				for (next = p = 0; p < 15; p++) for (a = 0; a < 3; a++) {
					CHECK(!ftruncate(f.own, 0));
					s = was; s.cast = (uint8_t) cast; s.angel = (uint8_t) angel; s.way = (uint8_t) way;
					s.hp = s.mp = 5; s.mpmax = 12;
					e.arg = 0; here(&f, &e, AT(WAYO + p), PE_ENTER, 0);
					CHECK(s.way == way && (there >> p & 1 ? e.say != 0 : !e.say || (e.say == SAY_WAY_GONE && (way & 7) >= 2)));
					for (i = 0; i < 4 && s.way == way; i++) {
						POKE(WAYO + p, 0);
						CHECK(there >> p & 1 ? e.say != 0 : !e.say);
						if (e.what & PW_ASK) {
							CHECK(s.way == way && !(e.what & ~PW_ASK));
							if (a) POKE(WAYO + p, a);
							break;
						}
					}
					if (s.way == way) continue;
					steps++;
					CHECK(there >> p & 1 && CC_STAGE(&s) == (way & 7) + 1);	/* so there is no loop */
					next++;
					if (a == 0 || !(e.arg == 0)) paths[s.way] += a == 0 ? 0 : paths[way];
					if (a == 0) paths[s.way] = paths[way];
				}
				CHECK((next > 0) == ((way & 7) < 4));		/* and nobody is stuck */
			}
			CHECK((ends & ~may[angel]) == 0 && (ends & (1 << CCE_DENIAL)) && __builtin_popcount((unsigned) ends) >= 3);
			all_ends |= ends;
		}
		CHECK(all_ends == 62);
		printf("ways: %d steps between the stages, %d ways to an end\n", steps, ways);
		/* each end leaves its own mark, once; telling is for good */
		for (k = 1; k <= 5; k++) {
			static const uint8_t told[6] = { 0, 0, 1, 2, 3, 3 };

			CHECK(!ftruncate(f.own, 0));
			s = was; s.cast = 0; s.mpmax = 12; s.mp = 12; s.coins = 1; s.pebbles = 9; s.lettuce = 0; s.tickets = 0; s.acts = 0;
			memset(s.pack, 0, sizeof s.pack);
			s.way = (uint8_t) (3 | told[k] << 3 | (k == 1 || k == 3 || k == 4 ? CCV_ME : 0));
			CHECK(CC_FATE(&s) == k && !CC_END(&s));
			here(&f, &e, AT(WAYE + k - 1), PE_ENTER, 0); CHECK(e.say == SAY_PASTE + 6 * (k - 1));
			POKE(WAYE + k - 1, 0); CHECK(e.say == SAY_PASTE_ASKS + 6 * (k - 1) && e.what == PW_ASK);
			POKE(WAYE + k - 1, 2); CHECK(!e.say && !CC_END(&s));
			for (n = 0; n < 5; n++) {
				POKE(WAYE + k - 1, n == 0);
				CHECK(e.say == SAY_PASTE_1 + 6 * (k - 1) + (n < 3 ? n : 3) && e.what == (n < 2 ? PW_MORE : 0));
				CHECK(CC_END(&s) == k && s.mpmax == (k == 1 ? 7 : k == 3 ? 17 : 12) && s.mp == (k == 1 ? 7 : 12));
				CHECK(CC_IS_FACT(&s) == (k == 1) && CC_IS_DENIAL(&s) == (k == 2) && CC_IS_LEGEND(&s) == (k == 3));
			}
			n = s.mp; e.arg = 0; here(&f, &e, AT(CAMERA), PE_ENTER, 0); CHECK(s.mp == (k == 2 ? n : n - 1));
			for (n = i = 0; i < 2000; i++) n += cc_pebble(&s, &pl[w.home]) != 0;
			CHECK((n == 0) == (k == 5));
			s.pebbles = 9;
			here(&f, &e, AT(BOGNA), PE_ENTER, 0); POKE(BOGNA, 0); CHECK(e.say == (k == 3 ? SAY_CUTLET_BROKE : SAY_CUTLET_ASKS));
			s.coins = 2; POKE(BOGNA, 0); CHECK(e.say == (k == 3 ? SAY_CUTLET_ASKS2 : SAY_CUTLET_ASKS));
			POKE(BOGNA, 1); CHECK(s.coins == (k == 3 ? 0 : 1));
			here(&f, &e, AT(KUBA), PE_ENTER, 0); POKE(KUBA, 0); POKE(KUBA, 1); CHECK(s.pebbles == (k == 3 ? 5 : 6));
			s.coins = 0; s.place = 43; here(&f, &e, AT(TICKETS), PE_ENTER, 0); POKE(TICKETS, 0);
			CHECK(k == 1 ? e.say == SAY_TICKETS_FACT && e.what == PW_ASK : e.say == SAY_TICKETS_POOR);
			if (k == 1) {
				POKE(TICKETS, 2); CHECK(s.place == 43 && !e.say);
				POKE(TICKETS, 1); CHECK(s.place == CC_NEXT_STOP(43) && e.say == SAY_TICKETS_FREE && !s.tickets);
			}
			if (k == 3) for (n = 0; n < 3; n++) {
				s.cast = (uint8_t) n; s.place = (uint16_t) CC_SLAB_AT(n);
				CHECK(pl[s.place].poi == CC_SLAB + n);
				CHECK(!ftruncate(f.own, 0));
				here(&f, &e, AT(SLAB), PE_ENTER, 0); CHECK(e.say == SAY_ENGR_2);
				POKE(SLAB, 0); CHECK(e.say == SAY_WAY_SLAB); POKE(SLAB, 0); CHECK(e.say == SAY_ENGR_2);
			}
		}
		/* Pafnucy: a coin, a beer, or fists; and he does not begin with Nostalgia */
		for (k = 0; k < 2; k++) {
			CcPlace q;
			CHECK(!ftruncate(f.own, 0));
			memset(&q, 0, sizeof q); q.poi = (uint8_t) (CC_PAF + k);
			s = was; s.cast = (uint8_t) (k << 5); s.place = (uint16_t) CC_PAF_AT(k); s.paf = 0; s.steps = k ? 65500 : 1000;
			s.angel = CCG_SLEPT; s.coins = 1; s.hp = 5; memset(s.pack, 0, sizeof s.pack); s.packed = 0; s.frozen = 0;
			CHECK(pl[s.place].poi == CC_PAF + k && cc_poi(&s, &q));
			e.arg = 0; here(&f, &e, AT(PAF), PE_ENTER, 0); CHECK(e.say == SAY_PAF_ASKS && e.what == PW_ASK);
			e.arg = 1; here(&f, &e, AT(PAF), PE_ENTER, 0); CHECK(e.say == SAY_PAF_COIN && !e.what && !s.coins && !cc_poi(&s, &q));
			for (n = 0; !cc_poi(&s, &q) && n < 200; n++) { POKE(PAF, 0); CHECK(!e.say); s.steps++; }
			CHECK(n == 46);
			POKE(PAF, 0); CHECK(e.say == SAY_PAF_POOR && e.what == PW_FIGHT && e.being == CC_PAFNUCY && !cc_poi(&s, &q));
			s.steps += 23; CHECK(cc_poi(&s, &q)); CC_PUT(&s, CCI_BEER);
			POKE(PAF, 0); CHECK(e.say == SAY_PAF_BEER_ONLY && e.what == PW_ASK);
			s.coins = 1; POKE(PAF, 0); CHECK(e.say == SAY_PAF_BEER_ASKS);
			POKE(PAF, 2); CHECK(e.say == SAY_PAF_ANGRY && e.what == PW_FIGHT && s.coins == 1 && s.pack[CCI_BEER] == 1);
			s.steps += 23; POKE(PAF, 0); POKE(PAF, 3);
			CHECK(e.say == SAY_PAF_BEER && s.hp == 10 && !s.pack[CCI_BEER] && !s.packed && s.coins == 1 && !e.what);
			s.steps += 114; CHECK(!cc_poi(&s, &q)); s.steps++; CHECK(cc_poi(&s, &q));
			/* the answer alone does not hold him, only the skill in use */
			s.angel = CCG_NOSTALGIA; e.arg = 0; memset(s.worn, 0, sizeof s.worn);
			here(&f, &e, AT(PAF), PE_ENTER, 0); CHECK(e.say == SAY_PAF_ASKS && e.what == PW_ASK);
			s.worn[0] = CC_NOST; e.arg = 0;
			here(&f, &e, AT(PAF), PE_ENTER, 0); CHECK(e.say == SAY_PAF_QUIET && !e.what);
			here(&f, &e, AT(PAF), PE_ENTER, 0); CHECK(!e.say && !e.what);
			POKE(PAF, 0); CHECK(e.what == PW_ASK);
			/* cigarettes: without a light he goes to look for one; a lighter alone is nothing to
			 * him; with both he is content for good, and never hits again */
			s.angel = CCG_SLEPT; s.worn[0] = 0; s.coins = 0; s.mp = 1; s.mpmax = 9; s.smokes = CCZ_PACKET; CC_PUT(&s, CCI_BEER);
			POKE(PAF, 0); CHECK(e.say == SAY_PAF_SMOKE_ASKS && e.what == PW_ASK && s.smokes == CCZ_PACKET);
			POKE(PAF, 2); CHECK(e.say == SAY_PAF_ANGRY && e.what == PW_FIGHT && s.smokes == CCZ_PACKET);
			s.steps += 23; POKE(PAF, 1);
			CHECK(e.say == SAY_PAF_UNLIT && !e.what && !s.smokes && s.mp == 1 && s.pack[CCI_BEER] == 1 && !cc_poi(&s, &q));
			s.steps += 114; CHECK(!cc_poi(&s, &q)); s.steps++; CHECK(cc_poi(&s, &q));
			(void) CC_TAKE(&s, CCI_BEER);
			s.smokes = CCZ_LIGHTER; POKE(PAF, 0); CHECK(e.say == SAY_PAF_POOR && e.what == PW_FIGHT && s.smokes == CCZ_LIGHTER);
			s.steps += 23; s.smokes |= CCZ_PACKET; POKE(PAF, 0); CHECK(e.say == SAY_PAF_SMOKE_ASKS);
			POKE(PAF, 1); CHECK(e.say == SAY_PAF_LIT && !e.what && s.smokes == (CCZ_LIGHTER | CCZ_PEACE) && s.mp == 9 && cc_poi(&s, &q));
			for (n = 0; n < 50; n++) {
				e.arg = 0; here(&f, &e, AT(PAF), PE_ENTER, 0); CHECK(!e.say && !e.what);
				POKE(PAF, n % 4); CHECK(e.say == SAY_PAF_PEACE && !e.what && cc_poi(&s, &q));
				s.steps += 23;
			}
			s.cast ^= 32; CHECK(!cc_poi(&s, &q));
		}
		{	/* Wartosz Balaszek: each question gets its answer, no sense and no reward */
			CcState was;
			int heard = 0, pair;

			s.place = 231;
			e.arg = 0; here(&f, &e, AT(BAL), PE_ENTER, 0); CHECK(e.say == SAY_BAL && !e.what);
			here(&f, &e, AT(BAL), PE_ENTER, 0); CHECK(!e.say && !e.what);
			for (n = 0; n < 60; n++) {
				POKE(BAL, 0); CHECK(e.what == PW_ASK && e.say >= SAY_BAL_ASKS_1 && e.say < SAY_BAL_ASKS_1 + 5);
				pair = e.say - SAY_BAL_ASKS_1;
				was = s;
				POKE(BAL, 1 + n % 2); CHECK(e.what == PW_MORE && e.say == SAY_BAL_1 + (pair + n % 2) % 5);
				heard |= 1 << (e.say - SAY_BAL_1);
				POKE(BAL, 0); CHECK(!e.what && e.say == SAY_BAL_SENSE);
				CHECK(!memcmp(&s, &was, sizeof s));
			}
			CHECK(heard == 31);
			s.pack[CCI_BEER] = 1; s.packed++; was = s;	/* the beer, and nothing */
			POKE(BAL, 0); CHECK(e.what == PW_ASK && e.say >= SAY_BAL_ASKS_1 + 5 && e.say < SAY_BAL_ASKS_1 + 10);
			POKE(BAL, 3); CHECK(!e.what && e.say == SAY_BAL_BEER && !s.pack[CCI_BEER]);
			CHECK(s.empties == was.empties + 1); was.empties++; was.pack[CCI_BEER]--; was.packed--; was.seed = s.seed; CHECK(!memcmp(&s, &was, sizeof s));
			POKE(BAL, 0); CHECK(e.what == PW_ASK && e.say < SAY_BAL_ASKS_1 + 5);
		}
		s = was; e.arg = 0; e.what = 0;
	}
	{	/* between two sequels, and the rest of the courtyard */
		CcState was = s;
		CcPlace q;
		int two, a, m, i, n;
		uint32_t t;

#define THERE(k) (memset(&q, 0, sizeof q), q.poi = (k), cc_poi(&s, &q) == (k))
#define AFRESH() do { CHECK(!ftruncate(f.own, 0)); s = was; s.yard = s.bikes = s.told = s.box = s.bear = 0; s.steps = 1150; \
	s.remote = 0; s.pebbles = 0; s.coins = 0; s.dollars = 0; s.favour = 0; s.hp = s.hpmax; memset(s.pack, 0, sizeof s.pack); s.packed = 0; e.arg = 0; } while (0)
		/* the plumber: over the river and back, a coin each time */
		AFRESH(); s.place = CC_PLUMB_IN; s.coins = 2;
		here(&f, &e, AT(PLUMB), PE_ENTER, 0); CHECK(e.say == SAY_PLUMB);
		s.place = CC_PLUMB_IN; e.arg = 0; here(&f, &e, AT(PLUMB), PE_THING, 0); CHECK(e.say == SAY_PLUMB_ASKS && e.what == PW_ASK);
		for (i = 0; i < 4; i++) { e.arg = 2; here(&f, &e, AT(PLUMB), PE_THING, 0); CHECK(e.say == SAY_PLUMB_1 + i % 3 && s.coins == 2 && s.place == CC_PLUMB_IN); }
		e.arg = 1; here(&f, &e, AT(PLUMB), PE_THING, 0); CHECK(e.say == SAY_PLUMB_GO && s.coins == 1 && s.place == CC_PLUMB_OUT && s.from == CC_PLUMB_IN);
		e.arg = 1; here(&f, &e, AT(PLUMB), PE_THING, 0); CHECK(e.say == SAY_PLUMB_GO && !s.coins && s.place == CC_PLUMB_IN);
		e.arg = 1; here(&f, &e, AT(PLUMB), PE_THING, 0); CHECK(e.say == SAY_PLUMB_BROKE && s.place == CC_PLUMB_IN);
		CHECK(CC_PLUMB_OUT > CC_PRAGA && CC_PLUMB_OUT < CC_WILANOW && pl[CC_PLUMB_IN].poi == CC_PLUMB && pl[CC_PLUMB_OUT].poi == CC_PLUMB);
		/* where the remote lies there is no plumber yet */
		s.remote = CC_PLUMB_IN; s.cab &= (uint8_t) ~CCX_REMOTE; e.arg = 0; here(&f, &e, AT(PLUMB), PE_THING, 0); CHECK(!e.say && !e.what);
		/* dots: only five are a meal, once in 23 steps */
		AFRESH(); here(&f, &e, AT(CHOMP), PE_ENTER, 0); CHECK(e.say == SAY_CHOMP);
		POKE(CHOMP, 0); CHECK(e.say == SAY_CHOMP_1); s.pebbles = 4; POKE(CHOMP, 0); CHECK(e.say == SAY_CHOMP_POOR && s.pebbles == 4);
		s.pebbles = 11; POKE(CHOMP, 0); CHECK(e.say == SAY_CHOMP_ASKS && e.what == PW_ASK);
		POKE(CHOMP, 1); CHECK(e.say == SAY_CHOMP_EATS && s.pebbles == 6 && s.favour == CCF_UNSEEN && s.favour_left == 23);
		POKE(CHOMP, 0); CHECK(e.say == SAY_CHOMP_2 && !e.what); POKE(CHOMP, 0); CHECK(e.say == SAY_CHOMP_AFTER);
		s.steps += 23; POKE(CHOMP, 0); CHECK(e.say == SAY_CHOMP_ASKS);
		/* the seed has the goat or the agent, never both */
		for (two = 0; two < 2; two++) for (t = 0; t < 230; t++) {
			AFRESH(); s.cast = (uint8_t) (two << 7); s.steps = t;
			CHECK(THERE(CC_AGENT) == two && THERE(CC_GOAT) == (!two && t / 23 % 5 < 2));
			here(&f, &e, AT(GOAT), PE_ENTER, 0); CHECK((e.say == SAY_GOAT) == THERE(CC_GOAT) && (e.say || !THERE(CC_GOAT)));
			here(&f, &e, AT(AGENT), PE_ENTER, 0); CHECK((e.say == SAY_AGENT) == two);
		}
		AFRESH(); s.cast = 0; here(&f, &e, AT(GOAT), PE_ENTER, 0);
		for (i = 0; i < 6; i++) { POKE(GOAT, 0); CHECK(e.say == SAY_GOAT_1 + i % 3); }
		s.bear = CCM_MET; for (i = 0; i < 8; i++) { POKE(GOAT, 0); CHECK(e.say == SAY_GOAT_1 + i % 4); }
		s.box = CCB_LODZ; POKE(GOAT, 0); CHECK(e.say == SAY_GOAT_TICKET && s.box == CCB_LODZ);
		s.box = 0; s.bear |= CCM_HOME; POKE(GOAT, 0); CHECK(e.say == SAY_GOAT_GONE);
		for (i = 0; i < 6; i++) { POKE(GOAT, 0); CHECK(e.say == SAY_GOAT_1 + i % 3); }
		/* the agent: password, Krysia, one dollar a game */
		AFRESH(); s.cast = 0x80; here(&f, &e, AT(KRYSIA), PE_ENTER, 0);
		POKE(KRYSIA, 0); CHECK(e.say != SAY_KRYSIA_SPY);
		here(&f, &e, AT(AGENT), PE_ENTER, 0); POKE(AGENT, 0); CHECK(e.say == SAY_AGENT_PASS && s.yard == CCJ_PASS);
		POKE(AGENT, 0); CHECK(e.say == SAY_AGENT_WAITS); POKE(AGENT, 0); CHECK(e.say == SAY_AGENT_GOAT); POKE(AGENT, 0); CHECK(e.say == SAY_AGENT_PASS);
		POKE(KRYSIA, 0); CHECK(e.say == SAY_KRYSIA_SPY && s.yard & CCJ_SIGN); POKE(KRYSIA, 0); CHECK(e.say != SAY_KRYSIA_SPY);
		POKE(AGENT, 0); CHECK(e.say == SAY_AGENT_SIGN && e.what == PW_MORE && !s.dollars);
		POKE(AGENT, 0); CHECK(e.say == SAY_AGENT_GIVES && !e.what && s.dollars == 1);
		for (i = 0; i < 5; i++) { POKE(AGENT, 0); CHECK(e.say == SAY_AGENT_AFTER && s.dollars == 1); }
		/* the feather: his or Pawel's, and the other one is gone for good */
		for (m = 0; m < 2; m++) {
			AFRESH(); s.told = CCT_PAWEL; CHECK(THERE(CC_GERALD) && THERE(CC_PAWEL));
			here(&f, &e, AT(GERALD), PE_ENTER, 0); CHECK(e.say == SAY_GERALD);
			for (i = 0; i < 4; i++) { POKE(GERALD, 0); CHECK(e.say == SAY_GERALD_1 + i % 3 && !e.what); }
			here(&f, &e, AT(HENIEK), PE_ENTER, 0); POKE(HENIEK, 0); CHECK(e.say == SAY_HENIEK_STAR && s.box & CCB_FEATHER);
			POKE(HENIEK, 0);
			POKE(GERALD, 0); CHECK(e.say == SAY_GERALD_ASKS && e.what == PW_ASK);
			POKE(GERALD, 2); CHECK(s.box & CCB_FEATHER && !s.coins);
			if (m) {
				POKE(GERALD, 1); CHECK(e.say == SAY_GERALD_PAYS && s.coins == 5 && !(s.box & CCB_FEATHER));
				CHECK(THERE(CC_GERALD) && !THERE(CC_PAWEL));
				for (n = i = 0; i < 8; i++) { POKE(GERALD, 0); CHECK(e.say && !e.what); n += e.say == SAY_GERALD_AFTER; }
				CHECK(n == 2 && s.coins == 5);
				here(&f, &e, AT(PAWEL), PE_ENTER, 0); CHECK(!e.say); POKE(PAWEL, 0); CHECK(!e.say && !e.what);
			} else {
				here(&f, &e, AT(PAWEL), PE_ENTER, 0); POKE(PAWEL, 0); CHECK(e.say == SAY_PAWEL_GETS);
				CHECK(!THERE(CC_GERALD) && THERE(CC_PAWEL));
				POKE(GERALD, 0); CHECK(!e.say && !e.what);
			}
			for (i = 0; i < 6; i++) { POKE(HENIEK, 0); CHECK(!(s.box & CCB_FEATHER)); }
		}
		/* the carpet and the Fiat take two of life, never the last, and rest 115 steps */
		for (a = 0; a < 2; a++) {
			AFRESH(); s.hp = 4; s.place = 823; here(&f, &e, AT(a ? MIETEK : ZENON), PE_ENTER, 0);
			for (i = 0; i < 3; i++) {
				uint16_t pl0 = AT(a ? MIETEK : ZENON);
				e.arg = 0; here(&f, &e, pl0, PE_THING, 0); CHECK(e.what == PW_ASK);
				e.arg = 1; here(&f, &e, pl0, PE_THING, 0); CHECK(e.say == (a ? SAY_MIETEK_RIDE : SAY_ZENON_GIVES) && s.hp == (i ? 1 : 2));
				CHECK(a ? s.place == CC_DOWNHILL && s.from == (i ? CC_DOWNHILL : 823) : s.pack[CCI_JAR] == i + 1);
				s.steps += 114; e.arg = 0; here(&f, &e, pl0, PE_THING, 0); CHECK(e.say == (a ? SAY_MIETEK_BACK : SAY_ZENON_LATER) && !e.what);
				s.steps++;
			}
		}
		here(&f, &e, AT(MIETEK), PE_ENTER, 0);
		for (i = 0; i < 4; i++) { POKE(MIETEK, 2); CHECK(e.say == (i & 1 ? SAY_MIETEK_BIKES : SAY_MIETEK_1)); }
		s.bear = CCM_MET; for (n = i = 0; i < 6; i++) { POKE(MIETEK, 2); n += e.say == SAY_MIETEK_BEAR; } CHECK(n == 2);
		CHECK(pl[CC_DOWNHILL].kind == CC_STREET && !pl[CC_DOWNHILL].poi);
		/* nobody comes to the drill */
		here(&f, &e, AT(HOLE), PE_ENTER, 0); for (i = 0; i < 10; i++) { POKE(HOLE, 0); CHECK(e.say == SAY_HOLE_1 + i % 5); }
		CHECK(SAY_HOLE_QUIET == SAY_HOLE_1 + 4 && SAY_GOAT_BEAR == SAY_GOAT_1 + 3 && SAY_PATH_3 == SAY_PATH_1 + 2);
		for (i = 0; i < 2000; i++) CHECK(cc_meet(&s, bfd, &pl[181], 0) == -1);
		CHECK(pl[181].poi == CC_HOLE);
		/* cyclists: all four, and after a wrong answer the seeker once more */
		memset(&q, 0, sizeof q); q.kind = CC_STREET; s.favour = 0;
		for (m = i = 0; i < 20000; i++) {
			int back = i & 1;
			s.bikes = back ? CCJ_BACK : 0; n = cc_meet(&s, bfd, &q, 0);
			if (n < 0 || !CC_CYCLES(n & 0xFF)) { CHECK(s.bikes == (back ? CCJ_BACK : 0)); continue; }
			CHECK(n & CC_WAITS && !s.bikes && s.being == (n & 0xFF));
			if (back) CHECK((n & 0xFF) == CC_SEEKER); else m |= 1 << ((n & 0xFF) - CC_COURIER);
		}
		CHECK(m == 15);
		/* the woodchuck: all 32 ways down five floors, one of two ends, once */
		for (m = 0; m < 32; m++) {
			AFRESH(); s.absurd = 0; s.hp = s.mp = 1; for (n = i = 0; i < 5; i++) n += m >> i & 1;
			here(&f, &e, AT(WOODCHUCK), PE_ENTER, 0); CHECK(e.say == SAY_WOOD);
			for (i = 0; i < 5; i++) {
				POKE(WOODCHUCK, 0); CHECK(e.say == SAY_WOOD_1 + 3 * i && e.what == PW_ASK);
				POKE(WOODCHUCK, 1 + (m >> i & 1)); CHECK(e.say == SAY_WOOD_1 + 3 * i + 1 + (m >> i & 1) && e.what == PW_MORE);
			}
			POKE(WOODCHUCK, 0); CHECK(!e.what && e.say == (n >= 3 ? SAY_WOOD_PLAIN : SAY_WOOD_TWIST));
			for (i = 0; i < 3; i++) {
				CHECK(s.hp == (n >= 3 ? s.hpmax : 1) && s.pebbles == (n >= 3 ? 0 : 23) && s.absurd == (n < 3));
				POKE(WOODCHUCK, 0); CHECK(!e.what && e.say == (n >= 3 ? SAY_WOOD_PLAIN2 : SAY_WOOD_TWIST2));
			}
		}
		/* the Sphinx: a door, then one of twenty riddles, asked once */
		AFRESH();
		here(&f, &e, AT(SPHINX), PE_ENTER, 0); CHECK(e.say == SAY_SPHX_DOOR);
		here(&f, &e, AT(SPHINX), PE_ENTER, 0); CHECK(!e.say);
		POKE(SPHINX, 0); CHECK(e.what == PW_SCENE && e.arg == CCS_SPHINX && !e.say);
		{
			unsigned seen = 0, rows = 0;

			for (m = 0; m < 2000; m++) {
				s.sphinx = 0; s.cast = (uint8_t) m;
				n = sphinx_riddle(&s); CHECK(n >= 0 && n < SPHX_RIDDLES && sphinx_riddle(&s) == n);
				seen |= 1U << n;
				for (k = i = 0; i < SPHX_ANSWERS; i++) if (!sphinx_row(&s, i)) { k++; rows |= 1U << i; }
				CHECK(k == 1 && !(s.sphinx & CCR_OVER));
				k = !sphinx_row(&s, m % 3);
				CHECK(sphinx_answer(&s, m % 3) == k && s.sphinx == (n + 1) + (k ? CCR_OVER + CCR_ORANGE + CCR_PITA : CCR_OVER));
				for (i = 0; i < SPHX_ANSWERS; i++) CHECK(!sphinx_answer(&s, i));
			}
			CHECK(seen == (1U << SPHX_RIDDLES) - 1 && rows == 7);
			CHECK(SAY_RIDDLE20_ANSWERS == SAY_RIDDLE1 + 3 * SPHX_RIDDLES - 1 && SAY_RIDDLE10_ASKS == SAY_RIDDLE1 + 28);
		}
		{	/* she, the tables and the palms can be reached, and the street */
			View v;
			int hx, hy, x, y, d, met = 0, more = 1;
			uint8_t on[5][15];

			sphinx_view(v); sphinx_enter(&hx, &hy); CHECK(view_free(v, hx, hy));
			memset(on, 0, sizeof on); on[hy][hx] = 1;
			while (more)
				for (more = y = 0; y < 5; y++) for (x = 0; x < 15; x++) for (d = 0; on[y][x] && d < 4; d++) {
					hx = x; hy = y; k = sphinx_step(v, &hx, &hy, d);
					met |= 1 << k;
					if (k == SX_ON && !on[hy][hx]) more = on[hy][hx] = 1;
				}
			CHECK(met == (1 << (SX_PALM + 1)) - 1);
		}
		s = was; e.arg = 0; CHECK(!ftruncate(f.own, 0));
#undef THERE
#undef AFRESH
	}
	{	/* the court, the hour, the prescription: every way, nothing comes back */
		CcState was = s;
		CcPlace q;
		int c, i, k, m, n, p, a, next, ends, bar;
#define STAGE(st, l) ((l) == 0 ? &(st)->court : (l) == 1 ? &(st)->hour : &(st)->cure)
#define FRESH() do { s = was; s.cast = (uint8_t) c; s.steps = 1150; s.pebbles = 9; s.coins = 0; s.venom = 1; s.remote = 0; \
	s.court = s.court_at = s.hour = s.hour_at = s.cure = s.cure_at = s.loan = s.alone = 0; s.hpmax = 30; s.mpmax = 20; s.hp = s.mp = 3; \
	memset(s.pack, 0, sizeof s.pack); s.packed = 0; e.arg = 0; CHECK(!ftruncate(f.own, 0)); } while (0)
#define LIVES(k) (memset(&q, 0, sizeof q), q.poi = (uint8_t) (k), cc_poi(&s, &q))

		for (c = 0; c < 9; c++) for (k = 0; k < 3; k++) {
			static const int first[] = { 5, 4, 3 }, last[] = { 9, 9, 7 };
			int reached = 1;

			for (n = 0; n <= last[k]; n++) {
				if (!(reached >> n & 1)) continue;
				for (next = p = 0; p <= LAST - JUDGE; p++) for (a = 0; a < 3; a++) {
					FRESH(); *STAGE(&s, k) = (uint8_t) n;
					bar = LIVES(CC_JUDGE + p);
					here(&f, &e, AT(JUDGE + p), PE_ENTER, 0);
					CHECK(*STAGE(&s, k) == n && s.coins == 0 && s.pebbles == 9);
					if (bar) CHECK(e.say);
					else CHECK(!e.say || e.say == SAY_COURT_GONE || e.say == SAY_HOUR_GONE || e.say == SAY_CURE_GONE || e.say == SAY_ROBOT_GONE);
					i = e.say; e.arg = 0; here(&f, &e, AT(JUDGE + p), PE_ENTER, 0); CHECK(!e.say); (void) i;
					for (i = 0; i < 9 && *STAGE(&s, k) == n; i++) {
						POKE(JUDGE + p, 0);
						CHECK(!bar == !e.say);
						if (e.what & PW_ASK) {
							CHECK(e.what == PW_ASK && *STAGE(&s, k) == n);
							if (!a) break;
							/* the tailor measures first, and asks again */
							POKE(JUDGE + p, a == 2 && e.say == SAY_SOUL_ASKS ? 1 : a);
							if (a == 2 && JUDGE + p != SOUL) CHECK(*STAGE(&s, k) == n);
						}
					}
					if (*STAGE(&s, k) == n) continue;
					next++;
					CHECK(bar && *STAGE(&s, k) > n);		/* so there is no loop */
					reached |= 1 << *STAGE(&s, k);
					for (i = 0; e.what & PW_MORE; i++) { CHECK(i < 4 && e.say); POKE(JUDGE + p, 0); }
					CHECK(e.say != 0);
				}
				CHECK((next > 0) == (n < first[k]));	/* nobody is stuck before an end */
			}
			for (ends = 0, n = first[k]; n <= last[k]; n++) ends |= 1 << n;
			if (k == 2) {	/* one of the three who read is not in this game */
				m = CC_MISSING(&s);
				if (m == 0) ends &= ~(1 << CCX_OUTLET | 1 << CCX_TAKEN);
				if (m == 1) ends &= ~(1 << CCX_OILED);
				if (m == 2) ends &= ~(1 << CCX_ROLLS);
			}
			CHECK((reached >> first[k]) == (ends >> first[k]));
		}
		c = 0;
		/* who is there, for each stage: one bit of citycore.h, and what is drawn */
		for (n = 0; n < 10; n++) {
			FRESH(); s.court = s.hour = (uint8_t) n;
			CHECK(LIVES(CC_JUDGE) == (n == CCT_ROSE ? CC_RISEN : CC_JUDGE));
			CHECK(LIVES(CC_GAZE) == (n == 2 || (n >= 5 && n <= 7) ? CC_GAZE : CC_BEES));
			CHECK(!LIVES(CC_LIBG) == !(n == 1 || n == 2 || n == 5 || n == 6) && !LIVES(CC_THIEF) == !(n == 1 || n == 3 || n == 8));
			s.steps += 23;		/* those who come only in the fifth stretch */
			CHECK(!LIVES(CC_LIBG) == !(n == 1 || n == 2 || n == 5) && !LIVES(CC_THIEF) == !(n == 1 || n == 3));
		}
		/* what the ends give: once in 115 steps, or in the fifth stretch only */
#define YEAR(who, field, val, cond) for (n = i = 0; i < 575; i++) { FRESH_(field, val); POKE(who, 0); n += (cond); s.steps++; }
#define FRESH_(field, val) do { s.field = (val); s.hp = s.mp = 1; s.venom = 1; } while (0)
#define GREET(who) here(&f, &e, AT(who), PE_ENTER, 0)
		FRESH(); s.court = CCT_ADJOURNED; s.court_at = 9; GREET(LAWY); YEAR(LAWY, court, CCT_ADJOURNED, e.say == SAY_LAWY_PAYS); CHECK(n == 5 && s.coins == 5);
		FRESH(); s.court = CCT_ALOUD; s.court_at = 9; GREET(LIBG); YEAR(LIBG, court, CCT_ALOUD, s.mp == s.mpmax && e.say == SAY_LIBG_READS); CHECK(n == 5);
		FRESH(); s.court = CCT_GIVING; s.court_at = 9; GREET(THIEF); YEAR(THIEF, court, CCT_GIVING, e.say == SAY_THIEF_BACK); CHECK(n == 5 && s.pebbles == 19);
		FRESH(); s.hour = CCH_BONG; s.hour_at = 9; GREET(BONG); YEAR(BONG, hour, CCH_BONG, e.say == SAY_BONG_PAYS); CHECK(n == 5 && s.coins == 5);
		FRESH(); s.hour = CCH_BED; s.hour_at = 9; GREET(LABEL); YEAR(LABEL, hour, CCH_BED, s.hp == s.hpmax && CC_FIFTH(&s) && e.say == SAY_LABEL_BED); CHECK(n == 5);
		FRESH(); s.hour = CCH_QUIET; s.hour_at = 9; GREET(QGK); YEAR(QGK, hour, CCH_QUIET, s.hp == s.hpmax && !s.venom && !s.mp); CHECK(n == 5);
		FRESH(); s.cure = CCX_MAYBE; s.cure_at = 9; GREET(NURSE); YEAR(NURSE, cure, CCX_MAYBE, s.hp == s.hpmax && e.say == SAY_NURSE_CUP); CHECK(n == 5);
		/* bread: five in 575 steps, and it waits for room in the bag */
		FRESH(); s.cure = CCX_ROLLS; s.cure_at = 9; GREET(BAKER); YEAR(BAKER, cure, CCX_ROLLS, e.say == SAY_BAKER_BREAD); CHECK(n == 5 && s.pack[CCI_BREAD] == 5 && s.packed == 5);
		POKE(BAKER, 0); CHECK(e.say == SAY_PACK_FULL && s.pack[CCI_BREAD] == 5);
		CHECK(CC_TAKE(&s, CCI_BREAD)); POKE(BAKER, 0); CHECK(e.say == SAY_BAKER_BREAD && s.packed == 5);
		/* the bell strikes wherever he walks, never over his most */
		FRESH(); s.place = w.home; s.hour = CCH_HUNG; s.hour_at = CC_ROUND115(&s); s.mp = 0; s.venom = 1; s.steps = 1150;
		for (i = 0; i < 575; i++) { for (k = 0; k < 4 && !cc_go(&s, &pl[s.place], k); k++) ; }
		CHECK(s.steps == 1725 && s.mp == 5);
		s.mp = s.mpmax; s.hour_at = 9; for (k = 0; k < 4 && !cc_go(&s, &pl[s.place], k); k++) ;
		CHECK(s.mp == s.mpmax);
		/* costs and gifts that come once */
		for (i = 0; i < 2; i++) {
			FRESH(); s.court = CCT_SIGNED; s.pebbles = i ? 3 : 9; s.hp = s.hpmax; GREET(JUDGE); POKE(JUDGE, 0);
			CHECK(e.say == SAY_JUDGE_YOU && s.pebbles == (i ? 0 : 4) && s.hpmax == 31 && s.hp == 31);
			POKE(JUDGE, 0); CHECK(e.say == SAY_COURT_FINE); POKE(JUDGE, 0); CHECK(e.say == SAY_COURT_ROSE && !e.what);
			POKE(JUDGE, 0); CHECK(e.say == SAY_COURT_BENCH && s.hpmax == 31);
		}
		FRESH(); s.court = CCT_WALLET; GREET(JAIL); POKE(JAIL, 1); CHECK(s.coins == 5 && s.court == CCT_CELL); POKE(JAIL, 1); CHECK(s.coins == 5);
		FRESH(); s.hour = CCH_HONEY; GREET(GAZE); POKE(GAZE, 1); CHECK(s.mpmax == 22 && s.mp == 22); POKE(GAZE, 0); POKE(GAZE, 1); CHECK(s.mpmax == 22 && e.say == SAY_GAZE_AFTER);
		c = 3; FRESH(); s.cure = CCX_SCRIPT; GREET(SOUL); POKE(SOUL, 2); CHECK(s.cure == CCX_SCRIPT);
		POKE(SOUL, 1); CHECK(e.say == SAY_SOUL_READS); POKE(SOUL, 0); CHECK(e.say == SAY_SOUL_ASKS2 && e.what == PW_ASK);
		POKE(SOUL, 1); CHECK(s.cure == CCX_OUTLET && s.hpmax == 32 && s.hp == 5); c = 0;
		/* one plank, both banks, 46 steps, five pebbles */
		FRESH(); CHECK(pl[CC_PLANK_IN].poi == CC_PLANK && pl[CC_PLANK_OUT].poi == CC_PLANK && CC_PLANK_IN < CC_PRAGA && CC_PLANK_OUT > CC_PRAGA);
		s.place = CC_PLANK_IN; GREET(PLANK); s.place = CC_PLANK_IN; e.arg = 0;
		here(&f, &e, AT(PLANK), PE_THING, 0); CHECK(e.what == PW_MORE);
		here(&f, &e, AT(PLANK), PE_THING, 0); CHECK(e.say == SAY_BRIDGE_ASKS && e.what == PW_ASK);
		e.arg = 1; here(&f, &e, AT(PLANK), PE_THING, 0); CHECK(e.say == SAY_BRIDGE_GO && s.place == CC_PLANK_OUT && s.from == CC_PLANK_IN && s.pebbles == 4 && s.steps == 1196);
		e.arg = 1; here(&f, &e, AT(PLANK), PE_THING, 0); CHECK(e.say == SAY_BRIDGE_POOR && s.place == CC_PLANK_OUT && s.pebbles == 4);
		/* the shadow's wages, a loan, a chair, and who is last */
		FRESH(); GREET(SHADOW); for (i = 0; i < 6; i++) POKE(SHADOW, 0); CHECK(s.pebbles == 14 && e.say == SAY_SHADOW_AFTER);
		FRESH(); GREET(LOAN); s.pebbles = 0; POKE(LOAN, 1); CHECK(s.pebbles == 5 && s.loan & 0x80);
		POKE(LOAN, 1); CHECK(e.say == SAY_LOAN_WAIT && s.pebbles == 5); s.steps += 115;
		POKE(LOAN, 0); CHECK(e.say == SAY_LOAN_DUE); POKE(LOAN, 1); CHECK(e.say == SAY_LOAN_LATE && s.pebbles == 5 && s.loan);
		s.pebbles = 6; POKE(LOAN, 2); CHECK(e.say == SAY_LOAN_LATE && s.pebbles == 6); POKE(LOAN, 1); CHECK(e.say == SAY_LOAN_PAID && s.pebbles == 1 && !s.loan);
		c = 4; FRESH(); CHECK(CC_GUSTAW(&s) && !LIVES(CC_LOAN) && LIVES(CC_AUCT)); GREET(AUCT); s.pebbles = 0; POKE(AUCT, 1); CHECK(e.say == SAY_AUCT_POOR);
		s.pebbles = 2; POKE(AUCT, 1); CHECK(s.pebbles == 1 && s.hp == s.hpmax); POKE(AUCT, 0); CHECK(e.say == SAY_AUCT_SOLD); POKE(AUCT, 1); CHECK(e.say == SAY_AUCT_AFTER && s.pebbles == 1);
		c = 0; for (i = 0; i < 8; i++) {
			FRESH(); s.court = i & 1 ? 5 : 4; s.hour = i & 2 ? 4 : 3; s.cure = i & 4 ? 3 : 2; GREET(LAST); POKE(LAST, 0);
			CHECK(e.say == (i == 0 ? SAY_LAST_1 : i < 7 ? SAY_LAST_SOME : SAY_LAST_ALL) && s.coins == (i == 7 ? 5 : 0));
			if (i == 7) { POKE(LAST, 0); CHECK(e.say == SAY_LAST_GIVES); POKE(LAST, 0); CHECK(e.say == SAY_LAST_AFTER && s.coins == 5); }
		}
		/* the clocks tell the truth */
		FRESH(); GREET(CLOCK);
		for (i = 0; i < 230; i++) {
			POKE(CLOCK, 0); CHECK((e.say == SAY_CLOCK_NOW) == CC_FIFTH(&s)); k = e.say;
			POKE(CLOCK, 0); CHECK(e.say == SAY_CLOCK_1 && !e.what);
			s.steps += 23; CHECK((k == SAY_CLOCK_NEXT) == CC_FIFTH(&s)); s.steps -= 22;
		}
		/* the neighbours: whoever stands there speaks as he looks, helps to one pebble a round */
		{
			unsigned who = 0, tip = 0, talk = 0;
			int looks = 0, stand = 0;

			for (i = 0; i < w.places; i++) {
				if (pl[i].poi != CC_NEIGH) continue;
				stand++;
				FRESH();
				for (a = 0; a < 256; a++) { s.cast = (uint8_t) a; s.place = (uint16_t) i; who |= 1U << CC_WHO(&s); }
				CHECK(who == 0xFFFFF); who = 0;	/* anybody may stand anywhere */
				s.cast = (uint8_t) (stand * 11); s.place = (uint16_t) i; k = (int) CC_WHO(&s);
				CHECK(k < 20 && cc_poi(&s, &pl[i]) == CC_NEIGH + k / 4);
				looks |= 1 << k / 4;
				here(&f, &e, AT(NEIGH), PE_ENTER, 0); CHECK(!e.say && !e.what);
				CHECK(!ftruncate(f.own, 0));
				POKE(NEIGH, 0); CHECK(e.say == SAY_NBW_1 + k && !e.what);
				POKE(NEIGH, 0); CHECK(e.say >= SAY_NBS_1 && e.say <= SAY_NBS_20 && !e.what); talk |= 1U << (e.say - SAY_NBS_1);
				POKE(NEIGH, 0); CHECK(e.say == SAY_NBA_1 + k / 4 && e.what == PW_ASK);
				n = (int) s.pebbles;
				if (stand & 1) { POKE(NEIGH, 1); CHECK(e.say == SAY_NBT_1 + k / 4 && s.pebbles == n + 1 && !e.what); }
				else { POKE(NEIGH, 2); CHECK(e.say == SAY_NBN_1 + k / 4 && s.pebbles == n && !e.what); }
				for (a = 0; a < 600; a++) {	/* never asks twice in a round, and never stops */
					n = e.say; POKE(NEIGH, 0); CHECK(!e.what && e.say != n);
					if (e.say >= SAY_NBG_1 && e.say <= SAY_NBG_20) { CHECK(!(a & 1)); tip |= 1U << (e.say - SAY_NBG_1); }
					else { CHECK((a & 1) && e.say >= SAY_NBS_1 && e.say <= SAY_NBS_20); talk |= 1U << (e.say - SAY_NBS_1); }
				}
				here(&f, &e, AT(NEIGH), PE_ENTER, 0);
				for (a = 0; a < 3; a++) POKE(NEIGH, 0);
				CHECK(!e.what);
				s.steps += 115; here(&f, &e, AT(NEIGH), PE_ENTER, 0);
				for (a = 0; a < 3; a++) POKE(NEIGH, 0);
				CHECK(e.what == PW_ASK);
				CHECK(!ftruncate(f.own, 0));
			}
			CHECK(stand == 46 && looks == 31 && talk == 0xFFFFF && tip == 0xFFFFF);
		}
		/* the letter boxes: 25, in the order of CC_BOX_AT, and in every game each
		 * letter goes to another box on the same bank and each box gets one */
		for (i = k = 0; i < w.places; i++) k += pl[i].poi == CC_POSTBOX;
		CHECK(k == CC_BOXES);
		for (a = 0; a < 256; a++) {
			unsigned got = 0;

			s.cast = (uint8_t) a;
			for (k = 0; k < CC_BOXES; k++) {
				n = CC_BOX_NEXT(&s, k);
				CHECK(pl[CC_BOX_AT(k)].poi == CC_POSTBOX && (k < CC_BOXES_L) == (CC_BOX_AT(k) < CC_PRAGA));
				CHECK(n != k && n >= 0 && n < CC_BOXES && (n < CC_BOXES_L) == (k < CC_BOXES_L));
				got |= 1U << n;
			}
			CHECK(got == (1U << CC_BOXES) - 1);
		}
		/* a whole round on either bank: all sealed, all read, or only the third */
#define BOX(ev, a_)	here(&f, &e, AT(POSTBOX), ev, a_)
		for (a = 0; a < 4 * 3 * 2; a++) {
			int read = a / 4 % 3, at = a / 12 ? CC_BOXES_L : 0, open;
			unsigned first;

			FRESH(); CHECK(!ftruncate(f.own, 0));
			s.cast = (uint8_t) (a % 4 * 2); s.letter = s.posted = 0; s.mpmax = 20;
			s.place = (uint16_t) CC_BOX_AT(at); first = s.place;
			for (i = 0; i < 7; i++) {
				n = CC_BOX_NEXT(&s, at);
				BOX(PE_ENTER, 0); CHECK(i ? e.say == SAY_BOX_HERE : e.say == SAY_BOX_1 + at % 5);
				if (i) {
					open = (read == 1 || (read == 2 && i == 3));
					s.mp = 1; s.pebbles = 100; s.coins = 7;
					POKE(POSTBOX, 0);
					if (read == 0 && i > 5) CHECK(e.say == SAY_BOX_PAID && !e.what);	/* he is not asked */
					else {
						CHECK(e.say == SAY_BOX_SEALED && e.what == PW_ASK);
						POKE(POSTBOX, open ? 2 : 1);
						if (open) {
							CHECK(e.say == SAY_LETTER_1 + at && s.mp == 20 && s.letter & CCL_READ && !e.what);
							POKE(POSTBOX, 0); CHECK(!e.what);
						} else CHECK(s.mp == 1);
					}
					CHECK(!s.letter && s.pebbles == 105 && s.coins == 7 + (read && i > 5));
					if (i < 5) CHECK(e.say == (open ? SAY_BOX_RESEALED : SAY_BOX_IN1 + i - 1));
					else if (i == 5) CHECK(e.say == (read ? SAY_BOX_READER : SAY_BOX_POSTMAN));
					else CHECK(e.say == (read ? SAY_BOX_HUSH : SAY_BOX_PAID));
					CHECK(!(s.posted & CCL_POSTMAN) == (read || i < 5) && !(s.posted & CCL_READER) == (!read || i < 5));
				}
				if (s.place == first && i) break;	/* the round of five in Praga is over */
				POKE(POSTBOX, 0); CHECK(e.say == SAY_BOX_TO1 + n && e.what == PW_ASK);
				POKE(POSTBOX, 2); CHECK(e.say == SAY_BOX_LEFT && !s.letter);
				if (s.posted & CCL_POSTMAN) {
					POKE(POSTBOX, 0); CHECK(e.say == SAY_BOX_TUBE && e.what == PW_ASK);
					POKE(POSTBOX, 2); CHECK(e.say == SAY_BOX_STAYS && s.place == CC_BOX_AT(at));
				}
				POKE(POSTBOX, 0); CHECK(e.say == SAY_BOX_TO1 + n && e.what == PW_ASK);
				POKE(POSTBOX, 1); CHECK(e.say == SAY_BOX_TAKEN && s.letter == n + 1);
				POKE(POSTBOX, 0); CHECK(e.say == SAY_BOX_WRONG && !e.what && s.letter == n + 1);
				at = n; s.place = (uint16_t) CC_BOX_AT(at);
				CHECK(!ftruncate(f.own, 0));	/* each box remembers for itself */
			}
			/* who has only sealed ones rides on, one way; nobody else */
			CHECK(!ftruncate(f.own, 0)); s.letter = 0;
			BOX(PE_ENTER, 0); POKE(POSTBOX, 0); POKE(POSTBOX, 1); s.letter = 0;
			n = CC_BOX_NEXT(&s, at);
			POKE(POSTBOX, 0); CHECK(e.say == (s.posted & CCL_POSTMAN ? SAY_BOX_TUBE : SAY_BOX_EMPTY));
			if (!read) {
				CHECK(s.posted & CCL_POSTMAN && e.what == PW_ASK);
				first = s.place; POKE(POSTBOX, 1);
				CHECK(e.say == SAY_BOX_RIDE && s.place == CC_BOX_AT(n) && s.from == first && !s.stands);
			} else { CHECK(!e.what); POKE(POSTBOX, 1); CHECK(s.place == CC_BOX_AT(at)); }
		}
#undef BOX
		/* Lemming Radek: all he has to say, then one of two ends, once a game */
		for (k = 0; k < 3; k++) {
			FRESH(); s.pebbles = (uint16_t) (k == 0 ? 1 : 9);
			CHECK(LIVES(CC_RADEK) == CC_RADEK);
			here(&f, &e, AT(RADEK), PE_ENTER, 0); CHECK(e.say == SAY_RADEK_SEE);
			here(&f, &e, AT(RADEK), PE_ENTER, 0); CHECK(!e.say);
			for (i = 0; i < 4; i++) { POKE(RADEK, 0); CHECK(e.say == SAY_RADEK_1 + i && !e.what && !s.radek); }
			for (i = 0; i < 2; i++) { POKE(RADEK, 0); CHECK(e.say == SAY_RADEK_ASK && e.what == PW_ASK); }
			POKE(RADEK, k == 2 ? 2 : 1);
			if (k == 0) {
				CHECK(e.say == SAY_RADEK_POOR && !s.radek && s.pebbles == 1);
				POKE(RADEK, 0); CHECK(e.say == SAY_RADEK_3); POKE(RADEK, 0); POKE(RADEK, 0); CHECK(e.say == SAY_RADEK_ASK);
			} else if (k == 1) {
				CHECK(e.say == SAY_RADEK_DEAF && s.radek == (CCK_DEAF | CCK_ART) && s.pebbles == 7 && s.coins == 0);
				for (i = 0, n = 0; i < 4; i++) {
					s.radek = CCK_DEAF | 3; s.hunt = CC_CHASE; POKE(RADEK, 1 + (i & 1)); CHECK(!e.say && s.radek == (CCK_DEAF | 3) && s.hunt);
					POKE(RADEK, 0); CHECK(e.say != n && e.say >= SAY_RADEK_ART1 && e.say <= SAY_RADEK_ART2 && s.radek == (CCK_DEAF | CCK_ART) && !s.hunt);
					n = e.say;
				}
				CHECK(s.pebbles == 7 && LIVES(CC_RADEK) == CC_RADEK);
			} else {
				CHECK(e.say == SAY_RADEK_RING && s.radek == CCK_COUNCIL && s.coins == 3 && s.pebbles == 9 && LIVES(CC_RADEK) == CC_LEMMINGS);
				for (i = 0; i < 5; i++) { POKE(RADEK, 0); CHECK(e.say == SAY_RADEK_ROW1 + i % 3 && s.coins == 3); }
				s.steps += 115; POKE(RADEK, 0); CHECK(e.say == SAY_RADEK_PAYS && s.coins == 4);
				POKE(RADEK, 0); CHECK(e.say == SAY_RADEK_ROW3 && s.coins == 4 && s.radek == CCK_COUNCIL);
			}
			here(&f, &e, AT(RADEK), PE_ENTER, 0); CHECK(!e.say);
		}
		/* the house by the exchange, and the two batteries: each has its price, and
		 * no one gives his while the pistol has a shot */
		FRESH(); CHECK(LIVES(CC_HAUNT) == CC_HAUNT && pl[998].poi == CC_HAUNT);
		here(&f, &e, AT(HAUNT), PE_ENTER, 0); CHECK(e.say == SAY_HAUNT_DOOR);
		here(&f, &e, AT(HAUNT), PE_ENTER, 0); CHECK(!e.say);
		POKE(HAUNT, 0); CHECK(e.what == PW_SCENE && e.arg == CCS_HAUNT && !e.say);
		/* the straw doll: for his magic, or for five gold coins */
		for (k = 0; k < 2; k++) {
			FRESH(); s.mp = 7; s.coins = 5;
			CHECK(LIVES(CC_STALL) == CC_STALL);
			here(&f, &e, AT(STALL), PE_ENTER, 0); CHECK(e.say == SAY_STALL);
			POKE(STALL, 0); CHECK(e.what == PW_ASK && e.say == SAY_STALL_ASKS && s.mp == 7 && s.coins == 5);
			if (k) {
				s.coins = 4; POKE(STALL, 2); CHECK(!e.what && e.say == SAY_STALL_POOR && s.coins == 4);
				s.coins = 5; POKE(STALL, 2); CHECK(e.say == SAY_STALL_SOLD && s.coins == 0 && s.mp == 7);
			} else {
				POKE(STALL, 1); CHECK(e.what == PW_MORE && e.say == SAY_STALL_TOLD_1);
				POKE(STALL, 0); CHECK(e.what == PW_MORE && e.say == SAY_STALL_TOLD_2 && s.mp == 7);
				POKE(STALL, 0); CHECK(e.say == SAY_STALL_TOLD_3 && s.mp == 0 && s.coins == 5);
			}
			CHECK(e.what == PW_GIFT && e.arg == CC_HUDU);
			cc_give(&s, CC_HUDU);
			for (i = 0; i < 6; i++) { POKE(STALL, 0); CHECK(!e.what && e.say == SAY_STALL_1 + i % 5); }
		}
		/* the milk bar: a door; dinner costs two, and five of them ten */
		FRESH(); CHECK(LIVES(CC_DINNERS) == CC_DINNERS && pl[1256].poi == CC_DINNERS);
		here(&f, &e, AT(DINNERS), PE_ENTER, 0); CHECK(e.say == SAY_MILK_DOOR);
		here(&f, &e, AT(DINNERS), PE_ENTER, 0); CHECK(!e.say);
		POKE(DINNERS, 0); CHECK(e.what == PW_SCENE && e.arg == CCS_MILK && !e.say);
		for (i = 0; i <= 12; i++) for (int d = 0; d < 2; d++) for (k = 0; k < 4; k++) {
			int r, full = k & 1, has = k & 2;

			s.coins = (uint8_t) i; s.hp = (uint8_t) (full ? s.hpmax : 3); s.dinners = (uint8_t) has;
			r = cc_dine(&s, d);
			CHECK(r == (i < (d ? 10 : 2) ? CCY_POOR : d ? has ? CCY_FULL : CCY_SOLD : full ? CCY_NEEDLESS : CCY_SOLD));
			CHECK(s.coins == i - (r != CCY_SOLD ? 0 : d ? 10 : 2) && s.dinners == (d && r == CCY_SOLD ? 5 : has));
			CHECK(s.hp == (full || (!d && r == CCY_SOLD) ? s.hpmax : 3));
		}
		s.soy = 2; s.hp = 1; CHECK(cc_eat(&s, &s.soy) && s.hp == s.hpmax && s.soy == 1 && !cc_eat(&s, &s.soy) && s.soy == 1);
		s.soy = 0; s.hp = 1; CHECK(!cc_eat(&s, &s.soy) && s.hp == 1 && !s.soy);
		/* the other two doors to the same scene, each with its own words */
		FRESH(); CHECK(LIVES(CC_RAMEN) == CC_RAMEN && pl[1462].poi == CC_RAMEN && cc_booth(1462) < 0);
		here(&f, &e, AT(RAMEN), PE_ENTER, 0); CHECK(e.say == SAY_RAMEN_DOOR);
		here(&f, &e, AT(RAMEN), PE_ENTER, 0); CHECK(!e.say);
		POKE(RAMEN, 0); CHECK(e.what == PW_SCENE && e.arg == CCS_MILK && !e.say);
		FRESH(); CHECK(LIVES(CC_CHERRY) == CC_CHERRY && pl[1167].poi == CC_CHERRY);
		here(&f, &e, AT(CHERRY), PE_ENTER, 0); CHECK(e.say == SAY_CHERRY_DOOR);
		here(&f, &e, AT(CHERRY), PE_ENTER, 0); CHECK(!e.say);
		POKE(CHERRY, 0); CHECK(e.what == PW_SCENE && e.arg == CCS_MILK && !e.say);
		/* a bowl: three coins, life and magic; for nothing only when he lacks neither */
		for (i = 0; i <= 5; i++) for (k = 0; k < 4; k++) {
			int r;

			s.coins = (uint8_t) i; s.hp = (uint8_t) (k & 1 ? s.hpmax : 3); s.mp = (uint8_t) (k & 2 ? s.mpmax : 1);
			r = cc_ramen(&s);
			CHECK(r == (i < 3 ? CCY_POOR : k == 3 ? CCY_NEEDLESS : CCY_SOLD) && s.coins == i - (r == CCY_SOLD ? 3 : 0));
			CHECK(s.hp == (r == CCY_SOLD || k & 1 ? s.hpmax : 3) && s.mp == (r == CCY_SOLD || k & 2 ? s.mpmax : 1));
		}
		/* Ryszard: only who asks for cigarettes hears the legend, to its end, as often as he
		 * asks; who has found the kiosk hears that it is true */
		FRESH(); CHECK(LIVES(CC_RYSZARD) == CC_RYSZARD && pl[189].poi == CC_RYSZARD);
		s.smokes = 0;
		/* a speech that was broken off in 1.64 goes on by these numbers: new texts go to the end of says.txt */
		CHECK(SAY_RYS_1 == 2457 && SAY_CORP_NO_3 == 2760);
		here(&f, &e, AT(RYSZARD), PE_ENTER, 0); CHECK(e.say == SAY_RYSZARD && !e.what);
		here(&f, &e, AT(RYSZARD), PE_ENTER, 0); CHECK(!e.say && !e.what);
		for (n = 0; n < 3; n++) {
			CcState was = s;

			s.smokes = was.smokes = n == 2 ? CCZ_LIGHTER : 0; s.once = 0; was.once = CC_ONCE_LEGEND;
			POKE(RYSZARD, 0); CHECK(e.say == SAY_RYS_ASKS && e.what == PW_ASK);
			POKE(RYSZARD, 2); CHECK(e.say == SAY_RYS_NO && !e.what && !(s.once & CC_ONCE_LEGEND));
			POKE(RYSZARD, 0); CHECK(e.say == SAY_RYS_ASKS && e.what == PW_ASK);
			POKE(RYSZARD, 1); CHECK(e.say == SAY_RYS_NONE && e.what == PW_MORE && s.once & CC_ONCE_LEGEND);
			for (k = 0; k < 5; k++) { POKE(RYSZARD, 0); CHECK(e.say == SAY_RYS_1 + k && e.what == (k < 4 ? PW_MORE : 0)); }
			CHECK(!memcmp(&s, &was, sizeof s));
		}
		for (n = 0; n < 2; n++) {
			s.smokes = n ? CCZ_LIGHTER | CCZ_PEACE : CCZ_PACKET;
			POKE(RYSZARD, 0); CHECK(e.say == SAY_RYS_FOUND && !e.what);
			POKE(RYSZARD, 0); CHECK(e.say == SAY_RYS_FOUND && !e.what);
		}
		s.smokes = 0;
		/* two kiosks, one on each side; the first bite draws which is the quick one */
		FRESH(); CHECK(LIVES(CC_KEBAB) == CC_KEBAB && pl[1694].poi == CC_KEBAB);
		here(&f, &e, AT(KEBAB), PE_ENTER, 0); CHECK(e.say == SAY_KIOSK_DOOR);
		here(&f, &e, AT(KEBAB), PE_ENTER, 0); CHECK(!e.say);
		POKE(KEBAB, 0); CHECK(e.what == PW_SCENE && e.arg == CCS_MILK && !e.say);
		{
			Street v;
			int x, y, up = 0, low = 0, kebab = 0;

			view_make(&pl[1694], 1694, 0, v);
			CHECK(v[VIEW_UP][VIEW_LEFT + 5] == V_HERE && v[VIEW_LOW][VIEW_LEFT + 2] == V_HERE && v[VIEW_LOW][VIEW_LEFT + 5] == V_WAITS);
			for (y = 0; y < 2 * view_h - 1; y++) for (x = 0; x < 2 * view_w - 1; x++) if (view_open(v, x, y)) {
				up += view_touch(VIEW_HOME, x, y, CC_N); low += view_touch(VIEW_ACROSS, x, y, CC_S);
				CHECK(!(view_touch(VIEW_HOME, x, y, CC_N) && view_touch(VIEW_ACROSS, x, y, CC_N)));
			}
			CHECK(up && low);
			for (i = 0; i < 400; i++) {
				int first;

				s.hot = 0; s.coins = 3; s.hp = 1; s.hpmax = 20;
				first = cc_hot(&s, i & 1); CHECK(first == 1 || first == 2);
				CHECK(s.coins == 2 && s.hp == 11 && CC_HEAT(&s) == CC_HOT && !!CC_QUICK(&s) == (first == 1) && !!CC_SLOW(&s) == (first == 2));
				kebab += (first == 1) == !(i & 1);
				for (k = 1; k < CC_HOT; k++) CHECK(!cc_cool(&s) && CC_HEAT(&s) == CC_HOT - k);
				CHECK(cc_cool(&s) && !CC_QUICK(&s) && !CC_SLOW(&s) && !cc_cool(&s));
				CHECK(cc_hot(&s, i & 1) == first && cc_hot(&s, !(i & 1)) == 3 - first && s.hp == 20 && CC_HEAT(&s) == CC_HOT);
				CHECK(!cc_hot(&s, 0) && !s.coins);
			}
			CHECK(kebab > 150 && kebab < 250);
			s.hot = 0;
		}
		/* a snack from a truck: half of the one or of the other, and it leaves a smell */
		for (i = 0; i < 2; i++) for (k = 0; k <= 20; k++) for (n = 0; n < 2; n++) {
			int r;

			s.hpmax = 20; s.mpmax = 11; s.hp = s.mp = 5; s.coins = (uint8_t) n; s.trucks = 4 | 3;
			if (i) s.mp = (uint8_t) (k > 11 ? 11 : k); else s.hp = (uint8_t) k;
			r = cc_snack(&s, i);
			CHECK(r == (!n ? CCY_POOR : k >= (i ? 11 : 20) ? CCY_NEEDLESS : CCY_SOLD) && s.coins == n - (r == CCY_SOLD));
			CHECK(s.trucks == (r == CCY_SOLD ? 4 | (i ? CCV_BALLS : CCV_DOG) : 7) && (i ? s.hp : s.mp) == 5);
			CHECK((i ? s.mp : s.hp) == (r == CCY_SOLD ? (i ? (k + 6 > 11 ? 11 : k + 6) : (k + 10 > 20 ? 20 : k + 10)) : i && k > 11 ? 11 : k));
		}
		/* a small glass: two are fine, four are not, the fifth is a nap */
		s.tipsy = 0; s.venom = 0; s.coins = 6; s.hp = 3;
		for (i = 1; i <= 5; i++) {
			static const int how[6] = { 0, CCD_FINE, CCD_FINE, CCD_TIPSY, CCD_TIPSY, CCD_ASLEEP };

			s.mp = 0; CHECK(cc_cherry(&s) == how[i] && s.coins == 6 - i);
			CHECK(s.mp == (i < 5 ? s.mpmax : s.mpmax / 2) && (i == 5 ? !s.tipsy && s.hp > 3 : s.hp == 3));
		}
		s.coins = 0; s.mp = 1; CHECK(cc_cherry(&s) == CCD_NONE && s.mp == 1 && !s.coins && !s.tipsy);
		FRESH(); CHECK(LIVES(CC_BOOTH) == CC_BOOTH);
		here(&f, &e, AT(BOOTH), PE_ENTER, 0); CHECK(e.say == SAY_BOOTH_DOOR);
		here(&f, &e, AT(BOOTH), PE_ENTER, 0); CHECK(!e.say);
		POKE(BOOTH, 0); CHECK(e.what == PW_SCENE && e.arg == CCS_BOOTH && !e.say);
		for (k = 0; k < 2; k++) {
			FRESH(); s.haunt = CCG_BOOK | CCG_PISTOL; CHECK(CC_FLAT(&s) && CC_CODE(&s) < 1000);
			GREET(HOLE); GREET(CLOCK);
			if (k) goto clock;
hole:			POKE(HOLE, 0); CHECK(e.say == SAY_HOLE_ASKS && e.what == PW_ASK);
			POKE(HOLE, 2); CHECK(e.say >= SAY_HOLE_1 && e.say <= SAY_HOLE_QUIET && !(s.haunt & CCG_DRILL));
			for (i = 0; i < 200; i++) CHECK(cc_meet(&s, bfd, &pl[181], 0) == -1);
			POKE(HOLE, 1); CHECK(e.say == SAY_HOLE_GIVES && CC_SHOTS(&s) == 5 && s.haunt & CCG_DRILL);
			POKE(HOLE, 0); CHECK(e.say == SAY_HOLE_STILL && !e.what);
			for (i = n = 0; i < 2000; i++) n += cc_meet(&s, bfd, &pl[181], 0) >= 0;
			CHECK(n > 0);
			if (k) continue;
			POKE(CLOCK, 0); CHECK(e.say != SAY_CLOCK_ASKS); POKE(CLOCK, 0);
			s.haunt &= (uint8_t) ~CCG_SHOTS;
clock:			POKE(CLOCK, 0); CHECK(e.say == SAY_CLOCK_ASKS && e.what == PW_ASK);
			POKE(CLOCK, 1); CHECK(e.say == SAY_CLOCK_GIVES && CC_SHOTS(&s) == 3 && s.haunt & CCG_VOTE);
			POKE(CLOCK, 0); CHECK(e.say == SAY_CLOCK_TIE && !e.what);
			if (!k) continue;
			s.haunt &= (uint8_t) ~CCG_SHOTS;
			goto hole;
		}
		CHECK(s.haunt == (CCG_BOOK | CCG_PISTOL | CCG_DRILL | CCG_VOTE | 5 << 4));
		FRESH(); GREET(HOLE); POKE(HOLE, 0); CHECK(e.say == SAY_HOLE_1);	/* without the pistol as ever */
		/* the bench of the silence: kept or over, once a game, and a letter is no
		 * business of his */
		for (k = 1; k < 3; k++) {
			FRESH(); s.letter = 7; s.coins = 3;
			here(&f, &e, AT(HUSH), PE_ENTER, 0); CHECK(e.say == SAY_HUSH_SEE);
			for (i = 0; i < 2; i++) { POKE(HUSH, 0); CHECK(e.say == SAY_HUSH_ASK && e.what == PW_ASK && s.letter == 7); }
			POKE(HUSH, k);
			CHECK(s.letter == (7 | (k == 1 ? CCL_KEPT : CCL_SHOUTED)) && s.coins == (k == 1 ? 3 : 8));
			CHECK(e.say == (k == 1 ? SAY_HUSH_SAT : SAY_HUSH_SHOUT) && s.hp == (k == 1 ? 30 : 3) && s.mp == (k == 1 ? 20 : 3));
			here(&f, &e, AT(HUSH), PE_ENTER, 0); CHECK(!e.say);
			s.hp = s.mp = 1; n = s.letter;
			for (i = 1; i < 3; i++) { POKE(HUSH, i); CHECK(!e.say && s.letter == n && s.hp == 1); }
			POKE(HUSH, 0); CHECK(!e.what && s.letter == n && s.coins == (k == 1 ? 3 : 8));
			CHECK(k == 1 ? e.say >= SAY_HUSH_REST1 && e.say <= SAY_HUSH_REST3 && s.hp == 30 && s.mp == 20 : e.say == SAY_HUSH_FULL && s.hp == 1);
			/* a letter box works with it, and does not forget it */
			CHECK(!ftruncate(f.own, 0)); s.place = CC_BOX_AT(0); s.letter = (uint8_t) (n & ~CCL_LETTER);
			here(&f, &e, AT(POSTBOX), PE_ENTER, 0); POKE(POSTBOX, 0); CHECK(e.what == PW_ASK); POKE(POSTBOX, 1);
			CHECK(s.letter == ((n & ~CCL_LETTER) | (CC_BOX_NEXT(&s, 0) + 1)));
			s.place = (uint16_t) CC_BOX_AT(CC_BOX_NEXT(&s, 0)); POKE(POSTBOX, 0); POKE(POSTBOX, 1);
			CHECK(s.letter == (n & ~CCL_LETTER) && s.posted == 1);
		}
#undef STAGE
#undef FRESH
#undef LIVES
#undef YEAR
#undef FRESH_
#undef GREET
		s = was; e.arg = 0; e.what = 0; CHECK(!ftruncate(f.own, 0));
	}
	{	/* a beat too many: every way, nothing comes back, four ends, each with a skill of its own */
		static const uint8_t awaits[4] = { 1 << CCT_MINUTE | 1 << CCT_HURRY, 1 << CCT_MINUTE | 1 << CCT_LANTERN | 1 << CCT_MANNERS,
			1 << CCT_LANTERN | 1 << CCT_CHALK | 1 << CCT_GLASS, 1 << CCT_CHALK };
		CcState was = s;
		int off, stage, holder, next, ends, all = 0, paths[256], j, p, a, there, want, done;

		for (off = 0; off < 3; off++) {
			memset(paths, 0, sizeof paths);
			paths[0] = 1;
			for (ends = 0, j = 0; j < 16 * 9; j++) {
				stage = j / 16; holder = j % 16;	/* stages in order, so all ways in are known */
				if (!paths[holder * 16 + stage]) continue;
				if (stage >= CCT_HURRY) ends |= 1 << (stage - CCT_HURRY);
				for (next = p = 0; p < 8; p++) for (a = 0; a < 3; a++) {
					CcPlace q;

					CHECK(!ftruncate(f.own, 0));
					s = was; s.cast = (uint8_t) (off * 9); s.tick = (uint8_t) (holder * 16 + stage); e.arg = 0;
					memset(&q, 0, sizeof q); q.poi = (uint8_t) (CC_TUNER + p);
					want = p == 0 ? 1 : p < 4 ? (stage < CCT_MINUTE ? p - 1 != off : holder == p) :
						(p < 7 && awaits[p - 4] >> stage & 1) || (p == 7 && (stage == CCT_CHALK || stage == CCT_UNSEEN));
					there = cc_poi(&s, &q) != 0;
					CHECK(there == want);
					here(&f, &e, AT(TUNER + p), PE_ENTER, 0);
					CHECK(s.tick == holder * 16 + stage && (there ? e.say != 0 : !e.say || e.say == SAY_TICK_GONE));
					done = 0;
					for (i = 0; i < 5 && s.tick == holder * 16 + stage; i++) {
						POKE(TUNER + p, 0);
						CHECK(there ? e.say != 0 : !e.say || e.say == SAY_TICK_GONE);
						if (p == 0 && stage) CHECK(e.say == (stage == CCT_BEATS ? SAY_TUNER_WAITS :
							stage < CCT_HURRY ? SAY_TUNER_GIVEN : SAY_TUNER_E1 + stage - CCT_HURRY));
						if (e.what & PW_ASK) {
							CHECK(e.what == PW_ASK && s.tick == holder * 16 + stage);
							if (a) POKE(TUNER + p, a);
							done = 1;
							break;
						}
					}
					if (s.tick == holder * 16 + stage) { CHECK(a != 1 || !done); continue; }
					next++;
					CHECK(there && a == 1 && CC_TICK(&s) > stage);	/* so there is no loop */
					paths[s.tick] = 1;
					CHECK(!(e.what & PW_GIFT) == (CC_TICK(&s) < CCT_HURRY));
					if (e.what & PW_GIFT) CHECK(e.arg == CC_HURRY + CC_TICK(&s) - CCT_HURRY && p == 4 + CC_TICK(&s) - CCT_HURRY);
					if (p) { k = e.say; CHECK(e.what & PW_MORE); POKE(TUNER + p, 0); CHECK(e.say == k + 1 && !(e.what & PW_MORE)); }
				}
				CHECK((next > 0) == (stage < CCT_HURRY));	/* nobody is stuck */
			}
			printf("a beat too many, without %d: ends %x\n", off, ends);
			CHECK(__builtin_popcount((unsigned) ends) >= 3);
			all |= ends;
		}
		CHECK(all == 15);
		s = was; e.arg = 0; e.what = 0; CHECK(!ftruncate(f.own, 0));
	}
	{	/* the six teachers: a word, the price, too little of it, a no, the lesson, and after it */
		CcState was = s;
		int p, k, n, had, line;

		for (p = 0; p < 6; p++) for (k = 0; k < (p == 0 ? 3 : 1); k++) {
			line = SAY_LATCH + 5 * p; n = p == 0 ? CC_PICKS + k : p == 5 ? CC_GLUTEN : CC_DISCO + p - 1;
			if (k == 0) {
				s = was; e.arg = 0; e.what = 0; CHECK(!ftruncate(f.own, 0));
				memset(s.bag, 0, sizeof s.bag); memset(s.worn, 0, sizeof s.worn);
				here(&f, &e, AT(TEACHER + p), PE_ENTER, 0); CHECK(e.say == line && !e.what);
			}
			memset(s.pack, 0, sizeof s.pack); s.packed = 0; s.soy = 0; s.coins = 2; s.mpmax = 12; s.mp = 5; s.steps = 100;
			POKE(TEACHER + p, 0); CHECK(e.say == line + 1 && e.what == PW_ASK);
			had = s.coins;
			POKE(TEACHER + p, 2); CHECK(!(e.what & PW_GIFT) && s.coins == had && s.steps == 100);
			if (p != 1) {
				POKE(TEACHER + p, 1); CHECK(e.say == line + 3 && !e.what && s.coins == had && s.mp == 5);
			}
			(void) CC_PUT(&s, CCI_BREAD); s.soy = 1; s.coins = 7; s.mp = 6;
			POKE(TEACHER + p, 1); CHECK(e.say == line + 2 && e.what == PW_GIFT && e.arg == n);
			CHECK(s.coins == (p == 0 || p == 4 ? 4 : 7) && s.steps == (p == 1 ? 123 : 100) && s.pack[CCI_BREAD] == (p != 2) &&
			      s.mp == (p == 3 ? 0 : 6) && s.soy == (p != 5));
			cc_give(&s, n); CHECK(cc_owns(&s, n));
			if (k == 2 || p) for (had = 0; had < 2; had++) { POKE(TEACHER + p, 0); CHECK(e.say == line + 4 && !e.what); }
		}
		s = was; e.arg = 0; e.what = 0; CHECK(!ftruncate(f.own, 0));
	}
	{	/* Nostalgia of an older game is a skill now, in use when there is room; glass bones halve the magic */
		CcState was = s, n;
		int fd = open("test_mood", O_RDWR | O_CREAT | O_TRUNC, 0600);

		for (k = 0; k < 2; k++) {
			s = was; memset(s.worn, 0, sizeof s.worn); memset(s.bag, 0, sizeof s.bag);
			for (i = 1; i <= CC_USED && k; i++) cc_give(&s, i);
			CHECK(!ftruncate(fd, 0));		/* or a later turn of the other one is read */
			s.angel = CCG_NOSTALGIA; s.scale = 0; s.uses[3] = 41; s.uses[4] = 220;
			CHECK(cc_save(fd, &s) && cc_load(fd, &n) && cc_owns(&n, CC_NOST) && (CC_HAS_ON(&n, CC_NOST) ? 0 : 1) == k);
			CHECK(n.scale == 1 && n.uses[3] == 41 && n.uses[4] == 108 + 112 / 8 && cc_save(fd, &n));
			for (i = 0; i < CC_USED && !k; i++) if (n.worn[i] == CC_NOST) cc_wear(&n, i, 0);
			CHECK(cc_save(fd, &n) && cc_load(fd, &s) && !CC_HAS_ON(&s, CC_NOST) && s.angel == CCG_NOSTALGIA && s.uses[4] == 122);
		}
		close(fd); unlink("test_mood");
		s = was; memset(s.worn, 0, sizeof s.worn); s.joy = 0; i = CC_COST(&s, 4);
		s.worn[0] = CC_GLASS; CHECK(CC_COST(&s, 4) == i / 2 || CC_COST(&s, 4) == (i + 1) / 2);
		s = was;
	}
	{	/* the needle case from Lerga: every way, nothing comes back, four ends */
		CcState was = s;
		int cast, angel, home, next, ends, paths[32], j, p, a, m, there, order[] = { 0, 1, 2, 3, 6, 22, 4, 5, 7, 8, 24, 23 };

		for (cast = 0; cast < 128; cast += 64) for (angel = CCG_SLEPT; angel <= CCG_NOSTALGIA; angel++) {
			memset(paths, 0, sizeof paths);
			paths[0] = 1;
			for (j = ends = 0; j < 12; j++) {
				home = order[j];
				if (!paths[home]) continue;
				if ((home & 15) == CCO_BARREL || (home & 15) == CCO_BOTTLE || (home & 15) >= CCO_LETTER) ends |= 1 << (home & 15);
#define FROM(empty) do { s = was; s.cast = (uint8_t) cast; s.angel = (uint8_t) angel; s.home = (uint8_t) home; \
	s.home_at = 0; s.cider = 0; s.empties = (empty); s.euros = 5; s.coins = 1; s.steps = 1150; e.arg = 0; } while (0)
				FROM(5);
				for (p = there = 0; p < 8; p++) {
					CcPlace q;
					memset(&q, 0, sizeof q); q.poi = (uint8_t) (CC_OLE + p);
					if (cc_poi(&s, &q)) there |= 1 << p;
				}
				m = home & 15;
				CHECK((there & 3) == 1 << (cast >> 6));
				CHECK((there >> 2 & 3) == (m < 2 ? 3 : m < CCO_STILL ? 1 : 2));
				CHECK(there >> 4 == (m == CCO_OPEN || m == CCO_BARREL ? 1 : m == CCO_BOTTLE ? 2 : m == CCO_LETTER ? 4 :
						m == CCO_DRAWER ? 8 : home == 6 ? 4 : home == 22 ? 12 : 0));
				for (next = p = 0; p < 8; p++) for (a = 0; a < 3; a++) {
					CHECK(!ftruncate(f.own, 0));
					FROM(5);
					here(&f, &e, AT(OPEN + p), PE_ENTER, 0);
					CHECK(s.home == home && (there >> p & 1 ? e.say != 0 : !e.say || e.say == SAY_HOME_GONE));
					for (i = 0; i < 4 && s.home == home; i++) {
						POKE(OPEN + p, 0);
						CHECK(there >> p & 1 ? e.say != 0 : !e.say);
						if (e.what & PW_ASK) { CHECK(e.what == PW_ASK && s.home == home); if (a) POKE(OPEN + p, a); break; }
					}
					if (s.home == home) continue;
					next++;
					CHECK(there >> p & 1 && (s.home & 15) > m);	/* so there is no loop */
					paths[s.home] = 1;
					for (i = 0; e.what & PW_MORE; i++) { CHECK(i < 4 && e.say); POKE(OPEN + p, 0); }
				}
				CHECK((next > 0) == (m < 4 || m == CCO_STILL));	/* nobody is stuck */
			}
			CHECK(ends == (1 << CCO_BARREL | 1 << CCO_BOTTLE | 1 << CCO_LETTER | (angel == CCG_NOSTALGIA ? 1 << CCO_DRAWER : 0)));
		}
		cast = 0; angel = CCG_SLEPT; CHECK(!ftruncate(f.own, 0));
		/* too few bottles, and she asks again; five are taken */
		home = CCO_PRESSED; FROM(4); here(&f, &e, AT(PRESS), PE_ENTER, 0);
		POKE(PRESS, 2); CHECK(e.say == SAY_CEL_FEW && s.home == CCO_PRESSED && s.empties == 4);
		s.empties = 7; POKE(PRESS, 2); CHECK(e.say == SAY_CEL_BOTTLE && s.home == CCO_BOTTLE && s.empties == 2);
		/* a full one for an empty one; the cider leaves none */
		here(&f, &e, AT(MARIAN), PE_ENTER, 0); POKE(MARIAN, 0); POKE(MARIAN, 0); CHECK(e.say == SAY_MAR_2 && !e.what);
		POKE(MARIAN, 0); CHECK(e.say == SAY_MAR_ASKS && e.what == PW_ASK);
		POKE(MARIAN, 2); CHECK(s.empties == 2 && !s.cider);
		POKE(MARIAN, 1); POKE(MARIAN, 1); CHECK(e.say == SAY_MAR_SWAP && !s.empties && s.cider == 2);
		POKE(MARIAN, 0); CHECK(e.say == SAY_MAR_NONE && !e.what);
		s.empties = 9; s.cider = CC_CIDERS; POKE(MARIAN, 1); CHECK(e.say == SAY_MAR_FULL && s.empties == 9 && s.cider == CC_CIDERS);
		s.cider = 1; s.hp = s.mp = 1; s.tipsy = 0; s.venom = 0;
		CHECK(cc_cider(&s) == CCD_FINE && s.hp == s.hpmax && s.mp == s.mpmax && s.empties == 9 && s.tipsy == CC_SIP && cc_cider(&s) == CCD_NONE);
		/* the barrel: one stretch in five, one drink more, twice the sleep */
		home = CCO_BARREL; FROM(0); here(&f, &e, AT(ZENEK), PE_ENTER, 0);
		for (n = i = 0; i < 230; i++) {
			s.hp = s.mp = 1; s.tipsy = 0; s.steps = (uint32_t) (1150 + i);
			POKE(ZENEK, 0); CHECK(e.say == (s.hp == s.hpmax ? SAY_ZEN_OPEN : SAY_ZEN_SHUT) && (s.tipsy == CC_SIP) == (s.hp > 1));
			n += s.hp > 1;
		}
		CHECK(n == 46);
		s.coins = 9; s.tipsy = 0; s.venom = 0; i = (int) s.steps;
		CHECK(cc_beer(&s) == CCD_FINE && cc_beer(&s) == CCD_FINE && cc_beer(&s) == CCD_TIPSY && (int) s.steps == i);
		CHECK(cc_beer(&s) == CCD_ASLEEP && (int) s.steps == i + 2 * CC_NAP);
		/* the letter: euros first, then a coin, then nobody pays; five euros in 115 steps */
		for (k = 0; k < 3; k++) {
			CHECK(!ftruncate(f.own, 0));
			home = CCO_STILL; FROM(0); s.euros = k ? 4 : 6; s.coins = k < 2;
			here(&f, &e, AT(BOZENA), PE_ENTER, 0); POKE(BOZENA, 1);
			CHECK(s.euros == (k ? 4 : 1) && s.coins == (k == 0) && s.home == (k < 2 ? CCO_LETTER : CCO_STILL) && e.say == (k < 2 ? SAY_BOZ_1 : SAY_BOZ_POOR));
			if (k == 2) break;
			POKE(BOZENA, 0); POKE(BOZENA, 0); CHECK(e.say == SAY_BOZ_3 && !e.what);
			for (n = 0; n < 460; n++) { m = s.euros; POKE(BOZENA, 0); CHECK(e.say == (s.euros == m ? SAY_BOZ_NONE : SAY_BOZ_PAY)); s.steps++; }
			CHECK(s.euros == (k ? 4 : 1) + 15);
			s.euros = 253; s.steps += 115; POKE(BOZENA, 0); CHECK(s.euros == 255);
		}
		/* the drawer: a nap in each stretch, and the rat knows the way */
		CHECK(!ftruncate(f.own, 0));
		home = CCO_STILL | CCO_NOST; angel = CCG_NOSTALGIA; FROM(0);
		cc_home(&s, &w); CHECK(s.place == w.home);
		here(&f, &e, AT(IGNACY), PE_ENTER, 0); POKE(IGNACY, 1); POKE(IGNACY, 0); POKE(IGNACY, 0); CHECK(e.say == SAY_IGN_3 && !e.what);
		for (n = i = 0; i < 230; i++) { s.hp = s.mp = 1; s.tipsy = 9; POKE(IGNACY, 0); CHECK((s.tipsy == 0) == (e.say == SAY_IGN_NAP) && (s.hp == s.hpmax) == !s.tipsy); n += !s.tipsy; s.steps++; }
		CHECK(n == 10);
		cc_home(&s, &w); CHECK(s.place == CC_TAILOR && pl[CC_TAILOR].poi == CC_IGN && cc_poi(&s, &pl[CC_TAILOR]) == CC_IGN);
#undef FROM
		s = was; e.arg = 0; e.what = 0;
	}
	{	/* small certainties, television, the Honest Five, a courtyard, a bear */
		CcState was = s;
		CcPlace q;
		int bear = 0;

		CHECK(!ftruncate(f.own, 0));
		s.box = s.told = s.bear = 0; s.still = 0; s.tram = s.venom = s.tipsy = s.curious = s.absurd = s.joy = 0;
		s.coins = 0; s.pebbles = 0; s.sparks = 0; s.steps = 1000; s.hpmax = 30; s.mpmax = 20; e.arg = 0;
		memset(s.worn, 0, sizeof s.worn);
#define SAYS(p, a, l) do { POKE(p, a); CHECK(e.say == (l) && !e.what); } while (0)
#define ASKS(p, l) do { POKE(p, 0); CHECK(e.say == (l) && e.what == PW_ASK); } while (0)
#define MORE(p, a, l) do { POKE(p, a); CHECK(e.say == (l) && e.what == PW_MORE); } while (0)
#define ENTER(p, l) do { e.arg = 0; here(&f, &e, AT(p), PE_ENTER, 0); CHECK(e.say == (l)); } while (0)
		/* each greets once; what somebody else left in the pin is forgotten */
		{ uint8_t old[4] = { 9, 9, 9, 0 }; CHECK(pwrite(f.own, old, 4, ((long) AT(COP) * PINS + 2) * PIECE_OWN) == 4); }
		for (n = COP; n <= HENIEK; n++) for (k = 0; k < 2; k++) {
			e.arg = 0; here(&f, &e, AT(n), PE_ENTER, 0); CHECK((e.say != 0) == (k == 0) && !e.what);
		}
		/* the pendulum's news for Copernicus, as often as somebody carries it */
		SAYS(COP, 0, SAY_COP_ASKS); SAYS(COP, 0, SAY_COP_QUINT); SAYS(COP, 0, SAY_COP_AFTER);
		SAYS(PEND, 0, SAY_PEND_ASKS); CHECK(!s.told);
		for (k = 0; k < 2; k++) {
			SAYS(PEND, 0, SAY_PEND_TELLS); s.hp = s.mp = 1;
			MORE(COP, 0, SAY_COP_REPORT); CHECK(s.hp == 30 && s.mp == 20 && s.told == CCT_REPORTED);
			SAYS(COP, 0, SAY_COP_GIVES);
		}
		/* the doughnut: 23 steps, not with venom, one at a time */
		SAYS(STAS, 0, SAY_STAS_1);
		s.venom = 3; SAYS(STAS, 0, SAY_STAS_PALE); s.venom = 0;
		ASKS(STAS, SAY_STAS_ASKS); SAYS(STAS, 2, 0);
		s.hp = 10; s.mp = 19; s.tipsy = 30; s.immortal = 4; s.favour = CCF_UNSEEN; s.favour_left = 5;
		SAYS(STAS, 1, SAY_STAS_STOOD);
		CHECK(s.steps == 1023 && s.hp == 14 && s.mp == 20 && s.tipsy == 7 && !s.immortal && !s.favour && !s.favour_left && s.box == CCB_NUT);
		SAYS(STAS, 0, SAY_STAS_AFTER); s.box = 0; SAYS(STAS, 0, SAY_STAS_LATER);
		s.steps += CC_LATER; ASKS(STAS, SAY_STAS_ASKS); s.box = CCB_NUT;
		ASKS(PEND, SAY_PEND_NUT); SAYS(PEND, 2, 0); s.mp = 1;
		SAYS(PEND, 1, SAY_PEND_EATS); CHECK(!s.box && s.coins == 2 && s.mp == 20);
		s.box = CCB_NUT; SAYS(PEND, 0, SAY_PEND_AFTER); SAYS(PEND, 0, SAY_PEND_TELLS); CHECK(s.box == CCB_NUT);
		s.box = 0; s.told = 0;
		/* one box a game: whoever gets it, the others never do */
		for (i = 0; i < 3; i++) {
			CHECK(!ftruncate(f.own, 0));
			s.box = s.told = 0; s.coins = s.absurd = s.curious = 0;
			for (n = COP; n <= HENIEK; n++) here(&f, &e, AT(n), PE_ENTER, 0);
			SAYS(OLA, 0, SAY_OLA_1); SAYS(RPT, 0, SAY_RPT_1);
			ASKS(EDEK, SAY_EDEK_LEND); SAYS(EDEK, 2, 0); CHECK(!s.box);
			SAYS(EDEK, 1, SAY_EDEK_WARN); CHECK(s.box == CCB_BOX);
			ASKS(EDEK, SAY_EDEK_BACK); SAYS(EDEK, 2, SAY_EDEK_WARN);
			ASKS(OLA, SAY_OLA_ASKS); SAYS(OLA, 2, 0);
			ASKS(RPT, SAY_RPT_ASKS); SAYS(RPT, 2, 0); CHECK(s.box == CCB_BOX);
			if (i == 0) SAYS(EDEK, 1, SAY_EDEK_SHUT);
			else if (i == 1) { MORE(OLA, 1, SAY_OLA_OPENS); SAYS(OLA, 0, SAY_OLA_GIVES); SAYS(EDEK, 0, SAY_EDEK_OPEN); }
			else {
				POKE(RPT, 1); CHECK(e.say == SAY_RPT_GIVES && e.what == PW_GIFT && e.arg == CC_RERUN);
				SAYS(RPT, 0, SAY_RERUN_HOLD); SAYS(RPT, 0, SAY_RPT_AFTER); SAYS(EDEK, 0, SAY_EDEK_TV);
			}
			CHECK(s.box == CCB_EDEK << i && s.curious == (i == 0) && s.coins == 3 * (i == 1) && s.absurd == (i == 1));
			SAYS(EDEK, 0, SAY_EDEK_NOTE); CHECK(s.box & CCB_NOTE);
			for (k = 0; k < 3; k++) { SAYS(EDEK, 0, SAY_EDEK_AFTER); s.steps += CC_LATER; }
			SAYS(OLA, 0, SAY_OLA_2); SAYS(OLA, 0, i == 1 ? SAY_OLA_AFTER : SAY_OLA_1);
			SAYS(RPT, 0, i == 2 ? SAY_RPT_AFTER : SAY_RPT_2);
		}
		/* a lamp goes out for a star: any level of Circuit killer, when there is magic */
		SAYS(ASTRO, 0, SAY_ASTRO_ASKS); SAYS(ASTRO, 0, SAY_ASTRO_BIRDS); SAYS(LENA, 0, SAY_LENA_1);
		s.worn[CC_USED - 1] = 6; s.mp = 2; SAYS(ASTRO, 0, SAY_ASTRO_ASKS);
		s.mp = 3; MORE(ASTRO, 0, SAY_ASTRO_DARK); CHECK(!s.mp && s.sparks == 1 && s.told & CCT_DARK);
		SAYS(ASTRO, 0, SAY_ASTRO_GIVES); SAYS(ASTRO, 0, SAY_ASTRO_AFTER); CHECK(s.sparks == 1);
		SAYS(LENA, 0, SAY_LENA_DARK); SAYS(LENA, 0, SAY_LENA_2); SAYS(LENA, 0, SAY_LENA_3); SAYS(LENA, 0, SAY_LENA_AFTER);
		s.worn[CC_USED - 1] = 0; s.mp = 20;
		/* pebbles in fives */
		for (k = 0; k < 11; k++) {
			s.pebbles = (uint16_t) k; ASKS(QUINT, SAY_QUINT_ASKS);
			SAYS(QUINT, 1, k == 0 ? SAY_QUINT_NONE : k % 5 ? SAY_QUINT_ROUND : SAY_QUINT_FIVES);
			CHECK(s.pebbles == (k + 4) / 5 * 5);
		}
		s.pebbles = 0xFFFE; POKE(QUINT, 1); CHECK(s.pebbles == 0xFFFF);
		SAYS(QUINT, 2, SAY_QUINT_QUIZ); SAYS(QUINT, 2, SAY_QUINT_AFTER);
		/* no wind, for whoever looked out of the window */
		SAYS(WANDA, 0, SAY_WANDA_ASKS); SAYS(WANDA, 0, SAY_WANDA_S1);
		SAYS(KRYSIA, 0, SAY_KRYSIA_SKY); SAYS(KRYSIA, 0, SAY_KRYSIA_BIKE); SAYS(KRYSIA, 0, SAY_KRYSIA_BOX);
		SAYS(WANDA, 0, SAY_WANDA_TOLD); CHECK(s.still && !(s.told & CCT_SKY));
		for (k = 0; k < 500; k++) { here(&f, &e, AT(GUST), PE_ENTER, 0); CHECK(!e.say && !e.what); }
		s.steps += CC_LATER; s.weather = 0;
		for (k = n = 0; k < 500; k++) { s.hp = 30; here(&f, &e, AT(GUST), PE_ENTER, 0); n += e.say != 0; }
		CHECK(n > 30);
		for (k = 1; k < 6; k++) SAYS(WANDA, 0, SAY_WANDA_S1 + k % 5);
		SAYS(KRYSIA, 0, SAY_KRYSIA_SKY);
		s.box |= CCB_OLA; SAYS(KRYSIA, 0, SAY_KRYSIA_CAT);
		/* the test card, and the bench */
		s.tipsy = 0; SAYS(TEST, 0, SAY_TEST_1); s.tipsy = 40; SAYS(TEST, 0, SAY_TEST_FIX); CHECK(!s.tipsy);
		SAYS(TEST, 0, SAY_TEST_AFTER); SAYS(TEST, 0, SAY_TEST_2); SAYS(TEST, 0, SAY_TEST_3); SAYS(TEST, 0, SAY_TEST_1);
		ASKS(BORYS, SAY_BORYS_ASKS); SAYS(BORYS, 2, 0); s.hp = 1; SAYS(BORYS, 1, SAY_BORYS_SAT); CHECK(s.hp == 30);
		SAYS(BORYS, 0, SAY_BORYS_1); SAYS(BORYS, 0, SAY_BORYS_PRAGA); SAYS(BORYS, 0, SAY_BORYS_AFTER);
		here(&f, &e, AT(BARTOSH), PE_ENTER, 0); POKE(BARTOSH, 0); CHECK(!(s.told & CCT_BENCH));
		POKE(BARTOSH, 0); CHECK(e.say == SAY_BARTOSH + 2 && s.told & CCT_BENCH);
		s.coins = 0; SAYS(BORYS, 0, SAY_BORYS_1); SAYS(BORYS, 0, SAY_BORYS_TOLD); CHECK(s.coins == 2);
		SAYS(BORYS, 0, SAY_BORYS_AFTER); SAYS(BORYS, 0, SAY_BORYS_1); SAYS(BORYS, 0, SAY_BORYS_AFTER); CHECK(s.coins == 2);
		/* the feather */
		SAYS(HENIEK, 0, SAY_HENIEK_1); SAYS(PAWEL, 0, SAY_PAWEL_1); SAYS(PAWEL, 0, SAY_PAWEL_ASKS);
		MORE(HENIEK, 0, SAY_HENIEK_STAR); CHECK(s.box & CCB_FEATHER); SAYS(HENIEK, 0, SAY_HENIEK_GIVES);
		SAYS(HENIEK, 0, SAY_HENIEK_LENS);
		MORE(PAWEL, 0, SAY_PAWEL_GETS); CHECK(s.favour == CCF_UNSEEN && s.favour_left == 23 && !(s.box & CCB_FEATHER));
		SAYS(PAWEL, 0, SAY_PAWEL_GIVES); SAYS(PAWEL, 0, SAY_PAWEL_AFTER); SAYS(HENIEK, 0, SAY_HENIEK_1);
		/* the bear, at home by either way; the quiz has his ticket */
		for (i = 0; i < (int) w.places; i++) if (cc_place(wfd, &w, (unsigned) i, &q) && q.poi == CC_BEAR) bear = i;
		CHECK(bear == 1287);
		was.box = s.box;
		for (n = 0; n < 2; n++) {
			CHECK(!ftruncate(f.own, 0));
			s.bear = 0; s.tram = 1; s.coins = 0; s.box = 0;
			for (k = COP; k <= HENIEK; k++) here(&f, &e, AT(k), PE_ENTER, 0);
			cc_place(wfd, &w, (unsigned) bear, &q); CHECK(cc_poi(&s, &q) == CC_BEAR);
			SAYS(VOICE, 0, SAY_VOICE_1);
			ENTER(BEAR, SAY_BEAR); CHECK(e.what == PW_MORE && s.bear == CCM_MET);
			MORE(BEAR, 0, SAY_BEAR_1); SAYS(BEAR, 0, SAY_BEAR_2);
			ENTER(BEAR, 0);
			ASKS(BEAR, SAY_BEAR_ASKS);
			SAYS(BEAR, 2 - n, n ? SAY_BEAR_TRAM : 0);
			CHECK(cc_poi(&s, &q) == (n ? 0 : CC_BEAR));
			q.poi = CC_BROKEN; CHECK(cc_poi(&s, &q) == (n ? CC_SITS : CC_BROKEN));
			if (n) {
				POKE(BEAR, 0); CHECK(!e.say); ENTER(BEAR, 0);
				MORE(BROKEN, 0, SAY_BEAR_WAITS); SAYS(BROKEN, 0, SAY_BROKEN_KICK);
				s.box |= CCB_NUT; MORE(BROKEN, 0, SAY_BEAR_NUT); SAYS(BROKEN, 0, SAY_BEAR_KEEPS);
			} else {
				SAYS(BROKEN, 0, SAY_BROKEN_KICK);
				s.box |= CCB_NUT; SAYS(BEAR, 0, SAY_BEAR_NUT);
				for (k = 0; k < 7; k++) SAYS(BEAR, 0, SAY_BEAR_1 + (k + 2) % 5);
			}
			CHECK(!s.box && s.bear & CCM_FED);
			SAYS(VOICE, 0, SAY_VOICE_2); SAYS(VOICE, 0, SAY_VOICE_3); SAYS(VOICE, 0, SAY_VOICE_SEEN);
			SAYS(KRYSIA, 0, SAY_KRYSIA_BEAR); SAYS(KRYSIA, 0, SAY_KRYSIA_QUIZ);
			ASKS(QUIZ, SAY_QUIZ_Q1); SAYS(QUIZ, 2, SAY_QUIZ_WRONG); ASKS(QUIZ, SAY_QUIZ_Q2);
			SAYS(QUIZ, 1, SAY_QUIZ_SOURCE); ASKS(QUIZ, SAY_QUIZ_Q3); s.box = CCB_NOTE;
			SAYS(QUIZ, 1, SAY_QUIZ_WIN); CHECK(s.box == CCB_LODZ); ASKS(QUIZ, SAY_QUIZ_Q1);
			s.hp = s.mp = 1; s.venom = 5; s.tipsy = 5; k = (int) s.steps;
			MORE(n ? BROKEN : BEAR, 0, SAY_BEAR_TICKET);
			CHECK(!s.box && s.hp == 30 && s.mp == 20 && !s.venom && !s.tipsy && s.steps == (uint32_t) k + 23);
			q.poi = n ? CC_BROKEN : CC_BEAR; CHECK(cc_poi(&s, &q) == (n ? CC_SITS : CC_BEAR));
			if (n) { ENTER(BROKEN, SAY_BEAR_GONE); }	/* the game ended in between */
			else { MORE(BEAR, 0, SAY_BEAR_NIGHT); SAYS(BEAR, 0, SAY_BEAR_GONE); }
			CHECK(!CC_BEAR_IN(&s) && cc_poi(&s, &q) == (n ? CC_BROKEN : 0));
			q.poi = CC_VOICE; CHECK(cc_poi(&s, &q) == CC_GOODNIGHT);
			POKE(BEAR, 0); CHECK(!e.say && !e.what); ENTER(BEAR, 0);
			SAYS(BROKEN, 0, SAY_BROKEN_KICK);
			MORE(VOICE, 0, SAY_VOICE_BACK); CHECK(s.coins == 5); SAYS(VOICE, 0, SAY_VOICE_PAYS);
			SAYS(VOICE, 0, SAY_VOICE_AFTER); SAYS(VOICE, 0, SAY_VOICE_BACK); CHECK(s.coins == 5);
			POKE(HENIEK, 0); CHECK(e.say == SAY_HENIEK_HOME && e.what == PW_GIFT && e.arg == CC_HOMING);
			SAYS(HENIEK, 0, SAY_HOMING_HOLD); SAYS(HENIEK, 0, SAY_HENIEK_1); SAYS(HENIEK, 0, SAY_HENIEK_LENS); SAYS(HENIEK, 0, SAY_HENIEK_AFTER);
			ENTER(RADIO, SAY_BEAR_RADIO); here(&f, &e, AT(RADIO), PE_ENTER, 0); CHECK(e.say && e.say != SAY_BEAR_RADIO);
			s.box = CCB_NOTE; SAYS(QUIZ, 1, SAY_QUIZ_COINS); CHECK(!s.box && s.coins == 8);
			s.box = CCB_NOTE; SAYS(QUIZ, 1, SAY_QUIZ_SOURCE); CHECK(s.box);
			s.steps += CC_LATER; SAYS(QUIZ, 1, SAY_QUIZ_COINS);
		}
		/* the last throw once more: the same number, nothing thrown anew */
		memset(&t, 0, sizeof t); cc_being(bfd, 0, &b);
		for (k = 1; k <= 20; k++) {
			CcBlow r;

			s.foe_hp = b.hp; s.mp = 20; s.hp = 30; s.immortal = 5; t.fixed = (uint8_t) k; t.again = 1;
			r = cc_fight(&s, &b, &t, CCA_STRIKE);
			CHECK(r.d20 == k && !r.again && (r.dealt > 0) == (k == 20 || (k != 1 && k >= r.need)));
		}
		memset(&t, 0, sizeof t);
		e.event = PE_USE; here(&f, &e, 0, PE_USE, 0); CHECK(!t.rerun);
		s = was;
	}
	{	/* a lesson for a loaf, and a game that Loti has to lose */
		CcState was = s;
		CcPlace q = pl[w.home];
		int wins = 0;

		CHECK(!ftruncate(f.own, 0));
		s.school = 0; CHECK(cc_poi(&s, &q) == 0);
		s.school = CCN_DOWN; CHECK(cc_poi(&s, &q) == CC_KREDA);
		memset(s.pack, 0, sizeof s.pack); s.packed = 0; memset(s.worn, 0, sizeof s.worn); s.zogg = 0;
		here(&f, &e, AT(KREDA), PE_ENTER, 0); CHECK(e.say == SAY_KREDA);
		POKE(KREDA, 0); CHECK(e.what == PW_ASK && e.say == SAY_KREDA_ASKS);
		POKE(KREDA, 2); CHECK(e.say == SAY_KREDA_PLAN && !e.what);
		POKE(KREDA, 1); CHECK(e.say == SAY_KREDA_HUNGRY && !e.what && s.school == CCN_DOWN);
		(void) CC_PUT(&s, CCI_BREAD);
		POKE(KREDA, 1); CHECK(e.say == SAY_KREDA_GIVES && e.what == PW_GIFT && e.arg == CC_BREAK && !s.packed);
		POKE(KREDA, 0); CHECK(e.say == SAY_BREAK_HOLD && !e.what);
		for (k = 0; k < 6; k++) { POKE(KREDA, 0); CHECK(e.say == (k & 1 ? SAY_KREDA_AFTER : SAY_KREDA_NIKE)); }
		here(&f, &e, AT(NIKE), PE_ENTER, 0); CHECK(e.say == SAY_NIKE);
		s.pebbles = 0;
		POKE(NIKE, 0); CHECK(e.say == SAY_NIKE_WAITS && !e.what);
		s.worn[3] = CC_BREAK;
		POKE(NIKE, 0); CHECK(e.say == SAY_NIKE_POOR);
		s.pebbles = 4; s.zogg = CCO_SIGNED;
		POKE(NIKE, 0); CHECK(e.say == SAY_NIKE_CHEAT);
		POKE(NIKE, 0); CHECK(e.say == SAY_NIKE_POOR);
		s.pebbles = 6;
		for (k = 0; k < 200 && !(s.school & CCN_WON); k++) {
			POKE(NIKE, 0); CHECK(e.what == PW_ASK && e.say == SAY_NIKE_ASKS && s.pebbles == 6);
			POKE(NIKE, 1 + k % 2); wins += e.say == SAY_NIKE_LOSES;
		}
		CHECK(wins == k - 1 && e.say == SAY_NIKE_WINS && e.what == PW_GIFT && e.arg == CC_THROW && s.pebbles == 1);
		POKE(NIKE, 0); CHECK(e.say == SAY_THROW_HOLD && !e.what);
		POKE(NIKE, 0); CHECK(e.say == SAY_NIKE_AFTER);
		s = was; e.arg = 0;
	}
	{	/* a bad throw is thrown once more, a good one never */
		CcTurn plain, more;
		CcBeing b;
		CcState one, two;
		int good[2] = { 0, 0 };

		memset(&plain, 0, sizeof plain); more = plain; more.again = 1;
		memset(&b, 0, sizeof b); b.hp = 200; b.def = 11; b.die = 1; b.hit = 0;
		for (k = 0; k < 4000; k++) {
			CcBlow r, q;

			one = s; one.seed = (uint32_t) (k * 7919 + 1); one.foe_hp = 200; one.immortal = 0; one.hp = 20; two = one;
			r = cc_fight(&one, &b, &plain, CCA_STRIKE); q = cc_fight(&two, &b, &more, CCA_STRIKE);
			good[0] += r.dealt > 0; good[1] += q.dealt > 0;
			CHECK(!r.again && q.again == !r.dealt && (!r.dealt || q.d20 == r.d20));
		}
		CHECK(good[1] > good[0] + 500);
	}
	{	/* the secret tram, and what one can buy where it goes */
		CcState was = s, t;
		CcPlace q = pl[CC_DEPOT];
		Street v, u;
		unsigned door[CC_LOCALS];

		CHECK(!ftruncate(f.own, 0));
		s.tour = 0; CHECK(cc_poi(&s, &q) == 0 && cc_poi(&s, &pl[CC_WILANOW]) == CC_SECRET);
		s.place = CC_DEPOT; s.stands = 3; e.arg = 0;
		here(&f, &e, AT(SECRET), PE_ENTER, 0); CHECK(!e.say);	/* no tram, no word of it */
		s.tour = CCU_SECRET; CHECK(cc_poi(&s, &q) == CC_SECRET);
		here(&f, &e, AT(SECRET), PE_ENTER, 0); CHECK(e.say == SAY_SECRET);
		here(&f, &e, AT(SECRET), PE_ENTER, 0); CHECK(!e.say);
		here(&f, &e, AT(SECRET), PE_THING, 0); CHECK(e.what == PW_ASK && e.say == SAY_SECRET_ASKS && s.place == CC_DEPOT);
		e.arg = 2; here(&f, &e, AT(SECRET), PE_THING, 0); CHECK(!e.say && s.place == CC_DEPOT);
		e.arg = 1; here(&f, &e, AT(SECRET), PE_THING, 0);
		CHECK(e.say == SAY_SECRET_RIDE && s.place == CC_WILANOW && s.from == CC_DEPOT && !s.stands);
		here(&f, &e, AT(SECRET), PE_THING, 0);
		CHECK(e.say == SAY_SECRET_BACK && s.place == CC_DEPOT && s.from == CC_WILANOW);
		CHECK(!ftruncate(f.own, 0));
		s.place = CC_WILANOW; e.arg = 0; here(&f, &e, AT(SECRET), PE_ENTER, 0); CHECK(e.say == SAY_WILANOW);
		here(&f, &e, AT(LOCAL), PE_ENTER, 0); CHECK(!e.say && !e.what);
		here(&f, &e, AT(LOCAL), PE_THING, 0); CHECK(!e.say && e.what == PW_SCENE && e.arg == CCS_LOCAL);
		here(&f, &e, AT(CULTURE), PE_ENTER, 0); CHECK(e.say == SAY_CULTURE && !e.what);
		here(&f, &e, AT(CULTURE), PE_THING, 0); CHECK(!e.say && e.what == PW_SCENE && e.arg == CCS_CULTURE);
		/* all the streets are one: only the closed ways and the doors differ */
		memset(door, 0, sizeof door);
		for (i = CC_WILANOW; i < w.places; i++) {
			if (pl[i].poi >= CC_LOCAL && pl[i].poi < CC_SECRET) door[pl[i].poi - CC_LOCAL]++;
			q = pl[i]; q.poi = 0;
			view_make(&q, i, 0, v);
			for (k = 0; k < 4; k++) q.out[k] = CC_WILANOW;
			view_make(&q, 5, 0, u);
			for (k = 0; k < VIEW_W * VIEW_H; k++)
				CHECK(v[k / VIEW_W][k % VIEW_W] == u[k / VIEW_W][k % VIEW_W] || v[k / VIEW_W][k % VIEW_W] == V_GATE);
		}
		for (k = 0; k < CC_LOCALS; k++) CHECK(door[k] > 0);
		for (k = 0; k < CC_LOCALS; k++) for (i = 0; i < 2; i++) {
			memset(s.pack, 0, sizeof s.pack); s.packed = 0;
			s.pebbles = CC_PRICE - 1; s.lettuce = 0; s.hp = 1; s.mp = 0; s.tipsy = 3; s.venom = 9;
			t = s; CHECK(cc_buy(&s, k, i) == CCY_POOR && !memcmp(&s, &t, sizeof s));
			s.pebbles = 2 * CC_PRICE;
			CHECK(cc_buy(&s, k, i) == CCY_SOLD && s.pebbles == CC_PRICE);
			CHECK(s.pack[CCI_BEER] == (k == CCW_BAR && !i) && s.pack[CCI_BREAD] == (k == CCW_LUNCH && i));
			CHECK(s.pack[CCI_WINE] == (k == CCW_SHOP && !i) && s.lettuce == (k == CCW_SHOP && i));
			CHECK(!s.tipsy == (k == CCW_BAR && i) && !s.venom == (k == CCW_PHARMACY && !i));
			CHECK(s.hp == (k == CCW_LUNCH && !i ? s.hpmax : k == CCW_PHARMACY && i ? 6 : 1) && s.mp == (k == CCW_CAFE ? s.mpmax : 0));
			/* nothing is paid for what is of no use, or has no room */
			s.hp = s.hpmax; s.mp = s.mpmax; s.tipsy = s.venom = 0; s.lettuce = 1; s.pack[CCI_BEER] = s.pack[CCI_BREAD] = s.pack[CCI_WINE] = CC_FEW;
			t = s; n = cc_buy(&s, k, i);
			CHECK(n == ((k == CCW_BAR && !i) || (k == CCW_LUNCH && i) || k == CCW_SHOP ? CCY_FULL : CCY_NEEDLESS));
			CHECK(!memcmp(&s, &t, sizeof s));
		}
		s = was; e.arg = 0;
	}
	{	/* the snowman: a quarter of him goes in 115 steps, and he does not come back */
		CcState was = s;
		CcPlace q;
		static const uint32_t start[] = { 0, 22, 23, 70000, 1507000 };

		memset(&q, 0, sizeof q); q.poi = CC_BALWAN; e.arg = 0;
		for (k = 0; k < 5; k++) {
			s.snow = 0; s.steps = start[k];
			CHECK(cc_poi(&s, &q) == CC_BALWAN);
			here(&f, &e, AT(BALWAN), PE_ENTER, 0); CHECK(e.say == SAY_BALWAN && s.snow);
			here(&f, &e, AT(BALWAN), PE_ENTER, 0); CHECK(!e.say);
			here(&f, &e, AT(BALWAN), PE_THING, 0); CHECK(e.say == SAY_BALWAN_1 && !e.what);
			CHECK(cc_poi(&s, &q) == CC_BALWAN);
			for (i = 1; i < 6; i++) {
				s.steps += 115;
				here(&f, &e, AT(BALWAN), PE_ENTER, 0); CHECK(!e.say);
				here(&f, &e, AT(BALWAN), PE_THING, 0); CHECK(e.say == SAY_BALWAN_1 + (i < 3 ? i : 3));
				CHECK(cc_poi(&s, &q) == CC_MELT + (i < 3 ? i : 3) - 1);
			}
		}
		s = was;
	}
	{	/* the ring, begun by each of the four in turn */
		CcState was = s;

		for (k = 1; k <= 4; k++) {
			uint8_t hpmax, mpmax, curious;
			int j, who;

			CHECK(!ftruncate(f.own, 0));	/* nobody has met Loti */
			s = was; s.joy = 0; s.list = 0; s.errand = s.ring = 0; s.coins = 0; e.arg = 0;
			hpmax = s.hpmax; mpmax = s.mpmax; curious = s.curious;
			here(&f, &e, AT(ADMIRAL), PE_ENTER, 0); CHECK(e.say == SAY_ADMIRAL);
			here(&f, &e, AT(ADMIRAL), PE_THING, 0); CHECK(e.say == SAY_ADMIRAL_ASKS && !s.errand);
			for (j = 0; j < 4; j++) {	/* everybody waits */
				here(&f, &e, AT(RINGER + j), PE_ENTER, 0); CHECK(e.say == SAY_WES + 6 * j);
				here(&f, &e, AT(RINGER + j), PE_THING, 0); CHECK(e.say == SAY_WES + 6 * j + 1 && !s.errand);
			}
			if (k & 1) s.joy = CC_JOY;
			else s.list = CCL_HAS;
			here(&f, &e, AT(ADMIRAL), PE_THING, 0); CHECK(e.say == SAY_ADMIRAL_GIVES && s.errand == CCR_ORDER);
			here(&f, &e, AT(ADMIRAL), PE_THING, 0); CHECK(e.say == SAY_ADMIRAL_AFTER && s.errand == CCR_ORDER);
			here(&f, &e, AT(RINGER + k - 1), PE_THING, 0); CHECK(e.what == PW_ASK && e.say == SAY_RING_ASKS);
			e.arg = 2; here(&f, &e, AT(RINGER + k - 1), PE_THING, 0); CHECK(!e.what && !e.say && s.errand == CCR_ORDER);
			e.arg = 1; here(&f, &e, AT(RINGER + k - 1), PE_THING, 0);
			CHECK(e.say == SAY_WES + 6 * (k - 1) + 2 && s.errand == k && s.ring == (CCR_OUT | k));
			e.arg = 0;
			here(&f, &e, AT(RINGER + k - 1), PE_THING, 0); CHECK(e.say == SAY_WES + 6 * (k - 1) + 5);
			for (j = 1; j < 4; j++) {
				who = (k - 1 + j) % 4;
				/* the one after him cannot be served yet */
				here(&f, &e, AT(RINGER + (who + 1) % 4), PE_THING, 0);
				CHECK(e.say == SAY_WES + 6 * ((who + 1) % 4) + (j == 3 ? 5 : 1));
				here(&f, &e, AT(RINGER + who), PE_THING, 0);
				CHECK(e.say == SAY_WES + 6 * who + 3 && s.errand == who + 1);
			}
			here(&f, &e, AT(RINGER + k - 1), PE_THING, 0);
			CHECK(e.say == SAY_WES + 6 * (k - 1) + 4 && !s.errand && s.ring == (CCR_OUT | CCR_CLOSED | k));
			CHECK(s.hpmax == hpmax + 3 * (k == 1) && s.mpmax == mpmax + (k == 2) &&
			      s.curious == curious + (k == 3) && s.coins == 5 * (k == 4));
			for (j = 0; j < 4; j++) {
				here(&f, &e, AT(RINGER + j), PE_THING, 0); CHECK(e.say == SAY_WES + 6 * j + 5);
			}
			here(&f, &e, AT(ADMIRAL), PE_THING, 0); CHECK(e.say == SAY_ADMIRAL_AFTER && !s.errand);
		}
		s = was; e.arg = 0;
	}
	{	/* Praga: the king taxes once in 23 steps, and 115 after a flower */
		CcState was = s;

		s.coins = 2; s.pebbles = 1; s.flower = 0; s.packed = 0; memset(s.pack, 0, sizeof s.pack);
		e.arg = 0;
		here(&f, &e, AT(UBU), PE_ENTER, 0); CHECK(e.say == SAY_UBU && s.coins == 2);
		s.steps += 22; here(&f, &e, AT(UBU), PE_ENTER, 0); CHECK(!e.say && s.coins == 2);
		s.steps++; here(&f, &e, AT(UBU), PE_ENTER, 0); CHECK(e.say == SAY_UBU_TAX && s.coins == 1 && s.pebbles == 1);
		here(&f, &e, AT(UBU), PE_THING, 0); CHECK(e.say == SAY_UBU_ASKS && s.coins == 1);
		here(&f, &e, AT(FLORA), PE_ENTER, 0); CHECK(e.say == SAY_FLORA);
		here(&f, &e, AT(FLORA), PE_THING, 0); CHECK(e.what == PW_ASK && e.say == SAY_FLORA_ASKS && s.coins == 1);
		e.arg = 2; here(&f, &e, AT(FLORA), PE_THING, 0); CHECK(!e.what && s.coins == 1 && !s.flower);
		e.arg = 1; here(&f, &e, AT(FLORA), PE_THING, 0); CHECK(e.say == SAY_FLORA_GIVES && !s.coins && s.flower == 1);
		e.arg = 0; here(&f, &e, AT(FLORA), PE_THING, 0); CHECK(e.say == SAY_FLORA_AFTER && !e.what);
		here(&f, &e, AT(UBU), PE_THING, 0); CHECK(e.say == SAY_UBU_FLOWER && !s.flower);
		here(&f, &e, AT(UBU), PE_THING, 0); CHECK(e.say == SAY_UBU_SMELLS);
		here(&f, &e, AT(FLORA), PE_THING, 0); CHECK(e.say == SAY_FLORA_BROKE && !e.what);
		s.steps += 114; here(&f, &e, AT(UBU), PE_ENTER, 0); CHECK(!e.say && s.pebbles == 1);
		s.steps++; here(&f, &e, AT(UBU), PE_ENTER, 0); CHECK(e.say == SAY_UBU_PEBBLE && !s.pebbles);
		s.steps += 23; here(&f, &e, AT(UBU), PE_ENTER, 0); CHECK(e.say == SAY_UBU_AIR && !s.pebbles && !s.coins);
		/* the pony: bread, one place on, away from where Loti came */
		here(&f, &e, AT(BALDY), PE_ENTER, 0); CHECK(e.say == SAY_BALDY);
		here(&f, &e, AT(BALDY), PE_THING, 0); CHECK(e.say == SAY_BALDY_ASKS && !e.what);
		for (k = 0; k < 2; k++) {
			for (i = 0; i < w.places && pl[i].poi != CC_BALDY; i++) ;
			CHECK(pl[i].kind == CC_TUNNEL);
			s.place = (uint16_t) i; s.from = pl[i].out[k ? CC_N : CC_S]; s.favour = 0;
			CHECK(CC_PUT(&s, CCI_BREAD));
			e.arg = 0; here(&f, &e, AT(BALDY), PE_THING, 0); CHECK(e.what == PW_ASK && s.pack[CCI_BREAD] == 1);
			e.arg = 1; here(&f, &e, AT(BALDY), PE_THING, 0);
			CHECK(e.what == PW_RIDE && e.arg == (k ? CC_S : CC_N) && pl[i].out[e.arg] != s.from && pl[i].out[e.arg] != CC_NONE);
			CHECK(!s.packed && s.favour == CCF_UNSEEN && s.favour_left == CCF_STEPS && e.say == SAY_BALDY_RIDE);
		}
		/* Bohdan Boneh: out with the venom, else a charm; never for nothing */
		s.coins = 1; s.venom = 3; s.ward = 0; e.arg = 0;
		here(&f, &e, AT(BONEH), PE_ENTER, 0); CHECK(e.say == SAY_BONEH);
		here(&f, &e, AT(BONEH), PE_THING, 0); CHECK(e.say == SAY_BONEH_BROKE && s.coins == 1);
		s.coins = 5;
		here(&f, &e, AT(BONEH), PE_THING, 0); CHECK(e.what == PW_ASK && s.venom == 3);
		e.arg = 2; here(&f, &e, AT(BONEH), PE_THING, 0); CHECK(!e.say && s.coins == 5);
		e.arg = 1; here(&f, &e, AT(BONEH), PE_THING, 0); CHECK(e.say == SAY_BONEH_OUT && !s.venom && !s.ward && s.coins == 3);
		here(&f, &e, AT(BONEH), PE_THING, 0); CHECK(e.say == SAY_BONEH_PAINT && s.ward && s.coins == 1 && s.wares & CCW_PAINTED);
		e.arg = 0; here(&f, &e, AT(BONEH), PE_THING, 0); CHECK(e.say == SAY_BONEH_CLEAN && s.coins == 1);
		/* Master Bartosh: five things in turn, and nothing happens */
		here(&f, &e, AT(BARTOSH), PE_ENTER, 0); CHECK(e.say == SAY_BARTOSH);
		for (k = 0; k < 11; k++) {
			here(&f, &e, AT(BARTOSH), PE_THING, 0); CHECK(e.say == SAY_BARTOSH_1 + k % 5 && !e.what);
		}
		here(&f, &e, AT(BARTOSH), PE_ENTER, 0); CHECK(!e.say);
		s = was; e.arg = 0;
	}
	/* the Bar Janusz: the last one, and then he is a regular */
	here(&f, &e, AT(JANUSZ), PE_ENTER, 0); CHECK(e.say == SAY_JANUSZ);
	here(&f, &e, AT(JANUSZ), PE_THING, 0); CHECK(e.what == PW_ASK && !s.janusz);
	e.arg = 2; here(&f, &e, AT(JANUSZ), PE_THING, 0); CHECK(!e.what && s.dollars == 1);
	e.arg = 1; here(&f, &e, AT(JANUSZ), PE_THING, 0);
	CHECK(e.what == PW_SCENE && e.arg == CCS_JANUSZ && !s.dollars && s.janusz);
	e.arg = 0; here(&f, &e, AT(JANUSZ), PE_THING, 0); CHECK(e.what == PW_SCENE && !e.say);
	e.arg = 0; s.janusz = 0; here(&f, &e, AT(JANUSZ), PE_THING, 0); CHECK(!e.what && e.say == SAY_JANUSZ_BROKE);
	CHECK(SAY_COCOAS == 100 && !cc_cocoa(&s));
	i = s.mpmax; s.mp = 1; s.coins = 0;
	CHECK(!cc_kebab(&s) && s.mpmax == i && !s.kebab);
	s.coins = 2;
	CHECK(cc_kebab(&s) == 2 && s.mpmax == i + 2 && s.mp == 3 && s.coins == 1);
	CHECK(cc_kebab(&s) == 1 && s.mpmax == i + 2 && s.mp == 3 && !s.coins);
	s.coins = 1; s.hp = 1; s.mp = 0; s.tipsy = CC_SIP;
	CHECK(cc_cocoa(&s) && s.hp == s.hpmax && s.mp == s.mpmax && !s.tipsy && !s.coins);
	e.arg = 0;
	cc_new(&s, &w, 9); CHECK(CC_PUT(&s, CCI_BEER)); s.hp = 1;		/* or he drinks it himself */
	CHECK(cc_takeaway(&s) == CCD_FINE && s.hp == s.hpmax && !s.packed && s.empties == 1 && cc_takeaway(&s) == CCD_NONE);
	cc_new(&s, &w, 9); s.coins = 3; s.hp = 2; s.mp = 4;
	CHECK(cc_beer(&s) == CCD_FINE && s.hp == s.hpmax && s.mp == 4 && s.coins == 2);
	CHECK(cc_beer(&s) == CCD_TIPSY && cc_beer(&s) == CCD_ASLEEP && !s.coins && s.mp == 2);
	CHECK(cc_beer(&s) == CCD_NONE);
	cc_new(&s, &w, 9); wine(&s, 5); s.hp = 1; s.mp = 0; s.steps = 7; s.favour = CCF_UNSEEN; s.favour_left = 9;
	CHECK(cc_drink(&s) == CCD_FINE && s.mp == s.mpmax && s.pack[CCI_WINE] == 4);
	s.mp = 0;
	CHECK(cc_drink(&s) == CCD_TIPSY && s.mp == s.mpmax && s.steps == 7 && s.favour);
	CHECK(cc_drink(&s) == CCD_ASLEEP && s.mp == s.mpmax / 2 && s.steps == 7 + CC_NAP && s.hp == 5);
	CHECK(!s.pack[CCI_WINE] && !s.tipsy && !s.favour && cc_drink(&s) == CCD_NONE);
	wine(&s, 1); s.tipsy = CC_SIP; s.hp = s.hpmax;	/* one a while ago is no harm */
	CHECK(cc_drink(&s) == CCD_TIPSY && s.hp == s.hpmax);
	for (n = 0; n < 2; n++) {	/* venom goes on in his sleep */
		cc_new(&s, &w, 9); wine(&s, 1); s.tipsy = 2 * CC_SIP; s.venom = 1; s.hp = 5; s.ward = (uint8_t) n;
		CHECK(cc_drink(&s) == (n ? CCD_ASLEEP : CCD_DEAD) && s.hp == n);
	}
	/* venom kills without a rat's charm; with one it wears off */
	for (n = 0; n < 2; n++) {
		cc_new(&s, &w, 9); s.venom = 1;
		s.ward = (uint8_t) n;
		for (i = 1; i < 300 && !cc_venom(&s) && s.venom; i++) ;
		CHECK(n ? s.hp > 0 && !s.venom && !s.ward && i == CC_VENOM : s.hp == 0 && i == 40);
	}
	s.venom = 1; s.immortal = 1; s.ward = 0;
	for (i = 0; i < 1000; i++) CHECK(!cc_venom(&s) && s.venom);
	/* while he is immortal no blow ends him, and the turns run out */
	cc_being(bfd, 2, &b); b.hit = 30; b.die = 20;
	memset(&t, 0, sizeof t);
	cc_new(&s, &w, 9); s.immortal = CC_IMMORTAL; s.foe_hp = 255;
	for (i = 0; i < CC_IMMORTAL; i++) CHECK(cc_fight(&s, &b, &t, CCA_TRICK).end == CCR_ON);
	CHECK(s.immortal == 0 && s.hp >= 1);

	/* skills: a safe of level 3 gives way to the third version only */
	e.event = PE_THING; e.thing = PT_SAFE; e.arg = 3;
	for (n = 1; n <= 3; n++) CHECK(native[n](&e) == (n == 3));
	/* melee, regeneration and shield 3 together against the goshawk */
	cc_being(bfd, 2, &b);
	for (n = 0; n < 2; n++)
		for (i = 0; i < 1000; i++) {
			int end = CCR_ON;
			cc_new(&s, &w, (uint32_t) i * 31 + 1);
			s.foe_hp = b.hp;
			if (n) { cc_give(&s, 12); cc_give(&s, 15); cc_give(&s, 18); }
			while (end == CCR_ON) {
				memset(&t, 0, sizeof t);
				e.event = PE_TURN; e.being = b.flags;
				piece_loti(&f, &g, &e);
				end = cc_fight(&s, &b, &t, CCA_STRIKE).end;
			}
			won[n] += end == CCR_WON;
		}
	printf("goshawk beaten: bare %d, with three gifts %d of 1000\n", won[0], won[1]);
	CHECK(won[1] > won[0] + 300);
	/* using a skill costs magic; one that is not for use costs nothing */
	memset(&t, 0, sizeof t); s.mp = 5;
	CHECK(piece_use(&f, &g, &e, 22) == 1 && s.mp == 1 && t.hidden == 2);
	CHECK(piece_use(&f, &g, &e, 22) == -2 && piece_use(&f, &g, &e, 1) == -1 && s.mp == 1);
	e.event = PE_TURN;
	/* skills and clothes work side by side */
	cc_give(&s, 42); memset(&t, 0, sizeof t);
	CHECK(piece_loti(&f, &g, &e) == 4 && t.armor == 4);

	/* the longest piece fills the buffer, a longer one is refused */
	size = lseek(real, 0, SEEK_END);
	CHECK(size > 0 && size < 60000 && pread(real, all, (size_t) size, 0) == size);
	n = temp();
	for (k = 0; k < 2; k++) {
		PieceHead *h = (PieceHead *) (void *) (all + 32);
		uint32_t sum = 2166136261UL;
		const uint8_t *q = (const uint8_t *) h + 4;
		h->off = (uint32_t) size; h->size = (uint16_t) (PIECE_MOST + 2 * k);
		for (i = 0; i < 28; i++) sum = (sum ^ q[i]) * 16777619UL;
		for (i = 0; i < h->size; i++) sum = (sum ^ all[size + i]) * 16777619UL;
		h->sum = sum;
		CHECK(pwrite(n, all, sizeof all, 0) == sizeof all);
		g.n = 0; room[PIECE_MOST / 4] = 0x5A5A5A5AUL;
		CHECK(piece_load(n, 1, &g) == !k && room[PIECE_MOST / 4] == 0x5A5A5A5AUL);
	}
	g.n = 0; g.room = 8;
	CHECK(!piece_load(n, 3, &g) || g.h.size <= 8);	/* nor past a small buffer */
	g.room = PIECE_MOST;
	/* one wrong byte: refused, never run */
	CHECK(piece_load(n, 2, &g));
	all[g.h.off] ^= 1;
	CHECK(pwrite(n, all, sizeof all, 0) == sizeof all);
	CHECK(piece_load(n, 2, &g));		/* still in the buffer, not read */
	g.n = 0;
	CHECK(!piece_load(n, 2, &g) && g.n == 0);
	close(n);
	close(f.pins); close(f.own);
}

/* A guest comes to a place whose card has these bytes: the lines he says. */
static int says(const PieceFiles *f, PieceEnv *e, int place, int event, int own0, int own1)
{
	uint8_t own[PIECE_OWN] = { 0, 0, 0, 0 };

	own[0] = (uint8_t) own0; own[1] = (uint8_t) own1;
	CHECK(pwrite(f->own, own, sizeof own, (long) place * PINS * PIECE_OWN) == sizeof own);
	e->what = 0;
	here(f, e, place, event, 0);
	return e->say;
}

/* Three places had others in 1.0 and 1.1, and the pins file of a game goes on:
 * what a cat or a radio left is not taken for the guest's, and what 1.2 and 1.3
 * wrote there is not lost. */
static void old_places(int wfd, int real, int pins)
{
	enum { LUCE = 1034, BARBARA = 1563, KNIGHT = 2017, OWN = PINS * PIECE_OWN };
	CcWorld w;
	CcState s;
	PieceEnv e;
	PieceFiles f;
	uint8_t own[PIECE_OWN];
	int met, beaten, k, i, n, m;

	cc_world(wfd, &w);
	CHECK(pl[LUCE].poi == 18 && pl[BARBARA].poi == 21 && pl[KNIGHT].poi == CC_CASTLE);
	f.reg = real; f.pins = pins; f.own = temp();
	memset(&e, 0, sizeof e);
	e.s = &s; e.roll = cc_roll;
#define LESSONS(wins0)	for (i = n = 0; i < 40; i++) { \
		s.wins = (uint8_t) ((wins0) + i); e.arg = 0; wine(&s, 1); \
		here(&f, &e, LUCE, PE_THING, 0); \
		if (e.what & PW_GIFT) n++; \
	}
	/* only a cat was there: all three lessons, and the first one at once */
	for (met = 0; met < 256; met++) for (beaten = 0; beaten <= (met > 0); beaten++) {
		cc_new(&s, &w, 9); wine(&s, 1);
		CHECK(says(&f, &e, LUCE, PE_THING, beaten, met) == SAY_LUCE && e.what & PW_GIFT);
		LESSONS(0); CHECK(n == 2);
	}
	/* k lessons of 1.2 or 1.3 after m meetings with a cat; the levels tell */
	for (k = 1; k <= 3; k++) for (m = 0; m + k <= 3; m++) {
		cc_new(&s, &w, 9); s.wins = 23;
		for (i = 0; i < k; i++) cc_give(&s, 10 + i);
		wine(&s, 1);
		CHECK(says(&f, &e, LUCE, PE_THING, 20, k + m) == SAY_LUCE_DRINKS);
		CHECK(pread(f.own, own, sizeof own, (long) LUCE * OWN) == sizeof own);
		CHECK(own[0] == 20 && own[1] == k && own[3] == 'L');
		/* sorted out once: from here on only his own count is believed */
		memset(s.bag, 0, sizeof s.bag);
		LESSONS(23); CHECK(n == 3 - k);
	}
	/* one lesson before any win looks like one meeting: the level tells */
	cc_new(&s, &w, 9); cc_give(&s, 10); wine(&s, 1);
	CHECK(says(&f, &e, LUCE, PE_THING, 0, 1) == SAY_LUCE_DRINKS);
	/* Bat Barbara: a radio counted, she has not asked yet */
	e.thing = PT_PUB;
	for (i = 0; i <= SAY_RADIOS; i++) {
		cc_new(&s, &w, 9);
		CHECK(says(&f, &e, BARBARA, PE_THING, i, 0) == SAY_BARBARA);
		here(&f, &e, BARBARA, PE_THING, 0); CHECK(e.say == 0);
		s.known = CCK_BARBARA;		/* met, but she never could ask */
		CHECK(says(&f, &e, BARBARA, PE_THING, i, 0) == (i == 1 ? 0 : SAY_BARBARA));
	}
	/* and one bottle on John's tab is all, whatever the radio had said */
	for (i = 0; i <= SAY_RADIOS; i++) {
		cc_new(&s, &w, 9); s.known = CCK_BARBARA | CCK_JOHN;
		CHECK(says(&f, &e, BARBARA, PE_THING, i, 1) == 0 && s.packed == 0);
		CHECK(says(&f, &e, BARBARA, PE_ENTER, i, 0) == 0 && s.packed == 0);
		CHECK(says(&f, &e, BARBARA, PE_THING, i, 0) == SAY_BARBARA_KNOWS && s.packed == 1);
		here(&f, &e, BARBARA, PE_THING, 0); CHECK(e.say == 0 && s.packed == 1);
	}
	e.thing = 0;
	/* the knight: only a cat counted meetings */
	for (met = 0; met < 256; met++) for (beaten = 0; beaten < 2; beaten++) {
		cc_new(&s, &w, 9);
		CHECK(says(&f, &e, KNIGHT, PE_ENTER, beaten, met) == (beaten && !met ? 0 : SAY_KNIGHT));
		here(&f, &e, KNIGHT, PE_ENTER, 0); CHECK(e.say == 0);
	}
	s.quest = CCQ_DIPLOMA;			/* they know each other */
	CHECK(says(&f, &e, KNIGHT, PE_ENTER, 1, 5) == 0);
}

static void friends(int wfd, int bfd, int rfd)
{
	CcWorld w;
	CcState s;
	CcPlace q[2];
	RatFile f;
	RatFacts r;
	RatMemory m, z;
	RatLine l;
	CcBeing b;
	int mem = temp(), i, n, k, seen = 0, local = 0, passed[3] = { 0, 0, 0 }, came = 0, waited = 0;

	cc_world(wfd, &w);
	/* each cockroach is Gulik; the first two show both favours */
	cc_new(&s, &w, 77);
	CHECK(cc_gulik(&s) == CCF_UNSEEN && cc_gulik(&s) == CCF_SPARKS && s.guliks == 2);
	for (k = CCF_NONE; k < CCF_KINDS; k++)
		for (i = 0; i < 20000; i++) {
			s.favour = (uint8_t) k;
			n = cc_meet(&s, bfd, &pl[w.home], 0);
			if (n < 0) continue;
			CHECK(cc_being(bfd, n & 0xFF, &b));
			/* only cats and people come up to Loti */
			CHECK(!(n & CC_WAITS) == (CC_PERSON(b.flags) || !strcmp(b.name, "cat")) && !(b.flags & CCB_SPRINGS) == !!strcmp(b.name, "squirrel"));
			if (n & CC_WAITS) { CHECK(!(n & CC_PASSED)); waited++; n |= cc_pass(&s, &b); }
			else came++;
			if (!(n & CC_PASSED)) continue;
			passed[k]++;
			CHECK(!(b.flags & CCB_BLIND) &&
			      !(b.flags & CCB_MACHINE) == (k == CCF_UNSEEN));
		}
	CHECK(passed[0] == 0 && passed[1] > 500 && passed[2] > 500 && came > 500 && waited > 500);
	while (s.guliks < 5) { cc_gulik(&s); CHECK(s.favour_left == (s.guliks == 5 ? CCF_ERIS : CCF_STEPS)); }
	cc_gulik(&s);
	q[0].out[0] = q[1].out[0] = 0;
	for (i = 0; i < CCF_STEPS; i++) { CHECK(s.favour != CCF_NONE); cc_go(&s, q, 0); }
	CHECK(s.favour == CCF_NONE);		/* and it wears off */

	CHECK(sizeof(RatFile) == 8 && sizeof(RatFacts) == 16 && sizeof(RatLine) == 92 &&
	      sizeof(RatMemory) == 16);
	CHECK(rat_file(rfd, &f));
	/* the same street, mostly the same rat; the whole city, all of them */
	for (i = n = 0; i < 1000; i++) {
		k = rat_here(&s, rfd, &f, &pl[w.home]);
		if (i == 0) local = k;
		n += k == local;
	}
	CHECK(n > 600 || n < 200);	/* the first one may have been a visitor */
	for (i = 0; i < w.places; i++) seen |= 1 << rat_here(&s, rfd, &f, &pl[i]);
	CHECK(seen == (1 << f.rats) - 1);

	/* a rat never met knows nothing; one met remembers; its friends hear */
	cc_new(&s, &w, 3);
	rat_facts(rfd, &f, 0, &r);
	CHECK(strcmp(r.name, "Arrano") == 0);
	CHECK(rat_meet(&s, mem, 0, &r, &m) == RAT_NOBODY && m.met == 1);
	CHECK(rat_says(&s, rfd, &f, &r, &m, &l) && strstr(l.text, "I am Arrano"));
	CHECK(rat_says(&s, rfd, &f, &r, &m, &l) && l.again);
	CHECK(rat_part(mem, 0, &m));
	s.steps = 50;
	CHECK(rat_meet(&s, mem, 0, &r, &m) == RAT_NOBODY && m.met == 2);
	CHECK(rat_says(&s, rfd, &f, &r, &m, &l) && strstr(l.text, "You came back"));
	rat_part(mem, 0, &m);
	rat_facts(rfd, &f, 1, &r);		/* Beltz, a friend of Arrano */
	CHECK(rat_meet(&s, mem, 1, &r, &z) == 0 && z.met == 1);
	CHECK(rat_says(&s, rfd, &f, &r, &z, &l) && strstr(l.text, "Beltz"));
	CHECK(rat_says(&s, rfd, &f, &r, &z, &l) && l.sent);
	rat_part(mem, 1, &z);
	CHECK(rat_meet(&s, mem, 1, &r, &z) == RAT_NOBODY);	/* told once */
	/* every rat: all it has to say in ten meetings, each line once */
	for (i = 0; i < f.rats; i++) {
		int gift = 0;
		CHECK(rat_facts(rfd, &f, i, &r));
		s.quest = 0;
		for (k = 0; k < 10; k++) {
			if (k == 8) s.quest = CCQ_APPLE;
			rat_meet(&s, mem, i, &r, &m);
			for (n = 0; rat_says(&s, rfd, &f, &r, &m, &l) && !l.again; n++) {
				if (l.gift) { gift++; CHECK(l.gift <= 24 && cc_owns(&s, l.gift)); }
			}
			rat_part(mem, i, &m);
		}
		CHECK(gift == 1);
		CHECK(m.told == ((uint32_t) 1 << (r.count - 1)) - 1);
	}
	close(mem);
}

static void calendar(void)
{
	static const struct { int year, yday; const char *text; } day[] = {
		{ 2026, 356, "Boomtime, The Aftermath 65, 3192 YOLD" },
		{ 2026, 0, "Sweetmorn, Chaos 1, 3192 YOLD" },
		{ 2026, 364, "Setting Orange, The Aftermath 73, 3192 YOLD" },
		{ 2024, 58, "Prickle-Prickle, Chaos 59, 3190 YOLD" },
		{ 2024, 59, "St. Tib's Day, 3190 YOLD" },
		{ 2024, 60, "Setting Orange, Chaos 60, 3190 YOLD" },
		{ 2024, 365, "Setting Orange, The Aftermath 73, 3190 YOLD" },
		{ 2100, 59, "Setting Orange, Chaos 60, 3266 YOLD" },
	};
	Discord d;
	char text[DISCORD_TEXT];
	int i, y;

	for (i = 0; i < 8; i++) {
		discord(day[i].year, day[i].yday, &d);
		CHECK(discord_text(&d, text) == (int) strlen(day[i].text) &&
		      strcmp(text, day[i].text) == 0);
	}
	for (y = 2023; y < 2025; y++)
		for (i = 0; i < 365 + (y == 2024); i++) {
			discord(y, i, &d);
			CHECK(discord_text(&d, text) < DISCORD_TEXT && d.day <= 73 && d.season < 5);
		}
	CHECK(strcmp(discord_week(4), "Setting Orange") == 0 && SAY_DAY5 == SAY_DAY1 + 4);
}

/* Around the cell c to every way out, to the one who lives here, and into c. */
static int walk(const CcPlace *p, Street v, int hx, int hy, int c)
{
	uint8_t on[2 * VIEW_MOST - 1][2 * VIEW_MOST - 1];
	int more = 1, x, y, a, b, d, e, out = 0, home = 0, met = 0, near = 0;
	Street u;

	memcpy(u, v, sizeof(Street));
	memset(on, 0, sizeof on);
	if (!view_open(v, hx, hy)) return 0;
	on[hy][hx] = 1;
	while (more)
		for (more = y = 0; y < 2 * view_h - 1; y++) for (x = 0; x < 2 * view_w - 1; x++) {
			if (!on[y][x]) continue;
			if (view_door(p, x, y)) out |= 1 << CC_V;
			for (d = 0; d < 4; d++) {
				a = x; b = y;
				e = view_step(p, v, &a, &b, d);
				if (e == 2) out |= 1 << d;
				if (e == 1 && !on[b][a]) more = on[b][a] = 1;
				if (e == 0) { met |= view_touch(c, x, y, d); home |= view_touch(VIEW_HOME, x, y, d); }
			}
		}
	for (d = 0; d < 5; d++) if (p->out[d] != CC_NONE && !(out >> d & 1)) return 0;
	near = p->poi >= CC_SIREN && p->poi <= CC_UNIQUE;
	return met && (home || !near);
}

/* Nobody walks long without an aim (#810): from every place somebody, or a thing
 * to walk into, is near.  Pigeons do not count.  Uneven is right, but the farthest
 * place is at most four times as far as the mean. */
static void stretches(int wfd)
{
	static uint16_t far[CC_WILANOW + 1024];
	CcWorld w;
	unsigned i, d, sum = 0, most = 0, left, before;
	int k;

	cc_world(wfd, &w);
	CHECK(w.places <= sizeof far / sizeof far[0]);
	for (left = i = 0; i < w.places; i++) {
		far[i] = pl[i].poi >= CC_SIREN && pl[i].poi != CC_PIGEON && pl[i].poi != CC_PIGEON2 ? 0 : 999;
		left += far[i] == 999;
	}
	for (d = 1, before = 0; left && left != before; d++) {
		before = left;
		for (i = 0; i < w.places; i++) for (k = 0; far[i] == 999 && k < 5; k++)
			if (pl[i].out[k] != CC_NONE && far[pl[i].out[k]] == d - 1) { far[i] = (uint16_t) d; left--; }
	}
	for (i = 0; i < w.places; i++) { sum += far[i]; if (far[i] > most) most = far[i]; }
	printf("stretches: %u.%02u steps to somebody, %u at most\n", sum / w.places, sum * 100 / w.places % 100, most);
	CHECK(!left && most <= 8 && most * w.places <= 4 * sum);
}

/* In every place each way out can be walked to from wherever Loti appears. */
static void views(int wfd)
{
	int spots[CC_KINDS] = { 0 }, asked[CC_KINDS] = { 0 };
	CcWorld w;
	Street v, u;
	unsigned i, bad = 0, used[V_TILES];
	int d, e, x, y, from, below;

	memset(used, 0, sizeof used);
	cc_world(wfd, &w);
	for (i = 0; i < w.places; i++) {
		const CcPlace *p = &pl[i];
		below = p->out[CC_V] == CC_NONE ? 0 : pl[p->out[CC_V]].kind;
		view_make(p, i, below, v); view_make(p, i, below, u);
		if (memcmp(u, v, sizeof(Street)) != 0) bad++;
		for (y = 0; y < view_h; y++) for (x = 0; x < view_w; x++) used[v[y][x]]++;
		/* one advertising column, two in a large street and never both on the screen */
		for (d = y = 0; y < view_h; y++) for (x = 0; x < view_w; x++) {
			if (!V_POSTERS(p, v[y][x])) continue;
			if (d++) CHECK(x - from > VIEW_W || from - x > VIEW_W || y - e > VIEW_H);
			from = x; e = y;
			if (x) CHECK(!V_GUEST(v[y][x - 1]) && v[y][x - 1] != V_WAITS);
			if (x < view_w - 1) CHECK(!V_GUEST(v[y][x + 1]) && v[y][x + 1] != V_WAITS);
		}
		CHECK(d <= (view_w > VIEW_W || view_h > 8 ? 2 : 1));
		/* the pavement beside a road is free, but for who lives there and the post */
		if (p->kind == CC_STREET && !p->look && (p->size == CC_SMALL || p->size == CC_DEEP || p->size == CC_TALL)) {
			int along = p->out[CC_E] != CC_NONE || p->out[CC_W] != CC_NONE;

			for (y = 0; y < view_h; y++) for (x = 0; x < view_w; x++) {
				e = p->out[2 * y < view_h ? CC_N : CC_S] != CC_NONE && (x == VIEW_LEFT + 2 || x == VIEW_LEFT + 5);
				if (along && (y == VIEW_LOW || y == VIEW_UP)) e = 1;
				if (e && v[y][x] < V_WAITS && !V_GUEST(v[y][x])) CHECK(v[y][x] < V_SOLID);
			}
		}
		/* nobody has an office over a shop's low roof: the middle rows of houses */
		if (p->kind == CC_STREET && !p->look && p->size == CC_TALL)
			for (x = 0; x < view_w; x++) if (v[view_h / 2 - 1][x] == V_TOWER && v[view_h / 2][x] < V_WAITS)
				CHECK(v[view_h / 2][x] != V_HOUSE && v[view_h / 2][x] != V_FRONT);
		/* a way up or down from a street is a street that one can see */
		for (d = 0; p->kind == CC_STREET && !p->look && d < 2; d++)
			if ((v[d * (view_h - 1)][view_w / 2 - 1] == V_LANE_W && v[d * (view_h - 1)][view_w / 2] == V_LANE_E) !=
			    (p->out[d ? CC_S : CC_N] != CC_NONE)) bad++;
		for (from = -1; from <= CC_V; from++) {
			uint8_t on[2 * VIEW_MOST - 1][2 * VIEW_MOST - 1];
			int more = 1, out = 0;
			/* he came the way `from`, so the way back is there */
			if (from >= 0 && p->out[from == CC_V ? CC_V : from ^ 2] == CC_NONE) continue;
			memset(on, 0, sizeof on);
			view_enter(from, &x, &y);
			/* from Praga he comes before the barrier, as arrive() does it */
			if (from == CC_W && p->look == CC_BORDER) view_enter(-1, &x, &y);
			if (!view_open(v, x, y)) { bad++; continue; }
			on[y][x] = 1;
			while (more)
				for (more = y = 0; y < 2 * view_h - 1; y++) for (x = 0; x < 2 * view_w - 1; x++) {
					if (!on[y][x]) continue;
					if (view_door(p, x, y)) out |= 1 << CC_V;
					for (d = 0; d < 4; d++) {
						int a = x, b = y;
						e = view_step(p, v, &a, &b, d);
						if (e == 2) out |= 1 << d;
						if (e == 1 && !on[b][a]) more = on[b][a] = 1;
					}
				}
			/* each advertising column can be read */
			for (e = 0; e < view_w * view_h; e++) if (V_POSTERS(p, v[e / view_w][e % view_w])) {
				int can = 0;

				for (y = 0; y < 2 * view_h - 1; y++) for (x = 0; x < 2 * view_w - 1; x++)
					for (d = 0; on[y][x] && d < 4; d++) can |= view_touch(e + 1, x, y, d);
				CHECK(can);
			}
			if (p->look == CC_BORDER) out |= !(out >> CC_E & 1) << CC_E;	/* the guard's */
			for (d = 0; d < 5; d++) if (!(out >> d & 1) != (p->out[d] == CC_NONE)) bad++;
			/* one who waits is in nobody's way */
			asked[p->kind]++;
			view_enter(from, &x, &y);
			if (!view_open(v, x, y)) view_enter(-1, &x, &y);
			if ((d = view_spot(p, v, x, y, i + (unsigned) from)) != 0) {
				spots[p->kind]++;
				if (memcmp(u, v, sizeof(Street))) bad++;	/* it only looked */
				v[(d - 1) / view_w][(d - 1) % view_w] = V_WAITS;
				if (!walk(p, v, x, y, d)) bad++;
				memcpy(v, u, sizeof(Street));
			}
		}
	}
	CHECK(bad == 0);
	{	/* the monuments: whole, on the pavement, and each can be walked up to */
		const ViewMark *m;
		unsigned seen = 0, tiles = 0;
		int j, a, b, near;
		Street v;

		for (i = 0; i < w.places; i++) for (j = 0; (m = view_mark(&pl[i], i, j)) != 0; j++) {
			view_make(&pl[i], i, 0, v);
			seen++;
			if (m->tile + m->w * m->h - V_MARKS > (int) tiles) tiles = (unsigned) (m->tile + m->w * m->h - V_MARKS);
			CHECK(m->col + m->w <= view_w && (m->row + m->h == VIEW_UP + 1 || pl[i].size == CC_ROUND_L || i == CC_SADDLER));
			CHECK(m->col + m->w <= view_w / 2 - 1 || m->col > view_w / 2 || pl[i].size == CC_ROUND_L);
			for (y = m->row; y < m->row + m->h; y++) for (x = m->col; x < m->col + m->w; x++)
				CHECK(v[y][x] == V_WAITS || (!m->said && v[y][x] == V_COP));
			for (near = a = 0; a < 2 * view_w - 1; a++) for (b = 0; b < 2 * view_h - 1; b++)
				for (x = m->col; x < m->col + m->w; x++)
					near |= view_open(v, a, b) && (i == CC_SADDLER ? view_touch(1 + x + view_w * m->row, a, b, CC_S) :
						view_touch(1 + x + view_w * (m->row + m->h - 1), a, b, CC_N));
			CHECK(near);
		}
		CHECK(seen == 45 + 5 * CC_TOYS && tiles == V_TILES - V_MARKS);	/* the last ones are fixed */
	}
	{	/* Zlote Tarasy: on every floor he gets to all doors, counters, people and stairs */
		static const uint8_t doors[] = { 0, 0, 5, 5, 5, 5, 0, 0 }, counters[] = { 0, 0, 5, 5, 5, 5, 7, 1 };
		Street v;
		CcState s;
		Seeker k;
		int f, d, n, a, b, x1, y1, more;

		for (f = MALL_LOW; f <= MALL_SHOP; f++) {
			unsigned char been[31][31] = { { 0 } };
			unsigned met[MA_GUEST + 1] = { 0 };

			mall_make(f, v);
			for (d = 0; d < 3; d++) {	/* wherever he comes in he stands */
				static const int did[] = { MA_OUT, MA_UP, MA_DOWN };

				mall_enter(f, did[d], &x1, &y1);
				if ((d == 0 && f != MALL_GROUND && f != MALL_SHOP) || (d == 1 && f >= MALL_SHOP) ||
				    (d == 2 && f >= MALL_FOOD)) continue;
				CHECK(view_open(v, x1, y1)); been[y1][x1] = 1;
			}
			for (more = 1; more; ) for (more = b = 0; b < 31; b++) for (a = 0; a < 31; a++) for (d = 0; d < 4 && been[b][a]; d++) {
				x1 = a; y1 = b;
				k.x = (int8_t) mall_step(f, v, &x1, &y1, d, &n);
				CHECK(n >= 0 && n < 7);
				met[(int) k.x] |= 1U << n;
				if (k.x == MA_ON && !been[y1][x1]) been[y1][x1] = more = 1;
			}
			CHECK(met[MA_DOOR] == (1U << doors[f + 2]) - 1 && met[MA_COUNTER] == (1U << counters[f + 2]) - 1);
			CHECK(met[MA_GUEST] == (f >= 0 && f < MALL_SHOP ? 3U : 0) && met[MA_OUT] == (f == MALL_GROUND || f == MALL_SHOP));
			CHECK(met[MA_UP] == (f < MALL_FOOD) && met[MA_DOWN] == (f < MALL_SHOP));
			for (y = 0; y < view_h; y++) for (x = 0; x < view_w; x++) {
				a = mall_tile(f, v, x, y, f < 0 || f > MALL_FOOD ? 0 : f);
				CHECK(a > 0 && a < V_TILES && a != V_HERE && a != V_WAITS);
			}
			mall_seek(&k);
			for (x = 0; f < 0 && x < 200; x++) { CHECK(view_open(v, k.x, k.y)); CHECK(mall_seeks(&k, 14, 2)); }
			for (x = 0; x < 200; x++) (void) mall_seeks(&k, 14, 17);
			CHECK(!view_near(k.x, k.y, 14, 17));
		}
		memset(&s, 0, sizeof s); s.hp = 1; s.hpmax = 12; s.mpmax = 5; s.coins = 3;
		CHECK(mall_eat(&s, 4) && s.hp == 1 && s.mp == 4 && s.coins == 2);
		CHECK(mall_eat(&s, 1) && s.hp == 8 && s.coins == 0 && !mall_eat(&s, 0) && s.hp == 8);
		view_make(&pl[w.vault], w.vault, 0, v);
		CHECK(v[1][VIEW_DOOR] == V_STAIRS && pl[CC_TARASY].kind == CC_STREET);
	}
	{	/* the sizes: along over a bridge, up and down in the metro, and the rest */
		unsigned size[CC_SIZES] = { 0 };
		CcState s;

		for (i = 0; i < w.places; i++) {
			const CcPlace *p = &pl[i];

			size[p->size]++;
			if (p->look == CC_BRIDGE) CHECK(p->size == CC_WIDE);
			if (view_mark(p, i, 0) && p->size == CC_SQUARE) continue;	/* a building needs the room */
			if (p->kind == CC_STREET && !p->look)
				CHECK((p->size == CC_SMALL) == (p->out[CC_N] == CC_NONE && p->out[CC_S] == CC_NONE));
			else CHECK(p->size == CC_SMALL || p->size == CC_WIDE || p->size == CC_TALL);
		}
		printf("views: %u small, %u wide, %u deep, %u squares, %u tall, %u + %u roundabouts\n", size[0], size[1], size[2], size[3], size[4], size[5], size[6]);
		CHECK(size[CC_ROUND_S] == 2 && size[CC_ROUND_L] == 10 && size[CC_SQUARE] > 30 && size[CC_TALL] > 60);
		memset(&s, 0, sizeof s);
		for (x = 0; x < 31; x++) for (y = 0; y < 31; y++) {	/* who runs, anywhere */
			s.hunt = 1; s.hunt_far = 0xF8;
			cc_hunt_at(&s, x, y); CHECK(CC_HUNTS(&s) && CC_HUNT_X(&s) == x && CC_HUNT_Y(&s) == y && s.hunt_far >> 3 == 0x1F);
			cc_hunt_at(&s, -1, 0); CHECK(!CC_HUNTS(&s) && s.hunt_far == 0xF8);
		}
	}
	for (i = 0; i < CC_VAULT; i++) {
		if (getenv("SPOTS")) printf("kind %u: a spot in %d of %d\n", i, spots[i], asked[i]);
		CHECK(spots[i] * 100 >= asked[i] * 99);
	}
	for (i = 0; i < V_TILES; i++) CHECK(used[i] > 0 || i >= V_BISON_OUT);	/* not at first */
}

/* The names of the streets: both ends of a way agree, only ways that are there have
 * one, and each post can be walked up to from every side. */
static void posts(int wfd)
{
	CcWorld w;
	CcPlace p, q;
	Street v;
	uint16_t way[4], back[4];
	char name[CC_NAME];
	int d, e, x, y, from, got, all = 0, bad = 0;
	unsigned i;

	cc_world(wfd, &w);
	for (i = 0; i < w.places; i++) {
		CHECK(cc_place(wfd, &w, i, &p) && cc_ways(wfd, &w, i, way));
		for (d = 0; d < 4; d++) {
			if (p.out[d] == CC_NONE) { bad += way[d] != CC_NONE; continue; }
			cc_place(wfd, &w, p.out[d], &q); cc_ways(wfd, &w, p.out[d], back);
			bad += way[d] != back[d ^ 2];
			if (p.kind <= CC_PARK && q.kind <= CC_PARK) bad += !cc_name(wfd, &w, way[d], name) || !name[0];
		}
		if (!CC_POSTED(&p)) continue;
		all++;
		view_make(&p, i, p.out[CC_V] != CC_NONE && cc_place(wfd, &w, p.out[CC_V], &q) ? q.kind : 0, v);
		for (d = e = 0; d < 4; d++) e += way[d] != CC_NONE;
		bad += e == 0;				/* it would be empty */
		for (from = -1; from < CC_V; from++) {
			uint8_t on[2 * VIEW_MOST - 1][2 * VIEW_MOST - 1];
			int more = 1;

			if (from >= 0 && p.out[from ^ 2] == CC_NONE) continue;
			memset(on, 0, sizeof on);
			view_enter(from, &x, &y);
			on[y][x] = 1;
			for (got = 0; more; ) for (more = y = 0; y < 2 * view_h - 1; y++) for (x = 0; x < 2 * view_w - 1; x++)
				for (d = 0; on[y][x] && d < 4; d++) {
					int a = x, b = y;

					got |= view_touch(VIEW_POST, x, y, d);
					if (view_step(&p, v, &a, &b, d) == 1 && !on[b][a]) more = on[b][a] = 1;
				}
			bad += !got;
		}
	}
	CHECK(bad == 0 && all > 2400);
	/* the streets from post to post: there and back, by one name, two at a place at
	 * most, and never one that is a way out already */
	{
		CcExtra row[16], one[CC_EXTRAS], back[CC_EXTRAS];
		int j, m, n;

		for (i = 0, bad = all = 0; (n = cc_extras(wfd, &w, i, row, 16)) > 0; i += (unsigned) n)
			for (j = 0; j < n; j++) {
				all++;
				cc_place(wfd, &w, row[j].from, &p); cc_place(wfd, &w, row[j].to, &q);
				bad += !CC_POSTED(&p) || !CC_POSTED(&q) || p.look == CC_ALIKE || row[j].from == row[j].to;
				bad += !cc_name(wfd, &w, row[j].name, name) || !name[0];
				for (d = 0; d < 5; d++) bad += p.out[d] == row[j].to;
				m = cc_extra(wfd, &w, row[j].from, one); bad += m < 1 || m > CC_EXTRAS;
				for (d = e = 0; d < m; d++) e += !memcmp(&one[d], &row[j], sizeof row[j]);
				bad += e != 1;
				m = cc_extra(wfd, &w, row[j].to, back);
				for (d = e = 0; d < m; d++) e += back[d].to == row[j].from && back[d].name == row[j].name;
				bad += e != 1;
			}
		CHECK(bad == 0 && all > 300 && all % 2 == 0);
		CHECK(cc_extra(wfd, &w, 1000, one) == 0 && cc_extra(wfd, &w, w.places, one) == 0);
	}
	/* the phone booths stand where cc_booth says, and nowhere else */
	for (i = 0, all = 0; i < w.places; i++) {
		cc_place(wfd, &w, i, &p);
		CHECK((p.poi == CC_BOOTH) == (cc_booth(i) >= 0));
		if (p.poi == CC_BOOTH) { all++; CHECK(cc_booth_at(cc_booth(i)) == i && p.kind == CC_STREET); }
	}
	CHECK(all == CC_BOOTHS);
	/* where Hoza crosses Marszalkowska */
	cc_ways(wfd, &w, 267, way);
	cc_name(wfd, &w, way[CC_N], name); CHECK(!strcmp(name, "Marszalkowska") && way[CC_N] == way[CC_S]);
	cc_name(wfd, &w, way[CC_E], name); CHECK(!strcmp(name, "Hoza") && way[CC_E] == way[CC_W]);
	CHECK(!cc_ways(wfd, &w, w.places, way) && way[0] == CC_NONE && way[3] == CC_NONE);
}

/* The bridge: from the street straight on, stairs down before the water, and over
 * it only along; the boulevards at the foot of the stairs lead on both ways. */
static void bridge(int wfd)
{
	CcWorld w;
	Street v;
	char name[CC_NAME];
	unsigned i, k, n = 0, over = 0, quay = 0, stairs = 0, border = CC_NONE, ends = 0, tunnels = 0, mouths = 0;
	int x, y, d;

	cc_world(wfd, &w);
	for (i = 0; i < w.places; i++) {
		const CcPlace *p = &pl[i];
		cc_name(wfd, &w, p->name, name);
		CHECK(p->look <= CC_MOUTH + CC_W && (!p->look || p->kind == (p->look == CC_RAILWAY ? CC_TUNNEL : CC_STREET)));
		if (p->look == CC_UNDERPASS) {	/* brick, no grass, and a pavement beside the road */
			int cx, cy, brick = 0, road = 0, pave = 0;

			view_make(p, (unsigned) i, 0, v);
			for (cy = 0; cy < view_h; cy++) for (cx = 0; cx < view_w; cx++) {
				brick += v[cy][cx] == V_BRICK; pave += v[cy][cx] == V_PAVE;
				road += v[cy][cx] == V_ROAD || (v[cy][cx] >= V_LANE_W && v[cy][cx] <= V_CROSS);
				CHECK(v[cy][cx] < V_GRASS || v[cy][cx] > V_PATH);
			}
			CHECK(brick >= 4 && road >= 5 && pave >= 4);
			tunnels++;
		}
		for (d = 0; d < 4; d++) {	/* no road goes into a tunnel but by a mouth, on that side */
			int in = p->out[d] != CC_NONE && pl[p->out[d]].look == CC_UNDERPASS;

			if (p->look >= CC_MOUTH) CHECK(in == (p->look == CC_MOUTH + d));
		}
		if (p->look >= CC_MOUTH) {
			mouths++;
			view_make(p, i, 0, v);
			for (k = y = 0; y < view_h; y++) for (x = 0; x < view_w; x++) k += v[y][x] == V_BRICK;
			CHECK(k >= 2);
		}
		view_make(p, i, 0, v);
		if (CC_ON_BRIDGE(p)) {
			over++;
			CHECK(strlen(name) > 7 && !strcmp(name + strlen(name) - 7, " Bridge") && p->out[CC_W] != CC_NONE);
			CHECK(p->out[CC_N] == CC_NONE && p->out[CC_S] == CC_NONE && p->out[CC_V] == CC_NONE);
			CHECK(p->out[CC_E] != CC_NONE);
			CHECK(i >= CC_PRAGA || p->look == CC_BORDER || p->out[CC_E] < CC_PRAGA);
			if (p->look == CC_BORDER) CHECK(p->out[CC_E] >= CC_PRAGA);
			ends += p->look == CC_BORDER;
			for (y = 0; y < 2 * view_h - 1; y++) for (x = 0; x < 2 * view_w - 3; x++)
				CHECK(view_open(v, x, y) == ((y == 1 || y == 2) && (x < 9 || p->look != CC_BORDER)));
			CHECK(view_open(v, 2 * view_w - 2, 2) == (p->look != CC_BORDER));
			CHECK(i >= CC_PRAGA || CC_ON_BRIDGE(&pl[p->out[CC_E]]));
		} else if (p->look == CC_QUAY) {
			quay++;
			CHECK(!strcmp(name, "Vistula Boulevards") && p->out[CC_E] == CC_NONE);
			for (y = 0; y < 3; y++) CHECK(v[y][7] == V_WATER);
		} else CHECK(strcmp(name, "Vistula Boulevards"));
	}
	if (0) CHECK(0);
	CHECK(mouths == 6);
	CHECK(tunnels == 16);		/* Wislostrada, and the W-Z route under the Old Town */
	CHECK(pl[1995].look == CC_UNDERPASS && pl[1995].out[CC_E] == 2036 && pl[2036].look == CC_UNDERPASS);
	k = pl[2036].out[CC_V];		/* the escalator */
	CHECK(k == 1979 && pl[k].out[CC_V] == 2036 && pl[k].look != CC_UNDERPASS);
	cc_name(wfd, &w, pl[k].name, name);
	CHECK(!strcmp(name, "Plac Zamkowy"));
	/* Wislostrada: straight on by the road is the tunnel, and round it goes over the top */
	for (n = 0, k = pl[1964].out[CC_S]; k < w.places && pl[k].look == CC_UNDERPASS; k = pl[k].out[CC_S]) n++;
	CHECK(n == 8 && k == 1938);
	for (n = 0, k = pl[1964].out[CC_E]; k < w.places && pl[k].look == 0 && pl[k].out[CC_S] != CC_NONE && k != 2014; k = pl[k].out[CC_S]) n++;
	CHECK(n == 9 && k == 2014 && pl[k].out[CC_E] == 1938 && pl[1938].out[CC_W] == 2014);
	n = 0;

	CHECK(over == 13 && quay == 5 && ends == 3);	/* three bridges */
	/* from Zajecza east to the end */
	for (i = 0; i < w.places; i++) {
		cc_name(wfd, &w, pl[i].name, name);
		if (!strcmp(name, "Zajecza") && pl[i].out[CC_E] != CC_NONE) {
			cc_name(wfd, &w, pl[pl[i].out[CC_E]].name, name);
			if (!strcmp(name, "Swietokrzyski Bridge")) break;
		}
	}
	CHECK(i < w.places);
	for (k = pl[i].out[CC_E]; k < CC_PRAGA; k = pl[k].out[CC_E]) {
		n++;
		if (pl[k].out[CC_V] != CC_NONE && pl[pl[k].out[CC_V]].look == CC_QUAY) { stairs = n; i = k; }
		if (n > 1) for (d = CC_N; d <= CC_S; d += 2) CHECK(pl[k].out[d] == CC_NONE);
		if (n >= stairs + 1 && stairs) CHECK(CC_ON_BRIDGE(&pl[k]));
		if (pl[k].out[CC_E] >= CC_PRAGA) border = k;
	}
	CHECK(n == 7 && stairs == 4);
	CHECK(border != CC_NONE && pl[border].look == CC_BORDER);	/* and there the guard sits */
	view_make(&pl[border], border, 0, v);
	CHECK(v[0][4] == V_BOOTH && v[1][5] == V_BARRIER && v[0][5] == V_BOARD && v[0][7] == V_BOARD + 2);
	CHECK(view_touch(VIEW_BARRIER, 8, 2, CC_E) && view_touch(VIEW_BOOTH, 8, 1, CC_N));
	k = pl[i].out[CC_V];
	view_make(&pl[i], i, CC_STREET, v); CHECK(v[VIEW_WAY][VIEW_DOOR] == V_STAIRS);
	CHECK(pl[k].out[CC_W] != CC_NONE && pl[k].out[CC_N] != CC_NONE);
	while (pl[k].out[CC_N] != CC_NONE) k = pl[k].out[CC_N];
	CHECK(pl[k].look == CC_QUAY && pl[k].out[CC_W] != CC_NONE && !pl[pl[k].out[CC_W]].look);
}

/* Somebody works at the bar: looks every wait ticks, and serves the thirsty
 * guest who is nearest to a tap and has no mug on its way. */
static int shift(uint32_t seed, int wait, Bar *b)
{
	int t, r, i, need, best, at, k;

	bar_new(b, seed);
	for (t = 0; t < 6000 && !bar_tick(b); t++) {
		if (t % wait || b->pour) continue;
		for (r = 0, best = -1, at = -1; r < BAR_ROWS; r++) {
			for (i = need = 0, k = -1; i < BAR_SEATS; i++) if (b->g[r][i].is == BG_THIRSTY) {
				need++;
				if (b->g[r][i].x > k) k = b->g[r][i].x;
			}
			for (i = 0; i < BAR_MUGS; i++) need -= b->mug[r][i] != 0;
			if (need > 0 && k > at) { at = k; best = r; }
		}
		if (best < 0) continue;
		if (best == b->row) CHECK(bar_pour(b) && !bar_pour(b));
		else bar_move(b, best > b->row ? 1 : -1);
	}
	CHECK(b->end && b->served <= b->came && b->came <= BAR_SHIFT);
	return b->end;
}

static void beer(void)
{
	static const int wait[] = { 1, 5, 10, 16, 24 };
	Bar b;
	int i, k, n, pay, len;

	for (k = 0; k < 5; k++) {
		for (i = n = pay = 0; i < 500; i++) {
			n += shift((uint32_t) i * 7919 + 1, wait[k], &b) == BAR_DONE;
			pay += bar_pay(&b);
			CHECK(b.end != BAR_DONE || (b.served == BAR_SHIFT && bar_pay(&b) == 5));
		}
		printf("bar: a look every %d ms: %d%% whole shifts, %d.%d coins\n",
		       wait[k] * BAR_MS, n / 5, pay / 500, pay / 50 % 10);
		if (k < 2) CHECK(n == 500);	/* it can always be done */
	}
	CHECK(n < 250);				/* and not asleep */
	/* a mug for nobody breaks; doing nothing leaves them thirsty */
	bar_new(&b, 5); CHECK(bar_pour(&b));
	bar_move(&b, 1); CHECK(b.row == 1);	/* not while he pours */
	for (i = 0; i < 9 && !bar_tick(&b); i++) ;
	bar_new(&b, 5); b.next = 200; bar_pour(&b);
	for (len = 0; !bar_tick(&b); len++) ;
	CHECK(b.end == BAR_BROKEN && b.end_row == 1 && bar_pay(&b) == 0 && len < 60);
	bar_new(&b, 5);
	for (len = 0; !bar_tick(&b); len++) ;
	CHECK(b.end == BAR_THIRST && len > 150);
	bar_new(&b, 5); bar_move(&b, 1); CHECK(b.row == 2); bar_move(&b, 1); CHECK(b.row == 0);
	bar_move(&b, -1); CHECK(b.row == 2);
}

/* The forklift: somebody who looks before driving gets all pallets onto one. */
static int moved(Fork *f, uint32_t seed, int hurry)
{
	int t, i, to, sum, wants;

	fork_new(f, seed);
	CHECK(f->pile[f->mark] == 1);
	for (t = 0; t < 20000 && !f->end; t++) {
		for (i = sum = 0; i < FORK_BAYS; i++) { sum += f->pile[i]; CHECK(i == f->mark || f->pile[i] <= 2); }
		CHECK(sum + f->load == FORK_LOOSE + 1);
		CHECK(f->who != FC_HERE || f->bay != f->x);
		(void) fork_tick(f);
		if (t % 3) continue;
		for (to = f->mark, i = 0; !f->load && i < FORK_BAYS; i++)
			if (i != f->mark && f->pile[i]) to = i;
		wants = f->load ? f->pile[to] : f->pile[to] - 1;
		if (f->x != to) {
			i = to > f->x ? 1 : -1;
			if (hurry || f->who == FC_AWAY || f->bay != f->x + i) fork_drive(f, i);
		} else if (f->level != wants) fork_lift(f, wants > f->level ? 1 : -1);
		else CHECK(fork_take(f));
	}
	return f->end;
}

/* The quiz: who answers all wins; who leaves all to the others sees each of them win; the
 * points add up, and no field comes twice. */
static void quizzes(void)
{
	static int ends[CCDU_PEACE + 1];
	Quiz q;
	CcState s;
	int i, k, f, by, sum, was;

	memset(&s, 0, sizeof s);
	for (i = 0; i < 2000; i++) {
		quiz_new(&q); s.seed = (uint32_t) i + 1;
		for (sum = k = 0; q.done < QUIZ_LONG; k++) {
			f = q.turn == QUIZ_LOTI ? cc_roll(&s, QUIZ_FIELDS) - 1 : quiz_takes(&q, &s);
			was = q.gone >> f & 1;
			by = quiz_asked(&q, &s, f);
			CHECK((by < 0) == was && by < QUIZ_FIELDS * QUIZ_EACH && (was || by / QUIZ_EACH == f));
			if (was) { CHECK(q.turn == QUIZ_LOTI); continue; }
			by = quiz_answer(&q, &s, f, i % 3);
			if (by >= 0) { sum += QUIZ_POINTS(f); CHECK(q.turn == by); }
			if (i % 3 == QUIZ_WRONG) sum -= QUIZ_POINTS(f);
			CHECK((by == QUIZ_LOTI) == (i % 3 == QUIZ_RIGHT));
		}
		CHECK(q.score[0] + q.score[1] + q.score[2] + q.score[3] == sum);
		k = quiz_end(&q);
		CHECK(k > CCDU_STADIUM && k < CCDU_PEACE && (i % 3 != QUIZ_RIGHT || k == CCDU_BASQUE));
		if (i % 3 == QUIZ_LEFT) ends[k]++;
	}
	CHECK(ends[CCDU_VOLAPUK] > 99 && ends[CCDU_ESPERANTO] > 99 && ends[CCDU_INTERLINGUA] > 99);
	CHECK(SAY_QUIZ_K_5C - SAY_QUIZ_J_1A == QUIZ_FIELDS * QUIZ_EACH - 1);
}

static void forklift(void)
{
	Fork f;
	int i, k, bumps = 0;

	for (i = 0; i < 300; i++) {
		CHECK(moved(&f, (uint32_t) i * 65537, 0) == FORK_DONE);
		k = moved(&f, (uint32_t) i * 65537, 1);
		CHECK(k == FORK_DONE || k == FORK_BUMP);
		bumps += k == FORK_BUMP;
	}
	CHECK(bumps > 30 && bumps < 295);
	fork_new(&f, 5);
	for (i = 0; i < FORK_BAYS; i++) f.pile[i] = 0;
	f.mark = 3; f.pile[3] = 1; f.pile[4] = 2; f.x = 3;
	CHECK(!fork_take(&f));				/* the marked one stays */
	fork_drive(&f, 1); CHECK(!fork_take(&f));	/* not from under another */
	fork_lift(&f, 1); fork_lift(&f, 1); CHECK(!fork_take(&f));	/* nor out of the air */
	fork_lift(&f, -1); CHECK(fork_take(&f) && f.load && f.pile[4] == 1);
	fork_lift(&f, -1); CHECK(!fork_take(&f) && f.load);
	fork_drive(&f, -1); fork_lift(&f, 1); CHECK(fork_take(&f) && !f.load && f.pile[3] == 2 && !f.end);
	CHECK(fork_take(&f)); fork_lift(&f, 1); CHECK(fork_take(&f) && f.end == FORK_FALL);
	fork_new(&f, 5);
	for (i = 0; i < 20; i++) { fork_drive(&f, -1); fork_lift(&f, 1); }
	CHECK(!f.x && f.level == FORK_TOP);
}

/* The Tired Belt: who waits for a good plate always gets it; the sticks close on air
 * between two plates; each try counts, and there are five. */
static void belts(void)
{
	unsigned seen = 0;
	Belt b;
	CcState s;
	int i, k, t, x, good;

	for (i = 0; i < 300; i++) {
		belt_new(&b, (uint32_t) i * 65537);
		for (t = good = 0; t < 4000 && b.tries < BELT_TRIES; t++) {
			for (k = 0; k < BELT_CELLS; k++) {
				x = BELT_AT(&b, k);
				CHECK(b.plate[k] < BP_KINDS && x >= -8 && x < 16 * BELT_CELLS);
				seen |= 1U << b.plate[k];
				if (k && b.plate[k]) CHECK(!b.plate[k - 1]);	/* room between them */
				if (x != BELT_STICKS || (b.plate[k] != BP_RICE && b.plate[k] != BP_GOLD)) continue;
				x = b.plate[k];
				CHECK(belt_take(&b) == x && b.last == x && !b.plate[k]);
				good++;
				break;
			}
			belt_tick(&b);
		}
		CHECK(good == BELT_TRIES && b.tries == BELT_TRIES && t < 1500);
		memset(b.plate, BP_RICE, sizeof b.plate);
		CHECK(belt_take(&b) == BP_NONE && b.tries == BELT_TRIES);	/* no sixth one */
	}
	CHECK(seen == (1U << BP_KINDS) - 1);
	for (i = 0; i < 16; i += BELT_STEP) {
		belt_new(&b, 7);
		memset(b.plate, BP_NONE, sizeof b.plate);
		b.plate[4] = BP_GOLD; b.off = (uint8_t) i;
		k = BELT_AT(&b, 4) - BELT_STICKS;
		CHECK(belt_take(&b) == (k >= -BELT_NEAR && k <= BELT_NEAR ? BP_GOLD : BP_NONE) && b.tries == 1);
	}
	memset(&s, 0, sizeof s); s.hp = 2; s.hpmax = 20; s.mp = 1; s.mpmax = 12; s.coins = CC_BELT + 5;
	CHECK(cc_belt(&s) && s.coins == 5 && !cc_belt(&s) && s.coins == 5);
	cc_plateful(&s, BP_NONE); cc_plateful(&s, BP_PLASTIC); CHECK(s.hp == 2 && s.mp == 1);
	cc_plateful(&s, BP_WASABI); CHECK(s.hp == 1 && s.mp == 5);
	cc_plateful(&s, BP_WASABI); CHECK(s.hp == 1 && s.mp == 9);
	cc_plateful(&s, BP_RICE); CHECK(s.hp == 5 && s.mp == 10);
	for (i = 0; i < 4; i++) cc_plateful(&s, BP_GOLD);
	CHECK(s.hp == 20 && s.mp == 12);
}

/* The five restaurants, and what the three places that move sell. */
static void meals(void)
{
	CcState s, was;
	unsigned seen = 0;
	int i, k;

#define HUNGRY(c) do { memset(&s, 0, sizeof s); s.seed = 5; s.hp = 1; s.hpmax = 20; s.mp = 0; s.mpmax = 12; s.coins = (c); } while (0)
	HUNGRY(1); was = s;
	CHECK(cc_khinkali(&s, 0) == CCY_POOR && cc_khachapuri(&s) == CCY_POOR && cc_cutlet(&s) == CCY_POOR && cc_pizza(&s, CCS_SUN) == CCY_POOR &&
	      cc_pea(&s) == CCY_POOR && cc_wish(&s) == CCY_POOR && cc_luck(&s) == CCY_POOR && cc_flask(&s) == CCY_POOR && cc_box(&s) == -1 &&
	      cc_grog(&s) == CCD_NONE && !cc_belt(&s) && !memcmp(&s, &was, sizeof s));
	HUNGRY(2); CHECK(cc_khinkali(&s, 1) == CCY_SOLD && s.hp == 6 && s.coins == 0);
	HUNGRY(2); CHECK(cc_khinkali(&s, 0) == CCY_SOLD && s.hp == 20 && s.coins == 0 && cc_khinkali(&s, 0) == CCY_POOR);
	s.coins = 9; CHECK(cc_khinkali(&s, 0) == CCY_NEEDLESS && s.coins == 9);
	HUNGRY(3); CHECK(cc_khachapuri(&s) == CCY_SOLD && s.hp == 11 && s.mp == 6 && s.coins == 0);
	HUNGRY(3); CHECK(cc_cutlet(&s) == CCY_SOLD && s.hp == 20 && s.mp == 2 && s.coins == 0);
	HUNGRY(5); CHECK(cc_pizza(&s, CCS_SUN) == CCY_SOLD && s.hp == 11 && s.mp == 2 && s.coins == 2);
	CHECK(cc_pizza(&s, CCS_SUN) == CCY_POOR); s.slice = CCS_SUN;
	CHECK(cc_pizza(&s, CCS_PLAIN) == CCY_POOR && cc_pizza(&s, CCS_SUN) == CCY_SOLD && s.coins == 1 && s.hp == 20);
	HUNGRY(30); CHECK(cc_pea(&s) == CCY_SOLD && s.hp == 2 && s.mpmax == 13 && s.mp == 13 && s.coins == 20);
	CHECK(cc_pea(&s) == CCY_SOLD && s.hp == 3 && s.mpmax == 13 && s.coins == 10);
	s.hp = s.hpmax; CHECK(cc_pea(&s) == CCY_NEEDLESS && s.coins == 10);
	HUNGRY(9); CHECK(cc_wish(&s) == CCY_SOLD && s.mp == 12 && s.hp == 1 && s.coins == 4 && cc_wish(&s) == CCY_NEEDLESS && s.coins == 4);
	HUNGRY(9); CHECK(cc_luck(&s) == CCY_SOLD && s.ward && s.coins == 1 && cc_luck(&s) == CCY_NEEDLESS && s.coins == 1);
	HUNGRY(200); for (i = 0; i < CC_FEW; i++) CHECK(cc_flask(&s) == CCY_SOLD);
	CHECK(cc_flask(&s) == CCY_NEEDLESS && s.flasks == CC_FEW && s.coins == 200 - CC_FEW * CC_FLASK);
	HUNGRY(2); CHECK(cc_song(&s) == CCY_SOLD && s.mp == 3 && s.coins == 1 && cc_biscuit(&s) == CCY_SOLD && s.hp == 5 && !s.coins);
	HUNGRY(3); CHECK(cc_grog(&s) == CCD_FINE && s.hp == 20 && s.mp == 5 && s.tipsy && !s.coins);
	for (i = 0; i < 400; i++) {		/* what a box gives is what it says */
		HUNGRY(3); s.seed = (uint32_t) i * 7919 + 1; was = s;
		k = cc_box(&s); seen |= 1U << k;
		CHECK(k >= 0 && k < CCB_THINGS && !s.coins);
		CHECK(s.pebbles == (k == CCB_STONE) && s.pack[CCI_BREAD] == (k == CCB_LOAF) && s.pack[CCI_BEER] == (k == CCB_CAN) &&
		      s.packed == (k == CCB_LOAF || k == CCB_CAN) && s.soy == (k == CCB_BAR) && s.flasks == (k == CCB_BRIGHT));
		s = was; s.pack[CCI_BREAD] = s.pack[CCI_BEER] = s.soy = s.flasks = CC_FEW;	/* no room for it */
		k = cc_box(&s); CHECK((k == CCB_MOTH || k == CCB_STONE) && s.soy == CC_FEW && s.flasks == CC_FEW && !s.packed);
	}
	CHECK(seen == (1U << CCB_THINGS) - 1);
}

/* FreeCell: the deals are the well-known ones, and whatever is played, by itself or
 * back, no card is lost and nothing lies where it may not. */
static void freecell(void)
{
	static const char first[2][25] = { "JD2D9HJC5D7H7C5H", "7DAD5C3S5S8C2DAH" };	/* of deals 1 and 617 */
	Free f, g;
	uint32_t dice = 1, sum = 0;
	int d, i, k, n, a, b, c, moves = 0, most = 0;

	for (d = 0; d < 2; d++) {
		free_deal(&f, d ? 617 : 1);
		for (i = 0; i < 8; i++) {
			c = f.t.col[i][0];
			CHECK("A23456789TJQK"[FREE_RANK(c)] == first[d][2 * i] && "CDHS"[FREE_SUIT(c)] == first[d][2 * i + 1]);
		}
	}
	for (d = 0; d < FREE_DEALS; d++) {
		free_deal(&f, (unsigned) d);
		CHECK(free_sound(&f.t) && !free_won(&f) && !f.logs && f.t.deal == d);
		for (i = 0; i < 52; i++) sum = sum * 31 + f.t.col[i % 8][i / 8];
		for (k = 0; k < 150; k++) {
			dice = dice * 1103515245UL + 12345;
			a = (int) (dice >> 16) % FREE_HOME; b = (int) (dice >> 20) % FREE_PILES;
			g = f;
			n = free_can(&f, a, b);
			if (free_top(&f, a) == FREE_NONE || a == b) CHECK(!n);
			if (!n) continue;
			c = free_top(&f, a);
			CHECK(n <= free_run(&f, a) && (b < FREE_CELL || n == 1));
			free_move(&f, a, b, n);
			CHECK(free_sound(&f.t) && free_top(&f, b < FREE_HOME ? b : a) == (b < FREE_HOME ? c : free_top(&f, a)));
			if (b < FREE_CELL && g.t.n[b]) {		/* one lower, of the other colour */
				int low = f.t.col[b][g.t.n[b]], up = f.t.col[b][g.t.n[b] - 1];

				CHECK(free_run(&f, b) > n && low / 4 + 1 == up / 4 && (low % 4 == 1 || low % 4 == 2) != (up % 4 == 1 || up % 4 == 2));
			}
			while (free_auto(&f)) CHECK(free_sound(&f.t));
			moves++;
			for (i = 0; i < FREE_COLS; i++) if (f.t.n[i] > most) most = f.t.n[i];
			if (moves % 3 == 0 && f.logs < FREE_LOG) { CHECK(free_undo(&f) && !memcmp(&f.t, &g.t, sizeof f.t)); }
		}
		CHECK(most < FREE_TALL);
		if (f.logs == FREE_LOG) continue;	/* the oldest are forgotten */
		while (free_undo(&f)) CHECK(free_sound(&f.t));
		free_deal(&g, (unsigned) d);
		while (free_auto(&f)) ;
		while (free_auto(&g)) ;
		CHECK(!memcmp(&f.t, &g.t, sizeof f.t));
	}
	CHECK(sum == 0x82DB9500UL);
	/* room: with k cells and m columns free, (k + 1) times 2 to the m cards go at once */
	for (k = 0; k <= 4; k++) for (n = 0; n <= 3; n++) {
		memset(&f, 0, sizeof f);
		memset(f.t.cell, FREE_NONE, sizeof f.t.cell);
		for (i = k; i < 4; i++) f.t.cell[i] = (uint8_t) (4 * 12 + 1);
		for (i = 0; i < 12; i++) f.t.col[0][i] = (uint8_t) (4 * (11 - i) + i % 2);	/* from a queen down */
		f.t.n[0] = 12;
		f.t.n[1] = 1; f.t.col[1][0] = 4 * 12 + 2;		/* a red king */
		for (i = 2; i < 8 - n; i++) { f.t.n[i] = 1; f.t.col[i][0] = 4 * 12 + 1; }
		a = (k + 1) << n;
		CHECK(free_can(&f, 0, 1) == (a >= 12 ? 12 : 0));
		if (n) CHECK(free_can(&f, 0, 7) == ((k + 1) << (n - 1) > 12 ? 12 : (k + 1) << (n - 1)));
	}
	/* what must not be read from the card */
	free_deal(&f, 5); CHECK(free_sound(&f.t));
	g = f; g.t.n[3] = 200; CHECK(!free_sound(&g.t));
	g = f; g.t.col[2][1] = g.t.col[2][2]; CHECK(!free_sound(&g.t));
	g = f; g.t.col[2][1] = 60; CHECK(!free_sound(&g.t));
	g = f; g.t.cell[1] = 7; CHECK(!free_sound(&g.t));
	g = f; g.t.home[1] = 14; CHECK(!free_sound(&g.t));
	g = f; g.t.n[0]--; CHECK(!free_sound(&g.t));
	/* every card once, but a king so low that his run would not fit */
	memset(&g, 0, sizeof g); memset(g.t.cell, FREE_NONE, sizeof g.t.cell);
	for (i = 0; i < 18; i++) g.t.col[7][i] = (uint8_t) (17 - i);
	g.t.col[7][18] = 51; g.t.n[7] = 19;
	for (i = 0; i < 33; i++) g.t.col[i % 7][g.t.n[i % 7]++] = (uint8_t) (18 + i);
	CHECK(!free_sound(&g.t));
	g.t.n[7]--; g.t.col[6][g.t.n[6]++] = 51; CHECK(free_sound(&g.t));
	printf("freecell: %d moves, a column of %d\n", moves, most);
}

/* The last kiosk: a battery only for the pistol from the safe, and never more than it
 * holds; tickets, and all pages of the paper. */
static void kiosk(void)
{
	CcState s, was;
	int i, n, rest;

	for (rest = 0; rest < 16; rest++) for (n = 0; n < 8; n++) for (i = 0; i < 20; i++) {
		memset(&s, 0, sizeof s);
		s.haunt = (uint8_t) (rest | n << 4); s.coins = (uint8_t) i; s.hp = 3; s.hpmax = 20;
		was = s;
		switch (cc_battery(&s)) {
		case CCY_SOLD:
			CHECK(rest & CCG_PISTOL && n <= 2 && i >= CC_BATTERY);
			CHECK(CC_SHOTS(&s) == n + CC_CELL && s.coins == i - CC_BATTERY && (s.haunt & 0x8F) == rest && !CC_FLAT(&s));
			was.haunt = s.haunt; was.coins = s.coins; was.once = CC_ONCE_SHOT;
			break;
		case CCY_POOR: CHECK(rest & CCG_PISTOL && n <= 2 && i < CC_BATTERY); break;
		default: CHECK(!(rest & CCG_PISTOL) || n > 2);
		}
		CHECK(!memcmp(&s, &was, sizeof s));	/* and nothing else changes */
	}
	/* one after another, as long as he shoots: no end of them, unlike the drill's */
	memset(&s, 0, sizeof s); s.haunt = CCG_PISTOL | CCG_DRILL | CCG_VOTE; s.coins = 3 * CC_BATTERY;
	for (i = 0; i < 3; i++) {
		CHECK(CC_FLAT(&s) && cc_battery(&s) == CCY_SOLD && CC_SHOTS(&s) == CC_CELL && cc_battery(&s) == CCY_NEEDLESS);
		s.haunt &= (uint8_t) ~CCG_SHOTS;
	}
	CHECK(s.coins == 0 && cc_battery(&s) == CCY_POOR);
	memset(&s, 0, sizeof s); s.coins = 9;
	for (i = 0; i < CC_FARES; i++) CHECK(cc_ticket(&s) == CCY_SOLD);
	CHECK(cc_ticket(&s) == CCY_NEEDLESS && s.tickets == CC_FARES && s.coins == 9 - CC_FARES);
	s.tickets = 0; s.coins = 0; CHECK(cc_ticket(&s) == CCY_POOR && !s.tickets && cc_paper(&s) == -1 && !s.paper);
	/* cigarettes and a lighter: one of each, and neither touches the other */
	for (n = 0; n < 8; n++) for (i = 0; i < 5; i++) for (rest = CCZ_PACKET; rest <= CCZ_LIGHTER; rest++) {
		int cost = rest == CCZ_PACKET ? CC_SMOKES : 1, k;

		memset(&s, 0, sizeof s); s.smokes = (uint8_t) n; s.coins = (uint8_t) i;
		k = cc_smokes(&s, rest);
		CHECK(k == (n & rest ? CCY_NEEDLESS : i < cost ? CCY_POOR : CCY_SOLD));
		CHECK(s.smokes == (k == CCY_SOLD ? n | rest : n) && s.coins == (k == CCY_SOLD ? i - cost : i));
	}
	/* its two looks: about as many streets have each, and the first visit settles it */
	CHECK(VIEW_KIOSK == CC_ROAMED);
	for (rest = 0; rest < 40; rest++) {
		int glass = 0, look;

		memset(&s, 0, sizeof s); s.cast = (uint8_t) (6 * rest);
		for (i = 1; i <= 1000; i++) { CC_ROAM(&s, 3) = (uint16_t) i; glass += CC_KIOSK_LOOK(&s); }
		CHECK(glass > 350 && glass < 650);
		CC_ROAM(&s, 3) = (uint16_t) (100 + rest); s.smokes = CCZ_LIGHTER; look = CC_KIOSK_LOOK(&s);
		for (i = 0; i < 50; i++) { (void) cc_roll(&s, 23); CHECK(CC_KIOSK_LOOK(&s) == look); }	/* not before his eyes */
		cc_looked(&s); CHECK(s.smokes == (CCZ_LIGHTER | CCZ_LOOKED | (look ? CCZ_GLASS : 0)));
		was = s;
		for (i = 1; i <= 1000; i++) { CC_ROAM(&s, 3) = (uint16_t) i; CHECK(CC_KIOSK_LOOK(&s) == look); cc_looked(&s); CHECK(s.smokes == was.smokes); }
	}
	/* birch water: the worst goes first, one thing a bottle, and none is used up for
	 * nothing; a rat's charm is no paint */
	for (n = 0; n < 64; n++) for (rest = 0; rest < 2; rest++) {
		int want, got;

		memset(&s, 0, sizeof s);
		s.wares = (uint8_t) ((n & 1 ? CCW_BIRCH : 0) | (n & 2 ? CCW_PAINTED : 0) | CCW_BAJTEK);
		s.ward = n >> 2 & 1; s.venom = n & 8 ? 9 : 0; s.trucks = (uint8_t) (0xF0 | (n & 16 ? CCV_DOG : n & 32 ? CCV_BALLS : 0));
		want = n & 8 ? CCW_VENOM : n & 48 ? CCW_SAUCE : (n & 6) == 6 ? CCW_PAINT : CCW_CLEAN;
		was = s; got = cc_wash(&s, rest);
		CHECK(got == want && s.wares & CCW_BAJTEK);
		if (!rest || !(n & 1) || want == CCW_CLEAN) { CHECK(!memcmp(&s, &was, sizeof s)); continue; }
		CHECK(!(s.wares & CCW_BIRCH) && !s.venom == (want == CCW_VENOM || !was.venom));
		CHECK(s.trucks == (want == CCW_SAUCE ? 0xF0 : was.trucks) && s.ward == (want == CCW_PAINT ? 0 : was.ward));
		CHECK(!(s.wares & CCW_PAINTED) == (want == CCW_PAINT || !(n & 2)));
	}
	for (i = 0; i < 4; i++) for (rest = CCW_BIRCH; rest <= CCW_BAJTEK; rest++) for (n = 0; n < 4; n++) {
		int k;

		memset(&s, 0, sizeof s); s.coins = (uint8_t) i; s.wares = (uint8_t) n;
		k = cc_ware(&s, rest); CHECK(k == (n & rest ? CCY_NEEDLESS : i < CC_WARE ? CCY_POOR : CCY_SOLD));
		CHECK(s.wares == (k == CCY_SOLD ? n | rest : n) && s.coins == (k == CCY_SOLD ? i - CC_WARE : i));
	}
	/* when the venom has used the paint up, a charm after it is no paint */
	memset(&s, 0, sizeof s); s.hp = 90; s.hpmax = 90; s.ward = 1; s.wares = CCW_PAINTED; s.venom = 1;
	for (i = 0; i < 255 && s.venom; i++) (void) cc_venom(&s);
	CHECK(!s.venom && !s.ward && !(s.wares & CCW_PAINTED));
	/* its hours: shut a fifth of the time, and it says for how long */
	for (rest = 0; rest < 200; rest++) for (n = i = 0; i < 10 * CC_KIOSK_DAY; i++) {
		int a = cc_kiosk(1798000000UL + (unsigned) i, (unsigned) (rest * 16)), b = cc_kiosk(1798000001UL + (unsigned) i, (unsigned) (rest * 16));

		CHECK(a != 0 && a <= CC_KIOSK_SHUT && a >= CC_KIOSK_SHUT - CC_KIOSK_DAY);
		CHECK(b == (a == 1 ? CC_KIOSK_SHUT - CC_KIOSK_DAY : a == -1 ? CC_KIOSK_SHUT : a > 0 ? a - 1 : a + 1));
		n += a > 0;
		if (i == 10 * CC_KIOSK_DAY - 1) CHECK(5 * n == 10 * CC_KIOSK_DAY);
	}
	memset(&s, 0, sizeof s);
	s.coins = 12;
	for (i = 0; i < 12; i++) CHECK(cc_paper(&s) == i % CC_PAGES);
	CHECK(s.coins == 0 && SAY_PAPER_5 - SAY_PAPER_1 == CC_PAGES - 1);
}

/* The buildings that move: wherever one may stand it is whole and can be walked up to,
 * each draw is another street with room for it, never his own nor that of another
 * one, and in time they come all over the city. */
static void roams(int wfd)
{
	static uint8_t been[4096];
	const ViewMark *m;
	CcWorld w;
	CcPlace p;
	CcState s;
	Street v;
	unsigned n, rooms = 0, all = 0;
	int a, b, i, k, x, near;

	CHECK(cc_world(wfd, &w) && w.places < 4096);
	cc_new(&s, &w, 77);
	view_roaming = &s;
	for (n = 1; n < w.places; n++) {
		CHECK(cc_place(wfd, &w, n, &p));
		if (!view_room(&p, n)) continue;
		rooms++;
		k = (int) (n % CC_ROAMS);
		CC_ROAM(&s, k) = (uint16_t) n;
		m = view_mark(&p, n, 0);
		CHECK(m && m->said == MARK_PUB + PUB_JUNK + k && m->place == n && m->tile + 6 <= V_TILES && !view_mark(&p, n, 1));
		if (!m) continue;
		view_make(&p, n, 0, v);
		CHECK(m->row + m->h == VIEW_UP + 1 && m->col + m->w <= view_w);
		for (i = m->row; i < m->row + m->h; i++) for (x = m->col; x < m->col + m->w; x++) CHECK(v[i][x] == V_WAITS);
		for (near = a = 0; a < 2 * view_w - 1; a++) for (b = 0; b < 2 * view_h - 1; b++) for (x = m->col; x < m->col + m->w; x++)
			near |= view_open(v, a, b) && view_touch(1 + x + view_w * (m->row + m->h - 1), a, b, CC_N);
		CHECK(near);
		CC_ROAM(&s, k) = 0;
		CHECK(!view_mark(&p, n, 0));
	}
	CHECK(rooms > 900);
	for (i = 0; i < CC_ROAMS; i++) CC_ROAM(&s, i) = 0;
	for (i = 0; i < 6000; i++) {
		k = i % CC_ROAMS;
		n = CC_ROAM(&s, k);
		s.steps++; (void) cc_roll(&s, 6);
		x = (int) s.seed;
		view_roams(&s, wfd, &w, k);
		CHECK((int) s.seed == x);		/* the dice are for the rest */
		CHECK(CC_ROAM(&s, k) && CC_ROAM(&s, k) != n && CC_ROAM(&s, k) != s.place);
		for (x = 1; x < CC_ROAMS; x++) CHECK(CC_ROAM(&s, k) != CC_ROAM(&s, (k + x) % CC_ROAMS));
		CHECK(cc_place(wfd, &w, CC_ROAM(&s, k), &p) && view_room(&p, CC_ROAM(&s, k)));
		if (!been[CC_ROAM(&s, k)]) { been[CC_ROAM(&s, k)] = 1; all++; }
		if (i % 7 == 0) s.place = CC_ROAM(&s, k);	/* he goes there */
	}
	CHECK(all > rooms * 9 / 10);
	printf("roams: %u streets with room, %u of them seen\n", rooms, all);
	view_roaming = 0;
}

/* Somebody crosses the hall.  how 0: straight to the door; 1: never onto a
 * frame if there is another way.  Returns the blows, or -1: never got there. */
static int cross(uint32_t seed, int how, int *turns)
{
	static const int dx[] = { 0, 1, 0, -1, 0 }, dy[] = { -1, 0, 1, 0, 0 };
	Room r;
	int t, k, x, y, v, best, most, res, hits = 0;

	room_knight(&r, seed);
	for (t = 1; t < 2000; t++) {
		CHECK(r.kx < ROOM_W && r.ky < ROOM_H && r.x < ROOM_W && r.y < ROOM_H);
		for (k = 0, best = 4, most = -1000; k < 5; k++) {
			x = r.x + dx[k]; y = r.y + dy[k];
			if (x == ROOM_W && y == r.door) { best = k; break; }
			if (x < 0 || x >= ROOM_W || y < 0 || y >= ROOM_H) continue;
			v = 2 * x - (x > 5 ? 3 * (y > r.door ? y - r.door : r.door - y) : 0);
			if (how && (room_leaps(&r, x, y) || (x == r.kx && y == r.ky))) v -= 100;
			if (v > most) { most = v; best = k; }
		}
		res = room_flee(&r, best == 4 ? ROOM_WAIT : best);
		if (res == RM_OUT) { *turns += t; return hits; }
		if (res == RM_HIT) { hits++; room_again(&r); }
	}
	return -1;
}

static void halls(void)
{
	Room r;
	uint32_t walk = 1;
	int how, i, k, n, hits, turns, whole, met, res;

	for (how = 0; how < 2; how++) {
		for (i = hits = turns = whole = 0; i < 1000; i++) {
			n = cross((uint32_t) i * 7919 + 1, how, &turns);
			CHECK(n >= 0 || !how);
			hits += n < 0 ? 99 : n; whole += n == 0;
		}
		printf("knight: %s: %d%% unhurt, %d.%02d blows, %d turns\n", how ? "with care" : "straight on",
		       whole / 10, hits / 1000, hits % 1000 / 10, turns / 1000);
		CHECK(how ? whole > 750 : whole < 500);
	}
	/* the dance: from the door every mannequin can be reached, one is a woman */
	for (i = 0; i < 300; i++) {
		room_dance(&r, (uint32_t) i * 31 + 1);
		for (k = 0; k < ROOM_WHO; k++) for (n = 0; n < k; n++)
			CHECK(r.wx[k] != r.wx[n] || r.wy[k] != r.wy[n]);
		for (n = met = 0; n < 4000 && met != 7; n++) {
			walk = walk * 1103515245 + 12345;
			k = (int) (walk >> 20 & 3);
			res = room_walk(&r, k == CC_W && r.x == 0 ? ROOM_WAIT : k);
			CHECK(res != RM_OUT);
			met |= (res == RM_WOMAN) | (res == RM_DUMMY) << 1 | (res == RM_DANCER) << 2;
			for (k = 0; k < ROOM_WHO; k++) CHECK(r.wx[k] != r.x || r.wy[k] != r.y);
		}
		CHECK(met == 7);
	}
	room_dance(&r, 3); CHECK(room_walk(&r, CC_W) == RM_OUT);
}

/* Every swap of the shipped trades file, made by the shipped logic, and the
 * whole round of the papers from a loaf of bread to the stamp and the zeal. */
static CcTrade row[CC_TRADES];

static int deal(PieceEnv *e, int guest, int rows, uint8_t *own, int answer)
{
	int n;

	e->event = PE_THING; e->own = own; e->trade = row; e->trades = (uint8_t) rows;
	e->what = 0; e->say = 0; e->arg = 0;
	/* the last three pieces: the trader, the caretaker, and a trader with a hall */
	n = guest == CC_MUSEUM ? GREY - 7 : GREY - 9;
	native[n](e);
	if (!(e->what & PW_ASK)) return 0;
	e->what = 0; e->say = 0; e->arg = (uint8_t) answer;
	native[n](e);
	return 1;
}

/* Every floor of the Main Building, each way: what can be reached? */
static void hall(void)
{
	static const int want[HALL_FLOORS] = { 1 << HA_UP | 1 << HA_DESK,
		1 << HA_UP | 1 << HA_DOWN | 1 << HA_OUT, 1 << HA_DOWN | 1 << HA_DEAN | 1 << HA_RAIL };
	uint8_t seen[HALL_FLOORS][2 * VIEW_H][2 * VIEW_W];
	int got[HALL_FLOORS] = { 0, 0, 0 }, more = 1, f, x, y, d, hx, hy, r, to;
	View v;

	memset(seen, 0, sizeof seen);
	hall_enter(HA_OUT, &x, &y);
	hall_view(HALL_MAIN, v); CHECK(view_free(v, x, y));
	seen[HALL_MAIN][y][x] = 1;
	while (more) {
		more = 0;
		for (f = 0; f < HALL_FLOORS; f++) for (y = 0; y < 2 * VIEW_H; y++) for (x = 0; x < 2 * VIEW_W; x++) {
			if (seen[f][y][x] != 1) continue;
			seen[f][y][x] = 2; more = 1;
			hall_view(f, v);
			for (d = 0; d < 4; d++) {
				hx = x; hy = y;
				r = hall_step(f, v, &hx, &hy, d);
				CHECK(r == HA_ON || (hx == x && hy == y));
				got[f] |= 1 << r;
				to = f + (r == HA_UP) - (r == HA_DOWN);
				if (r == HA_UP || r == HA_DOWN) hall_enter(r, &hx, &hy);
				CHECK(to >= 0 && to < HALL_FLOORS);
				if (r == HA_OUT) continue;
				hall_view(to, v); CHECK(view_free(v, hx, hy));
				if (!seen[to][hy][hx]) seen[to][hy][hx] = 1;
				hall_view(f, v);
			}
		}
	}
	for (f = 0; f < HALL_FLOORS; f++) CHECK((got[f] & ~(1 << HA_ON | 1 << HA_WALL)) == want[f]);
}

/* The cab: all in it can be walked into, and one gets out again. */
static void cab(void)
{
	uint8_t seen[2 * VIEW_H][2 * VIEW_W];
	int paid, got, more, x, y, d, hx, hy, r;
	View v;

	for (paid = 0; paid < 2; paid++) {
		memset(seen, 0, sizeof seen);
		cab_view(paid, v); cab_enter(&x, &y); CHECK(view_free(v, x, y));
		seen[y][x] = 1;
		for (got = 0, more = 1; more; ) {
			more = 0;
			for (y = 0; y < 2 * VIEW_H; y++) for (x = 0; x < 2 * VIEW_W; x++) {
				if (seen[y][x] != 1) continue;
				seen[y][x] = 2; more = 1;
				for (d = 0; d < 4; d++) {
					hx = x; hy = y;
					r = cab_step(v, &hx, &hy, d);
					got |= 1 << r;
					CHECK(r == CA_ON || (hx == x && hy == y));
					CHECK(view_free(v, hx, hy));
					if (!seen[hy][hx]) seen[hy][hx] = 1;
				}
			}
		}
		CHECK((got & ~(1 << CA_ON | 1 << CA_WALL)) == (1 << CA_OUT | 1 << CA_WHEEL | 1 << CA_METER | 1 << CA_PINE |
			(paid ? 0 : 1 << CA_CASE | 1 << CA_FARE)));
	}
}

/* George's lock: 21 moves and no fewer, and no way to spoil it.  His laboratory:
 * all of it can be reached. */
static void lab(void)
{
	static const uint8_t way[] = { 1, 3, 1, 2, 1, 5, 1, 2, 1, 3, 1, 2, 1, 4, 1, 2, 1, 3, 1, 2, 1 };
	static uint8_t seen[2 * VIEW_H][2 * VIEW_W];
	int far[32], q[32], from, h, t, n, d, i, got = 0, more = 1, x, y, hx, hy, r;
	uint8_t l;
	View v;

	for (from = 0; from < 32; from++) {
		memset(far, -1, sizeof far); far[from] = 0; q[0] = from;
		for (h = 0, t = 1; h < t; h++) for (n = 0; n < LAB_BOLTS; n++) {
			l = (uint8_t) (q[h] | 3 << 5);
			r = lab_bolt(&l, n, !(l >> n & 1));
			CHECK(LAB_AT(l) == 3 && r == ((l & LAB_OUT) != q[h]));
			if (far[l & LAB_OUT] < 0) { far[l & LAB_OUT] = far[q[h]] + 1; q[t++] = l & LAB_OUT; }
		}
		CHECK(t == 32);
		if (from == 0) CHECK(far[LAB_OUT] == 21);
		if (from == 2) CHECK(far[LAB_OUT] == 22);	/* the second bolt first: 23 */
	}
	for (l = 0, i = 0; i < (int) sizeof way; i++) CHECK(lab_bolt(&l, way[i] - 1, !(l >> (way[i] - 1) & 1)));
	CHECK(l == LAB_OUT && !lab_bolt(&l, 0, 1));
	lab_view(0, 0, v); lab_enter(&x, &y); CHECK(view_free(v, x, y));
	seen[y][x] = 1;
	while (more) for (more = y = 0; y < 2 * VIEW_H; y++) for (x = 0; x < 2 * VIEW_W; x++) {
		if (seen[y][x] != 1) continue;
		seen[y][x] = 2; more = 1;
		for (d = 0; d < 4; d++) {
			hx = x; hy = y;
			r = lab_step(v, &hx, &hy, d);
			got |= 1 << r;
			CHECK(view_free(v, hx, hy) && (r == LA_ON || (hx == x && hy == y)));
			if (!seen[hy][hx]) seen[hy][hx] = 1;
		}
	}
	CHECK(got == (1 << (LA_DEVICE + 1)) - 1);
}

/* The Animal Parliament: all who sit there can be reached, and the way to the
 * floor, with a nod and without. */
static void parliament(void)
{
	static uint8_t seen[PARL_VIEWS][2 * VIEW_H][2 * VIEW_W];
	uint16_t say[PARL_SAYS];
	int got = 0, more = 1, room, x, y, hx, hy, d, r, nod, i;
	CcState s;
	View v;

	memset(&s, 0, sizeof s);
	seen[PARL_BACK][2 * VIEW_H - 2][7] = 1;
	while (more) for (more = room = 0; room < PARL_VIEWS; room++)
		for (y = 0; y < 2 * VIEW_H; y++) for (x = 0; x < 2 * VIEW_W; x++) {
			if (seen[room][y][x] != 1) continue;
			seen[room][y][x] = 2; more = 1;
			for (d = 0; d < 4; d++) {
				int to = room;

				parl_view(&s, room, v); CHECK(view_free(v, x, y));
				hx = x; hy = y;
				r = parl_step(room, v, &hx, &hy, d);
				got |= 1 << r;
				if (r == PR_FRONT || r == PR_BACK) {
					to = r == PR_FRONT ? PARL_FRONT : PARL_BACK;
					CHECK(to != room);
					parl_view(&s, to, v);
					parl_enter((const uint8_t (*)[VIEW_W]) v, to, &hx, &hy);
				}
				CHECK(view_free(v, hx, hy));
				if (!seen[to][hy][hx]) seen[to][hy][hx] = 1;
			}
		}
	CHECK(got == (1 << (PR_GALLERY + 1)) - 1);
#define TALK(w, a) (r = parl_talk(&s, w, a, say))
	for (nod = 0; nod < 2; nod++) {
		memset(&s, 0, sizeof s);
		s.mpmax = 9; s.steps = 500; s.coins = 254; s.pebbles = 0xFFFD;
		for (i = PR_TUPTUS; i <= PR_AGENDA; i++) { TALK(i, 0); CHECK(!r && say[0] && !say[1]); }
		TALK(PR_ROSTRUM, 0); CHECK(!r && say[0] == SAY_ROSTRUM);
		TALK(PR_GALLERY, 0); CHECK(!r && say[0] == SAY_PARL_GALLERY);
		TALK(PR_BENCH, 0); CHECK(r && say[0] == SAY_PARL_BENCH && say[1] == SAY_PARL_BENCH_ASKS && !say[2]);
		TALK(PR_BENCH, 2); CHECK(!r && !say[0] && s.house == 0);
		TALK(PR_BENCH, 1); CHECK(!r && say[0] == SAY_PARL_QUORUM && s.house == CCP_QUORUM);
		TALK(PR_BENCH, 0); CHECK(!r && say[0] == SAY_PARL_BENCH_KEPT);
		TALK(PR_ROSTRUM, 0); CHECK(!r && say[0] == SAY_ROSTRUM_PLATE);
		CHECK(CC_PUT(&s, CCI_BREAD));
		TALK(PR_CHAIR, 0); CHECK(!r && say[0] == SAY_SLOTH_NOISE);
		TALK(PR_ROSTRUM, 0); CHECK(r && say[0] == SAY_ROSTRUM_ASKS);
		TALK(PR_ROSTRUM, 2); CHECK(!r && !say[0] && s.packed == 1);
		TALK(PR_ROSTRUM, 1); CHECK(!r && say[0] == SAY_ROSTRUM_TABLED && !s.packed && s.house == CCP_TABLED);
		TALK(PR_ROSTRUM, 0); CHECK(say[0] == SAY_ROSTRUM_WAITS);
		TALK(PR_CROW, 0); CHECK(say[0] == SAY_CROW_NOISE);
		TALK(PR_CHAIR, 0); CHECK(r && say[0] == SAY_SLOTH_ASKS);
		TALK(PR_CHAIR, nod ? 1 : 2);
		CHECK(!r && say[0] == (nod ? SAY_SLOTH_AYE : SAY_SLOTH_NAY) && say[1] == SAY_SLOTH_FLOOR && say[2] == SAY_PARL_SKILL);
		CHECK(s.house == (CCP_FLOOR | (nod ? CCP_AYE : 0)) && s.formal == nod && s.absurd == !nod);
		TALK(PR_ROSTRUM, 0); CHECK(say[0] == SAY_ROSTRUM_AFTER);
		TALK(PR_GALLERY, 0); CHECK(say[0] >= CC_PAIR && !r);
		for (i = 0; i < 9; i++) {
			TALK(PR_CHAIR, 0); CHECK(!r && say[0] == (i < 2 ? SAY_SLOTH_1 + i : SAY_SLOTH_3 + (i & 1)));
			TALK(PR_CROW, 0); CHECK(!r && say[0] == (i ? i == 6 ? SAY_CROW_PRES : SAY_CROW_SEAT + (i - 1) % 6 : SAY_CROW));
			TALK(PR_BEAVER, 0); CHECK(!r && say[0] == (i ? SAY_BEAVER_1 + (i - 1) % 4 : SAY_BEAVER));
			TALK(PR_AGENDA, 0); CHECK(!r && say[0] == SAY_AGENDA_1 + (i & 1));
			TALK(PR_CLERK, 0); CHECK(!r && say[0] == (i == 0 ? SAY_BASIA : i == 1 ? (nod ? SAY_BASIA_AYE : SAY_BASIA_NAY) :
				i == 2 ? SAY_BASIA_GIVES : i == 3 ? SAY_BASIA_ACT : i % 3 == 1 ? SAY_BASIA_GO : i % 3 == 2 ? SAY_BASIA_1 : SAY_BASIA_RATS));
			CHECK(s.acts == (i < 3 ? 0 : CCA_HAS));
			parl_view(&s, PARL_BACK, v); CHECK(v[0][0] == (i < 2 ? V_BOAR : V_BOAR2));
			TALK(PR_BOAR, 0); CHECK(!r && say[0] == (i == 0 ? SAY_BOAR : i == 1 ? SAY_BOAR_GIVES : i % 3 == 0 ? SAY_BOAR_BISON : i % 3 == 1 ? SAY_BOAR_COUSIN : SAY_BOAR_1));
		}
		CHECK(s.coins == 255 && s.pebbles == 0xFFFF);
		/* the acts come back signed, and then they are in force */
		TALK(PR_ROSTRUM, 0); CHECK(!r && say[0] == SAY_ROSTRUM_UNSIGNED);
		s.acts |= CCA_SIGNED;
		TALK(PR_ROSTRUM, 0); CHECK(r && say[0] == SAY_ROSTRUM_ACT_ASKS);
		TALK(PR_ROSTRUM, 2); CHECK(!r && !say[0] && s.acts == (CCA_HAS | CCA_SIGNED));
		TALK(PR_ROSTRUM, 1); CHECK(!r && say[0] == SAY_ROSTRUM_LAW && say[1] == SAY_PARL_LAW && s.acts == CCA_LAW);
		TALK(PR_ROSTRUM, 0); CHECK(!r && say[0] == SAY_ROSTRUM_AFTER);
		for (d = i = 0; i < 6; i++) { TALK(PR_CLERK, 0); d += say[0] == SAY_BASIA_LAW; CHECK(s.acts == CCA_LAW); }
		CHECK(d == 2);
		for (d = i = 0; i < 20; i++) {
			TALK(PR_AGENDA, 0);
			if (say[0] >= SAY_ACT_1 && say[0] <= SAY_ACT_7) d |= 1 << (say[0] - SAY_ACT_1);
			else if (say[0] == SAY_ACTS_WALL) d |= 1 << 7;
			else CHECK(say[0] == SAY_AGENDA_1 || say[0] == SAY_AGENDA_2);
		}
		CHECK(d == 0xFF);
		TALK(PR_TUPTUS, 0); CHECK(say[0] == SAY_TUP);
		TALK(PR_TUPTUS, 0); CHECK(say[0] == SAY_TUP_1);
		TALK(PR_TUPTUS, 0); CHECK(r && say[0] == SAY_TUP_ASKS);
		TALK(PR_TUPTUS, nod ? 1 : 2); CHECK(!r && say[0] == (nod ? SAY_TUP_YES : SAY_TUP_NO));
		for (i = 0; i < 4; i++) { TALK(PR_TUPTUS, 0); CHECK(!r && say[0] == (!(i & 1) ? SAY_TUP_GULIK : nod ? SAY_TUP_YES : SAY_TUP_NO)); }
		TALK(PR_HIPPO, 0); CHECK(say[0] == SAY_HIPPO);
		TALK(PR_HIPPO, 0); CHECK(say[0] == SAY_HIPPO_1);
		for (i = 0; i < 2; i++) {
			s.mp = 1;
			TALK(PR_HIPPO, 0); CHECK(r && say[0] == SAY_HIPPO_ASKS);
			TALK(PR_HIPPO, 2); CHECK(!r && say[0] == SAY_HIPPO_NO && s.mp == 1);
			TALK(PR_HIPPO, 1); CHECK(!r && say[0] == SAY_HIPPO_SPEECH && s.mp == 9);
			s.steps += CC_LATER - 1;
			TALK(PR_HIPPO, 0); CHECK(!r && say[0] == SAY_HIPPO_LATER);
			s.steps++;
		}
	}
#undef TALK
}

/* The palace: all of its floors by the stairs, and what is on each. */
static void palace(void)
{
	static uint8_t seen[PAL_TOP + 2][2 * VIEW_H][2 * VIEW_W];
	/* the cellar with Loti, the devil, his odd step and whether the safe is open */
	static uint8_t dark[15][5][15][5][3][2];
	static uint8_t line[15 * 5 * 15 * 5 * 6][6];
	int got[PAL_TOP + 2], more = 1, f, x, y, d, hx, hy, r, to, want, head, tail, i, home = 0, rich = 0;
	View v;
	Devil e;

	memset(seen, 0, sizeof seen); memset(got, 0, sizeof got);
	pal_enter(PA_OUT, &x, &y);
	pal_view(PAL_HALL, v); CHECK(view_free(v, x, y));
	seen[1][y][x] = 1;
	pal_enter(PA_LIFT, &hx, &hy);
	for (f = 0; f <= PAL_TOP; f++) { pal_view(f, v); CHECK(view_free(v, hx, hy)); }
	while (more) {
		more = 0;
		for (f = -1; f <= PAL_TOP; f++) for (y = 0; y < 2 * VIEW_H; y++) for (x = 0; x < 2 * VIEW_W; x++) {
			if (seen[f + 1][y][x] != 1) continue;
			seen[f + 1][y][x] = 2; more = 1;
			for (d = 0; d < 4; d++) {
				hx = x; hy = y;
				pal_view(f, v);
				r = pal_step(f, v, &hx, &hy, d);
				CHECK(r == PA_ON || (hx == x && hy == y));
				got[f + 1] |= 1 << r;
				if (r == PA_OUT) continue;
				to = f + (r == PA_UP) - (r == PA_DOWN);
				if (r == PA_UP || r == PA_DOWN) pal_enter(r, &hx, &hy);
				CHECK(to >= PAL_CELLAR && to <= PAL_TOP);
				pal_view(to, v); CHECK(view_free(v, hx, hy));
				if (!seen[to + 1][hy][hx]) seen[to + 1][hy][hx] = 1;
			}
		}
	}
	for (f = -1; f <= PAL_TOP; f++) {
		want = f == PAL_CELLAR ? 1 << PA_UP | 1 << PA_SAFE : f == PAL_HALL ? 1 << PA_UP | 1 << PA_DOWN | 1 << PA_LIFT | 1 << PA_DESK | 1 << PA_OUT :
			f == PAL_TOP ? 1 << PA_DOWN | 1 << PA_LIFT | 1 << PA_GONG | 1 << PA_JAGNA :
			1 << PA_UP | 1 << PA_DOWN | 1 << PA_LIFT | 1 << PA_ROOM | (f == PAL_POOL) << PA_POOL;
		CHECK((got[f + 1] & ~(1 << PA_ON | 1 << PA_WALL)) == want);
	}
	/* the devil: one can get to the safe and out again, but not by just walking there */
	memset(dark, 0, sizeof dark);
	pal_view(PAL_CELLAR, v); pal_devil(&e);
	line[0][0] = 2; line[0][1] = 1; line[0][2] = (uint8_t) e.x; line[0][3] = (uint8_t) e.y; line[0][4] = line[0][5] = 0;
	dark[2][1][e.x][e.y][0][0] = 1;
	for (head = 0, tail = 1; head < tail; head++) for (d = 0; d < 4; d++) {
		uint8_t *n = line[tail];
		int open = line[head][5];

		hx = line[head][0]; hy = line[head][1];
		e.x = (int8_t) line[head][2]; e.y = (int8_t) line[head][3]; e.odd = line[head][4];
		r = pal_step(PAL_CELLAR, v, &hx, &hy, d);
		if (r == PA_UP) { home = 1; rich |= open; continue; }
		if (r == PA_SAFE) open = 1;
		if (pal_comes(&e, hx, hy) || dark[hx][hy][e.x][e.y][e.odd][open]) continue;
		dark[hx][hy][e.x][e.y][e.odd][open] = 1;
		n[0] = (uint8_t) hx; n[1] = (uint8_t) hy; n[2] = (uint8_t) e.x; n[3] = (uint8_t) e.y; n[4] = e.odd; n[5] = (uint8_t) open;
		tail++;
	}
	CHECK(home && rich);
	hx = 2; hy = 1; pal_devil(&e);
	for (i = r = 0; i < 40 && !r; i++) { pal_step(PAL_CELLAR, v, &hx, &hy, CC_E); r = pal_comes(&e, hx, hy); }
	CHECK(r);
	printf("palace: %d ways to stand in its cellar\n", tail);
}

static void trades(int wfd, int tfd)
{
	CcWorld w;
	CcState s, was;
	PieceEnv e;
	uint8_t own[PIECE_OWN];
	int who, n, i, guests = 0, full = 0, ways = 0, takers[CCI_KINDS];

	CHECK(sizeof(CcTrade) == 16 && CCI_KINDS <= 16);
	cc_world(wfd, &w);
	memset(&e, 0, sizeof e); memset(takers, 0, sizeof takers);
	e.s = &s; e.roll = cc_roll;
	for (who = 0; who < 256; who++) {
		if ((n = cc_trades(tfd, (unsigned) who, row)) == 0) continue;
		guests++;
		CHECK(n >= 2 && n <= CC_TRADES && row[0].take == CCI_NONE && row[0].say && row[0].no);
		for (i = 1; i < n; i++) {
			const CcTrade *t = &row[i];
			ways++; takers[t->take]++;
			cc_new(&s, &w, 5);
			memset(own, 7, sizeof own);	/* rubbish: the first visit clears it */
			CHECK(!deal(&e, who, n, own, 1));	/* he has nothing */
			CHECK(who == CC_MUSEUM ? e.what == PW_SCENE && e.arg == CCS_PIN : e.say == row[0].no);
			s.list = CCL_HAS;
			(void) CC_PUT(&s, t->take);
			was = s;
			CHECK(deal(&e, who, n, own, 2) && e.thing == i && s.packed == 1 && s.coins == was.coins);
			CHECK(deal(&e, who, n, own, 1) && e.say == t->say);
			CHECK(s.pack[t->take] == 0 && s.packed == (t->give != CCI_NONE));
			if (t->give != CCI_NONE) CHECK(s.pack[t->give] == 1);
			CHECK(s.list == (t->sign == 0xFF ? CCL_HAS : (CCL_HAS | 1 << t->sign)));
			CHECK(s.formal == !!(t->flags & CCX_FORMAL));
			if (t->sort == CCW_COINS) CHECK(s.coins == t->many);
			if (t->sort == CCW_DOLLARS) CHECK(s.dollars == t->many);
			if (t->sort == CCW_ABSURD) CHECK(s.absurd == t->many);
			if (t->sort == CCW_SKILL) CHECK(e.what & PW_GIFT && e.arg == 0);
			if (t->sort == CCW_PIEROG) CHECK(s.pierog == 1);
			if (t->flags & CCX_CLOTHES) CHECK(e.what & PW_GIFT && e.arg == CC_SKILLS + 1);
			/* once is once; the rest goes on for ever */
			if (!s.pack[t->take]) (void) CC_PUT(&s, t->take);
			if (t->give == CCI_BREAD) {	/* he has five: he keeps what he offers */
				uint8_t many = s.pack[t->take];

				s.pack[CCI_BREAD] = CC_FEW;
				CHECK(deal(&e, who, n, own, 1) && e.say == SAY_PACK_FULL && s.pack[t->take] == many);
				s.pack[CCI_BREAD] = 1; full++;
			}
			CHECK(deal(&e, who, n, own, 1) == !(t->flags & CCX_ONCE));
			/* no place for a skill: he keeps the form */
			if (t->flags & CCX_SLOT) {
				cc_new(&s, &w, 5); memset(own, 0, sizeof own);
				(void) CC_PUT(&s, t->take);
				memset(s.worn, 1, CC_USED);
				CHECK(deal(&e, who, n, own, 1) && e.say == SAY_CLERK_NAIL && s.pack[t->take] == 1);
			}
		}
		/* with everything in the bag, a no brings the next question */
		cc_new(&s, &w, 5); memset(own, 0, sizeof own);
		for (i = 1; i < n; i++) (void) CC_PUT(&s, row[i].take);
		for (i = 1; i < 2 * n; i++) CHECK(deal(&e, who, n, own, 2) && e.thing == (i - 1) % (n - 1) + 1);
	}
	printf("trades: %d guests, %d ways, the toothless key has %d\n", guests, ways, takers[CCI_KEY]);
	CHECK(full == 1 && guests == 9 && takers[CCI_FORM] >= 4 && takers[CCI_KEY] >= 4 && !cc_trades(tfd, CC_ROMEK, row));

	/* the long way: bread, jar, form, key, megaphone, passport */
	{
		static const struct { uint8_t who, sign; } way[] = { { CC_CLERK, 2 }, { CC_GUIDE, 3 }, { CC_CHAIRMAN, 4 } };
		uint8_t angel[PIECE_OWN];

		cc_new(&s, &w, 5);
		memset(angel, 0, sizeof angel);
		e.own = angel; e.event = PE_THING; e.say = 0;
		for (i = 2; i > 0; i--) {	/* a game of 1.17: he asks now, once */
			s.angel = 0; e.arg = 0; e.what = 0;
			native[GREY - 8](&e); CHECK(e.say == SAY_ANGEL_ASKS && e.what == PW_ASK && !s.angel);
			e.arg = (uint8_t) i; e.what = 0;
			native[GREY - 8](&e); CHECK(e.say == (i == 2 ? SAY_ANGEL_NOSTALGIA : SAY_ANGEL_SLEPT) && s.angel == i && e.what == (i == 2 ? PW_GIFT : 0) && (i != 2 || e.arg == CC_NOST) && !s.list);
			e.what = 0;
		}
		e.arg = 0; e.say = 0;
		native[GREY - 8](&e); CHECK(e.say == SAY_ANGEL && s.list == CCL_HAS);
		(void) CC_PUT(&s, CCI_BREAD); (void) CC_PUT(&s, CCI_BREAD);
		memset(own, 0, sizeof own);
		CHECK(deal(&e, CC_FURMAN, cc_trades(tfd, CC_FURMAN, row), own, 1) && s.pack[CCI_JAR] == 1);
		CHECK(!cc_dust(&s, CCI_JAR) && !cc_dust(&s, CCI_WINCH) && !cc_dust(&s, CCI_WINE));
		CHECK(cc_dust(&s, CCI_BREAD) && s.pack[CCI_FORM] == 1 && s.packed == 1);
		for (i = 0; i < 3; i++) {
			e.own = angel; e.event = PE_THING; e.say = 0;
			native[GREY - 8](&e); CHECK(e.say == SAY_ANGEL_WAITS);
			memset(own, 0, sizeof own);
			CHECK(deal(&e, way[i].who, cc_trades(tfd, way[i].who, row), own, 1));
			CHECK(CCL_SIGNS(s.list) == way[i].sign);
			if (i == 1) break;	/* three will do */
		}
		e.own = angel; e.event = PE_THING; e.say = 0;
		native[GREY - 8](&e); CHECK(e.say == SAY_ANGEL_STAMP && s.list & CCL_STAMP);
		e.say = 0; native[GREY - 8](&e); CHECK(e.say == SAY_ANGEL_AFTER);
		memset(own, 0, sizeof own);
		CHECK(deal(&e, CC_CHAIRMAN, cc_trades(tfd, CC_CHAIRMAN, row), own, 1) && s.pack[CCI_PASSPORT] == 1);
	}
	/* the passport and the apple: once in a while, five at most */
	CHECK(cc_gaze(&s) && !cc_gaze(&s) && s.absurd == 1);
	for (i = 0; i < 10; i++) { s.steps += CC_STAY; cc_gaze(&s); }
	CHECK(s.absurd == CC_SCALE);
	/* the zeal: down from every roof to a street, and a skill goes two steps later */
	CHECK(!cc_jump(&s, wfd, &w, &pl[0]) && cc_zeal(&s) && !cc_zeal(&s) && s.packed == 0);
	for (who = n = 0; who < w.places; who++) {
		if (pl[who].kind != CC_ROOF) { if (who % 97 == 0) CHECK(!cc_jump(&s, wfd, &w, &pl[who])); continue; }
		s.place = (uint16_t) who; s.mp = 12; s.hp = 1; s.formal = 0;
		CHECK(cc_jump(&s, wfd, &w, &pl[who]) && pl[s.place].kind == CC_STREET && s.mp == 10 && s.hp == 1);
		n++;
	}
	CHECK(n > 100);
	s.mp = 1; CHECK(!cc_jump(&s, wfd, &w, &pl[who - 1]));
	cc_new(&s, &w, 5); s.straw = CCZ_HAS | 2; cc_give(&s, 1); cc_give(&s, 4);
	for (i = 0; i < 4; i++) {
		int d = 0, k, worn = 0;
		while (!cc_go(&s, &pl[s.place], d)) d++;
		for (k = 0; k < CC_USED; k++) worn += s.worn[k] != 0;
		CHECK(worn == (i < 1 ? 2 : 1) && !(s.straw & CCZ_OUT) == (i < 1));
	}
	CHECK(cc_owns(&s, 1) && cc_owns(&s, 4) && s.straw & CCZ_HAS);
	/* Formality: Joy is out of order from 3 on, and falls are softer */
	s.joy = CC_JOY; s.formal = 2; CHECK(CC_COST(&s, 3) == 2 && CC_FALL(&s, 3) == 1);
	s.formal = 3; CHECK(CC_COST(&s, 3) == 3 && CC_FALL(&s, 2) == 0);
	/* the golden pierog: twice the life, once */
	cc_new(&s, &w, 5); CHECK(!cc_pierog(&s)); s.pierog = 1; s.hp = 3;
	CHECK(cc_pierog(&s) && s.hp == 40 && s.hpmax == 40 && !cc_pierog(&s) && s.hpmax == 40);
}

/* One of the round of the joyful is poked: what he says. */
static int poked(PieceEnv *e, int piece, uint8_t *own, int answer)
{
	e->own = own; e->event = PE_THING; e->trades = 0;
	e->arg = e->thing = e->what = e->being = 0; e->say = 0;
	native[piece](e);
	if (e->what & PW_ASK) {
		e->arg = (uint8_t) answer; e->what = 0; e->say = 0;
		native[piece](e);
	}
	return e->say;
}

/* Furmanek has two pieces, one after the other. */
static int furman(PieceEnv *e, uint8_t *own, uint8_t *own2, int tfd, int answer)
{
	int k;

	e->trade = row; e->trades = (uint8_t) cc_trades(tfd, CC_FURMAN, row);
	e->event = PE_THING; e->arg = e->thing = e->what = 0; e->say = 0;
	for (k = 0; k < 2; k++) {
		e->own = own; native[GREY - 9](e);
		e->own = own2; native[GREY - 6](e);
		if (!(e->what & PW_ASK)) break;
		e->arg = (uint8_t) answer; e->what = 0; e->say = 0;
	}
	return e->say;
}

/* Romek's Joy, Kory or Miron, Zofia or Furmanek, and the caretaker's ghost. */
static void joyful(int wfd, int bfd, int tfd)
{
	CcWorld w;
	CcState s;
	CcPlace p;
	PieceEnv e;
	uint8_t kory[PIECE_OWN], miron[PIECE_OWN], zofia[PIECE_OWN], ghost[PIECE_OWN], f1[PIECE_OWN], f2[PIECE_OWN];
	int i, n, way, KORY = GREY - 5, MIRON = GREY - 4, ZOFIA = GREY - 3, GHOST = GREY - 2;
	unsigned to;

	cc_world(wfd, &w);
	for (way = 0; way < 4; way++) {		/* 1: Miron, else Kory; 2: Furmanek, else Zofia */
		memset(&e, 0, sizeof e); e.s = &s; e.roll = cc_roll;
		cc_new(&s, &w, (uint32_t) way + 3); s.mp = 12;
		memset(kory, 7, 4); memset(miron, 7, 4); memset(zofia, 7, 4); memset(ghost, 7, 4); memset(f1, 7, 4); memset(f2, 7, 4);
		e.event = PE_ENTER; e.own = ghost; native[GHOST](&e); CHECK(e.say == SAY_GHOST);
		CHECK(poked(&e, KORY, kory, 1) == SAY_KORY_ASKS && poked(&e, MIRON, miron, 1) == SAY_MIRON_ASKS);
		CHECK(poked(&e, ZOFIA, zofia, 1) == SAY_ZOFIA_ASKS && furman(&e, f1, f2, tfd, 1) == SAY_FURMAN_ASKS);
		CHECK(poked(&e, GHOST, ghost, 1) == SAY_GHOST_ASKS && s.round == 0);
		s.joy = CC_JOY;
		if (way & 1) {
			CHECK(poked(&e, MIRON, miron, 1) == SAY_MIRON_GIVES && s.round == CCO_CAP);
			CHECK(poked(&e, MIRON, miron, 1) == SAY_MIRON_AFTER);
		} else {
			CHECK(poked(&e, KORY, kory, 1) == SAY_KORY_GIVES && e.what == PW_GIFT && e.arg == CC_SILENCE);
			cc_give(&s, CC_SILENCE);
			CHECK(poked(&e, KORY, kory, 1) == SAY_KORY_AFTER && e.what == 0);
		}
		if (way & 2) {
			(void) CC_PUT(&s, CCI_BREAD);	/* a swap comes first */
			CHECK(furman(&e, f1, f2, tfd, 1) == SAY_FURMAN_BREAD && s.pack[CCI_JAR] == 1);
			(void) CC_PUT(&s, CCI_BREAD);	/* but a no is no way to miss the stamp */
			CHECK(furman(&e, f1, f2, tfd, 2) == SAY_REVIEW && s.round & CCO_REVIEW);
			CHECK(cc_review(&s, CCI_JAR) && CC_FROZEN(&s, CCI_JAR) && s.curious == 1);
			CHECK(cc_review(&s, CCI_BREAD) && !CC_FROZEN(&s, CCI_JAR) && s.curious == 2);
			CHECK(cc_review(&s, CCI_BREAD) && !s.frozen && cc_review(&s, CCI_JAR) && s.curious == 2);
			CHECK(!cc_review(&s, CCI_WINE) && !cc_review(&s, CCI_KINDS) && !cc_review(&s, -1));
			for (i = 0; i < CCI_KINDS; i++) { s.pack[i] = 1; CHECK(cc_review(&s, i)); }
			CHECK(s.curious == CC_SCALE);
			memset(s.pack, 0, sizeof s.pack); s.packed = 0;
		} else CHECK(poked(&e, ZOFIA, zofia, 1) == SAY_ZOFIA_GIVES && s.round & CCO_MIRROR &&
			poked(&e, ZOFIA, zofia, 1) == SAY_ZOFIA_AFTER);
		/* the blind way: the cap for nothing, and only once */
		if (way == 3) {
			CHECK(furman(&e, f1, f2, tfd, 2) == 0 && s.round & CCO_CAP);
			CHECK(furman(&e, f1, f2, tfd, 1) == SAY_AUDIT && s.round & CCO_AUDIT && !(s.round & CCO_CAP) && s.packed == 0);
			CHECK(poked(&e, MIRON, miron, 1) == SAY_MIRON_GIVES);
			CHECK(furman(&e, f1, f2, tfd, 1) == SAY_FURMAN_ASKS && s.round & CCO_CAP);
		}
		/* the ghost: no skill, no bail; then a bail before the key */
		for (i = 1; i <= 4; i++) cc_give(&s, i);
		CHECK(poked(&e, GHOST, ghost, 1) == SAY_GHOST_BAIL && !(s.round & CCO_METERS) && s.sparks == 1);
		for (i = n = 0; i < CC_USED; i++) n += s.worn[i] != 0;
		CHECK(n == (way & 1 ? 3 : 4) && cc_owns(&s, 1) && cc_owns(&s, 4) && !!(s.round & CCO_CLINK) == (way & 1));
		CHECK(poked(&e, GHOST, ghost, 1) == SAY_GHOST_KEY && s.round & CCO_METERS);
		CHECK(poked(&e, GHOST, ghost, 1) == SAY_GHOST_AFTER);
		for (i = 0; i < 9; i++) {
			s.steps += CC_STAY;
			for (n = 1; n <= 4; n++) if (cc_owns(&s, n)) { int k; for (k = 0; k < CC_USED && !cc_wear(&s, k, n); k++) ; }
			CHECK(poked(&e, GHOST, ghost, 1) == (i < 4 ? SAY_GHOST_AGAIN : SAY_GHOST_AFTER));
		}
		n = s.mpmax;
		CHECK(cc_sparks(&s) == 5 && s.mpmax == n + 5 && cc_sparks(&s) == 0 && s.mpmax == n + 5);
	}
	/* the short cuts: no Joy, no bail; Mr. Angel's stamp; a megaphone for Kory */
	cc_new(&s, &w, 8); s.list = CCL_STAMP; memset(ghost, 0, 4);
	cc_give(&s, 1); CHECK(poked(&e, GHOST, ghost, 1) == SAY_GHOST_KEY && s.worn[0] == 1);
	(void) CC_PUT(&s, CCI_MEGAPHONE);
	CHECK(poked(&e, KORY, kory, 2) == 0 && s.packed == 1);
	CHECK(poked(&e, KORY, kory, 1) == SAY_KORY_GIVES && s.packed == 0);
	/* the cap: a clink when a skill is put off, then a rest */
	cc_new(&s, &w, 8); s.joy = 2; s.steps = 100; poked(&e, MIRON, miron, 1); cc_give(&s, 1); cc_give(&s, 2);
	CHECK(!(s.round & CCO_CLINK) && cc_wear(&s, 0, 1) && !(s.round & CCO_CLINK));
	CHECK(cc_wear(&s, 0, 0) && s.round & CCO_CLINK);
	for (i = n = 0; i < 4000 && !n; i++) if ((n = cc_meet(&s, bfd, &pl[w.home], 0)) < 0 || !(n & CC_LURED)) n = 0;
	CHECK(n & CC_LURED && n & CC_PASSED && !(s.round & CCO_CLINK));
	cc_wear(&s, 0, 1); cc_wear(&s, 0, 0); CHECK(!(s.round & CCO_CLINK));
	s.steps += CC_STAY; cc_wear(&s, 0, 1); cc_wear(&s, 0, 0); CHECK(s.round & CCO_CLINK);
	/* the mirror: here only; with the audit the apple is a core in the next place, in a tunnel */
	cc_new(&s, &w, 8); s.absurd = 1; s.formal = 4; cc_mirror(&s); CHECK(s.absurd == 1);
	s.round = CCO_MIRROR; s.quest = CCQ_APPLE; s.place = w.vault;
	cc_mirror(&s); CHECK(s.absurd == 4 && s.formal == 1); cc_mirror(&s); CHECK(s.absurd == 1 && !(s.round & CCO_TURNED));
	for (way = 0; way < 2; way++) {
		s.place = w.vault; if (way) s.round |= CCO_AUDIT;
		cc_mirror(&s);
		for (i = 0; !cc_go(&s, &pl[w.vault], i); i++) ;
		CHECK(s.absurd == 1 && s.formal == 4 && (CC_IS_CORE(&s, &pl[s.place]) ? 1 : 0) == way);
		cc_go(&s, &pl[s.place], i); CHECK(!CC_IS_CORE(&s, &pl[s.place]));
	}
	cc_mirror(&s); cc_home(&s, &w); CHECK(s.absurd == 1 && s.formal == 4);
	/* the draft: from every station and tunnel, there and back */
	for (i = way = 0; i < w.places; i++) {
		if (pl[i].kind != CC_STATION) continue;
		for (n = 0; n < 4; n++) {
			if ((to = cc_draft(wfd, &w, &pl[i], n)) == CC_NONE) continue;
			way++;
			CHECK(pl[to].kind == CC_STATION && to != (unsigned) i && cc_draft(wfd, &w, &pl[to], n ^ 2) == (unsigned) i);
		}
	}
	printf("joyful: the draft joins the stations in %d ways\n", way);
	CHECK(way == 20);	/* ten tunnels, both ways */
	cc_place(wfd, &w, w.home, &p); for (n = 0; n < 4; n++) CHECK(cc_draft(wfd, &w, &p, n) == CC_NONE);
	s.mp = 1; s.joy = 0; CHECK(!cc_blow(&s, 465)); s.mp = 2; CHECK(cc_blow(&s, 465) && s.mp == 0 && s.place == 465);
	/* curiosity finds more pebbles */
	for (way = 0; way < 2; way++) {
		cc_new(&s, &w, 3); s.curious = (uint8_t) (way * CC_SCALE);
		for (i = 0; i < 2300; i++) cc_pebble(&s, &pl[w.home]);
		CHECK(way ? s.pebbles > 320 && s.pebbles < 480 : s.pebbles > 60 && s.pebbles < 140);
	}
}

static void pinball(void)
{
	Pin1 p;
	uint32_t sum[3] = { 0, 0, 0 };
	int bot, g, t, b, got;

	for (bot = 0; bot < 3; bot++)
		for (g = 1; g <= 100; g++) {
			pin_new(&p, (uint32_t) g * 7919);
			for (t = got = 0; t < 60000 && !(got & PIN_OVER); t++) {
				b = bot == 1 ? t / 9 % 2 * 3 : 0;
				if (bot == 2 && p.vy > 0 && p.y > 89 * PIN_ONE && p.y < 101 * PIN_ONE)
					b = p.x < 48 * PIN_ONE ? PIN_LEFT : PIN_RIGHT;
				if (t % 50 == 0) pin_nudge(&p);
				got = pin_tick(&p, b);
				if (p.x < 0 || p.x > PIN_W * PIN_ONE || p.y < 0) { CHECK(0); break; }
			}
			CHECK(got & PIN_OVER && p.balls == 0 && pin_tick(&p, 3) == PIN_OVER);	/* it ends */
			CHECK(pin_pay(&p) >= 0 && pin_pay(&p) <= PIN_COINS);
			sum[bot] += p.score / 100;
		}
	printf("pinball: idle %u, waving %u, looking %u points\n", (unsigned) sum[0], (unsigned) sum[1], (unsigned) sum[2]);
	CHECK(sum[0] < sum[1] && sum[1] < sum[2] && sum[1] < PIN_COIN);	/* skill pays, waving does not */
}

/* King Gong's planes: always to be won by one who looks, never by one who does not. */
static void planes(void)
{
	Gong g;
	CcState s;
	CcBeing b;
	CcTurn t;
	CcBlow r;
	int seed, bot, i, k, got, want, won[3] = { 0, 0, 0 }, n = 0;

	for (seed = 1; seed <= 200; seed++) for (bot = 0; bot < 3; bot++) {
		gong_new(&g, (uint32_t) seed * 65537);
		for (n = got = 0; got < GONG_WON && n < 5000; n++) {
			/* the one that is nearest; one press of a key between two ticks */
			for (want = -1, k = GONG_STEPS - 1; k >= 0 && want < 0; k--)
				for (i = 0; i < GONG_LANES && want < 0; i++)
					if (g.lane[(g.turn + i) % GONG_LANES] >> k & 1) want = (g.turn + i) % GONG_LANES;
			if (bot == 1) gong_paw(&g, n % 4);
			if (bot == 2 && want >= 0) {
				if ((want ^ g.paw) & 1) gong_paw(&g, want & 1 ? CC_E : CC_W);
				else if ((want ^ g.paw) & 2) gong_paw(&g, want & 2 ? CC_S : CC_N);
			}
			CHECK(gong_ms(&g) >= 100);
			got = gong_tick(&g);
			CHECK(g.paw < GONG_LANES);
		}
		CHECK(got == GONG_WON ? g.caught == GONG_CATCH : got == GONG_LOST && g.missed == GONG_MISS);
		won[bot] += got == GONG_WON;
	}
	printf("planes: still %d, waving %d, looking %d of 200 won, %d ticks\n", won[0], won[1], won[2], n);
	CHECK(won[0] == 0 && won[1] == 0 && won[2] == 200);
	/* what he gives: twice the damage of the same blow */
	memset(&b, 0, sizeof b); b.hp = 200; b.die = 1; b.def = 5;
	for (seed = 1; seed < 400; seed++) {
		int dealt[2];

		for (k = 0; k < 2; k++) {
			memset(&s, 0, sizeof s); memset(&t, 0, sizeof t);
			s.seed = (uint32_t) seed * 7919; s.hp = s.hpmax = 20; s.foe_hp = 200; t.twice = (uint8_t) k;
			r = cc_fight(&s, &b, &t, CCA_STRIKE); dealt[k] = r.dealt;
		}
		CHECK(dealt[1] == 2 * dealt[0]);
	}
}

/* Everybody has a story: whoever stands in the city and every being, but not
 * the things and the doors. */
static void people(int w, int b, int f)
{
	static const uint8_t thing[] = { 19, CC_LOCKED, CC_CASTLE, CC_PALACE, CC_BREAD, CC_STOP, CC_BROKEN, CC_JANUSZ,
		CC_PART, CC_PART + 1, CC_PART + 2, CC_DANDELION, CC_DANDELION + 1, CC_DANDELION + 2,
		CC_GRATE, CC_GRATE + 1, CC_GRATE + 2, CC_GRATE + 3, CC_GRATE + 4, CC_SPADE, CC_CABINET,
		CC_READING, CC_MILKBAR, CC_MUSEUM, CC_THESIS, CC_ALIEN, CC_LETTUCE, CC_SHIP, CC_SECRET,
		CC_CULTURE, CC_SAUCER, CC_TICKETS, CC_BEAMER, CC_TRAPIST, CC_PARL, CC_SLAB, CC_SLAB + 1,
		CC_SLAB + 2, CC_SPHINX, CC_HOOK, CC_POSTBOX, CC_HUSH, CC_HAUNT, CC_BOOTH, CC_DINNERS, CC_RAMEN, CC_CHERRY, CC_KEBAB };
	uint8_t index[CC_PEOPLE_AT], seen[256];
	CcPerson who;
	CcWorld h;
	CcPlace p;
	CcBeing being;
	const char *c;
	int i, k, n = 0, lines;

	CHECK(sizeof who == 256 && read(f, index, sizeof index) == (int) sizeof index && cc_world(w, &h));
	memset(seen, 0, sizeof seen);
	while (read(f, &who, sizeof who) == (int) sizeof who) {
		CHECK(who.name[0] && memchr(who.name, 0, sizeof who.name) && memchr(who.where, 0, sizeof who.where) &&
		      memchr(who.story, 0, sizeof who.story) && who.picture[0] != 0xFFFF);
		for (c = who.story, lines = 1, k = 0; *c; c++) {
			if (*c == '|') { lines++; k = 0; } else k++;
			CHECK(k <= 31);
		}
		CHECK(lines <= 5);
		n++;
	}
	for (i = 0; i < CC_PEOPLE_AT; i++) if (index[i] != CC_NOBODY) { CHECK(index[i] < n); seen[index[i]] = 1; }
	for (i = 0; i < n; i++) CHECK(seen[i]);
	for (i = 0; i < h.places; i++) {
		CHECK(cc_place(w, &h, (unsigned) i, &p));
		if (p.poi < CC_SIREN) continue;
		for (k = 0; k < (int) sizeof thing && thing[k] != p.poi; k++) ;
		if ((index[p.poi] != CC_NOBODY) != (k == (int) sizeof thing)) printf("nobody knows %d in %d\n", p.poi, i);
		CHECK((index[p.poi] != CC_NOBODY) == (k == (int) sizeof thing));
	}
	for (i = CC_RAT; cc_being(b, (unsigned) i, &being); i++) if (i != CC_LUCE && i != CC_WAGON) CHECK(index[CCM_BEING + i] != CC_NOBODY);
	for (i = CCM_KNIGHT; i < CCM_END; i++) CHECK(index[i] != CC_NOBODY);
}

/* The crowd and the silence behind it: how full they are, where the groups stand,
 * and the bench where the silence is kept or ends. */
static void folk(int w, int fd)
{
	static CcFolkLine line;
	CcFolkHead h;
	CcFolk who;
	CcPlace p, q;
	CcWorld world_;
	CcState s;
	Street v, bare;
	int i, k, t, c, x, y, d, a, b, group, full, all, cast, n, border = 0, hx, hy;
	unsigned seen, ever = 0, moved = 0;

	CHECK(cc_world(w, &world_) && pread(fd, &h, sizeof h, 0) == (int) sizeof h);
	all = h.crowds + h.silences;
	CHECK(all <= CC_FOLK_AREA && h.groups < all && h.groups <= 32);
	CHECK(lseek(fd, 0, SEEK_END) == (long) (sizeof h + h.groups * (sizeof who + CC_FOLK_LINES * sizeof line)));
	for (i = 0; i < h.groups; i++) {
		CHECK(cc_folk(fd, i, &who));
		for (k = 0; k < 3; k++) CHECK(who.look[k] <= V_FOLK20 - V_FOLK && who.name[k][0] && memchr(who.name[k], 0, 14));
		for (k = t = 0; k < CC_FOLK_LINES; k++) {
			CHECK(cc_folk_line(fd, i, k, &line) && line.who < 3 && line.text[0] && memchr(line.text, 0, 85));
			t |= 1 << line.who;
		}
		CHECK(t == 7);			/* each of the three says something */
	}
	cc_new(&s, &world_, 5);
	CHECK(cc_area(fd, &s, world_.home, &group) == CCA_NOWHERE && group == -1);
	for (cast = 0; cast < 8; cast += 2) for (t = 0; t < 2 * all; t++) {
		s.cast = (uint8_t) cast; s.steps = (uint16_t) (t / 2 * CC_FOLK_STEPS + (t & 1 ? CC_FOLK_STEPS - 1 : 0));
		s.letter = 0;
		for (i = full = 0, seen = 0; i < all; i++) {
			k = cc_area(fd, &s, h.place[i], &group);
			CHECK(k == (i < h.crowds ? CCA_CROWD : CCA_SILENT) && group < h.groups);
			if (group < 0) continue;
			CHECK(i < h.crowds && !(seen >> group & 1));	/* nobody is in two places */
			seen |= 1u << group; full++;
		}
		CHECK(100 * full >= 60 * h.crowds && 100 * full <= 90 * h.crowds);
		ever |= seen; moved += (seen & 1);
		/* and when he has shouted they are all there */
		s.letter = CCL_SHOUTED;
		for (i = 0, seen = 0; i < all; i++) {
			CHECK(cc_area(fd, &s, h.place[i], &group) == CCA_CROWD);
			if (group >= 0) seen |= 1u << group;
		}
		CHECK(seen == (1u << h.groups) - 1);
	}
	CHECK(ever == (1u << h.groups) - 1 && moved && moved < 8u * (unsigned) all);
	/* the corners: three beside each other, two at least to be walked up to, every
	 * way out as free as before, and nobody stands on the one who lives there */
	for (i = 0; i < all; i++) {
		CHECK(cc_place(w, &world_, h.place[i], &p) && p.kind <= CC_PARK);
		if (i >= h.crowds) CHECK(!p.poi == (h.place[i] != 1460));
		for (d = 0; d < CC_V; d++) for (k = 0; i >= h.crowds && k < h.crowds; k++) border += p.out[d] == h.place[k];
		view_make(&p, h.place[i], p.out[CC_V] != CC_NONE && cc_place(w, &world_, p.out[CC_V], &q) ? q.kind : 0, v);
		memcpy(bare, v, sizeof v);
		c = view_folk(&p, h.place[i], v);
		CHECK(c && (c - 1) % view_w <= VIEW_LEFT + 5 && ((c - 1) / view_w == VIEW_UP || (c - 1) / view_w == VIEW_LOW));
		for (y = n = 0; y < view_h; y++) for (x = 0; x < view_w; x++) {
			if (y * view_w + x >= c - 1 && y * view_w + x < c + 2) { CHECK(v[y][x] == V_WAITS && bare[y][x] < V_APPLE); continue; }
			CHECK(v[y][x] == bare[y][x]);
		}
		for (k = 0; k < 3; k++) for (hx = 0, a = 1; a && hx <= 2 * view_w - 2; hx++) for (hy = 0; a && hy <= 2 * view_h - 2; hy++)
			if (view_open(v, hx, hy))
				for (d = 0; a && d < CC_V; d++) if (view_touch(c + k, hx, hy, d)) { n++; a = 0; }
		CHECK(n >= 2);
		for (d = -1; d <= CC_V; d++) {
			if (d >= 0 && p.out[d == CC_V ? CC_V : d ^ 2] == CC_NONE) continue;
			view_enter(d, &hx, &hy); a = view_open(bare, hx, hy); b = view_open(v, hx, hy);
			CHECK(a && b);
		}
	}
	CHECK(border == 1);			/* one turn, and nobody is there */
}

/* The false moustache: who knew Loti greets him as a stranger, knows him again without it, and
 * nobody gives a second time what he gives once.  One person for each of the three kinds, then
 * all of them: played until they have no more to give, then played on by the stranger. */
static unsigned dice = 77;
static int some(int n) { dice = dice * 1664525U + 1013904223U; return (int) ((dice >> 12) % (unsigned) n); }

static int chats(const PieceFiles *f, PieceEnv *e, int place, int k)
{
	int gifts = 0, n;

	while (k--) {
		if (some(6) == 0) { e->arg = e->thing = 0; here(f, e, place, PE_ENTER, 0); gifts += e->what & PW_GIFT; }
		e->arg = e->thing = 0;
		here(f, e, place, PE_THING, 0);
		gifts += e->what & PW_GIFT;
		if (!(e->what & PW_ASK)) continue;
		n = e->thing;
		e->arg = (uint8_t) (1 + some(2));
		e->thing = (uint8_t) n;
		here(f, e, place, PE_THING, 0);
		gifts += e->what & PW_GIFT;
	}
	return gifts;
}

static int greets(const PieceFiles *f, PieceEnv *e, int place)
{
	e->arg = e->thing = 0;
	here(f, e, place, PE_ENTER, 0);
	return e->say;
}

static void masks(int wfd, int reg, int real)
{
	static uint32_t room[PIECE_MOST / 4];
	static const struct { int piece, fooled; } who[] = { { 118, 1 }, { 200, 1 }, { 152, 1 }, { 95, 0 }, { 158, 0 } };
	Piece g = { { 0, 0, 0, 0, 0, 0, "" }, (uint8_t *) room, sizeof room, 0 };
	PieceFiles f;
	PieceEnv e;
	CcWorld w;
	CcState s, a, b, c;
	Pin pin[PINS];
	uint8_t none[PINS * PIECE_OWN], mine[PINS * PIECE_OWN];
	int i, k, n, all, hello, had;
	unsigned o, was;

	CHECK(cc_world(wfd, &w) && piece_head(reg, 1, &g));
	for (n = 0; pread(real, pin, sizeof pin, (off_t) n * (off_t) sizeof pin) == (ssize_t) sizeof pin; n++)
		for (i = 0; i < PINS; i++) if (PIN_PIECE(pin[i]) >= 95) CHECK(!PIN_PIECE(pin[PINS - 1 - i]));
	CHECK(n >= (int) w.places);
	f.reg = reg; f.pins = temp(); f.own = temp();
	memset(none, 0, sizeof none);
	memset(&e, 0, sizeof e);
	e.s = &s; e.roll = cc_roll;
	for (all = 95; piece_head(reg, all, &g); all++) {
		memset(pin, 0, sizeof pin);
		pin[0].piece = (uint8_t) all;
		pin[0].events = (uint8_t) (g.h.events | all >> 8 << 7);
		CHECK(pwrite(f.pins, pin, sizeof pin, (off_t) all * (off_t) sizeof pin) == (ssize_t) sizeof pin);
	}
	CHECK(all > 290);
	for (i = 0; i < (int) (sizeof who / sizeof who[0]); i++) {
		n = who[i].piece;
		cc_new(&s, &w, 5);
		CHECK(cc_mask(&s) == -1 && !CC_MASKED(&s));
		s.odd = 1 << CCL_MOUSTACHE;
		hello = greets(&f, &e, n);
		CHECK(hello && greets(&f, &e, n) != hello);
		CHECK(cc_mask(&s) == 1 && (greets(&f, &e, n) == hello) == who[i].fooled);
		CHECK(greets(&f, &e, n) != hello);
		CHECK(cc_mask(&s) == 0 && greets(&f, &e, n) != hello);
	}
	for (n = 95; n < all; n++) {
		g.n = 0;
		if (!piece_head(reg, n, &g) || !(g.h.events >> PE_THING & 1)) continue;
		for (i = k = 0; i < 40; i++) {
			cc_new(&s, &w, (uint32_t) (n * 41 + i));
			for (o = 0; i % 3 && o < CCI_KINDS; o++) s.pack[o] = (uint8_t) some(3);
			if (i & 2) s.box |= CCB_NUT;
			if (i & 1) { s.coins = 200; s.pebbles = 500; s.hp /= 2; s.mp /= 2; }
			s.place = (uint16_t) n;
			s.odd = 1 << CCL_MOUSTACHE;
			CHECK(pwrite(f.own, none, sizeof none, (off_t) n * (off_t) sizeof none) == (ssize_t) sizeof none);
			chats(&f, &e, n, 60);
			a = s;
			if (i & 2) s.box |= CCB_NUT;	/* somebody gave him another one */
			if (chats(&f, &e, n, 60)) continue;	/* gives for ever */
			b = s;			/* and what goes round by itself is no gift to the stranger */
			had = pread(f.own, mine, sizeof mine, (off_t) n * (off_t) sizeof mine) == (ssize_t) sizeof mine;
			was = dice;
			chats(&f, &e, n, 60);
			c = s;
			CHECK(had && pwrite(f.own, mine, sizeof mine, (off_t) n * (off_t) sizeof mine) == (ssize_t) sizeof mine);
			dice = was; s = b;
			s.face = 1;
			k += chats(&f, &e, n, 60) != 0;
			s.face = b.face; s.seed = a.seed = b.seed;
			for (o = 0; o < sizeof s; o++)
				k += ((uint8_t *) &a)[o] == ((uint8_t *) &b)[o] && ((uint8_t *) &b)[o] == ((uint8_t *) &c)[o] && ((uint8_t *) &b)[o] != ((uint8_t *) &s)[o];
		}
		if (k) printf("the stranger gets more of %d, %s: %d\n", n, g.h.name, k);
		CHECK(!k);
	}
}

/* The stopped clock of a Snail is right twice a day, and its toys cost what they say. */
static void toys(void)
{
	CcState s;
	int i, n = 0;

	for (i = 0; i < 24 * 60; i++) {
		n += !cc_clock(i / 60, i % 60);
		CHECK(cc_clock((i + cc_clock(i / 60, i % 60)) / 60 % 24, (i + cc_clock(i / 60, i % 60)) % 60) == 0);
	}
	CHECK(n == 2);
	memset(&s, 0, sizeof s);
	for (i = 0; i < CC_TOYS; i++) {
		s.coins = (uint8_t) (cc_toy_price(i) - 1); CHECK(cc_toy(&s, i) == CCY_POOR && !CC_HAS_TOY(&s, i));
		s.coins++; CHECK(cc_toy(&s, i) == CCY_SOLD && CC_HAS_TOY(&s, i) && s.coins == 0);
		s.coins = 9; CHECK(cc_toy(&s, i) == CCY_NEEDLESS && s.coins == 9);
	}
	CHECK(s.toys == (1 << CC_TOYS) - 1);
	for (i = 0; i < CC_ODDS; i++) {	/* the Cheap Laugh: glass first, a coin for who has too little of it */
		s.coins = 0; s.empties = (uint8_t) (cc_odd_price(i) - 1); CHECK(cc_odd(&s, i) == CCY_POOR && !CC_HAS_ODD(&s, i));
		s.coins = 1; n = s.empties; CHECK(cc_odd(&s, i) == CCY_SOLD && CC_HAS_ODD(&s, i) && s.coins == 0 && s.empties == n);
		CHECK(cc_odd(&s, i) == CCY_NEEDLESS);
		s.odd &= (uint16_t) ~(1 << i); s.coins = 1; s.empties = (uint8_t) (cc_odd_price(i) + 1);
		CHECK(cc_odd(&s, i) == CCY_SOLD && s.coins == 1 && s.empties == 1);
	}
	CHECK(s.odd == (1 << CC_ODDS) - 1 && s.toys == (1 << CC_TOYS) - 1);
	s.coins = 254; s.empties = 25; CHECK(!cc_empties(&s, 0) && !cc_empties(&s, 30) && cc_empties(&s, 25) && s.coins == 255 && !s.empties);
}

/* The notices of the advertising columns: each fits into the box, no two are the same. */
static void notices(int fd)
{
	static char note[NOTICES][NOTICE_SIZE];
	int i, k, rows, col;

	CHECK(NOTICES >= 300 && read(fd, note, sizeof note) == (ssize_t) sizeof note && read(fd, &k, 1) == 0);
	for (i = 0; i < NOTICES; i++) {
		for (k = col = 0, rows = 1; k < NOTICE_SIZE && note[i][k]; k++) {
			if (note[i][k] == '|') { rows++; col = 0; continue; }
			CHECK((note[i][k] >= ' ' || note[i][k] == NM_HIM) && note[i][k] < 127 && ++col <= 30);
		}
		CHECK(k > 0 && k < NOTICE_SIZE && rows <= 6);
		for (k = 0; k < i; k++) CHECK(strcmp(note[i], note[k]) != 0);
	}
}

/*---- the quests ----------------------------------------------------------*/
/* Any state a game may have: from a new one, with some of its fields as the dice will. */
static void any_state(CcState *s, const CcWorld *w, unsigned *r, int full)
{
	uint8_t *b = (uint8_t *) s;
	unsigned i, k;

	cc_new(s, w, *r);
	for (i = 0; i < sizeof *s - sizeof s->sum; i++) {
		*r = *r * 1664525U + 1013904223U;
		k = *r >> 20;
		if (!full && k % 4) continue;
		b[i] = (uint8_t) (k >> 2 & k >> 4);
	}
	*r = *r * 1664525U + 1013904223U;
	s->place = (uint16_t) ((*r >> 8) % w->places);
	s->follow = (uint16_t) ((*r >> 4) % 7 ? (*r >> 4) % (QUESTS + 1) : CC_TOWARDS + 3);
}

static void quests(int fd, const CcWorld *w)
{
	static Quests q;
	static uint8_t dist[4096], next[2049];
	static char line[QUEST_LINES][QUEST_LINE];
	static uint8_t used[QUEST_LINES], goal_of[8192];
	CcState s, t;
	CcPlace p;
	WayHead h;
	unsigned r = 5, at, i, n, a, b, x, bad = 0, moved = 0, missed = 0;
	int k, goal, goal2, file, texts = open("quests", O_RDONLY), people = open("people", O_RDONLY), graph, rats, turns;
	char tmp[] = "/tmp/lotigXXXXXX", tmp2[] = "/tmp/lotirXXXXXX", tmp3[] = "/tmp/lotiwXXXXXX";
	uint8_t met[CC_MET], *f;

	CHECK(texts >= 0 && read(texts, line, sizeof line) == (int) sizeof line && people >= 0);
	graph = mkstemp(tmp); rats = mkstemp(tmp2); file = mkstemp(tmp3);
	CHECK(graph >= 0 && rats >= 0 && file >= 0);
	/* a new game has one: the apple */
	cc_new(&s, w, 7);
	CHECK(quest_open(&q, &s, fd, w, graph, rats, people));
	for (n = 1; n <= QUESTS; n++) CHECK(quest_known(&q, (int) n) == (n == 1) && !quest_done(&q, (int) n));
	CHECK(quest_step(&q, 1, &goal) > 0 && quest_place(&q, goal) == CC_TARASY);
	/* the new three, from the first word to the last */
	for (k = 1; k <= CCN_LOST; k++) {
		cc_nerd(&s, k);
		CHECK(quest_known(&q, 49) && quest_done(&q, 49) == (k == CCN_LOST) && quest_step(&q, 49, &goal) > 0);
		CHECK(k == CCN_LOST || quest_place(&q, goal) == (k == CCN_TOLD ? 1563U : 1014U));
		CHECK(!CC_ALFRED(&s));
	}
	for (k = CCA_READ; k <= CCA_WRITTEN; k++) {
		cc_alfred(&s, k);
		CHECK(quest_known(&q, 51) && quest_done(&q, 51) == (k == CCA_WRITTEN) && CC_NERD(&s) == CCN_LOST);
	}
	s.coins = 0;
	CHECK(cc_shoe_buy(&s) == CCY_NEEDLESS && !quest_known(&q, 50) && !cc_shoe_give(&s));
	cc_shoe_job(&s); CHECK(s.coins == 5 && quest_known(&q, 50) && quest_step(&q, 50, &goal) && quest_place(&q, goal) == CC_SADDLER);
	cc_shoe_job(&s); CHECK(s.coins == 5);		/* once */
	s.coins = 3; CHECK(cc_shoe_buy(&s) == CCY_POOR && s.coins == 3);
	s.coins = 5; CHECK(cc_shoe_buy(&s) == CCY_SOLD && s.coins == 1 && CC_SHOES(&s) == 4 && !CC_LUCKY(&s));
	CHECK(cc_shoe_buy(&s) == CCY_NEEDLESS && !cc_shoe_give(&s));
	CHECK(quest_step(&q, 50, &goal) && quest_place(&q, goal) == 2017 && !quest_done(&q, 50));
	/* the shifts at Grasshoper: never over, whatever else he has done */
	CHECK(!quest_known(&q, 52)); n = quest_sig(&s); s.nerd |= CC_HOPER;
	CHECK(quest_known(&q, 52) && !quest_done(&q, 52) && quest_sig(&s) != n && quest_step(&q, 52, &goal) && quest_place(&q, goal) == CC_GRASSHOPER);
	cc_shoe_put(&s); CHECK(CC_SHOES(&s) == 3 && CC_LUCKY(&s) == 3 && quest_done(&q, 50) && cc_shoe_buy(&s) == CCY_NEEDLESS);
	/* what is used up does not begin again, and what he was told of stays */
	t = s; t.haunt = CCG_PISTOL; t.coins = CC_BATTERY; q.s = &t;
	n = 0; while (n <= QUESTS && strcmp(line[n - (n > 0)], "A dead battery")) n++;
	CHECK(n <= QUESTS && quest_known(&q, (int) n) && !quest_done(&q, (int) n));
	CHECK(cc_battery(&t) == CCY_SOLD && quest_done(&q, (int) n)); t.haunt = CCG_PISTOL; CHECK(quest_done(&q, (int) n));
	t.haunt = 0; t.news[(n - 1) / 8] = (uint8_t) (1 << (n - 1) % 8); CHECK(quest_known(&q, (int) n));
	q.s = &s;
	{	/* each is five percent, whatever he tries */
		CcBeing being;
		CcTurn turn;

		memset(&being, 0, sizeof being); memset(&turn, 0, sizeof turn);
		being.def = 16;
		for (k = CCA_STRIKE; k <= CCA_FLEE; k++) {
			t = s; a = (unsigned) cc_odds(&t, &being, &turn, k);
			for (i = 2; i < 3; i--) {
				n = t.mpmax;
				CHECK(cc_shoe_give(&t) && CC_LUCKY(&t) == (int) i && t.mpmax == n + 1);
				b = (unsigned) cc_odds(&t, &being, &turn, k);
				CHECK(a == b + 5 || a == 95);
				a = b;
			}
			CHECK(!cc_shoe_give(&t) && CC_SHOD(&t) == CCK_SHOD && t.mpmax == s.mpmax + 3);
		}
	}
	/* in any state: who knows a quest and has not done it has a hint, and every goal is a
	 * place that a way leads to */
	for (turns = 0; turns < 60000; turns++) {
		any_state(&s, w, &r, turns % 3 == 0);
		if (turns & 6) memset(s.news, 0, sizeof s.news);	/* what he was told of stays: seldom */
		for (i = 0; i < sizeof met; i++) { r = r * 1664525U + 1013904223U; met[i] = (uint8_t) (turns & 1 ? r >> 16 : r >> 16 & r >> 8); }
		if (turns % 50 == 0) {
			CHECK(lseek(graph, 0, SEEK_SET) == 0);
			for (i = 0; i < w->places; i++) {
				uint16_t m;

				r = r * 1664525U + 1013904223U;
				m = (uint16_t) (r >> 20 & 1 ? CCG_SEEN : 0);
				(void) !write(graph, &m, 2);
			}
		}
		memcpy(q.met, met, sizeof met);
		q.s = &s;
		for (n = 1; n <= QUESTS; n++) {
			if (!quest_known(&q, (int) n)) { if (quest_done(&q, (int) n)) bad++; continue; }
			if (quest_done(&q, (int) n)) continue;
			k = quest_step(&q, (int) n, &goal);
			if (k < 2 * QUESTS || k >= QUEST_LINES || !line[k][0]) { bad++; continue; }
			used[k] = 1;
			if (goal && goal < 8192) goal_of[goal] = 1;
			if (goal && turns % 100 == 0) {
				at = quest_place(&q, goal);
				if (at >= w->places && at != CC_NONE) bad++;
			}
		}
		/* one field changes: when a quest has changed with it, the walk has to see it */
		t = s; f = (uint8_t *) &t;
		r = r * 1664525U + 1013904223U;
		x = (r >> 8) % offsetof(CcState, sum);
		if (x >= offsetof(CcState, steps) && x < offsetof(CcState, steps) + sizeof t.steps) continue;
		if (x >= offsetof(CcState, follow) && x < offsetof(CcState, follow) + 2) continue;
		if (x >= offsetof(CcState, news) && x < offsetof(CcState, news) + sizeof t.news) continue;
		f[x] = (uint8_t) (r >> 24);
		if (t.place >= w->places || quest_sig(&s) != quest_sig(&t)) continue;
		for (n = 1; n <= QUESTS; n++) {
			q.s = &s; a = (unsigned) (quest_known(&q, (int) n) + 2 * quest_done(&q, (int) n));
			k = a == 1 ? quest_step(&q, (int) n, &goal) : 0; if (!k) goal = 0;
			q.s = &t; b = (unsigned) (quest_known(&q, (int) n) + 2 * quest_done(&q, (int) n));
			i = (unsigned) (b == 1 ? quest_step(&q, (int) n, &goal2) : 0); if (!i) goal2 = 0;
			if (a != b || (int) i != k || goal != goal2) {
				if (missed++ < 5) printf("quest %u: byte %u is not in quest_sig\n", n, x);
			}
			moved++;
		}
	}
	CHECK(!bad); CHECK(!missed); CHECK(moved > 100000);
	for (n = 0, i = 2 * QUESTS; i < QUEST_LINES; i++) if (!used[i]) { n++; printf("hint %u is never shown: %s\n", i, line[i]); }
	CHECK(n < 12);
	/* each goal: who is that, and does a way lead there from everywhere on its side? */
	cc_new(&s, w, 7); q.s = &s; s.tour = CCU_SECRET;
	for (goal = 1; goal < 8192; goal++) {
		if (!goal_of[goal]) continue;
		at = quest_place(&q, goal);
		if (at == CC_NONE || at >= w->places) { bad++; printf("goal %d has no place\n", goal); continue; }
		CHECK(way_find(fd, w, at, 1, dist, next));
		for (n = i = 0; i < CC_WILANOW; i++) n += dist[i] == 255;
		if (n > 1) { bad++; printf("goal %d in %u: no way from %u places\n", goal, at, n); }
	}
	CHECK(!bad);
	/* to a person; one who goes about is where he is now */
	for (k = 0; k < 256; k++) if (q.index[k] != CC_NOBODY && (at = quest_person(&q, q.index[k])) != CC_NONE) {
		CHECK(at == CC_DEPOT || at == CC_TARASY || (cc_place(fd, w, at, &p) && (q.index[cc_poi(&s, &p)] == q.index[k] || q.index[p.poi] == q.index[k])));	/* there, or out */
	}
	CHECK(quest_person(&q, 254) == CC_NONE);
	/* who is out for a while still has a place to go to */
	for (n = x = 0, s.steps = 0; s.steps < 23 * 10; s.steps += 23) {
		k = -1; at = quest_home(&q, q.index[CC_DANCER], &k);
		CHECK(at != CC_NONE && cc_place(fd, w, at, &p) && p.poi == CC_DANCER);
		if (k) n++; else x++;
	}
	CHECK(n && x);
	/* the file: only a whole one counts, and it leads there step by step; without papers
	 * no way goes over a border */
	memset(&h, 0, sizeof h);
	CHECK(!way_head(file, w, &h));
	for (k = 0; k < 2; k++) {
		h.goal = 2516; h.places = w->places; h.follow = 46; h.sig = 99;
		CHECK(way_find(fd, w, h.goal, k, dist, next) && way_write(file, &h, next));
		memset(&h, 0, sizeof h);
		CHECK(way_head(file, w, &h) && h.goal == 2516 && h.follow == 46 && h.sig == 99);
		for (n = 0; n < CC_WILANOW; n += 7) {
			for (at = n, turns = 0; turns < 300 && (goal = way_read(file, at)) <= CC_V; turns++) {
				CHECK(cc_place(fd, w, at, &p) && p.out[goal] != CC_NONE && (k || goal != CC_E || p.look != CC_BORDER));
				at = p.out[goal];
			}
			CHECK(goal == WAY_HERE ? at == 2516 : dist[n] == 255);
		}
	}
	h.sig = 5; h.goal = CC_NONE; CHECK(way_write(file, &h, 0) && way_head(file, w, &h) && h.sig == 5 && h.goal == CC_NONE);
	close(texts); close(people); close(graph); close(rats); close(file);
	unlink(tmp); unlink(tmp2); unlink(tmp3);
}

void pong_tests(int *total, int *fails);	/* test_pong.c */

int main(int argc, char **argv)
{
	int w, b, r, g, p, t, n = 0, which = 0, parts = 1;

	if (argc == 11) { which = atoi(argv[9]); parts = atoi(argv[10]); }
	if ((argc != 9 && argc != 11) || parts < 1) return 2;
	w = open(argv[1], O_RDONLY); b = open(argv[2], O_RDONLY);
	r = open(argv[3], O_RDONLY); g = open(argv[4], O_RDONLY);
	p = open(argv[5], O_RDONLY); t = open(argv[6], O_RDONLY);
	if (w < 0 || b < 0 || r < 0 || g < 0 || p < 0 || t < 0) return 2;
	/* WHICH PARTS: some of them, for side by side */
#define PART	if (n++ % parts == which)
	world(w);		/* fills pl[], which the others read */
	PART pieces(w, b, g, p);
	PART { calendar(); beer(); forklift(); quizzes(); belts(); meals(); kiosk(); freecell(); roams(w); halls(); hall(); palace(); cab(); lab(); parliament(); }
	PART { views(w); stretches(w); posts(w); bridge(w); state(w); old_save(); }
	PART { trades(w, t); joyful(w, b, t); }
	PART { crafts(w, b); fights(w, b); spells(w, b); practice(w, b); learning(w); }
	PART { old_places(w, g, p); friends(w, b, r); pinball(); pong_tests(&total, &fails); planes(); }
	PART { names(); people(w, b, open(argv[7], O_RDONLY)); folk(w, open(argv[8], O_RDONLY)); notices(open("notices", O_RDONLY)); toys(); }
	PART {
		CcWorld city;

		CHECK(cc_world(w, &city));
		quests(w, &city);
		masks(w, g, p);
	}
#undef PART
	printf("%d checks, %d failed\n", total, fails);
	return fails != 0;
}
