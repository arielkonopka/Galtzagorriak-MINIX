/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotiparl - Galtzagorriak: the Animal Parliament by the Zoo (scene of loti.h,
 * the chamber and who sits there in src/lib/galtzcity/parlcore.h).
 */
#include "loti.h"
#include "parlcore.h"
#include "says.h"

static View view;
static int room = PARL_BACK, hx, hy, left, step;

static void draw(void)
{
	int x, y;

	gui_clear();
	gui_title("The Animal Parliament");
	for (y = 0; y < VIEW_H; y++)
		for (x = 0; x < VIEW_W; x++) loti_tile(view[y][x], 16 * x, 7 + 16 * y);
	loti_sprite(step, 8 * hx, 7 + 8 * hy, 1, left);
	loti_status();
	gui_flush();
}

static void talk(int who)
{
	uint16_t say[PARL_SAYS];
	char text[LOTI_TEXT];
	const char *name = (char *) 0;	/* a bench has none */
	int i, ask, answer = 0;

	if (who <= PR_HIPPO) name = loti_met(CCM_TUPTUS + who - PR_TUPTUS);
	do {
		ask = parl_talk(&L.s, who, answer, say);
		parl_view(&L.s, room, view);
		for (i = 0; i < PARL_SAYS && say[i]; i++) {
			draw();
			loti_say(say[i], text);
			if (ask && (i == PARL_SAYS - 1 || !say[i + 1])) answer = loti_asks(name, text);
			else loti_popup(name, text);
		}
	} while (ask && answer);
}

int main(void)
{
	int k, dir;

	loti_start(LF_ART);
	if (L.p.poi != CC_PARL) loti_scene(CCS_WALK);
	parl_view(&L.s, room, view);
	hx = 7; hy = 2 * VIEW_H - 2;
	for (;;) {
		draw();
		k = loti_key(KEY_BACK, KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT);
		if (k == KEY_BACK) break;
		dir = k == KEY_UP ? CC_N : k == KEY_RIGHT ? CC_E :
		      k == KEY_DOWN ? CC_S : k == KEY_LEFT ? CC_W : -1;
		if (dir < 0) continue;
		if (dir == CC_W) left = 1;
		if (dir == CC_E) left = 0;
		step ^= 1;
		k = parl_step(room, view, &hx, &hy, dir);
		if (k == PR_OUT) break;
		if (k == PR_FRONT || k == PR_BACK) {
			room = k == PR_FRONT ? PARL_FRONT : PARL_BACK;
			parl_view(&L.s, room, view);
			parl_enter((const uint8_t (*)[VIEW_W]) view, room, &hx, &hy);
		} else if (k >= PR_TUPTUS) talk(k);
	}
	loti_scene(CCS_WALK);
	return 0;
}
