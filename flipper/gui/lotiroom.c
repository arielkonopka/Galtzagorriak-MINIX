/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotiroom - Galtzagorriak: a hall with a chequered floor (scene of loti.h).
 * In the Royal Castle it is the mad chess knight's, in the palace there is a
 * dance; the place Loti is in says which (src/lib/galtzcity/roomcore.h).  Who has
 * passed the knight is asked for a horseshoe at the way out, and later at the gate.
 */
#include <stdio.h>
#include <string.h>
#include "loti.h"
#include "roomcore.h"
#include "says.h"

#define CELL	14
#define TOP	8

enum { P_LOTI, P_STEPS, P_KNIGHT, P_DUMMY, P_DANCER, PICS };
static unsigned char pic[PICS][64];
static Room room;
static int dance, step;

static void say(const char *title, int n)
{
	char text[LOTI_TEXT];

	loti_say(n, text);
	loti_popup(title, text);
}

static void put(int p, int x, int y)
{
	loti_figure(pic[p], 1 + CELL * x - 1, TOP + CELL * y - 1);
}

static void draw(void)
{
	char t[GUI_COLS + 1];
	int x, y, i, j;

	gui_clear();
	if (dance) strcpy(t, "The dance");
	else sprintf(t, "Life %d/%d  %s", L.s.hp, L.s.hpmax,
		     room.turn == 4 ? "HE FOAMS: 2 LEAPS" : "The mad knight");
	gui_title(t);
	for (y = 0; y < ROOM_H; y++)
		for (x = 0; x < ROOM_W; x++) {
			if ((x + y) & 1)	/* a dark square, thin enough to stand on */
				for (j = 0; j < CELL; j += 2)
					for (i = j / 2 % 2 * 2; i < CELL; i += 4)
						gui_pixel(1 + CELL * x + i, TOP + CELL * y + j, 1);
			if (!dance && room_leaps(&room, x, y))	/* he can be here next */
				gui_frame(1 + CELL * x + 4, TOP + CELL * y + 4,
					  1 + CELL * x + 9, TOP + CELL * y + 9);
		}
	if (dance) gui_fill(0, TOP, 0, GUI_H - 1, 1);
	else {
		gui_vline(GUI_W - 1, TOP, GUI_H - 1, 1);
		gui_fill(GUI_W - 2, TOP, GUI_W - 1, TOP + CELL * room.door, 1);
		gui_fill(GUI_W - 2, TOP + CELL * (room.door + 1), GUI_W - 1, GUI_H - 1, 1);
		gui_vline(GUI_W - 1, TOP + CELL * room.door + 1, TOP + CELL * (room.door + 1) - 1, 0);
	}
	if (dance) for (i = 0; i < ROOM_WHO; i++)
		put(i < ROOM_DUMMIES ? P_DUMMY : P_DANCER, room.wx[i], room.wy[i]);
	else put(P_KNIGHT, room.kx, room.ky);
	put(step ? P_STEPS : P_LOTI, room.x, room.y);
	gui_flush();
}

/* The next turn's direction, ROOM_WAIT, or 9 to leave. */
static int turn(void)
{
	int k = loti_key(KEY_OK | KEY_BACK, KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT);

	step ^= 1;
	return k == KEY_BACK ? 9 : k == KEY_UP ? CC_N : k == KEY_RIGHT ? CC_E :
	       k == KEY_DOWN ? CC_S : k == KEY_LEFT ? CC_W : ROOM_WAIT;
}

/* The knight has one foot, and it is cold. */
static void shoe(void)
{
	static const char who[] = "The mad knight";
	char text[LOTI_TEXT];

	draw();
	switch (CC_SHOD(&L.s)) {
	case 0:
		say(who, SAY_SHOE_ASKS);
		draw();
		say(who, SAY_SHOE_ASKS_2);
		draw();
		loti_say(SAY_SHOE_ASK, text);
		if (loti_asks(who, text) != 1) { say(who, SAY_SHOE_NO); return; }
		cc_shoe_job(&L.s);
		break;
	case CCK_WANTS: say(who, SAY_SHOE_WAITS); break;
	case CCK_BOUGHT:
		cc_shoe_put(&L.s);
		say(who, SAY_SHOE_PUT);
		draw();
		say("Horseshoes", SAY_SHOE_LUCK);
		break;
	default: say(who, SAY_KNIGHT_BOWS);
	}
}

static void castle(void)
{
	int dir;

	(void) loti_met(CCM_KNIGHT);
	if (L.s.quest & CCQ_DIPLOMA) { shoe(); return; }
	draw();
	say("Zamek Krolewski", SAY_KNIGHT_RULES);
	for (;;) {
		draw();
		if ((dir = turn()) == 9) return;
		switch (room_flee(&room, dir)) {
		case RM_OUT:
			L.s.quest |= CCQ_DIPLOMA;
			say("The next chamber", SAY_DIPLOMA);
			shoe();
			return;
		case RM_HIT:
			draw();
			L.s.hp = (uint8_t) (L.s.hp > 4 || L.s.immortal ? (L.s.hp > 4 ? L.s.hp - 4 : 1) : 0);
			if (L.s.hp == 0) {
				cc_home(&L.s, &L.w);
				L.s.tale = CCT_DOWN;
				loti_scene(CCS_TALE);
			}
			say("A hoof! 4 life lost", SAY_KNIGHT_HITS);
			room_again(&room);
		}
	}
}

static void ball(void)
{
	int dir;

	for (;;) {
		draw();
		if ((dir = turn()) == 9) return;
		switch (room_walk(&room, dir)) {
		case RM_OUT: return;
		case RM_DUMMY: draw(); say("A mannequin", SAY_DUMMY); break;
		case RM_DANCER: draw(); say("A dancer", SAY_DANCER); break;
		case RM_WOMAN:
			(void) loti_met(CCM_DUMMY);
			draw();
			if (L.s.quest & (CCQ_GUM | CCQ_FOX)) { say("The woman", SAY_WOMAN_AGAIN); break; }
			L.s.quest |= CCQ_GUM;
			say("A mannequin?", SAY_WOMAN);
		}
	}
}

int main(void)
{
	static const uint8_t who[PICS] = { 0, 1, SPRITE_KNIGHT, SPRITE_KNIGHT + 1, SPRITE_BEINGS + 3 };
	int i;

	loti_start(LF_ART);
	dance = L.p.poi == CC_PALACE;
	/* only from the two halls, and only when they are open */
	if (!dance && L.p.poi != CC_CASTLE) loti_scene(CCS_WALK);
	for (i = 0; i < PICS; i++) loti_picture(who[i], pic[i]);
	if (dance) {
		room_dance(&room, (uint32_t) cc_roll(&L.s, 30000) * 65537);
		ball();
	} else {
		room_knight(&room, (uint32_t) cc_roll(&L.s, 30000) * 65537);
		castle();
	}
	loti_scene(CCS_WALK);
	return 0;
}
