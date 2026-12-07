/* SPDX-License-Identifier: GPL-3.0-or-later
 * meatzaricore - the rules of Meatzari ("the miner"), a digging and falling-
 * rocks game (Galtzagorriak MINIX).  Pure logic: no I/O, no malloc, no
 * globals.
 *
 * An original game.  You are a miner in an underground map of 32 x 20
 * tiles.  Dig through earth, take every gem, then walk into the exit.  Rocks
 * hang in the earth: dig out what holds one and it falls, and a rock that is
 * falling when it lands on you ends the run.  A rock rolls off another rock,
 * and you can push one sideways.  Keys open doors (a vault with extra
 * gems), teleporters come in pairs, and moles walk the tunnels and kill on
 * touch; a falling rock on a mole turns it into a gem.
 *
 * The levels are made from a seed: the same seed gives the same level, and
 * a level is only accepted when every gem, key and the exit can be reached
 * by digging (meatzari_check does that walk; the host tests run it over
 * hundreds of seeds).  The seed is given to mz_init, so the tests are
 * deterministic.
 *
 * RAM: sizeof(Meatz) (about 700 B).  No flash writes.
 */
#ifndef MEATZARI_CORE_H
#define MEATZARI_CORE_H

#include <stdint.h>

#define MZ_W 32
#define MZ_H 20
#define MZ_MOLES 4

/* The tiles. */
#define MZ_EMPTY 0
#define MZ_EARTH 1		/* dig it away by walking in */
#define MZ_WALL 2
#define MZ_ROCK 3		/* rests; falls when nothing is under it */
#define MZ_FALL 4		/* a rock that fell in the last tick */
#define MZ_GEM 5
#define MZ_KEY 6
#define MZ_DOOR 7		/* opens with a key (the key is used up) */
#define MZ_EXIT 8		/* open when no gem is left */
#define MZ_TELE 9		/* one of a pair */

#define MZ_UP 1
#define MZ_DOWN 2
#define MZ_LEFT 3
#define MZ_RIGHT 4

typedef enum {
	MZ_PLAY = 0,
	MZ_DEAD,		/* a rock or a mole got you */
	MZ_WON			/* through the exit: next level */
} MzState;

typedef struct {
	uint8_t x, y, dir, alive;
} MzMole;

typedef struct {
	uint32_t base;		/* the game's seed */
	uint32_t seed;		/* the seed of this level */
	uint32_t rs;		/* generator state */
	uint8_t tile[MZ_H][MZ_W];
	MzMole mole[MZ_MOLES];
	uint8_t tele[2][2];	/* x, y of the two teleporters (x 0: none) */
	uint8_t px, py;
	uint8_t keys;
	uint8_t state;
	uint8_t level;		/* 1 and up */
	uint8_t gems;		/* gems left on the map */
	uint16_t score;
	uint16_t moves;
	uint8_t last;		/* what the last move did: MZ_E_* */
} Meatz;

/* What the last move did, for the picture's caption. */
#define MZ_E_NONE 0
#define MZ_E_DUG 1
#define MZ_E_GEM 2
#define MZ_E_KEY 3
#define MZ_E_DOOR 4		/* opened with a key */
#define MZ_E_LOCKED 5		/* a door and no key */
#define MZ_E_PUSH 6
#define MZ_E_TELE 7
#define MZ_E_GEMS 8		/* the exit, but gems are left */
#define MZ_E_CRUSH 9		/* killed by a rock */
#define MZ_E_MOLE 10		/* killed by a mole */
#define MZ_E_MOLEKILL 11	/* a rock killed a mole (it is a gem now) */

/* A new game at level 1 (score 0). */
void mz_init(Meatz *g, uint32_t seed);
/* Build level n (1 and up); the score stays. */
void mz_level(Meatz *g, int n);
/* The next level after MZ_WON. */
void mz_next(Meatz *g);
/* The same level again (a restart): the score and the level stay. */
void mz_restart(Meatz *g);

/* One turn: the miner moves (dir MZ_UP.. or 0 to wait), then rocks fall and
 * moles move.  Does nothing unless MZ_PLAY. */
void mz_turn(Meatz *g, int dir);

/* The seed of the current level, to restart it (set by mz_level). */
uint32_t mz_seed(const Meatz *g);

/* For the tests: can the miner reach every gem, key and the exit by digging
 * (rocks and doors counted as passable, teleporters as jumps)? */
int mz_check(const Meatz *g);

#endif
