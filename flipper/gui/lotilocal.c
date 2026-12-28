/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotilocal - Galtzagorriak: inside a bar, a restaurant, a cafe, a shop or a
 * pharmacy of Wilanow (scene of loti.h).  The rooms are all the same, and so is
 * whoever stands behind the counter.
 */
#include <stdio.h>
#include "loti.h"
#include "says.h"

enum { ITEMS = 4, SOLD = 2 };
static const char *const title[CC_LOCALS] = { "Bar", "Restaurant", "Cafe", "Shop", "Pharmacy" };
static const char *const item[CC_LOCALS][SOLD] = {
	{ "Beer to go", "Water with leaf" }, { "Lunch", "Old bread" },
	{ "Flat white", "Flat white" }, { "Amarena", "Lettuce" }, { "Venom drops", "Plaster" } };
static const unsigned short sold[CC_LOCALS][SOLD] = {
	{ SAY_LOCAL_BEER, SAY_LOCAL_WATER }, { SAY_LOCAL_LUNCH, SAY_LOCAL_BREAD },
	{ SAY_LOCAL_COFFEE, SAY_LOCAL_COFFEE }, { SAY_LOCAL_WINE, SAY_LOCAL_LETTUCE },
	{ SAY_LOCAL_DROPS, SAY_LOCAL_PLASTER } };
static char text[LOTI_TEXT];

static void draw(int local, int sel)
{
	char t[24];
	int i;

	gui_clear();
	gui_title(title[local]);
	sprintf(t, "Pebbles %u", (unsigned) L.s.pebbles);
	gui_text(4, 10, t, 0);
	for (i = 0; i < ITEMS; i++) {
		if (i == sel) gui_fill(0, 18 + 9 * i, 80, 26 + 9 * i, 1);
		gui_text(4, 20 + 9 * i, i < SOLD ? item[local][i] : i == SOLD ? "Ask the way" : "Back outside", i == sel);
	}
	loti_sprite(SPRITE_LOCAL, 88, 14, 2, 0);
	gui_fill(82, 46, GUI_W - 1, 48, 1);	/* the counter */
	loti_status();
	gui_flush();
}

int main(void)
{
	int sel = 0, local, k, n;

	loti_start(LF_ART);
	local = L.p.poi - CC_LOCAL;
	if (local < 0 || local >= CC_LOCALS) loti_scene(CCS_WALK);
	for (;;) {
		draw(local, sel);
		LOTI_TOUCH_LIST(18, 9, ITEMS, 86, &sel, 0, ITEMS, 1, 0);
		k = loti_key(KEY_OK | KEY_BACK, KEY_UP | KEY_DOWN);
		if (k == KEY_UP) sel = (sel + ITEMS - 1) % ITEMS;
		if (k == KEY_DOWN) sel = (sel + 1) % ITEMS;
		if (k == KEY_BACK || (k == KEY_OK && sel == ITEMS - 1)) loti_scene(CCS_WALK);
		if (k != KEY_OK) continue;
		if (sel == SOLD) n = SAY_LOCAL_WAY1 + L.s.place % 5;
		else {
			n = cc_buy(&L.s, local, sel);
			/* what they take, for those who have none */
			n = n == CCY_SOLD ? sold[local][sel] : n == CCY_POOR && !L.s.pebbles ? SAY_LOCAL_NEW :
				SAY_LOCAL_POOR + n - CCY_POOR;
		}
		draw(local, sel);
		loti_say(n, text);
		loti_popup("The same person", text);
	}
}
