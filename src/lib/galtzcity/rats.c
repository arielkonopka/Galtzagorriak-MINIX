/* SPDX-License-Identifier: GPL-3.0-or-later
 * rats - names, friends, memories and talk of the rats (rats.h).
 */
#include <sys/types.h>
#include <string.h>
#include <unistd.h>
#include "rats.h"

#define QUARTER		600		/* metres: one rat's streets */

static int at(int fd, long off, void *to, unsigned n)
{
	return lseek(fd, (off_t) off, SEEK_SET) == (off_t) off &&
	       read(fd, (char *) to, n) == (int) n;
}

int rat_file(int fd, RatFile *f)
{
	return at(fd, 0L, f, sizeof *f) && memcmp(f->magic, "GZR1", 4) == 0 &&
	       f->rats > 0;
}

int rat_facts(int fd, const RatFile *f, int rat, RatFacts *r)
{
	int i;

	if (rat < 0 || rat >= f->rats ||
	    !at(fd, (long) sizeof *f + (long) rat * (long) sizeof *r, r, sizeof *r))
		return 0;
	r->name[RAT_NAME - 1] = 0;
	if (r->count > RAT_LINES) r->count = RAT_LINES;
	for (i = 0; i < RAT_FRIENDS; i++)
		if (r->friends[i] >= f->rats) r->friends[i] = RAT_NOBODY;
	return 1;
}

void rat_recall(int mem, int rat, RatMemory *m)
{
	if (!at(mem, (long) rat * (long) sizeof *m, m, sizeof *m) ||
	    m->magic != RAT_MAGIC) memset(m, 0, sizeof *m);
}

int rat_here(CcState *s, int fd, const RatFile *f, const CcPlace *p)
{
	RatFacts r;
	unsigned q = p->x / QUARTER + p->y / QUARTER * 7u;
	int rat = (int) (q * 5u % f->rats), g;

	if (cc_roll(s, 5) == 1 && rat_facts(fd, f, rat, &r)) {
		g = r.friends[cc_roll(s, RAT_FRIENDS) - 1];
		if (g != RAT_NOBODY) rat = g;
	}
	return rat;
}

int rat_meet(CcState *s, int mem, int rat, const RatFacts *r, RatMemory *m)
{
	RatMemory other;
	int i;

	rat_recall(mem, rat, m);
	if (m->met < 255) m->met++;
	m->last = s->steps;
	m->place = s->place;
	for (i = 0; i < RAT_FRIENDS; i++) {
		if (r->friends[i] == RAT_NOBODY || (m->known >> i & 1)) continue;
		rat_recall(mem, r->friends[i], &other);
		if (other.met == 0) continue;
		m->known |= (uint8_t) (1 << i);
		return r->friends[i];
	}
	return RAT_NOBODY;
}

int rat_says(CcState *s, int fd, const RatFile *f, const RatFacts *r,
	RatMemory *m, RatLine *l)
{
	long lines = (long) sizeof *f + (long) f->rats * (long) sizeof *r;
	int i;

	for (i = 0; i < r->count; i++) {
		if (m->told >> i & 1) continue;
		if (r->first + i >= f->lines ||
		    !at(fd, lines + (long) (r->first + i) * (long) sizeof *l, l, sizeof *l))
			return 0;
		if (m->met < l->met || (l->sent && !m->known) ||
		    (s->quest & l->quest) != l->quest || (s->quest & l->not_quest)) continue;
		l->text[sizeof l->text - 1] = 0;
		if (!l->again) m->told |= (uint32_t) 1 << i;
		if (l->gift) cc_give(s, l->gift);
		return 1;
	}
	return 0;
}

int rat_part(int mem, int rat, const RatMemory *m)
{
	RatMemory w = *m;

	w.magic = RAT_MAGIC;
	return lseek(mem, (off_t) ((long) rat * (long) sizeof w), SEEK_SET) >= 0 &&
	       write(mem, (char *) &w, sizeof w) == (int) sizeof w;
}
