/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotisphinx - Galtzagorriak: the restaurant by Plac Pieciu Rogow, where a
 * Sphinx asks one riddle a game (scene of loti.h, src/lib/galtzcity/sphinxcore.h).
 */
#include <string.h>
#include "loti.h"
#include "sphinxcore.h"
#include "says.h"

static View view;
static int hx, hy, left, step;

static void draw(void)
{
	int x, y;

	gui_clear();
	gui_title("Sphinx");
	for (y = 0; y < VIEW_H; y++)
		for (x = 0; x < VIEW_W; x++) loti_tile(SPHX_TILE(view[y][x]), 16 * x, 7 + 16 * y);
	loti_sprite(step, 8 * hx, 7 + 8 * hy, 1, left);
	loti_status();
	gui_flush();
}

static void say(int n)
{
	char text[LOTI_TEXT];

	draw();
	loti_say(n, text);
	loti_popup((char *) 0, text);
}

/* Answer n of the three in the line all. */
static const char *part(const char *all, int n, char *to)
{
	size_t k;

	while (n-- > 0 && strchr(all, '|')) all = strchr(all, '|') + 1;
	k = strcspn(all, "|");
	if (k > GUI_COLS - 4) k = GUI_COLS - 4;
	memcpy(to, all, k);
	to[k] = 0;
	return to;
}

/* Her question and three answers: the row Loti says, or -1. */
static int choose(int riddle)
{
	char asks[LOTI_TEXT], all[LOTI_TEXT], line[GUI_COLS + 1];
	int i, k, sel = 0;

	loti_say(SAY_RIDDLE1_ASKS + 3 * riddle, asks);
	loti_say(SAY_RIDDLE1_ANSWERS + 3 * riddle, all);
	for (;;) {
		gui_clear();
		gui_title("The Sphinx waits");
		loti_lines(9, asks);
		for (i = 0; i < SPHX_ANSWERS; i++) {
			if (i == sel) gui_fill(0, 32 + 8 * i, GUI_W - 1, 39 + 8 * i, 1);
			gui_text(4, 34 + 8 * i, part(all, sphinx_row(&L.s, i), line), i == sel);
		}
		gui_text(1, 58, "OK say it   Back think", 0);
		gui_flush();
		LOTI_TOUCH_LIST(32, 8, SPHX_ANSWERS, GUI_W, &sel, 0, SPHX_ANSWERS, 0, "OK say it   Back think");
		k = loti_key(KEY_OK | KEY_BACK, KEY_UP | KEY_DOWN);
		if (k == KEY_UP) sel = (sel + SPHX_ANSWERS - 1) % SPHX_ANSWERS;
		if (k == KEY_DOWN) sel = (sel + 1) % SPHX_ANSWERS;
		if (k == KEY_BACK) return -1;
		if (k == KEY_OK) return sel;
	}
}

static void talk(void)
{
	static int said;		/* she says two things in turn */
	int n;

	(void) loti_met(CCM_SPHINX);
	if (L.s.sphinx & CCR_OVER) {
		said ^= 1;
		say(said && L.s.sphinx & CCR_ORANGE ? SAY_SPHX_AFTER : SAY_SPHX_AFTER2);
		return;
	}
	if (!(L.s.sphinx & CCR_RIDDLE)) { say(SAY_SPHX_HELLO); say(SAY_SPHX_ONE); }
	n = sphinx_riddle(&L.s);
	say(SAY_RIDDLE1 + 3 * n);
	n = choose(n);
	LOTI_TOUCH(TOUCH_NOTHING);		/* the answers are gone */
	if (n < 0) say(SAY_SPHX_THINK);
	else if (!sphinx_answer(&L.s, n)) say(SAY_SPHX_WRONG);
	else { say(SAY_SPHX_RIGHT); say(SAY_SPHX_GIFT); say(SAY_SPHX_WEIGHT); }
}

int main(void)
{
	int k, dir;

	loti_start(LF_ART);
	if (L.p.poi != CC_SPHINX) loti_scene(CCS_WALK);
	sphinx_view(view);
	sphinx_enter(&hx, &hy);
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
		k = sphinx_step(view, &hx, &hy, dir);
		if (k == SX_OUT) break;
		if (k == SX_SPHINX) talk();
		if (k == SX_TABLE) say(SAY_SPHX_TABLE);
		if (k == SX_PALM) say(SAY_SPHX_PALM);
	}
	loti_scene(CCS_WALK);
	return 0;
}
