/* SPDX-License-Identifier: GPL-3.0-or-later
 * muinoacore - see muinoacore.h. */
#include "muinoacore.h"

#define GRAV	16		/* Q8 pixels a step a step: 1/16 */
#define VFULL	760		/* Q8 speed at full charge: ~140 px at 45 deg */
#define MAXSTEP	600

static const uint8_t sintab[91] = {
	0, 4, 9, 13, 18, 22, 27, 31, 35, 40, 44, 49,
	53, 57, 62, 66, 70, 75, 79, 83, 87, 91, 96, 100,
	104, 108, 112, 116, 120, 124, 127, 131, 135, 139, 143, 146,
	150, 153, 157, 160, 164, 167, 171, 174, 177, 180, 183, 186,
	190, 192, 195, 198, 201, 204, 206, 209, 211, 214, 216, 219,
	221, 223, 225, 227, 229, 231, 233, 235, 236, 238, 240, 241,
	243, 244, 245, 246, 247, 248, 249, 250, 251, 252, 253, 253,
	254, 254, 254, 255, 255, 255, 255,
};

int mu_sin(int d) { return sintab[d < 0 ? 0 : d > 90 ? 90 : d]; }
int mu_cos(int d) { return mu_sin(90 - d); }

static int rnd(Muinoa *m, int n)
{
	return m->rng ? m->rng(m->ctx, (uint16_t) n) % n : 0;
}

/* A howitzer at column x rests on the highest ground under it. */
static int rest(const Muinoa *m, int x)
{
	int i, h = 0;

	for (i = x - MU_HALF; i <= x + MU_HALF; i++)
		if (i >= 0 && i < MU_W && m->ground[i] > h) h = m->ground[i];
	return h;
}

int mu_base(const Muinoa *m, int g) { return rest(m, m->gun[g].x); }

void mu_init(Muinoa *m, mu_rng rng, void *ctx)
{
	int i, d, h, base, peak, mid, half;

	m->rng = rng;
	m->ctx = ctx;
	base = 6 + rnd(m, 6);
	peak = 18 + rnd(m, MU_TOP - 18 - base);
	mid = 54 + rnd(m, 21);
	half = 26 + rnd(m, 15);
	h = 0;
	for (i = 0; i < MU_W; i++) {
		d = i > mid ? i - mid : mid - i;
		if (i % 4 == 0) h = rnd(m, 4);		/* rough ground */
		m->ground[i] = (uint8_t)(base + h +
			(d < half ? peak * (half * half - d * d) / (half * half) : 0));
		if (m->ground[i] > MU_TOP) m->ground[i] = MU_TOP;
	}
	m->gun[0].x = (int16_t)(MU_HALF + 2 + rnd(m, 14));
	m->gun[1].x = (int16_t)(MU_W - 1 - MU_HALF - 2 - rnd(m, 14));
	for (i = 0; i < 2; i++) {
		m->gun[i].hp = MU_HP;
		m->gun[i].angle = 45;
		m->gun[i].charge = 60;
		m->gun[i].fuel = MU_FUEL;
	}
	m->turn = (uint8_t) rnd(m, 2);
	m->wind = (int8_t)(rnd(m, 2 * MU_WIND + 1) - MU_WIND);
	m->winner = -1;
}

void mu_fire(const Muinoa *m, MuShell *s)
{
	const MuGun *g = &m->gun[m->turn];
	int v = VFULL * g->charge / 100, dir = m->turn ? -1 : 1;
	int c = mu_cos(g->angle), n = mu_sin(g->angle);

	/* from the barrel's mouth, 5 pixels out */
	s->x = g->x * 256 + dir * c * 5;
	s->y = (mu_base(m, m->turn) + MU_GUN_H) * 256 + n * 5;
	s->vx = dir * (v * c / 255);
	s->vy = v * n / 255;
	s->steps = 0;
}

/* Is (x, y) inside gun g's hull? */
static int inside(const Muinoa *m, int g, int x, int y)
{
	int gx = m->gun[g].x, base = mu_base(m, g);

	return x >= gx - MU_HALF && x <= gx + MU_HALF && y > base &&
	       y <= base + MU_GUN_H;
}

int mu_step(const Muinoa *m, MuShell *s)
{
	int x, y;

	s->vx += m->wind;
	s->vy -= GRAV;
	s->x += s->vx;
	s->y += s->vy;
	s->steps++;
	if (s->x < 0 || s->x >= MU_W * 256 || s->steps >= MAXSTEP)
		return MU_GONE;
	x = s->x >> 8;
	y = s->y < 0 ? 0 : s->y >> 8;
	if (y <= m->ground[x]) return MU_HIT;
	/* not its own gun while still leaving it */
	if (inside(m, m->turn ^ 1, x, y) ||
	    (s->steps > 8 && inside(m, m->turn, x, y)))
		return MU_HIT;
	return MU_FLY;
}

static int isqrt(int v)
{
	int r = 0;

	while ((r + 1) * (r + 1) <= v) r++;
	return r;
}

void mu_land(Muinoa *m, const MuShell *s, int dmg[2])
{
	int bx = s->x >> 8, by = s->y < 0 ? 0 : s->y >> 8;
	int i, dx, dy, d, half, low, base[2];

	base[0] = mu_base(m, 0);
	base[1] = mu_base(m, 1);

	for (i = 0; i < 2; i++) {
		MuGun *g = &m->gun[i];

		/* distance from the burst to the hull */
		dx = bx - g->x;
		if (dx < 0) dx = -dx;
		dx = dx > MU_HALF ? dx - MU_HALF : 0;
		d = base[i] + MU_GUN_H / 2 - by;
		if (d < 0) d = -d;
		dy = d > MU_GUN_H / 2 ? d - MU_GUN_H / 2 : 0;
		d = isqrt(dx * dx + dy * dy);
		dmg[i] = 0;
		if (d < MU_BLAST) {
			dmg[i] = 55 * (MU_BLAST - d) / MU_BLAST + 5;
			if (dmg[i] > g->hp) dmg[i] = g->hp;
			g->hp = (int8_t)(g->hp - dmg[i]);
		}
	}
	/* a round crater */
	for (i = bx - MU_BLAST; i <= bx + MU_BLAST; i++) {
		if (i < 0 || i >= MU_W) continue;
		d = i - bx;
		half = isqrt(MU_BLAST * MU_BLAST - d * d);
		low = by - half;
		if (low < 1) low = 1;
		if (m->ground[i] > low) {
			int top = by + half, gone;

			gone = (m->ground[i] < top ? m->ground[i] : top) - low;
			if (gone > 0) m->ground[i] = (uint8_t)(m->ground[i] - gone);
		}
	}
	if (m->gun[0].hp <= 0 && m->gun[1].hp <= 0) m->winner = 2;
	else if (m->gun[0].hp <= 0) m->winner = 1;
	else if (m->gun[1].hp <= 0) m->winner = 0;
}

void mu_next(Muinoa *m)
{
	int w = m->wind + rnd(m, 3) - 1;

	if (w > MU_WIND) w = MU_WIND;
	if (w < -MU_WIND) w = -MU_WIND;
	m->wind = (int8_t) w;
	m->turn ^= 1;
}

int mu_drive(Muinoa *m, int dir)
{
	MuGun *g = &m->gun[m->turn];
	int nx = g->x + dir, edge = nx + dir * MU_HALF, o = m->gun[m->turn ^ 1].x;

	if (!g->fuel || edge < 0 || edge >= MU_W) return 0;
	if ((nx > o ? nx - o : o - nx) <= 2 * MU_HALF + 1) return 0;
	if (rest(m, nx) > rest(m, g->x) + 2) return 0;
	g->x = (int16_t) nx;
	g->fuel--;
	return 1;
}

/* How far from the other gun a shot lands (more for one that hurts us). */
static int score(const Muinoa *m)
{
	MuShell s;
	int r, tx = m->gun[m->turn ^ 1].x, ox = m->gun[m->turn].x, x, d, o;

	mu_fire(m, &s);
	while ((r = mu_step(m, &s)) == MU_FLY) ;
	if (r == MU_GONE) return 1000;
	x = s.x >> 8;
	d = x > tx ? x - tx : tx - x;
	o = x > ox ? x - ox : ox - x;
	if (o < MU_HALF + MU_BLAST) d += 500;
	return d;
}

void mu_aim(Muinoa *m, int spread)
{
	MuGun *g = &m->gun[m->turn];
	int a, c, d, best = 1 << 20, ba = 45, bc = 60;

	for (a = 30; a <= 75; a += 5)
		for (c = MU_CMIN; c <= MU_CMAX; c += 2) {
			g->angle = (uint8_t) a;
			g->charge = (uint8_t) c;
			d = score(m);
			if (d < best) {
				best = d;
				ba = a;
				bc = c;
			}
		}
	if (spread > 0) bc += rnd(m, 2 * spread + 1) - spread;
	g->angle = (uint8_t) ba;
	g->charge = (uint8_t)(bc < MU_CMIN ? MU_CMIN : bc > MU_CMAX ? MU_CMAX : bc);
}
