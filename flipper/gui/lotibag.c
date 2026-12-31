/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotibag - Galtzagorriak: Loti's things, the day and the pull of the gold
 * (scene of loti.h).  OK puts a skill or a piece of clothing on or off;
 * above them are the map, the people and the quests, below them what he carries, ten things at most: OK drinks the wine and
 * the beer, Left leaves one thing behind.
 */
#include <sys/types.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "discord.h"
#include "loti.h"
#include "says.h"

#define ROWS	5
static Piece piece;

/* The n-th thing Loti has, from 0; 0: no such. */
static int thing(int n)
{
	int i;

	for (i = 1; i <= CC_BAG; i++) if (cc_owns(&L.s, i) && n-- == 0) return i;
	return 0;
}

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
enum { I_LOCK, I_BOLT, I_NUT, I_FIST, I_HEART, I_SHIELD, I_HAND, I_EYE, I_NOTE, I_ARM, I_CUP, I_DIE, I_AGAIN, I_HOME, I_BELL, I_GLASS, I_WING, I_CAT, I_BONE, I_GHOST, I_BALL, I_BEER, I_CASE, I_COINS, I_BREAD };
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
	{ 0x84, 0x78, 0xFC, 0xDC, 0xBC, 0x02 } };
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
	CAPITAL, PISTOL, ABSURD, FORMAL, CURIOUS, FLASKS, SOY, DINNERS, HOT, FLUID, SMOKES, LIGHTER, BIRCH, BAJTEK, SHOES, BREW, BEATS, FISTS = BEATS + 4, LEGS, SPELLS, ROWS_MORE = SPELLS + SP_ALL };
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
	"Metronome", "The 7:23", "Dark lantern", "Stub of chalk", "Sure fists", "Strong legs" };	/* and the spells: loti_spells */
#define WHAT(k)	((int) (k) < (int) CCI_KINDS ? loti_things[k] : more[(int) (k) - (int) CCI_KINDS])
#define FIRST	3			/* the map, the people and the quests come before his things */
static int row[ROWS_MORE];
static int dusty;			/* choosing: 1 what becomes a form, 2 what is reviewed */

static int carries(void)
{
	int i, n = 0;

	for (i = 0; i < CCI_KINDS; i++) if (L.s.pack[i]) row[n++] = i;
	if (L.s.pebbles) row[n++] = PEBBLES;
	if (L.s.dollars) row[n++] = DOLLARS;
	if (L.s.euros) row[n++] = EUROS;
	if (L.s.empties) row[n++] = EMPTIES;
	if (L.s.cider) row[n++] = CIDER;
	if (L.s.known & CCK_VALENTINE) row[n++] = VALENTINE;
	if (L.s.quest & CCQ_DIPLOMA) row[n++] = DIPLOMA;
	if (L.s.quest & CCQ_GUM) row[n++] = GUM;
	if (L.s.comb && L.s.comb != CC_GIVEN) row[n++] = COMB;
	if (L.s.torch & CC_TORCH) row[n++] = TORCH;
	if (L.s.trumpet) row[n++] = TRUMPET;
	if (L.s.flower) row[n++] = FLOWER;
	if (L.s.lettuce) row[n++] = LETTUCE;
	if (L.s.errand) row[n++] = LADDER + L.s.errand - 1;
	if (L.s.tour & CCU_SPIKE) row[n++] = SPIKE;
	if (L.s.tour & CCU_THORN) row[n++] = THORN;
	if (L.s.tour & CCU_CARD) row[n++] = CARD;
	if (L.s.zogg == CCO_INDEX || L.s.zogg == CCO_SIGNED) row[n++] = INDEX;
	if (L.s.cab & CCX_CRYSTAL) row[n++] = CRYSTAL;
	if (L.s.cab & CCX_REMOTE) row[n++] = REMOTE;
	else if (L.s.cab & CCX_BLIP && L.s.remote) row[n++] = BLIP;
	if (L.s.tickets) row[n++] = TICKET;
	if (L.s.weather & CCW_EARS) row[n++] = EARS;
	if (L.s.weather & CCW_HAS) row[n++] = UMBRELLA;
	if (L.s.george & CCY_BLASTER) row[n++] = BLASTER;
	if (L.s.george & CCY_DEVICE) row[n++] = DEVICE;
	if ((L.s.house & CCP_STATE) == CCP_FLOOR) row[n++] = SPEECH;
	if (L.s.acts & CCA_HAS) row[n++] = ACTS;
	for (i = 0; i < 5; i++)			/* the box, and the four from CCB_NOTE on */
		if (L.s.box & (i ? CCB_NOTE << (i - 1) : CCB_BOX)) row[n++] = BOX + i;
	i = CC_HOMED(&L.s);
	if (i == CCO_CASE || i == CCO_STILL) row[n++] = i == CCO_CASE ? CASE : STILL;
	else if (i >= CCO_BARREL) row[n++] = HOMED + (i >= CCO_LETTER ? i - CCO_LETTER + 2 : i - CCO_BARREL);
	i = CC_STAGE(&L.s);
	if (i == 4) row[n++] = BECAME + CC_END(&L.s) - 1;
	else if (i) row[n++] = WORD + (i == 1 ? CC_OPENER(&L.s) : 3 + CC_TOLD(&L.s));
	if (L.s.joy) row[n++] = JOY;
	if ((L.s.quest & (CCQ_APPLE | CCQ_DONE)) == CCQ_APPLE) row[n++] = APPLE;
	if (L.s.pierog == 1) row[n++] = PIEROG;
	if (L.s.straw & CCZ_HAS) row[n++] = ZEAL;
	if (L.s.list & CCL_STAMP) row[n++] = STAMP;
	else if (L.s.list & CCL_HAS) row[n++] = LIST;
	if (L.s.round & CCO_CAP) row[n++] = CAP;
	if (L.s.round & CCO_MIRROR) row[n++] = MIRROR;
	if (L.s.round & CCO_REVIEW) row[n++] = REVIEW;
	if (L.s.round & CCO_METERS) row[n++] = METERS;
	if ((L.s.sparks & 15) > L.s.sparks >> 4) row[n++] = SPARKS;
	if (L.s.sphinx & CCR_PITA) row[n++] = PITA;
	if (L.s.sphinx & CCR_ORANGE) row[n++] = ORANGE;
	i = L.s.court;
	if (i >= CCT_ADJOURNED) row[n++] = COURT_END + i - CCT_ADJOURNED;
	else if (i && i != CCT_SIGNED) row[n++] = CARRIES + i - 1;
	i = L.s.hour;
	if (i >= CCH_HUNG) row[n++] = HOUR_END + i - CCH_HUNG - (i >= CCH_BED2);
	else if (i) row[n++] = CARRIES + 3 + i - 1;
	i = L.s.cure;
	if (i >= CCX_OILED) row[n++] = CURE_END + i - CCX_OILED;
	else if (i) row[n++] = CARRIES + 6 + i - 1;
	if (L.s.loan & 0x80) row[n++] = LOANED;
	if (L.s.haunt & CCG_BOOK) row[n++] = CAPITAL;
	if (L.s.haunt & CCG_PISTOL) row[n++] = PISTOL;
	if (L.s.absurd) row[n++] = ABSURD;
	if (L.s.formal) row[n++] = FORMAL;
	if (L.s.curious) row[n++] = CURIOUS;
	if (L.s.soy) row[n++] = SOY;
	if (L.s.dinners) row[n++] = DINNERS;
	if (L.s.pubs & CCU_FLUID) row[n++] = FLUID;
	if (L.s.smokes & CCZ_PACKET) row[n++] = SMOKES;
	if (L.s.smokes & CCZ_LIGHTER) row[n++] = LIGHTER;
	if (L.s.wares & CCW_BIRCH) row[n++] = BIRCH;
	if (L.s.wares & CCW_BAJTEK) row[n++] = BAJTEK;
	if (CC_TICK(&L.s) >= CCT_BEATS && CC_TICK(&L.s) <= CCT_CHALK) row[n++] = BEATS + CC_TICK(&L.s) - CCT_BEATS;
	if (CC_SHOES(&L.s)) row[n++] = SHOES;
	if (L.s.brew || CC_HAS_ON(&L.s, CC_CRAFT)) row[n++] = BREW;
	if (L.s.flasks) row[n++] = FLASKS;
	row[n++] = SPELLS + CC_BORN_A(&L.s);
	row[n++] = SPELLS + CC_BORN_G(&L.s);
	for (i = 0; i < SP_ALL; i++) if (L.s.learnt >> i & 1) row[n++] = SPELLS + i;
	if (CC_HEAT(&L.s)) row[n++] = HOT;
	row[n++] = FISTS; row[n++] = LEGS;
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
			i = n >= CC_NOST && n <= CC_BARGAIN ? n - CC_NOST : n == CC_GLUTEN ? 9 : cc_craft(n) == CCP_LOCKS ? 10 : -1;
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
	else if (k >= BEATS && k < FISTS) tell(WHAT(k), SAY_TICK_HOLD_1 + k - BEATS);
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
	char on[GUI_COLS + 1];
	const char *hint;
	int pic, sel = 0, top = 0, things = 0, count, at, i, k, n;

	loti_start(LF_PIECES | LF_GRAPH);
	discord(tm->tm_year + 1900, tm->tm_yday, &d);
	discord_text(&d, all);
	date = strchr(all, ',') + 2;		/* the week's day into the title */
	date[-2] = 0;
	sprintf(title, "%s's things, %s", loti_name(), all);
	if (strlen(title) > GUI_COLS - 1) sprintf(title, "%s's bag, %s", loti_name(), all);
	pull(gold);
	while (thing(things)) things++;
	for (;;) {
		count = FIRST + things + carries();
		if (sel >= count) sel = count - 1;
		gui_clear();
		gui_title(title);
		gui_text(1, 8, date, 0);
		gui_text(1, 14, gold, 0);
		if (L.s.coins) {
			sprintf(line, "%d$", L.s.coins);
			gui_text(GUI_W - 4 * (int) strlen(line) - 1, 8, line, 0);
		}
		if (sel < top) top = sel;
		if (sel >= top + ROWS) top = sel - ROWS + 1;
		if (count == FIRST) gui_center(43, "Nothing else yet. Ask a rat.", 0);
		for (i = 0; i < ROWS && top + i < count; i++) {
			at = top + i >= FIRST + things ? row[top + i - FIRST - things] : -1;
			pic = -1;
			if (top + i == 0) strcpy(line, "  Map of Warsaw");
			else if (top + i == 1) strcpy(line, "  People met");
			else if (top + i == 2) strcpy(line, "  Quests");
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
				sprintf(line, n < CC_SURE ? "  %-14s+%d%%  %u/%u" : "  %-14s+%d%%", WHAT(at), n, (unsigned) L.s.hits, CC_HITS << n);
			} else if (at == LEGS) sprintf(line, "  %-14s+%d  %u/%u", WHAT(at), CC_LEGS_LIFE * L.s.legs,
				(unsigned) L.s.steps, (unsigned) (CC_LEGS << L.s.legs));
			else if (at == SHOES) sprintf(line, CC_LUCKY(&L.s) ? "  %-14s%d  luck +%d%%" : "  %-14s%d", WHAT(at), CC_SHOES(&L.s), 5 * CC_LUCKY(&L.s));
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
			else if (at >= CCI_KINDS) sprintf(line, "  %s", WHAT(at));
			else if (at >= 0) {
				n = sprintf(line, CC_PLAIN >> at & 1 ? "  %-13s%d/%d" : "  %-12s%2d", WHAT(at), L.s.pack[at], CC_FEW);
				if (CC_FROZEN(&L.s, at)) strcpy(line + n, "   in review");
				else if (at == CCI_WINE) sprintf(line + n, "  magic %d/%d", L.s.mp, L.s.mpmax);
				else if (at == CCI_BEER) sprintf(line + n, "  life %d/%d", L.s.hp, L.s.hpmax);
			}
			else {
				n = thing(top + i - FIRST);
				if (!piece_head(L.f.reg, n, &piece)) piece.h.name[0] = 0;
				if (CC_CLOTHES(n)) sprintf(line, "%c   %-18sclothes", slot(n) >= 0 ? '*' : ' ', piece.h.name);
				else {
					sprintf(line, "%c   %-27s", slot(n) >= 0 ? '*' : ' ', piece.h.name);
					level(line, cc_craft(n));
					pic = n == CC_GLUTEN ? I_BREAD : icon[n - 1];
				}
			}
			if (top + i == sel) gui_fill(0, 21 + 7 * i, GUI_W - 1, 27 + 7 * i, 1);
			gui_text(2, 21 + 7 * i, line, top + i == sel);
			if (pic >= 0) gui_bits8(9, 21 + 7 * i, icons[pic], 6, top + i == sel);
		}
		at = sel >= FIRST + things ? row[sel - FIRST - things] : -1;
		hint = dusty ? dusty == 2 ? "OK stamp it   Back" : "OK make it a form   Back" : sel < FIRST ? "OK open   Back" : at == CCI_WINE || at == CCI_BEER ?
			"OK drink   < leave one   Back" : at == COMB ?
			"OK play   < comb hair   Back" : at == CIDER || at == FLASKS ? "OK drink   Back" : at >= SPELLS ? "OK use it   * in use   Back" : at == PIEROG || at == PITA || at == SOY || at == DINNERS ? "OK eat   Back" :
			at == BIRCH ? "OK wash   Back" : at == SHOES ? "OK give one   Back" : at == BREW ? "OK drink or brew   Back" : at == ZEAL || at == STAMP || at == BLASTER || at == NUT || (at >= MIRROR && at <= METERS) ? "OK use   Back" : at >= CCI_KINDS ? "OK look   Back" :
			at >= 0 ? "OK look   < leave one   Back" : "OK on/off   * in use   Back";
		if (at < 0 && sel >= FIRST) {
			for (i = n = 0; i < CC_USED; i++) n += L.s.worn[i] != 0;
			if (!CC_CLOTHES(thing(sel - FIRST))) { sprintf(on, "OK on/off   * %d of %d on   Back", n, CC_USED); hint = on; }
		}
		gui_text(1, 58, hint, 0);
		gui_flush();
		LOTI_TOUCH_LIST(21, 7, ROWS, GUI_W, &sel, top, count, 0, hint);
		k = loti_key(KEY_OK | KEY_BACK | KEY_LEFT, KEY_UP | KEY_DOWN);
		if (dusty && (k == KEY_BACK || k == KEY_OK)) {
			n = dusty;
			dusty = 0;
			if (k == KEY_OK && n == 2) tell(WHAT(REVIEW), at < 0 || !cc_review(&L.s, at) ?
				SAY_REVIEW_NO : L.s.frozen ? SAY_REVIEW_DONE : SAY_REVIEW_FREE);
			else if (k == KEY_OK) tell("Jar of dust", at >= 0 && at < CCI_KINDS && cc_dust(&L.s, at) ?
				SAY_DUST_DONE : SAY_DUST_NO);
			continue;
		}
		if (dusty && k == KEY_LEFT) continue;
		if (k == KEY_BACK) loti_scene(CCS_WALK);
		if (k == KEY_UP) sel = (sel + count - 1) % count;
		if (k == KEY_DOWN) sel = (sel + 1) % count;
		if (k == KEY_LEFT && at >= 0 && at < CCI_KINDS && CC_TAKE(&L.s, at)) L.s.left = (uint8_t) (at + 1);
		if (k == KEY_LEFT && at == COMB) tell(WHAT(COMB), SAY_COMB_HAIR);
		if (k == KEY_OK) {
			if (sel < FIRST) loti_scene(sel == 2 ? CCS_QUESTS : sel ? CCS_PEOPLE : CCS_MAP);
			if (at >= 0) use(at);
			else toggle(thing(sel - FIRST));
		}
	}
}
