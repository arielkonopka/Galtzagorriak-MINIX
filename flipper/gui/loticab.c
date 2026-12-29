/* SPDX-License-Identifier: GPL-3.0-or-later
 * loticab - Galtzagorriak: inside the saucer in the sewer (scene of loti.h, the
 * room in src/lib/galtzcity/cabcore.h).  It is a cab.  Its passenger has waited
 * for the driver since before there was a Warsaw, for the meter is running.
 */
#include "loti.h"
#include "cabcore.h"
#include "says.h"

static View view;
static int hx, hy, left, step;

static void draw(void)
{
	int x, y;

	gui_clear();
	gui_title("The cab");
	for (y = 0; y < VIEW_H; y++)
		for (x = 0; x < VIEW_W; x++) loti_tile(view[y][x], 16 * x, 7 + 16 * y);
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

static int asks(int n)
{
	char text[LOTI_TEXT];

	draw();
	loti_say(n, text);
	return loti_ask(text);
}

static void passenger(void)
{
	(void) loti_met(CCM_FARE);
	if (L.s.fare < CC_PAID - 1) { say(SAY_FARE + L.s.fare++); return; }
	if (L.s.dollars == 0) { say(SAY_FARE_BROKE); return; }
	if (asks(SAY_FARE_ASKS) != 1) { say(SAY_FARE_STAYS); return; }
	L.s.dollars--;
	L.s.fare = CC_PAID;
	L.s.coins = (uint8_t) (L.s.coins > 250 ? 255 : L.s.coins + 5);
	say(SAY_FARE_PAID);
	say(SAY_CAB_TIP);
	cab_view(1, view);
}

/* The driver's seat: Zogg has his own business first. */
static void wheel(void)
{
	int k;

	if (L.s.fare != CC_PAID) { say(SAY_CAB_SEAT); return; }
	(void) loti_met(CCM_ZOGG);
	if (!(L.s.cab & CCX_WHEEL)) { L.s.cab |= CCX_WHEEL; say(SAY_ZOGG_WHEEL); }
	if (L.s.zogg == CCO_NEW) {
		if (asks(SAY_ZOGG_ASKS) == 1) { L.s.zogg = CCO_INDEX; say(SAY_ZOGG_INDEX); }
		return;
	}
	if (L.s.zogg == CCO_INDEX) { say(SAY_ZOGG_WAITS); return; }
	if (L.s.zogg == CCO_SIGNED) {
		L.s.zogg = CCO_GROWN;
		L.s.cab |= CCX_CRYSTAL;
		say(SAY_ZOGG_CRYSTAL);
	}
	if (!(L.s.cab & CCX_FUEL)) {
		if (!(L.s.cab & CCX_CRYSTAL) || asks(SAY_CAB_FUEL_ASKS) != 1) { say(SAY_ZOGG_PARKED); return; }
		L.s.cab = (uint8_t) ((L.s.cab & ~CCX_CRYSTAL) | CCX_FUEL);
		say(SAY_CAB_FUEL);
	}
	if ((k = asks(SAY_CAB_WHERE)) == 0) return;
	cc_cab(&L.s, L.world, &L.w, k == 1);
	say(SAY_CAB_RIDE);
	loti_scene(CCS_WALK);
}

int main(void)
{
	int k, dir;

	loti_start(LF_ART);
	if (L.p.poi != CC_SAUCER || !(L.s.cab & CCX_REMOTE)) loti_scene(CCS_WALK);
	cab_view(L.s.fare == CC_PAID, view);
	cab_enter(&hx, &hy);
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
		k = cab_step(view, &hx, &hy, dir);
		if (k == CA_OUT) break;
		if (k == CA_WHEEL) wheel();
		if (k == CA_METER) say(L.s.fare == CC_PAID ? SAY_CAB_BIRD : SAY_CAB_METER);
		if (k == CA_PINE) say(SAY_CAB_PINE);
		if (k == CA_CASE) say(SAY_CAB_CASE);
		if (k == CA_FARE) passenger();
	}
	loti_scene(CCS_WALK);
	return 0;
}
