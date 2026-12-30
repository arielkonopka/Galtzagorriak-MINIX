/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotibar - Galtzagorriak: inside the Bat Pit (scene of loti.h).  Loti walks up
 * to the counter.  Bat Barbara behind it sells beer for gold coins, and the coins
 * are earned here: a shift behind three bars (src/lib/galtzcity/barcore.h).
 * What she remembers is her piece, pinned to the place; it is called with PT_PUB.
 */
#include <sys/types.h>
#include <sys/times.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "barcore.h"
#include "loti.h"
#include "says.h"
#include "view.h"

#define ROW_H	19
#define ROW_Y(r)	(7 + ROW_H * (r))

/* In this View the codes from V_ZOGG on, which are somebody or something to walk
 * into for the phone's finger too, are the tiles of own[]. */
enum { CRATES = V_ZOGG, TAPS, COUNTER, BARB, TABLE, GUEST, GUEST2, NERD, OWN_END };
static const unsigned short own[OWN_END - CRATES] = { V_CRATES, V_TAPS, V_COUNTER,
	V_BARBARA, V_TABLE, V_FOLK + 6, V_FOLK + 13, V_NERD };
#define F		V_FLOOR
static Street room = {
	{ CRATES, COUNTER, TAPS, COUNTER, BARB, COUNTER, COUNTER, V_BRICK },
	{ F, F, F, F, F, F, F, NERD },		/* at his table */
	{ TABLE, GUEST, F, F, F, F, GUEST2, TABLE } };	/* the way out is below */
static int hx = 7, hy = 2 * VIEW_H - 2, left, steps;

static uint32_t code[PIECE_MOST / 4];	/* the one buffer for pieces */
static Piece piece;

static Bar bar;
/* Loti, Loti steps, then the guests: read once, a shift does not wait for the card. */
static const uint8_t who[2 + BAR_LOOKS] = { 0, 1, SPRITE_BEINGS + 3, SPRITE_BEINGS + CC_GULIK,
	SPRITE_BEINGS, SPRITE_BEINGS + CC_RAT, SPRITE_BEINGS + CC_LUCE };
static unsigned char pic[2 + BAR_LOOKS][64];	/* ink, then where it covers */

static long now(void)
{
	struct tms t;

	return (long) times(&t);
}

static void say(const char *title, int n)
{
	char text[LOTI_TEXT];

	loti_say(n, text);
	loti_popup(title, text);
}

/* A mug that stands on the bar whose top is y; h: how full, 0 to 4. */
static void mug(int x, int y, int h)
{
	gui_fill(x - 1, y - 7, x + 6, y - 1, 0);
	gui_frame(x, y - 6, x + 4, y - 1);
	gui_vline(x + 6, y - 5, y - 3, 1);
	gui_pixel(x + 5, y - 5, 1); gui_pixel(x + 5, y - 3, 1);
	if (h) gui_fill(x + 1, y - 1 - h, x + 3, y - 2, 1);
}

static void draw(int step)
{
	char t[GUI_COLS + 1];
	int r, i, y;

	gui_clear();
	sprintf(t, "Bat Pit  %d of %d served", bar.served, BAR_SHIFT);
	gui_title(t);
	for (r = 0; r < BAR_ROWS; r++) {
		y = ROW_Y(r) + 16;
		for (i = 0; i < BAR_SEATS; i++) if (bar.g[r][i].is != BG_NONE) {
			const BarGuest *g = &bar.g[r][i];

			loti_figure(pic[2 + g->look], g->x / 4, y - 16);
			if (g->is == BG_HAPPY) mug(g->x / 4 + 12, y, 2);
		}
		gui_fill(0, y, BAR_WIDTH + 5, y + 1, 1);	/* the bar, and its tap */
		gui_fill(BAR_WIDTH + 2, y - 12, BAR_WIDTH + 4, y - 1, 1);
		gui_hline(BAR_WIDTH - 1, BAR_WIDTH + 2, y - 10, 1);
		gui_hline(BAR_WIDTH + 1, BAR_WIDTH + 5, y - 14, 1);
		for (i = 0; i < BAR_MUGS; i++) if (bar.mug[r][i]) mug(bar.mug[r][i] / 4, y, 4);
	}
	y = ROW_Y(bar.row) + 16;
	if (bar.pour) mug(BAR_WIDTH - 5, y, (BAR_POUR - bar.pour) * 4 / BAR_POUR);
	loti_figure(pic[step], 111, y - 15);
	gui_flush();
}

static void shift(void)
{
	long next;
	int k, ms, pay, step = 0;
	char t[LOTI_TEXT];

	say("Work", SAY_BAR_RULES);
	L.s.seed += (uint32_t) now();
	LOTI_TOUCH(TOUCH_NOTHING);
	bar_new(&bar, (uint32_t) cc_roll(&L.s, 30000) * 65537);
	draw(0);
	L.in.rep = 0;
	next = now() + CLK_TCK * BAR_MS / 1000;
	while (!bar.end) {
		ms = (int) ((next - now()) * 1000 / CLK_TCK);
		k = loti_wait(ms > 0 ? ms : 1);
		if (k == KEY_BACK) break;
		if (k == KEY_UP || k == KEY_DOWN) { bar_move(&bar, k == KEY_UP ? -1 : 1); step ^= 1; }
		if (k == KEY_OK) bar_pour(&bar);
		if (now() < next) continue;
		bar_tick(&bar);
		next += CLK_TCK * BAR_MS / 1000;
		if (now() - next > CLK_TCK / 2) next = now();	/* it was held up: do not race */
		draw(step);
	}
	L.in.down = L.in.spoilt = 0;
	if (bar.end == BAR_BROKEN || bar.end == BAR_THIRST) {	/* show where */
		gui_led(255, 0, 0);
		k = ROW_Y(bar.end_row);
		gui_text(bar.end == BAR_BROKEN ? 2 : BAR_WIDTH - 24, k + 8, bar.end == BAR_BROKEN ? "CRASH" : "BEER!", 1);
		gui_flush();
		sleep(1);
		gui_led(0, 0, 0);
	}
	if (bar.end) say("Bat Barbara", bar.end == BAR_DONE ? SAY_BAR_DONE :
			 bar.end == BAR_BROKEN ? SAY_BAR_BROKEN : SAY_BAR_THIRST);
	pay = bar_pay(&bar);
	L.s.coins = (uint8_t) (L.s.coins + pay > 255 ? 255 : L.s.coins + pay);
	sprintf(t, "%d served: %d gold coin%s.|A coin for every five, and|one more for all %d.",
		bar.served, pay, pay == 1 ? "" : "s", BAR_SHIFT);
	loti_popup("Your pay", t);
}

/* A beer to carry: for Loti, or for whoever asks. */
static void to_go(void)
{
	if (L.s.coins && CC_PUT(&L.s, CCI_BEER)) {
		L.s.coins--;
		say("Beer to go", SAY_BEER_TAKEN);
	} else say("Beer to go", L.s.coins ? SAY_PACK_FULL : SAY_BEER_NONE);
}

/* Her price for the empties: five make a gold coin.  Nobody carries 25, but who
 * has them from an older game may sell them. */
static void sell(void)
{
	char text[LOTI_TEXT];
	int k, n;

	loti_say(SAY_BAR_EMPTIES, text);
	k = loti_ask(text);
	if (!k) return;
	n = k == 1 ? 5 : 25;
	if (L.s.empties < n) { say("Bat Barbara", k == 1 ? SAY_BAR_FEW : SAY_BAR_MANY); return; }
	L.s.empties = (uint8_t) (L.s.empties - n);
	L.s.coins = (uint8_t) (L.s.coins + n / 5 > 255 ? 255 : L.s.coins + n / 5);
	say("Bat Barbara", SAY_BAR_BOUGHT);
}

/* A finger on the floor walks there, as in the street. */
static void touch(void)
{
#ifdef LOTI_TOUCH_STREET
	static CcPlace pub;
	static int none;
	int d;

	pub = L.p;
	for (d = 0; d <= CC_V; d++) pub.out[d] = d == CC_S ? 0 : CC_NONE;
	LOTI_TOUCH_STREET(&pub, room, &hx, &hy, &none, &none, &none, 0);
#endif
}

static void inside(void)
{
	int x, y, t;

	gui_clear();
	gui_title("Bat Pit, Tamka");
	for (y = 0; y < VIEW_H; y++) for (x = 0; x < VIEW_W; x++) {
		t = room[y][x];
		loti_tile(t >= CRATES && t < OWN_END ? own[t - CRATES] : t, 16 * x, 7 + 16 * y);
	}
	if (hy < 2 * VIEW_H - 2 || hx < 6 || hx > 8)	/* the way out, as in the street */
		for (y = 0; y < 5; y++) gui_hline(64 - y, 64 + y, 54 - y, 1);
	loti_sprite(steps, 8 * hx, 7 + 8 * hy, 1, left);
	loti_status();
	gui_flush();
}

static void menu(void)
{
	enum { ITEMS = 6 };
	static const char *const item[ITEMS] = { "Beer for 1 gold coin", "Beer to go, 1 gold coin",
		"Work: pour beer", "Sell empty bottles", "Talk to Barbara", "Nothing, thank you" };
	static const unsigned short beer[] = { SAY_BEER_NONE, SAY_BEER, SAY_BEER_MORE, SAY_DRINK_NAP };
	int sel = 0, i, k;

	for (;;) {
		gui_clear();
		gui_title("Bat Barbara");
		for (i = 0; i < ITEMS; i++) {
			if (i == sel) gui_fill(0, 8 + 8 * i, GUI_W - 1, 15 + 8 * i, 1);
			gui_text(4, 9 + 8 * i, item[i], i == sel);
		}
		loti_status();
		gui_flush();
		LOTI_TOUCH_LIST(8, 8, ITEMS, GUI_W, &sel, 0, ITEMS, 1, 0);
		k = loti_key(KEY_OK | KEY_BACK, KEY_UP | KEY_DOWN);
		if (k == KEY_UP) sel = (sel + ITEMS - 1) % ITEMS;
		if (k == KEY_DOWN) sel = (sel + 1) % ITEMS;
		if (k == KEY_BACK || (k == KEY_OK && sel == ITEMS - 1)) return;
		if (k != KEY_OK) continue;
		if (sel == 0) loti_drunk("Beer", cc_beer(&L.s), beer);
		if (sel == 1) to_go();
		if (sel == 2) { shift(); return; }
		if (sel == 3) sell();
		if (sel == 4) say("Bat Barbara", L.s.known & CCK_POKED ? SAY_BARBARA_POKED : SAY_BARBARA_POKE);
	}
}

/* At the counter: first what she has to say about John, then what he wants. */
static void barbara(void)
{
	PieceEnv e;

	(void) loti_met(CC_BATPIT);
	memset(&e, 0, sizeof e);
	e.s = &L.s; e.roll = cc_roll;
	e.event = PE_THING; e.thing = PT_PUB;
	piece_place(&L.f, &piece, &e, L.s.place);
	if (e.say) say("Bat Barbara", e.say);
	menu();
}

/* The nerd: a coin for science, and what comes of it (lotipin.c). */
static void nerd(void)
{
	static const char who[] = "A nerd";
	char text[LOTI_TEXT];

	(void) loti_met(CCM_NERD);
	switch (CC_NERD(&L.s)) {
	case 0:
		if (!L.s.coins) { say(who, SAY_NERD_POOR); return; }
		loti_say(SAY_NERD_ASK, text);
		if (loti_asks(who, text) != 1) { say(who, SAY_NERD_NO); return; }
		L.s.coins--;
		cc_nerd(&L.s, CCN_COIN);
		inside();
		say((char *) 0, SAY_NERD_GONE);
		inside();
		say(who, SAY_NERD_JOB);
		return;
	case CCN_TOLD:
		cc_nerd(&L.s, CCN_LOST);
		say(who, SAY_NERD_LOST);
		inside();
		say(who, SAY_NERD_BALL);
		return;
	case CCN_LOST: say(who, SAY_NERD_AFTER); return;
	default: say(who, SAY_NERD_WAITS);
	}
}

/* He walks into something at x, y: beside the counter it comes first. */
static void meets(int x, int y)
{
	static unsigned char told[2];
	int a = room[(y + 1) / 2][x / 2], b = room[(y + 1) / 2][(x + 1) / 2], who;

	if (a == NERD || b == NERD) nerd();
	else if (a == TAPS || b == TAPS) shift();
	else if (a == CRATES || b == CRATES) sell();
	else if (a == COUNTER || b == COUNTER || a == BARB) barbara();
	else if (y > 1) {				/* a guest, or the table */
		who = x >= VIEW_W;
		say(who ? "A guest by the wall" : "A guest", SAY_PUB_1 + who + 2 * (told[who]++ & 1));
	}
	touch();
}

int main(void)
{
	int i, k, dir, x, y;

	loti_start(LF_ART | LF_PIECES);
	if (L.p.poi != CC_BATPIT) loti_scene(CCS_WALK);
	piece.code = (uint8_t *) code;
	piece.room = sizeof code;
	for (i = 0; i < 2 + BAR_LOOKS; i++) loti_picture(who[i], pic[i]);
	touch();
	for (;;) {
		inside();
		k = loti_key(KEY_BACK, KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT);
		if (k == KEY_BACK) break;
		dir = k == KEY_UP ? CC_N : k == KEY_RIGHT ? CC_E :
		      k == KEY_DOWN ? CC_S : k == KEY_LEFT ? CC_W : -1;
		if (dir < 0) continue;
		if (dir == CC_W) left = 1;
		if (dir == CC_E) left = 0;
		steps ^= 1;
		x = hx + (dir == CC_E) - (dir == CC_W);
		y = hy + (dir == CC_S) - (dir == CC_N);
		if (y > 2 * VIEW_H - 2) break;
		if (view_open(room, x, y)) { hx = x; hy = y; }
		else if (x >= 0 && x <= 2 * VIEW_W - 2 && y >= 0) meets(x, y);
	}
	loti_scene(CCS_WALK);
	return 0;
}
