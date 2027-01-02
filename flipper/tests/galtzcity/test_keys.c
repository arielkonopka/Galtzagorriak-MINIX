/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests of the keys of Galtzagorriak: the real scenes, gui.c and pieces,
 * with buttons and a clock from a script (fakedev.h).  A key that belongs to
 * what was on the screen before must not act on what is there now.
 */
#define FAKEDEV_ITSELF
#include "labcore.h"
#include "fakedev.h"
#include "sphinxcore.h"
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include "barcore.h"
#include "freecore.h"
#include "gui.h"
#include "loti.h"
#include "piece.h"
#include "questcore.h"
#include "waycore.h"
#include "view.h"
#include "arcadecore.h"

static int total, fails;
#define CHECK(c) do { total++; if (!(c)) { fails++; \
	printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

extern int (*const native[])(PieceEnv *);
int piece_run(const Piece *g, PieceEnv *e) { return native[g->n](e); }

int main_walk(void), main_fight(void), main_talk(void), main_bag(void),
	main_tale(void), main_bar(void), main_room(void), main_janusz(void),
	main_map(void), main_pin(void), main_valutor(void),
	main_hall(void), main_local(void), main_gong(void), main_cab(void), main_lab(void), main_parl(void), main_sphinx(void), main_people(void), main_plan(void), main_haunt(void), main_booth(void), main_milk(void), main_mall(void), main_pub(void), main_quests(void), main_sign(void), main_arcade(void), main_snail(void);
static int (*const scene[CCS_SCENES])(void) = { main_walk, main_fight, main_talk,
	main_bag, main_tale, main_bar, main_room, main_janusz, main_map, main_pin, main_valutor,
	main_hall, main_local, main_gong, main_cab, main_lab, main_parl, main_sphinx, main_people, main_plan, main_haunt, main_booth, main_milk, main_mall, main_pub, main_quests, main_sign, main_arcade, main_snail };
int fake_quests;

/*---- the script ----------------------------------------------------------*/
#define START	6000			/* ticks: a scene begins; up for 100 s */
#define NOTHING	0xFF			/* a read that ends empty: an alert came */
typedef struct { long at; unsigned char key, down; } Event;
static Event ev[1400];
static int evs, got;
static long now;
static int frame_ticks;			/* what it costs to draw a frame */

static void event(long at, int key, int down)
{
	ev[evs].at = START + at; ev[evs].key = (unsigned char) key;
	ev[evs++].down = (unsigned char) down;
}

static void tap(long at, int key) { event(at, key, 1); event(at + 6, key, 0); }
/* His things: into the inventory, or into what he knows; the time after it. */
static long into(int knows)
{
	long at = 20;
	int i;

	for (i = 0; i < 3 + knows; i++) tap(at += 10, KEY_DOWN);
	tap(at += 10, KEY_OK);
	return at;
}
/* An alert: the waiting read ends empty, and an empty event when it goes. */
static void alert(long at) { event(at, NOTHING, 0); event(at + 300, 0, 0); }

/*---- how a run ended -----------------------------------------------------*/
enum { WAITS, QUITS, BECOMES, HOPS };	/* for a key, the game ends, another scene, the same through lotihop */
typedef struct {
	int end;
	CcState s;
	unsigned char lcd[GUI_W * GUI_H / 8];
	int buzz, buzzes;		/* the last one, ms; how many */
} Run;
static Run *run, last;

static void over(int end)
{
	run->end = end;
	run->s = L.s;
	_exit(0);
}

/*---- the card, the buttons and the clock ---------------------------------*/
enum { LCD = 900, BUTTONS, BUTTONS_NB, VIBRO };
static const char *sound;		/* sound.conf, or 0: no such file */
static char home[] = "/tmp/lotiXXXXXX";
static int full;			/* a card that takes nothing more */
static const char *source;		/* src/lib/galtzcity */

int fake_open(const char *name, int flags, int mode)
{
	char path[200];
	const char *file = strrchr(name, '/') + 1;

	if (!strcmp(name, "/dev/lcd")) return LCD;
	if (!strcmp(name, "/dev/buttons")) return flags & O_NONBLOCK ? BUTTONS_NB : BUTTONS;
	if (!strcmp(name, "/dev/vibro")) return VIBRO;
	if (!strncmp(name, "/dev/", 5)) return -1;
	if (!strcmp(name, "/etc/flipper/sound.conf")) {
		int p[2];

		if (!sound || pipe(p) < 0) return -1;
		(void) !write(p[1], sound, strlen(sound));
		(close)(p[1]);
		return p[0];
	}
	if (!strncmp(name, "/home/", 6)) snprintf(path, sizeof path, "%s/%s", home, file);
	else if (!strcmp(file, "world")) snprintf(path, sizeof path, "%s/warsaw.world", source);
	else if (!strcmp(file, "apple.pbm") || !strcmp(file, "map.pbm") || !strcmp(file, "praga.pbm") || !strcmp(file, "wilanow.pbm")) snprintf(path, sizeof path, "%s/%s", source, file);
	else snprintf(path, sizeof path, "%s", file);
	if (full && !strncmp(name, "/home/", 6)) flags = O_RDONLY;
	return open(path, flags, mode);
}

/* loti_scene closes whatever may be open: leave the test's own alone. */
int fake_close(int fd) { (void) fd; return 0; }

int fake_read(int fd, void *to, unsigned n)
{
	unsigned char *b = to;

	if (fd != BUTTONS) return (int) read(fd, to, n);
	if (got == evs) over(WAITS);
	if (ev[got].at > now) now = ev[got].at;
	b[0] = ev[got].key; b[1] = ev[got].down;
	return ev[got++].key == NOTHING ? 0 : 2;
}

int fake_write(int fd, const void *from, unsigned n)
{
	if (fd == VIBRO) {
		run->buzz = atoi(from); run->buzzes++;
		return (int) n;
	}
	if (fd != LCD) return (int) write(fd, from, n);
	memcpy(run->lcd, from, n);
	now += frame_ticks;
	return (int) n;
}

int fake_poll(struct pollfd *p, int n, int ms)
{
	long end = now + (ms * 60L + 999) / 1000;

	if (n && got < evs && (ms < 0 || ev[got].at <= end)) {
		if (ev[got].at > now) now = ev[got].at;
		p->revents = POLLIN;
		return 1;
	}
	/* nobody will press anything: at the last kiosk the game only waits for its hours */
	if (ms < 0 || (ms >= 5000 && got == evs)) over(WAITS);
	now = end;
	return 0;
}

long fake_times(struct tms *t) { (void) t; return now; }
time_t fake_time(time_t *t) { if (t) *t = 1000000000 + (now - START) / 60; return 1000000000 + (now - START) / 60; }
int fake_unlink(const char *name)
{
	char path[200];

	if (strncmp(name, "/home/", 6)) return -1;
	snprintf(path, sizeof path, "%s/%s", home, strrchr(name, '/') + 1);
	return (unlink)(path);
}
static int stuck;			/* nor for that one */
static int cramped;			/* no room for a scene, only for the small program in between */
int fake_exec(const char *name)
{
	if (stuck) return -1;
	if (cramped && !strstr(name, "/lotihop")) return -1;
	over(cramped ? HOPS : BECOMES);
	return -1;
}
void fake_exit(int code) { over(code ? 99 : QUITS); }

/*--------------------------------------------------------------------------*/
static CcWorld world;

/* The hx and hy of a script are those of a small place: hy 0 is beside who lives
 * there, 1 under them, 2 on the road, 4 at the lower edge, hx 0 and 14 at the sides.
 * Here they are in this one. */
static CcPlace here;
static void fit(int place, int *hx, int *hy)
{
	char path[200];
	Street v;
	int fd;

	snprintf(path, sizeof path, "%s/warsaw.world", source);
	fd = open(path, O_RDONLY);
	CHECK(cc_place(fd, &world, (unsigned) place, &here));
	(close)(fd);
	view_make(&here, (unsigned) place, 0, v);
	if (view_h > VIEW_H) *hy = *hy == 0 ? 2 * VIEW_UP : *hy == 1 ? 2 * VIEW_UP + 1 : *hy == 2 ? VIEW_MID : *hy == 3 ? 2 * VIEW_LOW : 2 * view_h - 2;
	*hx = *hx == 0 ? 0 : *hx == 14 ? 2 * view_w - 2 : *hx + 2 * VIEW_LEFT;
}

static void state(CcState *s, int place, int hx, int hy, int now_playing)
{
	cc_new(s, &world, 9);
	s->place = s->from = (uint16_t) place;
	s->hx = (uint8_t) hx; s->hy = (uint8_t) hy;
	s->scene = (uint8_t) now_playing;
	s->remote = 1;			/* no sewer: the dice are for the rest */
	if (now_playing == CCS_WALK && hx < 15 && hy < 5) {
		fit(place, &hx, &hy);
		s->hx = (uint8_t) hx; s->hy = (uint8_t) hy;
	}
}

/* Play the saved scene with the script, as a program of its own; then the
 * script is empty again. */
static void (*instead)(void);		/* not the scene that the state says */
static const Run *play(CcState *s)
{
	char path[200];
	int fd, status;

	snprintf(path, sizeof path, "%s/state", home);
	fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0600);
	CHECK(fd >= 0 && cc_save(fd, s));
	close(fd);
	memset(run, 0, sizeof *run);
	run->end = -1;
	fflush(stdout);
	if (fork() == 0) {
		now = START; got = 0;
		if (instead) instead(); else scene[s->scene]();
		over(98);
	}
	wait(&status);
	CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
	evs = 0;
	last = *run;
	last.s.turn = last.s.sum = 0;
	return &last;
}

/*---- a question ----------------------------------------------------------*/
static void questions(void)
{
	static const int how[][2] = { { 6, 3 }, { 6, 0 }, { 6, 20 }, { 40, 3 }, { 90, 3 } };
	CcState s;
	const Run *r;
	int i;

	for (i = 0; i < 5; i++) {
		frame_ticks = how[i][1];
		/* Sebastian, in Zelazna: Loti walks east into his question */
		state(&s, 799, 14, 2, CCS_WALK); s.dollars = 1;
		event(100, KEY_RIGHT, 1); event(100 + how[i][0], KEY_RIGHT, 0);
		r = play(&s);
		CHECK(r->end == WAITS && r->s.place == 719);
		CHECK(r->s.hp == 20 && r->s.dollars == 1 && !r->s.calm);
		/* one more tap on the way, before the question can be read */
		event(100, KEY_RIGHT, 1); event(106, KEY_RIGHT, 0);
		event(107, KEY_RIGHT, 1); event(108, KEY_RIGHT, 0);
		r = play(&s);
		CHECK(frame_ticks < 20 || (r->s.hp == 20 && r->s.dollars == 1 && !r->s.calm));
		/* and then the answers */
		event(100, KEY_RIGHT, 1); event(100 + how[i][0], KEY_RIGHT, 0); tap(600, KEY_LEFT);
		r = play(&s); CHECK(r->s.hp == 20 && r->s.dollars == 0 && r->s.calm);
		event(100, KEY_RIGHT, 1); event(100 + how[i][0], KEY_RIGHT, 0); tap(600, KEY_RIGHT);
		r = play(&s); CHECK(r->s.hp == 10 && r->s.dollars == 1 && !r->s.calm);
		event(100, KEY_RIGHT, 1); event(100 + how[i][0], KEY_RIGHT, 0); alert(500); tap(1000, KEY_BACK);
		r = play(&s); CHECK(r->s.hp == 20 && r->s.dollars == 1 && !r->s.calm);
		/* the tram stop, from the right: Left would buy the ride */
		state(&s, 635, 14, 0, CCS_WALK); s.dollars = 1;
		event(100, KEY_LEFT, 1); event(100 + how[i][0], KEY_LEFT, 0);
		r = play(&s);
		CHECK(r->end == WAITS && r->s.place == 635 && r->s.dollars == 1 && !r->s.tram);
		event(100, KEY_LEFT, 1); event(100 + how[i][0], KEY_LEFT, 0); tap(600, KEY_LEFT);
		r = play(&s); CHECK(r->s.dollars == 0 && r->s.tram);
	}
	frame_ticks = 3;
}

/*---- a program begins ----------------------------------------------------*/
static void begins(void)
{
	static const unsigned char key[] = { KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_OK, KEY_BACK };
	CcState s;
	Run plain, a;
	const Run *r;
	enum { CC_BATPIT_AT = 1563 };
	int n, i, local = CC_WILANOW, fd;
	char path[300];
	CcPlace p;

	snprintf(path, sizeof path, "%s/warsaw.world", source);
	fd = open(path, O_RDONLY);
	while (cc_place(fd, &world, (unsigned) local, &p) && (p.poi < CC_LOCAL || p.poi >= CC_SECRET)) local++;
	close(fd);
	for (n = 0; n < CCS_SCENES + 1; n++) {
		/* the last one is the dance; the knight's hall is CCS_ROOM */
		state(&s, n == CCS_SCENES ? 1779 : n == CCS_ROOM ? 2017 : n == CCS_HALL ? 18 : n == CCS_LOCAL ? local : n == CCS_CULTURE ? 520 : n == CCS_CAB ? 439 : n == CCS_LAB ? 366 : n == CCS_PARL ? 2516 : n == CCS_SPHINX ? 862 : n == CCS_HAUNT ? 998 : n == CCS_BOOTH ? 1252 : n == CCS_MILK ? 1256 : n == CCS_MALL ? CC_TARASY : n == CCS_PUB ? 1326 : n == CCS_SIGN ? 2473 : n == CCS_ARCADE ? CC_ARCADE : n == CCS_SNAIL ? 900 : n == CCS_BAR ? CC_BATPIT_AT : 799, 8, 2,
		      n == CCS_SCENES ? CCS_ROOM : n);
		s.being = n == CCS_TALK ? CC_GULIK : 0; s.foe_hp = 5;
		s.coins = 3; s.quest = CCQ_DIPLOMA; s.mapped = 1; s.cab = CCX_REMOTE; s.george = CCY_OUT | CCY_LAB; s.booths[1] = 1;
		for (i = 0; i < 3; i++) (void) CC_PUT(&s, CCI_WINE);
		(void) play(&s);		/* whom he meets there is new only once */
		plain = *play(&s);
		CHECK(plain.end == WAITS);
		for (i = 0; i < 6; i++) {
			event(4, key[i], 0);		/* only its release */
			r = play(&s); CHECK(!memcmp(&plain, r, sizeof plain));
			event(-9, key[i], 1); event(-3, key[i], 0);	/* while it was read */
			r = play(&s); CHECK(!memcmp(&plain, r, sizeof plain));
			event(2, key[i], 1); event(3, key[i], 0);	/* while it was drawn */
			r = play(&s); CHECK(!memcmp(&plain, r, sizeof plain));
			if (n == CCS_WALK || n == CCS_SCENES) {
				if (i < 4) continue;	/* a held arrow walks on */
			}
			if (i > 1 || n == CCS_ROOM || n == CCS_TALK || n == CCS_TALE) {
				event(-9, key[i], 1); event(9, key[i], 0);
				r = play(&s); CHECK(!memcmp(&plain, r, sizeof plain));
			}
		}
	}
	/* the map: Back leaves it at once, also after it stopped blinking */
	for (i = 0; i < 2; i++) {
		state(&s, 799, 8, 2, CCS_MAP); s.mapped = 1;
		tap(i == 0 ? 100 : 400L * 60, KEY_BACK);
		r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_BAG);
	}
	/* its two sheets: Praga is to the right of the centre */
	{
		Run b;

		state(&s, 799, 8, 2, CCS_MAP); s.mapped = 1;
		a = *play(&s);
		tap(100, KEY_LEFT); r = play(&s); CHECK(!memcmp(a.lcd, r->lcd, sizeof a.lcd));
		tap(100, KEY_RIGHT); b = *play(&s); CHECK(memcmp(a.lcd, b.lcd, sizeof a.lcd));
		tap(100, KEY_RIGHT); tap(3000, KEY_LEFT);
		r = play(&s); CHECK(r->end == WAITS && !memcmp(a.lcd, r->lcd, sizeof a.lcd));
		tap(100, KEY_RIGHT); tap(200, KEY_BACK);
		r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_BAG);
		state(&s, CC_PRAGA + 40, 8, 2, CCS_MAP); s.mapped = 1;	/* begins with his own */
		a = *play(&s);
		tap(100, KEY_RIGHT); r = play(&s); CHECK(!memcmp(a.lcd, r->lcd, sizeof a.lcd));
		/* Wilanow has its own, once he is there */
		state(&s, CC_WILANOW, 8, 2, CCS_MAP); s.mapped = 1;
		b = *play(&s); CHECK(b.end == WAITS && memcmp(a.lcd, b.lcd, sizeof a.lcd));
		tap(100, KEY_RIGHT); r = play(&s); CHECK(!memcmp(b.lcd, r->lcd, sizeof b.lcd));
		tap(100, KEY_LEFT); r = play(&s); CHECK(memcmp(b.lcd, r->lcd, sizeof b.lcd));
		tap(100, KEY_LEFT); tap(3000, KEY_RIGHT);
		r = play(&s); CHECK(!memcmp(b.lcd, r->lcd, sizeof b.lcd));
	}
	/* into the tram at 5, 0, yes, and past what is said: he is there, and back in the street */
	state(&s, CC_DEPOT, 10, 1, CCS_WALK); s.tour = CCU_SECRET; s.seed = 23;	/* nobody meets him */
	tap(400, KEY_UP); tap(800, KEY_LEFT); tap(1200, KEY_OK); tap(1600, KEY_OK); tap(2000, KEY_BACK);
	r = play(&s); CHECK(r->end == QUITS && r->s.place == CC_WILANOW && r->s.from == CC_DEPOT);
	/* the mirror turns back when he leaves a place, by tram too */
	s.round |= CCO_MIRROR | CCO_TURNED; s.absurd = 0; s.formal = 5;
	tap(400, KEY_UP); tap(800, KEY_LEFT); tap(1200, KEY_OK); tap(1600, KEY_OK); tap(2000, KEY_BACK);
	r = play(&s); CHECK(r->s.place == CC_WILANOW && !(r->s.round & CCO_TURNED) && r->s.absurd == 5 && r->s.formal == 0);
	s.round &= (uint8_t) ~(CCO_MIRROR | CCO_TURNED); s.absurd = s.formal = 0;
	s.tour = 0;
	tap(400, KEY_UP); tap(800, KEY_LEFT); tap(1200, KEY_BACK);
	r = play(&s); CHECK(r->end == QUITS && r->s.place == CC_DEPOT);
	/* through a door and out again; five pebbles for what is first there */
	state(&s, local, 10, 1, CCS_WALK); tap(400, KEY_UP);
	r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_LOCAL);
	state(&s, local, 12, 1, CCS_WALK); tap(400, KEY_UP); tap(800, KEY_BACK);	/* the house beside it */
	r = play(&s); CHECK(r->end == QUITS && r->s.scene == CCS_WALK);
	state(&s, local, 10, 1, CCS_LOCAL); s.pebbles = 7; s.hp = s.mp = s.venom = 1;
	tap(100, KEY_OK); tap(500, KEY_OK); tap(900, KEY_BACK);
	r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.pebbles == 2);
	/* the palace: from the door to the lift, with it to the top, and out by Back */
	state(&s, 520, 10, 1, CCS_CULTURE);
	for (i = 0; i < 5; i++) tap(100 + 20 * i, KEY_UP);
	for (i = 0; i < 33; i++) tap(300 + 20 * i, KEY_UP);
	tap(1000, KEY_OK); a = *play(&s); CHECK(a.end == WAITS);
	/* to King Gong, and no to him */
	for (i = 0; i < 4; i++) {
		for (n = 0; n < 5; n++) tap(100 + 20 * n, KEY_UP);
		for (n = 0; n < 33; n++) tap(300 + 20 * n, KEY_UP);
		tap(1000, KEY_OK); tap(1050, KEY_DOWN);
		for (n = 0; n < 3; n++) tap(1100 + 20 * n, KEY_RIGHT);
		if (i == 0) { r = play(&s); CHECK(r->end == WAITS); plain = *r; continue; }	/* he speaks */
		tap(1300, KEY_OK); tap(1400, i == 1 ? KEY_RIGHT : KEY_LEFT);
		if (i > 1) tap(1500, KEY_OK);		/* the rules */
		if (i == 2) tap(1600, KEY_BACK);
		if (i == 3) tap(7000, KEY_OK);		/* who only looks on loses */
		tap(8000, KEY_BACK);
		r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.place == 520 && !cc_owns(&r->s, CC_STRENGTH));
	}
	/* down: no, and he stays; yes, and the devil has him in the end, once */
	for (i = 0; i < 2; i++) {
		state(&s, 520, 10, 1, CCS_CULTURE); s.coins = 7; s.hp = 20;
		for (n = 0; n < 2; n++) tap(60 + 20 * n, KEY_UP);
		for (n = 0; n < 5; n++) tap(100 + 20 * n, KEY_LEFT);
		tap(220, KEY_UP); tap(240, KEY_UP); tap(300, i ? KEY_LEFT : KEY_RIGHT);
		if (i) { tap(400, KEY_OK); tap(450, KEY_RIGHT); }
		for (n = 0; i && n < 22; n++) tap(500 + 20 * n, KEY_RIGHT);
		if (i) tap(1000, KEY_OK);
		tap(1100, KEY_BACK);
		r = play(&s); CHECK(r->end == BECOMES && r->s.hp == (i ? 10 : 20) && r->s.coins == (i ? 2 : 7) && !r->s.alone);
	}
	/* or he hears of the May Day march: gone for good, and the safe is safe */
	for (i = 0; i < 2; i++) {
		state(&s, 520, 10, 1, CCS_CULTURE); s.coins = 7; s.hp = 20; s.alone = i ? CCA_MARCH : 0;
		for (n = 0; n < 2; n++) tap(60 + 20 * n, KEY_UP);
		for (n = 0; n < 5; n++) tap(100 + 20 * n, KEY_LEFT);
		tap(220, KEY_UP); tap(240, KEY_UP);
		if (i == 0) { tap(300, KEY_LEFT); tap(400, KEY_OK); tap(450, KEY_LEFT); tap(500, KEY_OK); }
		tap(600, KEY_OK);			/* the sun; or the flag on the stairs */
		for (n = 0; n < 3; n++) tap(700 + 20 * n, KEY_DOWN);
		for (n = 0; n < 22; n++) tap(800 + 20 * n, KEY_RIGHT);
		tap(1300, KEY_UP); tap(1320, KEY_UP);
		for (n = 0; n < 3; n++) tap(1340 + 20 * n, KEY_RIGHT);
		tap(1500, KEY_OK); tap(1600, KEY_BACK);
		r = play(&s); CHECK(r->end == BECOMES && r->s.hp == 20 && r->s.coins == 12 && r->s.alone == CCA_MARCH && r->s.tour & CCU_SAFE);
	}
	/* the cab: pay the fare, put the crystal in and fly to the forge */
	for (i = 0; i < 2; i++) {
		state(&s, 439, 10, 1, CCS_CAB);
		s.cab = CCX_REMOTE | CCX_OPEN | CCX_CRYSTAL; s.fare = 3; s.zogg = CCO_GROWN; s.dollars = (uint8_t) i; s.coins = 1;
		for (n = 0; n < 2; n++) tap(100 + 20 * n, KEY_UP);
		for (n = 0; n < 8; n++) tap(200 + 20 * n, KEY_RIGHT);	/* to the passenger */
		if (i == 0) {			/* no dollar */
			tap(400, KEY_OK); tap(500, KEY_BACK);
			r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.place == 439 && r->s.fare == 3);
			continue;
		}
		tap(400, KEY_LEFT); tap(450, KEY_OK); tap(500, KEY_OK);
		for (n = 0; n < 10; n++) tap(600 + 20 * n, KEY_LEFT);
		tap(900, KEY_UP); tap(920, KEY_UP);		/* the wheel */
		tap(1000, KEY_OK); tap(1100, KEY_LEFT); tap(1200, KEY_OK); tap(1300, KEY_LEFT); tap(1400, KEY_OK);
		r = play(&s);
		CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.fare == CC_PAID && r->s.coins == 6 && !r->s.dollars);
		CHECK(r->s.cab == (CCX_REMOTE | CCX_OPEN | CCX_FUEL | CCX_WHEEL) && r->s.place != 439 && r->s.from == 439);
	}
	/* George's lock: 21 moves of its bolts, then the blaster and the device */
	{
		static const char way[] = "131215121312141213121";
		long at = 500;
		int cur = 0, in[6] = { 0, 1, 1, 1, 1, 1 }, moves = 0;

		state(&s, 366, 10, 1, CCS_LAB); s.george = CCY_OUT; s.zogg = CCO_GROWN; s.lock = 0;
		tap(200, KEY_OK); tap(300, KEY_OK);		/* what is written there; and it is shut */
		tap(400, KEY_OK);
		for (i = 0; way[i]; i++) {
			n = LAB_BOLTS - (way[i] - '0');		/* where it is from the left */
			for (; cur < n; cur++) tap(at += 20, KEY_RIGHT);
			for (; cur > n; cur--) tap(at += 20, KEY_LEFT);
			tap(at += 20, in[way[i] - '0'] ? KEY_UP : KEY_DOWN);
			in[way[i] - '0'] ^= 1;
			moves++;
		}
		CHECK(moves == 21);
		tap(at += 40, KEY_OK); tap(at += 60, KEY_OK);	/* open; the first look */
		tap(at += 60, KEY_OK);
		for (n = 0; n < 6; n++) tap(at += 20, KEY_LEFT);
		tap(at += 20, KEY_DOWN); tap(at += 20, KEY_DOWN); tap(at += 20, KEY_LEFT);
		tap(at += 60, KEY_OK); tap(at += 60, KEY_BACK);
		r = play(&s);
		CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && (r->s.lock & LAB_OUT) == LAB_OUT);
		CHECK(r->s.george == (CCY_OUT | CCY_LAB | CCY_BLASTER));
		/* Back leaves the bolts as they are */
		state(&s, 366, 10, 1, CCS_LAB); s.george = CCY_OUT; s.lock = 4 << 5;
		tap(200, KEY_UP); tap(300, KEY_BACK);
		r = play(&s); CHECK(r->end == BECOMES && r->s.lock == (4 << 5 | 1) && r->s.george == CCY_OUT);
	}
	/* the Animal Parliament: the fifth bench, the loaf, a nod */
	{
		static const int keys[] = { KEY_UP, KEY_UP, KEY_LEFT, KEY_LEFT, KEY_LEFT, KEY_LEFT, KEY_DOWN, KEY_OK, KEY_LEFT, KEY_OK,
			KEY_UP, KEY_UP, KEY_UP, KEY_RIGHT, KEY_RIGHT, KEY_UP, KEY_UP, KEY_LEFT, KEY_OK,
			KEY_RIGHT, KEY_RIGHT, KEY_UP, KEY_UP, KEY_UP, KEY_LEFT, KEY_OK, KEY_OK, KEY_OK, KEY_BACK };

		state(&s, 2516, 10, 1, CCS_PARL); s.formal = 0;
		(void) CC_PUT(&s, CCI_BREAD);
		for (i = 0; i < (int) (sizeof keys / sizeof keys[0]); i++) tap(200 + 60 * i, keys[i]);
		r = play(&s);
		CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.house == (CCP_FLOOR | CCP_AYE));
		CHECK(!r->s.pack[CCI_BREAD] && r->s.formal == 1);
	}
	/* the Sphinx: up beside her, left into her; think, then a right or a wrong word */
	for (i = 0; i < 6; i++) {
		int row;

		state(&s, 862, 10, 1, CCS_SPHINX); s.hp = 3; s.cast = (uint8_t) i;
		s.sphinx = i == 5 ? 0 : (uint8_t) (4 * i + 1);
		for (row = 0; sphinx_row(&s, row) != (i & 1); row++) ;
		n = 200;
		tap(n, KEY_UP); tap(n += 50, KEY_UP); tap(n += 50, KEY_LEFT); tap(n += 50, KEY_LEFT);
		if (i == 5) { tap(n += 60, KEY_OK); tap(n += 60, KEY_OK); }
		tap(n += 60, KEY_OK);
		if (i == 5) tap(n += 60, KEY_BACK);
		else for (; row > 0; row--) tap(n += 60, KEY_DOWN);
		tap(n += 60, KEY_OK);
		for (row = 0; row < (i < 5 && !(i & 1) ? 3 : i < 5); row++) tap(n += 60, KEY_OK);
		tap(n += 60, KEY_BACK);
		r = play(&s);
		CHECK(r->end == BECOMES && r->s.scene == CCS_WALK);
		if (i == 5) CHECK((r->s.sphinx & CCR_RIDDLE) && !(r->s.sphinx & ~CCR_RIDDLE));
		else CHECK(r->s.sphinx == (s.sphinx | CCR_OVER | (i & 1 ? 0 : CCR_ORANGE | CCR_PITA)));
	}
	/* the pita is eaten, the orange stays */
	state(&s, 799, 8, 2, CCS_BAG); s.sphinx = 1 | CCR_OVER | CCR_ORANGE | CCR_PITA; s.hp = 1; s.joy = 0; s.euros = 0;
	s.absurd = s.formal = s.curious = 0;
	(void) into(0); tap(150, KEY_UP); tap(175, KEY_UP); tap(250, KEY_OK); tap(350, KEY_OK); tap(450, KEY_BACK); tap(550, KEY_BACK);
	r = play(&s); CHECK(r->end == BECOMES && r->s.sphinx == (1 | CCR_OVER | CCR_ORANGE) && r->s.hp == r->s.hpmax);
	/* the end of a world: only Left and then Right, and he keeps all but the crystal */
	for (i = 0; i < 4; i++) {
		state(&s, 799, 8, 2, CCS_BAG); s.george = CCY_DEVICE; s.cab = i == 3 ? 0 : CCX_CRYSTAL | CCX_REMOTE;
		s.joy = 0; s.hp = 7; s.coins = 9; s.immortal = 0; s.euros = 0;
		(void) into(0); tap(200, KEY_UP); tap(300, KEY_OK);
		if (i < 3) { tap(400, i ? KEY_LEFT : KEY_RIGHT); if (i) tap(500, i == 1 ? KEY_LEFT : KEY_RIGHT); }
		for (n = 0; n < 5; n++) tap(700 + 100 * n, KEY_OK);
		r = play(&s);
		if (i == 2) CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.george == (CCY_DEVICE | CCY_DOOM) &&
				  r->s.cab == CCX_REMOTE && r->s.place == 1905 && r->s.hp == 7 && r->s.coins == 9);
		else CHECK(!(r->s.george & CCY_DOOM) && r->s.place == 799 && r->s.cab == s.cab);
	}
	/* the long break: the fight is over, for 3 magic, and he is where he was */
	state(&s, 799, 8, 2, CCS_FIGHT); s.being = 1; s.foe_hp = 5; s.worn[0] = CC_BREAK; s.mp = 9; s.joy = 0; s.stands = 3;
	tap(50, KEY_UP); tap(100, KEY_UP); tap(200, KEY_OK); tap(300, KEY_OK); tap(500, KEY_OK);
	r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.place == 799 && !r->s.stands && r->s.mp == 6 && r->s.hp == s.hp);
	/* a rat has carried him home: there is a teacher for that */
	state(&s, 1905, 8, 2, CCS_TALE); s.tale = CCT_DOWN; s.school = 0;
	for (n = 0; n < 4; n++) tap(100 + 100 * n, KEY_OK);
	r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.school == CCN_DOWN);
	/* a thing left behind is remembered */
	state(&s, 799, 8, 2, CCS_BAG); s.left = 0; (void) CC_PUT(&s, CCI_CAMERA);
	(void) into(0); tap(200, KEY_LEFT); tap(300, KEY_BACK); tap(400, KEY_BACK);
	r = play(&s); CHECK(r->end == BECOMES && r->s.packed == s.packed - 1 && r->s.left == CCI_CAMERA + 1);
	/* the remote in the mud: walked into, and it is his */
	state(&s, 388, 8, 1, CCS_WALK); s.remote = 388;
	tap(100, KEY_UP); tap(120, KEY_RIGHT); tap(140, KEY_UP); tap(200, KEY_OK); tap(300, KEY_BACK);
	r = play(&s); CHECK(r->s.cab == (CCX_BLIP | CCX_REMOTE));
	/* each press of Up takes a stair, also at once: asked again after a no, and
	 * out of the cellar before the devil comes; a held one takes only one */
	for (i = 0; i < 3; i++) {
		state(&s, 520, 10, 1, CCS_CULTURE); s.coins = 7; s.hp = 20;
		for (n = 0; n < 2; n++) tap(60 + 20 * n, KEY_UP);
		for (n = 0; n < 5; n++) tap(100 + 20 * n, KEY_LEFT);
		tap(220, KEY_UP); tap(240, KEY_UP); tap(300, i == 2 ? KEY_LEFT : KEY_RIGHT);
		if (i == 2) { tap(400, KEY_OK); tap(450, KEY_RIGHT); }
		if (i) tap(500, KEY_UP);
		if (i == 1) { plain = *play(&s); CHECK(memcmp(plain.lcd, a.lcd, sizeof a.lcd));	/* he is asked */
			state(&s, 520, 10, 1, CCS_CULTURE); s.coins = 7; s.hp = 20;
			for (n = 0; n < 2; n++) tap(60 + 20 * n, KEY_UP);
			for (n = 0; n < 5; n++) tap(100 + 20 * n, KEY_LEFT);
			tap(220, KEY_UP); tap(240, KEY_UP); tap(300, KEY_RIGHT); tap(500, KEY_UP); tap(600, KEY_RIGHT); }
		r = play(&s); CHECK(r->end == WAITS);
		if (i < 2) a = *r;
		else CHECK(!memcmp(r->lcd, a.lcd, sizeof a.lcd));	/* in the hall again */
	}
	for (i = 0; i < 2; i++) {
		state(&s, 520, 10, 1, CCS_CULTURE);
		for (n = 0; n < 2; n++) tap(60 + 20 * n, KEY_UP);
		for (n = 0; n < 5; n++) tap(100 + 20 * n, KEY_RIGHT);
		tap(220, KEY_UP);
		if (i) event(240, KEY_UP, 1); else tap(240, KEY_UP);
		if (i) event(600, KEY_UP, 0);
		r = play(&s); CHECK(r->end == WAITS);
		if (i == 0) a = *r; else CHECK(!memcmp(r->lcd, a.lcd, GUI_W));	/* Floor 1 */
	}
	/* Super Strength: two steps in one, but it does not carry him out of the place */
	state(&s, 799, 8, 2, CCS_WALK); s.worn[0] = CC_STRENGTH;
	tap(400, KEY_RIGHT); tap(500, KEY_BACK);
	r = play(&s); CHECK(r->end == QUITS && r->s.hx == 10 && r->s.place == 799);
	state(&s, 799, 13, 2, CCS_WALK); s.worn[0] = CC_STRENGTH;
	tap(400, KEY_RIGHT); tap(500, KEY_BACK);
	r = play(&s); CHECK(r->end == QUITS && r->s.hx == 14 && r->s.place == 799);
	/* an alert takes the release of a held arrow: Back still leaves the map */
	state(&s, 799, 8, 2, CCS_MAP); s.mapped = 1;
	event(100, KEY_LEFT, 1); event(400, 0, 0); tap(500, KEY_BACK);
	r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_BAG);
	state(&s, 799, 8, 2, CCS_WALK);
	event(-9, KEY_RIGHT, 1); event(29, KEY_RIGHT, 0); tap(100, KEY_BACK);
	r = play(&s); CHECK(r->end == QUITS && r->s.hx > 8);
	/* an alert takes the release of a held arrow: Loti stops when it goes,
	 * and the next key is a click again */
	state(&s, 799, 2, 2, CCS_WALK);
	event(10, KEY_RIGHT, 1); event(40, 0, 0); tap(100, KEY_BACK);
	r = play(&s); CHECK(r->end == QUITS && r->s.place == 799 && r->s.hx < 8);
}

/*---- the ways out of a place ---------------------------------------------*/
static int dark(const Run *r, int x, int y) { return r->lcd[y / 8 * GUI_W + x] >> (y % 8) & 1; }

/* The ground at x, y of the picture, from the tiles. */
static int ground(Street v, int x, int y, int hx)
{
	unsigned char b[32];
	int t, col, row, size = here.size;

	x += view_side(hx); y += view_top(VIEW_MID);
	col = x / 16; row = (y - 7) / 16;
	t = v[row][col];
	if (view_h > VIEW_H && (t == V_ROAD || t == V_GRASS)) {
		if (size == CC_ROUND_S && col > 1 && col < 6 && row > 1 && row < 6) t = V_ROUND + 4 * (row - 2) + col - 2;
		else if (size == CC_ROUND_L && col > 1 && col < 14 && row > 1 && row < 14) t = V_RING + 12 * (row - 2) + col - 2;
		else if (t == V_ROAD) t = V_ROAD_N + (row == VIEW_WAY);
	}
	int fd = open("tiles", O_RDONLY);

	CHECK(fd >= 0 && lseek(fd, 32L * t, SEEK_SET) >= 0 && read(fd, b, 32) == 32);
	close(fd);
	return b[(y - 7) % 16 * 2 + x / 8 % 2] >> (7 - x % 8) & 1;
}

/* At the edge d of the screen: 1 a triangle of the other colour than most of the
 * ground, with a rim; 0 the ground; else -1. */
static int marked(const Run *r, Street v, int d)
{
	int j, w, x, y, n = 0, on = 0, same = 0, most = 0, pass;

	for (pass = 0; pass < 2; pass++) for (j = 0; j < 6; j++)
		for (w = -j; w <= j; w++) {
			x = d == CC_W ? j : d == CC_E ? GUI_W - 1 - j : 8 * VIEW_MIDX + 8 - view_side(r->s.hx) + w;
			y = d == CC_N ? 7 + j : d == CC_S ? 54 - j : 31 + w;
			if (pass == 0) { most += ground(v, x, y, r->s.hx) ? 1 : -1; continue; }
			n++;
			same += dark(r, x, y) == ground(v, x, y, r->s.hx);
			on += dark(r, x, y) == ((j == 0 || j == 5 || w == j || w == -j) == (most > 0));
		}
	return on == n ? 1 : same == n ? 0 : -1;
}

static void ways_out(void)
{
	CcPlace p, q;
	CcState s;
	Run plain;
	Street v;
	const Run *r;
	char path[200];
	int fd, i, d, seen[CC_KINDS], bad = 0;

	snprintf(path, sizeof path, "%s/warsaw.world", source);
	fd = open(path, O_RDONLY);
	memset(seen, 0, sizeof seen);
	for (i = 0; i < world.places; i++) {
		if (!cc_place(fd, &world, (unsigned) i, &p) || seen[p.kind]++ >= 12) continue;
		state(&s, i, 4, p.look == CC_RAILWAY && p.out[CC_E] != CC_NONE ? 0 : 2, CCS_WALK);	/* no train there */
		r = play(&s);
		if (r->end != WAITS) { bad++; continue; }
		q.kind = 0;
		if (p.out[CC_V] != CC_NONE) cc_place(fd, &world, p.out[CC_V], &q);
		view_make(&p, (unsigned) i, q.kind, v);
		for (d = CC_N; d <= CC_W; d++) bad += marked(r, v, d) != (p.out[d] != CC_NONE);
	}
	close(fd);
	CHECK(bad == 0);
	/* they blink for four seconds and then rest full; no key is lost to it */
	state(&s, 799, 4, 2, CCS_WALK);
	plain = *play(&s);
	for (i = 0; i < 300; i += 7) {
		event(30 + i, KEY_LEFT, 1); event(36 + i, KEY_LEFT, 0);
		tap(50 + i, KEY_BACK);
		r = play(&s); CHECK(r->end == QUITS && r->s.hx == 3);
		alert(30 + i);
		r = play(&s); CHECK(!memcmp(&plain, r, sizeof plain));
	}
	/* stopped in the middle of a blink by a step to the side and back */
	for (i = 0; i < 300; i += 7) {
		tap(30 + i, KEY_LEFT); tap(40 + i, KEY_RIGHT); tap(50 + i, KEY_LEFT); tap(60 + i, KEY_RIGHT);
		r = play(&s); CHECK(r->end == WAITS && !memcmp(plain.lcd, r->lcd, sizeof plain.lcd));
	}
	event(30, KEY_OK, 1); event(60, KEY_OK, 0);	/* a click over a blink */
	r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_BAG);
}

/*---- what drives through the street -------------------------------------*/
static void traffic(void)
{
	CcPlace p, q;
	CcState s;
	CcBeing b;
	const Run *r;
	char path[200], graph[200];
	int fd, beings, i, k, d, dir, from, seed, open_ways, drove = 0, stood = 0, hit = 0, after = 0;

	snprintf(path, sizeof path, "%s/warsaw.world", source);
	snprintf(graph, sizeof graph, "%s/graph", home);
	fd = open(path, O_RDONLY);
	beings = open("beings", O_RDONLY);
	CHECK(beings >= 0);
	for (i = 0; i < world.places && drove + stood < 400; i++) {
		if (!cc_place(fd, &world, (unsigned) i, &p) || p.kind != CC_STREET || p.look || p.poi) continue;
		dir = i % 4;
		if ((from = p.out[dir ^ 2]) == CC_NONE || !cc_place(fd, &world, (unsigned) from, &q) ||
		    q.out[dir] != i || q.kind != CC_STREET || i == world.home || i == world.forge) continue;
		k = dir == CC_N ? KEY_UP : dir == CC_E ? KEY_RIGHT : dir == CC_S ? KEY_DOWN : KEY_LEFT;
		for (open_ways = d = 0; d < 4; d++) open_ways += p.out[d] != CC_NONE && d != (dir ^ 2);
		for (seed = 1; seed < 40; seed++) {
			unlink(graph);			/* a place not seen: more meetings */
			state(&s, from, dir == CC_E ? 14 : dir == CC_W ? 0 : 7,
			      dir == CC_S ? 4 : dir == CC_N ? 0 : 2, CCS_WALK);
			s.seed = (uint32_t) (seed + 40 * i) * 7919; s.being = 0xFF;
			if (k == KEY_UP) s.hy = 0;
			tap(100, k);
			r = play(&s);
			if (r->end != WAITS || r->s.place != i || r->s.being == 0xFF ||
			    !cc_being(beings, r->s.being, &b) || !CC_DRIVES(b.flags)) continue;
			if (r->s.stands) { stood += open_ways > 0; continue; }
			drove++;
			/* the same again, and Loti runs on: he may catch it */
			unlink(graph);
			event(100, k, 1); event(160, k, 0);
			tap(400, KEY_OK);
			r = play(&s);
			if (r->end == BECOMES && r->s.scene == CCS_TALK && CC_RIDES(r->s.being)) { if (r->s.being == CC_PATROL && b.name[0] == 'K') after++; CHECK(!r->s.stands && r->s.foe_hp >= 1 && r->s.foe_hp <= 4); hit++; }
			if (r->end == BECOMES && r->s.scene == CCS_FIGHT) { CHECK(!r->s.stands && CC_DRIVES(b.flags)); hit++; }
		}
	}
	close(fd); close(beings);
	unlink(graph);
	CHECK(drove + stood >= 400 && drove > stood * 3 / 2 && drove < stood * 3);
	CHECK(hit > 0);
	printf("keys: %d vehicles drove on, %d stood, Loti caught %d, %d times the patrol after a scooter\n", drove, stood, hit, after);
}

/*---- who runs after Loti ------------------------------------------------*/
static void chase(void)
{
	CcPlace p, q;
	CcState s;
	CcBeing b;
	const Run *r;
	char path[200], graph[200];
	int fd, beings, i, k, n, x, y, dir, seed, runs = 0, got_him = 0, followed = 0, shaken = 0, lost = 0, still = 0, sprang = 0, sat = 0, calms = 0;

	snprintf(path, sizeof path, "%s/warsaw.world", source);
	snprintf(graph, sizeof graph, "%s/graph", home);
	fd = open(path, O_RDONLY);
	beings = open("beings", O_RDONLY);
	for (n = 0; n < 2 * world.places; n++) {	/* streets, then parks */
		i = n % world.places;
		if (runs >= (n < world.places ? 100 : 200)) continue;
		if (!cc_place(fd, &world, (unsigned) i, &p) || p.kind != (n < world.places ? CC_STREET : CC_PARK) || p.look || p.poi) continue;
		dir = i % 4;
		if (p.out[dir ^ 2] == CC_NONE || !cc_place(fd, &world, p.out[dir ^ 2], &q) || q.poi || q.kind > CC_PARK ||
		    q.out[dir] != i || i == world.home || i == world.forge) continue;
		k = dir == CC_N ? KEY_UP : dir == CC_E ? KEY_RIGHT : dir == CC_S ? KEY_DOWN : KEY_LEFT;
		x = dir == CC_E ? 14 : dir == CC_W ? 0 : 7; y = dir == CC_S ? 4 : dir == CC_N ? 0 : 2;
		for (seed = 1; seed < 30; seed++) {
			unlink(graph);
			state(&s, p.out[dir ^ 2], x, y, CCS_WALK);
			s.seed = (uint32_t) (seed + 40 * i) * 7919; s.being = 0xFF;
			if (k == KEY_UP) s.hy = 0;
			tap(100, k); tap(106, KEY_BACK);	/* look who is there, at once */
			r = play(&s);
			if (r->end != QUITS || r->s.being == 0xFF || !cc_being(beings, r->s.being, &b)) continue;
			if (b.flags & CCB_TEMPER) {	/* a calm cat sits */
				int pin = open("pins", O_RDONLY), calm;
				PieceFiles f;

				memset(&f, -1, sizeof f); f.pins = pin;
				calm = piece_calm(&f, (unsigned) i); close(pin);
				CHECK(calm ? !r->s.hunt && r->s.stands : r->s.hunt == CC_CHASE);
				calms += calm;
			}
			if (!r->s.hunt) { sat += (b.flags & CCB_SPRINGS) != 0; continue; }
			CHECK(b.flags & (CCB_COMES | CCB_SPRINGS) && !r->s.stands && r->s.hunt == CC_CHASE);
			sprang += (b.flags & CCB_SPRINGS) != 0;
			runs++;
			/* Loti stands still: it comes, and then there is a fight, or it lets him go */
			unlink(graph); tap(100, k); tap(9000, KEY_OK); tap(9060, KEY_OK);
			r = play(&s);
			CHECK(!r->s.hunt);
			if (b.flags & CCB_TEMPER) CHECK(r->end == BECOMES && r->s.scene == CCS_FIGHT);	/* a cat that ran fights */
			if (r->end == BECOMES && r->s.scene == CCS_FIGHT) { got_him++; CHECK(r->s.foe_hp == b.hp); }
			/* with Nostalgia the same one stays where it is */
			unlink(graph); s.angel = CCG_NOSTALGIA; tap(100, k); event(9000, NOTHING, 0);
			r = play(&s);
			CHECK(r->end == WAITS && !r->s.hunt);
			still += r->s.stands != 0;
		}
	}
	/* it follows him over an edge, three places at most, and never on its own */
	for (n = 0; n < 200; n++) {
		i = (n * 131 + 7) % world.places;
		if (!cc_place(fd, &world, (unsigned) i, &p) || p.kind != CC_STREET || p.out[CC_E] == CC_NONE || p.out[CC_W] == CC_NONE || p.poi ||
		    !cc_place(fd, &world, p.out[CC_E], &q) || q.poi || q.kind != CC_STREET || p.out[CC_E] == world.home ||
		    p.out[CC_E] == world.forge) continue;
		for (k = 1; k <= CC_CHASE; k++) {
			state(&s, i, 14, 2, CCS_WALK);
			s.hunt = (uint8_t) k; s.being = 0; cc_hunt_at(&s, 0, VIEW_MID);
			tap(60, KEY_RIGHT); tap(80, KEY_BACK);
			r = play(&s);
			if (r->s.place != p.out[CC_E] || r->end != QUITS) continue;	/* a pebble there takes the key */
			CHECK(r->s.hunt == (k > 1 ? k - 1 : r->s.hunt));
			if (k > 1) { CHECK(r->s.being == 0 && r->s.hunt_at == CC_BEHIND); followed++; }
			else lost++;
		}
		/* Unnoticed shakes it off, also when it is put on in the middle of a chase */
		for (k = 2; k <= CC_CHASE + 3; k++) {
			state(&s, i, 14, 2, CCS_WALK); cc_give(&s, CC_UNSEEN);
			s.hunt = (uint8_t) k; s.being = 0; cc_hunt_at(&s, 0, VIEW_MID);
			tap(60, KEY_RIGHT); tap(80, KEY_BACK);
			r = play(&s);
			if (r->s.place != p.out[CC_E] || r->end != QUITS) continue;
			CHECK(!(r->s.hunt == k - 1 && r->s.hunt_at == CC_BEHIND)); shaken++;
		}
		/* the bag does not shake it off */
		state(&s, i, 7, 2, CCS_WALK); s.hunt = 3; s.being = 0; cc_hunt_at(&s, 0, VIEW_MID);
		tap(60, KEY_OK); r = play(&s);
		if (r->end == BECOMES && r->s.scene == CCS_BAG) CHECK(r->s.hunt == 3);
	}
	close(fd); close(beings); unlink(graph);
	CHECK(calms > 10 && runs >= 150 && sprang > 5 && sat > sprang && got_him > runs / 2 && followed > 10 && shaken > 10 && lost > 3 && still > runs / 2);
	printf("keys: %d ran after Loti, %d caught him, %d followed, %d squirrels sprang and %d sat, %d calm cats\n", runs, got_him, followed, sprang, sat, calms);
	/* from the quick kiosk each key is two steps, from the slow one two keys are one */
	for (k = 1; k < 5; k++) for (n = 0; n < 2; n++) {
		state(&s, 799, 2, 2, CCS_WALK); s.hot = (uint8_t) (CC_HOT_DRAWN | (n ? 0 : CC_HOT_QUICK) | 9);
		for (i = 0; i < k; i++) tap(100 + 40 * i, KEY_RIGHT);
		r = play(&s);
		x = r->s.hx;
		CHECK(r->s.place == 799 && x == 2 + (n ? k / 2 : 2 * k) && CC_HEAT(&r->s) == 9);
	}
	/* both windows, from the middle of the road */
	for (n = 0; n < 8; n++) {
		state(&s, 1694, n & 1 ? 4 : 10, 2, CCS_WALK); s.hot = (uint8_t) (CC_HOT_DRAWN | (n & 2 ? CC_HOT_KEBAB : 0)); s.coins = 2; s.hp = 1;
		for (i = 0; i < 3; i++) tap(100 + 40 * i, n & 1 ? KEY_DOWN : KEY_UP);
		r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_MILK && r->s.foe_hp == (n & 1));
		s = r->s; tap(100, KEY_OK); tap(200, KEY_OK); tap(300, n & 4 ? KEY_UP : KEY_BACK); if (n & 4) tap(400, KEY_OK);
		r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.place == 1694 && r->s.coins == 1 && r->s.hp == 11);
		CHECK(CC_HEAT(&r->s) == CC_HOT && !!CC_QUICK(&r->s) == ((n & 1) != (n >> 1 & 1)));
	}
	/* Pafnucy keeps the same rules: he runs longer after a hurried or a well-mannered one, and
	 * only Nostalgia in use holds him, not the answer to Mr. Angel */
	fd = open(path, O_RDONLY);
	for (n = k = 0; n < 2; n++) for (dir = 0; dir < 4; dir++) {
		static const unsigned char skill[] = { 0, CC_HURRY, CC_MANNERS, CC_UNSEEN, CC_NOST, CC_NOST };

		if (!cc_place(fd, &world, (unsigned) CC_PAF_AT(n), &p) || p.out[dir ^ 2] == CC_NONE) continue;
		if (!cc_place(fd, &world, p.out[dir ^ 2], &q) || q.out[dir] != CC_PAF_AT(n) || q.poi || q.look || q.kind != CC_STREET) continue;
		x = dir == CC_E ? 14 : dir == CC_W ? 0 : 7; y = dir == CC_S ? 4 : dir == CC_N ? 0 : 2;
		for (i = 0; i < 6; i++) {
			unlink(graph);
			state(&s, p.out[dir ^ 2], x, y, CCS_WALK);
			if (dir == CC_N) s.hy = 0;
			s.cast = (uint8_t) (n << 5); s.angel = CCG_SLEPT;
			if (skill[i]) cc_give(&s, skill[i]);
			if (i == 5) { s.angel = CCG_NOSTALGIA; cc_wear(&s, 0, 0); }
			for (seed = 0; seed < 2; seed++)	/* two presses for a step, with Nostalgia */
				if (seed == 0 || i == 4) tap(60 + 40 * seed, dir == CC_N ? KEY_UP : dir == CC_E ? KEY_RIGHT : dir == CC_S ? KEY_DOWN : KEY_LEFT);
			tap(400, KEY_OK); tap(406, KEY_BACK);
			r = play(&s);
			if (r->s.place != CC_PAF_AT(n)) continue;
			if (i == 4) CHECK(!r->s.hunt && r->s.scene != CCS_FIGHT);	/* or OK has opened his things */
			else if (r->s.scene == CCS_FIGHT) CHECK(r->s.being == CC_PAFNUCY);	/* Loti came in beside him */
			else { CHECK(r->s.being == CC_PAFNUCY && r->s.hunt == CC_CHASE + (i == 1 || i == 2 ? 3 : 0)); k++; }
		}
	}
	close(fd); unlink(graph);
	CHECK(k >= 5);
	printf("keys: Pafnucy ran %d times\n", k);
	/* a gift that finds five skills in use says so: of all the messages after the answer to
	 * Mr. Angel only that one is another than with room for it */
	for (n = i = 0; n < 5; n++) {
		static unsigned char lcd[sizeof run->lcd];

		for (k = 0; k < 2; k++) {
			state(&s, 394, 8, 1, CCS_WALK);
			for (x = 1; x <= CC_USED && k; x++) cc_give(&s, x);
			tap(100, KEY_UP); tap(120, KEY_RIGHT); tap(140, KEY_UP); tap(300, KEY_RIGHT);
			for (x = 0; x < n; x++) tap(400 + 100 * x, KEY_OK);
			r = play(&s);
			CHECK(r->s.angel == CCG_NOSTALGIA && cc_owns(&r->s, CC_NOST) && (CC_HAS_ON(&r->s, CC_NOST) != 0) == !k);
			if (k == 0) memcpy(lcd, r->lcd, sizeof lcd);
			else i += memcmp(lcd, r->lcd, sizeof lcd) != 0;
			if (r->end != WAITS || r->s.scene != CCS_WALK) break;
		}
	}
	CHECK(i == 1);
	/* no room for his things next to the street: the small program starts them, without a message */
	for (cramped = 1; cramped >= 0; cramped--) {
		state(&s, 799, 7, 2, CCS_WALK); tap(100, KEY_OK);
		r = play(&s); CHECK(r->end == (cramped ? HOPS : BECOMES) && r->s.scene == CCS_BAG);
	}
	cramped = 0;
	/* Hurry: each key is two steps */
	for (k = 1; k < 4; k++) {
		state(&s, 799, 2, 2, CCS_WALK); cc_give(&s, CC_HURRY);
		for (n = 0; n < k; n++) tap(100 + 40 * n, KEY_RIGHT);
		r = play(&s); CHECK(r->s.hx == 2 + 2 * k);
	}
	/* who took Nostalgia off walks as anybody */
	state(&s, 799, 8, 2, CCS_WALK); s.angel = CCG_NOSTALGIA; cc_give(&s, CC_NOST); cc_wear(&s, 0, 0);
	tap(100, KEY_RIGHT); r = play(&s); CHECK(r->s.hx == 9);
	/* with Nostalgia each step takes two */
	for (k = 1; k < 7; k++) {
		state(&s, 799, 8, 2, CCS_WALK); s.angel = CCG_NOSTALGIA;
		for (n = 0; n < k; n++) tap(100 + 40 * n, KEY_RIGHT);
		r = play(&s);
		x = r->s.hx;
		state(&s, 799, 8, 2, CCS_WALK);
		for (n = 0; n < k / 2; n++) tap(100 + 40 * n, KEY_RIGHT);
		r = play(&s); CHECK(r->s.hx == x && (k < 2 || x > 8));
	}
}

/*---- the metro, and the Wampiurs ---------------------------------------*/
static void below(void)
{
	CcPlace p, q;
	CcState s;
	const Run *r;
	char path[200], graph[200];
	int fd, i, k, n = 0, m = 0, came = 0, tries = 0, d;

	snprintf(path, sizeof path, "%s/warsaw.world", source);
	snprintf(graph, sizeof graph, "%s/graph", home);
	fd = open(path, O_RDONLY);
	for (i = 0; i < world.places; i++) {
		int along;

		if (!cc_place(fd, &world, (unsigned) i, &p) || p.look != CC_RAILWAY || p.poi) continue;
		along = p.out[CC_E] != CC_NONE;
		n++;
		/* on the rails, and on either side of them, for half a minute */
		for (k = 0; k < 3; k++) {
			state(&s, i, along ? 7 : k == 1 ? 4 : k == 2 ? 10 : 7, along ? 2 * k * (k == 2 ? 1 : 0) + 2 * (k == 0) : 2, CCS_WALK);
			s.hp = 20; s.seed = (uint32_t) (i * 7919 + k);
			if (k == 0) tap(2000, KEY_OK);	/* what hit him */
			for (m = 0; m < 6; m++) event(5000 * (m + 1), NOTHING, 0);
			tap(30100, KEY_BACK);
			r = play(&s);
			CHECK(r->end == QUITS && (k == 0 ? r->s.hp >= 10 && r->s.hp < 16 : r->s.hp == 20));
			if (k == 0) CHECK(along ? r->s.hy == 4 || r->s.hy == 0 : r->s.hx == 4 || r->s.hx == 10);
		}
		/* there is time to step aside when the lights are there */
		state(&s, i, 7, 2, CCS_WALK); s.hp = 20;
		for (m = 0; m < 3; m++) tap(310 + 12 * m, along ? KEY_DOWN : KEY_LEFT);
		tap(6000, KEY_BACK);
		r = play(&s); CHECK(r->end == QUITS && r->s.hp == 20);
		/* no life left: he wakes at home */
		if (n % 8 == 0) {
			state(&s, i, 7, 2, CCS_WALK); s.hp = 3;
			event(9000, NOTHING, 0);
			r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_TALE && r->s.place == world.home && r->s.tale == CCT_DOWN);
		}
	}
	CHECK(n > 40);
	/* Wampiurs: in a sewer two or three, one on a roof */
	for (i = n = 0; i < world.places; i++) {
		if (!cc_place(fd, &world, (unsigned) i, &p) || (p.kind != CC_SEWER && p.kind != CC_ROOF) || p.poi) continue;
		for (d = 0; d < CC_V && p.out[d] == CC_NONE; d++) ;
		if (d == CC_V || !cc_place(fd, &world, p.out[d], &q) || q.kind != p.kind || q.poi) continue;
		k = d == CC_N ? KEY_UP : d == CC_E ? KEY_RIGHT : d == CC_S ? KEY_DOWN : KEY_LEFT;
		if (n++ < 24) for (m = 0; m < 9; m++) {
			int many = p.kind == CC_ROOF ? 1 : 2 + (n & 1);

			state(&s, i, 7, 2, CCS_WALK);
			s.wampiurs = (uint8_t) many; s.hp = 20; s.mp = 4; s.mpmax = 12; s.angel = CCG_SLEPT;
			s.favour = 0; s.immortal = 0; memset(s.worn, 0, sizeof s.worn); s.joy = 0;
			s.pack[CCI_WINE] = (uint8_t) (m == 1 ? many : m == 2 ? many - 1 : 0); s.packed = s.pack[CCI_WINE];
			if (m == 3) s.immortal = 5;
			if (m == 4) { s.favour = CCF_UNSEEN; s.favour_left = 9; }
			if (m == 5) s.angel = CCG_NOSTALGIA;
			if (m >= 6) { s.worn[1] = (uint8_t) (CC_HIDES + m - 6); if (m == 8) s.mp = 3; }
			tap(12000, KEY_OK);	/* what they say */
			tap(12100, KEY_BACK);
			r = play(&s);
			if (m == 0 || m == 2 || m == 8) {	/* nobody beats them */
				CHECK(r->end == BECOMES && r->s.scene == CCS_TALE && r->s.place == world.home && !r->s.wampiurs);
				continue;
			}
			CHECK(r->s.place == i && r->s.hp == 20);
			if (m == 1) CHECK(!r->s.wampiurs && !r->s.pack[CCI_WINE] && !r->s.packed);
			if (m == 3) CHECK(!r->s.wampiurs);
			if (m == 4 || m >= 6) CHECK(r->s.wampiurs == (many | CC_HIDDEN) && r->s.mp == (m == 4 ? 4 : 0));
			if (m == 5) CHECK(r->s.wampiurs == many);
		}
		/* he runs, and they are not in the next place */
		if (n % 5 == 0) {
			state(&s, i, d == CC_E ? 11 : d == CC_W ? 3 : 7, d == CC_N ? 1 : d == CC_S ? 3 : 2, CCS_WALK);
			s.wampiurs = 1; s.angel = CCG_SLEPT; s.steps = 10; s.being = 0;
			for (m = 0; m < 5; m++) tap(100 + 60 * m, k);
			tap(440, KEY_BACK);
			r = play(&s);
			if (r->s.place != i) CHECK(!r->s.wampiurs);
		}
		/* how often they are there */
		state(&s, i, d == CC_E ? 14 : d == CC_W ? 0 : 7, d == CC_N ? 0 : d == CC_S ? 4 : 2, CCS_WALK);
		s.steps = 500; s.angel = CCG_SLEPT; s.seed = (uint32_t) i * 7919 + 1;
		unlink(graph);
		tap(60, k); tap(80, KEY_BACK);
		r = play(&s);
		if (r->s.place == i) continue;
		tries++;
		if (r->s.wampiurs) { came++; CHECK((r->s.wampiurs & 3) == (q.kind == CC_ROOF ? 1 : r->s.wampiurs & 3) && (q.kind == CC_ROOF || (r->s.wampiurs & 3) >= 2)); }
	}
	close(fd); unlink(graph);
	printf("keys: Wampiurs in %d of %d places below and above\n", came, tries);
	CHECK(tries > 200 && came > tries / 60 && came < tries / 8);
}

/*---- who waits, and who does not ----------------------------------------*/
static void waiting(void)
{
	static const uint8_t who[] = { CC_RAT, CC_GULIK, CC_TURTLE, CC_CYBORG, 1 };
	CcPlace p, q;
	CcState s;
	const Run *r;
	Street v;
	char path[200];
	int fd, i, k, hx = 0, hy = 0, dir = 0, cell, found = 0;

	snprintf(path, sizeof path, "%s/warsaw.world", source);
	fd = open(path, O_RDONLY);
	for (i = 0; i < world.places && found < 40; i++) {
		if (!cc_place(fd, &world, (unsigned) i, &p) || p.poi || i == world.home || i == world.forge) continue;
		q.kind = 0;
		if (p.out[CC_V] != CC_NONE) cc_place(fd, &world, p.out[CC_V], &q);
		view_make(&p, (unsigned) i, q.kind, v);
		if ((cell = view_spot(&p, v, VIEW_MIDX, VIEW_MID, (unsigned) i)) == 0) continue;
		v[(cell - 1) / view_w][(cell - 1) % view_w] = V_WAITS;
		/* a place next to it from which one step touches it */
		for (k = 0; k < (2 * view_w - 1) * (2 * view_h - 1) * 4; k++) {
			hx = k / 4 % (2 * view_w - 1); hy = k / 4 / (2 * view_w - 1); dir = k % 4;
			if (view_open(v, hx, hy) && view_touch(cell, hx, hy, dir) && view_leads(&p, v, hx, hy)) break;
		}
		if (k == (2 * view_w - 1) * (2 * view_h - 1) * 4) { CHECK(0); continue; }
		found++;
		state(&s, i, hx, hy, CCS_WALK); s.hx = (uint8_t) hx; s.hy = (uint8_t) hy;
		s.being = who[found % 5]; s.stands = (uint8_t) cell;
		/* it waits: also after the bag was open, and the game shut */
		r = play(&s); CHECK(r->end == WAITS && r->s.stands == cell);
		tap(100, KEY_BACK);
		r = play(&s); CHECK(r->end == QUITS && r->s.stands == cell && r->s.being == s.being);
		if (!view_door(&p, hx, hy)) {
			tap(100, KEY_OK);
			r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_BAG && r->s.stands == cell);
		}
		/* he walks into it: a friend talks, another one wants a fight */
		tap(100, dir == CC_N ? KEY_UP : dir == CC_E ? KEY_RIGHT : dir == CC_S ? KEY_DOWN : KEY_LEFT);
		tap(300, KEY_OK);
		r = play(&s);
		CHECK(r->end == BECOMES && !r->s.stands && r->s.place == i);
		CHECK(r->s.scene == (s.being == 1 ? CCS_FIGHT : CCS_TALK) && r->s.being == s.being);
	}
	CHECK(found == 40);
	/* a bottle lies here: it waits like that, he walks over it and has it; with five he leaves it */
	for (i = found = 0; i < world.places && found < 60; i += 7) {
		if (!cc_place(fd, &world, (unsigned) i, &p) || p.poi || i == world.home || i == world.forge || p.kind > CC_PARK) continue;
		q.kind = 0;
		if (p.out[CC_V] != CC_NONE) cc_place(fd, &world, p.out[CC_V], &q);
		view_make(&p, (unsigned) i, q.kind, v);
		if ((cell = view_lies(v, VIEW_MIDX, VIEW_MID, (unsigned) i)) == 0) continue;
		/* from two steps to the side of it */
		for (dir = 0; dir < 4; dir++) {
			hx = 2 * ((cell - 1) % view_w) - 2 * (dir == CC_E) + 2 * (dir == CC_W);
			hy = 2 * ((cell - 1) / view_w) - 2 * (dir == CC_S) + 2 * (dir == CC_N);
			if (view_open(v, hx, hy) && view_open(v, hx + (dir == CC_E) - (dir == CC_W), hy + (dir == CC_S) - (dir == CC_N))) break;
		}
		if (dir == 4) continue;
		found++;
		for (k = 0; k < 2; k++) {
			state(&s, i, hx, hy, CCS_WALK); s.hx = (uint8_t) hx; s.hy = (uint8_t) hy;
			s.lies = (uint8_t) cell; s.packed = s.pack[CCI_WINE] = (uint8_t) (k ? CC_FEW : 1);
			tap(100, KEY_BACK);
			r = play(&s); CHECK(r->end == QUITS && r->s.lies == cell && r->s.packed == s.packed);
			for (int j = 0; j < 2; j++) tap(100 + 60 * j, dir == CC_N ? KEY_UP : dir == CC_E ? KEY_RIGHT : dir == CC_S ? KEY_DOWN : KEY_LEFT);
			tap(300, KEY_OK);	/* what he says to it, or that it has to stay */
			tap(400, KEY_BACK);
			r = play(&s);
			CHECK(r->end == QUITS && r->s.place == i && r->s.lies == (k ? cell : 0) && r->s.pack[CCI_WINE] == (k ? CC_FEW : 2) && r->s.mused == !k);
			/* and a flask: with a word each time */
			s.sort = found % 2 ? CCB_FLASK : CCB_SOY; s.soy = s.flasks = (uint8_t) (k ? CC_FEW : 1);
			for (int j = 0; j < 2; j++) tap(100 + 60 * j, dir == CC_N ? KEY_UP : dir == CC_E ? KEY_RIGHT : dir == CC_S ? KEY_DOWN : KEY_LEFT);
			tap(300, KEY_OK); tap(400, KEY_BACK);
			r = play(&s);
			CHECK(r->end == QUITS && r->s.place == i && r->s.lies == (k ? cell : 0) && r->s.flasks == (k ? CC_FEW : 1 + found % 2) && r->s.soy == (k ? CC_FEW : 2 - found % 2) && r->s.pack[CCI_WINE] == s.pack[CCI_WINE] && !r->s.mused);
			s.sort = CCB_EMPTY; s.empties = (uint8_t) (k ? CC_FEW : 1);
			for (int j = 0; j < 2; j++) tap(100 + 60 * j, dir == CC_N ? KEY_UP : dir == CC_E ? KEY_RIGHT : dir == CC_S ? KEY_DOWN : KEY_LEFT);
			tap(300, KEY_OK); tap(400, KEY_BACK);
			r = play(&s);
			CHECK(r->end == QUITS && r->s.lies == (k ? cell : 0) && r->s.empties == (k ? CC_FEW : 2) && r->s.mused == (k ? 0 : 16) && r->s.flasks == s.flasks && r->s.pack[CCI_WINE] == s.pack[CCI_WINE]);
		}
	}
	CHECK(found == 60);
	/* where nothing can lie (another size, a wall) it is gone */
	state(&s, world.home, 8, 2, CCS_WALK); s.lies = 255; tap(100, KEY_BACK);
	r = play(&s); CHECK(r->end == QUITS && !r->s.lies);
	/* Merry Romek sings all of his song to who comes, and again when asked */
	for (i = 0; i < world.places; i++)
		if (cc_place(fd, &world, (unsigned) i, &p) && p.poi == CC_ROMEK) break;
	CHECK(i < world.places);
	for (dir = 0; dir < 4 && p.out[dir] == CC_NONE; dir++) ;
	CHECK(dir < 4 && cc_place(fd, &world, p.out[dir], &q));
	close(fd);
	/* from the next place, over the edge */
	hx = dir == CC_E ? 0 : dir == CC_W ? 14 : 7;
	hy = dir == CC_N ? 4 : dir == CC_S ? 0 : 2;
	k = dir ^ 2;				/* the way back */
	k = k == CC_N ? KEY_UP : k == CC_E ? KEY_RIGHT : k == CC_S ? KEY_DOWN : KEY_LEFT;
	snprintf(path, sizeof path, "%s/pins", home);
	for (cell = found = 0; cell < 40 && !found; cell++) {	/* a dice on which nobody else comes */
		for (dir = 4; dir <= 6; dir++) {	/* so many of his five verses are closed */
			unlink(path);			/* he has not seen Loti yet */
			state(&s, p.out[(k == KEY_UP ? CC_S : k == KEY_RIGHT ? CC_W : k == KEY_DOWN ? CC_N : CC_E)], hx, hy, CCS_WALK);
			s.seed = (uint32_t) (cell + 1) * 7919;
			if (k == KEY_UP) s.hy = 0;
			tap(100, k);
			for (fd = 0; fd < dir; fd++) tap(300 + 60 * fd, KEY_OK);
			r = play(&s);
			if (r->end == BECOMES && r->s.scene == CCS_FIGHT) break;
			CHECK(r->s.place == i && !r->s.joy);
			CHECK(dir < 6 ? r->end == WAITS : r->end == BECOMES && r->s.scene == CCS_BAG);
			if (dir == 6) found = 1;
		}
	}
	CHECK(found);
	/* he does not start again by himself; walked into, he does: Joy */
	state(&s, i, 8, 0, CCS_WALK);
	tap(100, KEY_BACK); r = play(&s); CHECK(r->end == QUITS && !r->s.joy);
	tap(100, KEY_RIGHT); for (fd = 0; fd < 4; fd++) tap(300 + 60 * fd, KEY_OK);
	tap(900, KEY_RIGHT);			/* the last verse is still there */
	tap(960, KEY_OK); tap(1020, KEY_BACK);
	r = play(&s); CHECK(r->end == QUITS && r->s.joy == CC_JOY);
}

/*---- the end of the bridge -----------------------------------------------*/
static void border(void)
{
	CcPlace p;
	CcState s;
	const Run *r;
	Run no, moss, bare;
	char path[200];
	int fd, i, k, x, y, ends, met, over;

	snprintf(path, sizeof path, "%s/warsaw.world", source);
	fd = open(path, O_RDONLY);
	for (i = ends = 0; i < world.places; i++) {
		if (!cc_place(fd, &world, (unsigned) i, &p) || p.look != CC_BORDER) continue;
		ends++;
		for (k = 0; k < 2; k++) {
			state(&s, i, 8, 2, CCS_WALK);
			s.pack[CCI_PASSPORT] = (uint8_t) k;
			tap(100, KEY_RIGHT);		/* into the barrier: the guard speaks */
			*(k ? &moss : &no) = *play(&s);
			/* Back or OK, it is the same to the guard */
			tap(100, KEY_RIGHT); tap(200, KEY_BACK);
			r = play(&s);
			CHECK(k ? r->end != QUITS : r->end == WAITS && r->s.place == i);
			tap(100, KEY_RIGHT); tap(200, KEY_OK); tap(300, KEY_BACK);
			r = play(&s);
			if (k == 0) CHECK(r->end == QUITS && r->s.place == i && r->s.hx == 8 && r->s.hy == 2);
			else CHECK(r->s.place == p.out[CC_E]);
			CHECK(r->s.pack[CCI_PASSPORT] == k);	/* he gives it back */
		}
		/* back from Praga nobody asks: he is before the barrier at once */
		state(&s, p.out[CC_E], 0, 2, CCS_WALK);
		tap(100, KEY_LEFT);
		r = play(&s); CHECK(r->s.place == i);
		if (r->end == WAITS) {
			tap(100, KEY_LEFT); tap(200, KEY_OK); tap(300, KEY_BACK); tap(400, KEY_BACK);
			r = play(&s); CHECK(r->s.place == i);
			if (r->end == QUITS) CHECK(r->s.hx == 7 && r->s.hy == 2);
		}
		CHECK(no.end == WAITS && moss.end == WAITS && memcmp(no.lcd, moss.lcd, sizeof no.lcd));
		state(&s, i, 8, 1, CCS_WALK);		/* the same at his booth */
		tap(100, KEY_UP); tap(200, KEY_BACK); r = play(&s); CHECK(r->end == WAITS);
		/* a game saved where the barrier did not stand yet: in front of it now */
		state(&s, i, 12, 2, CCS_WALK);
		tap(100, KEY_BACK); r = play(&s); CHECK(r->end == QUITS && r->s.hx == 7 && r->s.hy == 2);
	}
	close(fd);
	CHECK(ends == 3);
	/* who comes up to him there does not stand in the barrier */
	state(&s, 2153, 0, 2, CCS_WALK);
	bare = *play(&s);
	for (k = 1, met = over = 0; k < 400 && met < 5; k++) {
		state(&s, 2152, 14, 2, CCS_WALK);
		s.seed = (uint32_t) k * 7919;
		tap(100, KEY_RIGHT);
		r = play(&s);
		if (r->end != WAITS || r->s.place != 2153) continue;
		if (!memcmp(r->lcd + 7 * GUI_W, bare.lcd + 7 * GUI_W, GUI_W)) continue;	/* no popup */
		met++;
		/* down to 38: there the edge of a popup with two lines begins */
		for (y = 24; y < 38; y++) for (x = 80; x < 96; x++) over += dark(r, x, y) != dark(&bare, x, y);
	}
	CHECK(met == 5 && over == 0);
}

/*---- the halls and the bar -----------------------------------------------*/
static void halls(void)
{
	CcState s;
	const Run *r;
	int seed, i, hurt = 0;

	for (seed = 1; seed <= 20; seed++) {
		state(&s, 2017, 8, 2, CCS_ROOM); s.seed = (uint32_t) seed;
		tap(100, KEY_OK);
		for (i = 0; i < 20; i++) alert(200 + 400 * i);
		r = play(&s); CHECK(r->end == WAITS && r->s.hp == 20);
		/* a turn that Loti waits out is another thing */
		for (i = 0; i < 20; i++) tap(100 + 20 * i, KEY_OK);
		r = play(&s); hurt += r->s.hp < 20;
	}
	CHECK(hurt > 5);
}

/* The cellar of the Main Building: the arrow that brings Loti to the desk is no
 * answer to the examiner, and the one down the stairs does not take him back. */
static void cellar(void)
{
	static const unsigned char answer[] = { 0, KEY_LEFT, KEY_RIGHT, KEY_UP };
	static Run asked[2], said[4];
	CcState s;
	const Run *r;
	char path[200];
	int i, k;

	snprintf(path, sizeof path, "%s/pins", home);
	for (i = 0; i < 6; i++) {
		unlink(path);
		state(&s, 18, 8, 2, CCS_HALL);
		for (k = 0; k < 3; k++) tap(100 + 20 * k, KEY_UP);
		for (k = 0; k < 5; k++) tap(200 + 20 * k, KEY_LEFT);
		if (i == 1) { event(400, KEY_UP, 1); event(700, KEY_UP, 0); }
		else tap(400, KEY_UP);
		tap(800, KEY_OK);			/* he looks up */
		if (i == 1) { event(900, KEY_RIGHT, 1); event(1500, KEY_RIGHT, 0); }
		else for (k = 0; k < 5; k++) tap(900 + 20 * k, KEY_RIGHT);
		if (i > 2) tap(1600, answer[i - 2]);
		if (i == 2) { tap(1600, KEY_BACK); tap(1700, KEY_BACK); }
		r = play(&s);
		if (i == 2) CHECK(r->end == BECOMES && r->s.scene == CCS_WALK);
		else CHECK(r->end == WAITS && r->s.place == 18);
		if (i < 2) asked[i] = *r;
		else said[i - 2] = *r;
	}
	CHECK(!memcmp(asked[0].lcd, asked[1].lcd, sizeof asked[0].lcd));
	for (i = 1; i < 4; i++) {
		CHECK(memcmp(asked[0].lcd, said[i].lcd, sizeof asked[0].lcd));
		CHECK(memcmp(said[i].lcd, said[i % 3 + 1].lcd, sizeof asked[0].lcd));
	}
	unlink(path);
}

/* Into the Bat Pit and up to Bat Barbara; the time of the last key. */
static int counter(void)
{
	int i, k = 100;

	for (i = 0; i < 4; i++) tap(k += 20, KEY_UP);
	return k;
}

static void bar(void)
{
	CcState s;
	Run plain;
	const Run *r;
	int i, k, n;

	/* from the street: she is not there, only her door; and back to where he stood */
	state(&s, 1563, 9, 1, CCS_WALK); tap(200, KEY_UP);
	r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_BAR && !(r->s.known & CCK_BARBARA));
	s = r->s; tap(200, KEY_DOWN);
	r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.place == 1563 && r->s.hx == s.hx && r->s.hy == s.hy);
	/* the other end of the floor: nobody walks behind the counter, or into a table */
	state(&s, 1563, 8, 2, CCS_BAR);
	for (k = 200, i = 0; i < 9; i++) tap(k += 20, KEY_LEFT);
	r = play(&s); CHECK(r->end == WAITS && !(r->s.known & CCK_BARBARA));
	/* she asks for her John once, sells a beer, and the way out is Back twice */
	state(&s, 1563, 8, 2, CCS_BAR); s.coins = 2; s.hp = 3;
	k = counter();
	tap(k += 40, KEY_OK); tap(k += 40, KEY_OK); tap(k += 40, KEY_OK);
	tap(k += 40, KEY_BACK); tap(k += 40, KEY_BACK);
	r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.known & CCK_BARBARA);
	CHECK(r->s.coins == 1 && r->s.hp == r->s.hpmax);
	/* a mug for nobody ends the shift; whoever still pours sees why it ended */
	for (i = 0; i < 2; i++) {
		state(&s, 1563, 8, 2, CCS_BAR); s.known = CCK_JOHN | CCK_BARBARA; s.pack[CCI_WINE] = CC_FEW;
		k = counter();
		tap(k += 40, KEY_OK);			/* the bag is full, she says */
		tap(k += 40, KEY_DOWN); tap(k += 20, KEY_DOWN); tap(k += 20, KEY_OK);	/* Work */
		tap(k += 60, KEY_OK);
		event(k += 60, KEY_OK, 1); event(k + 1, KEY_OK, 0);
		for (n = 0; i && n < 40; n++) { event(k + 2 + 4 * n, KEY_OK, 1); event(k + 4 + 4 * n, KEY_OK, 0); }
		r = play(&s); CHECK(r->end == WAITS);
		if (i == 0) plain = *r;
	}
	CHECK(!memcmp(plain.lcd, r->lcd, sizeof plain.lcd));
	/* an alert takes the release of a held key: Back still ends the shift,
	 * and a game of pinball.  Here he goes to the taps and asks nobody. */
	for (i = 0; i < 30; i++) {
		frame_ticks = i % 5;		/* also slower than the game's tick */
		state(&s, 1563, 8, 2, CCS_BAR);
		for (k = 100, n = 0; n < 3; n++) tap(k += 20, KEY_UP);
		tap(k += 20, KEY_LEFT); tap(k += 20, KEY_LEFT); tap(k += 20, KEY_UP);	/* the taps */
		tap(k += 60, KEY_OK);
		event(k += 60, KEY_UP, 1); event(k + 15 + i / 5, 0, 0);
		tap(k += 30, KEY_BACK); tap(k += 210, KEY_BACK); tap(k += 200, KEY_BACK);
		r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK);
		state(&s, 799, 8, 2, CCS_PIN); s.coins = 1;
		tap(100, KEY_OK); event(160, KEY_LEFT, 1); event(181 + i / 5, 0, 0);
		tap(200, KEY_BACK); tap(400, KEY_BACK); tap(600, KEY_BACK);
		r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.coins == 0);
	}
	frame_ticks = 3;
}

/* The milk bar: in from the street, a word the first time, dinner, five jars, and out;
 * and what he carries is eaten from his things, but not when he is well. */
static void milk(void)
{
	CcState s;
	const Run *r;
	int i, k, n;

	state(&s, 1256, 8, 2, CCS_WALK); s.hx = 8; s.hy = 4; tap(200, KEY_RIGHT);
	r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_MILK && !r->s.spoon);
	s = r->s; tap(200, KEY_OK); tap(300, KEY_DOWN);
	r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.spoon && r->s.place == 1256 && r->s.hx == 8 && r->s.hy == 4);
	for (i = 0; i < 6; i++) {	/* poor, dinner, not hungry, jars, jars again, what there is */
		static const struct { int coins, hp, jars, row, left, hp2, jars2; } w[6] = { { 1, 3, 0, 0, 1, 3, 0 }, { 7, 3, 0, 0, 5, 20, 0 },
			{ 7, 20, 0, 0, 7, 20, 0 }, { 11, 3, 0, 1, 1, 3, 5 }, { 11, 3, 1, 1, 11, 3, 1 }, { 11, 3, 0, 2, 11, 3, 0 } };

		state(&s, 1256, 8, 2, CCS_MILK); s.coins = (uint8_t) w[i].coins; s.hp = (uint8_t) w[i].hp; s.dinners = (uint8_t) w[i].jars;
		k = 100; if (i % 2 == 0) tap(k += 40, KEY_OK); else s.spoon = 1;	/* his word */
		for (n = 0; n < 4; n++) tap(k += 40, KEY_UP);
		for (n = 0; n < w[i].row; n++) tap(k += 40, KEY_DOWN);
		tap(k += 40, KEY_OK); tap(k += 40, KEY_OK);
		tap(k += 40, KEY_BACK); tap(k += 40, KEY_BACK);
		r = play(&s);
		CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.place == 1256 && r->s.spoon == 1);
		CHECK(r->s.coins == w[i].left && r->s.hp == w[i].hp2 && r->s.dinners == w[i].jars2);
	}
	/* the ramen and the cherry: his word once in each, then what is sold, and what is not */
	for (i = 0; i < 8; i++) {
		static const struct { int place, coins, hp, mp, row, left, hp2, mp2, tipsy; } w[8] = {
			{ 1462, 7, 3, 1, 0, 4, 20, 10, 0 }, { 1462, 2, 3, 1, 0, 2, 3, 1, 0 }, { 1462, 7, 20, 10, 0, 7, 20, 10, 0 }, { 1462, 7, 3, 1, 1, 7, 3, 1, 0 },
			{ 1167, 7, 3, 1, 0, 6, 3, 10, 7 }, { 1167, 0, 3, 1, 0, 0, 3, 1, 0 }, { 1167, 7, 3, 1, 1, 7, 3, 1, 0 }, { 1167, 7, 3, 1, 2, 7, 3, 1, 0 } };
		int bit = i < 4 ? 2 : 4;

		state(&s, w[i].place, 8, 2, CCS_MILK); s.coins = (uint8_t) w[i].coins; s.hp = (uint8_t) w[i].hp; s.mp = (uint8_t) w[i].mp; s.mpmax = 10; s.tipsy = 0;
		k = 100; s.spoon = 1; if (i % 4 == 0) tap(k += 40, KEY_OK); else s.spoon = (uint8_t) (1 | bit);
		for (n = 0; n < 4; n++) tap(k += 40, KEY_UP);
		for (n = 0; n < w[i].row; n++) tap(k += 40, KEY_DOWN);
		tap(k += 40, KEY_OK); if (i != 7) tap(k += 40, KEY_OK), tap(k += 40, KEY_BACK);
		tap(k += 40, KEY_BACK);
		r = play(&s);
		CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.place == w[i].place && r->s.spoon == (1 | bit));
		CHECK(r->s.coins == w[i].left && r->s.hp == w[i].hp2 && r->s.mp == w[i].mp2 && r->s.tipsy == w[i].tipsy && !r->s.dinners);
	}
	for (i = 0; i < 4; i++) {
		state(&s, 799, 8, 2, CCS_BAG); s.joy = 0; s.hp = i & 1 ? 20 : 4;
		if (i & 2) s.soy = 3; else s.dinners = 3;
		(void) into(0); tap(300, KEY_UP);
		tap(400, KEY_OK); tap(500, KEY_OK); tap(600, KEY_BACK); tap(700, KEY_BACK);
		r = play(&s); CHECK(r->end == BECOMES && r->s.hp == 20 && r->s.soy + r->s.dinners == (i & 1 ? 3 : 2));
	}
}

/*---- the bag, the exchange and the forge ---------------------------------*/
/* The post: he walks up to it and reads, OK opens the plan, a key there brings him back
 * to where he stood; Back, or any step, only closes it. */
static void posts(void)
{
	CcState s;
	const Run *r;
	int key, i;

	for (i = 0; i < 3; i++) {
		key = i == 0 ? KEY_OK : i == 1 ? KEY_BACK : KEY_UP;
		state(&s, 1000, 10, 2, CCS_WALK); s.hy = (uint8_t) (2 * VIEW_LOW - 2);
		event(40, KEY_DOWN, 1); event(140, KEY_DOWN, 0);	/* held for long: it is not read away */
		tap(200, key);
		if (i) tap(240, KEY_BACK);
		r = play(&s);
		if (i == 0) CHECK(r->end == BECOMES && r->s.scene == CCS_PLAN && r->s.hx == s.hx && r->s.hy == s.hy && r->s.place == 1000);
		else CHECK(r->end == QUITS && r->s.place == 1000 && r->s.hx == s.hx && r->s.hy == s.hy);
	}
	/* the plan, everywhere */
	for (i = 0; i < world.places; i += 41) {
		state(&s, i, 10, 2, CCS_PLAN);
		tap(60, i & 1 ? KEY_BACK : KEY_LEFT);
		r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.place == i);
	}
	/* from the post Down goes farther once and not off the plan; from the map Up goes
	 * nearer twice, and Down the same way back to the map: roofs, tunnels and all */
	for (i = 0; i < world.places; i += 67) {
		state(&s, i, 10, 2, CCS_PLAN);
		tap(60, KEY_DOWN); tap(120, KEY_DOWN); tap(180, KEY_UP); tap(240, KEY_UP);
		r = play(&s); CHECK(r->end == WAITS);
		state(&s, i, 10, 2, CCS_MAP); s.mapped = 1;
		tap(700, KEY_UP);
		r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_PLAN && r->s.tale == CCT_ZOOM);
		for (key = 0; key < 3; key++) {
			state(&s, i, 10, 2, CCS_PLAN); s.mapped = 1; s.tale = CCT_ZOOM;
			if (key) { tap(60, KEY_UP); tap(120, KEY_UP); }
			tap(180, key == 2 ? KEY_BACK : KEY_DOWN);
			if (key == 1) { r = play(&s); CHECK(r->end == WAITS); state(&s, i, 10, 2, CCS_PLAN); s.tale = CCT_ZOOM; tap(60, KEY_UP); tap(180, KEY_DOWN); tap(240, KEY_DOWN); }
			r = play(&s);
			CHECK(r->end == BECOMES && r->s.scene == CCS_MAP && r->s.tale != CCT_ZOOM && r->s.place == i && r->s.steps == s.steps);
		}
	}
}

/* A monument: Loti looks up at it, any key, what there is to say of it, OK; and he
 * stands where he stood.  Back while he looks does not leave the game. */
static void landmarks(void)
{
	static const struct { short place, hx; } at[] = { { 1979, 2 }, { 503, 12 }, { 567, 24 }, { 792, 6 }, { 792, 24 }, { 2261, 8 } };
	CcState s;
	const Run *r;
	int i, k;

	for (i = 0; i < (int) (sizeof at / sizeof at[0]); i++) for (k = 0; k < 4; k++) {
		state(&s, at[i].place, at[i].hx, 5, CCS_WALK);
		tap(60, KEY_UP);
		if (k) tap(120, k == 1 ? KEY_BACK : KEY_DOWN);
		if (k > 1) tap(180, KEY_OK);
		if (k > 2) tap(240, KEY_BACK);
		r = play(&s);
		CHECK(r->end == (k > 2 ? QUITS : WAITS) && r->s.place == s.place && r->s.hx == s.hx && r->s.hy == s.hy);
	}
}

/* An advertising column: a notice, another one the next time, and he stands where he stood. */
static void columns(void)
{
	static unsigned char before[GUI_W * GUI_H / 8];
	CcState s;
	CcPlace p, q;
	Street v;
	const Run *r;
	char path[200];
	int city, i, j, k, x = 0, y = 0, read = 0, hunted = 0;

	snprintf(path, sizeof path, "%s/warsaw.world", source);
	city = open(path, O_RDONLY);
	for (i = 0; i < world.places && read < 24; i += 7) {
		if (!cc_place(city, &world, (unsigned) i, &p) || p.kind != CC_STREET) continue;
		k = p.out[CC_V] != CC_NONE && cc_place(city, &world, p.out[CC_V], &q) ? q.kind : 0;
		view_make(&p, (unsigned) i, k, v);
		for (j = 0; j < view_w * view_h; j++) {
			x = 2 * (j % view_w); y = 2 * (j / view_w) + 1;	/* from below, in no road */
			if (V_POSTERS(&p, v[y / 2][x / 2]) && y < 2 * view_h - 2 && view_leads(&p, v, x, y) && view_open(v, x, y) && v[y / 2 + 1][x / 2] <= V_PAVE2) break;
		}
		if (j == view_w * view_h) continue;
		read++;
		state(&s, i, 7, 2, CCS_WALK); s.hx = (uint8_t) x; s.hy = (uint8_t) y;
		r = play(&s); CHECK(r->end == WAITS);
		memcpy(before, r->lcd, sizeof before);
		for (k = 0; k < 2 * view_h - 1 && read % 2; k++) {	/* who reads has not got away */
			int hx = x < 8 ? 2 * view_w - 2 : 0, hy = k;

			if (!view_open(v, hx, hy) || !view_hunt(v, &hx, &hy, x, y)) continue;
			s.hunt = CC_CHASE; s.being = 0; cc_hunt_at(&s, x < 8 ? 2 * view_w - 2 : 0, k); hunted++;
			break;
		}
		tap(20, KEY_UP);
		r = play(&s);
		CHECK(r->end == BECOMES && r->s.scene == CCS_SIGN && r->s.foe_hp == CC_SIGN_NOTES);
		CHECK(r->s.place == i && r->s.hx == x && r->s.hy == y && !r->s.hunt == !s.hunt);
		s = r->s;
		r = play(&s); CHECK(r->end == WAITS && memcmp(before, r->lcd, sizeof before) != 0);
		for (k = 0; k < 2; k++) {
			tap(200, k ? KEY_BACK : KEY_OK);
			r = play(&s);
			CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.place == i && r->s.hx == x && r->s.hy == y);
		}
		for (k = 0; read == 1 && k < 2; k++) {	/* Loti has found a snake, and writes one himself */
			cc_alfred(&s, CCA_FOUND); s.coins = k ? 253 : 3;
			tap(200, KEY_OK); tap(300, KEY_OK);
			r = play(&s); CHECK(CC_ALFRED(&r->s) == CCA_WRITTEN && r->s.coins == (k ? 255 : 3 + CC_FINDER));
			CHECK(r->end == BECOMES && r->s.scene == CCS_WALK);
		}
	}
	close(city);
	CHECK(read == 24 && hunted > 4);
}

/* A game saved where a yard is shut now: he begins in the middle of the street. */
static void shut_in(void)
{
	CcState s;
	CcPlace p, q;
	Street v;
	const Run *r;
	char path[200];
	int city, i, k, x, y, found = 0;

	snprintf(path, sizeof path, "%s/warsaw.world", source);
	city = open(path, O_RDONLY);
	for (i = 0; i < world.places && found < 8; i++) {
		if (!cc_place(city, &world, (unsigned) i, &p) || p.kind != CC_STREET || p.look) continue;
		k = p.out[CC_V] != CC_NONE && cc_place(city, &world, p.out[CC_V], &q) ? q.kind : 0;
		view_make(&p, (unsigned) i, k, v);
		if (!view_leads(&p, v, VIEW_MIDX, VIEW_MID)) { CHECK(0); continue; }
		for (y = x = k = 0; y < 2 * view_h - 1 && !k; y++) for (x = 0; x < 2 * view_w - 1 && !k; x++)
			k = view_open(v, x, y) && !view_leads(&p, v, x, y);
		if (!k) continue;
		found++;
		state(&s, i, 7, 2, CCS_WALK); s.hx = (uint8_t) (x - 1); s.hy = (uint8_t) (y - 1);
		tap(100, KEY_BACK);
		r = play(&s);
		CHECK(r->end == QUITS && r->s.place == i && r->s.hx == VIEW_MIDX && r->s.hy == VIEW_MID);
	}
	close(city);
	CHECK(found == 8);
}

/* Zlote Tarasy: in from Zlota, down three stairs to the apple and up again; a chip
 * costs a coin, and without one there is none. */
/* The bars and Hala Koszyki: in through the wall of each, out by the door and by Back. */
static void pubs(void)
{
	static const int at[] = { 1326, 322, 583, 1645, 2655, 2357, 2188, 2502, 182, 242, 1894, 240, 218, 172, 338, 1770, 1710, 1711, 1773, 289, 1714, 1024, 2159, 676 };
	CcState s;
	const Run *r;
	int i, k, t;

	for (i = 0; i < 24; i++) {
		state(&s, at[i], 2, 5, CCS_WALK);
		tap(60, KEY_UP); tap(120, KEY_OK);
		r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_PUB && r->s.place == at[i]);
		for (k = 0; k < 2; k++) {
			s = r->s; s.scene = CCS_PUB; s.place = (uint16_t) at[i];
			tap(60, k ? KEY_BACK : KEY_DOWN);
			r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.place == at[i] && r->s.hy == 5);
		}
	}
	/* the Robot Bar: up to the counter, his word; nuts, a beer, and the can, once */
	state(&s, 2357, 2, 5, CCS_PUB); s.coins = 20; s.hp = 5;
	t = 60;
	for (i = 0; i < 4; i++) tap(t += 40, KEY_UP);
	tap(t += 40, KEY_OK);
	tap(t += 40, KEY_DOWN); tap(t += 40, KEY_OK); tap(t += 40, KEY_OK);			/* nuts */
	tap(t += 40, KEY_UP); tap(t += 40, KEY_OK); tap(t += 40, KEY_OK);			/* beer */
	tap(t += 40, KEY_DOWN); tap(t += 40, KEY_DOWN);
	for (i = 0; i < 4; i++) tap(t += 40, KEY_OK);
	tap(t += 40, KEY_BACK); tap(t += 40, KEY_BACK);
	r = play(&s);
	CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.pubs == CCU_FLUID && r->s.coins == 20 - 1 - 2 - 3);
	CHECK(r->s.hp == r->s.hpmax && r->s.tipsy);
	/* the two dear restaurants, the first time and again; and one of Poznanska */
	for (i = 0; i < 5; i++) {
		int life, magic, k2;

		state(&s, i == 4 ? 240 : i & 1 ? 1894 : 242, 2, 5, CCS_PUB);
		if (i > 1) s.pubs = CCU_PARLOR | CCU_SOLAR;
		s.coins = 60; s.hp = 5; s.mp = 1;
		life = s.hpmax + CC_FEAST * (i == 0); magic = s.mpmax + CC_FEAST * (i == 1);
		t = 60;
		for (k2 = 0; k2 < 4; k2++) tap(t += 40, KEY_UP);
		tap(t += 40, KEY_OK); tap(t += 40, KEY_OK); tap(t += 40, KEY_OK);
		if (i < 2) tap(t += 40, KEY_OK);
		tap(t += 40, KEY_BACK); tap(t += 40, KEY_BACK);
		r = play(&s);
		CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.coins == 60 - (i == 4 ? CC_COURSE : CC_COURSES));
		CHECK(r->s.hpmax == life && r->s.hp == life && r->s.mpmax == magic && r->s.mp == magic);
	}
	/* a beer and a glass of water in Poznanska: sober again */
	state(&s, 338, 2, 5, CCS_PUB); s.coins = 7; s.hp = 5;
	t = 60;
	for (i = 0; i < 4; i++) tap(t += 40, KEY_UP);
	tap(t += 40, KEY_OK); tap(t += 40, KEY_DOWN); tap(t += 40, KEY_OK); tap(t += 40, KEY_OK);
	tap(t += 40, KEY_DOWN); tap(t += 40, KEY_OK); tap(t += 40, KEY_OK);
	tap(t += 40, KEY_UP); tap(t += 40, KEY_UP); tap(t += 40, KEY_OK); tap(t += 40, KEY_OK);	/* no dinner for the last coin */
	tap(t += 40, KEY_BACK); tap(t += 40, KEY_BACK);
	r = play(&s); CHECK(r->end == BECOMES && r->s.coins == 1 && r->s.hp == r->s.hpmax && !r->s.tipsy);
	/* Solec: a drink that mends all of him; soup, then dumplings */
	state(&s, 1770, 2, 5, CCS_PUB); s.coins = 41; s.hp = 5; s.mp = 1;
	t = 60;
	for (i = 0; i < 4; i++) tap(t += 40, KEY_UP);
	tap(t += 40, KEY_OK);
	for (i = 0; i < 3; i++) tap(t += 40, KEY_DOWN);
	for (i = 0; i < 4; i++) tap(t += 40, KEY_OK);				/* and none for the last coin */
	tap(t += 40, KEY_BACK); tap(t += 40, KEY_BACK);
	r = play(&s); CHECK(r->end == BECOMES && r->s.coins == 1 && r->s.hp == r->s.hpmax && r->s.mp == r->s.mpmax && r->s.tipsy);
	state(&s, 1710, 2, 5, CCS_PUB); s.coins = 5; s.hp = 1;
	t = 60;
	for (i = 0; i < 4; i++) tap(t += 40, KEY_UP);
	for (i = 0; i < 3; i++) tap(t += 40, KEY_OK);
	tap(t += 40, KEY_BACK); tap(t += 40, KEY_BACK);
	r = play(&s); CHECK(r->end == BECOMES && r->s.coins == 4 && r->s.hp == 6);
	/* Grasshoper: bread at the till; work, the manager, and he leaves the pallets */
	state(&s, 1773, 2, 5, CCS_PUB); s.coins = 5;
	k = s.pack[CCI_BREAD];
	r = play(&s); CHECK(r->end == WAITS && r->s.nerd == CC_HOPER);		/* on the page Quests from now on */
	t = 60;
	tap(t += 40, KEY_UP); tap(t += 40, KEY_UP);
	tap(t += 40, KEY_RIGHT); tap(t += 40, KEY_RIGHT);
	for (i = 0; i < 3; i++) tap(t += 40, KEY_OK);				/* a word, bread, sold */
	for (i = 0; i < 3; i++) tap(t += 40, KEY_DOWN);
	tap(t += 40, KEY_OK); tap(t += 40, KEY_OK);				/* work: ask the manager */
	for (i = 0; i < 7; i++) tap(t += 40, KEY_LEFT);
	tap(t += 40, KEY_OK); tap(t += 40, KEY_LEFT);				/* he asks; yes; how to drive */
	tap(t += 40, KEY_OK); tap(t += 40, KEY_OK);
	tap(t += 40, KEY_BACK); tap(t += 40, KEY_OK);				/* he gives up: no pay */
	tap(t += 40, KEY_BACK);
	r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.coins == 4 && r->s.pack[CCI_BREAD] == k + 1);
	/* no coins, no beer */
	state(&s, 1326, 2, 5, CCS_PUB); s.coins = 1; s.hp = 5;
	t = 60;
	for (i = 0; i < 4; i++) tap(t += 40, KEY_UP);
	for (i = 0; i < 3; i++) tap(t += 40, KEY_OK);
	tap(t += 40, KEY_BACK); tap(t += 40, KEY_BACK);
	r = play(&s); CHECK(r->end == BECOMES && r->s.coins == 1 && r->s.hp == 5 && !r->s.tipsy);
	/* Edurne, in the No Button: the first time his magic is back */
	state(&s, 1645, 2, 5, CCS_PUB); s.mp = 1;
	t = 60;
	for (i = 0; i < 2; i++) tap(t += 40, KEY_UP);
	for (i = 0; i < 5; i++) tap(t += 40, KEY_RIGHT);
	tap(t += 40, KEY_UP); tap(t += 40, KEY_UP);
	for (i = 0; i < 4; i++) tap(t += 40, KEY_OK);
	tap(t += 40, KEY_BACK);
	r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.pubs == CCU_EDURNE && r->s.mp == r->s.mpmax);
}

/* From the door to whoever is behind the counter, and their word. */
static int asks_for(int t)
{
	int i;

	for (i = 0; i < 4; i++) tap(t += 40, KEY_UP);
	tap(t += 40, KEY_OK);
	return t;
}

/* The five other restaurants, and the four buildings that move. */
static void movers(void)
{
	CcState s;
	const Run *r;
	int i, k, t;

	/* khinkali: with his hands, then with a fork; Back is no answer */
	for (k = 0; k < 3; k++) {
		state(&s, 289, 2, 5, CCS_PUB); s.coins = 3; s.hp = 2;
		t = asks_for(60);
		tap(t += 40, KEY_OK); tap(t += 40, k == 0 ? KEY_LEFT : k == 1 ? KEY_RIGHT : KEY_BACK);
		if (k < 2) tap(t += 40, KEY_OK);
		tap(t += 40, KEY_BACK); tap(t += 40, KEY_BACK);
		r = play(&s); CHECK(r->end == BECOMES && r->s.coins == (k < 2 ? 1 : 3) && r->s.hp == (k == 0 ? r->s.hpmax : k == 1 ? 7 : 2));
	}
	/* the long menu: the first five are out, the sixth is there */
	state(&s, 1714, 2, 5, CCS_PUB); s.coins = 4; s.hp = 2;
	t = asks_for(60);
	for (i = 0; i < 5; i++) { tap(t += 40, KEY_OK); tap(t += 40, KEY_OK); tap(t += 40, KEY_DOWN); }
	tap(t += 40, KEY_OK); tap(t += 40, KEY_OK);
	tap(t += 40, KEY_BACK); tap(t += 40, KEY_BACK);
	r = play(&s); CHECK(r->end == BECOMES && r->s.coins == 1 && r->s.hp == r->s.hpmax);
	/* the belt: six coins, the rules, he gives up after a try */
	state(&s, 1024, 2, 5, CCS_PUB); s.coins = 7; s.hp = 5;
	t = asks_for(60);
	for (i = 0; i < 3; i++) tap(t += 40, KEY_OK);
	tap(t += 200, KEY_OK); tap(t += 100, KEY_BACK); tap(t += 40, KEY_OK);
	tap(t += 40, KEY_BACK); tap(t += 40, KEY_BACK);
	r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.coins == 1 && r->s.hp >= 3);
	/* the quarrel: he takes the side of the pineapple, and his pizza is a coin */
	state(&s, 2159, 2, 5, CCS_PUB); s.coins = 2; s.hp = 2;
	t = 60;
	for (i = 0; i < 4; i++) tap(t += 40, KEY_LEFT);
	tap(t += 40, KEY_OK); tap(t += 40, KEY_LEFT); tap(t += 40, KEY_OK);
	tap(t += 40, KEY_RIGHT);
	t = asks_for(t);
	tap(t += 40, KEY_OK); tap(t += 40, KEY_OK);
	tap(t += 40, KEY_BACK); tap(t += 40, KEY_BACK);
	r = play(&s); CHECK(r->end == BECOMES && r->s.slice == CCS_SUN && r->s.coins == 1 && r->s.hp == 12);
	/* the pea, and all that there is to say of it */
	state(&s, 676, 2, 5, CCS_PUB); s.coins = 11; s.mp = 1;
	t = asks_for(60);
	for (i = 0; i < 8; i++) tap(t += 40, KEY_OK);
	tap(t += 40, KEY_BACK); tap(t += 40, KEY_BACK);
	r = play(&s); CHECK(r->end == BECOMES && r->s.coins == 1 && r->s.dined == CCD_PEA && r->s.mpmax == s.mpmax + 1 && r->s.mp == r->s.mpmax);
	/* those that move: each is drawn when the game does not know where it is; he
	 * walks in, and when he comes out it stands in another street */
	state(&s, 1306, 2, 5, CCS_WALK);
	tap(60, KEY_BACK);
	r = play(&s);
	for (i = 0; i < CC_ROAMS; i++) {
		CHECK(CC_ROAM(&r->s, i) && CC_ROAM(&r->s, i) != 1306);
		for (k = 0; k < i; k++) CHECK(CC_ROAM(&r->s, i) != CC_ROAM(&r->s, k));
	}
	for (i = 0; i < CC_ROAMS; i++) {
		state(&s, 1306, 2, 5, CCS_WALK);
		CC_ROAM(&s, 0) = 2168; CC_ROAM(&s, 1) = 1458; CC_ROAM(&s, 2) = 942; CC_ROAM(&s, 3) = 630; CC_ROAM(&s, i) = 1306;
		tap(60, KEY_UP); tap(120, KEY_OK);
		r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_PUB && CC_ROAM(&r->s, i) == 1306);
		s = r->s; s.coins = 30; s.hp = 3; s.mp = 1;
		t = asks_for(60);
		tap(t += 40, KEY_OK); tap(t += 40, KEY_OK);		/* a box, a beer, grog, the paper */
		tap(t += 40, KEY_BACK); tap(t += 40, KEY_BACK); tap(t += 40, KEY_OK);
		r = play(&s);
		CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.place == 1306 && r->s.coins == (i == 1 ? 28 : i == 3 ? 29 : 27));
		for (k = 0; k < CC_ROAMS; k++) CHECK(k == i ? CC_ROAM(&r->s, k) && CC_ROAM(&r->s, k) != 1306 : CC_ROAM(&r->s, k) == CC_ROAM(&s, k));
		s = r->s;						/* and the wall is a wall again */
		tap(60, KEY_UP); tap(120, KEY_BACK);
		r = play(&s); CHECK(r->end == QUITS && r->s.scene == CCS_WALK);
	}
	/* news of them behind a bar: it costs nothing and moves nothing */
	state(&s, 1326, 2, 5, CCS_PUB); s.coins = 3;
	CC_ROAM(&s, 0) = 2168; CC_ROAM(&s, 1) = 1458; CC_ROAM(&s, 2) = 942; CC_ROAM(&s, 3) = 630;
	t = asks_for(60);
	tap(t += 40, KEY_DOWN); tap(t += 40, KEY_DOWN);
	for (i = 0; i < 6; i++) tap(t += 40, KEY_OK);
	tap(t += 40, KEY_BACK); tap(t += 40, KEY_BACK);
	r = play(&s); CHECK(r->end == BECOMES && r->s.coins == 3 && !memcmp(r->s.roams, s.roams, sizeof s.roams) && r->s.later[0] == s.later[0]);
	/* the last kiosk: what is first in the window.  Without the pistol, the paper; he
	 * does not ask for a battery, whatever else he has.  With it, a battery: for a flat
	 * one, for one that still hums, and without the coins */
	for (i = 0; i < 6; i++) {
		static const uint8_t has[] = { 0, CCG_BOOK, CCG_PISTOL, CCG_PISTOL | CCG_DRILL | CCG_VOTE | 1 << 4, CCG_PISTOL | 3 << 4, CCG_PISTOL };
		static const uint8_t then[] = { 0, CCG_BOOK, CCG_PISTOL | 5 << 4, CCG_PISTOL | CCG_DRILL | CCG_VOTE | 6 << 4, CCG_PISTOL | 3 << 4, CCG_PISTOL };
		static const uint8_t coins[] = { 19, 19, 12, 12, 20, 7 };

		state(&s, 1306, 2, 5, CCS_WALK);
		CC_ROAM(&s, 0) = 2168; CC_ROAM(&s, 1) = 1458; CC_ROAM(&s, 2) = 942; CC_ROAM(&s, 3) = 1306;
		s.haunt = has[i]; s.coins = i == 5 ? 7 : 20;
		tap(60, KEY_UP); tap(120, KEY_OK);
		r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_PUB);
		s = r->s;
		t = 60;
		for (k = 0; k < 3; k++) tap(t += 40, KEY_OK);		/* a word; the first row; and what came of it */
		tap(t += 40, KEY_BACK); tap(t += 40, KEY_OK);
		r = play(&s);
		CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.haunt == then[i] && r->s.coins == coins[i] && r->s.paper == (i < 2));
		CHECK(CC_ROAM(&r->s, 3) && CC_ROAM(&r->s, 3) != 1306 && r->s.roams[0] == 2168);
	}
	/* the first news, with a flat pistol: of the kiosk, wherever he asks.  The screen
	 * is another one when the kiosk is in another street; without the pistol that is
	 * so in one of four */
	for (k = 0; k < 3; k++) for (i = 0; i < 8; i++) {
		static const uint8_t row[] = { 4, 3, 2 };	/* of the news, in the three */
		static uint8_t lcd[2][sizeof r->lcd];
		int n, m;

		for (n = 0; n < 2; n++) {
			state(&s, 1306, 2, 5, CCS_PUB);
			CC_ROAM(&s, 0) = 2168; CC_ROAM(&s, 1) = 1458; CC_ROAM(&s, 2) = 942; CC_ROAM(&s, k) = 1306;
			CC_ROAM(&s, 3) = n ? 189 : 1167;
			s.steps = (uint32_t) (1000 + i % 4); s.haunt = i < 4 ? CCG_PISTOL : 0;
			t = asks_for(60);
			for (m = 0; m < row[k]; m++) tap(t += 40, KEY_DOWN);
			tap(t += 40, KEY_OK);
			r = play(&s); CHECK(r->end == WAITS);
			memcpy(lcd[n], r->lcd, sizeof lcd[n]);
		}
		if (i < 4) CHECK(memcmp(lcd[0], lcd[1], sizeof lcd[0]));
	}
	/* Ryszard: the question, and then six lines, one after the other, to the end */
	{
		static uint8_t lcd[8][sizeof r->lcd];
		char path[200];

		snprintf(path, sizeof path, "%s/pins", home);
		for (i = 0; i < 8; i++) {
			unlink(path);		/* or he goes on where he was broken off */
			state(&s, 189, 10, 2, CCS_WALK);
			tap(60, KEY_UP); tap(120, KEY_UP);
			t = 200;
			for (k = 0; k < i; k++) tap(t += 60, k ? KEY_OK : KEY_LEFT);
			r = play(&s); CHECK(r->end == WAITS);
			memcpy(lcd[i], r->lcd, sizeof lcd[i]);
			for (k = 0; k < i; k++) CHECK(memcmp(lcd[i], lcd[k], sizeof lcd[i]));
		}
	}
	/* a game of 1.54 that goes on in here does not know the kiosk yet */
	state(&s, 1306, 2, 5, CCS_PUB); CC_ROAM(&s, 0) = 1306; CC_ROAM(&s, 3) = 0;
	tap(60, KEY_BACK); tap(120, KEY_OK); tap(200, KEY_BACK);
	r = play(&s); CHECK(r->end == BECOMES && CC_ROAM(&r->s, 3) && CC_ROAM(&r->s, 3) != 1306);
	/* the kiosk is shut a fifth of the time.  At 1306 it shuts after 34 seconds, and
	 * opens 12 later; nothing is pressed meanwhile, and the picture changes */
	{
		static uint8_t lcd[3][sizeof r->lcd];
		static const int at[] = { 20, 36, 48 };		/* seconds */

		CHECK(cc_kiosk(1000000000, 1306) == -34);
		for (i = 0; i < 3; i++) {
			state(&s, 1306, 2, 5, CCS_WALK); CC_ROAM(&s, 3) = 1306;
			event(60L * at[i], NOTHING, 0);
			r = play(&s); CHECK(r->end == WAITS);
			memcpy(lcd[i], r->lcd, sizeof lcd[i]);
			state(&s, 1306, 2, 5, CCS_WALK); CC_ROAM(&s, 3) = 1306;
			tap(60L * at[i], KEY_UP); tap(60L * at[i] + 60, KEY_OK);
			r = play(&s);
			if (i != 1) CHECK(r->end == BECOMES && r->s.scene == CCS_PUB);
			else {		/* he reads the card, waits, and at 46 it opens */
				CHECK(r->end == WAITS && r->s.scene == CCS_WALK && CC_ROAM(&r->s, 3) == 1306);
				state(&s, 1306, 2, 5, CCS_WALK); CC_ROAM(&s, 3) = 1306;
				tap(60L * 36, KEY_UP); tap(60L * 37, KEY_OK); tap(60L * 47, KEY_UP); tap(60L * 48, KEY_OK);
				r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_PUB);
			}
		}
		CHECK(memcmp(lcd[0], lcd[1], sizeof lcd[0]) && !memcmp(lcd[0], lcd[2], sizeof lcd[0]));
	}
	/* which look it has is settled at the window, open or shut, and not by passing */
	for (i = 0; i < 3; i++) {
		int look;

		state(&s, 1306, 2, 5, CCS_WALK); CC_ROAM(&s, 3) = 1306; look = CC_KIOSK_LOOK(&s);
		if (i < 2) { tap(60L * (i ? 36 : 5), KEY_UP); tap(60L * (i ? 37 : 6), KEY_OK); }
		if (i == 2) tap(60, KEY_LEFT);
		r = play(&s);
		CHECK((r->s.smokes & (CCZ_LOOKED | CCZ_GLASS)) == (i == 2 ? 0 : CCZ_LOOKED | (look ? CCZ_GLASS : 0)));
	}
	/* the look tells the ware: birch water or the magazine, never both */
	for (i = 0; i < 4; i++) {
		state(&s, 1306, 2, 5, CCS_PUB); CC_ROAM(&s, 3) = 1306;
		s.smokes = (uint8_t) (CCZ_LOOKED | (i & 1 ? CCZ_GLASS : 0)); s.haunt = i & 2 ? CCG_PISTOL : 0; s.coins = 9;
		t = 60; tap(t += 40, KEY_OK);
		for (k = 0; k < 4 + (i >> 1); k++) tap(t += 40, KEY_DOWN);
		tap(t += 40, KEY_OK); tap(t += 40, KEY_OK); tap(t += 40, KEY_BACK); tap(t += 40, KEY_OK);
		r = play(&s); CHECK(r->end == BECOMES && r->s.wares == (i & 1 ? CCW_BAJTEK : CCW_BIRCH) && r->s.coins == 9 - CC_WARE);
	}
	/* in the bag: it washes; for the paint it asks first; the magazine does nothing */
	for (i = 0; i < 6; i++) {
		state(&s, 799, 8, 2, CCS_BAG); s.euros = 0;
		s.wares = i == 5 ? CCW_BAJTEK : CCW_BIRCH;
		if (i == 1) s.venom = 5;
		if (i == 2) s.trucks = CCV_DOG;
		if (i == 3 || i == 4) { s.ward = 1; s.wares |= CCW_PAINTED; }
		(void) into(0); tap(180, KEY_OK);
		tap(240, i == 3 ? KEY_LEFT : i == 4 ? KEY_RIGHT : KEY_OK); tap(300, KEY_OK); tap(360, KEY_BACK); tap(420, KEY_BACK); tap(480, KEY_BACK);
		r = play(&s); CHECK(r->end == BECOMES);
		CHECK(!r->s.venom && !r->s.trucks && r->s.ward == (i == 4) && r->s.wares == (i == 0 ? CCW_BIRCH : i == 4 ? CCW_BIRCH | CCW_PAINTED : i == 5 ? CCW_BAJTEK : 0));
	}
	/* who goes past does not find it there again, and the others stay where they are;
	 * who only looks at his things does */
	for (i = 0, k = 0; i < 4; i++) {
		static const uint8_t from[4][3] = { { 0, 2, KEY_LEFT }, { 14, 2, KEY_RIGHT }, { 7, 0, KEY_UP }, { 7, 4, KEY_DOWN } };
		int m;

		state(&s, 1306, from[i][0], from[i][1], CCS_WALK);
		CC_ROAM(&s, 0) = 2168; CC_ROAM(&s, 1) = 1458; CC_ROAM(&s, 2) = 942; CC_ROAM(&s, 3) = 1306;
		for (m = 0; m < 4; m++) tap(60 + 60 * m, from[i][2]);
		r = play(&s);
		if (r->s.place == 1306) { CHECK(CC_ROAM(&r->s, 3) == 1306); continue; }
		k++;
		CHECK(CC_ROAM(&r->s, 3) != 1306 && CC_ROAM(&r->s, 3) != r->s.place && CC_ROAM(&r->s, 3) && !(r->s.smokes & CCZ_PASSED));
		CHECK(r->s.roams[0] == 2168 && r->s.roams[1] == 1458 && r->s.roams[2] == 942);
	}
	CHECK(k);
	state(&s, 1306, 7, 2, CCS_WALK); CC_ROAM(&s, 3) = 1306;
	tap(60, KEY_OK); r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_BAG);
	s = r->s; s.scene = CCS_WALK; tap(60, KEY_BACK);
	r = play(&s); CHECK(CC_ROAM(&r->s, 3) == 1306);
	/* the row below it is the same for both: a ticket, with one row less to go */
	for (i = 0; i < 2; i++) {
		state(&s, 1306, 2, 5, CCS_PUB); CC_ROAM(&s, 3) = 1306;
		s.haunt = i ? CCG_PISTOL : 0; s.coins = 3;
		t = 60; tap(t += 40, KEY_OK);
		for (k = 0; k < 1 + i; k++) tap(t += 40, KEY_DOWN);
		tap(t += 40, KEY_OK); tap(t += 40, KEY_OK); tap(t += 40, KEY_BACK); tap(t += 40, KEY_OK);
		r = play(&s); CHECK(r->end == BECOMES && r->s.tickets == 1 && r->s.coins == 2 && r->s.haunt == s.haunt);
	}
	/* and below that, cigarettes and a lighter, once each: the second time he has them */
	for (i = 0; i < 4; i++) {
		state(&s, 1306, 2, 5, CCS_PUB); CC_ROAM(&s, 3) = 1306;
		s.haunt = i & 2 ? CCG_PISTOL : 0; s.coins = 9;
		t = 60; tap(t += 40, KEY_OK);
		for (k = 0; k < 2 + (i & 1) + (i >> 1); k++) tap(t += 40, KEY_DOWN);
		for (k = 0; k < 4; k++) tap(t += 40, KEY_OK);
		tap(t += 40, KEY_BACK); tap(t += 40, KEY_OK);
		r = play(&s);
		CHECK(r->end == BECOMES && r->s.smokes == (i & 1 ? CCZ_LIGHTER : CCZ_PACKET) && r->s.coins == (i & 1 ? 8 : 9 - CC_SMOKES));
	}
}

static void tarasy(void)
{
	CcState s;
	const Run *r;
	int i, t = 60;

	/* there is a picture for every tile of view.h */
	i = open("tiles", O_RDONLY); CHECK(lseek(i, 0, SEEK_END) == 32L * V_TILES); close(i);
	state(&s, CC_TARASY, 2, 5, CCS_WALK);
	tap(60, KEY_UP); tap(120, KEY_OK);
	r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_MALL);
	/* the ground floor: out again, at once and by Back */
	for (i = 0; i < 2; i++) {
		s = r->s; s.scene = CCS_MALL; s.place = CC_TARASY;
		tap(60, i ? KEY_BACK : KEY_DOWN);
		r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.place == CC_TARASY && r->s.hx == 2 && r->s.hy == 5);
	}
	/* from the lower car park down to the vault, and the apple is his */
	state(&s, CC_TARASY, 2, 5, CCS_MALL); s.tale = CCT_MALL;
	tap(60, KEY_DOWN);
	r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.place == world.vault && r->s.tale == CCT_MALL);
	s = r->s; r = play(&s);
	CHECK(r->end == BECOMES && r->s.scene == CCS_TALE && r->s.tale == CCT_APPLE && r->s.quest & CCQ_APPLE);
	/* and up from there */
	state(&s, (int) world.vault, 4, 2, CCS_WALK); s.quest |= CCQ_APPLE;
	tap(60, KEY_OK);
	r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_MALL && r->s.place == CC_TARASY && r->s.tale == CCT_MALL);
	/* two floors of cars, up to the shops; Back is the street */
	state(&s, CC_TARASY, 2, 5, CCS_MALL); s.tale = CCT_MALL;
	for (i = 0; i < 70; i++) tap(t += 40, KEY_UP);
	tap(t + 400, KEY_BACK); tap(t + 800, KEY_BACK);
	r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.place == CC_TARASY && r->s.tale == CCT_START);
}

/* The cards behind the wheels: the keys that win a deal, found by a search.  Of each
 * move the arrows to the card, OK, the arrows to where it goes, OK, L or R when he is
 * asked how many (all, one), and how many cards then go home by themselves. */
static const struct { unsigned char cast; int deal; const char *way; } win[2] = {
	{ 157, 852,
		"ouo0 douro1 dlourro2 dlourrro0 drrrrourro0 dlourro0 dllourrro0 dllourro0 drorrrro0 uodrrrro0 "
		"loulllo0 drrrouo0 dllourro1 dlouro0 dllourro0 drrorrrro0 rrolo0 ulodro0 rrrrourrro1 dllolo0 "
		"lllorrrro0 rrrolllo0 rrrrorro0 urrrodlo0 rorrroL2 lllourrro0 dlllourrro0 dlolloL0 rrouro0 "
		"dlouro0 dloullo8 dlloulllo0 drroro0 loullo0 droulo0 drourrro4 dllorroh" },
	{ 36, 815,
		"rrroulllo1 dlllourrrro2 dlollo0 rrrorrro0 rrrorro0 lourro0 dllourrro0 dllloro0 lorrrro2 rorrro0 "
		"rrorrro0 roullo0 lodlllo0 rrrouo0 douro0 loro0 dllouro0 dloro0 rrollo0 rroulo0 dllorrro3 "
		"rrrrouurrro1 dlouro1 dloullo0 lodrro0 lllouro0 dlorrro2 rrrrolllo5 llorroL3 ullorrro0 drroullo0 "
		"drrorro8 rrourro0 drrrrourrrro0 dorrrro0 rrrrouo1 dolllo0 rrroloc" },
};

/* So many moves of it from tick n on. */
static int cards(int n, const char *w, int moves)
{
	for (; *w && moves; w++) {
		if (*w == ' ') { moves--; continue; }
		if (*w >= '0' && *w <= '9') { n += 12 * (*w - '0'); continue; }
		if (*w >= 'a' && *w <= 'c') { n += 12 * (*w - 'a' + 10); continue; }
		tap(n += 20, *w == 'u' ? KEY_UP : *w == 'd' ? KEY_DOWN : *w == 'l' || *w == 'L' ? KEY_LEFT :
		    *w == 'r' || *w == 'R' ? KEY_RIGHT : KEY_OK);
	}
	return n;
}

/* From the palace's door to the safe, with the devil gone. */
static int to_safe(void)
{
	int k, n = 200;

	for (k = 0; k < 2; k++) tap(n += 20, KEY_UP);
	for (k = 0; k < 5; k++) tap(n += 20, KEY_LEFT);
	tap(n += 20, KEY_UP); tap(n += 20, KEY_UP);	/* the stair down */
	tap(n += 60, KEY_OK);				/* the flag */
	for (k = 0; k < 3; k++) tap(n += 20, KEY_DOWN);
	for (k = 0; k < 22; k++) tap(n += 20, KEY_RIGHT);
	tap(n += 20, KEY_UP); tap(n += 20, KEY_UP);
	for (k = 0; k < 3; k++) tap(n += 20, KEY_RIGHT);
	tap(n += 60, KEY_OK);				/* what is told there first */
	return n;
}

static int wheels(int n, int code)
{
	int k, d;

	for (k = 100; k; k /= 10) {
		for (d = 0; d < code / k % 10; d++) tap(n += 20, KEY_UP);
		tap(n += 20, KEY_RIGHT);
	}
	tap(n += 60, KEY_OK);
	return n;
}

static int table(FreeTable *t)
{
	char path[200];
	int fd, ok;

	snprintf(path, sizeof path, "%s/cards", home);
	fd = open(path, O_RDONLY);
	ok = fd >= 0 && read(fd, t, sizeof *t) == (int) sizeof *t && free_sound(t);
	(close)(fd);
	return ok;
}

static void patience(void)
{
	CcState s;
	const Run *r;
	Free f;
	FreeTable t;
	char path[200];
	int i, k, n;

	for (i = 0; i < 2; i++) {
		state(&s, 520, 10, 1, CCS_CULTURE); s.alone = CCA_MARCH; s.tour = CCU_SAFE; s.haunt = CCG_BOOK; s.cast = win[i].cast;
		CHECK((int) CC_CODE(&s) == win[i].deal);
		/* the wheels, three pages of rules, five moves, and he leaves: no pistol yet */
		n = wheels(to_safe(), win[i].deal);
		for (k = 0; k < 3; k++) tap(n += 60, KEY_OK);
		n = cards(n + 100, win[i].way, 5);
		tap(n += 60, KEY_BACK); tap(n += 60, KEY_RIGHT); tap(n += 60, KEY_OK); tap(n += 60, KEY_BACK);
		r = play(&s);
		CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && !(r->s.haunt & CCG_PISTOL));
		CHECK(table(&t) && t.deal == win[i].deal);
		free_deal(&f, (unsigned) win[i].deal);
		while (free_auto(&f)) ;
		CHECK(memcmp(&t, &f.t, sizeof t) != 0);
		/* the next time there are no wheels and no rules; five moves back, it is as dealt */
		n = to_safe();
		for (k = 0; k < 2; k++) {		/* what is taken back is only of this visit */
			tap(n += 60, KEY_BACK); tap(n += 60, KEY_LEFT);
		}
		tap(n += 60, KEY_BACK); tap(n += 60, KEY_UP);	/* dealt again */
		tap(n += 200, KEY_BACK); tap(n += 60, KEY_RIGHT); tap(n += 60, KEY_OK); tap(n += 60, KEY_BACK);
		r = play(&s);
		CHECK(r->end == BECOMES && table(&t) && !memcmp(&t, &f.t, sizeof t));
		/* five moves and all of them taken back */
		n = cards(to_safe() + 60, win[i].way, 5);
		for (k = 0; k < 6; k++) { tap(n += 60, KEY_BACK); tap(n += 60, KEY_LEFT); }
		tap(n += 60, KEY_BACK); tap(n += 60, KEY_RIGHT); tap(n += 60, KEY_OK); tap(n += 60, KEY_BACK);
		r = play(&s);
		CHECK(r->end == BECOMES && table(&t) && !memcmp(&t, &f.t, sizeof t));
		/* a card that is held is put back by Back, and OK twice sends it to a cell */
		n = to_safe() + 60;
		tap(n += 20, KEY_OK); tap(n += 20, KEY_BACK); tap(n += 20, KEY_OK);
		r = play(&s); CHECK(r->end == WAITS && table(&t) && !memcmp(&t, &f.t, sizeof t));
		n = to_safe() + 60;
		tap(n += 20, KEY_OK); tap(n += 20, KEY_BACK); tap(n += 20, KEY_OK); tap(n += 20, KEY_OK);
		r = play(&s);
		CHECK(r->end == WAITS && table(&t) && t.cell[0] == free_top(&f, 0) && t.n[0] == f.t.n[0] - 1);
		/* what is pressed while cards go home counts after it: the last move of these is
		 * one that sends some, and then the next card is taken in the same moment */
		{
			FreeTable slow;
			int m, moves = i ? 28 : 31, wait;

			for (wait = 0; wait < 2; wait++) {
				snprintf(path, sizeof path, "%s/cards", home); (void) truncate(path, 0);
				n = wheels(to_safe(), win[i].deal);
				for (k = 0; k < 3; k++) tap(n += 60, KEY_OK);
				m = cards(n + 100, win[i].way, moves);
				if (!wait) m = (int) (ev[evs - 2].at - START);	/* at once, not after them */
				tap(m += 14, KEY_RIGHT); tap(m += 20, KEY_OK); tap(m += 20, KEY_OK);
				r = play(&s); CHECK(r->end == WAITS && table(&t));
				if (wait) CHECK(!memcmp(&t, &slow, sizeof t));
				slow = t;
			}
		}
		/* a table that is damaged is dealt again, with the wheels before it */
		snprintf(path, sizeof path, "%s/cards", home);
		k = open(path, O_WRONLY); CHECK(pwrite(k, "\310", 1, 2) == 1 && !table(&t)); (close)(k);
		n = wheels(to_safe(), win[i].deal);
		for (k = 0; k < 3; k++) tap(n += 60, KEY_OK);
		n = cards(n + 100, win[i].way, 99);
		tap(n += 120, KEY_OK); tap(n += 60, KEY_OK); tap(n += 60, KEY_BACK);
		r = play(&s);
		CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.haunt == (CCG_BOOK | CCG_PISTOL));
		/* the end came before the pistol was saved: the won table is there, and is enough */
		CHECK(table(&t) && t.home[0] + t.home[1] + t.home[2] + t.home[3] == 52);
		n = to_safe();
		for (k = 0; k < 3; k++) tap(n += 60, KEY_OK);
		tap(n += 60, KEY_BACK);
		r = play(&s); CHECK(r->end == BECOMES && r->s.haunt == (CCG_BOOK | CCG_PISTOL));
		/* and who has won does not play again */
		s.haunt = CCG_BOOK | CCG_PISTOL; tap(to_safe() + 60, KEY_BACK);
		r = play(&s); CHECK(r->end == BECOMES && r->s.haunt == s.haunt);
	}
}

/* The haunted house: the ghost speaks until it draws a breath, any step wakes it;
 * the book under the bed is taken once; in the cellar its number opens the inner
 * door of the safe, and no other does; in a fight a shot is a shot. */
/* What he was born with, by keys: the last row is the guard, the second the attack. */
static void born(void)
{
	CcState s;
	CcPlace p;
	const Run *r;
	char path[200];
	int i, k, n, fd, seen = 0;

	snprintf(path, sizeof path, "%s/warsaw.world", source);
	fd = open(path, O_RDONLY); CHECK(cc_place(fd, &world, 799, &p)); close(fd);
	for (i = 0; i < 256; i += 3) {
		int guard, attack;

		state(&s, 799, 8, 2, CCS_FIGHT); s.being = 0; s.foe_hp = 9; s.hp = s.hpmax; s.mp = s.mpmax = 12; s.joy = 0;
		s.cast = (uint8_t) i; s.seed = (uint32_t) i * 7919 + 1; cc_ready(&s);
		guard = CC_GUARD(&s); attack = CC_ATTACK(&s); seen |= 1 << guard | 1 << attack;
		tap(100, KEY_UP); tap(200, KEY_OK); tap(300, KEY_OK);
		tap(400, KEY_BACK); if (guard != SP_BOLT) tap(500, KEY_BACK);	/* the refusal, then the game */
		r = play(&s);
		if (guard == SP_BOLT) {		/* he is off, unhurt, to a street next to it */
			for (k = 0; k < 4 && p.out[k] != r->s.place; k++) ;
			CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && k < 4 && r->s.hp == s.hp && r->s.mp >= 9 && r->s.wins == s.wins);
			continue;
		}
		/* the second OK is refused: it is on */
		CHECK(r->end == QUITS && r->s.scene == CCS_FIGHT && r->s.mp == 9 && CC_ON(&r->s) == (guard == SP_VANISH ? 2 : guard == SP_PANTS ? s.hpmax + 1 : 1));
		/* the game goes on later, with what is left of it; then the spell */
		s = r->s;
		tap(100, KEY_DOWN); tap(200, KEY_OK);
		for (n = 0; n < 4; n++) tap(300 + 100 * n, KEY_BACK);
		r = play(&s);
		CHECK(r->s.mp <= 9 && (r->end == QUITS || r->end == BECOMES) && CC_ILL(&r->s) <= 7);
	}
	CHECK(seen == (1 << SP_ALL) - 1);
	/* the spell that brings a new level tells it, in a window more than one that does not */
	for (n = 0, i = 1; i <= 40; i++) {
		int level[2], landed[2];

		for (k = 0; k < 2; k++) {
			state(&s, 799, 8, 2, CCS_FIGHT); s.being = 0; s.foe_hp = 60; s.hp = s.hpmax = 60; s.mp = 12; s.joy = 0;
			s.cast = 1; s.seed = (uint32_t) i * 7919; cc_ready(&s); s.uses[CC_ATTACK(&s)] = k ? 3 : 1;
			tap(100, KEY_DOWN); tap(200, KEY_OK);
			tap(400, KEY_BACK);			/* the window, or the game */
			r = play(&s);
			landed[k] = r->s.uses[CC_ATTACK(&s)] - s.uses[CC_ATTACK(&s)];
			level[k] = r->end;
			CHECK(cc_level(&r->s, CC_ATTACK(&s)) == (k && landed[k]));
		}
		CHECK(landed[0] == landed[1] && level[0] == QUITS && level[1] == (landed[1] ? WAITS : QUITS));
		n += landed[1];
	}
	CHECK(n > 15);
	/* the four rows of what everybody knows: each has a window, at the start and at the end */
	for (i = 0; i < 8; i++) {
		static Run list;

		state(&s, 799, 8, 2, CCS_BAG); s.joy = 0;
		if (i & 1) { memset(s.uses, 255, sizeof s.uses); s.hits = 0xFFFF; s.steps = 0xFFFFFFFFUL; s.legs = 24; }
		for (n = 0; n < 2; n++) {
			(void) into(1);
			for (k = 0; k <= i / 2; k++) tap(150 + 50 * k, KEY_UP);
			if (n) tap(400, KEY_OK);
			r = play(&s); CHECK(r->end == WAITS && r->s.scene == CCS_BAG);
			if (!n) list = *r;
		}
		CHECK(memcmp(list.lcd, r->lcd, sizeof list.lcd));
	}
	/* he drinks a flask, and then takes what he has learnt into use, and the other back */
	for (i = 1; i <= 20; i++) {
		int learnt, attack;

		state(&s, 799, 8, 2, CCS_BAG); s.joy = 0; s.flasks = 1; s.seed = (uint32_t) i * 7919;
		(void) into(0); tap(300, KEY_UP);
		tap(400, KEY_OK); tap(500, KEY_OK); tap(600, KEY_BACK); tap(700, KEY_BACK);
		r = play(&s);
		for (learnt = 0; learnt < SP_ALL && !(r->s.learnt >> learnt & 1); learnt++) ;
		CHECK(r->end == BECOMES && !r->s.flasks && learnt < SP_ALL && r->s.learnt == 1U << learnt && !r->s.attack && !r->s.guard);
		s = r->s; s.scene = CCS_BAG; attack = learnt < SP_ATTACKS;
		for (n = 0; n < 2; n++) {		/* it is the last row; what he is born with above it */
			(void) into(1);
			for (k = 0; k < (n ? attack ? 3 : 2 : 1); k++) tap(150 + 50 * k, KEY_UP);
			tap(400, KEY_OK); tap(500, KEY_OK); tap(600, KEY_BACK); tap(700, KEY_BACK);
			r = play(&s);
			CHECK(r->end == BECOMES && r->s.attack == (n || !attack ? 0 : learnt + 1) && r->s.guard == (n || attack ? 0 : learnt + 1));
			s = r->s; s.scene = CCS_BAG;
		}
	}
	/* fifty steps: two points more, once; 49 are not enough */
	for (n = 0, i = 800; i < 1000 && n < 30; i++) {
		state(&s, i, 14, 2, CCS_WALK); s.steps = n % 3 ? 49 : 48; s.legs = n % 3 == 2; s.hp = 9;
		tap(100, KEY_RIGHT); tap(200, KEY_RIGHT);
		tap(300, KEY_BACK); tap(400, KEY_BACK);	/* who greets him there, first */
		r = play(&s);
		if (r->s.steps != s.steps + 1) continue;
		CHECK(r->s.hpmax == (n % 3 == 1 ? 22 : 20) && r->s.legs == (n % 3 > 0) && r->s.hp >= (n % 3 == 1 ? 11 : 9));
		n++;
	}
	CHECK(n == 30);
}

static void haunt(void)
{
	CcState s;
	const Run *r;
	int i, k, n, code;

	for (i = 0; i < 4; i++) {
		state(&s, 998, 6, 1, CCS_HAUNT);
		s.haunt = i == 2 ? CCG_BOOK : 0;
		n = 200;
		for (k = 0; k < 9; k++) tap(n += 20, KEY_LEFT);		/* from 11 to 2 */
		for (k = 0; k < 4; k++) tap(n += 20, KEY_UP);		/* and into the bed */
		tap(n += 60, i == 1 ? KEY_RIGHT : KEY_LEFT);
		if (i != 1) tap(n += 60, KEY_OK);
		if (i < 3) tap(n += 60, KEY_BACK);
		r = play(&s);
		if (i < 3) CHECK(r->end == BECOMES && r->s.scene == CCS_WALK);
		else CHECK(r->end == WAITS);		/* it has said all, and the machine may sleep */
		CHECK(r->s.haunt == (i == 1 ? 0 : CCG_BOOK));
	}
	/* down and out */
	state(&s, 998, 6, 1, CCS_HAUNT); tap(200, KEY_DOWN);
	r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK);

	for (i = 0; i < 5; i++) {
		state(&s, 520, 10, 1, CCS_CULTURE); s.coins = 7; s.hp = 20; s.alone = CCA_MARCH; s.cast = (uint8_t) (41 * i);
		if (i) s.tour = CCU_SAFE;
		if (i == 4) s.haunt = CCG_PISTOL;
		code = (int) CC_CODE(&s) + (i == 2);
		n = to_safe();
		if (i && i < 4) {
			if (i == 3) tap(n += 60, KEY_BACK);
			else n = wheels(n, code);
			if (i == 2) tap(n += 60, KEY_OK);
			if (i == 1) {			/* the cards, and he leaves them */
				for (k = 0; k < 3; k++) tap(n += 60, KEY_OK);
				tap(n += 200, KEY_BACK); tap(n += 60, KEY_RIGHT); tap(n += 60, KEY_OK);
			}
		}
		tap(n += 60, KEY_BACK);
		r = play(&s);
		CHECK(r->end == BECOMES && r->s.scene == CCS_WALK);
		CHECK(r->s.tour == CCU_SAFE && r->s.coins == (i ? 7 : 12));
		CHECK(r->s.haunt == (i == 4 ? CCG_PISTOL : 0));
	}
	/* three shots: one a turn, ten each, and a win is a win */
	for (i = 0; i < 2; i++) {
		state(&s, 799, 8, 2, CCS_FIGHT);
		s.being = 0; s.foe_hp = i ? 10 : 15; s.haunt = CCG_PISTOL | CCG_VOTE | 3 << 4;
		tap(100, KEY_UP); tap(125, KEY_UP); tap(150, KEY_OK); tap(200, KEY_OK);	/* Skill, the first row */
		if (i) tap(300, KEY_OK); else tap(300, KEY_BACK);
		r = play(&s);
		CHECK(CC_SHOTS(&r->s) == 2);
		if (i) CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.wins == 1);
		else CHECK(r->end == QUITS && r->s.foe_hp == 5 && r->s.scene == CCS_FIGHT);
	}
}

/* The phone booths: the first takes him up and back for nothing, then any he has been in
 * is one point of magic away, there and back; and at a post the streets that found no
 * side of the screen are ways like the others. */
static void booths(void)
{
	CcState s;
	CcExtra row[CC_EXTRAS];
	const Run *r;
	char path[200];
	int i, k, n, fd, from = 910;

	state(&s, 1252, 10, 1, CCS_BOOTH); s.mp = 4;
	r = play(&s); CHECK(r->end == WAITS);		/* up there it hangs until a button */
	state(&s, 1252, 10, 1, CCS_BOOTH); s.mp = 4; tap(5000, KEY_OK);
	r = play(&s);
	CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.place == 1252 && r->s.mp == 4 && r->s.booths[0] == 1 && r->s.tale == CCT_STARS);
	/* he says it in the street, once */
	s = r->s; tap(200, KEY_OK); tap(300, KEY_OK); tap(400, KEY_BACK);
	r = play(&s); CHECK(r->end == QUITS && r->s.place == 1252 && r->s.tale != CCT_STARS);
	s = r->s; s.scene = CCS_WALK; tap(200, KEY_BACK);
	r = play(&s); CHECK(r->end == QUITS);
	for (i = 0; i < CC_BOOTHS; i++) for (k = 0; k < 4; k++) {	/* k: which row, and is there magic */
		int to = (i + 5) % CC_BOOTHS;

		state(&s, (int) cc_booth_at(i), 10, 1, CCS_BOOTH); s.mp = k == 2 ? 0 : 3;
		s.booths[to / 8] = (uint8_t) (1 << to % 8);
		if (k) tap(100, KEY_DOWN);
		if (k == 3) tap(200, KEY_BACK); else tap(200, KEY_OK);
		if (k == 2) tap(300, KEY_OK);
		if (k == 0) tap(5000, KEY_OK);
		r = play(&s);
		CHECK(r->end == BECOMES && r->s.scene == CCS_WALK);
		CHECK(r->s.place == (k == 1 ? cc_booth_at(to) : cc_booth_at(i)) && r->s.mp == (k == 1 ? 2 : k == 2 ? 0 : 3));
		CHECK(r->s.booths[i / 8] >> i % 8 & 1 && r->s.booths[to / 8] >> to % 8 & 1);
		CHECK((r->s.tale == CCT_STARS) == (k == 0));
	}
	snprintf(path, sizeof path, "%s/warsaw.world", source);
	fd = open(path, O_RDONLY);
	n = cc_extra(fd, &world, (unsigned) from, row);
	close(fd);
	CHECK(n > 0);
	for (i = 0; i < 4; i++) {	/* no row: the plan; the row: there; and Up again; Back */
		state(&s, from, 10, 2, CCS_WALK); s.angel = CCG_SLEPT; s.hy = (uint8_t) (2 * VIEW_LOW - 2);
		tap(100, KEY_DOWN);
		if (i) tap(200, KEY_DOWN);
		if (i == 2) tap(250, KEY_UP);
		tap(300, i == 3 ? KEY_BACK : KEY_OK);
		if (i & 1) for (k = 0; k < 6; k++) tap(500 + 60 * k, KEY_BACK);
		r = play(&s);
		if (i & 1) CHECK(r->s.place == (i == 1 ? row[0].to : from) && r->s.steps == s.steps + (i == 1));
		else CHECK(r->end == BECOMES && r->s.scene == CCS_PLAN && r->s.place == from);
	}
}

/* The crowd: whoever of the three he walks into, the next line is said; the page
 * of people knows them.  In the silence nobody comes, and after a shout they do. */
static void folk(void)
{
	static const int places[] = { 873, 962, 1037, 716, 793, 1181, 1253, 1322, 1392, 1459, 1393 };
	int i, k, c, d, x, y, n, fd = open("folk", O_RDONLY), wfd, group, talked = 0, alone = 0;
	CcPlace p, q;
	CcState s;
	const Run *r;
	Run one, two;
	Street v;
	char path[200], graph[200];

	snprintf(path, sizeof path, "%s/warsaw.world", source);
	snprintf(graph, sizeof graph, "%s/graph", home);
	wfd = open(path, O_RDONLY);
	CHECK(wfd >= 0);
	CHECK(fd >= 0);
	for (i = 0; i < 2 * (int) (sizeof places / sizeof *places); i++) {
		n = places[i / 2];
		state(&s, n, 7, 2, CCS_WALK); s.steps = (uint16_t) (300 + 300 * i); s.letter = i & 1 ? CCL_SHOUTED : 0;
		CHECK(cc_place(wfd, &world, (unsigned) n, &p));
		view_make(&p, (unsigned) n, p.out[CC_V] != CC_NONE && cc_place(wfd, &world, (unsigned) p.out[CC_V], &q) ? q.kind : 0, v);
		k = cc_area(fd, &s, (unsigned) n, &group);
		c = view_folk(&p, (unsigned) n, v);
		for (x = k = 0; c && !k && x <= 2 * view_w - 2; x++) for (d = 0; !k && d < CC_V; d += 2)
			if ((y = d == CC_N ? 2 * VIEW_UP + 1 : 2 * VIEW_LOW - 2) && view_open(v, x, y) && (view_touch(c, x, y, d) || view_touch(c + 1, x, y, d))) k = 1 + 8 * x + d;
		CHECK(k); k--;
		s.hx = (uint8_t) (k / 8); s.hy = (uint8_t) (k % 8 == CC_N ? 2 * VIEW_UP + 1 : 2 * VIEW_LOW - 2); d = k % 8 == CC_N ? KEY_UP : KEY_DOWN;
		if (group < 0) { alone++; r = play(&s); CHECK(r->end == WAITS && !r->s.stands && !r->s.hunt); continue; }
		one = *(r = play(&s)); CHECK(r->end == WAITS);
		for (k = 0; k < 7; k++) {	/* open and closed, all five and round again */
			tap(100 + 100 * k, d); if (k < 6) tap(150 + 100 * k, KEY_OK);
		}
		two = *play(&s);
		CHECK(two.end == WAITS && two.s.hx == s.hx && two.s.hp == s.hp && two.s.place == s.place);
		talked++; CHECK(memcmp(one.lcd, two.lcd, sizeof one.lcd));
	}
	CHECK(talked > 8 && alone > 5);
	/* he who runs after Loti stays outside the silence, and nobody meets him there */
	for (i = n = 0; i < 60; i++) {
		unlink(graph);
		state(&s, 1181, 0, 2, CCS_WALK); s.seed = 7919u * (unsigned) (i + 1); s.being = 0xFF; s.letter = i & 1 ? CCL_SHOUTED : 0;
		if (i < 8) { s.being = 0; s.hunt = CC_CHASE; s.hunt_at = CC_BEHIND; }
		tap(100, KEY_LEFT); tap(106, KEY_BACK);
		r = play(&s);
		if (r->s.place != 1253) continue;
		if (i & 1) { n += r->s.being != 0xFF; continue; }
		CHECK(!r->s.hunt && !r->s.stands && (i < 8 || r->s.being == 0xFF));
	}
	CHECK(n > 0);
	/* and what Radek teaches: the same walk with and without it */
	for (i = n = k = 0; i < 60; i++) for (d = 0; d < 2; d++) {
		unlink(graph);
		state(&s, 873, 0, 2, CCS_WALK); s.seed = 7919u * (unsigned) (i + 1); s.steps = 40; s.being = 0xFF;
		CHECK(cc_place(wfd, &world, 873, &p));
		s.radek = (uint8_t) (d ? CCK_DEAF | (i & 1 ? 1 : 9) : 0);
		tap(100, KEY_LEFT); tap(106, KEY_BACK);
		r = play(&s);
		if (r->s.place == 873) continue;
		if (!d) { n += r->s.being != 0xFF; continue; }
		k++;
		CHECK(!r->s.hunt && !r->s.stands && r->s.being == 0xFF && r->s.pebbles == s.pebbles && r->s.radek == (CCK_DEAF | (i & 1 ? 0 : 8)));
	}
	CHECK(n > 5 && k == 60);
	unlink(graph); close(fd); close(wfd);
}

/* Whom he walks into is on the People page, with a story, until a new game. */
static void people(void)
{
	static const char *const old = "rats";
	unsigned char bits[CC_MET], index[CC_PEOPLE_AT];
	char path[200];
	CcState s;
	const Run *r;
	Run none, one, page, two;
	int i, n, fd, file = open("people", O_RDONLY), all;

	CHECK(file >= 0 && read(file, index, sizeof index) == (int) sizeof index);
	all = (int) ((lseek(file, 0, SEEK_END) - CC_PEOPLE_AT) / (long) sizeof(CcPerson));
	snprintf(path, sizeof path, "%s/%s", home, old);
	unlink(path);
	state(&s, 799, 8, 2, CCS_PEOPLE);
	tap(100, KEY_OK); tap(200, KEY_DOWN); tap(300, KEY_UP);	/* nobody yet */
	none = *play(&s); CHECK(none.end == WAITS);
	for (i = 0; i < 2; i++) {		/* Mr. Angel, twice; he counts once */
		state(&s, 394, 8, 1, CCS_WALK);
		tap(100, KEY_UP); tap(120, KEY_RIGHT); tap(140, KEY_UP); tap(300, KEY_LEFT);
		(void) play(&s);
		fd = open(path, O_RDONLY); memset(bits, 0, sizeof bits);
		CHECK(fd >= 0 && lseek(fd, CC_MET_AT, SEEK_SET) == CC_MET_AT && read(fd, bits, sizeof bits) > 0);
		close(fd);
		for (n = 0; n < 8 * CC_MET; n++) CHECK((bits[n / 8] >> n % 8 & 1) == (n == index[CC_ANGEL]));
	}
	state(&s, 799, 8, 2, CCS_PEOPLE); one = *play(&s);
	CHECK(one.end == WAITS && memcmp(one.lcd, none.lcd, sizeof one.lcd));
	state(&s, 799, 8, 2, CCS_PEOPLE); tap(100, KEY_OK); page = *play(&s);
	CHECK(page.end == WAITS && memcmp(one.lcd, page.lcd, sizeof one.lcd));
	state(&s, 799, 8, 2, CCS_PEOPLE); tap(100, KEY_OK); tap(200, KEY_BACK);
	r = play(&s); CHECK(!memcmp(one.lcd, r->lcd, sizeof one.lcd));
	/* from his things and back */
	state(&s, 799, 8, 2, CCS_BAG); tap(100, KEY_DOWN); tap(200, KEY_OK);
	r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_PEOPLE);
	state(&s, 799, 8, 2, CCS_PEOPLE); tap(100, KEY_BACK);
	r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_BAG);
	/* everybody: every page can be drawn, Right goes round, Left back */
	fd = open(path, O_RDWR); memset(bits, 0xFF, sizeof bits);
	CHECK(lseek(fd, CC_MET_AT, SEEK_SET) == CC_MET_AT && write(fd, bits, sizeof bits) == (int) sizeof bits);
	close(fd);
	state(&s, 799, 8, 2, CCS_PEOPLE); tap(100, KEY_OK); page = *play(&s);
	for (n = 1; n <= all; n += n < all - 2 ? 19 : 1) {
		state(&s, 799, 8, 2, CCS_PEOPLE); tap(100, KEY_OK);
		for (i = 0; i < n; i++) tap(200 + 10 * i, KEY_RIGHT);
		two = *play(&s); CHECK(two.end == WAITS && (memcmp(page.lcd, two.lcd, sizeof page.lcd) == 0) == (n == all));
	}
	state(&s, 799, 8, 2, CCS_PEOPLE); tap(100, KEY_OK); tap(200, KEY_LEFT); tap(300, KEY_RIGHT);
	r = play(&s); CHECK(!memcmp(page.lcd, r->lcd, sizeof page.lcd));
	close(file);
	unlink(path);
}

static void things(void)
{
	CcState s;
	CcPlace p;
	const Run *r;
	char path[200];
	int i, k, n, fd, valutor = -1;

	snprintf(path, sizeof path, "%s/warsaw.world", source);
	fd = open(path, O_RDONLY);
	for (i = 0; i < world.places; i++)
		if (cc_place(fd, &world, (unsigned) i, &p) && p.poi == CC_MATTI + 1) valutor = i;
	close(fd);
	CHECK(valutor >= 0);

	/* the longest names under review fit their row (the sanitizer looks) */
	for (i = 0; i < CCI_KINDS; i++) {
		state(&s, 799, 8, 2, CCS_BAG);
		(void) CC_PUT(&s, i); s.frozen = (uint8_t) (i + 1); (void) into(0);
		r = play(&s); CHECK(r->end == WAITS);
	}
	/* the prologue: two pages about the exchange, five days, then the map */
	for (i = 6; i <= 7; i++) {
		int k;

		state(&s, world.home, 8, 2, CCS_TALE); s.tale = CCT_START;
		for (k = 0; k < i; k++) tap(100 + 60 * k, KEY_OK);
		r = play(&s); CHECK(i < 7 ? r->end == WAITS : r->end == BECOMES && r->s.scene == CCS_MAP);
		CHECK(!r->s.angel);		/* Mr. Angel asks in the city, not here */
	}
	/* the Cantore Valutor: in through his door, a row, and out again */
	for (i = 0; i < 4; i++) {
		int k, had = i < 3;

		state(&s, valutor, 10, 1, CCS_WALK);
		tap(100, KEY_UP); tap(200, KEY_OK); tap(300, KEY_UP);
		r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_VALUTOR);
		state(&s, valutor, 10, 1, CCS_VALUTOR);
		if (had) s.known |= CCK_VALENTINE;
		for (k = 0; k < i % 3 + 2; k++) tap(100 + 20 * k, KEY_DOWN);
		tap(200, KEY_OK); tap(300, KEY_OK); tap(400, KEY_BACK);
		r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK);
		CHECK(r->s.pebbles == (i == 0 ? 2 : 0) && r->s.dollars == (i == 1 ? 3 : 0));
		CHECK(!(r->s.known & CCK_VALENTINE) == (i != 2));
		state(&s, valutor, 10, 1, CCS_VALUTOR);		/* the last row leads out */
		tap(100, KEY_UP); tap(200, KEY_OK);
		r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK);
	}
	/* the grant: twenty gold coins, and then no more */
	state(&s, valutor, 10, 1, CCS_VALUTOR); s.euros = CC_GRANT;
	for (i = 0; i < 10; i++) tap(100 + 100 * i, KEY_OK);	/* five by one */
	tap(1100, KEY_DOWN);
	for (i = 0; i < 8; i++) tap(1200 + 100 * i, KEY_OK);	/* three by five, and once in vain */
	tap(2100, KEY_BACK);
	r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.euros == 0 && r->s.coins == 20);
	/* Barbara buys empties: five, 25 of an older game, too few, 25 that nobody carries, and Back */
	for (i = 0; i < 5; i++) {
		static const int had[5] = { 5, 26, 4, 5, 30 }, left[5] = { 0, 1, 4, 5, 30 }, paid[5] = { 1, 5, 0, 0, 0 };

		state(&s, 1563, 8, 2, CCS_BAR); s.empties = (uint8_t) had[i]; s.coins = 0;
		s.known = CCK_JOHN; s.pack[CCI_WINE] = CC_FEW;
		k = counter();
		tap(k += 40, KEY_OK);			/* no room for her bottle */
		for (n = 0; n < 3; n++) tap(k += 40, KEY_DOWN);
		tap(k += 60, KEY_OK);
		tap(k += 100, i == 4 ? KEY_BACK : i & 1 ? KEY_RIGHT : KEY_LEFT);
		if (i < 4) tap(k += 100, KEY_OK);
		tap(k += 100, KEY_BACK); tap(k += 40, KEY_BACK);
		r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK);
		CHECK(r->s.empties == left[i] && r->s.coins == paid[i]);
	}
	/* the crates at the end of the counter ask the same, without the menu */
	state(&s, 1563, 8, 2, CCS_BAR); s.empties = 7; s.coins = 0;
	for (k = 100, n = 0; n < 3; n++) tap(k += 20, KEY_UP);
	for (n = 0; n < 7; n++) tap(k += 20, KEY_LEFT);
	tap(k += 20, KEY_UP); tap(k += 60, KEY_LEFT); tap(k += 60, KEY_OK); tap(k += 60, KEY_BACK);
	r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.empties == 2 && r->s.coins == 1);
	/* the cyclists, each with a bag, a question and an answer */
	{
		static const struct { int being, coins, nut, bulb, bikes; const char *keys;
			int coins2, pebbles, hp, bikes2, bell; } c[] = {
			{ CC_COURIER, 1, 0, 0, 0, "olo", 0, 0, 1, 1, 0 },
			{ CC_COURIER, 0, 0, 0, 1, "olo", 0, 0, 0, 1, 0 },
			{ CC_COURIER, 1, 0, 0, 1, "oro", 1, 0, 0, 1, 0 },
			{ CC_COURIER, 1, 0, 0, 1, "obo", 1, 0, 0, 1, 0 },
			{ CC_CARGO, 0, 1, 0, 0, "oolo", 0, 5, 0, 2, 0 },
			{ CC_CARGO, 0, 1, 0, 0, "oorro", 0, 0, 0, 2, 0 },
			{ CC_CARGO, 0, 0, 0, 0, "oolooo", 0, 1, 0, 2, 0 },
			{ CC_SEEKER, 0, 0, 0, 0, "olo", 0, 0, 0, 4 | CCJ_BACK, 0 },
			{ CC_SEEKER, 0, 0, 0, 4, "oro", 0, 1, 0, 4, 0 },
			{ CC_WALKER, 0, 0, 0, 0, "o", 0, 0, 0, 8, 0 },
			{ CC_WALKER, 0, 0, 1, 0, "oro", 0, 0, 0, 8, 0 },
			{ CC_WALKER, 0, 0, 1, 8, "olooo", 0, 0, 0, 8 | CCJ_BELL, 1 },
			{ CC_WALKER, 0, 0, 1, 8 | CCJ_BELL, "o", 0, 0, 0, 8 | CCJ_BELL | CCJ_RUNG, 0 },
		};
		static const struct { int being, steps, posted; const char *keys; int coins, pebbles, posted2, rides; } g[] = {
			{ CC_SCOOTER, 1150, 0, "o", 1, 1, 0, 0 },
			{ CC_PATROL, 1150, 0, "olo", 1, 1, CCL_TOLD, 0 },
			{ CC_PATROL, 1150, 5, "oro", 1, 1, CCL_LIED | 5, 0 },
			{ CC_PATROL, 1150, 0, "obo", 1, 1, 0, 0 },
			{ CC_SCOOTER, 1151, CCL_TOLD, "o", 1, 0, CCL_TOLD, 0 },
			{ CC_SCOOTER, 1152, CCL_LIED, "lo", 1, 1, CCL_LIED, 1 },
			{ CC_SCOOTER, 1152, CCL_LIED, "ro", 1, 1, CCL_LIED, 0 },
			{ CC_PATROL, 1152, CCL_TOLD, "lo", 1, 1, CCL_TOLD, 1 },
			{ CC_PATROL, 1152, CCL_TOLD, "ro", 1, 1, CCL_TOLD, 0 },
			{ CC_PATROL, 1152, CCL_LIED, "o", 0, 1, CCL_LIED, 0 },
			{ CC_OFFICER, 1153, 0, "o", 1, 1, 0, 0 },
			{ CC_OFFICER, 1154, CCL_LIED, "o", 1, 1, CCL_LIED, 0 },
		};
		CcPlace p, q;
		int fd, j, d, at, rode = 0;

		/* the gang, the patrol and the policeman */
		for (i = 0; i < (int) (sizeof g / sizeof *g); i++) {
			state(&s, 674, 8, 2, CCS_TALK);
			s.being = (uint8_t) g[i].being; s.foe_hp = CC_E + 1; s.coins = 1; s.pebbles = 1;
			s.steps = (uint16_t) g[i].steps; s.posted = (uint8_t) g[i].posted;
			for (j = 0; g[i].keys[j]; j++)
				tap(100 + 100 * j, g[i].keys[j] == 'o' ? KEY_OK : g[i].keys[j] == 'l' ? KEY_LEFT : g[i].keys[j] == 'r' ? KEY_RIGHT : KEY_BACK);
			r = play(&s);
			CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.coins == g[i].coins && r->s.pebbles == g[i].pebbles &&
			      r->s.posted == g[i].posted2 && (r->s.place != 674) == g[i].rides);
		}

		/* the food trucks: a word the first time, a complaint or a sniff, and a snack */
		{
			static const struct { int being, coins, hp, mp, trucks; const char *keys; int coins2, hp2, mp2, trucks2; } v[] = {
				{ CC_HOTDOG, 2, 3, 1, 0, "oolo", 1, 13, 1, 4 | CCV_DOG },
				{ CC_HOTDOG, 2, 3, 1, 4, "olo", 1, 13, 1, 4 | CCV_DOG },
				{ CC_HOTDOG, 2, 3, 1, 12 | CCV_BALLS, "oro", 2, 3, 1, 12 },
				{ CC_HOTDOG, 0, 3, 1, 4 | CCV_DOG, "olo", 0, 3, 1, 4 | CCV_DOG },
				{ CC_HOTDOG, 2, 20, 1, 4, "olo", 2, 20, 1, 4 },
				{ CC_FALAFEL, 2, 3, 1, 4 | CCV_DOG, "oolo", 1, 3, 6, 12 | CCV_BALLS },
				{ CC_FALAFEL, 2, 3, 1, 8 | CCV_BALLS, "olo", 1, 3, 6, 8 | CCV_BALLS },
				{ CC_FALAFEL, 2, 3, 1, 8, "obo", 2, 3, 1, 8 },
				{ CC_FALAFEL, 2, 3, 10, 8, "olo", 2, 3, 10, 8 },
			};

			for (i = 0; i < (int) (sizeof v / sizeof *v); i++) {
				state(&s, 674, 8, 2, CCS_TALK);
				s.being = (uint8_t) v[i].being; s.foe_hp = CC_E + 1; s.coins = (uint8_t) v[i].coins; s.hp = (uint8_t) v[i].hp; s.hpmax = 20;
				s.mp = (uint8_t) v[i].mp; s.mpmax = 10; s.trucks = (uint8_t) v[i].trucks; s.steps = 1150 + (unsigned) i;
				for (j = 0; v[i].keys[j]; j++)
					tap(100 + 100 * j, v[i].keys[j] == 'o' ? KEY_OK : v[i].keys[j] == 'l' ? KEY_LEFT : v[i].keys[j] == 'r' ? KEY_RIGHT : KEY_BACK);
				r = play(&s);
				if (r->s.trucks != v[i].trucks2) printf("truck %d: %d\n", i, r->s.trucks);
				CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.place == 674 && r->s.coins == v[i].coins2);
				CHECK(r->s.hp == v[i].hp2 && r->s.mp == v[i].mp2 && r->s.trucks == v[i].trucks2);
			}
		}
		for (i = 0; i < (int) (sizeof c / sizeof *c); i++) {
			state(&s, 674, 8, 2, CCS_TALK);
			s.being = (uint8_t) c[i].being; s.foe_hp = 0; s.hp = 3; s.coins = (uint8_t) c[i].coins; s.pebbles = 0;
			s.box = c[i].nut ? CCB_NUT : 0; s.pack[CCI_BULB] = (uint8_t) c[i].bulb; s.packed = (uint8_t) c[i].bulb;
			s.bikes = (uint8_t) c[i].bikes; s.bike_at = 0; s.steps = 1150;
			for (j = 0; c[i].keys[j]; j++)
				tap(100 + 100 * j, c[i].keys[j] == 'o' ? KEY_OK : c[i].keys[j] == 'l' ? KEY_LEFT : c[i].keys[j] == 'r' ? KEY_RIGHT : KEY_BACK);
			r = play(&s);
			if (!(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.coins == c[i].coins2 && r->s.pebbles == c[i].pebbles &&
			      r->s.hp == (c[i].hp ? r->s.hpmax : 3) && r->s.bikes == c[i].bikes2 && cc_owns(&r->s, CC_BELL) == c[i].bell)) printf("cyclist %d\n", i);
			CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.coins == c[i].coins2 && r->s.pebbles == c[i].pebbles &&
			      r->s.hp == (c[i].hp ? r->s.hpmax : 3) && r->s.bikes == c[i].bikes2 && cc_owns(&r->s, CC_BELL) == c[i].bell);
		}
		/* the ride ends where the street does, and never on a bridge */
		snprintf(path, sizeof path, "%s/warsaw.world", source);
		fd = open(path, O_RDONLY);
		for (i = 3; i < 2900; i += 61) {
			if (!cc_place(fd, &world, (unsigned) i, &p) || p.kind != CC_STREET) continue;
			d = i % 4;
			for (at = i, q = p, j = 0; j < 23 && q.out[d] != CC_NONE; j++) {
				int nx = q.out[d];
				if (!cc_place(fd, &world, (unsigned) nx, &q) || q.name != p.name || q.kind != CC_STREET || CC_ON_BRIDGE(&q)) break;
				at = nx;
			}
			state(&s, i, 8, 2, CCS_TALK);
			s.being = CC_CARGO; s.foe_hp = (uint8_t) (d + 1); s.bike_at = CC_STRETCH(&s); s.pebbles = 0;
			for (j = 0; j < 5; j++) tap(100 + 100 * j, j == 2 ? KEY_LEFT : KEY_OK);
			r = play(&s);
			CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.place == at && r->s.pebbles == 0);
			CHECK(at == i || r->s.from == i);
			rode += at != i;
		}
		close(fd);
		CHECK(rode > 5);
		printf("keys: %d rides in the cargo bike\n", rode);
		/* the woodchuck asks five times in one talk */
		snprintf(path, sizeof path, "%s/pins", home);
		for (i = 0; i < 2; i++) {
			unlink(path);
			state(&s, 1215, 10, 1, CCS_WALK); s.hp = 1; s.pebbles = 0;
			tap(100, KEY_UP);
			for (j = 0; j < 6; j++) { tap(300 + 200 * j, i ? KEY_RIGHT : KEY_LEFT); tap(400 + 200 * j, KEY_OK); }
			tap(1900, KEY_BACK);
			r = play(&s);
			if (r->s.pebbles != (i ? 0 : 23)) printf("wood %d %d %d %d\n", r->s.hx, r->s.hy, r->s.hp, r->s.pebbles);
			CHECK(r->end == QUITS && r->s.pebbles == (i ? 0 : 23) && r->s.hp == (i ? r->s.hpmax : 1));
		}
		unlink(path);
		/* a reader is shown the summons, and the plank bridge ends in Praga */
		for (i = 0; i < 2; i++) {
			unlink(path);
			state(&s, i ? CC_PLANK_IN : 2007, 10, 1, CCS_WALK); s.court = CCT_SUMMONS; s.pebbles = 9;
			tap(100, KEY_UP);
			for (j = 0; j < 6; j++) tap(300 + 200 * j, j == (i ? 2 : 1) ? KEY_LEFT : KEY_OK);
			tap(1900, KEY_BACK);
			r = play(&s);
			if (r->s.court != (i ? CCT_SUMMONS : CCT_BOOK) || (i && r->s.place != CC_PLANK_OUT)) printf("plank %d %d %d %d\n", i, r->s.place, r->s.court, r->s.pebbles);
			CHECK(r->s.court == (i ? CCT_SUMMONS : CCT_BOOK) && r->s.place == (i ? CC_PLANK_OUT : 2007) && r->s.pebbles == (i ? 4 : 9));
		}
		unlink(path);
		/* the bell in a fight: a person steps aside, a robot does not hear */
		for (i = 0; i < 2; i++) {
			state(&s, 674, 8, 2, CCS_FIGHT);
			s.being = i ? 4 : 3; s.foe_hp = i ? 14 : 20; s.mp = 5; s.joy = 0; cc_give(&s, CC_BELL); s.worn[0] = CC_BELL;
			if (i) tap(50, KEY_UP);
			tap(100, i ? KEY_UP : KEY_DOWN);	/* who cannot be beaten: Flee comes first */
			tap(200, KEY_OK); tap(300, KEY_OK); if (!i) tap(500, KEY_OK); tap(700, KEY_BACK);
			r = play(&s);
			CHECK(r->s.mp == 4 && (i ? r->end == QUITS && r->s.scene == CCS_FIGHT : r->end == BECOMES && r->s.scene == CCS_WALK));
		}
	}
	/* a jump from the roof with the apple ends in the forge: the end is told */
	state(&s, world.forge, 8, 2, CCS_WALK); s.quest = CCQ_APPLE;
	r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_TALE && r->s.quest & CCQ_DONE);
}

/* The motor: every loss of life is felt, a bigger one longer, half a second at
 * most; a gain or nothing lost is not; Settings > Sound can turn it off. */
static void buzzes(void)
{
	CcState s;
	const Run *r;
	int seed, i, felt = 0, fell = 0, calm = 0;

	for (seed = 1; seed < 60; seed++) for (i = 0; i < 4; i++) {
		sound = i == 1 ? "Volume: 40\nVibro: off\nGame vibro: on\n" : i == 2 ? "Volume: 40\nVibro: on\nGame vibro: off\n"
			: i == 3 ? "Volume: 40\nVibro: on\nGame vibro: on\n" : 0;
		state(&s, 799, 8, 2, CCS_FIGHT); s.being = 0; s.foe_hp = 5; s.hp = seed % 3 ? 15 : 1; s.seed = (uint32_t) seed * 7919;
		tap(100, KEY_OK);
		r = play(&s);
		if (r->end == BECOMES && r->s.scene == CCS_TALE) {
			fell++;
			CHECK(i == 1 || i == 2 ? !r->buzzes : r->buzz == 500 && r->buzzes <= 2);
		} else if (r->s.hp < s.hp) {
			felt++;
			CHECK(i == 1 || i == 2 ? !r->buzzes : r->buzzes == 1 && r->buzz == 40 + 30 * (s.hp - r->s.hp));
		} else { calm++; CHECK(!r->buzzes); }
	}
	CHECK(felt > 8 && fell && calm > 8);
	sound = 0;
}

/* Locks, dancing, own beer, bargains and long talks, by keys. */
static void crafts(void)
{
	CcState s;
	const Run *r;
	Run a, b;
	int i, n, k, seen;

	/* the chest at 2473: no hand for it, then a slip or two and what is inside, then nothing */
	for (k = 0; k < 3; k++) {
		state(&s, 2473, 10, 1, CCS_WALK); s.coins = 1;
		if (k) s.worn[0] = CC_PICKS;
		s.opened[0] = k == 2 ? 2 : 0;
		tap(400, KEY_UP);
		r = play(&s);
		CHECK(r->end == BECOMES && r->s.scene == CCS_SIGN && r->s.foe_hp == CC_SIGN_LOCK);
		CHECK(r->s.opened[0] == s.opened[0] && r->s.coins == 1);
		s = r->s;
		for (n = 0; n < 3; n++) tap(400 + 200 * n, KEY_OK);
		r = play(&s);
		CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.place == 2473 && r->s.hx == s.hx && r->s.hy == s.hy);
		if (k == 1) CHECK((r->s.opened[0] == 2 && r->s.coins == 3 && r->s.craft[CCP_LOCKS] == 1) || (!r->s.opened[0] && r->s.coins == 1 && r->s.mp == s.mp - 1));
		else CHECK(r->s.opened[0] == s.opened[0] && r->s.coins == 1 && r->s.mp == s.mp);
	}
	for (i = seen = 0; i < 12; i++) {
		state(&s, 2473, 10, 1, CCS_SIGN); s.foe_hp = CC_SIGN_LOCK; s.worn[0] = CC_PICKS; s.seed = (uint32_t) i * 7919 + 3;
		tap(400, KEY_OK); tap(600, KEY_OK);
		r = play(&s); seen |= r->s.opened[0] ? 1 : 2;
	}
	CHECK(seen == 3);
	state(&s, 799, 8, 2, CCS_SIGN); s.foe_hp = CC_SIGN_LOCK;	/* nothing is locked here */
	r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK);
	/* five beats to a step, and at the top one */
	for (k = 0; k < 2; k++) for (n = 1; n <= 11; n++) {
		state(&s, 799, 8, 2, CCS_WALK); s.worn[0] = CC_DISCO; s.craft[CCP_DISCO] = k ? 255 : 0;
		for (i = 0; i < n && i < (k ? 3 : 11); i++) tap(400 + 40 * i, KEY_RIGHT);
		tap(1200, KEY_BACK);
		r = play(&s); CHECK(r->end == QUITS && r->s.hx == 8 + (k ? (n < 3 ? n : 3) : n / 5));
	}
	/* Good Bargain: a lesson of three coins, and one of them comes back at the top */
	for (k = 0; k < 2; k++) {
		state(&s, 593, 10, 1, CCS_WALK); s.coins = 5; if (k) s.worn[0] = CC_BARGAIN;
		s.craft[CCP_BARGAIN] = 255; s.seed = 23;
		tap(400, KEY_UP); tap(800, KEY_OK); tap(1200, KEY_LEFT); tap(1600, KEY_OK); tap(2000, KEY_OK); tap(2400, KEY_OK); tap(2800, KEY_BACK);
		r = play(&s); CHECK(cc_owns(&r->s, CC_PICKS) && r->s.coins == 2 + k);
	}
	/* gluten in what is his own too: the doughnut, the golden pierog, and the courier's box */
	for (k = 0; k < 3; k++) {
		for (n = seen = 0; n < 2; n++) {	/* that and the euros */
			state(&s, 799, 8, 2, CCS_BAG); s.worn[0] = CC_GLUTEN; s.hp = 10; s.joy = 0;
			if (k == 0) s.box |= CCB_NUT;
			if (k == 1) s.pierog = 1;
			if (k == 2) s.sphinx |= CCR_PITA;
			(void) into(0);
			for (i = 0; i < n; i++) tap(150 + 20 * i, KEY_UP);
			tap(700, KEY_OK); tap(800, KEY_LEFT); tap(900, KEY_OK); tap(1000, KEY_OK); tap(1100, KEY_BACK); tap(1200, KEY_BACK); tap(1300, KEY_BACK);
			r = play(&s);
			if (r->s.box == s.box && r->s.pierog == s.pierog && r->s.sphinx == s.sphinx) continue;
			seen++;
			CHECK(r->s.hp == (k == 0 ? 15 : r->s.hpmax) - 2);
		}
		CHECK(seen == 1);
	}
	/* in his things: he drinks one of his own, and makes one from the bread */
	for (k = 0; k < 2; k++) {
		for (n = seen = 0; n < 3; n++) {	/* its three rows */
			state(&s, 799, 8, 2, CCS_BAG); s.worn[0] = CC_CRAFT; s.brew = k ? 0 : 2; s.hp = 1; s.joy = 0;
			(void) CC_PUT(&s, CCI_BREAD);
			(void) into(0);
			for (i = 0; i < n; i++) tap(150 + 20 * i, KEY_UP);
			tap(700, KEY_OK); tap(800, KEY_LEFT); tap(900, KEY_OK); tap(1000, KEY_BACK); tap(1100, KEY_BACK); tap(1200, KEY_BACK);
			r = play(&s);
			if (r->s.brew != s.brew) { seen++; CHECK(r->s.brew == 1 && r->s.pack[CCI_BREAD] == !k); }
		}
		CHECK(seen == 1);
	}
	/* Mordor: the second part of a talk has the first one before it */
	{
		int found = 0;

		for (i = 0; i < 3159 && !found; i++) {
			char path[200];
			CcPlace p;
			int fd;

			snprintf(path, sizeof path, "%s/warsaw.world", source);
			fd = open(path, O_RDONLY); CHECK(cc_place(fd, &world, (unsigned) i, &p)); close(fd);
			if (p.poi == CC_SHADOW) found = i;
		}
		CHECK(found);
		for (k = 0; k < 4; k++) {
			state(&s, found, 10, 1, CCS_WALK); s.alone = 0; if (k) s.worn[0] = CC_MORDOR;
			tap(400, KEY_UP); tap(800, KEY_OK);
			if (k > 1) tap(1600, KEY_UP);
			if (k > 2) tap(2000, KEY_DOWN);
			r = play(&s);
			CHECK(r->s.alone & CCA_WAGES);
			if (k == 0) b = *r;
			if (k == 1) { a = *r; CHECK(memcmp(a.lcd, b.lcd, sizeof a.lcd)); }	/* its title has the pages */
			if (k == 2) { b = *r; CHECK(r->end == WAITS && memcmp(a.lcd, b.lcd, sizeof a.lcd)); }
			if (k == 3) CHECK(r->end == WAITS && !memcmp(a.lcd, r->lcd, sizeof a.lcd));
		}
	}
}

/* What goes wrong: a full card, a thief at the heels, no scene to go to. */
static void mishaps(void)
{
	static const char *const lock = "/home/x/lock";
	CcState s;
	const Run *r;
	unsigned char lcd[sizeof run->lcd];
	int i, k, fd, ran = 0, held = 0;

	/* he leaves the game and it cannot be kept: he is told */
	for (k = 0; k < 2; k++) {
		state(&s, 799, 8, 2, CCS_WALK);
		full = k; tap(400, KEY_BACK);
		r = play(&s); CHECK(r->end == (k ? WAITS : QUITS));
		if (k) memcpy(lcd, r->lcd, sizeof lcd);
		full = k; tap(400, KEY_BACK); if (k) tap(800, KEY_OK);
		r = play(&s); CHECK(r->end == QUITS);
	}
	full = 0;
	/* no program to go on with: the lock is open again for the phone */
	for (k = 0; k < 2; k++) {
		state(&s, 799, 8, 2, CCS_WALK);
		stuck = k; tap(400, KEY_OK); tap(800, KEY_OK);
		r = play(&s); CHECK(r->end == (k ? 99 : BECOMES));
		fd = fake_open(lock, O_RDONLY, 0); CHECK((fd < 0) == k);
		if (fd >= 0) (close)(fd);
	}
	stuck = 0;
	/* he wants to flee: either he is off, and what lay there stays there, or it is off
	 * with his magic and he stays */
	for (i = 0; i < 40; i++) for (k = 0; k < 12; k++) {
		CcBeing b;
		char path[200];

		snprintf(path, sizeof path, "beings");
		fd = (open)(path, O_RDONLY);
		if (fd < 0 || !cc_being(fd, i, &b) || !(b.flags & CCB_THIEF)) { if (fd >= 0) (close)(fd); break; }
		(close)(fd);
		state(&s, 799, 14, 2, CCS_FIGHT); s.from = 719; s.being = (uint8_t) i; s.stands = 1; s.foe_hp = b.hp; s.lies = 9; s.mp = 9;
		s.seed = (uint32_t) k * 7919 + 5;
		for (fd = 0; fd < CCA_FLEE; fd++) tap(100 + 40 * fd, KEY_DOWN);
		tap(600, KEY_OK); tap(1200, KEY_OK);
		r = play(&s);
		if (r->end != BECOMES) continue;
		if (r->s.place == 719) { ran++; CHECK(r->s.mp >= 9 && !r->s.lies); }
		else { held++; CHECK(r->s.place == 799 && r->s.mp == 5); }
	}
	CHECK(ran && held);
}

/* The Quests page, the way to a goal, and what is new. */
static void quests(void)
{
	char path[200];
	CcState s;
	const Run *r;
	Run a, b;
	int i, k, n, fd;

	unlink((snprintf(path, sizeof path, "%s/rats", home), path));
	unlink((snprintf(path, sizeof path, "%s/way", home), path));
	fake_quests = 1;
	/* the walk asks, the page looks, and back he goes; then nobody asks again */
	state(&s, 799, 8, 2, CCS_WALK);
	r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_QUESTS && r->s.tale == CCT_NEWS);
	s = r->s;
	r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.tale == CCT_START && r->s.news[0] == 1 && !r->s.follow);
	s = r->s;
	r = play(&s); CHECK(r->end == WAITS && r->s.scene == CCS_WALK && r->s.place == 799);
	/* the page: OK follows the apple, OK again does not */
	s.scene = CCS_BAG; tap(100, KEY_DOWN); tap(150, KEY_DOWN); tap(200, KEY_OK);
	r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_QUESTS);
	s = r->s; a = *play(&s); CHECK(a.end == WAITS);
	tap(100, KEY_OK); tap(400, KEY_OK); tap(500, KEY_BACK);
	r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_BAG && r->s.follow == 1);
	tap(100, KEY_OK); tap(400, KEY_OK); tap(500, KEY_OK); tap(600, KEY_BACK);
	r = play(&s); CHECK(r->s.follow == 0);
	/* in the street the one triangle stays, all others go in the end; from any place he is
	 * led to the palms of Zlote Tarasy */
	tap(100, KEY_OK); tap(400, KEY_OK); tap(500, KEY_BACK);
	s = play(&s)->s; s.scene = CCS_WALK;
	{
		static const unsigned char arrow[] = { KEY_UP, KEY_RIGHT, KEY_DOWN, KEY_LEFT };
		CcWorld *w = &world;
		WayHead h;
		int way = open(path, O_RDONLY);

		CHECK(way >= 0 && way_head(way, w, &h) && h.follow == 1 && h.goal == CC_TARASY);
		k = way_read(way, s.place); CHECK(k < CC_V);
		CHECK(way_read(way, CC_TARASY) == WAY_HERE);
		(void) arrow;
		close(way);
	}
	alert(3000); a = *play(&s); CHECK(a.end == WAITS);
	s.follow = 0; fake_quests = 0; alert(3000); b = *play(&s); CHECK(memcmp(a.lcd, b.lcd, sizeof a.lcd));
	for (i = 0; i < GUI_W * GUI_H / 8 && a.lcd[i] == b.lcd[i]; i++) ;
	fake_quests = 1;
	/* a quest begins: it is told of, Left follows it, Right does not */
	for (i = 0; i < 2; i++) {
		state(&s, 799, 8, 2, CCS_QUESTS); s.tale = CCT_NEWS; s.news[0] = 1; cc_nerd(&s, CCN_COIN);
		tap(200, i ? KEY_RIGHT : KEY_LEFT); tap(800, KEY_OK); tap(1000, KEY_OK);
		r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.follow == (i ? 0 : 49) && r->s.news[6] == 1);
	}
	/* and when it is over he follows nothing */
	state(&s, 799, 8, 2, CCS_QUESTS); s.tale = CCT_NEWS; s.news[0] = 1; s.news[6] = 1; cc_nerd(&s, CCN_LOST); s.follow = 49;
	tap(200, KEY_OK);
	r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && !r->s.follow);
	/* an old game knows many at once: one message, and none of them again */
	state(&s, 799, 8, 2, CCS_QUESTS); s.tale = CCT_NEWS; s.known = CCK_BARBARA | CCK_CAMERA | CCK_BISON; s.smokes = CCZ_LOOKED; s.box = CCB_BOX;
	s.tour = CCU_MOOSE | CCU_SECRET; s.calm = 0; s.dollars = 1;
	tap(200, KEY_OK);
	r = play(&s); CHECK(r->end == BECOMES && !r->s.follow);
	s = r->s; s.scene = CCS_QUESTS; s.tale = CCT_NEWS;
	r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK);
	/* every row of a full page can be drawn and chosen */
	s.scene = CCS_QUESTS; s.tale = CCT_START;
	for (k = 100, i = 0; i < 12; i++) { tap(k += 20, KEY_OK); tap(k += 300, KEY_OK); tap(k += 20, KEY_OK); tap(k += 20, KEY_DOWN); }
	r = play(&s); CHECK(r->end == WAITS);
	/* the way can not be written, as on a full card: he looks once, and the game goes on */
	unlink(path); CHECK(mkdir(path, 0700) == 0);
	state(&s, 799, 8, 2, CCS_WALK); s.news[0] = 1; s.follow = 1;
	r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_QUESTS);
	s = r->s; tap(200, KEY_OK); tap(400, KEY_OK);
	r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.ask == 2 && !r->s.follow);
	s = r->s; r = play(&s); CHECK(r->end == WAITS && r->s.scene == CCS_WALK && !r->s.ask);
	/* and on to the next places: nobody asks there */
	for (i = 0; i < 40; i++) tap(100 + 40 * i, KEY_RIGHT);
	r = play(&s); CHECK(r->s.place != 799 && r->s.scene != CCS_QUESTS);
	CHECK(rmdir(path) == 0);
	/* to a person: until he is with them.  The way is another one when the passport is gone */
	{
		uint8_t index[512];
		WayHead h;
		int at[2] = { 394, 2230 }, way, ways[2][64], differ = 0;

		fd = open("people", O_RDONLY); CHECK(read(fd, index, sizeof index) == (int) sizeof index); (close)(fd);
		snprintf(path, sizeof path, "%s/warsaw.world", source);
		fd = open(path, O_RDONLY);
		{	/* somebody who lives in Praga only */
			uint8_t west[256] = { 0 };

			state(&s, 799, 8, 2, CCS_QUESTS);
			for (i = n = 0; i < CC_WILANOW && !n; i++) {
				if (!cc_place(fd, &world, (unsigned) i, &here) || here.poi < CC_SIREN || (k = index[cc_poi(&s, &here)]) == CC_NOBODY) continue;
				if (i < CC_PRAGA) west[k] = 1;
				else if (!west[k]) at[1] = i, n = 1;
			}
			CHECK(n);
		}
		snprintf(path, sizeof path, "%s/way", home);
		for (i = 0; i < 2; i++) {
			CHECK(cc_place(fd, &world, (unsigned) at[i], &here));
			state(&s, 799, 8, 2, CCS_QUESTS); s.tale = CCT_NEWS; s.news[0] = 1;
			s.follow = (uint16_t) (CC_TOWARDS + index[cc_poi(&s, &here)]);
			for (k = 0; k < 2; k++) {
				if (!k) (void) CC_PUT(&s, CCI_PASSPORT); else { (void) CC_TAKE(&s, CCI_PASSPORT); CHECK(s.once & CC_ONCE_PASS); }
				s.scene = CCS_QUESTS; s.tale = CCT_NEWS; memset(s.news, 255, sizeof s.news);
				tap(300, KEY_OK); tap(500, KEY_OK); tap(700, KEY_OK);
				r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.follow == s.follow);
				s = r->s;
				way = open(path, O_RDONLY);
				CHECK(way_head(way, &world, &h) && h.goal == at[i] && h.how == (WAY_HOME | (k ? 0 : WAY_PAPERS)));
				for (n = 0; n < 64; n++) ways[k][n] = way_read(way, (unsigned) (30 * n));
				(close)(way);
			}
			for (n = 0; n < 64; n++) differ += ways[0][n] != ways[1][n];
			CHECK(i ? differ > 0 : differ == 0);
			s.place = s.from = (uint16_t) at[i]; s.scene = CCS_WALK;
			r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_QUESTS);
			s = r->s; r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && !r->s.follow);
		}
		(close)(fd);
	}
	/* left at the message (the phone saves there): it comes again */
	state(&s, 799, 8, 2, CCS_QUESTS); s.tale = CCT_NEWS; s.news[0] = 1; cc_nerd(&s, CCN_COIN);
	r = play(&s); CHECK(r->end == WAITS && r->s.tale == CCT_NEWS && !r->s.news[6]);
	fake_quests = 0;
	/* the nerd: at his table by the wall.  A coin, then three games, and a ball */
	state(&s, 1563, 8, 2, CCS_BAR); s.coins = 1; s.hx = 7;
	for (k = 200, i = 0; i < 3; i++) tap(k += 20, KEY_UP);
	for (i = 0; i < 6; i++) tap(k += 20, KEY_RIGHT);
	tap(k += 60, KEY_LEFT); tap(k += 60, KEY_OK); tap(k += 60, KEY_OK);
	r = play(&s); CHECK(r->end == WAITS && r->s.coins == 0 && CC_NERD(&r->s) == CCN_COIN && r->s.ask);
	s = r->s; s.coins = 0;
	for (i = CCN_COIN; i < CCN_TOLD; i++) {
		s.scene = CCS_PIN; s.place = 1014; s.coins = 1;
		tap(100, KEY_OK); tap(200, KEY_BACK); tap(300, KEY_OK); tap(400, KEY_OK);
		r = play(&s); CHECK(r->end == WAITS && r->s.coins == 0 && CC_NERD(&r->s) == i + 1);
		s = r->s;
	}
	s.scene = CCS_PIN; s.coins = 1; tap(100, KEY_OK); tap(200, KEY_BACK); tap(300, KEY_OK);
	r = play(&s); CHECK(CC_NERD(&r->s) == CCN_TOLD);
	/* the knight: at the way out, with a diploma from before too; yes, the shop, and back */
	state(&s, 2017, 8, 1, CCS_ROOM); s.quest = CCQ_DIPLOMA;
	tap(100, KEY_OK); tap(200, KEY_OK); tap(300, KEY_RIGHT); tap(400, KEY_OK);
	r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && !CC_SHOD(&r->s) && r->s.coins == s.coins);
	tap(100, KEY_OK); tap(200, KEY_OK); tap(300, KEY_LEFT);
	r = play(&s); CHECK(r->end == BECOMES && CC_SHOD(&r->s) == CCK_WANTS && r->s.coins == s.coins + 5);
	s = r->s; s.place = CC_SADDLER; s.scene = CCS_PUB; s.foe_hp = 1;
	a = *play(&s); CHECK(a.end == WAITS);
	s.foe_hp = 0; b = *play(&s); CHECK(b.end == WAITS && memcmp(a.lcd, b.lcd, sizeof a.lcd));	/* Hala Koszyki */
	s.foe_hp = 1;
	for (k = 100, i = 0; i < 4; i++) tap(k += 20, KEY_UP);
	tap(k += 60, KEY_OK); tap(k += 60, KEY_OK); tap(k += 60, KEY_OK);
	r = play(&s); CHECK(r->end == WAITS && CC_SHOD(&r->s) == CCK_BOUGHT && CC_SHOES(&r->s) == 4 && r->s.coins == s.coins - 4);
	s = r->s; s.place = 2017; s.scene = CCS_ROOM;
	tap(100, KEY_OK); tap(200, KEY_OK);
	r = play(&s); CHECK(r->end == BECOMES && CC_LUCKY(&r->s) == 3);
	/* from the street one walks into it on the other side */
	s = r->s; s.place = s.from = CC_SADDLER; s.hx = 2; s.hy = 10; tap(100, KEY_DOWN);
	r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_PUB && r->s.foe_hp == 1);
	s.hy = 5; tap(100, KEY_UP);
	r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_PUB && r->s.foe_hp == 0);
	/* one of them to Mr. Angel, who lives here; none where nobody does.  Of the two
	 * rows (the euros are the other) only one is that */
	for (i = 0; i < 2; i++) {
		int gone = 0, magic = 0;

		for (n = 1; n < 3; n++) {
			state(&s, i ? 799 : 394, 8, 2, CCS_BAG); s.shoes = CCK_SHOD << 4 | 3; s.mpmax = 12;
			for (k = (int) into(0) + 20, fd = 0; fd < n; fd++) tap(k += 20, KEY_UP);
			tap(k += 60, KEY_OK); tap(k += 60, KEY_LEFT);
			for (fd = 0; fd < 4; fd++) tap(k += 60, KEY_OK);
			r = play(&s);
			if (CC_LUCKY(&r->s) == 3) continue;
			gone++; magic += r->s.mpmax;
			CHECK(CC_LUCKY(&r->s) == 2);
		}
		CHECK(gone == !i && magic == (i ? 0 : 13));
	}
	/* Alfred: in the pot of ramen, once, and only for one who has read of him */
	for (i = CCA_READ - 1; i <= CCA_WRITTEN; i++) {
		state(&s, 1462, 8, 2, CCS_MILK); s.spoon = 7; cc_alfred(&s, i);
		for (k = 100, n = 0; n < 4; n++) tap(k += 40, KEY_UP);
		for (n = 0; n < 4; n++) tap(k += 60, KEY_OK);
		r = play(&s); CHECK(CC_ALFRED(&r->s) == (i == CCA_READ ? CCA_FOUND : i));
	}
	unlink(path);
	snprintf(path, sizeof path, "%s/rats", home); unlink(path);
}

/* A whole game of Pong that Loti wins: the table is played here first, with what the scene
 * will do at each picture, and his keys are written down.  0: he does not win with it. */
static int plays(const CcState *was, long at, int *score)
{
	CcState s = *was;
	Pong g;
	ArcPaddle p;
	ArcRival r;
	int i, f, x, y, last = -1, by, to, dir = 0, before, want = ARC_MIDDLE, seen = 0, left, right;

	s.coins--;
	s.seed += (uint32_t) (START + at);
	arc_rival(&r, (uint32_t) cc_roll(&s, 30000) * 65537);
	arc_paddle(&p);
	pong_on(&g);
	pong_coin(&g);
	for (i = 0; !g.attract; i++) {
		if (evs > (int) (sizeof ev / sizeof *ev) - 8) return 0;
		before = dir;
		dir = ARC_PART * want - p.at > 16 ? 1 : ARC_PART * want - p.at < -16 ? -1 : 0;
		if (dir != before) {		/* between two pictures */
			if (before) event(at + 2 * i + 1, before > 0 ? KEY_DOWN : KEY_UP, 0);
			if (dir) event(at + 2 * i + 1, dir > 0 ? KEY_DOWN : KEY_UP, 1);
		}
		for (f = 0; f < 2 && !g.attract; f++) {
			right = arc_rival_turn(&r, &g);
			left = arc_turn(&p, dir);
			(void) pong_field(&g, left, right);
			if (!pong_ball(&g, &x, &y)) y = -1;
			if (y < 0 || g.dir > 0) { seen = 0; want = ARC_MIDDLE; }
			else if (last >= 0 && x < 230 && seen != 1 + g.flip && (by = y - last) >= -3 && by <= 3) {
				to = y + by * (x > 50 ? (x - 50) / (g.hits < 4 ? 2 : g.hits < 12 ? 3 : 4) : 0);
				while (to < 0 || to > 242) to = to < 0 ? -to : 484 - to;
				if (!seen) want = i % 13 - 6;	/* another angle each time */
				else want -= 10;
				seen = 1 + g.flip;
				want = to + 10 + (want < -6 || want > 6 ? 0 : want);
			}
			last = y;
		}
	}
	if (dir) event(at + 2 * i + 1, dir > 0 ? KEY_DOWN : KEY_UP, 0);
	score[0] = g.score[0]; score[1] = g.score[1];
	return g.score[0] == PONG_WINS ? 2 * i + 2 : 0;
}

/* The Arcade Museum and the telephone beside it: each from the street, and back. */
static void arcade(void)
{
	static const int at[2] = { 2, 10 };
	CcState s;
	Run a;
	const Run *r;
	int i, k, n, score[2];

	for (i = 0; i < 2; i++) {
		state(&s, CC_ARCADE, 0, 0, CCS_ARCADE); s.scene = CCS_WALK; s.hx = (uint8_t) at[i]; s.hy = 5;
		tap(60, KEY_UP); tap(120, KEY_OK);
		r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_ARCADE && r->s.foe_hp == i && r->s.place == CC_ARCADE);
		s = r->s; a = *play(&s);
		CHECK(a.end == WAITS);
		if (i) { tap(60, KEY_OK); tap(120, KEY_OK); } else tap(60, KEY_BACK);
		r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.hx == at[i] && r->s.hy == 5 && r->s.coins == s.coins);
		s = r->s; tap(60, KEY_BACK);		/* and he can stand there */
		r = play(&s); CHECK(r->end == QUITS && r->s.hx == at[i] && r->s.hy == 5);
	}
	/* out of the Pinball Museum to the left: one step */
	state(&s, 1014, 0, 2, CCS_WALK); tap(60, KEY_LEFT); tap(160, KEY_BACK);
	r = play(&s); CHECK(r->end == QUITS && r->s.place == CC_ARCADE);
	/* a building that moves is not there any more, also in an older game */
	for (i = 0; i < CC_ROAMS; i++) {
		state(&s, 1014, 8, 2, CCS_WALK); CC_ROAM(&s, i) = CC_ARCADE; tap(60, KEY_BACK);
		r = play(&s); CHECK(r->end == QUITS && CC_ROAM(&r->s, i) != CC_ARCADE && CC_ROAM(&r->s, i));
		/* also when that game goes on in a bar, where one hears of it, or in the building */
		for (k = 0; k < 2; k++) {
			state(&s, k ? CC_ARCADE : 1326, 2, 5, CCS_PUB); s.foe_hp = 0; CC_ROAM(&s, i) = CC_ARCADE; tap(60, KEY_BACK);
			r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && CC_ROAM(&r->s, i) != CC_ARCADE && CC_ROAM(&r->s, i));
		}
	}
	/* somebody's voice: four of them, by the clock */
	for (n = i = 0; i < 4; i++) {
		static unsigned char seen[4][sizeof run->lcd];

		state(&s, CC_ARCADE, 10, 5, CCS_ARCADE); s.foe_hp = 1; tap(60 + i, KEY_OK);
		r = play(&s); CHECK(r->end == WAITS);
		memcpy(seen[i], r->lcd, sizeof r->lcd);
		for (k = 0; k < i; k++) CHECK(memcmp(seen[i], seen[k], sizeof r->lcd));
	}
	/* a coin a game, also when he walks off; without one there is none, and the rules are free */
	for (i = 0; i < 5; i++) {
		state(&s, CC_ARCADE, 2, 5, CCS_ARCADE); s.foe_hp = 0; s.coins = 1; s.worn[0] = i == 4 ? CC_BARGAIN : 0; s.change = 95;
		if (i == 1) tap(60, KEY_DOWN);
		if (i == 2) s.coins = 0;
		tap(100, KEY_OK);
		if (i == 3) { event(161, KEY_UP, 1); event(183, 0, 0); }	/* an alert takes the release */
		tap(400, KEY_BACK); tap(600, KEY_OK); tap(700, KEY_BACK);
		if (i == 1 || i == 2) tap(800, KEY_BACK);	/* the message came twice */
		r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.coins == (i == 1 || i == 4) && !(r->s.once & CC_ONCE_PONG));
	}
	/* he does nothing: it is lost, and nothing is given */
	state(&s, CC_ARCADE, 2, 5, CCS_ARCADE); s.foe_hp = 0; s.coins = 1; tap(100, KEY_OK);
	r = play(&s); CHECK(r->end == WAITS && r->s.coins == 0 && !r->s.once);
	/* he wins: five coins with the first game, and only the honour with the second */
	frame_ticks = 0;
	state(&s, CC_ARCADE, 2, 5, CCS_ARCADE); s.foe_hp = 0; s.coins = 1; s.worn[0] = CC_BARGAIN; s.change = 95;
	for (k = 0; k < 2; k++) {
		for (n = i = 0; i < 40 && !n; i++) {
			evs = 0; s.seed = (uint32_t) i * 7919 + 3; tap(100, KEY_OK);
			n = plays(&s, 106, score);
		}
		CHECK(n > 0 && score[0] == PONG_WINS && score[1] < PONG_WINS);
		tap(106 + n + 100, KEY_OK); tap(106 + n + 200, KEY_BACK);
		r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.once & CC_ONCE_PONG);
		/* and what Good Bargain gives back of the price is not lost over it */
		CHECK(r->s.coins == s.coins - 1 + (k ? 0 : 1 + ARC_PRIZE));
		s = r->s; s.scene = CCS_ARCADE; s.foe_hp = 0; s.worn[0] = 0;
	}
	frame_ticks = 3;
}

/* The Snails: into each from its street and out by the door and by Back; what the till and
 * the stand do to his coins; and the toys. */
static void snails(void)
{
	static const int at[5 * CC_TOYS] = {
		900, 297, 1721, 311, 1628, 2485, 2186, 1296, 2317,
		2745, 2687, 2727, 2649, 2422, 312, 1414, 1799, 364,
		1815, 2688, 628, 1261, 1603, 2193, 2132, 2633, 1684,
		2283, 1819, 686, 2315, 2381, 1322, 98, 80, 1292,
		2417, 1661, 2339, 2598, 511, 221, 2518, 1018, 1051,
	};
	static unsigned char seen[CC_TOYS][sizeof run->lcd];
	CcState s;
	const Run *r;
	int i, k, n, broke;

	for (i = 0; i < 5 * CC_TOYS; i++) {
		state(&s, at[i], 2, 5, CCS_WALK);
		tap(60, KEY_UP); tap(120, KEY_OK);
		r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_SNAIL && r->s.place == at[i]);
		for (k = 0; k < 2; k++) {
			state(&s, at[i], 2, 5, CCS_SNAIL);
			tap(60, k ? KEY_BACK : KEY_DOWN);
			r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.hx == 2 && r->s.hy == 5);
		}
		if (i >= CC_TOYS) {	/* the further ones: the same toys in the same order */
			state(&s, at[i], 2, 5, CCS_SNAIL);
			for (k = 0; k < 4; k++) tap(60 + 20 * k, KEY_UP);
			for (k = 0; k < 3; k++) tap(140 + 20 * k, KEY_RIGHT);
			for (k = 0; k < 4; k++) tap(200 + 20 * k, KEY_UP);
			for (k = 0; k < 4; k++) tap(280 + 20 * k, KEY_RIGHT);
			tap(360, KEY_UP); tap(380, KEY_UP);
			r = play(&s); CHECK(r->end == WAITS && !memcmp(seen[i % CC_TOYS], r->lcd, sizeof r->lcd));
			continue;
		}
		/* up to the stand in the corner: what it is, its price, and the coins */
		for (n = 0; n < 4; n++) {
			state(&s, at[i], 2, 5, CCS_SNAIL); s.coins = (uint8_t) (cc_toy_price(i) - (n == 1)); if (n == 3) s.toys = (uint16_t) (1 << i);
			for (k = 0; k < 4; k++) tap(60 + 20 * k, KEY_UP);
			for (k = 0; k < 3; k++) tap(140 + 20 * k, KEY_RIGHT);	/* between the shelves */
			for (k = 0; k < 4; k++) tap(200 + 20 * k, KEY_UP);
			for (k = 0; k < 4; k++) tap(280 + 20 * k, KEY_RIGHT);
			tap(360, KEY_UP); tap(380, KEY_UP);
			if (n == 0) { r = play(&s); CHECK(r->end == WAITS); memcpy(seen[i], r->lcd, sizeof r->lcd); for (k = 0; k < i; k++) CHECK(memcmp(seen[i], seen[k], sizeof r->lcd)); continue; }
			tap(500, KEY_OK); if (n != 3) tap(600, KEY_LEFT); tap(700, KEY_OK); tap(800, KEY_BACK);
			r = play(&s); CHECK(r->end == BECOMES && r->s.toys == (n == 1 ? 0 : 1 << i) && r->s.coins == (n == 2 ? 0 : s.coins));
		}
	}
	/* the Cheap Laugh: in, and to each of its things; it goes for glass, for a coin, or not at all */
	state(&s, 631, 2, 5, CCS_WALK);
	tap(60, KEY_UP); tap(120, KEY_OK);
	r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_SNAIL && r->s.place == 631);
	for (i = 0; i < CC_ODDS; i++) for (n = 0; n < 3; n++) {
		int col = i < 8 ? i : i == 8 ? 1 : i == 9 ? 2 : 5, up = i < 8 ? 8 : 4, x = 2 * col - 7;

		state(&s, 631, 2, 5, CCS_SNAIL); s.empties = n ? 1 : 7; s.coins = n < 2;
		if (n && cc_odd_price(i) == 1) s.empties = 0;
		for (k = 0; k < up; k++) tap(60 + 20 * k, KEY_UP);
		for (k = 0; k < (x < 0 ? -x : x); k++) tap(240 + 20 * k, x < 0 ? KEY_LEFT : KEY_RIGHT);
		tap(440, KEY_UP); tap(460, KEY_UP); tap(600, KEY_OK); tap(700, KEY_LEFT); tap(800, KEY_OK); tap(900, KEY_BACK);
		r = play(&s);
		CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.odd == (n < 2 ? 1 << i : 0));
		CHECK(r->s.empties == (n ? s.empties : 7 - cc_odd_price(i)) && r->s.coins == (n == 0));
	}
	/* the dojos: in, to the sensei, and a lesson or not; after it there is none */
	for (i = 0; i < 2; i++) {
		int at = i ? 2537 : 1188;

		state(&s, at, 2, 5, CCS_WALK); tap(60, KEY_UP); tap(120, KEY_OK);
		r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_SNAIL && r->s.place == at);
		for (n = 0; n < 5; n++) {	/* left, right, back; then too little life, or a second time */
			state(&s, at, 2, 5, CCS_SNAIL); s.hp = (uint8_t) (i && n == 3 ? 5 : 9); s.hpmax = 20;
			if (!i && n >= 3) s.dojo = CCJ_FORCE;
			if (i && n == 4) s.bag[(CC_JUDO - 1) / 8] |= 1 << (CC_JUDO - 1) % 8;
			for (k = 0; k < 8; k++) tap(60 + 20 * k, KEY_UP);
			tap(300, n == 1 ? KEY_RIGHT : n == 2 ? KEY_BACK : KEY_LEFT);
			tap(400, KEY_OK); tap(600, KEY_BACK);
			r = play(&s);
			CHECK(r->end == BECOMES && r->s.scene == CCS_WALK);
			if (!i) CHECK(r->s.dojo == (n == 0 ? CCJ_AIM : n == 1 ? CCJ_FORCE : n == 2 ? 0 : CCJ_FORCE) && r->s.hp == 9);
			else CHECK(cc_owns(&r->s, CC_JUDO) == (n == 0 || n == 4) && r->s.hp == (n == 0 ? 4 : s.hp));
		}
	}
	/* Schleyer: up to him in the street; the way, or a shrug and then the way */
	state(&s, CC_ESPERANTO, 10, 6, CCS_WALK); tap(60, KEY_UP); tap(120, KEY_UP); tap(200, KEY_OK);
	r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_SIGN && r->s.foe_hp == CC_SIGN_DUEL);
	for (i = 0; i < 6; i++) {
		state(&s, CC_ESPERANTO, 10, 6, CCS_SIGN); s.foe_hp = CC_SIGN_DUEL; s.duel = i > 2;
		tap(200, i % 3 == 0 ? KEY_LEFT : i % 3 == 1 ? KEY_RIGHT : KEY_BACK); tap(400, KEY_OK);
		r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.duel == (i % 3 == 0 ? CCDU_SENT : i > 2 ? CCDU_SHRUG : i == 1));
	}
	/* Zamenhof: before it he only talks, then he sends all to the stadium; whoever is asked */
	for (i = 0; i < 3; i++) {
		state(&s, CC_ZAMENHOF, 10, 6, CCS_SIGN); s.foe_hp = (uint8_t) (i < 2 ? CC_SIGN_DUEL2 : CC_SIGN_DUEL); s.duel = i ? CCDU_SENT : 0;
		tap(300, KEY_OK); tap(400, KEY_OK);
		r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.duel == (i ? CCDU_STADIUM : 0));
	}
	/* the stadium opens for the duel only, and it goes to each of its ends; one can go away */
	for (i = 0; i < 2; i++) {
		state(&s, CC_STADIUM, 8, 5, CCS_WALK); s.duel = i ? CCDU_STADIUM : CCDU_PEACE;
		for (k = 0; k < 2; k++) tap(60 + 60 * k, KEY_UP);
		tap(200, KEY_OK);
		r = play(&s); CHECK((r->end == BECOMES && r->s.scene == CCS_SIGN && r->s.foe_hp == CC_SIGN_ARENA) == i);
	}
	for (n = i = 0; i < 160; i++) {
		int j;

		state(&s, CC_STADIUM, 8, 5, CCS_SIGN); s.foe_hp = CC_SIGN_ARENA; s.duel = CCDU_STADIUM; s.seed = (uint32_t) (i / 4 + 1);
		for (k = 0; k < 3; k++) tap(200 + 60 * k, KEY_OK);
		tap(380, KEY_LEFT); tap(440, KEY_OK); tap(500, KEY_OK);
		for (k = 0; k < 10; k++) {	/* a field that is there, an answer, what came of it */
			tap(600 + 240 * k, KEY_OK);
			for (j = 0; j < (i + (i % 4 == 3 ? 0 : k)) % 4; j++) tap(640 + 240 * k + 20 * j, KEY_DOWN);
			tap(720 + 240 * k, KEY_OK); tap(780 + 240 * k, KEY_OK);
		}
		for (k = 0; k < 3; k++) tap(3100 + 100 * k, KEY_OK);
		r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.duel >= CCDU_VOLAPUK && r->s.duel <= CCDU_BASQUE);
		n |= 1 << r->s.duel;
	}
	CHECK(n == (1 << CCDU_VOLAPUK | 1 << CCDU_ESPERANTO | 1 << CCDU_INTERLINGUA | 1 << CCDU_BASQUE));
	for (i = 0; i < 3; i++) {	/* peace; away from the question, and from the board */
		state(&s, CC_STADIUM, 8, 5, CCS_SIGN); s.foe_hp = CC_SIGN_ARENA; s.duel = CCDU_STADIUM;
		for (k = 0; k < 3; k++) tap(200 + 60 * k, KEY_OK);
		tap(380, i == 0 ? KEY_RIGHT : i == 1 ? KEY_BACK : KEY_LEFT); tap(440, KEY_OK); tap(500, KEY_OK);
		if (i == 2) tap(600, KEY_BACK);
		r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.duel == (i ? CCDU_STADIUM : CCDU_PEACE));
	}
	/* the film: up to the director in the street; then each of the eight ways, and away from a take */
	state(&s, CC_SENATORSKA, 10, 6, CCS_WALK); tap(60, KEY_UP); tap(120, KEY_UP); tap(200, KEY_OK);
	r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_SIGN && r->s.foe_hp == CC_SIGN_FILM);
	for (i = 0; i < 10; i++) {
		state(&s, CC_SENATORSKA, 10, 6, CCS_SIGN); s.foe_hp = CC_SIGN_FILM; s.coins = 1; s.film = i == 9;
		for (k = 0; k < 3; k++) tap(200 + 60 * k, KEY_OK);
		if (i == 9) { tap(320, KEY_BACK); }
		else for (k = n = 0; k < 3; k++) {
			if (i == 8 && k == 2) { tap(400 + 140 * k, KEY_BACK); break; }
			tap(400 + 140 * k, i >> k & 1 ? KEY_RIGHT : KEY_LEFT); n += i >> k & 1;
			tap(470 + 140 * k, KEY_OK);
		}
		if (i < 8) { tap(840, KEY_OK); tap(900, KEY_OK); }
		r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK);
		CHECK(r->s.film == (i > 7 ? CCFM_ON : n == 0 ? CCFM_MAN : n == 3 ? CCFM_BOAR : CCFM_HERO) && cc_owns(&r->s, CC_BOARMAN) == (i == 7));
	}
	for (i = 0; i < 6; i++) {	/* after it they only talk, and so do the others */
		state(&s, CC_SENATORSKA, 10, 6, CCS_SIGN); s.foe_hp = (uint8_t) (i < 4 ? CC_SIGN_FILM : CC_SIGN_CAMERA + i - 4); s.film = (uint8_t) (i < 4 ? CCFM_MAN + i % 3 : 0); s.coins = 1;
		tap(300, KEY_OK);
		r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && r->s.film == s.film && r->s.coins == 1);
	}
	/* its keeper knows who has bought everything; in the bag each thing says something, and stays */
	for (i = 0; i < CC_ODDS; i++) {
		state(&s, 631, 8, 2, CCS_BAG); s.odd = (uint16_t) (1 << i);
		for (k = 0; k < 3; k++) tap(60 + 20 * k, KEY_DOWN);
		tap(200, KEY_OK); tap(300, KEY_UP);
		r = play(&s); CHECK(r->end == WAITS); memcpy(seen[0], r->lcd, sizeof r->lcd);
		for (k = 0; k < 3; k++) tap(60 + 20 * k, KEY_DOWN);
		tap(200, KEY_OK); tap(300, KEY_UP);
		for (k = 0; k < 13; k++) tap(400 + 60 * k, KEY_OK);
		r = play(&s); CHECK(r->end == WAITS && memcmp(seen[0], r->lcd, sizeof r->lcd) && r->s.odd == s.odd);
	}
	/* the moustache goes on and off, and only when he says so */
	for (i = 0; i < 4; i++) {
		state(&s, 631, 8, 2, CCS_BAG); s.odd = 1 << CCL_MOUSTACHE; s.face = (uint8_t) (i >> 1);
		for (k = 0; k < 3; k++) tap(60 + 20 * k, KEY_DOWN);
		tap(200, KEY_OK); tap(300, KEY_UP); tap(400, KEY_OK); tap(500, i & 1 ? KEY_RIGHT : KEY_LEFT); tap(600, KEY_OK);
		r = play(&s); CHECK(CC_MASKED(&r->s) == (i >> 1 ^ !(i & 1)) && r->s.odd == s.odd);
	}
	/* the third hand: of six strikes two are out of turn, so he is hurt less */
	for (i = n = k = 0; i < 40; i++) {
		int j, hand;

		for (hand = 0; hand < 2; hand++) {
			state(&s, 799, 8, 2, CCS_FIGHT); s.being = 0; s.foe_hp = 200; s.hp = s.hpmax = 200; s.joy = 0;
			s.seed = (uint32_t) (i * 7919 + 1); s.odd = (uint16_t) (hand << CCL_HAND);
			for (j = 0; j < 6; j++) tap(100 + 100 * j, KEY_OK);
			tap(900, KEY_BACK);
			r = play(&s);
			CHECK(r->end == QUITS && r->s.scene == CCS_FIGHT);
			if (hand) n += 200 - r->s.hp; else k += 200 - r->s.hp;
		}
	}
	CHECK(n > 0 && n * 10 < k * 9 && n * 10 > k * 4);
	/* Super Strength doubles each of the strikes, also the one after the third hand's */
	for (i = k = 0; i < 20; i++) {
		int j;

		state(&s, 799, 8, 2, CCS_FIGHT); s.being = 0; s.foe_hp = 200; s.hp = s.hpmax = 200; s.joy = 0;
		s.seed = (uint32_t) (i * 7919 + 1); s.odd = 1 << CCL_HAND; s.worn[0] = CC_STRENGTH;
		for (j = 0; j < 8; j++) tap(100 + 100 * j, KEY_OK);
		tap(1100, KEY_BACK);
		r = play(&s); CHECK(r->end == QUITS && !(r->s.foe_hp & 1));
		k += 200 - r->s.foe_hp;
	}
	CHECK(k > 0);
	/* the third hand's trick: when it works, the next strike is not answered */
	{
		int j, hurt[2][2] = { { 0, 0 }, { 0, 0 } };

		for (i = 0; i < 240; i++) {
			state(&s, 799, 8, 2, CCS_FIGHT); s.being = 0; s.foe_hp = 200; s.hp = s.hpmax = 200; s.joy = 0;
			s.seed = (uint32_t) (i / 4 * 7919 + 1); s.odd = 1 << CCL_HAND;
			tap(100, KEY_OK); tap(200, KEY_OK);
			for (j = 0; i & 1 && j < CCA_TRICK; j++) tap(240 + 10 * j, KEY_DOWN);
			tap(300, KEY_OK);
			for (j = 0; i & 1 && j < CCA_TRICK; j++) tap(340 + 10 * j, KEY_UP);
			if (i & 2) tap(400, KEY_OK);
			tap(600, KEY_BACK);
			r = play(&s); CHECK(r->end == QUITS);
			hurt[i & 1][i >> 1 & 1] += 200 - r->s.hp;
		}
		n = hurt[1][1] - hurt[1][0]; k = hurt[0][1] - hurt[0][0];	/* by the fourth move alone */
		if (!(n > 0 && n * 10 < k * 8)) printf("hurt after a trick %d, after a strike %d\n", n, k);
		CHECK(n > 0 && n * 10 < k * 8);
	}
	/* a stranger again to a food truck, and to the patrol, who ask anew */
	state(&s, 674, 8, 2, CCS_TALK); s.being = CC_PATROL; s.foe_hp = CC_E + 1; s.posted = CCL_TOLD; s.odd = 1 << CCL_MOUSTACHE;
	CHECK(cc_mask(&s) == 1 && !(s.posted & (CCL_TOLD | CCL_LIED)));
	tap(100, KEY_OK); tap(200, KEY_RIGHT); tap(300, KEY_OK);
	r = play(&s); CHECK(r->end == BECOMES && r->s.posted == CCL_LIED && r->s.face == 1 && r->s.place == 674);
	s = r->s;		/* without it the patrol knows him as before */
	CHECK(cc_mask(&s) == 0 && s.posted == CCL_TOLD && cc_mask(&s) == 1 && s.posted == CCL_LIED);
	for (i = 0; i < 2; i++) {
		state(&s, 674, 8, 2, CCS_TALK); s.being = (uint8_t) (i ? CC_FALAFEL : CC_COURIER); s.face = 1;
		s.trucks = 3; s.bikes = CCJ_MET1;
		for (k = 0; k < 16; k++) tap(100 + 60 * k, k & 1 ? KEY_RIGHT : KEY_OK);
		r = play(&s); CHECK(r->end == BECOMES && r->s.face == (1 | CC_FACE_SEEN(i ? 5 : 0)));
	}
	/* the till: each row once, then once more with no coins */
	for (i = 0; i < 12; i++) {
		state(&s, 900, 2, 5, CCS_SNAIL); s.coins = i < 6 ? 9 : 0; s.hp = 1; s.empties = (uint8_t) (i == 10 ? 4 : 5);
		for (k = 0; k < 2; k++) tap(60 + 20 * k, KEY_UP);
		for (k = 0; k < 2; k++) tap(100 + 20 * k, KEY_LEFT);
		tap(300, KEY_OK);
		for (k = 0; k < i % 6; k++) tap(400 + 20 * k, KEY_DOWN);
		tap(600, KEY_OK); tap(700, KEY_OK); if (i % 6 == 3) { tap(800, KEY_LEFT); tap(900, KEY_OK); }
		r = play(&s);
		CHECK(r->s.hp == (i == 0 ? 1 + (s.hpmax + 1) / 2 : 1));
		CHECK(r->s.pack[CCI_BEER] == s.pack[CCI_BEER] + (i == 1) && r->s.pack[CCI_WINE] == s.pack[CCI_WINE] + (i == 2));
		CHECK(r->s.toys == (i == 3) && r->s.empties == (i == 4 ? 0 : s.empties));
		CHECK(r->s.coins == (i == 3 ? 6 : i == 4 ? 10 : i < 3 ? 8 : s.coins));
	}
	/* Good Bargain gives a part back, also when glass is sold for as much */
	state(&s, 900, 2, 5, CCS_SNAIL); s.coins = 1; s.empties = 5; s.worn[0] = CC_BARGAIN; s.change = 95;
	tap(60, KEY_UP); tap(80, KEY_UP); tap(100, KEY_LEFT); tap(120, KEY_LEFT); tap(300, KEY_OK);
	tap(400, KEY_DOWN); tap(500, KEY_OK); tap(600, KEY_OK);
	for (k = 0; k < 3; k++) tap(700 + 20 * k, KEY_DOWN);
	for (k = 0; k < 4; k++) tap(800 + 100 * k, KEY_OK);
	r = play(&s); CHECK(r->s.empties == 0 && r->s.pack[CCI_BEER] == s.pack[CCI_BEER] + 1 && r->s.coins == 2);
	/* in his bag: each does something, and only the doll ever breaks */
	for (broke = i = 0; i < CC_TOYS; i++) for (n = 0; n < (i == CCT_HUDO ? 20 : 1); n++) {
		state(&s, 900, 8, 2, CCS_BAG); s.toys = (uint16_t) (1 << i); s.seed = (uint32_t) n * 7919 + 3;
		for (k = 0; k < 3; k++) tap(60 + 20 * k, KEY_DOWN);
		tap(200, KEY_OK); tap(300, KEY_UP);		/* the last of the things */
		r = play(&s); CHECK(r->end == WAITS); memcpy(seen[0], r->lcd, sizeof r->lcd);
		for (k = 0; k < 3; k++) tap(60 + 20 * k, KEY_DOWN);
		tap(200, KEY_OK); tap(300, KEY_UP); tap(400, KEY_OK);
		r = play(&s); CHECK(r->end == WAITS && memcmp(seen[0], r->lcd, sizeof r->lcd));
		for (k = 0; k < 3; k++) tap(60 + 20 * k, KEY_DOWN);
		tap(200, KEY_OK); tap(300, KEY_UP); tap(400, KEY_OK); tap(500, KEY_OK); tap(600, KEY_BACK); tap(700, KEY_BACK);
		r = play(&s); CHECK(r->end == BECOMES && (r->s.toys & ~CC_TOY_BROKEN) == s.toys);
		CHECK(i == CCT_HUDO || r->s.toys == s.toys);
		broke += r->s.toys != s.toys;
	}
	CHECK(broke > 0 && broke < 20);
	/* a building that moves does not stand where a Snail is now, also in an older game */
	state(&s, 900, 8, 2, CCS_WALK); CC_ROAM(&s, 1) = 900; tap(60, KEY_BACK);
	r = play(&s); CHECK(r->end == QUITS && CC_ROAM(&r->s, 1) != 900 && CC_ROAM(&r->s, 1));
}

/*---- the pages of his things ----------------------------------------------*/
static void pages(void)
{
	static Run at[40], first;
	CcState s, full;
	const Run *r;
	int i, k, n, clothes = 0;

	for (i = 1; i <= CC_BAG && !clothes; i++) if (CC_CLOTHES(i)) clothes = i;
	/* something in every group: down through all rows, and after the last the first
	 * again; a head would be one key too many, for on it nothing is lit */
	state(&full, 799, 8, 2, CCS_BAG);
	cc_give(&full, 1); cc_give(&full, 2); cc_give(&full, clothes); cc_give(&full, clothes + 1);
	for (i = 0; i < 6; i++) (void) CC_PUT(&full, i);
	full.pebbles = 7; full.soy = 2; full.absurd = 3; full.formal = 1; full.curious = 2; full.joy = 0;
	for (k = 0; k < 2; k++) {
		static const int all[2] = { 2 + 6 + 3, 2 + 2 + 2 + 3 };	/* pebbles, euros, soy; fists, legs, two spells, three of the story */

		for (n = 0; n <= all[k]; n++) {
			s = full; (void) into(k);
			for (i = 0; i < n; i++) tap(200 + 20 * i, KEY_DOWN);
			at[n] = *play(&s);
			CHECK(at[n].end == WAITS);
			for (i = 0; i < n; i++) CHECK(!memcmp(at[n].lcd, at[i].lcd, sizeof first.lcd) == (n == all[k] && i == 0));
		}
		/* up is the way back: from the first row to the last one, and over the heads */
		s = full; (void) into(k); tap(200, KEY_UP); tap(300, KEY_DOWN);
		r = play(&s); CHECK(!memcmp(r->lcd, at[0].lcd, sizeof first.lcd));
		s = full; (void) into(k);
		for (i = 0; i < all[k]; i++) tap(200 + 20 * i, KEY_UP);
		r = play(&s); CHECK(!memcmp(r->lcd, at[0].lcd, sizeof first.lcd));
		/* Back: the first page, on the row he came from; once more, the street */
		s = full;
		for (i = 0; i < 3 + k; i++) tap(20 + 20 * i, KEY_DOWN);
		first = *play(&s); CHECK(first.end == WAITS);
		s = full; (void) into(k); tap(200, KEY_DOWN); tap(300, KEY_BACK);
		r = play(&s); CHECK(r->end == WAITS && !memcmp(r->lcd, first.lcd, sizeof first.lcd));
		s = full; (void) into(k); tap(200, KEY_DOWN); tap(300, KEY_BACK); tap(400, KEY_BACK);
		r = play(&s); CHECK(r->end == BECOMES && r->s.scene == CCS_WALK && !memcmp(r->s.worn, full.worn, sizeof full.worn));
	}
	/* OK on the first row of each page: the piece that is on comes off */
	s = full; (void) into(0); tap(200, KEY_OK); tap(300, KEY_BACK); tap(400, KEY_BACK); tap(500, KEY_BACK);
	r = play(&s); CHECK(full.worn[CC_USED] == clothes && r->s.worn[CC_USED] == 0 && r->s.worn[0] == full.worn[0]);
	s = full; (void) into(1); tap(200, KEY_OK); tap(300, KEY_BACK); tap(400, KEY_BACK); tap(500, KEY_BACK);
	r = play(&s); CHECK(full.worn[0] == 1 && r->s.worn[0] == 0 && r->s.worn[CC_USED] == clothes);
	/* nothing there: no key does anything, and he can go */
	for (i = 0; i < 2; i++) {
		state(&s, 799, 8, 2, CCS_BAG); s.euros = 0; s.joy = 0; (void) into(0);
		tap(200, KEY_OK); tap(220, KEY_LEFT); tap(240, KEY_UP); tap(260, KEY_DOWN); tap(280, KEY_OK);
		if (i) { tap(300, KEY_BACK); tap(400, KEY_BACK); }
		r = play(&s); CHECK(r->end == (i ? BECOMES : WAITS));
		if (i) CHECK(r->s.scene == CCS_WALK && r->s.packed == s.packed && r->s.hp == s.hp);
	}
	/* the last thing is eaten, and its head goes too: the row above, if there is one, is lit */
	for (i = 0; i < 2; i++) {
		state(&s, 799, 8, 2, CCS_BAG); s.euros = 0; s.joy = 0; s.soy = 1; s.hp = 4;
		if (i) cc_give(&s, clothes);
		(void) into(0); tap(200, KEY_UP); tap(300, KEY_OK); tap(400, KEY_OK);	/* the window */
		tap(500, KEY_OK); tap(700, KEY_BACK); tap(800, KEY_BACK); tap(900, KEY_BACK);
		r = play(&s); CHECK(r->end == BECOMES && !r->s.soy && r->s.hp == 20 && !r->s.worn[CC_USED]);
	}
}

/*---- what the player is called -------------------------------------------*/
static void only_start(void) { (void) loti_start(0); CHECK(L.s.called ? strcmp(loti_name(), "Loti") : !strcmp(loti_name(), "Loti")); }
static void again(void) { (void) loti_start(0); loti_new(); CHECK(strcmp(loti_name(), "Loti")); }

static void called(void)
{
	static const int where[] = { CCS_BAG, CCS_MAP, CCS_QUESTS, CCS_PEOPLE };
	CcState s;
	Run loti;
	const Run *r;
	int i;

	/* an old game goes on with Loti */
	state(&s, 799, 8, 2, CCS_WALK); CHECK(!s.called);
	instead = only_start; r = play(&s); CHECK(!r->s.called && r->s.place == 799);
	s.called = 40; r = play(&s); CHECK(r->s.called == 40);
	/* no game yet: somebody is drawn; and for another one somebody else */
	s.seed = 0; s.called = 0; r = play(&s); CHECK(r->s.called && r->s.seed && r->s.steps == 0);
	state(&s, 799, 8, 2, CCS_WALK); s.called = r->s.called; s.steps = 9;
	instead = again; r = play(&s); CHECK(r->s.called && r->s.called != s.called && r->s.steps == 0);
	s.called = 0; r = play(&s); CHECK(r->s.called);
	instead = 0;
	/* the name is on these pages; a number from a later game is Loti */
	for (i = 0; i < 4; i++) {
		state(&s, 799, 8, 2, where[i]); s.mapped = 1;
		(void) play(&s); loti = *play(&s); CHECK(loti.end == WAITS);
		s.called = 255; r = play(&s); CHECK(r->end == WAITS && !memcmp(r->lcd, loti.lcd, sizeof loti.lcd));
		s.called = 146; r = play(&s); CHECK(r->end == WAITS);
		if (i < 2) CHECK(memcmp(r->lcd, loti.lcd, sizeof loti.lcd));
	}
}

int main(int argc, char **argv)
{
	char path[200];
	int fd, i;
	static const char *const file[] = { "state", "graph", "pins", "rats", "way" };
	static void (*const part[])(void) = {
		chase, below, questions, begins, ways_out, waiting, traffic, border, halls, cellar,
		bar, milk, things, people, folk, posts, landmarks, columns, shut_in, tarasy, pubs,
		movers, born, haunt, patience, booths, buzzes, quests, crafts, mishaps, arcade, snails, called, pages };
	int which = 0, parts = 1;	/* DIRECTORY [WHICH PARTS]: some of them, for side by side */

	if (argc == 4) { which = atoi(argv[2]); parts = atoi(argv[3]); }
	if ((argc != 2 && argc != 4) || parts < 1 || !mkdtemp(home)) return 2;
	source = argv[1];
	snprintf(path, sizeof path, "%s/warsaw.world", source);
	fd = open(path, O_RDONLY);
	if (fd < 0 || !cc_world(fd, &world)) return 2;
	run = mmap(0, sizeof *run, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
	if (run == MAP_FAILED) return 2;
	frame_ticks = 3;
	for (i = 0; i < (int) (sizeof part / sizeof *part); i++) if (i % parts == which) part[i]();
	for (i = 0; i < 5; i++) {
		snprintf(path, sizeof path, "%s/%s", home, file[i]);
		unlink(path);
	}
	rmdir(home);
	printf("keys: %d checks, %d failed\n", total, fails);
	return fails != 0;
}
