/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotibag - Galtzagorriak: Loti's things, the day and the pull of the gold
 * (scene of loti.h).  OK puts a skill or a piece of clothing on or off;
 * above them is the map (lotimap.c), below them what he carries, ten things at most: OK drinks the wine and
 * the beer, Left leaves one thing behind.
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
	static const unsigned short say[] = { 0, SAY_DRINK, SAY_DRINK_MORE, SAY_DRINK_NAP };

	loti_drunk("Amarena", cc_drink(&L.s), say);
}

static void beer(void)
{
	static const unsigned short say[] = { 0, SAY_BEER, SAY_BEER_MORE, SAY_DRINK_NAP };

	loti_drunk("Beer", cc_takeaway(&L.s), say);
}

static void tell(const char *title, int n)
{
	char text[LOTI_TEXT];

	loti_say(n, text);
	loti_popup(title, text);
}

/* The rows below his things: the kinds he carries (CCI_), then what
 * takes no room: pebbles, and what he won on a side quest. */
enum { PEBBLES = CCI_KINDS, DOLLARS, VALENTINE, DIPLOMA, GUM, COMB, TORCH, TRUMPET, JOY, ROWS_MORE };
static const char *const what[ROWS_MORE] = { "Amarena", "Beer", "Stale bread", "Winch",
	"Bat camera", "Paper clip", "Copper wire", "Bike lamp bulb", "Small reactor",
	"Dandelions", "Mole's spade", "Pebbles", "Canadian $", "Valentine, 7 March", "Diploma", "Glowing gum",
	"Comb", "Magic torch", "Magic trumpet",
	"Joy" };
static int row[ROWS_MORE];

static int carries(void)
{
	int i, n = 0;

	for (i = 0; i < CCI_KINDS; i++) if (L.s.pack[i]) row[n++] = i;
	if (L.s.pebbles) row[n++] = PEBBLES;
	if (L.s.dollars) row[n++] = DOLLARS;
	if (L.s.known & CCK_VALENTINE) row[n++] = VALENTINE;
	if (L.s.quest & CCQ_DIPLOMA) row[n++] = DIPLOMA;
	if (L.s.quest & CCQ_GUM) row[n++] = GUM;
	if (L.s.comb && L.s.comb != CC_GIVEN) row[n++] = COMB;
	if (L.s.torch & CC_TORCH) row[n++] = TORCH;
	if (L.s.trumpet) row[n++] = TRUMPET;
	if (L.s.joy) row[n++] = JOY;
	return n;
}

static void use(int k)
{
	static const unsigned short say[ROWS_MORE] = { 0, 0, SAY_BREAD_BITE, SAY_WINCH_HOLD,
		SAY_CAMERA_HOLD, SAY_HOLD_CLIP, SAY_HOLD_WIRE, SAY_HOLD_BULB,
		SAY_HOLD_REACTOR, SAY_DANDELION_HOLD, SAY_HOLD_SPADE, SAY_PEBBLE_HOLD, SAY_DOLLARS_HOLD,
		SAY_VALENTINE_HOLD, SAY_DIPLOMA_HOLD, SAY_GUM_HOLD, 0, SAY_TORCH_HOLD,
		SAY_TRUMPET_HOLD, SAY_JOY_HOLD };
	static const unsigned short tune[] = { SAY_COMB_PAPER, SAY_COMB_REST, SAY_COMB_PLAY };

	if (k == CCI_WINE) drink();
	else if (k == CCI_BEER) beer();
	else if (k == COMB) tell(what[k], tune[cc_comb(&L.s)]);
	else tell(what[k], say[k]);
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
		count = 1 + things + carries();
		if (sel >= count) sel = count - 1;
		gui_clear();
		gui_title(title);
		gui_text(1, 8, date, 0);
		gui_text(1, 14, gold, 0);
		if (L.s.packed) {
			sprintf(line, "%d/%d", L.s.packed, CC_PACK);
			gui_text(GUI_W - 4 * (int) strlen(line) - 1, 14, line, 0);
		}
		if (L.s.coins) {
			sprintf(line, "%d$", L.s.coins);
			gui_text(GUI_W - 4 * (int) strlen(line) - 1, 8, line, 0);
		}
		if (sel < top) top = sel;
		if (sel >= top + ROWS) top = sel - ROWS + 1;
		if (count == 1) gui_center(36, "Nothing else yet. Ask a rat.", 0);
		for (i = 0; i < ROWS && top + i < count; i++) {
			at = top + i > things ? row[top + i - 1 - things] : -1;
			if (top + i == 0) strcpy(line, "  Map of Warsaw");
			else if (at == PEBBLES || at == DOLLARS)
				sprintf(line, "  %-10s%4u", what[at], at == PEBBLES ?
					(unsigned) L.s.pebbles : (unsigned) L.s.dollars);
			else if (at == COMB) sprintf(line, "  %-14s   life %d/%d", what[at], L.s.hp, L.s.hpmax);
			else if (at >= CCI_KINDS) sprintf(line, "  %s", what[at]);
			else if (at >= 0) {
				n = sprintf(line, "  %-12s%2d", what[at], L.s.pack[at]);
				if (at == CCI_WINE) sprintf(line + n, "   magic %d/%d", L.s.mp, L.s.mpmax);
				if (at == CCI_BEER) sprintf(line + n, "   life %d/%d", L.s.hp, L.s.hpmax);
			}
			else {
				n = thing(top + i - 1);
				if (!piece_head(L.f.reg, n, &piece)) piece.h.name[0] = 0;
				sprintf(line, "%c %-20s%s", slot(n) >= 0 ? '*' : ' ', piece.h.name,
					n > CC_SKILLS ? "clothes" : "");
			}
			if (top + i == sel) gui_fill(0, 21 + 7 * i, GUI_W - 1, 27 + 7 * i, 1);
			gui_text(2, 21 + 7 * i, line, top + i == sel);
		}
		at = sel > things ? row[sel - 1 - things] : -1;
		gui_text(1, 58, sel == 0 ? "OK open   Back" : at == CCI_WINE || at == CCI_BEER ?
			"OK drink   < leave one   Back" : at == COMB ?
			"OK play   < comb hair   Back" : at >= CCI_KINDS ? "OK look   Back" :
			at >= 0 ? "OK look   < leave one   Back" : "OK on/off   * in use   Back", 0);
		gui_flush();
		k = loti_key(KEY_OK | KEY_BACK | KEY_LEFT, KEY_UP | KEY_DOWN);
		if (k == KEY_BACK) loti_scene(CCS_WALK);
		if (k == KEY_UP) sel = (sel + count - 1) % count;
		if (k == KEY_DOWN) sel = (sel + 1) % count;
		if (k == KEY_LEFT && at >= 0 && at < CCI_KINDS) (void) CC_TAKE(&L.s, at);
		if (k == KEY_LEFT && at == COMB) tell(what[COMB], SAY_COMB_HAIR);
		if (k == KEY_OK) {
			if (sel == 0) loti_scene(CCS_MAP);
			if (at >= 0) use(at);
			else toggle(thing(sel - 1));
		}
	}
}
