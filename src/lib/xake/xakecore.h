/* SPDX-License-Identifier: GPL-3.0-or-later
 * xakecore - the rules and a small engine of Xake ("chess" in Basque),
 * Galtzagorriak MINIX.  Pure logic: no I/O, no malloc, no globals.
 *
 * Full rules: castling, en passant, promotion (to a queen, or to any piece
 * when the caller asks), check, mate, stalemate, the 50-move rule and the
 * dead position with too little material.  Threefold repetition is not
 * detected (it would cost RAM for a history of positions).
 *
 * The engine is a negamax with alpha-beta pruning, iterative deepening,
 * a quiescence search over captures, MVV-LVA and killer-move ordering,
 * and an evaluation of material plus a few cheap positional terms computed
 * from formulas (no tables).  It has no hash table: RAM is the caller's
 * XkEng (about 1.5 KB) and the position (72 B).  A search stops when its node budget is
 * used or when the caller's poll() says so, and then the best move of the
 * last finished depth is played.
 *
 * Squares are 0..63, a1 = 0, b1 = 1, ... h1 = 7, a2 = 8 ... h8 = 63.
 * Pieces: 1 pawn, 2 knight, 3 bishop, 4 rook, 5 queen, 6 king; white
 * positive, black negative.  A move is a uint16_t: from | to << 6 |
 * promotion piece type << 12 (0 = none; 2..5).
 */
#ifndef XAKE_CORE_H
#define XAKE_CORE_H

#include <stdint.h>

#define XK_P 1
#define XK_N 2
#define XK_B 3
#define XK_R 4
#define XK_Q 5
#define XK_K 6

#define XK_WK 1			/* castling rights */
#define XK_WQ 2
#define XK_BK 4
#define XK_BQ 8

typedef struct {
	int8_t sq[64];
	int8_t side;		/* +1 white to move, -1 black */
	uint8_t castle;
	int8_t ep;		/* square a pawn may capture onto, or -1 */
	uint8_t half;		/* plies since a capture or a pawn move */
	uint16_t ply;		/* plies played since the start */
	uint8_t ksq[2];		/* the kings: [0] white, [1] black */
} XkPos;

typedef struct {
	int8_t moved, cap;
	uint8_t castle, half;
	int8_t ep;
} XkUndo;

#define XK_MOVE(f, t, p) ((uint16_t)((f) | (t) << 6 | (p) << 12))
#define XK_FROM(m) ((m) & 63)
#define XK_TO(m) (((m) >> 6) & 63)
#define XK_PROMO(m) ((m) >> 12)

/* xk_status results */
#define XK_PLAYING 0
#define XK_MATE 1		/* the side to move is mated */
#define XK_STALEMATE 2
#define XK_DRAW50 3
#define XK_DEAD 4		/* too little material for a mate */

void xk_start(XkPos *p);
/* Legal moves of the side to move into out[0..max); returns the count. */
int xk_moves(const XkPos *p, uint16_t *out, int max);
/* make/unmake a move that xk_moves gave (or a pseudo-legal one). */
void xk_make(XkPos *p, uint16_t m, XkUndo *u);
void xk_unmake(XkPos *p, uint16_t m, const XkUndo *u);
int xk_attacked(const XkPos *p, int sq, int by);	/* by: +1 or -1 */
int xk_incheck(const XkPos *p);
int xk_status(const XkPos *p);
/* A saved game: the start position and n moves, each checked as legal.
 * 0, or -1 (p is then the start position) at the first move that is not. */
int xk_replay(XkPos *p, const uint16_t *mv, int n);
/* Is the move of this piece a legal one?  Used by the UI to match a
 * from/to pair; returns the move (with its promotion) or 0. */
uint16_t xk_find(const XkPos *p, int from, int to, int promo);

#define XK_MAXPLY 16
#define XK_MSTACK 400

typedef struct XkEng {
	uint16_t mv[XK_MSTACK];
	XkUndo un[XK_MAXPLY];
	uint16_t killer[XK_MAXPLY];
	uint32_t rs;			/* random state (the level-1 noise) */
	long nodes, max_nodes;
	int (*poll)(void *);		/* nonzero: stop thinking */
	void *ctx;
	int sp, stop, depth;
	int score;			/* of the move returned, side to move's view */
	int done;			/* the depth that finished */
} XkEng;

/* Think about the side to move.  max_depth plies (1..XK_MAXPLY-5), at most
 * max_nodes nodes (the first ply may take 20000 more, then the best move it has is played), noise > 0 adds up to
 * that many centipawns of luck to a move's value (a weaker player).
 * Returns the move, or 0 when there is none. */
uint16_t xk_think(XkEng *e, XkPos *p, int max_depth, long max_nodes,
		  int noise, uint32_t seed);
/* The static value of the position for the side to move, in centipawns. */
int xk_eval(const XkPos *p);

#endif
