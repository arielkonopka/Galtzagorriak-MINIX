/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotipub - Galtzagorriak: the bars, the restaurants and Hala Koszyki (scene of
 * loti.h).  Which one it is, its building in the street says (view_mark).  Each
 * has one room, somebody behind the counter and guests; all sell beer and nuts,
 * the Robot Bar bearing fluid to go, too.  In the No Button sits Edurne.  In a
 * restaurant one gets a dinner.
 */
#include <string.h>
#include "loti.h"
#include "says.h"
#include "view.h"

/* In the room the codes from V_ZOGG on, which are somebody or something to walk
 * into for the phone's finger too, are the letters of look(). */
static const char letters[] = "KNEabSCTxtPpLFdD";
static const char *const rooms[PUBS] = {	/* the row at the wall, the one below the way */
	"SCKTCxBB" "at   btt",		/* Magnetic: all of it to one side */
	"BpCKTpSB" "t a  b t",		/* Romantic: two tables, far apart */
	"BLCKTCSB" "abt  t t",		/* Bilbao Atletic */
	"SCKTBPEB" "at    tb",		/* No Button */
	"BSCKTCBB" "dDa  bt ",		/* The Corpse Bar */
	"xxCKTCSB" "a t  b x",		/* Robot Bar */
	"BBSCKTBB" "tb    at",		/* Lowest Bar */
	"SBBCKTBB" "a t  t b",		/* Bar Too High */
	"SKTtaCNF" "tbt  ttt",		/* Hala Koszyki: tables, and one way between them */
	"SpCKFpBB" "at    tb",		/* Intergalactic Parlor */
	"BpFKCBSp" "ta    bt",		/* Transsolar Experience */
	"xSCKFBxB" "at   btt",		/* The Dry Dock */
	"BSFKTBBx" "ta   t b",		/* The Seasick Captain */
	"BBCKFSBB" "att  ttb",		/* Port of No Call */
	"SBFKCBpB" "t a  bt ",		/* The Polite Shark */
};
static const unsigned short keeper[PUBS] = { V_FOLK + 6, V_FOLK + 9, V_FOLK + 12, V_FOLK + 2, V_GHOST,
	V_ROBOT, V_FOLK + 14, V_FOLK + 17, V_FOLK + 4, V_ALIEN, V_FOLK + 1, V_FOLK + 10, V_ADMIRAL, V_FOLK + 7, V_SHARK };

static Street room;
static int pub, sign, hx = 7, hy = 2 * VIEW_H - 2, left, step;
static char text[LOTI_TEXT];

static void tell(const char *title, int n)
{
	loti_say(n, text);
	loti_popup(title, text);
}

/* What is in a cell, as a letter; 0: he can walk there, or a wall. */
static int letter(int x, int y)
{
	int t = x >= 0 && x < VIEW_W && y >= 0 && y < VIEW_H ? room[y][x] : V_BRICK;

	return t >= V_ZOGG && t < V_ZOGG + (int) sizeof letters - 1 ? letters[t - V_ZOGG] : 0;
}

static int look(int x, int y)
{
	static const unsigned short plain[] = { V_COUNTER, V_TAPS, V_CRATES, V_TABLE, V_PIANO, V_PALM,
		V_CRATES, V_FOODS, V_BED, V_BED2 };
	int c = letter(x, y);

	switch (c) {
	case 0: return room[y][x];
	case 'K': return keeper[pub];
	case 'N': return V_FOLK + 15;
	case 'E': return V_EDURNE;
	case 'a': return V_FOLK + pub * 7 % 20;
	case 'b': return V_FOLK + (pub * 7 + 11) % 20;
	case 'S': return sign;
	}
	return plain[strchr(letters, c) - letters - 6];
}

static void enter(void)
{
	const char *p;
	int i;

	for (i = 0; i < 2 * VIEW_W; i++) {
		p = strchr(letters, rooms[pub][i]);
		room[i / VIEW_W * 2][i % VIEW_W] = (unsigned char) (p ? V_ZOGG + (p - letters) :
			rooms[pub][i] == 'B' ? V_BRICK : V_FLOOR);
	}
	for (i = 0; i < VIEW_W; i++) room[1][i] = V_FLOOR;
#ifdef LOTI_TOUCH_STREET
	{
		static CcPlace in;
		static int none;

		in = L.p;
		in.poi = 0;
		for (i = 0; i <= CC_V; i++) in.out[i] = i == CC_S ? 0 : CC_NONE;
		LOTI_TOUCH_STREET(&in, room, &hx, &hy, &none, &none, &none, 0);
	}
#endif
}

static void inside(void)
{
	int x, y;

	gui_clear();
	loti_say(SAY_MARK_1 + MARK_PUB - 1 + pub, text);
	gui_title(text);
	for (y = 0; y < VIEW_H; y++) for (x = 0; x < VIEW_W; x++)
		loti_tile(look(x, y), 16 * x, 7 + 16 * y);
	if (hy < 2 * VIEW_H - 2 || hx < 6 || hx > 8)	/* the way out, as in the street */
		for (y = 0; y < 5; y++) gui_hline(64 - y, 64 + y, 54 - y, 1);
	loti_sprite(step, 8 * hx, 7 + 8 * hy, 1, left);
	loti_status();
	gui_flush();
}

/* A dinner of the restaurant, or the word why not. */
static void dine(const char *who)
{
	int dear = pub <= PUB_SOLAR, first = pub == PUB_PARLOR ? CCU_PARLOR : CCU_SOLAR;
	int had = L.s.pubs & first, r = dear ? cc_feast(&L.s, first) : cc_course(&L.s);

	if (r == CCY_POOR) tell(who, dear ? SAY_FEAST_POOR : SAY_COURSE_POOR);
	else if (r != CCY_SOLD) tell(who, SAY_NOT_HUNGRY);
	else {
		tell("Dinner", SAY_COURSE_1 + 2 * (pub - PUB_PARLOR) + (int) (L.s.steps / 5 & 1));
		if (dear && !had) { inside(); tell("Dinner", SAY_FEAST_1 + pub - PUB_PARLOR); }
	}
}

enum { DINNER, FEAST, BEER, NUTS, FLUID, WATER, LEAVE };

static void counter(void)
{
	static const char *const item[] = { "Dinner, 10 gold coins", "Dinner, 50 gold coins", "Beer, 2 gold coins",
		"Nuts, 1 gold coin", "Bearing fluid to go, 3 coins", "Water, 4 gold coins", "Nothing, thank you" };
	static const unsigned char bar[] = { BEER, NUTS, LEAVE }, robot[] = { BEER, NUTS, FLUID, LEAVE },
		dear[] = { FEAST, LEAVE }, sea[] = { DINNER, BEER, WATER, LEAVE };
	static const unsigned short beer[] = { SAY_INN_POOR, SAY_BEER, SAY_BEER_MORE, SAY_DRINK_NAP };
	const unsigned char *menu = pub == PUB_ROBOT ? robot : pub < PUB_PARLOR ? bar : pub <= PUB_SOLAR ? dear : sea;
	const char *who = pub == PUB_KOSZYKI ? "The bar" : pub >= PUB_PARLOR ? "The host" : "Behind the bar";
	int items, sel = 0, i, k;

	for (items = 1; menu[items - 1] != LEAVE; items++) ;
	tell(who, SAY_INN_1 + pub);
	for (;;) {
		gui_clear();
		gui_title(who);
		for (i = 0; i < items; i++) {
			if (i == sel) gui_fill(0, 10 + 9 * i, GUI_W - 1, 17 + 9 * i, 1);
			gui_text(4, 11 + 9 * i, item[menu[i]], i == sel);
		}
		loti_status();
		gui_flush();
		LOTI_TOUCH_LIST(10, 9, items, GUI_W, &sel, 0, items, 1, 0);
		k = loti_key(KEY_OK | KEY_BACK, KEY_UP | KEY_DOWN);
		if (k == KEY_UP) sel = (sel + items - 1) % items;
		if (k == KEY_DOWN) sel = (sel + 1) % items;
		if (k == KEY_BACK || (k == KEY_OK && menu[sel] == LEAVE)) return;
		if (k != KEY_OK) continue;
		switch (menu[sel]) {
		case BEER: loti_drunk("Beer", cc_pint(&L.s), beer); break;
		case NUTS:
			k = cc_nuts(&L.s);
			tell("Nuts", k == CCY_POOR ? SAY_INN_POOR : k == CCY_SOLD ? SAY_INN_NUTS : SAY_NOT_HUNGRY);
			break;
		case FLUID:
			k = cc_fluid(&L.s);
			tell("Bearing fluid", k == CCY_POOR ? SAY_INN_POOR : k == CCY_SOLD ? SAY_INN_FLUID : SAY_INN_FLUID_HAS);
			break;
		case WATER:
			k = cc_water(&L.s);
			tell("Water", k == CCY_POOR ? SAY_COURSE_POOR : k == CCY_SOLD ? SAY_WATER : SAY_WATER_FULL);
			break;
		default: dine(who);
		}
	}
}

/* Hala Koszyki: a tiny plate. */
static void plate(void)
{
	loti_say(SAY_INN_PLATE, text);
	if (loti_asks("Tiny Plates", text) != 1) return;
	switch (cc_plate(&L.s)) {
	case CCY_POOR: tell("Tiny Plates", SAY_INN_POOR); break;
	case CCY_SOLD: tell("Tiny Plates", SAY_INN_PLATED); break;
	default: tell("Tiny Plates", SAY_NOT_HUNGRY);
	}
}

/* She is a galtzagorri as he is, from another forge. */
static void edurne(void)
{
	static const char who[] = "Edurne";
	static int said;
	int i;

	(void) loti_met(CCM_EDURNE);
	if (L.s.pubs & CCU_EDURNE) {
		tell(who, SAY_EDURNE_1 + (int) ((L.s.steps / 5 + (unsigned) said++) % (SAY_EDURNE_5 - SAY_EDURNE_1 + 1)));
		return;
	}
	for (i = SAY_EDURNE_MET_1; i <= SAY_EDURNE_MET_4; i++) { inside(); tell(who, i); }
	L.s.pubs |= CCU_EDURNE;
	L.s.mp = L.s.mpmax;		/* somebody from home */
}

/* He walks into something: who can talk comes first. */
static void meets(int x, int y)
{
	static const char first[] = "KNEabCT";
	int a, b, c, i;

	for (i = 0; (c = first[i]) != 0; i++) {
		a = letter(x / 2, (y + 1) / 2) == c || letter((x + 1) / 2, (y + 1) / 2) == c;
		b = letter(x / 2, y / 2) == c || letter((x + 1) / 2, y / 2) == c;
		if (!a && !b) continue;
		if (c == 'N' || (pub == PUB_KOSZYKI && c == 'C')) plate();
		else if (c == 'E') edurne();
		else if (c == 'a' || c == 'b') tell("A guest", SAY_INN_G_1 + 2 * pub + c - 'a');
		else counter();
		enter();
		return;
	}
}

int main(void)
{
	const ViewMark *m;
	int k, dir, x, y;

	loti_start(LF_ART);
	m = view_mark(&L.p, L.s.place, 0);
	if (!m || m->said < MARK_PUB || m->said >= MARK_PUB + PUBS) loti_scene(CCS_WALK);
	pub = m->said - MARK_PUB;
	sign = m->tile + 1;			/* the middle of the building, over the door */
	enter();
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
