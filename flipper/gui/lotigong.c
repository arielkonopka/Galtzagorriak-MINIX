/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotigong - Galtzagorriak: the Palace of Culture (scene of loti.h).  Stairs and
 * a lift go to thirty floors (src/lib/galtzcity/palcore.h); on the last one King
 * Gong keeps small planes off Jagna, and Loti can be his paws for a while
 * (gongcore.h).  Other stairs go down, to Bierut's devil, who cannot miss a march.
 */
#include <sys/types.h>
#include <sys/times.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "loti.h"
#include "gongcore.h"
#include "palcore.h"
#include "says.h"

#define GROUND		59		/* the row the palace stands on */

static unsigned char jagna[64];
static View view;
static Devil devil;
static int deck, hx, hy, left, step;
static char text[LOTI_TEXT];
static Gong g;

static void say(const char *title, int n)
{
	loti_say(n, text);
	loti_popup(title, text);
}

/*---- the planes ----------------------------------------------------------*/

/* One that goes to the right, 9 x 7; the others are its mirror. */
static void plane(int x, int y, int left)
{
	static const unsigned char row[7] = { 0x08, 0x0C, 0x8E, 0xFF, 0x8E, 0x0C, 0x08 };
	int i, j;

	for (j = 0; j < 7; j++) for (i = 0; i < 8; i++)
		if (row[j] >> (7 - i) & 1) gui_pixel(left ? x + 7 - i : x + i, y + j, 1);
}

static void field(void)
{
	char t[24];
	int i, k, x, y, right = g.paw & 1, low = g.paw >> 1;

	gui_clear();
	sprintf(t, "%d/%d", g.caught, GONG_CATCH);
	gui_text(1, 1, t, 0);
	for (i = 0; i < GONG_MISS; i++) {	/* a cross for each that got through */
		gui_frame(108 + 7 * i, 1, 112 + 7 * i, 5);
		if (i < g.missed) gui_fill(108 + 7 * i, 1, 112 + 7 * i, 5, 1);
	}
	/* the spire he sits on, and she beside him */
	gui_fill(62, 0, 65, 14, 1);
	loti_sprite(SPRITE_GONG, 48, 12, 2, right);
	gui_hline(40, 87, 45, 1);
	for (i = 0; i < 5; i++) gui_vline(44 + 10 * i, 46, GUI_H - 1, 1);
	gui_vline(40, 45, GUI_H - 1, 1); gui_vline(87, 45, GUI_H - 1, 1);
	loti_figure(jagna, 56, 47);
	/* the paw that is out */
	x = right ? 80 : 41; y = low ? 36 : 15;
	for (i = 0; i < 10; i++)		/* and the arm it is on */
		gui_vline(right ? 74 + i : 53 - i, low ? 27 + i : 27 - i, low ? 31 + i : 31 - i, 1);
	gui_fill(x, y, x + 6, y + 5, 1);
	gui_pixel(right ? x + 7 : x - 1, y, 1); gui_pixel(right ? x + 7 : x - 1, y + 2, 1); gui_pixel(right ? x + 7 : x - 1, y + 4, 1);
	for (i = 0; i < GONG_LANES; i++) for (k = 0; k < GONG_STEPS; k++) {
		x = i & 1 ? 120 - 8 * k : 8 * k;
		y = (i >> 1 ? 24 : 7) + (i >> 1 ? 3 * k : 2 * k);
		if (g.lane[i] >> k & 1) plane(x, y, i & 1);
		else gui_pixel(x + 4, y + 3, 1);	/* where they will be */
	}
	gui_flush();
}

static long now(void)
{
	struct tms t;

	return (long) times(&t);
}

/* 1: he has won; 0: three got through; -1: Back. */
static int planes(void)
{
	long next;
	int k, ms, got;

	L.s.seed += (uint32_t) now();
	LOTI_TOUCH(TOUCH_NOTHING);
	gong_new(&g, (uint32_t) cc_roll(&L.s, 30000) * 65537);
	L.in.rep = 0;
	field();
	next = now() + 1L * CLK_TCK;
	for (;;) {
		ms = (int) ((next - now()) * 1000 / CLK_TCK);
		k = loti_wait(ms > 0 ? ms : 1);
		if (k == KEY_BACK) { got = GONG_ON; break; }
		k = k == KEY_UP ? CC_N : k == KEY_RIGHT ? CC_E : k == KEY_DOWN ? CC_S : k == KEY_LEFT ? CC_W : -1;
		if (k >= 0) { gong_paw(&g, k); field(); }
		if (now() < next) continue;
		got = gong_tick(&g);
		next += (long) gong_ms(&g) * CLK_TCK / 1000;
		if (now() - next > CLK_TCK / 4) next = now();	/* it was held up: do not race */
		field();
		if (got >= GONG_WON) break;
	}
	loti_settle();		/* a Back that is still down is not one for the terrace */
	return got == GONG_WON ? 1 : got == GONG_LOST ? 0 : -1;
}

/*---- the lift ------------------------------------------------------------*/

static const char *what(int floor)
{
	return floor == PAL_HALL ? "Hall" : floor == PAL_POOL ? "Swimming pool" : floor == PAL_FIVE ? "Five doors" :
		floor == PAL_TOUR ? "Guided tour" : floor == PAL_LAW ? "Room 23" : floor == PAL_TOP ? "Last floor" : "Offices";
}

static void draw(int floor)
{
	char t[24];
	int i, y;

	gui_clear();
	gui_title("Palace of Culture");
	/* the tower: 30 floors, 1 pixel and a bit each, and the lift in it */
	gui_vline(24, 9, 16, 1);
	gui_frame(20, 16, 28, 22);
	gui_frame(15, 22, 33, GROUND);
	gui_frame(4, 46, 15, GROUND); gui_frame(33, 46, 44, GROUND);
	for (y = 26; y < GROUND - 2; y += 4) for (i = 17; i < 32; i += 3) if (i != 23) gui_pixel(i, y, 1);
	y = GROUND - 5 - floor * 32 / PAL_TOP;
	gui_fill(22, y, 26, y + 4, 1);
	sprintf(t, "%d", floor);
	gui_text(56, 16, "Floor", 0);
	gui_text(82, 16, t, 0);
	gui_text(56, 26, what(floor), 0);
	gui_text(56, 42, floor < PAL_TOP ? "^ up  v down" : "v down", 0);
	gui_text(56, 50, "OK get out", 0);
	gui_flush();
}

/* Where he gets out. */
static int lift(int floor)
{
	int k;

	LOTI_TOUCH(TOUCH_OK);			/* until he gets out: a stick that leans goes on */
	for (;;) {
		draw(floor);
		k = loti_key(KEY_OK | KEY_BACK, KEY_UP | KEY_DOWN);
		if (k == KEY_UP && floor < PAL_TOP) floor++;
		if (k == KEY_DOWN && floor > 0) floor--;
		if (k == KEY_OK || k == KEY_BACK) break;
	}
	LOTI_TOUCH(TOUCH_NOTHING);
	return floor;
}

/*---- on foot -------------------------------------------------------------*/

static void walk(void)
{
	char t[24];
	int x, y;

	gui_clear();
	if (deck > 0) sprintf(t, "Floor %d", deck);
	else strcpy(t, deck ? "The cellar" : "Palace of Culture");
	gui_title(t);
	for (y = 0; y < VIEW_H; y++) for (x = 0; x < VIEW_W; x++)
		loti_tile(view[y][x] == V_WAITS ? V_FLOOR : view[y][x], 16 * x, 7 + 16 * y);
	if (deck == PAL_TOP) {
		loti_sprite(SPRITE_GONG, 80, 7, 2, 1);
		loti_figure(jagna, 112, 23);
	}
	if (deck == PAL_CELLAR && !(L.s.alone & CCA_MARCH)) loti_sprite(SPRITE_DEVIL, 8 * devil.x, 7 + 8 * devil.y, 1, hx < devil.x);
	loti_sprite(step, 8 * hx, 7 + 8 * hy, 1, left);
	loti_status();
	gui_flush();
}

static void tell(const char *title, int n) { walk(); say(title, n); }

static void go(int floor, int did)
{
	deck = floor;
	pal_view(deck, view);
	pal_enter(did, &hx, &hy);
}

static int asks(int n)
{
	walk();
	loti_say(n, text);
	return loti_ask(text) == 1;
}

static void gong(void)
{
	static int met;
	int won, n;

	(void) loti_met(CCM_GONG);
	if (!met) { met = 1; tell("King Gong", SAY_GONG); }
	if (!asks(SAY_GONG_ASKS)) return;
	tell("The planes", SAY_GONG_RULES);
	if ((won = planes()) < 0) return;
	if (!won) { say("The planes", SAY_GONG_LOST); return; }
	if (cc_owns(&L.s, CC_STRENGTH)) { say("King Gong", SAY_GONG_WON); return; }
	cc_give(&L.s, CC_STRENGTH);
	say("King Gong", SAY_GONG_WIN);
	for (n = 0; n < CC_USED && L.s.worn[n] != CC_STRENGTH; n++) ;
	if (n < CC_USED) say("Super Strength", SAY_STRENGTH_HOLD);
	else loti_popup("A gift", "Super Strength|OK in the street, then|Knowledge.");	/* five are in use */
}

static void downstairs(void)
{
	if (L.s.alone & CCA_MARCH) {
		go(PAL_CELLAR, PA_DOWN);
		tell((char *) 0, SAY_DEVIL_GONE);
		return;
	}
	if (!asks(SAY_CELLAR_ASKS)) return;
	go(PAL_CELLAR, PA_DOWN);
	pal_devil(&devil);
	tell(loti_met(CCM_DEVIL), SAY_DEVIL);
	if (!asks(SAY_DEVIL_ASKS)) return;
	L.s.alone |= CCA_MARCH;
	tell(loti_met(CCM_DEVIL), SAY_DEVIL_GOES);
	say((char *) 0, SAY_DEVIL_SUN);
}

static void caught(void)
{
	L.s.hp = (uint8_t) ((L.s.hp + 1) / 2);
	L.s.coins = (uint8_t) (L.s.coins > 5 ? L.s.coins - 5 : 0);
	tell((char *) 0, SAY_DEVIL_HAS);
	go(PAL_HALL, PA_LIFT);
}

/* The three wheels of the inner door: the number he leaves there, -1: Back. */
static int wheels(void)
{
	static int wheel[3];		/* as he left them */
	char t[2] = "0";
	int i, k, at = 0;

	for (;;) {
		gui_clear();
		gui_title("PRIVATE");
		for (i = 0; i < 3; i++) {
			t[0] = (char) ('0' + wheel[i]);
			gui_frame(31 + 24 * i, 17, 48 + 24 * i, 43);
			gui_text_big(34 + 24 * i, 21, t, 3);
			if (i == at) { gui_text(38 + 24 * i, 10, "^", 0); gui_text(38 + 24 * i, 46, "v", 0); }
		}
		gui_text(1, 58, "< > wheel   OK open   Back", 0);
		gui_flush();
		k = loti_key(KEY_OK | KEY_BACK, KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT);
		if (k == KEY_BACK) return -1;
		if (k == KEY_OK) return 100 * wheel[0] + 10 * wheel[1] + wheel[2];
		if (k == KEY_LEFT) at = (at + 2) % 3;
		if (k == KEY_RIGHT) at = (at + 1) % 3;
		if (k == KEY_UP) wheel[at] = (wheel[at] + 1) % 10;
		if (k == KEY_DOWN) wheel[at] = (wheel[at] + 9) % 10;
	}
}

/* Coins, and behind them what the devil kept for himself: a door with wheels, and
 * then a game of cards with the number of the wheels. */
static void safe(void)
{
	int n, code;

	if (!(L.s.tour & CCU_SAFE)) {
		L.s.tour |= CCU_SAFE;
		L.s.coins = (uint8_t) (L.s.coins > 250 ? 255 : L.s.coins + 5);
		tell((char *) 0, SAY_SAFE);
		return;
	}
	if (L.s.haunt & CCG_PISTOL) { tell((char *) 0, SAY_SAFE_EMPTY); return; }
	code = (int) CC_CODE(&L.s);
	if (!loti_dealt(code)) {
		tell((char *) 0, SAY_SAFE_INNER);
		if ((n = wheels()) < 0) return;
		if (n != code) { tell((char *) 0, SAY_SAFE_WRONG); return; }
	} else tell((char *) 0, SAY_CARDS_WAIT);
	if (!loti_cards(code)) { tell((char *) 0, SAY_CARDS_LEFT); return; }
	L.s.haunt |= CCG_PISTOL;
	tell((char *) 0, SAY_CARDS_WON);
	tell((char *) 0, SAY_SAFE_GUN);
}

int main(void)
{
	int k, dir, asked = 0, desk = 0;
	long took = -1;			/* when the Up that took a stair went down: held, it takes no other */

	loti_start(LF_ART);
	if (L.p.poi != CC_CULTURE) loti_scene(CCS_WALK);
	loti_picture(SPRITE_JAGNA, jagna);
	go(PAL_HALL, PA_OUT);
	for (;;) {
		walk();
		k = loti_key(KEY_BACK, KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT);
		if (k == KEY_BACK) break;
		dir = k == KEY_UP ? CC_N : k == KEY_RIGHT ? CC_E :
		      k == KEY_DOWN ? CC_S : k == KEY_LEFT ? CC_W : -1;
		if (dir < 0) continue;
		if (dir == CC_W) left = 1;
		if (dir == CC_E) left = 0;
		step ^= 1;
		k = pal_step(deck, view, &hx, &hy, dir);
		if (k == PA_OUT) break;
		if (k == PA_UP || k == PA_DOWN) {	/* always with Up */
			if (L.in.t[0] == took) continue;	/* KEY_UP is bit 0 */
			took = L.in.t[0];
			if (k == PA_DOWN && deck == PAL_HALL) downstairs();
			else go(deck + (k == PA_UP ? 1 : -1), k);
			continue;
		} else if (k == PA_LIFT) { go(lift(deck), PA_LIFT); continue; }
		else if (k == PA_DESK) {
			tell("Hall", L.s.alone & CCA_MARCH ? SAY_DESK_GONE : desk & 1 ? SAY_DESK_HINT : SAY_FLOOR_HALL);
			desk++;
		}
		else if (k == PA_POOL) tell(what(deck), SAY_FLOOR_POOL);
		else if (k == PA_ROOM) tell(what(deck), deck == PAL_FIVE ? SAY_FLOOR_FIVE : deck == PAL_TOUR ? SAY_FLOOR_LOST :
					    deck == PAL_LAW ? SAY_FLOOR_LAW : SAY_FLOOR_OFFICE);
		else if (k == PA_GONG) gong();
		else if (k == PA_JAGNA) { (void) loti_met(CCM_JAGNA); tell("Jagna", SAY_JAGNA_1 + asked); asked = (asked + 1) % 4; }
		else if (k == PA_SAFE) safe();
		if (deck == PAL_CELLAR && !(L.s.alone & CCA_MARCH) && pal_comes(&devil, hx, hy)) caught();
	}
	loti_scene(CCS_WALK);
	return 0;
}
