/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotibooth - Galtzagorriak: a phone booth (scene of loti.h).  The first one
 * takes Loti up among the stars and back.  From then on they are a net: from any
 * booth he can fly, for a point of magic, to any other he has been in.
 */
#include <string.h>
#include "loti.h"
#include "says.h"

#define ROWS		5
#define FRAME		70		/* ms */
#define SLOW		280		/* and while it hangs there */
#define ROUNDS		6		/* it moves there for about half a minute */
#define RISE		18		/* frames up, and as many down */
#define FLIGHT		(RISE + 22 + RISE)
#define STARS		9

static unsigned char him[64];

static void tell(int n)
{
	char text[LOTI_TEXT];

	loti_say(n, text);
	loti_popup("Phone booth", text);
}

/* The booth, 24 x 38 from x, y, with him in it, white on the dark. */
static void booth(int x, int y)
{
	int i;

	gui_fill(x, y + 2, x + 23, y + 37, 0);
	gui_fill(x + 3, y, x + 20, y + 1, 0);
	gui_fill(x + 2, y + 3, x + 21, y + 9, 1);
	gui_text(x + 6, y + 4, "TEL", 1);
	gui_frame(x + 2, y + 11, x + 21, y + 35);
	loti_figure(him, x + 4, y + 19);
	for (i = 0; i < 2; i++) gui_pixel(x + 18 + i, y + 16, 1);	/* the receiver */
	gui_vline(x + 19, y + 14, y + 18, 1);
}

/* Up among the stars and down again.  stay: it hangs there until a button. */
static void flight(int stay)
{
	static const unsigned char star[STARS][2] = { { 9, 12 }, { 26, 47 }, { 38, 5 }, { 47, 33 },
		{ 84, 19 }, { 93, 55 }, { 104, 8 }, { 113, 37 }, { 121, 24 } };
	int t, i, k, y, up, rounds = 0;

	(void) loti_picture(0, him);
	LOTI_TOUCH(TOUCH_OK);
	loti_settle();
	for (t = 0; t < FLIGHT; t++) {
		up = t < RISE ? t : t < FLIGHT - RISE ? RISE : FLIGHT - 1 - t;
		gui_fill(0, 0, GUI_W - 1, GUI_H - 1, 1);
		for (i = 0; i < STARS; i++) {		/* they pass by, and one or two blink */
			y = (star[i][1] + up / 2) % GUI_H;
			if ((t / 3 + i) % 7) gui_pixel(star[i][0], y, 0);
			if (i % 4 == 0) { gui_pixel(star[i][0] + 1, y, 0); gui_pixel(star[i][0], y + 1, 0); }
		}
		y = GUI_H - up * (GUI_H - 13) / RISE;
		if (up == RISE) y += t / 5 & 1;		/* it hangs there */
		booth(52, y);
		if (stay && up == RISE) gui_center(58, "OK back", 1);
		gui_flush();
		if (stay && rounds == ROUNDS && up == RISE) {	/* and then nothing wakes the processor */
			(void) loti_key(KEY_OK | KEY_BACK | KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT, 0);
			k = 1;
		} else k = loti_wait(stay && up == RISE ? SLOW : FRAME);
		if (!stay && k) break;			/* he has seen it before */
		if (stay && t < FLIGHT - RISE - 1) {
			if (k) t = t < RISE ? RISE - 1 : FLIGHT - RISE - 1;
			else if (t == FLIGHT - RISE - 2) { t = RISE; rounds++; }
		}
	}
	loti_settle();
}

/* The booths he has been in but this one; row 0 is the sky.  The row, -1: Back. */
static int choose(int here, int *known, int n)
{
	char name[LOTI_TEXT];
	int sel = 0, top = 0, i, k;

	(void) here;
	for (;;) {
		if (sel < top) top = sel;
		if (sel >= top + ROWS) top = sel - ROWS + 1;
		gui_clear();
		gui_title("Phone booth");
		for (i = 0; i < ROWS && top + i <= n; i++) {
			loti_say(top + i ? SAY_BOOTH_1 + known[top + i - 1] : SAY_BOOTH_SKY, name);
			if (top + i == sel) gui_fill(0, 11 + 8 * i, GUI_W - 1, 18 + 8 * i, 1);
			gui_text(3, 12 + 8 * i, name, top + i == sel);
		}
		gui_text(1, 58, sel ? "OK fly, 1 magic   Back" : "OK fly   Back", 0);
		gui_flush();
		LOTI_TOUCH_LIST(11, 8, ROWS, GUI_W, &sel, top, n + 1, 0, sel ? "OK fly, 1 magic   Back" : "OK fly   Back");
		k = loti_key(KEY_OK | KEY_BACK, KEY_UP | KEY_DOWN);
		if (k == KEY_BACK) return -1;
		if (k == KEY_OK) return sel;
		if (k == KEY_UP) sel = (sel + n) % (n + 1);
		if (k == KEY_DOWN) sel = (sel + 1) % (n + 1);
	}
}

int main(void)
{
	int known[CC_BOOTHS], n = 0, i, here, k;

	loti_start(LF_ART);
	here = cc_booth(L.s.place);
	if (here < 0) loti_scene(CCS_WALK);
	for (i = 0; i < CC_BOOTHS; i++)
		if (i != here && L.s.booths[i / 8] >> i % 8 & 1) known[n++] = i;
	i = L.s.booths[0] | L.s.booths[1];
	L.s.booths[here / 8] |= (uint8_t) (1 << here % 8);
	if (i == 0) {
		L.s.tale = CCT_STARS;
		flight(1);
	} else {
		k = choose(here, known, n);
		if (k == 0) { L.s.tale = CCT_STARS; flight(1); }
		if (k > 0 && !L.s.mp) tell(SAY_BOOTH_POOR);
		else if (k > 0) {
			L.s.mp--;
			L.s.place = L.s.from = (uint16_t) cc_booth_at(known[k - 1]);
			cc_moved(&L.s);
			flight(0);
		}
	}
	loti_scene(CCS_WALK);
	return 0;
}
