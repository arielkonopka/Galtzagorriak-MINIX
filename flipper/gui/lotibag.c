/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotibag - Galtzagorriak: Loti's things, the day and the pull of the gold
 * (scene of loti.h).  OK puts a skill or a piece of clothing on or off;
 * below them are the wine, which OK drinks, and a stale loaf.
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

static void bite(void)
{
	char text[LOTI_TEXT];

	loti_say(SAY_BREAD_BITE, text);
	loti_popup("Stale bread", text);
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
	int sel = 0, top = 0, things = 0, count, wine, loaf, i, k, n;

	loti_start(LF_PIECES);
	discord(tm->tm_year + 1900, tm->tm_yday, &d);
	discord_text(&d, all);
	date = strchr(all, ',') + 2;		/* the week's day into the title */
	date[-2] = 0;
	sprintf(title, "Loti's things, %s", all);
	pull(gold);
	while (thing(things)) things++;
	for (;;) {
		count = things;			/* rows; -1: not there */
		wine = L.s.bottles ? count++ : -1;
		loaf = L.s.quest & CCQ_BREAD ? count++ : -1;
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
			if (top + i == wine) sprintf(line, "  Amarena %-12ddrink", L.s.bottles);
			else if (top + i == loaf) strcpy(line, "  Stale bread");
			else {
				n = thing(top + i);
				if (!piece_head(L.f.reg, n, &piece)) piece.h.name[0] = 0;
				sprintf(line, "%c %-20s%s", slot(n) >= 0 ? '*' : ' ', piece.h.name,
					n > CC_SKILLS ? "clothes" : "");
			}
			if (top + i == sel) gui_fill(0, 21 + 7 * i, GUI_W - 1, 27 + 7 * i, 1);
			gui_text(2, 21 + 7 * i, line, top + i == sel);
		}
		gui_text(1, 58, count == 0 ? "Back" : sel == wine ? "OK drink   Back" :
			sel == loaf ? "OK bite   Back" :
			"OK on/off   * in use   Back", 0);
		if (count && sel == wine) {
			sprintf(line, "Magic %d/%d", L.s.mp, L.s.mpmax);
			gui_text(GUI_W - 4 * (int) strlen(line) - 1, 58, line, 0);
		}
		gui_flush();
		k = loti_key(KEY_OK | KEY_BACK, KEY_UP | KEY_DOWN);
		if (k == KEY_BACK) loti_scene(CCS_WALK);
		if (count == 0) continue;
		if (k == KEY_UP) sel = (sel + count - 1) % count;
		if (k == KEY_DOWN) sel = (sel + 1) % count;
		if (k == KEY_OK) {
			if (sel == wine) drink();
			else if (sel == loaf) bite();
			else toggle(thing(sel));
		}
	}
}
