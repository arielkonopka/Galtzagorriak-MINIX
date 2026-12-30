/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotipin - Galtzagorriak: the Pinball Museum in Kolejowa (scene of loti.h).
 * A game costs a gold coin.  Left and Right are the flippers, Up nudges the
 * table, Back walks off.  The table (src/lib/galtzcity/pincore.h) is taller
 * than the screen, which follows the ball.  The nerd of the Bat Pit has lost a coin to
 * it: Loti may play for that one three times, and the table keeps it.
 */
#include <sys/types.h>
#include <sys/times.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "loti.h"
#include "pincore.h"
#include "says.h"

static Pin1 pin;
static int top;				/* the table's row at the top of the screen */

static long now(void)
{
	struct tms t;

	return (long) times(&t);
}

static void line(int x0, int y0, int x1, int y1)
{
	int dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y1 - y0 : y0 - y1;
	int n = dx > dy ? dx : dy, i;

	for (i = 0; i <= n; i++)
		gui_pixel(x0 + (x1 - x0) * i / (n ? n : 1), y0 + (y1 - y0) * i / (n ? n : 1) - top, 1);
}

static void ring(int x, int y, int r)
{
	int a, b, d;

	for (b = -r; b <= r; b++)
		for (a = -r; a <= r; a++) {
			d = a * a + b * b;
			if ((d <= r * r + 1 && d > (r - 1) * (r - 1)) || d <= 4)
				gui_pixel(x + a, y + b - top, 1);
		}
}

static unsigned best(void)
{
	return 10U * (L.s.best[0] | (unsigned) L.s.best[1] << 8);
}

static void draw(void)
{
	static const char eris[] = "ERIS!";
	char t[12];
	PinDot a, b;
	int i, x = (int) (pin.x / PIN_ONE), y = (int) (pin.y / PIN_ONE);

	/* the ball stays in the middle; the ends of the table stop it */
	top = y - GUI_H / 2;
	if (top < 0) top = 0;
	if (top > PIN_H - GUI_H) top = PIN_H - GUI_H;
	gui_clear();
	for (i = 0; i < PIN_WALLS; i++)
		line(pin_wall[i][0].x, pin_wall[i][0].y, pin_wall[i][1].x, pin_wall[i][1].y);
	for (i = 0; i < PIN_BUMPERS; i++) ring(pin_bumper[i].x, pin_bumper[i].y, PIN_BUMPER_R);
	t[1] = 0;
	for (i = 0; i < PIN_LETTERS; i++) {
		t[0] = eris[i];
		if (PIN_LETTER_Y - 3 - top > -7)
			gui_text(PIN_LETTER_X(i) - 2, PIN_LETTER_Y - 3 - top, t, pin.letters >> i & 1);
	}
	for (i = 0; i < 2; i++) {
		pin_flipper(&pin, i, &a, &b);
		line(a.x, a.y, b.x, b.y);
		line(a.x, a.y + 1, b.x, b.y + 1);
	}
	for (i = -PIN_R; i <= PIN_R; i++) {
		static const signed char w[PIN_R + 1] = { 3, 3, 2, 1 };
		int k = w[i < 0 ? -i : i];

		gui_hline(x - k, x + k, y + i - top, 1);
	}
	/* the board beside it */
	gui_fill(PIN_W, 0, GUI_W - 1, GUI_H - 1, 0);
	gui_vline(PIN_W, 0, GUI_H - 1, 1);
	gui_text(PIN_W + 3, 1, "SCORE", 0);
	sprintf(t, "%lu", (unsigned long) pin.score); gui_text(PIN_W + 3, 8, t, 0);
	gui_text(PIN_W + 3, 18, "BEST", 0);
	sprintf(t, "%u", best()); gui_text(PIN_W + 3, 25, t, 0);
	gui_text(PIN_W + 3, 35, "BALLS", 0);
	for (i = 0; i < pin.balls; i++) gui_fill(PIN_W + 4 + 6 * i, 43, PIN_W + 7 + 6 * i, 46, 1);
	sprintf(t, "nudge %d", pin.nudges); gui_text(PIN_W + 3, 56, t, 0);
	gui_flush();
}

static void say(int n)
{
	char text[LOTI_TEXT];

	loti_say(n, text);
	loti_popup("Pinball Museum", text);
}

static void play(void)
{
	char t[LOTI_TEXT];
	long next;
	const long tick = (CLK_TCK * PIN_MS + 500) / 1000;
	int k, ms, got, pay, tap = 0, held;

	L.s.coins--;
	L.s.seed += (uint32_t) now();
	LOTI_TOUCH(TOUCH_NOTHING);
	pin_new(&pin, (uint32_t) cc_roll(&L.s, 30000) * 65537);
	pin.balls = (uint8_t) (pin.balls + (CC_NERD(&L.s) == CCN_LOST));	/* the nerd's spare one */
	L.in.rep = 0;
	next = now();
	draw();
	for (;;) {
		ms = (int) ((next - now()) * 1000 / CLK_TCK);
		k = loti_wait(ms > 0 ? ms : 1);
		if (k == KEY_BACK) break;
		if (k == KEY_UP) pin_nudge(&pin);
		/* a press shorter than a tick still lifts a flipper */
		if (k == KEY_LEFT) tap |= PIN_LEFT;
		if (k == KEY_RIGHT) tap |= PIN_RIGHT;
		if (now() < next) continue;
		held = tap | (L.in.down & KEY_LEFT ? PIN_LEFT : 0) | (L.in.down & KEY_RIGHT ? PIN_RIGHT : 0);
		tap = 0;
		got = pin_tick(&pin, held);
		next += tick;
		if (now() - next > CLK_TCK / 4) next = now();	/* it was held up: do not race */
		if (got & PIN_OVER) break;
		draw();
		if (got & PIN_ERIS) { say(SAY_PIN_ERIS); next = now(); }
	}
	L.in.down = L.in.spoilt = 0;
	if (pin.score > best()) {
		uint32_t n = pin.score / 10 > 0xFFFF ? 0xFFFF : pin.score / 10;

		L.s.best[0] = (uint8_t) n; L.s.best[1] = (uint8_t) (n >> 8);
	}
	pay = pin_pay(&pin);
	L.s.coins = (uint8_t) (L.s.coins + pay > 255 ? 255 : L.s.coins + pay);
	sprintf(t, "%lu points: %d gold coin%s.|One for every %d points,|%d at most.",
		(unsigned long) pin.score, pay, pay == 1 ? "" : "s", PIN_COIN, PIN_COINS);
	loti_popup("Game over", t);
	k = CC_NERD(&L.s);
	if (k >= CCN_COIN && k < CCN_TOLD) {
		cc_nerd(&L.s, k + 1);
		draw();
		say(SAY_NERD_PIN_1 + k - CCN_COIN);
	}
}

int main(void)
{
	enum { ITEMS = 3 };
	static const char *const item[ITEMS] = { "Play: 1 gold coin", "How to play", "Back to the street" };
	char t[GUI_COLS + 1];
	int sel = 0, i, k;

	loti_start(0);
	for (;;) {
		gui_clear();
		gui_title("Pinball Museum, Kolejowa");
		sprintf(t, "Gold coins %-7dBest %u", L.s.coins, best());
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
		if (sel == 1) say(CC_NERD(&L.s) == CCN_LOST ? SAY_PIN_FOUR : SAY_PIN_RULES);
		else if (L.s.coins == 0) say(SAY_PIN_BROKE);
		else play();
	}
}
