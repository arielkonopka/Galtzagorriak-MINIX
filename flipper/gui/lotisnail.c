/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotisnail - Galtzagorriak: a shop of the Snail chain (scene of loti.h).  There are
 * forty-five, all alike, and open at any hour: fridges along the wall, shelves, a grill
 * with hot dogs, the till, and a stand with a toy, another one in each (CCT_).
 * Which shop it is, its building in the street says (view_mark).
 * The one building with another name is the Cheap Laugh: the same room with other things,
 * and each of them (CCL_) stands there to be bought.
 * And two with a sensei in them, the white dojo and the black one.
 */
#include <sys/types.h>
#include <stdio.h>
#include <string.h>
#include "loti.h"
#include "says.h"
#include "view.h"

#define ROWS	6
/* F, f: fridges, S: the sign, A: the toy, H, h, G: shelves, R: the grill, C: the
 * counter, T: the till, K: who sells, a: a customer, B: a wall. */
static const char shop[ROWS * VIEW_W + 1] =
	"FfFfFfSA" "        " "Hh GH hG" "        " "RTC    a" "BKB     ";
/* The Cheap Laugh: 0 to :, its things. */
static const char laugh[ROWS * VIEW_W + 1] =
	"01234567" "        " " 89  :  " "        " "CTC    a" "BKB     ";
/* A dojo: M, a scroll, W, a rack, K, the sensei, a, the pupils, D, what one trains on. */
static const char hall[ROWS * VIEW_W + 1] =
	"W  MM  W" "   K    " "        " "a      a" "        " "D      D";
/* The codes from V_ZOGG on are something to walk into, for the phone's finger too. */
static const char letters[] = "FfSAHhGRCTKa0123456789:MWD";
static Street room;
static int odd, dojo, toy, hx = 7, hy = 2 * ROWS - 2, left, step;
static char text[LOTI_TEXT];
static const char *const toys[CC_TOYS] = { "Tsetse larva", "Antlion, 2 x R20", "Dark matter pump", "Talking pepper",
	"Talking carrot", "Talking onion", "Silent megaphone", "Clock", "Hudo doll" };
static const char *const odds[CC_ODDS] = { "False moustache", "False glasses", "False head", "Rubber hand", "Concrete pump",
	"Blowlamp", "Baseball bat", "Relax raincoat", "Tent for a dog", "Left shoes", "Office computer" };

static void tell(const char *title, int n)
{
	loti_say(n, text);
	loti_popup(title, text);
}

/* What is in a cell, as a letter; 0: he can walk there, or a wall. */
static int letter(int x, int y)
{
	int t = x >= 0 && x < VIEW_W && y >= 0 && y < ROWS ? room[y][x] : V_BRICK;

	return t >= V_ZOGG && t < V_ZOGG + (int) sizeof letters - 1 ? letters[t - V_ZOGG] : 0;
}

static int look(int x, int y)
{
	static const unsigned short plain[] = { V_FRIDGE, V_FRIDGE2, 0, 0, V_SHELF, V_SHELF + 1, V_SHELF + 2, V_GRILL, V_COUNTER, V_TILL };
	int c = letter(x, y);

	switch (c) {
	case 0: return room[y][x];
	case 'S': return V_POSTER;
	case 'A': return CC_HAS_TOY(&L.s, toy) ? V_SOLD : V_TOY + toy;
	case 'M': return V_SCROLL;
	case 'W': return V_RACK;
	case 'D': return V_DUMMY;
	case 'K': return dojo ? V_SENSEI + dojo - 1 : odd ? V_FOLK + 9 : V_FOLK + (toy * 7 + 3) % 20;
	case 'a': return dojo ? V_PUPIL + dojo - 1 : V_FOLK + (toy * 7 + 14) % 20;
	}
	if (c >= '0' && c <= ':') return CC_HAS_ODD(&L.s, c - '0') ? V_SOLD : V_ODD + c - '0';
	return plain[strchr(letters, c) - letters];
}

static void enter(void)
{
	const char *map = dojo ? hall : odd ? laugh : shop;
	const char *p;
	int i;

	view_w = VIEW_W;
	view_h = ROWS;
	for (i = 0; i < ROWS * VIEW_W; i++) {
		p = strchr(letters, map[i]);
		room[i / VIEW_W][i % VIEW_W] = (unsigned char) (p ? V_ZOGG + (p - letters) : map[i] == 'B' ? V_BRICK : V_FLOOR);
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
	for (y = 0; y < ROWS; y++) for (x = 0; x < VIEW_W; x++)
		if (16 * y > top - 16 && 16 * y < top + 16 * VIEW_H) loti_tile(look(x, y), 16 * x, 7 + 16 * y - top);
	if (top) gui_fill(0, 0, GUI_W - 1, 6, 0);
	gui_title(dojo == 1 ? "The White Dojo" : dojo ? "The Black Dojo" : odd ? "The Cheap Laugh" : "Snail, open 23 hours");
	if (top == 16 * (ROWS - VIEW_H) && (hy < 2 * ROWS - 2 || hx < 6 || hx > 8))	/* the way out, as in the street */
		for (y = 0; y < 5; y++) gui_hline(64 - y, 64 + y, 54 - y, 1);
	loti_sprite(step, 8 * hx, 7 + 8 * hy - top, 1, left);
	loti_status();
	gui_flush();
}

/* The toy: what it is, and then its price. */
static void stand(void)
{
	char asks[LOTI_TEXT];
	int k;

	if (CC_HAS_TOY(&L.s, toy)) { tell("The stand", SAY_SNAIL_EMPTY); return; }
	tell(toys[toy], SAY_TOY_1 + toy);
	k = cc_toy_price(toy);
	sprintf(asks, "It costs %d gold coin%s.|< buy it|> no", k, k == 1 ? "" : "s");
	if (loti_asks(toys[toy], asks) != 1) return;
	k = cc_toy(&L.s, toy);
	tell(toys[toy], k == CCY_SOLD ? SAY_SNAIL_TOY : SAY_SNAIL_POOR);
}

/* A thing of the Cheap Laugh, as at the stand. */
static void thing(int k)
{
	char asks[LOTI_TEXT];
	int n = cc_odd_price(k);

	if (CC_HAS_ODD(&L.s, k)) { tell(odds[k], SAY_ODD_GONE); return; }
	tell(odds[k], SAY_ODD_1 + k);
	sprintf(asks, "%d empty bottle%s, or a coin.|< buy it|> no", n, n == 1 ? "" : "s");
	if (loti_asks(odds[k], asks) != 1) return;
	tell(odds[k], cc_odd(&L.s, k) == CCY_SOLD ? SAY_ODD_SOLD : SAY_ODD_POOR);
}

/* The keeper sees what Loti has on, and who has bought everything. */
static void keeper(void)
{
	int all = (1 << CC_ODDS) - 1, n = (int) (L.s.steps / 5 % 6);
	static int heard;

	n = (n + heard++) % 6;
	tell("The keeper", n == 0 && CC_MASKED(&L.s) ? SAY_KEEP_FACE : L.s.odd == all ? SAY_KEEP_ALL : SAY_KEEP_1 + n % 5);
}

/* Each of the two has one thing to teach, and after it only talks. */
static void sensei(void)
{
	static const char *const who[] = { "Sensei Shiro", "Sensei Kuro" };
	const char *name = who[dojo - 1];
	static int heard;
	int k;

	if (dojo == 1 ? !L.s.dojo : !cc_owns(&L.s, CC_JUDO)) {
		loti_say(dojo == 1 ? SAY_SHIRO_ASK : SAY_KURO_ASK, text);
		k = loti_asks(name, text);
		if (dojo == 1) {
			if (k != 1 && k != 2) return;
			cc_lesson(&L.s, k == 1 ? CCJ_AIM : CCJ_FORCE);
			tell(name, k == 1 ? SAY_SHIRO_AIM : SAY_SHIRO_FORCE);
		} else if (k == 1) tell(name, cc_judo(&L.s) == CCY_SOLD ? SAY_KURO_TAUGHT : SAY_KURO_POOR);
		return;
	}
	tell(name, (dojo == 1 ? SAY_SHIRO_1 : SAY_KURO_1) + (int) ((L.s.steps / 5 + heard++) % 5));
}

enum { DOG, BEER, AMARENA, TOY, EMPTIES, LEAVE, ITEMS };

static void till(void)
{
	static const char who[] = "The till";
	static const char *const item[ITEMS] = { "Hot dog, 1 gold coin", "Beer to go, 1 gold coin", "Amarena, 1 gold coin", "",
		"Sell bottles, 5 for a coin", "Nothing, thank you" };
	char line[GUI_COLS + 1];
	int sel = 0, i, k;

	tell(who, SAY_SNAIL_HI_1 + (int) (L.s.steps / 5 % (SAY_SNAIL_HI_5 - SAY_SNAIL_HI_1 + 1)));
	for (;;) {
		gui_clear();
		gui_title(who);
		for (i = 0; i < ITEMS; i++) {
			if (i == sel) gui_fill(0, 9 + 7 * i, GUI_W - 1, 15 + 7 * i, 1);
			strcpy(line, item[i]);
			if (i == TOY) sprintf(line, CC_HAS_TOY(&L.s, toy) ? "%s: sold out" : "%s, %d", toys[toy], cc_toy_price(toy));
			gui_text(4, 9 + 7 * i, line, i == sel);
		}
		loti_status();
		gui_flush();
		LOTI_TOUCH_LIST(9, 7, ITEMS, GUI_W, &sel, 0, ITEMS, 1, 0);
		k = loti_key(KEY_OK | KEY_BACK, KEY_UP | KEY_DOWN);
		if (k == KEY_UP) sel = (sel + ITEMS - 1) % ITEMS;
		if (k == KEY_DOWN) sel = (sel + 1) % ITEMS;
		if (k == KEY_BACK || (k == KEY_OK && sel == LEAVE)) return;
		if (k != KEY_OK) continue;
		switch (sel) {
		case DOG:
			k = cc_hotdog(&L.s);
			tell("Hot dog", k == CCY_POOR ? SAY_SNAIL_POOR : k == CCY_SOLD ? SAY_SNAIL_DOG : SAY_NOT_HUNGRY);
			break;
		case BEER: case AMARENA:
			k = cc_shop(&L.s, sel == BEER ? CCI_BEER : CCI_WINE);
			tell(who, k == CCY_POOR ? SAY_SNAIL_POOR : k == CCY_SOLD ? SAY_SNAIL_SOLD : SAY_PACK_FULL);
			break;
		case TOY: stand(); break;
		default:
			loti_paid();			/* before the coins for the glass come in */
			tell("Empties", cc_empties(&L.s, L.s.empties / 5 * 5) ? SAY_SNAIL_GLASS : SAY_SNAIL_FEW);
		}
	}
}

/* He walks into something: who can talk comes first. */
static void meets(int x, int y)
{
	static const char first[] = "KaTCRASFfHhG0123456789:MWD";
	int a, b, c, i;

	for (i = 0; (c = first[i]) != 0; i++) {
		a = letter(x / 2, (y + 1) / 2) == c || letter((x + 1) / 2, (y + 1) / 2) == c;
		b = letter(x / 2, y / 2) == c || letter((x + 1) / 2, y / 2) == c;
		if (!a && !b) continue;
		if (c >= '0' && c <= ':') thing(c - '0');
		else if (c == 'M') tell("A scroll", SAY_SCROLL_1 + dojo - 1);
		else if (c == 'W') tell("On the wall", SAY_RACK_1 + dojo - 1);
		else if (c == 'D') tell("Training", SAY_DUMMY_1 + dojo - 1);
		else if (c == 'a' && dojo) tell("A pupil", SAY_PUPIL_1 + 3 * (dojo - 1) + (int) ((L.s.steps / 5 + (x > 7)) % 3));
		else if (c == 'a') tell("A customer", odd ? SAY_LAUGH_G_1 + (int) (L.s.steps / 5 % 3) : SAY_SNAIL_G_1 + toy);
		else if (c == 'A') stand();
		else if (c == 'R') tell("The grill", SAY_SNAIL_GRILL);
		else if (c == 'S') tell("The sign", SAY_SNAIL_SIGN);
		else if (c == 'F' || c == 'f') tell("A fridge", SAY_SNAIL_F_1 + (x / 2 + toy) % (SAY_SNAIL_F_5 - SAY_SNAIL_F_1 + 1));
		else if (strchr("HhG", c)) tell("A shelf", SAY_SNAIL_S_1 + (x / 2 + toy) % (SAY_SNAIL_S_5 - SAY_SNAIL_S_1 + 1));
		else if (dojo) sensei();
		else if (odd) keeper();
		else till();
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
	if (!m || m->said < MARK_SNAIL) loti_scene(CCS_WALK);
	odd = m->said == MARK_LAUGH;
	dojo = m->said < MARK_DOJO ? 0 : m->said - MARK_DOJO + 1;
	toy = odd || dojo ? 4 : m->said - MARK_SNAIL;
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
		if (y > 2 * ROWS - 2) break;
		if (view_open(room, x, y)) { hx = x; hy = y; }
		else if (x >= 0 && x <= 2 * VIEW_W - 2 && y >= 0) meets(x, y);
	}
	loti_scene(CCS_WALK);
	return 0;
}
