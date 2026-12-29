/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotivalutor - Galtzagorriak: the Cantore Valutor in Chmielna, an exchange
 * (scene of loti.h).  It buys valentines for the 7th of March, and it
 * changes Loti's euros into gold; nothing else.
 */
#include "loti.h"
#include "says.h"

enum { EUROS, MANY, STONES, CASH, RATE, STREET, ITEMS };
static const char *const item[ITEMS] = { "5 euros: 1 gold", "25 euros: 5 gold",
	"Valentine: 2 stones", "Valentine: 3 Can. $",
	"\"What is the rate?\"", "Back to the street" };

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
	for (i = 0; i < ITEMS; i++) {
		if (i == sel) gui_fill(0, 8 + 8 * i, 80, 15 + 8 * i, 1);
		gui_text(2, 9 + 8 * i, item[i], i == sel);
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
	(void) loti_met(CCM_VALUTOR);
	for (;;) {
		draw(sel);
		LOTI_TOUCH_LIST(8, 8, ITEMS, 86, &sel, 0, ITEMS, 1, 0);
		k = loti_key(KEY_OK | KEY_BACK, KEY_UP | KEY_DOWN);
		if (k == KEY_UP) sel = (sel + ITEMS - 1) % ITEMS;
		if (k == KEY_DOWN) sel = (sel + 1) % ITEMS;
		if (k == KEY_BACK || (k == KEY_OK && sel == STREET)) loti_scene(CCS_WALK);
		if (k != KEY_OK) continue;
		if (sel == EUROS || sel == MANY) {
			k = cc_change(&L.s, sel == MANY ? 5 : 1);
			draw(sel);
			say(k ? SAY_VALUTOR_EURO : SAY_VALUTOR_BROKE);
		} else if (sel == RATE) say(SAY_VALUTOR_RATE);
		else if (!cc_valentine(&L.s, sel == CASH)) say(SAY_VALUTOR_NONE);
		else {
			draw(sel);		/* the valentine is his now */
			say(sel == CASH ? SAY_VALUTOR_CASH : SAY_VALUTOR_STONES);
		}
	}
}
