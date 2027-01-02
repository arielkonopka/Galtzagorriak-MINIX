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
	TOUCH_LIST,		/* choose a row */
	TOUCH_CARDS,		/* the piles of a card game: go there, and OK */
	TOUCH_BOTH,		/* nothing, but two arrows at once are wanted: the app shows them */
	TOUCH_BEFORE		/* for ph_touch: as before the last change */
};
void ph_touch(int means);
void ph_touch_fresh(void);			/* the same meaning, but a new picture */
void ph_touch_answer(const char *text);		/* TOUCH_ANSWER for this question */

/* The street: where to look at every step (nothing is copied). */
struct touch_street {
	const void *place, *view;	/* CcPlace, View */
	const int *hx, *hy;		/* Loti, in half tiles */
	const int *drives, *vx, *vy;	/* what drives there, if anything */
	int (*hits)(int vx, int vy, int hx, int hy);
};
void ph_touch_street(const struct touch_street *s);
void ph_touch_quick(int on);	/* he takes the steps of the finger's way twice as fast */
int ph_touch_walks(void);	/* he is on a finger's way: each button is one step of it */

/* A list, its rows from y down; the game says it again each time it draws.  The
 * row under the finger is lit and the finger may slide to another one.  at_once:
 * lifted, it chooses that row; else a row has to be touched again for that.
 * Dragging scrolls a list that is longer than what it shows. */
struct touch_list {
	int y, step, shown, right;	/* right: a finger beyond it is not for the list */
	const int *sel;			/* the row that is lit, of all */
	int top, all, at_once;
	const char *hint;		/* the line below it, "OK look   < leave one   Back" */
};
void ph_touch_list(const struct touch_list *l);
/* Right after it: of these rows those less than 0 are heads, which the game steps over. */
void ph_touch_heads(const short *row);

/* Two rows of eight piles, the columns (0 to 7) under the cells and homes (8 to 15);
 * sel: the one he is at.  Up from a long column looks at its cards first. */
void ph_touch_cards(const int *sel);

/* What a finger did: the upper bits of the second byte from the app. */
enum { FINGER_DOWN = 0x00, FINGER_MOVED = 0x40, FINGER_UP = 0x80, FINGER_GONE = 0xC0 };

/* For phone.c: a finger at x, y, and the next button for it, 0 when there is none
 * now.  touch_due: in how many ms to ask for it, -1 never.  What a finger that stays
 * where it is means comes when it lifts; only a list follows it from the start. */
void touch_at(int what, int x, int y, long ms);
int touch_key(long ms);
int touch_due(long ms);
void touch_drop(void);		/* a real button: that comes first */
int touch_both(void);		/* TOUCH_BOTH: no stick now, but arrows */

/* The stick: a finger comes down anywhere, that is the middle, and it leans to where the
 * finger goes from there: dx, dy, each from -STICK_FULL to STICK_FULL, 0 when it lifts.
 * here: this finger came down on the picture.
 *	In a street Loti takes a step every STEP_MS, on a slant one this way and one that way.
 *	In a list it goes up or down a row, and on while it leans; in a question, a message or
 *	to the side of a list it presses an arrow once, and only when it leans far and clearly
 *	one way: a thumb that goes round in an arc chooses nothing.
 *	Elsewhere (TOUCH_NOTHING) it is an arrow that is held.
 * When another picture comes, or a button or another finger does something, it does nothing
 * until it was in the middle again, so that who walks into somebody does not choose what to
 * say to him; but from street to street he walks on. */
#define STICK_FULL	31
void touch_stick(int dx, int dy, int here, long ms);
int touch_held(void);		/* the arrow that is down for the stick, or 0 */
int touch_pushed(void);			/* the arrow of a push that ended before the game asked, once */
int touch_hold(void);	/* the one that should be: phone.c lets go of the other first */
void touch_real(int down);	/* real buttons are down */
int touch_leans(void);		/* it is not in the middle */
void touch_wait(void);		/* a new program, and it leans since the one before */
#endif
