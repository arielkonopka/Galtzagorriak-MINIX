/* SPDX-License-Identifier: GPL-3.0-or-later
 * piece - load, check and run the pieces pinned to things (piece.h).
 */
#include <sys/types.h>
#include <string.h>
#include <unistd.h>
#include "piece.h"

static int at(int fd, long off, void *to, unsigned n)
{
	return lseek(fd, (off_t) off, SEEK_SET) == (off_t) off &&
	       read(fd, (char *) to, n) == (int) n;
}

static uint32_t hash(uint32_t h, const uint8_t *p, unsigned n)
{
	while (n--) h = (h ^ *p++) * 16777619UL;
	return h;
}

int piece_head(int fd, int n, Piece *g)
{
	g->n = 0;
	if (n < 1 || !at(fd, 0L, &g->h, sizeof g->h) || g->h.sum != PIECE_MAGIC ||
	    (uint32_t) n > g->h.off || !at(fd, (long) n * (long) sizeof g->h, &g->h, sizeof g->h))
		return 0;
	g->h.name[sizeof g->h.name - 1] = 0;
	return g->h.size > 0 && g->h.size <= PIECE_MOST;
}

/* The code that goes with the head in g. */
static int code(int fd, int n, Piece *g)
{
	uint32_t h;

	if (g->h.size > g->room || !at(fd, (long) g->h.off, g->code, g->h.size)) return 0;
	h = hash(2166136261UL, (const uint8_t *) &g->h + 4, sizeof g->h - 4);
	if (hash(h, g->code, g->h.size) != g->h.sum) return 0;
	g->n = (uint16_t) n;
	return 1;
}

int piece_load(int fd, int n, Piece *g)
{
	return (n > 0 && g->n == n) || (piece_head(fd, n, g) && code(fd, n, g));
}

#ifdef __arm__
int piece_run(const Piece *g, PieceEnv *e)
{
	int (*f)(PieceEnv *);

	/* fresh code: finish the writes, drop what was fetched ahead */
	__asm__ volatile ("dsb\n\tisb" : : : "memory");
	f = (int (*)(PieceEnv *)) ((uint32_t) g->code | 1);	/* Thumb */
	return f(e);
}
#endif

static int one(const PieceFiles *f, Piece *g, PieceEnv *e, int n, uint8_t *own)
{
	/* one that does not listen costs its head, not its code */
	if (g->n != n && !piece_head(f->reg, n, g)) return 0;
	if (!(g->h.events >> e->event & 1)) return 0;
	if (g->n != n && !code(f->reg, n, g)) return 0;
	e->own = own;
	piece_run(g, e);
	return 1;
}

int piece_calm(const PieceFiles *f, unsigned place)
{
	Pin pin[PINS];
	uint8_t own[PINS][PIECE_OWN];
	int i, n;

	if (!at(f->pins, (long) place * (long) sizeof pin, pin, sizeof pin)) return 0;
	for (i = 0; i < PINS; i++) {
		n = PIN_PIECE(pin[i]);
		if (n == PIECE_SLEEPY || n == PIECE_PLAYFUL) return 1;
		if (n == PIECE_PROUD)
			return at(f->own, (long) place * (long) sizeof own, own, sizeof own) && own[i][0];
	}
	return 0;
}

int piece_place(const PieceFiles *f, Piece *g, PieceEnv *e, unsigned place)
{
	Pin pin[PINS];
	uint8_t own[PINS][PIECE_OWN], old[PIECE_OWN];
	int i, ran = 0;

	if (!at(f->pins, (long) place * (long) sizeof pin, pin, sizeof pin)) return 0;
	/* most places have nothing to say to most events: no more reads */
	for (i = 0; i < PINS; i++)
		if (PIN_PIECE(pin[i]) && pin[i].events >> e->event & 1) break;
	if (i == PINS) return 0;
	if (!at(f->own, (long) place * (long) sizeof own, own, sizeof own))
		memset(own, 0, sizeof own);
	for (; i < PINS; i++) {
		if (!PIN_PIECE(pin[i]) || !(pin[i].events >> e->event & 1)) continue;
		memcpy(old, own[i], PIECE_OWN);
		ran += one(f, g, e, PIN_PIECE(pin[i]), own[i]);
		if (memcmp(old, own[i], PIECE_OWN) == 0) continue;
		/* a card that is full or pulled out: it is forgotten, that is all */
		if (lseek(f->own, (off_t) ((long) place * (long) sizeof own), SEEK_SET) < 0 ||
		    write(f->own, (char *) own, sizeof own) != (int) sizeof own) continue;
	}
	return ran;
}

int piece_loti(const PieceFiles *f, Piece *g, PieceEnv *e)
{
	uint8_t none[PIECE_OWN];
	int i, n, ran = 0;

	for (i = 0; i < CC_WORN; i++) {
		if ((n = e->s->worn[i]) == 0) continue;
		memset(none, 0, sizeof none);
		ran += one(f, g, e, n, none);
	}
	return ran;
}

int piece_use(const PieceFiles *f, Piece *g, PieceEnv *e, int n)
{
	uint8_t none[PIECE_OWN];

	if (!piece_load(f->reg, n, g) || !(g->h.events >> PE_USE & 1)) return -1;
	if (e->s->mp < CC_COST(e->s, g->h.cost)) return -2;
	e->s->mp = (uint8_t) (e->s->mp - CC_COST(e->s, g->h.cost));
	memset(none, 0, sizeof none);
	e->own = none;
	e->event = PE_USE;
	return piece_run(g, e) != 0;
}
