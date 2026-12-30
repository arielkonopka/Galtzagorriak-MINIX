/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotimilk - Galtzagorriak: a milk bar, on the corner of Solidarnosci and Jana
 * Pawla II (scene of loti.h).  A canteen with a plain dinner, cheap and at any
 * hour, which makes Loti very glad the first time.  He walks up to the counter;
 * the lady with the ladle sells one dinner, or five in jars (cc_dine).
 */
#include <stdio.h>
#include <string.h>
#include "loti.h"
#include "says.h"
#include "view.h"

/* In this View the codes from V_ZOGG on, which are somebody or something to walk
 * into for the phone's finger too, are the tiles of own[]. */
enum { MENU = V_ZOGG, COUNTER, LADLE, POTS, TABLE, GUEST, GUEST2, OWN_END };
static const unsigned short own[OWN_END - MENU] = { V_MENU, V_COUNTER, V_LADLE, V_POTS, V_TABLE, V_FOLK + 3, V_FOLK + 16 };
#define F		V_FLOOR
static Street room = {
	{ MENU, V_BRICK, COUNTER, LADLE, POTS, COUNTER, V_BRICK, V_BRICK },
	{ F, F, F, F, F, F, F, F },
	{ GUEST, TABLE, F, F, F, F, TABLE, GUEST2 } };	/* the way out is below */
static int hx = 7, hy = 2 * VIEW_H - 2, left, step;

static void say(const char *title, int n)
{
	char text[LOTI_TEXT];

	loti_say(n, text);
	loti_popup(title, text);
}

/* A finger on the floor walks there, as in the street. */
static void touch(void)
{
#ifdef LOTI_TOUCH_STREET
	static CcPlace bar;
	static int none;
	int d;

	bar = L.p;
	for (d = 0; d <= CC_V; d++) bar.out[d] = d == CC_S ? 0 : CC_NONE;
	LOTI_TOUCH_STREET(&bar, room, &hx, &hy, &none, &none, &none, 0);
#endif
}

static void inside(void)
{
	int x, y, t;

	gui_clear();
	gui_title("Milk bar, any hour");
	for (y = 0; y < VIEW_H; y++) for (x = 0; x < VIEW_W; x++) {
		t = room[y][x];
		loti_tile(t >= MENU && t < OWN_END ? own[t - MENU] : t, 16 * x, 7 + 16 * y);
	}
	if (hy < 2 * VIEW_H - 2 || hx < 6 || hx > 8)	/* the way out, as in the street */
		for (y = 0; y < 5; y++) gui_hline(64 - y, 64 + y, 54 - y, 1);
	loti_sprite(step, 8 * hx, 7 + 8 * hy, 1, left);
	loti_status();
	gui_flush();
}

static void counter(void)
{
	enum { ITEMS = 4, DISHES = SAY_MILK_DISH_5 - SAY_MILK_DISH_1 + 1 };
	static const char *const item[ITEMS] = { "Dinner, 2 gold coins", "5 dinners to go, 10 coins",
		"What is there today?", "Nothing, thank you" };
	static const char who[] = "The lady with the ladle";
	int sel = 0, i, k, r;

	(void) loti_met(CCM_LADLE);
	for (;;) {
		gui_clear();
		gui_title(who);
		for (i = 0; i < ITEMS; i++) {
			if (i == sel) gui_fill(0, 10 + 9 * i, GUI_W - 1, 17 + 9 * i, 1);
			gui_text(4, 11 + 9 * i, item[i], i == sel);
		}
		loti_status();
		gui_flush();
		LOTI_TOUCH_LIST(10, 9, ITEMS, GUI_W, &sel, 0, ITEMS, 1, 0);
		k = loti_key(KEY_OK | KEY_BACK, KEY_UP | KEY_DOWN);
		if (k == KEY_UP) sel = (sel + ITEMS - 1) % ITEMS;
		if (k == KEY_DOWN) sel = (sel + 1) % ITEMS;
		if (k == KEY_BACK || (k == KEY_OK && sel == ITEMS - 1)) return;
		if (k != KEY_OK) continue;
		if (sel == 2) { say("Today", SAY_MILK_DISH_1 + (int) (L.s.steps / 5 % DISHES)); continue; }
		r = cc_dine(&L.s, sel);
		say(r == CCY_SOLD ? item[sel] : who, r == CCY_POOR ? SAY_MILK_POOR : r == CCY_FULL ? SAY_MILK_STILL :
		    r == CCY_NEEDLESS ? SAY_MILK_FULL : sel ? SAY_MILK_JARS : SAY_MILK_EATS);
	}
}

/* He walks into something at x, y: beside the counter it comes first. */
static void meets(int x, int y)
{
	static unsigned char told[2];
	int a = room[(y + 1) / 2][x / 2], b = room[(y + 1) / 2][(x + 1) / 2], who;

	if ((a >= COUNTER && a <= POTS) || (b >= COUNTER && b <= POTS)) counter();
	else if (a == MENU || b == MENU) say("The menu", SAY_MILK_MENU);
	else if (y > 1) {				/* a guest, or the table */
		who = x >= VIEW_W;
		say(who ? "A student" : "A guest", SAY_MILK_GUEST_1 + 2 * who + (told[who]++ & 1));
	}
	touch();
}

int main(void)
{
	int k, dir, x, y;

	loti_start(LF_ART);
	if (L.p.poi != CC_DINNERS) loti_scene(CCS_WALK);
	inside();
	if (!L.s.spoon) {
		L.s.spoon = 1;
		say("Loti", SAY_MILK_FIRST);
	}
	touch();
	for (;;) {
		inside();
		k = loti_key(KEY_BACK, KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT);
		if (k == KEY_BACK) break;
		dir = k == KEY_UP ? CC_N : k == KEY_RIGHT ? CC_E :
		      k == KEY_DOWN ? CC_S : k == KEY_LEFT ? CC_W : -1;
		if (dir < 0) continue;
		if (dir == CC_W) left = 1;
		if (dir == CC_E) left = 0;
		step ^= 1;
		x = hx + (dir == CC_E) - (dir == CC_W);
		y = hy + (dir == CC_S) - (dir == CC_N);
		if (y > 2 * VIEW_H - 2) break;
		if (view_open(room, x, y)) { hx = x; hy = y; }
		else if (x >= 0 && x <= 2 * VIEW_W - 2 && y >= 0) meets(x, y);
	}
	loti_scene(CCS_WALK);
	return 0;
}
