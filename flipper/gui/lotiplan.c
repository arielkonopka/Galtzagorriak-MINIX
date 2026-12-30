/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotiplan - Galtzagorriak: the streets about Loti as they really lie, from the
 * post in a street (scene of loti.h).  North is up; the street he walks is the
 * thick one.  Up and Down go nearer and farther; from the map (CCT_ZOOM) Down goes
 * back to it at last, and any other key goes where he came from.
 */
#include <sys/types.h>
#include <string.h>
#include "loti.h"

#define LEVELS		2
#define PLACES		240
#define LINKS		420
#define LABELS		7		/* the hint, and six streets */
/* Metres to a pixel, and pixels about the picture: a street may leave it and come back. */
static const uint8_t metres[LEVELS] = { 5, 12 }, margin[LEVELS] = { 40, 16 };

static struct { uint16_t n; int16_t x, y; } at[PLACES];
static struct { uint8_t a, b; uint16_t name; } piece[LINKS];
static struct { uint8_t x0, y0, x1, y1; } label[LABELS];
static int places, links, labels, level;

/* The place in the list, put there when it is new and near; -1: it is not. */
static int add(unsigned n)
{
	CcPlace p;
	int i;

	for (i = 0; i < places; i++) if (at[i].n == n) return i;
	if (places == PLACES || !cc_place(L.world, &L.w, n, &p) || p.kind > CC_PARK) return -1;
	at[i].n = (uint16_t) n;
	at[i].x = (int16_t) (GUI_W / 2 + ((int) p.x - (int) L.p.x) / metres[level]);
	at[i].y = (int16_t) (GUI_H / 2 + ((int) p.y - (int) L.p.y) / metres[level]);
	places++;
	return i;
}

static int near(int i)
{
	int m = margin[level];

	return at[i].x > -m && at[i].x < GUI_W + m && at[i].y > -m && at[i].y < GUI_H + m;
}

/* Where the streets begin: his place, or the nearest street to a roof, a tunnel, a sewer. */
static unsigned begins(void)
{
	CcPlace p;
	unsigned n, best = L.s.place;
	long x, y, far = -1;

	if (L.p.kind <= CC_PARK) return best;
	for (n = 0; n < L.w.places; n++) {
		if (!cc_place(L.world, &L.w, n, &p) || p.kind > CC_PARK) continue;
		x = (long) p.x - L.p.x; y = (long) p.y - L.p.y;
		x = x * x + y * y;
		if (far < 0 || x < far) { far = x; best = n; }
	}
	return best;
}

/* The streets, from there on. */
static void walk(unsigned from)
{
	CcPlace p;
	uint16_t way[4];
	CcExtra row[16];
	int i, k, d;
	unsigned first = 0;

	places = links = 0;
	add(from);
	for (i = 0; i < places; i++) {
		if (!near(i) || !cc_place(L.world, &L.w, at[i].n, &p)) continue;
		(void) cc_ways(L.world, &L.w, at[i].n, way);
		for (d = 0; d < 4; d++) {
			if (p.out[d] == CC_NONE || (k = add(p.out[d])) < 0) continue;
			if ((k < i && near(k)) || links == LINKS) continue;	/* it is there */
			piece[links].a = (uint8_t) i; piece[links].b = (uint8_t) k;
			piece[links++].name = way[d];
		}
	}
	/* and those from post to post */
	while ((k = cc_extras(L.world, &L.w, first, row, 16)) > 0) {
		first += (unsigned) k;
		while (k-- > 0) {
			if (row[k].from > row[k].to || links == LINKS) continue;
			for (i = 0; i < places && at[i].n != row[k].from; i++) ;
			for (d = 0; d < places && at[d].n != row[k].to; d++) ;
			if (i == places || d == places || (!near(i) && !near(d))) continue;
			piece[links].a = (uint8_t) i; piece[links].b = (uint8_t) d;
			piece[links++].name = row[k].name;
		}
	}
}

static void line(int i, int thick)
{
	int x = at[piece[i].a].x, y = at[piece[i].a].y;
	int dx = at[piece[i].b].x - x, dy = at[piece[i].b].y - y, n, j, a, b;

	n = dx < 0 ? -dx : dx;
	if (n < (dy < 0 ? -dy : dy)) n = dy < 0 ? -dy : dy;
	for (j = 0; j <= n; j++) {
		a = x + (n ? dx * j / n : 0); b = y + (n ? dy * j / n : 0);
		if (thick) gui_fill(a - 1, b - 1, a + 1, b + 1, 1);
		else gui_pixel(a, b, 1);
	}
}

/* Write the name on its street, where there is room: at the middle of a piece, else
 * at three quarters, else at a quarter. */
static void write_name(unsigned name)
{
	char t[CC_NAME];
	static const uint8_t part[3] = { 2, 3, 1 };
	int i, j, k, x, y, w;

	if (labels == LABELS || !cc_name(L.world, &L.w, name, t)) return;
	w = 4 * (int) strlen(t) + 2;
	for (j = 0; j < 3 * links; j++) {
		i = j % links;
		if (piece[i].name != name) continue;
		x = part[j / links];
		y = (at[piece[i].a].y * (4 - x) + at[piece[i].b].y * x) / 4 - 4;
		x = (at[piece[i].a].x * (4 - x) + at[piece[i].b].x * x) / 4 - w / 2;
		if (y < 0 || y + 8 >= GUI_H || x + w / 2 < 0 || x + w / 2 >= GUI_W) continue;
		if (x < 0) x = 0;
		if (x + w >= GUI_W) x = GUI_W - 1 - w;
		if (x < GUI_W / 2 + 7 && x + w > GUI_W / 2 - 7 && y < GUI_H / 2 + 7 && y + 8 > GUI_H / 2 - 7) continue;
		for (k = 0; k < labels; k++)
			if (x <= label[k].x1 + 1 && x + w >= label[k].x0 - 1 && y <= label[k].y1 + 1 &&
			    y + 8 >= label[k].y0 - 1) break;
		if (k < labels) continue;
		label[labels].x0 = (uint8_t) x; label[labels].y0 = (uint8_t) y;
		label[labels].x1 = (uint8_t) (x + w); label[labels++].y1 = (uint8_t) (y + 8);
		gui_fill(x, y, x + w, y + 8, 0);
		gui_frame(x, y, x + w, y + 8);
		gui_text(x + 2, y + 2, t, 0);
		return;
	}
}

/* The picture at this level. */
static void plan(unsigned from)
{
	static const char hint[] = "^ v zoom";
	uint16_t way[4];
	unsigned street = CC_NONE;
	int i, j, d;

	(void) cc_ways(L.world, &L.w, from, way);
	/* the street he came along, else the first one here */
	for (d = 0; d < 4; d++) if (L.p.out[d] != CC_NONE && L.p.out[d] == L.s.from) street = way[d];
	for (d = 0; d < 4 && street == CC_NONE; d++) street = way[d];
	walk(from);
	gui_clear();
	for (i = 0; i < links; i++) line(i, piece[i].name == street);
	for (i = 0; i < places && level == 0; i++) gui_fill(at[i].x - 1, at[i].y - 1, at[i].x + 1, at[i].y + 1, 1);
	for (j = -5; j <= 5; j++) for (i = -5; i <= 5; i++) {
		d = i * i + j * j;
		if (d <= 30) gui_pixel(GUI_W / 2 + i, GUI_H / 2 + j, d >= 17 || d <= 5);
	}
	d = 4 * (int) sizeof hint - 1;		/* the hint takes the corner before the names do */
	labels = 1;
	label[0].x0 = 0; label[0].y0 = GUI_H - 9; label[0].x1 = (uint8_t) d; label[0].y1 = GUI_H - 1;
	gui_fill(0, GUI_H - 9, d, GUI_H - 1, 0);
	gui_text(1, GUI_H - 7, hint, 0);
	write_name(street);
	for (d = 0; d < 4; d++) if (way[d] != CC_NONE && way[d] != street && (d < 2 || way[d] != way[d - 2])) write_name(way[d]);
	for (i = 0; i < links; i++) {
		for (j = 0; j < i && piece[j].name != piece[i].name; j++) ;
		if (j < i || piece[i].name == street) continue;	/* not the first of its name */
		for (d = 0; d < 4 && way[d] != piece[i].name; d++) ;
		if (d == 4) write_name(piece[i].name);
	}
	gui_flush();
}

int main(void)
{
	unsigned from;
	int k, map;

	loti_start(0);
	loti_place();
	map = L.s.tale == CCT_ZOOM;
	L.s.tale = CCT_START;
	level = map ? LEVELS - 1 : 0;
	from = begins();
	for (;;) {
		plan(from);
		LOTI_TOUCH(TOUCH_OK);
		do {
			k = loti_key(KEY_OK | KEY_BACK | KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT, 0);
		} while ((k == KEY_UP && level == 0) || (k == KEY_DOWN && level == LEVELS - 1 && !map));
		if (k == KEY_UP) { level--; continue; }
		if (k == KEY_DOWN && level < LEVELS - 1) { level++; continue; }
		break;
	}
	loti_scene(map ? CCS_MAP : CCS_WALK);
	return 0;
}
