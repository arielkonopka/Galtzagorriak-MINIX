/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <string.h>
#include "quizcore.h"

/* What each of the three knows well. */
static const uint8_t knows[QUIZ_TONGUES] = { QUIZ_ZAMENHOF, QUIZ_GODE, QUIZ_SCHLEYER };

void quiz_new(Quiz *q)
{
	memset(q, 0, sizeof *q);
	q->turn = QUIZ_LOTI;
}

int quiz_takes(const Quiz *q, CcState *s)
{
	int f, best = -1, much = -1, n;

	for (f = 0; f < QUIZ_FIELDS; f++) {	/* mostly his own language, and mostly the dear ones */
		if (q->gone >> f & 1) continue;
		n = QUIZ_POINTS(f) + 30 * (knows[f / QUIZ_ROWS] == q->turn) + cc_roll(s, 50);
		if (n > much) { much = n; best = f; }
	}
	return best;
}

int quiz_asked(Quiz *q, CcState *s, int field)
{
	if (q->gone >> field & 1) return -1;
	q->gone |= (uint16_t) (1 << field);
	q->done++;
	return field * QUIZ_EACH + cc_roll(s, QUIZ_EACH) - 1;
}

int quiz_answer(Quiz *q, CcState *s, int field, int did)
{
	int first = knows[field / QUIZ_ROWS], i, who, points = QUIZ_POINTS(field);

	if (did == QUIZ_RIGHT) {
		q->score[QUIZ_LOTI] += points;
		q->turn = QUIZ_LOTI;
		return QUIZ_LOTI;
	}
	if (did == QUIZ_WRONG) q->score[QUIZ_LOTI] -= points;
	for (i = 0; i < QUIZ_LOTI; i++) {
		who = (first + i) % QUIZ_LOTI;
		if (cc_roll(s, 5) > (i ? 2 : 4)) continue;
		q->score[who] += points;
		q->turn = (uint8_t) who;
		return who;
	}
	return -1;
}

int quiz_end(const Quiz *q)
{
	int i, best = QUIZ_LOTI, same = 0;

	for (i = 0; i < QUIZ_LOTI; i++) {
		if (q->score[i] > q->score[best]) { best = i; same = 0; }
		else if (q->score[i] == q->score[best]) same = 1;
	}
	return same || best == QUIZ_LOTI ? CCDU_BASQUE : CCDU_VOLAPUK + best;
}
