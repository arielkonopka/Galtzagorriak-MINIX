/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotihaunt - Galtzagorriak: an empty house by the stock exchange (scene of
 * loti.h).  The Ghost of Enterprise floats about and speaks; it does nothing
 * else, and its words run along the bottom line.  Under the bed lies a book.
 */
#include <string.h>
#include "loti.h"
#include "says.h"
#include "view.h"

#define TICK		50		/* ms; the words go WALKS pixels in it */
#define WALKS		2
#define FLOATS		12		/* ticks to its next half tile */
#define LEFTMOST	4		/* between the bed and the desk */
#define RIGHTMOST	10
#define SPEECH		(SAY_HAUNT_LAST - SAY_HAUNT_1 + 1)
#define LETTER		4		/* pixels */
#define GAP		"   *   "

/* In this View from OWN on: V_SPOOK and the tiles after it. */
#define OWN		0xF0
#define BED		(OWN + V_BED - V_SPOOK)
#define F		V_FLOOR
static View room = {
	{ BED, BED + 1, F, F, F, F, V_DESK, V_DESK2 },
	{ F, F, F, F, F, F, F, F },
	{ V_BRICK, F, F, F, F, F, F, V_BRICK } };	/* the way out is below */

static int hx = 11, hy = 2 * VIEW_H - 2, left, step;
static int gx = 6, goes = 1;		/* the ghost */
static int line, spoken;		/* the line that comes after those in words */
static char words[2 * LOTI_TEXT + 2 * sizeof GAP];
static int first, shift;		/* letters of the first line there, and how far it is */

/* Put one more line behind the others. */
static void more(void)
{
	char text[LOTI_TEXT], *t;
	int n;

	if (L.s.haunt & CCG_BOOK && spoken < 2) n = SAY_HAUNT_GONE + spoken;
	else { n = SAY_HAUNT_1 + line; line = (line + 1) % SPEECH; }
	spoken++;
	loti_say(n, text);
	for (t = text; *t; t++) if (*t == '|') *t = ' ';
	strcat(strcat(words, text), GAP);
}

static void speak(int again)
{
	words[0] = 0;
	spoken = again ? 2 : 0;
	more();
	first = (int) strlen(words);
	more();
	shift = -GUI_W / 3;
}

/* The words go on; 0: it has said all it has, and draws a breath. */
static int run(void)
{
	shift += WALKS;
	if (shift >= first * LETTER) {
		if (spoken > SPEECH + 2) return 0;
		shift -= first * LETTER;
		memmove(words, words + first, strlen(words + first) + 1);
		first = (int) strlen(words);
		more();
	}
	return 1;
}

static void below(int speaks)
{
	int skip = shift > 0 ? shift / LETTER : 0;

	if (!speaks) { loti_status(); return; }
	gui_fill(0, 56, GUI_W - 1, GUI_H - 1, 0);
	gui_text(skip * LETTER - shift, 57, words + skip, 0);
}

static void draw(int speaks)
{
	int x, y, t;

	gui_clear();
	gui_title("The Ghost of Enterprise");
	for (y = 0; y < VIEW_H; y++) for (x = 0; x < VIEW_W; x++) {
		t = room[y][x];
		loti_tile(t >= OWN ? V_SPOOK + t - OWN : t, 16 * x, 7 + 16 * y);
	}
	loti_tile(goes > 0 ? V_SPOOK2 : V_SPOOK, 8 * gx, 14 + (gx & 1));
	loti_sprite(step, 8 * hx, 7 + 8 * hy, 1, left);
	below(speaks);
	gui_flush();
}

static void bed(void)
{
	char text[LOTI_TEXT];

	if (L.s.haunt & CCG_BOOK) loti_say(SAY_BED_EMPTY, text);
	else {
		loti_say(SAY_BED, text);
		if (loti_ask(text) != 1) return;
		L.s.haunt |= CCG_BOOK;
		loti_say(SAY_BED_BOOK, text);
		speak(0);
	}
	loti_popup((char *) 0, text);
}

/* Something at x, y, or beside it: what he walks into. */
static int meets(int x, int y)
{
	int a = room[(y + 1) / 2][x / 2], b = room[(y + 1) / 2][(x + 1) / 2];

	return a >= BED || b >= BED ? 1 : a == V_DESK || b == V_DESK || a == V_DESK2 ? 2 : 0;
}

static void lease(void)
{
	char text[LOTI_TEXT];

	loti_say(SAY_CONTRACT, text);
	loti_popup((char *) 0, text);
}

int main(void)
{
	int k, dir, x, y, ticks = 0, speaks = 1;

	loti_start(LF_ART);
	if (L.p.poi != CC_HAUNT) loti_scene(CCS_WALK);
	(void) loti_met(CCM_HAUNT);
	line = (int) (L.s.steps % SPEECH);	/* it does not begin the same each time */
	speak(0);
	draw(1);
	for (;;) {
		k = loti_rest(KEY_BACK, KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT, speaks ? TICK : -1);
		if (k == KEY_BACK) break;
		dir = k == KEY_UP ? CC_N : k == KEY_RIGHT ? CC_E :
		      k == KEY_DOWN ? CC_S : k == KEY_LEFT ? CC_W : -1;
		if (dir < 0) {
			if (!speaks) continue;
			speaks = run();
			if (++ticks % FLOATS == 0) {
				gx += goes;
				if (gx <= LEFTMOST || gx >= RIGHTMOST) goes = -goes;
				draw(speaks);
				continue;
			}
			below(speaks);
			gui_flush();
			continue;
		}
		if (!speaks) { speaks = 1; speak(1); }
		if (dir == CC_W) left = 1;
		if (dir == CC_E) left = 0;
		step ^= 1;
		x = hx + (dir == CC_E) - (dir == CC_W);
		y = hy + (dir == CC_S) - (dir == CC_N);
		if (y > 2 * VIEW_H - 2) break;
		if (view_free(room, x, y)) { hx = x; hy = y; }
		else if (x >= 0 && x <= 2 * VIEW_W - 2 && y >= 0) {
			k = meets(x, y);
			if (k == 1) bed();
			if (k == 2) lease();
		}
		draw(speaks);
	}
	loti_scene(CCS_WALK);
	return 0;
}
