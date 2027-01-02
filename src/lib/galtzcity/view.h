/* SPDX-License-Identifier: GPL-3.0-or-later
 * view - what a place of the city looks like: 8 x 3 tiles, what the screen shows,
 * or up to 16 x 16, made from the place's kind and number each time it is
 * entered, so nothing is stored.
 *
 * Loti stands on half tiles (8 pixels): hx 0..14, hy 0..4 (or up to 30) is his
 * top left corner.  Only his feet, the lower half of him, need free ground.
 */
#ifndef CITYVIEW_H
#define CITYVIEW_H

#include "citycore.h"

#define VIEW_W	8
#define VIEW_H	3
#define VIEW_MOST	16		/* a street: columns and rows, at most */
#define VIEW_SMALL	5		/* rows of a plain one: houses, pavement, road, the same again */

/* The order of TILES in flipper/tools/mktiles.py. */
enum { V_PAVE, V_PAVE2, V_ROAD, V_ZEBRA, V_GRASS, V_GRASS2, V_PATH, V_FLOOR,
	V_RAILS, V_NICHE, V_WALK, V_GRAVEL, V_GRAVEL2,
	V_STAIRS, V_MANHOLE, V_PIPE, V_LADDER,
	V_TRACK_W, V_TRACK_E,		/* the metro, the same way */
	V_LANE_W, V_LANE_E, V_CROSS,	/* a street from top to bottom, two tiles wide */
	V_LAMP,				/* there is room to pass it */
	V_SOLID,			/* from here on: not to be walked on */
	V_HOUSE = V_SOLID, V_TOWER, V_FRONT, V_SHOP, V_TREE, V_BUSH,
	V_BIN, V_BENCH, V_POND, V_PILLAR, V_METRO, V_BRICK, V_WATER, V_CHIMNEY,
	V_ANTENNA, V_SKYLIGHT, V_GAP, V_APPLE, V_SIREN, V_KLOBUK,
	V_GIEWONT, V_SKARBNIK, V_TWARDOWSKI, V_LUCE,
	V_BOTTLE, V_BAT, V_BATPIT,
	V_CASTLE, V_PALACE, V_FOX,
	V_ANATOL, V_HORSE, V_BREAD,
	V_BISON, V_HILARY, V_MATTI, V_VALUTOR, V_SEBASTIAN, V_TRAM, V_TRAM2, V_JANUSZ, V_HIPSTER, V_CLIPS, V_WIRE,
	V_BULB, V_FRANCIS, V_DANDELION, V_ZBYSZEK, V_GRATE, V_TOLEK, V_STEELMAN, V_MOLE, V_SPADE, V_ROMEK,
	V_FURMAN, V_CLERK, V_GUIDE, V_CHAIRMAN, V_ANGEL, V_MASDA, V_CABINET, V_READING, V_MILKBAR, V_MUSEUM,
	V_KORY, V_MIRON, V_ZOFIA, V_GHOST, V_THESIS, V_MAIN,
	V_UBU, V_FLORA, V_BALDY, V_BONEH, V_BARTOSH, V_LETTUCE,
	V_ADMIRAL, V_WES, V_LAMPLIGHTER, V_MAPMAKER, V_TEAMASTER,
	V_BALWAN, V_SINDBAD, V_SHIP, V_ERNEST, V_TRAINBOT, V_MOOSE, V_JOHNNY, V_ANDREW, V_IREK,
	V_LOCAL, V_LOCAL_LAST = V_LOCAL + CC_LOCALS - 1, V_BLOCK, V_GATE, V_CULTURE,
	V_BISON_OUT, V_HAIRY, V_MELT, V_MELT_LAST = V_MELT + 2, V_RAIL_N, V_RAIL_S, V_BARRIER, V_BOOTH, V_BOARD,
	V_BEYOND = V_BOARD + 3,
	/* only inside the Main Building (hallcore.h) */
	V_UP, V_DOWN, V_DESK, V_DESK2, V_DEAN, V_RAIL, V_ALIEN, V_ALIEN_OFF,
	/* only inside the Palace of Culture (palcore.h) */
	V_LIFT, V_ROOM, V_SAFE,
	/* in the order of CC_ZOGG to CC_SITS; then what is only in the cab (cabcore.h)
	 * and in the laboratory (labcore.h) */
	V_ZOGG, V_SAUCER, V_FARE, V_TICKETS, V_BEAMER,
	V_XMAS, V_UMBRELLAS, V_LITMUS, V_TRAPIST,
	V_GEORGE, V_PICK, V_DANCER, V_BEGS, V_KREDA, V_NIKE, V_PARL, V_PIGEON, V_PIGEON2,
	V_PRES, V_ASKING, V_BOGNA, V_KUBA, V_BRONKA, V_TADEK,
	V_COP, V_PEND, V_EDEK, V_ASTRO, V_QUINT, V_WANDA, V_QUIZ, V_RPT, V_TEST, V_VOICE,
	V_OLA, V_BORYS, V_STAS, V_LENA, V_PAWEL, V_KRYSIA, V_HENIEK, V_BEAR,
	V_WAL, V_HAL, V_KIO, V_JOLA, V_ZYG, V_LEO, V_FEL, V_SLIP,
	V_PASTE, V_SPOKE, V_ENGR, V_GUC, V_CLOAK, V_FAF, V_KAZ, V_SLAB, V_PAF, V_BAL,
	V_OLE, V_LAMIA, V_CEL, V_WIE, V_ZEN, V_MAR, V_BOZ, V_IGN,
	V_PLUMB, V_CHOMP, V_GOAT, V_AGENT, V_GERALD, V_ZENON, V_HOLE, V_MIETEK, V_WOOD,
	V_REMOTE, V_SHELTER, V_LABDOOR, V_PREMIERE, V_GOODNIGHT, V_LAMPOUT, V_SITS, V_SAUCER2,
	V_HULL, V_WHEEL, V_METER, V_PINE, V_CASE, V_CHALK, V_JAR, V_KETTLE, V_BLASTER, V_COSY, V_BARE,
	/* only in the Animal Parliament (parlcore.h) */
	V_BENCHES, V_FIFTH, V_BOAR, V_BOAR2, V_HIPPO, V_HIPPO2, V_TUPTUS, V_SLOTH, V_AGENDA, V_BEAVER, V_ROSTRUM,
	V_BASIA, V_CROW,
	V_HERE,		/* in a View: who lives here, V_FAR(poi) of the second lot */
	V_NOTHING,	/* 255 is V_WAITS */
	/* The second lot does not fit a View's byte.  First those of V_HERE, from
	 * CC_SPHINX on; then what is only in the restaurant (sphinxcore.h). */
	V_SPHINX,
	V_JUDGE, V_LAWY, V_JAIL, V_LIBG, V_THIEF, V_WRIT, V_BONG, V_BEEK, V_QGK, V_LABEL,
	V_GAZE, V_HOOK, V_DOC, V_CHEM, V_BAKER, V_SOUL, V_NURSE, V_ROBOT, V_PLANK, V_CLOCK,
	V_SHADOW, V_LOAN, V_AUCT, V_DET, V_LAST,
	V_NEIGH, V_NEIGH5 = V_NEIGH + 4, V_POSTBOX, V_HUSH, V_RADEK, V_HAUNT, V_PHONE, V_STALL, V_DINNERS, V_RAMEN, V_CHERRY, V_KEBAB, V_RYSZARD, V_ROLLS,
	V_TUNER, V_TERESA, V_BOGUMIL, V_RELEVE, V_NEARLY, V_CATLADY, V_GLASSMAN, V_STUDY,
	V_LATCH, V_DANUTA, V_CHMIELEK, V_SLAWEK, V_HANIA, V_CELINA, V_LOCKED, V_BEES, V_RISEN, V_LEMMINGS,
	V_LION, V_LION6 = V_LION + 5, V_TABLE, V_PALM,
	V_FOLK, V_FOLK20 = V_FOLK + 19,	/* the people of the crowds (folk.txt) */
	V_POST,
	V_ROAD_N, V_ROAD_S,		/* the two rows of a wide road */
	V_ROUND, V_ROUND16 = V_ROUND + 15,	/* a small roundabout, 4 by 4, */
	V_RING, V_RING144 = V_RING + 143,	/* and a large one, 12 by 12 */
	V_SPOOK, V_SPOOK2, V_BED, V_BED2,	/* in the haunted house (lotihaunt.c) */
	V_BARBARA, V_COUNTER, V_TAPS, V_CRATES,	/* in the Bat Pit (lotibar.c) */
	V_LADLE, V_POTS, V_MENU,	/* and in the milk bar, over the ramen, and in the Tipsy Cherry (lotimilk.c) */
	V_COOK, V_BOWLS, V_HOST, V_JARS,
	V_GOODS, V_GOODS5 = V_GOODS + 4, V_SHOPDOOR,	/* in Zlote Tarasy (mallcore.h): windows, */
	V_CARS, V_CARS4 = V_CARS + 3, V_FOODS, V_FOODS7 = V_FOODS + 6,	/* cars, food */
	V_PIANO, V_EDURNE, V_SHARK,	/* in the bars and restaurants (lotipub.c), */
	V_SHELF, V_SHELF3 = V_SHELF + 2, V_PALLET, V_TILL, V_FORK,	/* and in Grasshoper */
	V_BELT, V_BELT4 = V_BELT + 3,	/* plates of the Tired Belt: BP_RICE and so on */
	V_COLUMN,			/* with notices on it (lotiui.c) */
	V_NERD,				/* in the Bat Pit too */
	V_FRIDGE, V_FRIDGE2, V_GRILL, V_POSTER, V_SOLD,	/* in a Snail (lotisnail.c): SOLD is a stand with nothing on it, */
	V_TOY, V_TOY9 = V_TOY + 8,	/* and these have a toy, CCT_ */
	V_ODD, V_ODD11 = V_ODD + 10,	/* in the Cheap Laugh, CCL_ */
	V_SENSEI, V_SENSEI2, V_PUPIL, V_PUPIL2, V_SCROLL, V_RACK, V_DUMMY,	/* in a dojo: the white ones, and the black */
	V_MARKS, V_MARKS286 = V_MARKS + 285,	/* the monuments and buildings, view_mark() */
	V_ARCADE, V_ARCADE6 = V_ARCADE + 5,	/* and those of CC_ARCADE: the museum, */
	V_TELEPHONE, V_TELEPHONE2,	/* and its telephone */
	V_SNAIL, V_SNAIL6 = V_SNAIL + 5,	/* every Snail looks the same */
	V_LAUGH, V_LAUGH6 = V_LAUGH + 5,	/* the Cheap Laugh */
	V_DOJO, V_DOJO12 = V_DOJO + 11,	/* the white dojo and the black one */
	V_SCHLEYER, V_GODE, V_ZAMENHOF,	/* people who are marks: there is no CC_ number left (not Gode) */
	V_DIRECTOR, V_FILMCAM, V_CAMERAMAN,	/* and those of the film */
	V_FILMTRUCK, V_FILMTRUCK6 = V_FILMTRUCK + 5,
	V_TILES };
#define V_FAR(poi)	(V_SPHINX + (poi) - CC_SPHINX)

/* Somebody, or a thing to walk into, on a street or in a sewer. */
#define V_GUEST(t)	(((t) >= V_APPLE && (t) < V_BOARD && !V_PLAIN(t)) || \
			 ((t) >= V_ZOGG && (t) <= V_SAUCER2) || (t) == V_HERE)
/* What is a bin in a station is an advertising column in a street (V_COLUMN). */
#define V_POSTERS(p, t)	((t) == V_BIN && (p)->kind == CC_STREET)
/* A tile from V_APPLE on is somebody, or a thing to touch; not these two, the
 * plain house and the closed way of Wilanow. */
#define V_PLAIN(t)	((t) == V_BLOCK || (t) == V_GATE)

typedef uint8_t View[VIEW_H][VIEW_W];			/* a room */
typedef uint8_t Street[VIEW_MOST][VIEW_MOST];	/* a place of the city */

/* The columns and rows of the Street that view_make made last (CcPlace.size).  Its
 * middle is as the 8 x 3 of a room: with an even number of rows the road along has
 * two of them (VIEW_BROAD).  A cell is 1 + column + view_w * row. */
extern int view_w, view_h;
#define VIEW_BROAD	(!(view_h & 1))
#define VIEW_MIDX	(view_w - 1)		/* hx in the middle of the road up and down */
#define VIEW_MID	(view_h - 1)		/* hy in the middle of the road along */
#define VIEW_LEFT	(view_w / 2 - 4)	/* where the 8 columns begin */
#define VIEW_UP		((view_h - 1) / 2 - 1)	/* the row above the road, who lives here, */
#define VIEW_LOW	(view_h / 2 + 1)	/* the one below it, the post, */
#define VIEW_WAY	(view_h / 2)		/* and the one of the door */
#define VIEW_DOOR	(VIEW_LEFT + 2)		/* to another level: its column */
#define VIEW_HOME	(1 + VIEW_LEFT + 5 + VIEW_UP * view_w)	/* a cell: who lives here */
/* The first line and column of the Street that are on the screen, in pixels, when
 * Loti is at hy, hx. */
int view_top(int hy);
int view_side(int hx);

/* What one knows Warsaw by: a monument or a building of w by h tiles, its left top
 * one at col, row of the Street (V_WAITS there).  said: which SAY_MARK_1 names it (from
 * MARK_ARCADE on: which SAY_MUSEUM_1) and which SAY_MARKED_1 tells of it, or 0 when
 * somebody lives in it.  MARK_TARASY: one
 * goes in (lotimall.c). */
typedef struct {
	uint16_t place, tile;
	uint8_t col, row, w, h, said;
} ViewMark;
#define MARK_TARASY	9
#define MARK_STADIUM	8		/* lotisign.c, when there is a duel */
/* From MARK_PUB on: the bars and, from PUB_PARLOR, the restaurants; then
 * those of Solec, two drink bars, a milk bar and a shop; five more restaurants; the shop for horses; and
 * from PUB_JUNK on the CC_ROAMS that move (lotipub.c), in this order. */
enum { PUB_MAGNETIC, PUB_ROMANTIC, PUB_BILBAO, PUB_BUTTON, PUB_CORPSE, PUB_ROBOT, PUB_LOWEST, PUB_HIGH,
	PUB_KOSZYKI, PUB_PARLOR, PUB_SOLAR, PUB_DOCK, PUB_CAPTAIN, PUB_PORT, PUB_SHARK,
	PUB_OLIVE, PUB_MILK, PUB_GILL, PUB_HOPER,
	PUB_TOAST, PUB_CUTLET, PUB_BELT, PUB_PIZZA, PUB_PEA, PUB_HORSE, PUB_JUNK, PUB_STONE, PUB_DUTCH, PUB_KIOSK, PUBS };
#define MARK_PUB	10
/* After them: the Arcade Museum and the telephone beside it (lotiarcade.c). */
#define MARK_ARCADE	(MARK_PUB + PUBS)
#define MARK_PHONE	(MARK_ARCADE + 1)
/* And the Snails, by the toy that each of them sells (CCT_). */
#define MARK_SNAIL	(MARK_PHONE + 1)
/* And the shop of which there is only one, in the same scene. */
#define MARK_LAUGH	(MARK_SNAIL + CC_TOYS)
/* And the dojos, white and black, there too. */
#define MARK_DOJO	(MARK_LAUGH + 1)
/* And Schleyer and Zamenhof (lotisign.c).  Where the first is depends on CcState.duel. */
#define MARK_DUEL	(MARK_DOJO + 2)
/* And in Senatorska the director, the cameraman with his camera, and the truck. */
#define MARK_FILM	(MARK_DUEL + 2)
/* The one number i (0, 1) of place n, or 0. */
const ViewMark *view_mark(const CcPlace *p, unsigned n, int i);
/* The buildings that move: whoever shows a street says here where they are now
 * (CC_ROAM of this game).  view_roams draws a street anywhere in the city for number i,
 * another one than before and not where Loti is. */
extern const CcState *view_roaming;
extern int view_shut;			/* the last kiosk has its shutter down */
#define VIEW_KIOSK	(PUB_KIOSK - PUB_JUNK)	/* its number of CC_ROAM */
int view_room(const CcPlace *p, unsigned n);	/* is there room for one? */
void view_roams(CcState *s, int fd, const CcWorld *w, int i);
/* The same for those of an older game that are nowhere yet, or where another one stays now. */
void view_settles(CcState *s, int fd, const CcWorld *w);

/* v: a Street.  n: the place's number; below: the kind of the place out[CC_V] leads to. */
void view_make(const CcPlace *p, unsigned n, int below, Street v);
/* May Loti stand at hx, hy?  In a room, and in a street. */
int view_free(View v, int hx, int hy);
int view_open(Street v, int hx, int hy);
/* Where he appears when he came the way dir (CC_V: at the door). */
void view_enter(int dir, int *hx, int *hy);
/* A step the way dir: 1 moved, 0 blocked, 2 he walks out of the place. */
int view_step(const CcPlace *p, Street v, int *hx, int *hy, int dir);
/* Is he at the door to another level? */
int view_door(const CcPlace *p, int hx, int hy);
/* A step of who is at x, y towards hx, hy: 0 when no way leads there. */
int view_hunt(Street v, int *x, int *y, int hx, int hy);
/* Can who stands there walk to a way out? */
int view_leads(const CcPlace *p, Street v, int hx, int hy);
/* Do two who stand there touch? */
int view_near(int x, int y, int hx, int hy);

/* Where a being can wait for Loti, who stands at hx, hy: a cell,
 * or 0.  Off the ways through, so that he can walk around it to all he
 * could reach before, and up to it.  r: any number. */
int view_spot(const CcPlace *p, Street v, int hx, int hy, unsigned r);
/* The corner where a group of three stands: the cell of the first, the others are
 * to the right of it; they become V_WAITS in v.  Always the same one, and nobody
 * is in anybody's way: the middle row and the way up and down stay free. */
int view_folk(const CcPlace *p, unsigned n, Street v);
int view_ground(const CcPlace *p);	/* the tile under it there */
/* Where a bottle lies: a cell he can get at and does not stand by, on a pavement or
 * on grass and never on a road; or 0.  r: any number. */
int view_lies(Street v, int hx, int hy, unsigned r);
/* The post with the names of the streets, where CC_POSTED: always the same cell,
 * V_WAITS in a Street. */
#define VIEW_POST	(1 + VIEW_LEFT + 5 + VIEW_LOW * view_w)
/* The guard's booth and the barrier of a CC_BORDER, a small place, as cells. */
#define VIEW_ACROSS	(1 + VIEW_LEFT + 2 + VIEW_LOW * view_w)	/* the kiosk opposite (CC_KEBAB) */
#define VIEW_BOOTH	(1 + 4)
#define VIEW_BARRIER	(1 + 5 + VIEW_W)
#define V_WAITS		0xFF		/* in a View: not to be walked on */
/* Would a step the way dir from hx, hy touch the cell? */
int view_touch(int cell, int hx, int hy, int dir);

#endif
