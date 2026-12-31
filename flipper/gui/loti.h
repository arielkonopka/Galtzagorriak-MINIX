/* SPDX-License-Identifier: GPL-3.0-or-later
 * loti - what the scenes of Galtzagorriak share (src/lib/galtzcity).
 *
 * The game is many small programs, one in memory at a time: a scene plays,
 * writes the state to the card and becomes the next one (exec).  They talk
 * through files only.  /usr/bin/loti, which the launcher starts, is the title
 * screen (lotititle.c); the walk is /usr/bin/lotiwalk (lotiui.c).
 */
#ifndef LOTI_H
#define LOTI_H

#include "gui.h"
#include "citycore.h"
#include "piece.h"
#include "namecore.h"

/* The files a scene wants open. */
#define LF_BEINGS	0x01
#define LF_ART		0x02		/* tiles and sprites */
#define LF_PIECES	0x04		/* registry, pins, what pins remember */
#define LF_GRAPH	0x08
#define LF_RATS		0x10		/* and what rats remember */

typedef struct {
	CcWorld w;
	CcState s;
	CcPlace p;			/* loti_place */
	struct gui_in in;
	int world, says, beings, tiles, sprites, graph, rats, ratmem;
	PieceFiles f;
} Loti;
extern Loti L;
extern const char *const loti_things[CCI_KINDS];	/* the names of CCI_ */
extern const char *const loti_levels[CC_TOP + 1];	/* I to V */
extern const char *const loti_crafts[];	/* the skills that grow, CCP_ */
extern const char *const loti_spells[SP_ALL];	/* the names of SP_ */

#define loti_home(name)	"/home/flipper/.loti/" name
#define loti_data(name)	"/usr/share/loti/" name

/* The screen, the buttons, the files and the state.  Returns 1 for a saved
 * game, 0 for a new one; does not return when a file is missing. */
int loti_start(int files);
/* A new game.  The old one's files stay beside the new ones as *.old, in place
 * of what was put away there before. */
void loti_new(void);
/* What the player is called.  A text from the files or from here may say LOTI_HE and so on
 * (namecore.h): loti_say, loti_lines and the popups put the words in, loti_tell for others. */
const char *loti_name(void);
void loti_tell(char *to, const char *from, int size);
#define LOTI_HE		"\002"
#define LOTI_HIM	"\003"
#define LOTI_HIS	"\004"
#define LOTI_CAP_HE	"\005"
#define LOTI_CAP_HIS	"\006"
void loti_paint(const char *name);	/* a raw PBM of 128 x 64 */
void loti_place(void);			/* read the place Loti is in */
void loti_scene(int scene);		/* save and become that scene */
void loti_quit(void);			/* save and end */
int loti_key(int clicks, int rep);	/* the next key, never 0 */
/* The same, but 0 after ms or when an alert came or went. */
int loti_rest(int clicks, int rep, int ms);
int loti_wait(int ms);		/* a key as it goes down, or 0 after ms (at least 1) */
void loti_settle(void);		/* drop the keys of the picture before (loti_key does it) */

/* What a finger on this picture means: only the phone has a glass to touch
 * (phone/engine/touch.h). */
#ifndef LOTI_ALONE
#define LOTI_ALONE		0	/* the phone's app is gone, and nobody sees a message */
#endif
#ifndef LOTI_TOUCH
#define LOTI_TOUCH(how)
#define LOTI_TOUCH_FRESH()
#define LOTI_TOUCH_ANSWER(text)
#define LOTI_TOUCH_ANSWERED(k)
#define LOTI_TOUCH_LIST(...)
#define LOTI_TOUCH_HEADS(row)		/* after it: rows less than 0 are heads and cannot be chosen */
#define LOTI_TOUCH_CARDS(sel)
#define LOTI_TOUCH_WALKS()	0	/* a finger's way, planned step by step */
#define LOTI_TOUCH_QUICK(on)	((void) 0)	/* and at twice the pace */
#endif

#define LOTI_TEXT	96
void loti_say(int n, char *to);		/* line n of the says file, LOTI_TEXT */
/* Up to three lines, parted by '|', from y down; a title may stand above. */
void loti_lines(int y, const char *text);
void loti_popup(const char *title, const char *text);	/* until OK or Back */
int loti_turn(const char *title, const char *text);	/* the same; its key, Up and Down too */
int loti_ask(const char *text);		/* Left 1, Right 2, Back 0; Up 3 with a ^ in it */
int loti_asks(const char *title, const char *text);
/* The cards behind the wheels of the safe (lotifree.c, linked with lotigong): 1 when he
 * has won the deal; and whether that game has been begun and waits. */
int loti_cards(int deal);
int loti_dealt(int deal);
void loti_status(void);			/* the bottom line: life, magic, money, bottles */
/* What a drink did (CCD_): say has a line for each up to CCD_ASLEEP. */
void loti_drunk(const char *what, int how, const unsigned short *say);
/* Loti turns to somebody (a poi, CCM_): from now on they are on the People page.
 * The name, or 0 for a thing.  Asked again for the same one it reads nothing. */
const char *loti_met(int who);
#define LOTI_WHOSE	25
int loti_who(int who, char *to);	/* only the name, LOTI_WHOSE bytes; 0: a thing */
int loti_fresh(int lo, int hi);		/* a piece he does not have yet, or 0 */
void loti_paid(void);			/* Good Bargain looks at a price before something is won */
void loti_given(int n);			/* tell of a gift */
int loti_bits(int n, unsigned char *b);	/* a tile: 16 rows of 2 bytes */
void loti_tile(int n, int x, int y);
int loti_picture(int n, unsigned char *b);	/* 64 bytes: ink, then cover */
void loti_figure(const unsigned char *b, int x, int y);	/* one of those */
void loti_sprite(int n, int x, int y, int k, int flip);	/* k times larger */
void loti_being(int being, int x, int y, int k, int flip);	/* its sprite, or both */

#define SPRITE_BEINGS	2		/* Loti, Loti steps, then the beings */
#define SPRITE_FRONT	28		/* the train, from before */
#define SPRITE_WAMPIUR	29		/* and one in a space suit after it */
#define SPRITE_KNIGHT	31		/* and a mannequin after him */
#define SPRITE_MIREK	33
#define SPRITE_VALUTOR	34
#define SPRITE_LOCAL	35
#define SPRITE_GONG	36
#define SPRITE_JAGNA	37
#define SPRITE_DEVIL	38
#define SPRITE_FORK	39		/* the front half of the path seeker's bicycle */
#define SPRITE_BOTTLE	40		/* amarena, in the street; then CCB_FLASK and CCB_SOY */
#endif
