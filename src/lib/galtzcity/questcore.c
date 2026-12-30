/* SPDX-License-Identifier: GPL-3.0-or-later
 * questcore - what Loti has to do (questcore.h).
 */
#include <sys/types.h>
#include <string.h>
#include <unistd.h>
#include "questcore.h"

/* The words of quests.txt. */
#define met(who)	has_met(q, who)
#define seen(place)	((cc_marks(q->graph, place) & CCG_SEEN) != 0)
#define worn(gift)	in_use(s, gift)

static int has_met(const Quests *q, int who)
{
	int n = q->index[who];

	return n != CC_NOBODY && q->met[n / 8] >> n % 8 & 1;
}

static int in_use(const CcState *s, int gift)
{
	int i;

	for (i = 0; i < CC_WORN; i++) if (s->worn[i] == gift) return 1;
	return 0;
}

#define QUEST_RULES
#undef QUESTS
#undef QUEST_LINE
#undef QUEST_LINES
#undef QUEST_GOES
#include "quests.h"

int quest_open(Quests *q, const CcState *s, int world, const CcWorld *w, int graph, int rats, int people)
{
	q->s = s; q->w = w; q->world = world; q->graph = graph;
	memset(q->met, 0, sizeof q->met);
	memset(q->index, CC_NOBODY, sizeof q->index);
	if (rats >= 0 && lseek(rats, (off_t) CC_MET_AT, SEEK_SET) >= 0) (void) !read(rats, (char *) q->met, sizeof q->met);
	return people >= 0 && lseek(people, (off_t) 0, SEEK_SET) >= 0 &&
	       read(people, (char *) q->index, sizeof q->index) == (int) sizeof q->index;
}

/* What he has been told of stays on the list, also when he has thrown the thing away. */
int quest_known(const Quests *q, int n) { return q->s->news[(n - 1) / 8] >> (n - 1) % 8 & 1 || known(q, q->s, n); }
int quest_done(const Quests *q, int n) { return quest_known(q, n) && done(q, q->s, n); }
int quest_step(const Quests *q, int n, int *goal) { *goal = 0; return step(q, q->s, n, goal); }

/* Who lives where: the first place of the file with this one, or with this person, who may
 * be out: then where they come back to. */
static unsigned lives(const Quests *q, int poi, int person, int *in)
{
	unsigned back = CC_NONE;
	CcPlace p[32];
	unsigned at, i, n;

	if (lseek(q->world, (off_t) sizeof *q->w, SEEK_SET) < 0) return CC_NONE;
	for (at = 0; at < q->w->places; at += n) {
		n = q->w->places - at < 32 ? q->w->places - at : 32;
		if (read(q->world, (char *) p, n * sizeof p[0]) != (int) (n * sizeof p[0])) break;
		for (i = 0; i < n; i++) {
			int who = p[i].poi;

			if (!who) continue;
			if (person >= 0) {
				if (back == CC_NONE && q->index[who] == person) back = at + i;
				who = cc_poi(q->s, &p[i]);
			}
			if (person < 0 ? who == poi : who > 0 && q->index[who] == person) { *in = 1; return at + i; }
		}
	}
	*in = 0;
	return back;
}

/* Two places have no way in the map: under Zlote Tarasy he takes the stairs of
 * lotimall, and to Wilanow goes only the tram that Irek tells of. */
static unsigned nearest(const Quests *q, unsigned place)
{
	int there = place >= CC_WILANOW, here = q->s->place >= CC_WILANOW;

	if (place == CC_NONE) return CC_NONE;
	if (here != there) return here ? CC_WILANOW : q->s->tour & CCU_SECRET ? CC_DEPOT : CC_NONE;
	return place == q->w->vault ? CC_TARASY : place;
}

unsigned quest_place(const Quests *q, int goal)
{
	int in;

	return goal <= 0 ? CC_NONE : nearest(q, goal >= QUEST_AT(0) ? (unsigned) (goal - QUEST_AT(0)) : lives(q, goal, -1, &in));
}

unsigned quest_home(const Quests *q, int person, int *in) { return lives(q, 0, person, in); }

unsigned quest_person(const Quests *q, int person)
{
	int in;

	return nearest(q, quest_home(q, person, &in));
}
