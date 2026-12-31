/* SPDX-License-Identifier: GPL-3.0-or-later
 * pieces - the code of the pieces, compiled once for each line of pieces.txt
 * (PIECE and LEVEL come from there).  One function, no data, no calls but
 * e->roll: it runs from wherever it was loaded.
 */
#include "piece.h"
#include "says.h"

#ifndef PIECE_NAMES
#define PIECE_NAMES
enum { LOCKS = 1, ELECTRO, DISMANTLE, MELEE, REGEN, SHIELD, TELEKIN, HIDE,
	CAP, BOOTS, SLEEPY, PROUD, PLAYFUL, HUNTER, TRAM, VENT, CAMERA, VENDING,
	GUST, RADIO, SIREN, KLOBUK,
	GIEWONT, SKARBNIK, TWARDOWSKI, LUCE, BOTTLE, BATJOHN,
	BARBARA, KNIGHT, DANCE, FOX, ANATOL, BREAD,
	BISON, HILARY, MATTI, VALUTOR, SEBASTIAN, STOP, BROKEN, JANUSZ, HIPSTER, PART, FRANCIS, DANDELION, ZBYSZEK, GRATE,
	TOLEK, STEELMAN, MOLE, SPADE, ROMEK,
	TRADER, ANGEL, SILENCE, REVIEW, KORY, MIRON, ZOFIA, GHOST, THESIS, ALIEN,
	UBU, FLORA, BALDY, BONEH, BARTOSH, LETTUCE,
	ADMIRAL, RINGER, BALWAN,
	SINDBAD, SHIP, ERNEST, TRAINBOT, MOOSE, JOHNNY, ANDREW, IREK, LOCAL, SECRET,
	STRENGTH, CULTURE, ZOGG, SAUCER, FARE, TICKETS, BEAMER,
	XMAS, UMBRELLAS, LITMUS, TRAPIST, GEORGE, PICK, DANCER, BEGS,
	BREAK, THROW, KREDA, NIKE, PARL, PIGEON,
	PRES, ASKING, BOGNA, KUBA, BRONKA, TADEK,
	RERUN, HOMING, COP, PEND, EDEK, ASTRO, QUINT, WANDA, QUIZ, RPT, TEST,
	VOICE, OLA, BORYS, STAS, LENA, PAWEL, KRYSIA, HENIEK, BEAR,
	WAYO, WAYM, SLIP, WAYE, WAYW, SLAB, PAF, BAL,
	OPEN, PRESS, WIESIA, ZENEK, MARIAN, BOZENA, IGNACY,
	BELL, PLUMB, CHOMP, GOAT, AGENT, GERALD, ZENON, HOLE, MIETEK, WOODCHUCK, SPHINX,
	JUDGE, LAWY, JAIL, LIBG, THIEF, WRIT, BONG, BEEK, QGK, LABEL, GAZE, HOOK, DOC, CHEM, BAKER, SOUL, NURSE, ROBOT, PLANK, CLOCK, SHADOW, LOAN, AUCT, DET, LAST, NEIGH, POSTBOX, HUSH, RADEK, HAUNT, BOOTH, STALL, HUDU, DINNERS, RAMEN, CHERRY, KEBAB, RYSZARD,
	MOOD, BRITTLE, TUNER, TERESA, BOGUMIL, RELEVE, NEARLY, CATLADY, GLASSMAN, STUDY, TEACHER, LOCKED };
#endif

#ifndef PIECE_FN
#define PIECE_FN piece
#endif

#define UP(v, most, n)	((v) = (uint8_t) ((v) + (n) > (most) ? (most) : (v) + (n)))
#define DOWN(v, n)	((v) = (uint8_t) ((v) > (n) ? (v) - (n) : 0))

/* The first words of a guest.  What the card remembers for this place may be of
 * whoever stood here in an older game, so it begins at 0. */
#define HELLO(ch, line)	if (e->event == PE_ENTER) { \
		if (own[3] != (ch)) { own[0] = own[1] = own[2] = 0; own[3] = (ch); e->say = (line); } \
		return 0; }

/* A speech of more lines: first a, then b and k that follow it in says.txt.
 * What is still to come lies in own[0] to own[2]; own[2] also has ONCE. */
#define TALK(a, b, k)	do { \
		e->say = (a); own[0] = (uint8_t) (b); own[1] = (uint8_t) ((b) >> 8); \
		own[2] = (uint8_t) ((own[2] & 0x80) | (k)); e->what |= PW_MORE; } while (0)
#define SPEAKS	if (e->event == PE_THING && own[3] == 'T' && (own[0] | own[1])) { \
		n = own[0] | own[1] << 8; \
		if (own[2] & 0x7F) { TALK(n, n + 1, (own[2] & 0x7F) - 1); } \
		else { e->say = (uint16_t) n; own[0] = own[1] = 0; } \
		return 0; }
/* A line before the others, the first time only. */
#define ONCE(line)	if (!(own[2] & 0x80)) { \
		own[2] |= 0x80; e->what |= PW_MORE; e->say = (line); return 0; }
/* Who has lost his part is gone: one line where he stood, once. */
#define GONE(line)	do { \
		if (e->event == PE_ENTER && own[3] != 'G') { own[3] = 'G'; e->say = (line); } \
		return 0; } while (0)
#define ASK(line)	do { e->what |= PW_ASK; e->say = (line); return 0; } while (0)
#define PLAIN(s)	((s)->steps / 23 % 3 == 0)
#define DUE(at)		((at) != CC_ROUND115(s))
#define PAY(at)		((at) = CC_ROUND115(s))

int PIECE_FN(PieceEnv *e)
{
	CcState *s = e->s;
	CcTurn *t = e->t;
	uint8_t *own = e->own;
	int n;

	(void) s; (void) t; (void) own; (void) n;
	switch (PIECE) {
	/*---- skills ----*/
	case LOCKS:
		return e->thing <= PT_SAFE && e->arg <= LEVEL;
	case ELECTRO:
		if (e->event == PE_THING) return e->thing == PT_CAMERA && e->arg <= LEVEL;
		if (!(e->being & CCB_MACHINE) || e->roll(s, 20) < 14 - 4 * LEVEL) return 0;
		t->stun = 1;
		return 1;
	case DISMANTLE:			/* slower than a key, but anything */
		if (e->event == PE_THING)
			return e->thing <= PT_SAFE && e->roll(s, 20) >= 8 + 4 * (e->arg - LEVEL);
		if (e->being & CCB_MACHINE) t->dmg += 2 * LEVEL;
		return 0;
	case MELEE:
		t->hit += LEVEL; t->dmg += LEVEL;
		return 0;
	case REGEN:
		t->heal += LEVEL;
		return 0;
	case SHIELD:
		t->armor += LEVEL;
		return 0;
	case TELEKIN:			/* far things, and a push */
		if (e->event == PE_THING) return e->thing == PT_FAR && e->arg <= LEVEL;
		if (e->roll(s, 20) < 13 - 3 * LEVEL) return 0;
		t->stun = 1;
		return 1;
	case HIDE:			/* for LEVEL + 1 turns */
		t->hidden = LEVEL + 1;
		return 1;
	case SILENCE:			/* after the encore: nobody hears him up there */
		e->what |= PW_PASS;
		return 1;
	case STRENGTH:
		t->twice = 1;
		return 0;
	case BREAK:
		t->rest = 1;
		return 1;
	case BELL:			/* from habit they step aside: the living only */
		if (e->being & (CCB_MACHINE | CCB_BLIND)) return 0;
		t->rest = 1;
		return 1;
	case THROW:			/* lotifight.c lets it happen once a fight */
		t->again = 1;
		return 0;
	case RERUN:			/* lotifight.c knows what was thrown */
		t->rerun = 1;
		return 1;
	case BRITTLE:			/* the half of the magic is in CC_COST */
		t->armor -= 2;
		return 0;
	case MOOD:			/* lotiui.c */
	case HOMING:			/* lotibag.c, on a roof */
		return 0;
	/*---- clothes ----*/
	case CAP:			/* warm ears: a little life each turn */
		if (e->roll(s, 2) == 1) t->heal++;
		return 0;
	case BOOTS:			/* sure feet */
		t->hit++;
		return 0;
	/*---- tempers; own[0]: what it thinks of Loti, own[1]: meetings.  Who ran
	 * after him (arg) came from another street (piece_calm) and fights; who
	 * wants no fight has a piece of advice for him every other time. ----*/
	case SLEEPY:			/* wakes up one time in four */
		if (!(e->being & CCB_TEMPER)) return 0;
		UP(own[1], 255, 1);
		if (e->arg) { e->what |= PW_FIGHT; return 0; }
		if (e->roll(s, 4) == 1) { e->what |= PW_FIGHT; e->say = SAY_CAT_WOKEN; }
		else { e->what |= PW_PASS; e->say = own[1] & 1 ? SAY_CAT_TIP1 + e->roll(s, 8) - 1 : SAY_CAT_SLEEPS; }
		return 0;
	case PROUD:			/* once beaten, it respects Loti */
		if (!(e->being & CCB_TEMPER)) return 0;
		if (e->event == PE_AFTER) { if (e->arg == CCR_WON) own[0] = 1; return 0; }
		UP(own[1], 255, 1);
		if (e->arg && own[0]) { e->what |= PW_FIGHT; return 0; }
		if (own[0]) { e->what |= PW_PASS; e->say = own[1] & 1 ? SAY_CAT_TIP1 + e->roll(s, 8) - 1 : SAY_CAT_NODS; }
		else { e->what |= PW_FIGHT; e->say = SAY_CAT_PROUD; }
		return 0;
	case PLAYFUL:			/* takes some magic, leaves some warmth */
		if (!(e->being & CCB_TEMPER)) return 0;
		if (e->arg) { e->what |= PW_FIGHT; return 0; }
		UP(own[1], 255, 1);
		DOWN(s->mp, 2);
		UP(s->hp, s->hpmax, 2);
		e->what |= PW_PASS;
		e->say = own[1] > 2 ? SAY_CAT_FRIEND : SAY_CAT_PLAYS;
		return 0;
	case HUNTER:			/* learns from every fight */
		if (!(e->being & CCB_TEMPER)) return 0;
		if (e->event == PE_MEET) {
			UP(own[1], 255, 1);
			e->what |= PW_FIGHT;
			e->say = own[0] ? SAY_CAT_KNOWS : SAY_CAT_HUNTS;
		} else if (e->event == PE_AFTER) UP(own[0], 3, 1);
		else t->armor -= own[0];
		return 0;
	/*---- places ----*/
	case TRAM:			/* look both ways */
		n = e->roll(s, 20);
		if (n > 3) return 0;
		if (s->hp > 3) DOWN(s->hp, 3);
		e->say = SAY_TRAM;
		return 0;
	case VENT:			/* warm again after 40 steps */
	case VENDING:			/* one can in it, for good */
		n = own[0] | own[1] << 8;	/* the steps when it was used */
		if (PIECE == VENDING ? own[2] :
		    own[2] && (uint16_t) (s->steps - n) < 40) return 0;
		own[0] = (uint8_t) s->steps; own[1] = (uint8_t) (s->steps >> 8); own[2] = 1;
		if (PIECE == VENT) { UP(s->hp, s->hpmax, 5); e->say = SAY_VENT; }
		else { UP(s->mp, s->mpmax, 6); e->say = SAY_VENDING; }
		return 0;
	case CAMERA:			/* being watched is tiring */
		if (s->favour == CCF_UNSEEN || CC_IS_DENIAL(s)) return 0;
		DOWN(s->mp, 1);
		if (own[0] == 0) { own[0] = 1; e->say = SAY_CAMERA; }
		return 0;
	case GUST:			/* on the roofs */
		if (e->roll(s, 20) > 3 || CC_SINCE(s, s->still) < CC_LATER) return 0;
		if (s->weather & CCW_HAS) { e->say = SAY_UMBRELLA_GUST; return 0; }
		if (s->hp > 2) DOWN(s->hp, CC_FALL(s, 2));
		e->what |= PW_FALL;
		e->say = SAY_GUST;
		return 0;
	case SIREN:			/* two sisters; fate says which one is kind */
		if (!((s->fate ^ LEVEL) & 1)) {
			if (own[0]) { e->say = SAY_SIREN_AGAIN; return 0; }
			if (!s->venom && !s->immortal) s->venom = 1;
			e->say = s->venom ? SAY_SIREN_BITES : SAY_SIREN_FAILS;
		} else if (own[0] == 0) {
			s->immortal = CC_IMMORTAL;
			s->venom = 0;
			e->say = SAY_SIREN_GIVES;
		} else if (s->venom) {
			s->venom = 0;
			e->say = SAY_SIREN_HEALS;
		} else e->say = SAY_SIREN_AGAIN;
		own[0] = 1;
		return 0;
	case KLOBUK:			/* warm it once, and it steals for Loti */
		n = own[0] | own[1] << 8;	/* the steps when it last gave */
		if (own[3] != 'K') {		/* own[2]: times it gave */
			if (s->mp < CC_COST(s, 3)) { e->say = SAY_KLOBUK_COLD; return 0; }
			s->mp = (uint8_t) (s->mp - CC_COST(s, 3));
			own[2] = 0; own[3] = 'K';
			e->say = SAY_KLOBUK_WET;
		} else {
			if ((uint16_t) (s->steps - n) < 23) { e->say = SAY_KLOBUK_BUSY; return 0; }
			UP(s->hp, s->hpmax, 5);
			s->mp = s->mpmax;
			if (own[2]++ % 5 == 0) { e->what |= PW_GIFT; e->say = SAY_KLOBUK_GIFT; }
			else e->say = SAY_KLOBUK_GIVES;
		}
		own[0] = (uint8_t) s->steps; own[1] = (uint8_t) (s->steps >> 8);
		return 0;
	case GIEWONT:			/* advice, all of it for another universe */
		if (own[0] == 0) e->say = SAY_GIEWONT;
		else e->say = (uint16_t) (SAY_ADVICE + (own[0] - 1) % SAY_ADVICES);
		own[0] = own[0] == SAY_ADVICES ? 1 : own[0] + 1;
		return 0;
	case SKARBNIK:			/* shares his bread, once in 23 steps */
		n = own[0] | own[1] << 8;
		if (own[2] && (uint16_t) (s->steps - n) < 23) { e->say = SAY_SKARBNIK_DARK; return 0; }
		own[0] = (uint8_t) s->steps; own[1] = (uint8_t) (s->steps >> 8); own[2] = 1;
		s->hp = s->hpmax;
		e->say = SAY_SKARBNIK;
		return 0;
	case TWARDOWSKI:		/* his mirror: life and magic change places */
		n = s->hp;
		s->hp = (uint8_t) (1 + s->mp * (s->hpmax - 1) / s->mpmax);
		s->mp = (uint8_t) (n * s->mpmax / s->hpmax);
		e->say = own[0] ? SAY_TWARDOWSKI2 : SAY_TWARDOWSKI;
		own[0] = 1;
		return 0;
	/* In 1.0 and 1.1 others stood where Luce Brie, Bat Barbara and the knight
	 * are, and the card still has what those remembered.  The letter in own[3]
	 * says that it has been sorted out; what a guest wrote himself stays. */
	case LUCE:			/* nobody can tell what he does, but for amarena... */
		if (own[3] != 'L') {	/* a proud cat: own[0] beaten, own[1] meetings */
			/* every lesson left a level (pieces 10 to 12) in the bag, and
			 * the second one came after five wins */
			n = (s->bag[1] >> 1 & 1) + (s->bag[1] >> 2 & 1) + (s->bag[1] >> 3 & 1);
			if (own[0] < 2 && own[1] > 1) n = 0;
			if (own[1] > n) own[1] = (uint8_t) n;
			own[3] = 'L';
		}
		if (!CC_TAKE(s, CCI_WINE)) {
			if (e->roll(s, 2) == 1) { e->what |= PW_FIGHT; e->being = CC_LUCE; e->say = SAY_LUCE_THIRST; }
			else e->say = SAY_LUCE_WAIT;
			return 0;
		}
		s->known |= CCK_ALLY;
		n = s->wins - own[0];		/* a lesson, and the next after 5 wins */
		if (own[1] < 3 && (own[1] == 0 || n < 0 || n >= 5)) {
			e->say = own[1] ? SAY_LUCE_MORE : SAY_LUCE;
			e->what |= PW_GIFT;
			e->arg = 10;		/* Hand to hand I */
			own[0] = s->wins;
			own[1]++;
		} else e->say = SAY_LUCE_DRINKS;
		return 0;
	case BOTTLE:			/* somebody leaves a new one after 100 steps */
		n = own[0] | own[1] << 8;
		if (own[2] && (uint16_t) (s->steps - n) < 100) { e->say = SAY_BOTTLE_NONE; return 0; }
		if (!CC_PUT(s, CCI_WINE)) { e->say = SAY_PACK_FULL; return 0; }
		own[0] = (uint8_t) s->steps; own[1] = (uint8_t) (s->steps >> 8); own[2] = 1;
		e->say = SAY_BOTTLE;
		return 0;
	case BATJOHN:			/* does nothing, and looks like much more; but he
					 * remembers: own[0] met, own[1] times poked */
		if (e->event == PE_ENTER) {
			s->known |= CCK_JOHN;
			if (own[0] == 0) { own[0] = 1; e->say = SAY_BAT; }
			return 0;
		}
		if ((s->known & (CCK_CAMERA | CCK_PHOTO)) == CCK_CAMERA && !s->pack[CCI_CAMERA]) {
			(void) CC_PUT(s, CCI_CAMERA);
			e->say = SAY_BAT_CAMERA;
			return 0;		/* Loti knows what to ask for */
		}
		s->known |= CCK_POKED;
		e->say = own[1] & 1 ? SAY_BAT_LATIN : SAY_BAT_AVE;
		own[1] += own[1] < 254 ? 1 : -1;	/* "very often" */
		return 0;
	case BARBARA:			/* his wife, in her bar; own[0]: she has asked, */
		if (own[3] != 'W') {	/* a radio: own[0] was its next transmission */
			if (own[0] > 1 || !(s->known & CCK_BARBARA)) own[0] = 0;
			own[3] = 'W';
		}
		if (e->event != PE_THING) return 0;	/* own[1]: and thanked for news of him */
		if (e->thing != PT_PUB) {	/* from the street: only the door */
			e->what |= PW_SCENE;
			e->arg = CCS_BAR;
			return 0;
		}
		s->known |= CCK_BARBARA;
		if (!(s->known & CCK_JOHN)) {
			if (own[0] == 0) { own[0] = 1; e->say = SAY_BARBARA; }
		} else if (own[1] == 0) {	/* until there is room she waits with it */
			if (CC_PUT(s, CCI_WINE)) { own[1] = 1; e->say = SAY_BARBARA_KNOWS; }
			else e->say = SAY_PACK_FULL;
		}
		return 0;
	case KNIGHT:			/* a chess knight, and he is mad */
		if (own[3] != 'N') {	/* a proud cat: only it counted in own[1] */
			if (own[1] && !(s->quest & CCQ_DIPLOMA)) own[0] = 0;
			own[1] = 0; own[3] = 'N';
		}
		if (e->event == PE_ENTER) {
			if (own[0] == 0) { own[0] = 1; e->say = SAY_KNIGHT; }
		} else if (s->quest & CCQ_DIPLOMA && CC_SHOD(s) == CCK_SHOD) e->say = SAY_KNIGHT_BOWS;
		else { e->what |= PW_SCENE; e->arg = CCS_ROOM; }
		return 0;
	case DANCE:			/* only with a diploma, or between the dances
					 * only with the Order of the Potato */
		if (!CC_DANCE(s->steps)) {
			if (e->event == PE_ENTER) {
				if (own[1] != 'Q') { own[1] = 'Q'; e->say = SAY_QUIET; }
			} else if (!s->potato) {
				e->say = (uint16_t) (SAY_GUARD_ORDER + own[2] % 3);
				own[2] = (uint8_t) ((own[2] + 1) % 3);
			} else if (s->pack[CCI_REACTOR] || CCH_HAS(s->hipster, 3)) e->say = SAY_PART_NONE;
			else { (void) CC_PUT(s, CCI_REACTOR); s->reactor = CCE_PALACE; e->say = SAY_TAKE_REACTOR; }
			return 0;
		}
		if (e->event == PE_ENTER) {
			if (own[0] == 0) { own[0] = 1; e->say = SAY_DANCE; }
		} else if (!(s->quest & CCQ_DIPLOMA)) e->say = SAY_DANCE_DOOR;
		else { e->what |= PW_SCENE; e->arg = CCS_ROOM; }
		return 0;
	case FOX:			/* gum for wisdom */
		if (e->event == PE_ENTER) {
			if (own[0] == 0) { own[0] = 1; e->say = SAY_FOX; }
		} else if (s->quest & CCQ_FOX) e->say = SAY_FOX_AFTER;
		else if (s->quest & CCQ_GUM) {
			s->quest = (uint8_t) ((s->quest & ~CCQ_GUM) | CCQ_FOX);
			e->say = SAY_FOX_WISDOM;
		} else e->say = SAY_FOX_WAITS;
		return 0;
	case ANATOL:			/* and his horse; for bread, a parable */
		if (CC_ROUND(s->steps) != LEVEL - 1) return 0;	/* he is elsewhere */
		if (e->event == PE_ENTER) {
			if (own[0] != 'A') { own[0] = 'A'; e->say = SAY_ANATOL; }
			return 0;
		}
		if (!CC_TAKE(s, CCI_BREAD)) { e->say = SAY_ANATOL_ASKS; return 0; }
		n = (s->fate >> 1 & 7) % CC_PARABLES;	/* all five before one again */
		s->fate = (uint8_t) ((s->fate & ~0x0E) | (n + 1) % CC_PARABLES << 1);
		s->tale = (uint8_t) (CCT_PARABLE + n);
		e->what |= PW_SCENE;
		e->arg = CCS_TALE;
		return 0;
	case BREAD:			/* people hang it out; a new bag after 50 steps */
		n = own[0] | own[1] << 8;
		if (own[3] == 'B' && (uint16_t) (s->steps - n) < 50) { e->say = SAY_BREAD_NONE; return 0; }
		if (!CC_PUT(s, CCI_BREAD)) { e->say = SAY_PACK_FULL; return 0; }
		own[0] = (uint8_t) s->steps; own[1] = (uint8_t) (s->steps >> 8); own[3] = 'B';
		e->say = SAY_BREAD;
		return 0;
	case BISON:			/* four in the mud; own[0], [1]: when they last */
		n = own[0] | own[1] << 8;	/* let Loti rest, own[3]: seen */
		if (!(s->quest & CCQ_BISON)) {
			s->known |= CCK_BISON;
			if (e->event == PE_ENTER) {
				if (own[3] != 'Z') { own[3] = 'Z'; e->say = SAY_BISON; }
				return 0;
			}
			if (!CC_TAKE(s, CCI_WINCH)) { e->say = SAY_BISON_WAIT; return 0; }
			s->quest |= CCQ_BISON;
			s->mp = s->mpmax;
			e->say = SAY_BISON_FREE;
		} else {
			if (e->event == PE_ENTER) return 0;
			if ((uint16_t) (s->steps - n) < 23) { e->say = SAY_BISON_NOD; return 0; }
			e->say = SAY_BISON_REST;
		}
		s->hp = s->hpmax;
		own[0] = (uint8_t) s->steps; own[1] = (uint8_t) (s->steps >> 8);
		return 0;
	case HILARY:			/* he takes any beer, for nothing or for a winch */
		if (e->event == PE_ENTER) { e->say = SAY_HILARY; return 0; }
		n = s->known & CCK_BISON && !(s->quest & CCQ_BISON) && !s->pack[CCI_WINCH];
		if (!CC_TAKE(s, CCI_BEER)) { e->say = n ? SAY_HILARY_ASKED : SAY_HILARY_DRY; return 0; }
		if (n) (void) CC_PUT(s, CCI_WINCH);
		e->say = n ? SAY_HILARY_WINCH : SAY_HILARY_DRINKS;
		return 0;
	case MATTI:			/* their Bat Mateusz wants to take a picture */
		if (e->event == PE_ENTER) {
			if (own[3] != 'M') { own[3] = 'M'; e->say = SAY_MATTI; }
			s->known |= CCK_CAMERA;
		} else if (s->known & CCK_PHOTO) e->say = SAY_MATTI_AFTER;
		else if (CC_TAKE(s, CCI_CAMERA)) {
			s->known |= CCK_PHOTO | CCK_VALENTINE;
			e->say = SAY_MATTI_PHOTO;
		} else e->say = SAY_MATTI_WAITS;
		return 0;
	case VALUTOR:			/* an exchange: walk in (lotivalutor.c) */
		if (e->event == PE_ENTER) {
			if (own[3] != 'V') { own[3] = 'V'; e->say = SAY_VALUTOR; }
			return 0;
		}
		e->what |= PW_SCENE;
		e->arg = CCS_VALUTOR;
		return 0;
	case SEBASTIAN:			/* a dollar, and he has no more questions, ever;
					 * no dollar, and he beats Loti up, always */
		if (CC_ROUND(s->steps) != LEVEL - 1) return 0;	/* he is elsewhere */
		if (s->calm) {
			if (e->event == PE_THING) e->say = SAY_SEBA_CALM;
			return 0;
		}
		if (s->dollars && e->arg == 0) {
			e->what |= PW_ASK;
			e->say = SAY_SEBA_ASKS;
		} else if (s->dollars && e->arg == 1) {
			s->dollars--;
			s->calm = 1;
			e->say = SAY_SEBA_PAID;
		} else {
			if (!s->immortal) s->hp = (uint8_t) ((s->hp + 1) / 2);
			e->say = s->dollars ? SAY_SEBA_NO : SAY_SEBA_BROKE;
		}
		return 0;
	case STOP:			/* one ride for a dollar, and then no more trams */
		if (s->tram) return 0;
		if (e->event == PE_ENTER) {
			if (own[3] != 'T') { own[3] = 'T'; e->say = SAY_STOP; }
		} else if (s->dollars == 0) e->say = SAY_STOP_BROKE;
		else if (e->arg == 0) { e->what |= PW_ASK; e->say = SAY_STOP_ASKS; }
		else if (e->arg == 1) {
			s->dollars--;
			s->tram = 1;
			e->say = SAY_STOP_RIDE;
			e->what |= PW_RIDE;
			e->arg = CC_E;
		} else e->say = SAY_STOP_WALK;
		return 0;
	case BROKEN:			/* as far as it went; the bear may sit in it */
	case BEAR:			/* own[0]: what he says next, own[1]: which line */
		if (PIECE == BROKEN && !s->tram) return 0;
		if (PIECE == BROKEN && !(s->bear & CCM_TRAM && CC_BEAR_IN(s))) {
			if (e->event == PE_THING) e->say = SAY_BROKEN_KICK;
			else if (own[3] != 'T') { own[3] = 'T'; e->say = SAY_BROKEN; }
			return 0;
		}
		if (PIECE == BEAR && (s->bear & CCM_TRAM || !CC_BEAR_IN(s))) return 0;
		if (e->event == PE_ENTER) {
			if (s->bear & CCM_NIGHT) {	/* the game ended while he said it */
				s->bear &= (uint8_t) ~CCM_NIGHT;
				e->say = SAY_BEAR_GONE;
			} else if (PIECE == BROKEN) {
				if (own[3] != 'B') { own[0] = own[1] = 0; own[3] = 'B'; }
			} else if (own[3] != 'U') {
				own[0] = 1; own[1] = 0; own[3] = 'U';
				s->bear |= CCM_MET;
				e->what |= PW_MORE;
				e->say = SAY_BEAR;
			}
			return 0;
		}
		n = own[0];
		own[0] = 0;
		if (n == 1) { own[0] = 2; e->what |= PW_MORE; e->say = SAY_BEAR_1; }
		else if (n == 2) e->say = SAY_BEAR_2;
		else if (n == 3) { own[0] = 4; e->what |= PW_MORE; e->say = SAY_BEAR_NIGHT; }
		else if (n == 4) { s->bear &= (uint8_t) ~CCM_NIGHT; e->say = SAY_BEAR_GONE; }
		else if (n == 5) e->say = SAY_BEAR_KEEPS;
		else if (n == 6) e->say = SAY_BROKEN_KICK;
		else if (s->box & CCB_LODZ) {
			s->box &= (uint8_t) ~CCB_LODZ;
			s->bear |= CCM_HOME | CCM_NIGHT;
			s->steps += 23;
			s->hp = s->hpmax;
			s->mp = s->mpmax;
			s->venom = s->tipsy = 0;
			own[0] = 3;
			e->what |= PW_MORE;
			e->say = SAY_BEAR_TICKET;
		} else if (s->box & CCB_NUT && !(s->bear & CCM_FED)) {
			s->box &= (uint8_t) ~CCB_NUT;
			s->bear |= CCM_FED;
			if (PIECE == BROKEN) { own[0] = 5; e->what |= PW_MORE; }
			e->say = SAY_BEAR_NUT;
		} else if (PIECE == BROKEN) { own[0] = 6; e->what |= PW_MORE; e->say = SAY_BEAR_WAITS; }
		else if (s->tram && !(s->bear & CCM_ASKED)) {
			if (e->arg == 0) { e->what |= PW_ASK; e->say = SAY_BEAR_ASKS; return 0; }
			s->bear |= CCM_ASKED;
			if (e->arg == 1) { s->bear |= CCM_TRAM; e->say = SAY_BEAR_TRAM; }
		} else {
			n = own[1];
			own[1] = (uint8_t) ((n + 1) % 5);
			e->say = (uint16_t) (SAY_BEAR_1 + (n + 2) % 5);
		}
		return 0;
	case JANUSZ:			/* the first time costs a dollar */
		if (e->event == PE_ENTER) {
			if (own[3] != 'J') { own[3] = 'J'; e->say = SAY_JANUSZ; }
			return 0;
		}
		if (!s->janusz) {
			if (s->dollars == 0) { e->say = SAY_JANUSZ_BROKE; return 0; }
			if (e->arg == 0) { e->what |= PW_ASK; e->say = SAY_JANUSZ_ASKS; return 0; }
			if (e->arg == 2) return 0;
			s->dollars--;
			s->janusz = 1;
			e->say = SAY_JANUSZ_PAID;
		}
		e->what |= PW_SCENE;
		e->arg = CCS_JANUSZ;
		return 0;
	case HIPSTER:			/* he takes the parts as they come */
		if (s->hipster & CCH_GONE) return 0;
		if (e->event == PE_ENTER) {
			if (own[3] != 'H') { own[2] = 0; own[3] = 'H'; e->say = SAY_HIPSTER; }
			return 0;
		}
		while (CCH_HAS(s->hipster, 0) < 2 && CC_TAKE(s, CCI_CLIP)) s->hipster++;
		for (n = 1; n < 4; n++)
			if (!CCH_HAS(s->hipster, n) && CC_TAKE(s, CCI_CLIP + n))
				s->hipster |= (uint8_t) (2 << n);
		if (s->hipster == 0) { e->say = SAY_HIP_LIST; return 0; }
		for (n = 0; n < 3; n++)
			if (CCH_HAS(s->hipster, n) < (n ? 1 : 2)) {
				e->say = (uint16_t) (SAY_HIP_CLIPS + n);
				return 0;
			}
		if (!CCH_HAS(s->hipster, 3)) {
			/* own[2]: he has said so, and Loti has looked down.  What
			 * lies there needs a catalyst, or it pushes a skill out */
			int k, all = 0;

			if (s->cab & CCX_CRYSTAL && own[2] != 'C' && own[2] != 'R') {
				own[2] = 'C'; e->say = SAY_HIP_CRYSTAL; return 0;
			}
			if (own[2] != 'R' || e->arg == 2) { own[2] = 'R'; e->say = SAY_HIP_REACTOR; return 0; }
			if (e->arg == 0) { e->what |= PW_ASK; e->say = SAY_FEET_ASKS; return 0; }
			n = (s->quest & (CCQ_APPLE | CCQ_DONE)) == CCQ_APPLE;
			for (k = 0; k < CC_USED; k++) all += s->worn[k] != 0;
			if (!n && !s->curious && !all) { e->say = SAY_FEET_HEAVY; return 0; }
			(void) CC_PUT(s, CCI_REACTOR);
			s->reactor = CCE_FEET;
			if (n) e->say = SAY_FEET_APPLE;
			else if (s->curious) { s->curious--; e->say = SAY_FEET_CURIOUS; }
			else {
				all = e->roll(s, all);
				for (k = 0; k < CC_USED; k++) if (s->worn[k] && --all == 0) s->worn[k] = 0;
				(void) CC_CLINK(s);
				e->say = SAY_FEET_SKILL;
			}
			return 0;
		}
		s->hipster |= CCH_GONE;
		s->hp = s->hpmax;
		s->mp = s->mpmax;
		e->say = s->reactor == CCE_FEET ? SAY_GONE_FEET :
			s->reactor == CCE_THESIS ? SAY_GONE_THESIS : SAY_HIP_GONE;
		return 0;
	case PART:			/* another one if Loti left the first somewhere */
		n = LEVEL - 1;
		if (s->pack[CCI_CLIP + n] + CCH_HAS(s->hipster, n) >= (n ? 1 : 2)) {
			if (e->event == PE_THING) e->say = SAY_PART_NONE;
		} else if (e->event == PE_ENTER) {
			if (own[3] != 'P') { own[3] = 'P'; e->say = (uint16_t) (SAY_PART_CLIPS + n); }
		} else { (void) CC_PUT(s, CCI_CLIP + n); e->say = (uint16_t) (SAY_TAKE_CLIP + n); }
		return 0;
	case FRANCIS:			/* flowers for a comb */
		if (e->event == PE_ENTER) {
			if (own[3] != 'F') { own[3] = 'F'; e->say = SAY_FRANCIS; }
		} else if (s->lettuce && !s->pack[CCI_DANDELION] && (own[2] ^= 1)) {
			e->say = SAY_FRANCIS_LETTUCE;	/* every other time, and Loti keeps it */
		} else if (s->comb) {
			e->say = CC_HEARS(s) && (own[1] ^= 1) ? SAY_FRANCIS_SEAT : SAY_FRANCIS_AFTER;
		}
		else if (!CC_TAKE(s, CCI_DANDELION)) e->say = SAY_FRANCIS_ASKS;
		else { s->comb = 1; e->say = SAY_FRANCIS_SWAP; }
		return 0;
	case DANDELION:			/* new ones after 50 steps */
		n = own[0] | own[1] << 8;
		if (e->event == PE_ENTER) return 0;
		if (own[3] == 'D' && (uint16_t) (s->steps - n) < 50) { e->say = SAY_DANDELION_NONE; return 0; }
		if (!CC_PUT(s, CCI_DANDELION)) { e->say = SAY_PACK_FULL; return 0; }
		own[0] = (uint8_t) s->steps; own[1] = (uint8_t) (s->steps >> 8); own[3] = 'D';
		e->say = SAY_DANDELION;
		return 0;
	case ZBYSZEK:			/* the comb for a torch: the tunes are gone */
		if (e->event == PE_ENTER) {
			if (own[3] != 'Z') { own[3] = 'Z'; e->say = SAY_ZBY; }
		} else if (s->comb == CC_GIVEN) e->say = SAY_ZBY_AFTER;
		else if (!s->comb) e->say = SAY_ZBY_WAITS;
		else if (e->arg == 0) { e->what |= PW_ASK; e->say = SAY_ZBY_ASKS; }
		else if (e->arg == 1) {
			s->comb = CC_GIVEN;
			s->torch |= CC_TORCH;
			e->say = SAY_ZBY_SWAP;
		} else e->say = SAY_ZBY_NO;
		return 0;
	case GRATE:			/* steel; behind each lies something else */
		n = LEVEL - 1;
		if (s->torch >> n & 1) return 0;
		if (e->event == PE_ENTER) {
			if (own[3] != 'G') { own[3] = 'G'; e->say = SAY_GRATE; }
			return 0;
		}
		if (!(s->torch & CC_TORCH)) { e->say = SAY_GRATE_SHUT; return 0; }
		s->torch |= (uint8_t) (1 << n);
		e->say = SAY_GRATE_GIFT;
		if (n == 0) { UP(s->coins, 255, 5); e->say = SAY_GRATE_COINS; }
		else if (n == 2) { UP(s->dollars, 255, 1); e->say = SAY_GRATE_DOLLAR; }
		else if (n == 3) {
			s->pebbles = (uint16_t) (s->pebbles < 0xFFFF - 23 ? s->pebbles + 23 : 0xFFFF);
			e->say = SAY_GRATE_STONES;
		} else e->what |= PW_GIFT;
		return 0;
	case TOLEK:			/* says so, and by now believes it */
		if (own[3] != 'T') { own[0] = 0; own[3] = 'T'; e->say = SAY_TOLEK; }
		else if (e->event == PE_THING) {
			own[0] = (uint8_t) ((own[0] + 1) % 5);
			e->say = (uint16_t) (SAY_TOLEK + own[0]);
		}
		return 0;
	case STEELMAN:			/* art; the torch knows it from a grate */
		if (own[3] != 'S') { own[0] = 0; own[3] = 'S'; e->say = SAY_STEEL; }
		else if (e->event == PE_THING) {
			own[0] = (uint8_t) (own[0] % (s->torch & CC_TORCH ? 5 : 4) + 1);
			e->say = (uint16_t) (SAY_STEEL + own[0]);
		}
		return 0;
	case MOLE:			/* a trumpet for his spade, and he digs off */
		if (s->trumpet || CC_ROUND(s->steps) != LEVEL - 1) return 0;
		if (e->event == PE_ENTER) {
			if (own[3] != 'M') { own[3] = 'M'; e->say = SAY_MOLE; }
		} else if (!CC_TAKE(s, CCI_SPADE)) e->say = SAY_MOLE_ASKS;
		else { s->trumpet = 1; e->say = SAY_MOLE_GIVES; }
		return 0;
	case SPADE:			/* here again if Loti left it somewhere */
		if (s->trumpet || s->pack[CCI_SPADE]) return 0;
		if (e->event == PE_ENTER) {
			if (own[3] != 'S') { own[3] = 'S'; e->say = SAY_SPADE; }
		} else { (void) CC_PUT(s, CCI_SPADE); e->say = SAY_TAKE_SPADE; }
		return 0;
	case ROMEK:			/* the one guest who does not wait to be asked: he sings
					 * his song at once, and one more time for who comes to him */
		/* own[0]: the last verse he sang, own[1]: times Loti heard it to
		 * the end; twice is a joy */
		if (own[3] != 'R') { own[1] = 0; own[3] = 'R'; own[0] = 4; }
		else if (e->event != PE_THING) return 0;
		own[0] = (uint8_t) ((own[0] + 1) % 5);
		e->say = (uint16_t) (SAY_ROMEK + own[0]);
		if (own[0] != 4) { e->what |= PW_MORE; return 0; }
		DOWN(s->formal, 1);
		if (s->joy < CC_JOY && ++own[1] >= 2) {
			s->joy = CC_JOY;
			own[1] = 0;		/* he may lose it: twice again */
			e->say = SAY_ROMEK_JOY;
		}
		return 0;
	case TRADER:			/* the rows of trades.txt; LEVEL 2: a place to go into */
		/* own[0]: rows that are done for good, own[1]: the last row Loti
		 * said no to, so that the next thing he has is asked for */
		if (own[3] != 'X') { own[0] = own[1] = 0; own[3] = 'X'; if (e->trades) e->say = e->trade->say; }
		if (e->event != PE_THING || e->trades < 2) return 0;
		e->say = 0;
		if (e->arg == 0) {
			int k = own[1];

			for (n = 1; n < e->trades; n++) {
				if (++k >= e->trades) k = 1;
				if (s->pack[e->trade[k].take] && !(own[0] >> k & 1)) break;
			}
			if (n < e->trades) {
				e->thing = (uint8_t) k;
				e->what |= PW_ASK;
			} else if (LEVEL == 2) { e->what |= PW_SCENE; e->arg = CCS_PIN; }
			else e->say = e->trade->no;
			return 0;
		}
		{
			const CcTrade *r = e->trade + e->thing;

			if (e->arg == 2) {
				own[1] = e->thing;
				if (LEVEL == 2) { e->what |= PW_SCENE; e->arg = CCS_PIN; }
				return 0;
			}
			if (e->thing == 0) return 0;	/* the question of another piece */
			if (r->flags & CCX_SLOT) {
				for (n = 0; n < CC_USED && s->worn[n]; n++) ;
				if (n == CC_USED) { e->say = SAY_CLERK_NAIL; return 0; }
			}
			if (r->give != CCI_NONE && !CC_FITS(s, r->give)) { e->say = SAY_PACK_FULL; return 0; }
			if (!CC_TAKE(s, r->take)) return 0;
			if (r->give != CCI_NONE) (void) CC_PUT(s, r->give);
			own[1] = 0;
			if (r->flags & CCX_ONCE) own[0] |= (uint8_t) (1 << e->thing);
			if (r->flags & CCX_FORMAL) UP(s->formal, CC_SCALE, 1);
			if (r->sign != 0xFF && s->list & CCL_HAS) s->list |= (uint8_t) (1 << r->sign);
			e->arg = 0;
			if (r->sort == CCW_COINS) UP(s->coins, 255, r->many);
			else if (r->sort == CCW_DOLLARS) UP(s->dollars, 255, r->many);
			else if (r->sort == CCW_PEBBLES)
				s->pebbles = (uint16_t) (s->pebbles < 0xFFFF - 23 ? s->pebbles + r->many : 0xFFFF);
			else if (r->sort == CCW_ABSURD) UP(s->absurd, CC_SCALE, r->many);
			else if (r->sort == CCW_LIFE) s->hp = s->hpmax;
			else if (r->sort == CCW_SKILL) e->what |= PW_GIFT;
			else if (r->sort == CCW_PIEROG) { if (!s->pierog) s->pierog = 1; }
			if (r->flags & CCX_CLOTHES) { e->what |= PW_GIFT; e->arg = CC_SKILLS + 1; }
			e->say = r->say;
		}
		return 0;
	case ANGEL:			/* a list for others to sign, and then his stamp */
		if (!s->angel) {	/* his one question, asked nowhere else */
			if (e->arg == 0) { e->what |= PW_ASK; e->say = SAY_ANGEL_ASKS; return 0; }
			s->angel = e->arg == 2 ? CCG_NOSTALGIA : CCG_SLEPT;
			e->say = e->arg == 2 ? SAY_ANGEL_NOSTALGIA : SAY_ANGEL_SLEPT;
			if (e->arg == 2) { e->what |= PW_GIFT; e->arg = CC_NOST; }
		} else if (!(s->list & CCL_HAS)) { s->list |= CCL_HAS; e->say = SAY_ANGEL; }
		else if (s->list & CCL_STAMP) e->say = SAY_ANGEL_AFTER;
		else if (CCL_SIGNS(s->list) < CCL_ENOUGH) e->say = SAY_ANGEL_WAITS;
		else { s->list |= CCL_STAMP; e->say = SAY_ANGEL_STAMP; }
		return 0;
	case REVIEW:			/* Furmanek once more, when he has no swap for Loti:
					 * a stamp, and a mock audit for a cap */
		if (e->event != PE_THING || e->what || e->trades == 0) return 0;
		n = s->round & CCO_CAP || s->bag[(CC_SILENCE - 1) / 8] >> (CC_SILENCE - 1) % 8 & 1;
		if (e->arg == 1 && e->thing == 0) {
			if (!(s->round & CCO_CAP)) return 0;
			s->round = (uint8_t) ((s->round & ~(CCO_CAP | CCO_CLINK)) | CCO_AUDIT);
			e->say = SAY_AUDIT;
		} else if (e->arg == 0 ? e->say != e->trade->no : e->thing == 0) return 0;
		else if (n && !(s->round & CCO_REVIEW)) { s->round |= CCO_REVIEW; e->say = SAY_REVIEW; }
		else if (e->arg == 0 && s->round & CCO_CAP && !(s->round & CCO_AUDIT)) {
			e->thing = 0;
			e->what |= PW_ASK;
			e->say = SAY_AUDIT_ASKS;
		}
		return 0;
	case KORY:			/* a silence for the joyful, or for a megaphone */
		n = s->bag[(CC_SILENCE - 1) / 8] >> (CC_SILENCE - 1) % 8 & 1;
		if (e->event == PE_ENTER) {
			if (own[3] != 'K') { own[3] = 'K'; e->say = SAY_KORY; }
			return 0;
		}
		if (n) { e->say = SAY_KORY_AFTER; return 0; }
		if (!s->joy) {
			if (!s->pack[CCI_MEGAPHONE]) { e->say = SAY_KORY_ASKS; return 0; }
			if (e->arg == 0) { e->what |= PW_ASK; e->say = SAY_KORY_HORN; return 0; }
			if (e->arg == 2 || !CC_TAKE(s, CCI_MEGAPHONE)) return 0;
		}
		e->arg = CC_SILENCE;
		e->what |= PW_GIFT;
		e->say = SAY_KORY_GIVES;
		return 0;
	case MIRON:			/* a cap for the joyful, and another when it is gone */
		if (e->event == PE_ENTER) {
			if (own[3] != 'M') { own[3] = 'M'; e->say = SAY_MIRON; }
		} else if (s->round & CCO_CAP) e->say = SAY_MIRON_AFTER;
		else if (!s->joy) e->say = SAY_MIRON_ASKS;
		else {
			s->round |= CCO_CAP;
			s->capped = (uint8_t) (s->steps - CC_STAY);
			e->say = SAY_MIRON_GIVES;
		}
		return 0;
	case ZOFIA:			/* a mirror for news of either of them */
		n = s->round & CCO_CAP || s->bag[(CC_SILENCE - 1) / 8] >> (CC_SILENCE - 1) % 8 & 1;
		if (e->event == PE_ENTER) {
			if (own[3] != 'Z') { own[3] = 'Z'; e->say = SAY_ZOFIA; }
		} else if (s->round & CCO_MIRROR) e->say = SAY_ZOFIA_AFTER;
		else if (!n) e->say = SAY_ZOFIA_ASKS;
		else { s->round |= CCO_MIRROR; e->say = SAY_ZOFIA_GIVES; }
		return 0;
	case GHOST:			/* the key to the meters; who comes with Joy leaves a
					 * skill in use first, and the forge gets a spark */
		if (e->event == PE_ENTER) {
			if (own[3] != 'G') { own[2] = 0; own[3] = 'G'; e->say = SAY_GHOST; }
			return 0;
		}
		if (!(s->round & (CCO_MIRROR | CCO_REVIEW | CCO_METERS)) && !(s->list & CCL_STAMP)) {
			e->say = SAY_GHOST_ASKS;
			return 0;
		}
		n = own[0] | own[1] << 8;
		if (s->joy && (s->sparks & 15) < 5 && (!own[2] || (uint16_t) (s->steps - n) >= CC_STAY)) {
			int k, all = 0;

			for (k = 0; k < CC_USED; k++) all += s->worn[k] != 0;
			if (all) {
				all = e->roll(s, all);
				for (k = 0; k < CC_USED; k++) if (s->worn[k] && --all == 0) s->worn[k] = 0;
				(void) CC_CLINK(s);
				s->sparks++;
				own[0] = (uint8_t) s->steps; own[1] = (uint8_t) (s->steps >> 8); own[2] = 1;
				e->say = s->round & CCO_METERS ? SAY_GHOST_AGAIN : SAY_GHOST_BAIL;
				return 0;
			}
		}
		if (s->round & CCO_METERS) e->say = SAY_GHOST_AFTER;
		else { s->round |= CCO_METERS; e->say = SAY_GHOST_KEY; }
		return 0;
	case THESIS:			/* in a fuse cabinet; the laborant sleeps on */
		if (e->event == PE_ENTER) {
			if (own[3] != 'E') { own[3] = 'E'; e->say = SAY_THESIS; }
		} else if (s->pack[CCI_REACTOR] || CCH_HAS(s->hipster, 3)) e->say = SAY_THESIS_AFTER;
		else { (void) CC_PUT(s, CCI_REACTOR); s->reactor = CCE_THESIS; e->say = SAY_THESIS_TAKE; }
		return 0;
	/*---- Praga ----*/
	case UBU:			/* a tax each time he sees Loti, once in CC_STAY steps;
					 * a flower, and he forgets it five times as long */
		n = own[0] | own[1] << 8;
		if (e->event == PE_THING) {
			if (!s->flower) {
				e->say = own[2] == 2 && (uint16_t) (s->steps - n) < 5 * CC_STAY ?
					SAY_UBU_SMELLS : SAY_UBU_ASKS;
				return 0;
			}
			s->flower = 0;
			own[2] = 2;
			e->say = SAY_UBU_FLOWER;
		} else {
			if (own[3] == 'U' && (uint16_t) (s->steps - n) <
			    (own[2] == 2 ? 5 * CC_STAY : CC_STAY)) return 0;
			own[2] = 1;
			if (own[3] != 'U') e->say = SAY_UBU;	/* the first time he only says so */
			else if (s->coins) { s->coins--; e->say = SAY_UBU_TAX; }
			else if (s->pebbles) { s->pebbles--; e->say = SAY_UBU_PEBBLE; }
			else e->say = SAY_UBU_AIR;
		}
		own[0] = (uint8_t) s->steps; own[1] = (uint8_t) (s->steps >> 8); own[3] = 'U';
		return 0;
	case FLORA:
		if (e->event == PE_ENTER) {
			if (own[3] != 'F') { own[3] = 'F'; e->say = SAY_FLORA; }
		} else if (s->flower) e->say = SAY_FLORA_AFTER;
		else if (!s->coins) e->say = SAY_FLORA_BROKE;
		else if (e->arg == 0) { e->what |= PW_ASK; e->say = SAY_FLORA_ASKS; }
		else if (e->arg == 1) { s->coins--; s->flower = 1; e->say = SAY_FLORA_GIVES; }
		return 0;
	case BALDY:			/* for bread one place on, and nobody sees who rides */
		if (e->event == PE_ENTER) {
			if (own[3] != 'P') { own[3] = 'P'; e->say = SAY_BALDY; }
		} else if (!s->pack[CCI_BREAD]) e->say = SAY_BALDY_ASKS;
		else if (e->arg == 0) { e->what |= PW_ASK; e->say = SAY_BALDY_BREAD; }
		else if (e->arg == 1 && CC_TAKE(s, CCI_BREAD)) {
			s->favour = CCF_UNSEEN;
			s->favour_left = CCF_STEPS;
			e->say = SAY_BALDY_RIDE;
			e->what |= PW_RIDE;
			/* away from where Loti came: the line's numbers grow to the north */
			e->arg = s->from > s->place ? CC_S : CC_N;
		}
		return 0;
	case BONEH:			/* two coins: the venom out, or a charm against it */
		if (e->event == PE_ENTER) {
			if (own[3] != 'B') { own[3] = 'B'; e->say = SAY_BONEH; }
		} else if (!s->venom && s->ward) e->say = SAY_BONEH_CLEAN;
		else if (s->coins < 2) e->say = SAY_BONEH_BROKE;
		else if (e->arg == 0) { e->what |= PW_ASK; e->say = SAY_BONEH_ASKS; }
		else if (e->arg == 1) {
			s->coins = (uint8_t) (s->coins - 2);
			e->say = s->venom ? SAY_BONEH_OUT : SAY_BONEH_PAINT;
			if (s->venom) s->venom = 0;
			else { s->ward = 1; s->wares |= CCW_PAINTED; }
		}
		return 0;
	case BARTOSH:			/* one thing at a time, and nothing else */
		if (e->event == PE_ENTER) {
			if (own[3] != 'M') { own[0] = 0; own[3] = 'M'; e->say = SAY_BARTOSH; }
			return 0;
		}
		own[0] = (uint8_t) (own[0] % 5 + 1);
		e->say = (uint16_t) (SAY_BARTOSH + own[0]);
		if (own[0] == 2) s->told |= CCT_BENCH;
		return 0;
	case LETTUCE:
		if (e->event == PE_ENTER) {
			if (own[3] != 'L') { own[3] = 'L'; e->say = SAY_LETTUCE; }
			return 0;
		}
		e->say = s->lettuce ? SAY_LETTUCE_NONE : SAY_LETTUCE_TAKE;
		s->lettuce = 1;
		return 0;
	case ADMIRAL:			/* one order a game, for the joyful or the listed */
		if (e->event == PE_ENTER) {
			if (own[3] != 'A') { own[3] = 'A'; e->say = SAY_ADMIRAL; }
		} else if (s->ring) e->say = SAY_ADMIRAL_AFTER;
		else if (!s->joy && !(s->list & CCL_HAS)) e->say = SAY_ADMIRAL_ASKS;
		else { s->ring = CCR_OUT; s->errand = CCR_ORDER; e->say = SAY_ADMIRAL_GIVES; }
		return 0;
	case RINGER:			/* each needs what the one before him gives; the order
					 * makes one begin without it, and he ends the ring.
					 * own[2]: has given.  Six texts each, in this order:
					 * hello, needs, by order, swap, the end, after */
		n = SAY_WES + (LEVEL - 1) * 6;
		if (e->event == PE_ENTER) {
			if (own[3] != 'R') { own[3] = 'R'; e->say = (uint16_t) n; }
		} else if (s->errand == CCR_ORDER) {
			if (e->arg == 0) { e->what |= PW_ASK; e->say = SAY_RING_ASKS; }
			else if (e->arg == 1) {
				s->ring |= LEVEL;
				s->errand = LEVEL;
				own[2] = 1;
				e->say = (uint16_t) (n + 2);
			}
		} else if (s->errand == (LEVEL == 1 ? 4 : LEVEL - 1)) {
			if (!own[2]) { own[2] = 1; s->errand = LEVEL; e->say = (uint16_t) (n + 3); return 0; }
			s->errand = 0;
			s->ring |= CCR_CLOSED;
			e->say = (uint16_t) (n + 4);
			if (LEVEL == 1) { if (s->hpmax < 250) s->hpmax = (uint8_t) (s->hpmax + 3); }
			else if (LEVEL == 2) { if (s->mpmax < 255) s->mpmax++; }
			else if (LEVEL == 3) { if (s->curious < 255) s->curious++; }
			else s->coins = (uint8_t) (s->coins > 250 ? 255 : s->coins + 5);
		} else e->say = (uint16_t) (n + (own[2] ? 5 : 1));
		return 0;
	case BALWAN:			/* asks nothing, gives nothing, and is less each time */
		if (e->event == PE_THING) {
			n = CC_MELTED(s);
			if (s->shade) e->say = SAY_BALWAN_SHADED;
			else if (s->weather & CCW_HAS && n < CC_MELTS && e->arg == 0) {
				e->what |= PW_ASK; e->say = SAY_BALWAN_UMB_ASKS;
			} else if (s->weather & CCW_HAS && n < CC_MELTS && e->arg == 1) {
				s->weather &= (uint8_t) ~CCW_HAS;
				s->shade = (uint8_t) (n + 1);
				e->say = SAY_BALWAN_UMB;
			} else e->say = (uint16_t) (SAY_BALWAN_1 + n);
		}
		else if (!s->snow) { s->snow = CC_THAW(s); e->say = SAY_BALWAN; }
		return 0;
	case SINDBAD:			/* a thorn for the card */
		if (e->event == PE_ENTER) {
			if (own[3] != 'S') { own[3] = 'S'; e->say = SAY_SINDBAD; }
		} else if (s->tour & CCU_CARD) e->say = SAY_SINDBAD_AFTER;
		else if (!(s->tour & CCU_THORN)) e->say = SAY_SINDBAD_ASKS;
		else { s->tour ^= CCU_THORN | CCU_CARD; e->say = SAY_SINDBAD_CARD; }
		return 0;
	case SHIP:			/* nobody sees the inside; all life and magic */
		n = own[0] | own[1] << 8;
		if (e->event == PE_ENTER) {
			if (own[3] != 'H') { own[3] = 'H'; e->say = SAY_SHIP; }
		} else if (!(s->tour & CCU_CARD)) e->say = SAY_SHIP_CLOSED;
		else if (own[2] && (uint16_t) (s->steps - n) < CC_STAY) e->say = SAY_SHIP_REST;
		else {
			own[0] = (uint8_t) s->steps; own[1] = (uint8_t) (s->steps >> 8); own[2] = 1;
			s->hp = s->hpmax;
			s->mp = s->mpmax;
			e->say = SAY_SHIP_FABULOUS;	/* lotiui: after a while in the dark */
		}
		return 0;
	case ERNEST:			/* a spike for a thorn */
		if (e->event == PE_ENTER) {
			if (own[3] != 'E') { own[3] = 'E'; e->say = SAY_ERNEST; }
		} else if (s->tour & (CCU_THORN | CCU_CARD)) e->say = SAY_ERNEST_AFTER;
		else if (!(s->tour & CCU_SPIKE)) e->say = (own[2] ^= 1) ? SAY_ERNEST_ASKS : SAY_ERNEST_LIGHT;
		else { s->tour ^= CCU_SPIKE | CCU_THORN; e->say = SAY_ERNEST_THORN; }
		return 0;
	case TRAINBOT:			/* a spike when the rails are safe */
		if (e->event == PE_ENTER) {
			if (own[3] != 'T') { own[3] = 'T'; e->say = SAY_TRAINBOT; }
		} else if (s->tour & (CCU_SPIKE | CCU_THORN | CCU_CARD)) e->say = SAY_TRAINBOT_AFTER;
		else if (!(s->tour & (CCU_FED | CCU_BOLD))) e->say = SAY_TRAINBOT_ASKS;
		else { s->tour |= CCU_SPIKE; e->say = SAY_TRAINBOT_GIVES; }
		return 0;
	case MOOSE:			/* what no tortoise should eat */
		if (e->event == PE_ENTER) {
			if (s->tour & (CCU_MOOSE | CCU_BOLD)) return 0;
			s->tour |= CCU_MOOSE;
			e->say = SAY_MOOSE;
		} else if (s->tour & CCU_FED) e->say = SAY_MOOSE_AFTER;
		else if (!s->lettuce) e->say = SAY_MOOSE_ASKS;
		else {
			s->lettuce = 0;
			s->tour |= CCU_FED;
			if (s->pebbles < 65000) s->pebbles = (uint16_t) (s->pebbles + 5);
			e->say = SAY_MOOSE_EATS;
		}
		return 0;
	case JOHNNY:			/* the other way with the moose */
		if (e->event == PE_ENTER) {
			if (own[3] != 'J') { own[3] = 'J'; e->say = SAY_JOHNNY; }
		} else if ((s->tour & (CCU_MOOSE | CCU_FED | CCU_BOLD)) != CCU_MOOSE)
			e->say = s->tour & CCU_BOLD ? SAY_JOHNNY_AFTER : SAY_JOHNNY;
		else if (e->arg == 0) { e->what |= PW_ASK; e->say = SAY_JOHNNY_ASKS; }
		else if (e->arg == 1) { s->tour |= CCU_BOLD; e->say = SAY_JOHNNY_GOES; }
		return 0;
	case IREK:			/* a day off, whatever the calendar says */
		if (e->event == PE_ENTER) {
			if (own[3] != 'I') { own[0] = 0; own[3] = 'I'; e->say = SAY_IREK; }
			return 0;
		}
		own[0] = (uint8_t) (own[0] % 4 + 1);
		if (own[0] == 4) s->tour |= CCU_SECRET;	/* now he can see it */
		e->say = own[0] == 3 && s->tram ? SAY_IREK_BROKEN : (uint16_t) (SAY_IREK + own[0]);
		return 0;
	case LOCAL:			/* any door in Wilanow */
		if (e->event != PE_ENTER) { e->what |= PW_SCENE; e->arg = CCS_LOCAL; }
		return 0;
	case CULTURE:			/* in; up, or down */
		if (e->event != PE_ENTER) { e->what |= PW_SCENE; e->arg = CCS_CULTURE; }
		else if (own[3] != 'G') { own[3] = 'G'; e->say = SAY_CULTURE; }
		return 0;
	case SECRET:			/* there and back; lotiui.c sees that he is elsewhere */
		if (e->event == PE_ENTER) {
			if (s->place != CC_WILANOW && !(s->tour & CCU_SECRET)) return 0;	/* no tram yet */
			if (own[3] != 'W') { own[3] = 'W'; e->say = s->place == CC_WILANOW ? SAY_WILANOW : SAY_SECRET; }
		} else if (e->arg == 0) { e->what |= PW_ASK; e->say = SAY_SECRET_ASKS; }
		else if (e->arg == 1) {
			e->say = s->place == CC_WILANOW ? SAY_SECRET_BACK : SAY_SECRET_RIDE;
			s->from = s->place;
			s->place = s->place == CC_WILANOW ? CC_DEPOT : CC_WILANOW;
			s->stands = 0;
		}
		return 0;
	case ANDREW:			/* the longer one listens, the more Rome there is */
		if (e->event == PE_ENTER) {
			if (own[3] != 'A') { own[0] = 0; own[3] = 'A'; e->say = SAY_ANDREW; }
			return 0;
		}
		own[0] = (uint8_t) (own[0] % 3 + 1);
		e->say = (uint16_t) (SAY_ANDREW + own[0]);
		return 0;
	case ALIEN:			/* the door of the Main Building, and who sits
					 * in its cellar: a poor answer stops him */
		if (e->thing != PT_DESK) {
			if (e->event != PE_ENTER) { e->what |= PW_SCENE; e->arg = CCS_HALL; }
			else if (own[2] == 0) { own[2] = 1; e->say = SAY_MAIN; }
			return 0;
		}
		n = own[0] | own[1] << 8;
		if (own[3] == 'P' && s->zogg == CCO_INDEX) own[3] = 'Z';	/* an index at last: once more */
		if (own[3] == 'X' && (uint16_t) (s->steps - n) < 32) {
			e->what |= PW_PASS;
			if (e->event == PE_THING) e->say = SAY_ALIEN_OFF;
		} else if (e->event == PE_ENTER) {
			if (own[3] != 'P') e->say = SAY_ALIEN;
		} else if (own[3] == 'P') e->say = SAY_ALIEN_AFTER;
		else if (e->arg == 0) { e->what |= PW_ASK; e->say = SAY_ALIEN_ASKS; }
		else if (e->arg == 1) {
			own[0] = (uint8_t) s->steps; own[1] = (uint8_t) (s->steps >> 8); own[3] = 'X';
			e->what |= PW_PASS;
			e->say = SAY_ALIEN_STOPS;
		} else if (e->arg == 2) {
			own[3] = 'P';
			e->say = SAY_ALIEN_PASS;
			if (s->zogg == CCO_INDEX) { s->zogg = CCO_SIGNED; e->say = SAY_ALIEN_INDEX; }
		}
		else e->say = SAY_ALIEN_MOON;
		return 0;
	case XMAS:			/* gives back the last thing left behind, once */
		if (e->event == PE_ENTER) {
			if (own[3] != 'X') { own[3] = 'X'; own[0] = 0; e->say = SAY_XMAS; }
		} else if (s->weather & CCW_RAIN) e->say = SAY_XMAS_AFTER;
		else if (s->weather & CCW_XMAS) { s->weather |= CCW_RAIN | CCW_EARS; e->say = SAY_XMAS_RAIN; }
		else if (!own[0]) { own[0] = 1; e->say = SAY_XMAS_ASKS; }
		else if (!s->left || s->left > CCI_KINDS) e->say = SAY_XMAS_NONE;
		else if (!CC_PUT(s, s->left - 1)) e->say = SAY_XMAS_FULL;
		else { s->weather |= CCW_XMAS; e->say = SAY_XMAS_GIVES; }
		return 0;
	case UMBRELLAS:			/* one memory of rain, one umbrella */
		if (e->event == PE_ENTER) {
			if (own[3] != 'U') { own[3] = 'U'; own[0] = 0; e->say = SAY_UMB; }
		} else if (s->weather & CCW_MADE) e->say = own[0] == 2 ? SAY_UMB_AFTER : SAY_UMB_GIVES, own[0] = 2;
		else if (s->weather & CCW_EARS) {
			s->weather = (uint8_t) ((s->weather & ~CCW_EARS) | CCW_MADE | CCW_HAS);
			e->say = SAY_UMB_EARS;
		} else { e->say = own[0] ? SAY_UMB_ASKS : SAY_UMB_WHY; own[0] = !own[0]; }
		return 0;
	case LITMUS:			/* the umbrella for a true forecast: which siren is kind */
		if (e->event == PE_ENTER) {
			if (own[3] != 'L') { own[3] = 'L'; own[0] = 0; e->say = SAY_LITMUS; }
		} else if (s->weather & CCW_LITMUS) {
			own[0] = !own[0];
			e->say = own[0] ? SAY_LITMUS_AFTER : s->fate & 1 ? SAY_LITMUS_TOWN : SAY_LITMUS_RIVER;
		} else if (s->weather & CCW_HAS && e->arg != 2) {
			if (e->arg == 0) { e->what |= PW_ASK; e->say = SAY_LITMUS_ASKS; return 0; }
			s->weather ^= CCW_HAS | CCW_LITMUS;
			s->mp = s->mpmax;
			own[0] = 0;
			e->say = s->fate & 1 ? SAY_LITMUS_TOWN : SAY_LITMUS_RIVER;
		} else { own[0] = !own[0]; e->say = own[0] && !e->arg ? SAY_LITMUS_RAIN : SAY_LITMUS_STUCK; }
		return 0;
	case TRAPIST:			/* nobody is there, and he would like the umbrella */
		if (e->event == PE_ENTER) {
			if (own[3] != 'T') { own[3] = 'T'; own[0] = 0; e->say = SAY_TRAP; }
		} else if (s->weather & CCW_NOBODY) e->say = SAY_TRAP_AFTER;
		else if (s->weather & CCW_HAS) {
			if (e->arg == 0) { e->what |= PW_ASK; e->say = SAY_TRAP_ASKS; }
			else if (e->arg == 1) {
				s->weather ^= CCW_HAS | CCW_NOBODY;
				UP(s->coins, 255, 5);
				e->say = SAY_TRAP_GIVES;
			} else e->say = SAY_TRAP_NO;
		} else { own[0] = !own[0]; e->say = own[0] ? SAY_TRAP_WHY : SAY_TRAP_DRY; }
		return 0;
	case GEORGE:			/* stays in until he smells the crystal; then his door */
		if (s->george & CCY_OUT) {
			if (e->event == PE_THING) { e->what |= PW_SCENE; e->arg = CCS_LAB; }
		} else if (s->zogg == CCO_GROWN) { s->george |= CCY_OUT; e->say = SAY_GEORGE_RUNS; }
		else if (e->event == PE_ENTER) {
			if (own[3] != 'G') { own[3] = 'G'; own[0] = 0; e->say = SAY_GEORGE; }
		} else { own[0] = !own[0]; e->say = own[0] ? SAY_GEORGE_ASKS : SAY_GEORGE_HOME; }
		return 0;
	case BEGS:			/* where Zogg stood */
		if (e->event != PE_ENTER || own[3] != 'B')
			e->say = s->george & CCY_DOOM ? SAY_GEORGE_WORKS : SAY_GEORGE_BEGS;
		own[3] = 'B';
		return 0;
	case PICK:			/* the rule of the lock, once he is forgiven */
		if (e->event == PE_ENTER) {
			if (own[3] != 'P') { own[3] = 'P'; own[0] = own[1] = 0; e->say = SAY_PICK; }
		} else if (s->george & CCY_FORGIVEN) {
			s->once |= CC_ONCE_RULE;
			e->say = own[1] > 2 && s->george & CCY_LAB ? SAY_PICK_AFTER : (uint16_t) (SAY_PICK_HINT + own[1] % 3);
			own[1] = own[1] > 4 ? 3 : (uint8_t) (own[1] + 1);
		} else if (s->george & CCY_LAB) e->say = SAY_PICK_AFTER;
		else {
			s->george |= CCY_GUILT;
			e->say = own[0] ? SAY_PICK_WAITS : SAY_PICK_ASKS;
			own[0] = !own[0];
		}
		return 0;
	case DANCER:			/* 23 steps for all of life and magic */
		if (e->event == PE_ENTER) {
			if (own[3] != 'D') { own[3] = 'D'; e->say = SAY_FUNK; }
		} else if ((s->george & (CCY_GUILT | CCY_FORGIVEN)) == CCY_GUILT) {
			s->george |= CCY_FORGIVEN;
			e->say = SAY_FUNK_FORGIVES;
		} else if (e->arg == 0) { e->what |= PW_ASK; e->say = SAY_FUNK_ASKS; }
		else if (e->arg == 1) {
			s->steps += 23;
			s->hp = s->hpmax;
			s->mp = s->mpmax;
			e->say = SAY_FUNK_DANCE;
			if (s->quest & CCQ_DIPLOMA && !(s->george & CCY_LED)) {
				s->george |= CCY_LED;
				UP(s->coins, 255, 5);
				e->say = SAY_FUNK_LEADS;
			}
		} else e->say = SAY_FUNK_WATCH;
		return 0;
	case KREDA:			/* a loaf and an honest answer for the only lesson */
		if (e->event == PE_ENTER) {
			if (own[3] != 'K') { own[3] = 'K'; own[0] = 0; e->say = SAY_KREDA; }
		} else if (s->school & CCN_LESSON) {
			e->say = own[0] == 0 ? SAY_BREAK_HOLD : own[0] & 1 ? SAY_KREDA_NIKE : SAY_KREDA_AFTER;
			own[0] = own[0] > 1 ? 1 : (uint8_t) (own[0] + 1);
		} else if (e->arg == 0) { e->what |= PW_ASK; e->say = SAY_KREDA_ASKS; }
		else if (e->arg == 2) e->say = SAY_KREDA_PLAN;
		else if (!CC_TAKE(s, CCI_BREAD)) e->say = SAY_KREDA_HUNGRY;
		else {
			s->school |= CCN_LESSON;
			own[0] = 0;
			e->what |= PW_GIFT;
			e->arg = CC_BREAK;
			e->say = SAY_KREDA_GIVES;
		}
		return 0;
	case NIKE:			/* near her one wins four times in five */
		if (e->event == PE_ENTER) {
			if (own[3] != 'N') { own[3] = 'N'; own[0] = 0; e->say = SAY_NIKE; }
			return 0;
		}
		if (s->school & CCN_WON) { e->say = own[0] ? SAY_NIKE_AFTER : SAY_THROW_HOLD; own[0] = !own[0]; return 0; }
		for (n = 0; n < CC_USED && s->worn[n] != CC_BREAK; n++) ;
		if (n == CC_USED) { e->say = SAY_NIKE_WAITS; return 0; }
		n = s->zogg >= CCO_SIGNED ? 5 : 1;
		if (n == 5 && !(s->school & CCN_CHEAT)) { s->school |= CCN_CHEAT; e->say = SAY_NIKE_CHEAT; }
		else if (s->pebbles < n) e->say = SAY_NIKE_POOR;
		else if (e->arg == 0) { e->what |= PW_ASK; e->say = SAY_NIKE_ASKS; }
		else if (e->roll(s, 5) > 1) e->say = SAY_NIKE_LOSES;
		else {
			s->pebbles = (uint16_t) (s->pebbles - n);
			s->school |= CCN_WON;
			own[0] = 0;
			e->what |= PW_GIFT;
			e->arg = CC_THROW;
			e->say = SAY_NIKE_WINS;
		}
		return 0;
	case PARL:			/* a door; what is behind it: lotiparl.c */
		n = CC_HEARS(s) ? 'F' : 'P';
		if (e->event != PE_ENTER) { e->what |= PW_SCENE; e->arg = CCS_PARL; }
		else if (own[3] != n) { own[3] = (uint8_t) n; e->say = n == 'F' ? SAY_PARL_DOOR_KNOWN : SAY_PARL_DOOR; }
		return 0;
	case PIGEON:			/* own: has spoken since Loti came, has more to say, */
		n = CC_HEARS(s);	/* which bird (and had it seen him), who saw him last */
		if (e->event == PE_ENTER) {
			n = (int) CC_BIRD(s);
			own[0] = own[1] = 0;
			own[2] = (uint8_t) (n | (s->birds[n >> 3] >> (n & 7) & 1) << 7);
			own[3] = s->bird;
			s->birds[n >> 3] |= (uint8_t) (1 << (n & 7));
			s->bird = (uint8_t) (n + 1);
		} else if (n && !e->arg && !own[0]) {
			own[0] = 2;
			e->say = (uint16_t) (SAY_PIG_NAME1 + (own[2] & 31));
			e->what |= PW_MORE;
		} else if (n && !e->arg && own[0] == 2) {
			own[0] = 3;
			e->say = !own[3] ? SAY_PIG_FIRST : own[3] == (own[2] & 31) + 1 ? SAY_PIG_SAME :
				(uint16_t) (CC_PAIR | (own[2] & 128 ? 13 : 12) << 8 | (CC_GOSSIP + own[3] - 1));
		}
		else if (e->arg == 1) {
			if (!(s->acts & CCA_LAW) && !CC_TAKE(s, CCI_BREAD)) return 0;
			s->fed = CC_NOW(s);
			own[0] = 1;
			if (!n) { e->say = SAY_PIG_FED_DUMB; return 0; }
			e->say = (uint16_t) (SAY_PIG_FED1 + (s->crumbs & 7) % 5);
			s->crumbs = (uint8_t) ((s->crumbs & ~7) | ((s->crumbs & 7) + 1) % 5);
			own[1] = 1;
			e->what |= PW_MORE;
		} else if (e->arg == 0 && own[0] == 1 && !own[1] && s->pack[CCI_BREAD] && !CC_FROZEN(s, CCI_BREAD)) {
			e->what |= PW_ASK;
			e->say = SAY_PIG_ASKS;
		} else if (!n) { own[0] = 1; e->say = (uint16_t) (SAY_PIG_NOISE1 + s->place % 6); }
		else if (own[0] == 3 || own[1]) {
			own[0] = 1; own[1] = 0;
			e->say = CC_COO(s, s->place);
		} else {
			e->say = (uint16_t) (SAY_PIG_AGAIN1 + (s->crumbs >> 3) % 3);
			s->crumbs = (uint8_t) ((s->crumbs & 7) | ((s->crumbs >> 3) + 1) % 3 << 3);
		}
		return 0;
	case PRES:			/* own[0]: has read them; own[1]: which line */
		if (!CC_HEARS(s)) {
			if (e->event != PE_ENTER || own[3] == 0) e->say = SAY_PRES_NOISE;
			if (own[3] == 0) own[3] = 'N';
		} else if (e->event == PE_ENTER) {
			if (own[3] != 'P') { own[3] = 'P'; e->say = SAY_PRES; }
		} else if (s->acts & CCA_LAW) { own[1] ^= 1; e->say = own[1] ? SAY_PRES_LAW : SAY_PRES_FIVE; }
		else if (s->acts & CCA_SIGNED) e->say = SAY_PRES_GIVES;
		else if (!(s->acts & CCA_HAS)) { own[1] ^= 1; e->say = own[1] ? SAY_PRES_WAITS : SAY_PRES_BIRDS; }
		else if (!own[0]) { own[0] = 1; e->say = SAY_PRES_READS; }
		else if (s->pebbles == 0 || e->arg == 2) e->say = SAY_PRES_NOSEAL;
		else if (e->arg == 0) { e->what |= PW_ASK; e->say = SAY_PRES_SEAL_ASKS; }
		else {
			s->pebbles--;
			s->acts |= CCA_SIGNED;
			e->what |= PW_MORE;
			e->say = SAY_PRES_SIGNS;
		}
		return 0;
	case ASKING:			/* own: when he last asked; the next question, 8: he has
					 * had his answer, 16: he digs */
		if (!CC_HEARS(s)) {
			if (e->event != PE_ENTER || own[3] == 0) e->say = SAY_SOK_NOISE;
			if (own[3] == 0) own[3] = 'N';
		} else if (e->event == PE_ENTER) {
			if (own[3] != 'S') { own[3] = 'S'; e->say = SAY_SOK; }
			own[2] &= (uint8_t) ~16;
		} else if (!(own[2] & 8)) {
			if (e->arg == 0) { e->what |= PW_ASK; e->say = SAY_SOK_ASKS; return 0; }
			if (e->arg == 1 && !CC_PUT(s, CCI_DANDELION)) { e->say = SAY_PACK_FULL; return 0; }
			if (e->arg == 2) UP(s->curious, CC_SCALE, 1);
			own[2] |= 8;
			e->say = e->arg == 1 ? SAY_SOK_GUEST : SAY_SOK_HOST;
		} else if (own[2] & 16) { own[2] &= (uint8_t) ~16; e->say = SAY_SOK_DIGS; }
		else if (CC_SINCE(s, (unsigned) (own[0] | own[1] << 8)) < CC_LATER) e->say = SAY_SOK_THINKS;
		else {
			n = CC_NOW(s);
			own[0] = (uint8_t) n; own[1] = (uint8_t) (n >> 8);
			n = own[2] & 7;
			own[2] = (uint8_t) (8 | 16 | (n + 1) % 5);
			s->pebbles = (uint16_t) (s->pebbles > 0xFFFD ? 0xFFFF : s->pebbles + 2);
			e->what |= PW_MORE;
			e->say = (uint16_t) (SAY_SOK_Q1 + n);
		}
		return 0;
	/* the kitchens; own[0]: a line still to come, own[1]: which of the two next */
	case BOGNA:
		if (e->event == PE_ENTER) {
			own[0] = 0;
			if (own[3] != 'B') { own[3] = 'B'; e->say = SAY_CUTLET; }
		} else if (own[0]) { own[0] = 0; own[1] ^= 1; e->say = own[1] ? SAY_CUTLET_WHO : SAY_CUTLET_BOAR; }
		else if (s->coins < 1 + (CC_IS_LEGEND(s))) e->say = SAY_CUTLET_BROKE;
		else if (e->arg == 0) { e->what |= PW_ASK; e->say = CC_IS_LEGEND(s) ? SAY_CUTLET_ASKS2 : SAY_CUTLET_ASKS; }
		else if (e->arg == 1) {
			DOWN(s->coins, 1 + (CC_IS_LEGEND(s)));
			s->hp = s->hpmax;
			own[0] = 1;
			e->what |= PW_MORE;
			e->say = SAY_CUTLET_EATS;
		}
		return 0;
	case KUBA:			/* green from the bag, or three pebbles */
		n = s->pack[CCI_DANDELION] && !CC_FROZEN(s, CCI_DANDELION) ? 1 : s->lettuce ? 2 : 0;
		if (e->event == PE_ENTER) {
			own[0] = 0;
			if (own[3] != 'K') { own[3] = 'K'; e->say = SAY_LEAVES; }
		} else if (own[0]) { own[0] = 0; e->say = SAY_LEAVES_EATS; }
		else if (n == 0 && s->pebbles < 3 + (CC_IS_LEGEND(s))) e->say = SAY_LEAVES_POOR;
		else if (e->arg == 0) { e->what |= PW_ASK; e->say = n ? SAY_LEAVES_GREEN_ASKS : CC_IS_LEGEND(s) ? SAY_LEAVES_ASKS2 : SAY_LEAVES_ASKS; }
		else if (e->arg == 1) {
			if (n == 1) (void) CC_TAKE(s, CCI_DANDELION);
			else if (n == 2) s->lettuce--;
			else s->pebbles = (uint16_t) (s->pebbles - 3 - (CC_IS_LEGEND(s)));
			s->venom = 0;
			UP(s->hp, s->hpmax, 5);
			e->say = n ? SAY_LEAVES_GREEN : SAY_LEAVES_EATS;
			if (n) { own[0] = 1; e->what |= PW_MORE; }
		}
		return 0;
	case BRONKA:			/* own[1], own[2]: when Loti last ate */
		if (e->event == PE_ENTER) {
			own[0] = 0;
			if (own[3] != 'L') { own[3] = 'L'; own[0] = 2; e->what |= PW_MORE; e->say = SAY_LOW; }
		} else if (own[0]) { e->say = own[0] == 2 ? SAY_LOW_1 : SAY_LOW_EATS; own[0] = 0; }
		else if (CC_SINCE(s, (unsigned) (own[1] | own[2] << 8)) < CC_LATER) e->say = SAY_LOW_LATER;
		else if (!(s->acts & CCA_LAW) && s->pebbles >= 2 + (CC_IS_LEGEND(s)) && e->arg == 0) {
			e->what |= PW_ASK; e->say = CC_IS_LEGEND(s) ? SAY_LOW_ASKS2 : SAY_LOW_ASKS;
		}
		else if (e->arg < 2) {
			if (e->arg == 1) { s->pebbles = (uint16_t) (s->pebbles - 2 - (CC_IS_LEGEND(s))); e->say = SAY_LOW_EATS; }
			else { own[0] = 1; e->what |= PW_MORE; e->say = s->acts & CCA_LAW ? SAY_LOW_LAW : SAY_LOW_POOR; }
			n = CC_NOW(s);
			own[1] = (uint8_t) n; own[2] = (uint8_t) (n >> 8);
			UP(s->hp, s->hpmax, 5);
		}
		return 0;
	case TADEK:
		if (e->event == PE_ENTER) {
			own[0] = 0;
			if (own[3] != 'T') { own[3] = 'T'; own[0] = 1; own[1] = 0; e->what |= PW_MORE; e->say = SAY_OAT; }
		} else if (own[0]) { own[0] = 0; own[1] ^= 1; e->say = own[1] ? SAY_OAT_CARD : SAY_OAT_REPLY; }
		else if (s->coins < 1 + (CC_IS_LEGEND(s))) { own[1] ^= 1; e->say = own[1] ? SAY_OAT_BROKE : SAY_OAT_REPLY; }
		else if (e->arg == 0) { e->what |= PW_ASK; e->say = CC_IS_LEGEND(s) ? SAY_OAT_ASKS2 : SAY_OAT_ASKS; }
		else if (e->arg == 1) {
			DOWN(s->coins, 1 + (CC_IS_LEGEND(s)));
			s->mp = s->mpmax;
			own[0] = 1;
			e->what |= PW_MORE;
			e->say = SAY_OAT_EATS;
		}
		return 0;
	/* who are sure of something small; own[0] and own[1] as each likes, own[2]: which line */
	case COP:			/* own[0]: has asked, own[1]: has something to give */
		HELLO('C', SAY_COP)
		if (own[1]) { own[1] = 0; e->say = SAY_COP_GIVES; }
		else if (s->told & CCT_TURNS) {
			s->told = (uint8_t) ((s->told & ~CCT_TURNS) | CCT_REPORTED);
			s->hp = s->hpmax;
			s->mp = s->mpmax;
			own[0] = own[1] = 1;
			e->what |= PW_MORE;
			e->say = SAY_COP_REPORT;
		} else if (!own[0]) { own[0] = 1; e->say = SAY_COP_ASKS; }
		else { own[2] ^= 1; e->say = own[2] ? SAY_COP_QUINT : SAY_COP_AFTER; }
		return 0;
	case PEND:			/* own[0]: has asked, own[1]: has eaten */
		HELLO('P', SAY_PEND)
		if (s->box & CCB_NUT && !own[1]) {
			if (e->arg == 0) { e->what |= PW_ASK; e->say = SAY_PEND_NUT; return 0; }
			if (e->arg == 2) return 0;
			s->box &= (uint8_t) ~CCB_NUT;
			own[0] = own[1] = 1;
			UP(s->coins, 255, 2);
			s->mp = s->mpmax;
			e->say = SAY_PEND_EATS;
			return 0;
		}
		if (!own[0]) { own[0] = 1; e->say = SAY_PEND_ASKS; return 0; }
		if (own[1]) own[2] ^= 1;
		if (own[2]) e->say = SAY_PEND_AFTER;
		else { s->told |= CCT_TURNS; e->say = SAY_PEND_TELLS; }
		return 0;
	case EDEK:			/* own[0]: 1 has heard that it was opened, 2 is on television */
		HELLO('E', SAY_EDEK)
		if (s->box & CCB_BOX) {
			if (e->arg == 0) { e->what |= PW_ASK; e->say = SAY_EDEK_BACK; return 0; }
			if (e->arg == 2) { e->say = SAY_EDEK_WARN; return 0; }
			s->box ^= CCB_BOX | CCB_EDEK;
			UP(s->curious, CC_SCALE, 1);
			e->say = SAY_EDEK_SHUT;
		} else if (s->box & CCB_OLA && !(own[0] & 1)) { own[0] |= 1; e->say = SAY_EDEK_OPEN; }
		else if (s->box & CCB_RPT && !(own[0] & 2)) { own[0] |= 2; e->say = SAY_EDEK_TV; }
		else if (s->box & CCB_TAKERS && !(s->box & CCB_NOTE)) { s->box |= CCB_NOTE; e->say = SAY_EDEK_NOTE; }
		else if (s->box & CCB_TAKERS) e->say = SAY_EDEK_AFTER;	/* one box a game: only one of the three has it */
		else if (e->arg == 0) { e->what |= PW_ASK; e->say = SAY_EDEK_LEND; }
		else if (e->arg == 1) { s->box |= CCB_BOX; e->say = SAY_EDEK_WARN; }
		return 0;
	case ASTRO:			/* own[0]: the lamp has just gone out */
		HELLO('A', SAY_ASTRO)
		if (own[0]) { own[0] = 0; e->say = SAY_ASTRO_GIVES; return 0; }
		if (s->told & CCT_DARK) { e->say = SAY_ASTRO_AFTER; return 0; }
		for (n = 0; n < CC_USED && (s->worn[n] < 4 || s->worn[n] > 6); n++) ;	/* Circuit killer */
		if (n < CC_USED && s->mp >= CC_COST(s, 3)) {
			s->mp = (uint8_t) (s->mp - CC_COST(s, 3));
			s->told |= CCT_DARK;
			if ((s->sparks & 15) < 15) s->sparks++;
			own[0] = 1;
			e->what |= PW_MORE;
			e->say = SAY_ASTRO_DARK;
			return 0;
		}
		own[2] ^= 1;
		e->say = own[2] ? SAY_ASTRO_ASKS : SAY_ASTRO_BIRDS;
		return 0;
	case QUINT:
		HELLO('5', SAY_QUINT)
		if (e->arg == 0) { e->what |= PW_ASK; e->say = SAY_QUINT_ASKS; }
		else if (e->arg == 2) { own[2] ^= 1; e->say = own[2] ? SAY_QUINT_QUIZ : SAY_QUINT_AFTER; }
		else if (s->pebbles == 0) e->say = SAY_QUINT_NONE;
		else if (s->pebbles % 5 == 0) e->say = SAY_QUINT_FIVES;
		else { s->pebbles = (uint16_t) (s->pebbles + 5 - s->pebbles % 5); e->say = SAY_QUINT_ROUND; }
		return 0;
	/* five sets on a roundabout */
	case WANDA:
		HELLO('W', SAY_WANDA)
		if (s->told & CCT_SKY) {
			s->told &= (uint8_t) ~CCT_SKY;
			s->still = CC_NOW(s);
			e->say = SAY_WANDA_TOLD;
		} else if (!(s->told & CCT_WANDA)) { s->told |= CCT_WANDA; e->say = SAY_WANDA_ASKS; }
		else { e->say = (uint16_t) (SAY_WANDA_S1 + own[2]); own[2] = (uint8_t) ((own[2] + 1) % 5); }
		return 0;
	case QUIZ:			/* own[0], own[1]: when he last paid */
		HELLO('Q', SAY_QUIZ)
		if (e->arg == 0) { e->what |= PW_ASK; e->say = (uint16_t) (SAY_QUIZ_Q1 + own[2]); return 0; }
		own[2] = (uint8_t) ((own[2] + 1) % 3);
		if (e->arg == 2) e->say = SAY_QUIZ_WRONG;
		else if (!(s->box & CCB_NOTE)) e->say = SAY_QUIZ_SOURCE;
		else if (!(s->bear & CCM_HOME) && !(s->box & CCB_LODZ)) {
			s->box ^= CCB_NOTE | CCB_LODZ;
			e->say = SAY_QUIZ_WIN;
		} else if (CC_SINCE(s, (unsigned) (own[0] | own[1] << 8)) < CC_LATER) e->say = SAY_QUIZ_SOURCE;
		else {
			n = CC_NOW(s);
			own[0] = (uint8_t) n; own[1] = (uint8_t) (n >> 8);
			s->box &= (uint8_t) ~CCB_NOTE;
			UP(s->coins, 255, 3);
			e->say = SAY_QUIZ_COINS;
		}
		return 0;
	case RPT:			/* own[0]: has said what the skill does */
		HELLO('R', SAY_RPT)
		if (s->box & CCB_RPT) { e->say = own[0] ? SAY_RPT_AFTER : SAY_RERUN_HOLD; own[0] = 1; }
		else if (s->box & CCB_BOX) {
			if (e->arg == 0) { e->what |= PW_ASK; e->say = SAY_RPT_ASKS; return 0; }
			if (e->arg == 2) return 0;
			s->box ^= CCB_BOX | CCB_RPT;
			e->what |= PW_GIFT;
			e->arg = CC_RERUN;
			e->say = SAY_RPT_GIVES;
		} else { e->say = (uint16_t) (SAY_RPT_1 + own[2]); own[2] = (uint8_t) ((own[2] + 1) % 3); }
		return 0;
	case TEST:			/* own[0]: has just put Loti right */
		HELLO('T', SAY_TEST)
		if (s->tipsy) { s->tipsy = 0; own[0] = 1; e->say = SAY_TEST_FIX; }
		else if (own[0]) { own[0] = 0; e->say = SAY_TEST_AFTER; }
		else { e->say = (uint16_t) (SAY_TEST_1 + own[2]); own[2] = (uint8_t) ((own[2] + 1) % 3); }
		return 0;
	case VOICE:			/* own[0]: has paid, own[1]: is about to say so */
		HELLO('V', CC_BEAR_IN(s) ? SAY_VOICE : SAY_VOICE_BACK)
		if (own[1]) { own[1] = 0; e->say = SAY_VOICE_PAYS; }
		else if (CC_BEAR_IN(s)) {
			n = own[2];
			own[2] = (uint8_t) ((n + 1) % 3);
			e->say = n == 1 ? SAY_VOICE_2 : n == 2 ? SAY_VOICE_3 : s->bear & CCM_MET ? SAY_VOICE_SEEN : SAY_VOICE_1;
		} else if (!own[0]) {
			own[0] = own[1] = 1;
			own[2] = 0;
			UP(s->coins, 255, 5);
			e->what |= PW_MORE;
			e->say = SAY_VOICE_BACK;
		} else { own[2] ^= 1; e->say = own[2] ? SAY_VOICE_AFTER : SAY_VOICE_BACK; }
		return 0;
	/* each says exactly how little there is to tell */
	case OLA:			/* own[0]: a line still to come */
		HELLO('O', SAY_OLA)
		if (own[0]) { own[0] = 0; e->say = SAY_OLA_GIVES; return 0; }
		if (s->box & CCB_BOX) {
			if (e->arg == 0) { e->what |= PW_ASK; e->say = SAY_OLA_ASKS; return 0; }
			if (e->arg == 2) return 0;
			s->box ^= CCB_BOX | CCB_OLA;
			UP(s->coins, 255, 3);
			UP(s->absurd, CC_SCALE, 1);
			own[0] = 1;
			e->what |= PW_MORE;
			e->say = SAY_OLA_OPENS;
			return 0;
		}
		n = own[2];
		own[2] = (uint8_t) ((n + 1) % (s->box & CCB_OLA ? 3 : 2));
		e->say = n == 0 ? SAY_OLA_1 : n == 1 ? SAY_OLA_2 : SAY_OLA_AFTER;
		return 0;
	case BORYS:			/* own[0]: 1 Loti has sat down, 2 has told him of the bench */
		HELLO('B', SAY_BORYS)
		if (!(own[0] & 1)) {
			if (e->arg == 0) { e->what |= PW_ASK; e->say = SAY_BORYS_ASKS; return 0; }
			if (e->arg == 2) return 0;
			own[0] |= 1;
			s->hp = s->hpmax;
			e->say = SAY_BORYS_SAT;
			return 0;
		}
		n = own[2];
		own[2] = (uint8_t) ((n + 1) % 3);
		if (n == 1 && s->told & CCT_BENCH && !(own[0] & 2)) {
			own[0] |= 2;
			UP(s->coins, 255, 2);
			e->say = SAY_BORYS_TOLD;
		} else if (n == 1 && !(own[0] & 2)) e->say = SAY_BORYS_PRAGA;
		else e->say = n == 0 ? SAY_BORYS_1 : SAY_BORYS_AFTER;
		return 0;
	case STAS:			/* own[0], own[1]: when Loti last stood in for him; 2 in
					 * own[2]: has said how it is */
		HELLO('S', SAY_STAS)
		if (!(own[2] & 2)) { own[2] |= 2; e->say = SAY_STAS_1; return 0; }
		n = CC_SINCE(s, (unsigned) (own[0] | own[1] << 8)) < CC_LATER;
		if (n || s->box & CCB_NUT) {
			own[2] ^= 1;
			e->say = own[2] & 1 ? SAY_STAS_AFTER : SAY_STAS_LATER;
		} else if (s->venom) e->say = SAY_STAS_PALE;	/* he would not live to the front */
		else if (e->arg == 0) { e->what |= PW_ASK; e->say = SAY_STAS_ASKS; }
		else if (e->arg == 1) {		/* 23 steps, as if he had walked them */
			s->steps += 23;
			UP(s->hp, s->hpmax, 4);
			UP(s->mp, s->mpmax, 4);
			DOWN(s->immortal, 23);
			DOWN(s->tipsy, 23);
			DOWN(s->favour_left, 23);
			if (!s->favour_left) s->favour = CCF_NONE;
			n = CC_NOW(s);
			own[0] = (uint8_t) n; own[1] = (uint8_t) (n >> 8);
			s->box |= CCB_NUT;
			e->say = SAY_STAS_STOOD;
		}
		return 0;
	case LENA:			/* own[0]: has posted the dark */
		HELLO('L', SAY_LENA)
		if (s->told & CCT_DARK && !own[0]) { own[0] = 1; e->say = SAY_LENA_DARK; return 0; }
		n = own[2];
		own[2] = (uint8_t) ((n + 1) % 3);
		e->say = n == 1 ? SAY_LENA_2 : n == 2 ? SAY_LENA_3 : own[0] ? SAY_LENA_AFTER : SAY_LENA_1;
		return 0;
	case PAWEL:			/* he or Gerald has the feather, and the other one goes;
					 * own[0]: has told of the film, own[1]: a line to come */
		if (s->yard & CCJ_TROPHY) return 0;
		HELLO('G', SAY_PAWEL)
		if (own[1]) { own[1] = 0; e->say = SAY_PAWEL_GIVES; }
		else if (s->told & CCT_FAMOUS) e->say = SAY_PAWEL_AFTER;
		else if (s->box & CCB_FEATHER) {
			s->box &= (uint8_t) ~CCB_FEATHER;
			s->told |= CCT_FAMOUS;
			s->favour = CCF_UNSEEN;
			s->favour_left = 23;
			own[1] = 1;
			e->what |= PW_MORE;
			e->say = SAY_PAWEL_GETS;
		} else if (!own[0]) { own[0] = 1; e->say = SAY_PAWEL_1; }
		else { s->told |= CCT_PAWEL; e->say = SAY_PAWEL_ASKS; }
		return 0;
	/* a courtyard */
	case KRYSIA:			/* own[0]: has spoken of the cat; the first that fits */
		HELLO('K', SAY_KRYSIA)
		own[2] ^= 1;
		if ((s->yard & (CCJ_PASS | CCJ_SIGN)) == CCJ_PASS) { s->yard |= CCJ_SIGN; e->say = SAY_KRYSIA_SPY; }
		else if ((s->told & (CCT_WANDA | CCT_SKY)) == CCT_WANDA) { s->told |= CCT_SKY; e->say = SAY_KRYSIA_SKY; }
		else if (s->box & CCB_OLA && !own[0]) { own[0] = 1; e->say = SAY_KRYSIA_CAT; }
		else if ((s->bear & (CCM_MET | CCM_HOME)) == CCM_MET && !(s->box & CCB_LODZ))
			e->say = own[2] ? SAY_KRYSIA_BEAR : SAY_KRYSIA_QUIZ;
		else e->say = !own[2] ? SAY_KRYSIA_BIKE : s->box & CCB_OLA ? SAY_KRYSIA_SKY : SAY_KRYSIA_BOX;
		return 0;
	case HENIEK:			/* own[0]: has taught his skill, 2: and said what it does;
					 * own[1]: a feather to come */
		HELLO('H', SAY_HENIEK)
		if (own[1]) { own[1] = 0; e->say = SAY_HENIEK_GIVES; }
		else if (s->bear & CCM_HOME && !own[0]) {
			own[0] = 1;
			e->what |= PW_GIFT;
			e->arg = CC_HOMING;
			e->say = SAY_HENIEK_HOME;
		} else if (own[0] == 1) { own[0] = 2; e->say = SAY_HOMING_HOLD; }
		else if (s->told & CCT_PAWEL && !(s->told & CCT_FAMOUS) && !(s->yard & CCJ_TROPHY) && !(s->box & CCB_FEATHER)) {
			s->box |= CCB_FEATHER;
			own[1] = 1;
			e->what |= PW_MORE;
			e->say = SAY_HENIEK_STAR;
		} else {
			n = own[2];
			own[2] = (uint8_t) ((n + 1) % (own[0] ? 3 : 2));
			e->say = n == 0 ? SAY_HENIEK_1 : n == 1 ? SAY_HENIEK_LENS : SAY_HENIEK_AFTER;
		}
		return 0;
	case ZOGG:			/* waits outside the door; lotihall's desk signs */
		if (e->event == PE_ENTER) {
			if (own[3] != 'Z') { own[0] = 0; own[3] = 'Z'; e->say = SAY_ZOGG; }
		} else if (s->zogg == CCO_NEW) {
			if (e->arg == 0) { e->what |= PW_ASK; e->say = SAY_ZOGG_ASKS; }
			else if (e->arg == 1) { s->zogg = CCO_INDEX; e->say = SAY_ZOGG_INDEX; }
		} else if (s->zogg == CCO_SIGNED) {
			s->zogg = CCO_GROWN;
			s->cab |= CCX_CRYSTAL;
			e->say = SAY_ZOGG_CRYSTAL;
		} else if (s->zogg == CCO_INDEX && (own[0] ^= 1)) e->say = SAY_ZOGG_WAITS;
		else {
			s->cab |= CCX_BLIP;
			e->say = s->cab & CCX_REMOTE ? SAY_ZOGG_FOUND : SAY_ZOGG_CAB;
		}
		return 0;
	case SAUCER:
		if (e->event == PE_ENTER) {
			if (own[3] != 'S') { own[3] = 'S'; e->say = SAY_SAUCER; }
		} else if (!(s->cab & CCX_REMOTE)) { s->cab |= CCX_BLIP; e->say = SAY_SAUCER_SHUT; }
		else {
			if (!(s->cab & CCX_OPEN)) { s->cab |= CCX_OPEN; e->say = SAY_SAUCER_OPENS; }
			e->what |= PW_SCENE;
			e->arg = CCS_CAB;
		}
		return 0;
	case FARE:			/* he is there only when he has paid */
		if (s->fare == CC_PAID && (own[3] != 'F' || e->event != PE_ENTER)) {
			own[0] = (uint8_t) (own[3] == 'F' && !own[0]);
			own[3] = 'F';
			e->say = own[0] ? SAY_FARE_TOWN : SAY_FARE_AFTER;
		}
		return 0;
	case TICKETS:			/* a coin for a ticket, a ticket to the next stop;
					 * lotiui.c sees that he is elsewhere */
		if (e->event == PE_ENTER) {
			if (own[3] != 'T') { own[3] = 'T'; e->say = SAY_TICKETS; }
		} else if (CC_IS_FACT(s) && e->arg == 0) { e->what |= PW_ASK; e->say = SAY_TICKETS_FACT; }
		else if (CC_IS_FACT(s)) {
			if (e->arg != 1) return 0;
			e->say = SAY_TICKETS_FREE;
			s->from = s->place;
			s->place = CC_NEXT_STOP(s->place);
			s->stands = 0;
		} else if (s->tickets == 0) {
			if (s->coins == 0) e->say = SAY_TICKETS_POOR;
			else if (e->arg == 0) { e->what |= PW_ASK; e->say = SAY_TICKETS_ASKS; }
			else if (e->arg == 1) { s->coins--; UP(s->tickets, CC_FARES, 1); e->say = SAY_TICKETS_SOLD; }
		} else if (e->arg == 0) { e->what |= PW_ASK; e->say = SAY_TICKETS_RIDE; }
		else if (e->arg == 1) {
			s->tickets--;
			e->say = s->tickets || own[0] ? SAY_TICKETS_GO2 : SAY_TICKETS_GO;
			own[0] = 1;
			s->from = s->place;
			s->place = CC_NEXT_STOP(s->place);
			s->stands = 0;
		} else if (e->arg == 3) {
			if (s->tickets >= CC_FARES) e->say = SAY_TICKETS_FULL;
			else if (s->coins == 0) e->say = SAY_TICKETS_POOR;
			else { s->coins--; s->tickets++; e->say = SAY_TICKETS_SOLD; }
		}
		return 0;
	case BEAMER:			/* takes two of magic; so does the way back */
		if (e->event == PE_ENTER) {
			if (own[3] != 'B') { own[3] = 'B'; e->say = s->place == CC_BEAM_IN ? SAY_BEAMER_IN : SAY_BEAMER; }
		} else if (s->mp < 2) e->say = SAY_BEAMER_TIRED;
		else if (e->arg == 0) { e->what |= PW_ASK; e->say = SAY_BEAMER_ASKS; }
		else if (e->arg == 1) {
			s->mp = (uint8_t) (s->mp - 2);
			own[0] = (uint8_t) (own[0] % 3 + 1);
			e->say = (uint16_t) (SAY_BEAMER_1 + own[0] - 1);
			if (own[0] == 2 && s->pebbles < 0xFFFF) s->pebbles++;
			s->from = s->place;
			s->place = s->place == CC_BEAM_IN ? CC_BEAM_OUT : CC_BEAM_IN;
			s->stands = 0;
		}
		return 0;
	case WAYO:			/* somebody noticed Loti: one of three in a game */
		if (CC_OPENER(s) != LEVEL - 1) return 0;
		HELLO('W', SAY_WAL + 5 * (LEVEL - 1))
		n = CC_STAGE(s);
		if (n == 0 && own[0] == 0) { own[0] = 1; e->what |= PW_MORE; e->say = SAY_WAL_SAW + 5 * (LEVEL - 1); }
		else if (n == 0) { s->way = 1; e->say = SAY_WAL_GIVES + 5 * (LEVEL - 1); }
		else e->say = (uint16_t) (SAY_WAL_WAITS + 5 * (LEVEL - 1) + (n == 4));
		return 0;
	case WAYM:			/* whom Loti may tell; the other one is gone then */
		n = CC_STAGE(s);
		if (n >= 2 ? CC_TOLD(s) != LEVEL - 1 : !CC_MAY_TELL(s, LEVEL - 1)) {
			if (n >= 2 && CC_MAY_TELL(s, LEVEL - 1) && own[3] != 'G') { own[3] = 'G'; e->say = SAY_WAY_GONE; }
			return 0;
		}
		HELLO('M', SAY_JOLA + 7 * (LEVEL - 1))
		if (own[0]) { own[0] = 0; e->say = SAY_JOLA_GIVES + 7 * (LEVEL - 1); }
		else if (n >= 2) e->say = SAY_JOLA_AFTER + 7 * (LEVEL - 1);
		else if (n == 0) e->say = SAY_JOLA + 7 * (LEVEL - 1);
		else if (e->arg == 0) { e->what |= PW_ASK; e->say = SAY_JOLA_ASKS + 7 * (LEVEL - 1); }
		else if (e->arg == 1) {
			s->way = 2 | (LEVEL - 1) << 3;
			own[0] = 1;
			e->what |= PW_MORE;
			e->say = (uint16_t) (SAY_JOLA_T1 + 7 * (LEVEL - 1) + CC_OPENER(s));
		}
		return 0;
	case SLIP:			/* is it you?  There is no way back to that */
		n = CC_STAGE(s);
		if (n < 2) return 0;
		HELLO('J', SAY_SLIP)
		if (n == 2 && e->arg == 0) { e->what |= PW_ASK; e->say = SAY_SLIP_ASKS; return 0; }
		if (n == 2) s->way = (uint8_t) ((s->way & ~7) | 3 | (e->arg == 1 ? CCV_ME : 0));
		e->say = (uint16_t) (n == 4 ? SAY_SLIP : SAY_SLIP_FACT + CC_FATE(s) - 1);
		return 0;
	case WAYE:			/* one of five ends, and what it changes for good */
		n = CC_FATE(s);
		if (n != LEVEL || CC_STAGE(s) < 3) return 0;
		n = CC_STAGE(s);
		HELLO('E', SAY_PASTE + 6 * (LEVEL - 1))
		if (own[0]) {
			e->say = (uint16_t) (SAY_PASTE_1 + 6 * (LEVEL - 1) + own[0]);
			if (++own[0] == 3) own[0] = 0; else e->what |= PW_MORE;
		} else if (n == 4) e->say = SAY_PASTE_AFTER + 6 * (LEVEL - 1);
		else if (e->arg == 0) { e->what |= PW_ASK; e->say = SAY_PASTE_ASKS + 6 * (LEVEL - 1); }
		else if (e->arg == 1) {
			s->way = (uint8_t) ((s->way & ~7) | 4);
			if (LEVEL == CCE_FACT) {
				s->mpmax = (uint8_t) (s->mpmax > 10 ? s->mpmax - 5 : 5);
				if (s->mp > s->mpmax) s->mp = s->mpmax;
			}
			if (LEVEL == CCE_LEGEND) UP(s->mpmax, 250, 5);
			own[0] = 1;
			e->what |= PW_MORE;
			e->say = SAY_PASTE_1 + 6 * (LEVEL - 1);
		}
		return 0;
	case WAYW:			/* one of two who say what became of it */
		if (CC_WITNESS(s) != LEVEL - 1) return 0;
		n = CC_END(s);
		if (e->event == PE_ENTER && own[3] == 'V' && own[0] == n) return 0;
		own[0] = (uint8_t) n;
		own[3] = 'V';
		e->say = (uint16_t) (SAY_FAF_0 + 6 * (LEVEL - 1) + n);
		return 0;
	case SLAB:			/* in the street where it began */
		if (!CC_IS_LEGEND(s) || s->place != CC_SLAB_AT(CC_OPENER(s))) return 0;
		HELLO('S', SAY_ENGR_2)
		own[0] ^= 1;
		e->say = own[0] ? SAY_WAY_SLAB : SAY_ENGR_2;
		return 0;
	case PAF:			/* a coin, and he looks for beer; nothing, and he hits */
		if (s->place != CC_PAF_AT(s->cast >> 5 & 1) || CC_PAF_AWAY(s)) return 0;
		s->paf = 0;
		if (s->smokes & CCZ_PEACE) {	/* he has had his cigarette */
			if (own[3] != 'P' || e->event != PE_ENTER) { own[3] = 'P'; e->say = SAY_PAF_PEACE; }
			return 0;
		}
		if (e->event == PE_ENTER && CC_HAS_ON(s, CC_NOST)) {	/* he does not begin */
			if (own[3] != 'P') { own[3] = 'P'; e->say = SAY_PAF_QUIET; }
			return 0;
		}
		n = s->pack[CCI_BEER] && !CC_FROZEN(s, CCI_BEER);
		if (e->arg == 0 && (n || s->coins || s->smokes & CCZ_PACKET)) {
			e->what |= PW_ASK;
			e->say = s->smokes & CCZ_PACKET ? SAY_PAF_SMOKE_ASKS : n && s->coins ? SAY_PAF_BEER_ASKS : n ? SAY_PAF_BEER_ONLY : SAY_PAF_ASKS;
			return 0;
		}
		if (e->arg == 1 && s->smokes & CCZ_PACKET) {
			s->smokes &= (uint8_t) ~CCZ_PACKET;
			if (s->smokes & CCZ_LIGHTER) {
				s->smokes |= CCZ_PEACE;
				s->mp = s->mpmax;
				own[3] = 'P';
				e->say = SAY_PAF_LIT;
			} else {
				s->paf = (uint16_t) (s->steps + 115);
				e->say = SAY_PAF_UNLIT;
			}
		} else if (n && (e->arg == 3 || (e->arg == 1 && !s->coins))) {
			(void) CC_TAKE(s, CCI_BEER);
			UP(s->hp, s->hpmax, 5);
			s->paf = (uint16_t) (s->steps + 115);
			e->say = SAY_PAF_BEER;
		} else if (e->arg == 1) {
			s->coins--;
			s->paf = (uint16_t) (s->steps + 46);
			e->say = SAY_PAF_COIN;
		} else {
			s->paf = (uint16_t) (s->steps + 23);
			e->say = e->arg ? SAY_PAF_ANGRY : SAY_PAF_POOR;
			e->what |= PW_FIGHT;
			e->being = CC_PAFNUCY;
		}
		return 0;
	case BAL:			/* two of five questions, one answer, and no sense; own[0]: has answered */
		HELLO('W', SAY_BAL)
		if (own[0]) { own[0] = 0; e->say = SAY_BAL_SENSE; }
		else if (e->arg == 0) {
			own[1] = (uint8_t) ((own[1] + e->roll(s, 4)) % 5);
			e->what |= PW_ASK;
			e->say = SAY_BAL_ASKS_1 + own[1] + (s->pack[CCI_BEER] && !CC_FROZEN(s, CCI_BEER) ? 5 : 0);
		} else if (e->arg == 3) {	/* and nothing happens */
			(void) CC_TAKE(s, CCI_BEER);
			if (s->empties < CC_FEW) s->empties++;
			e->say = SAY_BAL_BEER;
		} else {
			n = own[1] + e->arg - 1;
			own[0] = 1;
			e->what |= PW_MORE;
			e->say = SAY_BAL_1 + (n > 4 ? 0 : n);
		}
		return 0;
	case OPEN:			/* the needle case from home: one of two brings it */
		if (CC_POST(s) != LEVEL - 1) return 0;
		HELLO('O', SAY_OLE + 7 * (LEVEL - 1))
		n = CC_HOMED(s);
		if (n == CCO_NOT && own[0] == 0) {
			own[0] = 1;
			e->what |= PW_MORE;
			e->say = (uint16_t) (SAY_OLE_SAW + 7 * (LEVEL - 1) + (s->angel == CCG_NOSTALGIA));
		} else if (n == CCO_NOT) { s->home = CCO_CASE; e->say = SAY_OLE_GIVES + 7 * (LEVEL - 1); }
		else e->say = (uint16_t) (SAY_OLE_WAITS + 7 * (LEVEL - 1) + (n >= CCO_LETTER ? 2 : n >= CCO_OPEN && n != CCO_STILL));
		return 0;
	case PRESS:			/* work that ends: then the barrel or the bottles */
		n = CC_HOMED(s);
		if (n >= CCO_STILL) { if (own[3] != 'G') { own[3] = 'G'; e->say = SAY_HOME_GONE; } return 0; }
		HELLO('C', SAY_CEL)
		if (n == CCO_NOT) e->say = SAY_CEL;
		else if (n >= CCO_OPEN) e->say = SAY_CEL_AFTER;
		else if (e->arg == 0) { e->what |= PW_ASK; e->say = n == CCO_CASE ? SAY_CEL_ASKS : SAY_CEL_ASKS2; }
		else if (n == CCO_CASE) { if (e->arg == 1) { s->home = CCO_PRESSED; e->say = SAY_CEL_1; } }
		else if (e->arg == 1) { s->home = CCO_OPEN; e->say = SAY_CEL_OPEN; }
		else if (s->empties < 5) e->say = SAY_CEL_FEW;
		else { DOWN(s->empties, 5); s->home = CCO_BOTTLE; e->say = SAY_CEL_BOTTLE; }
		return 0;
	case WIESIA:			/* work that does not end: they sleep */
		n = CC_HOMED(s);
		if (n >= CCO_PRESSED && n < CCO_STILL) { if (own[3] != 'G') { own[3] = 'G'; e->say = SAY_HOME_GONE; } return 0; }
		HELLO('W', SAY_WIE)
		if (n == CCO_NOT) e->say = SAY_WIE;
		else if (n >= CCO_LETTER) e->say = SAY_WIE_AFTER;
		else if (n == CCO_CASE && e->arg == 0) { e->what |= PW_ASK; e->say = SAY_WIE_ASKS; }
		else if (n == CCO_CASE) {
			if (e->arg != 1) return 0;
			s->home = CCO_STILL | (s->angel == CCG_NOSTALGIA ? CCO_NOST : 0);
			own[0] = 1;
			e->what |= PW_MORE;
			e->say = SAY_WIE_1;
		} else if (own[0]) {
			e->say = (uint16_t) (SAY_WIE_1 + own[0]);
			if (++own[0] == 3) own[0] = 0; else e->what |= PW_MORE;
		} else e->say = s->home & CCO_NOST ? SAY_WIE_KEEP : SAY_WIE_POST;
		return 0;
	case ZENEK:			/* home is a barrel: open one stretch in five */
		n = CC_HOMED(s);
		if (n != CCO_OPEN && n != CCO_BARREL) return 0;
		HELLO('Z', SAY_ZEN)
		if (n == CCO_OPEN) { s->home = CCO_BARREL; own[0] = 1; e->what |= PW_MORE; e->say = SAY_ZEN_1; }
		else if (own[0]) {
			e->say = (uint16_t) (SAY_ZEN_1 + own[0]);
			if (++own[0] == 4) own[0] = 0; else e->what |= PW_MORE;
		} else if (s->steps / 23 % 5) e->say = SAY_ZEN_SHUT;
		else {				/* it never puts him to sleep */
			s->hp = s->hpmax; s->mp = s->mpmax;
			UP(s->tipsy, 3 * CC_SIP, CC_SIP);
			e->say = SAY_ZEN_OPEN;
		}
		return 0;
	case MARIAN:			/* home is a bottle: a full one for an empty one */
		if (CC_HOMED(s) != CCO_BOTTLE) return 0;
		HELLO('R', SAY_MAR)
		if (own[0] < 2) { own[0]++; if (own[0] == 1) e->what |= PW_MORE; e->say = (uint16_t) (SAY_MAR_1 + own[0] - 1); }
		else if (s->empties == 0) e->say = SAY_MAR_NONE;
		else if (e->arg == 0) { e->what |= PW_ASK; e->say = SAY_MAR_ASKS; }
		else if (e->arg == 1 && s->cider >= CC_CIDERS) e->say = SAY_MAR_FULL;
		else if (e->arg == 1) { s->empties--; s->cider++; e->say = SAY_MAR_SWAP; }
		return 0;
	case BOZENA:			/* home is a letter: five euros, once in 115 steps */
		n = CC_HOMED(s);
		if (n != CCO_STILL && n != CCO_LETTER) return 0;
		HELLO('B', SAY_BOZ)
		if (n == CCO_STILL && e->arg == 0) { e->what |= PW_ASK; e->say = SAY_BOZ_ASKS; }
		else if (n == CCO_STILL) {
			if (e->arg != 1) return 0;
			if (s->euros < 5 && s->coins == 0) { e->say = SAY_BOZ_POOR; return 0; }
			if (s->euros >= 5) s->euros = (uint8_t) (s->euros - 5); else s->coins--;
			s->home = CCO_LETTER;
			s->home_at = (uint8_t) (s->steps / 115);
			own[0] = 1;
			e->what |= PW_MORE;
			e->say = SAY_BOZ_1;
		} else if (own[0]) {
			e->say = (uint16_t) (SAY_BOZ_1 + own[0]);
			if (++own[0] == 3) own[0] = 0; else e->what |= PW_MORE;
		} else if (s->home_at == (uint8_t) (s->steps / 115)) e->say = SAY_BOZ_NONE;
		else { s->home_at = (uint8_t) (s->steps / 115); UP(s->euros, 255, 5); e->say = SAY_BOZ_PAY; }
		return 0;
	case IGNACY:			/* home is a drawer, and only for who misses it */
		n = CC_HOMED(s);
		if (n != CCO_DRAWER && s->home != (CCO_STILL | CCO_NOST)) return 0;
		HELLO('I', SAY_IGN)
		if (n == CCO_STILL && e->arg == 0) { e->what |= PW_ASK; e->say = SAY_IGN_ASKS; }
		else if (n == CCO_STILL) {
			if (e->arg != 1) return 0;
			s->home = CCO_DRAWER | CCO_NOST;
			s->home_at = (uint8_t) (s->steps / 23 - 1);
			own[0] = 1;
			e->what |= PW_MORE;
			e->say = SAY_IGN_1;
		} else if (own[0]) {
			e->say = (uint16_t) (SAY_IGN_1 + own[0]);
			if (++own[0] == 3) own[0] = 0; else e->what |= PW_MORE;
		} else if (s->home_at == (uint8_t) (s->steps / 23)) e->say = SAY_IGN_SOON;
		else {
			s->home_at = (uint8_t) (s->steps / 23);
			s->hp = s->hpmax; s->mp = s->mpmax; s->tipsy = 0;
			e->say = SAY_IGN_NAP;
		}
		return 0;
	/* between two sequels */
	case PLUMB:			/* the same man on both banks; own[2]: the next line */
		if (s->place == s->remote && !(s->cab & CCX_REMOTE)) return 0;
		HELLO('P', SAY_PLUMB)
		if (e->arg == 0) { e->what |= PW_ASK; e->say = SAY_PLUMB_ASKS; }
		else if (e->arg != 1) { e->say = (uint16_t) (SAY_PLUMB_1 + own[2]); own[2] = (uint8_t) ((own[2] + 1) % 3); }
		else if (!s->coins) e->say = SAY_PLUMB_BROKE;
		else {
			s->coins--;
			s->from = s->place;
			s->place = s->place == CC_PLUMB_OUT ? CC_PLUMB_IN : CC_PLUMB_OUT;
			s->stands = 0;
			e->say = SAY_PLUMB_GO;
		}
		return 0;
	case CHOMP:			/* own[0], own[1]: when he was fed */
		HELLO('Y', SAY_CHOMP)
		if (e->arg == 1 && s->pebbles >= 5) {
			s->pebbles = (uint16_t) (s->pebbles - 5);
			n = CC_NOW(s);
			own[0] = (uint8_t) n; own[1] = (uint8_t) (n >> 8);
			s->favour = CCF_UNSEEN;
			s->favour_left = 23;
			e->say = SAY_CHOMP_EATS;
		} else if (e->arg == 0 && s->pebbles && CC_SINCE(s, (unsigned) (own[0] | own[1] << 8)) >= 23) {
			if (s->pebbles < 5) e->say = SAY_CHOMP_POOR;
			else { e->what |= PW_ASK; e->say = SAY_CHOMP_ASKS; }
		} else {
			e->say = own[2] == 2 ? SAY_CHOMP_AFTER : (uint16_t) (SAY_CHOMP_1 + own[2]);
			own[2] = (uint8_t) ((own[2] + 1) % 3);
		}
		return 0;
	case GOAT:			/* own[0]: has heard that the bear got there */
		if (CC_TWOWAY(s) || s->steps / 23 % 5 >= 2) return 0;
		HELLO('G', SAY_GOAT)
		if (s->box & CCB_LODZ) e->say = SAY_GOAT_TICKET;
		else if (!CC_BEAR_IN(s) && !own[0]) { own[0] = 1; e->say = SAY_GOAT_GONE; }
		else {
			n = own[2];
			own[2] = (uint8_t) (n >= ((s->bear & (CCM_MET | CCM_HOME)) == CCM_MET ? 3 : 2) ? 0 : n + 1);
			e->say = (uint16_t) (SAY_GOAT_1 + n);	/* GOAT_BEAR is the fourth */
		}
		return 0;
	case AGENT:
		if (!CC_TWOWAY(s)) return 0;
		HELLO('J', SAY_AGENT)
		if (s->yard & CCJ_FUNDS) e->say = SAY_AGENT_AFTER;
		else if (s->yard & CCJ_SIGN) {
			if (!own[0]) { own[0] = 1; e->what |= PW_MORE; e->say = SAY_AGENT_SIGN; return 0; }
			s->yard |= CCJ_FUNDS;
			UP(s->dollars, 255, 1);
			e->say = SAY_AGENT_GIVES;
		} else if (!(s->yard & CCJ_PASS)) { s->yard |= CCJ_PASS; e->say = SAY_AGENT_PASS; }
		else {
			e->say = own[2] == 0 ? SAY_AGENT_WAITS : own[2] == 1 ? SAY_AGENT_GOAT : SAY_AGENT_PASS;
			own[2] = (uint8_t) ((own[2] + 1) % 3);
		}
		return 0;
	case GERALD:			/* the feather is his, or Pawel's */
		if (s->told & CCT_FAMOUS) return 0;
		HELLO('G', SAY_GERALD)
		if (s->box & CCB_FEATHER && e->arg == 0) { e->what |= PW_ASK; e->say = SAY_GERALD_ASKS; return 0; }
		if (s->box & CCB_FEATHER && e->arg == 1) {
			s->box &= (uint8_t) ~CCB_FEATHER;
			s->yard |= CCJ_TROPHY;
			UP(s->coins, 255, 5);
			e->say = SAY_GERALD_PAYS;
			return 0;
		}
		n = own[2];
		own[2] = (uint8_t) (n >= (s->yard & CCJ_TROPHY ? 3 : 2) ? 0 : n + 1);
		e->say = n == 3 ? SAY_GERALD_AFTER : (uint16_t) (SAY_GERALD_1 + n);
		return 0;
	/* more of the courtyard */
	case ZENON:			/* own[0], own[1]: when Loti last beat the carpet */
		HELLO('Z', SAY_ZENON)
		if (e->arg == 2) { e->say = (uint16_t) (SAY_ZENON_1 + own[2]); own[2] ^= 1; }
		else if (CC_SINCE(s, (unsigned) (own[0] | own[1] << 8)) < CC_LATER) e->say = SAY_ZENON_LATER;
		else if (e->arg == 0) { e->what |= PW_ASK; e->say = SAY_ZENON_ASKS; }
		else if (!CC_PUT(s, CCI_JAR)) e->say = SAY_PACK_FULL;
		else {
			n = CC_NOW(s);
			own[0] = (uint8_t) n; own[1] = (uint8_t) (n >> 8);
			s->hp = (uint8_t) (s->hp > 2 ? s->hp - 2 : 1);
			e->say = SAY_ZENON_GIVES;
		}
		return 0;
	case HOLE:			/* cc_meet knows what the noise is good for */
		HELLO('D', SAY_HOLE)
		if (s->haunt & CCG_DRILL) { e->say = SAY_HOLE_STILL; return 0; }
		if (CC_FLAT(s)) {
			if (e->arg == 0) ASK(SAY_HOLE_ASKS);
			if (e->arg == 1) { s->haunt |= CCG_DRILL | 5 << 4; e->say = SAY_HOLE_GIVES; return 0; }
		} else if (e->arg) return 0;
		e->say = (uint16_t) (SAY_HOLE_1 + own[2]);	/* HOLE_QUIET is the fifth */
		own[2] = (uint8_t) ((own[2] + 1) % 5);
		return 0;
	case MIETEK:			/* own[0], own[1]: when the Fiat last rolled */
		HELLO('M', SAY_MIETEK)
		if (e->arg == 2) {
			n = own[2];
			own[2] = (uint8_t) (n >= ((s->bear & (CCM_MET | CCM_HOME)) == CCM_MET ? 2 : 1) ? 0 : n + 1);
			e->say = n == 0 ? SAY_MIETEK_1 : n == 1 ? SAY_MIETEK_BIKES : SAY_MIETEK_BEAR;
		} else if (CC_SINCE(s, (unsigned) (own[0] | own[1] << 8)) < CC_LATER) e->say = SAY_MIETEK_BACK;
		else if (e->arg == 0) { e->what |= PW_ASK; e->say = SAY_MIETEK_ASKS; }
		else {
			n = CC_NOW(s);
			own[0] = (uint8_t) n; own[1] = (uint8_t) (n >> 8);
			s->hp = (uint8_t) (s->hp > 2 ? s->hp - 2 : 1);
			s->from = s->place;
			s->place = CC_DOWNHILL;
			s->stands = 0;
			e->say = SAY_MIETEK_RIDE;
		}
		return 0;
	case WOODCHUCK:			/* five floors down, once a game; own[0]: the floor,
					 * own[1]: how often Loti said something ordinary */
		HELLO('C', SAY_WOOD)
		if (own[0] > 5) e->say = own[1] >= 3 ? SAY_WOOD_PLAIN2 : SAY_WOOD_TWIST2;
		else if (own[0] == 5) {
			own[0]++;
			if (own[1] >= 3) { s->hp = s->hpmax; s->mp = s->mpmax; e->say = SAY_WOOD_PLAIN; }
			else {
				s->pebbles = (uint16_t) (s->pebbles > 0xFFFF - 23 ? 0xFFFF : s->pebbles + 23);
				UP(s->absurd, CC_SCALE, 1);
				e->say = SAY_WOOD_TWIST;
			}
		} else {
			e->say = (uint16_t) (SAY_WOOD_1 + 3 * own[0] + e->arg);
			if (e->arg == 0) { e->what |= PW_ASK; return 0; }
			own[0]++;
			own[1] = (uint8_t) (own[1] + e->arg - 1);
			e->what |= PW_MORE;
		}
		return 0;
	case SPHINX:			/* a door; who is behind it: lotisphinx.c */
		if (e->event != PE_ENTER) { e->what |= PW_SCENE; e->arg = CCS_SPHINX; }
		else if (own[3] != 'S') { own[3] = 'S'; e->say = SAY_SPHX_DOOR; }
		return 0;
	case HAUNT:			/* another: lotihaunt.c */
		if (e->event != PE_ENTER) { e->what |= PW_SCENE; e->arg = CCS_HAUNT; }
		else if (own[3] != 'H') { own[3] = 'H'; e->say = SAY_HAUNT_DOOR; }
		return 0;
	case RYSZARD:			/* asked for cigarettes, he tells the legend of the last kiosk */
		SPEAKS
		HELLO('T', SAY_RYSZARD)
		if (s->smokes & (CCZ_PACKET | CCZ_PEACE)) e->say = SAY_RYS_FOUND;
		else if (e->arg == 0) ASK(SAY_RYS_ASKS);
		else if (e->arg == 1) {
			own[3] = 'T';		/* or SPEAKS would not go on */
			s->once |= CC_ONCE_LEGEND;
			TALK(SAY_RYS_NONE, SAY_RYS_1, SAY_RYS_5 - SAY_RYS_1);
		}
		else e->say = SAY_RYS_NO;
		return 0;
	case DINNERS: case RAMEN: case CHERRY: case KEBAB:	/* lotimilk.c */
		if (e->event != PE_ENTER) { e->what |= PW_SCENE; e->arg = CCS_MILK; }
		else if (own[3] != 'D') { own[3] = 'D'; e->say = PIECE == RAMEN ? SAY_RAMEN_DOOR : PIECE == CHERRY ? SAY_CHERRY_DOOR : PIECE == KEBAB ? SAY_KIOSK_DOOR : SAY_MILK_DOOR; }
		return 0;
	case HUDU:			/* a doll does not fight: cc_wear and cc_go know it */
		return 0;
	case STALL:			/* the story takes his magic, or gold: either way the doll; own[0]: what she says next */
		HELLO('S', SAY_STALL)
		if (s->bag[(CC_HUDU - 1) / 8] >> (CC_HUDU - 1) % 8 & 1) {
			e->say = SAY_STALL_1 + own[0];
			own[0] = (uint8_t) ((own[0] + 1) % 5);
		} else if (own[1]) {		/* she is telling it */
			e->say = SAY_STALL_TOLD_1 + own[1];
			if (own[1]++ < 2) { e->what |= PW_MORE; return 0; }
			own[1] = 0;
			s->mp = 0;
			e->what |= PW_GIFT;
			e->arg = CC_HUDU;
		} else if (e->arg == 0) ASK(SAY_STALL_ASKS);
		else if (e->arg == 1) { own[1] = 1; e->what |= PW_MORE; e->say = SAY_STALL_TOLD_1; }
		else if (s->coins < 5) e->say = SAY_STALL_POOR;
		else {
			s->coins = (uint8_t) (s->coins - 5);
			e->what |= PW_GIFT;
			e->arg = CC_HUDU;
			e->say = SAY_STALL_SOLD;
		}
		return 0;
	case BOOTH:			/* it flies: lotibooth.c */
		if (e->event != PE_ENTER) { e->what |= PW_SCENE; e->arg = CCS_BOOTH; }
		else if (!(s->booths[0] | s->booths[1]) && own[3] != 'B') { own[3] = 'B'; e->say = SAY_BOOTH_DOOR; }
		return 0;
	/*---- the court sits: a summons, whom it names, and where the evidence goes ----*/
	case JUDGE:
		SPEAKS
		if (s->court == CCT_ROSE) {
			if (e->event == PE_THING || own[3] != 'B') { own[3] = 'B'; e->say = SAY_COURT_BENCH; }
			return 0;
		}
		HELLO('T', SAY_JUDGE)
		n = s->court;
		if (n == CCT_COURT) { s->court = CCT_SUMMONS; e->say = SAY_JUDGE_GIVES; }
		else if (n == CCT_SUMMONS) e->say = SAY_JUDGE_WAITS;
		else if (n == CCT_SIGNED) {
			s->court = CCT_ROSE;
			s->pebbles = (uint16_t) (s->pebbles > 5 ? s->pebbles - 5 : 0);
			UP(s->hpmax, 250, 1);
			UP(s->hp, s->hpmax, 1);
			TALK(SAY_JUDGE_YOU, SAY_COURT_FINE, 1);
		} else if (n >= CCT_ADJOURNED) e->say = SAY_JUDGE_NEXT;
		else if (e->arg == 0) ASK(SAY_JUDGE_ASKS);
		else if (e->arg == 1) {
			s->court = n == CCT_BOOK ? CCT_ALOUD : CCT_GIVING;
			s->court_at = (uint8_t) (CC_ROUND115(s) - 1);
			TALK(n == CCT_BOOK ? SAY_JUDGE_BOOK : SAY_JUDGE_WALLET, SAY_JUDGE_NEXT, 0);
		}
		return 0;
	case LAWY:
		SPEAKS
		if (!CC_IN(CC_LAWYED, s->court)) GONE(SAY_COURT_GONE);
		HELLO('T', SAY_LAWY)
		n = s->court;
		if (n == CCT_COURT) e->say = SAY_LAWY;
		else if (n == CCT_SUMMONS) e->say = SAY_LAWY_HINT;
		else if (n == CCT_SIGNED) e->say = SAY_LAWY_YOU;
		else if (n == CCT_ALOUD) e->say = SAY_LAWY_LOST;
		else if (n == CCT_BOOK) {
			if (e->arg == 0) ASK(SAY_LAWY_ASKS);
			if (e->arg != 1) return 0;
			s->court = CCT_ADJOURNED;
			PAY(s->court_at);
			UP(s->coins, 250, 1);
			TALK(SAY_LAWY_BOOK, SAY_LAWY_PAYS, 0);
		} else if (DUE(s->court_at)) { PAY(s->court_at); UP(s->coins, 250, 1); e->say = SAY_LAWY_PAYS; }
		else e->say = SAY_LAWY_SOON;
		return 0;
	case JAIL:
		if (!CC_IN(CC_JAILED, s->court)) GONE(SAY_COURT_GONE);
		HELLO('T', SAY_JAIL)
		n = s->court;
		if (n == CCT_COURT) e->say = SAY_JAIL;
		else if (n == CCT_SIGNED) e->say = SAY_JAIL_SIGNED;
		else if (n == CCT_GIVING) e->say = SAY_JAIL_SAD;
		else if (n == CCT_CELL) e->say = PLAIN(s) ? SAY_JAIL_PLAIN : SAY_JAIL_AFTER;
		else if (e->arg == 0) ASK(n == CCT_SUMMONS ? SAY_JAIL_ASKS : SAY_JAIL_ASKS2);
		else if (e->arg == 1 && n == CCT_SUMMONS) { s->court = CCT_SIGNED; e->say = SAY_JAIL_SIGNED; }
		else if (e->arg == 1) { s->court = CCT_CELL; UP(s->coins, 250, 5); e->say = SAY_JAIL_IN; }
		return 0;
	case LIBG:			/* not there before anybody has a summons */
		SPEAKS
		n = s->court;
		if (!CC_IN(CC_LIBGED, n)) { if (n) GONE(SAY_COURT_GONE); return 0; }
		if (n == CCT_ALOUD && !CC_FIFTH(s)) return 0;
		HELLO('T', SAY_LIBG)
		if (n == CCT_BOOK) e->say = SAY_LIBG_WAITS;
		else if (n == CCT_ADJOURNED) e->say = SAY_LIBG_ADJ;
		else if (n == CCT_ALOUD) {
			if (DUE(s->court_at)) { PAY(s->court_at); s->mp = s->mpmax; e->say = SAY_LIBG_READS; }
			else e->say = SAY_LIBG_LATER;
		} else if (e->arg == 0) ASK(SAY_LIBG_ASKS);
		else if (e->arg == 1) { s->court = CCT_BOOK; TALK(SAY_LIBG_TAKES, SAY_LIBG_GIVES, 0); }
		return 0;
	case THIEF:
		SPEAKS
		n = s->court;
		if (!CC_IN(CC_THIEVED, n)) { if (n && n != CCT_CELL) GONE(SAY_COURT_GONE); return 0; }
		if (n == CCT_GIVING && !CC_FIFTH(s)) return 0;
		HELLO('T', SAY_THIEF)
		if (n == CCT_WALLET) e->say = SAY_THIEF_WAITS;
		else if (n == CCT_GIVING) {
			if (DUE(s->court_at)) {
				PAY(s->court_at);
				if (s->pebbles < 0xFFFE) s->pebbles = (uint16_t) (s->pebbles + 2);
				e->say = SAY_THIEF_BACK;
			} else e->say = SAY_THIEF_LATER;
		} else if (e->arg == 0) { ONCE(SAY_THIEF_1) ASK(SAY_THIEF_ASKS); }
		else if (e->arg == 1) { s->court = CCT_WALLET; TALK(SAY_THIEF_TAKES, SAY_THIEF_GIVES, 0); }
		return 0;
	case WRIT:			/* she types what Loti has done */
		n = s->court;
		n = n == CCT_COURT ? SAY_WRIT_0 : n < CCT_ADJOURNED ? SAY_WRIT_S : SAY_WRIT_1 + n - CCT_ADJOURNED;
		HELLO('T', (uint16_t) n)
		e->say = (uint16_t) n;
		return 0;
	/*---- who tells the hour: a bell, and three who have a use for it ----*/
	case BONG:
		SPEAKS
		if (s->hour == CCH_QUIET) return 0;	/* he went home in front of Loti */
		HELLO('T', SAY_BONG)
		n = s->hour;
		if (n == CCH_HOUR) { s->hour = CCH_BELL; e->say = SAY_BONG_GIVES; }
		else if (n == CCH_HONEY || n == CCH_HUSH) {
			if (e->arg == 0) ASK(n == CCH_HONEY ? SAY_BONG_ASKS : SAY_BONG_ASKS2);
			if (e->arg != 1) return 0;
			if (n == CCH_HONEY) {
				s->hour = CCH_BONG;
				PAY(s->hour_at);
				UP(s->coins, 250, 1);
				TALK(SAY_BONG_HONEY, SAY_BONG_PAYS, 0);
			} else {
				s->hour = CCH_QUIET;
				s->hour_at = (uint8_t) (CC_ROUND115(s) - 1);
				TALK(SAY_HUSH_OPEN1, SAY_HUSH_OPEN2, 0);
			}
		} else if (n == CCH_BONG && DUE(s->hour_at)) { PAY(s->hour_at); UP(s->coins, 250, 1); e->say = SAY_BONG_PAYS; }
		else e->say = PLAIN(s) ? SAY_BONG_PLAIN : n == CCH_BELL ? SAY_BONG_GIVES : n == CCH_HUNG ? SAY_BONG_BELL : SAY_BONG;
		return 0;
	case BEEK:
		SPEAKS
		if (!CC_IN(CC_BEEKED, s->hour)) GONE(SAY_HOUR_GONE);
		HELLO('T', SAY_BEEK)
		n = s->hour;
		if (n == CCH_BELL && e->arg == 0) { ONCE(SAY_BEEK_SWARM) ASK(SAY_BEEK_ASKS); }
		if (n == CCH_BELL) {
			if (e->arg == 1) { s->hour = CCH_HONEY; TALK(SAY_BEEK_RINGS, SAY_BEEK_GIVES, 0); }
		} else if (PLAIN(s)) e->say = SAY_BEEK_PLAIN;
		else e->say = n == CCH_HONEY ? SAY_BEEK_WAITS : n < CCH_BONG ? SAY_BEEK_SWARM : SAY_BEEK_AFTER;
		return 0;
	case QGK:
		SPEAKS
		if (!CC_IN(CC_QUIETED, s->hour)) GONE(SAY_HOUR_GONE);
		HELLO('T', SAY_QGK)
		n = s->hour;
		if (n == CCH_HOUR) { ONCE(SAY_QGK_1) e->say = SAY_QGK_LIST; }
		else if (n == CCH_HUSH) e->say = SAY_QGK_GIVES;
		else if (n == CCH_BED2) e->say = SAY_QGK_LIST;
		else if (n == CCH_BELL) {
			if (e->arg == 0) ASK(SAY_QGK_ASKS);
			if (e->arg == 1) { s->hour = CCH_HUSH; TALK(SAY_QGK_TAKES, SAY_QGK_GIVES, 0); }
		} else if (DUE(s->hour_at)) {
			PAY(s->hour_at);
			s->hp = s->hpmax; s->venom = 0; s->mp = 0;
			e->say = SAY_QGK_REST;
		} else e->say = SAY_QGK_SOON;
		return 0;
	case LABEL:			/* the bed is beside him, and he shows it */
		HELLO('T', SAY_LABEL)
		n = s->hour;
		if (n == CCH_HONEY || n == CCH_HUSH) {
			if (e->arg == 0) ASK(n == CCH_HONEY ? SAY_LABEL_ASKS : SAY_LABEL_ASKS2);
			if (e->arg != 1) return 0;
			s->hour = n == CCH_HONEY ? CCH_BED : CCH_BED2;
			s->hour_at = (uint8_t) (CC_ROUND115(s) - 1);
			e->say = SAY_LABEL_PLANTS;
		} else if (n == CCH_BED || n == CCH_BED2) {
			if (CC_FIFTH(s) && DUE(s->hour_at)) { PAY(s->hour_at); s->hp = s->hpmax; e->say = SAY_LABEL_BED; }
			else { own[2] ^= 1; e->say = own[2] & 1 ? SAY_LABEL_SHUT : SAY_LABEL_CLOCK; }
		} else { ONCE(SAY_LABEL_1) e->say = SAY_LABEL_CLOCK; }
		return 0;
	case GAZE:			/* a telescope in a coat of bees, or he */
		SPEAKS
		n = s->hour;
		if (!CC_IN(CC_GAZED, n)) {
			if (e->event == PE_THING || own[3] != 'B') { own[3] = 'B'; e->say = SAY_GAZE_BEES; }
			return 0;
		}
		HELLO('T', SAY_GAZE)
		if (n == CCH_STAR) e->say = SAY_GAZE_AFTER;
		else if (n != CCH_HONEY) { own[2] ^= 1; e->say = own[2] & 1 ? SAY_GAZE_1 : SAY_GAZE_BEE; }
		else if (e->arg == 0) ASK(SAY_GAZE_ASKS);
		else if (e->arg == 1) {
			s->hour = CCH_STAR;
			UP(s->mpmax, 250, 2);
			s->mp = s->mpmax;
			TALK(SAY_GAZE_STAR, SAY_GAZE_GIVES, 0);
		}
		return 0;
	case HOOK:
		n = s->hour;
		HELLO('T', n == CCH_HUNG ? SAY_HOOK_BELL : SAY_HOOK_EMPTY)
		if (n == CCH_HUNG) e->say = SAY_HOOK_BELL;
		else if (n != CCH_BELL) e->say = SAY_HOOK_EMPTY;
		else if (e->arg == 0) ASK(SAY_HOOK_ASKS);
		else if (e->arg == 1) { s->hour = CCH_HUNG; PAY(s->hour_at); e->say = SAY_HOOK_HUNG; }
		return 0;
	/*---- the prescription: each reads in it what he sells ----*/
	case DOC:
		SPEAKS
		HELLO('T', SAY_DOC)
		n = s->cure;
		if (n == CCX_WELL) { s->cure = CCX_SCRIPT; TALK(SAY_DOC_LOOKS, SAY_DOC_GIVES, 0); }
		else {				/* no table: a piece has no data */
			if (n >= CCX_TAKEN) n--;	/* the tailor did one or the other */
			e->say = (uint16_t) (n < CCX_OILED ? SAY_DOC_WAITS : SAY_DOC_E1 + n - CCX_OILED);
		}
		return 0;
	case CHEM:
		SPEAKS
		if (CC_MISSING(s) == 1) return 0;
		if (!CC_IN(CC_CHEMED, s->cure)) GONE(SAY_CURE_GONE);
		HELLO('T', SAY_CHEM)
		n = s->cure;
		if (n == CCX_SCRIPT && e->arg == 0) ASK(SAY_CHEM_ASKS);
		if (n == CCX_SCRIPT) {
			if (e->arg == 1) { s->cure = CCX_DROPS; TALK(SAY_CHEM_READS, SAY_CHEM_GIVES, 0); }
		} else e->say = PLAIN(s) ? SAY_CHEM_PLAIN : n == CCX_DROPS ? SAY_CHEM_WAITS : n == CCX_OILED ? SAY_CHEM_AFTER : SAY_CHEM;
		return 0;
	case BAKER:
		SPEAKS
		if (CC_MISSING(s) == 2) return 0;
		if (!CC_IN(CC_BAKED, s->cure)) GONE(SAY_CURE_GONE);
		HELLO('T', SAY_BAKER)
		n = s->cure;
		if (n == CCX_SCRIPT && e->arg == 0) ASK(SAY_BAKER_ASKS);
		if (n == CCX_SCRIPT) {
			if (e->arg != 1) return 0;
			s->cure = CCX_ROLLS;
			s->cure_at = (uint8_t) (CC_ROUND115(s) - 1);
			TALK(SAY_BAKER_READS, SAY_BAKER_GIVES, 0);
		} else if (n == CCX_ROLLS && DUE(s->cure_at)) {
			if (!CC_PUT(s, CCI_BREAD)) { e->say = SAY_PACK_FULL; return 0; }
			PAY(s->cure_at);
			e->say = SAY_BAKER_BREAD;
		} else e->say = PLAIN(s) ? SAY_BAKER_PLAIN : n == CCX_ROLLS ? SAY_BAKER_SOON : SAY_BAKER;
		return 0;
	case SOUL:			/* own[2] & 1: he has measured, and Loti must say which */
		SPEAKS
		if (CC_MISSING(s) == 0) return 0;
		if (!CC_IN(CC_SOULED, s->cure)) GONE(SAY_CURE_GONE);
		HELLO('T', SAY_SOUL)
		n = s->cure;
		if (n == CCX_OUTLET || n == CCX_TAKEN) e->say = SAY_SOUL_AFTER;
		else if (n != CCX_SCRIPT) e->say = SAY_SOUL_1;
		else if (!(own[2] & 1)) {
			if (e->arg == 0) ASK(SAY_SOUL_ASKS);
			if (e->arg == 1) { own[2] |= 1; e->what |= PW_MORE; e->say = SAY_SOUL_READS; }
		} else if (e->arg == 0) ASK(SAY_SOUL_ASKS2);
		else if (e->arg == 1) { s->cure = CCX_OUTLET; UP(s->hpmax, 250, 2); UP(s->hp, s->hpmax, 2); e->say = SAY_SOUL_OUT; }
		else { s->cure = CCX_TAKEN; e->say = SAY_SOUL_IN; }
		return 0;
	case NURSE:
		SPEAKS
		HELLO('T', SAY_NURSE)
		n = s->cure;
		if (n == CCX_WELL) e->say = SAY_NURSE;
		else if (n == CCX_SCRIPT) {
			if (e->arg == 0) ASK(SAY_NURSE_ASKS);
			if (e->arg != 1) return 0;
			s->cure = CCX_MAYBE;
			PAY(s->cure_at);
			s->hp = s->hpmax;
			TALK(SAY_NURSE_READS, SAY_NURSE_TEA, 1);
		} else if (n != CCX_MAYBE) e->say = SAY_NURSE_KNOWS;
		else if (DUE(s->cure_at)) { PAY(s->cure_at); s->hp = s->hpmax; e->say = SAY_NURSE_CUP; }
		else e->say = SAY_NURSE_SOON;
		return 0;
	case ROBOT:
		SPEAKS
		if (s->cure == CCX_OILED) GONE(SAY_ROBOT_GONE);
		if (!CC_IN(CC_ROBOTED, s->cure)) return 0;
		HELLO('T', SAY_ROBOT)
		if (e->arg == 0) { ONCE(SAY_ROBOT_1) ASK(SAY_ROBOT_ASKS); }
		if (e->arg == 1) { s->cure = CCX_OILED; UP(s->coins, 250, 5); TALK(SAY_ROBOT_OILED, SAY_ROBOT_PAYS, 0); }
		return 0;
	/*---- a beat too many ----*/
	case TUNER:
		SPEAKS
		HELLO('T', SAY_TUNER)
		n = CC_TICK(s);
		if (n == CCT_LOST) {
			if (e->arg == 0) { ONCE(SAY_TUNER_1) ASK(SAY_TUNER_ASKS); }
			if (e->arg == 1) { s->tick = CCT_BEATS; e->say = SAY_TUNER_GIVES; }
		} else e->say = (uint16_t) (n == CCT_BEATS ? SAY_TUNER_WAITS : n < CCT_HURRY ? SAY_TUNER_GIVEN : SAY_TUNER_E1 + n - CCT_HURRY);
		return 0;
	case TERESA: case BOGUMIL: case RELEVE:		/* seven lines each */
#define WHO	((PIECE - TERESA) & 3)	/* in range for the other pieces too, which leave this out */
#define LINE	(SAY_TERESA + 7 * WHO)
		SPEAKS
		n = CC_TICK(s);
		if (!CC_COUNTS(s, WHO)) { if (n >= CCT_MINUTE && CC_OFFBEAT(s) != WHO) GONE(SAY_TICK_GONE); return 0; }
		HELLO('T', LINE)
		if (n == CCT_BEATS && e->arg == 0) ASK(LINE + 2);
		if (n == CCT_BEATS) {
			if (e->arg == 1) { s->tick = (uint8_t) (CCT_MINUTE + WHO + 16 * (WHO + 1)); TALK(LINE + 3, LINE + 4, 0); }
		} else e->say = n == CCT_LOST ? LINE + 1 : n < CCT_HURRY ? LINE + 5 : LINE + 6;
		return 0;
#undef WHO
#undef LINE
	case NEARLY: case CATLADY: case GLASSMAN: case STUDY:	/* five lines */
#define WHO	((PIECE - NEARLY) & 3)
#define LINE	(SAY_NEARLY + 5 * WHO)
		SPEAKS
		n = CC_TICK(s);
		if (!CC_IN(CC_AWAITS(WHO), n)) return 0;
		HELLO('T', LINE)
		if (n >= CCT_HURRY) e->say = LINE + 4;
		else if (e->arg == 0) ASK(LINE + 1);
		else if (e->arg == 1) {
			s->tick = (uint8_t) ((s->tick & 0xF0) + CCT_HURRY + WHO);
			TALK(LINE + 2, LINE + 3, 0);
			e->what |= PW_GIFT;
			e->arg = CC_HURRY + WHO;
		}
		return 0;
#undef WHO
#undef LINE
	/*---- who teach a skill, and want something for it ----*/
	case TEACHER:			/* five lines each */
#define LINE	(SAY_LATCH + 5 * (LEVEL - 1))
		HELLO('T', LINE)
		/* what he teaches: Lock picking I first, and II and III to who comes back */
		n = LEVEL == 1 ? CC_PICKS : LEVEL == 6 ? CC_GLUTEN : CC_DISCO + LEVEL - 2;
		while (LEVEL == 1 && n < CC_PICKS + 2 && s->bag[0] >> (n - 1) & 1) n++;
		if (s->bag[(n - 1) / 8] >> (n - 1) % 8 & 1) { e->say = LINE + 4; return 0; }
		if (e->arg == 0) ASK(LINE + 1);
		if (e->arg != 1) return 0;
		if ((LEVEL == 1 || LEVEL == 5) && s->coins < 3) { e->say = LINE + 3; return 0; }
		if (LEVEL == 3 && !CC_TAKE(s, CCI_BREAD)) { e->say = LINE + 3; return 0; }
		if (LEVEL == 4 && s->mp < s->mpmax / 2) { e->say = LINE + 3; return 0; }
		if (LEVEL == 6 && s->soy == 0) { e->say = LINE + 3; return 0; }
		if (LEVEL == 1 || LEVEL == 5) s->coins = (uint8_t) (s->coins - 3);
		if (LEVEL == 2) s->steps += 23;		/* a whole song */
		if (LEVEL == 4) s->mp = 0;		/* the meeting */
		if (LEVEL == 6) s->soy--;
		e->say = LINE + 2;
		e->what |= PW_GIFT;
		e->arg = (uint8_t) n;
		return 0;
#undef LINE
	case LOCKED:			/* lotiui.c */
		return 0;
	/*---- alone, or bridges ----*/
	case PLANK:			/* the same man on both banks */
		HELLO('T', SAY_BRIDGE)
		if (e->arg == 0 && !(own[2] & 1)) {
			own[2] |= 1;
			e->what |= PW_MORE;
			e->say = PLAIN(s) ? SAY_BRIDGE_PLAIN : s->steps / 23 & 1 ? SAY_BRIDGE_1 : SAY_BRIDGE_2;
			return 0;
		}
		if (e->arg == 0) ASK(SAY_BRIDGE_ASKS);
		own[2] = 0;
		if (e->arg != 1) return 0;
		if (s->pebbles < 5) { e->say = SAY_BRIDGE_POOR; return 0; }
		s->pebbles = (uint16_t) (s->pebbles - 5);
		s->from = s->place;
		s->place = s->place == CC_PLANK_OUT ? CC_PLANK_IN : CC_PLANK_OUT;
		s->stands = 0;
		s->steps += 46;
		e->say = SAY_BRIDGE_GO;
		return 0;
	case CLOCK:
		SPEAKS
		HELLO('T', SAY_CLOCK)
		if (s->haunt & CCG_VOTE) { e->say = SAY_CLOCK_TIE; return 0; }
		if (CC_FLAT(s)) {
			if (e->arg == 0) ASK(SAY_CLOCK_ASKS);
			if (e->arg == 1) { s->haunt |= CCG_VOTE | 3 << 4; e->say = SAY_CLOCK_GIVES; return 0; }
		}
		n = (int) (s->steps / 23 % 5);
		TALK(n == 0 ? SAY_CLOCK_NOW : n == 4 ? SAY_CLOCK_NEXT : SAY_CLOCK_FAR,
			s->hour == CCH_HUNG ? SAY_CLOCK_BELL : s->hour == CCH_QUIET ? SAY_CLOCK_HUSH : SAY_CLOCK_1, 0);
		return 0;
	case SHADOW:
		SPEAKS
		HELLO('T', SAY_SHADOW)
		if (s->alone & CCA_WAGES) { e->say = SAY_SHADOW_AFTER; return 0; }
		s->alone |= CCA_WAGES;
		if (s->pebbles < 0xFFFA) s->pebbles = (uint16_t) (s->pebbles + 5);
		TALK(SAY_SHADOW_1, SAY_SHADOW_YOURS, 1);
		return 0;
	case LOAN:			/* nobody ever comes after Loti */
		if (CC_GUSTAW(s)) return 0;
		HELLO('T', SAY_LOAN)
		n = (int) (CC_ROUND115(s) & 0x7F);
		if (!(s->loan & 0x80)) {
			if (e->arg == 0) ASK(SAY_LOAN_ASKS);
			if (e->arg != 1) return 0;
			s->loan = (uint8_t) (0x80 | n);
			if (s->pebbles < 0xFFFA) s->pebbles = (uint16_t) (s->pebbles + 5);
			e->say = SAY_LOAN_GIVES;
		} else if ((s->loan & 0x7F) == n) e->say = SAY_LOAN_WAIT;
		else if (e->arg == 0) ASK(SAY_LOAN_DUE);
		else if (e->arg != 1 || s->pebbles < 6) e->say = SAY_LOAN_LATE;
		else { s->pebbles = (uint16_t) (s->pebbles - 5); s->loan = 0; e->say = SAY_LOAN_PAID; }
		return 0;
	case AUCT:
		SPEAKS
		if (!CC_GUSTAW(s)) return 0;
		HELLO('T', SAY_AUCT)
		if (s->alone & CCA_CHAIR) { e->say = SAY_AUCT_AFTER; return 0; }
		if (e->arg == 0) { ONCE(SAY_AUCT_1) ASK(SAY_AUCT_ASKS); }
		if (e->arg != 1) return 0;
		if (!s->pebbles) { e->say = SAY_AUCT_POOR; return 0; }
		s->pebbles--;
		s->alone |= CCA_CHAIR;
		s->hp = s->hpmax;
		TALK(SAY_AUCT_BID, SAY_AUCT_SOLD, 0);
		return 0;
	case DET:			/* he reads the stage of the court */
		n = s->court;
		n = n <= CCT_SUMMONS ? SAY_DET_0 : n == CCT_WALLET ? SAY_DET_WARM : n == CCT_CELL ? SAY_DET_CELL :
			n == CCT_GIVING ? SAY_DET_BACK : SAY_DET_NONE;
		HELLO('T', (uint16_t) n)
		e->say = (uint16_t) (n == SAY_DET_0 ? SAY_DET_1 : n);
		return 0;
	case LAST:
		SPEAKS
		HELLO('T', SAY_LAST)
		n = (s->court >= CCT_ADJOURNED) + (s->hour >= CCH_HUNG) + (s->cure >= CCX_OILED);
		if (s->alone & CCA_LAST) e->say = SAY_LAST_AFTER;
		else if (n < 3) e->say = n ? SAY_LAST_SOME : SAY_LAST_1;
		else { s->alone |= CCA_LAST; UP(s->coins, 250, 5); TALK(SAY_LAST_ALL, SAY_LAST_GIVES, 0); }
		return 0;
	case NEIGH:			/* own[0]: how often he was asked; own[3]: helped, this round */
		if (e->event == PE_ENTER) { own[0] = 0; return 0; }
		if (e->arg == 1 || e->arg == 2) {
			own[3] = CC_ROUND115(s);
			if (e->arg == 1 && s->pebbles < 0xFFFF) s->pebbles++;
			e->say = (uint16_t) ((e->arg == 1 ? SAY_NBT_1 : SAY_NBN_1) + CC_WHO(s) / 4);
			return 0;
		}
		if (e->arg) return 0;
		n = own[0];
		own[0] = (uint8_t) (n < 250 ? n + 1 : 3);
		if (n == 0) { e->say = (uint16_t) (SAY_NBW_1 + CC_WHO(s)); return 0; }
		if (n == 2 && DUE(own[3])) ASK((uint16_t) (SAY_NBA_1 + CC_WHO(s) / 4));
		/* small talk, then by turns a tip and more of it */
		e->say = (uint16_t) ((n > 2 && n & 1 ? SAY_NBG_1 : SAY_NBS_1) + (s->place * 3 + CC_ROUND115(s) + n / 2) % 20);
		return 0;
	case POSTBOX:			/* own[0]: its letter is out; own[1]: asked about it, or the tube */
		for (n = 0; n < CC_BOXES - 1 && CC_BOX_AT(n) != s->place; n++) ;
		if (e->event == PE_ENTER) {
			if (own[3] != 'L') { own[3] = 'L'; own[0] = 0; e->say = (uint16_t) (SAY_BOX_1 + n % 5); }
			own[1] = 0;
			if ((s->letter & CCL_BOX) == n + 1) e->say = SAY_BOX_HERE;
			return 0;
		}
		if ((s->letter & CCL_BOX) == n + 1) {
			if (e->arg == 0 && !(s->letter & CCL_READ) && !(s->posted & CCL_POSTMAN)) ASK(SAY_BOX_SEALED);
			if (e->arg == 2) {
				s->letter |= CCL_READ;
				if ((s->posted & CCL_COUNT) < 5) s->posted |= CCL_PRIED;
				if (s->mp < s->mpmax) s->mp = s->mpmax;
				e->say = (uint16_t) (SAY_LETTER_1 + n);
				return 0;
			}
			n = s->letter & CCL_READ;
			s->letter &= (uint8_t) ~CCL_LETTER;
			if (s->pebbles < 0xFFFB) s->pebbles += 5;
			if (s->posted & CCL_READER) { UP(s->coins, 250, 1); e->say = SAY_BOX_HUSH; return 0; }
			if (s->posted & CCL_POSTMAN) { e->say = SAY_BOX_PAID; return 0; }
			s->posted++;
			if ((s->posted & CCL_COUNT) < 5) e->say = (uint16_t) (n ? SAY_BOX_RESEALED : SAY_BOX_IN1 - 1 + (s->posted & CCL_COUNT));
			else if (s->posted & CCL_PRIED) { s->posted |= CCL_READER; e->say = SAY_BOX_READER; }
			else { s->posted |= CCL_POSTMAN; e->say = SAY_BOX_POSTMAN; }
			return 0;
		}
		if (s->letter & CCL_LETTER) { if (!e->arg) e->say = SAY_BOX_WRONG; return 0; }
		if (e->arg == 0) {
			if (!own[0] && own[1] != 2) { own[1] = 1; ASK((uint16_t) (SAY_BOX_TO1 + CC_BOX_NEXT(s, n))); }
			if (s->posted & CCL_POSTMAN) { own[1] = 2; ASK(SAY_BOX_TUBE); }
			own[1] = 0;
			e->say = SAY_BOX_EMPTY;
		} else if (own[1] == 1) {
			if (e->arg == 1) { own[0] = 1; own[1] = 0; s->letter |= (uint8_t) (CC_BOX_NEXT(s, n) + 1); e->say = SAY_BOX_TAKEN; }
			else { own[1] = s->posted & CCL_POSTMAN ? 2 : 0; e->say = SAY_BOX_LEFT; }
		} else if (own[1] == 2) {
			own[1] = 0;
			if (e->arg != 1) { e->say = SAY_BOX_STAYS; return 0; }
			n = CC_BOX_NEXT(s, n);
			s->from = s->place;
			s->place = (uint16_t) CC_BOX_AT(n);
			s->stands = 0;
			e->say = SAY_BOX_RIDE;
		}
		return 0;
	case HUSH:			/* where the silence ends, one way or the other */
		if (e->event == PE_ENTER) {
			if (!(s->letter & (CCL_KEPT | CCL_SHOUTED))) e->say = SAY_HUSH_SEE;
			return 0;
		}
		if (s->letter & CCL_SHOUTED) { if (!e->arg) e->say = SAY_HUSH_FULL; return 0; }
		if (!(s->letter & CCL_KEPT)) {
			if (e->arg == 0) ASK(SAY_HUSH_ASK);
			if (e->arg == 2) {
				s->letter |= CCL_SHOUTED;
				UP(s->coins, 250, 5);
				e->say = SAY_HUSH_SHOUT;
				return 0;
			}
			if (e->arg != 1) return 0;
			s->letter |= CCL_KEPT;
			e->say = SAY_HUSH_SAT;
		} else if (e->arg) return 0;
		else e->say = (uint16_t) (SAY_HUSH_REST1 + s->steps % 3);
		if (s->hp < s->hpmax) s->hp = s->hpmax;
		if (s->mp < s->mpmax) s->mp = s->mpmax;
		return 0;
	case RADEK:			/* to know nothing, or to know the neighbour */
		if (e->event == PE_ENTER) {
			if (!own[1]) { own[1] = 1; e->say = SAY_RADEK_SEE; }
			return 0;
		}
		if (s->radek & CCK_DEAF) {
			if (e->arg) return 0;
			own[1] ^= 2;
			e->say = own[1] & 2 ? SAY_RADEK_ART1 : SAY_RADEK_ART2;
		} else if (s->radek & CCK_COUNCIL) {
			if (e->arg) return 0;
			if (DUE(s->radek_at)) { PAY(s->radek_at); UP(s->coins, 250, 1); e->say = SAY_RADEK_PAYS; return 0; }
			e->say = (uint16_t) (SAY_RADEK_ROW1 + own[0]);
			own[0] = (uint8_t) ((own[0] + 1) % 3);
			return 0;
		} else {
			if (own[0] < 4) { if (!e->arg) e->say = (uint16_t) (SAY_RADEK_1 + own[0]++); return 0; }
			if (e->arg == 0) ASK(SAY_RADEK_ASK);
			if (e->arg == 2) {
				own[0] = 0;
				s->radek |= CCK_COUNCIL;
				PAY(s->radek_at);
				UP(s->coins, 250, 3);
				e->say = SAY_RADEK_RING;
				return 0;
			}
			if (e->arg != 1) return 0;
			if (s->pebbles < 2) { own[0] = 2; e->say = SAY_RADEK_POOR; return 0; }
			s->pebbles -= 2;
			s->radek |= CCK_DEAF;
			e->say = SAY_RADEK_DEAF;
		}
		s->hunt = 0;
		s->radek = (uint8_t) ((s->radek & ~CCK_STEPS) | CCK_ART);
		return 0;
	case RADIO:			/* a new transmission each time, then static */
		if ((s->bear & (CCM_HOME | CCM_RADIO)) == CCM_HOME) {
			s->bear |= CCM_RADIO;
			e->say = SAY_BEAR_RADIO;
			return 0;
		}
		if (own[0] >= SAY_RADIOS) return 0;
		e->say = (uint16_t) (SAY_RADIO + (own[0] + s->place) % SAY_RADIOS);
		own[0]++;
		return 0;
	}
	return 0;
}
