/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotihall - Galtzagorriak: inside the Main Building of the Politechnika
 * (scene of loti.h, floors in src/lib/galtzcity/hallcore.h).  Who sits at the
 * desk in the cellar is a piece pinned to the place, as in the street: here
 * it is called with PT_DESK in thing.
 */
#include <string.h>
#include "loti.h"
#include "hallcore.h"
#include "says.h"

static uint32_t room[PIECE_MOST / 4];	/* the one buffer for pieces */
static Piece piece;
static View view;
static int deck = HALL_MAIN, hx, hy, left, step, off;

static void draw(void)
{
	static const char *const name[HALL_FLOORS] = { "The cellar", "Main Building", "The gallery" };
	int x, y;

	gui_clear();
	gui_title(name[deck]);
	if (deck == HALL_CELLAR) loti_tile(off ? V_ALIEN_OFF : V_ALIEN, 72, 7);
	for (y = 0; y < VIEW_H; y++)
		for (x = 0; x < VIEW_W; x++)
			if (deck != HALL_CELLAR || y || x < 4 || x > 5)
				loti_tile(view[y][x], 16 * x, 7 + 16 * y);
	loti_sprite(step, 8 * hx, 7 + 8 * hy, 1, left);
	loti_status();
	gui_flush();
}

static void say(int n)
{
	char text[LOTI_TEXT];

	draw();
	loti_say(n, text);
	if (text[0]) loti_popup((char *) 0, text);
}

/* Something happens at the desk. */
static void desk(int event)
{
	char text[LOTI_TEXT];
	PieceEnv e;

	(void) loti_met(CCM_ALIEN);
	memset(&e, 0, sizeof e);
	e.s = &L.s; e.roll = cc_roll;
	e.event = (uint8_t) event; e.thing = PT_DESK;
	piece_place(&L.f, &piece, &e, L.s.place);
	if (e.what & PW_ASK) {
		loti_say(e.say, text);
		e.arg = (uint8_t) loti_ask(text);
		e.what = e.say = 0;
		if (e.arg) piece_place(&L.f, &piece, &e, L.s.place);
	}
	off = e.what & PW_PASS;		/* he does not work */
	if (e.say) say(e.say);
}

int main(void)
{
	int k, dir, fresh = 0;		/* just off a stair: a held key does not take it back */

	loti_start(LF_ART | LF_PIECES);
	if (L.p.poi != CC_ALIEN) loti_scene(CCS_WALK);
	piece.code = (uint8_t *) room;
	piece.room = sizeof room;
	hall_view(deck, view);
	hall_enter(HA_OUT, &hx, &hy);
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
		k = hall_step(deck, view, &hx, &hy, dir);
		if (k == HA_OUT) break;
		if (k == HA_ON) fresh = 0;
		else if ((k == HA_UP || k == HA_DOWN) && !fresh) {
			fresh = 1;
			deck += k == HA_UP ? 1 : -1;
			hall_view(deck, view);
			hall_enter(k, &hx, &hy);
			if (deck == HALL_CELLAR) desk(PE_ENTER);
		} else if (k == HA_DESK) desk(PE_THING);
		else if (k == HA_DEAN) say(SAY_DEAN);
		else if (k == HA_RAIL) say(SAY_AULA);
	}
	loti_scene(CCS_WALK);
	return 0;
}
