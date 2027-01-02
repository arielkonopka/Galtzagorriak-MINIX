/* SPDX-License-Identifier: GPL-3.0-or-later
 * citycore - the rules of Galtzagorriak: Loti, a small imp who overslept,
 * crosses a future Warsaw to the forge.
 *
 * The game is an orchestrator: the world, the beings, the player's own graph
 * and the state are files on the card, and memory holds one place, one being
 * and the state at a time.  Each scene is a program of its own that reads
 * the state, plays, writes it back and ends.  Nothing here allocates.
 */
#ifndef CITYCORE_H
#define CITYCORE_H

#include <stdint.h>

/*---- the world file (flipper/tools/mkworld.py), little endian -----------*/
#define CC_NONE		0xFFFF		/* no way out here */
#define CC_SIREN	12		/* on the river bank; 13: in the Old Town */
#define CC_KLOBUK	14		/* the hen in the Saxon Garden */
#define CC_GIEWONT	15		/* 16: Skarbnik, 17: Twardowski, 18: Luce Brie,
					 * 19: a bottle, 20: Bat John, 21: the Bat Pit,
					 * 24: the fox */
#define CC_BATPIT	21		/* Bat Barbara is inside (lotibar.c) */
#define CC_CASTLE	22
#define CC_PALACE	23
#define CC_ANATOL	25		/* to 27: Mr Anatol and his horse, who walk from
					 * one of the three to the next: cc_poi */
#define CC_BREAD	28		/* a bag of stale bread */
#define CC_BISON	29		/* four of them in a pit; 30: Mr Hilary */
#define CC_MATTI	31		/* Bat Mateusz; 32: the Cantore Valutor,
					 * 33 to 35: Sebastian, who prowls along Zelazna */
#define CC_SEBASTIAN	33
#define CC_STOP		36		/* the tram, until somebody pays for a ride */
#define CC_BROKEN	37		/* and where it breaks down, one place east */
#define CC_JANUSZ	38		/* the Bar Janusz */
#define CC_HIPSTER	39		/* the last one, until he goes home */
#define CC_PART		40		/* what he needs, in the order of CCI_CLIP */
#define CC_FRANCIS	43		/* the tortoise with a comb */
#define CC_DANDELION	44		/* 3 parks where they grow */
#define CC_ZBYSZEK	47		/* he has no hair, and a torch */
#define CC_GRATE	48		/* 5 in the sewers, until they are cut */
#define CC_GRATES	5
#define CC_TOLEK	53		/* from another story */
#define CC_STEELMAN	54		/* a sculpture, all triangles */
#define CC_MOLE		55		/* to 57: a mole in one of 3 parks, until he
					 * has his spade */
#define CC_SPADE	58		/* where he forgot it */
#define CC_ROMEK	59		/* he sings */
/* The guests and places of trades.txt: what Loti brings decides where it goes on. */
#define CC_FURMAN	60		/* dust for bread */
#define CC_CLERK	61
#define CC_GUIDE	62
#define CC_CHAIRMAN	63
#define CC_ANGEL	64		/* the caretaker and his attendance list */
#define CC_MASDA	65		/* a famous chef */
#define CC_CABINET	66
#define CC_READING	67
#define CC_MILKBAR	68
#define CC_MUSEUM	69		/* the Pinball Museum */
/* The round of the joyful: from Romek's Joy over Kory or Miron, then Zofia or
 * Furmanek, to what is left of a caretaker (CCO_). */
#define CC_KORY		70		/* she sang */
#define CC_MIRON	71		/* a poet of small rubbish */
#define CC_ZOFIA	72		/* she writes down other people's faces */
#define CC_GHOST	73		/* the caretaker under Zlote Tarasy */
#define CC_THESIS	74		/* a fuse cabinet at the electrical faculty */
#define CC_ALIEN	75		/* the Main Building, a grey one in its cellar */
/* The first five of Praga. */
#define CC_UBU		76		/* king of the street Loti stands in */
#define CC_FLORA	77		/* she sells flowers to whoever rules */
#define CC_BALDY	78		/* a pit pony, in the tunnel under Praga */
#define CC_BONEH	79		/* drives out, or paints over */
#define CC_BARTOSH	80		/* says one calm thing */
#define CC_LETTUCE	81		/* off a stall in Plac Mirowski */
/* Four who wait for each other in a ring, and one who can order any of them. */
#define CC_ADMIRAL	82		/* of a fleet that is late */
#define CC_RINGER	83		/* Wes, the lamplighter, the Map Maker, the Tea Master */
#define CC_BALWAN	87		/* the last snowman; wants nothing, melts */
/* Tourists: each of the first five wants what the next one has. */
#define CC_SINDBAD	88
#define CC_SHIP		89		/* his; fabulous inside */
#define CC_ERNEST	90		/* and his Cactus, in the middle of a crossing */
#define CC_TRAINBOT	91		/* guards the rails */
#define CC_MOOSE	92		/* chews them */
#define CC_JOHNNY	93		/* is not afraid of it */
#define CC_ANDREW	94		/* measures people */
#define CC_IREK		95		/* drives a tram, but not today */
#define CC_LOCAL	96		/* to 100: a bar, a restaurant, a cafe, a shop, a
					 * pharmacy in Wilanow (CCW_BAR), to go into */
#define CC_LOCALS	5
#define CC_SECRET	101		/* the tram to Wilanow, at both its ends */
#define CC_CULTURE	102		/* the Palace of Culture: thirty floors, King Gong */
#define CC_ZOGG		103		/* a student from Trapist 54, until he has his cab */
#define CC_SAUCER	104		/* which fills a sewer */
#define CC_FARE		105		/* its passenger, once he has paid */
#define CC_TICKETS	106		/* a ticket machine: five stops in a ring */
#define CC_BEAMER	107		/* the booth to Praga, and the one back */
#define CC_XMAS		108		/* the ghost of a Christmas on which it only rained */
#define CC_UMBRELLAS	109		/* who makes umbrellas */
#define CC_LITMUS	110		/* striped by the rain, stays in a gateway */
#define CC_TRAPIST	111		/* a bus shelter with nobody in it */
#define CC_GEORGE	112		/* a mad scientist in his door, */
#define CC_PICK		113		/* who was his guard, */
#define CC_DANCER	114		/* the first his blaster hit, some of the time, */
#define CC_BEGS		115		/* and George where he smelt the crystal */
#define CC_KREDA	116		/* a teacher at home, for who was carried there */
#define CC_NIKE		117		/* who has never won herself */
#define CC_PARL		118		/* the house of the Animal Parliament */
#define CC_PIGEON	119		/* a pigeon, in many places, */
#define CC_PIGEON2	120		/* and one that sits */
#define CC_PRES		121		/* the President of the Crows, */
#define CC_ASKING	122		/* a boar who only asks, */
#define CC_BOGNA	123		/* and four kitchens without meat: all life, */
#define CC_KUBA		124		/* venom off, */
#define CC_BRONKA	125		/* a plate for whoever is low, */
#define CC_TADEK	126		/* all magic */
#define CC_COP		127		/* a bronze Copernicus, who hears no news, */
#define CC_PEND		128		/* who keeps the pendulum, */
#define CC_EDEK		129		/* a student with a shut box, */
#define CC_ASTRO	130		/* who counts the stars, on a roof, */
#define CC_QUINT	131		/* and whose numbers are all five; */
#define CC_WANDA	132		/* five television sets: the weather, */
#define CC_QUIZ		133		/* a quiz, */
#define CC_RPT		134		/* a repeat of a repeat, */
#define CC_TEST		135		/* the test card, */
#define CC_VOICE	136		/* and who reads the bear; */
#define CC_OLA		137		/* five with followers: opens boxes, */
#define CC_BORYS	138		/* reviews benches, */
#define CC_STAS		139		/* stands in queues, */
#define CC_LENA		140		/* has one lamp, */
#define CC_PAWEL	141		/* and says it was the pigeon; */
#define CC_KRYSIA	142		/* at her window in Wilcza, */
#define CC_HENIEK	143		/* with his pigeons on a roof; */
#define CC_BEAR		144		/* and a bear who should be in Lodz */
#define CC_WAL		145		/* somebody noticed Loti: one of three in a game, */
#define CC_HAL		146
#define CC_KIO		147
#define CC_JOLA		148		/* and whom he may tell: one of these two, */
#define CC_ZYG		149
#define CC_LEO		150		/* one who only talks to Nostalgia, */
#define CC_FEL		151		/* one who only talks without it; */
#define CC_SLIP		152		/* where a word needs a sender, */
#define CC_PASTE	153		/* and what becomes of it: a fact, */
#define CC_SPOKE	154		/* a denial, */
#define CC_ENGR		155		/* a legend, */
#define CC_GUC		156		/* a joke, */
#define CC_CLOAK	157		/* a secret; */
#define CC_FAF		158		/* one of two who saw it all */
#define CC_KAZ		159
#define CC_SLAB		160		/* to 162: where the legend has a slab */
#define CC_PAF		163		/* an Ex Angel who wants beer, in one of two places */
#define CC_BAL		165		/* So, so */
#define CC_OLE		166		/* who brings the needle case from Lerga: one of two, */
#define CC_LAMIA	167
#define CC_CEL		168		/* and to whom it may go: work that ends, */
#define CC_WIE		169		/* or work that does not; */
#define CC_ZEN		170		/* and what home becomes: a barrel, */
#define CC_MAR		171		/* a bottle, */
#define CC_BOZ		172		/* a letter, */
#define CC_IGN		173		/* or a drawer */
#define CC_PLUMB	174		/* between two sequels: a plumber, on both banks, */
#define CC_CHOMP	175		/* an eater of dots, */
#define CC_GOAT		176		/* a goat, or in other games */
#define CC_AGENT	177		/* an agent, */
#define CC_GERALD	178		/* and a hunter of monsters; */
#define CC_ZENON	179		/* neighbours: a carpet, */
#define CC_HOLE		180		/* a drill, */
#define CC_MIETEK	181		/* and a small Fiat */
#define CC_WOOD		182		/* in the Mrozek alley: a woodchuck */
#define CC_SPHINX	183		/* by Plac Pieciu Rogow: a restaurant, lotisphinx.c */
#define CC_JUDGE	184		/* the court under an old house, since 1931: a judge, */
#define CC_LAWY		185		/* the defence, */
#define CC_JAIL		186		/* and a cell; */
#define CC_LIBG		187		/* two who might be the accused: one reads, */
#define CC_THIEF	188		/* one is sorry; */
#define CC_WRIT		189		/* and who keeps the record */
#define CC_BONG		190		/* who tells the hour: a ringer, */
#define CC_BEEK		191		/* bees, on a roof, */
#define CC_QGK		192		/* a quiet garden, */
#define CC_LABEL	193		/* a bed of flowers, */
#define CC_GAZE		194		/* a star by day, */
#define CC_HOOK		195		/* or a hook under a roof */
#define CC_DOC		196		/* a prescription nobody can read: */
#define CC_CHEM		197		/* two of these three read it, drops, */
#define CC_BAKER	198		/* rolls, */
#define CC_SOUL		199		/* or measurements; */
#define CC_NURSE	200		/* and one really can */
#define CC_ROBOT	201		/* who needed the drops */
#define CC_PLANK	202		/* one plank, on both banks */
#define CC_CLOCK	203		/* five clocks that vote */
#define CC_SHADOW	204		/* who gives shadows back */
#define CC_LOAN		205		/* a pike who lends, or in other games */
#define CC_AUCT		206		/* a man who cannot say sold */
#define CC_DET		207		/* one case, his grandfather's */
#define CC_LAST		208		/* where the map ends */
#define CC_NEIGH	209		/* somebody from round here, in many places; which of the
					 * five looks, 209 to 213, cc_poi says (CC_WHO) */
#define CC_POSTBOX	214		/* a letter box, where the city is empty (CC_BOX_AT) */
#define CC_HUSH		215		/* the bench at the end of the silence */
#define CC_RADEK	216		/* Lemming Radek, in Wilanow */
#define CC_HAUNT	217		/* an empty house by the stock exchange, lotihaunt.c */
#define CC_BOOTH	218		/* a phone booth, lotibooth.c: the places are cc_booth's */
#define CC_STALL	219		/* the last stall of the bazaar: the Hudu doll */
#define CC_DINNERS	220		/* a milk bar that is open at any hour, lotimilk.c */
#define CC_RAMEN	221		/* and, in the same scene, noodles without an animal, */
#define CC_CHERRY	222		/* and cherry liqueur by the glass */
#define CC_KEBAB	223		/* a kiosk, and one opposite: */
#define CC_RYSZARD	224		/* a clochard who knows the legend of the last one */
#define CC_ROLLS	225		/* not in the file, view_make puts it there */
#define CC_TUNER	226		/* a beat too many: a piano tuner has it, */
#define CC_TERESA	227		/* one of three gets it for something else, */
#define CC_BOGUMIL	228
#define CC_RELEVE	229
#define CC_NEARLY	230		/* and one of four that; who has something for */
#define CC_CATLADY	231		/* Loti is there, and nobody else is */
#define CC_GLASSMAN	232
#define CC_STUDY	233
#define CC_TEACHER	234		/* six who teach, in the order of CCP_LOCKS and so on */
#define CC_LOCKED	240		/* a door, a chest or a safe: cc_lock */
#define CC_UNIQUE	240		/* the last in the file */
#define CC_BEES		241		/* not in the file: cc_poi for his telescope without him, */
#define CC_RISEN	242		/* and for the court when it has risen */
#define CC_LEMMINGS	243		/* nor this: Radek with his neighbour, a council */
#define CC_REMOTE	244		/* not in the file: cc_poi where it lies in this game */
#define CC_SHELTER	245		/* nor this: nobody has an umbrella */
#define CC_LABDOOR	246		/* nor this: George's door without him */
#define CC_PREMIERE	247		/* nor these: the box on the screen, */
#define CC_GOODNIGHT	248		/* the bear on another, */
#define CC_LAMPOUT	249		/* Lena's lamp without light, */
#define CC_SITS		250		/* and the bear in the broken tram */
#define CC_BISON_OUT	251		/* not in the file: cc_poi once they are saved */
#define CC_HAIRY	252		/* nor this: Zbyszek with the comb */
#define CC_MELT		253		/* nor these: the snowman, less of him each time */
#define CC_MELTS	3
#define CC_MAP		75		/* metres to a pixel of map.pbm (mkmap.py) */
#define CC_NAME		24		/* a name's bytes, with the NUL */
enum { CC_STREET, CC_PARK, CC_STATION, CC_TUNNEL, CC_SEWER, CC_ROOF, CC_VAULT,
	CC_KINDS };
enum { CC_N, CC_E, CC_S, CC_W, CC_V };	/* the ways out; V: another level */

typedef struct {
	char magic[4];			/* "GZW1" */
	uint16_t places, names;
	uint16_t home, forge, vault;	/* where things happen */
	uint16_t text;			/* bytes of the names */
} CcWorld;

typedef struct {
	uint16_t x;			/* metres from the north-west corner of the */
	int16_t y;			/* centre; Praga reaches further north */
	uint16_t name;
	uint8_t kind, poi;		/* poi: CC_SIREN to CC_UNIQUE, or what a
					 * shop there is (mkworld.py) */
	uint16_t out[5];		/* the place each way leads to */
	uint8_t look;			/* CC_BRIDGE to CC_MOUTH + CC_W, or 0: as its kind */
	uint8_t size;			/* of its picture, CC_SMALL to CC_ROUND_L (mkworld.py) */
} CcPlace;
#define CC_BRIDGE	1		/* over the river: only along */
#define CC_QUAY		2		/* a path, and the river to the east */
#define CC_BORDER	3		/* a barrier: east only with the passport */
#define CC_ALIKE	4		/* Wilanow, where every street looks like the others */
#define CC_RAILWAY	5		/* a wide tunnel: trains in the middle, ways beside */
#define CC_UNDERPASS	6		/* a road tunnel: walls, a road, a pavement.  Always a
					 * street, though the file has some as parks: the
					 * dice of the pins need its kinds as they were */
#define CC_MOUTH	7		/* and + CC_N to CC_W: the road before it, a street
					 * too, with the tunnel's mouth on that side */
#define CC_PRAGA	2154		/* the first place of the right bank */
#define CC_WILANOW	2953		/* the first of Wilanow: here the secret tram ends */
#define CC_DEPOT	432		/* and here it begins */
#define CC_TARASY	404		/* before Zlote Tarasy, in Zlota */
#define CC_SADDLER	182		/* Koszykowa: Hala Koszyki, and opposite the shop for horses */
#define CC_POLI		18		/* the Main Building of the Politechnika */
#define CC_BEAM_OUT	1229		/* the booth in Swietokrzyska */
#define CC_BEAM_IN	2380		/* and the one in Targowa */
/* The stop after the one in place n. */
#define CC_NEXT_STOP(n)	((n) == 43 ? 502 : (n) == 502 ? 1320 : (n) == 1320 ? 885 : (n) == 885 ? 192 : 43)
/* Is there a post with the names of the streets? */
#define CC_POSTED(p)	((p)->kind <= CC_PARK && ((p)->look == 0 || (p)->look == CC_QUAY || (p)->look == CC_ALIKE))
enum { CC_SMALL, CC_WIDE, CC_DEEP, CC_SQUARE, CC_TALL, CC_ROUND_S, CC_ROUND_L, CC_SIZES };
				/* 8 x 3 tiles, 16 x 3, 8 x 8, 16 x 8, 8 x 16; the
				 * roundabouts: 8 x 8 and 16 x 16 */
#define CC_ON_BRIDGE(p)	((p)->look == CC_BRIDGE || (p)->look == CC_BORDER)

int cc_world(int fd, CcWorld *w);			/* 1: it is one */
int cc_place(int fd, const CcWorld *w, unsigned n, CcPlace *p);
int cc_name(int fd, const CcWorld *w, unsigned name, char *to);	/* CC_NAME */
/* The names of the streets that lead out of place n, CC_N to CC_W; CC_NONE where
 * none does.  A crossing has one name, its ways may have others. */
int cc_ways(int fd, const CcWorld *w, unsigned n, uint16_t way[4]);

/* The streets that found no side of the screen, from post to post: most of them
 * from row first on, sorted by from; how many there were. */
#define CC_EXTRAS	2		/* that begin in one place, at most */
typedef struct { uint16_t from, to, name; } CcExtra;
int cc_extras(int fd, const CcWorld *w, unsigned first, CcExtra *to, int most);
/* Those that begin in place n: CC_EXTRAS of them at most. */
int cc_extra(int fd, const CcWorld *w, unsigned n, CcExtra to[CC_EXTRAS]);
#define CC_BOOTHS	16
int cc_booth(unsigned place);		/* the number of the phone booth there, or -1 */
unsigned cc_booth_at(int n);

/*---- the beings file (flipper/tools/mkbeings.py) ------------------------*/
#define CCB_FRIEND	0x01		/* gives gifts or rest, never fights */
#define CCB_THIEF	0x02		/* a hit takes magic, then it runs */
#define CCB_MACHINE	0x04		/* electronics can be switched off */
#define CCB_NOFIGHT	0x08		/* cannot be beaten, only escaped */
#define CCB_BLIND	0x10		/* no favour keeps it off: a car */
#define CCB_TEMPER	0x20		/* has the temper pinned to its place, so
					 * its place is never CCG_CLEAR */
#define CCB_COMES	0x40		/* a cat or a person: comes up to Loti.  The
					 * others wait until he walks into them */

#define CCB_SPRINGS	0x80		/* waits, but now and then it comes too */

/* A car, a taxi, a robot: goes somewhere, two times of three. */
#define CC_DRIVES(flags)	((flags) & (CCB_MACHINE | CCB_BLIND))

/* The friends' numbers in the file. */
enum { CC_RAT = 8, CC_GULIK, CC_TURTLE, CC_CYBORG,
	CC_LUCE };			/* only by his piece: he has no weight */
#define CC_PAFNUCY	13		/* no die brings these two */
#define CC_WAGON	14
#define CC_UTOPIEC	15		/* out of the Vistula */
#define CC_LOST		16		/* and one who does not find it again */
/* Traffic with a word to say (lotitalk.c). */
enum { CC_COURIER = 17, CC_CARGO, CC_SEEKER, CC_WALKER };
enum { CC_SCOOTER = CC_WALKER + 1, CC_PATROL, CC_OFFICER, CC_HOTDOG, CC_FALAFEL };
#define CC_RIDES(n)	((n) >= CC_COURIER && (n) <= CC_FALAFEL)	/* have a word to say */
#define CC_CYCLES(n)	((n) >= CC_COURIER && (n) <= CC_WALKER)

typedef struct {
	char name[14];
	uint8_t where;			/* bit k: lives in places of kind k; 7: by the river */
	uint8_t flags;
	uint8_t hp, def, hit, die;	/* hit: added to d20; die: its damage */
	uint8_t weight;			/* how often it is met */
	uint8_t spare;
} CcBeing;

int cc_being(int fd, unsigned n, CcBeing *b);		/* 0: no such one */

/*---- the people file (flipper/tools/mkpeople.py), and whom he has met ----*/
/* Who somebody is: a poi, CCM_BEING and a number of the beings file, or one of
 * those who live inside a scene. */
#define CCM_BEING	256
enum { CCM_KNIGHT = 384, CCM_DUMMY, CCM_VALUTOR, CCM_MIREK, CCM_SPHINX, CCM_ALIEN,
	CCM_ZOGG, CCM_FARE, CCM_GONG, CCM_JAGNA, CCM_DEVIL, CCM_TUPTUS, CCM_SLOTH,
	CCM_BASIA, CCM_BOAR, CCM_CROW, CCM_BEAVER, CCM_HIPPO,	/* these as PR_TUPTUS on */
	CCM_WAMPIUR, CCM_SPACE, CCM_FOLK, CCM_HAUNT, CCM_LADLE, CCM_COOK, CCM_HOST, CCM_GRILL, CCM_WOK, CCM_EDURNE, CCM_NERD, CCM_SCHLEYER, CCM_ZAMENHOF, CCM_GODE, CCM_DIRECTOR, CCM_CAMERAMAN, CCM_END };
#define CC_NOBODY	255
#define CC_PEOPLE_AT	512		/* the first record; before it who is which */
/* The bits of those he has met, in the file of what the rats remember, far
 * behind the last rat: it goes with the game and to the phone. */
#define CC_MET_AT	2048
#define CC_MET		32
typedef struct {
	uint16_t picture[2];		/* a tile, or 0x8000 and a sprite; 0xFFFF none */
	char name[24], where[28];
	char story[200];		/* '|' parts the lines, five at most */
} CcPerson;

/*---- the folk file (flipper/tools/mkfolk.py): crowds and silences --------*/
/* A crowded place has a group of three who know each other, a silent one has
 * nobody at all, until Loti shouts there. */
#define CC_FOLK_AREA	32		/* places in the file */
#define CC_FOLK_LINES	5
#define CC_FOLK_STEPS	230		/* then the groups go on to other places */
enum { CCA_NOWHERE, CCA_CROWD, CCA_SILENT };
typedef struct {
	uint8_t crowds, silences, groups, spare;
	uint16_t place[CC_FOLK_AREA];
} CcFolkHead;
typedef struct {
	uint8_t look[3], spare;		/* tiles from V_FOLK on */
	char name[3][14];
} CcFolk;
typedef struct {
	uint8_t who;			/* 0 to 2 */
	char text[85];
} CcFolkLine;

/*---- the state: one file, two copies written in turn --------------------*/
/* The file begins with the two copies of the games of 1.0 to 1.2 (128 bytes),
 * then come those of 1.3 to 1.11 (256): read when they are the newest, and
 * never written again. */
/* What Loti has are pieces of the registry (piece.h): 1..40 skills, 41..64
 * clothes.  Numbers from 65 up belong to places and beings. */
#define CC_SKILLS	40
#define CC_HIDES	22		/* Unseen I, and II and III */
#define CC_RERUN	29		/* the scenes help these two */
#define CC_HOMING	30
#define CC_BELL		31
#define CC_BAG		64
#define CC_GIFTS	24		/* skills anybody may give; those above have one giver */
#define CC_SILENCE	25		/* Kory's: PE_FLY */
#define CC_STRENGTH	26		/* King Gong's: blows count twice, and so do steps */
#define CC_BREAK	27		/* Magister Kreda's: a fight ends, and nobody has won */
#define CC_THROW	28		/* Nike's: the first bad throw of a fight once more */
/* These change how the city treats Loti, for good and for bad, while they are among
 * the five in use (the pieces themselves do little). */
#define CC_NOST		32		/* Nostalgia: two presses for a step, nobody begins */
#define CC_HURRY	33		/* a step more in each; they run after him, and longer */
#define CC_MANNERS	34		/* no beast begins, but every person does */
#define CC_GLASS	35		/* spells for half, and blows hurt more */
#define CC_UNSEEN	36		/* nobody follows him, and no friend sees him */
/* Skills with practice (cc_practise), from here on five levels each. */
#define CC_PICKS	1		/* Lock picking I to III */
#define CC_DISCO	37		/* Disco moves: blows miss him, and he dances where others walk */
#define CC_CRAFT	38		/* Craft beer: nobody knows quite what it does */
#define CC_MORDOR	39		/* Mordor: he has sat through worse meetings than this fight */
#define CC_BARGAIN	40		/* Good Bargain: something comes back of whatever he pays */
#define CC_GLUTEN	45		/* Gluten allergy: fewer attack him; bread hurts */
#define CC_JUDO		46		/* Judo: a part of a blow goes back to who gave it */
#define CC_BOARMAN	47		/* the costume of a film, half man and half boar: his fist hurts by CC_TUSKS
				 * more, and a word of magic out of a snout costs one point more */
#define CC_TUSKS	2
#define CC_TUSKED(s)	((s)->worn[CC_USED] == CC_BOARMAN || (s)->worn[CC_USED + 1] == CC_BOARMAN || (s)->worn[CC_USED + 2] == CC_BOARMAN)
#define CC_CLOTHES(n)	((n) > CC_SKILLS && (n) != CC_GLUTEN && (n) != CC_JUDO)
#define CC_HAS_ON(s, k)	((s)->worn[0] == (k) || (s)->worn[1] == (k) || (s)->worn[2] == (k) || \
			 (s)->worn[3] == (k) || (s)->worn[4] == (k))
#define CC_HUDU		44		/* the straw doll: while it is worn CC_DOLL more magic at
					 * most, and a point back every ten steps */
#define CC_DOLL		10
#define CC_USED		5		/* skills in use at once */
#define CC_WORN		8		/* those, then three clothes */
enum { CCS_WALK, CCS_FIGHT, CCS_TALK, CCS_BAG, CCS_TALE, CCS_BAR,
	CCS_ROOM, CCS_JANUSZ, CCS_MAP, CCS_PIN, CCS_VALUTOR, CCS_HALL,
	CCS_LOCAL, CCS_CULTURE, CCS_CAB, CCS_LAB, CCS_PARL, CCS_SPHINX, CCS_PEOPLE,
	CCS_PLAN, CCS_HAUNT, CCS_BOOTH, CCS_MILK, CCS_MALL, CCS_PUB, CCS_QUESTS, CCS_SIGN, CCS_ARCADE, CCS_SNAIL, CCS_SCENES };	/* the
				 * next scene; each is a program of its own */
enum { CCT_START, CCT_APPLE, CCT_END, CCT_DOWN, CCT_VENOM,	/* what CCS_TALE tells */
	CCT_PARABLE };			/* and the next CC_PARABLES - 1 */
#define CC_PARABLES	5
#define CCT_STARS	(CCT_PARABLE + CC_PARABLES)	/* no page: he is back in the street, and says it there */
#define CCT_ZOOM	(CCT_STARS + 1)		/* no page either: lotiplan goes back to the map */
#define CCT_NEWS	(CCT_ZOOM + 2)		/* nor here: the walk asks lotiquests if there is something new */
#define CCT_MALL	(CCT_ZOOM + 1)		/* nor here: he takes the stairs between the vault and lotimall */
#define CCR_RIDDLE	0x1F		/* which one the Sphinx has asked, from 1; 0: none yet */
#define CCR_ORANGE	0x20		/* Loti has the crystal orange; it weighs nothing */
#define CCR_OVER	0x40		/* he has answered */
#define CCR_PITA	0x80		/* and has not eaten the bread yet */
#define CCK_JOHN	0x01		/* met Bat John */
#define CCK_POKED	0x02		/* and poked him */
#define CCK_BARBARA	0x04		/* met his wife */
#define CCK_ALLY	0x08		/* Luce Brie deals with the next person */
#define CCK_BISON	0x10		/* has seen the four in the mud */
#define CCK_CAMERA	0x20		/* Bat-Matti has asked for the bat camera */
#define CCK_PHOTO	0x40		/* and got it: the family has its picture */
#define CCK_VALENTINE	0x80		/* Loti has one, for the 7th of March */
#define CCQ_APPLE	0x01		/* carries the golden apple */
#define CCQ_DONE	0x02		/* the worm has moved in */
#define CCQ_DIPLOMA	0x04		/* the side quest: past the knight */
#define CCQ_GUM		0x08		/* has the glowing gum */
#define CCQ_FOX		0x10		/* the fox has it, and has spoken */
#define CCQ_BISON	0x20		/* four bison are out of the mud */

/* A part (0 to 3) that the hipster has got: how many. */
#define CCH_GONE	32
#define CCH_HAS(h, i)	((i) ? (h) >> ((i) + 1) & 1 : (h) & 3)

/* The hipster's reactor: the President's, what lies under the hipster's own
 * feet, or an engineering thesis of 1974, which hums. */
enum { CCE_PALACE, CCE_FEET, CCE_THESIS };
/* How much of the snowman is gone, 0 to CC_MELTS: one more in 5 times 23 steps. */
#define CC_THAW(s)	((uint16_t) ((s)->steps / 23 + 1))
#define CC_MELTED(s)	(!(s)->snow ? 0 : (s)->shade ? (s)->shade - 1 : (uint16_t) (CC_THAW(s) - (s)->snow) / 5 > CC_MELTS ? \
			 CC_MELTS : (uint16_t) (CC_THAW(s) - (s)->snow) / 5)
#define CCU_MOOSE	0x01		/* in tour: Loti has seen it */
#define CCU_FED		0x02		/* it has the lettuce, and is calm */
#define CCU_BOLD	0x04		/* or Johnny has been there, and it is gone */
#define CCU_SPIKE	0x08		/* carries the rail spike */
#define CCU_THORN	0x10		/* the thorn of the Cactus */
#define CCU_CARD	0x20		/* Sindbad's card */
#define CCU_SAFE	0x80		/* the safe under the Palace of Culture is empty */
#define CCU_SECRET	0x40		/* and, no tourist: Irek has told him of the tram */
#define CCX_BLIP	0x01		/* in cab: Loti knows that there is a remote */
#define CCX_REMOTE	0x02		/* and has it */
#define CCX_CRYSTAL	0x04		/* carries the Zogg Crystal */
#define CCX_FUEL	0x08		/* it is in the cab, which flies */
#define CCX_OPEN	0x10		/* he has been inside */
#define CCX_WHEEL	0x20		/* Zogg is back at his */
enum { CCO_NEW, CCO_INDEX, CCO_SIGNED, CCO_GROWN };	/* zogg: Loti has his index, it is
					 * signed, and he has given the crystal */
#define CCW_EARS	0x01		/* in weather: Loti's ears are full of rain */
#define CCW_XMAS	0x02		/* Christmas has given back what he left behind */
#define CCW_MADE	0x04		/* the one umbrella is made */
#define CCW_HAS		0x08		/* and Loti carries it */
#define CCW_LITMUS	0x10		/* or Mr Litmus has it */
#define CCW_NOBODY	0x20		/* or nobody, in the shelter */
#define CCW_RAIN	0x40		/* he has heard how it rained */
#define CCY_OUT	0x01		/* in george: he has run after the crystal */
#define CCY_LAB	0x02		/* the lock is open for good */
#define CCY_BLASTER	0x04		/* Loti has the Funky Blaster */
#define CCY_DEVICE	0x08		/* and the Doomsday Device */
#define CCY_DOOM	0x10		/* which has gone off */
#define CCY_GUILT	0x20		/* he has heard what the guard is sorry for */
#define CCY_FORGIVEN	0x40		/* and that nobody minds */
#define CCY_LED	0x80		/* people have thrown coins at a dance */
#define CCN_DOWN	0x01		/* in school: a rat has carried Loti home */
#define CCN_LESSON	0x02		/* Kreda has given his only lesson */
#define CCN_CHEAT	0x04		/* Nike knows of the index he had signed for a friend */
#define CCN_WON		0x08		/* and has won, once */
#define CCP_STATE	0x03		/* in house: how far the Animal Parliament is, 0 or */
#define CCP_QUORUM	1		/* Loti is the fifth member, */
#define CCP_TABLED	2		/* his loaf is on the table, */
#define CCP_FLOOR	3		/* he has the floor, and understands animals */
#define CCP_AYE		0x04		/* he nodded for it */
#define CCP_CEILING	0x08		/* and told the usher that there is a ceiling */
#define CC_HEARS(s)	(((s)->house & CCP_STATE) == CCP_FLOOR)
#define CCA_HAS		0x01		/* in acts: Loti carries them to the President */
#define CCA_SIGNED	0x02		/* and back */
#define CCA_LAW		0x04		/* they are in force: crumbs are free */
#define CCB_BOX		0x01		/* in box: Loti carries Edek's box, the only one; */
#define CCB_EDEK	0x02		/* it went back to him, */
#define CCB_OLA		0x04		/* to her, who opened it, */
#define CCB_RPT		0x08		/* on television; */
#define CCB_TAKERS	(CCB_EDEK | CCB_OLA | CCB_RPT)
#define CCB_NOTE	0x10		/* he has a footnote, */
#define CCB_LODZ	0x20		/* a ticket to Lodz, */
#define CCB_FEATHER	0x40		/* the famous feather, */
#define CCB_NUT		0x80		/* a doughnut */
#define CCT_TURNS	0x01		/* in told: that the Earth turns, for Copernicus */
#define CCT_WANDA	0x02		/* she would like to know the weather, */
#define CCT_SKY		0x04		/* and Krysia has looked */
#define CCT_PAWEL	0x08		/* he looks for the pigeon, */
#define CCT_FAMOUS	0x10		/* and has her feather */
#define CCT_DARK	0x20		/* Lena's lamp is out */
#define CCT_BENCH	0x40		/* Bartosh has spoken of his bench */
#define CCT_REPORTED	0x80		/* and Copernicus knows that it turns */
#define CCM_MET		0x01		/* in bear: Loti has met him, */
#define CCM_HOME	0x02		/* he is on his way to Lodz, */
#define CCM_NIGHT	0x04		/* but says good night first; */
#define CCM_TRAM	0x08		/* he sits in the broken tram; */
#define CCM_ASKED	0x10		/* was asked about it, */
#define CCM_FED		0x20		/* has a doughnut; */
#define CCM_RADIO	0x40		/* the radio has seen him */
#define CC_BEAR_IN(s)	(((s)->bear & (CCM_HOME | CCM_NIGHT)) != CCM_HOME)	/* he is in Warsaw */
#define CCG_SLEPT	1		/* in angel: Loti has told Mr Angel that he overslept, */
#define CCG_NOSTALGIA	2		/* or that he misses his home: two steps for one, and
					 * nobody comes up to him */
#define CC_CHASE	4		/* in hunt: three places on, and then it gives up */
#define CC_BEHIND	0xFF		/* in hunt_at: it is not in this place yet */
/* The word about Loti (way): nothing in it is ever taken back, so there is no
 * loop.  0: nothing yet, 1: he has it, 2: he told one of two, 3: said whether it
 * is about him, 4: it has come to one of five ends. */
#define CC_STAGE(s)	((s)->way & 7)
#define CC_TOLD(s)	((s)->way >> 3 & 3)	/* whom: Jola, Zygmunt, Leokadia, Felek */
#define CCV_ME		0x20
#define CC_OPENER(s)	((s)->cast % 3)
#define CC_TALKER(s)	((s)->cast >> 3 & 1)	/* Jola or Zygmunt */
#define CC_WITNESS(s)	((s)->cast >> 4 & 1)
#define CC_MAY_TELL(s, k)	((k) < 2 ? (k) == CC_TALKER(s) : ((k) == 2) == ((s)->angel == CCG_NOSTALGIA))
#define CC_FATE(s)	((s)->way & CCV_ME ? CC_TOLD(s) < 2 ? 1 : CC_TOLD(s) + 1 : CC_TOLD(s) < 3 ? 2 : 5)
#define CC_END(s)	(CC_STAGE(s) == 4 ? CC_FATE(s) : 0)
/* The same, told by the bits (pieces.c). */
#define CC_IS_FACT(s)	(((s)->way & 0x37) == (4 | CCV_ME))
#define CC_IS_LEGEND(s)	(((s)->way & 0x3F) == (4 | 2 << 3 | CCV_ME))
#define CC_IS_DENIAL(s)	(((s)->way & 0x27) == 4 && ((s)->way & 0x18) != 0x18)
#define CC_IS_JOKE(s)	(((s)->way & 0x3F) == (4 | 3 << 3 | CCV_ME))
enum { CCE_FACT = 1, CCE_DENIAL, CCE_LEGEND, CCE_JOKE, CCE_SECRET };
#define CC_HIDDEN	0x80
/* The needle case (home), as the word about Loti: nothing comes back.  2 and what
 * follows is Celina's way, 6 and what follows Wiesia's; four ends. */
enum { CCO_NOT, CCO_CASE, CCO_PRESSED, CCO_OPEN, CCO_BARREL, CCO_BOTTLE, CCO_STILL, CCO_LETTER, CCO_DRAWER };
#define CCO_NOST	0x10		/* Wiesia gave it back to one who misses home */
#define CC_POST(s)	((s)->cast >> 6 & 1)	/* Olentzero or the lamia */
#define CC_HOMED(s)	((s)->home & 15)
#define CC_CIDERS	5
/* Three stories, each a stage that only grows (their tables: docs/manual/games.md
 * tells the ends).  Nothing is taken back, and who has lost his part is gone. */
enum { CCT_COURT, CCT_SUMMONS, CCT_BOOK, CCT_WALLET, CCT_SIGNED,
	CCT_ADJOURNED, CCT_ALOUD, CCT_CELL, CCT_GIVING, CCT_ROSE };
enum { CCH_HOUR, CCH_BELL, CCH_HONEY, CCH_HUSH,
	CCH_HUNG, CCH_BONG, CCH_STAR, CCH_BED, CCH_BED2, CCH_QUIET };
enum { CCX_WELL, CCX_SCRIPT, CCX_DROPS, CCX_OILED, CCX_ROLLS, CCX_OUTLET, CCX_TAKEN, CCX_MAYBE };
/* The beat too many (tick), as the three above: from one stage only to a later one. */
enum { CCT_LOST, CCT_BEATS, CCT_MINUTE, CCT_LANTERN, CCT_CHALK, CCT_HURRY, CCT_MANNERS, CCT_GLASS, CCT_UNSEEN };
#define CC_TICK(s)	((s)->tick & 15)
#define CC_HOLDER(s)	((s)->tick >> 4)
#define CC_OFFBEAT(s)	((s)->cast / 9 % 3)	/* who of the three is not in this game */
#define CC_COUNTS(s, k)	(CC_TICK(s) < CCT_MINUTE ? CC_OFFBEAT(s) != (k) : CC_HOLDER(s) == (k) + 1)
/* The four: the stages that have them, 1 << stage. */
#define CC_AWAITS(k)	((k) == 0 ? 0x024 : (k) == 1 ? 0x04C : (k) == 2 ? 0x098 : 0x110)
#define CC_ROUND115(s)	((uint8_t) ((s)->steps / 115))
#define CC_FIFTH(s)	((s)->steps / 23 % 5 == 0)	/* a stretch in five, one in each 115 */
/* Which of the stages have him: a bit for each. */
#define CC_IN(set, stage)	((set) >> (stage) & 1)
#define CC_JUDGED	0x1FF
#define CC_LAWYED	0x077
#define CC_JAILED	0x19B
#define CC_LIBGED	0x066
#define CC_THIEVED	0x10A
#define CC_BONGED	0x1FF
#define CC_BEEKED	0x0F7
#define CC_QUIETED	0x30B
#define CC_GAZED	0x0E4
#define CC_CHEMED	0x08F
#define CC_BAKED	0x093
#define CC_SOULED	0x0E3
#define CC_ROBOTED	0x004
#define CC_MISSING(s)	((s)->cast / 3 % 3)	/* no tailor, no chemist or no baker */
#define CC_GUSTAW(s)	((s)->cast >> 2 & 1)	/* he, or the pike */
#define CCA_WAGES	0x01		/* in alone: Loti's shadow has paid, */
#define CCA_CHAIR	0x02		/* lot 23 is sold, */
#define CCA_LAST	0x04		/* and the Last One has paid */
#define CCA_MARCH	0x08		/* Bierut's devil went to the May Day march, into the sun */
#define CC_PLANK_IN	2136		/* the places of CC_BRIDGE, on this bank */
#define CC_PLANK_OUT	2314		/* and in Praga */
#define CCJ_PASS	0x01		/* in yard: Loti has heard the agent's password, */
#define CCJ_SIGN	0x02		/* and Krysia has told him the rest; */
#define CCJ_FUNDS	0x04		/* the agent has paid; */
#define CCJ_TROPHY	0x08		/* the famous feather went to Gerald: no Pawel now */
#define CCJ_MET1	0x01		/* in bikes: Loti has met the courier; */
#define CCJ_MET2	0x02		/* << 1: the family, << 2: the seeker, << 3: the walker */
#define CCJ_BACK	0x10		/* the next cyclist is the seeker again */
#define CCJ_BELL	0x20		/* the walker has given his bell, */
#define CCJ_RUNG	0x40		/* and said what it does */
#define CC_TWOWAY(s)	((s)->cast >> 7 & 1)	/* the goat or the agent */
#define CC_STRETCH(s)	((uint8_t) ((s)->steps / 23 | 0x80))	/* never 0 */
/* The bulb of the bicycle by the river: he has it, or the hipster has. */
#define CC_LAMPLESS(s)	((s)->pack[CCI_BULB] || (s)->hipster & 8)
#define CC_PLUMB_IN	390		/* the places of CC_PLUMB, on this bank */
#define CC_PLUMB_OUT	2795		/* and in Praga */
#define CC_DOWNHILL	1770		/* in Solec: there the Fiat stops */
#define CC_TAILOR	195		/* the place of CC_IGN: there the rat takes him */
#define CC_SLAB_AT(k)	((k) == 0 ? 1388 : (k) == 1 ? 1947 : 272)	/* the places of CC_SLAB, */
#define CC_PAF_AT(k)	((k) ? 863 : 347)	/* and of CC_PAF */
#define CC_PAF_AWAY(s)	((s)->paf && (uint16_t) ((s)->paf - (uint16_t) (s)->steps) - 1U < 0x7FFF)
/* A mark of the steps, so that 0 is never, and how long ago it was. */
#define CC_NOW(s)	((uint16_t) ((uint16_t) ((s)->steps + 1) ? (s)->steps + 1 : 1))
#define CC_SINCE(s, m)	((m) ? (uint16_t) ((s)->steps + 1 - (m)) : 0xFFFFU)
#define CC_LATER	115
/* What the pigeon number n says: how it begins, and then the next piece of
 * gossip, only useful ones while the bread lasts.  loti_say puts the two together. */
#define CC_OPENS	12
#define CC_GOSSIP	55
#define CC_FACTS	40		/* the first 35, and the last five */
#define CC_PAIR		0x8000U
/* Who lives round here: one of twenty, four of each look; the game draws them anew. */
#define CC_WHO(s)	(((s)->place * 7U + (s)->cast) % 20)
/* The 25 letter boxes stand where nobody lives, so that no walk is without an aim
 * (mkworld.py, BOXES): 0 to 14 on the left bank, then Praga.  Each has one letter
 * for another on its own bank; the game draws how far it is along the round. */
#define CC_BOXES	25
#define CC_BOXES_L	15
#define CC_BOX_AT(n)	(\
	(n) == 0 ? 259 : (n) == 1 ? 1219 : (n) == 2 ? 1139 : (n) == 3 ? 1515 : (n) == 4 ? 1646 : \
	(n) == 5 ? 2108 : (n) == 6 ? 1571 : (n) == 7 ? 1537 : (n) == 8 ? 608 : (n) == 9 ? 996 : \
	(n) == 10 ? 474 : (n) == 11 ? 103 : (n) == 12 ? 160 : (n) == 13 ? 52 : (n) == 14 ? 163 : \
	(n) == 15 ? 2211 : (n) == 16 ? 2468 : (n) == 17 ? 2613 : (n) == 18 ? 2667 : (n) == 19 ? 2737 : \
	(n) == 20 ? 2697 : (n) == 21 ? 2409 : (n) == 22 ? 2385 : (n) == 23 ? 2275 : 2182)
#define CC_BOX_HOP(s, all)	(((s)->cast & 6) == 0 ? 1 : ((s)->cast & 6) == 2 ? 2 : ((s)->cast & 6) == 4 ? (all) - 1 : (all) - 2)
#define CC_BOX_NEXT(s, n)	((n) < CC_BOXES_L ? ((n) + CC_BOX_HOP(s, CC_BOXES_L)) % CC_BOXES_L : \
	CC_BOXES_L + ((n) - CC_BOXES_L + CC_BOX_HOP(s, CC_BOXES - CC_BOXES_L)) % (CC_BOXES - CC_BOXES_L))
#define CCL_BOX		0x1F		/* in letter: the box it is for, + 1; 0: he has none */
#define CCL_KEPT	0x40		/* the silence (folk.txt): he has kept it, */
#define CCL_SHOUTED	0x80		/* or it is over; one of the two, once a game */
#define CCL_LETTER	0x3F		/* 0: no letter */
#define CCK_DEAF	0x80		/* in radek: he has a pebble in each ear, */
#define CCK_COUNCIL	0x40		/* or he has met his neighbour; one of the two */
#define CCK_STEPS	0x1F		/* so long Loti knows nothing of others: nobody
					 * comes up to him, and he sees no pebbles */
#define CCK_ART		23
#define CCG_BOOK	0x01		/* in haunt: Loti has Capital, with a number in it, */
#define CCG_PISTOL	0x02		/* and what the number was for; it is flat, */
#define CCG_DRILL	0x04		/* but the drill's battery fits, */
#define CCG_VOTE	0x08		/* and that of one of the five clocks */
#define CCG_SHOTS	0x70		/* left in it */
#define CC_SHOTS(s)	((s)->haunt >> 4 & 7)
#define CC_FLAT(s)	((s)->haunt & CCG_PISTOL && !CC_SHOTS(s))	/* it wants a battery */
#define CC_ZAP		10		/* what a shot takes */
#define CC_CODE(s)	(((s)->cast * 397U + 523U) % 1000U)	/* the three wheels, in this game */
#define CCL_READ	0x20		/* he has read it */
#define CCL_COUNT	0x07		/* in posted: letters delivered, up to 5 */
#define CCL_PRIED	0x08		/* he has opened one, before the fifth */
#define CCL_POSTMAN	0x10		/* five, and none opened: the tube takes him too */
#define CCL_READER	0x20		/* five, and he knows too much: they pay him */
#define CCL_TOLD	0x40		/* also here: he has told the patrol where the scooters went, */
#define CCL_LIED	0x80		/* or the other way; one of the two, once a game */
/* There are 25 pigeons, and in 115 steps each has flown on to other places. */
#define CC_BIRDS	25
#define CC_BIRD(s)	((unsigned) ((s)->place * 7U + (s)->cast + (s)->steps / 115 * 3U) % CC_BIRDS)
#define CC_COO(s, n)	((uint16_t) (CC_PAIR | (n) % CC_OPENS << 8 | (CC_SINCE(s, (s)->fed) < CC_LATER ? \
			 ((s)->facts = (uint8_t) (((s)->facts + 23) % CC_FACTS), \
			  (s)->facts < 35 ? (s)->facts : (s)->facts + 15) : \
			 ((s)->gossip = (uint8_t) (((s)->gossip + 23) % CC_GOSSIP)))))
#define CC_PAID		4		/* in fare; below: lines the passenger has said */
#define CC_FARES	5		/* tram tickets at once */
#define CCR_ORDER	5		/* in errand: the Admiral's, for one of the four */
#define CCR_OUT		0x40		/* in ring: he has given it */
#define CCR_CLOSED	0x80		/* whoever began has what he waited for */
#define CC_GIVEN	3		/* in comb */
#define CC_TORCH	0x80		/* in torch */

/* What Loti carries and does not use by himself.  Of what is found and bought
 * again and again he has CC_FEW of a kind; what somebody waits for takes no room. */
#define CC_FEW		5
#define CC_BOTTLE	19		/* a place with a crate of amarena; and the one that lies */
enum { CCI_WINE, CCI_BEER, CCI_BREAD, CCI_WINCH, CCI_CAMERA,
	CCI_CLIP, CCI_WIRE, CCI_BULB, CCI_REACTOR,	/* for the hipster */
	CCI_DANDELION, CCI_SPADE,
	CCI_JAR, CCI_FORM, CCI_KEY, CCI_MEGAPHONE, CCI_PASSPORT,	/* trades.txt */
	CCI_KINDS };	/* add at the end; pack has room for 16, so it is full */
#define CC_PLAIN	(1U << CCI_WINE | 1U << CCI_BEER | 1U << CCI_BREAD | 1U << CCI_DANDELION)
#define CC_FITS(s, i)	((s)->pack[i] < (CC_PLAIN >> (i) & 1 ? CC_FEW : 99))
/* One in: 1, or 0 when there is no room.  One out: 1, or 0 when he has none.
 * Macros, for the pieces have no calls. */
#define CC_PUT(s, i)	(CC_FITS(s, i) ? ((s)->pack[i]++, (s)->packed++, 1) : 0)
#define CC_TAKE(s, i)	((s)->pack[i] ? ((s)->pack[i]--, (s)->packed--, 1) : 0)

/* The buildings that move: a shop with magic junk, the Rolling Stone and the Flying
 * Dutchman.  Each stands in some street, and in another one after a visit (view.h).
 * And the last kiosk of Warsaw, which came after them: CC_ROAM(s, i) is where number i is. */
#define CC_ROAMS	4
#define CC_ROAMED	3		/* so many are in roams, the others in later */
#define CC_ROAM(s, i)	(*((i) < CC_ROAMED ? &(s)->roams[i] : &(s)->later[(i) - CC_ROAMED]))

typedef struct {
	uint32_t magic;			/* CC_MAGIC */
	uint32_t turn;			/* the newer copy has the higher one */
	uint32_t seed;			/* the dice */
	uint32_t steps;
	uint16_t place, from;		/* from: where to flee to */
	uint8_t hp, hpmax, mp, mpmax;
	uint8_t scene, being, quest, foe_hp;
	uint8_t worn[CC_WORN];		/* 0: nothing, else the piece's number */
	uint8_t bag[CC_BAG / 8];	/* bit n - 1: owns piece n */
	uint8_t favour, favour_left;	/* a cockroach's: CCF_, steps to go */
	uint16_t guliks;		/* cockroaches met; all are Gulik */
	uint8_t wins;			/* every fifth makes Loti tougher */
	uint8_t tale;			/* CCT_ */
	uint8_t hx, hy;			/* where he stands in the place (view.h) */
	uint8_t fate;			/* bit 0: which of the two sirens is kind;
					 * bits 1-3: the parable that comes next */
	uint8_t immortal;		/* turns and steps it still lasts */
	uint8_t venom;			/* 0: none, else steps since the kiss, + 1 */
	uint8_t ward;			/* a rat's charm: venom will not kill */
	uint8_t lies;			/* a bottle of amarena in this place: its cell,
					 * view_lies.  In games of 1.2: the wine, now in pack */
	uint8_t coins;			/* gold ones, for work at the Bat Pit */
	uint8_t tipsy;			/* CC_SIP a bottle, one less each step */
	uint8_t known;			/* CCK_: what the guests tell each other */
	/* So far as games of 1.0 to 1.2 have it, CC_OLD bytes and their sum. */
	uint8_t packed;			/* things in pack, all together */
	uint8_t pack[16];		/* how many of each CCI_ */
	uint8_t dollars;		/* Canadian ones, from the Cantore Valutor */
	uint16_t pebbles;		/* found so far: no limit, and no room in pack */
	uint8_t calm;			/* Sebastian has his dollar */
	uint8_t tram;			/* it has broken down */
	uint8_t janusz;			/* Loti may go in: he has paid */
	uint8_t tips;			/* of Mirek Zacier's, heard so far */
	uint8_t kebab;			/* Mirek has eaten one on Loti */
	uint8_t hipster;		/* parts he has: clips * 1, wire 4,
					 * bulb 8, reactor 16; 32: gone */
	uint8_t potato;			/* the Order of the Potato: nothing in
					 * this version gives it (0) */
	uint8_t comb;			/* 1: Loti has it, 2: and has played it,
					 * CC_GIVEN: it is Zbyszek's now */
	uint8_t tune[2];		/* steps when he last did, low byte first */
	uint8_t torch;			/* CC_TORCH: Loti has it; bit k: grate
					 * k (0 to 4) is cut */
	uint8_t trumpet;		/* the mole's: Loti has it */
	uint8_t joy;			/* points of Joy, Merry Romek's gift: CC_COST */
	uint8_t mapped;			/* the way to the apple was shown on the map */
	uint8_t list;			/* the caretaker's: CCL_, and bit k: signed by
					 * guest k of trades.txt */
	uint8_t absurd;			/* 0 to CC_SCALE: others let Loti pass */
	uint8_t formal;			/* 0 to CC_SCALE: softer falls, and no Joy */
	uint8_t gaze;			/* when the apple last saw the passport */
	uint8_t straw;			/* CCZ_, and steps until it burns out */
	uint8_t pierog;			/* 1: Loti has the golden one, 2: ate it */
	uint8_t best[2];		/* at pinball, in tens, low byte first */
	uint8_t round;			/* CCO_ */
	uint8_t capped;			/* low byte of steps when the cap last clinked */
	uint8_t stamped[2];		/* bit k: thing k has been under review */
	uint8_t frozen;			/* the thing that is now, + 1 */
	uint8_t curious;		/* 0 to CC_SCALE: more pebbles */
	uint8_t sparks;			/* for the forge: earned, and * 16 brought */
	uint8_t reactor;		/* CCE_: which one he carries */
	uint8_t flower;			/* one for the king of the street */
	uint8_t lettuce;		/* one that no tortoise should eat */
	uint8_t errand;			/* the ring's thing in hand: what its k-th gives,
					 * or CCR_ORDER */
	uint8_t ring;			/* CCR_: who began it, and is it closed */
	uint16_t snow;			/* when Loti met the snowman: steps / 23 + 1 */
	uint8_t tour;			/* the tourists: CCU_ */
	uint8_t radek;			/* CCK_: Lemming Radek, and what he teaches */
	uint8_t radek_at;		/* CC_ROUND115 when his council last paid */
	uint8_t haunt;			/* CCG_: the book under the bed, and what it leads to */
	uint8_t booths[2];		/* a bit for each phone booth he has been in */
	uint8_t hunt_far;		/* what hunt_at has no room for: 1: hx + 16, 2: hy + 16,
					 * 4: it is not CC_BEHIND.  The rest is 0, for what comes
					 * next: new fields must take 0 for an answer, as older
					 * saved games go on */
	uint8_t stands;			/* being waits in this place: its cell, view_spot */
	/* So far as games of 1.3 to 1.11 have it, CC_MID bytes and their sum. */
	uint8_t zogg;			/* CCO_ */
	uint8_t fare;			/* the passenger: CC_PAID */
	uint8_t cab;			/* CCX_ */
	uint8_t tickets;		/* for the tram */
	uint16_t remote;		/* the sewer where it lies, another in each game;
					 * 0: not hidden yet (cc_hide) */
	uint16_t funk;			/* the steps when the blaster was used, and 1; 0: never */
	uint8_t weather;		/* CCW_ */
	uint8_t left;			/* the last thing left behind: its CCI_ and 1 */
	uint8_t shade;			/* the snowman has the umbrella: CC_MELTED then, and 1 */
	uint8_t george;			/* CCY_ */
	uint8_t lock;			/* his: labcore.h */
	uint8_t school;			/* CCN_ */
	uint16_t fed;			/* when a pigeon had bread: CC_NOW */
	uint16_t speech;		/* and when the hippo gave his speech */
	uint8_t house;			/* CCP_ */
	uint8_t heard[4];		/* lines of the eight in it: parlcore.c */
	uint8_t gossip, facts;		/* CC_COO */
	uint8_t crumbs;			/* pigeons thanked (0 to 4), and * 8 sent him on (0 to 2) */
	uint8_t acts;			/* CCA_ */
	uint8_t box;			/* CCB_ */
	uint16_t still;			/* when Wanda promised no wind */
	uint8_t told;			/* CCT_ */
	uint8_t bear;			/* CCM_ */
	uint8_t angel;			/* CCG_ */
	uint8_t hunt;			/* being runs after Loti: places to go, + 1 */
	uint8_t hunt_at;		/* where it is, as hx + 16 * hy, or CC_BEHIND: cc_hunt_at */
	uint8_t cast;			/* who is in this game, drawn once: CC_OPENER */
	uint16_t paf;			/* the step when Pafnucy is back; 0: he is there */
	uint8_t way;			/* CCV_: the word about Loti */
	uint8_t wampiurs;		/* here now, 1 to 3; CC_HIDDEN: they do not see him */
	uint8_t euros;			/* the grant, in coins: only the Cantore Valutor takes them */
	uint8_t empties;		/* beer bottles, empty: CC_FEW, but older games have more */
	uint8_t home;			/* CCH_: the needle case from Lerga */
	uint8_t home_at;		/* when home gave last: steps / 115 or / 23 */
	uint8_t cider;			/* bottles of it, at most CC_CIDERS */
	uint8_t yard;			/* CCJ_ */
	uint8_t bikes;			/* CCJ_MET1 and so on */
	uint8_t bike_at;		/* CC_STRETCH when a cyclist gave a pebble */
	uint8_t sphinx;			/* CCR_: the riddle of this game */
	uint8_t court, court_at;	/* a stage of the court, and steps / 115 when it last paid */
	uint8_t hour, hour_at;		/* the same of who tells the hour, */
	uint8_t cure, cure_at;		/* and of the prescription */
	uint8_t loan;			/* 0x80: five pebbles are out, since steps / 115 */
	uint8_t alone;			/* CCA_WAGES and so on */
	uint8_t birds[4];		/* which of the 25 pigeons have seen Loti, */
	uint8_t bird;			/* and who last, + 1 */
	uint8_t letter, posted;		/* CCL_: the letter he carries, and how he has done */
	/* So far as games of 1.12 to 1.42 have it, CC_LATE bytes and their sum. */
	uint8_t uses[16];		/* how often each spell (SP_) has worked: cc_level */
	uint16_t hits;			/* strikes that landed: cc_fists */
	uint8_t legs;			/* how often steps have made him tougher: cc_legs */
	uint8_t flasks;			/* of the liquid that teaches: cc_learn */
	uint16_t learnt;		/* bit SP_: a spell he was not born with */
	uint8_t attack, guard;		/* the two in use: SP_ + 1; 0: what he was born with */
	uint8_t sort;			/* what lies here: CCB_AMARENA and so on */
	uint8_t soy;			/* bars of it, */
	uint8_t dinners;		/* and dinners in jars: each is all his life */
	uint8_t spoon;			/* where he has had his first word: 1 the milk bar,
					 * 2 the ramen, 4 the Tipsy Cherry */
	uint8_t trucks;			/* CCV_ */
	uint8_t hot;			/* CC_HEAT */
	uint8_t called;			/* what the player is called (namecore.h); 0: Loti, as all were before 1.66 */
	uint8_t pubs;			/* CCU_ */
	/* So far as games of 1.43 to 1.52 have it, CC_THEN bytes and their sum. */
	uint16_t roams[CC_ROAMED];	/* where each building that moves is now; 0: not drawn yet */
	uint8_t slice;			/* whose side he took: CCS_SUN, CCS_PLAIN, or 0 */
	uint8_t dined;			/* CCD_PEA */
	uint8_t mused;			/* what he says when he finds a bottle: the next of
					 * CC_MUSES, and * 16 the next for an empty one */
	uint8_t paper;			/* the page of it that comes next, of CC_PAGES */
	uint16_t later[CC_ROAMS - CC_ROAMED];
	uint8_t smokes;			/* CCZ_PACKET and so on */
	uint8_t wares;			/* CCW_BIRCH and so on */
	uint16_t follow;		/* the active quest (quests.txt), or CC_TOWARDS and a
					 * person of people.txt; 0: none */
	uint8_t nerd;			/* CC_NERD, CC_ALFRED and CC_HOPER */
	uint8_t shoes;			/* CC_SHOES and CC_SHOD */
	uint8_t ask;			/* 1: something may have begun: lotiquests looks; 2: it has,
					 * and could not write the way down */
	uint8_t news[7];		/* a bit for each quest that he has been told of */
	uint8_t once;			/* CC_ONCE_: what stays true when the thing is gone */
	uint8_t tick;			/* CC_TICK, and * 16 who of the three has it, + 1 */
	uint8_t scale;			/* 1: uses[] is written as cc_uses() reads it, since 1.60 */
	uint8_t room[3];		/* 0: for new fields, without another layout */
	/* So far as games of 1.53 to 1.60 have it, CC_FIVE bytes and their sum. */
	uint8_t craft[8];		/* practice in the skills of CCP_, written as uses[] */
	uint8_t opened[2];		/* a bit for each lock whose thing is taken */
	uint8_t change;			/* hundredths of a coin that Good Bargain owes him */
	uint8_t brew;			/* bottles of his own beer, CC_FEW at most */
	uint8_t ate;			/* 1: something with gluten; loti.c deals with it at once */
	uint8_t grown;			/* CCP_ and 1: it is at a new level, and he has not been told */
	uint16_t toys;			/* a bit for each toy of Snail's, CCT_; CC_TOY_BROKEN */
	uint16_t odd;			/* and for each thing of the Cheap Laugh, CCL_ */
	uint8_t face;			/* the false moustache: CC_MASKED and who has met him in it */
	uint8_t said;			/* CCL_TOLD or CCL_LIED of the other face: cc_mask() */
	uint8_t dojo;			/* the lesson of the white dojo, CCJ_ */
	uint8_t duel;			/* of the languages, CCDU_ */
	uint8_t film;			/* BoarMan, CCFM_ */
	uint8_t spare2[1];		/* 0, as in room */
	uint32_t sum;			/* of everything above */
} CcState;

/* Who runs after Loti: is it in this place, and where, in half tiles? */
#define CC_HUNTS(s)	((s)->hunt && ((s)->hunt_at != CC_BEHIND || (s)->hunt_far & 4))
#define CC_HUNT_X(s)	(((s)->hunt_at & 15) | ((s)->hunt_far & 1) << 4)
#define CC_HUNT_Y(s)	((s)->hunt_at >> 4 | ((s)->hunt_far & 2) << 3)
void cc_hunt_at(CcState *s, int hx, int hy);	/* hx below 0: it is behind him */
#define CC_TOWARDS	256
/* The nerd in the Bat Pit: his coin is in the table of the Pinball Museum, and Loti plays
 * for it, 1 to CCN_TOLD - 1 for the games lost so far and one more. */
enum { CCN_COIN = 1, CCN_TOLD = CCN_COIN + 3, CCN_LOST };
#define CC_NERD(s)	((s)->nerd & 7)
void cc_nerd(CcState *s, int stage);
/* The snake of the advertising columns: read of, found, and written about. */
enum { CCA_READ = 1, CCA_FOUND, CCA_WRITTEN };
#define CC_ALFRED(s)	((s)->nerd >> 4 & 3)
void cc_alfred(CcState *s, int stage);
#define CC_FINDER	5		/* the reward, in gold coins */
#define CC_HOPER	0x40		/* in nerd: he has been in Grasshoper, where there is always work */
#define CC_GRASSHOPER	1773		/* its place */
#define CC_ARCADE	1083		/* the Arcade Museum, and a telephone beside it (lotiarcade.c) */
/* In once, for the quests: the thing itself may be used up or given away. */
#define CC_ONCE_PASS	0x01		/* he has had the mossy passport */
#define CC_ONCE_SHOT	0x02		/* and a battery in the pistol; */
#define CC_ONCE_LEGEND	0x04		/* Ryszard has told him of the last kiosk, */
#define CC_ONCE_RULE	0x08		/* and the old guard how the lock thinks */
#define CC_ONCE_PONG	0x10		/* he has won at Pong (arcadecore.h) */
/* The chess knight wants a horseshoe.  He gives Loti CC_SHOE_MONEY; the shop sells
 * four, a coin each; he has one foot.  Each of the others is for luck: whatever Loti
 * tries in a fight lands one face of the die sooner. */
enum { CCK_WANTS = 1, CCK_BOUGHT, CCK_SHOD };
#define CC_SHOES(s)	((s)->shoes & 7)
#define CC_SHOD(s)	((s)->shoes >> 4 & 3)
#define CC_SHOE_MONEY	5
#define CC_SHOE_SET	4
#define CC_LUCKY(s)	(CC_SHOD(s) == CCK_SHOD ? CC_SHOES(s) : 0)
void cc_shoe_job(CcState *s);
int cc_shoe_buy(CcState *s);		/* CCY_NEEDLESS: nobody has asked, or he has had them */
void cc_shoe_put(CcState *s);
/* One goes to somebody else, and the luck with it: there is a point of magic more at
 * most for Loti.  0: he has none to give. */
int cc_shoe_give(CcState *s);
#define CC_MAGIC	0x36535A47UL	/* "GZS6" */
#define CC_MAGIC5	0x35535A47UL	/* "GZS5": 1.53 to 1.60 */
#define CC_MAGIC4	0x34535A47UL	/* "GZS4": 1.43 to 1.52 */
#define CC_MAGIC3	0x33535A47UL	/* "GZS3": 1.12 to 1.42 */
#define CC_MAGIC2	0x32535A47UL	/* "GZS2": 1.3 to 1.11 */
#define CC_MAGIC1	0x31535A47UL	/* "GZS1": 1.0 to 1.2 */
#define CC_OLD		60
#define CC_MID		124
#define CC_LATE		188
#define CC_THEN		220
#define CC_FIVE		252

/* Hide the remote in a sewer of the left bank, if that is not done yet. */
void cc_hide(CcState *s, int fd, const CcWorld *w);
/* The cab sets Loti down before the forge (1), or before the Main Building. */
void cc_cab(CcState *s, int fd, const CcWorld *w, int forge);
void cc_new(CcState *s, const CcWorld *w, uint32_t seed);
/* What kind of area is the place in now, and which group is there (-1: none)? */
int cc_area(int fd, const CcState *s, unsigned place, int *group);
int cc_folk(int fd, int group, CcFolk *f);
int cc_folk_line(int fd, int group, int n, CcFolkLine *l);
int cc_load(int fd, CcState *s);	/* the newest whole copy; 0: none */
int cc_save(int fd, CcState *s);	/* over the older copy; 0: failed */

#define CCL_HAS		0x80
#define CCL_STAMP	0x40
#define CCL_SIGNS(l)	(((l) & 1) + ((l) >> 1 & 1) + ((l) >> 2 & 1) + ((l) >> 3 & 1))
#define CCL_ENOUGH	3
#define CCZ_HAS		0x80		/* Straw Zeal: in through a skylight */
#define CCZ_OUT		0x40		/* it has just burnt out: tell him */
#define CCZ_STEPS	0x0F
#define CC_SCALE	5
#define CCO_CAP		0x01		/* a cap of orangeade: when a skill leaves the five,
					 * it clinks */
#define CCO_CLINK	0x02		/* and the next one in the way goes after the sound */
#define CCO_MIRROR	0x04		/* a scratched one: swaps Absurd and Formality */
#define CCO_TURNED	0x08		/* here and now, until he leaves the place */
#define CCO_CORE	0x10		/* the place after that: the apple looks like a core */
#define CCO_AUDIT	0x20		/* which takes a mock audit: Furmanek has a cap */
#define CCO_REVIEW	0x40		/* the stamp "for further consideration" */
#define CCO_METERS	0x80		/* the key to the meters: the draft in the tunnels */
#define CC_STIFF	3		/* formal from here on: Joy is out of order */

/* A skill in use goes back into the bag: the cap may clink, once in CC_STAY steps. */
#define CC_CLINK(s)	((s)->round & CCO_CAP && !((s)->round & CCO_CLINK) && \
	(uint8_t) ((s)->steps - (s)->capped) >= CC_STAY ? ((s)->round |= CCO_CLINK, 1) : 0)
/* The scratched mirror, there and back: Absurd is Formality in this place. */
void cc_mirror(CcState *s);
/* Is the golden apple an old core in the eyes of others, at p? */
#define CC_IS_CORE(s, p)	((s)->round & CCO_CORE && ((p)->kind == CC_TUNNEL || (p)->kind == CC_STATION) && \
	((s)->quest & (CCQ_APPLE | CCQ_DONE)) == CCQ_APPLE)
/* Furmanek's stamp on a thing Loti carries: it cannot be used until another is
 * stamped, or it once more.  The first time makes him more curious.  0: he has none. */
int cc_review(CcState *s, int thing);
#define CC_FROZEN(s, i)	((s)->frozen == (i) + 1)
/* Where the draft blows from p the way dir (0 to 3): the next station, or CC_NONE. */
unsigned cc_draft(int fd, const CcWorld *w, const CcPlace *p, int dir);
/* And there he goes, for CC_BLOW magic; 0: too little. */
#define CC_BLOW		2
int cc_blow(CcState *s, unsigned to);
/* At the forge: a point of magic more for good for each new spark.  How many. */
int cc_sparks(CcState *s);

#define CC_CENTRE	0xFF		/* hx: in the middle, he was brought here */

/* What a cockroach gives: it lasts some steps and is not a gift to keep. */
enum { CCF_NONE, CCF_UNSEEN, CCF_SPARKS, CCF_KINDS };	/* unseen by the living;
				 * an electric shield that machines shun */
#define CCF_STEPS	12
#define CCF_ERIS	23		/* every fifth Gulik: the law of fives */
int cc_gulik(CcState *s);		/* meet one: the favour it gives */

int cc_owns(const CcState *s, int gift);
void cc_give(CcState *s, int gift);	/* into the bag, worn if there is room */
int cc_wear(CcState *s, int slot, int gift);	/* 0: not owned, worn already */

/*---- the player's own graph: two bytes a place ---------------------------*/
#define CCG_WALKED	0x001F		/* the ways out taken from here */
#define CCG_SEEN	0x0020
#define CCG_CLEAR	0x0040		/* its being was beaten */
#define CCG_TAKEN	0x0080		/* its thing was taken */
int cc_mark(int fd, unsigned place, unsigned bits);	/* or them in */
int cc_marks(int fd, unsigned place);		/* past the end: 0 */

/*---- dice, walking, meeting, fighting ------------------------------------*/
int cc_roll(CcState *s, int sides);		/* 1..sides */
/* Is there a pebble where Loti has just come to?  0: no, else he has it (and
 * one magic back, he is so glad): 1 to CC_PEBBLES, which sort, or one more
 * for every fifth. */
#define CC_PEBBLES	5
int cc_pebble(CcState *s, const CcPlace *p);
/* Has somebody left a bottle where Loti has just come to?  One street in 12, two
 * parks in 13; of five bottles four are empty, and one has amarena in it.  Of twelve
 * things that lie about one is a flask that teaches, and one a soy bar.  CCB_ and 1, or 0.  No dice: the place and the
 * steps tell. */
enum { CCB_AMARENA, CCB_FLASK, CCB_SOY, CCB_EMPTY };
int cc_dropped(const CcState *s, const CcPlace *p);
/* He has found one, empty or not: which of the CC_MUSES he says now, in turn. */
#define CC_MUSES	5
int cc_muse(CcState *s, int empty);

/* What is at p now: its poi, but Mr Anatol wanders and stays CC_STAY steps at
 * each of his three places (0: he is elsewhere), and the bison get out. */
#define CC_STAY		23
#define CC_ROUND(steps)	((steps) / CC_STAY % 3)
#define CC_DANCE(steps)	((steps) / CC_STAY % 5 != 4)	/* the palace dances */
int cc_poi(const CcState *s, const CcPlace *p);

/* Go one way out of p: 1 and the state moved, 0 when there is none.  Every
 * fifth step gives back a little life and magic. */
int cc_go(CcState *s, const CcPlace *p, int dir);
/* Walking makes him tougher: CC_LEGS_LIFE more for good at CC_LEGS steps, and each
 * time they have doubled.  How much he has got now; an older game gets it all at once. */
#define CC_LEGS		50UL
#define CC_LEGS_LIFE	2
int cc_legs(CcState *s);
void cc_moved(CcState *s);	/* he is in another place: what was only for the
				 * last one ends.  For who sets place himself */

/* The venom of the unkind siren, once a step: a life every second step and no
 * strength comes back.  With a rat's charm it leaves one life and wears off
 * after CC_VENOM steps, and the charm with it.  Without one only a cockroach or
 * the other siren can cure it in time.  Returns 1 when it kills. */
#define CC_VENOM	30
#define CC_IMMORTAL	30
int cc_venom(CcState *s);

/* Loti drinks a bottle himself: all his magic is back.  The third one before
 * the first two wear off puts him to sleep for CC_NAP steps: some life comes
 * back, half the magic goes, favours run out, and so does the rest of the wine.
 * Venom does not sleep. */
#define CC_SIP		15
#define CC_NAP		23
enum { CCD_NONE, CCD_FINE, CCD_TIPSY, CCD_ASLEEP, CCD_DEAD };
int cc_drink(CcState *s);
/* The same with a beer for a gold coin, drunk at the bar: all his life is back. */
int cc_beer(CcState *s);
/* A person in the way: neither a machine nor an animal. */
#define CC_PERSON(flags) \
	(((flags) & (CCB_NOFIGHT | CCB_MACHINE | CCB_BLIND)) == CCB_NOFIGHT)
/* What n points of magic cost Loti: n through his points of Joy, rounded
 * up, so nothing is ever free.  Everything he pays for goes through this. */
#define CC_JOY		2		/* for Romek's song, heard twice */
#define CC_COST(s, n)	((CC_HAS_ON(s, CC_GLASS) ? (CC_JOYED(s, n) + 1) / 2 : CC_JOYED(s, n)) + CC_TUSKED(s))
#define CC_JOYED(s, n)	((s)->joy > 1 && (s)->formal < CC_STIFF ? ((n) + (s)->joy - 1) / (s)->joy : (n))
/* The magic trumpet makes a person throw a gold coin and go in peace, for
 * CC_TOOT magic.  1: it would play now; cc_trumpet plays it. */
#define CC_TOOT		3
#define CC_CAN_TOOT(s)	((s)->trumpet && (s)->mp >= CC_COST(s, CC_TOOT))
int cc_trumpet(CcState *s);
/* Up over the houses with the thesis: its hum takes a point of Joy.  1: it did. */
int cc_hum(CcState *s);

/*---- swaps: the trades file (trades.txt, flipper/tools/mktrades.py) ------*/
/* A guest's rows: his own first (take is CCI_NONE; say: hello, no: what he
 * wants), then one for each thing he takes. */
#define CCI_NONE	0xFF
typedef struct {
	uint8_t who, take, give;	/* CC_FURMAN.., CCI_, CCI_ or CCI_NONE */
	uint8_t flags;			/* CCX_ */
	uint8_t sort, many;		/* a reward besides: CCW_COINS.. */
	uint8_t sign, spare;		/* who signs the list, or 0xFF */
	uint16_t say, no;
	uint8_t more[4];
} CcTrade;
#define CCX_SLOT	1		/* only with an empty place for a skill */
#define CCX_FORMAL	2
#define CCX_ONCE	4
#define CCX_CLOTHES	8
enum { CCW_NOTHING, CCW_COINS, CCW_DOLLARS, CCW_PEBBLES, CCW_ABSURD, CCW_LIFE,
	CCW_SKILL, CCW_PIEROG };
#define CC_TRADES	6		/* rows of one guest at most */
int cc_trades(int fd, unsigned who, CcTrade *t);	/* how many rows; 0: none */
/* The substantive dust makes a form of an everyday thing: 0 for the others. */
int cc_dust(CcState *s, int thing);
/* The golden pierog: twice the life, for good; 0: there is none to eat. */
int cc_pierog(CcState *s);
/* With the passport he looks at the apple: 1 and more absurd, once in CC_STAY steps. */
int cc_gaze(CcState *s);
/* On a roof: the passport becomes Straw Zeal, 0: no passport. */
int cc_zeal(CcState *s);
/* From roof p through a skylight, to the street under it.  Two steps later a
 * skill in use goes back into the bag.  0: too little magic, or nowhere to land. */
#define CC_JUMP		2
int cc_jump(CcState *s, int fd, const CcWorld *w, const CcPlace *p);
/* n points of a fall, less one for each point of Formality; never the last life. */
#define CC_FALL(s, n)	((s)->formal >= (n) ? 0 : (n) - (s)->formal)

/* A tune on comb and paper gives all of life back, once in CC_STAY steps.
 * CCC_PAPER: Loti has none; CCC_REST: his lips still tickle. */
enum { CCC_PAPER, CCC_REST, CCC_PLAYED };
int cc_comb(CcState *s);

/* After the 2nd tip, and every fifth from there, Mirek has to go. */
#define CC_TOILET(tips)	((tips) % 5 == 2)

/* A coin for Mirek's way there; 0: no coin, 2: his first kebab, which gives
 * Loti two points of magic more for good; 1: one of the later ones. */
int cc_kebab(CcState *s);

/* The Cantore Valutor takes the valentine, for two pebbles or, cash, for three
 * Canadian dollars; 0: Loti has none. */
int cc_valentine(CcState *s, int cash);
/* The grant he came with, and there: CC_CHANGE euros for a gold coin; 0: too few. */
#define CC_GRANT	100
#define CC_CHANGE	5
int cc_change(CcState *s, int coins);

/* A cocoa for a gold coin: life and magic back and a clear head; 0: no coin. */
int cc_cocoa(CcState *s);
int cc_cider(CcState *s);		/* Marian's: life and magic, and no empty bottle */
int cc_takeaway(CcState *s);		/* one he carries */
/* Something in a place of Wilanow, for CC_PRICE pebbles. */
#define CC_PRICE	5
enum { CCW_BAR, CCW_LUNCH, CCW_CAFE, CCW_SHOP, CCW_PHARMACY };
enum { CCY_SOLD, CCY_POOR, CCY_FULL, CCY_NEEDLESS };	/* no pebbles, no room, no use */
int cc_buy(CcState *s, int local, int item);		/* item: 0 or 1 */

void cc_back(CcState *s);			/* out of a fight, to where he came from */
void cc_home(CcState *s, const CcWorld *w);	/* life ran out: home, half well */

/* Who is met at p: the being's number, or -1.  marks: cc_marks of it.
 * CC_WAITS is added when it does not come up to Loti. */
#define CC_PASSED	0x100		/* a favour lets it pass by without a fight */
#define CC_LURED	0x200		/* besides: it went after a clink */
#define CC_WAITS	0x400
int cc_meet(CcState *s, int fd, const CcPlace *p, int marks);
/* Loti and b come face to face: 0, or CC_PASSED and CC_LURED. */
int cc_pass(CcState *s, const CcBeing *b);

/* What a turn is made of; gifts change it before it is played. */
typedef struct {
	int8_t hit, dmg;		/* added to Loti's d20 and damage */
	int8_t armor;			/* taken off the being's damage */
	int8_t heal;
	uint8_t hidden;			/* the being cannot find Loti */
	uint8_t stun;			/* the being does nothing */
	uint8_t twice;			/* a blow counts double */
	uint8_t again;			/* a bad throw is thrown once more */
	uint8_t rest;			/* the bell: this fight is over */
	uint8_t rerun;			/* the last throw once more */
	uint8_t fixed;			/* the number on the die; 0: it is thrown */
	uint8_t denied;			/* this blow has never happened */
	uint8_t extra;			/* the third hand's: no time goes by, and the being has no turn */
} CcTurn;

enum { CCA_STRIKE, CCA_SPARK, CCA_TRICK, CCA_FLEE };
#define CC_SPARK_MP	3

/* The spells.  Loti is born with one to hurt and one to save himself, drawn once a
 * game, and may learn the others; one of each sort is in use, CC_ATTACK and CC_GUARD.
 * CCA_SPARK is the first of the two, whichever it is.  Some hurt at once,
 * and some stay with the other for turns. */
enum { SP_SPARK, SP_BLAST, SP_GAMMA, SP_STENCH, SP_VISIONS, SP_FUNGUS, SP_BREAKING, SP_INFERNO,
	SP_KITCHEN, SP_LAUGHTER, SP_ATTACKS,
	SP_BOLT = SP_ATTACKS, SP_VANISH, SP_FALLS, SP_PANTS, SP_MUSIC, SP_ADHD, SP_ALL };
#define CC_BORN_A(s)	((int) (((((s)->cast * 73U + 29U) & 0xFF) * SP_ATTACKS) >> 8))
#define CC_BORN_G(s)	(SP_BOLT + (int) (((((s)->cast * 151U + 87U) & 0xFF) * (SP_ALL - SP_BOLT)) >> 8))
#define CC_BORN(s, k)	((k) == CC_BORN_A(s) || (k) == CC_BORN_G(s))
#define CC_KNOWS(s, k)	(CC_BORN(s, k) || (s)->learnt >> (k) & 1)
#define CC_ATTACK(s)	((s)->attack ? (s)->attack - 1 : CC_BORN_A(s))
#define CC_GUARD(s)	((s)->guard ? (s)->guard - 1 : CC_BORN_G(s))
void cc_choose(CcState *s, int spell);		/* into use, when he knows it */
/* A flask of the liquid: he learns a spell, one he does not know.  SP_ALL: he knows
 * them all, and has his magic back; -1: there is no flask. */
int cc_learn(CcState *s);
/* A milk bar: dinner here, or CC_FEW of them in jars.  CCY_SOLD, CCY_POOR,
 * CCY_NEEDLESS when he is not hungry, CCY_FULL when he still has jars. */
#define CC_DINNER	2		/* gold coins, and no discount */
int cc_dine(CcState *s, int jars);
/* In the bars (lotipub.c).  A beer for two coins, because it is Warsaw: CCD_.  Nuts,
 * a tiny plate and bearing fluid: CCY_SOLD, CCY_POOR, CCY_NEEDLESS (nothing to mend,
 * or he has the fluid already: it weighs nothing and does nothing yet). */
enum { CCU_FLUID = 1, CCU_EDURNE, CCU_PARLOR = 4, CCU_SOLAR = 8 };	/* he carries it; he knows her; he has eaten there */
int cc_pint(CcState *s);
int cc_nuts(CcState *s);
int cc_plate(CcState *s);
int cc_fluid(CcState *s);
/* A dinner in a restaurant of Poznanska: all his life and magic.  In the two dear
 * ones (first: CCU_PARLOR or CCU_SOLAR) all of both, and the first time in each he
 * can have CC_FEAST more life or magic from then on.  CCY_. */
#define CC_COURSE	10		/* gold coins */
#define CC_WATER	4		/* two beers, and it makes him sober; 2 points of life */
#define CC_COURSES	50
#define CC_FEAST	5
int cc_course(CcState *s);
int cc_water(CcState *s);
int cc_feast(CcState *s, int first);
/* In the Endless Toast: khinkali, which one eats with his hands (all his life) or
 * with a fork (5 points), and a boat of cheese.  Under the Cutlet has a cutlet.  In
 * Pizza Discordia a pizza is dear for whoever has not taken its side.  In Le Petit Pea
 * there is a pea: all his magic and a point of life, and the first one makes him more
 * patient, a point of magic for good.  CCY_. */
#define CC_PEA		10		/* gold coins */
#define CC_BELT		6
enum { CCS_SUN = 1, CCS_PLAIN };	/* with pineapple, and without */
#define CCD_PEA		1		/* in dined: he has heard all about it */
int cc_khinkali(CcState *s, int fork);
int cc_khachapuri(CcState *s);
int cc_cutlet(CcState *s);
#define CC_PIZZA(s, side)	((s)->slice == (side) ? 1 : 3)
int cc_pizza(CcState *s, int side);
int cc_pea(CcState *s);
/* The Tired Belt: 1, and he has paid for his five tries; what one gives (BP_). */
int cc_belt(CcState *s);
void cc_plateful(CcState *s, int plate);
/* Odds and Spells.  A used wish: all his magic.  A rat's luck: ward.  A flask of the
 * liquid that teaches (cc_learn).  A box: what was in it, CCB_MOTH if nothing, or
 * -1 without the coins. */
#define CC_WISH		5
#define CC_LUCK		8
#define CC_FLASK	23
#define CC_BOX		3
enum { CCB_MOTH, CCB_STONE, CCB_LOAF, CCB_CAN, CCB_BAR, CCB_BRIGHT, CCB_THINGS };
int cc_wish(CcState *s);
int cc_luck(CcState *s);
int cc_flask(CcState *s);
int cc_box(CcState *s);
/* The jukebox of the Rolling Stone: 3 points of magic.  On the Flying Dutchman there
 * is a biscuit, and grog: all his life, 5 points of magic, and it goes to the head
 * (CCD_). */
#define CC_GROG		3
int cc_song(CcState *s);
/* The last kiosk.  A battery for the pistol from the safe, CC_CELL more shots; it is
 * CCY_NEEDLESS without the pistol, and while there are more than two in it (it holds
 * seven).  A tram ticket for a coin, CC_FARES at most.  A paper: the page, or -1. */
#define CC_BATTERY	8		/* gold coins */
#define CC_CELL		5
#define CC_PAGES	5
/* Loti does not smoke; Pafnucy does (pieces.c).  With a light too he is content for good. */
#define CCZ_PACKET	0x01
#define CCZ_LIGHTER	0x02
#define CCZ_PEACE	0x04
#define CC_SMOKES	3		/* coins; the lighter is one */
#define CCZ_PASSED	0x08		/* he has been where the kiosk stands: it will not wait */
/* It has two looks, of the 1970s (CCZ_GLASS) and of the early 2000s.  Which one it is in this game is settled when he first stands at its
 * window; before that each street has its own (by cast: the seed changes with the dice). */
#define CCZ_LOOKED	0x10
#define CCZ_GLASS	0x20
#define CC_KIOSK_LOOK(s)	((s)->smokes & CCZ_LOOKED ? (s)->smokes >> 5 & 1 : \
			 (int) (((uint32_t) (CC_ROAM(s, CC_ROAMED) + 4096U * (s)->cast) * 2654435761UL) >> 17 & 1))
void cc_looked(CcState *s);
/* What only one of the looks has.  Birch water (the one of the 2000s) washes one thing off him, the
 * worst first; the bottle is empty then.  And a computer magazine of 1987 (the one of the 1970s):
 * it defeats every computer in the game, and there is none (robots do not count).  Who
 * adds one, let the magazine win. */
#define CCW_BIRCH	0x01
#define CCW_BAJTEK	0x02
#define CCW_PAINTED	0x04		/* the ward is Boneh's paint, and no charm */
#define CC_WARE		2		/* coins, each */
int cc_ware(CcState *s, int what);
enum { CCW_CLEAN, CCW_VENOM, CCW_SAUCE, CCW_PAINT };
int cc_wash(CcState *s, int now);	/* what is to be washed off; now: and it is */
/* It is shut a fifth of the time.  How many seconds until it opens, or as a negative
 * number until it shuts; now is time(), and each street has its own hours. */
#define CC_KIOSK_DAY	60
#define CC_KIOSK_SHUT	12
int cc_kiosk(uint32_t now, unsigned place);
int cc_battery(CcState *s);
int cc_ticket(CcState *s);
int cc_smokes(CcState *s, int what);	/* CCZ_PACKET or CCZ_LIGHTER, one of each */
int cc_paper(CcState *s);
int cc_biscuit(CcState *s);
int cc_grog(CcState *s);
/* In Solec.  Drink n (0-2) of a drink bar, for CC_MIXED_n coins: ten points of magic,
 * all of it, or all his life too; it goes to the head as a beer does.  CCD_.  In the
 * milk bar a soup (a coin, 5 points of life) or dumplings (two, all of it).  In
 * Grasshoper a thing to carry (CCI_), for a coin: CCY_NEEDLESS when he has five. */
#define CC_MIXED_0	15
#define CC_MIXED_1	25
#define CC_MIXED_2	40
int cc_mixed(CcState *s, int n);
int cc_soup(CcState *s);
int cc_dumplings(CcState *s);
int cc_shop(CcState *s, int what);
/* A bowl of ramen: all his life and all his magic.  CCY_SOLD, CCY_POOR, or
 * CCY_NEEDLESS when he lacks neither. */
#define CC_BOWL		3
int cc_ramen(CcState *s);
/* A glass of cherry liqueur for a gold coin: all his magic is back.  It is a small
 * one, half a sip (cc_drink); CCD_. */
int cc_cherry(CcState *s);
/* The two kiosks: one of them makes him quick for CC_HOT steps, the other one slow,
 * and the first bite tells which in this game.  Half of his life is back, too.
 * 0: no coin, 1: quick, 2: slow. */
#define CC_HOT		23
#define CC_HOT_DRAWN	0x80
#define CC_HOT_KEBAB	0x40		/* the kebab is the quick one */
#define CC_HOT_QUICK	0x20		/* what he had last was */
#define CC_HEAT(s)	((s)->hot & 31)	/* the steps that are left */
#define CC_QUICK(s)	(CC_HEAT(s) && (s)->hot & CC_HOT_QUICK)
#define CC_SLOW(s)	(CC_HEAT(s) && !((s)->hot & CC_HOT_QUICK))
int cc_hot(CcState *s, int rolls);
int cc_cool(CcState *s);		/* a step; 1: that was the last one */
/* The two food trucks: a hot dog gives back half of his life, a falafel half of his
 * magic.  CCY_SOLD, CCY_POOR, CCY_NEEDLESS.  Each notices where he ate last. */
#define CC_SNACK	1
enum { CCV_DOG = 1, CCV_BALLS, CCV_MET = 4 };	/* he ate that last; CCV_MET << which he knows */
int cc_snack(CcState *s, int falafel);
/* He eats one of what he carries (soy or dinners); 0: he has none, or is not hungry. */
int cc_eat(CcState *s, uint8_t *what);
/* The Snail shops (lotisnail.c): nine of them, and in each another toy, in this order.
 * A hot dog there gives back half of his life, and Frank does not hear of it. */
enum { CCT_LARVA, CCT_ANTLION, CCT_PUMP, CCT_PEPPER, CCT_CARROT, CCT_ONION, CCT_MEGAPHONE, CCT_CLOCK, CCT_HUDO, CC_TOYS };
#define CC_TOY_BROKEN	(1 << CC_TOYS)	/* the Hudo doll: a fake, and that is all that it can do */
#define CC_HAS_TOY(s, k) ((s)->toys >> (k) & 1)
int cc_toy_price(int k);
int cc_toy(CcState *s, int k);		/* CCY_: he buys it */
int cc_hudo(CcState *s);		/* he tries the doll; 1: now it has broken */
int cc_hotdog(CcState *s);
int cc_empties(CcState *s, int n);	/* he sells n of them, five for a coin; 0: he has fewer */
/* The Cheap Laugh (lotisnail.c too), the only one in the city: what it sells, in this order.
 * Each costs a few empty bottles or, for who has too few of them, a gold coin. */
enum { CCL_MOUSTACHE, CCL_GLASSES, CCL_HEAD, CCL_HAND, CCL_PUMP, CCL_BLOWLAMP, CCL_BAT, CCL_COAT, CCL_TENT, CCL_SHOES,
	CCL_COMPUTER, CC_ODDS };
#define CC_HAS_ODD(s, k) ((s)->odd >> (k) & 1)
/* The false moustache.  While it is on, who knew Loti without it takes him for a stranger:
 * piece.c keeps another memory of him for most people, and these bits are for those who
 * ride or sell in the street (lotitalk.c).  Animals with a nose, his friend Bat John and
 * whoever still owes or is owed something are not fooled. */
/* The rubber hand: in a fight, after each two moves of his, one more that is out of turn. */
#define CC_HANDS	2
#define CC_MASKED(s)	((s)->face & 1)
#define CC_FACE_SEEN(k) (2 << (k))	/* 0 to 3: the cyclists, 4 and 5: the food trucks */
/* 0x80 of face: 1.70 set it, nobody reads it */
int cc_mask(CcState *s);		/* on or off; 1: now it is on, 0: off, -1: he has none */
int cc_odd_price(int k);		/* in bottles */
int cc_odd(CcState *s, int k);		/* CCY_: he buys it */
/* The clock has stopped, so it is right twice a day.  The minutes until then, 0: now. */
#define CC_STOPPED	(5 * 60 + 23)
int cc_clock(int hour, int minute);
/* The skills that grow with use.  Their practice is counted as that of a learnt spell:
 * 8, 24, 72 and CC_PERFECT good uses for the levels II to V, 0 to CC_TOP here. */
enum { CCP_LOCKS, CCP_DISCO, CCP_CRAFT, CCP_MORDOR, CCP_BARGAIN, CCP_GLUTEN, CCP_JUDO, CCP_ALL };
int cc_craft(int piece);		/* CCP_ of a skill, or -1 */
int cc_craft_level(const CcState *s, int k);
int cc_craft_uses(const CcState *s, int k);
int cc_craft_goal(const CcState *s, int k);	/* 0: there is no higher one */
void cc_practise(CcState *s, int k);
/* The locks: door, chest or safe, of the grades 1 to 5.  Loti's hand is the level of the
 * lock picking he has in use, and one better with each level of practice. */
enum { CCQ_DOOR, CCQ_CHEST, CCQ_SAFE };
typedef struct { uint16_t place; uint8_t kind, grade; } CcLock;
#define CC_LOCKS	8
int cc_lock(unsigned place, CcLock *l);	/* its number, or -1 */
int cc_hand(const CcState *s);		/* 0: no such skill in use */
int cc_pick(CcState *s, unsigned place);	/* CCO_NOHAND and so on; coins at once */
enum { CC_SIGN_LOCK, CC_SIGN_NOTES, CC_SIGN_DUEL, CC_SIGN_DUEL2, CC_SIGN_FILM, CC_SIGN_CAMERA, CC_SIGN_TRUCK, CC_SIGN_ARENA };	/* foe_hp: what CCS_SIGN shows */
/* A duel of languages that nobody uses (lotisign.c): Schleyer, in Esperanto street, asks in
 * Volapuek for Zamenhof.  Loti sends him there; Zamenhof sends both to the National
 * Stadium, where Gode waits with Interlingua.  Loti judges: what he understands counts
 * against it.  There are five ends, and no way back from any. */
enum { CCDU_NONE, CCDU_SHRUG, CCDU_SENT, CCDU_STADIUM, CCDU_VOLAPUK, CCDU_ESPERANTO, CCDU_INTERLINGUA,
	CCDU_BASQUE, CCDU_PEACE };
#define CC_ESPERANTO	1808		/* his place, and that of */
#define CC_ZAMENHOF	1742		/* Zamenhof, where both are then; */
#define CC_STADIUM	2261		/* and here they fight */
/* In Senatorska they shoot BoarMan, a film about a hero who is half man, half boar, and the
 * director takes Loti for the late actor.  CCFM_ON: he is in the costume and before the
 * camera; he may still walk away.  Then three takes, in each of which he is more of the one
 * or of the other, and the film that comes of it: once, and no way back. */
enum { CCFM_NONE, CCFM_ON, CCFM_MAN, CCFM_HERO, CCFM_BOAR };
#define CC_SENATORSKA	1568
#define CC_TAKES	3
int cc_film(CcState *s, int boar);	/* in how many of the takes he was the boar; CCFM_, or 0 */
int cc_duel(CcState *s, int end);	/* CCDU_VOLAPUK and so on, with what it brings; 0: not now */
enum { CCO_NOHAND, CCO_HARD, CCO_SLIPS, CCO_OPENS, CCO_EMPTY };
#define CC_IN_LOCK(l)	((l).kind == CCQ_SAFE ? 5 * (l).grade : 2 * (l).grade)	/* coins */
int cc_refund(CcState *s, int paid);	/* Good Bargain: so many coins come back */
/* Craft beer: from bread, dandelions, a soy bar or a dinner.  0: no room, or nothing. */
enum { CCF_BREAD, CCF_LION, CCF_SOY, CCF_JAR, CCF_ALL };
int cc_can_brew(const CcState *s, int from);
int cc_brew(CcState *s, int from);
int cc_taste(CcState *s);		/* 0 to 4: what it did */
/* The two dojos (lotisnail.c).  The white one makes his fist one point better, once in a
 * game: a face of the die, or a point of each blow.  The black one teaches CC_JUDO; he
 * learns to fall first, and that costs CC_FALLS of life, which he must have and one more. */
enum { CCJ_AIM = 1, CCJ_FORCE };
#define CC_FALLS	5
int cc_lesson(CcState *s, int what);	/* CCJ_; CCY_SOLD, or CCY_NEEDLESS */
int cc_judo(CcState *s);		/* CCY_SOLD, CCY_POOR or CCY_NEEDLESS */
/* Gluten allergy: does whoever would run at him leave it? */
int cc_spared(CcState *s);
/* Good Bargain: he talks his way out of a person's attack, one time in two. */
int cc_spiel(CcState *s);
#define CC_GUARD_MP	3
/* In a fight nobody runs after Loti, so its two bytes are free for the spells:
 * how many turns the other still suffers, and what is left of the guard: 0, it is
 * not on; turns of SP_VANISH; the armour of SP_PANTS, + 1, at most 127; else 1.  CC_HELPED:
 * this casting has been of use, and is counted. */
#define CC_ILL(s)	((s)->hunt_far & 7)
#define CC_HELPED	0x80
#define CC_ON(s)	((s)->hunt_at & ~CC_HELPED)
/* Practice.  A casting that worked is a use: an attack that landed, a guard that
 * was of some help.  Each level but the first takes three times the uses of the
 * one before; what he was born with he learns in half of them.  The last one is
 * perfection: CC_PERFECT uses for anybody.  0 to CC_TOP.
 * A byte holds that many: past CC_EXACT one use in CC_COARSE is written down. */
#define CC_TOP		4
#define CC_PERFECT	1000
#define CC_EXACT	108
#define CC_COARSE	8
int cc_uses(const CcState *s, int spell);
/* What an attack is worth then, times over: born with it, or learnt. */
#define CC_TIMES	10
#define CC_TIMES_L	5
int cc_level(const CcState *s, int spell);
int cc_goal(const CcState *s, int spell);	/* uses for the next level; 0: it is the last */
/* What a level is worth: a learnt spell is as good as an inborn one two levels lower,
 * so -2 at first, and never quite CC_TOP. */
int cc_power(const CcState *s, int spell);
/* One time in so many SP_ADHD fails. */
int cc_pebbled(const CcState *s);
void cc_ready(CcState *s);			/* a fight begins: neither */
/* The guard: CCY_SOLD, CCY_POOR without the magic, CCY_NEEDLESS when it is on or
 * torn.  It takes no turn.  SP_BOLT is cc_bolt then. */
int cc_defend(CcState *s);
/* Away, unhurt, over any edge of p but a guarded one; 0: there is none. */
int cc_bolt(CcState *s, const CcPlace *p);
enum { CCR_ON, CCR_WON, CCR_AWAY, CCR_DOWN, CCR_NOMAGIC };

enum { CCS_DODGED = 1, CCS_BORED, CCS_FROTH, CCS_FOAM, CCS_LIFE, CCS_MAGIC, CCS_OFF };
typedef struct {
	uint8_t end;			/* CCR_ */
	uint8_t d20, need;		/* the roll, and what it had to reach */
	uint8_t dealt;
	uint8_t foe_d20, foe_need, taken;	/* foe_d20 0: it did nothing */
	uint8_t stolen;
	uint8_t eris;			/* a 5 on Loti's die: one magic back */
	uint8_t again;			/* d20 is the second throw */
	uint8_t lost;			/* SP_ADHD: he counts his pebbles instead */
	uint8_t d20b, needb;		/* or strikes as well: that throw */
	uint8_t ill;			/* what an earlier spell took now, in dealt too */
	uint8_t held;			/* what the steel pants took */
	uint8_t why;			/* the spell, + 1, for which it did nothing */
	uint8_t craft;			/* what a skill did, CCS_DODGED and so on */
	uint8_t judo;			/* what of its blow went back to it; not in dealt */
} CcBlow;

/* The chance in percent that a roll of d20 + bonus reaches need. */
int cc_chance(int bonus, int need);
/* Strikes that land make the next ones a little surer: a percent at CC_HITS of them,
 * and one more each time they have doubled, CC_SURE at most.  cc_odds: the chance of
 * an action in percent, with that in it. */
#define CC_HITS		8U
#define CC_SURE		10
int cc_fists(const CcState *s);
int cc_odds(const CcState *s, const CcBeing *b, const CcTurn *t, int action);
/* What Loti needs on the die for this action. */
int cc_need(const CcState *s, const CcBeing *b, const CcTurn *t, int action);
CcBlow cc_fight(CcState *s, const CcBeing *b, const CcTurn *t, int action);

#endif
