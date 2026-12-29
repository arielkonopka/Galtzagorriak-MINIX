/* SPDX-License-Identifier: GPL-3.0-or-later
 * parlcore - the Animal Parliament in Ratuszowa, by the Zoo: a chamber of two
 * views (view.h), and who sits there.  Loti understands nobody until he has the
 * floor; then he understands every animal, the pigeons in the streets too.
 */
#ifndef PARLCORE_H
#define PARLCORE_H

#include "view.h"

enum { PARL_BACK, PARL_FRONT, PARL_VIEWS };	/* where the door is, and the Chair */

/* What a step did.  From PR_TUPTUS on: he walked into it, and it can be asked. */
enum { PR_ON, PR_WALL, PR_OUT, PR_FRONT, PR_BACK,
	PR_TUPTUS, PR_CHAIR, PR_CLERK, PR_BOAR, PR_CROW, PR_BEAVER, PR_HIPPO, PR_AGENDA,
	PR_BENCH, PR_ROSTRUM, PR_GALLERY };

void parl_view(const CcState *s, int room, View v);
void parl_enter(const View v, int room, int *hx, int *hy);	/* from the other view, or the street */
int parl_step(int room, View v, int *hx, int *hy, int dir);

/* Loti turns to who.  say: up to three lines of the says file, one after the
 * other.  1: the last one is a question, call again with its answer, 1 or 2. */
#define PARL_SAYS	3
int parl_talk(CcState *s, int who, int answer, uint16_t say[PARL_SAYS]);

#endif
