/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotibag - Galtzagorriak: Loti's things, the day and the pull of the gold
 * (scene of loti.h).  OK puts a skill or a piece of clothing on or off;
 * below them is what he carries: OK drinks the wine and the beer.
 */
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "discord.h"
#include "loti.h"
#include "says.h"

#define ROWS	5
static Piece piece;

/* The n-th thing Loti has, from 0; 0: no such. */
static int thing(int n)
{
	int i;

	for (i = 1; i <= CC_BAG; i++) if (cc_owns(&L.s, i) && n-- == 0) return i;
	return 0;
}

static int slot(int n)
{
	int i;

	for (i = 0; i < CC_WORN; i++) if (L.s.worn[i] == n) return i;
	return -1;
}

static void toggle(int n)
{
	int i = slot(n), end;
	char text[LOTI_TEXT];

	if (i >= 0) { cc_wear(&L.s, i, 0); return; }
	end = n > CC_SKILLS ? CC_WORN : CC_USED;
	for (i = n > CC_SKILLS ? CC_USED : 0; i < end; i++)
		if (L.s.worn[i] == 0) { cc_wear(&L.s, i, n); return; }
	loti_say(SAY_FULL, text);
	loti_popup("No room", text);
}

static void drink(void)
{
	static const unsigned char say[] = { 0, SAY_DRINK, SAY_DRINK_MORE, SAY_DRINK_NAP };

	loti_drunk("Amarena", cc_drink(&L.s), say);
}

static void beer(void)
{
	static const unsigned char say[] = { 0, SAY_BEER, SAY_BEER_MORE, SAY_DRINK_NAP };

	loti_drunk("Beer", cc_takeaway(&L.s), say);
}

static void tell(const char *title, int n)
{
	char text[LOTI_TEXT];

	loti_say(n, text);
	loti_popup(title, text);
}

/* The rows below his things: what he carries, in this order. */
enum { WINE, BEER, LOAF, WINCH, CARRIED };
static int carried[CARRIED];		/* which are there */

static int carries(void)
{
	int n = 0;

	if (L.s.bottles) carried[n++] = WINE;
	if (CC_BEERS(&L.s)) carried[n++] = BEER;
	if (L.s.quest & CCQ_BREAD) carried[n++] = LOAF;
	if (L.s.quest & CCQ_WINCH) carried[n++] = WINCH;
	return n;
}

/* "Gold: 900 m NW": magic feels it. */
static void pull(char *to)
{
	CcPlace q;
	long x, y, d;
	int goal = L.s.quest & CCQ_APPLE ? L.w.forge : L.w.vault;

	to[0] = 0;
	if (L.s.quest & CCQ_DONE || !cc_place(L.world, &L.w, goal, &q)) return;
	x = (long) q.x - L.p.x; y = (long) q.y - L.p.y;
	d = x * x + y * y;
	{	/* the root, to the metre */
		long r = 0, bit = 1L << 15;
		for (; bit; bit >>= 1) if ((r + bit) * (r + bit) <= d) r += bit;
		d = r;
	}
	sprintf(to, "%s: %ld m ", goal == L.w.vault ? "Gold calls" : "The forge", d / 10 * 10);
	/* a side counts when it is more than about a third of the other */
	if (3 * (y < 0 ? -y : y) > (x < 0 ? -x : x)) strcat(to, y < 0 ? "N" : "S");
	if (3 * (x < 0 ? -x : x) > (y < 0 ? -y : y)) strcat(to, x < 0 ? "W" : "E");
}

int main(void)
{
	Discord d;
	time_t now = time((time_t *) 0);
	struct tm *tm = localtime(&now);
	char all[DISCORD_TEXT], title[DISCORD_TEXT + 16], *date, gold[GUI_COLS + 1], line[GUI_COLS + 1];
	int sel = 0, top = 0, things = 0, count, at, i, k, n;

	loti_start(LF_PIECES);
	discord(tm->tm_year + 1900, tm->tm_yday, &d);
	discord_text(&d, all);
	date = strchr(all, ',') + 2;		/* the week's day into the title */
	date[-2] = 0;
	sprintf(title, "Loti's things, %s", all);
	pull(gold);
	while (thing(things)) things++;
	for (;;) {
		count = things + carries();
		if (sel >= count) sel = count ? count - 1 : 0;
		gui_clear();
		gui_title(title);
		gui_text(1, 8, date, 0);
		gui_text(1, 14, gold, 0);
		if (L.s.quest & (CCQ_GUM | CCQ_DIPLOMA) && !(L.s.quest & CCQ_FOX))
			gui_text(GUI_W - 29, 14, L.s.quest & CCQ_GUM ? "    gum" : "diploma", 0);
		if (L.s.coins) {
			sprintf(line, "%d$", L.s.coins);
			gui_text(GUI_W - 4 * (int) strlen(line) - 1, 8, line, 0);
		}
		if (sel < top) top = sel;
		if (sel >= top + ROWS) top = sel - ROWS + 1;
		if (count == 0) gui_center(32, "Nothing yet. Ask a rat.", 0);
		for (i = 0; i < ROWS && top + i < count; i++) {
			at = top + i >= things ? carried[top + i - things] : -1;
			if (at == WINE) sprintf(line, "  Amarena %-12ddrink", L.s.bottles);
			else if (at == BEER) sprintf(line, "  Beer %-15ddrink", CC_BEERS(&L.s));
			else if (at >= 0) strcpy(line, at == LOAF ? "  Stale bread" : "  Winch");
			else {
				n = thing(top + i);
				if (!piece_head(L.f.reg, n, &piece)) piece.h.name[0] = 0;
				sprintf(line, "%c %-20s%s", slot(n) >= 0 ? '*' : ' ', piece.h.name,
					n > CC_SKILLS ? "clothes" : "");
			}
			if (top + i == sel) gui_fill(0, 21 + 7 * i, GUI_W - 1, 27 + 7 * i, 1);
			gui_text(2, 21 + 7 * i, line, top + i == sel);
		}
		at = count && sel >= things ? carried[sel - things] : -1;
		gui_text(1, 58, count == 0 ? "Back" : at == WINE || at == BEER ? "OK drink   Back" :
			at == LOAF ? "OK bite   Back" : at == WINCH ? "OK look   Back" :
			"OK on/off   * in use   Back", 0);
		if (at == WINE || at == BEER) {
			if (at == WINE) sprintf(line, "Magic %d/%d", L.s.mp, L.s.mpmax);
			else sprintf(line, "Life %d/%d", L.s.hp, L.s.hpmax);
			gui_text(GUI_W - 4 * (int) strlen(line) - 1, 58, line, 0);
		}
		gui_flush();
		k = loti_key(KEY_OK | KEY_BACK, KEY_UP | KEY_DOWN);
		if (k == KEY_BACK) loti_scene(CCS_WALK);
		if (count == 0) continue;
		if (k == KEY_UP) sel = (sel + count - 1) % count;
		if (k == KEY_DOWN) sel = (sel + 1) % count;
		if (k == KEY_OK) {
			if (at == WINE) drink();
			else if (at == BEER) beer();
			else if (at == LOAF) tell("Stale bread", SAY_BREAD_BITE);
			else if (at == WINCH) tell("Winch", SAY_WINCH_HOLD);
			else toggle(thing(sel));
		}
	}
}
