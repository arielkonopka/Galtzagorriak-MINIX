/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotipub - Galtzagorriak: the bars, the restaurants and Hala Koszyki (scene of
 * loti.h).  Which one it is, its building in the street says (view_mark).  Each
 * has one room, somebody behind the counter and guests; all sell beer and nuts,
 * the Robot Bar bearing fluid to go, too.  In the No Button sits Edurne.  In a
 * restaurant one gets a dinner.  In Solec there are two bars with dear drinks, a
 * cheap milk bar, and Grasshoper, a shop of 8 x 8 tiles with shelves and pallets.
 * There the till knows of work, the manager gives it: a shift on the forklift
 * (src/lib/galtzcity/forkcore.h).  Of the five other restaurants the Tired Belt is
 * a small game (beltcore.h).  Opposite Hala Koszyki a shop sells what a horse needs, and
 * one horseshoe of the four to a chess knight (lotiroom.c).  The last four move: when Loti leaves, they are gone,
 * and stand in some other street (view_roams).  Those who sell beer know where.
 * The last kiosk is one of them; nobody goes in, he stands at its window, and he
 * asks for a battery only when he has the pistol that wants it.
 */
#include <sys/types.h>
#include <sys/times.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "beltcore.h"
#include "forkcore.h"
#include "loti.h"
#include "says.h"
#include "view.h"

/* In the room the codes from V_ZOGG on, which are somebody or something to walk
 * into for the phone's finger too, are the letters of look(). */
static const char letters[] = "KNEabSCTxtPpLFdDHhGQMR";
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
	"pBSCKTBx" "t a  t b",		/* The Foggy Olive */
	"BSFKFBxB" "tta  tbt",		/* Skimmed */
	"BpSTKCBB" "bt    ta",		/* The Gilded Gill */
	"",				/* Grasshoper: hoper */
	"SxCKFTxB" "tat  tbt",		/* The Endless Toast: one long table */
	"BSCKFBpB" "t a  b t",		/* Under the Cutlet */
	"BBSFKFBB" "at    bt",		/* The Tired Belt */
	"SBFKCBxB" "ta    bt",		/* Pizza Discordia: as far apart as can be */
	"BpBSKBpB" "a      b",		/* Le Petit Pea: a lot of room */
	"HhSCKGhH" "a     b ",		/* The Horse Shop: Loti passes the one who sits on it */
	"GHSCKhGH" "Qa    bQ",		/* Odds and Spells */
	"BSCKTPxB" "at   btt",		/* The Rolling Stone */
	"xLSCKTxB" "tb   a x",		/* The Flying Dutchman */
	"HGhCKhGH" "        ",		/* The Last Kiosk */
};
static const char hoper[VIEW_W * VIEW_W + 1] =	/* Grasshoper */
	"HGhHHhGH" "        " "GhQ HhG " "    b   " " QHG hHQ" "        " "R    MK " "QQ    aH";
static const unsigned short keeper[PUBS] = { V_FOLK + 6, V_FOLK + 9, V_FOLK + 12, V_FOLK + 2, V_GHOST,
	V_ROBOT, V_FOLK + 14, V_FOLK + 17, V_FOLK + 4, V_ALIEN, V_FOLK + 1, V_FOLK + 10, V_ADMIRAL, V_FOLK + 7, V_SHARK,
	V_FOLK + 13, V_FOLK + 11, V_FOLK + 16, V_FOLK + 8,
	V_FOLK + 10, V_FOLK + 5, V_FOLK + 3, V_FOLK + 12, V_FOLK + 18, V_FOLK + 9, V_FOLK + 14, V_FOLK + 6, V_GHOST, V_FOLK + 1 };

static Street room;
static int pub, sign, hx = 7, hy, left, step;
static char text[LOTI_TEXT];

static void tell(const char *title, int n)
{
	loti_say(n, text);
	loti_popup(title, text);
}

/* What is in a cell, as a letter; 0: he can walk there, or a wall. */
static int letter(int x, int y)
{
	int t = x >= 0 && x < VIEW_W && y >= 0 && y < view_h ? room[y][x] : V_BRICK;

	return t >= V_ZOGG && t < V_ZOGG + (int) sizeof letters - 1 ? letters[t - V_ZOGG] : 0;
}

static int look(int x, int y)
{
	static const unsigned short plain[] = { V_COUNTER, V_TAPS, V_CRATES, V_TABLE, V_PIANO, V_PALM,
		V_CRATES, V_FOODS, V_BED, V_BED2, V_SHELF, V_SHELF + 1, V_SHELF + 2, V_PALLET, V_TILL };
	int c = letter(x, y);

	switch (c) {
	case 0: return room[y][x];
	case 'K': return keeper[pub];
	case 'N': return V_FOLK + 15;
	case 'R': return V_FOLK + 19;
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
	int i, c;

	view_w = VIEW_W;
	view_h = pub == PUB_HOPER ? VIEW_W : VIEW_H;
	for (i = 0; i < view_h * VIEW_W; i++) {
		c = pub == PUB_HOPER ? hoper[i] : i / VIEW_W == 1 ? ' ' : rooms[pub][i < VIEW_W ? i : i - VIEW_W];
		p = strchr(letters, c);
		room[i / VIEW_W][i % VIEW_W] = (unsigned char) (p ? V_ZOGG + (p - letters) : c == 'B' ? V_BRICK : V_FLOOR);
	}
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
	int x, y, top = view_top(hy);

	gui_clear();
	loti_say(SAY_MARK_1 + MARK_PUB - 1 + pub, text);
	for (y = 0; y < view_h; y++) for (x = 0; x < VIEW_W; x++)
		if (16 * y > top - 16 && 16 * y < top + 16 * VIEW_H) loti_tile(look(x, y), 16 * x, 7 + 16 * y - top);
	if (top) gui_fill(0, 0, GUI_W - 1, 6, 0);
	gui_title(text);
	if (top == 16 * (view_h - VIEW_H) && (hy < 2 * view_h - 2 || hx < 6 || hx > 8))	/* the way out, as in the street */
		for (y = 0; y < 5; y++) gui_hline(64 - y, 64 + y, 54 - y, 1);
	loti_sprite(step, 8 * hx, 7 + 8 * hy - top, 1, left);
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

/* A question with two answers. */
static int asks(const char *title, int n)
{
	loti_say(n, text);
	return loti_asks(title, text);
}

/* ---- what the five restaurants serve, and the four that move */

/* A long menu, of which there is one thing. */
static void cutlet(int n)
{
	int k;

	if (n < 5) { tell("The waiter", SAY_CUT_NO_1 + n); return; }
	k = cc_cutlet(&L.s);
	tell(k == CCY_SOLD ? "A pork cutlet" : "The waiter", k == CCY_POOR ? SAY_CUT_POOR : k == CCY_SOLD ? SAY_CUT_YES : SAY_NOT_HUNGRY);
}

static void toast(int cheese)
{
	int k, fork = 0;

	if (!cheese) {
		k = asks("Khinkali", SAY_TOAST_HOW);
		if (k != 1 && k != 2) return;
		fork = k == 2;
	}
	k = cheese ? cc_khachapuri(&L.s) : cc_khinkali(&L.s, fork);
	tell(cheese ? "Khachapuri" : "Khinkali", k == CCY_POOR ? SAY_TOAST_POOR : k != CCY_SOLD ? SAY_NOT_HUNGRY :
		cheese ? SAY_TOAST_CHEESE : fork ? SAY_TOAST_FORK : SAY_TOAST_HANDS);
}

static void pizza(int side)
{
	int k = cc_pizza(&L.s, side);

	tell("Pizza", k == CCY_POOR ? SAY_PIZZA_POOR : k != CCY_SOLD ? SAY_NOT_HUNGRY :
		side == CCS_SUN ? SAY_PIZZA_SUN : SAY_PIZZA_PLAIN);
}

/* The two guests of Pizza Discordia: a is for the pineapple, b is against it. */
static void quarrel(int side)
{
	static const char who[] = "A guest";

	if (L.s.slice == side) { tell(who, SAY_PIZZA_FRIEND); return; }
	tell(who, SAY_INN_G_1 + 2 * pub + (side == CCS_PLAIN));
	if (asks(who, SAY_PIZZA_ASKS) != 1) { tell(who, SAY_PIZZA_OFFENDED); return; }
	tell(who, L.s.slice ? SAY_PIZZA_TURNS : SAY_PIZZA_THANKS);
	L.s.slice = (uint8_t) side;
}

static void pea(void)
{
	static const char who[] = "The waiter";
	int i, first = !(L.s.dined & CCD_PEA), k = cc_pea(&L.s);

	if (k != CCY_SOLD) { tell(who, k == CCY_POOR ? SAY_PEA_POOR : SAY_NOT_HUNGRY); return; }
	for (i = SAY_PEA_1; i <= SAY_PEA_5; i++) { inside(); tell(who, i); }
	tell("The pea", SAY_PEA_EATEN);
	if (first) tell("The pea", SAY_PEA_FIRST);
}

static void box(void)
{
	int k = cc_box(&L.s);

	tell(k < 0 ? "The keeper" : "In the box", k < 0 ? SAY_JUNK_POOR : SAY_JUNK_BOX_1 + k);
}

/* Where another one that moves has been seen: each time of the next one. */
static void news(const char *who)
{
	static int heard;
	char street[CC_NAME], says[2 * LOTI_TEXT];
	CcPlace p;
	int i, first = !heard;

	do i = (int) ((L.s.steps + (unsigned) heard) % CC_ROAMS); while (heard++, PUB_JUNK + i == pub);
	if (first && CC_FLAT(&L.s) && pub != PUB_KIOSK) i = PUB_KIOSK - PUB_JUNK;	/* they see what he carries */
	if (!CC_ROAM(&L.s, i) || !cc_place(L.world, &L.w, CC_ROAM(&L.s, i), &p)) return;
	cc_name(L.world, &L.w, p.name, street);
	loti_say(SAY_MARK_1 + MARK_PUB - 1 + PUB_JUNK + i, text);
	snprintf(says, sizeof says, "\"%s?|It is in %s.|Hurry, it moves.\"", text, street);
	loti_popup(who, says);
}

/* ---- the belt */
static Belt belt;

static void riding(const char *title)
{
	int i, k;

	gui_clear();
	gui_title(title);
	for (i = 0; i < BELT_CELLS; i++)
		if (belt.plate[i]) loti_tile(V_BELT + belt.plate[i] - 1, BELT_AT(&belt, i) - 8, 20);
	gui_hline(0, GUI_W - 1, 36, 1);
	gui_hline(0, GUI_W - 1, 39, 1);
	for (i = belt.off; i < GUI_W; i += 8) gui_hline(i, i + 2, 37, 1);
	for (i = 0; i < 11; i++) {			/* the sticks */
		k = 8 - i * 6 / 10;
		gui_hline(BELT_STICKS - 1 - k, BELT_STICKS - k, 8 + i, 1);
		gui_hline(BELT_STICKS - 1 + k, BELT_STICKS + k, 8 + i, 1);
	}
	loti_sprite(step, BELT_STICKS - 8, 41, 1, left);
	loti_status();
	gui_flush();
}

static long now(void);

static void sushi(void)
{
	static const char *const got[BP_KINDS] = { "Only air", "Rice and cucumber", "The golden one!", "Wasabi!", "Plastic" };
	char t[GUI_COLS + 1];
	long next;
	int k, ms;

	if (!cc_belt(&L.s)) { tell("The host", SAY_BELT_POOR); return; }
	tell("The belt", SAY_BELT_RULES);
	tell("The belt", SAY_BELT_RULES_2);
	L.s.seed += (uint32_t) now();
	belt_new(&belt, (uint32_t) cc_roll(&L.s, 30000) * 65537);
	strcpy(t, "Five tries");
	LOTI_TOUCH(TOUCH_OK);
	riding(t);
	L.in.rep = 0;
	next = now() + CLK_TCK * BELT_MS(&belt) / 1000;
	while (belt.tries < BELT_TRIES) {
		ms = (int) ((next - now()) * 1000 / CLK_TCK);
		k = loti_wait(ms > 0 ? ms : 1);
		if (k == KEY_BACK) break;
		if (k == KEY_OK) {
			cc_plateful(&L.s, belt_take(&belt));
			snprintf(t, sizeof t, "%d of %d: %s", belt.tries, BELT_TRIES, got[belt.last]);
			step ^= 1;
		} else if (now() < next) continue;
		if (now() >= next) {
			belt_tick(&belt);
			next += CLK_TCK * BELT_MS(&belt) / 1000;
			if (now() - next > CLK_TCK / 2) next = now();
		}
		riding(t);
	}
	L.in.down = L.in.spoilt = 0;
	if (belt.tries == BELT_TRIES) sleep(1);		/* let him see the last one */
	LOTI_TOUCH(TOUCH_BEFORE);
	tell("The host", SAY_BELT_DONE);
}

/* ---- the forklift */
static Fork lift;
static int asked;			/* he has asked at the till */

static long now(void)
{
	struct tms t;

	return (long) times(&t);
}

#define FLOOR_Y		46		/* of the bays; the aisle is below */
#define LEVEL_H		6

static void pallet(int bay, int level, int marked)
{
	int x = 16 * bay + 1, y = FLOOR_Y - LEVEL_H * level;

	gui_fill(x, y - 5, x + 13, y, 0);
	gui_hline(x, x + 13, y - 1, 1);			/* the boards, and three feet */
	gui_fill(x, y, x + 1, y, 1); gui_fill(x + 6, y, x + 7, y, 1); gui_fill(x + 12, y, x + 13, y, 1);
	if (marked) gui_fill(x, y - 5, x + 13, y - 2, 1);
	else {						/* two boxes */
		gui_frame(x + 1, y - 5, x + 6, y - 1);
		gui_frame(x + 7, y - 4, x + 12, y - 1);
	}
}

static void aisle(const unsigned char *who)
{
	char t[GUI_COLS + 1];
	int i, k, y = FLOOR_Y - LEVEL_H * lift.level, x = 16 * lift.x;

	gui_clear();
	sprintf(t, "Grasshoper  %d of %d", lift.pile[lift.mark] - 1, FORK_LOOSE);
	gui_title(t);
	gui_hline(0, GUI_W - 1, FLOOR_Y + 1, 1);
	for (i = 0; i < FORK_BAYS; i++)
		for (k = 0; k < lift.pile[i]; k++) pallet(i, k, i == lift.mark && !k);
	if (lift.load) pallet(lift.x, lift.level, 0);
	gui_vline(x, y, 50, 1); gui_vline(x + 15, y, 50, 1);	/* the mast, and the forks */
	gui_hline(x, x + 15, y + 1, 1);
	loti_tile(V_FORK, x, 48);
	if (lift.who == FC_COMES) gui_text(16 * lift.bay + 5, 53, "!", 0);
	if (lift.who == FC_HERE) loti_figure(who, 16 * lift.bay, 48);
	gui_flush();
}

static void shift(void)
{
	unsigned char who[64];
	long next;
	int k, ms;

	tell("Work", SAY_JOB_RULES);
	tell("Work", SAY_JOB_RULES_2);
	loti_picture(SPRITE_BEINGS + 3, who);
	L.s.seed += (uint32_t) now();
	LOTI_TOUCH(TOUCH_NOTHING);
	fork_new(&lift, (uint32_t) cc_roll(&L.s, 30000) * 65537);
	aisle(who);
	L.in.rep = 0;
	next = now() + CLK_TCK * FORK_MS / 1000;
	while (!lift.end) {
		ms = (int) ((next - now()) * 1000 / CLK_TCK);
		k = loti_wait(ms > 0 ? ms : 1);
		if (k == KEY_BACK) break;
		if (k == KEY_LEFT || k == KEY_RIGHT) fork_drive(&lift, k == KEY_LEFT ? -1 : 1);
		if (k == KEY_UP || k == KEY_DOWN) fork_lift(&lift, k == KEY_UP ? 1 : -1);
		if (k == KEY_OK) (void) fork_take(&lift);
		if (now() >= next) {
			(void) fork_tick(&lift);
			next += CLK_TCK * FORK_MS / 1000;
			if (now() - next > CLK_TCK / 2) next = now();
		} else if (!k) continue;
		aisle(who);
	}
	L.in.down = L.in.spoilt = 0;
	if (lift.end) {				/* let him see it */
		if (lift.end != FORK_DONE) gui_led(255, 0, 0);
		sleep(1);
		gui_led(0, 0, 0);
	}
	if (lift.end == FORK_DONE)
		L.s.coins = (uint8_t) (L.s.coins > 255 - FORK_PAY ? 255 : L.s.coins + FORK_PAY);
	tell("The manager", lift.end == FORK_DONE ? SAY_JOB_DONE : lift.end == FORK_FALL ? SAY_JOB_FALL :
		lift.end == FORK_BUMP ? SAY_JOB_BUMP : SAY_JOB_LEFT);
}

/* The till sends him here. */
static void manager(void)
{
	static const char who[] = "The manager";

	if (!asked) { tell(who, SAY_JOB_BUSY); return; }
	tell(who, SAY_JOB_TALK);
	loti_say(SAY_JOB_ASKS, text);
	if (loti_asks(who, text) == 1) shift();
}

enum { DINNER, FEAST, BEER, NUTS, FLUID, WATER, SOUP, DUMPLINGS, BREAD, BOTTLE, AMARENA, WORK,
	KHINKALI, CHEESE, DISH, DISH5 = DISH + 5, SUSHI, SUN, PLAIN, PEA, WISH, BOX, LUCK, FLASK, SONG, GROG, BISCUIT, NEWS, BATTERY, TICKET, PAPER, SMOKES, LIGHTER, BIRCH, BAJTEK, SHOES, OATS, MIXED, MIXED6 = MIXED + 5, LEAVE };

#define MENU_ROWS	5
static void counter(void)
{
	static const char *const item[] = { "Dinner, 10 gold coins", "Dinner, 50 gold coins", "Beer, 2 gold coins",
		"Nuts, 1 gold coin", "Bearing fluid to go, 3 coins", "Water, 4 gold coins",
		"Soup, 1 gold coin", "Dumplings, 2 gold coins", "Bread, 1 gold coin", "Beer to go, 1 gold coin", "Amarena, 1 gold coin", "Is there any work?",
		"Khinkali, 2 gold coins", "Khachapuri, 3 gold coins", "Veal in dill, 4 gold coins", "Duck with apples, 5 coins",
		"Carp in aspic, 3 coins", "Warsaw tripe, 2 coins", "Stroganoff, 4 gold coins", "Pork cutlet, 3 gold coins",
		"To the belt, 6 gold coins", "Pizza with pineapple", "Pizza without", "The pea, 10 gold coins",
		"A used wish, 5 coins", "A box of maybe, 3 coins", "A rat's luck, 8 coins", "A bright flask, 23 coins",
		"The jukebox, 1 gold coin", "Grog, 3 gold coins", "Ship's biscuit, 1 coin", "Any news?",
		"A battery for this, 8 coins", "A tram ticket, 1 gold coin", "The paper, 1 gold coin",
		"Cigarettes, 3 gold coins", "A lighter, 1 gold coin",
		"Birch water, 2 gold coins", "Bajtek, 1987, 2 gold coins",
		"Four horseshoes, 4 coins", "Oats, 1 gold coin",
		"Fog in a Glass, 15 coins", "The Eighth Bridge, 25 coins", "Midnight Solec, 40 coins",
		"Mermaid's Alibi, 15 coins", "Low Water Mark, 25 coins", "Liquid Gold, 40 coins", "Nothing, thank you" };
	static const unsigned char bar[] = { BEER, NUTS, NEWS, LEAVE }, robot[] = { BEER, NUTS, FLUID, LEAVE },
		dear[] = { FEAST, LEAVE }, sea[] = { DINNER, BEER, WATER, LEAVE },
		olive[] = { BEER, MIXED, MIXED + 1, MIXED + 2, LEAVE }, gill[] = { BEER, MIXED + 3, MIXED + 4, MIXED + 5, LEAVE },
		milk[] = { SOUP, DUMPLINGS, LEAVE }, shop[] = { BREAD, BOTTLE, AMARENA, WORK, LEAVE },
		georgian[] = { KHINKALI, CHEESE, LEAVE },
		old[] = { DISH, DISH + 1, DISH + 2, DISH + 3, DISH + 4, DISH + 5, LEAVE },
		rides[] = { SUSHI, LEAVE }, slices[] = { SUN, PLAIN, LEAVE }, peas[] = { PEA, LEAVE }, horse[] = { SHOES, OATS, LEAVE },
		junk[] = { BOX, WISH, LUCK, FLASK, NEWS, LEAVE }, stone[] = { BEER, NUTS, SONG, NEWS, LEAVE },
		dutch[] = { GROG, BISCUIT, NEWS, LEAVE }, kiosk[] = { BATTERY, PAPER, TICKET, SMOKES, LIGHTER, BIRCH, NEWS, LEAVE },
		glass[] = { BATTERY, PAPER, TICKET, SMOKES, LIGHTER, BAJTEK, NEWS, LEAVE };
	static const unsigned char *const rest[] = { olive, milk, gill, shop, georgian, old, rides, slices, peas,
		horse, junk, stone, dutch, kiosk };
	static const unsigned char thing[] = { CCI_BREAD, CCI_BEER, CCI_WINE };
	static const unsigned short grog[] = { SAY_GROG_POOR, SAY_GROG, SAY_GROG_MORE, SAY_DRINK_NAP };
	static const unsigned short beer[] = { SAY_INN_POOR, SAY_BEER, SAY_BEER_MORE, SAY_DRINK_NAP };
	unsigned short mixed[4];
	const unsigned char *menu = pub == PUB_ROBOT ? robot : pub < PUB_PARLOR ? bar : pub <= PUB_SOLAR ? dear :
		pub < PUB_OLIVE ? sea : rest[pub - PUB_OLIVE];
	const char *who = pub == PUB_KOSZYKI ? "The bar" : pub == PUB_HOPER ? "The till" :
		pub == PUB_MILK ? "The hatch" : pub == PUB_CUTLET || pub == PUB_PEA ? "The waiter" :
		pub == PUB_HORSE ? "The saddler" : pub == PUB_JUNK ? "The keeper" : pub == PUB_DUTCH ? "The captain" : pub == PUB_KIOSK ? "The window" :
		(pub >= PUB_PARLOR && pub < PUB_OLIVE) || (pub >= PUB_TOAST && pub < PUB_HORSE) ? "The host" : "Behind the bar";
	int items, sel = 0, top = 0, i, k;

	if (pub == PUB_KIOSK && CC_KIOSK_LOOK(&L.s)) menu = glass;	/* the other look, the other ware */
	if (pub == PUB_KIOSK && !(L.s.haunt & CCG_PISTOL)) menu++;	/* nothing of his wants one */
	for (items = 1; menu[items - 1] != LEAVE; items++) ;
	tell(who, SAY_INN_1 + pub);
	for (;;) {
		gui_clear();
		gui_title(who);
		if (sel < top) top = sel;
		if (sel >= top + MENU_ROWS) top = sel - MENU_ROWS + 1;
		for (i = top; i < items && i < top + MENU_ROWS; i++) {
			if (i == sel) gui_fill(0, 10 + 9 * (i - top), GUI_W - 1, 17 + 9 * (i - top), 1);
			gui_text(4, 11 + 9 * (i - top), item[menu[i]], i == sel);
			if (menu[i] == SUN || menu[i] == PLAIN) {	/* what it costs is a question of friends */
				k = CC_PIZZA(&L.s, menu[i] - SUN + CCS_SUN);
				gui_text(94, 11 + 9 * (i - top), k == 1 ? "1 coin" : "3 coins", i == sel);
			}
		}
		for (i = 0; i < 3; i++) {		/* there is more */
			if (top + MENU_ROWS < items) gui_hline(121 + i, 125 - i, 51 + i, sel != top + MENU_ROWS - 1);
			if (top) gui_hline(123 - i, 123 + i, 12 + i, sel != top);
		}
		loti_status();
		gui_flush();
		LOTI_TOUCH_LIST(10, 9, items < MENU_ROWS ? items : MENU_ROWS, GUI_W, &sel, top, items, 1, 0);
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
		case SOUP: case DUMPLINGS:
			i = menu[sel] == SOUP;
			k = i ? cc_soup(&L.s) : cc_dumplings(&L.s);
			tell(i ? "Soup" : "Dumplings", k == CCY_POOR ? SAY_SKIM_POOR : k != CCY_SOLD ? SAY_NOT_HUNGRY :
				i ? SAY_SKIM_SOUP : SAY_SKIM_DUMP);
			break;
		case BREAD: case BOTTLE: case AMARENA:
			k = cc_shop(&L.s, thing[menu[sel] - BREAD]);
			tell(who, k == CCY_POOR ? SAY_HOPER_POOR : k == CCY_SOLD ? SAY_HOPER_SOLD : SAY_PACK_FULL);
			break;
		case WORK: asked = 1; tell(who, SAY_JOB_ASK); return;
		case DINNER: case FEAST: dine(who); break;
		case KHINKALI: case CHEESE: toast(menu[sel] == CHEESE); break;
		case SUSHI: sushi(); break;
		case SUN: case PLAIN: pizza(menu[sel] - SUN + CCS_SUN); break;
		case PEA: pea(); break;
		case BOX: box(); break;
		case WISH:
			k = cc_wish(&L.s);
			tell("A used wish", k == CCY_POOR ? SAY_JUNK_POOR : k == CCY_SOLD ? SAY_JUNK_WISH : SAY_JUNK_FULL);
			break;
		case LUCK: case FLASK:
			i = menu[sel] == LUCK;
			k = i ? cc_luck(&L.s) : cc_flask(&L.s);
			tell(i ? "A rat's luck" : "A bright flask", k == CCY_POOR ? SAY_JUNK_POOR : k != CCY_SOLD ? SAY_JUNK_HAS :
				i ? SAY_JUNK_LUCK : SAY_JUNK_FLASK);
			break;
		case SONG:
			k = cc_song(&L.s);
			tell("The jukebox", k == CCY_POOR ? SAY_INN_POOR : k != CCY_SOLD ? SAY_SONG_FULL :
				SAY_SONG_1 + L.s.coins % (SAY_SONG_3 - SAY_SONG_1 + 1));
			break;
		case GROG: loti_drunk("Grog", cc_grog(&L.s), grog); break;
		case BISCUIT:
			k = cc_biscuit(&L.s);
			tell("Ship's biscuit", k == CCY_POOR ? SAY_GROG_POOR : k == CCY_SOLD ? SAY_BISCUIT : SAY_NOT_HUNGRY);
			break;
		case NEWS: news(who); break;
		case BATTERY:
			k = cc_battery(&L.s);
			tell("A battery", k == CCY_POOR ? SAY_KIOSK_POOR : k == CCY_SOLD ? SAY_KIOSK_CELL : SAY_KIOSK_HUMS);
			break;
		case TICKET:
			k = cc_ticket(&L.s);
			tell("A tram ticket", k == CCY_POOR ? SAY_KIOSK_POOR : k == CCY_SOLD ? SAY_KIOSK_RIDE : SAY_KIOSK_RIDES);
			break;
		case BIRCH: case BAJTEK:
			i = menu[sel] == BIRCH;
			k = cc_ware(&L.s, i ? CCW_BIRCH : CCW_BAJTEK);
			tell(i ? "Birch water" : "Bajtek, 1987", k == CCY_POOR ? SAY_KIOSK_POOR : k != CCY_SOLD ? SAY_KIOSK_HAS :
				i ? SAY_KIOSK_BIRCH : SAY_KIOSK_BAJTEK);
			break;
		case SMOKES: case LIGHTER:
			i = menu[sel] == SMOKES;
			k = cc_smokes(&L.s, i ? CCZ_PACKET : CCZ_LIGHTER);
			tell(i ? "Cigarettes" : "A lighter", k == CCY_POOR ? SAY_KIOSK_POOR : k != CCY_SOLD ? SAY_KIOSK_HAS :
				i ? SAY_KIOSK_SMOKES : SAY_KIOSK_LIGHTER);
			break;
		case SHOES:
			k = cc_shoe_buy(&L.s);
			tell(who, k == CCY_SOLD ? SAY_SHOE_SOLD : k == CCY_POOR ? SAY_SHOE_POOR : CC_SHOD(&L.s) ? SAY_SHOE_HAS : SAY_SHOE_WHO);
			break;
		case OATS:
			k = cc_nuts(&L.s);
			tell("Oats", k == CCY_POOR ? SAY_INN_POOR : k == CCY_SOLD ? SAY_SHOE_OATS : SAY_NOT_HUNGRY);
			break;
		case PAPER:
			k = cc_paper(&L.s);
			tell("The paper", k < 0 ? SAY_KIOSK_POOR : SAY_PAPER_1 + k);
			break;
		default:
			if (menu[sel] < MIXED) { cutlet(menu[sel] - DISH); break; }
			i = menu[sel] - MIXED;
			mixed[0] = SAY_MIXED_POOR;
			mixed[1] = mixed[2] = (unsigned short) (SAY_MIXED_1 + i);
			mixed[3] = SAY_DRINK_NAP;
			loti_drunk("A drink", cc_mixed(&L.s, i % 3), mixed);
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
	static const char first[] = "KNEabRMCTHhGQ";
	int a, b, c, i;

	for (i = 0; (c = first[i]) != 0; i++) {
		a = letter(x / 2, (y + 1) / 2) == c || letter((x + 1) / 2, (y + 1) / 2) == c;
		b = letter(x / 2, y / 2) == c || letter((x + 1) / 2, y / 2) == c;
		if (!a && !b) continue;
		if (c == 'N' || (pub == PUB_KOSZYKI && c == 'C')) plate();
		else if (c == 'E') edurne();
		else if (c == 'R') manager();
		else if (c == 'Q') tell("A pallet", SAY_PALLET_1 + (x / 2 & 1));
		else if (strchr("HhG", c) && pub == PUB_HORSE) tell("A shelf", SAY_SHELF_H1 + (x / 2) % 3);
		else if (strchr("HhG", c)) tell("A shelf", SAY_SHELF_1 + (x / 2 + 3 * (y / 4)) % (SAY_SHELF_6 - SAY_SHELF_1 + 1));
		else if ((c == 'a' || c == 'b') && pub == PUB_PIZZA) quarrel(c == 'a' ? CCS_SUN : CCS_PLAIN);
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
	view_roaming = &L.s;
	/* a game of 1.54 may go on in here, before a street has drawn the fourth */
	for (k = 0; k < CC_ROAMS; k++) if (!CC_ROAM(&L.s, k)) view_roams(&L.s, L.world, &L.w, k);
	m = L.s.foe_hp == 1 ? view_mark(&L.p, L.s.place, 1) : 0;	/* lotiui.c says which of two */
	if (!m) m = view_mark(&L.p, L.s.place, 0);
	if (!m || m->said < MARK_PUB || m->said >= MARK_PUB + PUBS) loti_scene(CCS_WALK);
	pub = m->said - MARK_PUB;
	sign = m->tile + 1;			/* the middle of the building, over the door */
	enter();
	if (pub == PUB_HOPER) L.s.nerd |= CC_HOPER;	/* a quest that never ends */
	hy = 2 * view_h - 2;
	if (pub == PUB_KIOSK) { hx = 8; hy = 1; inside(); counter(); }
	else for (;;) {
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
		if (y > 2 * view_h - 2) break;
		if (view_open(room, x, y)) { hx = x; hy = y; }
		else if (x >= 0 && x <= 2 * VIEW_W - 2 && y >= 0) meets(x, y);
	}
	if (pub >= PUB_JUNK) {			/* it does not wait */
		view_roams(&L.s, L.world, &L.w, pub - PUB_JUNK);
		if (pub == PUB_KIOSK) L.s.smokes &= (uint8_t) ~CCZ_PASSED;
		tell((char *) 0, SAY_GONE_1 + pub - PUB_JUNK);
	}
	loti_scene(CCS_WALK);
	return 0;
}
