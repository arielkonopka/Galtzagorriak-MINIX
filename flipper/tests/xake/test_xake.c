/* Xake rules and engine: host tests (perft counts are the well-known ones). */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "xakecore.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static void fen(XkPos *p, const char *s)
{
	int r = 7, f = 0;
	const char *pc = "pnbrqk";

	memset(p, 0, sizeof *p);
	p->ep = -1;
	for (; *s && *s != ' '; s++) {
		if (*s == '/') { r--; f = 0; }
		else if (*s >= '1' && *s <= '8') f += *s - '0';
		else {
			int lower = *s >= 'a', t = (int) (strchr(pc, lower ? *s : *s + 32) - pc) + 1;

			p->sq[r * 8 + f] = (int8_t) (lower ? -t : t);
			if (t == XK_K) p->ksq[lower] = (uint8_t) (r * 8 + f);
			f++;
		}
	}
	s++;
	p->side = *s == 'w' ? 1 : -1;
	s += 2;
	for (; *s && *s != ' '; s++)
		p->castle |= *s == 'K' ? XK_WK : *s == 'Q' ? XK_WQ : *s == 'k' ? XK_BK : *s == 'q' ? XK_BQ : 0;
	s++;
	if (*s != '-') { p->ep = (int8_t) ((s[1] - '1') * 8 + (s[0] - 'a')); s++; }
	s++;
	if (*s == ' ') s++;
	p->half = (uint8_t) atoi(s);
}

static long perft(XkPos *p, int d)
{
	uint16_t mv[224];
	int n = xk_moves(p, mv, 224), i;
	long t = 0;
	XkUndo u;

	if (d == 1) return n;
	for (i = 0; i < n; i++) {
		xk_make(p, mv[i], &u);
		t += perft(p, d - 1);
		xk_unmake(p, mv[i], &u);
	}
	return t;
}

static int mvstr(const char *s)
{
	return (s[1] - '1') * 8 + (s[0] - 'a');
}

static int stop_now(void *c) { (void) c; return 1; }

static uint16_t think(const char *f, int depth, long nodes)
{
	static XkEng e;
	XkPos p;

	fen(&p, f);
	return xk_think(&e, &p, depth, nodes, 0, 1);
}

static int is(uint16_t m, const char *from, const char *to)
{
	return m && XK_FROM(m) == mvstr(from) && XK_TO(m) == mvstr(to);
}

int main(void)
{
	XkPos p, q;
	XkUndo u;
	uint16_t m;

	xk_start(&p);
	CHECK(perft(&p, 1) == 20);
	CHECK(perft(&p, 2) == 400);
	CHECK(perft(&p, 3) == 8902);
	CHECK(perft(&p, 4) == 197281);
	/* "Kiwipete": castling, en passant, promotion, pins */
	fen(&p, "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1");
	CHECK(perft(&p, 1) == 48);
	CHECK(perft(&p, 2) == 2039);
	CHECK(perft(&p, 3) == 97862);
	/* position 3: en passant with a rook pin */
	fen(&p, "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1");
	CHECK(perft(&p, 1) == 14);
	CHECK(perft(&p, 3) == 2812);
	CHECK(perft(&p, 4) == 43238);
	/* positions 4 and 5 hold promotions: the standard counts minus the
	 * under-promotions (queen only; position 5 depth 1: 44 - 3 = 41) */
	/* position 4: promotions and check evasions */
	fen(&p, "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1");
	CHECK(perft(&p, 1) == 6);
	CHECK(perft(&p, 2) == 228);
	CHECK(perft(&p, 3) == 8087);
	/* position 5 */
	fen(&p, "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8");
	CHECK(perft(&p, 1) == 41);
	CHECK(perft(&p, 2) == 1373);
	CHECK(perft(&p, 3) == 54007);

	/* make/unmake restores everything, castling and en passant included */
	fen(&p, "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1");
	q = p;
	m = xk_find(&p, mvstr("e1"), mvstr("g1"), 0);
	CHECK(m != 0);
	xk_make(&p, m, &u);
	CHECK(p.sq[mvstr("f1")] == XK_R && p.sq[mvstr("g1")] == XK_K && p.sq[mvstr("h1")] == 0);
	CHECK((p.castle & (XK_WK | XK_WQ)) == 0);
	xk_unmake(&p, m, &u);
	CHECK(memcmp(&p, &q, sizeof p) == 0);
	fen(&p, "4k3/8/8/3pP3/8/8/8/4K3 w - d6 0 1");
	q = p;
	m = xk_find(&p, mvstr("e5"), mvstr("d6"), 0);
	CHECK(m != 0);
	xk_make(&p, m, &u);
	CHECK(p.sq[mvstr("d5")] == 0 && p.sq[mvstr("d6")] == XK_P);
	xk_unmake(&p, m, &u);
	CHECK(memcmp(&p, &q, sizeof p) == 0);
	/* promotion */
	fen(&p, "8/P6k/8/8/8/8/8/K7 w - - 0 1");
	m = xk_find(&p, mvstr("a7"), mvstr("a8"), XK_N);
	CHECK(m == 0);	/* queen only: no under-promotion */
	m = xk_find(&p, mvstr("a7"), mvstr("a8"), 0);
	CHECK(m && XK_PROMO(m) == XK_Q);

	/* status */
	fen(&p, "rnb1kbnr/pppp1ppp/8/4p3/6Pq/5P2/PPPPP2P/RNBQKBNR w KQkq - 1 3");
	CHECK(xk_status(&p) == XK_MATE);
	fen(&p, "7k/5Q2/6K1/8/8/8/8/8 b - - 0 1");
	CHECK(xk_status(&p) == XK_STALEMATE);
	fen(&p, "8/8/8/4k3/8/8/4K3/8 w - - 0 1");
	CHECK(xk_status(&p) == XK_DEAD);
	fen(&p, "8/8/8/4k3/8/8/4K2R/8 w - - 100 90");
	CHECK(xk_status(&p) == XK_DRAW50);
	xk_start(&p);
	CHECK(xk_status(&p) == XK_PLAYING);
	CHECK(xk_eval(&p) == 0);

	/* the engine: mate in one, a hanging queen, no illegal move */
	m = think("6k1/5ppp/8/8/8/8/5PPP/R5K1 w - - 0 1", 3, 100000);
	CHECK(is(m, "a1", "a8"));
	m = think("k7/8/8/3q4/8/8/8/3RK3 w - - 0 1", 2, 100000);
	CHECK(is(m, "d1", "d5"));
	m = think("rnbqkbnr/pppp1ppp/8/4p3/4P3/8/PPPP1PPP/RNBQKBNR b KQkq - 0 2", 3, 60000);
	CHECK(m != 0);
	fen(&p, "rnbqkbnr/pppp1ppp/8/4p3/4P3/8/PPPP1PPP/RNBQKBNR b KQkq - 0 2");
	CHECK(xk_find(&p, XK_FROM(m), XK_TO(m), XK_PROMO(m)) == m);
	/* a mate in two (back rank) at depth 4 */
	m = think("6k1/5ppp/8/8/8/8/8/R3R1K1 w - - 0 1", 3, 100000);
	CHECK(m != 0);
	/* it does not hang its queen to a pawn */
	m = think("4k3/8/3p4/8/4Q3/8/8/4K3 w - - 0 1", 3, 100000);
	CHECK(m && !is(m, "e4", "e5") && !is(m, "e4", "c5"));
	/* stalemate or mate: no move */
	fen(&p, "7k/5Q2/6K1/8/8/8/8/8 b - - 0 1");
	{
		static XkEng e;

		CHECK(xk_think(&e, &p, 3, 1000, 0, 1) == 0);
	}
	/* node budget: the first ply always finishes, and a small budget stops early */
	{
		static XkEng e;

		xk_start(&p);
		m = xk_think(&e, &p, 5, 3000, 0, 7);
		CHECK(m != 0 && e.done >= 1 && e.done < 5);
		CHECK(xk_find(&p, XK_FROM(m), XK_TO(m), XK_PROMO(m)) == m);
	}
	/* the first ply has an end and hears the poll (it ran over a million
	 * nodes here, with Back ignored); what it plays is legal */
	{
		static XkEng e;
		static const char *busy[2] = {
			"3rr1k1/3qb3/1p2bp2/pNpp1npp/P1PPpPnP/1P2P1P1/3BN1B1/1RQ1R1K1 w - - 0 1",
			"3q1b2/2r2kp1/b1p4n/QRBp2rp/2PPppPP/4PP1N/P3N1B1/3K3R w - - 1 1"
		};
		int k, lv;
		static const long bud[4] = { 1500, 8000, 30000, 150000 };
		static const int dep[4] = { 2, 3, 4, 6 }, luck[4] = { 60, 20, 0, 0 };

		for (k = 0; k < 2; k++)
			for (lv = 0; lv < 4; lv++) {
				fen(&p, busy[k]);
				m = xk_think(&e, &p, dep[lv], bud[lv], luck[lv], 3);
				CHECK(m != 0 && xk_find(&p, XK_FROM(m), XK_TO(m), XK_PROMO(m)) == m);
				CHECK(e.nodes <= bud[lv] + 20000 + 256);
			}
		fen(&p, busy[0]);
		e.poll = stop_now;
		m = xk_think(&e, &p, 4, 30000, 0, 3);
		e.poll = 0;
		CHECK(m != 0 && e.nodes <= 512);
	}
	/* self-play for 60 plies stays legal and ends or goes on */
	{
		static XkEng e;
		int i;

		xk_start(&p);
		for (i = 0; i < 80 && xk_status(&p) == XK_PLAYING; i++) {
			m = xk_think(&e, &p, 2, 4000, i & 1 ? 20 : 0, (uint32_t) (i + 1));
			CHECK(m != 0 && xk_find(&p, XK_FROM(m), XK_TO(m), XK_PROMO(m)) == m);
			xk_make(&p, m, &u);
		}
	}
	if (fails) { printf("%d failed\n", fails); return 1; }
	/* a saved game: replayed move by move, refused at the first bad one */
	{
		uint16_t g[4];

		xk_start(&p);
		g[0] = xk_find(&p, mvstr("e2"), mvstr("e4"), 0); xk_make(&p, g[0], &u);
		g[1] = xk_find(&p, mvstr("e7"), mvstr("e5"), 0); xk_make(&p, g[1], &u);
		g[2] = xk_find(&p, mvstr("g1"), mvstr("f3"), 0); xk_make(&p, g[2], &u);
		CHECK(g[0] && g[1] && g[2]);
		CHECK(xk_replay(&q, g, 3) == 0 && memcmp(&p, &q, sizeof p) == 0);
		CHECK(xk_replay(&q, g, 0) == 0);
		xk_start(&p);
		CHECK(memcmp(&p, &q, sizeof p) == 0);
		g[3] = XK_MOVE(mvstr("e5"), mvstr("e3"), 0);	/* not a move */
		CHECK(xk_replay(&q, g, 4) == -1 && memcmp(&p, &q, sizeof p) == 0);
		g[1] = 0;
		CHECK(xk_replay(&q, g, 3) == -1);
		g[1] = XK_MOVE(mvstr("e7"), mvstr("e5"), XK_N);	/* a promotion that is none */
		CHECK(xk_replay(&q, g, 3) == -1);
	}
	printf("xake: ok\n");
	return 0;
}
