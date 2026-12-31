/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotimilk - Galtzagorriak: places with a counter and a menu (scene of loti.h).
 * A milk bar, on the corner of Solidarnosci and Jana Pawla II: a plain dinner,
 * cheap and at any hour, or five in jars (cc_dine).  Vegan ramen, two crossings
 * north of it (cc_ramen).  The Tipsy Cherry in Nowy Swiat, liqueur by the glass
 * (cc_cherry).  And two kiosks in Wolnosc, with nothing but a window: a kebab and
 * spring rolls, both very hot (cc_hot).  Loti walks up to the counter, and has a word for each the first time.
 */
#include <stdio.h>
#include <string.h>
#include "loti.h"
#include "says.h"
#include "view.h"

/* In this View the codes from V_ZOGG on, which are somebody or something to walk
 * into for the phone's finger too, are the tiles of the bar's own[]. */
enum { MENU = V_ZOGG, COUNTER, HOST, POTS, TABLE, GUEST, GUEST2, OWN_END };
#define F		V_FLOOR
static Street room = {
	{ MENU, V_BRICK, COUNTER, HOST, POTS, COUNTER, V_BRICK, V_BRICK },
	{ F, F, F, F, F, F, F, F },
	{ GUEST, TABLE, F, F, F, F, TABLE, GUEST2 } };	/* the way out is below */

enum { MEAL, JARS, TODAY, LEAVE, ITEMS };	/* the menu of the milk bar has all four */
typedef struct {
	unsigned short who;		/* CCM_ */
	unsigned char poi, knows, dishes;	/* knows: the bit in L.s.spoon */
	const char *title, *host, *guest[2], *item[ITEMS];
	unsigned short own[OWN_END - MENU];
	unsigned short first, menu, dish, guests;	/* SAY_; dish: the first of some, guests: two each */
} Bar;
static const Bar bars[] = {
	{ CCM_LADLE, CC_DINNERS, 1, SAY_MILK_DISH_5 - SAY_MILK_DISH_1 + 1,
	  "Milk bar, any hour", "The lady with the ladle", { "A guest", "A student" },
	  { "Dinner, 2 gold coins", "5 dinners to go, 10 coins", "What is there today?", "Nothing, thank you" },
	  { V_MENU, V_COUNTER, V_LADLE, V_POTS, V_TABLE, V_FOLK + 3, V_FOLK + 16 },
	  SAY_MILK_FIRST, SAY_MILK_MENU, SAY_MILK_DISH_1, SAY_MILK_GUEST_1 },
	{ CCM_COOK, CC_RAMEN, 2, SAY_RAMEN_DISH_5 - SAY_RAMEN_DISH_1 + 1,
	  "Vegan ramen, Nowolipki", "Kombu, the cook", { "A guest", "Somebody with a helmet" },
	  { "A bowl, 3 gold coins", 0, "What is in it today?", "Nothing, thank you" },
	  { V_MENU, V_BOWLS, V_COOK, V_POTS, V_TABLE, V_FOLK + 8, V_FOLK + 11 },
	  SAY_RAMEN_FIRST, SAY_RAMEN_MENU, SAY_RAMEN_DISH_1, SAY_RAMEN_GUEST_1 },
	{ CCM_HOST, CC_CHERRY, 4, SAY_CHERRY_DISH_4 - SAY_CHERRY_DISH_1 + 1,
	  "The Tipsy Cherry", "Miss Morello", { "A guest", "A reader" },
	  { "A glass, 1 gold coin", 0, "What is in it?", "Nothing, thank you" },
	  { V_MENU, V_JARS, V_HOST, V_JARS, V_TABLE, V_FOLK + 5, V_FOLK + 18 },
	  SAY_CHERRY_FIRST, SAY_CHERRY_MENU, SAY_CHERRY_DISH_1, SAY_CHERRY_GUEST_1 },
	/* of the kiosks only the window is ever seen */
	{ CCM_GRILL, CC_KEBAB, 0, 2, 0, "Blaze, kebab", { 0, 0 },
	  { "A kebab, 1 gold coin", 0, "What is in it?", "Nothing, thank you" }, { 0 }, 0, 0, SAY_KEBAB_1, 0 },
	{ CCM_WOK, CC_ROLLS, 0, 2, 0, "Ember, spring rolls", { 0, 0 },
	  { "Spring rolls, 1 gold coin", 0, "What is in it?", "Nothing, thank you" }, { 0 }, 0, 0, SAY_ROLLS_1, 0 } };
static const Bar *b = bars;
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
	gui_title(b->title);
	for (y = 0; y < VIEW_H; y++) for (x = 0; x < VIEW_W; x++) {
		t = room[y][x];
		loti_tile(t >= MENU && t < OWN_END ? b->own[t - MENU] : t, 16 * x, 7 + 16 * y);
	}
	if (hy < 2 * VIEW_H - 2 || hx < 6 || hx > 8)	/* the way out, as in the street */
		for (y = 0; y < 5; y++) gui_hline(64 - y, 64 + y, 54 - y, 1);
	loti_sprite(step, 8 * hx, 7 + 8 * hy, 1, left);
	loti_status();
	gui_flush();
}

/* He has asked for it. */
static void order(int act)
{
	static const unsigned short cherry[] = { SAY_CHERRY_NONE, SAY_CHERRY_EATS, SAY_CHERRY_MORE, SAY_DRINK_NAP };
	int r;

	if (b->poi >= CC_KEBAB) {
		r = cc_hot(&L.s, b->poi == CC_ROLLS);
		say(r ? b->item[act] : b->host, r == 0 ? SAY_HOT_POOR : r == 1 ? SAY_HOT_QUICK : SAY_HOT_SLOW);
	} else if (b->poi == CC_CHERRY) {
		r = L.s.coins;
		loti_drunk(r ? b->item[act] : b->host, cc_cherry(&L.s), cherry);
	} else if (b->poi == CC_RAMEN) {
		r = cc_ramen(&L.s);
		say(r == CCY_SOLD ? b->item[act] : b->host, r == CCY_POOR ? SAY_RAMEN_POOR :
		    r == CCY_NEEDLESS ? SAY_RAMEN_FULL : SAY_RAMEN_EATS);
	} else {
		r = cc_dine(&L.s, act == JARS);
		say(r == CCY_SOLD ? b->item[act] : b->host, r == CCY_POOR ? SAY_MILK_POOR : r == CCY_FULL ? SAY_MILK_STILL :
		    r == CCY_NEEDLESS ? SAY_MILK_FULL : act == JARS ? SAY_MILK_JARS : SAY_MILK_EATS);
	}
}

static void counter(void)
{
	unsigned char act[ITEMS];
	int sel = 0, i, k, items = 0;

	(void) loti_met(b->who);
	if (b->poi == CC_RAMEN && CC_ALFRED(&L.s) == CCA_READ) {	/* the first notice of all */
		cc_alfred(&L.s, CCA_FOUND);
		say("The pot", SAY_ALFRED_POT);
		inside();
		say(loti_name(), SAY_ALFRED_CALL);
		inside();
		say(b->host, SAY_ALFRED_STAYS);
	}
	for (i = 0; i < ITEMS; i++) if (b->item[i]) act[items++] = (unsigned char) i;
	for (;;) {
		gui_clear();
		gui_title(b->host);
		for (i = 0; i < items; i++) {
			if (i == sel) gui_fill(0, 10 + 9 * i, GUI_W - 1, 17 + 9 * i, 1);
			gui_text(4, 11 + 9 * i, b->item[act[i]], i == sel);
		}
		loti_status();
		gui_flush();
		LOTI_TOUCH_LIST(10, 9, items, GUI_W, &sel, 0, items, 1, 0);
		k = loti_key(KEY_OK | KEY_BACK, KEY_UP | KEY_DOWN);
		if (k == KEY_UP) sel = (sel + items - 1) % items;
		if (k == KEY_DOWN) sel = (sel + 1) % items;
		if (k == KEY_BACK || (k == KEY_OK && act[sel] == LEAVE)) return;
		if (k != KEY_OK) continue;
		if (act[sel] == TODAY) say("Today", b->dish + (int) (L.s.steps / 5 % b->dishes));
		else order(act[sel]);
	}
}

/* He walks into something at x, y: beside the counter it comes first. */
static void meets(int x, int y)
{
	static unsigned char told[2];
	int l = room[(y + 1) / 2][x / 2], r = room[(y + 1) / 2][(x + 1) / 2], who;

	if ((l >= COUNTER && l <= POTS) || (r >= COUNTER && r <= POTS)) counter();
	else if (l == MENU || r == MENU) say("The menu", b->menu);
	else if (y > 1) {				/* a guest, or the table */
		who = x >= VIEW_W;
		say(b->guest[who], b->guests + 2 * who + (told[who]++ & 1));
	}
	touch();
}

int main(void)
{
	int k, dir, x, y;

	loti_start(LF_ART);
	if (L.p.poi < CC_DINNERS || L.p.poi > CC_KEBAB) loti_scene(CCS_WALK);
	b = &bars[L.p.poi - CC_DINNERS];
	if (L.p.poi == CC_KEBAB) {	/* lotiui.c says at which window he stands */
		if (L.s.foe_hp == 1) b++;
		counter();
		loti_scene(CCS_WALK);
	}
	inside();
	if (!(L.s.spoon & b->knows)) {
		L.s.spoon |= b->knows;
		say(loti_name(), b->first);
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
