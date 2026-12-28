/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotivalutor - Galtzagorriak: the Cantore Valutor in Chmielna, an exchange
 * (scene of loti.h).  It buys one thing only: valentines for the 7th of March.
 */
#include "loti.h"
#include "says.h"

enum { STONES, CASH, RATE, STREET, ITEMS };
static const char *const item[ITEMS] = { "2 pebbles", "3 Canadian dollars",
	"Today's rates", "Back to the street" };

static void say(int n)
{
	char text[LOTI_TEXT];

	loti_say(n, text);
	loti_popup("Cantore Valutor", text);
}

/* The changer behind his counter, and what he gives. */
static void draw(int sel)
{
	int i;

	gui_clear();
	gui_title("Cantore Valutor");
	gui_text(4, 9, L.s.known & CCK_VALENTINE ? "For your valentine:" : "For a valentine:", 0);
	for (i = 0; i < ITEMS; i++) {
		if (i == sel) gui_fill(0, 17 + 9 * i, 80, 25 + 9 * i, 1);
		gui_text(4, 19 + 9 * i, item[i], i == sel);
	}
	loti_sprite(SPRITE_VALUTOR, 88, 14, 2, 0);
	gui_fill(82, 46, GUI_W - 1, 48, 1);
	loti_status();
	gui_flush();
}

int main(void)
{
	int sel = 0, k;

	loti_start(LF_ART);
	for (;;) {
		draw(sel);
		LOTI_TOUCH_LIST(17, 9, ITEMS, 86, &sel, 0, ITEMS, 1, 0);
		k = loti_key(KEY_OK | KEY_BACK, KEY_UP | KEY_DOWN);
		if (k == KEY_UP) sel = (sel + ITEMS - 1) % ITEMS;
		if (k == KEY_DOWN) sel = (sel + 1) % ITEMS;
		if (k == KEY_BACK || (k == KEY_OK && sel == STREET)) loti_scene(CCS_WALK);
		if (k != KEY_OK) continue;
		if (sel == RATE || !cc_valentine(&L.s, sel == CASH)) say(SAY_VALUTOR_RATE);
		else {
			draw(sel);		/* the valentine is his now */
			say(sel == CASH ? SAY_VALUTOR_CASH : SAY_VALUTOR_STONES);
		}
	}
}
