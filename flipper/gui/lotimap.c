/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotimap - Galtzagorriak: the map of Warsaw, 64 x 64 on the left (scene of
 * loti.h).  Once a game it tells where Loti lives, where the apple is and
 * where the forge; later the places he has been to are drawn in full over
 * the dotted streets.  Left and Right change between the centre, Praga and, for one
 * who has been there, Wilanow.  Up goes nearer: lotiplan.
 */
#include <sys/types.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "loti.h"
#include "says.h"

#define SIZE	64
#define SIDE	67			/* where the text begins */
#define EAST_X	22			/* the corner of Praga's sheet, in pixels */
#define EAST_Y	(-20)			/* of the centre's (EAST in mkmap.py) */

/* Signs of 5 x 5, a white border around them. */
static const unsigned char house[5] = { 0x20, 0x70, 0xF8, 0x50, 0x70 };
static const unsigned char apple[5] = { 0x10, 0x20, 0x70, 0x70, 0x20 };
static const unsigned char anvil[5] = { 0xF8, 0x78, 0x20, 0x20, 0x70 };
static const unsigned char here[5] = { 0x20, 0x70, 0xF8, 0x70, 0x20 };

static const unsigned char envelope[5] = { 0xF8, 0xD8, 0xA8, 0x88, 0xF8 };

static CcPlace home, vault, forge, box;	/* box: where his letter goes */
static int base;			/* the picture of the city */
#define SOUTH_X	5700			/* the corner of Wilanow's, in metres, and */
#define SOUTH_Y	9420			/* metres to its pixels (SOUTH in mkmap.py) */
#define SOUTH_MAP	30
enum { CENTRE, EAST, SOUTH };
static int part;			/* the sheet: one of these */

static int mx(const CcPlace *p)
{
	if (part == SOUTH) return p->x < SOUTH_X ? -1 : (p->x - SOUTH_X) / SOUTH_MAP;
	return p->x / CC_MAP - (part == EAST ? EAST_X : 0);
}

static int my(const CcPlace *p)
{
	if (part == SOUTH) return p->y < SOUTH_Y ? -1 : (p->y - SOUTH_Y) / SOUTH_MAP;
	/* metres north of the corner are below 0: up, not towards it */
	return (p->y + 64 * CC_MAP) / CC_MAP - 64 - (part == EAST ? EAST_Y : 0);
}

static int on_sheet(const CcPlace *p)
{
	int x = mx(p), y = my(p);

	return x >= 0 && x < SIZE && y >= 0 && y < SIZE;
}

static void city(void)
{
	unsigned char row[8];
	int x, y;

	gui_clear();
	if (base >= 0 && lseek(base, (off_t) 9, SEEK_SET) == 9)
		for (y = 0; y < SIZE && read(base, (char *) row, 8) == 8; y++)
			for (x = 0; x < 8; x++) gui_bits8(8 * x, y, row + x, 1, 0);
}

static void sign(int x, int y, const unsigned char *b)
{
	int i, j;

	gui_fill(x - 1, y - 1, x + 5, y + 5, 0);
	for (j = 0; j < 5; j++)
		for (i = 0; i < 5; i++) if (b[j] & 0x80 >> i) gui_pixel(x + i, y + j, 1);
}

static void mark(const CcPlace *p, const unsigned char *b)
{
	int x = mx(p) - 2, y = my(p) - 2;

	if (!on_sheet(p)) return;
	/* whole, with its border, at the edges too */
	if (x < 1) x = 1;
	if (x > SIZE - 6) x = SIZE - 6;
	if (y < 1) y = 1;
	if (y > SIZE - 6) y = SIZE - 6;
	sign(x, y, b);
}

/* Text beside the map, 15 letters to a line. */
static int beside(int y, const char *t)
{
	char line[16];
	int n;

	while (*t) {
		for (n = 0; *t && *t != '|'; t++) if (n < 15) line[n++] = *t;
		line[n] = 0;
		if (*t) t++;
		gui_text(SIDE, y, line, 0);
		y += 7;
	}
	return y;
}

/* A dotted line, a dot at a time; 1: OK or Back, the rest at once. */
static int way(const CcPlace *a, const CcPlace *b, int fast)
{
	int dx = mx(b) - mx(a), dy = my(b) - my(a), n, i, x, y;

	n = dx < 0 ? -dx : dx;
	if (n < (dy < 0 ? -dy : dy)) n = dy < 0 ? -dy : dy;
	for (i = 4; i < n - 3; i += 3) {
		x = mx(a) + dx * i / n; y = my(a) + dy * i / n;
		gui_fill(x - 1, y - 1, x + 2, y + 2, 0);
		gui_fill(x, y, x + 1, y + 1, 1);
		if (fast) continue;
		gui_flush();
		if (loti_wait(90) & (KEY_OK | KEY_BACK)) fast = 1;
	}
	return fast;
}

static int page(int say, const char *hint)
{
	char text[LOTI_TEXT];
	int k;

	gui_fill(SIZE, 0, GUI_W - 1, GUI_H - 1, 0);
	loti_say(say, text);
	beside(9, text);
	gui_text(SIDE, 57, hint, 0);
	gui_flush();
	LOTI_TOUCH(TOUCH_OK);
	do k = loti_key(KEY_OK | KEY_BACK, 0); while (k != KEY_OK && k != KEY_BACK);
	LOTI_TOUCH(TOUCH_NOTHING);
	return k == KEY_BACK;
}

/* From his bed to the apple, and with it to the forge.  Back skips it. */
static void intro(void)
{
	city();
	mark(&home, house);
	if (page(SAY_MAP_HOME, "OK")) return;
	gui_fill(SIZE, 0, GUI_W - 1, GUI_H - 1, 0);
	way(&home, &vault, 0);
	mark(&vault, apple);
	if (page(SAY_MAP_APPLE, "OK")) return;
	gui_fill(SIZE, 0, GUI_W - 1, GUI_H - 1, 0);
	way(&vault, &forge, 0);
	mark(&forge, anvil);
	page(SAY_MAP_FORGE, "OK go");
}

static void line(const CcPlace *a, const CcPlace *b)
{
	int dx = mx(b) - mx(a), dy = my(b) - my(a), n, i, x, y;

	n = dx < 0 ? -dx : dx;
	if (n < (dy < 0 ? -dy : dy)) n = dy < 0 ? -dy : dy;
	for (i = 0; i <= n; i++) {
		x = mx(a) + (n ? dx * i / n : 0); y = my(a) + (n ? dy * i / n : 0);
		if (x >= 0 && x < SIZE && y >= 0 && y < SIZE) gui_pixel(x, y, 1);
	}
}

/* The places he has seen and the ways he took, in full; how many places. */
static unsigned seen(void)
{
	uint16_t m[64];
	CcPlace p, q;
	unsigned at = 0, count = 0;
	int n, i, d;

	for (;;) {
		if (lseek(L.graph, (off_t) (2L * at), SEEK_SET) < 0) break;
		n = read(L.graph, (char *) m, sizeof m) / 2;
		if (n <= 0) break;
		for (i = 0; i < n && at < L.w.places; i++, at++) {
			if (!(m[i] & CCG_SEEN) || !cc_place(L.world, &L.w, at, &p)) continue;
			count++;
			line(&p, &p);
			for (d = CC_N; d <= CC_W; d++)
				if (m[i] >> d & 1 && p.out[d] != CC_NONE &&
				    cc_place(L.world, &L.w, p.out[d], &q)) line(&p, &q);
		}
		if (at >= L.w.places) break;
	}
	return count;
}

static void legend(int y, const unsigned char *b, const char *text)
{
	sign(SIDE + 1, y, b);
	gui_text(SIDE + 9, y, text, 0);
}

/* Wilanow is on no map until he has been there. */
static int last(void)
{
	return L.s.place >= CC_WILANOW || cc_marks(L.graph, CC_WILANOW) & CCG_SEEN ? SOUTH : EAST;
}

/* The whole sheet, without Loti. */
static void sheet(void)
{
	char name[CC_NAME], text[24];
	unsigned count;
	int k;

	if (base >= 0) close(base);
	base = part == SOUTH ? open(loti_data("wilanow.pbm"), O_RDONLY) :
		part == EAST ? open(loti_data("praga.pbm"), O_RDONLY) : open(loti_data("map.pbm"), O_RDONLY);
	city();
	count = seen();
	if (!(cc_marks(L.graph, L.s.place) & CCG_SEEN)) count++;	/* here, now */
	mark(&home, house);
	if (!(L.s.quest & (CCQ_APPLE | CCQ_DONE))) mark(&vault, apple);
	mark(&forge, anvil);
	if (L.s.letter & CCL_LETTER) mark(&box, envelope);
	gui_vline(SIZE, 0, GUI_H - 1, 1);
	if (!cc_name(L.world, &L.w, L.p.name, name)) name[0] = 0;
	/* 23 letters in two lines, parted at the last space that fits */
	for (k = strlen(name) > 15 ? 15 : 0; k > 0 && name[k] != ' '; k--) ;
	if (!k && strlen(name) > 15) for (k = 15; name[k] && name[k] != ' '; k++) ;	/* one long word, and then */
	if (k > 0 && name[k]) name[k] = '|';
	beside(1, name);
	legend(17, here, loti_name());
	if (L.s.letter & CCL_LETTER) legend(25, envelope, "a letter");
	else legend(25, house, "home");
	legend(33, apple, L.s.quest & CCQ_DONE ? "in the forge" :
		L.s.quest & CCQ_APPLE ? "in the bag" : "the apple");
	legend(41, anvil, "the forge");
	sprintf(text, "%u/%u seen", count, (unsigned) L.w.places);
	gui_text(SIDE, 49, text, 0);
	gui_text(SIDE, 57, part == SOUTH ? "< Praga  ^ zoom" : part == CENTRE ? "> Praga  ^ zoom" :
		 last() == SOUTH ? "< Maps > ^ zoom" : "< Centre ^ zoom", 0);
	gui_flush();
}

/* Loti's sign, or the dot it shrinks to while it blinks. */
static void loti(int on)
{
	int x = mx(&L.p), y = my(&L.p);

	if (!on_sheet(&L.p)) return;
	if (on) { mark(&L.p, here); return; }
	if (x > SIZE - 4) x = SIZE - 4;
	if (x < 3) x = 3;
	if (y > SIZE - 4) y = SIZE - 4;
	if (y < 3) y = 3;
	gui_fill(x - 1, y - 1, x + 1, y + 1, 0);
	gui_pixel(x, y, 1);
}

int main(void)
{
	int first, on = 1, k, blinks = 0;

	loti_start(LF_GRAPH);
	first = !L.s.mapped;
	base = open(loti_data("map.pbm"), O_RDONLY);
	cc_place(L.world, &L.w, L.w.home, &home);
	cc_place(L.world, &L.w, L.w.vault, &vault);
	cc_place(L.world, &L.w, L.w.forge, &forge);
	if (L.s.letter & CCL_LETTER) cc_place(L.world, &L.w, CC_BOX_AT((L.s.letter & CCL_BOX) - 1), &box);
	if (first) {
		intro();
		L.s.mapped = 1;
		if (L.s.steps == 0) loti_scene(CCS_WALK);
	}
	part = L.s.place >= CC_WILANOW ? SOUTH : L.s.place >= CC_PRAGA ? EAST : CENTRE;
	sheet();
	loti_settle();
	LOTI_TOUCH(TOUCH_OK);
	for (;;) {				/* he blinks, for 5 minutes */
		loti(on);
		gui_flush();
		if (on && blinks >= 600) k = loti_key(KEY_OK | KEY_BACK | KEY_UP | KEY_LEFT | KEY_RIGHT, 0);
		else k = loti_wait(500);
		blinks = k ? 0 : blinks + 1;
		if (k == KEY_OK || k == KEY_BACK) loti_scene(CCS_BAG);
		if (k == KEY_UP) { L.s.tale = CCT_ZOOM; loti_scene(CCS_PLAN); }
		on = !on;
		if ((k == KEY_LEFT && part > CENTRE) || (k == KEY_RIGHT && part < last())) {
			part += k == KEY_RIGHT ? 1 : -1;
			sheet();
			on = 1;
		}
	}
}
