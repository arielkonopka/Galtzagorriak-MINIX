/* SPDX-License-Identifier: GPL-3.0-or-later
 * leizeacore - the rules of Leizea ("the cave"), a small roguelike
 * (Galtzagorriak MINIX).  Pure logic: no I/O, no malloc, no globals.
 *
 * An original game: seven cave levels of rooms and corridors made anew each
 * run, five kinds of beasts, gold, potions and blades, and the amulet
 * at the bottom.  One death ends the run.  The level is 40 x 24 tiles; the
 * map takes 2 bits a tile and what you have seen 1 bit, so the whole state
 * is about 530 bytes and the caller owns it.  The randomness is injected so
 * the host tests are deterministic.  Nothing is saved: no flash writes.
 */
#ifndef LEIZEA_CORE_H
#define LEIZEA_CORE_H

#include <stdint.h>

#define LZ_W		40
#define LZ_H		24
#define LZ_DEPTHS	7	/* the amulet lies on this level */
#define LZ_MON		8
#define LZ_ITEM		8
#define LZ_SIGHT	5	/* how far you see, in tiles */

/* Tiles. */
#define LZ_ROCK		0
#define LZ_FLOOR	1
#define LZ_STAIRS	2

/* Beasts (kind 0 = a free slot). */
#define LZM_NONE	0
#define LZM_RAT		1	/* arratoi */
#define LZM_BAT		2	/* saguzar: flutters about */
#define LZM_WOLF	3	/* otso */
#define LZM_GHOST	4	/* mamu: walks through rock */
#define LZM_DRAGON	5	/* herensuge */
#define LZ_KINDS	6

/* Items (kind 0 = none). */
#define LZI_GOLD	1
#define LZI_POTION	2
#define LZI_BLADE	3
#define LZI_AMULET	4

typedef enum { LZ_PLAY = 0, LZ_DEAD, LZ_WON } LzState;

/* What the last turn did, for the message line. */
typedef enum {
	LZE_NONE = 0,
	LZE_HIT,	/* you hit a beast: kind, damage */
	LZE_KILL,	/* you killed it: kind */
	LZE_BITTEN,	/* a beast hit you: kind, damage */
	LZE_MISSED,	/* a beast missed you: kind */
	LZE_GOLD,	/* picked up: amount */
	LZE_POTION,	/* hit points gained */
	LZE_BLADE,	/* the new attack bonus */
	LZE_STAIRS,	/* you stand on the stairs */
	LZE_DOWN,	/* the new depth */
	LZE_REST,
	LZE_DIED,	/* killed by: kind */
	LZE_WON
} LzEvent;

/* Randomness: a number in [0, n), n >= 1. */
typedef uint16_t (*lz_rng)(void *ctx, uint16_t n);

typedef struct { int8_t x, y, hp; uint8_t kind; } LzMon;
typedef struct { int8_t x, y; uint8_t kind; } LzItem;

typedef struct {
	uint8_t map[LZ_W * LZ_H / 4];	/* 2 bits a tile */
	uint8_t seen[LZ_W * LZ_H / 8];	/* 1 bit a tile */
	LzMon mon[LZ_MON];
	LzItem item[LZ_ITEM];
	int8_t px, py;
	int8_t hp, maxhp;
	uint8_t depth;			/* 1 .. LZ_DEPTHS */
	uint8_t blade;			/* attack bonus */
	uint8_t tick;			/* turns since the last healing */
	LzState state;
	LzEvent ev;			/* what the last turn did, and with */
	uint8_t evkind;			/*   what (a beast's kind), */
	int16_t evval;			/*   and how much */
	uint16_t gold;
	uint16_t kills;
	uint32_t score;
	uint32_t turns;
	lz_rng rng;
	void *rngctx;
} Leizea;

/* A new run: depth 1, a fresh cave. */
void lz_init(Leizea *g, lz_rng rng, void *rngctx);

/* One turn: step by (dx, dy) (one of the four directions; into a beast it
 * is a blow).  Returns 1 if a turn was used (the beasts moved), 0 if you
 * walked into rock or the game is over. */
int lz_move(Leizea *g, int dx, int dy);

/* OK: go down when on the stairs, else rest a turn.  1 if a turn passed. */
int lz_act(Leizea *g);

int lz_tile(const Leizea *g, int x, int y);	/* LZ_ROCK outside the map */
int lz_seen(const Leizea *g, int x, int y);
/* Can you see (x, y) now: within LZ_SIGHT and no rock between? */
int lz_visible(const Leizea *g, int x, int y);
/* The beast / item at (x, y), or -1. */
int lz_mon_at(const Leizea *g, int x, int y);
int lz_item_at(const Leizea *g, int x, int y);

#endif /* LEIZEA_CORE_H */
