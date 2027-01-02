/* SPDX-License-Identifier: GPL-3.0-or-later
 * quizcore - the television quiz in the National Stadium: a board of three
 * languages with five fields each, and four who play.  Who was right last takes
 * the next field.  Loti may answer first; when he is wrong or leaves it, the
 * others try, and each of them knows one of the languages well.
 */
#ifndef QUIZCORE_H
#define QUIZCORE_H

#include "citycore.h"

#define QUIZ_TONGUES	3		/* Japanese, Basque, Korean: the order in says.txt */
#define QUIZ_ROWS	5		/* 10 to 50 points */
#define QUIZ_FIELDS	(QUIZ_TONGUES * QUIZ_ROWS)
#define QUIZ_EACH	3		/* questions for a field; each play takes one of them */
#define QUIZ_LONG	10		/* so many fields, then it ends */
#define QUIZ_POINTS(f)	(10 * ((f) % QUIZ_ROWS + 1))

enum { QUIZ_SCHLEYER, QUIZ_ZAMENHOF, QUIZ_GODE, QUIZ_LOTI, QUIZ_PLAYERS };
enum { QUIZ_LEFT, QUIZ_WRONG, QUIZ_RIGHT };	/* what Loti did */
typedef struct {
	int16_t score[QUIZ_PLAYERS];
	uint16_t gone;			/* fields, a bit each */
	uint8_t done, turn;		/* how many fields; who takes the next one */
} Quiz;

void quiz_new(Quiz *q);
int quiz_takes(const Quiz *q, CcState *s);	/* a field for him whose turn it is, not for Loti */
int quiz_asked(Quiz *q, CcState *s, int field);	/* takes it: the question, from 0, or -1: it is gone */
int quiz_answer(Quiz *q, CcState *s, int field, int did);	/* who was right, or -1 */
int quiz_end(const Quiz *q);			/* CCDU_; a draw at the top is Loti's */

#endif
