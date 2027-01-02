/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotisign - Galtzagorriak: what stands in the street and has more to it than
 * one line (scene of loti.h): locks, the notices on advertising columns, the
 * gentlemen with their duel, and the film that is shot in Senatorska.
 *
 * The street (lotiui.c) is the largest program of the game and needs its memory
 * in one piece, so what one looks at on purpose is here.  CcState.foe_hp says
 * which: CC_SIGN_LOCK, CC_SIGN_NOTES, CC_SIGN_DUEL for Schleyer and the next for
 * Zamenhof, CC_SIGN_FILM and the next two for the film, or CC_SIGN_ARENA for all
 * three gentlemen.
 */
#include <sys/types.h>
#include <sys/times.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "loti.h"
#include "says.h"
#include "view.h"
#include "quizcore.h"

#define BIG	3			/* the picture, times larger */

static void draw(int tile)
{
	unsigned char b[32];
	int x, y;

	gui_clear();
	if (loti_bits(tile, b))
		for (y = 0; y < 16; y++) for (x = 0; x < 16; x++)
			if (b[2 * y + x / 8] & 0x80 >> x % 8)
				gui_fill(GUI_W / 2 + BIG * (x - 8), BIG * y, GUI_W / 2 + BIG * (x - 8) + BIG - 1, BIG * y + BIG - 1, 1);
	loti_status();
	gui_flush();
}

static const unsigned short face[] = { V_SCHLEYER, V_ZAMENHOF, V_GODE };	/* three players */
static const unsigned short crew[] = { V_DIRECTOR, V_CAMERAMAN };

static Quiz quiz;
static int studio;			/* the lamps are on */

/* They stand side by side in the middle of the stadium; in the studio Loti too, and each has a desk. */
static void arena(void)
{
	unsigned char b[32];
	char t[8];
	int i, x, y;

	gui_clear();
	for (i = 0; i < QUIZ_LOTI; i++) if (loti_bits(face[i], b))
		for (y = 0; y < 16; y++) for (x = 0; x < 16; x++)
			if (b[2 * y + x / 8] & 0x80 >> x % 8) gui_fill(32 * i + 2 * x, 2 * y, 32 * i + 2 * x + 1, 2 * y + 1, 1);
	if (studio) {
		loti_sprite(0, 96, 0, 2, 1);
		for (i = 0; i < QUIZ_PLAYERS; i++) {
			gui_fill(32 * i + 1, 33, 32 * i + 30, 52, 1);
			sprintf(t, "%d", quiz.score[i]);
			gui_text(32 * i + 16 - 2 * (int) strlen(t), 40, t, 1);
		}
	}
	loti_status();
	gui_flush();
}

/* Before the camera: Loti in the costume, two lamps on him, and who films it. */
static void set(void)
{
	unsigned char b[32];
	int i, x, y;

	gui_clear();
	for (i = 0; i < 2; i++) if (loti_bits(V_FILMCAM + i, b))
		for (y = 0; y < 16; y++) for (x = 0; x < 16; x++)
			if (b[2 * y + x / 8] & 0x80 >> x % 8) gui_fill(64 + 32 * i + 2 * x, 2 * y, 65 + 32 * i + 2 * x, 2 * y + 1, 1);
	for (i = 0; i < 24; i++) {		/* the light, in dots */
		gui_fill(2 + i / 2, i + 2, 2 + i / 2, i + 2, 1);
		gui_fill(61 - i / 2, i + 2, 61 - i / 2, i + 2, 1);
	}
	gui_fill(0, 0, 5, 2, 1);
	gui_fill(58, 0, 63, 2, 1);
	loti_sprite(0, 16, 0, 2, 0);
	loti_status();
	gui_flush();
}

/* All of the truck. */
static void truck(void)
{
	int i;

	gui_clear();
	for (i = 0; i < 6; i++) loti_tile(V_FILMTRUCK + i, GUI_W / 2 - 24 + 16 * (i % 3), 16 * (i / 3));
	loti_status();
	gui_flush();
}

static void say(const char *title, int n)
{
	char text[LOTI_TEXT];

	loti_say(n, text);
	loti_popup(title, text);
	if (L.s.film == CCFM_ON && L.s.foe_hp == CC_SIGN_FILM) set();
	else if (L.s.foe_hp == CC_SIGN_ARENA) arena();
	else if (L.s.foe_hp == CC_SIGN_TRUCK) truck();
	else draw(L.s.foe_hp == CC_SIGN_NOTES ? V_COLUMN : L.s.foe_hp >= CC_SIGN_FILM ? crew[L.s.foe_hp - CC_SIGN_FILM] :
		L.s.foe_hp >= CC_SIGN_DUEL ? face[L.s.foe_hp - CC_SIGN_DUEL] : V_LOCKED);
}

static void lock(void)
{
	static const char *const what[] = { "A door", "A chest", "A safe" };
	static const unsigned short said[] = { SAY_LOCK_NOHAND, SAY_LOCK_HARD, SAY_LOCK_SLIPS, 0, SAY_LOCK_EMPTY };
	CcLock l;
	char title[GUI_COLS], text[LOTI_TEXT], *n;
	int i = cc_lock(L.s.place, &l), r;

	if (i < 0) return;
	draw(V_LOCKED);
	sprintf(title, "%s, lock %s", what[l.kind], loti_levels[l.grade - 1]);
	if (!(L.s.opened[i / 8] >> i % 8 & 1)) say(title, SAY_LOCK_DOOR + l.kind);
	r = cc_pick(&L.s, L.s.place);
	if (r != CCO_OPENS) { say(title, said[r]); return; }
	loti_say(l.kind == CCQ_DOOR ? SAY_LOCK_ROOM : SAY_LOCK_COINS, text);
	if ((n = strstr(text, "##")) != 0) {
		n[0] = (char) (CC_IN_LOCK(l) > 9 ? '0' + CC_IN_LOCK(l) / 10 : ' ');
		n[1] = (char) ('0' + CC_IN_LOCK(l) % 10);
	}
	draw(V_LOCKED);			/* with the new coins below */
	loti_popup(title, text);
}

/* The notices on a column are from different times: each look finds one of them. */
static void notices(void)
{
	char note[NOTICE_SIZE + 1];
	struct tms t;
	unsigned n;
	int k = -1, fd;

	draw(V_COLUMN);
	if (CC_ALFRED(&L.s) == CCA_FOUND) {	/* this time it is he who has something to tell */
		cc_alfred(&L.s, CCA_WRITTEN);
		L.s.coins = (uint8_t) (L.s.coins > 255 - CC_FINDER ? 255 : L.s.coins + CC_FINDER);
		say((char *) 0, SAY_ALFRED_WRITE);
		say((char *) 0, SAY_ALFRED_COINS);
		return;
	}
	n = 1 + (unsigned) (times(&t) + time((time_t *) 0)) % (NOTICES - 1);
	if (!CC_ALFRED(&L.s) && n % 5 == 0) n = 0;	/* the snake: one of five until he has read it */
	if ((fd = open(loti_data("notices"), O_RDONLY)) >= 0) {
		if (lseek(fd, (off_t) n * NOTICE_SIZE, SEEK_SET) >= 0) k = read(fd, note, NOTICE_SIZE);
		close(fd);
	}
	if (k <= 0) return;
	note[k] = 0;
	if (n == 0 && !CC_ALFRED(&L.s)) cc_alfred(&L.s, CCA_READ);
	loti_popup("Advertising column", note);
}

static const char *const who[QUIZ_PLAYERS] = { "Johann Martin Schleyer", "Ludwik Zamenhof", "Alexander Gode", "Loti" };
static const char *const tongue[QUIZ_TONGUES] = { "Japanese", "Basque", "Korean" };
#define HEADS	9			/* the board: its first line */

/* The board; at: the field that is lit. */
static void board(int at)
{
	static const char *const desk[] = { "V", "E", "I", "You" };
	static const char *const head[QUIZ_TONGUES] = { "JPN", "EUS", "KOR" };
	char t[GUI_COLS];
	int f, i, x, y;

	gui_clear();
	sprintf(t, "%s, %d of %d", quiz.turn == QUIZ_LOTI ? "You choose" : strrchr(who[quiz.turn], ' ') + 1, quiz.done + 1, QUIZ_LONG);
	gui_title(t);
	for (i = 0; i < QUIZ_TONGUES; i++) {
		gui_text(8 + 28 * i, HEADS, head[i], 0);
	}
	for (f = 0; f < QUIZ_FIELDS; f++) {
		x = 28 * (f / QUIZ_ROWS);
		y = HEADS + 8 + 8 * (f % QUIZ_ROWS);
		if (f == at) gui_fill(x + 2, y - 1, x + 25, y + 6, 1);
		if (quiz.gone >> f & 1) strcpy(t, "-");
		else sprintf(t, "%d", QUIZ_POINTS(f));
		gui_text(x + 14 - 2 * (int) strlen(t), y, t, f == at);
	}
	for (i = 0; i < QUIZ_PLAYERS; i++) {
		sprintf(t, "%-3s%4d", desk[i], quiz.score[i]);
		gui_text(94, HEADS + 8 + 8 * i, t, 0);
	}
	gui_text(2, 58, quiz.turn == QUIZ_LOTI ? "OK take it   Back go away" : "OK", 0);
	gui_flush();
}

/* The field for the next question, or -1: he goes away. */
static int field(void)
{
	int at = 0, k;

	if (quiz.turn != QUIZ_LOTI) {
		at = quiz_takes(&quiz, &L.s);
		LOTI_TOUCH(TOUCH_OK);
		do {
			board(at);
			k = loti_key(KEY_OK | KEY_BACK, 0);
		} while (k != KEY_OK && k != KEY_BACK);
		return k == KEY_OK ? at : -1;
	}
	while (quiz.gone >> at & 1) at++;
	LOTI_TOUCH(TOUCH_NOTHING);
	for (;;) {
		board(at);
		k = loti_key(KEY_OK | KEY_BACK, KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT);
		if (k == KEY_BACK) return -1;
		if (k == KEY_OK && !(quiz.gone >> at & 1)) return at;
		if (k == KEY_LEFT) at = (at + QUIZ_FIELDS - QUIZ_ROWS) % QUIZ_FIELDS;
		if (k == KEY_RIGHT) at = (at + QUIZ_ROWS) % QUIZ_FIELDS;
		if (k == KEY_UP) at = at % QUIZ_ROWS ? at - 1 : at + QUIZ_ROWS - 1;
		if (k == KEY_DOWN) at = at % QUIZ_ROWS < QUIZ_ROWS - 1 ? at + 1 : at - QUIZ_ROWS + 1;
	}
}

/* Question n.  Its last line is the three answers, the right one first: that goes to right. */
static int ask(int at, int n, char *right)
{
	static const char leave[] = "(leave it to the others)";
	char text[LOTI_TEXT], title[GUI_COLS], *line[2], *said[3], *p;
	int sel = 0, i, k, r = cc_roll(&L.s, 3);

	loti_say(SAY_QUIZ_J_1A + n, text);
	if (!(p = strrchr(text, '|'))) return QUIZ_LEFT;
	*p++ = 0;
	for (i = 0; i < 3; i++) {
		said[i] = p;
		if (i < 2) { if (!(p = strchr(p, '/'))) return QUIZ_LEFT; *p++ = 0; }
	}
	strcpy(right, said[0]);
	line[0] = text;
	if ((line[1] = strchr(text, '|')) != 0) *line[1]++ = 0;
	sprintf(title, "%s for %d", tongue[at / QUIZ_ROWS], QUIZ_POINTS(at));
	LOTI_TOUCH_FRESH();
	for (;;) {
		gui_clear();
		gui_title(title);
		for (i = 0; i < 2; i++) if (line[i]) gui_text(4, 10 + 8 * i, line[i], 0);
		for (i = 0; i < 4; i++) {
			if (i == sel) gui_fill(0, 28 + 9 * i, GUI_W - 1, 36 + 9 * i, 1);
			gui_text(4, 30 + 9 * i, i < 3 ? said[(i + r) % 3] : leave, i == sel);
		}
		gui_flush();
		LOTI_TOUCH_LIST(28, 9, 4, GUI_W, &sel, 0, 4, 1, 0);
		k = loti_key(KEY_OK | KEY_BACK, KEY_UP | KEY_DOWN);
		if (k == KEY_UP) sel = (sel + 3) % 4;
		if (k == KEY_DOWN) sel = (sel + 1) % 4;
		if (k == KEY_BACK || (k == KEY_OK && sel == 3)) return QUIZ_LEFT;
		if (k == KEY_OK) return (sel + r) % 3 ? QUIZ_WRONG : QUIZ_RIGHT;
	}
}

static void duel(void)
{
	static const unsigned short first[] = { SAY_DUEL_V_1, SAY_DUEL_E_1, SAY_DUEL_I_1, SAY_DUEL_B_1 };
	static const char cup[] = "The cup";
	char text[LOTI_TEXT], right[LOTI_TEXT], title[GUI_COLS];
	int at, did, by, end, n;

	quiz_new(&quiz);
	arena();
	(void) loti_met(CCM_GODE);
	say("National Stadium", SAY_ARENA_1);
	say(who[QUIZ_GODE], SAY_ARENA_2);
	studio = 1;
	arena();
	say("National Stadium", SAY_DUEL_LIGHTS);
	loti_say(SAY_DUEL_ASK, text);
	n = loti_asks("The quizmaster", text);
	if (n != 1 && n != 2) return;
	arena();
	if (n == 2) {
		cc_duel(&L.s, CCDU_PEACE);
		say("Another way", SAY_DUEL_P_1);
		say("Another way", SAY_DUEL_P_2);
		return;
	}
	say("The quizmaster", SAY_DUEL_RULE);
	say("The quizmaster", SAY_DUEL_RULE_2);
	while (quiz.done < QUIZ_LONG) {
		if ((at = field()) < 0) return;
		n = quiz_asked(&quiz, &L.s, at);
		did = ask(at, n, right);
		by = quiz_answer(&quiz, &L.s, at, did);
		n = sprintf(text, did == QUIZ_RIGHT ? "Ding! Right:|%s.|" : did == QUIZ_WRONG ? "Honk! No, it was:|%s.|" : "It was:|%s.|", right);
		if (by == QUIZ_LOTI) strcpy(text + n, "The band plays five notes.");
		else if (by < 0) strcpy(text + n, "The others did not know.");
		else sprintf(text + n, "%s knew it.", strrchr(who[by], ' ') + 1);
		sprintf(title, "%s, %d points", by < 0 ? "Nobody" : by == QUIZ_LOTI ? "You" : strrchr(who[by], ' ') + 1, QUIZ_POINTS(at));
		arena();
		loti_popup(title, text);
	}
	end = quiz_end(&quiz);
	cc_duel(&L.s, end);
	arena();
	n = first[end - CCDU_VOLAPUK];
	say(cup, n);
	say(end == CCDU_BASQUE ? "Loti" : cup, n + 1);
	if (end == CCDU_BASQUE) say(cup, n + 2);
}

/* k 0: Schleyer, 1: Zamenhof, in their streets. */
static void gentleman(int k)
{
	char text[LOTI_TEXT];
	int n = L.s.duel, a;

	draw(face[k]);
	(void) loti_met(CCM_SCHLEYER + k);
	if (n == CCDU_SENT) {
		say(who[1], SAY_ZAM_SENT);
		L.s.duel = CCDU_STADIUM;
		say(who[1], SAY_ZAM_GOES);
	} else if (n > CCDU_STADIUM) say(who[k], k == 0 ? SAY_SCH_PEACE : SAY_ZAM_V + n - CCDU_VOLAPUK);
	else if (k) say(who[k], SAY_ZAM_1 + (int) (L.s.steps / 5 & 1));
	else {
		loti_say(n ? SAY_SCH_PLAIN : SAY_SCH_ASK, text);
		if ((a = loti_asks(who[k], text)) == 1) {
			L.s.duel = CCDU_SENT;
			say(who[k], SAY_SCH_GOES);
		} else if (a == 2 && !n) {
			L.s.duel = CCDU_SHRUG;
			say(who[k], SAY_SCH_SHRUG);
		}
	}
}

/* The director: he waits for an actor.  Back in a take: Loti walks away without the costume, and is late again. */
static void film(void)
{
	static const char boss[] = "Quentin Truffelin";
	static const unsigned short after[] = { SAY_FILM_AFTER_M, SAY_FILM_AFTER_H, SAY_FILM_AFTER_B };
	char text[LOTI_TEXT], title[GUI_COLS];
	int i, k, n = 0, again = L.s.film == CCFM_ON;

	(void) loti_met(CCM_DIRECTOR);
	if (L.s.film > CCFM_ON) { say(boss, after[L.s.film - CCFM_MAN]); return; }
	L.s.film = CCFM_NONE;
	say(boss, again ? SAY_FILM_AGAIN : SAY_FILM_LATE);
	if (!again) say(boss, SAY_FILM_WHO);
	L.s.film = CCFM_ON;
	set();
	say("The costume", SAY_FILM_SUIT);
	for (i = 0; i < CC_TAKES; i++) {
		sprintf(title, "BoarMan, take %d", 9 * i + 5);
		loti_say(SAY_FILM_T_1 + i, text);
		k = loti_asks(title, text);
		if (k != 1 && k != 2) return;
		set();
		n += k == 2;
		say(boss, (k == 2 ? SAY_FILM_B_1 : SAY_FILM_M_1) + i);
	}
	k = cc_film(&L.s, n);
	n = SAY_FILM_MAN_1 + 2 * (k - CCFM_MAN);
	draw(V_DIRECTOR);
	say("The film", n);
	say("The film", n + 1);
}

int main(void)
{
	loti_start(LF_ART);
	if (L.s.foe_hp == CC_SIGN_NOTES) notices();
	else if (L.s.foe_hp == CC_SIGN_ARENA) { if (L.s.duel == CCDU_STADIUM) duel(); }
	else if (L.s.foe_hp >= CC_SIGN_FILM) {
		if (L.s.foe_hp == CC_SIGN_TRUCK) truck();
		else draw(crew[L.s.foe_hp - CC_SIGN_FILM]);
		if (L.s.foe_hp == CC_SIGN_FILM) film();
		else if (L.s.foe_hp == CC_SIGN_TRUCK) say("The film truck", SAY_TRUCK_1);
		else { (void) loti_met(CCM_CAMERAMAN); say("Lens Larsen", SAY_CAMERA_1 + (int) (L.s.steps / 5 & 1)); }
	}
	else if (L.s.foe_hp == CC_SIGN_DUEL || L.s.foe_hp == CC_SIGN_DUEL2) gentleman(L.s.foe_hp - CC_SIGN_DUEL);
	else if (L.p.poi == CC_LOCKED) lock();
	loti_scene(CCS_WALK);
	return 0;
}
