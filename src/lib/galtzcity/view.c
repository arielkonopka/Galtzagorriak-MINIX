/* SPDX-License-Identifier: GPL-3.0-or-later
 * view - what a place of the city looks like (view.h).
 */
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

void view_make(const CcPlace *p, unsigned n, int below, View v)
{
	const uint8_t *k = look[p->kind];
	uint32_t r = ((uint32_t) n + 1) * 2654435761UL;
	int x, y, t;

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
		if (p->kind == CC_STREET &&
		    (p->out[CC_N] != CC_NONE || p->out[CC_S] != CC_NONE)) v[1][x] = V_ZEBRA;
	}
	if (p->out[CC_W] == CC_NONE) v[1][0] = k[3];
	if (p->out[CC_E] == CC_NONE) v[1][VIEW_W - 1] = k[3];
	if (p->out[CC_V] != CC_NONE) {
		t = V_LADDER;			/* up again */
		if (p->kind <= CC_STATION)
			t = below == CC_SEWER ? V_MANHOLE : below == CC_ROOF ? V_PIPE : V_STAIRS;
		else if (p->kind == CC_ROOF) t = V_PIPE;
		v[1][VIEW_DOOR] = (uint8_t) t;
	}
	if (p->kind == CC_VAULT) v[0][5] = V_APPLE;
	/* who or what stands at 5, 0 */
	if (p->poi == CC_BISON_OUT) x = V_BISON_OUT;
	else if (p->poi == CC_HAIRY) x = V_HAIRY;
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
	else return;
	v[0][5] = (uint8_t) x;
	if (x == V_ANATOL) v[0][6] = V_HORSE;
	if (x == V_TRAM) v[0][6] = V_TRAM2;
	if (x == V_BISON || x == V_BISON_OUT) v[0][6] = (uint8_t) x;
}

int view_free(View v, int hx, int hy)
{
	int y = (hy + 1) / 2;

	return hx >= 0 && hx <= 2 * VIEW_W - 2 && hy >= 0 && hy <= 2 * VIEW_H - 2 &&
	       v[y][hx / 2] < V_SOLID && v[y][(hx + 1) / 2] < V_SOLID;
}

void view_enter(int dir, int *hx, int *hy)
{
	*hx = dir == CC_E ? 0 : dir == CC_W ? 2 * VIEW_W - 2 : dir == CC_V ? 2 * VIEW_DOOR : 7;
	*hy = dir == CC_N ? 2 * VIEW_H - 2 : dir == CC_S ? 0 : 2;
}

int view_step(const CcPlace *p, View v, int *hx, int *hy, int dir)
{
	int x = *hx + (dir == CC_E) - (dir == CC_W);
	int y = *hy + (dir == CC_S) - (dir == CC_N);

	if (x < 0 || x > 2 * VIEW_W - 2 || y < 0 || y > 2 * VIEW_H - 2)
		return p->out[dir] == CC_NONE ? 0 : 2;
	if (!view_free(v, x, y)) return 0;
	*hx = x; *hy = y;
	return 1;
}

int view_door(const CcPlace *p, int hx, int hy)
{
	return p->out[CC_V] != CC_NONE && (hy + 1) / 2 == 1 &&
	       hx >= 2 * VIEW_DOOR - 1 && hx <= 2 * VIEW_DOOR + 1;
}
