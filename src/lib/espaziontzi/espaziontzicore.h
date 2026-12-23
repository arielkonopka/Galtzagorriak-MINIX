/* SPDX-License-Identifier: GPL-3.0-or-later
 * espaziontzicore - Espaziontzia ("the spaceship"): the drive of your ship is dead
 * and will blow up in a week; find the parts and repair it
 * (Galtzagorriak MINIX).  Pure code: no I/O, no malloc, no globals.
 *
 * The ship is 3 x 3 rooms of 6 x 6 tiles.  Its layout comes entirely from
 * a seed (mx_init), so a saved game is only the small MxSave.  The clock is
 * the caller's; the core only counts the minutes lost to mistakes.
 *
 * The chain, the same in every ship but in other rooms: a key card opens
 * the first bulkhead, a note holds the locker's code, a fuse gives power to
 * the second bulkhead, the rooms behind it are dark without a lamp, and the
 * drive wants a coil, a fuel cell and a chip, then a last tuning.
 *
 * Then the second act: the ship's AI must be talked into flying on without
 * its safety protocols, at the bridge console, with three logs as proof.
 *
 * The protocols keep drones in some rooms.  A drone flies to and fro along
 * row 2 or column 2 (where no furniture and no door is), one tile for each
 * step or wait of yours.  Touching one destroys the robot; the ship builds
 * a new one in the cabin, MX_BODIES in all.
 */
#ifndef ESPAZIONTZI_CORE_H
#define ESPAZIONTZI_CORE_H

#include <stdint.h>

#define MX_ROOMS	9
#define MX_W		6		/* tiles of a room, each way */
#define MX_FURN		3		/* pieces of furniture a room, at most */
#define MX_DOOR		3		/* the tile of a side where its door is */
#define MX_SECONDS	604800L		/* a week */
#define MX_PENALTY	180		/* minutes a wrong code costs */
#define MX_REBUILD	420		/* minutes a new robot costs */
#define MX_BODIES	3
#define MX_LANE		2		/* the drones' row or column */
#define MX_QUESTIONS	3

/* Directions: north is up-right on the screen, east down-right. */
#define MX_N	0
#define MX_E	1
#define MX_S	2
#define MX_W_	3

/* Items, bits of MxSave.items. */
#define MXI_CARD	0x01
#define MXI_NOTE	0x02
#define MXI_LAMP	0x04
#define MXI_FUSE	0x08
#define MXI_COIL	0x10
#define MXI_CELL	0x20
#define MXI_CHIP	0x40
#define MXI_PARTS	(MXI_COIL | MXI_CELL | MXI_CHIP)
#define MXI_LOG1	0x080		/* why the drive failed */
#define MXI_LOG2	0x100		/* what the drones have been hitting */
#define MXI_LOG3	0x200		/* the sleepers' pods */
#define MXI_LOGS	(MXI_LOG1 | MXI_LOG2 | MXI_LOG3)

/* Furniture. */
#define MXF_NONE	0
#define MXF_CRATE	1
#define MXF_BUNK	2
#define MXF_SHELF	3
#define MXF_LOCKER	4		/* wants the code */
#define MXF_FUSEBOX	5		/* wants the fuse: opens bulkhead 2 */
#define MXF_DRIVE	6
#define MXF_CORE	7		/* the AI's console: the second act */

/* Doors (a side of a room). */
#define MXD_WALL	0
#define MXD_OPEN	1
#define MXD_CARD	2		/* bulkhead 1: the key card */
#define MXD_DEAD	3		/* bulkhead 2: no power */

typedef struct {
	uint8_t kind, x, y;
	uint16_t item;			/* MXI_* inside, 0: nothing */
} MxFurn;

typedef struct {
	MxFurn furn[MX_ROOMS][MX_FURN];
	uint8_t door[MX_ROOMS][4];
	uint16_t dark;			/* bit r: room r is dark */
	uint8_t drive_room;
	uint8_t drone[MX_ROOMS];	/* 0: none; else 1 + phase, +64: flies
					 * along the column */
	uint16_t code;			/* 0..999 */
	uint16_t tune0;			/* the tuning board at the start */
} MxShip;

/* MxSave.flags */
#define MXS_DOOR1	0x01		/* bulkhead 1 opened */
#define MXS_POWER	0x02		/* bulkhead 2 has power */
#define MXS_LOCKER	0x04		/* the locker is unlocked */
#define MXS_PARTS	0x08		/* the parts are in the drive */
#define MXS_DONE	0x10		/* the drive is repaired */
#define MXS_FREE	0x20		/* the AI dropped the protocols: won */

typedef struct {
	uint32_t seed;
	uint32_t searched;		/* bit room * MX_FURN + i */
	uint16_t seen;			/* bit r: been in room r */
	uint16_t tune;			/* the tuning board, 9 lamps */
	uint16_t lost;			/* minutes lost to mistakes */
	uint16_t items;
	uint16_t turns;			/* moves and waits: the drones' clock */
	uint16_t spare;			/* minutes left when the drive was
					 * repaired (the caller's) */
	uint8_t room, x, y, face;
	uint8_t flags, hits, talk;	/* talk: questions answered */
} MxSave;

typedef struct {
	MxShip ship;
	MxSave s;
} Espaziontzia;

/* What a move or an OK did. */
typedef enum {
	MXE_NONE = 0,
	MXE_STEP,
	MXE_BLOCKED,
	MXE_ROOM,		/* through a door */
	MXE_LOCKED,		/* bulkhead 1, no card */
	MXE_UNLOCKED,		/* the card opened it (and you went through) */
	MXE_DEAD,		/* bulkhead 2, no power */
	MXE_DARK,		/* cannot search in the dark */
	MXE_NOTHING,		/* searched: nothing there */
	MXE_FOUND,		/* found an item: val = its bit */
	MXE_ASKCODE,		/* the locker wants the code */
	MXE_WRONG,		/* wrong code, time lost */
	MXE_POWER,		/* the fuse is in: power */
	MXE_NEEDFUSE,
	MXE_NEEDPARTS,		/* val = the parts still missing */
	MXE_TUNE,		/* the drive: tune it (mx_tune) */
	MXE_DONE,		/* the drive runs */
	MXE_KILLED,		/* a drone; a new robot, val = bodies left */
	MXE_LOST,		/* the last robot is gone */
	MXE_NOTYET,		/* the console: repair the drive first */
	MXE_TALK,		/* the AI asks: mx_say (val = question) */
	MXE_PROOF,		/* right words, no log to prove them */
	MXE_NOPE,		/* not convincing: from the start */
	MXE_FREE		/* the protocols are off: won */
} MxEvent;

typedef struct { MxEvent ev; int val; } MxResult;

/* A new ship from seed, the player at the start. */
void mx_init(Espaziontzia *g, uint32_t seed);
/* A saved game: rebuild the ship from s->seed and take the state.  0 when
 * the state cannot be one of that ship. */
int mx_load(Espaziontzia *g, const MxSave *s);
MxResult mx_move(Espaziontzia *g, int dir);
/* OK: what is on the tile you face. */
MxResult mx_act(Espaziontzia *g);
/* The locker's code (when mx_act answered MXE_ASKCODE). */
MxResult mx_code(Espaziontzia *g, int code);
/* Toggle lamp 0..8 of the tuning board and its neighbours; MXE_DONE when
 * all are lit. */
MxResult mx_tune(Espaziontzia *g, int cell);
/* Let a turn pass (the drones move). */
MxResult mx_wait(Espaziontzia *g);
/* Where the drone of room r is now; 0 when there is none. */
int mx_drone(const Espaziontzia *g, int r, int *x, int *y);
/* Which of the three answers (0..2) to question q is the right one. */
int mx_right(const Espaziontzia *g, int q);
/* Answer the AI's current question (s.talk). */
MxResult mx_say(Espaziontzia *g, int answer);
/* The furniture at (x, y) of room r, or -1. */
int mx_furn_at(const Espaziontzia *g, int r, int x, int y);
/* The room beside r on side dir (no door needed), or -1. */
int mx_next_room(int r, int dir);
/* The door's state now: MXD_* (an opened bulkhead is MXD_OPEN). */
int mx_door(const Espaziontzia *g, int r, int dir);
int mx_dark(const Espaziontzia *g, int r);

#endif /* ESPAZIONTZI_CORE_H */
