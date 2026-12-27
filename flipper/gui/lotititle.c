/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotititle - Galtzagorriak: the title screen, the program the launcher
 * starts.  Go on with the saved game, in the scene it was left in, or begin a
 * new one (loti.h).
 */
#include <stdio.h>
#include "loti.h"

/* The name, twice as large, white on the black sky. */
static void big(const char *s)
{
	int x = (GUI_W - 8 * 13) / 2, i, j, row;

	for (; *s; s++, x += 8)
		for (j = 0; j < 12; j++) {
			row = gui_glyph_row(*s, j / 2);
			for (i = 0; i < 8; i++)
				if (row & 0x80 >> i / 2) gui_pixel(x + i, 1 + j, 0);
		}
}

int main(void)
{
	int old = loti_start(LF_ART), sel = 0, k;
	char name[CC_NAME], line[CC_NAME + 16];

	if (!cc_name(L.world, &L.w, L.p.name, name)) name[0] = 0;
	k = GUI_COLS - 7 - sprintf(line, "%u", (unsigned) L.s.steps);
	if (k < CC_NAME) name[k] = 0;		/* as much as fits on the line */
	sprintf(line, "%s, step %u", name, (unsigned) L.s.steps);
	for (;;) {
		loti_paint(loti_data("title.pbm"));
		gui_fill(0, 0, GUI_W - 1, 14, 1);
		big("Galtzagorriak");
		loti_sprite(0, 98, 29, 1, 1);
		if (old) {
			if (sel == 0) gui_fill(0, 49, 63, 56, 1);
			else gui_fill(64, 49, GUI_W - 1, 56, 1);
			gui_text(16, 50, "Continue", sel == 0);
			gui_text(78, 50, "New game", sel == 1);
			gui_center(58, sel == 0 ? line : "Overslept, once again", 0);
		} else {
			gui_fill(0, 49, GUI_W - 1, 56, 1);
			gui_center(50, "New game", 1);
			gui_center(58, "Loti has overslept", 0);
		}
		gui_flush();
		k = loti_key(KEY_OK | KEY_BACK, 0);
		if (k == KEY_BACK) { gui_close(); return 0; }
		if (k == KEY_LEFT || k == KEY_UP) sel = 0;
		if (old && (k == KEY_RIGHT || k == KEY_DOWN)) sel = 1;
		if (k != KEY_OK) continue;
		if (sel == 1) {
			if (loti_ask("Put this game away and|begin again?|< new game   > keep playing") != 1) continue;
			loti_new();
		}
		loti_scene(L.s.scene < CCS_SCENES ? L.s.scene : CCS_WALK);
	}
}
