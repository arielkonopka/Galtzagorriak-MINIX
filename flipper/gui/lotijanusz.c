/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotijanusz - Galtzagorriak: the Bar Janusz (scene of loti.h).  There is
 * cocoa, and Mirek Zacier, who has a hundred tips on cooking it (the cocoa
 * file).  He goes on with the next one whenever Loti comes back.  The bar has
 * no toilet, so now and then he needs a coin for the one at the kebab place.
 */
#include <sys/types.h>
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>
#include "loti.h"
#include "says.h"

enum { ITEMS = 3 };
static const char *const item[ITEMS] = { "Cocoa, 1 gold coin", "Ask Mirek Zacier",
	"Back to the street" };
static char text[LOTI_TEXT];

static void say(const char *title, int n)
{
	loti_say(n, text);
	loti_popup(title, text);
}

/* The bar, with Mirek or without him, and the menu. */
static void draw(int sel, int mirek)
{
	char t[20];
	int i;

	gui_clear();
	gui_title("Bar Janusz");
	sprintf(t, "Gold coins %d", L.s.coins);
	gui_text(4, 10, t, 0);
	for (i = 0; i < ITEMS; i++) {
		if (i == sel) gui_fill(0, 20 + 9 * i, 80, 28 + 9 * i, 1);
		gui_text(4, 22 + 9 * i, item[i], i == sel);
	}
	if (mirek) loti_sprite(SPRITE_MIREK, 88, 14, 2, 0);
	gui_fill(82, 46, GUI_W - 1, 48, 1);	/* the bar he leans on */
	loti_status();
	gui_flush();
}

/* A coin for the toilet next door; he always comes back with a kebab. */
static void toilet(int sel)
{
	int k;

	loti_say(SAY_TOILET, text);
	if (loti_ask(text) != 1) { draw(sel, 1); say("Mirek Zacier", SAY_TOILET_NO); return; }
	if ((k = cc_kebab(&L.s)) == 0) { draw(sel, 1); say("Mirek Zacier", SAY_TOILET_NONE); return; }
	draw(sel, 0);
	say("Bar Janusz", SAY_TOILET_GONE);
	draw(sel, 1);
	say("Mirek Zacier", SAY_KEBAB);
	if (k == 2) { draw(sel, 1); say("Magic +2, for good", SAY_KEBAB_MAGIC); }
}

static void tip(int fd, int sel)
{
	char title[20];
	int n;

	if (L.s.tips >= SAY_COCOAS) L.s.tips = 0;
	n = -1;
	if (lseek(fd, (off_t) L.s.tips * SAY_SIZE, SEEK_SET) >= 0) n = read(fd, text, SAY_SIZE);
	if (n <= 0) return;
	text[n] = 0;
	L.s.tips++;
	sprintf(title, "Tip %d of %d", L.s.tips, SAY_COCOAS);
	loti_popup(title, text);
	if (CC_TOILET(L.s.tips)) { draw(sel, 1); toilet(sel); }
}

int main(void)
{
	int sel = 0, new, fd, k;

	loti_start(LF_ART);
	fd = open(loti_data("cocoa"), O_RDONLY);
	(void) loti_met(CCM_MIREK);
	new = L.s.tips == 0;
	for (;;) {
		draw(sel, 1);
		if (new) { new = 0; say("Mirek Zacier", SAY_MIREK); continue; }
		LOTI_TOUCH_LIST(20, 9, ITEMS, 86, &sel, 0, ITEMS, 1, 0);
		k = loti_key(KEY_OK | KEY_BACK, KEY_UP | KEY_DOWN);
		if (k == KEY_UP) sel = (sel + ITEMS - 1) % ITEMS;
		if (k == KEY_DOWN) sel = (sel + 1) % ITEMS;
		if (k == KEY_BACK || (k == KEY_OK && sel == ITEMS - 1)) loti_scene(CCS_WALK);
		if (k != KEY_OK) continue;
		if (sel == 0) say("Cocoa", cc_cocoa(&L.s) ? SAY_COCOA : SAY_COCOA_NONE);
		if (sel == 1) tip(fd, sel);
	}
}
