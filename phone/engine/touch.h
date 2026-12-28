/* SPDX-License-Identifier: GPL-3.0-or-later
 * touch - a finger on the picture becomes the presses of the Flipper's buttons
 * that do the same.  The game sees only buttons: Loti takes the same steps, and
 * no rule knows about the screen.
 *
 * Each picture says what a touch means there (LOTI_TOUCH in the game's sources,
 * nothing on the Flipper).  Positions are pixels of the 128 x 64 picture.
 */
#ifndef TOUCH_H
#define TOUCH_H

#include <stdint.h>

/* What a touch means on the picture that is there now. */
enum {
	TOUCH_NOTHING,
	TOUCH_OK,		/* anywhere: OK */
	TOUCH_ANSWER,		/* a question's "< one" or "> other": Left or Right */
	TOUCH_TITLE,		/* the lower part: its left or right half, chosen */
	TOUCH_STREET,		/* walk there */
	TOUCH_BEFORE		/* for ph_touch: as before the last change */
};
void ph_touch(int means);
void ph_touch_answer(const char *text);		/* TOUCH_ANSWER for this question */

/* The street: where to look at every step (nothing is copied). */
struct touch_street {
	const void *place, *view;	/* CcPlace, View */
	const int *hx, *hy;		/* Loti, in half tiles */
	const int *drives, *vx, *vy;	/* what drives there, if anything */
	int (*hits)(int vx, int vy, int hx, int hy);
};
void ph_touch_street(const struct touch_street *s);

/* For phone.c: a finger at x, y, and the next button for it, 0 when there is none
 * now.  touch_due: in how many ms to ask for it, -1 never. */
void touch_at(int x, int y, long ms);
int touch_key(long ms);
int touch_due(long ms);
void touch_drop(void);		/* a real button: that comes first */
#endif
