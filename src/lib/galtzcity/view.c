/* SPDX-License-Identifier: GPL-3.0-or-later
 * view - what a place of the city looks like (view.h).
 */
#include <string.h>
#include "view.h"

/* For each kind of place: two grounds, the middle row, a wall, and what
 * stands in the corners (V_PAVE: nothing). */
static const uint8_t look[CC_KINDS][12] = {
	{ V_PAVE, V_PAVE2, V_ROAD, V_TOWER,
	  V_HOUSE, V_FRONT, V_SHOP, V_TOWER, V_TREE, V_LAMP, V_BIN, V_PAVE },
	{ V_GRASS, V_GRASS2, V_PATH, V_BUSH,
	  V_TREE, V_TREE, V_BUSH, V_POND, V_BENCH, V_TREE, V_PAVE, V_PAVE },
	{ V_FLOOR, V_FLOOR, V_FLOOR, V_BRICK,
	  V_PILLAR, V_METRO, V_BENCH, V_PILLAR, V_BIN, V_PAVE, V_PAVE, V_PAVE },
	{ V_NICHE, V_NICHE, V_RAILS, V_BRICK,
	  V_BRICK, V_BRICK, V_BRICK, V_BRICK, V_PILLAR, V_BRICK, V_PAVE, V_PAVE },
	{ V_WALK, V_WALK, V_WALK, V_BRICK,
	  V_BRICK, V_WATER, V_WATER, V_BRICK, V_WATER, V_BRICK, V_PAVE, V_PAVE },
	{ V_GRAVEL, V_GRAVEL2, V_GRAVEL, V_GAP,
	  V_CHIMNEY, V_ANTENNA, V_SKYLIGHT, V_GAP, V_CHIMNEY, V_PAVE, V_PAVE, V_PAVE },
	{ V_FLOOR, V_WALK, V_FLOOR, V_BRICK,
	  V_PILLAR, V_BRICK, V_PILLAR, V_BRICK, V_BRICK, V_PAVE, V_PAVE, V_PAVE },
};

static unsigned next(uint32_t *r)
{
	*r ^= *r << 13; *r ^= *r >> 17; *r ^= *r << 5;
	return (unsigned) (*r >> 9);
}

int view_w = VIEW_W, view_h = VIEW_H;

/* The screen follows Loti as far as the street goes. */
static int scroll(int at, int half, int tiles, int shown)
{
	int y = 8 * (at - half), most = 16 * (tiles - shown);

	return y < 0 ? 0 : y > most ? most : y;
}

int view_top(int hy) { return scroll(hy, 2, view_h, VIEW_H); }
int view_side(int hx) { return scroll(hx, 7, view_w, VIEW_W); }

static void make(const CcPlace *p, unsigned n, int below, View v)
{
	const uint8_t *k = look[p->look == CC_QUAY ? CC_PARK : p->kind];
	uint32_t r = ((uint32_t) n + 1) * 2654435761UL;
	int x, y, t;

	if (p->look == CC_ALIKE) {	/* n does not matter: they are all this one */
		for (y = 0; y < VIEW_H; y++) for (x = 0; x < VIEW_W; x++)
			v[y][x] = (uint8_t) (y == 1 ? V_ROAD : x == 0 || x == VIEW_W - 1 ? V_TREE : V_BLOCK);
		for (y = 0; y < VIEW_H; y++) { v[y][3] = V_LANE_W; v[y][4] = V_LANE_E; }
		v[1][3] = v[1][4] = V_CROSS;
		/* every way is there, and some are closed by a gate */
		for (x = 3; x < 5; x++) {
			if (p->out[CC_N] == CC_NONE) v[0][x] = V_GATE;
			if (p->out[CC_S] == CC_NONE) v[2][x] = V_GATE;
		}
		if (p->out[CC_W] == CC_NONE) v[1][0] = V_GATE;
		if (p->out[CC_E] == CC_NONE) v[1][VIEW_W - 1] = V_GATE;
		goto lives;
	}
	if (p->look == CC_RAILWAY) {	/* room to step aside on both sides of the train */
		t = p->out[CC_E] == CC_NONE && p->out[CC_W] == CC_NONE;
		for (y = 0; y < VIEW_H; y++) for (x = 0; x < VIEW_W; x++)
			v[y][x] = (uint8_t) (!t ? y == 1 ? V_RAILS : V_NICHE : x == 3 ? V_TRACK_W : x == 4 ? V_TRACK_E :
				x == 2 || x == 5 ? V_NICHE : V_BRICK);
		if (!t && p->out[CC_W] == CC_NONE) v[0][0] = v[1][0] = v[2][0] = V_BRICK;
		if (!t && p->out[CC_E] == CC_NONE) v[0][VIEW_W - 1] = v[1][VIEW_W - 1] = v[2][VIEW_W - 1] = V_BRICK;
		goto lives;
	}
	if (p->look == CC_UNDERPASS) {	/* brick, a road, and a pavement to let cars by */
		int along = p->out[CC_E] != CC_NONE || p->out[CC_W] != CC_NONE;
		int across = p->out[CC_N] != CC_NONE || p->out[CC_S] != CC_NONE;

		for (y = 0; y < VIEW_H; y++) for (x = 0; x < VIEW_W; x++) {
			t = V_BRICK;
			if (along && y && !(x == 0 && p->out[CC_W] == CC_NONE) &&
			    !(x == VIEW_W - 1 && p->out[CC_E] == CC_NONE)) t = y == 1 ? V_ROAD : V_PAVE;
			if (across && x > 1 && x < 6 && !(y == 0 && p->out[CC_N] == CC_NONE) &&
			    !(y == 2 && p->out[CC_S] == CC_NONE))
				t = x == 2 || x == 5 ? (along && y == 1 ? V_ROAD : V_PAVE) :
				    along && y == 1 ? V_CROSS : x == 3 ? V_LANE_W : V_LANE_E;
			v[y][x] = (uint8_t) t;
		}
		if (p->out[CC_V] != CC_NONE) v[1][VIEW_DOOR] = below == CC_ROOF ? V_LADDER : V_STAIRS;
		goto lives;
	}
	next(&r);
	for (y = 0; y < VIEW_H; y++)
		for (x = 0; x < VIEW_W; x++) {
			t = y == 1 ? k[2] : k[next(&r) % 3 == 0];
			if (y != 1 && x != 3 && x != 4) {
				t = k[4 + next(&r) % 8];
				if (t == V_PAVE) t = k[next(&r) % 2];
			}
			v[y][x] = (uint8_t) t;
		}
	/* the ways that are not there are walled up */
	for (x = 3; x < 5; x++) {
		if (p->out[CC_N] == CC_NONE) v[0][x] = k[3];
		if (p->out[CC_S] == CC_NONE) v[2][x] = k[3];
	}
	if (p->kind == CC_STREET && p->look != CC_QUAY &&
	    (p->out[CC_N] != CC_NONE || p->out[CC_S] != CC_NONE)) {
		/* a street that crosses this one, or the only one here */
		for (y = 0; y < VIEW_H; y += 2) {
			if (p->out[y ? CC_S : CC_N] == CC_NONE) continue;
			v[y][3] = V_LANE_W; v[y][4] = V_LANE_E;
		}
		if (p->out[CC_W] == CC_NONE && p->out[CC_E] == CC_NONE) {
			for (x = 1; x < VIEW_W - 1; x++) v[1][x] = k[x & 1];
			v[1][3] = V_LANE_W; v[1][4] = V_LANE_E;
		} else {
			v[1][3] = v[1][4] = V_CROSS;
			if (p->out[CC_E] != CC_NONE) v[1][5] = V_ZEBRA;
		}
	}
	if (p->out[CC_W] == CC_NONE) v[1][0] = k[3];
	if (p->out[CC_E] == CC_NONE) v[1][VIEW_W - 1] = k[3];
	for (x = 0; CC_ON_BRIDGE(p) && x < VIEW_W; x++) {
		v[0][x] = V_RAIL_N; v[1][x] = V_ROAD; v[2][x] = V_RAIL_S;
	}
	if (p->look == CC_BRIDGE && p->out[CC_E] == CC_NONE) v[1][VIEW_W - 1] = V_BARRIER;
	if (p->look == CC_BORDER) {	/* the guard opens the barrier */
		for (x = 5; x < VIEW_W; x++) { v[0][x] = (uint8_t) (V_BOARD + x - 5); v[1][x] = V_BEYOND; }
		v[(VIEW_BOOTH - 1) / VIEW_W][(VIEW_BOOTH - 1) % VIEW_W] = V_BOOTH;
		v[(VIEW_BARRIER - 1) / VIEW_W][(VIEW_BARRIER - 1) % VIEW_W] = V_BARRIER;
	}
	if (p->look >= CC_MOUTH) {	/* a wall of brick with the road going in */
		t = p->look - CC_MOUTH;
		for (x = 0; x < VIEW_W; x++) if (!(t & 1) && x != 3 && x != 4) v[t][x] = V_BRICK;
		for (y = 0; t & 1 && y < VIEW_H; y += 2) v[y][t == CC_E ? VIEW_W - 1 : 0] = V_BRICK;
	}
	for (y = 0; p->look == CC_QUAY && y < VIEW_H; y++) v[y][VIEW_W - 1] = V_WATER;
	if (p->out[CC_V] != CC_NONE) {
		t = V_LADDER;			/* up again */
		if (p->kind <= CC_STATION)
			t = below == CC_SEWER ? V_MANHOLE : below == CC_ROOF ? V_PIPE : V_STAIRS;
		else if (p->kind == CC_ROOF) t = V_PIPE;
		v[1][VIEW_DOOR] = (uint8_t) t;
	}
	if (p->kind == CC_VAULT) { v[0][5] = V_APPLE; v[1][VIEW_DOOR] = V_STAIRS; }	/* up to the car park */
lives:
	/* who or what stands at 5, 0 */
	if (p->poi == CC_BISON_OUT) x = V_BISON_OUT;
	else if (p->poi == CC_HAIRY) x = V_HAIRY;
	else if (p->poi >= CC_MELT) x = V_MELT + p->poi - CC_MELT;
	else if (p->poi >= CC_REMOTE) x = V_REMOTE + p->poi - CC_REMOTE;
	else if (p->poi >= CC_SPHINX) x = V_HERE;
	else if (p->poi >= CC_BAL) x = V_BAL + p->poi - CC_BAL;
	else if (p->poi >= CC_PAF) x = V_PAF;
	else if (p->poi >= CC_SLAB) x = V_SLAB;
	else if (p->poi >= CC_ZOGG) x = V_ZOGG + p->poi - CC_ZOGG;
	else if (p->poi == CC_CULTURE) x = V_CULTURE;
	else if (p->poi == CC_SECRET) x = V_TRAM;
	else if (p->poi >= CC_FURMAN) x = V_FURMAN + p->poi - CC_FURMAN;
	else if (p->poi == CC_ROMEK) x = V_ROMEK;
	else if (p->poi == CC_SPADE) x = V_SPADE;
	else if (p->poi >= CC_MOLE) x = V_MOLE;
	else if (p->poi == CC_STEELMAN) x = V_STEELMAN;
	else if (p->poi == CC_TOLEK) x = V_TOLEK;
	else if (p->poi >= CC_GRATE) x = V_GRATE;
	else if (p->poi == CC_ZBYSZEK) x = V_ZBYSZEK;
	else if (p->poi >= CC_DANDELION) x = V_DANDELION;
	else if (p->poi == CC_FRANCIS) x = V_FRANCIS;
	else if (p->poi >= CC_HIPSTER) x = V_HIPSTER + p->poi - CC_HIPSTER;
	else if (p->poi == CC_JANUSZ) x = V_JANUSZ;
	else if (p->poi >= CC_STOP) x = V_TRAM;
	else if (p->poi >= CC_SEBASTIAN) x = V_SEBASTIAN;
	else if (p->poi >= CC_BREAD) x = V_BREAD + p->poi - CC_BREAD;
	else if (p->poi >= CC_ANATOL) x = V_ANATOL;
	else if (p->poi >= CC_KLOBUK) x = V_KLOBUK + p->poi - CC_KLOBUK;
	else if (p->poi >= CC_SIREN) x = V_SIREN;
	else return;	/* nobody */
	v[0][5] = (uint8_t) x;
	if (x == V_ANATOL) v[0][6] = V_HORSE;
	if (x == V_TRAM || x == V_SITS) v[0][6] = V_TRAM2;
	if (x == V_SAUCER) v[0][6] = V_SAUCER2;
	if (x == V_BISON || x == V_BISON_OUT) v[0][6] = (uint8_t) x;
}

static const ViewMark marks[] = {
	{ 1540, V_MARKS, 5, 5, 2, 2, 0 },		/* Copernicus: he has his own name and words */
	{ 1979, V_MARKS + 4, 1, 0, 2, 3, 1 },		/* Sigismund's Column */
	{ 777, V_MARKS + 10, 5, 6, 2, 3, 2 },		/* the palm, beside the middle */
	{ 838, V_MARKS + 16, 0, 1, 3, 2, 3 },		/* Chopin */
	{ 503, V_MARKS + 22, 5, 1, 3, 2, 4 },		/* the Rotunda */
	{ 567, V_MARKS + 28, 9, 0, 7, 3, 5 },		/* Wars, Sawa and Junior */
	{ 792, V_MARKS + 49, 1, 0, 5, 3, 6 },		/* Hala Mirowska, and its twin */
	{ 792, V_MARKS + 49, 10, 0, 5, 3, 7 },
	{ CC_STADIUM, V_MARKS + 64, 0, 0, 7, 3, MARK_STADIUM },		/* the National Stadium */
	{ CC_TARASY, V_MARKS + 85, 0, 0, 3, 3, MARK_TARASY },
	{ 1326, V_MARKS + 94, 0, 1, 3, 2, MARK_PUB + PUB_MAGNETIC },
	{ 322, V_MARKS + 100, 0, 1, 3, 2, MARK_PUB + PUB_ROMANTIC },
	{ 583, V_MARKS + 106, 0, 1, 3, 2, MARK_PUB + PUB_BILBAO },
	{ 1645, V_MARKS + 112, 0, 1, 3, 2, MARK_PUB + PUB_BUTTON },
	{ 2655, V_MARKS + 118, 0, 1, 3, 2, MARK_PUB + PUB_CORPSE },
	{ 2357, V_MARKS + 124, 0, 1, 3, 2, MARK_PUB + PUB_ROBOT },
	{ 2188, V_MARKS + 130, 0, 1, 3, 2, MARK_PUB + PUB_LOWEST },
	{ 2502, V_MARKS + 136, 0, 1, 3, 2, MARK_PUB + PUB_HIGH },
	{ 182, V_MARKS + 142, 0, 1, 3, 2, MARK_PUB + PUB_KOSZYKI },
	{ 242, V_MARKS + 148, 0, 1, 3, 2, MARK_PUB + PUB_PARLOR },
	{ 1894, V_MARKS + 154, 0, 1, 3, 2, MARK_PUB + PUB_SOLAR },
	{ 240, V_MARKS + 160, 0, 1, 3, 2, MARK_PUB + PUB_DOCK },
	{ 218, V_MARKS + 166, 0, 1, 3, 2, MARK_PUB + PUB_CAPTAIN },
	{ 172, V_MARKS + 172, 0, 1, 3, 2, MARK_PUB + PUB_PORT },
	{ 338, V_MARKS + 178, 0, 1, 3, 2, MARK_PUB + PUB_SHARK },
	{ 1770, V_MARKS + 184, 0, 1, 3, 2, MARK_PUB + PUB_OLIVE },
	{ 1710, V_MARKS + 190, 0, 1, 3, 2, MARK_PUB + PUB_MILK },
	{ 1711, V_MARKS + 196, 0, 1, 3, 2, MARK_PUB + PUB_GILL },
	{ CC_GRASSHOPER, V_MARKS + 202, 0, 1, 3, 2, MARK_PUB + PUB_HOPER },
	{ 289, V_MARKS + 208, 0, 1, 3, 2, MARK_PUB + PUB_TOAST },
	{ 1714, V_MARKS + 214, 0, 1, 3, 2, MARK_PUB + PUB_CUTLET },
	{ 1024, V_MARKS + 220, 0, 1, 3, 2, MARK_PUB + PUB_BELT },
	{ 2159, V_MARKS + 226, 0, 1, 3, 2, MARK_PUB + PUB_PIZZA },
	{ 676, V_MARKS + 232, 0, 1, 3, 2, MARK_PUB + PUB_PEA },
	{ CC_SADDLER, V_MARKS + 238, 0, 6, 3, 2, MARK_PUB + PUB_HORSE },	/* on the other side */
	{ CC_ARCADE, V_ARCADE, 0, 1, 3, 2, MARK_ARCADE },	/* in this order: lotiarcade.c */
	{ CC_ARCADE, V_TELEPHONE, 5, 1, 1, 2, MARK_PHONE },
	{ 631, V_LAUGH, 0, 1, 3, 2, MARK_LAUGH },	/* Widok */
	{ 1188, V_DOJO, 0, 1, 3, 2, MARK_DOJO },	/* Biala, which is white */
	{ 2537, V_DOJO + 6, 0, 1, 3, 2, MARK_DOJO + 1 },	/* Stalowa, over the river */
	{ CC_ESPERANTO, V_SCHLEYER, 5, 2, 1, 1, MARK_DUEL },
	{ CC_ZAMENHOF, V_ZAMENHOF, 5, 2, 1, 1, MARK_DUEL + 1 },
	{ CC_ZAMENHOF, V_SCHLEYER, 2, 2, 1, 1, MARK_DUEL },
	{ CC_SENATORSKA, V_DIRECTOR, 5, 2, 1, 1, MARK_FILM },
	{ CC_SENATORSKA, V_FILMCAM, 6, 2, 2, 1, MARK_FILM + 1 },
	{ CC_SENATORSKA, V_FILMTRUCK, 0, 1, 3, 2, MARK_FILM + 2 },
};
/* The Snails: nine in a line, one for each toy in the order of CCT_, so that there are five
 * of each.  Where they stand they stay. */
static const uint16_t snails[5 * CC_TOYS] = {
	900, 297, 1721, 311, 1628, 2485, 2186, 1296, 2317,
	2745, 2687, 2727, 2649, 2422, 312, 1414, 1799, 364,
	1815, 2688, 628, 1261, 1603, 2193, 2132, 2633, 1684,
	2283, 1819, 686, 2315, 2381, 1322, 98, 80, 1292,
	2417, 1661, 2339, 2598, 511, 221, 2518, 1018, 1051,
};
const CcState *view_roaming;
int view_shut;

/* Which Snail stands there, or -1. */
static int snail(unsigned n)
{
	unsigned i;

	for (i = 0; i < sizeof snails / sizeof snails[0]; i++) if (snails[i] == n) return (int) i;
	return -1;
}

/* Schleyer: first here, then there, then in the stadium, and after the duel only in peace.
 * Zamenhof is not in his street while they fight. */
static int away(const ViewMark *m)
{
	int n = view_roaming ? view_roaming->duel : CCDU_NONE;

	if (m->said == MARK_DUEL + 1) return n == CCDU_STADIUM;
	if (m->said != MARK_DUEL) return 0;
	return m->place == CC_ESPERANTO ? n >= CCDU_SENT : n != CCDU_SENT && n != CCDU_PEACE;
}

const ViewMark *view_mark(const CcPlace *p, unsigned n, int i)
{
	static ViewMark moved = { 0, 0, 0, 1, 3, 2, 0 };
	const ViewMark *m;
	int k;

	for (m = marks; m < marks + sizeof marks / sizeof marks[0]; m++)
		if (m->place == n && (m->said || p->poi == CC_COP) && !away(m) && i-- == 0) return m;
	if (i == 0 && (k = snail(n)) >= 0) {
		moved.place = (uint16_t) n;
		moved.tile = V_SNAIL;
		moved.said = (uint8_t) (MARK_SNAIL + k % CC_TOYS);
		return &moved;
	}
	for (k = 0; view_roaming && n && i == 0 && k < CC_ROAMS; k++)
		if (CC_ROAM(view_roaming, k) == n) {
			moved.place = (uint16_t) n;
			moved.tile = (uint16_t) (V_MARKS + 244 + 6 * (k + (k == VIEW_KIOSK ? 2 * CC_KIOSK_LOOK(view_roaming) + view_shut : 0)));
			moved.said = (uint8_t) (MARK_PUB + PUB_JUNK + k);
			return &moved;
		}
	return 0;
}

/* Does a building stand there that stays? */
static int fixed(unsigned n)
{
	const ViewMark *m;

	for (m = marks; m < marks + sizeof marks / sizeof marks[0]; m++) if (m->place == n) return 1;
	return snail(n) >= 0;
}

int view_room(const CcPlace *p, unsigned n)
{
	if (p->kind != CC_STREET || p->look || p->poi || p->size != CC_DEEP) return 0;
	return !fixed(n);
}

void view_roams(CcState *s, int fd, const CcWorld *w, int i)
{
	uint32_t r = (s->seed ^ (s->steps + 1) * 2654435761UL) + (uint32_t) i;	/* the dice stay as they are */
	unsigned n;
	int k, tries;
	CcPlace p;

	for (tries = 0; tries < 2000; tries++) {	/* a third of all places will do */
		r = r * 1664525UL + 1013904223UL;
		n = 1 + (unsigned) (r >> 8) % (w->places - 1U);
		if (n == s->place || n == w->home || n == w->forge) continue;
		for (k = 0; k < CC_ROAMS && CC_ROAM(s, k) != n; k++) ;
		if (k == CC_ROAMS && cc_place(fd, w, n, &p) && view_room(&p, n)) {
			CC_ROAM(s, i) = (uint16_t) n;
			return;
		}
	}
}

void view_settles(CcState *s, int fd, const CcWorld *w)
{
	int i;

	for (i = 0; i < CC_ROAMS; i++)
		if (!CC_ROAM(s, i) || fixed(CC_ROAM(s, i))) view_roams(s, fd, w, i);
}

/* A cell of those that nothing else is in, in the middle of an open square: 1 of 6. */
static int thing(uint32_t *r)
{
	static const uint8_t some[] = { V_TREE, V_LAMP, V_BENCH, V_BIN };

	return next(r) % 6 ? (int) (next(r) & 1) : some[next(r) % sizeof some];
}

/* A plain street, all but its roads.  Beside a road there is a pavement that one can
 * walk along: only lamps stand on it, every third step.  Behind it stands one row of houses, low ones or blocks
 * of two storeys, and never two rows of them on the screen at once; the rest of a long
 * street is lawns and yards.  An advertising column stands in a gap between houses. */
static int plain(const CcPlace *p, unsigned n, int x, int y)
{
	static const uint8_t house[5][2] = {	/* what stands above its ground floor */
		{ V_TOWER, V_TOWER }, { V_TREE, V_HOUSE }, { V_TOWER, V_SHOP }, { V_PAVE, V_FRONT }, { V_TREE, V_SHOP } };
	int half = 2 * y >= view_h, col = x < view_w / 2 ? x : view_w - 1 - x, row, up = 0;
	int road = p->out[CC_N] != CC_NONE || p->out[CC_S] != CC_NONE, along = p->out[CC_E] != CC_NONE || p->out[CC_W] != CC_NONE;
	int here = along ? p->out[half ? CC_S : CC_N] != CC_NONE : road;	/* a road passes in this half */
	/* the two rows of a house in the middle of a long street belong together */
	uint32_t r = ((uint32_t) n * 4U + 1 + (uint32_t) (2 * y > view_h)) * 2654435761UL;
	unsigned a = next(&r), b;

	r += (uint32_t) (y * view_w + x) * 2246822519UL;
	next(&r); b = next(&r);
	if (!VIEW_BROAD) row = y == 0 || y == VIEW_SMALL - 1;	/* one storey */
	else {
		row = y < 2 || y >= view_h - 2 || (view_h > 8 && (y == view_h / 2 || y == view_h / 2 - 1));
		up = y == 0 || y == view_h - 2 || y == view_h / 2 - 1;
	}
	if (row && !(here && col > 1)) {
		int gap = here && !along ? (a >> 7 & 1 ? 1 : view_w - 2) : (int) (a >> 7) % view_w;

		if (along && gap - VIEW_LEFT > 4 && gap - VIEW_LEFT < 7) gap -= 5;	/* not behind the post or who lives here */
		if (a >> 6 & 1 && x == gap) return up ? V_PAVE : V_BIN;
		if (!VIEW_BROAD && b % 6 == 0) return V_TREE;
	}
	if (row && !(here && col > 1)) return house[(a + (unsigned) x * (1 + a / 8 % 4)) % 5][!up];
	if (here && col == 2 ? (y + (int) a) % 3 == 0 : (y == VIEW_UP || y == VIEW_LOW) && (x + (int) a) % 3 == 0)
		return V_LAMP;
	if (here && !along && col < 2 && a & 32) return b % 5 == 0 ? V_TREE : V_GRASS + (int) (b / 8 & 1);
	if (here && !along && col == 0 && b % 4 == 0) return b & 8 ? V_BENCH : V_TREE;
	return V_PAVE + (int) (b & 1);
}

/* Of the advertising columns of a street one stays, in a place of 16 columns or rows
 * two that are never on the screen together, and none stands beside somebody, whom a
 * step up would touch too, nor walled in; lamps stand where the others were. */
static void few(const CcPlace *p, unsigned n, Street v)
{
	int all = view_w * view_h, most = all > 8 * VIEW_W ? 2 : 1, i, c, t, open, dx, dy, first = -1;

	for (i = 0; i < all; i++) {
		c = (int) ((n * 37U + (unsigned) i) % (unsigned) all);	/* not always the top one */
		if (!V_POSTERS(p, v[c / view_w][c % view_w])) continue;
		open = (c >= view_w && v[c / view_w - 1][c % view_w] < V_SOLID) ||
		       (c < all - view_w && v[c / view_w + 1][c % view_w] < V_SOLID);
		for (dx = -1; dx < 2; dx += 2)
			if (c % view_w + dx >= 0 && c % view_w + dx < view_w) {
				t = v[c / view_w][c % view_w + dx];
				if (V_GUEST(t) || t == V_WAITS) v[c / view_w][c % view_w] = V_LAMP;
				open |= t < V_SOLID;
			}
		if (!open) v[c / view_w][c % view_w] = V_LAMP;
		if (v[c / view_w][c % view_w] == V_LAMP) continue;
		dx = c % view_w - first % view_w; dy = c / view_w - first / view_w;
		if (first < 0) { first = c; most--; }
		else if (most && (dx >= VIEW_W + 1 || dx <= -VIEW_W - 1 || dy > VIEW_H || dy < -VIEW_H)) most--;
		else v[c / view_w][c % view_w] = V_LAMP;
	}
}

void view_make(const CcPlace *p, unsigned n, int below, Street v)
{
	static const uint8_t wide[CC_SIZES][2] = {
		{ VIEW_W, VIEW_H }, { 16, VIEW_H }, { VIEW_W, 8 }, { 16, 8 }, { VIEW_W, 16 }, { VIEW_W, 8 }, { 16, 16 } };
	uint32_t r = ((uint32_t) n + 7) * 2654435761UL;
	const uint8_t *k = look[p->kind];
	const ViewMark *m;
	CcPlace q = *p;
	View a, b;
	int x, y, i, j, t, dx, dy, tidy;

	view_w = wide[p->size][0]; view_h = wide[p->size][1];
	if (p->size == CC_SMALL && p->kind == CC_STREET && !p->look) view_h = VIEW_SMALL;
	memset(v, V_BRICK, sizeof(Street));
	/* without who lives here and the door this is what the picture is stretched of */
	q.poi = 0; q.out[CC_V] = CC_NONE;
	make(&q, n, below, a);
	tidy = p->kind == CC_STREET && p->look == 0 && p->size != CC_SQUARE && p->size != CC_ROUND_L;
	for (y = 0; y < view_h; y++) for (x = 0; x < view_w; x++) {
		i = x - VIEW_LEFT;
		i = i < 0 ? 0 : i >= VIEW_W ? VIEW_W - 1 : i;
		j = view_h == VIEW_H ? y : y <= VIEW_UP ? 0 : y < VIEW_LOW ? 1 : 2;
		t = a[j][i];
		if (tidy) {
			dx = i == 3 || i == 4; dy = j == 1;
			if (dy && p->out[CC_E] == CC_NONE && p->out[CC_W] == CC_NONE) dy = 0;
			if (!dy && (!dx || (j != 1 && p->out[j ? CC_S : CC_N] == CC_NONE))) t = plain(p, n, x, y);
		}
		if (p->look == 0 && view_h > VIEW_H) {
			dx = 2 * x - view_w + 1; dy = 2 * y - view_h + 1;
			if (dx < 0) dx = -dx;
			if (dy < 0) dy = -dy;
			if (dx == 1 || dy == 1) ;		/* the roads, and what closes them */
			else if (p->size != CC_SQUARE && p->size != CC_ROUND_L) ;
			else if (dy == view_h - 1) t = k[4 + next(&r) % 4];
			else if ((t = thing(&r)) <= V_PAVE2) t = k[t];
			/* an open square has a wall only where it ends */
			if (view_w > VIEW_W && dy == 1 && dx < view_w - 1 && t >= V_SOLID) t = p->size == CC_SQUARE ? V_PAVE : V_ROAD;
			if (view_w > VIEW_W && dx == 1 && dy < view_h - 1 && t >= V_SOLID) t = V_PAVE;
			if (p->size == CC_ROUND_S && dx < 4 && dy < 4) t = dx == 1 && dy == 1 ? V_GRASS : V_ROAD;
			if (p->size == CC_ROUND_L && (dx - 1) * (dx - 1) + (dy - 1) * (dy - 1) < 144)
				t = (dx + 1) * (dx + 1) + (dy + 1) * (dy + 1) > 64 ? V_ROAD :
				    dx == 5 && dy == 5 ? V_TREE : V_GRASS;
		}
		v[y][x] = (uint8_t) t;
	}
	make(p, n, below, b);
	for (y = 0; y < VIEW_H; y++) for (x = 0; x < VIEW_W; x++)
		if (b[y][x] != a[y][x])
			v[y == 0 ? VIEW_UP : y == 1 ? VIEW_WAY : VIEW_LOW][VIEW_LEFT + x] = b[y][x];
	/* one walks up to who lives here from both sides */
	if (tidy && p->poi && v[VIEW_UP][VIEW_LEFT + 7] >= V_SOLID && v[VIEW_UP][VIEW_LEFT + 7] <= V_BENCH)
		v[VIEW_UP][VIEW_LEFT + 7] = V_PAVE;
	if (CC_POSTED(p)) v[VIEW_LOW][VIEW_LEFT + 5] = V_WAITS;
	for (i = 0; (m = view_mark(p, n, i)) != 0; i++)
		for (y = tidy && m->row == 1 ? 0 : m->row; y < m->row + m->h; y++) for (x = m->col; x < m->col + m->w; x++) {
			if (y < m->row) v[y][x] = V_PAVE;	/* no storey over what is not there */
			else if (m->said || v[y][x] != V_COP) v[y][x] = V_WAITS;
		}
	if (p->poi == CC_KEBAB) v[VIEW_LOW][VIEW_LEFT + 2] = V_HERE;	/* the one opposite */
	few(p, n, v);
}

int view_free(View v, int hx, int hy)
{
	int y = (hy + 1) / 2;

	return hx >= 0 && hx <= 2 * VIEW_W - 2 && hy >= 0 && hy <= 2 * VIEW_H - 2 &&
	       v[y][hx / 2] < V_SOLID && v[y][(hx + 1) / 2] < V_SOLID;
}

int view_open(Street v, int hx, int hy)
{
	int y = (hy + 1) / 2;

	return hx >= 0 && hx <= 2 * view_w - 2 && hy >= 0 && hy <= 2 * view_h - 2 &&
	       v[y][hx / 2] < V_SOLID && v[y][(hx + 1) / 2] < V_SOLID;
}

void view_enter(int dir, int *hx, int *hy)
{
	*hx = dir == CC_E ? 0 : dir == CC_W ? 2 * view_w - 2 : dir == CC_V ? 2 * VIEW_DOOR : VIEW_MIDX;
	*hy = dir == CC_N ? 2 * view_h - 2 : dir == CC_S ? 0 : VIEW_MID;
}

int view_step(const CcPlace *p, Street v, int *hx, int *hy, int dir)
{
	int x = *hx + (dir == CC_E) - (dir == CC_W);
	int y = *hy + (dir == CC_S) - (dir == CC_N);

	if (x < 0 || x > 2 * view_w - 2 || y < 0 || y > 2 * view_h - 2)
		return p->out[dir] == CC_NONE ? 0 : 2;
	if (!view_open(v, x, y)) return 0;
	*hx = x; *hy = y;
	return 1;
}

int view_door(const CcPlace *p, int hx, int hy)
{
	return p->out[CC_V] != CC_NONE && (hy + 1) / 2 == VIEW_WAY &&
	       hx >= 2 * VIEW_DOOR - 1 && hx <= 2 * VIEW_DOOR + 1;
}

int view_near(int x, int y, int hx, int hy)
{
	int a = x < hx ? hx - x : x - hx, b = y < hy ? hy - y : y - hy;

	return (a <= 2 && b <= 1) || (a <= 1 && b <= 2);
}

/* A bit for each hx, a word for each hy: where Loti may stand. */
#define ROWS	(2 * VIEW_MOST - 1)
static void ground(Street v, uint32_t *may)
{
	int i, j;

	memset(may, 0, ROWS * sizeof *may);
	for (j = 0; j < 2 * view_h - 1; j++) for (i = 0; i < 2 * view_w - 1; i++)
		if (view_open(v, i, j)) may[j] |= (uint32_t) 1 << i;
}

/* Everybody takes a step to every side; 0: there is nowhere left. */
static int flood(const uint32_t *may, uint32_t *on)
{
	uint32_t up = 0, now, got;
	int j, more = 0;

	for (j = 0; j < 2 * view_h - 1; j++) {
		now = on[j];
		got = (now | now << 1 | now >> 1 | up | (j < ROWS - 1 ? on[j + 1] : 0)) & may[j];
		up = now;
		on[j] = now | got;
		more |= on[j] != now;
	}
	return more;
}

/* The ground is flooded from Loti on, a step at a time, until it gets there. */
int view_hunt(Street v, int *x, int *y, int hx, int hy)
{
	uint32_t may[ROWS], on[ROWS];
	int i, j, d;

	ground(v, may);
	memset(on, 0, sizeof on);
	on[hy] = (uint32_t) 1 << hx;
	do {
		for (d = 0; d < 4; d++) {
			i = *x + (d == CC_E) - (d == CC_W); j = *y + (d == CC_S) - (d == CC_N);
			if (i < 0 || j < 0 || i > 2 * view_w - 2 || j > 2 * view_h - 2 || !(on[j] >> i & 1)) continue;
			*x = i; *y = j;
			return 1;
		}
	} while (flood(may, on));
	return 0;
}

int view_leads(const CcPlace *p, Street v, int hx, int hy)
{
	uint32_t may[ROWS], on[ROWS];
	int x, y;

	ground(v, may);
	memset(on, 0, sizeof on);
	on[hy] = (uint32_t) 1 << hx;
	while (flood(may, on)) ;
	for (y = 0; y < 2 * view_h - 1; y++) for (x = 0; x < 2 * view_w - 1; x++)
		if (on[y] >> x & 1 && ((y == 0 && p->out[CC_N] != CC_NONE) || (y == 2 * view_h - 2 && p->out[CC_S] != CC_NONE) ||
		    (x == 0 && p->out[CC_W] != CC_NONE) || (x == 2 * view_w - 2 && p->out[CC_E] != CC_NONE) || view_door(p, x, y))) return 1;
	return 0;
}

int view_touch(int cell, int hx, int hy, int dir)
{
	int x = hx + (dir == CC_E) - (dir == CC_W);
	int y = hy + (dir == CC_S) - (dir == CC_N);

	return cell && (y + 1) / 2 == (cell - 1) / view_w &&
	       (x / 2 == (cell - 1) % view_w || (x + 1) / 2 == (cell - 1) % view_w);
}

/* Can one who has been everywhere in on walk into the cell? */
static int beside(const uint32_t *may, const uint32_t *on, int cell)
{
	int d, i, x, y;

	if (!cell) return 0;
	for (i = 0; i < 24; i++) {	/* from each place about it, each way */
		d = i & 3;
		x = 2 * ((cell - 1) % view_w) - 1 + i / 4 % 3 - (d == CC_E) + (d == CC_W);
		y = 2 * ((cell - 1) / view_w) - i / 12 - (d == CC_S) + (d == CC_N);
		if (x < 0 || y < 0 || x > 2 * view_w - 2 || y > 2 * view_h - 2 || !(on[y] >> x & 1)) continue;
		x += (d == CC_E) - (d == CC_W); y += (d == CC_S) - (d == CC_N);
		if (x >= 0 && y >= 0 && x <= 2 * view_w - 2 && y <= 2 * view_h - 2 && !(may[y] >> x & 1)) return 1;
	}
	return 0;
}

/* What Loti can get at: a bit for each way out, 32 for the one who lives here,
 * 64 for the cell. */
static unsigned reach(const CcPlace *p, Street v, int hx, int hy, int cell)
{
	uint32_t may[ROWS], on[ROWS];
	unsigned got = 0;
	int x, y, last = 2 * view_w - 2;

	ground(v, may);
	memset(on, 0, sizeof on);
	on[hy] = (uint32_t) 1 << hx;
	while (flood(may, on)) ;
	if (on[0]) got |= 1 << CC_N;
	if (on[2 * view_h - 2]) got |= 1 << CC_S;
	for (y = 0; y < 2 * view_h - 1; y++) {
		if (on[y] & 1) got |= 1 << CC_W;
		if (on[y] >> last & 1) got |= 1 << CC_E;
		for (x = 2 * VIEW_DOOR - 1; x < 2 * VIEW_DOOR + 2; x++)
			if (on[y] >> x & 1 && view_door(p, x, y)) got |= 1 << CC_V;
	}
	for (x = 0; x < 4; x++) if (p->out[x] == CC_NONE) got &= ~(1U << x);
	if (beside(may, on, cell)) got |= 64;
	if (beside(may, on, VIEW_HOME) || beside(may, on, VIEW_HOME + 1)) got |= 32;
	return got;
}

int view_ground(const CcPlace *p) { return look[p->look == CC_QUAY ? CC_PARK : p->kind][0]; }

int view_spot(const CcPlace *p, Street v, int hx, int hy, unsigned r)
{
	unsigned all = reach(p, v, hx, hy, 0), got;
	int i, c, x, y, t;

	if (CC_ON_BRIDGE(p)) return 0;	/* there is only the road */
	/* on free ground, or else in the place of a tree or a wall */
	for (i = 0; i < VIEW_W * 4; i++) {
		c = (int) ((r + (unsigned) i) % (VIEW_W * 2));
		x = c % VIEW_W; y = c / VIEW_W ? VIEW_LOW : VIEW_UP;
		if (x == 3 || x == 4) continue;
		if (y == VIEW_UP && p->poi >= CC_SIREN && (x == 5 || x == 6)) continue;
		if (p->look == CC_QUAY && x == VIEW_W - 1) continue;	/* the river */
		x += VIEW_LEFT;
		if (((t = v[y][x]) >= V_SOLID) != (i >= VIEW_W * 2) || t == V_WAITS) continue;
		c = 1 + x + view_w * y;
		v[y][x] = V_WAITS;
		got = view_open(v, hx, hy) ? reach(p, v, hx, hy, c) : 0;
		v[y][x] = (uint8_t) t;
		if (got == (all | 64)) return c;
	}
	return 0;
}

int view_lies(Street v, int hx, int hy, unsigned r)
{
	uint32_t may[ROWS], on[ROWS];
	int i, x, y, t;

	if (!view_open(v, hx, hy)) return 0;
	ground(v, may);
	memset(on, 0, sizeof on);
	on[hy] = (uint32_t) 1 << hx;
	while (flood(may, on)) ;
	for (i = 0; i < view_w * view_h; i++) {
		t = (int) ((r + (unsigned) i) % (unsigned) (view_w * view_h));
		x = t % view_w; y = t / view_w;
		if (t >= 255 || !(on[2 * y] >> 2 * x & 1) || view_near(2 * x, 2 * y, hx, hy)) continue;
		t = v[y][x];
		if (t == V_PAVE || t == V_PAVE2 || t == V_GRASS || t == V_GRASS2) return 1 + x + view_w * y;
	}
	return 0;
}

int view_folk(const CcPlace *p, unsigned n, Street v)
{
	int i, j, k, c, east, x, y;

	for (i = 0; i < 12; i++) {	/* at first not by a closed end, nor before a column */
		c = (int) ((n * 7 / 3 + (unsigned) i) & 3);
		east = c & 1; y = c & 2 ? VIEW_LOW : VIEW_UP;
		if (east && y == VIEW_UP && p->poi >= CC_SIREN) continue;	/* somebody lives there */
		if (east && y == VIEW_LOW && CC_POSTED(p)) continue;		/* the post */
		if (i < 4 && p->out[east ? CC_E : CC_W] == CC_NONE && p->out[east ? CC_W : CC_E] != CC_NONE) continue;
		x = VIEW_LEFT + (east ? 5 : 0);
		if (v[y][x] == V_WAITS || v[y][x + 2] == V_WAITS) continue;	/* a monument */
		for (c = 0, j = y; j >= 0 && j < view_h; j += y == VIEW_UP ? -1 : 1)
			for (k = 0; k < 3; k++) c |= V_POSTERS(p, v[j][x + k]);
		if (c && i < 8) continue;
		memset(&v[y][x], V_WAITS, 3);
		return 1 + x + view_w * y;
	}
	return 0;
}
