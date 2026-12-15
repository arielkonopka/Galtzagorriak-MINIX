/* SPDX-License-Identifier: GPL-3.0-or-later
 * xakecore - see xakecore.h. */
#include <string.h>
#include "xakecore.h"

#define INF 30000
#define MATE 20000

static const int8_t kdf[8] = { 1, 2, 2, 1, -1, -2, -2, -1 };
static const int8_t kdr[8] = { 2, 1, -1, -2, -2, -1, 1, 2 };
static const int8_t sdf[8] = { 1, -1, 0, 0, 1, 1, -1, -1 };	/* rook, then bishop */
static const int8_t sdr[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
static const int16_t val[7] = { 0, 100, 320, 330, 500, 900, 0 };

static int absp(int p) { return p < 0 ? -p : p; }
static int sgn(int p) { return p < 0 ? -1 : 1; }
static int kidx(int side) { return side > 0 ? 0 : 1; }

void xk_start(XkPos *p)
{
	static const int8_t back[8] = { XK_R, XK_N, XK_B, XK_Q, XK_K, XK_B, XK_N, XK_R };
	int i;

	memset(p, 0, sizeof *p);
	for (i = 0; i < 8; i++) {
		p->sq[i] = back[i];
		p->sq[8 + i] = XK_P;
		p->sq[48 + i] = -XK_P;
		p->sq[56 + i] = -back[i];
	}
	p->side = 1;
	p->castle = XK_WK | XK_WQ | XK_BK | XK_BQ;
	p->ep = -1;
	p->ksq[0] = 4;
	p->ksq[1] = 60;
}

int xk_attacked(const XkPos *p, int sq, int by)
{
	int f = sq & 7, r = sq >> 3, i, nf, nr, t, d;

	/* pawns: a pawn of colour `by` stands one rank behind the target */
	nr = r - by;
	if (nr >= 0 && nr < 8) {
		if (f > 0 && p->sq[nr * 8 + f - 1] == by * XK_P) return 1;
		if (f < 7 && p->sq[nr * 8 + f + 1] == by * XK_P) return 1;
	}
	for (i = 0; i < 8; i++) {
		nf = f + kdf[i]; nr = r + kdr[i];
		if ((unsigned) nf < 8 && (unsigned) nr < 8 && p->sq[nr * 8 + nf] == by * XK_N)
			return 1;
	}
	for (i = 0; i < 8; i++) {
		nf = f + sdf[i]; nr = r + sdr[i];
		if ((unsigned) nf < 8 && (unsigned) nr < 8 && p->sq[nr * 8 + nf] == by * XK_K)
			return 1;
		/* slide along the ray */
		for (d = 1; ; d++) {
			nf = f + sdf[i] * d; nr = r + sdr[i] * d;
			if ((unsigned) nf >= 8 || (unsigned) nr >= 8) break;
			t = p->sq[nr * 8 + nf];
			if (t == 0) continue;
			if (t * by > 0) {
				t = absp(t);
				if (t == XK_Q || (i < 4 ? t == XK_R : t == XK_B)) return 1;
			}
			break;
		}
	}
	return 0;
}

int xk_incheck(const XkPos *p)
{
	return xk_attacked(p, p->ksq[kidx(p->side)], -p->side);
}

static int add(uint16_t *o, int n, int max, int from, int to, int promo)
{
	if (n < max) o[n] = XK_MOVE(from, to, promo);
	return n + 1 <= max ? n + 1 : n;
}

/* Pseudo-legal moves (own king may be left in check); caps: captures and
 * promotions only. */
static int gen(const XkPos *p, uint16_t *o, int max, int caps)
{
	int n = 0, s, f, r, pc, t, i, d, nf, nr, to, side = p->side;

	for (s = 0; s < 64; s++) {
		pc = p->sq[s];
		if (pc == 0 || sgn(pc) != side) continue;
		t = absp(pc);
		f = s & 7; r = s >> 3;
		if (t == XK_P) {
			int fwd = side > 0 ? 1 : -1, last = side > 0 ? 7 : 0;

			nr = r + fwd;
			if (nr < 0 || nr > 7) continue;
			to = nr * 8 + f;
			if (p->sq[to] == 0 && (!caps || nr == last)) {
				if (nr == last)
					n = add(o, n, max, s, to, XK_Q);	/* queen only */
				else {
					n = add(o, n, max, s, to, 0);
					if (r == (side > 0 ? 1 : 6) && p->sq[to + 8 * fwd] == 0)
						n = add(o, n, max, s, to + 8 * fwd, 0);
				}
			}
			for (d = -1; d <= 1; d += 2) {
				nf = f + d;
				if ((unsigned) nf > 7) continue;
				to = nr * 8 + nf;
				if ((p->sq[to] != 0 && sgn(p->sq[to]) == -side) || to == p->ep) {
					if (nr == last)
						n = add(o, n, max, s, to, XK_Q);	/* queen only */
					else
						n = add(o, n, max, s, to, 0);
				}
			}
			continue;
		}
		if (t == XK_N || t == XK_K) {
			for (i = 0; i < 8; i++) {
				if (t == XK_N) { nf = f + kdf[i]; nr = r + kdr[i]; }
				else { nf = f + sdf[i]; nr = r + sdr[i]; }
				if ((unsigned) nf > 7 || (unsigned) nr > 7) continue;
				to = nr * 8 + nf;
				if (p->sq[to] * side > 0) continue;
				if (caps && p->sq[to] == 0) continue;
				n = add(o, n, max, s, to, 0);
			}
			if (t == XK_K && !caps) {
				int hr = side > 0 ? 0 : 56, ks = side > 0 ? XK_WK : XK_BK,
				    qs = side > 0 ? XK_WQ : XK_BQ;

				if (s == hr + 4 && !xk_attacked(p, s, -side)) {
					if ((p->castle & ks) && !p->sq[hr + 5] && !p->sq[hr + 6] &&
					    !xk_attacked(p, hr + 5, -side))
						n = add(o, n, max, s, hr + 6, 0);
					if ((p->castle & qs) && !p->sq[hr + 3] && !p->sq[hr + 2] &&
					    !p->sq[hr + 1] && !xk_attacked(p, hr + 3, -side))
						n = add(o, n, max, s, hr + 2, 0);
				}
			}
			continue;
		}
		for (i = (t == XK_B ? 4 : 0); i < (t == XK_R ? 4 : 8); i++)
			for (d = 1; ; d++) {
				nf = f + sdf[i] * d; nr = r + sdr[i] * d;
				if ((unsigned) nf > 7 || (unsigned) nr > 7) break;
				to = nr * 8 + nf;
				if (p->sq[to] * side > 0) break;
				if (!caps || p->sq[to] != 0) n = add(o, n, max, s, to, 0);
				if (p->sq[to] != 0) break;
			}
	}
	return n;
}

void xk_make(XkPos *p, uint16_t m, XkUndo *u)
{
	int from = XK_FROM(m), to = XK_TO(m), pc = p->sq[from], t = absp(pc),
	    side = p->side, cap = p->sq[to];

	u->moved = (int8_t) pc;
	u->castle = p->castle;
	u->ep = p->ep;
	u->half = p->half;
	if (t == XK_P && to == p->ep && cap == 0 && (from & 7) != (to & 7)) {
		int cs = to - 8 * side;

		cap = p->sq[cs];
		p->sq[cs] = 0;
	}
	u->cap = (int8_t) cap;
	p->sq[to] = (int8_t) (XK_PROMO(m) ? side * XK_PROMO(m) : pc);
	p->sq[from] = 0;
	if (t == XK_K) {
		p->ksq[kidx(side)] = (uint8_t) to;
		if (to - from == 2) { p->sq[to - 1] = p->sq[to + 1]; p->sq[to + 1] = 0; }
		else if (from - to == 2) { p->sq[to + 1] = p->sq[to - 2]; p->sq[to - 2] = 0; }
	}
	if (from == 4 || to == 4) p->castle &= (uint8_t) ~(XK_WK | XK_WQ);
	if (from == 60 || to == 60) p->castle &= (uint8_t) ~(XK_BK | XK_BQ);
	if (from == 0 || to == 0) p->castle &= (uint8_t) ~XK_WQ;
	if (from == 7 || to == 7) p->castle &= (uint8_t) ~XK_WK;
	if (from == 56 || to == 56) p->castle &= (uint8_t) ~XK_BQ;
	if (from == 63 || to == 63) p->castle &= (uint8_t) ~XK_BK;
	p->ep = (t == XK_P && (to - from == 16 || from - to == 16)) ? (int8_t) ((from + to) / 2) : -1;
	p->half = (t == XK_P || cap) ? 0 : (uint8_t) (p->half < 255 ? p->half + 1 : 255);
	p->side = (int8_t) -side;
	p->ply++;
}

void xk_unmake(XkPos *p, uint16_t m, const XkUndo *u)
{
	int from = XK_FROM(m), to = XK_TO(m), pc = u->moved, t = absp(pc),
	    side = sgn(pc);

	p->side = (int8_t) side;
	p->ply--;
	p->castle = u->castle;
	p->ep = u->ep;
	p->half = u->half;
	p->sq[from] = (int8_t) pc;
	if (t == XK_P && to == u->ep && u->cap != 0 && (from & 7) != (to & 7)) {
		p->sq[to] = 0;
		p->sq[to - 8 * side] = u->cap;
	} else
		p->sq[to] = u->cap;
	if (t == XK_K) {
		p->ksq[kidx(side)] = (uint8_t) from;
		if (to - from == 2) { p->sq[to + 1] = p->sq[to - 1]; p->sq[to - 1] = 0; }
		else if (from - to == 2) { p->sq[to - 2] = p->sq[to + 1]; p->sq[to + 1] = 0; }
	}
}

static int legal_made(const XkPos *p)
{
	/* after xk_make: the side that moved must not be in check */
	return !xk_attacked(p, p->ksq[kidx(-p->side)], p->side);
}

int xk_moves(const XkPos *p, uint16_t *out, int max)
{
	uint16_t tmp[224];
	XkPos q = *p;
	XkUndo u;
	int n = gen(p, tmp, 224, 0), i, k = 0;

	if (n > 224) n = 224;
	for (i = 0; i < n; i++) {
		xk_make(&q, tmp[i], &u);
		if (legal_made(&q) && k < max) out[k++] = tmp[i];
		xk_unmake(&q, tmp[i], &u);
	}
	return k;
}

uint16_t xk_find(const XkPos *p, int from, int to, int promo)
{
	uint16_t mv[224];
	int n = xk_moves(p, mv, 224), i;

	for (i = 0; i < n; i++)
		if (XK_FROM(mv[i]) == from && XK_TO(mv[i]) == to) {
			if (XK_PROMO(mv[i]) == 0) return mv[i];
			if (XK_PROMO(mv[i]) == (promo ? promo : XK_Q)) return mv[i];
		}
	return 0;
}

int xk_status(const XkPos *p)
{
	uint16_t mv[224];
	int n = xk_moves(p, mv, 224), s, np = 0, nm = 0;

	if (n == 0) return xk_incheck(p) ? XK_MATE : XK_STALEMATE;
	if (p->half >= 100) return XK_DRAW50;
	for (s = 0; s < 64; s++) {
		int t = absp(p->sq[s]);

		if (t == XK_P || t == XK_R || t == XK_Q) np++;
		else if (t == XK_N || t == XK_B) nm++;
	}
	if (np == 0 && nm <= 1) return XK_DEAD;
	return XK_PLAYING;
}

int xk_replay(XkPos *p, const uint16_t *mv, int n)
{
	XkUndo u;
	int i;

	xk_start(p);
	for (i = 0; i < n; i++) {
		if (mv[i] == 0 || xk_find(p, XK_FROM(mv[i]), XK_TO(mv[i]),
					  XK_PROMO(mv[i])) != mv[i]) {
			xk_start(p);
			return -1;
		}
		xk_make(p, mv[i], &u);
	}
	return 0;
}

/* ------------------------------------------------------------------ */
/* evaluation                                                          */

static int cent(int s)
{
	int f = s & 7, r = s >> 3;

	return (f < 4 ? f : 7 - f) + (r < 4 ? r : 7 - r);	/* 0 .. 6 */
}

static int pos_value(int t, int s, int side, int endgame)
{
	int f = s & 7, r = s >> 3, rr = side > 0 ? r : 7 - r, c = cent(s), v = 0;

	switch (t) {
	case XK_P:
		v = 7 * (rr - 1);
		if (rr >= 5) v += 12 * (rr - 4);
		if ((f == 3 || f == 4) && rr >= 2 && rr <= 4) v += 8;
		if (f == 0 || f == 7) v -= 6;
		break;
	case XK_N: v = 6 * c - (rr == 0 ? 12 : 0); break;
	case XK_B: v = 3 * c - (rr == 0 ? 8 : 0); break;
	case XK_R:
		v = (rr == 6 ? 15 : 0) + (f == 3 || f == 4 ? 4 : 0);
		break;
	case XK_Q: v = c; break;
	case XK_K:
		if (endgame) v = 8 * c;
		else {
			v = rr == 0 ? 8 : -14 * rr;
			if (f == 6 || f == 2) v += rr == 0 ? 18 : 0;
			else if (f == 3 || f == 4) v -= 6;
		}
		break;
	}
	return v;
}

int xk_eval(const XkPos *p)
{
	int s, score = 0, mat[2] = { 0, 0 }, bish[2] = { 0, 0 }, t, side, i, eg;

	for (s = 0; s < 64; s++) {
		t = absp(p->sq[s]);
		if (t == 0 || t == XK_K) continue;
		if (t != XK_P) mat[p->sq[s] > 0 ? 0 : 1] += val[t];
		if (t == XK_B) bish[p->sq[s] > 0 ? 0 : 1]++;
	}
	eg = mat[0] + mat[1] < 2600;
	for (s = 0; s < 64; s++) {
		t = absp(p->sq[s]);
		if (t == 0) continue;
		side = sgn(p->sq[s]);
		score += side * (val[t] + pos_value(t, s, side, eg));
	}
	for (i = 0; i < 2; i++)
		if (bish[i] >= 2) score += i == 0 ? 30 : -30;
	if (eg) {
		/* the stronger side brings its king close to the weaker one */
		int ws = (int) p->ksq[0], bs = (int) p->ksq[1], dx, dy, d;

		dx = (ws & 7) - (bs & 7); if (dx < 0) dx = -dx;
		dy = (ws >> 3) - (bs >> 3); if (dy < 0) dy = -dy;
		d = dx + dy;
		if (score > 200) score += 4 * (14 - d);
		else if (score < -200) score -= 4 * (14 - d);
	}
	return p->side > 0 ? score : -score;
}

/* ------------------------------------------------------------------ */
/* search                                                              */

/* Value of a move for ordering (not a search value). */
static int order(const XkEng *e, const XkPos *p, uint16_t m, int ply)
{
	int v = 0, cap = absp(p->sq[XK_TO(m)]);

	if (cap == 0 && absp(p->sq[XK_FROM(m)]) == XK_P && XK_TO(m) == p->ep &&
	    (XK_FROM(m) & 7) != (XK_TO(m) & 7))
		cap = XK_P;
	if (cap) v = 1000 + val[cap] - val[absp(p->sq[XK_FROM(m)])] / 8;
	if (XK_PROMO(m)) v += 800 + XK_PROMO(m);
	if (!cap && ply < XK_MAXPLY && e->killer[ply] == m) v += 500;
	return v;
}

/* Move the best-ordered move of o[i..n) to o[i]. */
static void pick(const XkEng *e, const XkPos *p, uint16_t *o, int i, int n, int ply)
{
	int j, best = i, bv = -1, v;
	uint16_t t;

	for (j = i; j < n; j++) {
		v = order(e, p, o[j], ply);
		if (v > bv) { bv = v; best = j; }
	}
	t = o[i]; o[i] = o[best]; o[best] = t;
}

#define XK_FIRST	20000L	/* nodes the first ply may take over the budget */

static int tick(XkEng *e)
{
	e->nodes++;
	if ((e->nodes & 255) == 0) {
		/* the first ply has its own allowance on top (a move must come
		 * out of it), but it has an end too and hears the poll: its
		 * captures search ran over a million nodes in busy positions */
		if (e->nodes >= e->max_nodes + (e->depth > 1 ? 0 : XK_FIRST)
		    || (e->poll && e->poll(e->ctx)))
			e->stop = 1;
	}
	return e->stop;
}

static int quiesce(XkEng *e, XkPos *p, int alpha, int beta, int ply)
{
	int stand, n, i, base = e->sp, sc, room;
	uint16_t *o;

	if (tick(e)) return 0;
	stand = xk_eval(p);
	if (ply >= XK_MAXPLY - 1 || stand >= beta) return stand;
	if (stand > alpha) alpha = stand;
	room = XK_MSTACK - base;
	if (room < 64) return stand;
	o = e->mv + base;
	n = gen(p, o, room > 100 ? 100 : room, 1);
	if (n > 100) n = 100;
	e->sp = base + n;
	for (i = 0; i < n; i++) {
		pick(e, p, o, i, n, XK_MAXPLY);
		xk_make(p, o[i], &e->un[ply]);
		if (!legal_made(p)) { xk_unmake(p, o[i], &e->un[ply]); continue; }
		sc = -quiesce(e, p, -beta, -alpha, ply + 1);
		xk_unmake(p, o[i], &e->un[ply]);
		if (e->stop) break;
		if (sc >= beta) { alpha = sc; break; }
		if (sc > alpha) alpha = sc;
	}
	e->sp = base;
	return alpha;
}

static int search(XkEng *e, XkPos *p, int depth, int alpha, int beta, int ply)
{
	int n, i, base = e->sp, sc, legal = 0, best = -INF, room, chk;
	uint16_t *o;

	if (tick(e)) return 0;
	if (p->half >= 100)	/* a mate on the 100th ply still wins */
		return xk_status(p) == XK_MATE ? -MATE + ply : 0;
	chk = xk_incheck(p);
	if (chk && ply < XK_MAXPLY - 6) depth++;
	if (depth <= 0 || ply >= XK_MAXPLY - 5) return quiesce(e, p, alpha, beta, ply);
	room = XK_MSTACK - base;
	if (room < 128) return xk_eval(p);
	o = e->mv + base;
	n = gen(p, o, room > 128 ? 128 : room, 0);
	if (n > 128) n = 128;
	e->sp = base + n;
	for (i = 0; i < n; i++) {
		pick(e, p, o, i, n, ply);
		xk_make(p, o[i], &e->un[ply]);
		if (!legal_made(p)) { xk_unmake(p, o[i], &e->un[ply]); continue; }
		legal++;
		sc = -search(e, p, depth - 1, -beta, -alpha, ply + 1);
		xk_unmake(p, o[i], &e->un[ply]);
		if (e->stop) { e->sp = base; return 0; }
		if (sc > best) best = sc;
		if (sc > alpha) alpha = sc;
		if (alpha >= beta) {
			if (p->sq[XK_TO(o[i])] == 0) e->killer[ply] = o[i];
			break;
		}
	}
	e->sp = base;
	if (legal == 0) return chk ? -MATE + ply : 0;
	return best;
}

static uint32_t xr(XkEng *e)
{
	uint32_t x = e->rs;

	x ^= x << 13; x ^= x >> 17; x ^= x << 5;
	e->rs = x;
	return x >> 8;
}

uint16_t xk_think(XkEng *e, XkPos *p, int max_depth, long max_nodes,
		  int noise, uint32_t seed)
{
	uint16_t *o = e->mv, best = 0, found;
	int n, d, i, sc, bs, alpha, ib = 0;
	int maxd = max_depth;

	if (maxd < 1) maxd = 1;
	if (maxd > XK_MAXPLY - 6) maxd = XK_MAXPLY - 6;
	memset(e->killer, 0, sizeof e->killer);
	e->rs = seed ? seed : 0x2468ACEu;
	e->nodes = 0;
	e->max_nodes = max_nodes;
	e->stop = 0;
	e->score = 0;
	e->done = 0;
	n = xk_moves(p, o, 200);
	if (n == 0) return 0;
	best = o[0];
	if (n == 1) { e->done = 1; return best; }
	for (d = 1; d <= maxd; d++) {
		e->depth = d;
		e->sp = n;
		bs = -INF;
		alpha = -INF;
		found = 0;
		for (i = 0; i < n; i++) {
			XkUndo u;
			int ns = 0;

			xk_make(p, o[i], &u);
			/* the luck is added at the last depth only, and only
			 * there every move needs its true score */
			sc = -search(e, p, d - 1, -INF,
				     noise > 0 && d == maxd ? INF : -alpha, 1);
			xk_unmake(p, o[i], &u);
			if (e->stop) break;
			if (noise > 0 && d == maxd) ns = (int) (xr(e) % (unsigned) noise);
			if (i == 0 || sc + ns > bs) {
				bs = sc + ns;
				found = o[i];
				ib = i;
			}
			if (sc > alpha && !(noise > 0 && d == maxd)) alpha = sc;
		}
		/* the first ply cut short: the best of the moves it did */
		if (e->stop && d == 1 && i > 0) best = found;
		if (e->stop) break;
		/* a finished depth: its best move goes first at the next one */
		best = found;
		e->score = bs;
		e->done = d;
		o[ib] = o[0];
		o[0] = best;
		if (bs > MATE - 100) break;	/* a mate was found */
	}
	return best;
}
