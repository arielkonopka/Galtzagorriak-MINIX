/* SPDX-License-Identifier: GPL-3.0-or-later
 * mallcore - Zlote Tarasy (mallcore.h).
 */
#include "mallcore.h"

/* a-e a door, f-l a counter, * who stands behind the one below, 1 2 customers, H a
 * window, T a table, p a palm, P a pillar, U D the stairs, Xx and Vv a car. */
static const char shops[VIEW_MOST][VIEW_MOST + 1] = {
	"HaHHbHHcHHdHHeHH",
	"................",
	"................",
	"P.*...*..*...*.P",
	"..f...g..h...i..",
	"................",
	"....p....1.p....",
	"H....U....D....H",
	"H..............H",
	"....p......p....",
	"..*..........T..",
	"..j..T..........",
	"..........2.....",
	"p..H.p....p.H..p",
	"................",
	"BBBBBBB..BBBBBBB" };
static const char food[VIEW_MOST][VIEW_MOST + 1] = {
	"HHHHHHHHHHHHHHHH",
	".*.*.*.*.*.*.*..",
	".f.g.h.i.j.k.l..",
	"................",
	"................",
	"..T...T....T..T.",
	"......1.........",
	"p.........D....p",
	"..T..T........T.",
	"............2...",
	"................",
	".T...T...T...T..",
	"................",
	"p..T...T...T...p",
	"................",
	"BBBBBBBBBBBBBBBB" };
static const char cars[VIEW_MOST][VIEW_MOST + 1] = {
	"BBBBBBBUBBBBBBBB",
	"................",
	".XxVvXx..XxXxVv.",
	"PVvXxXx..VvXxXxP",
	"................",
	"................",
	".XxXxVv..XxVvXx.",
	"PXxVvXx..XxXxXxP",
	"................",
	"................",
	".VvXxXx..XxXxVv.",
	"PXxXxXx..VvXxXxP",
	"................",
	".XxVvXx..XxXxXx.",
	"................",
	"BBBBBBBDBBBBBBBB" };
static const char inside[VIEW_H][VIEW_W + 1] = {
	"HH*fHHHH",
	"........",
	"T......p" };

const Food mall_food[MALL_FOODS] = {
	{ 1, 4, 0 }, { 2, 7, 0 }, { 2, 0, 4 }, { 1, 1, 2 }, { 1, -1, 4 }, { 1, 3, 1 }, { 3, 9, 3 } };

static int at(int floor, int x, int y)
{
	int c = floor == MALL_SHOP ? inside[y][x] : floor < 0 ? cars[y][x] :
		floor == MALL_FOOD ? food[y][x] : shops[y][x];

	if (floor > 0 && c == 'B') return 'H';
	if (floor > 0 && floor < MALL_FOOD && y == VIEW_MOST - 1) return 'H';	/* the way out is on 0 */
	if (floor < 0 && (c == 'X' || c == 'x' || c == 'V' || c == 'v') &&
	    ((x - 1) / 2 * 5 + y * 3 - floor) % 7 == 0) return '.';		/* this one has gone */
	return c;
}

void mall_make(int floor, Street v)
{
	int x, y, c;

	view_w = floor == MALL_SHOP ? VIEW_W : VIEW_MOST;
	view_h = floor == MALL_SHOP ? VIEW_H : VIEW_MOST;
	for (y = 0; y < view_h; y++) for (x = 0; x < view_w; x++) {
		c = at(floor, x, y);
		v[y][x] = (uint8_t) (c == '.' ? V_FLOOR : c == 'B' ? V_BRICK : c == 'P' ? V_PILLAR :
			c == 'H' ? M_GOODS : c == 'T' ? M_TABLE : c == 'p' ? M_PALM :
			c == 'U' ? M_UP : c == 'D' ? M_DOWN : c == '*' ? M_KEEPER :
			c == '1' ? M_GUEST : c == '2' ? M_GUEST2 :
			c == 'X' ? M_CAR : c == 'x' ? M_CAR + 1 : c == 'V' ? M_CAR + 2 : c == 'v' ? M_CAR + 3 :
			c <= 'e' ? M_DOOR : M_COUNTER);
	}
}

int mall_tile(int floor, Street v, int x, int y, int goods)
{
	int t = v[y][x];

	if (t >= M_CAR && t <= M_CAR4) return V_CARS + t - M_CAR;
	if (t == M_GOODS) return V_GOODS + goods;
	if (t == M_TABLE) return V_TABLE;
	if (t == M_PALM) return V_PALM;
	if (t == M_UP) return V_UP;
	if (t == M_DOWN) return V_DOWN;
	if (t == M_DOOR) return V_SHOPDOOR;
	/* nobody looks the same on two floors */
	if (t == M_KEEPER || t == M_GUEST || t == M_GUEST2)
		return V_FOLK + (x * 3 + y + goods * 7 + (floor == MALL_SHOP) * 4) % 20;
	if (t == M_COUNTER) return floor == MALL_FOOD ? V_FOODS + at(floor, x, y) - 'f' : V_COUNTER;
	return t;
}

/* What is at x, y; which one it is goes to n. */
static int what(int floor, int x, int y, int *n)
{
	int c = at(floor, x, y);

	if (c == '*') c = at(floor, x + (floor == MALL_SHOP), y + (floor != MALL_SHOP));
	*n = 0;
	if (c == 'U') return MA_UP;
	if (c == 'D') return MA_DOWN;
	if (c >= 'a' && c <= 'e' && y == 0) { *n = c - 'a'; return MA_DOOR; }
	if (c >= 'f' && c <= 'l') { *n = c - 'f'; return MA_COUNTER; }
	if (c == '1' || c == '2') { *n = c - '1'; return MA_GUEST; }
	return MA_WALL;
}

int mall_step(int floor, Street v, int *hx, int *hy, int dir, int *n)
{
	int x = *hx + (dir == CC_E) - (dir == CC_W);
	int y = *hy + (dir == CC_S) - (dir == CC_N), did;

	*n = 0;
	if (y > 2 * view_h - 2 && (floor == MALL_GROUND || floor == MALL_SHOP)) return MA_OUT;
	if (view_open(v, x, y)) {
		*hx = x; *hy = y;
		return MA_ON;
	}
	if (x < 0 || x > 2 * view_w - 2 || y < 0 || y > 2 * view_h - 2) return MA_WALL;
	did = what(floor, x / 2, (y + 1) / 2, n);
	return did != MA_WALL ? did : what(floor, (x + 1) / 2, (y + 1) / 2, n);
}

void mall_enter(int floor, int did, int *hx, int *hy)
{
	int x, y;

	*hx = VIEW_MIDX; *hy = 2 * view_h - 2;
	if (did != MA_UP && did != MA_DOWN) return;
	for (y = 0; y < view_h; y++) for (x = 0; x < view_w; x++)	/* he came up: beside the way down */
		if (at(floor, x, y) == (did == MA_UP ? 'D' : 'U')) {
			*hx = 2 * x;
			*hy = y == view_h - 1 ? 2 * y - 2 : 2 * y + 2;
		}
}

void mall_seek(Seeker *s)
{
	s->x = 2; s->y = 17; s->dir = 1;
}

int mall_seeks(Seeker *s, int hx, int hy)
{
	int x = s->x + s->dir;

	if (x < 0 || x > 2 * VIEW_MOST - 2) {	/* and back again */
		s->dir = (int8_t) -s->dir;
		return 1;
	}
	if (view_near(x, s->y, hx, hy)) return 0;
	s->x = (int8_t) x;
	return 1;
}

int mall_eat(CcState *s, int n)
{
	const Food *f = &mall_food[n];
	int hp = s->hp + f->hp, mp = s->mp + f->mp;

	if (s->coins < f->coins) return 0;
	s->coins = (uint8_t) (s->coins - f->coins);
	s->ate = 1;
	s->hp = (uint8_t) (hp < 1 ? 1 : hp > s->hpmax ? s->hpmax : hp);
	s->mp = (uint8_t) (mp > s->mpmax ? s->mpmax : mp);
	return 1;
}
