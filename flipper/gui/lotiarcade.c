/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotiarcade - Galtzagorriak: the Arcade Museum in Kolejowa and the telephone
 * beside it (scene of loti.h).  CcState.foe_hp says which: 1 is the telephone.
 *
 * In the museum is a table of Pong, the board of 1972 counter by counter
 * (src/lib/galtzcity/pongcore.h).  A game costs a gold coin.  Up and Down move
 * the left paddle, Back walks off; who has 11 points first has won.  The first
 * win brings something (arcadecore.h).
 */
#include <sys/types.h>
#include <sys/times.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "loti.h"
#include "arcadecore.h"
#include "says.h"
#include "view.h"

#define FIELDS	2			/* of 1/60 s, a clock tick each, to a picture */
#define MOST	4			/* and when it was held up */
/* Three columns of the board are a pixel here, and four lines. */
#define X(column)	(1 + (column) / 3)
#define Y(line)		(1 + (line) / 4)

static Pong pong;

static long now(void)
{
	struct tms t;

	return (long) times(&t);
}

static void score(int x, int n)
{
	int row, bits, y;

	if (n > 9) gui_vline(x - 7, 5, 12, 0);		/* its 1 is only a stroke */
	for (row = 0; row < 8; row++) {
		bits = pong_digit(n % 10, row);
		y = 5 + row;
		if (bits & 8) gui_pixel(x, y, 0);
		if (bits & 6) gui_hline(x + 1, x + 3, y, 0);
		if (bits & 1) gui_pixel(x + 4, y, 0);
	}
}

/* White on black, and no frame: the edge of the picture is where the ball turns. */
static void draw(int left, int right)
{
	int x, y;

	gui_fill(0, 0, GUI_W - 1, GUI_H - 1, 1);
	for (y = 1; y < GUI_H - 2; y += 2) gui_pixel(X(PONG_NET), y, 0);
	score(33, pong.score[0]);
	score(97, pong.score[1]);
	if (!pong.attract) {
		y = Y(left - PONG_TOP + 1);
		gui_fill(X(PONG_LEFT), y, X(PONG_LEFT) + 1, y + PONG_PADDLE / 4, 0);
		y = Y(right - PONG_TOP + 1);
		gui_fill(X(PONG_RIGHT), y, X(PONG_RIGHT) + 1, y + PONG_PADDLE / 4, 0);
		if (pong_ball(&pong, &x, &y)) gui_fill(X(x), Y(y), X(x) + 1, Y(y) + 1, 0);
	}
	gui_flush();
}

static void say(const char *title, int n)
{
	char text[LOTI_TEXT];

	loti_say(n, text);
	loti_popup(title, text);
}

static void play(void)
{
	ArcPaddle mine;
	ArcRival other;
	long last;
	int k, ms, due, dir, tap = 0, left = ARC_MIDDLE, right = ARC_MIDDLE, got = 0;

	L.s.coins--;
	loti_paid();
	L.s.seed += (uint32_t) now();
	LOTI_TOUCH(TOUCH_NOTHING);
	pong_on(&pong);
	pong_coin(&pong);
	arc_paddle(&mine);
	arc_rival(&other, (uint32_t) cc_roll(&L.s, 30000) * 65537);
	L.in.rep = 0;
	draw(left, right);
	last = now();
	for (;;) {
		ms = (int) ((last + FIELDS - now()) * 1000 / CLK_TCK);
		k = loti_wait(ms > 0 ? ms : 1);
		if (k == KEY_BACK) break;
		/* a press shorter than a picture still moves the paddle */
		if (k == KEY_UP) tap = -1;
		if (k == KEY_DOWN) tap = 1;
		if ((due = (int) (now() - last)) < FIELDS) continue;
		last += due;
		if (due > MOST) due = MOST;		/* it was held up: do not race */
		dir = (L.in.down & KEY_DOWN ? 1 : 0) - (L.in.down & KEY_UP ? 1 : 0);
		if (!(L.in.down & (KEY_UP | KEY_DOWN))) dir = tap;
		tap = 0;
		for (; due > 0 && !(got & PONG_OVER); due--) {
			right = arc_rival_turn(&other, &pong);
			left = arc_turn(&mine, dir);
			got = pong_field(&pong, left, right);
		}
		draw(left, right);
		if (got & PONG_OVER) break;
	}
	L.in.down = L.in.spoilt = 0;
	if (k == KEY_BACK) say("Pong", SAY_PONG_LEFT);
	else if (pong.score[0] < PONG_WINS) say("Game over", SAY_PONG_LOST);
	else say("Loti wins", arc_prize(&L.s) ? SAY_PONG_WON : SAY_PONG_AGAIN);
}

/* An ordinary one: the booth that flies is two places to the east.  The middle of its
 * picture, twice as large, and Loti before it. */
static void hears(int n)
{
	unsigned char b[2][32];
	int x, y;

	gui_clear();
	if (loti_bits(V_TELEPHONE, b[0]) && loti_bits(V_TELEPHONE + 1, b[1]))
		for (y = 0; y < 16; y++) for (x = 0; x < 16; x++)
			if (b[(y + 8) / 16][2 * ((y + 8) % 16) + x / 8] & 0x80 >> x % 8)
				gui_fill(32 + 2 * x, 2 * y, 33 + 2 * x, 2 * y + 1, 1);
	loti_sprite(0, 68, 0, 2, 1);
	say("A telephone", n);
}

/* First its tone, then somebody. */
static void telephone(void)
{
	struct tms t;

	hears(SAY_TEL_TONE);
	hears(SAY_TEL_1 + (int) ((unsigned long) (times(&t) + time((time_t *) 0)) % 4));
}

int main(void)
{
	enum { ITEMS = 3 };
	static const char *const item[ITEMS] = { "Play Pong: 1 gold coin", "How to play", "Back to the street" };
	char t[GUI_COLS + 1];
	int sel = 0, i, k;

	loti_start(LF_ART);
	if (L.s.foe_hp == 1) {
		telephone();
		loti_scene(CCS_WALK);
	}
	for (;;) {
		gui_clear();
		gui_title("Arcade Museum, Kolejowa");
		sprintf(t, "Gold coins %d", L.s.coins);
		gui_text(4, 11, t, 0);
		for (i = 0; i < ITEMS; i++) {
			if (i == sel) gui_fill(0, 21 + 9 * i, GUI_W - 1, 29 + 9 * i, 1);
			gui_text(4, 23 + 9 * i, item[i], i == sel);
		}
		gui_text(1, 58, "OK choose   Back", 0);
		gui_flush();
		LOTI_TOUCH_LIST(21, 9, ITEMS, GUI_W, &sel, 0, ITEMS, 1, "OK choose   Back");
		k = loti_key(KEY_OK | KEY_BACK, KEY_UP | KEY_DOWN);
		if (k == KEY_UP) sel = (sel + ITEMS - 1) % ITEMS;
		if (k == KEY_DOWN) sel = (sel + 1) % ITEMS;
		if (k == KEY_BACK || (k == KEY_OK && sel == 2)) loti_scene(CCS_WALK);
		if (k != KEY_OK) continue;
		if (sel == 1) say("Pong", SAY_PONG_RULES);
		else if (L.s.coins == 0) say("Pong", SAY_PONG_BROKE);
		else play();
	}
}
