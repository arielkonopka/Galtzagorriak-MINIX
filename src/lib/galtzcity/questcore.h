/* SPDX-License-Identifier: GPL-3.0-or-later
 * questcore - what Loti has to do: the quests of quests.txt.
 *
 * The tests are in lotiquests only.  The walk has questsig.c: a number made of all that
 * the tests look at.  When it changes, or CcState.ask is set, the walk lets lotiquests
 * look; so a new quest is told of at once, and the way to a goal is worked out again only
 * when the goal is another one.
 */
#ifndef QUESTCORE_H
#define QUESTCORE_H

#include "citycore.h"
#include "quests.h"

#define QUEST_AT(n)	(1000 + (n))	/* a goal that is a place */
typedef struct {
	const CcState *s;
	const CcWorld *w;
	int world, graph;
	uint8_t met[CC_MET];		/* bits: whom he has met */
	uint8_t index[CC_PEOPLE_AT];	/* the number of the person who is who (CC_, CCM_) */
} Quests;

/* rats: what the rats remember, with the bits of the people; -1: he has met nobody. */
int quest_open(Quests *q, const CcState *s, int world, const CcWorld *w, int graph, int rats, int people);
int quest_known(const Quests *q, int n);	/* n: 1 to QUESTS */
int quest_done(const Quests *q, int n);
/* What comes next: the line of the hint, and its goal (a poi, QUEST_AT, or 0). */
int quest_step(const Quests *q, int n, int *goal);
/* The place of the goal, or of the one next to it that a way leads to; CC_NONE. */
unsigned quest_place(const Quests *q, int goal);
/* The same for a person (CcState.follow, from CC_TOWARDS on). */
unsigned quest_person(const Quests *q, int person);
/* The place itself, however he gets there.  in: are they there now?  Some are out at times. */
unsigned quest_home(const Quests *q, int person, int *in);

/* questsig.c */
unsigned quest_sig(const CcState *s);
int quest_watched(unsigned place);	/* does a test ask if he has been there? */

#endif
