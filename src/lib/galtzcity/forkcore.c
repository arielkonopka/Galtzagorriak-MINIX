/* SPDX-License-Identifier: GPL-3.0-or-later
 * forkcore - the forklift (forkcore.h).
 */
#include <string.h>
#include "forkcore.h"

static unsigned roll(Fork *f, unsigned n)
{
	f->seed = f->seed * 1103515245UL + 12345;
	return (unsigned) (f->seed >> 16) % n;
}

void fork_new(Fork *f, uint32_t seed)
{
	int i, at;

	memset(f, 0, sizeof *f);
	f->seed = seed;
	f->mark = (uint8_t) roll(f, FORK_BAYS);
	f->pile[f->mark] = 1;
	for (i = 0; i < FORK_LOOSE; ) {
		at = (int) roll(f, FORK_BAYS);
		if (at == f->mark || f->pile[at] == 2) continue;
		f->pile[at]++;
		i++;
	}
	f->x = (uint8_t) roll(f, FORK_BAYS);
	f->ticks = 40;
}

void fork_drive(Fork *f, int by)
{
	int x = f->x + by;

	if (f->end || x < 0 || x >= FORK_BAYS) return;
	f->x = (uint8_t) x;
	if (f->who == FC_HERE && f->bay == x) f->end = FORK_BUMP;
}

void fork_lift(Fork *f, int by)
{
	int l = f->level + by;

	if (!f->end && l >= 0 && l <= FORK_TOP) f->level = (uint8_t) l;
}

int fork_take(Fork *f)
{
	uint8_t *p = &f->pile[f->x];

	if (f->end) return 0;
	if (f->load) {
		if (f->level < *p) return 0;		/* there is one already */
		f->load = 0;
		if (f->level > *p) { f->end = FORK_FALL; return 1; }
		++*p;
		if (f->pile[f->mark] == FORK_LOOSE + 1) f->end = FORK_DONE;
		return 1;
	}
	if (*p != f->level + 1 || (f->x == f->mark && *p == 1)) return 0;
	--*p;
	f->load = 1;
	return 1;
}

int fork_tick(Fork *f)
{
	if (f->end) return f->end;
	if (f->ticks) { f->ticks--; return 0; }
	if (f->who == FC_AWAY) {
		f->bay = (uint8_t) roll(f, FORK_BAYS);
		f->who = FC_COMES;
		f->ticks = FORK_WARN;
	} else if (f->who == FC_COMES) {
		if (f->bay == f->x) return 0;		/* they wait until he is gone */
		f->who = FC_HERE;
		f->ticks = (uint8_t) (15 + roll(f, 20));
	} else {
		f->who = FC_AWAY;
		f->ticks = (uint8_t) (20 + roll(f, 40));
	}
	return 0;
}
