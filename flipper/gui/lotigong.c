/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotigong - Galtzagorriak: the Palace of Culture (scene of loti.h).  A lift goes
 * to thirty floors; on the last one King Gong keeps small planes off Jagna, and
 * Loti can be his paws for a while (src/lib/galtzcity/gongcore.h).
 */
#include <sys/types.h>
#include <sys/times.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "loti.h"
#include "gongcore.h"
#include "says.h"

#define TOP		30		/* the last floor */
#define GROUND		59		/* the row the palace stands on */
enum { P_GONG, P_JAGNA, PICS };

static unsigned char pic[PICS][64];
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
	loti_figure(pic[P_JAGNA], 56, 47);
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

/*---- the last floor ------------------------------------------------------*/

static void terrace(void)
{
	enum { ITEMS = 4 };
	static const char *const item[ITEMS] = { "King Gong", "Jagna", "Catch planes", "To the lift" };
	int sel = 0, i, k, met = 0, asked = 0, won;

	for (;;) {
		gui_clear();
		gui_title("The last floor");
		for (i = 0; i < ITEMS; i++) {
			if (i == sel) gui_fill(0, 12 + 9 * i, 60, 20 + 9 * i, 1);
			gui_text(4, 14 + 9 * i, item[i], i == sel);
		}
		loti_sprite(SPRITE_GONG, 68, 14, 2, 1);
		loti_figure(pic[P_JAGNA], 106, 30);
		gui_fill(64, 46, GUI_W - 1, 48, 1);
		for (i = 66; i < GUI_W; i += 6) gui_vline(i, 49, 54, 1);
		loti_status();
		gui_flush();
		LOTI_TOUCH_LIST(12, 9, ITEMS, 64, &sel, 0, ITEMS, 1, 0);
		k = loti_key(KEY_OK | KEY_BACK, KEY_UP | KEY_DOWN);
		if (k == KEY_UP) sel = (sel + ITEMS - 1) % ITEMS;
		if (k == KEY_DOWN) sel = (sel + 1) % ITEMS;
		if (k == KEY_BACK || (k == KEY_OK && sel == ITEMS - 1)) return;
		if (k != KEY_OK) continue;
		if (sel == 0) { say("King Gong", met ? SAY_GONG_AGAIN : SAY_GONG); met = 1; }
		if (sel == 1) { say("Jagna", SAY_JAGNA_1 + asked); asked = (asked + 1) % 4; }
		if (sel != 2) continue;
		say("The planes", SAY_GONG_RULES);
		if ((won = planes()) < 0) continue;
		if (!won) { say("The planes", SAY_GONG_LOST); continue; }
		if (cc_owns(&L.s, CC_STRENGTH)) { say("King Gong", SAY_GONG_WON); continue; }
		cc_give(&L.s, CC_STRENGTH);
		say("King Gong", SAY_GONG_WIN);
		say("Super Strength", SAY_STRENGTH_HOLD);
	}
}

/*---- the lift ------------------------------------------------------------*/

static const char *what(int floor)
{
	return floor == 0 ? "Hall" : floor == 2 ? "Swimming pool" : floor == 5 ? "Five doors" :
		floor == 11 ? "Guided tour" : floor == 23 ? "Room 23" : floor == TOP ? "Last floor" : "Offices";
}

static void draw(int floor)
{
	char t[24];
	int i, y;

	gui_clear();
	gui_title("Palac Kultury i Nauki");
	/* the tower: 30 floors, 1 pixel and a bit each, and the lift in it */
	gui_vline(24, 9, 16, 1);
	gui_frame(20, 16, 28, 22);
	gui_frame(15, 22, 33, GROUND);
	gui_frame(4, 46, 15, GROUND); gui_frame(33, 46, 44, GROUND);
	for (y = 26; y < GROUND - 2; y += 4) for (i = 17; i < 32; i += 3) if (i != 23) gui_pixel(i, y, 1);
	y = GROUND - 5 - floor * 32 / TOP;
	gui_fill(22, y, 26, y + 4, 1);
	sprintf(t, "%d", floor);
	gui_text(56, 16, "Floor", 0);
	gui_text(82, 16, t, 0);
	gui_text(56, 26, what(floor), 0);
	gui_text(56, 42, floor < TOP ? "^ up  v down" : "v down", 0);
	gui_text(56, 50, floor ? "OK get out" : "OK ask   Back", 0);
	gui_flush();
}

int main(void)
{
	int floor = 0, k;

	loti_start(LF_ART);
	if (L.p.poi != CC_CULTURE) loti_scene(CCS_WALK);
	loti_picture(SPRITE_GONG, pic[P_GONG]);
	loti_picture(SPRITE_JAGNA, pic[P_JAGNA]);
	for (;;) {
		draw(floor);
		k = loti_key(KEY_OK | KEY_BACK, KEY_UP | KEY_DOWN);
		if (k == KEY_BACK) loti_scene(CCS_WALK);
		if (k == KEY_UP && floor < TOP) floor++;
		if (k == KEY_DOWN && floor > 0) floor--;
		if (k != KEY_OK) continue;
		if (floor == TOP) terrace();
		else say(what(floor), floor == 0 ? SAY_FLOOR_HALL : floor == 2 ? SAY_FLOOR_POOL : floor == 5 ? SAY_FLOOR_FIVE :
			 floor == 11 ? SAY_FLOOR_LOST : floor == 23 ? SAY_FLOOR_LAW : SAY_FLOOR_OFFICE);
	}
}
