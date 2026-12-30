/* SPDX-License-Identifier: GPL-3.0-or-later
 * piece - the global registry of the game's logic: small pieces of code on
 * the card, loaded while the game runs.
 *
 * Whatever has a will of its own (a cat's temper, a tram line across the
 * street, a skill, a coat) is a piece, known by its number in the registry.
 * Pieces are pinned: a few to each place (the pins file), also the temper of
 * the cat that lives there, and some to Loti (skills and clothes in the state).  When something
 * happens, the pieces pinned here that listen for that event are read into
 * the one buffer, one after another, and called.  So the logic may grow as
 * the card allows, and memory holds one piece: 4 KB at most.  Logic that needs
 * more is several pieces, pinned side by side.
 *
 * A piece is one function without data, strings or calls of its own: all it
 * may touch comes in through PieceEnv.  Each pin has four bytes of its own
 * that the card keeps for it: what a cat thinks of Loti, when a machine was
 * last used.  The code runs from the buffer, which needs a program whose
 * text is in RAM: the data of a program installed in the flash is not
 * executable (R4a.2).
 */
#ifndef PIECE_H
#define PIECE_H

#include "citycore.h"

#define PIECE_MAGIC	0x33505A47UL	/* "GZP3": changes with PieceEnv */
#define PIECE_MOST	4176		/* bytes of code in one piece: 4 KB + 2% */
#define PIECE_OWN	4		/* bytes a pin remembers */

/* What happens; a pin's mask has bit e set to hear of event e. */
enum { PE_ENTER,	/* Loti comes to the place */
	PE_MEET,	/* a being is met, before any fight; arg 1: it ran after Loti */
	PE_TURN,	/* every turn of a fight */
	PE_AFTER,	/* the fight is over: arg is CCR_ */
	PE_USE,		/* a skill is chosen and paid for (cost) */
	PE_THING,	/* in front of a thing: returns 1 if it gives way */
	PE_FLY };	/* Loti is up on the roofs: PW_PASS keeps it quiet there */

/* A trader asks with PW_ASK and has the row's number in thing. */

/* What can stand in the way, for PE_THING; the thing's level is in arg. */
enum { PT_PADLOCK, PT_DOOR, PT_CABINET, PT_SAFE, PT_CAMERA, PT_FAR,
	PT_DESK,	/* inside the Main Building; PW_PASS: he does not work */
	PT_PUB };	/* at the counter of the Bat Pit */

/* What a piece asks of the scene. */
#define PW_PASS		0x01		/* no fight: the being lets Loti go */
#define PW_FALL		0x02		/* down to the level below */
#define PW_FIGHT	0x04		/* it wants a fight; on PE_ENTER the piece
					 * puts the being's number in being */
#define PW_GIFT		0x08		/* Loti gets a skill he does not have: the
					 * next level from arg on, or any (arg 0) */
#define PW_SCENE	0x10		/* go inside: arg is the scene, CCS_ */
#define PW_RIDE		0x40		/* off to the next place: arg is the way */
#define PW_MORE		0x80		/* there is more to hear: the scene shows say and
					 * comes back at once with PE_THING */
#define PW_ASK		0x20		/* say is a question for Left or Right: the event
					 * comes once more, with 1 or 2 in arg; with a
					 * '^' in the text Up answers too, with 3 */

typedef struct {
	uint8_t event, thing, arg;
	uint8_t being;			/* the being's CCB_ flags */
	uint8_t what;			/* PW_, or-ed together */
	uint8_t trades;			/* rows in trade; 0: nobody swaps here */
	uint16_t say;			/* a line of the says file, 0: none */
	CcState *s;
	CcTurn *t;			/* in a fight */
	uint8_t *own;			/* PIECE_OWN bytes of this pin */
	int (*roll)(CcState *s, int sides);
	const CcTrade *trade;		/* the rows of the one who lives here */
} PieceEnv;

/* The registry: heads of 32 bytes, then the code.  Head 0 is the file's own,
 * PIECE_MAGIC and the number of pieces; piece n has head n. */
typedef struct {
	uint32_t sum;			/* of the rest of the head and the code */
	uint32_t off;			/* where the code is in the file */
	uint16_t size;			/* its bytes; 0: no such piece */
	uint8_t events;			/* the mask of what it listens for */
	uint8_t level;
	uint8_t cost;			/* magic for PE_USE */
	char name[19];
} PieceHead;

/* The one buffer.  A scene sets code (4-byte aligned) and room, n to 0. */
typedef struct {
	PieceHead h;
	uint8_t *code;
	uint16_t room;			/* a longer piece is refused */
	uint16_t n;			/* the piece in it, 0: none */
} Piece;

/* Only the head, for a list of skills: 1 if there is such a piece.  The
 * code in the buffer is given up. */
int piece_head(int fd, int n, Piece *g);
/* Have piece n in the buffer: 1 if it is whole and fits.  One that is there
 * already is not read again. */
int piece_load(int fd, int n, Piece *g);
/* Call the code in the buffer. */
int piece_run(const Piece *g, PieceEnv *e);

/*---- pins ----------------------------------------------------------------*/
#define PINS		4		/* pieces a place can have */
#define PIN_PIECE(p)	((p).piece | ((p).events & 0x80) << 1)	/* there are more than 255 */
typedef struct { uint8_t piece, events; } Pin;	/* events: a copy of the
					 * mask, so silence costs one read */

/* The three files a scene keeps open for its pieces. */
typedef struct {
	int reg, pins, own;		/* registry, pins, what pins remember */
} PieceFiles;

/* Something happens at a place: run its pinned pieces that listen.  Their
 * own bytes are read before and, when changed, written after.  Returns how
 * many ran. */
int piece_place(const PieceFiles *f, Piece *g, PieceEnv *e, unsigned place);
/* The cats' tempers, by their numbers in pieces.txt. */
enum { PIECE_SLEEPY = 65, PIECE_PROUD, PIECE_PLAYFUL, PIECE_HUNTER };
/* 1: the cat of this place wants no fight, so it does not run after Loti
 * either: it sleeps, or plays, or Loti has beaten it once. */
int piece_calm(const PieceFiles *f, unsigned place);
/* The same for what Loti wears: skills and clothes. */
int piece_loti(const PieceFiles *f, Piece *g, PieceEnv *e);
/* Loti uses skill n: its cost is paid and it runs with PE_USE.  Returns what
 * it did, -1 when it is no such skill, -2 when there is too little magic. */
int piece_use(const PieceFiles *f, Piece *g, PieceEnv *e, int n);

#endif
