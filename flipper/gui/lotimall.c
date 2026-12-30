/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotimall - Galtzagorriak: Zlote Tarasy (scene of loti.h, floors in
 * src/lib/galtzcity/mallcore.h).  Loti comes in from the street on floor 0, or up
 * from the cellars where the golden apple lies (CCT_MALL).  The shops only talk;
 * three counters of the gnomes' market and all of the food floor sell.
 */
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "loti.h"
#include "mallcore.h"
#include "says.h"

static Street here;
static int deck = MALL_GROUND, shop, hx, hy, left, step;
static Seeker seeker;
static int seeks;			/* somebody looks for a car */
static CcPlace mall;
static char text[LOTI_TEXT];

static int goods(void) { return deck == MALL_SHOP ? shop / MALL_SHOPS : deck < 0 ? 0 : deck; }

/* Line n: up to the first '|' it is a name; the rest goes to say. */
static char *named(int n, char *name)
{
	char *rest;

	loti_say(n, name);
	rest = strchr(name, '|');
	if (!rest) return name + strlen(name);
	*rest = 0;
	return rest + 1;
}

static void arrow(int x, int y, int dir)
{
	int i;

	for (i = 0; i < 5; i++) gui_hline(x - i, x + i, dir == CC_S ? y - i : y + i, 1);
}

static void draw(void)
{
	static const char *const title[] = { "-2  Car park", "-1  Car park", "0  Watches, jewels",
		"1  Things for dogs", "2  Clothes for horses", "3  Rich gnomes' market", "4  Food" };
	char name[LOTI_TEXT];
	int x, y, top = view_top(hy), side = view_side(hx);

	gui_clear();
	for (y = 0; y < view_h; y++) for (x = 0; x < view_w; x++)
		if (16 * x > side - 16 && 16 * x < side + GUI_W && 16 * y > top - 16 && 16 * y < top + 16 * VIEW_H)
			loti_tile(mall_tile(deck, here, x, y, goods()), 16 * x - side, 7 + 16 * y - top);
	if (seeks && 8 * seeker.y > top - 16 && 8 * seeker.y < top + 16 * VIEW_H)
		loti_sprite(SPRITE_BEINGS + 3, 8 * seeker.x - side, 7 + 8 * seeker.y - top, 1, seeker.dir < 0);
	loti_sprite(step, 8 * hx - side, 7 + 8 * hy - top, 1, left);
	if ((deck == MALL_GROUND || deck == MALL_SHOP) && top == 16 * (view_h - VIEW_H) && hy < 2 * view_h - 2)
		arrow(8 * VIEW_MIDX + 8 - side, 54, CC_S);
	gui_fill(0, 0, GUI_W - 1, 6, 0);
	if (deck == MALL_SHOP) (void) named(SAY_MALL_S_1 + shop, name);
	gui_title(deck == MALL_SHOP ? name : title[deck - MALL_LOW]);
	loti_status();
	gui_flush();
}

/* The floor or the shop; a finger may walk there as in the street. */
static void enter(int floor, int did)
{
	deck = floor;
	mall_make(deck, here);
	mall_enter(deck, did, &hx, &hy);
	seeks = deck < 0 && cc_roll(&L.s, 3) == 1;
	mall_seek(&seeker);
	LOTI_TOUCH_FRESH();
#ifdef LOTI_TOUCH_STREET
	{
		static CcPlace in;
		static int none;
		int d;

		in = mall;
		in.poi = 0;
		for (d = 0; d <= CC_V; d++)
			in.out[d] = d == CC_S && (deck == MALL_GROUND || deck == MALL_SHOP) ? 0 : CC_NONE;
		LOTI_TOUCH_STREET(&in, here, &hx, &hy, &none, &none, &none, 0);
	}
#endif
}


static void tell(const char *title, int n)
{
	draw();
	loti_say(n, text);
	loti_popup(title, text);
}

/* A name and what they say there. */
static void sign(int n)
{
	char name[LOTI_TEXT], *rest = named(n, name);

	draw();
	loti_popup(name, rest);
}

/* Bread, beer and amarena, at a price for the rich. */
static void market(int n)
{
	static const char *const title[] = { "Bakery", "Cold drinks", "The old cellar" };
	static const uint8_t thing[] = { CCI_BREAD, CCI_BEER, CCI_WINE };
	int k;

	draw();
	loti_say(SAY_MALL_BUY_1 + n, text);
	if (loti_asks(title[n], text) != 1) return;
	if (L.s.coins < 2) k = SAY_MALL_POOR;
	else if (!CC_PUT(&L.s, thing[n])) k = SAY_PACK_FULL;
	else { L.s.coins = (uint8_t) (L.s.coins - 2); k = SAY_MALL_SOLD; }
	tell(title[n], k);
}

static void eat(int n)
{
	char title[GUI_COLS + 1], name[LOTI_TEXT];
	const char *rest;
	int hp = L.s.hp, mp = L.s.mp;

	draw();
	rest = named(SAY_MALL_F_1 + n, name);
	if (loti_asks(name, rest) != 1) return;
	if (!mall_eat(&L.s, n)) { tell(name, SAY_MALL_HUNGRY); return; }
	hp = L.s.hp - hp; mp = L.s.mp - mp;
	if (hp && mp) snprintf(title, sizeof title, "Life %+d, magic %+d", hp, mp);
	else if (hp || mp) snprintf(title, sizeof title, "%s %+d", hp ? "Life" : "Magic", hp ? hp : mp);
	else strcpy(title, "Full");
	tell(title, SAY_MALL_E_1 + n);
}

/* A counter; the last one of the ground floor tells the time. */
static void counter(int n)
{
	if (deck == MALL_SHOP) {
		sign(SAY_MALL_S_1 + shop);
	} else if (deck == MALL_FOOD) eat(n);
	else if (deck == MALL_GNOMES && n < 3) market(n);
	else if (deck == MALL_GROUND && n == MALL_SHOPS - 1) {
		time_t t = time((time_t *) 0);
		struct tm *tm = localtime(&t);
		char now[24];

		snprintf(now, sizeof now, "It is %02d:%02d", tm->tm_hour, tm->tm_min);
		tell(now, SAY_MALL_TIME);
	} else sign(SAY_MALL_C_1 + deck * MALL_SHOPS + n);
}

int main(void)
{
	int k, dir, n, x, y, fresh = 0;		/* just off a stair: a held key does not take it back */
	int back_x = 0, back_y = 0, mutter = 0;

	loti_start(LF_ART);
	if (L.s.place != CC_TARASY) loti_scene(CCS_WALK);
	mall = L.p;
	k = L.s.tale == CCT_MALL;		/* up from the cellars */
	L.s.tale = CCT_START;
	L.s.hx = 2; L.s.hy = 5;			/* before the door, whenever he leaves */
	enter(k ? MALL_LOW : MALL_GROUND, k ? MA_UP : MA_OUT);
	for (;;) {
		draw();
		k = loti_key(KEY_BACK, KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT);
		if (k == KEY_BACK && deck != MALL_SHOP) break;
		dir = k == KEY_UP ? CC_N : k == KEY_RIGHT ? CC_E :
		      k == KEY_DOWN ? CC_S : k == KEY_LEFT ? CC_W : -1;
		if (dir < 0 && k != KEY_BACK) continue;
		if (dir == CC_W) left = 1;
		if (dir == CC_E) left = 0;
		step ^= 1;
		x = hx; y = hy; n = 0;
		k = k == KEY_BACK ? MA_OUT : mall_step(deck, here, &hx, &hy, dir, &n);
		if (seeks && view_near(seeker.x, seeker.y, hx, hy)) {
			hx = x; hy = y;			/* they do not talk to him */
			tell((char *) 0, SAY_MALL_SEEK_1 + mutter++ % 3);
			continue;
		}
		if (seeks) (void) mall_seeks(&seeker, hx, hy);
		if (k == MA_ON) fresh = 0;
		if (k == MA_OUT) {
			if (deck != MALL_SHOP) break;
			enter(shop / MALL_SHOPS, MA_OUT);
			hx = back_x; hy = back_y;
		} else if ((k == MA_UP || k == MA_DOWN) && !fresh) {
			if (k == MA_DOWN && deck == MALL_LOW) {		/* to the apple */
				L.p.out[CC_V] = L.w.vault;
				(void) cc_go(&L.s, &L.p, CC_V);
				L.s.tale = CCT_MALL;
				break;
			}
			fresh = 1;
			enter(deck + (k == MA_UP ? 1 : -1), k);
		} else if (k == MA_DOOR) {
			back_x = hx; back_y = hy;
			shop = deck * MALL_SHOPS + n;
			enter(MALL_SHOP, MA_OUT);
		} else if (k == MA_COUNTER) counter(n);
		else if (k == MA_GUEST) { tell((char *) 0, SAY_MALL_G_1 + 2 * deck + n); }
	}
	loti_scene(CCS_WALK);
	return 0;
}
