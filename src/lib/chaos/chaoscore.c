/* SPDX-License-Identifier: GPL-3.0-or-later
 * chaoscore - see chaoscore.h. */
#include "chaoscore.h"

/*===========================================================================*
 *				Lorenz					     *
 *===========================================================================*/

static int32_t mul(int32_t a, int32_t b)
{
	return (int32_t)(((int64_t) a * b) >> 16);
}

/* The right-hand side at (x, y, z). */
static void deriv(int32_t rho, int32_t x, int32_t y, int32_t z,
		  int32_t *dx, int32_t *dy, int32_t *dz)
{
	*dx = 10 * (y - x);
	*dy = mul(x, rho - z) - y;
	*dz = mul(x, y) - (int32_t)(((int64_t) z * 8) / 3);
}

void lor_init(Lorenz *l, int32_t rho_q16)
{
	l->x = l->y = l->z = LOR_ONE;
	l->rho = rho_q16;
}

void lor_step(Lorenz *l)
{
	int32_t dx, dy, dz, mx, my, mz;

	/* midpoint: half a step with the slope here, then the whole step
	 * with the slope there; dt = 1/64 */
	deriv(l->rho, l->x, l->y, l->z, &dx, &dy, &dz);
	mx = l->x + (dx >> 7);
	my = l->y + (dy >> 7);
	mz = l->z + (dz >> 7);
	deriv(l->rho, mx, my, mz, &dx, &dy, &dz);
	l->x += dx >> 6;
	l->y += dy >> 6;
	l->z += dz >> 6;
}

void lor_project(const Lorenz *l, int *sx, int *sy)
{
	/* x in about -22..22 -> 5..123 (3 pixels a unit); z 0..50 -> 47..1 */
	int x = 64 + (int)(((int64_t) l->x * 3) >> 16);
	int y = 47 - (int)(((int64_t) l->z * 15) >> 20);

	*sx = x < 0 ? 0 : x > 127 ? 127 : x;
	*sy = y < 0 ? 0 : y > 47 ? 47 : y;
}

/*===========================================================================*
 *				logistic map				     *
 *===========================================================================*/

int64_t lg_r(int64_t lo, int64_t span, int col)
{
	return lo + span * col / (LG_COLS - 1);
}

uint64_t lg_column(int64_t r)
{
	int64_t x = LG_ONE / 3;		/* any start inside (0,1) */
	uint64_t m = 0;
	int i, k;

	for (i = 0; i < 400; i++) {
		x = (r * ((x * (LG_ONE - x)) >> 28)) >> 28;
		if (x < 0) x = 0;
		if (x >= LG_ONE) x = LG_ONE - 1;
		if (i >= 300) {
			k = (int)((x * LG_ROWS) >> 28);
			m |= (uint64_t) 1 << (LG_ROWS - 1 - k);
		}
	}
	return m;
}

void lg_zoom(int64_t *lo, int64_t *span, int64_t r, int zoom_in)
{
	int64_t s = zoom_in ? *span / 2 : *span * 2, l;

	if (s > LG_RMAX - LG_RMIN) s = LG_RMAX - LG_RMIN;
	if (s < 1024) s = 1024;			/* a column is still resolved */
	l = r - s / 2;
	if (l < LG_RMIN) l = LG_RMIN;
	if (l + s > LG_RMAX) l = LG_RMAX - s;
	*lo = l;
	*span = s;
}

/*===========================================================================*
 *				life					     *
 *===========================================================================*/

static uint64_t rotl1(uint64_t v) { return (v << 1) | (v >> 63); }
static uint64_t rotr1(uint64_t v) { return (v >> 1) | (v << 63); }

void life_clear(Life *l)
{
	int y;

	for (y = 0; y < LIFE_H; y++) l->row[y] = 0;
	l->gen = 0;
}

static void put(Life *l, int x, int y)
{
	l->row[(y + LIFE_H) % LIFE_H] |= (uint64_t) 1 << ((x + LIFE_W) % LIFE_W);
}

static void shape(Life *l, int ox, int oy, const char *const *rows, int n)
{
	int x, y;

	for (y = 0; y < n; y++)
		for (x = 0; rows[y][x]; x++)
			if (rows[y][x] == '#') put(l, ox + x, oy + y);
}

void life_seed(Life *l, int kind, chaos_rng rng, void *ctx)
{
	static const char *const rpent[3] = { ".##", "##.", ".#." };
	static const char *const acorn[3] = { ".#.....", "...#...", "##..###" };
	static const char *const glid[3] = { ".#.", "..#", "###" };
	int x, y;

	life_clear(l);
	switch (kind % LIFE_SEEDS) {
	case 0:		/* soup: a cell in four */
		for (y = 0; y < LIFE_H; y++)
			for (x = 0; x < LIFE_W; x++)
				if (rng && rng(ctx, 4) == 0) put(l, x, y);
		break;
	case 1:
		shape(l, 31, 11, rpent, 3);
		break;
	case 2:
		shape(l, 28, 11, acorn, 3);
		break;
	default:	/* two gliders on a collision course */
		shape(l, 10, 3, glid, 3);
		shape(l, 40, 16, glid, 3);
		break;
	}
}

void life_step(Life *l)
{
	uint64_t nx[LIFE_H];
	int y;

	for (y = 0; y < LIFE_H; y++) {
		uint64_t a = l->row[(y + LIFE_H - 1) % LIFE_H];
		uint64_t b = l->row[y];
		uint64_t c = l->row[(y + 1) % LIFE_H];
		/* the three above: a sum bit and a carry */
		uint64_t al = rotl1(a), ar = rotr1(a);
		uint64_t sa = al ^ a ^ ar;
		uint64_t ca = (al & a) | (ar & (al ^ a));
		uint64_t cl = rotl1(c), cr = rotr1(c);
		uint64_t sc = cl ^ c ^ cr;
		uint64_t cc = (cl & c) | (cr & (cl ^ c));
		uint64_t bl = rotl1(b), br = rotr1(b);
		uint64_t sb = bl ^ br, cb = bl & br;
		/* ones: sa + sb + sc */
		uint64_t o = sa ^ sb ^ sc;
		uint64_t k = (sa & sb) | (sc & (sa ^ sb));
		/* twos: ca + cb + cc + k, and the count is o + 2 * twos */
		uint64_t u = ca ^ cb, ua = ca & cb;
		uint64_t v = cc ^ k, va = cc & k;
		uint64_t one = (u ^ v) & ~(ua | va | (u & v));

		/* three neighbours (o, twos = 1): alive; two (not o): stays */
		nx[y] = one & (o | b);
	}
	for (y = 0; y < LIFE_H; y++) l->row[y] = nx[y];
	l->gen++;
}

int life_cell(const Life *l, int x, int y)
{
	return (int)((l->row[y] >> x) & 1);
}

int life_pop(const Life *l)
{
	int y, n = 0;
	uint64_t v;

	for (y = 0; y < LIFE_H; y++)
		for (v = l->row[y]; v; v &= v - 1) n++;
	return n;
}

/*===========================================================================*
 *				Mandelbrot, Julia			     *
 *===========================================================================*/

int fr_iter(int32_t zr, int32_t zi, int32_t cr, int32_t ci, int maxit)
{
	int n;
	int64_t rr, ii, ri;

	/* |z| <= 2 before a step, so the new parts stay below 4 + |c| < 8
	 * (Q4.28 holds +-8); the squares use 64 bits */
	for (n = 0; n < maxit; n++) {
		rr = ((int64_t) zr * zr) >> 28;
		ii = ((int64_t) zi * zi) >> 28;
		if (rr + ii > 4 * (int64_t) FR_ONE) break;
		ri = ((int64_t) zr * zi) >> 27;		/* 2 zr zi */
		zi = (int32_t) (ri + ci);
		zr = (int32_t) (rr - ii + cr);
	}
	return n;
}

int fr_level(int n, int maxit)
{
	int v, r;

	if (n >= maxit) return 16;
	if (n <= 3) return 0;		/* far from the set: plain white */
	v = 256 * (n - 3) / (maxit - 3);
	for (r = 0; (r + 1) * (r + 1) <= v; r++) ;	/* floor(sqrt(v)) */
	return r > 15 ? 15 : r;
}

int fr_dither(int lev, int x, int y)
{
	static const uint8_t bayer[16] = {
		 0,  8,  2, 10,
		12,  4, 14,  6,
		 3, 11,  1,  9,
		15,  7, 13,  5
	};

	return lev > bayer[(y & 3) * 4 + (x & 3)];
}

void fr_hilbert(int d, int *x, int *y)
{
	int s, rx, ry, t;

	*x = *y = 0;
	for (s = 1; s < FR_HN; s *= 2, d /= 4) {
		rx = 1 & (d / 2);
		ry = 1 & (d ^ rx);
		if (ry == 0) {			/* the quarter's turn */
			if (rx == 1) {
				*x = s - 1 - *x;
				*y = s - 1 - *y;
			}
			t = *x; *x = *y; *y = t;
		}
		*x += s * rx;
		*y += s * ry;
	}
}

int fr_rdither(FrErr *h, int lev)
{
	/* 16^(i/15), rounded: the oldest error weighs 1, the newest 16 */
	static const uint8_t w[FR_RQ] = {
		1, 1, 1, 2, 2, 3, 3, 4, 4, 5, 6, 8, 9, 11, 13, 16
	};
	int i, err = 0, out;

	for (i = 0; i < FR_RQ; i++) err += h->e[i] * w[i];
	/* err / 10, not / 16: with the plain sixteenth the history of a level
	 * of 1 (or 15) never adds up to a black (white) pixel; this gain
	 * keeps every level within 1/30 of its share (host test) */
	out = lev + err / 10 >= 8 ? 16 : 0;
	for (i = 0; i < FR_RQ - 1; i++) h->e[i] = h->e[i + 1];
	h->e[FR_RQ - 1] = (int8_t) (lev - out);	/* the pixel's own error */
	return out != 0;
}

int fr_fsdither(FrFs *f, int lev, int y)
{
	int v, out, err;

	if (y == 0) f->down = f->carry = 0;	/* a new column */
	v = lev * 16 + f->e[y] + f->down;
	out = v >= 8 * 16 ? 16 * 16 : 0;
	err = v - out;
	f->down = (int16_t) (err * 7 / 16);
	if (y > 0) f->e[y - 1] = (int16_t) (f->e[y - 1] + err * 3 / 16);
	f->e[y] = (int16_t) (f->carry + err * 5 / 16);	/* read above: now
							 * the next column's */
	f->carry = (int16_t) (err / 16);
	return out != 0;
}

/* cos of 0, 15, ..., 90 degrees, Q16 */
static const int32_t cos15[7] = { 65536, 63303, 56756, 46341, 32768, 16962, 0 };

static int32_t ifs_cos(int r)		/* r: 15 degree steps */
{
	r %= 24;
	if (r < 0) r += 24;
	if (r <= 6) return cos15[r];
	if (r <= 12) return -cos15[12 - r];
	if (r <= 18) return -cos15[r - 12];
	return cos15[24 - r];
}

static int32_t q16mul(int32_t a, int32_t b)
{
	return (int32_t) (((int64_t) a * b) >> 16);
}

void ifs_make(const IfsPar *p, IfsMap *m)
{
	int32_t sx = (int32_t) p->s * IFS_ONE / 60;
	int32_t sy = q16mul(sx, (int32_t) p->q * (IFS_ONE / 20));
	int32_t sh = q16mul((int32_t) p->k * (IFS_ONE / 10), sy);
	int32_t c = ifs_cos(p->rot), sn = ifs_cos(p->rot - 6);	/* sin */
	int32_t a0 = p->mir ? -sx : sx, b0 = sh, c0 = 0, d0 = sy;

	/* R = [c, -sn; sn, c] times [a0, b0; c0, d0] */
	m->a = q16mul(c, a0) - q16mul(sn, c0);
	m->b = q16mul(c, b0) - q16mul(sn, d0);
	m->c = q16mul(sn, a0) + q16mul(c, c0);
	m->d = q16mul(sn, b0) + q16mul(c, d0);
	m->e = (int32_t) p->tx * IFS_ONE / 60;
	m->f = (int32_t) p->ty * IFS_ONE / 60;
}

void ifs_apply(const IfsMap *m, int32_t *x, int32_t *y)
{
	int32_t nx = q16mul(m->a, *x) + q16mul(m->b, *y) + m->e;
	int32_t ny = q16mul(m->c, *x) + q16mul(m->d, *y) + m->f;

	if (nx > 8 * IFS_ONE || nx < -8 * IFS_ONE
	    || ny > 8 * IFS_ONE || ny < -8 * IFS_ONE)
		nx = ny = 0;
	*x = nx;
	*y = ny;
}

static int32_t ifs_det(const IfsMap *m)
{
	int32_t d = q16mul(m->a, m->d) - q16mul(m->b, m->c);

	return d < 0 ? -d : d;
}

int ifs_pick(const IfsMap *m, int n, uint16_t r)
{
	int32_t w[IFS_MAX], big = 0, sum = 0, t;
	int i;

	for (i = 0; i < n; i++) {
		w[i] = ifs_det(&m[i]);
		if (w[i] > big) big = w[i];
	}
	for (i = 0; i < n; i++) {
		if (w[i] < big / 64 + 1) w[i] = big / 64 + 1;
		sum += w[i];
	}
	t = (int32_t) (((int64_t) r * sum) >> 16);
	for (i = 0; i < n - 1; i++) {
		if (t < w[i]) return i;
		t -= w[i];
	}
	return n - 1;
}

/* s q k rot mir tx ty (s, tx, ty in sixtieths) */
static const IfsPar ifs_pre[] = {
	/* Sierpinski: one half-size copy on top, two under it */
	{ 30, 20, 0, 0, 0, 15, 30 }, { 30, 20, 0, 0, 0, 0, 0 },
	{ 30, 20, 0, 0, 0, 30, 0 },
	/* Koch curve from (0,0) to (1,0): four thirds, the middle two turned
	 * by +60 and -60 degrees (0.283 for sqrt(3)/6) */
	{ 20, 20, 0, 0, 0, 0, 0 }, { 20, 20, 0, 4, 0, 20, 0 },
	{ 20, 20, 0, -4, 0, 30, 17 }, { 20, 20, 0, 0, 0, 40, 0 },
	/* Heighway's dragon: z -> (1+i)/2 z and z -> 1 - (1-i)/2 z */
	{ 42, 20, 0, 3, 0, 0, 0 }, { 42, 20, 0, 9, 0, 60, 0 },
};
static const uint8_t ifs_first[IFS_PRESETS + 1] = { 0, 3, 7, 9 };
static const char *const ifs_names[IFS_PRESETS] = { "Sierpinski", "Koch", "Dragon" };

int ifs_preset(int k, IfsPar *p)
{
	int i, n;

	if (k < 0 || k >= IFS_PRESETS) k = 0;
	n = ifs_first[k + 1] - ifs_first[k];
	for (i = 0; i < n; i++) p[i] = ifs_pre[ifs_first[k] + i];
	return n;
}

const char *ifs_preset_name(int k)
{
	return ifs_names[k < 0 || k >= IFS_PRESETS ? 0 : k];
}

int koch_dir(int level, long i)
{
	static const signed char turn[4] = { 0, 1, -1, 0 };
	int d = -2 * (int) (i >> (2 * level));	/* the side: 0, -120, -240 */

	for (; level > 0; level--, i >>= 2) d += turn[i & 3];
	d %= 6;
	return d < 0 ? d + 6 : d;
}
