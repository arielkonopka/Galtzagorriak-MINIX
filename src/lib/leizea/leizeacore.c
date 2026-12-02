/* SPDX-License-Identifier: GPL-3.0-or-later
 * leizeacore - the rules of Leizea.  See leizeacore.h. */
#include <string.h>
#include "leizeacore.h"

/* Beast table: hit points, strongest blow. */
static const int8_t mon_hp[LZ_KINDS] = { 0, 3, 3, 6, 8, 14 };
static const int8_t mon_dmg[LZ_KINDS] = { 0, 2, 2, 3, 4, 5 };

static uint16_t rnd(Leizea *g, uint16_t n)
{
	return g->rng ? (uint16_t)(g->rng(g->rngctx, n) % n) : 0;
}

static void set_tile(Leizea *g, int x, int y, int t)
{
	int i = y * LZ_W + x, sh = (i & 3) * 2;

	g->map[i >> 2] = (uint8_t)((g->map[i >> 2] & ~(3 << sh)) | (t << sh));
}

int lz_tile(const Leizea *g, int x, int y)
{
	int i;

	if (x < 0 || y < 0 || x >= LZ_W || y >= LZ_H) return LZ_ROCK;
	i = y * LZ_W + x;
	return (g->map[i >> 2] >> ((i & 3) * 2)) & 3;
}

int lz_seen(const Leizea *g, int x, int y)
{
	int i;

	if (x < 0 || y < 0 || x >= LZ_W || y >= LZ_H) return 0;
	i = y * LZ_W + x;
	return (g->seen[i >> 3] >> (i & 7)) & 1;
}

static void set_seen(Leizea *g, int x, int y)
{
	int i = y * LZ_W + x;

	g->seen[i >> 3] |= (uint8_t)(1 << (i & 7));
}

/* A line of sight: no rock strictly between the two tiles (Bresenham). */
static int los(const Leizea *g, int x0, int y0, int x1, int y1)
{
	int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
	int dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
	int err = dx + dy, e2;

	for (;;) {
		if (x0 == x1 && y0 == y1) return 1;
		e2 = 2 * err;
		if (e2 >= dy) { err += dy; x0 += sx; }
		if (e2 <= dx) { err += dx; y0 += sy; }
		if (x0 == x1 && y0 == y1) return 1;
		if (lz_tile(g, x0, y0) == LZ_ROCK) return 0;
	}
}

int lz_visible(const Leizea *g, int x, int y)
{
	int dx = x - g->px, dy = y - g->py;

	if (x < 0 || y < 0 || x >= LZ_W || y >= LZ_H) return 0;
	if (dx * dx + dy * dy > LZ_SIGHT * LZ_SIGHT + 1) return 0;
	return los(g, g->px, g->py, x, y);
}

static void look(Leizea *g)
{
	int x, y;

	for (y = g->py - LZ_SIGHT; y <= g->py + LZ_SIGHT; y++)
		for (x = g->px - LZ_SIGHT; x <= g->px + LZ_SIGHT; x++)
			if (lz_visible(g, x, y)) set_seen(g, x, y);
}

int lz_mon_at(const Leizea *g, int x, int y)
{
	int i;

	for (i = 0; i < LZ_MON; i++)
		if (g->mon[i].kind && g->mon[i].x == x && g->mon[i].y == y)
			return i;
	return -1;
}

int lz_item_at(const Leizea *g, int x, int y)
{
	int i;

	for (i = 0; i < LZ_ITEM; i++)
		if (g->item[i].kind && g->item[i].x == x && g->item[i].y == y)
			return i;
	return -1;
}

/*===========================================================================*
 *				a new cave				     *
 *===========================================================================*/

typedef struct { int8_t x, y, w, h; } Room;

static void carve_room(Leizea *g, const Room *r)
{
	int x, y;

	for (y = r->y; y < r->y + r->h; y++)
		for (x = r->x; x < r->x + r->w; x++)
			set_tile(g, x, y, LZ_FLOOR);
}

static void carve_line(Leizea *g, int x0, int y0, int x1, int y1)
{
	/* x0,y0 to x1,y1 along one axis */
	int sx = x1 > x0 ? 1 : x1 < x0 ? -1 : 0;
	int sy = y1 > y0 ? 1 : y1 < y0 ? -1 : 0;

	for (;;) {
		set_tile(g, x0, y0, LZ_FLOOR);
		if (x0 == x1 && y0 == y1) break;
		x0 += sx; y0 += sy;
	}
}

static void corridor(Leizea *g, const Room *a, const Room *b)
{
	int ax = a->x + a->w / 2, ay = a->y + a->h / 2;
	int bx = b->x + b->w / 2, by = b->y + b->h / 2;

	if (rnd(g, 2)) {
		carve_line(g, ax, ay, bx, ay);
		carve_line(g, bx, ay, bx, by);
	} else {
		carve_line(g, ax, ay, ax, by);
		carve_line(g, ax, by, bx, by);
	}
}

static void in_room(Leizea *g, const Room *r, int *x, int *y)
{
	*x = r->x + (int) rnd(g, (uint16_t) r->w);
	*y = r->y + (int) rnd(g, (uint16_t) r->h);
}

static int free_cell(const Leizea *g, int x, int y)
{
	return lz_tile(g, x, y) == LZ_FLOOR && lz_mon_at(g, x, y) < 0 &&
	       lz_item_at(g, x, y) < 0 && !(x == g->px && y == g->py);
}

static void gen(Leizea *g)
{
	Room r[7];
	int n = 0, tries, i, j, x, y, cnt, maxk, k, ok;

	memset(g->map, 0, sizeof g->map);
	memset(g->seen, 0, sizeof g->seen);
	memset(g->mon, 0, sizeof g->mon);
	memset(g->item, 0, sizeof g->item);
	for (tries = 0; tries < 200 && n < 7; tries++) {
		Room c;

		c.w = (int8_t) (4 + rnd(g, 6));
		c.h = (int8_t) (3 + rnd(g, 4));
		c.x = (int8_t) (1 + rnd(g, (uint16_t) (LZ_W - 1 - c.w)));
		c.y = (int8_t) (1 + rnd(g, (uint16_t) (LZ_H - 1 - c.h)));
		ok = 1;
		for (i = 0; i < n; i++)
			if (c.x < r[i].x + r[i].w + 1 && r[i].x < c.x + c.w + 1 &&
			    c.y < r[i].y + r[i].h + 1 && r[i].y < c.y + c.h + 1)
				ok = 0;
		if (!ok) continue;
		carve_room(g, &c);
		if (n > 0) corridor(g, &r[n - 1], &c);
		r[n++] = c;
	}
	g->px = (int8_t) (r[0].x + r[0].w / 2);
	g->py = (int8_t) (r[0].y + r[0].h / 2);
	/* the way down (or, at the bottom, the amulet) in the last room */
	do in_room(g, &r[n - 1], &x, &y);
	while (x == g->px && y == g->py);
	if (g->depth < LZ_DEPTHS) set_tile(g, x, y, LZ_STAIRS);
	else {
		g->item[0].x = (int8_t) x; g->item[0].y = (int8_t) y;
		g->item[0].kind = LZI_AMULET;
	}
	/* gold, potions, now and then a blade */
	cnt = 2 + (int) rnd(g, 3);
	for (j = 0; j < cnt; j++) {
		for (i = 0; i < 20; i++) {
			in_room(g, &r[rnd(g, (uint16_t) n)], &x, &y);
			if (free_cell(g, x, y) && lz_tile(g, x, y) == LZ_FLOOR)
				break;
		}
		if (i == 20) continue;
		k = (int) rnd(g, 10);
		for (i = 1; i < LZ_ITEM && g->item[i].kind; i++) ;
		if (i == LZ_ITEM) break;
		g->item[i].x = (int8_t) x; g->item[i].y = (int8_t) y;
		g->item[i].kind = (uint8_t) (k < 6 ? LZI_GOLD : k < 9 ? LZI_POTION :
				  g->blade < 3 ? LZI_BLADE : LZI_GOLD);
	}
	/* beasts: more and worse the deeper you are */
	cnt = 2 + g->depth + (int) rnd(g, 3);
	if (cnt > LZ_MON) cnt = LZ_MON;
	maxk = 1 + g->depth * 4 / 7;
	for (j = 0; j < cnt; j++) {
		for (i = 0; i < 30; i++) {
			in_room(g, &r[n > 1 ? 1 + rnd(g, (uint16_t) (n - 1)) : 0], &x, &y);
			if (free_cell(g, x, y) &&
			    (x - g->px) * (x - g->px) + (y - g->py) * (y - g->py) >= 16)
				break;
		}
		if (i == 30) continue;
		k = (int) rnd(g, (uint16_t) maxk);
		i = (int) rnd(g, (uint16_t) maxk);
		if (i < k) k = i;
		k += 1;
		g->mon[j].x = (int8_t) x; g->mon[j].y = (int8_t) y;
		g->mon[j].kind = (uint8_t) k; g->mon[j].hp = mon_hp[k];
	}
}

void lz_init(Leizea *g, lz_rng rng, void *rngctx)
{
	memset(g, 0, sizeof *g);
	g->rng = rng;
	g->rngctx = rngctx;
	g->depth = 1;
	g->hp = g->maxhp = 12;
	gen(g);
	look(g);
}

/*===========================================================================*
 *				a turn					     *
 *===========================================================================*/

static void event(Leizea *g, LzEvent e, int kind, int val)
{
	g->ev = e;
	g->evkind = (uint8_t) kind;
	g->evval = (int16_t) val;
}

static int can_step(const Leizea *g, const LzMon *m, int x, int y)
{
	if (x < 1 || y < 1 || x >= LZ_W - 1 || y >= LZ_H - 1) return 0;
	if (lz_tile(g, x, y) == LZ_ROCK && m->kind != LZM_GHOST) return 0;
	if (lz_mon_at(g, x, y) >= 0) return 0;
	return !(x == g->px && y == g->py);
}

static int try_step(Leizea *g, LzMon *m, int sx, int sy)
{
	if ((sx == 0 && sy == 0) || !can_step(g, m, m->x + sx, m->y + sy))
		return 0;
	m->x = (int8_t) (m->x + sx);
	m->y = (int8_t) (m->y + sy);
	return 1;
}

static void beast(Leizea *g, LzMon *m)
{
	int dx = g->px - m->x, dy = g->py - m->y;
	int adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
	int sx = dx > 0 ? 1 : dx < 0 ? -1 : 0, sy = dy > 0 ? 1 : dy < 0 ? -1 : 0;
	int d;

	if (m->kind == LZM_BAT && rnd(g, 2) == 0) {	/* flutters */
		static const int8_t dir[4][2] = { {1,0}, {-1,0}, {0,1}, {0,-1} };

		d = (int) rnd(g, 4);
		try_step(g, m, dir[d][0], dir[d][1]);
		return;
	}
	if (adx + ady == 1) {
		if (rnd(g, 4) != 0) {
			d = 1 + (int) rnd(g, (uint16_t) mon_dmg[m->kind]);
			g->hp = (int8_t) (g->hp - d);
			event(g, LZE_BITTEN, m->kind, d);
			if (g->hp <= 0) {
				g->hp = 0;
				g->state = LZ_DEAD;
				event(g, LZE_DIED, m->kind, 0);
			}
		} else event(g, LZE_MISSED, m->kind, 0);
		return;
	}
	if (adx + ady > 3 && (adx + ady > 8 || !lz_visible(g, m->x, m->y)))
		return;			/* has not noticed you */
	if (adx >= ady) {
		if (!try_step(g, m, sx, 0)) try_step(g, m, 0, sy);
	} else {
		if (!try_step(g, m, 0, sy)) try_step(g, m, sx, 0);
	}
}

static void end_turn(Leizea *g)
{
	int i;

	g->turns++;
	if (++g->tick >= 10) {
		g->tick = 0;
		if (g->hp < g->maxhp) g->hp++;
	}
	for (i = 0; i < LZ_MON && g->state == LZ_PLAY; i++)
		if (g->mon[i].kind) beast(g, &g->mon[i]);
	look(g);
}

static void pickup(Leizea *g, int i)
{
	int gain;

	switch (g->item[i].kind) {
	case LZI_GOLD:
		gain = 1 + (int) rnd(g, 5) + g->depth * 2;
		g->gold = (uint16_t) (g->gold + gain);
		g->score += (uint32_t) gain;
		event(g, LZE_GOLD, 0, gain);
		break;
	case LZI_POTION:
		gain = g->maxhp - g->hp;
		if (gain == 0) { g->maxhp++; gain = 1; }
		else if (gain > 6) gain = 6;
		g->hp = (int8_t) (g->hp + gain);
		event(g, LZE_POTION, 0, gain);
		break;
	case LZI_BLADE:
		g->blade++;
		event(g, LZE_BLADE, 0, g->blade);
		break;
	default:	/* the amulet */
		g->state = LZ_WON;
		g->score += 500;
		event(g, LZE_WON, 0, 0);
		break;
	}
	g->item[i].kind = 0;
}

int lz_move(Leizea *g, int dx, int dy)
{
	int nx = g->px + dx, ny = g->py + dy, i;

	if (g->state != LZ_PLAY) return 0;
	if ((dx != 0) == (dy != 0)) return 0;		/* one direction only */
	event(g, LZE_NONE, 0, 0);
	i = lz_mon_at(g, nx, ny);
	if (i >= 0) {
		LzMon *m = &g->mon[i];
		int d = 1 + (int) rnd(g, 3) + g->blade;

		m->hp = (int8_t) (m->hp - d);
		if (m->hp <= 0) {
			g->kills++;
			g->score += 5u * m->kind;
			event(g, LZE_KILL, m->kind, 0);
			m->kind = 0;
		} else event(g, LZE_HIT, m->kind, d);
	} else {
		if (lz_tile(g, nx, ny) == LZ_ROCK) return 0;
		g->px = (int8_t) nx;
		g->py = (int8_t) ny;
		i = lz_item_at(g, nx, ny);
		if (i >= 0) pickup(g, i);
		else if (lz_tile(g, nx, ny) == LZ_STAIRS)
			event(g, LZE_STAIRS, 0, 0);
		if (g->state != LZ_PLAY) { look(g); return 1; }
	}
	end_turn(g);
	return 1;
}

int lz_act(Leizea *g)
{
	if (g->state != LZ_PLAY) return 0;
	if (lz_tile(g, g->px, g->py) == LZ_STAIRS) {
		g->depth++;
		g->maxhp = (int8_t) (g->maxhp + 2);
		g->hp = (int8_t) (g->hp + 4 > g->maxhp ? g->maxhp : g->hp + 4);
		g->score += 25;
		gen(g);
		look(g);
		event(g, LZE_DOWN, 0, g->depth);
		return 1;
	}
	event(g, LZE_REST, 0, 0);
	end_turn(g);
	return 1;
}
