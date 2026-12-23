/* SPDX-License-Identifier: GPL-3.0-or-later
 * rats - every rat of the city has a name, a quarter it lives in, friends of
 * its own and a memory of Loti.  (Cockroaches are simpler: each one is Gulik.)
 *
 * On the card: the rats file (flipper/tools/mkrats.py, from rats.txt), read
 * only, and the memory file, one record a rat, written when a talk ends.  In
 * memory: the one rat Loti talks to and one line of what it says.
 */
#ifndef RATS_H
#define RATS_H

#include "citycore.h"

#define RAT_FRIENDS	3
#define RAT_LINES	32		/* told: a bit for each */
#define RAT_NOBODY	0xFF
#define RAT_NAME	10
#define RAT_TEXT	84		/* three lines of the small screen */

typedef struct {
	char magic[4];			/* "GZR1" */
	uint8_t rats, spare;
	uint16_t lines;
} RatFile;

typedef struct {
	char name[RAT_NAME];
	uint8_t friends[RAT_FRIENDS];
	uint8_t count;			/* its lines: */
	uint16_t first;			/* from this one on */
} RatFacts;

/* When a line may be said, and what comes of it. */
typedef struct {
	uint8_t met;			/* from this meeting on (1: the first) */
	uint8_t sent;			/* 1: only if a friend of it knows Loti */
	uint8_t quest, not_quest;	/* CCQ_ bits that must (not) be set */
	uint8_t gift;			/* handed over with it, 0: none */
	uint8_t again;			/* 1: may be said more than once */
	char text[RAT_TEXT + 2];	/* '|' parts the screen lines */
} RatLine;

typedef struct {
	uint32_t told;			/* bit i: its line i was said */
	uint32_t last;			/* Loti's steps when they last met */
	uint16_t place;			/* and where */
	uint8_t met;
	uint8_t known;			/* bit i: said that friend i spoke of Loti */
	uint8_t magic;			/* RAT_MAGIC: this record was written */
	uint8_t spare[3];
} RatMemory;
#define RAT_MAGIC	0xA7

int rat_file(int fd, RatFile *f);
int rat_facts(int fd, const RatFile *f, int rat, RatFacts *r);
void rat_recall(int mem, int rat, RatMemory *m);	/* never met: zeros */

/* Which rat is met at p: mostly the one of the quarter, now and then one of
 * its friends on a visit. */
int rat_here(CcState *s, int fd, const RatFile *f, const CcPlace *p);

/* Meet: count it, then find what it says.  Returns the friend (its number)
 * who told this rat about Loti since the last time, or RAT_NOBODY. */
int rat_meet(CcState *s, int mem, int rat, const RatFacts *r, RatMemory *m);
/* The next line: 1 and l is filled and marked as told; 0: nothing more. */
int rat_says(CcState *s, int fd, const RatFile *f, const RatFacts *r,
	RatMemory *m, RatLine *l);
int rat_part(int mem, int rat, const RatMemory *m);	/* write its memory */

#endif
