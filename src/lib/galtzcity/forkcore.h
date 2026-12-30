/* SPDX-License-Identifier: GPL-3.0-or-later
 * forkcore - a shift on the forklift of Grasshoper: euro-pallets stand along a
 * wall in eight bays, alone or two high, and all of them have to stand on the
 * marked one.  Loti drives in the aisle before them, lifts the forks and takes
 * the top one of a pile, or puts one on a pile.  The shift ends when all are
 * there, when he lets go of one too high, or when he drives into a customer.
 */
#ifndef FORKCORE_H
#define FORKCORE_H

#include <stdint.h>

#define FORK_BAYS	8
#define FORK_LOOSE	5		/* pallets to move; the marked one lies still */
#define FORK_TOP	FORK_LOOSE	/* the highest level of the forks; the floor is 0 */
#define FORK_MS		100		/* a tick */
#define FORK_WARN	15		/* ticks from the sign that somebody comes */
#define FORK_PAY	25		/* gold coins, for all of them */

enum { FORK_ON, FORK_DONE, FORK_FALL, FORK_BUMP };
enum { FC_AWAY, FC_COMES, FC_HERE };	/* a customer */
typedef struct {
	uint32_t seed;
	uint8_t pile[FORK_BAYS];	/* how many stand there */
	uint8_t mark;			/* the bay of the marked one */
	uint8_t x, level, load;		/* the bay he is before, the forks, a pallet on them */
	uint8_t who, bay, ticks;	/* FC_, before which bay, ticks to the next */
	uint8_t end;			/* FORK_ */
} Fork;

void fork_new(Fork *f, uint32_t seed);
void fork_drive(Fork *f, int by);	/* -1, 1 */
void fork_lift(Fork *f, int by);
int fork_take(Fork *f);			/* or put; 0: nothing happened */
int fork_tick(Fork *f);			/* returns f->end */

#endif
