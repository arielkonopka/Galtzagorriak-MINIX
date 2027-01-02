/* SPDX-License-Identifier: GPL-3.0-or-later
 * loti - what the scenes of Galtzagorriak share (loti.h).
 */
#include <sys/types.h>
#include <sys/times.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "loti.h"
#include "says.h"

Loti L;
const char *const loti_things[CCI_KINDS] = { "Amarena", "Beer", "Stale bread", "Winch",
	"Bat camera", "Paper clip", "Copper wire", "Bike lamp bulb", "Small reactor",
	"Dandelions", "Mole's spade", "Jar of dust", "Form", "Toothless key",
	"Megaphone", "Mossy passport" };
const char *const loti_crafts[CCP_ALL] = { "Lock picking", "Disco moves", "Craft beer", "Mordor",
	"Good Bargain", "Gluten allergy", "Judo" };
const char *const loti_levels[CC_TOP + 1] = { "I", "II", "III", "IV", "V" };
const char *const loti_spells[SP_ALL] = { "Electric spark", "Small explosion", "Gamma flash", "Terrible smell",
	"Smell of visions", "Fungal infection", "PhD in breakdance", "Disco inferno", "Kitchen revolution", "Demonic laughter",
	"Blind flight", "Nobody there", "Clever falls", "Steel pants", "Music in a pocket", "ADHD" };
static int state;
static int fresh;			/* a new picture: no key was for it yet */
static int had;			/* and his coins */
static int felt;			/* his life when the motor last looked */

static int data(const char *name)
{
	int fd = open(name, O_RDONLY);

	if (fd < 0) {
		gui_clear();
		gui_title("Galtzagorriak");
		gui_center(24, "A file is missing:", 0);
		gui_center(32, name, 0);
		gui_center(48, "Install the package again.", 0);
		gui_flush();
		gui_key();
		gui_close();
		(void) unlink(loti_home("lock"));
		exit(1);
	}
	return fd;
}

static int own(const char *name)
{
	return open(name, O_RDWR | O_CREAT, 0644);	/* -1: it forgets */
}

/* Keys pressed before the new picture was there are not meant for it: those
 * that wait are dropped, and one still down is no click when it goes up. */
void loti_settle(void)
{
	fresh = 0;
	L.in.rep = 0;
	while (gui_input(&L.in, 0, 1)) ;
	memset(L.in.t, 0, sizeof L.in.t);
}

/* The switch of Settings > Sound: Vibro (all of it) and Game vibro. */
static int may_buzz(void)
{
	char b[100], *s;
	int fd = open("/etc/flipper/sound.conf", O_RDONLY), n;

	if (fd < 0) return 1;
	n = read(fd, b, sizeof b - 1);
	close(fd);
	b[n > 0 ? n : 0] = 0;
	for (s = b; s; s = strchr(s, '\n')) {
		if (*s == '\n') s++;
		if (!strncmp(s, "Vibro: off", 10) || !strncmp(s, "Game vibro: off", 15)) return 0;
	}
	return 1;
}

/* Life lost since the last look shakes the Flipper, the longer the more it
 * was.  The kernel ends the buzz: nobody waits for it. */
static void feel(int now)
{
	char ms[12];
	int lost = felt - now, fd;

	felt = now;
	if (lost <= 0 || !may_buzz() || (fd = open("/dev/vibro", O_WRONLY)) < 0) return;
	lost = 40 + 30 * lost;		/* less than 70 ms is hardly felt */
	sprintf(ms, "%d", lost < 500 ? lost : 500);
	(void) write(fd, ms, strlen(ms));
	close(fd);
}

static char named[NM_SIZE + 1] = "mLoti";

/* A new game: somebody else, and not who it was the last time. */
static void name_draw(void)
{
	int fd = open(loti_data("names"), O_RDONLY), was = L.s.called;

	cc_new(&L.s, &L.w, (uint32_t) time((time_t *) 0));
	if (fd < 0) return;
	L.s.called = (uint8_t) nm_draw(L.s.seed, (int) ((long) lseek(fd, (off_t) 0, SEEK_END) / NM_SIZE), was);
	close(fd);
}

/* A number this game does not know, or no file: Loti. */
static void name_read(void)
{
	int fd;

	strcpy(named, "mLoti");
	if (!L.s.called || (fd = open(loti_data("names"), O_RDONLY)) < 0) return;
	if (lseek(fd, (off_t) L.s.called * NM_SIZE, SEEK_SET) < 0 || read(fd, named, NM_SIZE) != NM_SIZE)
		strcpy(named, "mLoti");
	close(fd);
}

const char *loti_name(void) { return named + 1; }
void loti_tell(char *to, const char *from, int size) { nm_tell(to, from, size, named); }

int loti_start(int files)
{
	int old;

	if (gui_open() < 0) exit(1);
	mkdir("/home/flipper/.loti", 0755);
	/* while a scene runs, the save is not for others: the phone waits */
	if ((old = open(loti_home("lock"), O_WRONLY | O_CREAT, 0644)) >= 0) close(old);
	L.world = data(loti_data("world"));
	L.says = data(loti_data("says"));
	if (files & LF_BEINGS) L.beings = data(loti_data("beings"));
	if (files & LF_ART) {
		L.tiles = data(loti_data("tiles"));
		L.sprites = data(loti_data("sprites"));
	}
	if (files & LF_PIECES) {
		L.f.reg = data(loti_data("registry"));
		L.f.pins = data(loti_data("pins"));
		L.f.own = own(loti_home("pins"));
	}
	if (files & LF_GRAPH) L.graph = own(loti_home("graph"));
	if (files & LF_RATS) {
		L.rats = data(loti_data("rats"));
		L.ratmem = own(loti_home("rats"));
	}
	state = own(loti_home("state"));
	if (!cc_world(L.world, &L.w)) data(loti_data("world (damaged)"));
	old = cc_load(state, &L.s);	/* loti_place() takes him home from no place */
	if (!old) name_draw();
	name_read();
	loti_place();
	felt = L.s.hp; had = L.s.coins;
	fresh = 1;
	return old;
}

void loti_new(void)
{
	static const char *const name[] = { loti_home("graph"), loti_home("pins"),
		loti_home("rats"), loti_home("state"), loti_home("cards") };
	char to[40];
	int i;

	if (state >= 0) close(state);
	for (i = 0; i < 5; i++) {
		sprintf(to, "%s.old", name[i]);
		if (rename(name[i], to) < 0) unlink(name[i]);
	}
	unlink(loti_home("way"));
	state = own(name[3]);
	name_draw();
	name_read();
	felt = L.s.hp; had = L.s.coins;
	loti_place();
}

void loti_paint(const char *name)
{
	unsigned char row[16];
	int fd = open(name, O_RDONLY), x, y;

	gui_clear();
	if (fd < 0) return;
	if (lseek(fd, (off_t) 10, SEEK_SET) == 10)
		for (y = 0; y < GUI_H && read(fd, (char *) row, 16) == 16; y++)
			for (x = 0; x < 16; x++) gui_bits8(8 * x, y, row + x, 1, 0);
	close(fd);
}

void loti_place(void)
{
	if (cc_place(L.world, &L.w, L.s.place, &L.p)) return;
	L.s.place = L.w.home;		/* a damaged record: home again */
	cc_place(L.world, &L.w, L.s.place, &L.p);
}

/* What a skill makes of what has just happened: a part of the money back, and what
 * bread does to him.  Here, so that no shop and no kitchen has to know. */
static void after(int tell)
{
	static int busy;
	char text[LOTI_TEXT];
	int k;

	if (busy) return;
	busy = 1;
	(void) cc_refund(&L.s, had - L.s.coins);
	had = L.s.coins;
	if (L.s.ate) {
		L.s.ate = 0;
		if (CC_HAS_ON(&L.s, CC_GLUTEN)) {
			L.s.hp = (uint8_t) (L.s.hp > 3 ? L.s.hp - 2 : 1);
			if (tell) { loti_say(SAY_GLUTEN, text); loti_popup("Gluten allergy", text); }
		}
	}
	if (L.s.grown && tell) {
		k = L.s.grown - 1;
		L.s.grown = 0;
		sprintf(text, "Practice pays: level %s.|%s", loti_levels[cc_craft_level(&L.s, k)],
			cc_craft_level(&L.s, k) == CC_TOP ? "Nobody does it better." : LOTI_CAP_HE " does it better now.");
		loti_popup(loti_crafts[k], text);
	}
	busy = 0;
}

void loti_paid(void) { after(0); }

void loti_scene(int scene)
{
	static const char *const prog[CCS_SCENES] = { "/usr/bin/lotiwalk",
		"/usr/bin/lotifight", "/usr/bin/lotitalk", "/usr/bin/lotibag",
		"/usr/bin/lotitale", "/usr/bin/lotibar",
		"/usr/bin/lotiroom", "/usr/bin/lotijanusz",
		"/usr/bin/lotimap", "/usr/bin/lotipin", "/usr/bin/lotivalutor",
		"/usr/bin/lotihall", "/usr/bin/lotilocal", "/usr/bin/lotigong",
		"/usr/bin/loticab", "/usr/bin/lotilab",
		"/usr/bin/lotiparl", "/usr/bin/lotisphinx",
		"/usr/bin/lotipeople", "/usr/bin/lotiplan",
		"/usr/bin/lotihaunt", "/usr/bin/lotibooth",
		"/usr/bin/lotimilk", "/usr/bin/lotimall", "/usr/bin/lotipub",
		"/usr/bin/lotiquests", "/usr/bin/lotisign", "/usr/bin/lotiarcade", "/usr/bin/lotisnail" };
	int fd;

	/* his life ran out: he is half well at home by now, so say it here */
	if (scene == CCS_TALE && (L.s.tale == CCT_DOWN || L.s.tale == CCT_VENOM)) felt = 255, feel(0);
	else { after(1); feel(L.s.hp); }
	L.s.scene = (uint8_t) scene;
	if (!cc_save(state, &L.s)) loti_popup("Not saved", "The card is full or|cannot be written.");
	gui_close();
	for (fd = 3; fd < 20; fd++) close(fd);
	execl(prog[scene], prog[scene], (char *) 0);
	/* No room next to this program: a small one takes its place first, and that one starts
	 * the scene (lotihop.c). */
	execl("/usr/bin/lotihop", "lotihop", prog[scene], (char *) 0);
	/* not even that: the state is safe, the scene comes next time */
	(void) unlink(loti_home("lock"));
	if (gui_open() == 0) {
		loti_popup("Not enough memory", "Close another program|and come back.");
		gui_close();
	}
	exit(1);
}

void loti_quit(void)
{
	after(0);
	if (!cc_save(state, &L.s) && !LOTI_ALONE) loti_popup("Not saved", "The card is full or|cannot be written.");
	(void) unlink(loti_home("lock"));
	gui_close();
	exit(0);
}

int loti_rest(int clicks, int rep, int ms)
{
	struct tms t;
	long end;
	int k;

	feel(L.s.hp);
	if (fresh) loti_settle();
	L.in.rep = (unsigned char) rep;
	L.in.rep_ms = 90;
	end = (long) times(&t) + ((long) ms * CLK_TCK + 999) / 1000;
	k = gui_input(&L.in, clicks, ms) & ~KEY_LONG;
	/* 0 before its time: an alert came or went; it may have hidden the last
	 * frame, and it took the release of a key that was held */
	if (k == 0 && (ms < 0 || (long) times(&t) < end)) {
		L.in.down = L.in.spoilt = 0;
		gui_flush();
	}
	return k;
}

int loti_key(int clicks, int rep)
{
	int k;

	while ((k = loti_rest(clicks, rep, -1)) == 0) ;
	return k;
}

/* An alert takes the release of a key that was held.  Keys count here as they
 * go down, so one that seems to be held cannot keep the others from working;
 * and back before the time without a key means that an alert has gone. */
int loti_wait(int ms)
{
	struct tms t;
	long end = (long) times(&t) + ((long) ms * CLK_TCK + 999) / 1000;
	int k;

	feel(L.s.hp);
	k = gui_input(&L.in, 0, ms) & ~KEY_LONG;

	if (k == 0 && (long) times(&t) < end) L.in.down = L.in.spoilt = 0;
	return k;
}

void loti_say(int n, char *to)
{
	char tail[LOTI_TEXT];		/* or the line as it is in the file */
	int k = 0;

	if (n > 0 && n & (int) CC_PAIR) {	/* a pigeon's: CC_COO */
		loti_say(SAY_PIG_OPEN1 + (n >> 8 & 15), to);
		loti_say(SAY_PIG_SAY1 + (n & 0xFF), tail);
		if (strlen(to) + strlen(tail) + 2 <= LOTI_TEXT) strcat(strcat(to, "|"), tail);
		return;
	}
	if (n > 0 && lseek(L.says, (off_t) ((long) n * SAY_SIZE), SEEK_SET) >= 0)
		k = read(L.says, tail, SAY_SIZE);
	tail[k > 0 ? k : 0] = 0;
	loti_tell(to, tail, LOTI_TEXT);
}

void loti_lines(int y, const char *t)
{
	char line[GUI_COLS + 1], told[GUI_COLS + 1];
	int n;

	while (*t) {
		for (n = 0; *t && *t != '|'; t++) if (n < GUI_COLS) line[n++] = *t;
		line[n] = 0;
		if (*t) t++;
		loti_tell(told, line, sizeof told);
		gui_text(4, y, told, 0);
		y += 7;
	}
}

/* The person who is, or CC_NOBODY; to: LOTI_WHOSE bytes for the name. */
static int person(int who, char *to)
{
	uint8_t n = CC_NOBODY;
	int fd, k = 0;

	if ((fd = open(loti_data("people"), O_RDONLY)) >= 0) {
		if (lseek(fd, (off_t) who, SEEK_SET) >= 0 && read(fd, (char *) &n, 1) == 1 && n != CC_NOBODY &&
		    lseek(fd, (off_t) (CC_PEOPLE_AT + (long) sizeof(CcPerson) * n + 4), SEEK_SET) >= 0)
			k = read(fd, to, LOTI_WHOSE - 1);
		close(fd);
	}
	to[k > 0 ? k : 0] = 0;
	return to[0] ? n : CC_NOBODY;
}

int loti_who(int who, char *to) { return person(who, to) != CC_NOBODY; }

const char *loti_met(int who)
{
	static char name[LOTI_WHOSE];
	static int last = -1;
	uint8_t bits = 0;
	int fd, n;

	if (who == last) return name[0] ? name : (char *) 0;
	last = who;
	if ((n = person(who, name)) == CC_NOBODY) return (char *) 0;
	if ((fd = own(loti_home("rats"))) < 0) return name;
	if (lseek(fd, (off_t) (CC_MET_AT + n / 8), SEEK_SET) >= 0) {
		(void) read(fd, (char *) &bits, 1);
		if (!(bits >> n % 8 & 1)) {	/* the card is written once for each */
			bits |= (uint8_t) (1 << n % 8);
			L.s.ask = 1;		/* a quest may begin with that */
			if (lseek(fd, (off_t) (CC_MET_AT + n / 8), SEEK_SET) >= 0)
				(void) write(fd, (char *) &bits, 1);
		}
	}
	close(fd);
	return name;
}

static void box(const char *title, const char *text)
{
	int n = 1, y;
	const char *c;

	for (c = text; *c; c++) n += *c == '|';
	y = GUI_H - 3 - 7 * (n + (title != 0));
	gui_fill(0, y - 2, GUI_W - 1, GUI_H - 1, 0);
	gui_frame(0, y - 1, GUI_W - 1, GUI_H - 1);
	if (title) {
		gui_fill(0, y - 1, GUI_W - 1, y + 6, 1);
		gui_text(4, y, title, 1);
		y += 8;
	} else y++;
	loti_lines(y, text);
	gui_flush();
	fresh = 1;
}

void loti_popup(const char *title, const char *text)
{
	int k;

	box(title, text);
	LOTI_TOUCH(TOUCH_OK);
	do k = loti_key(KEY_OK | KEY_BACK, 0); while (k != KEY_OK && k != KEY_BACK);
	LOTI_TOUCH(TOUCH_BEFORE);
	after(1);
}

int loti_turn(const char *title, const char *text)
{
	int k;

	box(title, text);
	LOTI_TOUCH(TOUCH_OK);
	do k = loti_key(KEY_OK | KEY_BACK, KEY_UP | KEY_DOWN); while (!(k & (KEY_OK | KEY_BACK | KEY_UP | KEY_DOWN)));
	LOTI_TOUCH(TOUCH_BEFORE);
	return k;
}

int loti_ask(const char *text) { return loti_asks((char *) 0, text); }

int loti_asks(const char *title, const char *text)
{
	int k, up = strchr(text, '^') ? KEY_UP : 0;

	box(title, text);
	LOTI_TOUCH_ANSWER(text);
	for (;;) {
		k = loti_key(KEY_LEFT | KEY_RIGHT | KEY_BACK | up, 0);
		LOTI_TOUCH_ANSWERED(k & (KEY_LEFT | KEY_RIGHT | KEY_BACK | up));
		if (up && k == KEY_UP) return 3;
		if (k == KEY_LEFT || k == KEY_RIGHT) {
			if (CC_HAS_ON(&L.s, CC_MORDOR)) {	/* he cannot say just yes or no */
				char said[LOTI_TEXT];

				loti_say((k == KEY_LEFT ? SAY_CORP_YES_1 : SAY_CORP_NO_1) + (int) ((L.s.steps + L.s.place) % 3), said);
				loti_popup(loti_name(), said);
			}
			return k == KEY_LEFT ? 1 : 2;
		}
		if (k == KEY_BACK) return 0;
	}
}

/* Life and magic; gold, euros, bottles and what he has drunk only when there is any.  A
 * picture and a number each, and at the end of the line what works on him. */
void loti_status(void)
{
	static const unsigned char pic[6][5] = {	/* rows of 5, the left is bit 4 */
		{ 0x0A, 0x1F, 0x1F, 0x0E, 0x04 },	/* a heart */
		{ 0x04, 0x0E, 0x1F, 0x0E, 0x04 },	/* a spark */
		{ 0x0E, 0x11, 0x15, 0x11, 0x0E },	/* a coin */
		{ 0x07, 0x1E, 0x08, 0x1E, 0x07 },	/* a euro */
		{ 0x04, 0x04, 0x0E, 0x0E, 0x0E },	/* a bottle */
		{ 0x1F, 0x11, 0x0E, 0x04, 0x0E },	/* a glass */
	};
	char t[12];
	int i, k, n, x = 1, end = GUI_W;

	gui_fill(0, 56, GUI_W - 1, GUI_H - 1, 0);
	t[0] = 0;
	if (L.s.venom) strcpy(t, "venom");
	else if (L.s.immortal) sprintf(t, "safe %d", L.s.immortal);
	else if (L.s.favour) sprintf(t, "%s %d", L.s.favour == CCF_UNSEEN ? "eye" : "zap", L.s.favour_left);
	if (t[0]) {
		end -= 4 * (int) strlen(t);
		gui_text(end, 57, t, L.s.venom != 0);
	}
	for (i = 0; i < 6; i++) {
		if (i < 2) sprintf(t, "%d/%d", i ? L.s.mp : L.s.hp, i ? L.s.mpmax : L.s.hpmax);
		else if (i < 5) {
			n = i == 2 ? L.s.coins : i == 3 ? L.s.euros : L.s.pack[CCI_WINE] + L.s.pack[CCI_BEER] + L.s.cider;
			if (n == 0) continue;
			sprintf(t, "%d", n);
			if (x + 7 + 4 * (int) strlen(t) > end) continue;
		}
		else sprintf(t, "%d.%d", L.s.tipsy / CC_SIP, L.s.tipsy % CC_SIP * 10 / CC_SIP);
		if (i == 5 && (!L.s.tipsy || x + 19 > end)) break;
		for (k = 0; k < 25; k++)
			if (pic[i][k / 5] >> (4 - k % 5) & 1) gui_pixel(x + k % 5, 57 + k / 5, 1);
		gui_text(x + 7, 57, t, 0);
		x += 4 * (int) strlen(t) + 9;
	}
}

void loti_drunk(const char *what, int how, const unsigned short *say)
{
	char text[LOTI_TEXT];

	if (how == CCD_DEAD) {
		cc_home(&L.s, &L.w);
		L.s.tale = CCT_VENOM;
		loti_scene(CCS_TALE);
	}
	loti_say(how == CCD_ASLEEP && CC_HOMED(&L.s) == CCO_BARREL ? SAY_HOME_NAP : say[how], text);
	loti_popup(what, text);
}

/* Only the heads are read: no buffer for code. */
int loti_fresh(int lo, int hi)
{
	Piece piece;
	int n, k = 0, got = 0;

	for (n = lo; n <= hi; n++)
		if (!cc_owns(&L.s, n) && piece_head(L.f.reg, n, &piece) &&
		    cc_roll(&L.s, ++k) == 1) got = n;
	return got;
}

void loti_given(int n)
{
	Piece piece;
	char text[96];

	if (!piece_head(L.f.reg, n, &piece)) return;
	/* a sixth skill does not work until he makes room for it */
	sprintf(text, n <= CC_SKILLS && !CC_HAS_ON(&L.s, n) ? "%s|Not in use: five are. OK in|the street, then Knowledge." :
		"%s|OK in the street, then|%s.", piece.h.name, CC_CLOTHES(n) ? "Inventory" : "Knowledge");
	loti_popup("A gift", text);
}

static int pic(int fd, int n, unsigned char *b, int size)
{
	return lseek(fd, (off_t) ((long) n * size), SEEK_SET) >= 0 &&
	       read(fd, (char *) b, size) == size;
}

int loti_bits(int n, unsigned char *b)
{
	return pic(L.tiles, n, b, 32);
}

void loti_tile(int n, int x, int y)
{
	unsigned char b[32], half[2][16];
	int i;

	if (!loti_bits(n, b)) return;
	for (i = 0; i < 32; i++) half[i & 1][i >> 1] = b[i];
	gui_bits8(x, y, half[0], 16, 0);
	gui_bits8(x + 8, y, half[1], 16, 0);
#ifdef LOTI_TILE_HOOK		/* the phone paints it in colour */
	LOTI_TILE_HOOK(n, x, y);
#endif
}

/* The head of BoarMan, over his own: ears, a snout, tusks, and his hair between them.  Rows
 * of ink, then of cover. */
static const unsigned short boar[2][9] = {
	{ 0x3018, 0x2828, 0x3FF8, 0x1FF0, 0x1390, 0x17D0, 0x1830, 0x0540, 0x2828 },
	{ 0x783C, 0x7FFC, 0x7FFC, 0x3FF8, 0x3FF8, 0x3FF8, 0x3FF8, 0x3FF8, 0x7FFC } };

/* His false moustache, and a chin under it: the rows 7 to 9 of his picture. */
static const unsigned short stache[] = { 0x0808, 0x0770, 0x03E0 };
#define STACHE(n)	((n) < SPRITE_BEINGS && CC_MASKED(&L.s) && !BOARMAN(n))
#define BOARMAN(n)	((n) < SPRITE_BEINGS && ((L.s.scene == CCS_SIGN && L.s.film == CCFM_ON) || CC_TUSKED(&L.s)))

int loti_picture(int n, unsigned char *b)
{
	int i, j, at, bit;

	if (!pic(L.sprites, n, b, 64)) return 0;
	if (BOARMAN(n)) {
		for (j = 0; j < 18; j++) {
			i = 8 * !(j & 1);
			b[j] = (unsigned char) ((b[j] & ~(boar[1][j / 2] >> i)) | boar[0][j / 2] >> i);
			b[32 + j] |= (unsigned char) (boar[1][j / 2] >> i);
		}
		return 1;
	}
	for (j = 0; STACHE(n) && j < 3; j++)
		for (i = 0; i < 16; i++) {
			if (!(stache[j] >> i & 1)) continue;
			at = 2 * (7 + j) + (i >> 3);
			bit = 0x80 >> (i & 7);
			b[32 + at] |= (unsigned char) bit;
			if (j < 2) b[at] |= (unsigned char) bit;
			else b[at] &= (unsigned char) ~bit;
		}
	return 1;
}

void loti_figure(const unsigned char *b, int x, int y)
{
	int i, j, at, bit;

	for (j = 0; j < 16; j++)
		for (i = x < 0 ? -x : 0; i < 16; i++) {
			at = 2 * j + (i >> 3);
			bit = 0x80 >> (i & 7);
			if (b[32 + at] & bit) gui_pixel(x + i, y + j, (b[at] & bit) != 0);
		}
}

void loti_sprite(int n, int x, int y, int k, int flip)
{
	unsigned char b[64];
	int i, j, at, bit;

	if (!pic(L.sprites, n, b, 64)) return;
	for (j = 0; j < 16 * k; j++)
		for (i = 0; i < 16 * k; i++) {
			at = flip ? 15 - i / k : i / k;
			bit = 0x80 >> (at & 7);
			at = j / k * 2 + (at >> 3);
			if (b[32 + at] & bit) gui_pixel(x + i, y + j, (b[at] & bit) != 0);
		}
#ifdef LOTI_SPRITE_HOOK
	LOTI_SPRITE_HOOK(n, x, y, k, flip);
#endif
	for (j = 0; BOARMAN(n) && j < 9 * k; j++)
		for (i = 0; i < 16 * k; i++) {
			bit = 0x8000 >> (flip ? 15 - i / k : i / k);
			if (boar[1][j / k] & bit) gui_pixel(x + i, y + j, (boar[0][j / k] & bit) != 0);
		}
	for (j = 0; STACHE(n) && j < 3 * k; j++)
		for (i = 0; i < 16 * k; i++)
			if (stache[j / k] >> (flip ? 15 - i / k : i / k) & 1) gui_pixel(x + i, y + 7 * k + j, j < 2 * k);
}

void loti_being(int being, int x, int y, int k, int flip)
{
	if (being != CC_SEEKER) { loti_sprite(SPRITE_BEINGS + being, x, y, k, flip); return; }
	/* a whole bicycle is wider: two pictures, half of one over on each side */
	loti_sprite(flip ? SPRITE_FORK : SPRITE_BEINGS + being, x - 8 * k, y, k, flip);
	loti_sprite(flip ? SPRITE_BEINGS + being : SPRITE_FORK, x + 8 * k, y, k, flip);
}
