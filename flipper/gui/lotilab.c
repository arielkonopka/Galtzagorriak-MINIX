/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotilab - Galtzagorriak: George's door in Hoza (scene of loti.h).  First its
 * lock of five bolts, then the laboratory (src/lib/galtzcity/labcore.h).
 */
#include "loti.h"
#include "labcore.h"
#include "says.h"

static View view;
static int hx, hy, left, step;

static void draw(void)
{
	int x, y;

	gui_clear();
	gui_title("The laboratory");
	for (y = 0; y < VIEW_H; y++)
		for (x = 0; x < VIEW_W; x++) loti_tile(view[y][x], 16 * x, 7 + 16 * y);
	loti_sprite(step, 8 * hx, 7 + 8 * hy, 1, left);
	loti_status();
	gui_flush();
}

/* A bolt that is in goes down into the sill. */
static void bolts(void)
{
	int i, n, x, out;

	gui_clear();
	gui_title("George's lock");
	gui_fill(4, 40, GUI_W - 5, 46, 1);
	for (i = 0; i < LAB_BOLTS; i++) {
		x = 12 + 23 * i;
		out = L.s.lock >> (LAB_BOLTS - 1 - i) & 1;
		gui_fill(x, 40, x + 10, 46, 0);
		gui_frame(x - 2, 12, x + 12, 26);
		gui_fill(x, out ? 9 : 22, x + 10, out ? 24 : 45, 1);
		for (n = 0; i == LAB_AT(L.s.lock) && n < 5; n++)	/* the cursor: an arrow */
			gui_fill(x + 5 - n, 49 + n, x + 5 + n, 49 + n, 1);
	}
	gui_text(1, 58, "Up out  Down in  OK open  Back", 0);
	gui_flush();
}

static void say(void (*under)(void), int n)
{
	char text[LOTI_TEXT];

	under();
	loti_say(n, text);
	loti_popup((char *) 0, text);
}

/* 1: the door is open. */
static int lock(void)
{
	int k, at, told = 0;

	if (LAB_AT(L.s.lock) >= LAB_BOLTS) L.s.lock = 0;
	if (L.s.lock == 0) say(bolts, SAY_LOCK);
	for (;;) {
		bolts();
		k = loti_key(KEY_OK | KEY_BACK, KEY_LEFT | KEY_RIGHT);
		at = LAB_AT(L.s.lock);
		if (k == KEY_BACK) return 0;
		if (k == KEY_LEFT && at > 0) L.s.lock -= 1 << 5;
		if (k == KEY_RIGHT && at < LAB_BOLTS - 1) L.s.lock += 1 << 5;
		if ((k == KEY_UP || k == KEY_DOWN) &&
		    !lab_bolt(&L.s.lock, LAB_BOLTS - 1 - at, k == KEY_UP) &&
		    !(L.s.lock >> (LAB_BOLTS - 1 - at) & 1) == (k == KEY_UP) && !told) {
			told = 1;
			say(bolts, SAY_LOCK_RATTLE);
		}
		if (k == KEY_OK) {
			if ((L.s.lock & LAB_OUT) == LAB_OUT) break;
			say(bolts, SAY_LOCK_SHUT);
		}
	}
	L.s.george |= CCY_LAB;
	say(bolts, SAY_LOCK_OPEN);
	return 1;
}

static void take(int bit, int n)
{
	if (L.s.george & bit) { say(draw, SAY_LAB_BARE); return; }
	L.s.george |= (uint8_t) bit;
	say(draw, n);
	lab_view(L.s.george & CCY_BLASTER, L.s.george & CCY_DEVICE, view);
}

int main(void)
{
	int k, dir, first;

	loti_start(LF_ART);
	if (L.p.poi != CC_GEORGE || !(L.s.george & CCY_OUT)) loti_scene(CCS_WALK);
	first = !(L.s.george & CCY_LAB);
	if (first && !lock()) loti_scene(CCS_WALK);
	lab_view(L.s.george & CCY_BLASTER, L.s.george & CCY_DEVICE, view);
	lab_enter(&hx, &hy);
	if (first) say(draw, SAY_LAB);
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
		k = lab_step(view, &hx, &hy, dir);
		if (k == LA_OUT) break;
		if (k == LA_BOARD) say(draw, SAY_LAB_BOARD);
		if (k == LA_JAR) say(draw, SAY_LAB_GULIK);
		if (k == LA_KETTLE) say(draw, SAY_LAB_KETTLE);
		if (k == LA_BLASTER) take(CCY_BLASTER, SAY_LAB_BLASTER);
		if (k == LA_DEVICE) take(CCY_DEVICE, SAY_LAB_DEVICE);
	}
	loti_scene(CCS_WALK);
	return 0;
}
