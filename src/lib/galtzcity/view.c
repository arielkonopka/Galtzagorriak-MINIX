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

int view_h = VIEW_H;

/* One for each roundabout, though most are several places. */
int view_round(unsigned n)
{
	static const uint16_t round[] = { 42, 158, 163, 186, 440, 463, 474, 777, 885, 1413, 2213, 2615 };
	unsigned i;

	for (i = 0; i < sizeof round / sizeof round[0]; i++) if (round[i] == n) return 1;
	return 0;
}

int view_top(int hy)
{
	int y = 8 * (hy - 2);

	return y < 0 ? 0 : y > 16 * (view_h - VIEW_H) ? 16 * (view_h - VIEW_H) : y;
}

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
	if (p->kind == CC_VAULT) v[0][5] = V_APPLE;
lives:
	if (CC_POSTED(p)) v[2][5] = V_WAITS;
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

void view_make(const CcPlace *p, unsigned n, int below, Street v)
{
	uint32_t r = ((uint32_t) n + 7) * 2654435761UL;
	int x, y, t, ways;

	make(p, n, below, v);
	for (ways = t = 0; t < CC_V; t++) ways += p->out[t] != CC_NONE;
	view_h = p->kind == CC_STREET && p->look == 0 && ways > 2 ? VIEW_TALL : VIEW_H;
	if (view_h == VIEW_H) return;
	memcpy(v[4], v[2], VIEW_W);
	memcpy(v[3], v[1], VIEW_W);
	memcpy(v[2], v[1], VIEW_W);
	memcpy(v[1], v[0], VIEW_W);
	if (p->out[CC_V] != CC_NONE) v[2][VIEW_DOOR] = V_ROAD;
	for (y = 0; y < VIEW_TALL; y += VIEW_TALL - 1)	/* and a row more at each end */
		for (x = 0; x < VIEW_W; x++) {
			t = look[CC_STREET][4 + next(&r) % 8];
			v[y][x] = (uint8_t) (x == 3 || x == 4 ? v[y ? 4 : 1][x] : t != V_PAVE ? t : (int) (next(&r) & 1));
		}
	if (!view_round(n)) return;
	for (y = 1; y < 5; y++) for (x = 2; x < 6; x++) {
		t = v[y][x];
		if (V_GUEST(t) || t == V_WAITS || (y == VIEW_WAY && x == VIEW_DOOR && p->out[CC_V] != CC_NONE)) continue;
		v[y][x] = x > 2 && x < 5 && y > 1 && y < 4 ? V_GRASS : V_ROAD;
	}
}

int view_free(View v, int hx, int hy)
{
	int y = (hy + 1) / 2;

	return hx >= 0 && hx <= 2 * VIEW_W - 2 && hy >= 0 && hy <= 2 * view_h - 2 &&
	       v[y][hx / 2] < V_SOLID && v[y][(hx + 1) / 2] < V_SOLID;
}

void view_enter(int dir, int *hx, int *hy)
{
	*hx = dir == CC_E ? 0 : dir == CC_W ? 2 * VIEW_W - 2 : dir == CC_V ? 2 * VIEW_DOOR : 7;
	*hy = dir == CC_N ? 2 * view_h - 2 : dir == CC_S ? 0 : VIEW_MID;
}

int view_step(const CcPlace *p, View v, int *hx, int *hy, int dir)
{
	int x = *hx + (dir == CC_E) - (dir == CC_W);
	int y = *hy + (dir == CC_S) - (dir == CC_N);

	if (x < 0 || x > 2 * VIEW_W - 2 || y < 0 || y > 2 * view_h - 2)
		return p->out[dir] == CC_NONE ? 0 : 2;
	if (!view_free(v, x, y)) return 0;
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

/* The ground is flooded from Loti on, a step at a time, until it gets there. */
int view_hunt(View v, int *x, int *y, int hx, int hy)
{
	uint16_t on[2 * VIEW_TALL - 1], was[2 * VIEW_TALL - 1];
	int i, j, d, more = 1;

	memset(on, 0, sizeof on);
	on[hy] = (uint16_t) (1 << hx);
	while (more) {
		for (d = 0; d < 4; d++) {
			i = *x + (d == CC_E) - (d == CC_W); j = *y + (d == CC_S) - (d == CC_N);
			if (i < 0 || j < 0 || i > 2 * VIEW_W - 2 || j > 2 * view_h - 2 || !(on[j] >> i & 1)) continue;
			*x = i; *y = j;
			return 1;
		}
		memcpy(was, on, sizeof was);
		for (more = j = 0; j < 2 * view_h - 1; j++) for (i = 0; i < 2 * VIEW_W - 1; i++) {
			if (on[j] >> i & 1 || !view_free(v, i, j)) continue;
			if (!((i && was[j] >> (i - 1) & 1) || was[j] >> (i + 1) & 1 || (j && was[j - 1] >> i & 1) ||
			      (j < 2 * view_h - 2 && was[j + 1] >> i & 1))) continue;
			on[j] |= (uint16_t) (1 << i);
			more = 1;
		}
	}
	return 0;
}

int view_touch(int cell, int hx, int hy, int dir)
{
	int x = hx + (dir == CC_E) - (dir == CC_W);
	int y = hy + (dir == CC_S) - (dir == CC_N);

	return cell && (y + 1) / 2 == (cell - 1) / VIEW_W &&
	       (x / 2 == (cell - 1) % VIEW_W || (x + 1) / 2 == (cell - 1) % VIEW_W);
}

/* What Loti can get at: a bit for each way out, 32 for the one who lives here,
 * 64 for the cell. */
static unsigned reach(const CcPlace *p, View v, int hx, int hy, int cell)
{
	uint16_t on[2 * VIEW_TALL - 1];
	unsigned got = 0;
	int more = 1, x, y, a, b, d, e;

	memset(on, 0, sizeof on);
	on[hy] = (uint16_t) (1 << hx);
	while (more)
		for (more = y = 0; y < 2 * view_h - 1; y++) for (x = 0; x < 2 * VIEW_W - 1; x++) {
			if (!(on[y] >> x & 1)) continue;
			if (view_door(p, x, y)) got |= 1 << CC_V;
			for (d = 0; d < CC_V; d++) {
				a = x; b = y;
				e = view_step(p, v, &a, &b, d);
				if (e == 2) got |= 1 << d;
				if (e == 1 && !(on[b] >> a & 1)) { on[b] |= (uint16_t) (1 << a); more = 1; }
				if (e == 0 && view_touch(cell, x, y, d)) got |= 64;
				if (e == 0 && (view_touch(VIEW_HOME, x, y, d) || view_touch(VIEW_HOME + 1, x, y, d))) got |= 32;
			}
		}
	return got;
}

int view_ground(const CcPlace *p) { return look[p->look == CC_QUAY ? CC_PARK : p->kind][0]; }

int view_spot(const CcPlace *p, View v, int hx, int hy, unsigned r)
{
	unsigned all = reach(p, v, hx, hy, 0), got;
	int i, c, x, y, t;

	if (CC_ON_BRIDGE(p)) return 0;	/* there is only the road */
	/* on free ground, or else in the place of a tree or a wall */
	for (i = 0; i < VIEW_W * 4; i++) {
		c = (int) ((r + (unsigned) i) % (VIEW_W * 2));
		x = c % VIEW_W; y = c / VIEW_W ? VIEW_LOW : VIEW_UP;
		if (x == 3 || x == 4 || ((t = v[y][x]) >= V_SOLID) != (i >= VIEW_W * 2)) continue;
		if (t == V_WAITS || (y == VIEW_UP && p->poi >= CC_SIREN && (x == 5 || x == 6))) continue;
		if (p->look == CC_QUAY && x == VIEW_W - 1) continue;	/* the river */
		v[y][x] = V_WAITS;
		got = view_free(v, hx, hy) ? reach(p, v, hx, hy, 1 + x + VIEW_W * y) : 0;
		v[y][x] = (uint8_t) t;
		if (got == (all | 64)) return 1 + x + VIEW_W * y;
	}
	return 0;
}

int view_folk(const CcPlace *p, unsigned n, View v)
{
	int i, c, east, y;

	for (i = 0; i < 8; i++) {	/* at first not by a closed end */
		c = (int) ((n * 7 / 3 + (unsigned) i) & 3);
		east = c & 1; y = c & 2 ? VIEW_LOW : VIEW_UP;
		if (east && y == VIEW_UP && p->poi >= CC_SIREN) continue;	/* somebody lives there */
		if (east && y == VIEW_LOW && CC_POSTED(p)) continue;		/* the post */
		if (i < 4 && p->out[east ? CC_E : CC_W] == CC_NONE && p->out[east ? CC_W : CC_E] != CC_NONE) continue;
		c = (east ? 5 : 0) + VIEW_W * y;
		memset(&v[y][c % VIEW_W], V_WAITS, 3);
		return c + 1;
	}
	return 0;
}
