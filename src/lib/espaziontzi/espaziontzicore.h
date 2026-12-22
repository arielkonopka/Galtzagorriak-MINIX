/* SPDX-License-Identifier: GPL-3.0-or-later
 * espaziontzicore - Espaziontzia ("the spaceship"): the drive of your ship is dead
 * and will blow up in two hours; find the parts and repair it
 * (Galtzagorriak MINIX).  Pure code: no I/O, no malloc, no globals.
 *
 * The ship is 3 x 3 rooms of 6 x 6 tiles.  Its layout comes entirely from
 * a seed (mx_init), so a saved game is only the small MxSave.  The clock is
 * the caller's; the core only counts the seconds lost to mistakes.
 *
 * The chain, the same in every ship but in other rooms: a key card opens
 * the first bulkhead, a note holds the locker's code, a fuse gives power to
 * the second bulkhead, the rooms behind it are dark without a lamp, and the
 * drive wants a coil, a fuel cell and a chip, then a last tuning.
 */
#ifndef ESPAZIONTZI_CORE_H
#define ESPAZIONTZI_CORE_H

#include <stdint.h>

#define MX_ROOMS	9
#define MX_W		6		/* tiles of a room, each way */
#define MX_FURN		3		/* pieces of furniture a room, at most */
#define MX_DOOR		3		/* the tile of a side where its door is */
#define MX_SECONDS	7200
#define MX_PENALTY	120		/* a wrong code costs this */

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

/* Furniture. */
#define MXF_NONE	0
#define MXF_CRATE	1
#define MXF_BUNK	2
#define MXF_SHELF	3
#define MXF_LOCKER	4		/* wants the code */
#define MXF_FUSEBOX	5		/* wants the fuse: opens bulkhead 2 */
#define MXF_DRIVE	6

/* Doors (a side of a room). */
#define MXD_WALL	0
#define MXD_OPEN	1
#define MXD_CARD	2		/* bulkhead 1: the key card */
#define MXD_DEAD	3		/* bulkhead 2: no power */

typedef struct {
	uint8_t kind, x, y, item;	/* item: MXI_* inside, 0: nothing */
} MxFurn;

typedef struct {
	MxFurn furn[MX_ROOMS][MX_FURN];
	uint8_t door[MX_ROOMS][4];
	uint16_t dark;			/* bit r: room r is dark */
	uint8_t drive_room;
	uint16_t code;			/* 0..999 */
	uint16_t tune0;			/* the tuning board at the start */
} MxShip;

/* MxSave.flags */
#define MXS_DOOR1	0x01		/* bulkhead 1 opened */
#define MXS_POWER	0x02		/* bulkhead 2 has power */
#define MXS_LOCKER	0x04		/* the locker is unlocked */
#define MXS_PARTS	0x08		/* the parts are in the drive */
#define MXS_DONE	0x10		/* repaired */

typedef struct {
	uint32_t seed;
	uint32_t searched;		/* bit room * MX_FURN + i */
	uint16_t seen;			/* bit r: been in room r */
	uint16_t tune;			/* the tuning board, 9 lamps */
	uint16_t lost;			/* seconds lost to mistakes */
	uint8_t room, x, y, face;
	uint8_t items, flags;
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
	MXE_DONE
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
/* The furniture at (x, y) of room r, or -1. */
int mx_furn_at(const Espaziontzia *g, int r, int x, int y);
/* The room beside r on side dir (no door needed), or -1. */
int mx_next_room(int r, int dir);
/* The door's state now: MXD_* (an opened bulkhead is MXD_OPEN). */
int mx_door(const Espaziontzia *g, int r, int dir);
int mx_dark(const Espaziontzia *g, int r);

#endif /* ESPAZIONTZI_CORE_H */
