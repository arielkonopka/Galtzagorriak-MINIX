/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotihaunt - Galtzagorriak: an empty house by the stock exchange (scene of
 * loti.h).  The Spirit of Enterprise floats about and speaks; it does nothing
 * else.  Its words stand on the bottom line, a row after the other: text that
 * runs leaves a trail on the Flipper's LCD and cannot be read (the user's
 * device test 2027-01-02).  Under the bed lies a book.
 */
#include <string.h>
#include "loti.h"
#include "says.h"
#include "view.h"

#define TICK		50		/* ms */
#define READ(n)		(14 + (n) * 6 / 5)	/* ticks a row of n letters stands */
#define BREAK		3		/* ticks the line is empty, so that the old row is gone */
#define BREATH		14		/* the same after a whole saying */
#define FLOATS		12		/* ticks to its next half tile */
#define LEFTMOST	4		/* between the bed and the desk */
#define RIGHTMOST	10
#define SPEECH		(SAY_HAUNT_LAST - SAY_HAUNT_1 + 1)

/* In this View from OWN on: V_SPOOK and the tiles after it. */
#define OWN		0xF0
#define BED		(OWN + V_BED - V_SPOOK)
#define F		V_FLOOR
static View room = {
	{ BED, BED + 1, F, F, F, F, V_DESK, V_DESK2 },
	{ F, F, F, F, F, F, F, F },
	{ V_BRICK, F, F, F, F, F, F, V_BRICK } };	/* the way out is below */

static int hx = 11, hy = 2 * VIEW_H - 2, left, step;
static int gx = 6, goes = 1;		/* the spirit */
static int line, spoken;		/* the line that comes after those in words */
static char words[LOTI_TEXT];
static char *row, *next = words;	/* the row on the line (0: none), and the one after it */
static int hold;			/* ticks until that */

static void speak(int again)
{
	spoken = !again && L.s.haunt & CCG_BOOK ? 0 : 2;
	words[0] = 0;
	next = words;
	row = 0;
	hold = BREAK;
}

/* A tick goes by; 0: it has said all it has, and draws a breath, 1: nothing
 * to draw, 2: another line. */
static int run(void)
{
	if (--hold > 0) return 1;
	if (row) {
		row = 0;
		hold = *next ? BREAK : BREATH;
		return 2;
	}
	if (!*next) {
		if (spoken >= SPEECH + 2) return 0;
		if (spoken < 2) loti_say(SAY_HAUNT_GONE + spoken, words);
		else { loti_say(SAY_HAUNT_1 + line, words); line = (line + 1) % SPEECH; }
		spoken++;
		next = words;
	}
	for (row = next; *next && *next != '|'; next++) ;
	hold = READ((int) (next - row));
	if (*next) *next++ = 0;
	return 2;
}

static void below(int speaks)
{
	if (!speaks) { loti_status(); return; }
	gui_fill(0, 56, GUI_W - 1, GUI_H - 1, 0);
	if (row) gui_center(57, row, 0);
}

static void draw(int speaks)
{
	int x, y, t;

	gui_clear();
	gui_title("The Spirit of Enterprise");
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
			if (speaks == 1) continue;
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
