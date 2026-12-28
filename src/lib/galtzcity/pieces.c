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
	TRADER, ANGEL, SILENCE, REVIEW, KORY, MIRON, ZOFIA, GHOST, NOSTALGIA,
	MRANGEL, WORKSHOP, SHOEMAKER, BLACKSMITH, BAKERY, TAILOR_W,
	RANDOM_EVENT, LUCKY_FIND, UNLUCKY_EVENT,
	GHOST_HUNT, RIVER_CROSSING, WEATHER_CONTROL, SEWER_NAV, CREATURE_ARENA,
	WODNIK, RUSALKA, TOPIEC, STRZYGA, UPIOR, LICHO,
	BIALA_PANI, DUCH_ZAMKU, WIDMO_RZEKI, CIEN_MIASTA, ECHO_PRZESZLOSCI,
	KROL_POPIEL, LECZ_CZECH_RUS, JAGIELLON, KOSCIUSZKO, SOBIESKI,
	SMOK, BAZYLER, GORYL, FENIKS, JEDNORO, WISLA_CORKA, ZWON, PRZEWOZNIK,
	WODNE_CARLOWNICE, KROL_RYB, SEWER_DUCHY, KROL_SZCZUROW, PODZIEMNE_DUCHY,
	NIEBO_STRZ, WIATR_DUCHY, CHMURY, GROM, DESZCZ,
	NOCNA_MARA, TKACZ_SNOW, LOWCA_CIENI, POLNOCNY_GOSC, PIERWSZY_OSADNIK,
	PIRAT, WISLA_DUCH,
	PIGEON_WHISPERER, DANCING_PIGEON, CLOCK_KEEPER, TIME_BAKER,
	SHADOW_COLLECTOR, DANCING_SHADOW, MIRROR_TRADER, PIEROGI_WITCH,
	VODKA_PHILOSOPHER, BREAD_BAKER, TALKING_CAT, WISE_OWL,
	PHILOSOPHICAL_DOG, READING_FISH, POKER_FACE, ICE_CREAM_TT,
	TIME_TRAVELER, LIBRARY_GHOST, GHOST_WRITER, NOVELISTS_SHADOW,
	BARTER_QUEEN, AUCTIONEER, LOAN_SHARK, WALLET_THIEF,
	JUDGE, LAWYER, PRISON_GUARD, INVENTOR, ENGINEER,
	ROBOT, CHEMIST, TAILOR, HAIRDRESSER, SHOE_MAKER,
	PERFUMER, MAKEUP_ARTIST, TRAM_CONDUCTOR, TAXI_PHILOSOPHER,
	TRAIN_WHISTLER, BICYCLE_THIEF, BOAT_FERRYMAN, DOCTOR_WHO,
	NURSE_VAMPIRE, PHYSIOTHERAPIST, DENTIST, MASSAGE_WITCH,
	DETECTIVE, POLICEMAN, PRIEST, NUN, RABBI,
	IMAM, BUDDHIST_MONK, MATHEMATICIAN, INVISIBLE_MAN,
	SHADOW_SELLER, LAST_CHARACTER };
#endif

#ifndef PIECE_FN
#define PIECE_FN piece
#endif

#define UP(v, most, n)	((v) = (uint8_t) ((v) + (n) > (most) ? (most) : (v) + (n)))
#define DOWN(v, n)	((v) = (uint8_t) ((v) > (n) ? (v) - (n) : 0))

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
	/*---- clothes ----*/
	case CAP:			/* warm ears: a little life each turn */
		if (e->roll(s, 2) == 1) t->heal++;
		return 0;
	case BOOTS:			/* sure feet */
		t->hit++;
		return 0;
	/*---- tempers; own[0]: what it thinks of Loti, own[1]: meetings ----*/
	case SLEEPY:			/* wakes up one time in four */
		if (!(e->being & CCB_TEMPER)) return 0;
		UP(own[1], 255, 1);
		if (e->roll(s, 4) == 1) { e->what |= PW_FIGHT; e->say = SAY_CAT_WOKEN; }
		else { e->what |= PW_PASS; e->say = SAY_CAT_SLEEPS; }
		return 0;
	case PROUD:			/* once beaten, it respects Loti */
		if (!(e->being & CCB_TEMPER)) return 0;
		if (e->event == PE_AFTER) { if (e->arg == CCR_WON) own[0] = 1; return 0; }
		UP(own[1], 255, 1);
		if (own[0]) { e->what |= PW_PASS; e->say = SAY_CAT_NODS; }
		else { e->what |= PW_FIGHT; e->say = SAY_CAT_PROUD; }
		return 0;
	case PLAYFUL:			/* takes some magic, leaves some warmth */
		if (!(e->being & CCB_TEMPER)) return 0;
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
		if (s->favour == CCF_UNSEEN) return 0;
		DOWN(s->mp, 1);
		if (own[0] == 0) { own[0] = 1; e->say = SAY_CAMERA; }
		return 0;
	case GUST:			/* on the roofs */
		if (e->roll(s, 20) > 3) return 0;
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
			e->say = CC_PUT(s, CCI_CAMERA) ? SAY_BAT_CAMERA : SAY_PACK_FULL;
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
		s->known |= CCK_BARBARA;	/* own[1]: and thanked for news of him */
		if (e->event == PE_ENTER) {
			if (!(s->known & CCK_JOHN) && own[0] == 0) { own[0] = 1; e->say = SAY_BARBARA; }
		} else if (s->known & CCK_JOHN && own[1] == 0 && CC_PUT(s, CCI_WINE)) {
			own[1] = 1;
			e->say = SAY_BARBARA_KNOWS;
		} else {			/* until there is room she waits with it */
			if (s->known & CCK_JOHN && own[1] == 0) e->say = SAY_PACK_FULL;
			e->what |= PW_SCENE;
			e->arg = CCS_BAR;
		}
		return 0;
	case KNIGHT:			/* a chess knight, and he is mad */
		if (own[3] != 'N') {	/* a proud cat: only it counted in own[1] */
			if (own[1] && !(s->quest & CCQ_DIPLOMA)) own[0] = 0;
			own[1] = 0; own[3] = 'N';
		}
		if (e->event == PE_ENTER) {
			if (own[0] == 0) { own[0] = 1; e->say = SAY_KNIGHT; }
		} else if (s->quest & CCQ_DIPLOMA) e->say = SAY_KNIGHT_BOWS;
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
			else e->say = CC_PUT(s, CCI_REACTOR) ? SAY_TAKE_REACTOR : SAY_PACK_FULL;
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
		if (n) (void) CC_PUT(s, CCI_WINCH);	/* where the beer was */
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
	case BROKEN:			/* as far as it went */
		if (!s->tram) return 0;
		if (e->event == PE_THING) e->say = SAY_BROKEN_KICK;
		else if (own[3] != 'T') { own[3] = 'T'; e->say = SAY_BROKEN; }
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
			if (own[3] != 'H') { own[3] = 'H'; e->say = SAY_HIPSTER; }
			return 0;
		}
		while (CCH_HAS(s->hipster, 0) < 2 && CC_TAKE(s, CCI_CLIP)) s->hipster++;
		for (n = 1; n < 4; n++)
			if (!CCH_HAS(s->hipster, n) && CC_TAKE(s, CCI_CLIP + n))
				s->hipster |= (uint8_t) (2 << n);
		if (s->hipster == 0) { e->say = SAY_HIP_LIST; return 0; }
		for (n = 0; n < 4; n++)
			if (CCH_HAS(s->hipster, n) < (n ? 1 : 2)) {
				e->say = (uint16_t) (SAY_HIP_CLIPS + n);
				return 0;
			}
		s->hipster |= CCH_GONE;
		s->hp = s->hpmax;
		s->mp = s->mpmax;
		e->say = SAY_HIP_GONE;
		return 0;
	case PART:			/* another one if Loti left the first somewhere */
		n = LEVEL - 1;
		if (s->pack[CCI_CLIP + n] + CCH_HAS(s->hipster, n) >= (n ? 1 : 2)) {
			if (e->event == PE_THING) e->say = SAY_PART_NONE;
		} else if (e->event == PE_ENTER) {
			if (own[3] != 'P') { own[3] = 'P'; e->say = (uint16_t) (SAY_PART_CLIPS + n); }
		} else e->say = CC_PUT(s, CCI_CLIP + n) ? (uint16_t) (SAY_TAKE_CLIP + n) : SAY_PACK_FULL;
		return 0;
	case FRANCIS:			/* flowers for a comb */
		if (e->event == PE_ENTER) {
			if (own[3] != 'F') { own[3] = 'F'; e->say = SAY_FRANCIS; }
		} else if (s->comb) e->say = SAY_FRANCIS_AFTER;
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
		} else e->say = CC_PUT(s, CCI_SPADE) ? SAY_TAKE_SPADE : SAY_PACK_FULL;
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
		if (!s->joy && ++own[1] >= 2) {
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
		if (!(s->list & CCL_HAS)) { s->list |= CCL_HAS; e->say = SAY_ANGEL; }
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
	case RADIO:			/* a new transmission each time, then static */
		if (own[0] >= SAY_RADIOS) return 0;
		e->say = (uint16_t) (SAY_RADIO + (own[0] + s->place) % SAY_RADIOS);
		own[0]++;
		return 0;
	case NOSTALGIA:			/* Loti misses home: hostile beings avoid him.
					 * On meet, let them pass unless he bothers them. */
		if (e->event == PE_MEET && !(e->being & (CCB_FRIEND | CCB_BLIND))) {
			e->what |= PW_PASS;
			e->say = SAY_NOSTALGIA_AURA;
		}
		return 0;
	case MRANGEL:			/* Mr. Angel asks "what happened?" Loti answers:
					 * "I miss my home in Navarra." → Nostalgia skill
					 * "I overslept, this is really not the time." → nothing */
		if (e->event == PE_ENTER) {
			if (own[3] != 'A') { own[3] = 'A'; e->say = SAY_MRANGEL_ASK; }
			return 0;
		}
		if (e->event == PE_MEET || e->event == PE_THING) {
			if (e->arg == 1) {		/* "I miss my home in Navarra." */
				e->arg = 0;			/* gift the next skill */
				e->what |= PW_GIFT;
				e->say = SAY_MRANGEL_NAVARRA;
			} else if (e->arg == 2) {	/* "I overslept..." */
				e->say = SAY_MRANGEL_OVERSLEPT;
			}
			return 0;
		}
		return 0;
	case WORKSHOP:			/* a craft or repair shop: work for coins */
		if (e->event == PE_ENTER) {
			if (own[3] != 'W') {
				own[3] = 'W';
				e->what |= PW_ASK;
				e->say = SAY_WORKSHOP_ASK;
			}
			return 0;
		}
		if (e->arg == 1) {		/* yes, work */
			n = e->roll(s, 3) + 1;		/* 1-4 coins */
			s->coins += (uint8_t) n;
			s->mp = (uint8_t) (s->mp > 2 ? s->mp - 2 : 0);
			e->say = SAY_WORKSHOP_EARN;
		} else
			e->say = SAY_WORKSHOP_NO;
		return 0;
	case SHOEMAKER:			/* shoe repair: steady 2 coins */
		if (e->event == PE_ENTER) {
			if (own[3] != 'S') {
				own[3] = 'S';
				e->what |= PW_ASK;
				e->say = SAY_SHOEMAKER_ASK;
			}
			return 0;
		}
		if (e->arg == 1) {
			s->coins += 2;
			s->mp = (uint8_t) (s->mp > 1 ? s->mp - 1 : 0);
			e->say = SAY_SHOEMAKER_WORK;
		} else
			e->say = SAY_SHOEMAKER_NO;
		return 0;
	case BLACKSMITH:			/* forge: 3 coins, costs magic */
		if (e->event == PE_ENTER) {
			if (own[3] != 'B') {
				own[3] = 'B';
				e->what |= PW_ASK;
				e->say = SAY_BLACKSMITH_ASK;
			}
			return 0;
		}
		if (e->arg == 1 && s->mp >= 3) {
			s->coins += 3;
			s->mp -= 3;
			e->say = SAY_BLACKSMITH_WORK;
		} else if (e->arg == 1)
			e->say = SAY_TOO_TIRED;
		else
			e->say = SAY_BLACKSMITH_NO;
		return 0;
	case BAKERY:			/* bakery: 1 coin and a bread */
		if (e->event == PE_ENTER) {
			if (own[3] != 'K') {
				own[3] = 'K';
				e->what |= PW_ASK;
				e->say = SAY_BAKERY_ASK;
			}
			return 0;
		}
		if (e->arg == 1) {
			s->coins++;
			CC_PUT(s, CCI_BREAD);
			e->say = SAY_BAKERY_WORK;
		} else
			e->say = SAY_BAKERY_NO;
		return 0;
	case TAILOR_W:			/* tailor: alter clothes, 2 coins */
		if (e->event == PE_ENTER) {
			if (own[3] != 'T') {
				own[3] = 'T';
				e->what |= PW_ASK;
				e->say = SAY_TAILOR_ASK;
			}
			return 0;
		}
		if (e->arg == 1) {
			s->coins += 2;
			e->say = SAY_TAILOR_WORK;
		} else
			e->say = SAY_TAILOR_NO;
		return 0;
	case RANDOM_EVENT:		/* random event when entering a place:
					 * something surprising happens */
		if (e->event != PE_ENTER) return 0;
		n = e->roll(s, 100);
		if (n <= 5) {		/* 5% chance: lucky find */
			e->say = SAY_LUCKY_FIND;
			s->coins += (uint8_t) (1 + e->roll(s, 3));
		} else if (n <= 10) {	/* 5% chance: unlucky event */
			e->say = SAY_UNLUCKY_EVENT;
			s->hp = (uint8_t) (s->hp > 1 ? s->hp - 1 : 1);
		} else if (n <= 15) {	/* 5% chance: find a pebble */
			e->say = SAY_FOUND_PEBBLE;
			s->pebbles++;
		} else if (n <= 20) {	/* 5% chance: restore magic */
			e->say = SAY_FOUND_MAGIC;
			s->mp = s->mpmax;
		}
		/* else: nothing happens (80% chance) */
		return 0;
	case LUCKY_FIND:		/* a guaranteed lucky find piece */
		if (e->event == PE_ENTER) {
			e->say = SAY_LUCKY_FIND;
			s->coins += (uint8_t) (1 + e->roll(s, 3));
		}
		return 0;
	case UNLUCKY_EVENT:		/* a guaranteed unlucky event piece */
		if (e->event == PE_ENTER) {
			e->say = SAY_UNLUCKY_EVENT;
			s->hp = (uint8_t) (s->hp > 1 ? s->hp - 1 : 1);
		}
		return 0;
	case GHOST_HUNT:		/* collect ghosts by solving riddles */
		if (e->event != PE_ENTER) return 0;
		if (s->list & 0x01) { e->say = SAY_GHOST_HUNT_DONE; return 0; }
		n = e->roll(s, 3);
		if (n == 1) { s->list |= 0x01; e->say = SAY_GHOST_FOUND; }
		else if (n == 2) { s->list |= 0x02; e->say = SAY_GHOST_FOUND; }
		else { s->list |= 0x04; e->say = SAY_GHOST_FOUND; }
		if ((s->list & 0x07) == 0x07) { s->list |= 0x08; e->say = SAY_GHOST_HUNT_DONE; }
		return 0;
	case RIVER_CROSSING:	/* time the crossing between rusalka's songs */
		if (e->event != PE_ENTER) return 0;
		n = e->roll(s, 2);
		if (n == 1) { e->say = SAY_RIVER_SAFE; s->mp = s->mpmax; }
		else { e->say = SAY_RIVER_DANGER; s->hp = (uint8_t) (s->hp > 1 ? s->hp - 2 : 1); }
		return 0;
	case WEATHER_CONTROL:	/* match weather patterns */
		if (e->event != PE_ENTER) return 0;
		n = e->roll(s, 4);
		if (n == 1) { e->say = SAY_WEATHER_SUN; s->mp = s->mpmax; }
		else if (n == 2) { e->say = SAY_WEATHER_RAIN; s->hp = s->hpmax; }
		else if (n == 3) { e->say = SAY_WEATHER_STORM; s->coins += 2; }
		else { e->say = SAY_WEATHER_FOG; s->favour = CCF_UNSEEN; s->favour_left = 10; }
		return 0;
	case SEWER_NAV:		/* navigate the sewer maze */
		if (e->event != PE_ENTER) return 0;
		n = e->roll(s, 3);
		if (n == 1) { e->say = SAY_SEWER_FOUND; s->coins += 3; }
		else if (n == 2) { e->say = SAY_SEWER_RATS; s->hp = (uint8_t) (s->hp > 2 ? s->hp - 2 : 1); }
		else { e->say = SAY_SEWER_GUIDE; s->list |= 0x10; }
		return 0;
	case CREATURE_ARENA:	/* creature battle minigame */
		if (e->event != PE_ENTER) return 0;
		n = e->roll(s, 2) + 1;	/* 2-3 enemy units */
		if (e->roll(s, 100) <= 50 + 10 * n) {
			e->say = SAY_ARENA_WIN;
			s->coins += (uint8_t) (2 * n);
			s->wins++;
		} else {
			e->say = SAY_ARENA_LOSE;
			s->hp = (uint8_t) (s->hp > 3 ? s->hp - 3 : 1);
		}
		return 0;
	case WODNIK:			/* water sprite controls river mood */
		if (e->event == PE_ENTER) {
			if (own[3] != 'W') { own[3] = 'W'; e->say = SAY_WODNIK; }
			return 0;
		}
		e->say = SAY_WODNIK_MOOD;
		return 0;
	case RUSALKA:			/* water nymph sings */
		if (e->event == PE_ENTER) {
			if (own[3] != 'R') { own[3] = 'R'; e->say = SAY_RUSALKA; }
			return 0;
		}
		e->say = SAY_RUSALKA_SONG;
		return 0;
	case TOPIEC:			/* drowned man warns of currents */
		if (e->event == PE_ENTER) {
			if (own[3] != 'T') { own[3] = 'T'; e->say = SAY_TOPIEC; }
			return 0;
		}
		e->say = SAY_TOPIEC_WARNING;
		return 0;
	case STRZYGA:			/* vampire-like creature */
		if (e->event == PE_ENTER) {
			if (own[3] != 'S') { own[3] = 'S'; e->say = SAY_STRZYGA; }
			return 0;
		}
		if (e->roll(s, 2) == 1) { e->say = SAY_STRZYGA_DAY; }
		else { e->say = SAY_STRZYGA_NIGHT; s->hp = (uint8_t) (s->hp > 2 ? s->hp - 2 : 1); }
		return 0;
	case UPIOR:			/* revenant haunts cemeteries */
		if (e->event == PE_ENTER) {
			if (own[3] != 'U') { own[3] = 'U'; e->say = SAY_UPIOR; }
			return 0;
		}
		e->say = SAY_UPIOR_WARNING;
		return 0;
	case LICHO:			/* mischievous spirit steals things */
		if (e->event == PE_ENTER) {
			if (own[3] != 'L') { own[3] = 'L'; e->say = SAY_LICHO; }
			return 0;
		}
		if (s->coins > 0 && e->roll(s, 3) == 1) {
			s->coins--;
			e->say = SAY_LICHO_STEAL;
		} else
			e->say = SAY_LICHO_JOKE;
		return 0;
	case BIALA_PANI:		/* White Lady searches for love */
		if (e->event == PE_ENTER) {
			if (own[3] != 'B') { own[3] = 'B'; e->say = SAY_BIALA_PANI; }
			return 0;
		}
		if (s->list & 0x20) { e->say = SAY_BIALA_PANI_FOUND; s->list &= (uint8_t) ~0x20; }
		else e->say = SAY_BIALA_PANI_WAIT;
		return 0;
	case DUCH_ZAMKU:		/* Castle Ghost counts floorboards */
		if (e->event == PE_ENTER) {
			if (own[3] != 'D') { own[3] = 'D'; e->say = SAY_DUCH_ZAMKU; }
			return 0;
		}
		e->say = SAY_DUCH_ZAMKU_COUNT;
		return 0;
	case WIDMO_RZEKI:		/* River Phantom guides in fog */
		if (e->event == PE_ENTER) {
			if (own[3] != 'W') { own[3] = 'W'; e->say = SAY_WIDMO_RZEKI; }
			return 0;
		}
		e->say = SAY_WIDMO_RZEKI_GUIDE;
		return 0;
	case CIEN_MIASTA:		/* City Shadow whispers secrets */
		if (e->event == PE_ENTER) {
			if (own[3] != 'C') { own[3] = 'C'; e->say = SAY_CIEN_MIASTA; }
			return 0;
		}
		e->say = SAY_CIEN_MIASTA_SECRET;
		return 0;
	case ECHO_PRZESZLOSCI:	/* Echo repeats history */
		if (e->event == PE_ENTER) {
			if (own[3] != 'E') { own[3] = 'E'; e->say = SAY_ECHO_PRZESZLOSCI; }
			return 0;
		}
		e->say = SAY_ECHO_HISTORY;
		return 0;
	case KROL_POPIEL:		/* King eaten by mice */
		if (e->event == PE_ENTER) {
			if (own[3] != 'P') { own[3] = 'P'; e->say = SAY_KROL_POPIEL; }
			return 0;
		}
		e->say = SAY_KROL_POPIEL_WARNING;
		return 0;
	case LECZ_CZECH_RUS:	/* Three founders watch districts */
		if (e->event == PE_ENTER) {
			if (own[3] != 'L') { own[3] = 'L'; e->say = SAY_LECZ_CZECH_RUS; }
			return 0;
		}
		e->say = SAY_LECZ_BLESSING;
		return 0;
	case JAGIELLON:		/* King who defeated Teutonic Order */
		if (e->event == PE_ENTER) {
			if (own[3] != 'J') { own[3] = 'J'; e->say = SAY_JAGIELLON; }
			return 0;
		}
		e->say = SAY_JAGIELLON_WISDOM;
		return 0;
	case KOSCIUSZKO:		/* National hero inspires freedom */
		if (e->event == PE_ENTER) {
			if (own[3] != 'K') { own[3] = 'K'; e->say = SAY_KOSCIUSZKO; }
			return 0;
		}
		e->say = SAY_KOSCIUSZKO_INSPIRE;
		return 0;
	case SOBIESKI:		/* King who saved Europe */
		if (e->event == PE_ENTER) {
			if (own[3] != 'S') { own[3] = 'S'; e->say = SAY_SOBIESKI; }
			return 0;
		}
		e->say = SAY_SOBIESKI_WISDOM;
		return 0;
	case SMOK:			/* Dragon guards treasures */
		if (e->event == PE_ENTER) {
			if (own[3] != 'M') { own[3] = 'M'; e->say = SAY_SMOK; }
			return 0;
		}
		if (e->roll(s, 3) == 1) { e->say = SAY_SMOK_FIRE; s->hp = (uint8_t) (s->hp > 3 ? s->hp - 3 : 1); }
		else e->say = SAY_SMOK_GUARD;
		return 0;
	case BAZYLER:			/* Basilisk turns to stone */
		if (e->event == PE_ENTER) {
			if (own[3] != 'Z') { own[3] = 'Z'; e->say = SAY_BAZYLER; }
			return 0;
		}
		if (e->roll(s, 4) == 1) { e->say = SAY_BAZYLER_GAZE; s->mp = (uint8_t) (s->mp > 2 ? s->mp - 2 : 0); }
		else e->say = SAY_BAZYLER_HIDE;
		return 0;
	case GORYL:			/* Griffin guards the sky */
		if (e->event == PE_ENTER) {
			if (own[3] != 'G') { own[3] = 'G'; e->say = SAY_GORYL; }
			return 0;
		}
		e->say = SAY_GORYL_GUARD;
		return 0;
	case FENIKS:			/* Phoenix rises from ashes */
		if (e->event == PE_ENTER) {
			if (own[3] != 'F') { own[3] = 'F'; e->say = SAY_FENIKS; }
			return 0;
		}
		e->say = SAY_FENIKS_REBIRTH;
		s->hp = s->hpmax;
		return 0;
	case JEDNORO:			/* Unicorn grants wishes */
		if (e->event == PE_ENTER) {
			if (own[3] != 'J') { own[3] = 'J'; e->say = SAY_JEDNORO; }
			return 0;
		}
		e->say = SAY_JEDNORO_WISH;
		return 0;
	case WISLA_CORKA:		/* Personification of Vistula */
		if (e->event == PE_ENTER) {
			if (own[3] != 'W') { own[3] = 'W'; e->say = SAY_WISLA_CORKA; }
			return 0;
		}
		e->say = SAY_WISLA_CORKA_COMB;
		return 0;
	case ZWON:			/* Drowned bell rings underwater */
		if (e->event == PE_ENTER) {
			if (own[3] != 'Z') { own[3] = 'Z'; e->say = SAY_ZWON; }
			return 0;
		}
		e->say = SAY_ZWON_RING;
		return 0;
	case PRZEWOZNIK:		/* Ghost ferryman of the dead */
		if (e->event == PE_ENTER) {
			if (own[3] != 'P') { own[3] = 'P'; e->say = SAY_PRZEWOZNIK; }
			return 0;
		}
		e->say = SAY_PRZEWOZNIK_FERRY;
		return 0;
	case WODNE_CARLOWNICE:	/* Three water witches */
		if (e->event == PE_ENTER) {
			if (own[3] != 'C') { own[3] = 'C'; e->say = SAY_WODNE_CARLOWNICE; }
			return 0;
		}
		e->say = SAY_WODNE_WISH;
		return 0;
	case KROL_RYB:			/* King of Vistula fish */
		if (e->event == PE_ENTER) {
			if (own[3] != 'K') { own[3] = 'K'; e->say = SAY_KROL_RYB; }
			return 0;
		}
		e->say = SAY_KROL_RYB_CATCH;
		return 0;
	case SEWER_DUCHY:		/* Collective sewer spirits */
		if (e->event == PE_ENTER) {
			if (own[3] != 'S') { own[3] = 'S'; e->say = SAY_SEWER_DUCHY; }
			return 0;
		}
		e->say = SAY_SEWER_GUIDE;
		return 0;
	case KROL_SZCZUROW:	/* King of city rats */
		if (e->event == PE_ENTER) {
			if (own[3] != 'R') { own[3] = 'R'; e->say = SAY_KROL_SZCZUROW; }
			return 0;
		}
		if (CC_TAKE(s, CCI_BREAD)) e->say = SAY_KROL_SZCZUROW_TRIBUTE;
		else e->say = SAY_KROL_SZCZUROW_DEMAND;
		return 0;
	case PODZIEMNE_DUCHY:	/* Ghosts of tunnel dead */
		if (e->event == PE_ENTER) {
			if (own[3] != 'P') { own[3] = 'P'; e->say = SAY_PODZIEMNE_DUCHY; }
			return 0;
		}
		e->say = SAY_PODZIEMNE_WARNING;
		return 0;
	case NIEBO_STRZ:		/* Sky Guardian sends omens */
		if (e->event == PE_ENTER) {
			if (own[3] != 'N') { own[3] = 'N'; e->say = SAY_NIEBO_STRZ; }
			return 0;
		}
		e->say = SAY_NIEBO_OMEN;
		return 0;
	case WIATR_DUCHY:		/* Wind spirits carry messages */
		if (e->event == PE_ENTER) {
			if (own[3] != 'W') { own[3] = 'W'; e->say = SAY_WIATR_DUCHY; }
			return 0;
		}
		e->say = SAY_WIATR_MESSAGE;
		return 0;
	case CHMURY:			/* Cloud sheep rain wishes */
		if (e->event == PE_ENTER) {
			if (own[3] != 'C') { own[3] = 'C'; e->say = SAY_CHMURY; }
			return 0;
		}
		e->say = SAY_CHMURY_WISH;
		return 0;
	case GROM:			/* Thunder God demands offerings */
		if (e->event == PE_ENTER) {
			if (own[3] != 'G') { own[3] = 'G'; e->say = SAY_GROM; }
			return 0;
		}
		if (s->coins >= 2) { s->coins -= 2; e->say = SAY_GROM_ACCEPT; }
		else e->say = SAY_GROM_DEMAND;
		return 0;
	case DESZCZ:			/* Rain Maker weeps as rain */
		if (e->event == PE_ENTER) {
			if (own[3] != 'D') { own[3] = 'D'; e->say = SAY_DESZCZ; }
			return 0;
		}
		e->say = SAY_DESZCZ_TEARS;
		return 0;
	case NOCNA_MARA:		/* Night Mare causes nightmares */
		if (e->event == PE_ENTER) {
			if (own[3] != 'N') { own[3] = 'N'; e->say = SAY_NOCNA_MARA; }
			return 0;
		}
		e->say = SAY_NOCNA_MARA_NIGHTMARE;
		s->mp = (uint8_t) (s->mp > 3 ? s->mp - 3 : 0);
		return 0;
	case TKACZ_SNOW:		/* Dream Weaver weaves dreams */
		if (e->event == PE_ENTER) {
			if (own[3] != 'T') { own[3] = 'T'; e->say = SAY_TKACZ_SNOW; }
			return 0;
		}
		e->say = SAY_TKACZ_DREAM;
		return 0;
	case LOWCA_CIENI:		/* Shadow Hunter steals shadows */
		if (e->event == PE_ENTER) {
			if (own[3] != 'L') { own[3] = 'L'; e->say = SAY_LOWCA_CIENI; }
			return 0;
		}
		if (e->roll(s, 2) == 1) { e->say = SAY_LOWCA_STEAL; s->favour = 0; }
		else e->say = SAY_LOWCA_HUNT;
		return 0;
	case POLNOCNY_GOSC:	/* Midnight Visitor grants wishes */
		if (e->event == PE_ENTER) {
			if (own[3] != 'P') { own[3] = 'P'; e->say = SAY_POLNOCNY_GOSC; }
			return 0;
		}
		e->say = SAY_POLNOC_WISH;
		return 0;
	case PIERWSZY_OSADNIK:	/* Fisherman who found mermaid */
		if (e->event == PE_ENTER) {
			if (own[3] != 'O') { own[3] = 'O'; e->say = SAY_PIERWSZY_OSADNIK; }
			return 0;
		}
		e->say = SAY_PIERWSZY_LEGEND;
		return 0;
	case PIRAT:			/* Pirate ghost searches treasure */
		if (e->event == PE_ENTER) {
			if (own[3] != 'P') { own[3] = 'P'; e->say = SAY_PIRAT; }
			return 0;
		}
		if (s->list & 0x20) { e->say = SAY_PIRAT_FOUND; s->list &= (uint8_t) ~0x20; s->coins += 5; }
		else e->say = SAY_PIRAT_SEARCH;
		return 0;
	case WISLA_DUCH:		/* Water sprite grants wishes */
		if (e->event == PE_ENTER) {
			if (own[3] != 'W') { own[3] = 'W'; e->say = SAY_WISLA_DUCH; }
			return 0;
		}
		if (s->coins > 0) { s->coins--; e->say = SAY_WISLA_WISH; }
		else e->say = SAY_WISLA_COIN;
		return 0;
	case PIGEON_WHISPERER:
		if (e->event == PE_ENTER) { if (own[3] != 'P') { own[3] = 'P'; e->say = SAY_PIGEON_WHISPERER; } return 0; }
		e->say = SAY_PIGEON_GIFT; e->what |= PW_GIFT; return 0;
	case DANCING_PIGEON:
		if (e->event == PE_ENTER) { if (own[3] != 'D') { own[3] = 'D'; e->say = SAY_DANCING_PIGEON; } return 0; }
		e->say = SAY_PIGEON_DANCE; return 0;
	case CLOCK_KEEPER:
		if (e->event == PE_ENTER) { if (own[3] != 'C') { own[3] = 'C'; e->say = SAY_CLOCK_KEEPER; } return 0; }
		e->say = SAY_CLOCK_TIME; return 0;
	case TIME_BAKER:
		if (e->event == PE_ENTER) { if (own[3] != 'T') { own[3] = 'T'; e->what |= PW_ASK; e->say = SAY_TIME_BAKER_ASK; } return 0; }
		if (e->arg == 1) { e->say = SAY_TIME_BAKER_GIVE; e->what |= PW_GIFT; }
		else e->say = SAY_TIME_BAKER_NO;
		return 0;
	case SHADOW_COLLECTOR:
		if (e->event == PE_ENTER) { if (own[3] != 'S') { own[3] = 'S'; e->say = SAY_SHADOW_COLLECTOR; } return 0; }
		e->say = SAY_SHADOW_JAR; return 0;
	case DANCING_SHADOW:
		if (e->event == PE_ENTER) { if (own[3] != 'D') { own[3] = 'D'; e->say = SAY_DANCING_SHADOW; } return 0; }
		e->say = SAY_SHADOW_DANCE; return 0;
	case MIRROR_TRADER:
		if (e->event == PE_ENTER) { if (own[3] != 'M') { own[3] = 'M'; e->what |= PW_ASK; e->say = SAY_MIRROR_TRADER_ASK; } return 0; }
		if (e->arg == 1) { e->say = SAY_MIRROR_GIVE; e->what |= PW_GIFT; }
		else e->say = SAY_MIRROR_NO;
		return 0;
	case PIEROGI_WITCH:
		if (e->event == PE_ENTER) { if (own[3] != 'P') { own[3] = 'P'; e->say = SAY_PIEROGI_WITCH; } return 0; }
		e->say = SAY_PIEROGI_GIVE; return 0;
	case VODKA_PHILOSOPHER:
		if (e->event == PE_ENTER) { if (own[3] != 'V') { own[3] = 'V'; e->say = SAY_VODKA_PHILOSOPHER; } return 0; }
		e->say = SAY_VODKA_METAPHOR; return 0;
	case BREAD_BAKER:
		if (e->event == PE_ENTER) { if (own[3] != 'B') { own[3] = 'B'; e->say = SAY_BREAD_BAKER; } return 0; }
		e->say = SAY_BREAD_MESSAGE; return 0;
	case TALKING_CAT:
		if (e->event == PE_ENTER) { if (own[3] != 'C') { own[3] = 'C'; e->say = SAY_TALKING_CAT; } return 0; }
		e->say = SAY_CAT_LANGUAGE; e->what |= PW_GIFT; return 0;
	case WISE_OWL:
		if (e->event == PE_ENTER) { if (own[3] != 'W') { own[3] = 'W'; e->say = SAY_WISE_OWL; } return 0; }
		e->say = SAY_OWL_CAREER; return 0;
	case PHILOSOPHICAL_DOG:
		if (e->event == PE_ENTER) { if (own[3] != 'P') { own[3] = 'P'; e->say = SAY_PHILOSOPHICAL_DOG; } return 0; }
		e->say = SAY_DOG_PHILOSOPHY; return 0;
	case READING_FISH:
		if (e->event == PE_ENTER) { if (own[3] != 'R') { own[3] = 'R'; e->say = SAY_READING_FISH; } return 0; }
		e->say = SAY_FISH_BOOKS; return 0;
	case POKER_FACE:
		if (e->event == PE_ENTER) { if (own[3] != 'P') { own[3] = 'P'; e->say = SAY_POKER_FACE; } return 0; }
		e->say = SAY_POKER_UNREADABLE; return 0;
	case ICE_CREAM_TT:
		if (e->event == PE_ENTER) { if (own[3] != 'I') { own[3] = 'I'; e->say = SAY_ICE_CREAM_TT; } return 0; }
		e->say = SAY_ICE_CREAM_DECADE; return 0;
	case TIME_TRAVELER:
		if (e->event == PE_ENTER) { if (own[3] != 'T') { own[3] = 'T'; e->say = SAY_TIME_TRAVELER; } return 0; }
		e->say = SAY_TIME_PARADOX; e->what |= PW_GIFT; return 0;
	case LIBRARY_GHOST:
		if (e->event == PE_ENTER) { if (own[3] != 'L') { own[3] = 'L'; e->say = SAY_LIBRARY_GHOST; } return 0; }
		e->say = SAY_LIBRARY_SHUSH; return 0;
	case GHOST_WRITER:
		if (e->event == PE_ENTER) { if (own[3] != 'G') { own[3] = 'G'; e->say = SAY_GHOST_WRITER; } return 0; }
		e->say = SAY_GHOST_MEMOIR; return 0;
	case NOVELISTS_SHADOW:
		if (e->event == PE_ENTER) { if (own[3] != 'N') { own[3] = 'N'; e->say = SAY_NOVELISTS_SHADOW; } return 0; }
		e->say = SAY_NOVELIST_TWIST; return 0;
	case BARTER_QUEEN:
		if (e->event == PE_ENTER) { if (own[3] != 'B') { own[3] = 'B'; e->say = SAY_BARTER_QUEEN; } return 0; }
		e->say = SAY_BARTER_TIME; e->what |= PW_GIFT; return 0;
	case AUCTIONEER:
		if (e->event == PE_ENTER) { if (own[3] != 'A') { own[3] = 'A'; e->say = SAY_AUCTIONEER; } return 0; }
		e->say = SAY_AUCTION_FUTURE; return 0;
	case LOAN_SHARK:
		if (e->event == PE_ENTER) { if (own[3] != 'L') { own[3] = 'L'; e->say = SAY_LOAN_SHARK; } return 0; }
		e->say = SAY_LOAN_SECRETS; return 0;
	case WALLET_THIEF:
		if (e->event == PE_ENTER) { if (own[3] != 'W') { own[3] = 'W'; e->say = SAY_WALLET_THIEF; } return 0; }
		e->say = SAY_WALLET_APOLOGY; return 0;
	case JUDGE:
		if (e->event == PE_ENTER) { if (own[3] != 'J') { own[3] = 'J'; e->say = SAY_JUDGE; } return 0; }
		e->say = SAY_JUDGE_SENTENCE; e->what |= PW_GIFT; return 0;
	case LAWYER:
		if (e->event == PE_ENTER) { if (own[3] != 'L') { own[3] = 'L'; e->say = SAY_LAWYER; } return 0; }
		e->say = SAY_LAWYER_DREAM; return 0;
	case PRISON_GUARD:
		if (e->event == PE_ENTER) { if (own[3] != 'P') { own[3] = 'P'; e->say = SAY_PRISON_GUARD; } return 0; }
		e->say = SAY_PRISON_FEARS; return 0;
	case INVENTOR:
		if (e->event == PE_ENTER) { if (own[3] != 'I') { own[3] = 'I'; e->say = SAY_INVENTOR; } return 0; }
		e->say = SAY_INVENTOR_GADGET; return 0;
	case ENGINEER:
		if (e->event == PE_ENTER) { if (own[3] != 'E') { own[3] = 'E'; e->say = SAY_ENGINEER; } return 0; }
		e->say = SAY_ENGINEER_BRIDGE; return 0;
	case ROBOT:
		if (e->event == PE_ENTER) { if (own[3] != 'R') { own[3] = 'R'; e->say = SAY_ROBOT; } return 0; }
		e->say = SAY_ROBOT_DREAM; return 0;
	case CHEMIST:
		if (e->event == PE_ENTER) { if (own[3] != 'C') { own[3] = 'C'; e->say = SAY_CHEMIST; } return 0; }
		e->say = SAY_CHEMIST_POTION; return 0;
	case TAILOR:
		if (e->event == PE_ENTER) { if (own[3] != 'T') { own[3] = 'T'; e->say = SAY_TAILOR; } return 0; }
		e->say = SAY_TAILOR_SOUL; return 0;
	case HAIRDRESSER:
		if (e->event == PE_ENTER) { if (own[3] != 'H') { own[3] = 'H'; e->say = SAY_HAIRDRESSER; } return 0; }
		e->say = SAY_HAIR_HABIT; return 0;
	case SHOE_MAKER:
		if (e->event == PE_ENTER) { if (own[3] != 'S') { own[3] = 'S'; e->say = SAY_SHOE_MAKER; } return 0; }
		e->say = SAY_SHOE_HEART; return 0;
	case PERFUMER:
		if (e->event == PE_ENTER) { if (own[3] != 'P') { own[3] = 'P'; e->say = SAY_PERFUMER; } return 0; }
		e->say = SAY_PERFUME_MEMORY; return 0;
	case MAKEUP_ARTIST:
		if (e->event == PE_ENTER) { if (own[3] != 'M') { own[3] = 'M'; e->say = SAY_MAKEUP_ARTIST; } return 0; }
		e->say = SAY_MAKEUP_TRUE; return 0;
	case TRAM_CONDUCTOR:
		if (e->event == PE_ENTER) { if (own[3] != 'T') { own[3] = 'T'; e->say = SAY_TRAM_CONDUCTOR; } return 0; }
		e->say = SAY_TRAM_PUNCH; return 0;
	case TAXI_PHILOSOPHER:
		if (e->event == PE_ENTER) { if (own[3] != 'T') { own[3] = 'T'; e->say = SAY_TAXI_PHILOSOPHER; } return 0; }
		e->say = SAY_TAXI_ADVICE; return 0;
	case TRAIN_WHISTLER:
		if (e->event == PE_ENTER) { if (own[3] != 'T') { own[3] = 'T'; e->say = SAY_TRAIN_WHISTLER; } return 0; }
		e->say = SAY_TRAIN_FUTURE; return 0;
	case BICYCLE_THIEF:
		if (e->event == PE_ENTER) { if (own[3] != 'B') { own[3] = 'B'; e->say = SAY_BICYCLE_THIEF; } return 0; }
		e->say = SAY_BICYCLE_FIX; return 0;
	case BOAT_FERRYMAN:
		if (e->event == PE_ENTER) { if (own[3] != 'B') { own[3] = 'B'; e->say = SAY_BOAT_FERRYMAN; } return 0; }
		e->say = SAY_BOAT_SECRET; return 0;
	case DOCTOR_WHO:
		if (e->event == PE_ENTER) { if (own[3] != 'D') { own[3] = 'D'; e->say = SAY_DOCTOR_WHO; } return 0; }
		e->say = SAY_DOCTOR_EMOTION; return 0;
	case NURSE_VAMPIRE:
		if (e->event == PE_ENTER) { if (own[3] != 'N') { own[3] = 'N'; e->say = SAY_NURSE_VAMPIRE; } return 0; }
		e->say = SAY_NURSE_BAGGAGE; return 0;
	case PHYSIOTHERAPIST:
		if (e->event == PE_ENTER) { if (own[3] != 'P') { own[3] = 'P'; e->say = SAY_PHYSIOTHERAPIST; } return 0; }
		e->say = SAY_PHYSIO_DESTINY; return 0;
	case DENTIST:
		if (e->event == PE_ENTER) { if (own[3] != 'D') { own[3] = 'D'; e->say = SAY_DENTIST; } return 0; }
		e->say = SAY_DENTIST_MEMORY; return 0;
	case MASSAGE_WITCH:
		if (e->event == PE_ENTER) { if (own[3] != 'M') { own[3] = 'M'; e->say = SAY_MASSAGE_WITCH; } return 0; }
		e->say = SAY_MASSAGE_CURSE; return 0;
	case DETECTIVE:
		if (e->event == PE_ENTER) { if (own[3] != 'D') { own[3] = 'D'; e->say = SAY_DETECTIVE; } return 0; }
		e->say = SAY_DETECTIVE_HYPNOTIC; e->what |= PW_GIFT; return 0;
	case POLICEMAN:
		if (e->event == PE_ENTER) { if (own[3] != 'P') { own[3] = 'P'; e->say = SAY_POLICEMAN; } return 0; }
		e->say = SAY_POLICE_LATE; return 0;
	case PRIEST:
		if (e->event == PE_ENTER) { if (own[3] != 'P') { own[3] = 'P'; e->say = SAY_PRIEST; } return 0; }
		e->say = SAY_PRIEST_OBJECTS; return 0;
	case NUN:
		if (e->event == PE_ENTER) { if (own[3] != 'N') { own[3] = 'N'; e->say = SAY_NUN; } return 0; }
		e->say = SAY_NUN_FLOWERS; return 0;
	case RABBI:
		if (e->event == PE_ENTER) { if (own[3] != 'R') { own[3] = 'R'; e->say = SAY_RABBI; } return 0; }
		e->say = SAY_RABBI_SHADOWS; return 0;
	case IMAM:
		if (e->event == PE_ENTER) { if (own[3] != 'I') { own[3] = 'I'; e->say = SAY_IMAM; } return 0; }
		e->say = SAY_IMAM_PIGEONS; return 0;
	case BUDDHIST_MONK:
		if (e->event == PE_ENTER) { if (own[3] != 'B') { own[3] = 'B'; e->say = SAY_BUDDHIST_MONK; } return 0; }
		e->say = SAY_MONK_IMPERMANENT; return 0;
	case MATHEMATICIAN:
		if (e->event == PE_ENTER) { if (own[3] != 'M') { own[3] = 'M'; e->say = SAY_MATHEMATICIAN; } return 0; }
		e->say = SAY_MATH_DANCE; e->what |= PW_GIFT; return 0;
	case INVISIBLE_MAN:
		if (e->event == PE_ENTER) { if (own[3] != 'I') { own[3] = 'I'; e->say = SAY_INVISIBLE_MAN; } return 0; }
		e->say = SAY_INVISIBLE_LIE; return 0;
	case SHADOW_SELLER:
		if (e->event == PE_ENTER) { if (own[3] != 'S') { own[3] = 'S'; e->say = SAY_SHADOW_SELLER; } return 0; }
		e->say = SAY_SHADOW_METER; return 0;
	case LAST_CHARACTER:
		if (e->event == PE_ENTER) { if (own[3] != 'L') { own[3] = 'L'; e->say = SAY_LAST_CHARACTER; } return 0; }
		e->say = SAY_LAST_ADVENTURE; e->what |= PW_GIFT; return 0;
	}
	return 0;
}
