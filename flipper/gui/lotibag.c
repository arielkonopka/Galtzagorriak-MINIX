/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotibag - Galtzagorriak: Loti's things, the day and the pull of the gold
 * (scene of loti.h).  The first page leads to the map, the people, the quests and two
 * more pages: the inventory, with his clothes and what he carries, and the knowledge,
 * with skills, magic and how his story has gone.  OK puts a skill or a piece of clothing
 * on or off and uses a thing, Left leaves one thing behind.
 */
#include <sys/types.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "discord.h"
#include "loti.h"
#include "says.h"

enum { MENU_PAGE, INVENTORY, KNOWLEDGE };		/* the pages */
static Piece piece;

static int slot(int n)
{
	int i;

	for (i = 0; i < CC_WORN; i++) if (L.s.worn[i] == n) return i;
	return -1;
}

static void drink(void)
{
	static const unsigned short say[] = { 0, SAY_DRINK, SAY_DRINK_MORE, SAY_DRINK_NAP };

	loti_drunk("Amarena", cc_drink(&L.s), say);
}

static void beer(void)
{
	static const unsigned short say[] = { 0, SAY_BEER, SAY_BEER_MORE, SAY_DRINK_NAP };

	loti_drunk("Beer", cc_takeaway(&L.s), say);
}

static void cider(void)
{
	static const unsigned short say[] = { 0, SAY_CIDER_DRINK, SAY_CIDER_DRINK, SAY_DRINK_NAP };

	loti_drunk("SAGARDOA (cider)", cc_cider(&L.s), say);
}

static void tell(const char *title, int n)
{
	char text[LOTI_TEXT];

	loti_say(n, text);
	loti_popup(title, text);
}

#define USED(k)	((k) == CC_ATTACK(&L.s) || (k) == CC_GUARD(&L.s))
/* A spell, its level, and how far it is to the next. */
/* The pictures of the skills, 7 by 6. */
enum { I_LOCK, I_BOLT, I_NUT, I_FIST, I_HEART, I_SHIELD, I_HAND, I_EYE, I_NOTE, I_ARM, I_CUP, I_DIE, I_AGAIN, I_HOME, I_BELL, I_GLASS, I_WING, I_CAT, I_BONE, I_GHOST, I_BALL, I_BEER, I_CASE, I_COINS, I_BREAD, I_THROW };
static const unsigned char icons[][6] = {
	{ 0x70, 0x50, 0xF8, 0xD8, 0xD8, 0xF8 },
	{ 0x18, 0x30, 0x78, 0x18, 0x30, 0x60 },
	{ 0x78, 0xCC, 0x84, 0x84, 0xCC, 0x78 },
	{ 0x54, 0xFC, 0xFC, 0xFC, 0x78, 0x78 },
	{ 0x50, 0xF8, 0xF8, 0x70, 0x20, 0x00 },
	{ 0xFC, 0xFC, 0xFC, 0x78, 0x78, 0x30 },
	{ 0xA8, 0xA8, 0xF8, 0xF8, 0x78, 0x30 },
	{ 0x38, 0x44, 0x92, 0x44, 0x38, 0x00 },
	{ 0x3C, 0x24, 0x24, 0xEC, 0xEC, 0x00 },
	{ 0x60, 0x94, 0x1C, 0x3C, 0xFC, 0xF8 },
	{ 0xF0, 0xF8, 0xF4, 0xFE, 0x70, 0x00 },
	{ 0xFC, 0xB4, 0xFC, 0xCC, 0xB4, 0xFC },
	{ 0x78, 0x84, 0x9C, 0x88, 0x84, 0x78 },
	{ 0x20, 0x70, 0xF8, 0x70, 0x50, 0x50 },
	{ 0x20, 0x70, 0x70, 0xF8, 0x20, 0x00 },
	{ 0xFC, 0x48, 0x30, 0x30, 0x48, 0xFC },
	{ 0xF0, 0x7C, 0x3C, 0x7C, 0xF0, 0x00 },
	{ 0x88, 0xD8, 0xF8, 0xA8, 0xF8, 0x70 },
	{ 0xC4, 0x6C, 0x38, 0x7C, 0xD8, 0x8C },
	{ 0x78, 0xB4, 0xFC, 0xFC, 0xFC, 0xB4 },
	{ 0x10, 0x38, 0x54, 0x6C, 0x54, 0x38 },
	{ 0x50, 0xF8, 0xF8, 0xD4, 0xD8, 0xF0 },
	{ 0x38, 0x28, 0xFE, 0xEE, 0xFE, 0xFE },
	{ 0x70, 0x88, 0xAC, 0x8A, 0x72, 0x3C },
	{ 0x84, 0x78, 0xFC, 0xDC, 0xBC, 0x02 },
	{ 0x46, 0x36, 0x78, 0xB0, 0x28, 0x6C } };
static const unsigned char icon[CC_SKILLS] = { I_LOCK, I_LOCK, I_LOCK, I_BOLT, I_BOLT, I_BOLT, I_NUT, I_NUT, I_NUT, I_FIST, I_FIST, I_FIST, I_HEART, I_HEART, I_HEART, I_SHIELD, I_SHIELD, I_SHIELD, I_HAND, I_HAND, I_HAND, I_EYE, I_EYE, I_EYE, I_NOTE, I_ARM, I_CUP, I_DIE, I_AGAIN, I_HOME, I_BELL, I_GLASS, I_WING, I_CAT, I_BONE, I_GHOST, I_BALL, I_BEER, I_CASE, I_COINS };

/* How far a skill has come, at the end of its line. */
static void level(char *line, int k)
{
	char far[16];
	int goal;

	if (k < 0) return;
	goal = cc_craft_goal(&L.s, k);
	strcpy(far, loti_levels[cc_craft_level(&L.s, k)]);
	if (goal) sprintf(far + strlen(far), " %d/%d", cc_craft_uses(&L.s, k), goal);
	strcpy(line + 31 - strlen(far), far);
}

static void practice(char *line, int k)
{
	char far[16];
	int goal = cc_goal(&L.s, k);

	strcpy(far, loti_levels[cc_level(&L.s, k)]);
	if (goal) sprintf(far + strlen(far), " %d/%d", cc_uses(&L.s, k), goal);
	sprintf(line, "%c %-29s", USED(k) ? '*' : ' ', loti_spells[k]);
	strcpy(line + 31 - strlen(far), far);
}

/* The rows below his things: the kinds he carries (CCI_), then what
 * takes no room: pebbles, and what he won on a side quest. */
enum { PEBBLES = CCI_KINDS, DOLLARS, EUROS, EMPTIES, CIDER, VALENTINE, DIPLOMA, GUM, COMB, TORCH, TRUMPET, FLOWER, LETTUCE,
	LADDER, LIGHT, QUIET, POT, ORDER, SPIKE, THORN, CARD, INDEX, CRYSTAL, REMOTE, BLIP, TICKET, EARS, UMBRELLA, BLASTER, DEVICE, SPEECH, ACTS,
	BOX, NOTE, LODZ, FEATHER, NUT, CASE, STILL, HOMED, WORD = HOMED + 4, BECAME = WORD + 7, JOY = BECAME + 5,
	APPLE, PIEROG, ZEAL, LIST, STAMP, CAP, MIRROR, REVIEW, METERS, SPARKS, PITA, ORANGE,
	CARRIES, COURT_END = CARRIES + 8, HOUR_END = COURT_END + 5, CURE_END = HOUR_END + 5, LOANED = CURE_END + 5,
	CAPITAL, PISTOL, ABSURD, FORMAL, CURIOUS, FLASKS, SOY, DINNERS, HOT, FLUID, SMOKES, LIGHTER, BIRCH, BAJTEK, SHOES, BREW, BEATS, TOYS = BEATS + 4, ODDS = TOYS + CC_TOYS, FISTS = ODDS + CC_ODDS, LEGS, SPELLS, ROWS_MORE = SPELLS + SP_ALL };
static const char *const more[SPELLS - CCI_KINDS] = { "Pebbles", "Canadian $", "Euros", "Empties", "Cellar cider", "Valentine, 7 March", "Diploma", "Glowing gum",
	"Comb", "Magic torch", "Magic trumpet", "Flower", "Lettuce",
	"Mended ladder", "Jar of light", "Map of quiet", "Pot of tea", "Admiral's order",
	"Rail spike", "Steel thorn", "Sindbad's card",
	"Zogg's index", "Zogg Crystal", "Remote, one button", "A blip", "Tram ticket", "Ears full of rain", "Umbrella of Maybe", "Funky Blaster", "Doomsday Device", "Animal speech", "Acts of the House",
	"Shut box", "Footnote", "Ticket to Lodz", "Famous feather", "Doughnut",
	"The needle case", "A quiet case", "Home is a barrel", "Home is a bottle", "Home is a letter", "Home is a drawer",
	"Word of the lift", "Word of locker 23", "Word of pebbles", "A tall story", "A cousin's word", "An old story", "A one-liner",
	"You are a fact", "You are denied", "You are a legend", "You are a joke", "You are a secret",
	"Joy", "Golden apple", "Golden pierog", "Straw Zeal", "Attendance list",
	"Mr. Angel's stamp", "Orangeade cap", "Scratched mirror", "Review stamp",
	"Key to the meters", "Sparks", "Pita bread", "Crystal orange",
	"Blank summons", "Overdue book", "Wallet of 1931", "Small bell", "Roof honey", "Jar of hush", "Prescription", "Night drops",
	"Case: adjourned", "Case: read aloud", "Case: cell 5", "Case: giving back", "Case closed",
	"Hour: the bell", "Hour: the bong", "Hour: a day star", "Hour: the flowers", "Hour: the hush",
	"Cure: drops", "Cure: rolls", "Cure: let out", "Cure: taken in", "Cure: maybe", "A loan of five",
	"Capital", "Laser pistol",
	"Absurd", "Formality", "Curiosity", "Bright flask", "Soy bar", "Dinner, jar", "Hot feet", "Bearing fluid", "Cigarettes", "Lighter", "Birch water", "Bajtek, 1987", "Horseshoes", "Own beer",
	"Metronome", "The 7:23", "Dark lantern", "Stub of chalk",
	"Tsetse larva", "Antlion", "Dark matter pump", "Talking pepper", "Talking carrot", "Talking onion", "Silent megaphone", "Stopped clock", "Hudo doll",
	"False moustache", "False glasses", "False head", "Rubber hand", "Concrete pump", "Blowlamp", "Baseball bat", "Relax raincoat", "Tent for a dog", "Left shoes", "Office computer",
	"Sure fists", "Strong legs" };	/* and the spells: loti_spells */
#define WHAT(k)	((int) (k) < (int) CCI_KINDS ? loti_things[k] : more[(int) (k) - (int) CCI_KINDS])
/* The rows of a page: a kind from above, a piece of the registry (skills and clothes), a
 * row of the first page, or, less than 0, the head of a group, which cannot be chosen. */
enum { PIECE = ROWS_MORE, MENU = PIECE + CC_BAG + 1, TO_MAP = MENU, TO_PEOPLE, TO_QUESTS, TO_INVENTORY, TO_KNOWLEDGE, MENU_END };
static const char *const menu[MENU_END - MENU] = { "Map of Warsaw", "People met", "Quests", "Inventory", "Knowledge" };
enum { CLOTHES, THINGS, SKILLS, MAGIC, STORY, GROUPS };
static const char *const head[GROUPS] = { "Clothes", "Things", "Skills", "Magic", "Story" };
#define HEAD(g)	(-1 - (g))		/* and back */
static short row[MENU + GROUPS];
static int rows, wanted;		/* so many; the group that put() takes */
static int dusty;			/* choosing: 1 what becomes a form, 2 what is reviewed */

static int group(int k)
{
	if (k >= PIECE) return CC_CLOTHES(k - PIECE) ? CLOTHES : SKILLS;
	if (k >= SPELLS) return MAGIC;
	if (k == FISTS || k == LEGS || k == SPEECH) return SKILLS;
	return (k >= HOMED && k < WORD) || (k >= BECAME && k < JOY) || (k >= COURT_END && k <= LOANED) ||
		k == ABSURD || k == FORMAL || k == CURIOUS || k == HOT ? STORY : THINGS;
}

static void put(int k)
{
	if (group(k) != wanted) return;
	if (!rows || group(row[rows - 1]) != wanted) row[rows++] = (short) HEAD(wanted);
	row[rows++] = (short) k;
}

static void carries(void)
{
	int i;

	for (i = 1; i <= CC_BAG; i++) if (cc_owns(&L.s, i)) put(PIECE + i);
	for (i = 0; i < CCI_KINDS; i++) if (L.s.pack[i]) put(i);
	if (L.s.pebbles) put(PEBBLES);
	if (L.s.dollars) put(DOLLARS);
	if (L.s.euros) put(EUROS);
	if (L.s.empties) put(EMPTIES);
	if (L.s.cider) put(CIDER);
	if (L.s.known & CCK_VALENTINE) put(VALENTINE);
	if (L.s.quest & CCQ_DIPLOMA) put(DIPLOMA);
	if (L.s.quest & CCQ_GUM) put(GUM);
	if (L.s.comb && L.s.comb != CC_GIVEN) put(COMB);
	if (L.s.torch & CC_TORCH) put(TORCH);
	if (L.s.trumpet) put(TRUMPET);
	if (L.s.flower) put(FLOWER);
	if (L.s.lettuce) put(LETTUCE);
	if (L.s.errand) put(LADDER + L.s.errand - 1);
	if (L.s.tour & CCU_SPIKE) put(SPIKE);
	if (L.s.tour & CCU_THORN) put(THORN);
	if (L.s.tour & CCU_CARD) put(CARD);
	if (L.s.zogg == CCO_INDEX || L.s.zogg == CCO_SIGNED) put(INDEX);
	if (L.s.cab & CCX_CRYSTAL) put(CRYSTAL);
	if (L.s.cab & CCX_REMOTE) put(REMOTE);
	else if (L.s.cab & CCX_BLIP && L.s.remote) put(BLIP);
	if (L.s.tickets) put(TICKET);
	if (L.s.weather & CCW_EARS) put(EARS);
	if (L.s.weather & CCW_HAS) put(UMBRELLA);
	if (L.s.george & CCY_BLASTER) put(BLASTER);
	if (L.s.george & CCY_DEVICE) put(DEVICE);
	if ((L.s.house & CCP_STATE) == CCP_FLOOR) put(SPEECH);
	if (L.s.acts & CCA_HAS) put(ACTS);
	for (i = 0; i < 5; i++)			/* the box, and the four from CCB_NOTE on */
		if (L.s.box & (i ? CCB_NOTE << (i - 1) : CCB_BOX)) put(BOX + i);
	i = CC_HOMED(&L.s);
	if (i == CCO_CASE || i == CCO_STILL) put(i == CCO_CASE ? CASE : STILL);
	else if (i >= CCO_BARREL) put(HOMED + (i >= CCO_LETTER ? i - CCO_LETTER + 2 : i - CCO_BARREL));
	i = CC_STAGE(&L.s);
	if (i == 4) put(BECAME + CC_END(&L.s) - 1);
	else if (i) put(WORD + (i == 1 ? CC_OPENER(&L.s) : 3 + CC_TOLD(&L.s)));
	if (L.s.joy) put(JOY);
	if ((L.s.quest & (CCQ_APPLE | CCQ_DONE)) == CCQ_APPLE) put(APPLE);
	if (L.s.pierog == 1) put(PIEROG);
	if (L.s.straw & CCZ_HAS) put(ZEAL);
	if (L.s.list & CCL_STAMP) put(STAMP);
	else if (L.s.list & CCL_HAS) put(LIST);
	if (L.s.round & CCO_CAP) put(CAP);
	if (L.s.round & CCO_MIRROR) put(MIRROR);
	if (L.s.round & CCO_REVIEW) put(REVIEW);
	if (L.s.round & CCO_METERS) put(METERS);
	if ((L.s.sparks & 15) > L.s.sparks >> 4) put(SPARKS);
	if (L.s.sphinx & CCR_PITA) put(PITA);
	if (L.s.sphinx & CCR_ORANGE) put(ORANGE);
	i = L.s.court;
	if (i >= CCT_ADJOURNED) put(COURT_END + i - CCT_ADJOURNED);
	else if (i && i != CCT_SIGNED) put(CARRIES + i - 1);
	i = L.s.hour;
	if (i >= CCH_HUNG) put(HOUR_END + i - CCH_HUNG - (i >= CCH_BED2));
	else if (i) put(CARRIES + 3 + i - 1);
	i = L.s.cure;
	if (i >= CCX_OILED) put(CURE_END + i - CCX_OILED);
	else if (i) put(CARRIES + 6 + i - 1);
	if (L.s.loan & 0x80) put(LOANED);
	if (L.s.haunt & CCG_BOOK) put(CAPITAL);
	if (L.s.haunt & CCG_PISTOL) put(PISTOL);
	if (L.s.absurd) put(ABSURD);
	if (L.s.formal) put(FORMAL);
	if (L.s.curious) put(CURIOUS);
	if (L.s.soy) put(SOY);
	if (L.s.dinners) put(DINNERS);
	if (L.s.pubs & CCU_FLUID) put(FLUID);
	if (L.s.smokes & CCZ_PACKET) put(SMOKES);
	if (L.s.smokes & CCZ_LIGHTER) put(LIGHTER);
	if (L.s.wares & CCW_BIRCH) put(BIRCH);
	if (L.s.wares & CCW_BAJTEK) put(BAJTEK);
	if (CC_TICK(&L.s) >= CCT_BEATS && CC_TICK(&L.s) <= CCT_CHALK) put(BEATS + CC_TICK(&L.s) - CCT_BEATS);
	if (CC_SHOES(&L.s)) put(SHOES);
	if (L.s.brew || CC_HAS_ON(&L.s, CC_CRAFT)) put(BREW);
	for (i = 0; i < CC_TOYS; i++) if (CC_HAS_TOY(&L.s, i)) put(TOYS + i);
	for (i = 0; i < CC_ODDS; i++) if (CC_HAS_ODD(&L.s, i)) put(ODDS + i);
	if (L.s.flasks) put(FLASKS);
	put(SPELLS + CC_BORN_A(&L.s));
	put(SPELLS + CC_BORN_G(&L.s));
	for (i = 0; i < SP_ALL; i++) if (L.s.learnt >> i & 1) put(SPELLS + i);
	if (CC_HEAT(&L.s)) put(HOT);
	put(FISTS); put(LEGS);
}

/* The rows of that page; how many there are to choose from. */
static int fill(int page)
{
	int g, n = 0;

	rows = 0;
	if (page == MENU_PAGE) {
		while (rows < MENU_END - MENU) { row[rows] = (short) (MENU + rows); rows++; }
		return rows;
	}
	for (wanted = page == INVENTORY ? CLOTHES : SKILLS; wanted <= (page == INVENTORY ? THINGS : STORY); wanted++) carries();
	for (g = 0; g < rows; g++) n += row[g] >= 0;
	return n;
}

/* The next row that can be chosen. */
static int step(int sel, int by)
{
	if (!rows) return 0;
	do sel = (sel + by + rows) % rows; while (row[sel] < 0);
	return sel;
}

/* Of the places for clothes or for skills: how many are in use. */
static int worn(int clothes)
{
	int i, n = 0;

	for (i = clothes ? CC_USED : 0; i < (clothes ? CC_WORN : CC_USED); i++) n += L.s.worn[i] != 0;
	return n;
}

static int homing(void);

static void toggle(int n)
{
	int i = slot(n), end;
	char text[LOTI_TEXT];

	if (i >= 0) {
		if (n == CC_HOMING && (end = homing()) != 0) {
			if (end == 1) loti_scene(CCS_WALK);
			return;
		}
		end = L.s.round & CCO_CLINK;
		cc_wear(&L.s, i, 0);
		if (!end && L.s.round & CCO_CLINK) tell(WHAT(CAP), SAY_CAP_CLINK);
		return;
	}
	end = CC_CLOTHES(n) ? CC_WORN : CC_USED;
	for (i = CC_CLOTHES(n) ? CC_USED : 0; i < end; i++)
		if (L.s.worn[i] == 0) {
			cc_wear(&L.s, i, n);
			i = n >= CC_NOST && n <= CC_BARGAIN ? n - CC_NOST : n == CC_GLUTEN ? 9 : n == CC_JUDO ? SAY_JUDO_ON - SAY_MOOD_1 : n == CC_BOARMAN ? SAY_BOAR_ON - SAY_MOOD_1 : cc_craft(n) == CCP_LOCKS ? 10 : -1;
			if (i >= 0) {			/* what it does, each time */
				loti_say(SAY_MOOD_1 + i, text);
				loti_popup("From now on", text);
			}
			return;
		}
	loti_say(SAY_FULL, text);
	loti_popup("No room", text);
}

/* His own beer: a bottle to drink, or something edible to make one from. */
static void brew(void)
{
	static const unsigned char of[CCF_ALL] = { CCI_BREAD, CCI_DANDELION, SOY, DINNERS };
	char text[LOTI_TEXT];
	int i, n = 0;

	loti_say(SAY_BREW_DRINK, text);
	if (L.s.brew) {
		if ((i = loti_asks(WHAT(BREW), text)) == 1) { tell(WHAT(BREW), SAY_TASTE_1 + cc_taste(&L.s)); return; }
		if (i == 0) return;
	}
	if (!CC_HAS_ON(&L.s, CC_CRAFT)) return;
	for (i = 0; i < CCF_ALL; i++) {
		if (!cc_can_brew(&L.s, i)) continue;
		n++;
		loti_say(SAY_BREW_FROM, text);
		if (loti_asks(WHAT(of[i]), text) != 1) continue;
		(void) cc_brew(&L.s, i);
		tell(WHAT(BREW), SAY_BREW_MADE);
		return;
	}
	if (!n) {
		if (L.s.brew < CC_FEW) tell(WHAT(BREW), SAY_BREW_NOTHING);
		else loti_popup(WHAT(BREW), "Five bottles. No more go in.");
	}
}

/* The caretaker's stamp shuts a station to walkers and opens a corridor. */
static void stamp(void)
{
	char text[LOTI_TEXT];

	if (L.p.kind != CC_STATION) { tell(WHAT(STAMP), SAY_STAMP_HOLD); return; }
	cc_mark(L.graph, L.s.place, CCG_CLEAR);
	L.s.stands = 0;
	if (L.s.joy) {
		loti_say(SAY_STAMP_ASKS, text);
		if (loti_ask(text) == 1) {
			L.s.joy = 0;
			L.s.mp = L.s.mpmax;
			tell(WHAT(STAMP), SAY_STAMP_JOY);
			return;
		}
	}
	tell(WHAT(STAMP), SAY_STAMP_SHUT);
}

/* The key to the meters: each way the draft blows from here, until he likes one. */
static void draft(void)
{
	char text[LOTI_TEXT + CC_NAME], name[CC_NAME];
	CcPlace from = L.p, q;
	unsigned to;
	int d, k;

	if (from.kind == CC_STREET && from.out[CC_V] != CC_NONE)
		cc_place(L.world, &L.w, from.out[CC_V], &from);		/* down the stairs */
	if (from.kind == CC_STATION || from.kind == CC_TUNNEL)
		for (d = 0; d < 4; d++) {
			if ((to = cc_draft(L.world, &L.w, &from, d)) == CC_NONE) continue;
			if (!cc_place(L.world, &L.w, to, &q)) continue;
			cc_name(L.world, &L.w, q.name, name);
			sprintf(text, "The draft blows to|%s.|< fly   > another", name);
			k = loti_ask(text);
			if (k == 0) return;
			if (k == 2) continue;
			if (!cc_blow(&L.s, to)) { tell(WHAT(METERS), SAY_METERS_TIRED); return; }
			cc_mark(L.graph, to, CCG_SEEN);
			loti_scene(CCS_WALK);
		}
	tell(WHAT(METERS), SAY_METERS_HOLD);
}

/* The Funky Blaster: who only waits here dances away.  Who lives here stays. */
static void blast(void)
{
	int p = cc_poi(&L.s, &L.p);

	if (L.s.funk && (uint16_t) (L.s.steps - (L.s.funk - 1U)) < 23) tell(WHAT(BLASTER), SAY_BLAST_REST);
	else if (p == CC_DANCER) tell(WHAT(BLASTER), SAY_FUNK_ZAP);
	else if (p == CC_GEORGE || p == CC_BEGS) tell(WHAT(BLASTER), SAY_GEORGE_ZAP);
	else if (p == CC_BALWAN || p >= CC_MELT) tell(WHAT(BLASTER), SAY_BALWAN_ZAP);
	else if (L.s.stands == 0) tell(WHAT(BLASTER), SAY_BLAST_NONE);
	else {
		L.s.stands = 0;
		L.s.favour = CCF_NONE;		/* Gulik too: that is the price */
		L.s.favour_left = 0;
		L.s.funk = (uint16_t) (L.s.steps + 1);
		if (L.s.funk == 0) L.s.funk = 1;
		tell(WHAT(BLASTER), SAY_BLAST_USE);
	}
}

static void eat(void)
{
	char text[LOTI_TEXT];

	loti_say(SAY_NUT_ASKS, text);
	if (loti_ask(text) != 1) return;
	L.s.box &= (uint8_t) ~CCB_NUT;
	L.s.hp = (uint8_t) (L.s.hp + 5 > L.s.hpmax ? L.s.hpmax : L.s.hp + 5);
	L.s.ate = 1;
	tell(WHAT(NUT), SAY_NUT_EATS);
}

/* As the pigeons do it: from any roof to the Vistula, for magic.  1: he is
 * there, 2: he would rather not, 0: it cannot be done here. */
static int homing(void)
{
	char text[LOTI_TEXT];
	int cost;

	if (L.p.kind != CC_ROOF || !piece_head(L.f.reg, CC_HOMING, &piece)) return 0;
	cost = CC_COST(&L.s, piece.h.cost);
	if (L.s.mp < cost) return 0;
	loti_say(SAY_HOMING_ASKS, text);
	if (loti_ask(text) != 1) return 2;	/* he keeps it on */
	L.s.mp = (uint8_t) (L.s.mp - cost);
	L.s.place = L.s.from = L.w.home;
	cc_moved(&L.s);
	L.s.hx = CC_CENTRE;
	cc_mark(L.graph, L.w.home, CCG_SEEN);
	return 1;
}

/* The end of a world.  The second question has its yes on the other side. */
static void doom(void)
{
	char text[LOTI_TEXT];

	loti_say(SAY_DOOM_ASKS, text);
	if (loti_ask(text) != 1) return;
	loti_say(SAY_DOOM_SURE, text);
	if (loti_ask(text) != 2) { tell(WHAT(DEVICE), SAY_DOOM_OFF); return; }
	L.s.cab &= (uint8_t) ~CCX_CRYSTAL;	/* at once: the phone may end at any message */
	L.s.george |= CCY_DOOM;
	L.s.place = L.s.from = L.w.home;
	cc_moved(&L.s);
	L.s.hx = CC_CENTRE;
	tell(WHAT(DEVICE), SAY_DOOM_COUNT);
	gui_clear();
	gui_fill(63, 31, 64, 32, 1);
	gui_flush();
	sleep(1);
	tell(WHAT(DEVICE), SAY_DOOM_CLICK);
	tell(WHAT(DEVICE), SAY_DOOM_REST);
	tell((char *) 0, SAY_DOOM_END);
	loti_scene(CCS_WALK);
}

/* A horseshoe goes to whoever lives here, and the luck with it. */
static void shoe(void)
{
	char text[LOTI_TEXT], who[LOTI_WHOSE];
	int poi = cc_poi(&L.s, &L.p);

	if (!CC_LUCKY(&L.s)) { tell(WHAT(SHOES), SAY_SHOE_OWED); return; }
	if (poi < CC_SIREN || !loti_who(poi, who)) { tell(WHAT(SHOES), SAY_SHOE_ALONE); return; }
	loti_say(SAY_SHOE_GIVE, text);
	if (loti_asks(who, text) != 1 || !cc_shoe_give(&L.s)) return;
	tell(who, SAY_SHOE_GIVEN_1 + poi % 5);
	tell(WHAT(SHOES), SAY_SHOE_MAGIC);
}

/* A toy from a Snail: each time the next of the things that it does. */
static void play(int k)
{
	static const unsigned short first[CC_TOYS + 1] = { SAY_LARVA_1, SAY_ANTLION_1, SAY_PUMP_1, SAY_PEPPER_1, SAY_CARROT_1,
		SAY_ONION_1, SAY_MEGA_1, SAY_STOPPED_NOW, SAY_HUDO_1, SAY_HUDO_BREAKS };
	static int turn;
	time_t now = time((time_t *) 0);
	struct tm *tm = localtime(&now);
	char text[LOTI_TEXT];
	int n;

	if (k == CCT_CLOCK && (n = cc_clock(tm->tm_hour, tm->tm_min)) != 0) {
		sprintf(text, "It says 5:23. It will be right|in %d h %d min, and it is in|no hurry.", n / 60, n % 60);
		loti_popup(WHAT(TOYS + k), text);
		return;
	}
	if (k == CCT_CLOCK) { L.s.hp = L.s.hpmax; L.s.mp = L.s.mpmax; }
	if (k == CCT_HUDO && L.s.toys & CC_TOY_BROKEN) n = SAY_HUDO_BROKEN;
	else if (k == CCT_HUDO && cc_hudo(&L.s)) n = SAY_HUDO_BREAKS;
	else n = first[k] + turn++ % (first[k + 1] - first[k]);
	tell(WHAT(TOYS + k), n);
}

/* A thing from the Cheap Laugh: two things to say of each, and of the computer all
 * that one tries before one believes it. */
static void laugh(int k)
{
	static int turn, last = -1;
	char text[LOTI_TEXT];

	if (k == CCL_MOUSTACHE) {
		loti_say(CC_MASKED(&L.s) ? SAY_FACE_OFF : SAY_FACE_ON, text);
		if (loti_asks(WHAT(ODDS + k), text) != 1) return;
		tell(WHAT(ODDS + k), cc_mask(&L.s) ? turn++ & 1 ? SAY_ODD_USE_2 : SAY_ODD_USE_1 : SAY_FACE_WAS);
		return;
	}
	if (k != last) turn = 0;
	last = k;
	tell(WHAT(ODDS + k), SAY_ODD_USE_1 + 2 * k + turn++ % (k == CCL_COMPUTER ? 5 : 2));
}

static void use(int k)
{
	static const unsigned short say[ROWS_MORE] = { 0, 0, SAY_BREAD_BITE, SAY_WINCH_HOLD,
		SAY_CAMERA_HOLD, SAY_HOLD_CLIP, SAY_HOLD_WIRE, SAY_HOLD_BULB,
		SAY_HOLD_REACTOR, SAY_DANDELION_HOLD, SAY_HOLD_SPADE, SAY_HOLD_JAR, SAY_HOLD_FORM,
		SAY_HOLD_KEY, SAY_HOLD_MEGA, SAY_HOLD_PASS, SAY_PEBBLE_HOLD, SAY_DOLLARS_HOLD, SAY_EUROS_HOLD, SAY_EMPTIES_HOLD, 0,
		SAY_VALENTINE_HOLD, SAY_DIPLOMA_HOLD, SAY_GUM_HOLD, 0, SAY_TORCH_HOLD,
		SAY_TRUMPET_HOLD, SAY_FLOWER_HOLD, SAY_LETTUCE_HOLD,
		SAY_LADDER_HOLD, SAY_LIGHT_HOLD, SAY_QUIET_HOLD, SAY_POT_HOLD, SAY_ORDER_HOLD,
		SAY_SPIKE_HOLD, SAY_THORN_HOLD, SAY_CARD_HOLD,
		SAY_INDEX_HOLD, SAY_CRYSTAL_HOLD, SAY_REMOTE_HOLD, SAY_BLIP_HOLD, SAY_TICKET_HOLD, SAY_EARS_HOLD, SAY_UMBRELLA_HOLD, SAY_BLASTER_HOLD, SAY_DOOM_HOLD, SAY_SPEECH_HOLD, SAY_ACT_HOLD,
		SAY_BOX_HOLD, SAY_NOTE_HOLD, SAY_LODZ_HOLD, SAY_FEATHER_HOLD, 0,
		SAY_CASE_HOLD, SAY_STILL_HOLD, SAY_HOME_END_1, SAY_HOME_END_2, SAY_HOME_END_3, SAY_HOME_END_4,
		SAY_LIFTW_HOLD, SAY_LOCKW_HOLD, SAY_PEBW_HOLD, SAY_TALL_HOLD, SAY_COUSIN_HOLD, SAY_OLD_HOLD, SAY_LINER_HOLD,
		SAY_WAY_END_1, SAY_WAY_END_2, SAY_WAY_END_3, SAY_WAY_END_4, SAY_WAY_END_5, SAY_JOY_HOLD, SAY_APPLE_LOOK, SAY_PIEROG_EATEN,
		SAY_ZEAL_HOLD, SAY_LIST_HOLD, SAY_STAMP_HOLD, SAY_CAP_HOLD, 0, 0, 0, SAY_SPARKS_HOLD, SAY_PITA_EATS, SAY_ORANGE_HOLD,
		SAY_SUMMONS_HOLD, SAY_BOOK_HOLD, SAY_WALLET_HOLD, SAY_SBELL_HOLD, SAY_HONEY_HOLD, SAY_HUSH_HOLD, SAY_SCRIPT_HOLD, SAY_DROPS_HOLD,
		SAY_COURT_END_1, SAY_COURT_END_2, SAY_COURT_END_3, SAY_COURT_END_4, SAY_COURT_END_5,
		SAY_HOUR_END_1, SAY_HOUR_END_2, SAY_HOUR_END_3, SAY_HOUR_END_4, SAY_HOUR_END_5,
		SAY_CURE_END_1, SAY_CURE_END_2, SAY_CURE_END_3, SAY_CURE_END_4, SAY_CURE_END_5,
		SAY_LOAN_HOLD, SAY_CAPITAL_HOLD, SAY_PISTOL_HOLD,
		SAY_ABSURD_HOLD, SAY_FORMAL_HOLD, SAY_CURIOUS_HOLD };
	static const unsigned short tune[] = { SAY_COMB_PAPER, SAY_COMB_REST, SAY_COMB_PLAY };

	if (k == FISTS) loti_popup(WHAT(k), "Each blow that lands makes|the next ones a little surer.");
	else if (k == HOT) tell(WHAT(k), CC_QUICK(&L.s) ? SAY_HOT_QUICK : SAY_HOT_SLOW);
	else if (k == LEGS) loti_popup(WHAT(k), "Walking makes " LOTI_HIM " tougher:|at 50 steps, and whenever|they have doubled.");
	else if (k == SOY) tell(WHAT(k), cc_eat(&L.s, &L.s.soy) ? SAY_SOY_EATS : SAY_NOT_HUNGRY);
	else if (k == FLUID) tell(WHAT(k), SAY_FLUID_HOLD);
	else if (k == BIRCH) {
		static const unsigned short off[] = { SAY_BIRCH_NONE, SAY_BIRCH_VENOM, SAY_BIRCH_SAUCE, SAY_BIRCH_PAINT };
		char text[LOTI_TEXT];

		if (cc_wash(&L.s, 0) == CCW_PAINT) {	/* it does him good: he may keep it */
			loti_say(SAY_BIRCH_ASKS, text);
			if (loti_asks(WHAT(k), text) != 1) return;
		}
		tell(WHAT(k), off[cc_wash(&L.s, 1)]);
	}
	else if (k >= ODDS && k < FISTS) laugh(k - ODDS);
	else if (k >= TOYS && k < ODDS) play(k - TOYS);
	else if (k >= BEATS && k < TOYS) tell(WHAT(k), SAY_TICK_HOLD_1 + k - BEATS);
	else if (k == SHOES) shoe();
	else if (k == BREW) brew();
	else if (k == BAJTEK) tell(WHAT(k), SAY_BAJTEK_1 + (int) (L.s.steps % 3));
	else if (k == SMOKES || k == LIGHTER) tell(WHAT(k), k == SMOKES ? SAY_SMOKES_HOLD : SAY_LIGHTER_HOLD);
	else if (k == DINNERS) tell(WHAT(k), cc_eat(&L.s, &L.s.dinners) ? SAY_DINNER_EATS : SAY_NOT_HUNGRY);
	else if (k == FLASKS) {
		k = cc_learn(&L.s);
		tell(k < SP_ALL ? loti_spells[k] : WHAT(FLASKS), k < SP_ALL ? SAY_FLASK_LEARN : SAY_FLASK_OLD);
	}
	else if (k >= SPELLS) {
		char how[GUI_COLS];

		k -= SPELLS;
		cc_choose(&L.s, k);
		sprintf(how, "%s, %s", loti_spells[k], CC_BORN(&L.s, k) ? "born" : "learnt");
		tell(how, SAY_SPELL_1 + k);
	}
	else if (k < CCI_KINDS && CC_FROZEN(&L.s, k)) tell(WHAT(k), SAY_FROZEN);
	else if (k == CCI_REACTOR && L.s.reactor) tell(WHAT(k), SAY_HOLD_FEET + L.s.reactor - 1);
	else if (k == CCI_WINE) drink();
	else if (k == CCI_BEER) beer();
	else if (k == CIDER) cider();
	else if (k == COMB) tell(WHAT(k), tune[cc_comb(&L.s)]);
	else if (k == CCI_JAR) { dusty = 1; tell(WHAT(k), SAY_DUST_WHICH); }
	else if (k == CCI_PASSPORT && L.p.kind == CC_ROOF && cc_zeal(&L.s)) tell("Straw Zeal", SAY_ZEAL_GET);
	else if (k == ZEAL && cc_jump(&L.s, L.world, &L.w, &L.p)) {
		tell(WHAT(k), SAY_ZEAL_JUMP);
		loti_scene(CCS_WALK);
	}
	else if (k == CAPITAL) {	/* the page is this game's number */
		char text[LOTI_TEXT], *page;

		loti_say(SAY_CAPITAL_HOLD, text);
		if ((page = strstr(text, "###")) != 0)
			for (k = (int) CC_CODE(&L.s); *page == '#'; k = k * 10 % 1000) *page++ = (char) ('0' + k / 100);
		loti_popup(WHAT(CAPITAL), text);
	}
	else if (k == PISTOL && !CC_SHOTS(&L.s)) tell(WHAT(k), SAY_PISTOL_FLAT);
	else if (k == ACTS) {		/* the roll, then an act each time */
		static int page;

		tell(WHAT(k), page ? SAY_ACT_1 + page - 1 : L.s.acts & CCA_SIGNED ? SAY_ACT_SIGNED : SAY_ACT_HOLD);
		page = (page + 1) % 8;
	}
	else if (k == STAMP) stamp();
	else if (k == NUT) eat();
	else if (k == BLASTER) blast();
	else if (k == DEVICE && L.s.george & CCY_DOOM) tell(WHAT(k), SAY_DOOM_CLOCK);
	else if (k == DEVICE && L.s.cab & CCX_CRYSTAL) doom();
	else if (k == INDEX && L.s.zogg == CCO_SIGNED) tell(WHAT(k), SAY_INDEX_SIGNED);
	else if (k == MIRROR) {
		cc_mirror(&L.s);
		tell(WHAT(k), L.s.round & CCO_TURNED ? SAY_MIRROR_TURN : SAY_MIRROR_BACK);
	}
	else if (k == REVIEW) { dusty = 2; tell(WHAT(k), SAY_REVIEW_WHICH); }
	else if (k == METERS) draft();
	else if (k == APPLE && CC_IS_CORE(&L.s, &L.p)) tell("Apple core", SAY_CORE_LOOK);
	else if (k == APPLE && cc_gaze(&L.s)) tell(WHAT(k), SAY_APPLE_MOSS);
	else {
		if (k == PIEROG) cc_pierog(&L.s);
		if (k == PITA) { L.s.sphinx &= (uint8_t) ~CCR_PITA; L.s.hp = L.s.hpmax; L.s.ate = 1; }
		tell(WHAT(k), say[k]);
	}
}

/* "Gold calls: 900 m NW": how far it is to a place. */
static void away(char *to, const char *what, unsigned goal)
{
	CcPlace q;
	long x, y, d, r = 0, bit;

	to[0] = 0;
	if (!cc_place(L.world, &L.w, goal, &q)) return;
	x = (long) q.x - L.p.x; y = (long) q.y - L.p.y;
	d = x * x + y * y;
	for (bit = 1L << 15; bit; bit >>= 1) if ((r + bit) * (r + bit) <= d) r += bit;	/* the root */
	sprintf(to, "%s: %ld m ", what, r / 10 * 10);
	/* a side counts when it is more than about a third of the other */
	if (3 * (y < 0 ? -y : y) > (x < 0 ? -x : x)) strcat(to, y < 0 ? "N" : "S");
	if (3 * (x < 0 ? -x : x) > (y < 0 ? -y : y)) strcat(to, x < 0 ? "W" : "E");
}

/* Magic feels it. */
static void pull(char *to)
{
	to[0] = 0;
	if (L.s.quest & CCQ_DONE) return;
	if (L.s.quest & CCQ_APPLE) away(to, "The forge", L.w.forge);
	else away(to, "Gold calls", L.w.vault);
}

int main(void)
{
	Discord d;
	time_t now = time((time_t *) 0);
	struct tm *tm = localtime(&now);
	char all[DISCORD_TEXT], title[DISCORD_TEXT + 24], *date, gold[GUI_COLS + 1], line[GUI_COLS + 16];
	const char *hint;
	int page = MENU_PAGE, pic, sel = 0, top = 0, was = 0, shown, high, at, i, k, n, y, some[3];

	loti_start(LF_PIECES | LF_GRAPH);
	discord(tm->tm_year + 1900, tm->tm_yday, &d);
	discord_text(&d, all);
	date = strchr(all, ',') + 2;		/* the week's day into the title */
	date[-2] = 0;
	sprintf(title, "%s's things, %s", loti_name(), all);
	if (strlen(title) > GUI_COLS - 1) sprintf(title, "%s's bag, %s", loti_name(), all);
	pull(gold);
	for (;;) {
		gui_clear();
		if (page == MENU_PAGE) {
			for (i = INVENTORY; i <= KNOWLEDGE; i++) some[i] = fill(i);
			gui_title(title);
			gui_text(1, 8, date, 0);
			gui_text(1, 14, gold, 0);
			if (L.s.coins) {
				sprintf(line, "%d$", L.s.coins);
				gui_text(GUI_W - 4 * (int) strlen(line) - 1, 8, line, 0);
			}
		} else gui_title(menu[TO_INVENTORY - MENU + page - INVENTORY]);
		(void) fill(page);
		high = page == MENU_PAGE ? 21 : 8;
		shown = page == MENU_PAGE ? 5 : 7;
		if (sel >= rows) sel = rows ? rows - 1 : 0;
		if (rows && row[sel] < 0) sel = sel ? sel - 1 : 1;	/* the last one of its group is gone */
		if (top > rows - shown) top = rows > shown ? rows - shown : 0;
		if (sel < top) top = sel;
		if (sel == top && top && row[top - 1] < 0) top--;	/* with its head */
		if (sel >= top + shown) top = sel - shown + 1;
		if (!rows) gui_center(30, "Nothing yet. Ask a rat.", 0);
		for (i = 0; i < shown && top + i < rows; i++) {
			at = row[top + i];
			y = high + 7 * i;
			pic = -1;
			if (at < 0) {
				strcpy(line, head[HEAD(at)]);
				n = 5 + 4 * (int) strlen(line);
				gui_text(2, y, line, 0);
				line[0] = 0;
				if (HEAD(at) == CLOTHES || HEAD(at) == SKILLS)
					sprintf(line, "%d of %d on", worn(HEAD(at) == CLOTHES), HEAD(at) == CLOTHES ? CC_WORN - CC_USED : CC_USED);
				k = GUI_W - 4 * (int) strlen(line) - 2;
				gui_text(k, y, line, 0);
				gui_hline(n, line[0] ? k - 4 : GUI_W - 3, y + 3, 1);
				continue;
			}
			if (at >= TO_INVENTORY) sprintf(line, "  %-24s%4d", menu[at - MENU], some[at - TO_INVENTORY + INVENTORY]);
			else if (at >= MENU) sprintf(line, "  %s", menu[at - MENU]);
			else if (at >= PIECE) {
				n = at - PIECE;
				if (!piece_head(L.f.reg, n, &piece)) piece.h.name[0] = 0;
				sprintf(line, "%c   %-27s", slot(n) >= 0 ? '*' : ' ', piece.h.name);
				if (!CC_CLOTHES(n)) {
					level(line, cc_craft(n));
					pic = n == CC_GLUTEN ? I_BREAD : n == CC_JUDO ? I_THROW : icon[n - 1];
				}
			}
			else if (at == PEBBLES || at == DOLLARS || at == EUROS)
				sprintf(line, "  %-12s%4u", WHAT(at), at == PEBBLES ?
					(unsigned) L.s.pebbles : at == EUROS ? (unsigned) L.s.euros : (unsigned) L.s.dollars);
			else if (at == EMPTIES || at == CIDER || (at >= FLASKS && at <= DINNERS)) {
				n = sprintf(line, "  %-13s%d/%d", WHAT(at), at == CIDER ? L.s.cider : at == FLASKS ? L.s.flasks :
					at == SOY ? L.s.soy : at == DINNERS ? L.s.dinners : L.s.empties, CC_FEW);
				if (at == SOY || at == DINNERS) sprintf(line + n, "  life %d/%d", L.s.hp, L.s.hpmax);
			}
			else if (at == HOT) sprintf(line, "  %-12s%2d/%d  %s", WHAT(at), CC_HEAT(&L.s), CC_HOT, CC_QUICK(&L.s) ? "quick" : "slow");
			else if (at == ABSURD || at == FORMAL || at == CURIOUS)
				sprintf(line, "  %-10s%d/%d", WHAT(at), at == ABSURD ?
					L.s.absurd : at == FORMAL ? L.s.formal : L.s.curious, CC_SCALE);
			else if (at == BLIP) {
				strcpy(line, "  ");
				away(line + 2, WHAT(at), L.s.remote);
			}
			else if (at == PISTOL) sprintf(line, "  %-12s%3d shot%s", WHAT(at), CC_SHOTS(&L.s), CC_SHOTS(&L.s) == 1 ? "" : "s");
			else if (at == TICKET) sprintf(line, "  %-12s%2d", WHAT(at), L.s.tickets);
			else if (at == FISTS) {
				n = cc_fists(&L.s);
				k = L.s.dojo == CCJ_AIM ? n - 5 : n;	/* from his strikes alone */
				sprintf(line, k < CC_SURE ? "  %-14s+%d%%  %u/%u" : "  %-14s+%d%%", WHAT(at), n, (unsigned) L.s.hits, CC_HITS << k);
			} else if (at == LEGS) sprintf(line, "  %-14s+%d  %u/%u", WHAT(at), CC_LEGS_LIFE * L.s.legs,
				(unsigned) L.s.steps, (unsigned) (CC_LEGS << L.s.legs));
			else if (at == SHOES) sprintf(line, CC_LUCKY(&L.s) ? "  %-14s%d  luck +%d%%" : "  %-14s%d", WHAT(at), CC_SHOES(&L.s), 5 * CC_LUCKY(&L.s));
			else if (at == ODDS && CC_MASKED(&L.s)) sprintf(line, "  %-17son", WHAT(at));
			else if (at == BREW) sprintf(line, "  %-13s%d/%d", WHAT(at), L.s.brew, CC_FEW);
			else if (at >= SPELLS) practice(line, at - SPELLS);
			else if (at == JOY) sprintf(line, "  %-10s%d/%d", WHAT(at), L.s.joy, CC_JOY);
			else if (at == SPARKS) sprintf(line, "  %-10s%4d", WHAT(at),
				(L.s.sparks & 15) - (L.s.sparks >> 4));
			else if (at == CAP) sprintf(line, "  %s%s", WHAT(at),
				L.s.round & CCO_CLINK ? "   clink!" : "");
			else if (at == MIRROR) sprintf(line, "  %s%s", WHAT(at),
				L.s.round & CCO_TURNED ? "   turned" : "");
			else if (at == APPLE && CC_IS_CORE(&L.s, &L.p)) strcpy(line, "  Apple core");
			else if (at == LIST) sprintf(line, "  %s %d/%d", WHAT(at),
				CCL_SIGNS(L.s.list), CCL_ENOUGH);
			else if (at == COMB) sprintf(line, "  %-14s   life %d/%d", WHAT(at), L.s.hp, L.s.hpmax);
			else if (at == TOYS + CCT_HUDO && L.s.toys & CC_TOY_BROKEN) strcpy(line, "  Hudo doll, broken");
			else if (at >= CCI_KINDS) sprintf(line, "  %s", WHAT(at));
			else {
				n = sprintf(line, CC_PLAIN >> at & 1 ? "  %-13s%d/%d" : "  %-12s%2d", WHAT(at), L.s.pack[at], CC_FEW);
				if (CC_FROZEN(&L.s, at)) strcpy(line + n, "   in review");
				else if (at == CCI_WINE) sprintf(line + n, "  magic %d/%d", L.s.mp, L.s.mpmax);
				else if (at == CCI_BEER) sprintf(line + n, "  life %d/%d", L.s.hp, L.s.hpmax);
			}
			if (top + i == sel) gui_fill(0, y, GUI_W - 1, y + 6, 1);
			gui_text(2, y, line, top + i == sel);
			if (pic >= 0) gui_bits8(9, y, icons[pic], 6, top + i == sel);
		}
		at = rows ? row[sel] : MENU_END;
		hint = dusty ? dusty == 2 ? "OK stamp it   Back" : "OK make it a form   Back" : at == MENU_END ? "Back" : at >= MENU ? "OK open   Back" :
			at >= PIECE ? "OK on/off   * in use   Back" : at == CCI_WINE || at == CCI_BEER ?
			"OK drink   < leave one   Back" : at == COMB ?
			"OK play   < comb hair   Back" : at == CIDER || at == FLASKS ? "OK drink   Back" : at >= SPELLS ? "OK use it   * in use   Back" : at == PIEROG || at == PITA || at == SOY || at == DINNERS ? "OK eat   Back" :
			at == BIRCH ? "OK wash   Back" : at == SHOES ? "OK give one   Back" : at == BREW ? "OK drink or brew   Back" : at == ZEAL || at == STAMP || at == BLASTER || at == NUT || (at >= MIRROR && at <= METERS) ? "OK use   Back" : at >= ODDS && at < FISTS ? "OK try it   Back" : at >= TOYS && at < ODDS ? "OK play   Back" : at >= CCI_KINDS ? "OK look   Back" :
			"OK look   < leave one   Back";
		gui_text(1, 58, hint, 0);
		gui_flush();
		LOTI_TOUCH_LIST(high, 7, shown, GUI_W, &sel, top, rows, 0, hint);
		LOTI_TOUCH_HEADS(row);
		k = loti_key(KEY_OK | KEY_BACK | KEY_LEFT, KEY_UP | KEY_DOWN);
		if (dusty && (k == KEY_BACK || k == KEY_OK)) {
			n = dusty;
			dusty = 0;
			if (k == KEY_OK && n == 2) tell(WHAT(REVIEW), at >= PIECE || !cc_review(&L.s, at) ?
				SAY_REVIEW_NO : L.s.frozen ? SAY_REVIEW_DONE : SAY_REVIEW_FREE);
			else if (k == KEY_OK) tell("Jar of dust", at < CCI_KINDS && cc_dust(&L.s, at) ?
				SAY_DUST_DONE : SAY_DUST_NO);
			continue;
		}
		if (dusty && k == KEY_LEFT) continue;
		if (k == KEY_BACK && page == MENU_PAGE) loti_scene(CCS_WALK);
		if (k == KEY_BACK) { page = MENU_PAGE; sel = was; top = 0; continue; }
		if (k == KEY_UP) sel = step(sel, -1);
		if (k == KEY_DOWN) sel = step(sel, 1);
		if (k == KEY_LEFT && at < CCI_KINDS && CC_TAKE(&L.s, at)) L.s.left = (uint8_t) (at + 1);
		if (k == KEY_LEFT && at == COMB) tell(WHAT(COMB), SAY_COMB_HAIR);
		if (k == KEY_OK) {
			if (at < PIECE) use(at);
			else if (at < MENU) toggle(at - PIECE);
			else if (at == TO_INVENTORY || at == TO_KNOWLEDGE) {
				page = at == TO_INVENTORY ? INVENTORY : KNOWLEDGE;
				was = sel;
				sel = 1; top = 0;	/* below the first head */
			} else if (at < MENU_END) loti_scene(at == TO_QUESTS ? CCS_QUESTS : at == TO_PEOPLE ? CCS_PEOPLE : CCS_MAP);
		}
	}
}
