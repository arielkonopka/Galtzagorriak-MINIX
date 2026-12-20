/* SPDX-License-Identifier: GPL-3.0-or-later
 * biltegiacore - the rules of Biltegia ("the warehouse"), a crate-pushing
 * puzzle (Galtzagorriak MINIX).  Pure logic: no I/O, no malloc, no globals.
 *
 * An original game: you are a porter in a small warehouse of 16 x 6 tiles.
 * Push every crate onto a marked spot.  A crate is only pushed, never
 * pulled, and only one at a time, so a crate shoved into a corner is lost
 * (undo takes it back).
 *
 * The levels are generated, not stored: the level is built from the final
 * picture (every crate on its spot) by playing real pushes BACKWARDS from
 * random places, so every level can be solved by construction.  The host
 * tests also solve the small ones with a search (bg_check checks the
 * picture itself).  The seed is given to bg_init, so the tests are
 * deterministic.
 *
 * RAM: sizeof(Bilt) (about 370 B).  No flash writes.
 */
#ifndef BILTEGIA_CORE_H
#define BILTEGIA_CORE_H

#include <stdint.h>

#define BG_W 16
#define BG_H 6
#define BG_UNDO 255		/* moves that can be taken back */
#define BG_MAXCRATES 7

/* tile bits */
#define BG_WALL 1
#define BG_GOAL 2		/* a marked spot */
#define BG_CRATE 4

#define BG_UP 1
#define BG_DOWN 2
#define BG_LEFT 3
#define BG_RIGHT 4

#define BG_PLAY 0
#define BG_WON 1

/* What the last move did. */
#define BG_E_NONE 0
#define BG_E_STEP 1
#define BG_E_PUSH 2
#define BG_E_BLOCK 3		/* a wall or a crate that cannot move */
#define BG_E_UNDO 4
#define BG_E_HOME 5		/* a push put a crate on a spot */
#define BG_E_RESTART 6

typedef struct {
	uint32_t base;		/* the game's seed */
	uint32_t rs;		/* generator state */
	uint8_t t[BG_H][BG_W];
	uint8_t hist[BG_UNDO];	/* dir, +8 when a crate was pushed */
	uint8_t nh;		/* moves in hist */
	uint8_t px, py;
	uint8_t state;
	uint8_t level;		/* 1 and up */
	uint8_t crates;		/* on the map */
	uint8_t home;		/* crates on a spot */
	uint8_t last;		/* BG_E_* */
	uint16_t moves;		/* in this level, undone ones taken off */
	uint16_t pushes;
} Bilt;

/* A new game at level 1. */
void bg_init(Bilt *g, uint32_t seed);
/* Build level n (1 and up). */
void bg_level(Bilt *g, int n);
/* The next level after BG_WON. */
void bg_next(Bilt *g);
/* The same level again from the start. */
void bg_restart(Bilt *g);
/* One step (or push) in a direction BG_UP... */
void bg_move(Bilt *g, int dir);
/* Take the last move back; with nothing to take back, restart the level. */
void bg_undo(Bilt *g);
/* The picture is sound: crates == spots, nothing on a wall, the floor is
 * one piece, the player stands on the floor.  Returns 1 if so. */
int bg_check(const Bilt *g);

#endif
